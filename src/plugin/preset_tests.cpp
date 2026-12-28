// Preset management inside the plug-in (processor, editor paths and the file thread), without a host and without a window:
// the DAW program list, the master volume on a change (V16), nothing read while constructing, and the background service.
// SQN_USER_DIR must point to a folder of its own (ctest sets it); the trash is a folder inside it, never the real one.
#include "BlockFolder.h"
#include "LibraryPanel.h"
#include "PluginEditor.h"
#include "PresetBrowser.h"
#include "PluginProcessor.h"
#include "UserSettings.h"
#include "sqn/patch_file.h"
#include "sqn/ui_logic.h"

#include <cstdio>
#include <map>
#include <thread>
#include <fstream>
#if ! JUCE_WINDOWS
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (! (c)) { ++failures; std::printf ("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

void pumpUntil (const std::function<bool()>& ready)
{
    // generous: a throw of the dice takes several times its usual time on a busy machine
    const auto until = juce::Time::getMillisecondCounter() + 60000;
    while (! ready() && juce::Time::getMillisecondCounter() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
}

double master (SqnProcessor& p) { return p.session().document().setting (sqn::Setting::MasterGainDb); }
void setMaster (SqnProcessor& p, double v) { p.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, v }); }
std::string nameOf (SqnProcessor& p) { return p.session().document().name; }
std::string stateOf (SqnProcessor& p)
{
    juce::MemoryBlock b;
    p.getStateInformation (b);
    return { static_cast<const char*> (b.getData()), b.getSize() };
}

struct ProgramCounter : juce::AudioProcessorListener
{
    int changes = 0;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { changes += d.programChanged ? 1 : 0; }
};

struct FolderTrash : sqn::Trash
{
    juce::File dir;
    bool moveToTrash (const std::filesystem::path& p) override
    {
        dir.createDirectory();
        const juce::File f (juce::String::fromUTF8 (sqn::utf8FromPath (p).c_str()));
        return f.moveFileTo (dir.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension()));
    }
};

// ---------------------------------------------------------------- what a host does around playing
// Peak of `blocks` blocks of 512 samples; the last block is left in `out`.
float play (SqnProcessor& p, int blocks, juce::MidiBuffer midi = {}, juce::AudioBuffer<float>* first = nullptr)
{
    juce::AudioBuffer<float> b (2, 512);
    float peak = 0.0f;
    for (int i = 0; i < blocks; ++i)
    {
        juce::MidiBuffer m;
        if (i == 0)
            m.swapWith (midi);
        p.processBlock (b, m);
        if (i == 0 && first != nullptr)
            first->makeCopyOf (b);
        peak = juce::jmax (peak, b.getMagnitude (0, 512));
    }
    return peak;
}

juce::MidiBuffer message (const juce::MidiMessage& m)
{
    juce::MidiBuffer b;
    b.addEvent (m, 0);
    return b;
}
const auto down = [] { return message (juce::MidiMessage::noteOn (1, 57, 0.8f)); };
const auto up = [] { return message (juce::MidiMessage::noteOff (1, 57)); };

// A key released while the host has the plug-in bypassed must not hang when the bypass is taken off again.
void bypassTests()
{
    std::printf ("notes around a bypass\n");
    SqnProcessor p;
    p.prepareToPlay (48000.0, 512);
    CHECK (play (p, 20, down()) > 0.01f);
    juce::AudioBuffer<float> b (2, 512);
    auto midi = up();
    p.processBlockBypassed (b, midi);
    CHECK (b.getMagnitude (0, 512) == 0.0f);
    play (p, 200);
    CHECK (play (p, 20) < 1.0e-4f);
    CHECK (play (p, 20, down()) > 0.01f);  // and it plays again
}


// AudioProcessor::reset() (VST3: processing is switched off; AU: Reset, also when a bypass ends): voices and tails are gone,
// and what comes next sounds like on a fresh instance, as an offline render does.
void resetTests()
{
    std::printf ("the host resets the plug-in\n");
    SqnProcessor p, fresh;
    for (auto* q : { &p, &fresh })
    {
        q->execute (sqn::SetSetting { sqn::Setting::DelayOn, 1.0 });
        q->prepareToPlay (48000.0, 512);
    }
    CHECK (play (p, 20, down()) > 0.01f);
    p.reset();
    CHECK (play (p, 100) < 1.0e-4f);  // the held note and its echoes are gone
    p.reset();
    juce::AudioBuffer<float> here, there;
    play (p, 1, down(), &here);
    play (fresh, 1, down(), &there);
    float diff = 0.0f;
    for (int i = 0; i < 512; ++i)
        diff = juce::jmax (diff, std::abs (here.getSample (0, i) - there.getSample (0, i)));
    CHECK (there.getMagnitude (0, 512) > 0.01f && diff < 1.0e-4f);
}


// The voice limit that is shown (SQN-P034) is the one of the host's sample rate, not of 48 kHz.
void sampleRateStatusTests()
{
    std::printf ("voice limit at the host's sample rate\n");
    SqnProcessor p;
    p.execute (sqn::SetSetting { sqn::Setting::Polyphony, 32.0 });
    for (const auto on : { sqn::Setting::ChorusOn, sqn::Setting::DelayOn, sqn::Setting::ReverbOn })
        p.execute (sqn::SetSetting { on, 1.0 });
    p.execute (sqn::SetSetting { sqn::Setting::ReverbQuality, 2.0 });
    std::string formula = "sin(tau*t*freq)";
    for (int i = 2; i <= 24; ++i)
        formula += " + tan(exp(sin(t*freq*" + std::to_string (i) + ".0)))";
    // into the Osc slot: in a control-rate slot the formula costs next to nothing and no rate would lower the count much
    for (const auto& slot : p.session().document().slots)
        if (slot.role == sqn::Role::Osc)
            p.execute (sqn::SetFormula { slot.id, formula });
    const auto& status = p.session().status();
    const int at48 = status.cost.maxVoices;
    const auto state = stateOf (p);
    const auto depth = p.session().undoDepth();
    const bool modified = p.presets().modified();
    p.prepareToPlay (192000.0, 512);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    CHECK (status.published && status.cost.maxVoices < at48 && status.cost.limited);
    // only the message changes: the project is not touched, and there is nothing to undo
    CHECK (stateOf (p) == state && p.session().undoDepth() == depth && p.presets().modified() == modified);
}


// Hosts save the project from threads of their own, while the person goes on working. Such a save must be what was done
// last, must never wait for the message thread (it may be waiting for this very thread) and must not race with it
// (that last part is what a ThreadSanitizer build of this test checks).
void savingThreadTests()
{
    std::printf ("saving from a thread of the host\n");
    SqnProcessor p;
    const auto fromThread = [&p]  // the message thread stands in join(): a save that needs it would never return
    {
        std::string s;
        std::thread t ([&] { s = stateOf (p); });
        t.join();
        return s;
    };
    const auto same = [&] { return fromThread() == stateOf (p); };
    setMaster (p, -20.0);
    CHECK (same());
    p.session().undo();
    CHECK (same());
    p.setCurrentProgram (2);
    CHECK (same());
    const std::string newer = "{ \"format\": \"sqn-patch\", \"formatVersion\": 99 }";
    p.setStateInformation (newer.data(), static_cast<int> (newer.size()));
    CHECK (fromThread() == newer);  // a project of a newer SQN is handed back as it is
    setMaster (p, -18.0);
    CHECK (same() && fromThread() != newer);

    std::atomic<bool> stop { false };
    std::atomic<int> saves { 0 }, broken { 0 };
    std::thread host ([&]
    {
        while (! stop)
        {
            const auto s = stateOf (p);
            ++saves;
            broken += sqn::parsePatch (s).ok ? 0 : 1;
        }
    });
    for (int i = 0; i < 300 || saves < 50; ++i)
    {
        setMaster (p, -6.0 - i % 20);
        p.execute (sqn::SetFormula { p.session().document().slots[0].id, "sin(tau*t*freq*" + std::to_string (1 + i % 5) + ".0)" });
        p.setCurrentProgram (1 + i % 4);
        p.session().undo();
        p.session().redo();
        if (i % 50 == 0)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (40);  // the timer, too
    }
    stop = true;
    host.join();
    CHECK (broken == 0);
    CHECK (same());
}

#if ! JUCE_WINDOWS
// The app offers its current sound again and again; a write that failed must not count as saved.
void failedSettingsWriteTests()
{
    std::printf ("settings that cannot be written\n");
    const auto folder = ui::UserSettings::folder();
    folder.deleteRecursively();
    CHECK (folder.createDirectory().wasOk());
    ui::KeptSetting kept ("app_patch");
    kept.offer ("yesterday");
    const auto path = folder.getFullPathName();
    CHECK (::chmod (path.toRawUTF8(), 0500) == 0);
    kept.offer ("today");
    CHECK (ui::UserSettings::get ("app_patch") == "yesterday");
    CHECK (::chmod (path.toRawUTF8(), 0700) == 0);
    kept.offer ("today");  // the same sound once more, as the app does at quit
    CHECK (ui::UserSettings::get ("app_patch") == "today");
    folder.deleteRecursively();
}
#endif

// SPEC-oberflaeche: every control is reachable by Tab and the arrow keys change the sliders.
void collectTabTargets (juce::Component& c, std::vector<juce::Component*>& out)
{
    for (auto* child : c.getChildren())
    {
        if (! child->isVisible() || ! child->isEnabled())
            continue;
        if (dynamic_cast<juce::Slider*> (child) != nullptr || dynamic_cast<juce::TabBarButton*> (child) != nullptr)
            out.push_back (child);
        else
            collectTabTargets (*child, out);
    }
}

