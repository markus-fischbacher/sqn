#include "CurveView.h"

#include <algorithm>
#include <cmath>

#include "UserSettings.h"

namespace ui
{
namespace
{
constexpr float kMarkerStrength[sqn::kLiveMaxVoices] = { 1.0f, 0.6f, 0.4f, 0.28f };  // newest voice brightest, older ones dimmer
Text titleText (sqn::Role r)
{
    switch (r)
    {
        case sqn::Role::Osc: return Text::curve_title_osc;
        case sqn::Role::Pitch: return Text::curve_title_pitch;
        case sqn::Role::Amp: return Text::curve_title_amp;
        case sqn::Role::Filter: return Text::curve_title_filter;
        case sqn::Role::Shaper: return Text::curve_title_shaper;
        case sqn::Role::Gate: return Text::curve_title_gate;
        case sqn::Role::NoteIndex: return Text::curve_title_noteindex;
    }
    return Text::curve_title_osc;
}
Text whatText (sqn::Role r)
{
    switch (r)
    {
        case sqn::Role::Osc: return Text::curve_what_osc;
        case sqn::Role::Pitch: return Text::curve_what_pitch;
        case sqn::Role::Amp: return Text::curve_what_amp;
        case sqn::Role::Filter: return Text::curve_what_filter;
        case sqn::Role::Shaper: return Text::curve_what_shaper;
        case sqn::Role::Gate: return Text::curve_what_gate;
        case sqn::Role::NoteIndex: return Text::curve_what_noteindex;
    }
    return Text::curve_what_osc;
}
Text xUnit (sqn::Role r)
{
    switch (r)
    {
        case sqn::Role::Osc: return Text::curve_x_turns;
        case sqn::Role::Shaper: return Text::curve_x_input;
        case sqn::Role::Filter: return Text::curve_x_hz;
        case sqn::Role::Pitch: case sqn::Role::Amp: case sqn::Role::Gate: case sqn::Role::NoteIndex: break;
    }
    return Text::curve_x_beats;
}
Text yUnit (sqn::Role r)
{
    switch (r)
    {
        case sqn::Role::Osc: return Text::curve_y_level;
        case sqn::Role::Pitch: return Text::curve_y_semitones;
        case sqn::Role::Amp: return Text::curve_y_linear;
        case sqn::Role::Shaper: return Text::curve_y_linear;
        case sqn::Role::Filter: return Text::curve_y_db;
        case sqn::Role::Gate: return Text::curve_y_onoff;
        case sqn::Role::NoteIndex: return Text::curve_y_step;
    }
    return Text::curve_y_level;
}
}

std::vector<CurveView*>& CurveView::allViews()
{
    static std::vector<CurveView*> v;
    return v;
}

CurveView::CurveView (SqnProcessor& p, sqn::curves::CurveSource& s, sqn::SlotId slot) : proc (p), source (s), id (slot)
{
    setRepaintsOnMouseActivity (false);
    allViews().push_back (this);
}

CurveView::~CurveView()
{
    endDrag();  // its slot went while a handle was dragged: no mouse-up comes
    auto& v = allViews();
    v.erase (std::remove (v.begin(), v.end(), this), v.end());
}

void CurveView::setHold (float beats, bool store)
{
    const float h = sqn::curves::clampHold (beats);
    const bool changed = std::fabs (h - curveHoldSetting()) > 1.0e-6f;
    curveHoldSetting() = h;
    if (store)
        UserSettings::set ("curveHoldBeats", juce::String (h, 3));
    if (changed)
        for (auto* v : allViews())
            v->refresh();
}

bool CurveView::hasTimeMarkers() const
{
    return cur.valid && (cur.role == sqn::Role::Pitch || cur.role == sqn::Role::Amp || cur.role == sqn::Role::Gate || cur.role == sqn::Role::NoteIndex);
}

void CurveView::syncLive()
{
    const bool want = animateCurvesSetting() && isShowing();
    if (want && ! isTimerRunning())
        startTimerHz (30);
    else if (! want)
    {
        stopTimer();
        dimLevel = 0.0f;
        dimAtMs = -1.0;
        if (live.count > 0 || glowLevel > 0.0f || traceCount > 0 || traceId != 0)
        {
            live = {};
            glowLevel = 0.0f;
            clearTrace();
            repaint();
        }
    }
}

void CurveView::stepDim()
{
    const double now = nowMs();
    const double dt = dimAtMs < 0.0 ? 0.0 : juce::jlimit (0.0, kPreviewFadeMs, now - dimAtMs);
    dimAtMs = now;
    const float target = traceCount > 0 && animateCurvesSetting() ? 1.0f : 0.0f;
    if (dimLevel == target || dimFrozen)
        return;
    const float step = static_cast<float> (dt / kPreviewFadeMs);
    dimLevel = target > dimLevel ? juce::jmin (target, dimLevel + step) : juce::jmax (target, dimLevel - step);
    repaint();
}

void CurveView::clearTrace()
{
    traceHead = traceCount = 0;
    traceId = 0;
    traceDone = false;
    traceEndT = 0.0f;
}

void CurveView::startTrace (uint32_t voiceId)
{
    clearTrace();
    traceId = voiceId;
}

CurveView::TracePoint CurveView::tracePoint (int i) const
{
    const int first = (traceHead - traceCount + kTraceCap) % kTraceCap;
    return trace[static_cast<size_t> ((first + i) % kTraceCap)];
}

void CurveView::addTracePoint (float t, float v)
{
    if (traceCount > 0 && t <= tracePoint (traceCount - 1).t)
        return;  // no new time since the last point (the audio thread has not rendered a block since)
    trace[static_cast<size_t> (traceHead)] = { t, v };
    traceHead = (traceHead + 1) % kTraceCap;
    traceCount = juce::jmin (traceCount + 1, kTraceCap);
}

float CurveView::shapedValue (float raw) const
{
    if (! std::isfinite (raw))
        return 0.0f;
    switch (cur.role)
    {
        case sqn::Role::Gate: return juce::jlimit (0.0f, 1.0f, raw);                              // what the engine multiplies with
        case sqn::Role::NoteIndex: return std::round (juce::jlimit (-1000.0f, 1000.0f, raw));    // half away from zero, like the engine
        case sqn::Role::Osc: case sqn::Role::Pitch: case sqn::Role::Amp: case sqn::Role::Filter: case sqn::Role::Shaper: break;
    }
    return juce::jlimit (-1.0e6f, 1.0e6f, raw);
}

float CurveView::traceScrollBeats() const
{
    if (traceCount == 0 || ! cur.valid)
        return 0.0f;
    const float perSecond = static_cast<float> (sqn::curves::kBpm / 60.0);
    const float head = (traceDone ? traceEndT : tracePoint (traceCount - 1).t) * perSecond;
    return juce::jmax (0.0f, head - (cur.xMax - cur.xMin));
}

void CurveView::applyLive (const sqn::LiveState& s)
{
    const bool had = live.count > 0 || traceCount > 0;
    live = s;
    float level = 0.0f;
    for (uint32_t i = 0; i < live.count; ++i)
        level = juce::jmax (level, live.voice[i].level);
    glowLevel = level;

    if (hasTimeMarkers())
    {
        const int si = slotIndex();
        if (traceDone && nowMs() - traceDoneAtMs > kTraceKeepMs)  // a finished trace stays for a while
            clearTrace();
        if (live.count > 0 && (traceId == 0 || live.voice[0].id > traceId))  // a new note: the trace starts again at the left
            startTrace (live.voice[0].id);
        if (traceId != 0 && ! traceDone)
        {
            const sqn::LiveVoice* mine = nullptr;
            for (uint32_t i = 0; i < live.count && i < sqn::kLiveMaxVoices; ++i)
                if (live.voice[i].id == traceId)
                    mine = &live.voice[i];
            if (mine != nullptr)
            {
                if (si >= 0 && si < sqn::kLiveSlots)
                    addTracePoint (mine->t, shapedValue (mine->slot[static_cast<size_t> (si)]));
            }
            else  // the voice is gone: the engine told when it ended (else: where the trace stopped)
            {
                float endT = traceCount > 0 ? tracePoint (traceCount - 1).t : 0.0f;
                for (uint32_t i = 0; i < juce::jmin<uint32_t> (live.endedTotal, sqn::kLiveMaxEnded); ++i)
                    if (live.ended[i].id == traceId)
                    {
                        endT = live.ended[i].t;
                        break;
                    }
                if (traceCount > 0 && endT > tracePoint (traceCount - 1).t)  // the last stretch up to the end keeps the last value
                    addTracePoint (endT, tracePoint (traceCount - 1).v);
                traceDone = true;
                traceEndT = endT;
                traceDoneAtMs = nowMs();
            }
        }
        // 60 Hz while something is drawn, 30 Hz while it is quiet
        if (isTimerRunning())
        {
            const int hz = live.count > 0 ? 60 : 30;
            if (getTimerInterval() != 1000 / hz)
                startTimerHz (hz);
        }
    }
    stepDim();
    if (live.count > 0 || had || traceCount > 0)  // nothing sounds and nothing was drawn: no repaint at all
        repaint();
}

void CurveView::tickLive()
{
    if (! animateCurvesSetting() || ! isShowing())
    {
        syncLive();
        return;
    }
    ++ticks;
    sqn::LiveState s;
    if (proc.liveSnapshot().read (s))
        applyLive (s);
    else
        stepDim();
}

std::vector<CurveView::Marker> CurveView::markers()
{
    std::vector<Marker> out;
    curve();
    if (! hasTimeMarkers() || ! animateCurvesSetting())
        return out;
    const float perSecond = static_cast<float> (sqn::curves::kBpm / 60.0);
    const int si = slotIndex();
    if (si < 0 || si >= sqn::kLiveSlots)
        return out;
    for (uint32_t i = 0; i < live.count && i < sqn::kLiveMaxVoices; ++i)
    {
        const auto& v = live.voice[i];
        Marker m;
        const bool head = v.id == traceId && traceCount > 0;
        if (head)
        {
            const auto last = tracePoint (traceCount - 1);
            m.x = last.t * perSecond - traceScrollBeats();
            m.y = last.v;
        }
        else
        {
            m.x = v.t * perSecond;
            m.y = shapedValue (v.slot[static_cast<size_t> (si)]);
        }
        if (m.x > cur.xMax)  // beyond the end of the axis
            continue;
        m.pos = pointForAxis (m.x, m.y);
        m.strength = kMarkerStrength[i];
        m.gate = v.gate != 0;
        out.push_back (m);
    }
    return out;
}

int CurveView::slotIndex() const { return proc.session().document().slotIndex (id); }

void CurveView::refresh()
{
    dirty = true;
    repaint();
}

void CurveView::setReadOnly (const juce::String& c, const juce::String& tip)
{
    readOnly = true;
    caption = c;
    readOnlyTooltip = tip;
    setWantsKeyboardFocus (false);
    repaint();
}

void CurveView::compute()
{
    const auto& d = proc.session().document();
    const int idx = d.slotIndex (id);
    cur = idx >= 0 ? source.curve (d, idx, curveHoldSetting(), holdDrag ? holdDragAxis : 0.0f) : sqn::curves::Curve {};
    if (dragKnob >= 0 && cur.valid)  // the axes stand still during a drag, so the handle stays under the mouse
    {
        cur.xMin = dragAxes.xMin;
        cur.xMax = dragAxes.xMax;
        cur.yMin = dragAxes.yMin;
        cur.yMax = dragAxes.yMax;
    }
    dirty = false;
    ++computes;
}

const sqn::curves::Curve& CurveView::curve()
{
    if (dirty)
        compute();
    return cur;
}

juce::Rectangle<float> CurveView::plotArea() const { return getLocalBounds().toFloat().reduced (8.0f, 0.0f).withTrimmedTop (17.0f).withTrimmedBottom (16.0f); }

juce::Point<float> CurveView::pointForAxis (float x, float y) const
{
    const auto pl = plotArea();
    return { pl.getX() + cur.normX (x) * pl.getWidth(), pl.getBottom() - cur.normY (y) * pl.getHeight() };
}

juce::Point<float> CurveView::handlePosition (int i)
{
    curve();
    const auto& h = cur.handles[static_cast<size_t> (i)];
    const auto pl = plotArea();
    auto p = pointForAxis (h.x, h.y);
    return { juce::jlimit (pl.getX(), pl.getRight(), p.x), juce::jlimit (pl.getY(), pl.getBottom(), p.y) };
}

int CurveView::handleAt (juce::Point<float> p)
{
    curve();
    int best = -1;
    float bestD = kHitRadius * kHitRadius;
    for (int i = 0; i < static_cast<int> (cur.handles.size()); ++i)
    {
        const auto hp = handlePosition (i);
        const float dd = hp.getDistanceSquaredFrom (p);
        if (dd <= bestD)
        {
            bestD = dd;
            best = i;
        }
    }
    return best;
}

juce::Colour CurveView::lineColour() const
{
    switch (cur.role)
    {
        case sqn::Role::Osc: case sqn::Role::Shaper: return col::signalAudio();
        case sqn::Role::Pitch: return col::signalPitch();
        case sqn::Role::Amp: case sqn::Role::Filter: case sqn::Role::Gate: case sqn::Role::NoteIndex: break;
    }
    return col::signalControl();
}

juce::Path CurveView::pathFor (const std::array<float, sqn::curves::kPoints>& ys, bool stairs) const
{
    juce::Path path;
    for (int i = 0; i < sqn::curves::kPoints; ++i)
    {
        const auto p = pointForAxis (cur.x[static_cast<size_t> (i)], ys[static_cast<size_t> (i)]);
        if (i == 0)
            path.startNewSubPath (p);
        else
        {
            if (stairs)
                path.lineTo (p.x, pointForAxis (cur.x[static_cast<size_t> (i)], ys[static_cast<size_t> (i - 1)]).y);
            path.lineTo (p);
        }
    }
    return path;
}

juce::Colour CurveView::traceColour() const { return col::accent(); }

float CurveView::noteOffX() const { return pointForAxis (cur.holdBeats, 0.0f).x; }

// The note-off marker: a dashed line where the preview releases the key, with a grip at the top.
void CurveView::paintNoteOff (juce::Graphics& g, juce::Colour)
{
    const auto pl = plotArea();
    const float x = noteOffX();
    const bool hot = hoverHold || holdDrag;
    g.setColour (col::warn().withAlpha (hot ? 0.9f : 0.5f));
    const float dash[] = { 3.0f, 3.0f };
    g.drawDashedLine (juce::Line<float> (x, pl.getY(), x, pl.getBottom()), dash, 2, hot ? 1.5f : 1.0f);
    if (readOnly)
        return;  // the line says where the key goes up; the grip says "drag me"
    juce::Path grip;  // a small triangle pointing down, hung on the top edge
    const float r = hot ? 5.0f : 4.0f;
    grip.addTriangle (x - r, pl.getY(), x + r, pl.getY(), x, pl.getY() + r * 1.4f);
    g.fillPath (grip);
}

// The live recording: the real value of this slot over time for the newest voice (a second line, EKG), the head dot, the other voices
// as dots, the End mark. Drawn over the preview, which stays where it is.
void CurveView::paintTrace (juce::Graphics& g, bool stairs, float alpha)
{
    juce::ignoreUnused (alpha);
    const auto pl = plotArea();
    const float perSecond = static_cast<float> (sqn::curves::kBpm / 60.0);
    const float gs = glowStrength();
    const auto tc = traceColour();
    const float scroll = traceScrollBeats();
    const float fade = traceDone ? 0.45f : 1.0f;  // a finished trace is dimmed

    if (traceCount > 0)
    {
        juce::Path path;
        float lastY = 0.0f;
        for (int i = 0; i < traceCount; ++i)
        {
            const auto pt = tracePoint (i);
            const auto p = pointForAxis (pt.t * perSecond - scroll, pt.v);
            if (i == 0)
                path.startNewSubPath (p);
            else
            {
                if (stairs)
                    path.lineTo (p.x, lastY);
                path.lineTo (p);
            }
            lastY = p.y;
        }
        if (gs > 0.001f)
        {
            g.setColour (tc.withAlpha (0.2f * gs * fade));
            g.strokePath (path, juce::PathStrokeType (theme().curveWidth * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (tc.withAlpha (fade));
        g.strokePath (path, juce::PathStrokeType (juce::jmax (1.5f, theme().curveWidth * 0.8f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    if (traceDone && traceCount > 0)  // the End mark: a small tick and the word at the place where the voice ended
    {
        const float x = pointForAxis (traceEndT * perSecond - scroll, 0.0f).x;
        g.setColour (tc.withAlpha (0.8f * fade + 0.2f));
        g.drawVerticalLine (juce::roundToInt (x), pl.getBottom() - 12.0f, pl.getBottom());
        g.setFont (labelFont());
        const auto word = tr (Text::curve_trace_end);
        juce::GlyphArrangement ga;
        ga.addLineOfText (labelFont(), word, 0.0f, 0.0f);
        const float w = ga.getBoundingBox (0, -1, true).getWidth() + 4.0f;
        const bool left = x + w + 2.0f > pl.getRight();
        g.setColour (col::dim());
        g.drawText (word, juce::Rectangle<float> (left ? x - w - 2.0f : x + 2.0f, pl.getBottom() - 13.0f, w, 12.0f), left ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
    }

    if (live.count > 0)
    {
        const auto ms = markers();
        for (size_t i = ms.size(); i-- > 0;)  // the oldest voice first, the newest on top
        {
            const auto& m = ms[i];
            const float st = m.strength;
            const float r = 3.0f + 1.5f * st;
            if (gs > 0.001f)  // the glow of the dot: two soft discs (glow "Aus" draws the plain dot only)
            {
                g.setColour (tc.withAlpha (0.16f * gs * st));
                g.fillEllipse (m.pos.x - r * 3.2f, m.pos.y - r * 3.2f, r * 6.4f, r * 6.4f);
                g.setColour (tc.withAlpha (0.30f * gs * st));
                g.fillEllipse (m.pos.x - r * 1.9f, m.pos.y - r * 1.9f, r * 3.8f, r * 3.8f);
            }
            g.setColour (tc.interpolatedWith (col::text(), 0.7f).withAlpha (juce::jlimit (0.35f, 1.0f, st + 0.2f)));
            g.fillEllipse (m.pos.x - r, m.pos.y - r, 2.0f * r, 2.0f * r);
        }
    }
}

void CurveView::paint (juce::Graphics& g)
{
    ++paints;
    if (dirty)
        compute();
    const auto box = getLocalBounds().toFloat().reduced (1.0f);
    const float corner = juce::jmin (theme().radiusControl, 8.0f);
    const auto signal = cur.valid ? lineColour() : col::line();
    glow.paint (g, box, corner, signal, theme().glowHalo);
    g.setColour (col::curveBg());
    g.fillRoundedRectangle (box, corner);

    const auto pl = plotArea();
    g.setFont (labelFont());
    if (! cur.valid)
    {
        g.setColour (col::dim());
        g.drawFittedText (tr (Text::curve_none), getLocalBounds().reduced (10), juce::Justification::centred, 4);
    }
    else
    {
        // Grid: quarter lines on the x axis (decades for the Filter), the zero line, and for Gate the on line.
        g.setColour (col::gridColour());
        if (cur.logX)
        {
            for (float hz : { 100.0f, 1000.0f, 10000.0f })
                g.drawVerticalLine (juce::roundToInt (pointForAxis (hz, 0.0f).x), pl.getY(), pl.getBottom());
        }
        else
            for (int q = 1; q < 4; ++q)
                g.drawVerticalLine (juce::roundToInt (pl.getX() + pl.getWidth() * static_cast<float> (q) * 0.25f), pl.getY(), pl.getBottom());
        auto hline = [&] (float y, juce::Colour c)
        {
            if (y < cur.yMin || y > cur.yMax)
                return;
            g.setColour (c);
            g.drawHorizontalLine (juce::roundToInt (pointForAxis (cur.xMin, y).y), pl.getX(), pl.getRight());
        };
        hline (0.0f, col::line());
        if (cur.role == sqn::Role::Gate)
            hline (1.0f, col::gridColour());

        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (pl.expanded (6.0f, 6.0f).toNearestInt());
            const bool stairs = cur.role == sqn::Role::Gate || cur.role == sqn::Role::NoteIndex;
            const float alpha = cur.fallback ? 0.45f : 1.0f;
            const float pv = alpha * (animateCurvesSetting() ? previewOpacity() : 1.0f);  // the preview, dimmed while the EKG line is shown
            if (cur.hasGhost)
            {
                g.setColour (signal.withAlpha (0.3f * pv));
                g.strokePath (pathFor (cur.y2, false), juce::PathStrokeType (juce::jmax (1.0f, theme().curveWidth * 0.5f)));
            }
            if (cur.hasMarker)  // the example tone and the gain the filter gives it
            {
                const auto m = pointForAxis (cur.markerX, cur.markerY);
                g.setColour (col::dim());
                g.drawVerticalLine (juce::roundToInt (m.x), pl.getY(), pl.getBottom());
                g.setColour (col::text());
                g.fillEllipse (m.x - 2.5f, m.y - 2.5f, 5.0f, 5.0f);
            }
            const auto path = pathFor (cur.y, stairs);
            // A voice sounds and this curve has no running dot (Osc, Shaper, Filter): the whole curve glows, brighter with the level.
            const float live01 = hasTimeMarkers() || ! animateCurvesSetting() ? 0.0f : glowLevel;
            if (glowStrength() > 0.001f)  // a soft halo around the line (the box halo above is the cached image)
            {
                g.setColour (signal.withAlpha ((0.22f + 0.5f * live01) * glowStrength() * pv));
                g.strokePath (path, juce::PathStrokeType (theme().curveWidth * (2.6f + 1.4f * live01), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            g.setColour (signal.interpolatedWith (col::text(), 0.55f * live01).withAlpha (pv));  // glow "Aus": the line itself gets brighter
            g.strokePath (path, juce::PathStrokeType (theme().curveWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (hasTimeMarkers())
                paintNoteOff (g, signal);
            if (hasTimeMarkers() && animateCurvesSetting())
                paintTrace (g, stairs, alpha);
        }

        for (int i = 0; ! readOnly && i < static_cast<int> (cur.handles.size()); ++i)
        {
            const auto& h = cur.handles[static_cast<size_t> (i)];
            const auto p = handlePosition (i);
            const bool active = h.knob == dragKnob, hot = h.knob == hoverKnob;
            const float r = kHandleRadius + (active || hot ? 1.5f : 0.0f);
            if (h.locked)  // a macro drives the knob: hollow and dim, it changes nothing
            {
                g.setColour (col::curveBg());
                g.fillEllipse (p.x - r, p.y - r, 2.0f * r, 2.0f * r);
                g.setColour (col::dim());
                g.drawEllipse (p.x - r, p.y - r, 2.0f * r, 2.0f * r, 1.5f);
                continue;
            }
            g.setColour (col::handle());
            g.fillEllipse (p.x - r, p.y - r, 2.0f * r, 2.0f * r);
            g.setColour (active ? col::accent() : col::bg());
            g.drawEllipse (p.x - r, p.y - r, 2.0f * r, 2.0f * r, 1.5f);
        }
    }

    // Labels: slot and role at the top left (like the mockup: "S2 · y(t)"), units at the top and bottom right.
    g.setColour (cur.fallback ? col::warn() : col::dim());
    const auto top = getLocalBounds().removeFromTop (17).reduced (8, 0);
    const int idx = slotIndex();
    if (readOnly)
        g.drawText (caption, top, juce::Justification::centredLeft, true);
    else if (cur.valid || idx >= 0)
    {
        g.drawText (tr (titleText (cur.valid ? cur.role : proc.session().document().slots[static_cast<size_t> (juce::jmax (0, idx))].role), { { "n", juce::String (idx + 1) } }),
                    top, juce::Justification::centredLeft, true);
    }
    if (cur.valid && ! readOnly)
    {
        g.setColour (col::dim());
        g.drawText (tr (yUnit (cur.role)), top, juce::Justification::centredRight, true);
        g.drawText (tr (xUnit (cur.role)) + (cur.hasMarker ? juce::String::fromUTF8 (" \xc2\xb7 ") + tr (Text::curve_tone) : juce::String()), getLocalBounds().removeFromBottom (16).reduced (8, 0), juce::Justification::centredRight, true);
    }
    g.setColour (hasKeyboardFocus (false) ? col::accent() : col::line());
    g.drawRoundedRectangle (box, corner, theme().borderWidth);
}

// ---- mouse

bool CurveView::overHoldMarker (juce::Point<float> p)
{
    curve();
    if (! hasNoteOffMarker() || handleAt (p) >= 0)  // a handle on the curve wins over the marker line
        return false;
    const auto pl = plotArea();
    return p.y >= pl.getY() - 2.0f && p.y <= pl.getBottom() + 2.0f && std::fabs (p.x - noteOffX()) <= kHitRadius;
}

void CurveView::mouseMove (const juce::MouseEvent& e)
{
    if (readOnly)
        return;
    const int h = handleAt (e.position);
    const int knob = h >= 0 ? cur.handles[static_cast<size_t> (h)].knob : -1;
    const bool hold = overHoldMarker (e.position);
    if (knob != hoverKnob || hold != hoverHold)
    {
        hoverKnob = knob;
        hoverHold = hold;
        setMouseCursor (hold ? juce::MouseCursor::LeftRightResizeCursor
                             : h >= 0 && ! cur.handles[static_cast<size_t> (h)].locked ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void CurveView::mouseExit (const juce::MouseEvent&)
{
    if ((hoverKnob >= 0 || hoverHold) && dragKnob < 0 && ! holdDrag)
    {
        hoverKnob = -1;
        hoverHold = false;
        repaint();
    }
}

// ---- the note-off marker

bool CurveView::startHoldDrag (juce::Point<float> p)
{
    if (! overHoldMarker (p))
        return false;
    holdDrag = true;
    holdDragAxis = cur.axisLen;  // the axis stands still, so the marker stays under the mouse
    repaint();
    return true;
}

void CurveView::holdDragTo (juce::Point<float> p)
{
    if (! holdDrag)
        return;
    const auto pl = plotArea();
    const float nx = juce::jlimit (0.0f, 1.0f, (p.x - pl.getX()) / pl.getWidth());
    const float beats = std::round (nx * holdDragAxis * 4.0f) / 4.0f;  // quarter beats
    setHold (beats, false);
}

void CurveView::endHoldDrag()
{
    if (! holdDrag)
        return;
    holdDrag = false;
    setHold (curveHoldSetting(), true);  // into settings.xml
    refresh();                           // the axis takes its own length again
}

bool CurveView::resetHoldAt (juce::Point<float> p)
{
    if (! overHoldMarker (p))
        return false;
    setHold (sqn::curves::kHeldBeats, true);
    return true;
}

juce::String CurveView::tooltipForHold() const
{
    auto beats = juce::String (curveHoldSetting(), 2);
    while (beats.contains (".") && (beats.endsWithChar ('0') || beats.endsWithChar ('.')))
        beats = beats.dropLastCharacters (1);
    return tr (Text::curve_hold_tooltip, { { "beats", beats } });
}

bool CurveView::startDrag (juce::Point<float> p)
{
    const int h = handleAt (p);
    if (h < 0 || cur.handles[static_cast<size_t> (h)].locked)
        return false;
    const int knob = cur.handles[static_cast<size_t> (h)].knob;
    handleDrag = source.startDrag (proc.session().document(), slotIndex(), knob, cur);
    if (! handleDrag)
        return false;
    dragKnob = knob;
    dragAxes = cur;
    grabOffset = handlePosition (h) - p;  // the handle keeps its distance to the pointer: no jump when it is grabbed off-centre
    proc.beginEdit();  // a drag is one host gesture and one undo step
    return true;
}

void CurveView::dragTo (juce::Point<float> p)
{
    if (dragKnob < 0)
        return;
    const auto pl = plotArea();
    p += grabOffset;
    float nx = (p.x - pl.getX()) / pl.getWidth(), ny = (pl.getBottom() - p.y) / pl.getHeight();
    if (handleDrag->wild())  // the others know their own room, which may reach beyond the plot
    {
        nx = juce::jlimit (0.0f, 1.0f, nx);
        ny = juce::jlimit (0.0f, 1.0f, ny);
    }
    proc.execute (sqn::SetParam { sqn::ParamKind::Knob, dragKnob, handleDrag->moveTo (nx, ny) });
    // The curve and the handle follow at once, not with the next 30 Hz refresh of the slot row.
    compute();
    repaint();
}

void CurveView::endDrag()
{
    if (dragKnob < 0)
        return;
    dragKnob = -1;
    handleDrag.reset();
    proc.endEdit();
    dirty = true;
    repaint();
}

bool CurveView::resetAt (juce::Point<float> p)
{
    const int h = handleAt (p);
    if (h < 0 || cur.handles[static_cast<size_t> (h)].locked)
        return false;
    proc.beginEdit();
    proc.execute (sqn::ResetParam { sqn::ParamKind::Knob, cur.handles[static_cast<size_t> (h)].knob });
    proc.endEdit();
    return true;
}

void CurveView::mouseDown (const juce::MouseEvent& e)
{
    if (readOnly)
        return;
    pointer.start (e.position, e.position);
    if (! e.mods.isPopupMenu() && ! startDrag (e.position) && startHoldDrag (e.position) && e.mods.isShiftDown())
        pointer.start (e.position, { noteOffX(), e.position.y });  // no jump of the marker to the pointer
}
void CurveView::mouseDrag (const juce::MouseEvent& e)
{
    // A grabbed handle keeps its distance to the pointer (grabOffset), so the pointer's room is the plot moved by that distance.
    auto area = plotArea();
    if (dragKnob >= 0 && handleDrag && ! handleDrag->wild())
    {
        const auto b = handleDrag->pointerBox();
        const auto pl = area;
        area = juce::Rectangle<float> (juce::Point<float> (pl.getX() + b.x0 * pl.getWidth(), pl.getBottom() - b.y1 * pl.getHeight()),
                                       juce::Point<float> (pl.getX() + b.x1 * pl.getWidth(), pl.getBottom() - b.y0 * pl.getHeight()))
                   .expanded (0.03f * pl.getWidth(), 0.03f * pl.getHeight());  // a little past the ends, which snap
    }
    if (dragKnob >= 0)
        area -= grabOffset;
    const auto p = pointer.move (e.position, e.mods.isShiftDown(), area);
    dragTo (p);
    holdDragTo (p);
}
void CurveView::mouseUp (const juce::MouseEvent&)
{
    endDrag();
    endHoldDrag();
}
void CurveView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (readOnly)
        return;
    if (! resetAt (e.position))
        resetHoldAt (e.position);
}

juce::String CurveView::tooltipForHandle (int i)
{
    curve();
    const auto& h = cur.handles[static_cast<size_t> (i)];
    const auto knob = controlTitle (proc.session().document(), { sqn::ParamKind::Knob, h.knob });
    return h.locked ? tr (Text::curve_handle_locked, { { "knob", knob }, { "macro", macroTitle (proc.session().document(), h.macro) } })
                    : tr (Text::curve_handle_tooltip, { { "knob", knob } });
}

juce::String CurveView::getTooltip()
{
    curve();
    if (! cur.valid)
        return tr (Text::curve_none);
    if (readOnly)
        return readOnlyTooltip;
    for (int i = 0; i < static_cast<int> (cur.handles.size()); ++i)
        if (cur.handles[static_cast<size_t> (i)].knob == hoverKnob)
            return tooltipForHandle (i);
    if (hoverHold)
        return tooltipForHold();
    auto t = tr (Text::curve_tooltip, { { "n", juce::String (cur.slot + 1) }, { "what", tr (whatText (cur.role)) } });
    if (cur.fallback)
        t << "\n" << tr (Text::curve_fallback);
    if (animateCurvesSetting())
        t << "\n" << tr (Text::curve_live_note);
    return t;
}
}
