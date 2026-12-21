#include "CurveView.h"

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

CurveView::CurveView (SqnProcessor& p, sqn::curves::CurveSource& s, sqn::SlotId slot) : proc (p), source (s), id (slot)
{
    setRepaintsOnMouseActivity (false);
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
        if (live.count > 0 || glowLevel > 0.0f)
        {
            live = {};
            glowLevel = 0.0f;
            repaint();
        }
    }
}

void CurveView::applyLive (const sqn::LiveState& s)
{
    const bool had = live.count > 0;
    live = s;
    float level = 0.0f;
    for (uint32_t i = 0; i < live.count; ++i)
        level = juce::jmax (level, live.voice[i].level);
    glowLevel = level;
    if (live.count > 0 || had)  // nothing sounds and nothing was drawn: no repaint at all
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
}

float CurveView::xFor (const sqn::LiveVoice& v, float back) const
{
    const float perSecond = static_cast<float> (sqn::curves::kBpm / 60.0);
    if (v.gate != 0)
        return juce::jlimit (0.0f, sqn::curves::kHeldBeats - 0.01f, (v.t - back) * perSecond);
    return sqn::curves::kHeldBeats + (v.tOff - back) * perSecond;
}

float CurveView::curveYAt (float x) const
{
    const bool stairs = cur.role == sqn::Role::Gate || cur.role == sqn::Role::NoteIndex;
    for (int i = 0; i + 1 < sqn::curves::kPoints; ++i)
    {
        const auto a = static_cast<size_t> (i), b = a + 1;
        if (x <= cur.x[b])
        {
            if (stairs)
                return cur.y[a];
            const float span = cur.x[b] - cur.x[a];
            return span > 0.0f ? cur.y[a] + (cur.y[b] - cur.y[a]) * juce::jlimit (0.0f, 1.0f, (x - cur.x[a]) / span) : cur.y[b];
        }
    }
    return cur.y[sqn::curves::kPoints - 1];
}