void keyboardTests()
{
    std::printf ("keyboard: sliders and tabs\n");
    SqnProcessor p;
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setView (SqnEditor::View::Expert);
    ed.closeTemplatePicker();
    ed.setSize (1100, 700);
    for (int tab = 0; tab <= kTabDice + 1; ++tab)
    {
        if (tab <= kTabDice)
            ed.showTab (tab);
        else
            ed.setView (SqnEditor::View::Simple);
        ed.refreshNow();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
        const auto reached = ed.createKeyboardFocusTraverser()->getAllComponents (&ed);
        std::vector<juce::Component*> targets;
        collectTabTargets (ed, targets);
        CHECK (! targets.empty());
        int missed = 0;
        for (auto* c : targets)
            missed += std::find (reached.begin(), reached.end(), c) == reached.end() ? 1 : 0;
        CHECK (missed == 0);
    }
    ed.setView (SqnEditor::View::Expert);
    auto& master = ed.masterForTest();
    std::vector<juce::Component*> found;
    collectTabTargets (master, found);
    CHECK (found.size() == 1);
    if (found.size() == 1)
    {
        const double before = p.session().document().setting (sqn::Setting::MasterGainDb);
        found[0]->keyPressed (juce::KeyPress (juce::KeyPress::leftKey));
        CHECK (p.session().document().setting (sqn::Setting::MasterGainDb) < before);
    }
}

void programTests (const juce::String& root)
{
    std::printf ("program list\n");
    SqnProcessor p;
    ProgramCounter counter;
    p.addListener (&counter);
    CHECK (p.getNumPrograms() == 128);
    CHECK (p.getCurrentProgram() == 0);
    CHECK (p.getProgramName (0) == juce::String (juce::String (std::getenv ("SQN_LANG")) == "de" ? "Aktueller Klang" : "Current sound"));
    juce::StringArray lines;
    juce::File (root + "/core/tests/program_list.txt").readLines (lines);
    lines.removeEmptyStrings();
    for (int i = lines.size(); --i >= 0;)
        if (lines[i].startsWithChar ('#'))
            lines.remove (i);
    CHECK (lines.size() == 99);  // the frozen list holds ids; a factory preset is named like its id
    for (int i = 0; i < lines.size(); ++i)
        CHECK (p.getProgramName (i + 1).equalsIgnoreCase (lines[i].replaceCharacter ('-', ' ')));
    CHECK (p.getProgramName (100) == "-" && p.getProgramName (127) == "-");

    // Program 0, a free place and nonsense do nothing.
    setMaster (p, -20.0);
    const auto before = stateOf (p);
    const auto depth = p.session().undoDepth();
    for (int i : { 0, 100, 127, 128, -1 })
        p.setCurrentProgram (i);
    CHECK (stateOf (p) == before && p.session().undoDepth() == depth && counter.changes == 0);

    // A factory preset: one undo step, the master stays, the host hears of the number.
    p.setCurrentProgram (1);
    CHECK (nameOf (p) == "Kick" && juce::exactlyEqual (master (p), -20.0) && p.getCurrentProgram() == 1 && counter.changes == 1);
    CHECK (p.session().undoDepth() == depth + 1 && p.presets().key() == "factory:kick");
    p.undo();
    CHECK (stateOf (p) == before && p.getCurrentProgram() == 0 && counter.changes == 2);
    p.redo();
    CHECK (p.getCurrentProgram() == 1);
    p.presets().load (*sqn::programPreset (4));  // picked in SQN: the same number
    CHECK (p.getCurrentProgram() == 4 && nameOf (p) == "Pad");

    // From another thread it goes over to the message thread.
    std::atomic<bool> done { false };
    juce::Thread::launch ([&] { p.setCurrentProgram (2); done = true; });
    pumpUntil ([&] { return done.load(); });
    CHECK (done && nameOf (p) == "Bass" && p.getCurrentProgram() == 2);

    // Automation moves values: no "changed" mark, the program stays.
    for (auto* q : p.hostParams())
        if (q->spec.id == "m1")
            q->setValueNotifyingHost (0.77f);
    p.pollHostParams();
    CHECK (! p.presets().modified() && p.getCurrentProgram() == 2);

    // A loaded project is "current sound", and a host that then picks program 0 changes nothing.
    const auto project = stateOf (p);
    p.setStateInformation (project.data(), static_cast<int> (project.size()));
    CHECK (p.getCurrentProgram() == 0 && stateOf (p) == project);
    p.setCurrentProgram (0);
    CHECK (stateOf (p) == project);
    p.removeListener (&counter);
}

void editorPathTests()
{
    std::printf ("editor paths keep the master volume (V16)\n");
    SqnProcessor p;
    p.startChoiceDone();
    p.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    setMaster (p, -23.0);
    const auto& list = sqn::builtinPresets();
    for (int i = 0; i < static_cast<int> (list.size()); ++i)
    {
        ed.applyPresetChoice (i + 1);
        CHECK (nameOf (p) == list[static_cast<size_t> (i)].doc.name && juce::exactlyEqual (master (p), -23.0) && ! p.presets().modified());
    }
    p.presets().loadSound (sqn::builtinTemplates().front().doc);  // what the start picker calls
    CHECK (juce::exactlyEqual (master (p), -23.0) && p.presets().key().empty());

    // "Load patch file" brings its own master.
    auto d = sqn::initDocument();
    d.settings[static_cast<size_t> (sqn::Setting::MasterGainDb)] = -3.0;
    const juce::File f = ui::UserSettings::folder().getChildFile ("elsewhere.sqnpatch");
    f.replaceWithText (juce::String::fromUTF8 (sqn::serializePatch (d).c_str()), false, false, "\n");
    ed.loadPatchFile (f);
    CHECK (juce::exactlyEqual (master (p), -3.0) && ! p.presets().modified());
}

void libraryTests()
{
    std::printf ("block library next to the presets\n");
    SqnProcessor p;
    p.startChoiceDone();
    p.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setSize (960, 600);
    ed.setView (SqnEditor::View::Expert);  // the library belongs to the expert view
    p.presets().load (*sqn::programPreset (1));
    setMaster (p, -17.0);
    ed.openLibrary();
    auto* lib = ed.libraryPanel();
    CHECK (lib != nullptr);
    if (lib == nullptr)
        return;
    int row = -1;
    for (int i = 0; i < lib->rowCount() && row < 0; ++i)
        if (lib->rowInfo (i).kind == ui::LibraryPanel::RowInfo::Kind::Sound)
            row = i;
    CHECK (row >= 0 && lib->listenButton (row) != nullptr && lib->useButton (row) != nullptr);
    if (row < 0)
        return;

    // "Listen" leaves the sound, its origin and the history alone.
    const auto before = stateOf (p);
    const auto depth = p.session().undoDepth();
    lib->listenButton (row)->onClick();
    CHECK (p.previewPlaying() && stateOf (p) == before && p.session().undoDepth() == depth && p.presets().key() == "factory:kick" && ! p.presets().modified());

    // Loading a whole sound: like the start picker, no origin, the master stays, one undo step. (It closes the library.)
    lib->useButton (row)->onClick();
    CHECK (stateOf (p) != before && p.presets().key().empty() && p.getCurrentProgram() == 0 && ! p.presets().modified());
    CHECK (juce::exactlyEqual (master (p), -17.0) && p.session().undoDepth() == depth + 1);
    p.undo();
    CHECK (stateOf (p) == before && p.presets().key() == "factory:kick" && p.getCurrentProgram() == 1);
}

// ---- the browser (section 13: without a window, its own folder and its own trash)
// Also delivers everything posted up to then: on a busy machine the loop can use up its time without handling a message (ui_tests.cpp).
void pump (int ms = 30)
{
    auto* mm = juce::MessageManager::getInstance();
    mm->runDispatchLoopUntil (ms);
    const auto delivered = std::make_shared<bool> (false);
    juce::MessageManager::callAsync ([delivered] { *delivered = true; });
    while (! *delivered && mm->runDispatchLoopUntil (1)) {}
}
// ---------------------------------------------------------------- what the manual click lists asked a person to check in a DAW
// A transport as a host shows it to the plug-in.
struct FakePlayHead : juce::AudioPlayHead
{
    bool playing = true;
    double ppq = 0.0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (120.0);
        i.setPpqPosition (ppq);
        i.setIsPlaying (playing);
        return i;
    }
};

// Appends `blocks` blocks of 512 samples (left channel) to `out`; `midi` goes into the first one.
void record (SqnProcessor& p, std::vector<float>& out, int blocks, juce::MidiBuffer midi = {}, FakePlayHead* head = nullptr)
{
    juce::AudioBuffer<float> b (2, 512);
    for (int i = 0; i < blocks; ++i)
    {
        juce::MidiBuffer m;
        if (i == 0)
            m.swapWith (midi);
        p.processBlock (b, m);
        out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 512);
        if (head != nullptr && head->playing)
            head->ppq += 512.0 / 48000.0 * 2.0;
    }
}

float peakIn (const std::vector<float>& x, size_t from, size_t to)
{
    float m = 0.0f;
    for (size_t i = from; i < juce::jmin (to, x.size()); ++i)
        m = juce::jmax (m, std::abs (x[i]));
    return m;
}

