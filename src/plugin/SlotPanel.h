// The slot list: one row per slot, in slot order, top to bottom. Every edit is a Session command (through the processor).
#pragma once
#include "PluginProcessor.h"
#include "Ui.h"

namespace ui
{
// Formula field. Cmd/Ctrl+Z and Shift+Cmd+Z (Ctrl+Y) go to the patch history, not to the field's own undo.
// Errors are marked by a red underline on the character range (overlay, the text itself is not touched).
class FormulaEditor : public juce::TextEditor
{
public:
    FormulaEditor();
    std::function<bool (const juce::KeyPress&)> onShortcut;
    std::function<void()> onTouched;  // a key reached the field: the text may change (the text-change callback itself comes one message later)
    void setErrorRange (juce::Range<int> r);
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;
    juce::String getTooltip() override;  // short help for the function, input or constant under the mouse
    void lookAndFeelChanged() override;

private:
    void applyTheme();
    struct Overlay : juce::Component
    {
        explicit Overlay (FormulaEditor& e) : owner (e) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        FormulaEditor& owner;
    } overlay { *this };
    juce::Range<int> errorRange;
};

class SlotRow : public juce::Component, private juce::Timer
{
public:
    SlotRow (SqnProcessor&, sqn::SlotId, std::function<void (const sqn::CommandResult&)> reportError,
             std::function<void (const sqn::Diagnostic&)> showHelp, std::function<bool (const juce::KeyPress&)> shortcut);
    ~SlotRow() override { flush(); }

    sqn::SlotId id() const { return id_; }
    void refresh();  // from the document and the compile status
    void flush();    // commit a formula edit that is still waiting for its pause
    FormulaEditor& formulaField() { return formula; }
    juce::String errorText() const { return errorLabel.getText(); }
    std::string helpFile() const { return hasError ? sqn::helpPageFile (shownError) : std::string(); }  // tests: the page behind the "Hilfe" button
    bool helpVisible() const { return help.isVisible(); }
    void resized() override;
    void paint (juce::Graphics&) override;
    void lookAndFeelChanged() override { applyTheme(); }
    static constexpr int kHeight = 148;

private:
    void applyTheme();
    void timerCallback() override { flush(); }
    void run (const sqn::Command&);

    SqnProcessor& proc;
    sqn::SlotId id_;
    std::function<void (const sqn::CommandResult&)> reportError;
    std::function<void (const sqn::Diagnostic&)> showHelp;
    bool refreshing = false, pending = false;
    sqn::Diagnostic shownError;
    bool hasError = false;

    juce::Label index;
    juce::ComboBox role, pitch, oversample;
    juce::TextEditor name;
    juce::TextButton up { juce::CharPointer_UTF8 ("\xe2\x96\xb2") }, down { juce::CharPointer_UTF8 ("\xe2\x96\xbc") },
        remove { juce::CharPointer_UTF8 ("\xe2\x9c\x95") }, help;
    FormulaEditor formula;
    juce::ToggleButton adaa;
    juce::Label pitchLabel, osLabel, errorLabel;
};

class SlotList : public juce::Component
{
public:
    SlotList (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError, std::function<void (const sqn::Diagnostic&)> showHelp,
              std::function<bool (const juce::KeyPress&)> shortcut);
    void refresh();
    void flush();
    int rowCount() const { return rows.size(); }
    SlotRow* row (int i) { return rows[i]; }
    void resized() override;
    int preferredHeight() const;

private:
    SqnProcessor& proc;
    std::function<void (const sqn::CommandResult&)> reportError;
    std::function<void (const sqn::Diagnostic&)> showHelp;
    std::function<bool (const juce::KeyPress&)> shortcut;
    juce::OwnedArray<SlotRow> rows;
    juce::TextButton add;
};
}
