// "Save diagnostics" (docs/PLAN.md, "Fehlerberichte"): what goes into the file, and saving it. Everything is read on the message
// thread; values of the audio thread only through the atomics that are there for the window anyway. The audio thread is not touched.
//
// Privacy: the text is built from a fixed list of values. No user name, no path, no name of a file, preset, project or device, no
// serial number, no address, nothing from the clipboard. Diagnostics go in with their id only, their arguments can hold typed text.
#include "PluginEditor.h"

#include "UserSettings.h"

#include <map>

namespace
{
using Lines = juce::StringArray;

juce::String yesNo (bool v) { return v ? "yes" : "no"; }
juce::String dbfs (float v) { return v <= -60.0f ? juce::String ("below -60 dBFS") : juce::String (v, 1) + " dBFS"; }

juce::String codes (const std::vector<sqn::Diagnostic>& list)
{
    juce::StringArray c;
    for (const auto& d : list)
        c.addIfNotAlreadyThere (juce::String (d.code));
    return c.joinIntoString (", ");
}

juce::String midiFact (const sqn::MidiActivity::Message& m)
{
    using Kind = sqn::MidiActivity::Kind;
    const auto channel = " (channel " + juce::String (m.channel) + ")";
    switch (m.kind)
    {
        case Kind::None: break;
        case Kind::Note: return "note " + juce::String (m.data1) + channel;
        case Kind::Controller: return "controller " + juce::String (m.data1) + channel;
        case Kind::PitchBend: return "pitch bend" + channel;
        case Kind::Program: return "program change " + juce::String (m.data1) + channel;
    }
    return "nothing";
}

const char* causeName (sqn::NoSoundCause c)
{
    using N = sqn::NoSoundCause;
    switch (c)
    {
        case N::Master: return "the master is turned down";
        case N::OscOff: return "the oscillator is switched off";
        case N::OscSilent: return "the oscillator gives only silence";
        case N::ShaperSilent: return "the shaper gives only silence";
        case N::Filter: return "the filter lets nothing through";
        case N::Gate: return "the gate stays closed";
        case N::Amp: return "the volume formula gives zero";
        case N::BadNumber: return "the numbers get too large";
        case N::Unknown: break;
    }
    return "cause unknown";
}

// The sound without every free text a person typed into it: preset name, author, description, tags and the labels of slots, knobs,
// macros and positions. Formulas and values stay; no label changes what is heard.
std::string anonymousPatch (sqn::Document d)
{
    d.name.clear();
    d.meta = {};
    for (auto& s : d.slots)
        s.name.clear();
    for (auto& k : d.knobs)
        k.name.clear();
    for (auto& m : d.macros)
        m.name.clear();
    for (auto& m : d.morphs)
        m.pos.name.clear();
    d.xy.x.name.clear();
    d.xy.y.name.clear();
    return sqn::serializePatch (d);
}
}