// Largest second difference: a click stands out from what the sound does on its own.
float stepIn (const std::vector<float>& x, size_t from, size_t to)
{
    float m = 0.0f;
    for (size_t i = juce::jmax (from, size_t (2)); i < juce::jmin (to, x.size()); ++i)
        m = juce::jmax (m, std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
    return m;
}

void reverbOn (SqnProcessor& p)
{
    CHECK (p.execute (sqn::SetSetting { sqn::Setting::ReverbOn, 1.0 }).ok);
    CHECK (p.execute (sqn::SetSetting { sqn::Setting::ReverbMix, 0.4 }).ok);
}

// Click list "live-hall": the transport stops in the middle of a note. The note releases, the reverb rings out by itself.
void transportStopTests()
{
    std::printf ("the reverb rings out when the transport stops\n");
    SqnProcessor p;
    FakePlayHead head;
    p.setPlayHead (&head);
    p.presets().load (*sqn::programPreset (4));  // Pad
    reverbOn (p);
    p.prepareToPlay (48000.0, 512);
    std::vector<float> x;
    record (p, x, 180, down(), &head);
    const size_t stop = x.size();
    head.playing = false;
    record (p, x, 750, up(), &head);  // 8 s: Live ends the clip's notes when it stops
    CHECK (peakIn (x, stop - 9600, stop) > 0.01f);
    CHECK (peakIn (x, stop + 24000, stop + 48000) > 0.005f);                 // still there half a second later: not cut off
    CHECK (stepIn (x, stop - 480, stop + 4800) <= 1.5f * stepIn (x, stop - 9600, stop - 480) + 0.002f);
    CHECK (peakIn (x, x.size() - 9600, x.size()) < 1.0e-3f);                 // and it ends: nothing hangs
    head.playing = true;
    head.ppq = 0.0;
    std::vector<float> again;
    record (p, again, 100, down(), &head);
    CHECK (peakIn (again, 0, again.size()) > 0.01f);
}

// Phase 2 row 7.8 and phase 3 row 3.7, as far as they go without a DAW: an offline render gives the same samples as playing,
// and the tail length the plug-in reports (a host renders that much past the clip) holds all of the reverb.
void offlineRenderTests()
{
    std::printf ("an offline render sounds like playing, the reported tail holds the reverb\n");
    SqnProcessor live, bounce;
    for (auto* q : { &live, &bounce })
    {
        q->presets().load (*sqn::programPreset (2));  // Bass
        reverbOn (*q);
        CHECK (q->execute (sqn::SetSetting { sqn::Setting::DelayOn, 1.0 }).ok);
    }
    bounce.setNonRealtime (true);
    live.prepareToPlay (48000.0, 512);
    bounce.prepareToPlay (48000.0, 512);
    const double tail = bounce.getTailLengthSeconds();
    CHECK (tail > 1.0 && tail < 9.0);
    std::vector<float> a, b;
    const int after = static_cast<int> ((tail + 2.0) * 48000.0 / 512.0);
    for (auto [q, x] : { std::pair { &live, &a }, std::pair { &bounce, &b } })
    {
        record (*q, *x, 24, down());
        record (*q, *x, after, up());
    }
    CHECK (a.size() == b.size() && std::equal (a.begin(), a.end(), b.begin()));
    const size_t off = 24 * 512;
    const size_t end = off + static_cast<size_t> ((0.5 + tail) * 48000.0);  // half a second for the note's own release
    const float loud = peakIn (b, 0, off);
    CHECK (loud > 0.05f && peakIn (b, off + 48000, off + 72000) > 0.001f * loud);  // the export holds the reverb
    CHECK (end < b.size() && peakIn (b, end, b.size()) < 0.001f * loud);           // below -60 dB after the reported length
}

// What a host records: the edits of each parameter that the plug-in reports.
struct HostEdits : juce::AudioProcessorParameter::Listener
{
    std::map<int, int> begins, ends, values;
    void parameterValueChanged (int i, float) override { ++values[i]; }
    void parameterGestureChanged (int i, bool starting) override { ++(starting ? begins : ends)[i]; }
    void clear() { begins.clear(), ends.clear(), values.clear(); }
};

// Phase 3 row 3.4 (a track on "Latch" records while the preset changes) and phase 2 row 11.7 (the slot switch is recorded as
// automation, and an automated switch fades).
void recordedAutomationTests()
{
    std::printf ("what a host records from the plug-in\n");
    SqnProcessor p;
    p.prepareToPlay (48000.0, 512);
    HostEdits edits;
    for (auto* q : p.hostParams())
        q->addListener (&edits);
    std::vector<float> before;
    for (auto* q : p.hostParams())
        before.push_back (q->get());

    // A preset change: one closed edit for each parameter whose value changes, nothing for the others, and then silence.
    // A parameter that stays "touched" or keeps sending would be written on by a latched track.
    p.presets().load (*sqn::programPreset (2));
    int moved = 0;
    const auto params = p.hostParams();
    for (size_t n = 0; n < params.size(); ++n)
    {
        const int i = params[n]->getParameterIndex();
        const int expected = std::abs (params[n]->get() - before[n]) > 1.0e-6f ? 1 : 0;
        moved += expected;
        CHECK (edits.begins[i] == expected && edits.ends[i] == expected && edits.values[i] == expected);
    }
    CHECK (moved > 3);
    edits.clear();
    std::vector<float> x;
    for (int i = 0; i < 20; ++i)
    {
        record (p, x, 5);
        pump (30);
    }
    int later = 0;
    for (const auto* m : { &edits.begins, &edits.ends, &edits.values })
        for (const auto& [index, count] : *m)
            later += count;
    CHECK (later == 0);

    // The switch of the first slot, used in the plug-in, reaches the host as one edit.
    p.presets().loadSound (sqn::initDocument());
    SqnParam* slotOn[8] = {};
    for (auto* q : p.hostParams())
        for (int s = 0; s < 8; ++s)
            if (q->spec.id == "slot" + std::to_string (s + 1) + "_on")
                slotOn[s] = q;
    const auto& slots = p.session().document().slots;
    int osc = -1;
    for (size_t s = 0; s < slots.size() && osc < 0; ++s)
        if (slots[s].role == sqn::Role::Osc)
            osc = static_cast<int> (s);
    CHECK (osc >= 0 && slotOn[osc] != nullptr);
    if (osc < 0 || slotOn[osc] == nullptr)
        return;
    auto& on = *slotOn[osc];
    const int index = on.getParameterIndex();
    edits.clear();
    CHECK (p.execute (sqn::SetSlotOption { slots[static_cast<size_t> (osc)].id, sqn::SlotOption::Bypass, 1 }).ok);
    CHECK (edits.begins[index] == 1 && edits.ends[index] == 1 && edits.values[index] == 1 && on.get() == 0.0f);
    CHECK (p.execute (sqn::SetSlotOption { slots[static_cast<size_t> (osc)].id, sqn::SlotOption::Bypass, 0 }).ok);
    CHECK (on.get() == 1.0f);

    // Moved by the host's automation while a note sounds: off, then on again, faded both ways.
    std::vector<float> y;
    record (p, y, 40, down());
    const size_t offAt = y.size();
    static_cast<juce::AudioProcessorParameter&> (on).setValue (0.0f);
    record (p, y, 40);
    const size_t onAt = y.size();
    static_cast<juce::AudioProcessorParameter&> (on).setValue (1.0f);
    record (p, y, 40);
    const float steady = stepIn (y, offAt - 9600, offAt);
    CHECK (peakIn (y, offAt - 4800, offAt) > 0.05f);
    CHECK (peakIn (y, onAt - 4800, onAt) < 1.0e-4f);
    CHECK (peakIn (y, y.size() - 4800, y.size()) > 0.05f);
    CHECK (stepIn (y, offAt, offAt + 4800) <= 1.5f * steady + 0.002f);
    CHECK (stepIn (y, onAt, onAt + 4800) <= 1.5f * steady + 0.002f);
    for (auto* q : p.hostParams())
        q->removeListener (&edits);
}

// Phase 2 row 7.10 and phase 3 rows 3.5 and 4.2: a saved project or host preset is the plug-in's state. In a fresh instance
// the effects, the renamed controls, every value the host shows and the sound are those that were saved.
void stateKeepsEverythingTests()
{
    std::printf ("a saved state brings names, effects, values and sound into a fresh instance\n");
    SqnProcessor a, b;
    a.prepareToPlay (48000.0, 512);
    a.presets().load (*sqn::programPreset (2));
    CHECK (a.execute (sqn::RenameParam { sqn::ParamKind::Knob, 0, "Cutoff" }).ok);
    CHECK (a.execute (sqn::RenameParam { sqn::ParamKind::Macro, 0, "Wobble" }).ok);
    reverbOn (a);
    CHECK (a.execute (sqn::SetSetting { sqn::Setting::DelayOn, 1.0 }).ok);
    CHECK (a.execute (sqn::SetSetting { sqn::Setting::DelayFeedback, 0.6 }).ok);
    CHECK (a.execute (sqn::SetSetting { sqn::Setting::ChorusOn, 1.0 }).ok);
    for (auto* q : a.hostParams())
        if (q->spec.id == "m1" || q->spec.id == "k1")
            q->setValueNotifyingHost (0.83f);
    a.pollHostParams();
    const auto saved = stateOf (a);

    b.prepareToPlay (48000.0, 512);
    b.setStateInformation (saved.data(), static_cast<int> (saved.size()));
    CHECK (stateOf (b) == saved);
    const auto pa = a.hostParams(), pb = b.hostParams();
    CHECK (pa.size() == pb.size() && ! pa.empty());
    int renamed = 0;
    for (size_t i = 0; i < pa.size() && i < pb.size(); ++i)
    {
        CHECK (pa[i]->getName (64) == pb[i]->getName (64));
        CHECK (std::abs (pa[i]->get() - pb[i]->get()) < 1.0e-6f);
        renamed += pb[i]->getName (64) == "Cutoff" || pb[i]->getName (64) == "Wobble" ? 1 : 0;
    }
    CHECK (renamed == 2);
    a.prepareToPlay (48000.0, 512);
    b.prepareToPlay (48000.0, 512);
    a.reset();
    b.reset();
    std::vector<float> x, y;
    record (a, x, 100, down());
    record (b, y, 100, down());
    float diff = 0.0f;
    for (size_t i = 0; i < x.size(); ++i)
        diff = juce::jmax (diff, std::abs (x[i] - y[i]));
    CHECK (peakIn (x, 0, x.size()) > 0.02f && diff < 1.0e-4f);
}

void press (juce::Button& b)
{
    CHECK (b.isEnabled() && b.onClick != nullptr);
    if (b.isEnabled() && b.onClick)
        b.onClick();
    pump (10);
}

// Nothing sticks out, nothing overlaps, every button and box says its whole text and has a tooltip.
void layout (juce::Component& c, const juce::String& where, juce::StringArray& problems)
{
    std::vector<juce::Component*> kids;
    for (auto* k : c.getChildren())
        if (k->isVisible() && ! k->getBounds().isEmpty())
            kids.push_back (k);
    for (size_t i = 0; i < kids.size(); ++i)
    {
        auto* k = kids[i];
        if (! c.getLocalBounds().contains (k->getBounds()))
            problems.add (where + ": sticks out: " + k->getTitle() + " " + k->getBounds().toString());
        for (size_t j = i + 1; j < kids.size(); ++j)
        {
            const auto o = k->getBounds().getIntersection (kids[j]->getBounds());
            if (o.getWidth() > 1 && o.getHeight() > 1)
                problems.add (where + ": overlap " + k->getBounds().toString() + " and " + kids[j]->getBounds().toString());
        }
        if (auto* b = dynamic_cast<juce::TextButton*> (k))
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (b->getLookAndFeel().getTextButtonFont (*b, b->getHeight()), b->getButtonText(), 0.0f, 0.0f);
            if (ga.getBoundingBox (0, -1, true).getWidth() > static_cast<float> (b->getWidth()) - 4.0f)
                problems.add (where + ": text cut off: " + b->getButtonText() + " in " + juce::String (b->getWidth()));
        }
        if (dynamic_cast<juce::Button*> (k) != nullptr || dynamic_cast<juce::ComboBox*> (k) != nullptr)
            if (auto* t = dynamic_cast<juce::TooltipClient*> (k); t != nullptr && t->getTooltip().isEmpty())
                problems.add (where + ": no tooltip: " + k->getTitle() + " " + k->getName());
        if (dynamic_cast<juce::ListBox*> (k) == nullptr && dynamic_cast<juce::TextEditor*> (k) == nullptr && dynamic_cast<juce::ComboBox*> (k) == nullptr
            && dynamic_cast<juce::Button*> (k) == nullptr)
            layout (*k, where, problems);
    }
}

