// The curve of one slot (SPEC-oberflaeche section 5): what it shows depends on the role (core/include/sqn/curves.h). Handles on the
// curve move pool knobs: a drag is one host gesture and one undo step, every change is an ordinary SetParam command.
//
// Data path: the curve is computed on the message thread from the document (sqn::curves::CurveSource, shared by all slots of the
// list), never by the audio thread. A change only marks the view dirty; the curve is computed when the view is painted, and JUCE
// paints a component only while it is on screen (shown, inside the viewport, window not minimised) and merges repaint requests into
// at most one frame per screen refresh (about 60 per second). So a hidden curve costs nothing: no timer, no computing, no drawing.
//
// Live markers (SPEC-oberflaeche section 5, "Live-Marker"): while a voice sounds, the curve shows it. The audio thread writes a few
// numbers per voice into a fixed snapshot (sqn::LiveSnapshot, core/include/sqn/live.h); a 30 Hz timer, running only while the view is
// on screen and the setting "Kurven animieren" is on, reads it. The dot's y is read from the curve data the view already has, so the
// audio thread never evaluates a formula for the display. Curves over time (Pitch, Amp, Gate, Note-Index) get a glowing dot with a
// short trail per voice (at most 4, newest brightest); curves over one period or over a level (Osc, Shaper) and the Filter curve
// (its x axis is frequency, not time) glow as a whole, brightness following the Amp level of the loudest voice.
//
// Live recording ("EKG", SPEC "Live-Aufzeichnung", decision Maxx 21.12.2026 "Weg A"): the time curves show TWO things. The preview (the
// formula over the whole axis, with the example key released at the note-off marker) stays fixed. Over it a second line draws the REAL
// value of this slot for the newest voice, from the note-on at the left in real time to the right, with the glowing dot at its head;
// at the right edge it scrolls (window = axis length). The other voices (up to 3) are dots at their real value and time. When the
// voice ends the trace stops with an "End" mark and stays, dimmed, until the next note or two seconds. The values come from the live
// snapshot (core/include/sqn/live.h: the last sample of every slot per voice, plus "ended" events), read by the timer into a fixed
// ring (no allocation per frame).
//
// The note-off marker (the dashed line where the preview releases the key) is draggable along the time axis; the axis grows with it.
// The hold time is one global setting (curveHoldSetting(), settings.xml "curveHoldBeats"): all curve views show the same one.
#pragma once
#include "PluginProcessor.h"
#include "ThemeDraw.h"
#include "Ui.h"
#include "sqn/curves.h"

namespace ui
{
class CurveView : public juce::Component, public juce::TooltipClient, private juce::Timer
{
public:
    CurveView (SqnProcessor&, sqn::curves::CurveSource&, sqn::SlotId);
    ~CurveView() override;
    void refresh();  // the document changed (values, formulas, settings): computed again at the next paint
    // The simple view's display: the curve and the live line only. No handles, no dragging, no slot number or formula wording;
    // `caption` names what is shown.
    void setReadOnly (const juce::String& caption, const juce::String& tooltip);
    bool isReadOnly() const { return readOnly; }
    juce::String captionText() const { return caption; }
    void retext() { repaint(); }
    void lookAndFeelChanged() override
    {
        syncLive();
        repaint();
    }
    void visibilityChanged() override { syncLive(); }
    // JUCE tells a component about its own visibility, not about its parents': whoever shows or hides a parent calls this.
    static void parentVisibilityChanged()
    {
        for (auto* v : allViews())
            v->syncLive();
    }
    void parentHierarchyChanged() override { syncLive(); }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

    // What the mouse does, callable without events (the mouse handlers call exactly these). A drag is one host gesture.
    bool startDrag (juce::Point<float>);  // false: no handle there, or the knob is driven by a macro
    void dragTo (juce::Point<float>);
    void endDrag();
    bool resetAt (juce::Point<float>);    // double-click: the knob goes back to its default

    // ---- Live markers. syncLive() starts or stops the timer (on screen and the setting is on). tickLive() is one timer step: reads the
    // snapshot, repaints only if something changed. applyLive() takes a state directly (tests).
    void syncLive();
    void tickLive();
    void applyLive (const sqn::LiveState&);
    struct Marker
    {
        float x = 0, y = 0;  // axis units on the curve: x in beats since the note-on (the head of the newest voice: minus the EKG scroll), y the REAL value
        juce::Point<float> pos;  // component coordinates
        float strength = 1.0f;   // 1 newest, then dimmer
        bool gate = true;
    };
    bool hasTimeMarkers() const;                // this role shows dots (Pitch, Amp, Gate, Note-Index)
    std::vector<Marker> markers();              // the dots now: the head of the trace first, then the other voices (empty when none or outside the curve)

    // ---- Live recording (EKG). The trace of the newest voice: points (seconds since note on, real value of this slot), oldest first.
    struct TracePoint
    {
        float t = 0, v = 0;
    };
    static constexpr int kTraceCap = 1024;           // fixed ring; at 60 Hz this is 17 s, more than the longest window (17 beats = 8.5 s)
    static constexpr double kTraceKeepMs = 2000.0;   // a finished trace stays this long (proposal, to be confirmed)
    int traceSize() const { return traceCount; }
    TracePoint tracePoint (int i) const;             // 0 = oldest kept
    bool traceEnded() const { return traceDone; }
    float traceEndBeats() const { return traceEndT * static_cast<float> (sqn::curves::kBpm / 60.0); }
    float traceScrollBeats() const;                  // how far the EKG window has moved to the right (0 until the head reaches the edge)
    uint32_t traceVoice() const { return traceId; }
    void setClockForTests (double ms) { clockMs = ms; }  // < 0: the real clock