// Without the patch section; the dialog's two texts differ only in that.
juce::String SqnEditor::diagnosticsText() const
{
    Lines t;
    const auto section = [&t] (const char* name) { t.add (juce::String()); t.add ("[" + juce::String (name) + "]"); };
    const auto field = [&t] (const juce::String& name, const juce::String& value) { t.add (name + ": " + value); };
    const bool app = proc.appMode();

    t.add ("Sine Qua Non (formula synthesizer): diagnostics");
    t.add ("Saved on request. SQN sends nothing. Read this file before you pass it on.");

    section ("SQN");
    field ("Version", JucePlugin_VersionString);
#if defined(SQN_GIT_COMMIT)
    field ("Commit", SQN_GIT_COMMIT);
#else
    field ("Commit", "unknown");
#endif
#if defined(SQN_BUILD_TYPE)
    field ("Build type", SQN_BUILD_TYPE);
#elif defined(NDEBUG)
    field ("Build type", "Release");
#else
    field ("Build type", "Debug");
#endif
#if defined(SQN_DEV_TOOLS)
    field ("Developer tools", "yes");
#endif
    field ("Format", app ? juce::String ("Standalone app") : juce::String (juce::AudioProcessor::getWrapperTypeDescription (proc.wrapperType)));
    // JUCE knows the host's name (for some hosts with the major version), no more. Never the host's path.
    field ("Host", app ? juce::String ("none (standalone app)") : juce::String (juce::PluginHostType().getHostDescription()));
    if (! app)
        field ("Host version", "not reported to the plug-in");
    field ("Written", juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M"));

    section ("System");
    const auto machine = diagnosticsSystemForTest().value_or (DiagnosticsSystem { juce::SystemStats::getOperatingSystemName(), juce::SystemStats::getCpuModel().trim(),
                                                                                  juce::SystemStats::getNumPhysicalCpus(), juce::SystemStats::getNumCpus(),
                                                                                  juce::SystemStats::getMemorySizeInMegabytes() });
    field ("Operating system", machine.os);
    field ("CPU", machine.cpu);
    field ("CPU cores", juce::String (machine.physicalCores) + " physical, " + juce::String (machine.logicalCores) + " logical");
    field ("Memory", juce::String (machine.memoryMb) + " MB");

    const auto& doc = proc.session().document();
    const auto& st = proc.session().status();

    section ("Audio");
    const double rate = proc.app().sampleRate.load (std::memory_order_relaxed);
    field ("Sample rate", rate > 0.0 ? juce::String (juce::roundToInt (rate)) + " Hz" : juce::String ("not set"));
    field ("Block size", proc.getBlockSize() > 0 ? juce::String (proc.getBlockSize()) + " samples" : juce::String ("not reported"));
    field ("Playing", app ? yesNo (proc.app().transport.running()) : juce::String ("not known to the window of a plug-in"));
    sqn::LiveState live;
    if (proc.liveSnapshot().read (live))
        field ("Notes sounding", juce::String (static_cast<int> (live.count)) + (static_cast<int> (live.count) >= sqn::kLiveMaxVoices ? " or more" : ""));
    else
        field ("Notes sounding", "not read");
    field ("Voice limit set", juce::String (juce::roundToInt (doc.setting (sqn::Setting::Polyphony))));
    field ("Voice limit of this patch", juce::String (st.cost.maxVoices));
    field ("Voice limit message", st.cost.limited ? juce::String (st.limitNote.code) : juce::String ("none"));

    section ("Window");
    const auto choice = ui::langChoice();
    field ("Language", juce::String (ui::lang() == sqn::Lang::De ? "German" : "English") + (choice == ui::LangChoice::System ? " (from the system)" : ""));
    // A theme of the person is named after their file: only that it is one.
    const auto* theme = themes->catalog().find (themes->activeKey());
    field ("Theme", theme != nullptr && theme->builtin ? juce::String (themes->activeKey()) : juce::String ("user theme"));
    field ("Glow", juce::String (themes->glow()));
    field ("View", currentView == View::Expert ? "expert" : "simple");
    field ("Zoom", juce::String (zoomPct) + " % (applied " + juce::String (juce::roundToInt (zoomEff * 100.0f)) + " %)");
    field ("Window size", juce::String (getWidth()) + " x " + juce::String (getHeight()));

    section ("Sound");
    field ("Output level", dbfs (meter.levelDb) + " (peak hold " + dbfs (meter.holdDb) + ")");
    field ("Clip lamp", lamp.lit ? "on" : "off");
    // SQN alone (its own processBlock), and the last message from outside: kind, numbers and channel, no device name.
    const auto load = proc.loadMeter().read();
    field ("CPU load of SQN", proc.loadMeter().blocks() == 0 ? juce::String ("not measured")
                                  : juce::String (juce::roundToInt (load.average * 100.0f)) + " % of the block time (peak of the last seconds "
                                        + juce::String (juce::roundToInt (load.peak * 100.0f)) + " %)");
    field ("MIDI last received", midiFact (proc.midiActivity().last()));
    field ("Master", juce::String (doc.setting (sqn::Setting::MasterGainDb), 1) + " dB");
    juce::String finding;
    int slot = -1;
    if (audioOutputMissing())
        finding = "no audio output is selected";
    else if (silence.silentSinceNote() || soundChain().masterOff)
    {
        const auto n = silence.diagnose (soundChain());
        finding = causeName (n.cause);
        slot = n.slot;
    }
    else
        finding = ! silence.noteSeen() ? "no note has arrived" : silence.heardSomething() ? "sound was heard" : "nothing heard since the last change";
    field ("No sound check", finding + (slot >= 0 ? " (slot " + juce::String (slot + 1) + ")" : juce::String()));

    section ("Patch compile state");
    field ("Audio has this patch", yesNo (st.published));
    for (size_t i = 0; i < doc.slots.size(); ++i)
    {
        const auto& s = doc.slots[i];
        juce::String state = "ok";
        for (const auto& p : st.slots)
            if (p.slot == s.id && ! p.errors.empty())
                state = codes (p.errors) + (p.usingFallback ? " (plays the last working version)" : "");
        for (const auto& p : st.warnings)
            if (p.slot == s.id && ! p.errors.empty())
                state << ", warning " << codes (p.errors);
        field ("Slot " + juce::String (static_cast<int> (i) + 1), juce::String (sqn::roleName (s.role)) + (s.bypass ? ", off" : "") + ", " + state);
    }
    for (const auto& n : st.nodes)
        if (! n.errors.empty())
            field (n.node < sqn::kNumMorphs ? "Morph " + juce::String (n.node + 1) : juce::String ("XY pad"), codes (n.errors));
    if (! st.patch.empty())
        field ("Patch errors", codes (st.patch));
    if (st.ampNoRelease)
        field ("Patch warning", juce::String (st.ampNote.code));
    if (! st.danglingBindings.empty())
        field ("Bindings without a number", juce::String (static_cast<int> (st.danglingBindings.size())));
    field ("Project state rejected", yesNo (proc.session().holdsRejectedState()));

    section ("User presets");
    const auto list = proc.presetService().list();
    int own = 0;
    for (const auto& e : list->entries)
        own += e.factory ? 0 : 1;
    field ("Presets read", juce::String (own));
    field ("Files that cannot be read", juce::String (static_cast<int> (list->unreadable.size())));
    std::map<std::string, int> why;
    for (const auto& u : list->unreadable)
        ++why[u.error.code];
    for (const auto& [code, n] : why)
        field ("  " + juce::String (code), juce::String (n));
    for (const auto* p : { &list->folderProblem, &list->limitNote, &list->favouritesProblem })
        if (p->has_value())
            field ("Preset folder message", juce::String ((*p)->code));

    if (app)
    {
        section ("App audio and MIDI");
        if (auto* dm = proc.app().deviceManager)
        {
            field ("Audio device type", dm->getCurrentAudioDeviceType().isEmpty() ? juce::String ("none") : dm->getCurrentAudioDeviceType());
            if (auto* device = dm->getCurrentAudioDevice())
            {
                juce::StringArray rates;
                for (const double r : device->getAvailableSampleRates())
                    rates.add (juce::String (juce::roundToInt (r)));
                field ("Device sample rate", juce::String (juce::roundToInt (device->getCurrentSampleRate())) + " Hz");
                field ("Device sample rates offered", rates.joinIntoString (", "));
                field ("Device buffer size", juce::String (device->getCurrentBufferSizeSamples()) + " samples");
            }
            else
                field ("Audio device", "none open");
            int enabled = 0;
            const auto inputs = juce::MidiInput::getAvailableDevices();
            for (const auto& d : inputs)
                enabled += dm->isMidiInputDeviceEnabled (d.identifier) ? 1 : 0;
            field ("MIDI inputs", juce::String (inputs.size()) + " (" + juce::String (enabled) + " switched on)");
        }
        else
            field ("Audio device type", "none");
    }
    return t.joinIntoString ("\n") + "\n";
}

void SqnEditor::openDiagnostics()
{
    if (diagnostics != nullptr)
        return;
    slots.flush();  // a formula still being typed counts
    assist.hide();
    const auto safe = juce::Component::SafePointer<SqnEditor> (this);
    diagnostics = std::make_unique<ui::DiagnosticsPanel> ([this] { chooseDiagnosticsFile(); },
                                                          [safe] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeDiagnostics(); }); });  // not from inside its own button
    addAndMakeVisible (*diagnostics);
    diagnostics->setBounds (getLocalBounds());
    diagnostics->toFront (false);
    diagnostics->grabKeyboardFocus();
    // The preset folder is read on its own thread; the text is put together when its numbers are there.
    proc.presetService().refresh ([safe, panel = juce::Component::SafePointer<juce::Component> (diagnostics.get())]
    {
        if (safe == nullptr || panel == nullptr)
            return;
        const auto text = safe->diagnosticsText();
        const auto patch = juce::String::fromUTF8 (anonymousPatch (safe->proc.session().document()).c_str());
        const auto finish = [] (const juce::String& s)
        {
            const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();  // the last net: no home path
            return home.length() > 1 ? s.replace (home, "~") : s;
        };
        safe->diagnostics->setReports (finish (text + "\n[Patch]\nNot included.\n"),
                                       finish (text + "\n[Patch]\nIncluded on request, without preset name, author, description and labels.\n" + patch));
    });
}