struct BrowserRig
{
    SqnProcessor proc;
    FolderTrash trash;
    std::unique_ptr<juce::AudioProcessorEditor> base;
    SqnEditor* ed = nullptr;
    const juce::File folder = ui::UserSettings::folder().getChildFile ("Presets");
    BrowserRig()
    {
        trash.dir = ui::UserSettings::folder().getChildFile ("test-trash");
        proc.presetService().setTrash (trash);
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        base.reset (proc.createEditor());
        ed = static_cast<SqnEditor*> (base.get());
        ed->setDisplayForTest ({ 0, 0, 3840, 2160 });
        ed->setSize (960, 600);
    }
    void settle()  // every file job that was asked for is done and shown
    {
        bool done = false;
        proc.presetService().run ({}, [&done] { done = true; });
        pumpUntil ([&done] { return done; });
        pumpUntil ([this] { return ed->presetBrowser() == nullptr || ed->presetBrowser()->shownList() == proc.presetService().list().get(); });
        ed->refreshNow();
    }
    ui::PresetBrowser& open()
    {
        ed->openPresets();
        settle();
        return *ed->presetBrowser();
    }
    bool load (const juce::String& name)
    {
        auto& b = *ed->presetBrowser();
        const int row = b.findRow (name);
        if (row >= 0)
            b.activate (row);
        pump (10);
        return row >= 0;
    }
    juce::File file (const juce::String& name) const { return folder.getChildFile (name + ".sqnpatch"); }
    int inTrash() const { return trash.dir.getNumberOfChildFiles (juce::File::findFiles); }
};

std::string patchText (const std::string& name, const char* amp = "gate")
{
    auto d = sqn::initDocument();
    d.name = name;
    d.meta.tags = { "lead", "dark" };
    d.meta.author = "Ada";
    d.meta.description = "A test sound [not](a link)";
    d.slots.back().formula = amp;
    return sqn::serializePatch (d);
}

// The mark of a preset saved by an AI (spec 3b): the button only if there is one, the details, and taking it off.
void aiMarkTests()
{
    std::printf ("preset browser: by AI\n");
    ui::UserSettings::folder().deleteRecursively();
    BrowserRig rig;
    auto* b = &rig.open();
    CHECK (b->findRow ("Bass") >= 0 && ! b->aiButton().isVisible());

    auto made = sqn::initDocument();
    made.name = "Machine";
    made.meta.tags = { "bass", sqn::kAiTag };
    rig.folder.createDirectory();
    rig.file ("Machine").replaceWithText (juce::String::fromUTF8 (sqn::serializePatch (made).c_str()), false, false, "\n");
    const auto bytes = rig.file ("Machine").loadFileAsString();
    rig.proc.presetService().refresh();
    rig.settle();
    CHECK (b->findRow ("Machine") >= 0 && b->aiButton().isVisible() && ! b->aiButton().getToggleState());
    press (b->aiButton());
    CHECK (b->aiButton().getToggleState() && b->findRow ("Machine") >= 0 && b->findRow ("Bass") < 0);
    CHECK (rig.load ("Machine") && b->detailText().contains (ui::tr (ui::Text::preset_ai_only)) && rig.file ("Machine").loadFileAsString() == bytes);

    // Saved again under a new name the mark stays, unless the person takes it off.
    press (b->footerButton ("saveAs"));
    int box = -1;
    for (int i = 0; i < static_cast<int> (sqn::kTags.size()) - sqn::kCategoryCount; ++i)
        if (b->sheet().tagBox (i).getName() == sqn::kAiTag)
            box = i;
    CHECK (box >= 0 && b->sheet().tagBox (box).isVisible() && b->sheet().tagBox (box).getToggleState());
    b->sheet().nameField().setText ("Machine edited", false);
    press (b->sheet().answerButton (0));
    rig.settle();
    CHECK (sqn::hasAiTag (rig.proc.session().document().meta.tags) && b->findRow ("Machine edited") >= 0);
    press (b->footerButton ("saveAs"));
    b->sheet().tagBox (box).setToggleState (false, juce::dontSendNotification);
    b->sheet().nameField().setText ("Mine now", false);
    press (b->sheet().answerButton (0));
    rig.settle();
    CHECK (! sqn::hasAiTag (rig.proc.session().document().meta.tags) && b->findRow ("Mine now") < 0);  // filtered out

    // A sound without the mark is not offered it.
    press (b->aiButton());
    CHECK (rig.load ("Bass") && ! b->detailText().contains (ui::tr (ui::Text::preset_ai_only)));
    press (b->footerButton ("saveAs"));
    CHECK (b->sheet().isVisible() && ! b->sheet().tagBox (box).isVisible());
    b->sheet().dismiss();
}

