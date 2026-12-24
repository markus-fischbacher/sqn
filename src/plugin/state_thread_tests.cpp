// Loading a state or a program from a thread of the host while the message thread waits for that thread. Every wait here has
// a limit: a load that never returns fails the check, then the message loop runs so that the thread can end.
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
void setMaster (SqnProcessor& p, double v) { p.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, v }); }
double masterIn (const std::string& state)
{
    return sqn::parsePatch (state).doc.settings[static_cast<size_t> (sqn::Setting::MasterGainDb)];
}

std::string project (int preset, double masterDb)
{
    SqnProcessor p;
    p.setCurrentProgram (preset);
    setMaster (p, masterDb);
    return stateOf (p);
}

const std::string kNewer = "{ \"format\": \"sqn-patch\", \"formatVersion\": 99 }";

void deadlockTests()
{
    std::printf ("a load while the message thread waits for the loading thread\n");
    const auto state = project (1, -20.0);
    SqnProcessor p;
    std::string savedThere;
    CHECK (whileTheMessageThreadWaits ([&] { load (p, state); savedThere = stateOf (p); }));  // returns, after the limit
    CHECK (savedThere == state);
    CHECK (stateOf (p) == state && p.session().document().name == "Kick");  // the message thread applies before it saves

    CHECK (whileTheMessageThreadWaits ([&] { p.setCurrentProgram (2); savedThere = stateOf (p); }));
    CHECK (nameIn (savedThere) == "Bass" && juce::exactlyEqual (masterIn (savedThere), -20.0));  // V16
    CHECK (stateOf (p) == savedThere && p.session().document().name == "Bass" && p.getCurrentProgram() == 2);

    // A free message thread is not waited for longer than it needs: everything is there when the call returns.
    SqnProcessor r;
    std::atomic<bool> done { false };
    const auto start = juce::Time::getMillisecondCounter();
    std::thread host ([&] { load (r, state); done = true; });
    while (! done)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    host.join();
    CHECK (juce::Time::getMillisecondCounter() - start < 1500);
    CHECK (r.session().document().name == "Kick");
}

void orderTests()
{
    std::printf ("several loads, edits, a bad state, the repeated Program\n");
    const auto kick = project (1, -20.0), bass = project (2, -14.0), arp = project (3, -9.0);
    SqnProcessor p;
    // Each call waits for the limit: several threads at once, one after the other in the queue.
    std::string saved;
    CHECK (whileTheMessageThreadWaits ([&] { load (p, kick); load (p, bass); saved = stateOf (p); }));
    CHECK (saved == bass);
    load (p, arp);  // the message thread's own load comes after what waits
    pump();
    CHECK (stateOf (p) == arp);

    CHECK (whileTheMessageThreadWaits ([&] { load (p, kick); }));
    setMaster (p, -6.0);  // an edit goes on top of the waiting load
    CHECK (p.session().document().name == "Kick" && juce::exactlyEqual (masterIn (stateOf (p)), -6.0));
    CHECK (whileTheMessageThreadWaits ([&] { load (p, bass); }));
    CHECK (p.presets().key().empty() && p.session().document().name == "Bass");

    // A bad state keeps the sound and is handed back.
    CHECK (whileTheMessageThreadWaits ([&] { load (p, kNewer); saved = stateOf (p); }));
    CHECK (saved == kNewer && stateOf (p) == kNewer && p.session().document().name == "Bass");

    // VST3: the host repeats its "Program" after a state. A save during the wait knows that it loads nothing.
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_VST3);
    SqnProcessor v;
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    load (v, kick);
    CHECK (whileTheMessageThreadWaits ([&] { v.setCurrentProgram (1); saved = stateOf (v); }));
    CHECK (saved == kick && stateOf (v) == kick && v.session().undoDepth() == 0);
}

// A host that saves from inside a notification about a change: a load that waits must not be applied (and lost) there.
struct SaveOnChange : juce::AudioProcessorListener
{
    std::string saved;
    void audioProcessorParameterChanged (juce::AudioProcessor* p, int, float) override { saved = stateOf (*static_cast<SqnProcessor*> (p)); }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
};

void lifetimeTests()
{
    std::printf ("deleted while a load waits; a save from inside a change; the editor\n");
    const auto state = project (4, -16.0);
    {
        auto p = std::make_unique<SqnProcessor>();
        CHECK (whileTheMessageThreadWaits ([&] { load (*p, state); }));
        p.reset();
        pump();  // what was posted must not reach the instance that is gone
    }
    {
        // Deleted while the loading thread is still waiting: it must not touch the instance any more.
        auto p = std::make_unique<SqnProcessor>();
        std::thread host ([q = p.get(), &state] { load (*q, state); });
        std::this_thread::sleep_for (std::chrono::milliseconds (500));
        p.reset();
        host.join();
        pump();
    }
    SqnProcessor p;
    p.startChoiceDone();
    CHECK (whileTheMessageThreadWaits ([&] { load (p, state); }));
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    CHECK (p.session().document().name == "Pad");
    editor.reset();

    // The load waits while a change on the message thread is being reported.
    struct Waits : sqn::Listener
    {
        std::function<void()> during;
        void documentChanged (const sqn::ChangeInfo&) override { if (auto f = std::exchange (during, nullptr)) f(); }
    } listener;
    SaveOnChange host;
    std::thread loader;
    std::atomic<bool> returned { false };
    const auto bass = project (2, -14.0);
    listener.during = [&]
    {
        loader = std::thread ([&] { load (p, bass); returned = true; });
        while (! returned)
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
        host.saved = stateOf (p);  // from inside the notification, on the message thread
    };
    p.session().addListener (&listener);
    setMaster (p, -7.0);
    loader.join();
    p.session().removeListener (&listener);
    CHECK (host.saved == bass);
    CHECK (stateOf (p) == bass && p.session().document().name == "Bass");
}

// For a ThreadSanitizer build: a loading thread, the audio thread, a saving thread and the message thread at once.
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
        juce::AudioBuffer<float> b (2, 256);
        juce::MidiBuffer m;
        while (! stop)
            p.processBlock (b, m);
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
    for (int i = 0; loads < 100 && juce::Time::getMillisecondCounter() < until; ++i)
    {
        setMaster (p, -6.0 - i % 20);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
    }
    stop = true;
    std::atomic<bool> joined { false };
    std::thread join ([&] { loader.join(); joined = true; });
    while (! joined)
        pump();
    join.join();
    audio.join();
    saver.join();
    CHECK (broken == 0 && loads >= 20);
    load (p, states[0]);
    CHECK (stateOf (p) == states[0]);
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String part (argc > 1 ? argv[1] : "");
    if (part == "" || part == "deadlock") deadlockTests();
    if (part == "" || part == "order") orderTests();
    if (part == "" || part == "lifetime") lifetimeTests();
    if (part == "" || part == "stress") stressTests();
    std::printf ("\nstate thread tests: %d checks, %d failures\n", checks, failures);
    return checks > 0 && failures == 0 ? 0 : 1;
}
