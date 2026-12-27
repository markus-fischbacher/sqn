// SPDX-License-Identifier: AGPL-3.0-only
// The short tour (docs/PLAN.md, "Die erste Minute"): a small card beside the part it talks about, and a frame around that part.
// Neither is modal: everything else stays usable, so the person can play while the tour is open. The card never takes the
// keyboard focus by itself. The editor decides where both go; this file only draws them.
#pragma once
#include "Ui.h"

#include <functional>

namespace ui
{
class TourCard : public juce::Component
{
public:
    static constexpr int kSteps = 4;  // preset, macro, dice, save
    static constexpr int kWidth = 320;
    TourCard (std::function<void()> next, std::function<void()> close);

    void setStep (int);
    int step() const { return current; }
    int heightFor (int width) const;
    juce::String announcement() const;  // what a screen reader says for this step
    void retext();

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override { retext(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    // For the tests.
    juce::TextButton& nextButton() { return nextBtn; }
    juce::TextButton& skipButton() { return skipBtn; }
    juce::Label& titleLabel() { return title; }
    juce::Label& bodyLabel() { return body; }

private:
    int bodyHeight (int width) const;
    int current = 0;
    juce::Label count, title, body;
    juce::TextButton skipBtn, nextBtn;
};

// The outline around the part a step talks about. Clicks go through it.
class TourFrame : public juce::Component
{
public:
    TourFrame() { setInterceptsMouseClicks (false, false); }
    void paint (juce::Graphics&) override;
};
}