void browserTests()
{
    std::printf ("preset browser\n");
    ui::UserSettings::folder().deleteRecursively();
    BrowserRig rig;
    auto& ed = *rig.ed;
    auto& p = rig.proc;
    setMaster (p, -18.5);

    // The name opens it, Esc closes it; search and filters stay until the window closes.
    ed.presetNameButton().onClick();
    CHECK (ed.presetBrowser() != nullptr);
    auto* b = &rig.open();
    ed.addToDesktop (0);  // the keyboard focus needs a window
    ed.setVisible (true);
    // In a question the focus starts on the last answer, the way out, and Enter presses what has the focus.
    auto enterCancels = [&]
    {
        auto& cancel = b->sheet().answerButton (b->sheet().answerCount() - 1);
        pumpUntil ([&] { return cancel.hasKeyboardFocus (false); });
        CHECK (cancel.hasKeyboardFocus (false) && cancel.getButtonText() == ui::tr (ui::Text::preset_cancel));
        if (auto* focused = juce::Component::getCurrentlyFocusedComponent())
            focused->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        pumpUntil ([&] { return ! b->sheet().isVisible(); });
        rig.settle();
        CHECK (! b->sheet().isVisible());
    };
    CHECK (b->findRow ("Kick") >= 0 && b->findRow ("Bass") >= 0 && b->findRow ("Init") < 0 && ! b->footerButton ("back").isEnabled());
    CHECK (rig.load ("Bass") && nameOf (p) == "Bass" && juce::exactlyEqual (master (p), -18.5) && ed.presetBrowser() != nullptr);
    CHECK (ed.presetNameButton().getButtonText() == "Bass" && b->detailText().startsWith ("Bass"));

    // Save on a factory preset asks for a name; a factory name is taken and a free one is offered.
    press (b->footerButton ("save"));
    CHECK (b->sheet().isVisible() && b->sheet().isForm() && b->sheet().nameField().getText() == "Bass");
    press (b->sheet().answerButton (0));
    rig.settle();
    CHECK (b->sheet().isVisible() && b->sheet().noteText().contains ("SQN-R004") && b->sheet().nameField().getText() == "Bass 2");
    b->sheet().nameField().setText ("My Bass", false);
    b->sheet().authorField().setText ("me", false);
    b->sheet().descriptionField().setText ("mine\ntwo lines", false);
    b->sheet().categoryBox().setSelectedId (2 + sqn::tagIndex ("bass"), juce::dontSendNotification);
    b->sheet().tagBox (0).setToggleState (true, juce::dontSendNotification);
    press (b->sheet().answerButton (0));
    rig.settle();
    CHECK (! b->sheet().isVisible() && rig.file ("My Bass").existsAsFile() && nameOf (p) == "My Bass" && p.presets().canSave());
    CHECK (p.session().document().meta.author == "me" && ed.presetNameButton().getButtonText() == "My Bass");
    CHECK ((p.session().document().meta.tags.front() == "bass") && p.session().document().meta.tags.size() >= 2);

    // The mark, back to original, A/B.
    p.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.11f });
    rig.settle();
    CHECK (ed.presetNameButton().getButtonText() == "My Bass *" && b->footerButton ("back").isEnabled());
    press (b->footerButton ("copy"));
    press (b->footerButton ("back"));
    CHECK (! p.presets().modified() && ! b->footerButton ("back").isEnabled());
    press (b->footerButton ("b"));
    CHECK (p.presets().ab() == 1 && p.presets().modified() && b->footerButton ("b").getToggleState() && juce::exactlyEqual (master (p), -18.5));
    press (b->footerButton ("a"));
    CHECK (p.presets().ab() == 0 && ! p.presets().modified());

    // A switch with changes says so; Undo brings them back.
    p.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.12f });
    CHECK (rig.load ("Kick") && b->messageText() == ui::tr (ui::Text::preset_discarded));
    p.undo();
    rig.settle();
    CHECK (nameOf (p) == "My Bass" && p.presets().modified());

    // A double click loads once (the notice about lost changes stays) and closes; on the heart it only marks. One click leaves it open.
    {
        const auto click = [&] (const juce::String& name, int x, int clicks)
        {
            auto& box = ed.presetBrowser()->listBox();
            const int row = ed.presetBrowser()->findRow (name);
            box.scrollToEnsureRowIsOnscreen (row);
            auto* c = box.getComponentAt (box.getRowPosition (row, true).getCentre());  // the row itself: it passes the clicks on
            CHECK (row >= 0 && c != nullptr && c != &box);
            if (c == nullptr)
                return;
            const auto now = juce::Time::getCurrentTime();
            const juce::Point<float> at (static_cast<float> (x), 5.0f);
            for (int n = 1; n <= clicks; ++n)
            {
                const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c, now, at, now, n, false);
                c->mouseDown (e);
                c->mouseUp (e);
                if (n == 2)
                    c->mouseDoubleClick (e);
            }
            pump (30);
        };
        const auto depth = p.session().undoDepth();
        click ("Kick", 60, 1);
        CHECK (ed.presetBrowser() != nullptr && nameOf (p) == "Kick" && p.session().undoDepth() == depth + 1);
        p.undo();
        rig.settle();
        CHECK (nameOf (p) == "My Bass" && p.presets().modified());
        click ("Kick", 5, 2);
        rig.settle();
        CHECK (ed.presetBrowser() != nullptr && nameOf (p) == "My Bass" && p.presetService().list()->favourites.size() == 1);
        click ("Kick", 5, 1);
        rig.settle();
        CHECK (p.presetService().list()->favourites.empty());
        click ("Kick", 60, 2);
        CHECK (ed.presetBrowser() == nullptr && nameOf (p) == "Kick" && p.session().undoDepth() == depth + 1);
        CHECK (ed.statusText().contains (ui::tr (ui::Text::preset_discarded)));
        p.undo();
        b = &rig.open();
        CHECK (nameOf (p) == "My Bass" && p.presets().modified());
    }

    // Save writes over the own preset without a question.
    press (b->footerButton ("save"));
    rig.settle();
    CHECK (! b->sheet().isVisible() && ! p.presets().modified() && rig.inTrash() == 0);

    // Another own preset has the name: the question names both, the old file goes to the trash.
    press (b->footerButton ("saveAs"));
    b->sheet().nameField().setText ("Second", false);
    press (b->sheet().answerButton (0));
    rig.settle();
    press (b->footerButton ("saveAs"));
    b->sheet().nameField().setText ("my bass", false);
    press (b->sheet().answerButton (0));
    rig.settle();
    CHECK (b->sheet().isVisible() && ! b->sheet().isForm() && b->sheet().answerCount() == 3);
    CHECK (b->sheet().questionText().contains ("my bass") && b->sheet().questionText().contains ("My Bass.sqnpatch"));
    b->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));  // Esc: nothing happens to any file
    rig.settle();
    CHECK (! b->sheet().isVisible() && rig.inTrash() == 0 && rig.file ("My Bass").existsAsFile() && ed.presetBrowser() != nullptr);
    press (b->footerButton ("saveAs"));
    b->sheet().nameField().setText ("my bass", false);
    press (b->sheet().answerButton (0));
    rig.settle();
    // Enter belongs to the way out: the focus starts on "Cancel", and nothing is overwritten.
    enterCancels();
    CHECK (rig.inTrash() == 0);
    press (b->footerButton ("saveAs"));
    b->sheet().nameField().setText ("my bass", false);
    press (b->sheet().answerButton (0));
    rig.settle();
    press (b->sheet().answerButton (0));  // overwrite
    rig.settle();
    CHECK (rig.inTrash() == 1 && nameOf (p) == "my bass" && ! b->sheet().isVisible());

    // Rename: the file, the name in the header and the favourite follow.
    press (b->favouriteButton());
    rig.settle();
    CHECK (b->targetIsOwn() && p.presetService().list()->favourites.size() == 1);
    ed.applyPresetChoice (1004);
    CHECK (b->sheet().isVisible() && b->sheet().isForm() && ! b->sheet().categoryBox().isVisible());
    b->sheet().nameField().setText ("Deep", false);
    press (b->sheet().answerButton (0));
    rig.settle();
    CHECK (rig.file ("Deep").existsAsFile() && nameOf (p) == "Deep" && ed.presetNameButton().getButtonText() == "Deep");
    CHECK (p.presetService().list()->favourites == std::set<std::string> { "user:Deep.sqnpatch" });

    // Favourites only, then previous and next through that filtered list, around the ends.
    press (b->favouritesButton());
    CHECK (b->findRow ("Deep") >= 0 && b->findRow ("Kick") < 0);
    b->toggleTag ("dark");
    CHECK (b->findRow ("Deep") < 0 && b->tagsButton().getButtonText().startsWith ("1 "));
    b->toggleTag ("dark");
    press (b->favouritesButton());
    press (b->originButton (1));
    press (b->categoryButton (1 + sqn::tagIndex ("bass")));
    CHECK (b->findRow ("Bass") >= 0 && b->findRow ("Kick") < 0 && b->findRow ("Deep") < 0);
    press (b->categoryButton (0));
    ed.closePresets();
    ed.stepPreset (1);  // "Deep" is not among the factory presets: the first one
    CHECK (nameOf (p) == "Fold Kick");
    ed.presetArrow (-1).onClick();  // around the start to the last
    CHECK (nameOf (p) == "Wrist Wax");
    ed.presetArrow (1).onClick();
    CHECK (nameOf (p) == "Fold Kick" && juce::exactlyEqual (master (p), -18.5));

    // Search in both languages; umlaut dots and case do not count. The filters are still there after reopening.
    b = &rig.open();
    CHECK (b->originButton (1).getToggleState());
    press (b->originButton (0));
    ui::setLangEnvIgnoredForTests (true);
    const auto before = ui::langChoice();
    for (auto choice : { ui::LangChoice::De, ui::LangChoice::En })
    {
        ui::setLangChoice (choice);
        pump (30);
        // The field tells of a change with a message of its own: wait for the list.
        auto searchFor = [&] (const char* text, const std::function<bool()>& shows)
        {
            b->searchField().setText (juce::String::fromUTF8 (text), true);
            pumpUntil (shows);
            CHECK (shows());
        };
        auto everything = [&] { return b->findRow ("Pad") >= 0 && b->findRow ("Kick") >= 0; };
        for (const char* word : { "flache", "PAD", "Fläche" })
        {
            searchFor (word, [&] { return b->findRow ("Pad") >= 0 && b->findRow ("Kick") < 0; });
            searchFor ("", everything);
        }
        searchFor ("ada", [&] { return b->findRow ("Second") < 0; });  // the author of "Second" is "me"
        searchFor ("no such thing", [&] { return b->findRow ("Pad") < 0 && b->rowText (b->rowCount() - 1) == ui::tr (ui::Text::preset_nothing_found); });
        searchFor ("", everything);
    }
    ui::setLangChoice (before);
    ui::setLangEnvIgnoredForTests (false);
    pump (30);

    // A file changed outside: the sound stays, the name is marked, "Save" asks first.
    CHECK (rig.load ("Deep") && ! p.presets().modified (p.presetService().list().get()));
    const auto heard = stateOf (p);
    rig.file ("Deep").replaceWithText (juce::String::fromUTF8 (patchText ("Deep", "0").c_str()), false, false, "\n");
    pumpUntil ([&] { return ed.presetNameButton().getButtonText() == "Deep *"; });  // the open browser looks about once a second
    CHECK (ed.presetNameButton().getButtonText() == "Deep *" && stateOf (p) == heard);
    press (b->footerButton ("save"));
    rig.settle();
    CHECK (b->sheet().isVisible() && b->sheet().questionText().contains ("SQN-R006"));
    press (b->sheet().answerButton (0));
    rig.settle();
    CHECK (rig.inTrash() == 2 && ! p.presets().modified (p.presetService().list().get()));

    // Delete asks, and goes to the trash.
    ed.applyPresetChoice (1005);
    CHECK (b->sheet().isVisible() && b->sheet().answerCount() == 2 && rig.file ("Deep").existsAsFile());
    enterCancels();
    CHECK (rig.file ("Deep").existsAsFile() && rig.inTrash() == 2);
    ed.applyPresetChoice (1005);
    press (b->sheet().answerButton (0));
    rig.settle();
    CHECK (! rig.file ("Deep").existsAsFile() && rig.inTrash() == 3 && b->findRow ("Deep") < 0 && b->messageText() == ui::tr (ui::Text::preset_deleted));

    // Import of several files by drop: copied, counted, the broken one refused, none loaded; one alone is loaded.
    const juce::File in = ui::UserSettings::folder().getChildFile ("in");
    in.createDirectory();
    auto make = [&in] (const char* file, const std::string& text) { in.getChildFile (file).replaceWithText (juce::String::fromUTF8 (text.c_str()), false, false, "\n"); return in.getChildFile (file).getFullPathName(); };
    const juce::StringArray several { make ("one.sqnpatch", patchText ("One")), make ("two.sqnpatch", patchText ("Two")), make ("bad.sqnpatch", "{") };
    CHECK (ed.isInterestedInFileDrag (several) && ! ed.isInterestedInFileDrag ({ "/x/y.wav" }));
    const auto loaded = nameOf (p);
    ed.filesDropped (several, 0, 0);
    rig.settle();
    CHECK (b->findRow ("One") >= 0 && b->findRow ("Two") >= 0 && nameOf (p) == loaded);
    CHECK (b->messageText().contains ("2") && b->messageText().contains ("SQN-R007"));
    ed.filesDropped ({ make ("three.sqnpatch", patchText ("Three")) }, 0, 0);
    rig.settle();
    CHECK (nameOf (p) == "Three" && juce::exactlyEqual (master (p), -18.5));

    // Files that cannot be read are listed at the end with their ID; texts from files are plain text.
    rig.folder.getChildFile ("broken.sqnpatch").replaceWithText ("{");
    rig.settle();
    bool header = false, note = false;
    for (int i = 0; i < b->rowCount(); ++i)
    {
        header = header || b->rowText (i) == ui::tr (ui::Text::preset_unreadable, { { "n", "1" } });
        note = note || b->rowText (i).startsWith ("broken.sqnpatch: SQN-");
    }
    CHECK (header && note);
    CHECK (rig.load ("Three") && b->detailText().contains ("A test sound [not](a link)"));

    // A search says where it found the word: the row is told with the place, the plain name without.
    b->searchField().setText ("ada", true);
    rig.settle();
    const int three = b->findRow ("Three");
    CHECK (three >= 0 && b->listBox().getListBoxModel()->getNameForRow (three) == "Three, " + ui::tr (ui::Text::preset_field_author) + ": Ada");
    b->searchField().setText ("three", true);
    rig.settle();
    CHECK (b->listBox().getListBoxModel()->getNameForRow (b->findRow ("Three")) == "Three");
    b->searchField().setText ({}, true);
    rig.settle();

    // Keyboard alone: arrows choose and load, Enter loads at once, Cmd+F goes to the search, Esc closes.
    const int kick = b->findRow ("Kick");
    b->listBox().selectRow (kick);
    pump (200);
    CHECK (nameOf (p) == "Three");  // chosen by the program: nothing loads
    const auto depth = p.session().undoDepth();
    const auto next = b->rowText (kick + 1), third = b->rowText (kick + 2);
    CHECK (b->rowPreset (kick + 1) != nullptr && b->rowPreset (kick + 2) != nullptr);
    b->listBox().keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    CHECK (b->listBox().getSelectedRow() == kick + 1 && nameOf (p) == "Three");
    pumpUntil ([&] { return nameOf (p) == next; });
    CHECK (nameOf (p) == next && p.session().undoDepth() == depth + 1 && b->listBox().getSelectedRow() == kick + 1);
    // A held key: only where it stops, one step.
    for (const int key : { juce::KeyPress::upKey, juce::KeyPress::downKey, juce::KeyPress::downKey })
        b->listBox().keyPressed (juce::KeyPress (key));
    pumpUntil ([&] { return nameOf (p) == third; });
    pump (200);
    CHECK (nameOf (p) == third && p.session().undoDepth() == depth + 2);
    b->listBox().keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    b->listBox().keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    b->listBox().keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    CHECK (nameOf (p) == "Kick");
    pump (200);
    CHECK (nameOf (p) == "Kick" && p.session().undoDepth() == depth + 3);
    CHECK (b->keyPressed (juce::KeyPress ('f', juce::ModifierKeys::commandModifier, 0)));
    CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    pumpUntil ([&] { return ed.presetBrowser() == nullptr; });
    CHECK (ed.presetBrowser() == nullptr);

    // "More" keeps everything of the old menu; the help page is there in both languages.
    b = &rig.open();
    juce::PopupMenu menu = ed.buildPresetMenu();
    std::set<int> ids;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        if (it.getItem().itemID != 0)
            ids.insert (it.getItem().itemID);
    CHECK ((ids == std::set<int> { 1000, 1001, 1002, 1004, 1005, 1006, 1007 }));  // the simple view: without the library
    ed.setView (SqnEditor::View::Expert);
    CHECK (ed.buildPresetMenu().getNumItems() > menu.getNumItems() - 1);
    juce::File opened;
    b->revealFolder = [&opened] (const juce::File& f) { opened = f; };
    ed.applyPresetChoice (1006);
    rig.settle();
    CHECK (opened == rig.folder && rig.folder.getChildFile ("README.txt").existsAsFile());
    press (b->footerButton ("init"));
    CHECK (nameOf (p) == "Init" && ! p.presets().canSave() && juce::exactlyEqual (master (p), -18.5));
    CHECK (ed.showHelpPage ("guide/presets.md") && ed.presetBrowser() != nullptr);
    ed.closeHelp();

    // Layout: both sizes, both languages, all themes; the browser, the form and a question; the header with its arrows.
    ui::setLangEnvIgnoredForTests (true);
    for (auto view : { SqnEditor::View::Expert, SqnEditor::View::Simple })
        for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
            for (auto choice : { ui::LangChoice::De, ui::LangChoice::En })
                for (const auto& size : { juce::Point<int> (800, 500), juce::Point<int> (960, 600) })
                {
                    ed.setView (view);
                    ed.themeManager().select (theme);
                    ui::setLangChoice (choice);
                    ed.setSize (size.x, size.y);
                    pump (10);
                    ed.refreshNow();
                    const juce::String where = juce::String (theme) + (choice == ui::LangChoice::De ? " de " : " en ") + juce::String (size.x);
                    juce::StringArray problems;
                    rig.open();
                    b = ed.presetBrowser();
                    layout (*b, where, problems);
                    CHECK (b->listBox().getHeight() / b->listBox().getRowHeight() >= 10);
                    b->saveAs();
                    layout (b->sheet(), where + " form", problems);
                    b->sheet().dismiss();
                    b->sheet().openQuestion ("?", "?");
                    b->sheet().setAnswers ({ { ui::tr (ui::Text::preset_overwrite_yes), {} }, { ui::tr (ui::Text::preset_save_under, { { "name", "My Long Bass Name 2" } }), {} }, { ui::tr (ui::Text::preset_cancel), {} } });
                    layout (b->sheet(), where + " question", problems);
                    ed.closePresets();
                    CHECK (ed.presetArrow (-1).getWidth() >= 18 && ed.presetArrow (1).getWidth() >= 18 && ed.presetNameButton().getWidth() >= 60);
                    for (const auto& s : problems)
                        std::printf ("  LAYOUT %s\n", s.toRawUTF8());
                    CHECK (problems.isEmpty());
                }
    ui::setLangChoice (before);
    ui::setLangEnvIgnoredForTests (false);
    ed.themeManager().select ("neon-cyber");
}

