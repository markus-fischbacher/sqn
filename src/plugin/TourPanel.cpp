// SPDX-License-Identifier: AGPL-3.0-only
#include "TourPanel.h"

namespace ui
{
namespace
{
constexpr int kPadX = 14, kPadY = 12, kCountH = 16, kTitleH = 24, kGap = 8, kButtonH = 28;
constexpr Text kTitles[TourCard::kSteps] = { Text::tour_preset_title, Text::tour_macro_title, Text::tour_dice_title, Text::tour_save_title };
constexpr Text kBodies[TourCard::kSteps] = { Text::tour_preset_body, Text::tour_macro_body, Text::tour_dice_body, Text::tour_save_body };
}

TourCard::TourCard (std::function<void()> next, std::function<void()> close)
{
    nextBtn.onClick = std::move (next);
    skipBtn.onClick = std::move (close);
    body.setJustificationType (juce::Justification::topLeft);
    body.setMinimumHorizontalScale (1.0f);
    for (auto* l : { &count, &title, &body })
    {
        l->setBorderSize (juce::BorderSize<int> (0));
        l->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (*l);
    }
    // A click must not move the keyboard focus (in a DAW the keys may belong to the host); Tab and a screen reader reach both.
    setMouseClickGrabsKeyboardFocus (false);
    for (auto* b : { &skipBtn, &nextBtn })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (*b);
    }
    setExplicitFocusOrder (1);  // first in the Tab order while it is open
    retext();
}

void TourCard::setStep (int s)
{
    current = juce::jlimit (0, kSteps - 1, s);
    retext();
}

void TourCard::retext()
{
    count.setText (tr (Text::tour_count, { { "n", juce::String (current + 1) }, { "total", juce::String (kSteps) } }), juce::dontSendNotification);
    count.setFont (uiFont (12.0f));
    count.setColour (juce::Label::textColourId, col::dim());
    title.setText (tr (kTitles[current]), juce::dontSendNotification);
    title.setFont (uiFont (16.0f, true));
    title.setColour (juce::Label::textColourId, col::accent());
    body.setText (tr (kBodies[current]), juce::dontSendNotification);
    body.setFont (uiFont (13.0f));
    body.setColour (juce::Label::textColourId, col::text());
    skipBtn.setButtonText (tr (Text::tour_skip));
    nextBtn.setButtonText (tr (current + 1 == kSteps ? Text::tour_done : Text::tour_next));
    skipBtn.setVisible (current + 1 < kSteps);  // on the last step "Done" says the same
    setTitle (tr (Text::tour_menu));
    setDescription (announcement());
    resized();
    repaint();
}

juce::String TourCard::announcement() const
{
    return count.getText() + ". " + title.getText() + ". " + body.getText();
}

int TourCard::bodyHeight (int width) const
{
    juce::AttributedString text;
    text.append (body.getText(), body.getFont(), col::text());
    juce::TextLayout layout;
    layout.createLayout (text, static_cast<float> (width - 2 * kPadX));
    return juce::roundToInt (std::ceil (layout.getHeight())) + 4;
}

int TourCard::heightFor (int width) const { return 2 * kPadY + kCountH + kTitleH + kGap / 2 + bodyHeight (width) + kGap + kButtonH; }

void TourCard::resized()
{
    auto r = getLocalBounds().reduced (kPadX, kPadY);
    count.setBounds (r.removeFromTop (kCountH));
    title.setBounds (r.removeFromTop (kTitleH));
    r.removeFromTop (kGap / 2);
    auto buttons = r.removeFromBottom (kButtonH);
    nextBtn.setBounds (buttons.removeFromRight (100));
    skipBtn.setBounds (buttons.removeFromLeft (130));
    r.removeFromBottom (kGap);
    body.setBounds (r);
}

void TourCard::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (col::panel());
    g.fillRoundedRectangle (r, theme().radiusNode);
    g.setColour (col::accent());
    g.drawRoundedRectangle (r.reduced (0.5f * theme().borderWidth), theme().radiusNode, theme().borderWidth);
}

std::unique_ptr<juce::AccessibilityHandler> TourCard::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::group);
}

void TourFrame::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (col::accent());
    g.drawRoundedRectangle (r, theme().radiusControl, theme().borderWidth + 1.0f);
}
}
