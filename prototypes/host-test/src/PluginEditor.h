#pragma once
#include "PluginProcessor.h"

// Multi-line editor that logs every key press that reaches it, then handles it as usual.
// The built-in right-click menu (cut/copy/paste/undo/redo/select all) stays enabled.
class LoggingTextEditor : public juce::TextEditor
{
public:
    std::function<void (const juce::KeyPress&)> onKey;
    bool keyPressed (const juce::KeyPress& k) override
    {
        if (onKey) onKey (k);
        return juce::TextEditor::keyPressed (k);
    }
};

class HostTestEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit HostTestEditor (HostTestProcessor&);
    ~HostTestEditor() override { stopTimer(); }
    void resized() override;

private:
    void timerCallback() override;
    juce::String buildStatus() const;

    HostTestProcessor& proc;
    juce::TextButton renameButton;
    juce::TextEditor status, keyLog;
    LoggingTextEditor formula;
    juce::Label formulaInfo, keyTitle;
    juce::StringArray keyLines;
    bool keyLogDirty = false;
};
