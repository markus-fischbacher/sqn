#include "PluginProcessor.h"

#include <cmath>

#include "sqn/ui_logic.h"

// ---------------------------------------------------------------- host parameter

namespace
{
float initialNorm (const sqn::HostParamSpec& s)
{
    if (s.kind == sqn::HostParamKind::Fixed)
        return sqn::settingToNorm (static_cast<sqn::Setting> (s.index), sqn::settingInfo (static_cast<sqn::Setting> (s.index)).def);
    return s.kind == sqn::HostParamKind::Xy ? 0.5f : 0.0f;
}
}

SqnParam::SqnParam (const sqn::HostParamSpec& s)
    : juce::AudioParameterFloat (juce::ParameterID { s.id, s.version }, s.defaultName,
                                 juce::NormalisableRange<float> (0.0f, 1.0f), initialNorm (s)),
      spec (s),
      displayName (s.defaultName)
{
    if (s.kind == sqn::HostParamKind::Fixed)
    {
        const auto setting = static_cast<sqn::Setting> (s.index);
        const auto& si = sqn::settingInfo (setting);
        rangeMin = static_cast<float> (si.min);
        rangeMax = static_cast<float> (si.max);
        defaultNorm = sqn::settingToNorm (setting, si.def);
    }
    else if (s.kind == sqn::HostParamKind::Xy)
        defaultNorm = 0.5f;
}

juce::String SqnParam::getName (int maxLen) const
{
    const juce::SpinLock::ScopedLockType l (nameLock);
    return displayName.substring (0, maxLen);
}

bool SqnParam::setDisplayName (const juce::String& n)
{
    const juce::SpinLock::ScopedLockType l (nameLock);
    if (displayName == n)
        return false;
    displayName = n;
    return true;
}

juce::String SqnParam::getText (float norm, int maxLen) const
{
    return juce::String (realFromNorm (norm), 3).substring (0, maxLen > 0 ? maxLen : 32);
}

float SqnParam::getValueForText (const juce::String& text) const
{
    return normFromReal (static_cast<float> (text.getDoubleValue()));
}

// ---------------------------------------------------------------- processor

SqnProcessor::SqnProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    // Order and IDs: sqn/host_params.h (frozen). The host sees them in this order.
    for (const auto& spec : sqn::hostParamSpecs())
    {
        auto* p = new SqnParam (spec);
        addParameter (p);
        params_.push_back (p);
        lastHostNorm_.push_back (p->get());
    }

    events_.reserve (4096);
    synth_.attachExchange (&exchange_);
    session_.setSynth (&synth_);
    session_.load (sqn::initDocument());  // "Sofort Ton": a new instance plays at once (a saved state replaces it)
    session_.addListener (this);
    syncHostFromDocument (true);
    for (auto* p : params_)
        lastNorm_.push_back (p->get());
    startTimerHz (30);
}

SqnProcessor::~SqnProcessor()
{
    stopTimer();
    session_.removeListener (this);
    session_.setSynth (nullptr);
    exchange_.collectGarbage();
}

void SqnProcessor::prepareToPlay (double sampleRate, int)
{
    synth_.prepare (sampleRate);
}

void SqnProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // Host automation straight into the Synth (atomics, no lock, no allocation, no recompile). Taken over by the
    // Synth at the start of its process() call, so automation is block-quantised like everything the host sends us.
    for (size_t i = 0; i < params_.size(); ++i)
    {
        auto& p = *params_[i];
        const float norm = p.get();
        if (juce::exactlyEqual (norm, lastNorm_[i]))
            continue;
        lastNorm_[i] = norm;
        const float v = p.realFromNorm (norm);
        switch (p.spec.kind)
        {
            case sqn::HostParamKind::Macro: synth_.setMacro (p.spec.index, v); break;
            case sqn::HostParamKind::Knob: synth_.setKnob (p.spec.index, v); break;
            case sqn::HostParamKind::Fixed:
                if (p.spec.index == static_cast<int> (sqn::Setting::MasterGainDb))
                    synth_.setMasterGainDb (v);
                else if (p.spec.index == static_cast<int> (sqn::Setting::GlideTime))
                    synth_.setGlideTime (v);
                break;
            case sqn::HostParamKind::Xy: break;
        }
    }

    events_.clear();
    for (const auto meta : midi)
    {
        if (events_.size() == events_.capacity())
            break;  // never grow on the audio thread
        const auto m = meta.getMessage();
        sqn::MidiEvent e;
        e.offset = meta.samplePosition;
        if (m.isNoteOn())
        {
            e.type = sqn::MidiEvent::Type::NoteOn;
            e.note = m.getNoteNumber();
            e.value = m.getFloatVelocity();
        }
        else if (m.isNoteOff())
        {
            e.type = sqn::MidiEvent::Type::NoteOff;
            e.note = m.getNoteNumber();
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            e.type = sqn::MidiEvent::Type::AllNotesOff;
        else if (m.isPitchWheel())
        {
            e.type = sqn::MidiEvent::Type::PitchBend;
            e.value = static_cast<float> (m.getPitchWheelValue() - 8192) / 8192.0f;
        }
        else
            continue;
        events_.push_back (e);
    }
    midi.clear();

    sqn::HostInfo host;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) { host.tempoKnown = true; host.bpm = *bpm; }
            if (auto ppq = pos->getPpqPosition()) { host.positionKnown = true; host.beatPosition = *ppq; }
            host.playing = pos->getIsPlaying();  // the host's "recording" flag is never used (Live and Logic never report it)
            if (auto ts = pos->getTimeSignature())
                host.beatsPerBar = ts->denominator > 0 ? 4.0 * ts->numerator / ts->denominator : 0.0;
        }

    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() >= 2)
        synth_.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, &host, events_.data(), static_cast<int> (events_.size()));
    else
        buffer.clear();

    float peak = 0.0f;  // meter: no locks, no allocation
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, n));
    if (peak > peak_.load (std::memory_order_relaxed))
        peak_.store (peak, std::memory_order_relaxed);
    if (peak >= 0.999f)
        clip_.store (true, std::memory_order_relaxed);
}

// ---------------------------------------------------------------- document <-> host parameters (message thread)

float SqnProcessor::documentNorm (const SqnParam& p) const
{
    const auto& d = session_.document();
    const auto i = static_cast<size_t> (p.spec.index);
    switch (p.spec.kind)
    {
        case sqn::HostParamKind::Macro: return sqn::paramToNorm (d.macros[i], d.macros[i].value);
        case sqn::HostParamKind::Knob: return sqn::paramToNorm (d.knobs[i], d.knobs[i].value);
        case sqn::HostParamKind::Fixed: return sqn::settingToNorm (static_cast<sqn::Setting> (p.spec.index), d.setting (static_cast<sqn::Setting> (p.spec.index)));
        case sqn::HostParamKind::Xy: break;
    }
    return p.get();
}

void SqnProcessor::setHostValue (SqnParam& p, float norm)
{
    if (editDepth_ > 0)
    {
        if (! p.gestureOpen)
        {
            p.beginChangeGesture();
            p.gestureOpen = true;
            openGestures_.push_back (&p);
        }
        p.setValueNotifyingHost (norm);
    }
    else
    {
        p.beginChangeGesture();
        p.setValueNotifyingHost (norm);
        p.endChangeGesture();
    }
}

