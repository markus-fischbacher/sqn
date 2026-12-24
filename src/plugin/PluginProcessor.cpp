#include "PluginProcessor.h"

#include <algorithm>
#include <cmath>

#include "Ui.h"
#include "UserSettings.h"
#include "sqn/ui_logic.h"

// ---------------------------------------------------------------- host parameter

namespace
{
// The document field behind a Macro, Knob, Morph or Xy host parameter (all of them are a ParamDoc); null for a fixed parameter.
const sqn::ParamDoc* docParam (const sqn::Document& d, const sqn::HostParamSpec& s)
{
    const auto i = static_cast<size_t> (s.index);
    switch (s.kind)
    {
        case sqn::HostParamKind::Macro: return &d.macros[i];
        case sqn::HostParamKind::Knob: return &d.knobs[i];
        case sqn::HostParamKind::Morph: return &d.morphs[i].pos;
        case sqn::HostParamKind::Xy: return i == 0 ? &d.xy.x : &d.xy.y;
        case sqn::HostParamKind::Fixed:
        case sqn::HostParamKind::SlotOn:
        case sqn::HostParamKind::Effect: break;
    }
    return nullptr;
}

sqn::ParamKind paramKindOf (const sqn::HostParamSpec& s)
{
    switch (s.kind)
    {
        case sqn::HostParamKind::Macro: return sqn::ParamKind::Macro;
        case sqn::HostParamKind::Morph: return sqn::ParamKind::Morph;
        case sqn::HostParamKind::Xy: return s.index == 0 ? sqn::ParamKind::XyX : sqn::ParamKind::XyY;
        case sqn::HostParamKind::Knob:
        case sqn::HostParamKind::Fixed:
        case sqn::HostParamKind::SlotOn:
        case sqn::HostParamKind::Effect: break;
    }
    return sqn::ParamKind::Knob;
}

float initialNorm (const sqn::HostParamSpec& s)
{
    if (s.kind == sqn::HostParamKind::Fixed || s.kind == sqn::HostParamKind::Effect)
        return sqn::settingToNorm (static_cast<sqn::Setting> (s.index), sqn::settingInfo (static_cast<sqn::Setting> (s.index)).def);
    if (s.kind == sqn::HostParamKind::SlotOn)
        return 1.0f;  // on
    return s.kind == sqn::HostParamKind::Xy ? 0.5f : 0.0f;
}
}

