// What a click on a canvas node opens beside it: the controls of that node, the very same ones as in the tabs (macro knob, slot row,
// morph node, pad, effect, sound settings). Nothing of its own but the frame, the size and the place.
#pragma once
#include "MorphPanel.h"
#include "SidePanels.h"
#include "SlotPanel.h"

namespace ui
{
class CanvasPopup : public juce::Component
{
public:
    struct Page : juce::Component
    {
        virtual int width() const = 0;
        virtual int heightFor (int width) = 0;
        virtual void refresh() = 0;
    };
    using ReportError = std::function<void (const sqn::CommandResult&)>;
    // slotRow: only for a slot; the slot list makes it (SlotList::makeGuest).
    CanvasPopup (SqnProcessor&, sqn::CanvasKind, uint32_t id, ReportError, MacroLearn&, std::unique_ptr<SlotRow> slotRow);
    ~CanvasPopup() override;

    void refresh();
    // Beside the node, so that the second click of a double-click reaches the node. Where nothing has the room the popup gets smaller
    // and scrolls; only in a view with less than kLeastHeight on every side does it lie over the node.
    void place (juce::Rectangle<int> node, juce::Rectangle<int> area);
    void resized() override { view.setBounds (getLocalBounds().reduced (kPadX, kPadY)); }
    void paint (juce::Graphics&) override;
    // The canvas under the popup must not move or zoom when the popup is scrolled to its end.
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override {}
    void mouseMagnify (const juce::MouseEvent&, float) override {}

    const sqn::CanvasKind kind;
    const uint32_t id;
    // The parts, for the tests; null where the node has none.
    ParamControl* macro = nullptr;
    EffectsPanel* effect = nullptr;
    SlotRow* slot = nullptr;
    KnobPanel* slotKnobs = nullptr;
    MorphPanel* morph = nullptr;
    SoundPanel* settings = nullptr;

private:
    static constexpr int kPadX = 6, kPadY = 5, kGap = 4, kLeastHeight = 120;
    void showFilterSettings();
    SqnProcessor& proc;
    std::unique_ptr<Page> page;
    juce::Viewport view;  // after `page`: it lets go of the page first
};
}
