// The "Morph" tab: the XY pad (drag the dot, x and y are host parameters) with its four targets, and the four morph nodes (position
// slider, inputs A and B, method). Everything goes through the command layer (SetParam, SetMorph, SetXy) with undo; a drag is one host
// gesture. Node setup: pick A and B and the node exists; clear one of them and it is removed.
#pragma once
#include "PluginProcessor.h"
#include "SidePanels.h"
#include "Ui.h"

namespace ui
{
class XyPad : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit XyPad (SqnProcessor&);
    void refresh();
    void setFromPoint (juce::Point<float>);  // component coordinates; y grows upwards in the value (top = 1)
    juce::Point<float> pointForValue (float x, float y) const;
    juce::Point<float> value() const { return { x, y }; }  // tests: where the dot is
    bool hasTargets = false;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;  // back to the middle

private:
    static constexpr float kDot = 7.0f;  // radius of the dot
    juce::Rectangle<float> field() const { return getLocalBounds().toFloat().reduced (6.0f); }
    SqnProcessor& proc;
    float x = 0.5f, y = 0.5f;
    bool dragging = false;
    FinePointer pointer;
};

class MorphPanel : public juce::Component
{
public:
    MorphPanel (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError, MacroLearn&);
    void refresh();
    void retext();
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    // For tests: the parts, and what picking an entry does. Source ids: 1 = nothing, 10 + slot index, 30 + morph node index.
    XyPad& pad() { return xyPad; }
    ParamControl* positionControl (int node) { return nodes[node]->pos.get(); }
    juce::ComboBox& sourceCombo (int node, bool b) { return b ? nodes[node]->b : nodes[node]->a; }
    juce::ComboBox& methodCombo (int node) { return nodes[node]->method; }
    juce::TextButton& removeButton (int node) { return nodes[node]->remove; }
    juce::ComboBox& cornerCombo (int i) { return corners[i]->combo; }
    juce::TextButton& clearCornersButton() { return clearCorners; }
    static constexpr int kPadOnly = 5;
    void setOnly (int part);  // the canvas: morph node 1 to 4, or kPadOnly for the pad with its corners. Once, for good.
    int preferredHeight() const { return only == 0 ? kPreferredHeight : only == kPadOnly ? 22 + 144 + 8 : 22 + ParamControl::kRowHeight + 28 + 8; }
    static constexpr int kPreferredHeight = 22 + 144 + 10 + 22 + 4 * (ParamControl::kRowHeight + 28 + 10) + 8;

private:
    struct NodeRow
    {
        std::unique_ptr<ParamControl> pos;
        NoWheelComboBox a, b, method;
        juce::TextButton remove { juce::CharPointer_UTF8 ("\xe2\x9c\x95") };
    };
    struct CornerRow
    {
        juce::Label label;
        NoWheelComboBox combo;
    };
    void build();
    void layoutNode (NodeRow&, juce::Rectangle<int>& below);
    void applyTheme();
    void fillSources (juce::ComboBox&, int nodeBelow);  // nodeBelow: -1 all nodes (the pad), else only nodes with a smaller number
    sqn::NodeInputDoc inputOf (int comboId) const;
    int idOf (const sqn::NodeInputDoc&) const;
    void commitNode (int n);
    void commitCorners();
    SqnProcessor& proc;
    std::function<void (const sqn::CommandResult&)> reportError;
    MacroLearn& learn;
    bool refreshing = false;
    int only = 0;
    std::string sourcesKey;
    XyPad xyPad;
    juce::Label xyTitle, cornersTitle, nodesTitle;
    juce::OwnedArray<CornerRow> corners;
    juce::TextButton clearCorners;
    juce::OwnedArray<NodeRow> nodes;
};
}