// Names, ranges and defaults always follow the document; values only if `values` (not for changes that came from the host).
void SqnProcessor::syncHostFromDocument (bool values)
{
    const auto& d = session_.document();
    bool infoChanged = false;
    for (size_t pi = 0; pi < params_.size(); ++pi)
    {
        auto* p = params_[pi];
        if (p->spec.kind == sqn::HostParamKind::Macro || p->spec.kind == sqn::HostParamKind::Knob)
        {
            const bool macro = p->spec.kind == sqn::HostParamKind::Macro;
            const sqn::ParamDoc& pd = macro ? d.macros[static_cast<size_t> (p->spec.index)] : d.knobs[static_cast<size_t> (p->spec.index)];
            infoChanged |= p->setDisplayName (pd.name.empty() ? juce::String (p->spec.defaultName) : juce::String::fromUTF8 (pd.name.c_str()));
            const float defNorm = sqn::paramToNorm (pd, pd.def);
            infoChanged |= ! juce::exactlyEqual (p->rangeMin.load(), pd.min) || ! juce::exactlyEqual (p->rangeMax.load(), pd.max) || ! juce::exactlyEqual (p->defaultNorm.load(), defNorm);
            p->rangeMin = pd.min;
            p->rangeMax = pd.max;
            p->defaultNorm = defNorm;
        }
        if (values && p->spec.kind != sqn::HostParamKind::Xy)
        {
            const float norm = documentNorm (*p);
            if (std::abs (p->get() - norm) > 1.0e-6f)
                setHostValue (*p, norm);
            lastHostNorm_[pi] = p->get();  // our own write is not a host move
        }
    }
    if (infoChanged)
        updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

void SqnProcessor::documentChanged (const sqn::ChangeInfo& info)
{
    if ((info.mask & (sqn::ChangeKnobs | sqn::ChangeMacros | sqn::ChangeSettings)) != 0)
        syncHostFromDocument (info.cause != sqn::Cause::Host);
}

void SqnProcessor::beginEdit()
{
    ++editDepth_;
    session_.beginGesture();
}

void SqnProcessor::endEdit()
{
    if (editDepth_ == 0)
        return;
    session_.endGesture();
    if (--editDepth_ == 0)
    {
        for (auto* p : openGestures_)
        {
            p->endChangeGesture();
            p->gestureOpen = false;
        }
        openGestures_.clear();
    }
}

// Host-moved values (automation, the host's own parameter UI) become document values. Not undoable, see
// Session::executeFromHost. Polling is on purpose: it needs no cross-thread queue, and 75 reads at 30 Hz cost nothing.
void SqnProcessor::timerCallback() { pollHostParams(); }

void SqnProcessor::pollHostParams()
{
    for (size_t pi = 0; pi < params_.size(); ++pi)
    {
        auto* p = params_[pi];
        if (p->spec.kind == sqn::HostParamKind::Xy || p->gestureOpen)
            continue;
        const float hostNorm = p->get();
        // Only a host move is acted on. The document may snap or clamp what it takes over (ranges, integer settings), so
        // "host != document" can stay true for good; comparing with the last host value ends that for every parameter.
        if (juce::exactlyEqual (hostNorm, lastHostNorm_[pi]))
            continue;
        lastHostNorm_[pi] = hostNorm;
        if (std::abs (hostNorm - documentNorm (*p)) <= 1.0e-6f)
            continue;
        const auto& d = session_.document();
        const auto i = static_cast<size_t> (p->spec.index);
        switch (p->spec.kind)
        {
            case sqn::HostParamKind::Macro: session_.executeFromHost (sqn::SetParam { sqn::ParamKind::Macro, p->spec.index, sqn::paramFromNorm (d.macros[i], hostNorm) }); break;
            case sqn::HostParamKind::Knob: session_.executeFromHost (sqn::SetParam { sqn::ParamKind::Knob, p->spec.index, sqn::paramFromNorm (d.knobs[i], hostNorm) }); break;
            case sqn::HostParamKind::Fixed:
            {
                const auto s = static_cast<sqn::Setting> (p->spec.index);
                session_.executeFromHost (sqn::SetSetting { s, sqn::settingFromNorm (s, hostNorm) });
                break;
            }
            case sqn::HostParamKind::Xy: break;
        }
    }
}

void SqnProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    // Hosts call this on the message thread (the Session is message-thread state); the bytes are the file as is.
    const std::string bytes = session_.save();
    dest.replaceAll (bytes.data(), bytes.size());
}

void SqnProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size <= 0)
        return;  // new instance without state: keep the default patch
    const std::string bytes (static_cast<const char*> (data), static_cast<size_t> (size));
    // A bad state keeps the current patch, and the Session keeps the raw bytes so getStateInformation hands them back
    // unchanged until the user edits (a project from a newer SQN is not overwritten by an older one).
    auto load = [this, &bytes]
    {
        const auto r = session_.loadFromBytes (bytes);
        if (! r.ok && ! r.errors.empty())
            DBG ("SQN: state not loaded: " << r.errors[0].code << " " << r.errors[0].message);
    };
    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
        load();
    else
        juce::MessageManager::getInstance()->callFunctionOnMessageThread ([] (void* f) -> void* { (*static_cast<decltype (load)*> (f)) (); return nullptr; }, &load);
}

juce::AudioProcessorEditor* SqnProcessor::createEditor() { return createSqnEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SqnProcessor(); }
