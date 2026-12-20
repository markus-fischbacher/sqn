// The curve of one slot (SPEC-oberflaeche section 5): what it shows depends on the role (core/include/sqn/curves.h). Handles on the
// curve move pool knobs: a drag is one host gesture and one undo step, every change is an ordinary SetParam command.
//
// Data path: the curve is computed on the message thread from the document (sqn::curves::CurveSource, shared by all slots of the
// list), never by the audio thread. A change only marks the view dirty; the curve is computed when the view is painted, and JUCE
// paints a component only while it is on screen (shown, inside the viewport, window not minimised) and merges repaint requests into
// at most one frame per screen refresh (about 60 per second). So a hidden curve costs nothing: no timer, no computing, no drawing.
#pragma once
#include "PluginProcessor.h"
#include "ThemeDraw.h"
#include "Ui.h"
#include "sqn/curves.h"

namespace ui
{
class CurveView : public juce::Component, public juce::TooltipClient
{
public:
    CurveView (SqnProcessor&, sqn::curves::CurveSource&, sqn::SlotId);
    void refresh();  // the document changed (values, formulas, settings): computed again at the next paint
    void retext() { repaint(); }
    void lookAndFeelChanged() override { repaint(); }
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
    GlowCache glow;
};
}
