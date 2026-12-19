#include "PluginProcessor.h"

SqnProcessor::SqnProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void SqnProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    midi.clear();
    buffer.clear();
}

juce::AudioProcessorEditor* createSqnEditor (SqnProcessor&);
juce::AudioProcessorEditor* SqnProcessor::createEditor() { return createSqnEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SqnProcessor(); }
