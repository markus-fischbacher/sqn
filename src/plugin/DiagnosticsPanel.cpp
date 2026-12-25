#include "DiagnosticsPanel.h"

namespace ui
{
void WrappedToggle::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    constexpr float kBox = 16.0f;
    getLookAndFeel().drawTickBox (g, *this, 4.0f, (static_cast<float> (getHeight()) - kBox) * 0.5f, kBox, kBox, getToggleState(), isEnabled(), highlighted, down);
    g.setColour (col::text());
    g.setFont (uiFont (13.0f));
    g.drawFittedText (getButtonText(), getLocalBounds().withTrimmedLeft (28), juce::Justification::centredLeft, 3, 1.0f);
    if (hasKeyboardFocus (false))
    {
        g.setColour (col::accent());
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 3.0f, 1.0f);
    }
}

DiagnosticsPanel::DiagnosticsPanel (std::function<void()> save, std::function<void()> close)
    : onClose (std::move (close))
{
    setWantsKeyboardFocus (true);
    setFocusContainerType (FocusContainerType::keyboardFocusContainer);  // Tab stays inside the dialog
    view.setMultiLine (true, true);
    view.setReadOnly (true);
    view.setCaretVisible (false);
    view.setScrollbarsShown (true);
    patchBox.setToggleState (false, juce::dontSendNotification);
    patchBox.onClick = [this] { saveState = 0; retext(); };
    showBtn.onClick = [this] { showing = ! showing; retext(); };
    saveBtn.onClick = std::move (save);
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    showBtn.setEnabled (false);
    saveBtn.setEnabled (false);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &view, &patchBox, &result, &showBtn, &saveBtn, &closeBtn })
        addAndMakeVisible (c);
    retext();
    applyTheme();
}

void DiagnosticsPanel::setReports (const juce::String& withoutPatch, const juce::String& withPatch)
{
    reportPlain = withoutPatch;
    reportWithPatch = withPatch;
    ready = true;
    showBtn.setEnabled (true);
    saveBtn.setEnabled (true);
    retext();
}

void DiagnosticsPanel::say (bool saved)
{
    saveState = saved ? 1 : -1;
    retext();
    applyTheme();
}

void DiagnosticsPanel::retext()
{
    title.setText (tr (Text::diag_title), juce::dontSendNotification);
    setTitle (tr (Text::diag_title));
    patchBox.setButtonText (tr (Text::diag_include_patch));
    showBtn.setButtonText (tr (showing ? Text::diag_back : Text::diag_show));
    saveBtn.setButtonText (tr (Text::diag_save));
    closeBtn.setButtonText (tr (Text::app_settings_close));
    result.setText (saveState > 0 ? tr (Text::diag_saved) : saveState < 0 ? tr (Text::file_unwritable) : ready ? juce::String() : tr (Text::diag_collecting),
                    juce::dontSendNotification);
    fillView();
}

void DiagnosticsPanel::fillView()
{
    view.setTitle (tr (showing ? Text::diag_view_file : Text::diag_view_about));
    const auto font = showing ? mono (12.0f) : uiFont (13.0f);
    view.setFont (font);
    view.setText (showing ? report() : tr (Text::diag_intro), false);
    view.applyFontToAllText (font);
    view.applyColourToAllText (col::text());
    view.moveCaretToTop (false);
}

void DiagnosticsPanel::applyTheme()
{
    title.setFont (uiFont (18.0f, true));
    title.setColour (juce::Label::textColourId, col::accent());
    result.setFont (uiFont (12.0f));
    result.setColour (juce::Label::textColourId, saveState < 0 ? col::warn() : col::dim());
    fillView();
}

void DiagnosticsPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::bg().withAlpha (0.88f));
    g.setColour (col::panel());
    g.fillRoundedRectangle (card.toFloat(), theme().radiusNode);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (card.toFloat().reduced (0.5f), theme().radiusNode, theme().borderWidth);
}

void DiagnosticsPanel::resized()
{
    const auto all = getLocalBounds();
    const int margin = all.getWidth() < 900 ? 14 : 28;
    card = juce::Rectangle<int> (juce::jmin (640, all.getWidth() - 2 * margin), juce::jmin (480, all.getHeight() - 2 * margin)).withCentre (all.getCentre());
    auto r = card.reduced (16, 14);
    title.setBounds (r.removeFromTop (28));
    r.removeFromTop (4);
    auto bottom = r.removeFromBottom (30);
    closeBtn.setBounds (bottom.removeFromRight (100));
    bottom.removeFromRight (8);
    saveBtn.setBounds (bottom.removeFromRight (120));
    bottom.removeFromRight (8);
    showBtn.setBounds (bottom.removeFromRight (100));
    bottom.removeFromRight (8);
    result.setBounds (bottom);
    r.removeFromBottom (8);
    patchBox.setBounds (r.removeFromBottom (44));
    r.removeFromBottom (6);
    view.setBounds (r);
    view.moveCaretToTop (false);
}
}