// A question of the browser can stay open while another sound comes in (the DAW's program list, a project state). The answer
// is about the sound that was asked about: the other one is never written, renamed or made the origin.
void staleQuestionTests()
{
    std::printf ("preset browser: the sound changes under a question\n");
    ui::UserSettings::folder().deleteRecursively();
    BrowserRig rig;
    auto& p = rig.proc;
    auto& b = rig.open();
    auto saveAsName = [&] (const char* name)
    {
        press (b.footerButton ("saveAs"));
        b.sheet().nameField().setText (name, false);
        press (b.sheet().answerButton (0));
        rig.settle();
    };
    saveAsName ("Mine");
    saveAsName ("Other");

    // "Overwrite Mine?" about the sound "Other"; then the DAW picks program 1 (Kick); then either answer that saves.
    for (const int answer : { 0, 1 })
    {
        CHECK (rig.load ("Other"));
        saveAsName ("Mine");
        CHECK (b.sheet().isVisible() && b.sheet().answerCount() == 3);
        p.setCurrentProgram (1);
        pump();
        const auto heard = stateOf (p);
        press (b.sheet().answerButton (answer));
        rig.settle();
        CHECK (nameOf (p) == "Kick" && p.presets().key() == "factory:kick" && stateOf (p) == heard);
    }

    // "Changed outside, save anyway?": the answer is not about the sound that came in meanwhile.
    CHECK (rig.load ("Other"));
    p.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.3f });
    rig.file ("Other").replaceWithText (juce::String::fromUTF8 (patchText ("Other", "0").c_str()), false, false, "\n");
    press (b.footerButton ("save"));
    rig.settle();
    CHECK (b.sheet().isVisible() && b.sheet().questionText().contains ("SQN-R006"));
    CHECK (rig.load ("Second") || rig.load ("Mine"));
    p.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.7f });
    const auto mine = rig.file ("Mine").loadFileAsString();
    press (b.sheet().answerButton (0));
    rig.settle();
    CHECK (rig.file ("Mine").loadFileAsString() == mine && p.presets().modified());
}