void SqnEditor::closeDiagnostics()
{
    if (diagnostics == nullptr)
        return;
    diagnostics.reset();
    grabKeyboardFocus();
}

void SqnEditor::chooseDiagnosticsFile()
{
    const auto start = juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                           .getChildFile ("sqn-diagnose-" + juce::Time::getCurrentTime().formatted ("%Y-%m-%d") + ".txt");
    const auto chosen = [safe = juce::Component::SafePointer<SqnEditor> (this)] (juce::File f)
    {
        if (safe != nullptr && f != juce::File())
            safe->saveDiagnosticsFile (f);
    };
    if (pickDiagnosticsFile)
        return pickDiagnosticsFile (start, chosen);
    chooser = std::make_unique<juce::FileChooser> (ui::tr (ui::Text::diag_save_title), start, "*.txt");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [chosen] (const juce::FileChooser& fc) { chosen (fc.getResult()); });
}

void SqnEditor::saveDiagnosticsFile (juce::File f)
{
    if (diagnostics == nullptr)
        return;
    if (f.getFileExtension().isEmpty())
        f = f.withFileExtension (".txt").getNonexistentSibling();  // the dialog asked about the name without the ending
    diagnostics->say (ui::writeWholeFile (f, diagnostics->report().toStdString()));
}
