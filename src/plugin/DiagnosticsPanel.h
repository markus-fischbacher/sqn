// "Save diagnostics": the dialog, an overlay inside the editor window (like the audio settings). It says what the file holds, shows
// the text and hands it on to be saved. Nothing is sent and nothing is written before the person picks a place
// (docs/PLAN.md, "Fehlerberichte"). The editor collects the text (PluginEditorDiagnostics.cpp).
#pragma once
#include "Ui.h"

#include <functional>

namespace ui
{
// A tick box whose text is in the theme's font and may take several lines (JUCE's own takes the system's font).
class WrappedToggle : public juce::ToggleButton
{
public:
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

class DiagnosticsPanel : public juce::Component
{
public:
    DiagnosticsPanel (std::function<void()> save, std::function<void()> close);

    // The collected text, without and with the current patch. Until this is called, "show" and "save" are off.
    // Both are fixed from here on, so what is saved is what was shown.
    void setReports (const juce::String& withoutPatch, const juce::String& withPatch);
    juce::String report() const { return patchBox.getToggleState() ? reportWithPatch : reportPlain; }
    // The line under the buttons: how saving went.
    void say (bool saved);

    void retext();
    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    void mouseDown (const juce::MouseEvent& e) override { if (! card.contains (e.getPosition()) && onClose) onClose(); }
    juce::Rectangle<int> cardBounds() const { return card; }

    // For the tests.
    juce::ToggleButton& patchToggle() { return patchBox; }
    juce::TextButton& showButton() { return showBtn; }
    juce::TextButton& saveButton() { return saveBtn; }
    juce::TextButton& closeButton() { return closeBtn; }
    juce::TextEditor& textView() { return view; }
    juce::String resultText() const { return result.getText(); }
    bool showingReport() const { return showing; }

private:
    void applyTheme();
    void fillView();

    std::function<void()> onClose;
    juce::Rectangle<int> card;
    juce::Label title, result;
    juce::TextEditor view;  // read only: what is in the file, or the file's text
    WrappedToggle patchBox;
    juce::TextButton showBtn, saveBtn, closeBtn;
    juce::String reportPlain, reportWithPatch;
    bool showing = false, ready = false;
    int saveState = 0;  // 0 nothing yet, 1 saved, -1 not written
};
}
