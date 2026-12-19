#include "PluginProcessor.h"

namespace
{
class SqnEditor : public juce::AudioProcessorEditor
{
public:
    explicit SqnEditor (SqnProcessor& p) : AudioProcessorEditor (p)
    {
        setResizable (true, true);
        setResizeLimits (800, 500, 4000, 3000);
        setSize (960, 600);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff15171c));
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (40.0f));
        g.drawText ("Sine Qua Non", getLocalBounds().withTrimmedBottom (60), juce::Justification::centred);
        g.setFont (juce::FontOptions (18.0f));
        g.setColour (juce::Colours::grey);
        g.drawText (juce::String ("Formel-Synthesizer  \xe2\x80\x93  v") + JucePlugin_VersionString,
                    getLocalBounds().withTrimmedTop (60), juce::Justification::centred);
    }
};
}

juce::AudioProcessorEditor* createSqnEditor (SqnProcessor& p) { return new SqnEditor (p); }