std::vector<CurveView::Marker> CurveView::markers()
{
    std::vector<Marker> out;
    curve();
    if (! hasTimeMarkers() || ! animateCurvesSetting())
        return out;
    for (uint32_t i = 0; i < live.count && i < sqn::kLiveMaxVoices; ++i)
    {
        const auto& v = live.voice[i];
        const float x = xFor (v, 0.0f);
        if (x > cur.xMax)  // the voice is past the end of the example curve
            continue;
        Marker m;
        m.x = x;
        m.y = curveYAt (x);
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

void CurveView::compute()
{
    const auto& d = proc.session().document();
    const int idx = d.slotIndex (id);
    cur = idx >= 0 ? source.curve (d, idx) : sqn::curves::Curve {};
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
            if (cur.hasGhost)
            {
                g.setColour (signal.withAlpha (0.3f * alpha));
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
                g.setColour (signal.withAlpha ((0.22f + 0.5f * live01) * glowStrength() * alpha));
                g.strokePath (path, juce::PathStrokeType (theme().curveWidth * (2.6f + 1.4f * live01), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            g.setColour (signal.interpolatedWith (col::text(), 0.55f * live01).withAlpha (alpha));  // glow "Aus": the line itself gets brighter
            g.strokePath (path, juce::PathStrokeType (theme().curveWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (hasTimeMarkers() && live.count > 0 && animateCurvesSetting())
            {
                const float gs = glowStrength();
                const float perSecond = 0.03f;  // trail: eight points, 30 ms apart
                for (uint32_t vi = 0; vi < live.count && vi < sqn::kLiveMaxVoices; ++vi)
                {
                                    const auto& v = live.voice[vi];
                    const float st = kMarkerStrength[vi];
                    if (xFor (v, 0.0f) > cur.xMax)
                        continue;
                    for (int k = 7; k >= 1; --k)  // the trail first, oldest and faintest at the back
                    {
                        const float x = xFor (v, perSecond * static_cast<float> (k));
                        if (x < cur.xMin || x > cur.xMax)
                            continue;
                        const auto q = pointForAxis (x, curveYAt (x));
                        const float f = 1.0f - static_cast<float> (k) / 8.0f;
                        const float r = 1.0f + 2.5f * f;
                        g.setColour (signal.withAlpha (0.45f * f * st * alpha));
                        g.fillEllipse (q.x - r, q.y - r, 2.0f * r, 2.0f * r);
                    }
                    const float x = xFor (v, 0.0f);
                    const auto m = pointForAxis (x, curveYAt (x));
                    const float r = 3.0f + 1.5f * st;
                    if (gs > 0.001f)  // the glow of the dot: two soft discs (glow "Aus" draws the plain dot only)
                    {
                        g.setColour (signal.withAlpha (0.16f * gs * st));
                        g.fillEllipse (m.x - r * 3.2f, m.y - r * 3.2f, r * 6.4f, r * 6.4f);
                        g.setColour (signal.withAlpha (0.30f * gs * st));
                        g.fillEllipse (m.x - r * 1.9f, m.y - r * 1.9f, r * 3.8f, r * 3.8f);
                    }
                    g.setColour (signal.interpolatedWith (col::text(), 0.7f).withAlpha (juce::jlimit (0.35f, 1.0f, st + 0.2f)));
                    g.fillEllipse (m.x - r, m.y - r, 2.0f * r, 2.0f * r);
                }
            }
        }

        for (int i = 0; i < static_cast<int> (cur.handles.size()); ++i)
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
    if (cur.valid || idx >= 0)
    {
        g.drawText (tr (titleText (cur.valid ? cur.role : proc.session().document().slots[static_cast<size_t> (juce::jmax (0, idx))].role), { { "n", juce::String (idx + 1) } }),
                    top, juce::Justification::centredLeft, true);
    }
    if (cur.valid)
    {
        g.setColour (col::dim());
        g.drawText (tr (yUnit (cur.role)), top, juce::Justification::centredRight, true);
        g.drawText (tr (xUnit (cur.role)) + (cur.hasMarker ? juce::String::fromUTF8 (" \xc2\xb7 ") + tr (Text::curve_tone) : juce::String()), getLocalBounds().removeFromBottom (16).reduced (8, 0), juce::Justification::centredRight, true);
    }
    g.setColour (hasKeyboardFocus (false) ? col::accent() : col::line());
    g.drawRoundedRectangle (box, corner, theme().borderWidth);
}

// ---- mouse

void CurveView::mouseMove (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position);
    const int knob = h >= 0 ? cur.handles[static_cast<size_t> (h)].knob : -1;
    if (knob != hoverKnob)
    {
        hoverKnob = knob;
        setMouseCursor (h >= 0 && ! cur.handles[static_cast<size_t> (h)].locked ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void CurveView::mouseExit (const juce::MouseEvent&)
{
    if (hoverKnob >= 0 && dragKnob < 0)
    {
        hoverKnob = -1;
        repaint();
    }
}

bool CurveView::startDrag (juce::Point<float> p)
{
    const int h = handleAt (p);
    if (h < 0 || cur.handles[static_cast<size_t> (h)].locked)
        return false;
    dragKnob = cur.handles[static_cast<size_t> (h)].knob;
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
    const float nx = juce::jlimit (0.0f, 1.0f, (p.x - pl.getX()) / pl.getWidth());
    const float ny = juce::jlimit (0.0f, 1.0f, (pl.getBottom() - p.y) / pl.getHeight());
    const auto v = source.dragKnob (proc.session().document(), slotIndex(), dragKnob, dragAxes.fromNormX (nx), dragAxes.fromNormY (ny), dragAxes);
    if (v)
        proc.execute (sqn::SetParam { sqn::ParamKind::Knob, dragKnob, *v });
    // The curve and the handle follow at once, not with the next 30 Hz refresh of the slot row.
    compute();
    repaint();
}

void CurveView::endDrag()
{
    if (dragKnob < 0)
        return;
    dragKnob = -1;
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
    if (! e.mods.isPopupMenu())
        startDrag (e.position);
}
void CurveView::mouseDrag (const juce::MouseEvent& e) { dragTo (e.position); }
void CurveView::mouseUp (const juce::MouseEvent&) { endDrag(); }
void CurveView::mouseDoubleClick (const juce::MouseEvent& e) { resetAt (e.position); }

juce::String CurveView::tooltipForHandle (int i)
{
    curve();
    const auto& h = cur.handles[static_cast<size_t> (i)];
    return h.locked ? tr (Text::curve_handle_locked, { { "k", juce::String (h.knob + 1) }, { "m", juce::String (h.macro + 1) } })
                    : tr (Text::curve_handle_tooltip, { { "k", juce::String (h.knob + 1) } });
}

juce::String CurveView::getTooltip()
{
    curve();
    if (! cur.valid)
        return tr (Text::curve_none);
    for (int i = 0; i < static_cast<int> (cur.handles.size()); ++i)
        if (cur.handles[static_cast<size_t> (i)].knob == hoverKnob)
            return tooltipForHandle (i);
    auto t = tr (Text::curve_tooltip, { { "n", juce::String (cur.slot + 1) }, { "what", tr (whatText (cur.role)) } });
    if (cur.fallback)
        t << "\n" << tr (Text::curve_fallback);
    if (animateCurvesSetting())
        t << "\n" << tr (Text::curve_live_note);
    return t;
}
}
