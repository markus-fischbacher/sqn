#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
std::atomic<int> nextInstanceId { 1 };
}

HostTestProcessor::HostTestProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      instanceId (nextInstanceId++)
{
    auto add = [this] (const juce::String& id, const juce::String& name)
    {
        auto* p = new HostTestParam (id, name);
        addParameter (p);
        params.push_back (p);
    };
    // Planned order of importance (PLAN.md): macros, XY, fixed, then the pool.
    for (int i = 1; i <= 8; ++i) add ("m" + juce::String (i), "Macro " + juce::String (i));
    add ("xy_x", "XY X");
    add ("xy_y", "XY Y");
    add ("master", "Master");
    add ("quant", "Quantize");
    add ("morph", "Morph");
    add ("key", "Key");
    add ("scale", "Scale");
    firstKnob = (int) params.size();
    for (int i = 1; i <= 64; ++i) add ("k" + juce::String (i), "k" + juce::String (i));
}

HostTestProcessor::~HostTestProcessor() { server.stop(); }

void HostTestProcessor::prepareToPlay (double rate, int block)
{
    sr = rate;
    transport.sampleRate = rate;
    transport.blockSize = block;
    startServer();
}

void HostTestProcessor::setKnobGroupRenamed (bool renamed)
{
    renamedFlag = renamed;
    for (int i = 0; i < renamedCount; ++i)
        kParam (i)->setDisplayName (renamed ? "Ratio " + juce::String (i + 1) : "k" + juce::String (i + 1));
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

void HostTestProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // --- transport: copy what the host reports ---
    auto& t = transport;
    t.blocks.fetch_add (1, std::memory_order_relaxed);
    t.blockSize = buffer.getNumSamples();
    if (auto* ph = getPlayHead())
    {
        t.playHeadPresent = true;
        if (auto pos = ph->getPosition())
        {
            t.positionPresent = true;
            auto bpm = pos->getBpm();           t.hasBpm = bpm.hasValue();          if (bpm) t.bpm = *bpm;
            auto ppq = pos->getPpqPosition();   t.hasPpq = ppq.hasValue();          if (ppq) t.ppq = *ppq;
            auto bs = pos->getPpqPositionOfLastBarStart(); t.hasBarStart = bs.hasValue(); if (bs) t.barStart = *bs;
            auto ts = pos->getTimeSignature();  t.hasTimeSig = ts.hasValue();
            if (ts) { t.sigNum = ts->numerator; t.sigDen = ts->denominator; }
            auto bc = pos->getBarCount();       t.hasBarCount = bc.hasValue();      if (bc) t.barCount = (long long) *bc;
            auto sm = pos->getTimeInSamples();  t.hasTimeSamples = sm.hasValue();   if (sm) t.timeSamples = (long long) *sm;
            t.playing = pos->getIsPlaying();
            t.recording = pos->getIsRecording();
            t.looping = pos->getIsLooping();
        }
        else
            t.positionPresent = false;
    }
    else
        t.playHeadPresent = false;

    // --- quiet sine: note-on starts, note-off releases ---
    const float amp = 0.1f * params[(size_t) 10]->get();  // "Master"
    const double relStep = 1.0 / (0.005 * sr);
    int pos = 0;
    const int n = buffer.getNumSamples();
    auto* l = buffer.getWritePointer (0);
    auto* r = buffer.getWritePointer (1);

    auto render = [&] (int end)
    {
        for (; pos < end; ++pos)
        {
            env = gate ? 1.0f : std::max (0.0f, env - (float) relStep);
            const float s = amp * env * std::sin ((float) (phaseTurns * 6.283185307179586));
            l[pos] = r[pos] = s;
            phaseTurns += freq / sr;
            phaseTurns -= std::floor (phaseTurns);
        }
    };
    for (const auto meta : midi)
    {
        render (meta.samplePosition);
        const auto m = meta.getMessage();
        if (m.isNoteOn())            { gate = true; freq = juce::MidiMessage::getMidiNoteInHertz (m.getNoteNumber()); }
        else if (m.isNoteOff())      gate = false;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) gate = false;
    }
    render (n);
}

juce::AudioProcessorEditor* HostTestProcessor::createEditor()
{
    startServer();
    return new HostTestEditor (*this);
}

void HostTestProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement xml ("HostTest");
    xml.setAttribute ("renamed", renamedFlag);
    for (auto* p : params)
        xml.setAttribute (p->paramID, (double) p->get());
    copyXmlToBinary (xml, dest);
}

void HostTestProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        for (auto* p : params)
            if (xml->hasAttribute (p->paramID))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) xml->getDoubleAttribute (p->paramID)));
        // Restore names without telling the host: this is the "reload" case. Whether the host
        // picks the names up on its own is exactly what the test shows.
        renamedFlag = xml->getBoolAttribute ("renamed");
        for (int i = 0; i < renamedCount; ++i)
            kParam (i)->setDisplayName (renamedFlag ? "Ratio " + juce::String (i + 1) : "k" + juce::String (i + 1));
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HostTestProcessor(); }