// "Save as" is open while another sound comes in: name, texts and sound of the file all belong to one of them, the one the form
// was opened for.
void openFormTests()
{
    std::printf ("preset browser: the sound changes under the form\n");
    ui::UserSettings::folder().deleteRecursively();
    BrowserRig rig;
    auto& p = rig.proc;
    auto d = sqn::initDocument();
    d.name = "Alpha";
    d.meta.author = "Ann";
    d.meta.description = "about alpha";
    d.slots.back().formula = "gate * 0.25";
    p.presets().loadSound (d);
    auto& b = rig.open();
    press (b.footerButton ("saveAs"));
    CHECK (p.presets().load (*sqn::programPreset (1)).ok);
    pump();
    const auto heard = stateOf (p);
    press (b.sheet().answerButton (0));
    rig.settle();
    const auto saved = sqn::parsePatch (rig.file ("Alpha").loadFileAsString().toStdString());
    CHECK (saved.ok && saved.doc.name == "Alpha" && saved.doc.meta.author == "Ann" && saved.doc.meta.description == "about alpha");
    CHECK (saved.ok && saved.doc.slots.back().formula == "gate * 0.25");
    CHECK (stateOf (p) == heard && p.presets().key() == "factory:kick");
}

juce::Label* renamableLabel (juce::Component& c)
{
    if (auto* l = dynamic_cast<juce::Label*> (&c); l != nullptr && l->isEditableOnDoubleClick() && l->isShowing())
        return l;
    for (auto* k : c.getChildren())
        if (auto* l = renamableLabel (*k))
            return l;
    return nullptr;
}

// Text that was typed but not yet taken over belongs to the sound it was typed into: a preset, a throw, a program or a project
// state that lands meanwhile never gets it.
void typedTextTests()
{
    std::printf ("typed text and a sound that comes in\n");
    ui::UserSettings::folder().deleteRecursively();
    BrowserRig rig;
    auto& p = rig.proc;
    auto& ed = *rig.ed;
    ed.addToDesktop (0);  // the keyboard focus needs a window
    ed.setVisible (true);
    ed.setView (SqnEditor::View::Expert);
    ed.refreshNow();
    const auto project = sqn::serializePatch (sqn::programPreset (2)->doc);
    for (int way = 0; way < 3; ++way)
    {
        p.presets().initialise();
        ed.refreshNow();
        auto& field = ed.slotList().row (0)->formulaField();
        field.setText ("", false);
        for (const char c : std::string ("0.125"))
            field.keyPressed (juce::KeyPress (c, juce::ModifierKeys(), static_cast<juce::juce_wchar> (c)));
        if (way == 0)
            CHECK (p.presets().load (*sqn::programPreset (1)).ok);
        else if (way == 1)
            CHECK (p.presets().loadSound (sqn::builtinTemplates().front().doc).ok);  // what a throw calls
        else
            p.setStateInformation (project.data(), static_cast<int> (project.size()));
        const auto heard = stateOf (p);
        pump (ui::SlotRow::kCommitPauseMs + 200);
        ed.slotList().flush();  // as the focus lost or the window closing would
        CHECK (stateOf (p) == heard);
        CHECK (ed.slotList().row (0)->formulaField().getText().toStdString() == p.session().document().slots[0].formula);
    }

    // The slot's name field and a knob's or macro's name, both open while the sound changes.
    p.presets().initialise();
    ed.refreshNow();
    juce::TextEditor* name = nullptr;
    for (auto* c : ed.slotList().row (0)->getChildren())
        if (auto* e = dynamic_cast<juce::TextEditor*> (c); e != nullptr && e != &ed.slotList().row (0)->formulaField() && name == nullptr)
            name = e;
    CHECK (name != nullptr);
    if (name == nullptr)
        return;
    // The other sound has the same slots, so the rows (and the open fields) stay.
    const auto sameRows = [&p]
    {
        auto d = p.session().document();
        d.slots[0].formula = "0.125";
        return d;
    };
    juce::Component::SafePointer<juce::TextEditor> kept (name);
    name->grabKeyboardFocus();
    name->setText ("typed", false);
    CHECK (p.presets().loadSound (sameRows()).ok);
    auto heard = stateOf (p);
    name->onReturnKey();  // before the window has caught up
    CHECK (stateOf (p) == heard);
    ed.refreshNow();
    CHECK (kept != nullptr && kept->getText().toStdString() == p.session().document().slots[0].name);
    if (kept != nullptr)
        kept->onReturnKey();
    CHECK (stateOf (p) == heard);

    p.presets().initialise();
    ed.refreshNow();
    auto* label = renamableLabel (ed);
    CHECK (label != nullptr);
    if (label == nullptr)
        return;
    label->showEditor();
    label->getCurrentTextEditor()->setText ("typed", false);
    CHECK (p.presets().loadSound (sameRows()).ok);
    heard = stateOf (p);
    ed.refreshNow();
    if (auto* still = renamableLabel (ed))
        still->hideEditor (false);  // the focus goes elsewhere
    CHECK (stateOf (p) == heard);
}

#if ! JUCE_WINDOWS
// A pipe (or any other special file) in the Blocks folder is refused like any unreadable file; it is never waited for.
void blockPipeTests()
{
    std::printf ("a pipe in the Blocks folder\n");
    ui::UserSettings::folder().deleteRecursively();
    const auto dir = ui::blocksFolder();
    CHECK (dir.createDirectory().wasOk());
    const auto pipe = dir.getChildFile ("pipe.sqnblock").getFullPathName();
    CHECK (::mkfifo (pipe.toRawUTF8(), 0600) == 0);
    std::atomic<bool> done { false };
    size_t notes = 0;
    std::thread reader ([&] { notes = ui::loadBlockLibrary (false)->diagnostics().size(); done = true; });
    for (int i = 0; i < 300 && ! done; ++i)
        juce::Thread::sleep (10);
    CHECK (done);
    while (! done)  // let the reader go: an end of file
    {
        if (const int fd = ::open (pipe.toRawUTF8(), O_WRONLY | O_NONBLOCK); fd >= 0)
            ::close (fd);
        juce::Thread::sleep (10);
    }
    reader.join();
    CHECK (notes <= 1);
    ui::UserSettings::folder().deleteRecursively();
}
#endif

// A preset made by the dice sets the panel's type and strength on every way of loading it, as a project does; one without the
// record leaves the panel as it is.
void dicePanelFollowsPresetTests()
{
    std::printf ("dice panel: type and strength of a loaded preset\n");
    ui::UserSettings::folder().deleteRecursively();
    BrowserRig rig;
    auto& p = rig.proc;
    auto& dice = p.dice();
    const auto folder = rig.folder;
    CHECK (folder.createDirectory().wasOk());
    const auto diced = [] (const char* name, sqn::DiceType type, int strengthNew, int strengthMutate)
    {
        auto d = sqn::initDocument();
        d.name = name;
        d.dice.present = true;
        d.dice.version = 1;
        d.dice.type = type;
        d.dice.seed = 1234;
        d.dice.strengthNew = strengthNew;
        d.dice.strengthMutate = strengthMutate;
        d.locks.slots = { d.slots.back().id };
        return juce::String (juce::CharPointer_UTF8 (sqn::serializePatch (d).c_str()));
    };
    CHECK (folder.getChildFile ("Diced A.sqnpatch").replaceWithText (diced ("Diced A", sqn::DiceType::Pad, 80, 70), false, false, "\n"));
    CHECK (folder.getChildFile ("Diced B.sqnpatch").replaceWithText (diced ("Diced B", sqn::DiceType::Arp, 20, 10), false, false, "\n"));
    const auto set = [&dice]
    {
        dice.setType (sqn::DiceType::Bass);
        dice.setStrength (sqn::DiceMode::New, 55);
        dice.setStrength (sqn::DiceMode::Mutate, 45);
    };
    const auto is = [&dice] (sqn::DiceType type, int strengthNew, int strengthMutate)
    {
        return dice.type() == type && dice.strength (sqn::DiceMode::New) == strengthNew && dice.strength (sqn::DiceMode::Mutate) == strengthMutate;
    };

    set();
    rig.open();
    rig.load ("Diced A");
    CHECK (is (sqn::DiceType::Pad, 80, 70));
    CHECK (p.session().document().locks.slots.size() == 1);  // the preset's own locks, as with a project

    set();
    rig.load ("Kick");  // no record
    CHECK (is (sqn::DiceType::Bass, 55, 45));

    rig.load ("Diced A");
    set();
    rig.ed->stepPreset (1);  // the arrows
    CHECK (nameOf (p) == "Diced B");
    CHECK (is (sqn::DiceType::Arp, 20, 10));

    set();
    p.setCurrentProgram (1);  // the DAW's list: factory sounds, no record
    CHECK (is (sqn::DiceType::Bass, 55, 45));

    const auto outside = ui::UserSettings::folder().getChildFile ("Dropped.sqnpatch");
    CHECK (outside.replaceWithText (diced ("Dropped", sqn::DiceType::Kick, 90, 5), false, false, "\n"));
    set();
    rig.ed->importPresets ({ outside.getFullPathName() });  // drag and drop
    pumpUntil ([&] { return nameOf (p) == "Dropped"; });
    CHECK (nameOf (p) == "Dropped");
    CHECK (is (sqn::DiceType::Kick, 90, 5));
}

