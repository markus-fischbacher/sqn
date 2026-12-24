// Loading a state or a program from a thread of the host while the message thread waits for that thread. Every wait here has
// a limit: a load that needs the message thread fails the check, then the message loop runs so that the thread can end.
#include "PluginProcessor.h"
#include "sqn/patch_file.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <thread>
#include <vector>

namespace
{
int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (! (c)) { ++failures; std::printf ("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

// The message thread stands still here, as a host does that waits for its own thread. False: `work` needed the message thread.
bool whileTheMessageThreadWaits (std::function<void()> work)
{
    std::packaged_task<void()> task (std::move (work));
    auto done = task.get_future();
    std::thread t (std::move (task));
    const bool inTime = done.wait_for (std::chrono::seconds (10)) == std::future_status::ready;
    while (done.wait_for (std::chrono::seconds (0)) != std::future_status::ready)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
    t.join();
    return inTime;
}

std::string stateOf (SqnProcessor& p)
{
    juce::MemoryBlock b;
    p.getStateInformation (b);
    return { static_cast<const char*> (b.getData()), b.getSize() };
}
void load (SqnProcessor& p, const std::string& s) { p.setStateInformation (s.data(), static_cast<int> (s.size())); }

std::string nameIn (const std::string& state) { return sqn::parsePatch (state).doc.name; }
void pump() { juce::MessageManager::getInstance()->runDispatchLoopUntil (50); }
double master (SqnProcessor& p) { return p.session().document().setting (sqn::Setting::MasterGainDb); }
void setMaster (SqnProcessor& p, double v) { p.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, v }); }

SqnParam& param (SqnProcessor& p, const std::string& id)
{
    for (auto* q : p.hostParams())
        if (q->spec.id == id)
            return *q;
    std::abort();
}

// A project that differs from a new instance in what a load has to bring along: sound, master, a macro, an effect.
std::string project (int preset, double masterDb)
{
    SqnProcessor p;
    p.setCurrentProgram (preset);
    setMaster (p, masterDb);
    p.execute (sqn::SetParam { sqn::ParamKind::Macro, 0, 0.8f });
    p.execute (sqn::SetSetting { sqn::Setting::DelayOn, 1.0 });
    return stateOf (p);
}

const std::string kNewer = "{ \"format\": \"sqn-patch\", \"formatVersion\": 99 }";

std::vector<float> render (SqnProcessor& p, int blocks, int noteAtStart = -1)
{
    std::vector<float> out;
    juce::AudioBuffer<float> b (2, 256);
    for (int i = 0; i < blocks; ++i)
    {
        juce::MidiBuffer m;
        if (i == 0 && noteAtStart >= 0)
            m.addEvent (juce::MidiMessage::noteOn (1, noteAtStart, 0.8f), 0);
        p.processBlock (b, m);
        for (int c = 0; c < 2; ++c)
            out.insert (out.end(), b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
    }
    return out;
}
bool audible (const std::vector<float>& x)
{
    for (float v : x)
        if (std::abs (v) > 0.01f)
            return true;
    return false;
}

void deadlockTests()
{
    std::printf ("a load while the message thread waits for the loading thread\n");
    const auto state = project (1, -20.0);
    SqnProcessor p;
    std::string savedThere;
    CHECK (whileTheMessageThreadWaits ([&] { load (p, state); savedThere = stateOf (p); }));
    CHECK (savedThere == state);  // the loading thread itself
    std::thread other ([&] { savedThere = stateOf (p); });
    other.join();
    CHECK (savedThere == state);  // and any other
    CHECK (stateOf (p) == state);  // and the message thread, before its loop ran
    CHECK (p.session().document().name == "Kick" && p.session().undoDepth() == 0);

    CHECK (whileTheMessageThreadWaits ([&] { p.setCurrentProgram (2); savedThere = stateOf (p); }));
    CHECK (nameIn (savedThere) == "Bass");
    CHECK (juce::exactlyEqual (sqn::parsePatch (savedThere).doc.settings[static_cast<size_t> (sqn::Setting::MasterGainDb)], -20.0));  // V16
    CHECK (stateOf (p) == savedThere && p.session().document().name == "Bass");
    CHECK (p.getCurrentProgram() == 2 && p.session().undoDepth() == 1);  // one undo step, as on the message thread
    p.undo();
    CHECK (p.session().document().name == "Kick");

    // The message loop alone brings the document and the host parameters along.
    SqnProcessor q;
    CHECK (whileTheMessageThreadWaits ([&] { load (q, state); }));
    pump();
    CHECK (q.session().document().name == "Kick" && juce::exactlyEqual (master (q), -20.0));
    CHECK (std::abs (param (q, "m1").get() - 0.8f) < 1.0e-5f);

    // A free message thread is not waited for longer than it needs: everything is there when the call returns.
    SqnProcessor r;
    std::atomic<bool> done { false };
    std::string name;
    std::thread host ([&] { load (r, state); done = true; });
    while (! done)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    host.join();
    CHECK (r.session().document().name == "Kick" && std::abs (param (r, "m1").get() - 0.8f) < 1.0e-5f);
}

// The loaded sound plays from the next block on, sample for sample as after a load on the message thread, also with a note
// held and when the message thread takes the rest over in the middle.
void soundTests()
{
    std::printf ("the sound after a load from another thread\n");
    const auto state = project (2, -12.0);
    for (const bool offline : { false, true })
        for (const bool heldNote : { false, true })
        {
            SqnProcessor here, there;
            for (auto* p : { &here, &there })
            {
                p->prepareToPlay (48000.0, 256);
                p->setNonRealtime (offline);
                render (*p, 8, heldNote ? 45 : -1);
            }
            load (here, state);
            std::vector<float> a, b;
            CHECK (whileTheMessageThreadWaits ([&] { load (there, state); b = render (there, 20, heldNote ? -1 : 45); }));
            a = render (here, 20, heldNote ? -1 : 45);
            CHECK (audible (a) && a == b);
            pump();  // document, host parameters and listeners of `there`
            CHECK (there.session().document().name == "Bass");
            CHECK (render (here, 40) == render (there, 40));  // a second publish would have restarted the held note
        }

    // The same for a program.
    SqnProcessor here, there;
    for (auto* p : { &here, &there })
    {
        p->prepareToPlay (48000.0, 256);
        render (*p, 8, 45);
    }
    here.setCurrentProgram (3);
    std::vector<float> b;
    CHECK (whileTheMessageThreadWaits ([&] { there.setCurrentProgram (3); b = render (there, 20); }));
    CHECK (render (here, 20) == b);
    pump();
    CHECK (render (here, 40) == render (there, 40));

    // The message thread was only busy and changed the old sound meanwhile: the loaded one still wins.
    SqnProcessor busy, plain;
    for (auto* p : { &busy, &plain })
        p->prepareToPlay (48000.0, 256);
    CHECK (whileTheMessageThreadWaits ([&] { load (busy, state); }));
    busy.execute (sqn::SetFormula { busy.session().document().slots[0].id, "sin(tau*t*freq*7.0)" });  // on the old document
    pump();
    load (plain, state);
    CHECK (stateOf (busy) == state);
    CHECK (render (busy, 20, 45) == render (plain, 20, 45));

    // The same with a state that cannot be read behind it: that one brings no sound, the one before still has to arrive.
    SqnProcessor late, fine;
    for (auto* p : { &late, &fine })
        p->prepareToPlay (48000.0, 256);
    CHECK (whileTheMessageThreadWaits ([&] { load (late, state); }));
    late.execute (sqn::SetFormula { late.session().document().slots[0].id, "sin(tau*t*freq*7.0)" });
    CHECK (whileTheMessageThreadWaits ([&] { load (late, kNewer); }));
    pump();
    load (fine, state);
    CHECK (stateOf (late) == kNewer);
    CHECK (render (late, 20, 45) == render (fine, 20, 45));
}

void orderTests()
{
    std::printf ("several loads, a bad state, the repeated Program\n");
    const auto kick = project (1, -20.0), bass = project (2, -14.0), lead = project (3, -9.0);
    SqnProcessor p;
    CHECK (whileTheMessageThreadWaits ([&] { load (p, kick); load (p, bass); load (p, lead); }));
    CHECK (stateOf (p) == lead);

    CHECK (whileTheMessageThreadWaits ([&] { load (p, kick); p.setCurrentProgram (4); p.setCurrentProgram (2); }));
    CHECK (nameIn (stateOf (p)) == "Bass" && p.presets().key() == "factory:bass");

    load (p, kick);
    CHECK (stateOf (p) == kick);
    // A state the message thread loads itself comes after what waits.
    CHECK (whileTheMessageThreadWaits ([&] { load (p, bass); }));
    load (p, lead);
    pump();
    CHECK (stateOf (p) == lead && p.session().document().name == "Arp");

    // A bad state keeps the sound and is handed back; after a good one that still waits, that one stays the sound.
    std::string saved;
    CHECK (whileTheMessageThreadWaits ([&] { load (p, bass); load (p, kNewer); saved = stateOf (p); }));
    CHECK (saved == kNewer && stateOf (p) == kNewer && p.session().document().name == "Bass");
    setMaster (p, -6.0);
    CHECK (stateOf (p) != kNewer && nameIn (stateOf (p)) == "Bass");
    CHECK (whileTheMessageThreadWaits ([&] { load (p, kNewer); load (p, kick); saved = stateOf (p); }));
    CHECK (saved == kick && stateOf (p) == kick);

    // VST3: the host repeats its "Program" after a state. From any thread that loads nothing over the restored sound.
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_VST3);
    SqnProcessor v;
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    CHECK (whileTheMessageThreadWaits ([&] { load (v, kick); v.setCurrentProgram (1); saved = stateOf (v); }));
    CHECK (saved == kick && stateOf (v) == kick && v.getCurrentProgram() == 1 && v.session().undoDepth() == 0);
    load (v, kick);
    CHECK (whileTheMessageThreadWaits ([&] { v.setCurrentProgram (1); saved = stateOf (v); }));  // state applied, repeat off thread
    CHECK (saved == kick && stateOf (v) == kick);
    CHECK (whileTheMessageThreadWaits ([&] { load (v, kick); }));
    v.setCurrentProgram (1);  // repeat on the message thread, the state still waiting
    CHECK (stateOf (v) == kick && v.session().undoDepth() == 0);
    CHECK (whileTheMessageThreadWaits ([&] { load (v, kick); v.setCurrentProgram (1); v.setCurrentProgram (2); saved = stateOf (v); }));
    CHECK (nameIn (saved) == "Bass" && stateOf (v) == saved && v.getCurrentProgram() == 2);
    CHECK (whileTheMessageThreadWaits ([&] { load (v, kNewer); v.setCurrentProgram (1); saved = stateOf (v); }));
    CHECK (saved == kNewer && stateOf (v) == kNewer);  // never over a state that cannot be read
}

// Some hosts save from inside a notification about a change. A load that waits must not be applied right there.
struct SaveOnChange : juce::AudioProcessorListener
{
    std::string saved;
    void audioProcessorParameterChanged (juce::AudioProcessor* p, int, float) override { saved = stateOf (*static_cast<SqnProcessor*> (p)); }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
};

void reentrancyTests()
{
    std::printf ("a save from inside a change while a load waits\n");
    const auto state = project (2, -14.0);
    SqnProcessor p;
    SaveOnChange host;
    CHECK (whileTheMessageThreadWaits ([&] { load (p, state); }));
    p.addListener (&host);
    setMaster (p, -7.0);  // on the old document, before the message loop ran
    CHECK (host.saved == state);
    p.removeListener (&host);
    pump();
    CHECK (stateOf (p) == state && p.session().document().name == "Bass");
}

void lifetimeTests()
{
    std::printf ("deleted while a load waits; with the editor open\n");
    const auto state = project (4, -16.0);
    {
        auto p = std::make_unique<SqnProcessor>();
        CHECK (whileTheMessageThreadWaits ([&] { load (*p, state); p->setCurrentProgram (1); }));
        p.reset();
        pump();  // what was posted must not reach the instance that is gone
    }
    SqnProcessor p;
    p.startChoiceDone();
    p.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    pump();
    CHECK (whileTheMessageThreadWaits ([&] { load (p, state); }));
    pump();
    CHECK (p.session().document().name == "Pad");
    CHECK (whileTheMessageThreadWaits ([&] { p.setCurrentProgram (2); }));
    pump();
    CHECK (p.session().document().name == "Bass");
    editor.reset();
    // An editor that opens while a load waits shows the loaded sound.
    CHECK (whileTheMessageThreadWaits ([&] { load (p, state); }));
    editor.reset (p.createEditor());
    CHECK (p.session().document().name == "Pad");
}

// Everything at once, for a ThreadSanitizer build: a loading thread, the audio thread, a saving thread and the message thread.
void stressTests()
{
    std::printf ("loading, saving, playing and editing at once\n");
    const std::string states[] = { project (1, -20.0), project (2, -14.0), kNewer };
    SqnProcessor p;
    p.prepareToPlay (48000.0, 256);
    std::atomic<bool> stop { false };
    std::atomic<int> loads { 0 }, broken { 0 };
    std::thread loader ([&]
    {
        for (int i = 0; ! stop; ++i, ++loads)
        {
            if (i % 4 == 3)
                p.setCurrentProgram (1 + i / 4 % 4);
            else
                load (p, states[i % 3]);
        }
    });
    std::thread audio ([&]
    {
        for (int i = 0; ! stop; ++i)
            render (p, 4, i % 3 == 0 ? 40 + i % 12 : -1);
    });
    std::thread saver ([&]
    {
        while (! stop)
        {
            const auto s = stateOf (p);
            broken += s == kNewer || sqn::parsePatch (s).ok ? 0 : 1;
        }
    });
    const auto until = juce::Time::getMillisecondCounter() + 20000;
    for (int i = 0; (loads < 60 || i < 200) && juce::Time::getMillisecondCounter() < until; ++i)
    {
        setMaster (p, -6.0 - i % 20);
        if (i % 7 == 0)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        if (i % 50 == 0)
            std::this_thread::sleep_for (std::chrono::milliseconds (300));  // a message thread that stands still
    }
    stop = true;
    while (loads == 0)
        pump();
    loader.join();
    audio.join();
    saver.join();
    CHECK (broken == 0 && loads >= 20);
    load (p, states[0]);
    pump();
    CHECK (stateOf (p) == states[0]);
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String part (argc > 1 ? argv[1] : "");
    if (part == "" || part == "deadlock") deadlockTests();
    if (part == "" || part == "sound") soundTests();
    if (part == "" || part == "order") orderTests();
    if (part == "" || part == "lifetime") { lifetimeTests(); reentrancyTests(); }
    if (part == "" || part == "stress") stressTests();
    std::printf ("\nstate thread tests: %d checks, %d failures\n", checks, failures);
    return checks > 0 && failures == 0 ? 0 : 1;
}
