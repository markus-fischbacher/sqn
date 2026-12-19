#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class SqnProcessor;
juce::AudioProcessorEditor* createSqnEditor (SqnProcessor&);

// Scaffold: MIDI in, stereo out, silence. No network, no telemetry.
class SqnProcessor : public juce::AudioProcessor
{
public:
    SqnProcessor();

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }  // some hosts dislike zero programs
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // Latency is fixed at 0 (default); nothing to report.
private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SqnProcessor)
};
