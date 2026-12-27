// SPDX-License-Identifier: AGPL-3.0-only
// "About Sine Qua Non": icon, name, version, who holds the rights, licences, source, privacy and trademarks (docs/PLAN.md, legal
// review). An overlay inside the editor window, like the diagnostics dialog. The text can be selected (the source address).
#pragma once
#include "Ui.h"

#include <functional>

namespace ui
{
class AboutPanel : public juce::Component
{
public:
    AboutPanel (std::function<juce::String()> versionLine, std::function<void()> close);

    void retext();
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override { retext(); }
    void focusOfChildComponentChanged (FocusChangeType) override { repaint(); }
    void mouseDown (const juce::MouseEvent& e) override { if (! card.contains (e.getPosition()) && onClose) onClose(); }

    // For the tests.
    juce::Rectangle<int> cardBounds() const { return card; }
    juce::Rectangle<int> iconBounds() const { return iconArea; }
    const juce::Image& iconImage() const { return icon; }
    juce::Label& nameLabel() { return name; }
    juce::Label& subtitleLabel() { return subtitle; }
    juce::Label& versionLabel() { return version; }
    juce::TextEditor& textView() { return body; }
    juce::TextButton& closeButton() { return closeBtn; }

private:
    std::function<juce::String()> versionText;
    std::function<void()> onClose;
    juce::Rectangle<int> card, iconArea;
    juce::Image icon;
    juce::Label name, subtitle, version;
    juce::TextEditor body;  // read only
    juce::TextButton closeBtn;
};
}
