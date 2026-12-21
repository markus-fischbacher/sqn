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
    void refresh();  // the document changed (values, formulas, settings): computed again at the next paint
    void retext() { repaint(); }
    void lookAndFeelChanged() override
    {
        syncLive();
        repaint();
    }
    void visibilityChanged() override { syncLive(); }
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
        float x = 0, y = 0;  // axis units on the curve
        juce::Point<float> pos;  // component coordinates
        float strength = 1.0f;   // 1 newest, then dimmer
        bool gate = true;
    };
    bool hasTimeMarkers() const;                // this role shows dots (Pitch, Amp, Gate, Note-Index)
    std::vector<Marker> markers();              // the dots now (empty when none or outside the curve)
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
    // Position on the curve's x axis (beats at the example tempo): held notes stand still at the end of the held part, a released note
    // is in the release part, `back` seconds earlier (the trail).
    float xFor (const sqn::LiveVoice&, float back) const;
    float curveYAt (float x) const;
    int slotIndex() const;
    int handleAt (juce::Point<float>);
    void compute();
    juce::Colour lineColour() const;
    juce::Path pathFor (const std::array<float, sqn::curves::kPoints>& ys, bool stairs) const;
    SqnProcessor& proc;
    sqn::curves::CurveSource& source;
    sqn::SlotId id;
    sqn::curves::Curve cur;
    bool dirty = true;
    int paints = 0, computes = 0;
    int hoverKnob = -1, dragKnob = -1;
    sqn::curves::Curve dragAxes;
    juce::Point<float> grabOffset;  // handle centre minus pointer at the moment of the grab
    GlowCache glow;
    sqn::LiveState live;     // the last snapshot taken (message thread)
    float glowLevel = 0.0f;  // from it: the loudest voice's level, 0 with no voice
    int ticks = 0;
};
}
