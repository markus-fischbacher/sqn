// SPDX-License-Identifier: AGPL-3.0-only
#include "AboutPanel.h"

#include "BinaryData.h"

namespace ui
{
namespace
{
constexpr int kIcon = 72, kPadX = 16, kPadY = 14, kGap = 10, kButton = 30;
}

AboutPanel::AboutPanel (std::function<juce::String()> versionLine, std::function<void()> close)
    : versionText (std::move (versionLine)), onClose (std::move (close)),
      icon (juce::ImageCache::getFromMemory (SqnFontData::sqn256_png, SqnFontData::sqn256_pngSize))
{
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);  // Tab stays inside the dialog
    body.setMultiLine (true, true);
    body.setReadOnly (true);
    body.setCaretVisible (false);
    body.setScrollbarsShown (true);
    body.setEscapeAndReturnKeysConsumed (false);  // Esc closes the dialog from here too
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &name, &subtitle, &version, &body, &closeBtn })
        addAndMakeVisible (c);
    retext();
}

void AboutPanel::retext()
{
    setTitle (tr (Text::app_about_title));
    name.setText ("Sine Qua Non", juce::dontSendNotification);
    name.setFont (uiFont (22.0f, true));
    name.setColour (juce::Label::textColourId, col::accent());
    subtitle.setText (tr (Text::header_subtitle), juce::dontSendNotification);
    subtitle.setFont (uiFont (14.0f));
    subtitle.setColour (juce::Label::textColourId, col::text());
    version.setText (versionText(), juce::dontSendNotification);
    version.setFont (uiFont (13.0f));
    version.setColour (juce::Label::textColourId, col::dim());
    closeBtn.setButtonText (tr (Text::app_settings_close));
    body.setTitle (tr (Text::app_about_title));
    body.setFont (uiFont (13.0f));
    body.setText (tr (Text::app_about_text), false);
    body.applyFontToAllText (uiFont (13.0f));
    body.applyColourToAllText (col::text());
    resized();
    repaint();
}

void AboutPanel::resized()
{
    const auto all = getLocalBounds();
    if (all.isEmpty())
        return;
    const int width = juce::jmin (560, all.getWidth() - 28);
    // As high as its text; only a window lower than any SQN allows would make the text scroll.
    body.setBounds (0, 0, width - 2 * kPadX, 10);  // lower than the text: getTextHeight is then the text's own height
    const int wanted = 2 * kPadY + kIcon + kGap + body.getTextHeight() + 12 + kGap + kButton;
    card = juce::Rectangle<int> (width, juce::jmin (wanted, all.getHeight() - 28)).withCentre (all.getCentre());
    auto r = card.reduced (kPadX, kPadY);
    auto head = r.removeFromTop (kIcon);
    iconArea = head.removeFromLeft (kIcon);
    head.removeFromLeft (14);
    name.setBounds (head.removeFromTop (30));
    subtitle.setBounds (head.removeFromTop (20));
    version.setBounds (head.removeFromTop (20));
    r.removeFromTop (kGap);
    closeBtn.setBounds (r.removeFromBottom (kButton).removeFromRight (100));
    r.removeFromBottom (kGap);
    body.setBounds (r);
    body.moveCaretToTop (false);
}

void AboutPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::bg().withAlpha (0.88f));
    g.setColour (col::panel());
    g.fillRoundedRectangle (card.toFloat(), theme().radiusNode);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (card.toFloat().reduced (0.5f), theme().radiusNode, theme().borderWidth);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    g.drawImage (icon, iconArea.toFloat());
}

// A read-only text field shows no focus of its own.
void AboutPanel::paintOverChildren (juce::Graphics& g)
{
    if (body.hasKeyboardFocus (true))
    {
        g.setColour (col::accent());
        g.drawRoundedRectangle (body.getBounds().toFloat().expanded (1.0f), theme().radiusControl, theme().borderWidth + 1.0f);
    }
}
}