    // While a live trace is drawn the preview (line, halo, ghost) is dimmed so the EKG line stands out (decision Maxx 22.12.2026; the
    // 25 % and 150 ms are proposals). The level fades with the UI timer; it goes back only when no trace is left (no flicker between notes).
    static constexpr float kPreviewDimmed = 0.25f;   // the opacity of the preview at full dimming
    static constexpr double kPreviewFadeMs = 150.0;
    void freezePreviewDimForTests (bool f) { dimFrozen = f; }  // tests that measure other live drawing (the dot's glow) without the dimmed preview
    float previewDim() const { return dimLevel; }    // 0 = normal, 1 = fully dimmed
    float previewOpacity() const { return 1.0f - (1.0f - kPreviewDimmed) * dimLevel; }

    // ---- The note-off marker of the preview (time curves only).
    bool hasNoteOffMarker() const { return hasTimeMarkers(); }
    float noteOffX() const;                          // component coordinates
    bool startHoldDrag (juce::Point<float>);         // false: not on the marker
    void holdDragTo (juce::Point<float>);
    void endHoldDrag();
    bool resetHoldAt (juce::Point<float>);           // double-click on the marker: 3 beats again
    bool isHoldDragging() const { return holdDrag; }
    static void setHold (float beats, bool store);   // all curve views; `store`: also into settings.xml
    juce::String tooltipForHold() const;
    float noteOffBeats() { return curve().holdBeats; }
    float liveGlow() const { return glowLevel; }  // 0..1, the whole-curve glow of Osc/Shaper/Filter
    bool liveRunning() const { return isTimerRunning(); }
    int liveTicks() const { return ticks; }

    // Tests: the computed curve (computes if dirty), where a handle is drawn, and what was done.
    const sqn::curves::Curve& curve();
    juce::Point<float> handlePosition (int handleIndex);  // component coordinates
    juce::Point<float> pointForAxis (float x, float y) const;
    juce::Rectangle<float> plotArea() const;
    int paintCount() const { return paints; }
    int computeCount() const { return computes; }
    bool isDragging() const { return dragKnob >= 0; }
    juce::String tooltipForHandle (int handleIndex);
    static constexpr float kHandleRadius = 5.0f;  // drawn
    static constexpr float kHitRadius = 8.0f;     // reaction area: 16 logical points across (the spec asks for 12)

private:
    void timerCallback() override { tickLive(); }
    void startTrace (uint32_t voiceId);
    void clearTrace();
    void addTracePoint (float t, float v);
    void stepDim();  // one fade step towards "trace shown" (1) or not (0); repaints while it moves
    float shapedValue (float raw) const;  // Gate: 0..1, Note-Index: whole numbers (what the engine uses), the others as they are
    double nowMs() const { return clockMs >= 0.0 ? clockMs : juce::Time::getMillisecondCounterHiRes(); }
    bool overHoldMarker (juce::Point<float>);
    juce::Colour traceColour() const;
    void paintNoteOff (juce::Graphics&, juce::Colour);
    void paintTrace (juce::Graphics&, bool stairs, float alpha);
    int slotIndex() const;
    static std::vector<CurveView*>& allViews();  // message thread: every curve view (a hold change refreshes them all)
    int handleAt (juce::Point<float>);
    void compute();
    juce::Colour lineColour() const;
    juce::Path pathFor (const std::array<float, sqn::curves::kPoints>& ys, bool stairs) const;
    SqnProcessor& proc;
    sqn::curves::CurveSource& source;
    sqn::SlotId id;
    sqn::curves::Curve cur;
    bool dirty = true;
    bool readOnly = false;
    juce::String caption, readOnlyTooltip;
    int paints = 0, computes = 0;
    int hoverKnob = -1, dragKnob = -1;
    sqn::curves::Curve dragAxes;
    std::optional<sqn::curves::Drag> handleDrag;  // set while dragKnob >= 0
    juce::Point<float> grabOffset;  // handle centre minus pointer at the moment of the grab
    FinePointer pointer;            // Shift: handles and the note-off marker move finely
    GlowCache glow;
    sqn::LiveState live;     // the last snapshot taken (message thread)
    std::array<TracePoint, kTraceCap> trace{};
    int traceHead = 0, traceCount = 0;  // ring: next write position, points kept
    uint32_t traceId = 0;               // the voice the trace follows (0 = none)
    bool traceDone = false;
    float traceEndT = 0.0f;             // seconds since note on at which the voice ended
    double traceDoneAtMs = 0.0, clockMs = -1.0;
    bool holdDrag = false, hoverHold = false;
    float holdDragAxis = 0.0f;          // the axis stands still during a marker drag
    float dimLevel = 0.0f;
    double dimAtMs = -1.0;
    bool dimFrozen = false;
    float glowLevel = 0.0f;  // from it: the loudest voice's level, 0 with no voice
    int ticks = 0;
};
}
