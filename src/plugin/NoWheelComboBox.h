// A combo box that ignores the mouse wheel. juce::ComboBox changes its selection on a wheel step, so scrolling a long list
// with the mouse over a role, pitch-source or oversampling box would silently change the patch. Sliders switch the wheel
// off with setScrollWheelEnabled(false); ComboBox has no such switch. juce::Component::mouseWheelMove hands the event to
// the parent, so the surrounding viewport still scrolls.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
class NoWheelComboBox : public juce::ComboBox
{
public:
    using juce::ComboBox::ComboBox;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { juce::Component::mouseWheelMove (e, w); }
};
}  // namespace ui