SqnParam::SqnParam (const sqn::HostParamSpec& s)
    : juce::AudioParameterFloat (juce::ParameterID { s.id, s.version }, s.defaultName,
                                 juce::NormalisableRange<float> (0.0f, 1.0f), initialNorm (s)),
      spec (s),
      displayName (s.defaultName)
{
    if (s.kind == sqn::HostParamKind::Fixed || s.kind == sqn::HostParamKind::Effect)
    {
        const auto setting = static_cast<sqn::Setting> (s.index);
        const auto& si = sqn::settingInfo (setting);
        rangeMin = static_cast<float> (si.min);
        rangeMax = static_cast<float> (si.max);
        defaultNorm = sqn::settingToNorm (setting, si.def);
    }
    else if (s.kind == sqn::HostParamKind::SlotOn)
        defaultNorm = 1.0f;
    else if (s.kind == sqn::HostParamKind::Xy)
        defaultNorm = 0.5f;  // morph positions default to 0 (the member's own default)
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

int SqnParam::getNumSteps() const
{
    if (spec.kind == sqn::HostParamKind::SlotOn)
        return 2;
    if (spec.kind == sqn::HostParamKind::Effect)
    {
        const auto& si = sqn::settingInfo (static_cast<sqn::Setting> (spec.index));
        if (si.integer)
            return static_cast<int> (si.max - si.min) + 1;
    }
    return juce::AudioProcessor::getDefaultNumParameterSteps();
}

juce::String SqnParam::getText (float norm, int maxLen) const
{
    const int len = maxLen > 0 ? maxLen : 32;
    if (spec.kind == sqn::HostParamKind::SlotOn)
        return juce::String (norm >= 0.5f ? "On" : "Off").substring (0, len);
    if (spec.kind == sqn::HostParamKind::Effect)
    {
        const auto setting = static_cast<sqn::Setting> (spec.index);
        const auto& si = sqn::settingInfo (setting);
        const double v = sqn::settingFromNorm (setting, norm);
        if (si.integer)
        {
            const int i = static_cast<int> (std::lround (v));
            const auto fx = sqn::effectOf (setting);
            if (fx == sqn::Fx::DelayNote)
                return sqn::delayNoteName (i);
            if (fx == sqn::Fx::ReverbQuality)
                return juce::String (i == 0 ? "Low" : i == 1 ? "Normal" : "High").substring (0, len);
            if (fx == sqn::Fx::DelaySync)
                return juce::String (i == 0 ? "Free" : "Tempo").substring (0, len);
            return juce::String (i == 0 ? "Off" : "On").substring (0, len);
        }
        return juce::String (v, 2).substring (0, len);
    }
    return juce::String (realFromNorm (norm), 3).substring (0, len);
}

float SqnParam::getValueForText (const juce::String& text) const
{
    if (spec.kind == sqn::HostParamKind::SlotOn)
    {
        const auto t = text.trim().toLowerCase();
        return (t == "off" || t == "0" || t == "aus" || t == "false") ? 0.0f : 1.0f;
    }
    if (spec.kind == sqn::HostParamKind::Effect && sqn::settingInfo (static_cast<sqn::Setting> (spec.index)).integer)
    {
        const auto t = text.trim().toLowerCase();
        const auto setting = static_cast<sqn::Setting> (spec.index);
        if (t == "on" || t == "tempo" || t == "high")
            return sqn::settingToNorm (setting, setting == sqn::Setting::ReverbQuality ? 2.0 : 1.0);
        if (t == "off" || t == "free" || t == "low")
            return sqn::settingToNorm (setting, 0.0);
        if (t == "normal" && setting == sqn::Setting::ReverbQuality)
            return sqn::settingToNorm (setting, 1.0);
        if (setting == sqn::Setting::DelayNote)
            for (int i = 0; i < sqn::kDelayNoteCount; ++i)
                if (t == juce::String (sqn::delayNoteName (i)).toLowerCase())
                    return sqn::settingToNorm (setting, i);
        return sqn::settingToNorm (setting, text.getDoubleValue());
    }
    if (spec.kind == sqn::HostParamKind::Effect)  // linear, or log for the cut-off frequencies
        return sqn::settingToNorm (static_cast<sqn::Setting> (spec.index), text.getDoubleValue());
    return normFromReal (static_cast<float> (text.getDoubleValue()));
}

// ---------------------------------------------------------------- processor

namespace
{
// The system language, not the language setting: constructing the plug-in reads no file (a DAW scan).
juce::String currentSoundName()
{
    const char* env = std::getenv ("SQN_LANG");
    const auto lang = ui::resolveLanguage (ui::LangChoice::System, env != nullptr ? juce::String (env) : juce::String(), juce::SystemStats::getUserLanguage());
    return lang == sqn::Lang::De ? "Aktueller Klang" : "Current sound";
}
}

SqnProcessor::SqnProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      currentSoundName_ (currentSoundName())
{
    // Order and IDs: sqn/host_params.h (frozen). The host sees them in this order.
    for (const auto& spec : sqn::hostParamSpecs())
    {
        auto* p = new SqnParam (spec);
        addParameter (p);
        params_.push_back (p);
        lastHostNorm_.push_back (p->get());
    }

    for (int k = 0; k < sqn::kNumKnobs; ++k)
    {
        knobBound_[static_cast<size_t> (k)].store (-1, std::memory_order_relaxed);
        ignoredCount_[static_cast<size_t> (k)].store (0, std::memory_order_relaxed);
        ownWrite_[static_cast<size_t> (k)].store (std::nanf (""), std::memory_order_relaxed);
    }
    for (int f = 0; f < sqn::kFxCount; ++f)
    {
        fxBound_[static_cast<size_t> (f)].store (-1, std::memory_order_relaxed);
        fxIgnoredCount_[static_cast<size_t> (f)].store (0, std::memory_order_relaxed);
        fxOwnWrite_[static_cast<size_t> (f)].store (std::nanf (""), std::memory_order_relaxed);
    }
    events_.reserve (4096);
    synth_.attachExchange (&exchange_);
    session_.setSynth (&synth_);
    session_.load (sqn::initDocument());  // "Sofort Ton": a new instance plays at once (a saved state replaces it)
    updateKnobBindings();
    session_.addListener (this);
    keepForSaving();
    syncHostFromDocument (true);
    for (auto* p : params_)
        lastNorm_.push_back (p->get());
#if defined(SQN_DEV_TOOLS)
    devMailbox_ = std::make_unique<ui::dev::DevMailbox> (*this);
#endif
    startTimerHz (30);
    dice_ = std::make_unique<ui::DiceController> (*this);
    presets_.onPresetLoaded = [this] (const sqn::Document& d) { if (dice_ != nullptr) dice_->adoptRecord (d.dice); };
}

SqnProcessor::~SqnProcessor()
{
    stopTimer();
    cancelPendingUpdate();  // a load that is still waiting goes with the instance
    dice_.reset();  // ends a running throw before anything it could touch goes away
    session_.removeListener (this);
    session_.setSynth (nullptr);
    exchange_.collectGarbage();
}

void SqnProcessor::prepareToPlay (double sampleRate, int)
{
    synth_.prepare (sampleRate);
    preview_.prepare (sampleRate);
    app_.sampleRate.store (sampleRate, std::memory_order_relaxed);
    // A recording is a file with one sample rate: a device change to another rate ends it (the editor reports it).
    if (app_.recorder.isRecording() && app_.recorder.sampleRate() != static_cast<int> (std::lround (sampleRate)))
        app_.recorder.requestStop();
}

void SqnProcessor::reset()
{
    synth_.requestReset();
    preview_.stop();
}

void SqnProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    bypassed_ = false;
    render (buffer, midi, false);
}

void SqnProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    if (! bypassed_)
        synth_.requestReset();  // once: from here on the controllers are followed, and no new note starts
    bypassed_ = true;
    render (buffer, midi, true);
}

void SqnProcessor::render (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool bypassed)
{
    juce::ScopedNoDenormals noDenormals;
#if defined(SQN_DEV_TOOLS)
    const auto devStart = juce::Time::getHighResolutionTicks();
#endif

    // Host automation straight into the Synth (atomics, no lock, no allocation, no recompile). Taken over by the
    // Synth at the start of its process() call, so automation is block-quantised like everything the host sends us.
    for (size_t i = 0; i < params_.size(); ++i)
    {
        auto& p = *params_[i];
        const float norm = p.get();
        if (juce::exactlyEqual (norm, lastNorm_[i]))
            continue;
        lastNorm_[i] = norm;
        const float v = p.spec.kind == sqn::HostParamKind::Effect
                            ? static_cast<float> (sqn::settingFromNorm (static_cast<sqn::Setting> (p.spec.index), norm))  // linear or log (cutoffs)
                            : p.realFromNorm (norm);
        switch (p.spec.kind)
        {
            case sqn::HostParamKind::Macro: synth_.setMacro (p.spec.index, v); break;
            case sqn::HostParamKind::Knob:
            {
                synth_.setKnob (p.spec.index, v);  // a bound knob ignores it in the engine: the macro wins
                const auto ki = static_cast<size_t> (p.spec.index);
                const bool own = std::abs (ownWrite_[ki].exchange (std::nanf (""), std::memory_order_relaxed) - norm) < 1.0e-6f;  // always consumed, bound or not
                if (knobBound_[ki].load (std::memory_order_relaxed) >= 0 && ! own)
                    ignoredCount_[ki].fetch_add (1, std::memory_order_relaxed);
                break;
            }
            case sqn::HostParamKind::Fixed:
                if (p.spec.index == static_cast<int> (sqn::Setting::MasterGainDb))
                    synth_.setMasterGainDb (v);
                else if (p.spec.index == static_cast<int> (sqn::Setting::GlideTime))
                    synth_.setGlideTime (v);
                break;
            case sqn::HostParamKind::Effect:
            {
                const auto fx = static_cast<size_t> (sqn::effectOf (static_cast<sqn::Setting> (p.spec.index)));
                synth_.setEffect (sqn::effectOf (static_cast<sqn::Setting> (p.spec.index)), v);  // a bound control ignores it in the engine: the macro wins
                const bool own = std::abs (fxOwnWrite_[fx].exchange (std::nanf (""), std::memory_order_relaxed) - norm) < 1.0e-6f;
                if (fxBound_[fx].load (std::memory_order_relaxed) >= 0 && ! own)
                    fxIgnoredCount_[fx].fetch_add (1, std::memory_order_relaxed);
                break;
            }
            case sqn::HostParamKind::Morph: synth_.setMorph (p.spec.index, v); break;
            case sqn::HostParamKind::SlotOn: synth_.setSlotBypassBit (p.spec.index, norm < 0.5f); break;  // fades in the Synth, lock-free
            case sqn::HostParamKind::Xy: synth_.setXy (p.spec.index, v); break;
        }
    }

    events_.clear();
    // One MIDI message (from the host or, in the app, from the screen) to an engine event. Controllers also go to MIDI learn in the app.
    auto addMessage = [this] (const juce::MidiMessage& m, int offset)
    {
        if (events_.size() == events_.capacity())
            return;  // never grow on the audio thread
        if (app_.enabled() && m.isController())
            app_.pushController (m.getControllerNumber(), m.getControllerValue());
        sqn::MidiEvent e;
        e.offset = offset;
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
        else if (m.isAllNotesOff())  // CC 123
            e.type = sqn::MidiEvent::Type::AllNotesOff;
        else if (m.isAllSoundOff())  // CC 120
            e.type = sqn::MidiEvent::Type::AllSoundOff;
        else if (m.isController() && m.getControllerNumber() == 121)  // reset all controllers
            e.type = sqn::MidiEvent::Type::ResetControllers;
        else if (m.isController() && m.getControllerNumber() == 1)  // mod wheel, MSB only (SPEC 1.1.1: CC 33 is ignored)
        {
            e.type = sqn::MidiEvent::Type::ModWheel;
            e.value = static_cast<float> (m.getControllerValue());
        }
        else if (m.isController() && m.getControllerNumber() == 64)  // sustain pedal, >= 64 is down
        {
            e.type = sqn::MidiEvent::Type::Sustain;
            e.value = static_cast<float> (m.getControllerValue());
        }
        else if (m.isPitchWheel())
        {
            e.type = sqn::MidiEvent::Type::PitchBend;
            e.value = static_cast<float> (m.getPitchWheelValue() - 8192) / 8192.0f;
        }
        else
            return;
        events_.push_back (e);
    };
    // The app's own messages first (offset 0, so the list stays sorted), then the device's.
    if (app_.enabled())
        app_.drainUiMidi ([&addMessage] (int status, int d1, int d2) { addMessage (juce::MidiMessage (status, d1, d2), 0); });
    if (app_.enabled() && ! midi.isEmpty())
        app_.midiSeen.store (true, std::memory_order_relaxed);
    for (const auto meta : midi)
        addMessage (meta.getMessage(), meta.samplePosition);
    midi.clear();
    if (bypassed)
    {
        events_.erase (std::remove_if (events_.begin(), events_.end(), [] (const sqn::MidiEvent& e) { return e.type == sqn::MidiEvent::Type::NoteOn; }),
                       events_.end());
        if (buffer.getNumChannels() >= 2)
            synth_.process (buffer.getWritePointer (0), buffer.getWritePointer (1), 0, nullptr, events_.data(), static_cast<int> (events_.size()));
        buffer.clear();
        return;
    }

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
    if (app_.enabled() && ! host.tempoKnown)  // the app has no DAW: its own tempo; a start sends the beat counter back to 0 once
    {
        const auto t = app_.transport.take();
        host.tempoKnown = true;
        host.bpm = t.bpm;
        host.playing = t.playing;
        host.holdBeat = ! t.playing;  // the app's own transport is the only one: Stop freezes `beat` (a plugin in a DAW never does)
        if (t.restart)
        {
            host.positionKnown = true;
            host.beatPosition = 0.0;
        }
    }

    if (host.tempoKnown)
        hostBpm_.store (host.bpm, std::memory_order_relaxed);

    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() >= 2)
        synth_.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n, &host, events_.data(), static_cast<int> (events_.size()));
    else
        buffer.clear();

    if (app_.enabled())
    {
        app_.beat.store (synth_.beatPosition(), std::memory_order_relaxed);
        if (buffer.getNumChannels() >= 2)
            app_.recorder.push (buffer.getReadPointer (0), buffer.getReadPointer (1), n);  // after the limiter: what is heard
    }

    // The library's preview comes last: not in the person's effects, not in a recording, and never in an offline render.
    if (buffer.getNumChannels() >= 2)
    {
        if (isNonRealtime())
            preview_.abort();
        else
            preview_.mix (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
    }

    float peak = 0.0f;  // meter: no locks, no allocation
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, n));
    if (peak > peak_.load (std::memory_order_relaxed))
        peak_.store (peak, std::memory_order_relaxed);
    if (peak >= 0.999f)
        clip_.store (true, std::memory_order_relaxed);