void serviceTests()
{
    std::printf ("background service\n");
    const juce::File user = ui::UserSettings::folder();
    FolderTrash trash;
    trash.dir = user.getChildFile ("test-trash");
    sqn::PresetWrite written;
    std::string project;
    {
        SqnProcessor p;
        auto& service = p.presetService();
        service.setTrash (trash);
        CHECK (! service.scanned() && service.list()->entries.size() == 99);  // the factory presets at once
        CHECK (! user.getChildFile ("Presets").exists());

        auto d = sqn::initDocument();
        d.name = "Mine";
        auto result = std::make_shared<sqn::PresetWrite>();
        bool done = false;
        service.run ([result, d] (sqn::PresetFolder& f) { *result = f.saveAs (d); },
                     [&] { done = juce::MessageManager::getInstance()->isThisTheMessageThread(); });
        pumpUntil ([&] { return done; });
        written = *result;
        CHECK (done && written.ok && service.scanned() && service.list()->find (written.key) != nullptr);

        // A project with that name: the next list gives it its origin.
        project = sqn::serializePatch (d);
        p.setStateInformation (project.data(), static_cast<int> (project.size()));
        CHECK (p.presets().key().empty());
        bool refreshed = false;
        service.refresh ([&] { refreshed = true; });
        pumpUntil ([&] { return refreshed; });
        CHECK (p.presets().key() == written.key && ! p.presets().modified (service.list().get()));
        CHECK (p.getCurrentProgram() == 0 && stateOf (p) == project);

        // A change from outside is seen by the poll.
        const juce::File file = user.getChildFile ("Presets").getChildFile ("Mine.sqnpatch");
        d.slots[1].formula = "0";
        file.replaceWithText (juce::String::fromUTF8 (sqn::serializePatch (d).c_str()), false, false, "\n");
        service.refreshIfChanged();
        pumpUntil ([&] { return p.presets().modified (service.list().get()); });
        CHECK (p.presets().modified (service.list().get()));

        // Closing the instance does not drop a save that was asked for.
        d.name = "Last";
        service.run ([d] (sqn::PresetFolder& f) { f.saveAs (d); });
    }
    CHECK (user.getChildFile ("Presets").getChildFile ("Last.sqnpatch").existsAsFile());
}
}

#if defined(SQN_DEV_TOOLS)
// The dev mailbox commands of the phase 3 Live checks (tools/live-test/live_phase3.py).
void mailboxTests (const juce::File& root)
{
    std::printf ("dev mailbox, phase 3 commands\n");
    SqnProcessor p;
    p.startChoiceDone();
    p.prepareToPlay (48000.0, 256);
    auto& mb = p.devMailbox();
    auto cmd = [&] (const juce::String& json) { return mb.handle (juce::JSON::parse (json)); };
    auto ok = [] (const juce::var& r) { return static_cast<bool> (r.getProperty ("ok", false)); };
    auto state = [&] { return cmd ("{\"cmd\":\"state\"}"); };
    auto block = [&]
    {
        juce::AudioBuffer<float> b (2, 256);
        juce::MidiBuffer m;
        p.processBlock (b, m);
    };

    const auto id = cmd ("{\"cmd\":\"ping\"}").getProperty ("instance", {}).toString();
    CHECK (id.isNotEmpty() && state().getProperty ("instance", {}).toString() == id);

    CHECK (ok (cmd ("{\"cmd\":\"preset\",\"program\":2}")));
    auto st = state();
    CHECK (st.getProperty ("patch_name", {}).toString() == "Bass" && static_cast<int> (st.getProperty ("program", 0)) == 2);
    CHECK (st.getProperty ("preset_key", {}).toString() == "factory:bass");
    CHECK (! ok (cmd ("{\"cmd\":\"preset\",\"program\":0}")) && ! ok (cmd ("{\"cmd\":\"preset\",\"program\":100}")));
    const auto sha = st.getProperty ("patch_sha", {}).toString();
    CHECK (sha.isNotEmpty() && state().getProperty ("patch_sha", {}).toString() == sha);
    CHECK (ok (cmd ("{\"cmd\":\"set_param\",\"id\":\"m1\",\"norm\":0.9}")));
    CHECK (state().getProperty ("patch_sha", {}).toString() != sha);

    // a whole sound from a file (the test patches of the Live checks), only from the repository or the dev folder
    for (const char* tag : { "a", "b" })
    {
        const auto file = root.getChildFile ("tools/live-test/patches/livetest_hold_" + juce::String (tag) + ".sqnpatch");
        CHECK (ok (cmd ("{\"cmd\":\"sound\",\"path\":\"" + file.getFullPathName() + "\"}")));
        CHECK (state().getProperty ("patch_name", {}).toString() == "Live test hold " + juce::String (tag).toUpperCase());
        CHECK (p.session().status().ok() && p.presets().key().empty());
    }
    CHECK (! ok (cmd ("{\"cmd\":\"sound\",\"path\":\"/etc/hosts\"}")));

    // the dice: answers at once, the throw arrives through the processor's timer; undo and redo
    cmd ("{\"cmd\":\"preset\",\"program\":2}");
    const auto before = state().getProperty ("patch_sha", {}).toString();
    CHECK (ok (cmd ("{\"cmd\":\"throw\",\"mode\":\"new\",\"type\":\"pad\",\"seed\":\"7K3M9QXD\"}")));
    pumpUntil ([&] { return ! static_cast<bool> (state().getProperty ("rolling", true)); });
    st = state();
    const auto thrown = st.getProperty ("patch_sha", {}).toString();
    CHECK (thrown != before && static_cast<int> (st.getProperty ("throws", 0)) == 2);
    CHECK (p.session().document().dice.present && p.session().document().dice.type == sqn::DiceType::Pad);
    CHECK (ok (cmd ("{\"cmd\":\"undo\"}")) && state().getProperty ("patch_sha", {}).toString() == before);
    CHECK (ok (cmd ("{\"cmd\":\"redo\"}")) && state().getProperty ("patch_sha", {}).toString() == thrown);
    CHECK (! ok (cmd ("{\"cmd\":\"throw\",\"type\":\"snare\"}")) && ! ok (cmd ("{\"cmd\":\"throw\",\"mode\":\"x\"}")));
    CHECK (! ok (cmd ("{\"cmd\":\"throw\",\"seed\":\"!!\"}")));

    // "listen", and the load figures of processBlock
    CHECK (ok (cmd ("{\"cmd\":\"preview\",\"program\":2,\"note\":48,\"seconds\":0.5}")));
    CHECK (static_cast<bool> (state().getProperty ("preview_playing", false)));
    CHECK (ok (cmd ("{\"cmd\":\"stop_preview\"}")));
    CHECK (ok (cmd ("{\"cmd\":\"reset_load\"}")));
    for (int i = 0; i < 8; ++i)
        block();
    const auto load = state().getProperty ("load", {});
    CHECK (static_cast<int> (load.getProperty ("blocks", 0)) == 8 && static_cast<int> (load.getProperty ("non_finite", -1)) == 0);
    CHECK (static_cast<double> (load.getProperty ("max", 0.0)) > 0.0);

    // a command names the instance it means: by id, "not" this one, or by the value of a host parameter
    const auto commands = ui::dev::DevMailbox::folder().getChildFile ("commands");
    const auto results = ui::dev::DevMailbox::folder().getChildFile ("results");
    ui::dev::DevMailbox::folder().deleteRecursively();
    commands.createDirectory();
    auto send = [&] (const char* name, const juce::String& json)
    {
        commands.getChildFile (juce::String (name) + ".json").replaceWithText (json);
        mb.poll();
        return results.getChildFile (juce::String (name) + ".json").existsAsFile();
    };
    CHECK (p.setHostParamNorm ("master", 0.7f));
    CHECK (! send ("a", "{\"cmd\":\"ping\",\"to\":\"somebody\"}"));
    CHECK (! send ("b", "{\"cmd\":\"ping\",\"not\":[\"" + id + "\"]}"));
    CHECK (! send ("c", "{\"cmd\":\"ping\",\"where\":{\"id\":\"master\",\"norm\":0.5}}"));
    CHECK (send ("d", "{\"cmd\":\"ping\",\"to\":\"" + id + "\"}"));  // the others stay where they are
    CHECK (send ("e", "{\"cmd\":\"ping\",\"where\":{\"id\":\"master\",\"norm\":0.7},\"not\":[\"somebody\"]}"));
    CHECK (commands.getChildFile ("a.json").existsAsFile());
    ui::dev::DevMailbox::folder().deleteRecursively();
}
#endif

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    SqnEditor::autoTour = false;  // some tests put the editor on the screen
    if (argc < 2 || std::getenv ("SQN_USER_DIR") == nullptr)
    {
        std::printf ("usage: SQN_USER_DIR=<empty folder> sqn_preset_plugin_tests <repo root>\n");
        return 2;
    }
    const juce::File user = ui::UserSettings::folder();
    user.deleteRecursively();
    {
        SqnProcessor p;
        juce::String name = p.getProgramName (0);
        CHECK (! user.exists());  // constructing the plug-in reads and writes nothing
    }
    bypassTests();
    resetTests();
    sampleRateStatusTests();
    savingThreadTests();
    keyboardTests();
    programTests (juce::String (argv[1]));
    transportStopTests();
    offlineRenderTests();
    recordedAutomationTests();
    stateKeepsEverythingTests();
#if defined(SQN_DEV_TOOLS)
    mailboxTests (juce::File (juce::String (argv[1])));
#endif
    editorPathTests();
    libraryTests();
    serviceTests();
    browserTests();
    aiMarkTests();
    staleQuestionTests();
    openFormTests();
    typedTextTests();
    dicePanelFollowsPresetTests();
#if ! JUCE_WINDOWS
    blockPipeTests();
    failedSettingsWriteTests();
#endif
    std::printf ("\npreset plug-in tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
