#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "EchoServer.h"

// Parameter whose display name can change at runtime (rename test).
class HostTestParam : public juce::AudioParameterFloat
{
public:
    HostTestParam (const juce::String& id, const juce::String& initialName)
        : juce::AudioParameterFloat (juce::ParameterID { id, 1 }, initialName,
                                     juce::NormalisableRange<float> (0.0f, 1.0f), 0.5f),
          displayName (initialName) {}

    juce::String getName (int maxLen) const override
    {
        const juce::SpinLock::ScopedLockType l (lock);
        return displayName.substring (0, maxLen);
    }
    void setDisplayName (const juce::String& n)
    {
        const juce::SpinLock::ScopedLockType l (lock);
        displayName = n;
    }

private:
    mutable juce::SpinLock lock;  // names are read on host/message threads, never on audio
    juce::String displayName;
};

// What the host told us through the play head, written by the audio thread (atomics only).
struct TransportSnapshot
{
    std::atomic<bool> playHeadPresent { false }, positionPresent { false };
    std::atomic<bool> hasBpm { false }, hasPpq { false }, hasBarStart { false },
                      hasTimeSig { false }, hasBarCount { false }, hasTimeSamples { false };
    std::atomic<bool> playing { false }, recording { false }, looping { false };
    std::atomic<double> bpm { 0 }, ppq { 0 }, barStart { 0 };
    std::atomic<int> sigNum { 0 }, sigDen { 0 };
    std::atomic<long long> barCount { 0 }, timeSamples { 0 };
    std::atomic<long long> blocks { 0 };
    std::atomic<int> blockSize { 0 };
    std::atomic<double> sampleRate { 0 };
};

class HostTestProcessor : public juce::AudioProcessor
{
public:
    HostTestProcessor();
    ~HostTestProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "SQN Host Test"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Message thread only.
    void setKnobGroupRenamed (bool renamed);
    bool isKnobGroupRenamed() const { return renamedFlag; }
    static constexpr int renamedCount = 16;  // k1..k16 are renamed

    std::vector<HostTestParam*> params;  // planned order: m1-8, xy, fixed, k1-64
    TransportSnapshot transport;
    EchoServer server;
    int instanceId = 0;

    void startServer() { server.start(); }  // not from the constructor: scans must not open ports

private:
    bool renamedFlag = false;
    HostTestParam* kParam (int i) const { return params[(size_t) (firstKnob + i)]; }
    int firstKnob = 0;

    // voice: one sine, last-note priority. No allocation on the audio thread.
    double phaseTurns = 0, freq = 440, sr = 44100;
    float env = 0;
    bool gate = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HostTestProcessor)
};