#if defined(SQN_DEV_TOOLS)
    const double sampleRate = app_.sampleRate.load (std::memory_order_relaxed);
    if (n > 0 && sampleRate > 0.0)
    {
        const auto load = static_cast<float> (juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - devStart) * sampleRate / n);
        devLoad.blocks.fetch_add (1, std::memory_order_relaxed);
        if (load > 1.0f)
            devLoad.over.fetch_add (1, std::memory_order_relaxed);
        if (load > devLoad.max.load (std::memory_order_relaxed))
            devLoad.max.store (load, std::memory_order_relaxed);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (const float* s = buffer.getReadPointer (ch); s != buffer.getReadPointer (ch) + n; ++s)
                if (! std::isfinite (*s))
                {
                    devLoad.nonFinite.fetch_add (1, std::memory_order_relaxed);
                    return;
                }
    }
#endif
}

bool SqnProcessor::startPreview (sqn::Document d, int note, double holdSeconds)
{
    return preview_.start (std::move (d), note, holdSeconds, session_.document().setting (sqn::Setting::MasterGainDb), hostBpm_.load (std::memory_order_relaxed));
}

void SqnProcessor::reloadBlocks (bool createFolder)
{
    auto next = ui::loadBlockLibrary (createFolder);
    session_.setBlockLibrary (next.get());  // first: the old one goes away with the assignment
    blocks_ = std::move (next);
}

// ---------------------------------------------------------------- document <-> host parameters (message thread)

float SqnProcessor::documentNorm (const SqnParam& p) const
{
    const auto& d = session_.document();
    if (const auto* pd = docParam (d, p.spec))
        return sqn::paramToNorm (*pd, pd->value);
    if (p.spec.kind == sqn::HostParamKind::SlotOn)  // by position: a position without a slot reads "on" and does nothing
    {
        const auto i = static_cast<size_t> (p.spec.index);
        return i < d.slots.size() && d.slots[i].bypass ? 0.0f : 1.0f;
    }
    return sqn::settingToNorm (static_cast<sqn::Setting> (p.spec.index), d.setting (static_cast<sqn::Setting> (p.spec.index)));
}

