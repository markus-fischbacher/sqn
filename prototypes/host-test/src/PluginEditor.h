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

// One parameter: name (follows runtime renames), slider with value text. The attachment sends
// begin/end gesture and value to the host, which is what Live's Configure mode listens for.
class ParamRow : public juce::Component
{
public:
    explicit ParamRow (HostTestParam& p) : param (p), attachment (p, slider)
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 20);
        addAndMakeVisible (name);
        addAndMakeVisible (slider);
        refreshName();
    }
    void refreshName()
    {
        const auto n = param.getName (64);
        if (n != name.getText()) name.setText (n, juce::dontSendNotification);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        name.setBounds (r.removeFromLeft (90));
        slider.setBounds (r);
    }

private:
    HostTestParam& param;
    juce::Label name;
    juce::Slider slider;
    juce::SliderParameterAttachment attachment;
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
    juce::Viewport sliderView;
    juce::Component sliderList;
    juce::OwnedArray<ParamRow> rows;
};