void SqnProcessor::setHostValue (SqnParam& p, float norm)
{
    if (p.spec.kind == sqn::HostParamKind::Knob && std::abs (p.get() - norm) > 1.0e-6f)
        ownWrite_[static_cast<size_t> (p.spec.index)].store (norm, std::memory_order_relaxed);  // our write, not automation
    else if (p.spec.kind == sqn::HostParamKind::Effect && std::abs (p.get() - norm) > 1.0e-6f)
        fxOwnWrite_[static_cast<size_t> (sqn::effectOf (static_cast<sqn::Setting> (p.spec.index)))].store (norm, std::memory_order_relaxed);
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

// How the host's 0..1 reads: from the document (atomics; also set by a loading thread, so that automation in an offline
// render right after a load already uses the new ranges).
void SqnProcessor::setRanges (const sqn::Document& d)
{
    for (auto* p : params_)
        if (const auto* pd = docParam (d, p->spec))
        {
            p->rangeMin = pd->min;
            p->rangeMax = pd->max;
            p->defaultNorm = sqn::paramToNorm (*pd, pd->def);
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
        if (const auto* pdp = docParam (d, p->spec))
        {
            const sqn::ParamDoc& pd = *pdp;
            infoChanged |= p->setDisplayName (pd.name.empty() ? juce::String (p->spec.defaultName) : juce::String::fromUTF8 (pd.name.c_str()));
            const float defNorm = sqn::paramToNorm (pd, pd.def);
            infoChanged |= ! juce::exactlyEqual (p->rangeMin.load(), pd.min) || ! juce::exactlyEqual (p->rangeMax.load(), pd.max) || ! juce::exactlyEqual (p->defaultNorm.load(), defNorm);
            p->rangeMin = pd.min;
            p->rangeMax = pd.max;
            p->defaultNorm = defNorm;
        }
        if (values)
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

void SqnProcessor::updateKnobBindings()
{
    std::array<int, sqn::kNumKnobs> bound;
    bound.fill (-1);
    for (const auto& b : session_.document().macroBindings)
        if (b.knob >= 0 && b.knob < sqn::kNumKnobs)
            bound[static_cast<size_t> (b.knob)] = b.macro;
    for (size_t k = 0; k < bound.size(); ++k)
        knobBound_[k].store (bound[k], std::memory_order_relaxed);
    std::array<int, sqn::kFxCount> fxBound;
    fxBound.fill (-1);
    for (const auto& b : session_.document().fxMacroBindings)
        if (b.fx >= 0 && b.fx < sqn::kFxCount)
            fxBound[static_cast<size_t> (b.fx)] = b.macro;
    for (size_t f = 0; f < fxBound.size(); ++f)
        fxBound_[f].store (fxBound[f], std::memory_order_relaxed);
}

// Message thread: a counted host move of a bound knob becomes one status message per knob and 2 s.
void SqnProcessor::serviceIgnoredAutomation (double nowMs)
{
    for (size_t k = 0; k < ignoredCount_.size(); ++k)
    {
        const auto c = ignoredCount_[k].load (std::memory_order_relaxed);
        if (c == seenIgnored_[k])
            continue;
        seenIgnored_[k] = c;
        const int macro = knobBound_[k].load (std::memory_order_relaxed);
        if (macro < 0)
            continue;  // unbound in the meantime: nothing to say
        if (lastIgnoredShown_[k] > 0.0 && nowMs - lastIgnoredShown_[k] < kIgnoredAutomationIntervalMs)
            continue;  // inside the pause: dropped; a burst that goes on is reported at its next move after the pause
        lastIgnoredShown_[k] = nowMs;
#if defined(SQN_DEV_TOOLS)
        if (devMailbox_)
            devMailbox_->noteIgnoredAutomation (false, static_cast<int> (k), macro);
#endif
        if (onAutomationIgnored)
            onAutomationIgnored (false, static_cast<int> (k), macro);
    }
    for (size_t f = 0; f < fxIgnoredCount_.size(); ++f)
    {
        const auto c = fxIgnoredCount_[f].load (std::memory_order_relaxed);
        if (c == fxSeenIgnored_[f])
            continue;
        fxSeenIgnored_[f] = c;
        const int macro = fxBound_[f].load (std::memory_order_relaxed);
        if (macro < 0 || (fxLastShown_[f] > 0.0 && nowMs - fxLastShown_[f] < kIgnoredAutomationIntervalMs))
            continue;
        fxLastShown_[f] = nowMs;
#if defined(SQN_DEV_TOOLS)
        if (devMailbox_)
            devMailbox_->noteIgnoredAutomation (true, static_cast<int> (f), macro);
#endif
        if (onAutomationIgnored)
            onAutomationIgnored (true, static_cast<int> (f), macro);
    }
}

const juce::String SqnProcessor::getProgramName (int program)
{
    if (program == 0)
        return currentSoundName_;
    if (const auto* e = sqn::programPreset (program))
        return juce::String::fromUTF8 (e->name.c_str());
    return "-";
}

void SqnProcessor::setCurrentProgram (int program)
{
    if (sqn::programPreset (program) == nullptr)
        return;  // "current sound", a free place or out of range: nothing happens
    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
    {
        applyWaitingLoads();  // what another thread loaded came first
        loadProgramNow (program);
    }
    else
        loadProgramElsewhere (program);
}

void SqnProcessor::loadProgramNow (int program)
{
    if (repeatTicks_ > 0)  // the first program after a restored state (VST3): see setStateInformation
    {
        repeatTicks_ = 0;
        if (stateUnreadable_)
            return;  // the host's bytes are held as they are: a preset over them would lose a newer project's sound
        if (presets_.isProgramOfSound (program))
        {
            program_.store (program);  // first: nothing to report, the host said the number itself
            presets_.adoptProgram (program);
            return;
        }
    }
    // The host chose the number, so it is not told it again (VST3): told while the host is still setting "Program", JUCE sends
    // it back as an edit of that parameter, and Ableton Live then stops the automation of "Program" after its first change.
    const int before = program_.load();
    if (wrapperType == wrapperType_VST3)
        program_.store (program);
    if (! presets_.load (*sqn::programPreset (program)).ok)
        program_.store (before);
}

ui::PresetService& SqnProcessor::presetService()
{
    if (presetService_ == nullptr)
    {
        presetService_ = std::make_unique<ui::PresetService>();
        presetService_->onList = [this] (const sqn::PresetList& list) { presets_.resolve (list); };
    }
    return *presetService_;
}

void SqnProcessor::keepForSaving()
{
    auto doc = std::make_shared<const sqn::Document> (session_.document());
    std::string rejected;
    if (session_.holdsRejectedState())
        rejected = session_.save();
    const std::lock_guard<std::mutex> lock (savedLock_);
    if (! waiting_.empty() && waiting_.back().id > applyingId_)
        return;  // another thread has loaded something newer than this document: its copy stays
    savedDoc_ = std::move (doc);
    savedRejected_ = std::move (rejected);
}

void SqnProcessor::documentChanged (const sqn::ChangeInfo& info)
{
    ++changes_;
    keepForSaving();  // first: whatever a listener or the host does next already finds this change
    updateKnobBindings();
    if (info.cause != sqn::Cause::Load && info.cause != sqn::Cause::Host)
        repeatTicks_ = 0;  // somebody works on the sound: from here on a program from the host is a choice
    const int program = presets_.program();
    if (program_.exchange (program) != program)
        updateHostDisplay (ChangeDetails().withProgramChanged (true));
    if ((info.mask & (sqn::ChangeSlots | sqn::ChangeKnobs | sqn::ChangeMacros | sqn::ChangeMorphs | sqn::ChangeNodes | sqn::ChangeSettings | sqn::ChangeEffects)) != 0)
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
void SqnProcessor::timerCallback()
{
    applyWaitingLoads();  // before host values go into the document
    if (app_.enabled())
        serviceMidiLearn();
    if (repeatTicks_ > 0)
        --repeatTicks_;  // counts run time of the message loop, not the clock: a host busy loading a project does not use it up
    if (const double rate = app_.sampleRate.load (std::memory_order_relaxed); rate > 0.0)
        session_.setSampleRate (rate);  // the voice limit that is shown (a change only: it returns at once otherwise)
    pollHostParams();
    preview_.collectGarbage();
    dice_->poll();
    exchange_.collectGarbage();  // patches the audio thread is done with (several can wait after many edits under held notes)
    serviceIgnoredAutomation();
#if defined(SQN_DEV_TOOLS)
    if (++devTick_ >= 6)  // every 200 ms
    {
        devTick_ = 0;
        devMailbox_->poll();
    }
#endif
}

void SqnProcessor::pollHostParams()
{
    for (size_t pi = 0; pi < params_.size(); ++pi)
    {
        auto* p = params_[pi];
        if (p->gestureOpen)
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
        if (const auto* pd = docParam (d, p->spec))
        {
            // Macros, morph positions and the pad have the fixed range 0..1 (the document range of a knob is its own).
            session_.executeFromHost (sqn::SetParam { paramKindOf (p->spec), p->spec.kind == sqn::HostParamKind::Xy ? 0 : p->spec.index, sqn::paramFromNorm (*pd, hostNorm) });
        }
        else if (p->spec.kind == sqn::HostParamKind::SlotOn)
        {
            const auto i = static_cast<size_t> (p->spec.index);
            if (i < d.slots.size())  // a position without a slot: the parameter does nothing
                session_.executeFromHost (sqn::SetSlotOption { d.slots[i].id, sqn::SlotOption::Bypass, hostNorm < 0.5f ? 1 : 0 });
        }
        else
        {
            const auto s = static_cast<sqn::Setting> (p->spec.index);
            session_.executeFromHost (sqn::SetSetting { s, sqn::settingFromNorm (s, hostNorm) });
        }
    }
}

void SqnProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    // The bytes are the file as is. The Session is message-thread state: any other thread takes the copy.
    std::string bytes;
    const bool here = juce::MessageManager::getInstance()->isThisTheMessageThread();
    if (here)
        applyWaitingLoads();
    if (here && ! hasWaiting_)
        bytes = session_.save();
    else
    {  // (also the message thread while a load cannot be applied yet: the copy already has it)
        std::shared_ptr<const sqn::Document> doc;
        {
            const std::lock_guard<std::mutex> lock (savedLock_);
            doc = savedDoc_;
            bytes = savedRejected_;
        }
        if (bytes.empty() && doc != nullptr)
            bytes = sqn::serializePatch (*doc);
    }
    dest.replaceAll (bytes.data(), bytes.size());
}

void SqnProcessor::setStateInformation (const void* data, int size)
{
    if (data == nullptr || size <= 0)
        return;  // new instance without state: keep the default patch
    startChoicePending_.store (false);  // a state from the host: the person has been here before, no start choice
    std::string bytes (static_cast<const char*> (data), static_cast<size_t> (size));
    if (juce::MessageManager::getInstance()->isThisTheMessageThread())
    {
        applyWaitingLoads();
        loadStateNow (bytes);
    }
    else
        loadStateElsewhere (std::move (bytes));
}

// A bad state keeps the current patch, and the Session keeps the raw bytes so getStateInformation hands them back
// unchanged until the user edits (a project from a newer SQN is not overwritten by an older one).
void SqnProcessor::loadStateNow (const std::string& bytes)
{
    const auto r = session_.loadFromBytes (bytes);
    if (! r.ok)
        keepForSaving();  // no change to tell listeners about, but a save now hands these bytes back
    // Ableton Live keeps the value of the VST3 parameter "Program" itself and sets it again shortly after restoring a state
    // (seen after a track copy; device delete and undo takes the same way). That repeat is no choice and must not load the factory
    // preset over the restored, possibly changed sound. The AU is not affected: its preset menu stays a choice.
    stateUnreadable_ = ! r.ok;
    repeatTicks_ = wrapperType == wrapperType_VST3 ? kProgramRepeatTicks : 0;
    if (! r.ok && ! r.errors.empty())
        DBG ("SQN: state not loaded: " << r.errors[0].code << " " << r.errors[0].message);
}

// ---------------------------------------------------------------- loads from other threads (PluginProcessor.h)

uint64_t SqnProcessor::queueLoad (WaitingLoad entry)
{
    entry.id = ++queuedId_;
    waiting_.push_back (std::move (entry));
    hasWaiting_ = true;
    return queuedId_;
}

void SqnProcessor::loadStateElsewhere (std::string bytes)
{
    uint64_t id = 0;
    {
        const std::lock_guard<std::mutex> one (loadLock_);
        auto parsed = sqn::parsePatch (bytes);
        const bool ok = parsed.ok && sqn::validateDocument (parsed.doc).empty();
        const uint32_t heard = changes_;  // before the hand-over: a change that overtakes it is noticed
        std::shared_ptr<const sqn::Document> doc;
        if (ok)
        {
            setRanges (parsed.doc);
            sqn::Session::handOver (parsed.doc, exchange_, synth_);
            doc = std::make_shared<const sqn::Document> (std::move (parsed.doc));
        }
        const std::lock_guard<std::mutex> lock (savedLock_);
        if (ok)
        {
            savedDoc_ = std::move (doc);
            savedRejected_.clear();
            waiting_.clear();  // this replaces whatever was still waiting
        }
        else
            savedRejected_ = bytes;  // the sound stays, also one that is still waiting
        if (ok)
            heardAt_ = heard;  // (only for what really went to the audio thread)
        waitingRepeat_ = wrapperType == wrapperType_VST3;
        waitingUnreadable_ = ! ok;
        id = queueLoad ({ 0, std::move (bytes), -1 });
    }
    waitForMessageThread (id);
}

void SqnProcessor::loadProgramElsewhere (int program)
{
    uint64_t id = 0;
    {
        const std::lock_guard<std::mutex> one (loadLock_);
        const auto& preset = *sqn::programPreset (program);
        std::shared_ptr<const sqn::Document> current;
        bool repeat = false, unreadable = false, rejected = false;
        {
            const std::lock_guard<std::mutex> lock (savedLock_);
            current = savedDoc_;
            rejected = ! savedRejected_.empty();
            repeat = waiting_.empty() ? repeatTicks_ > 0 : waitingRepeat_;
            unreadable = waiting_.empty() ? stateUnreadable_.load() : waitingUnreadable_;
        }
        // The same decision loadProgramNow will take, and the same sound PresetSession::load makes (the master stays).
        const bool loads = ! (repeat && (unreadable || current->name == preset.name));
        const uint32_t heard = changes_;
        std::shared_ptr<const sqn::Document> next;
        bool handedOver = false;
        if (loads)
        {
            auto doc = preset.doc;
            constexpr auto master = static_cast<size_t> (sqn::Setting::MasterGainDb);
            doc.settings[master] = current->settings[master];
            if (rejected || sqn::serializePatch (doc) != sqn::serializePatch (*current))  // no restart for the sound that plays
            {
                setRanges (doc);
                sqn::Session::handOver (doc, exchange_, synth_);
                handedOver = true;
            }
            next = std::make_shared<const sqn::Document> (std::move (doc));
        }
        if (wrapperType == wrapperType_VST3 && ! (repeat && unreadable))
            program_.store (program);  // the host said the number itself (loadProgramNow)
        const std::lock_guard<std::mutex> lock (savedLock_);
        if (loads)
        {
            savedDoc_ = std::move (next);
            savedRejected_.clear();
        }
        if (handedOver)
            heardAt_ = heard;
        waitingRepeat_ = false;
        waitingUnreadable_ = unreadable;
        id = queueLoad ({ 0, {}, program });
    }
    waitForMessageThread (id);
}

// Usually the message thread is free and everything is done when the call returns. If it is waiting for this thread, or
// busy, the call returns after the limit: the sound and a save are new already, the rest follows.
void SqnProcessor::waitForMessageThread (uint64_t id)
{
    triggerAsyncUpdate();
    std::unique_lock<std::mutex> lock (savedLock_);
    applied_.wait_for (lock, kLoadWait, [this, id] { return appliedId_ >= id; });
}

void SqnProcessor::applyWaitingLoads()
{
    // Not from inside a notification (a host that saves there): the session would refuse the load. The posted update or the
    // timer comes back for it.
    if (! hasWaiting_ || applying_ || session_.notifying())
        return;
    const juce::ScopedValueSetter<bool> scope (applying_, true);
    // The audio thread has the sound already; publishing it again would restart held notes a second time. Only if the
    // document changed in between (the message thread was busy, not waiting) it may have something older: then publish.
    bool heard = false;
    {
        const std::lock_guard<std::mutex> lock (savedLock_);
        heard = heardAt_ == changes_;
    }
    for (;;)
    {
        WaitingLoad next;
        {
            const std::lock_guard<std::mutex> lock (savedLock_);
            if (waiting_.empty())
            {
                applyingId_ = 0;
                hasWaiting_ = false;
                break;
            }
            next = waiting_.front();
            applyingId_ = next.id;
        }
        session_.setQuiet (heard);
        if (next.program < 0)
            loadStateNow (next.state);
        else
            loadProgramNow (next.program);
        session_.setQuiet (false);
        {
            const std::lock_guard<std::mutex> lock (savedLock_);
            if (! waiting_.empty() && waiting_.front().id == next.id)  // (a newer state may have cleared the queue)
                waiting_.pop_front();
            appliedId_ = next.id;
        }
        applied_.notify_all();
    }
}

juce::AudioProcessorEditor* SqnProcessor::createEditor()
{
    applyWaitingLoads();
    return createSqnEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SqnProcessor(); }

// ---------------------------------------------------------------- standalone app: MIDI learn, host parameter IDs

void SqnProcessor::setAppMode (bool on)
{
    app_.setEnabled (on);
    if (on)
    {
        app_.learn.map() = sqn::app::MidiLearnMap::parse (ui::UserSettings::get ("midi_learn").toStdString());
        app_.learn.noteChanged();
    }
}

std::string SqnProcessor::hostParamId (sqn::ParamKind kind, int index)
{
    for (const auto& s : sqn::hostParamSpecs())
    {
        const bool match = (kind == sqn::ParamKind::Macro && s.kind == sqn::HostParamKind::Macro && s.index == index)
                        || (kind == sqn::ParamKind::Knob && s.kind == sqn::HostParamKind::Knob && s.index == index)
                        || (kind == sqn::ParamKind::Morph && s.kind == sqn::HostParamKind::Morph && s.index == index)
                        || (kind == sqn::ParamKind::XyX && s.kind == sqn::HostParamKind::Xy && s.index == 0)
                        || (kind == sqn::ParamKind::XyY && s.kind == sqn::HostParamKind::Xy && s.index == 1);
        if (match)
            return s.id;
    }
    return {};
}

std::string SqnProcessor::hostParamIdOfSetting (sqn::Setting setting)
{
    for (const auto& s : sqn::hostParamSpecs())
        if ((s.kind == sqn::HostParamKind::Fixed || s.kind == sqn::HostParamKind::Effect) && s.index == static_cast<int> (setting))
            return s.id;
    return {};
}

juce::String SqnProcessor::hostParamName (const std::string& id) const
{
    for (auto* p : params_)
        if (p->spec.id == id)
            return p->getName (64);
    return {};
}

bool SqnProcessor::setHostParamNorm (const std::string& id, float norm)
{
    for (auto* p : params_)
        if (p->spec.id == id)
        {
            setHostValue (*p, juce::jlimit (0.0f, 1.0f, norm));
            return true;
        }
    return false;
}

void SqnProcessor::serviceMidiLearn()
{
    int cc = 0, value = 0;
    bool mapChanged = false;
    while (app_.popController (cc, value))
    {
        std::string id;
        float norm = 0.0f;
        switch (app_.learn.onController (cc, value, id, norm))
        {
            case sqn::app::MidiLearn::Result::Learned: mapChanged = true; break;
            case sqn::app::MidiLearn::Result::Moved: setHostParamNorm (id, norm); break;
            case sqn::app::MidiLearn::Result::Ignored: break;
        }
    }
    if (mapChanged)
        storeMidiLearnMap();
}

void SqnProcessor::storeMidiLearnMap()
{
    app_.learn.noteChanged();
    ui::UserSettings::set ("midi_learn", juce::String (app_.learn.map().serialize()));
}
