// SPDX-License-Identifier: AGPL-3.0-only
// The MCP server inside the plug-in (McpLink.h): off by default, follows the switch through the processor's timer,
// lists the instances, closes the port with the last one. Needs SQN_USER_DIR (never the real folder) and SQN_MCP_PORT=0.
#include <atomic>
#include <chrono>
#include <functional>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>

#include "PluginProcessor.h"
#include "UserSettings.h"
#include "McpPanel.h"
#include "sqn/patch_file.h"
#include "sqn/patches.h"

namespace
{
int failures = 0;
#define CHECK(cond) do { if (! (cond)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// The switch is read every 30 timer steps: about a second, longer on a busy CI machine, where the timer comes late.
void pumpUntil (const std::function<bool()>& done)
{
    for (int i = 0; i < 1000 && ! done(); ++i)
        pump (20);
}

// A request from a second thread while this one runs the message loop (the plug-in's timer serves it).
juce::String post (int port, const juce::String& method, const juce::String& name, const juce::String& params,
                   void (*serve) () = [] { pump (5); })
{
    juce::String body = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"" + method + "\",\"params\":{" + params
                        + "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}";
    const auto token = ui::UserSettings::folder().getChildFile ("mcp").getChildFile ("token").loadFileAsString().trim();
    juce::String text = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:" + juce::String (port) + "\r\nAuthorization: Bearer " + token
                        + "\r\nContent-Type: application/json\r\nMCP-Protocol-Version: 2026-07-28\r\nMcp-Method: " + method + "\r\n";
    if (name.isNotEmpty())
        text += "Mcp-Name: " + name + "\r\n";
    text += "Content-Length: " + juce::String (body.getNumBytesAsUTF8()) + "\r\n\r\n" + body;

    juce::String answer;
    juce::WaitableEvent done;
    juce::Thread::launch ([&]
    {
        juce::StreamingSocket s;
        if (s.connect ("127.0.0.1", port, 2000))
        {
            s.write (text.toRawUTF8(), (int) text.getNumBytesAsUTF8());
            juce::MemoryOutputStream all;
            char buf[4096];
            while (s.waitUntilReady (true, 30000) == 1)  // a measured answer is slow under a sanitizer
            {
                const int n = s.read (buf, (int) sizeof (buf), false);
                if (n <= 0)
                    break;  // the server closed the connection
                all.write (buf, (size_t) n);
            }
            answer = all.toString();
        }
        done.signal();
    });
    while (! done.wait (0))
        serve();
    return answer;
}

void aiGain (SqnProcessor& p, double db)
{
    p.session().setMcpMark (true);
    p.execute (sqn::SetSetting { sqn::Setting::PatchGainDb, db });
    p.session().setMcpMark (false);
}

// The measurement "Klang behalten" shows once it has its number; then the click on it.
uint64_t measuredGuard (SqnProcessor& p)
{
    auto s = p.mcp().mcpState();
    for (int i = 0; i < 600 && s.guarded && s.releaseMeasure == sqn::mcp::Measure::Pending; ++i)
    {
        juce::Thread::sleep (20);
        s = p.mcp().mcpState();
    }
    return s.releaseMeasured;
}
void keep (SqnProcessor& p) { p.mcp().keepSound (measuredGuard (p)); }

// A host thread's save: from the message thread's copy.
bool saveSaysGuarded (SqnProcessor& p)
{
    juce::MemoryBlock block;
    std::thread t ([&] { p.getStateInformation (block); });
    t.join();
    return block.toString().contains ("ai_unreleased");
}

// Until the load another thread has posted waits for the message thread: a fixed time is too short on a busy machine.
void untilWaiting (SqnProcessor& p)
{
    for (int i = 0; i < 4000 && ! p.loadWaitingForTest(); ++i)
        juce::Thread::sleep (2);
    CHECK (p.loadWaitingForTest());
}

// While a state or a program from another thread waits, a save carries the guard's note exactly if the sound it stands for
// is guarded: the VST3 repeat of the program keeps the sound and its note, a chosen program ends both.
void testWaitingLoadsKeepTheNote()
{
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_VST3);
    auto p = std::make_unique<SqnProcessor>();
    juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
    p->setCurrentProgram (1);
    aiGain (*p, -3.0);
    juce::MemoryBlock guarded;
    p->getStateInformation (guarded);
    CHECK (guarded.toString().contains ("ai_unreleased") && saveSaysGuarded (*p));

    std::thread state ([&] { p->setStateInformation (guarded.getData(), (int) guarded.getSize()); });
    untilWaiting (*p);
    CHECK (saveSaysGuarded (*p));
    pump (200);
    state.join();
    for (const int program : { 1, 2 })  // the repeat, then a choice
    {
        std::thread load ([&] { p->setCurrentProgram (program); });
        untilWaiting (*p);
        CHECK (saveSaysGuarded (*p) == (program == 1));
        pump (200);
        load.join();
        CHECK (saveSaysGuarded (*p) == (program == 1) && p->session().guarded() == (program == 1));
    }

    // "Klang behalten" clicked while a guarded state waits: that one has not been heard, so it is loaded and not kept.
    const auto shown = measuredGuard (*p);
    std::thread again ([&] { p->setStateInformation (guarded.getData(), (int) guarded.getSize()); });
    untilWaiting (*p);
    p->mcp().keepSound (shown);
    CHECK (p->session().guarded() && saveSaysGuarded (*p));
    again.join();
    keep (*p);
    CHECK (! p->session().guarded() && ! saveSaysGuarded (*p));
}
}

int main()
{
    if (std::getenv ("SQN_USER_DIR") == nullptr || std::getenv ("SQN_MCP_PORT") == nullptr)
    {
        std::printf ("SQN_USER_DIR and SQN_MCP_PORT must be set\n");
        return 2;
    }
    const juce::ScopedJuceInitialiser_GUI juceInit;
    const auto dir = ui::UserSettings::folder();
    dir.deleteRecursively();
    auto& service = ui::McpLink::service();
    {
        auto a = std::make_unique<SqnProcessor>();
        pump (1500);
        // Off by default: nothing at all.
        CHECK (! a->mcp().attached() && ! service.status().running && ! dir.getChildFile ("mcp").exists());

        ui::UserSettings::set (ui::McpLink::kEnabledKey, "1");
        pumpUntil ([&] { return service.status().running; });
        CHECK (a->mcp().attached() && service.status().running && service.status().port > 0);
        CHECK (dir.getChildFile ("mcp").getChildFile ("token").existsAsFile());
        auto b = std::make_unique<SqnProcessor>();
        juce::AudioProcessor::TrackProperties track;
        track.name = juce::String ("Kick track");
        b->updateTrackProperties (track);
        pumpUntil ([&] { return b->mcp().attached(); });  // the first timer step of the new instance does it
        CHECK (b->mcp().attached() && b->mcp().instanceId() != a->mcp().instanceId());

        const int port = service.status().port;

        // What the panel reads and does, against the real server.
        {
            const auto state = a->mcp().mcpState();
            CHECK (state.access && state.confirm && ! state.audio && state.server.running && state.server.port == port);
            const auto token = a->mcp().mcpToken();
            CHECK (token.size() >= 32);
            CHECK (a->mcp().renewMcpToken() && a->mcp().mcpToken() != token && a->mcp().mcpToken().size() >= 32);
            a->mcp().setMcpSwitch (ui::McpSwitch::Audio, true);
            CHECK (a->mcp().mcpState().audio);
            a->mcp().setMcpSwitch (ui::McpSwitch::Audio, false);
            // "Basic tools only": off by default, kept in the settings, and the server of the process follows at once.
            const auto listing = [&] { return post (port, "tools/list", "", ""); };
            CHECK (! state.basic && listing().contains ("render_preview"));
            a->mcp().setMcpSwitch (ui::McpSwitch::Basic, true);
            CHECK (b->mcp().mcpState().basic && ui::UserSettings::get (ui::McpLink::kBasicKey) == "1");
            CHECK (! listing().contains ("render_preview") && listing().contains ("set_formula"));
            a->mcp().setMcpSwitch (ui::McpSwitch::Basic, false);
            CHECK (listing().contains ("render_preview"));
            // Another process wrote the setting: the next look at the settings takes it over.
            ui::UserSettings::set (ui::McpLink::kBasicKey, "1");
            // About a second, more on a busy machine. Asked slowly: the server limits the requests per second.
            const auto becomes = [&] (bool basic)
            {
                for (int i = 0; i < 60; ++i)
                {
                    pump (300);
                    const auto l = listing();
                    if (l.contains ("set_formula") && l.contains ("render_preview") != basic)
                        return true;
                }
                return false;
            };
            CHECK (becomes (true));
            ui::UserSettings::set (ui::McpLink::kBasicKey, "0");
            CHECK (becomes (false));
            a->mcp().setMcpSwitch (ui::McpSwitch::Access, false);
            CHECK (! a->mcp().attached() && ! a->mcp().mcpState().access && a->mcp().mcpToken().empty());  // at once
            a->mcp().setMcpSwitch (ui::McpSwitch::Access, true);
            CHECK (a->mcp().attached());
            pumpUntil ([&] { return service.status().running; });
        }
        {  // the guard in the plug-in: a host thread's save says it, and reset and bypass leave it in place
            SqnProcessor g;
            g.prepareToPlay (48000.0, 256);
            g.session().setMcpMark (true);
            CHECK (g.session().execute (sqn::SetFormula { g.session().document().slots.front().id, "sin1(ph) * 2.0" }).ok);
            g.session().setMcpMark (false);
            const auto saved = [&]
            {
                juce::MemoryBlock block;
                juce::WaitableEvent done;
                juce::Thread::launch ([&] { g.getStateInformation (block); done.signal(); });
                done.wait (5000);
                return block.toString();
            };
            CHECK (saved().contains ("ai_unreleased"));
            CHECK (g.session().execute (sqn::SetSetting { sqn::Setting::MasterGainDb, -30.0 }).ok);
            const auto peak = [&] (bool bypassed)
            {
                juce::AudioBuffer<float> buffer (2, 256);
                float most = 0.0f;
                for (int i = 0; i < 200; ++i)
                {
                    juce::MidiBuffer midi;
                    if (i == 0)
                        midi.addEvent (juce::MidiMessage::noteOn (1, 48, 1.0f), 0);
                    bypassed ? g.processBlockBypassed (buffer, midi) : g.processBlock (buffer, midi);
                    most = std::max (most, buffer.getMagnitude (0, 256));
                }
                return most;
            };
            const float ceiling = juce::Decibels::decibelsToGain (-25.0f) * 1.001f;
            peak (false);  // the master is still gliding down, and the ceiling with it
            CHECK (peak (false) <= ceiling);
            g.reset();
            const float afterReset = peak (false);
            CHECK (afterReset > 0.0f && afterReset <= ceiling);
            CHECK (peak (true) <= ceiling);  // bypassed: what still sounds is held too
            const float back = peak (false);
            CHECK (back > 0.0f && back <= ceiling);
            keep (g);
            CHECK (! saved().contains ("ai_unreleased"));
        }
        // The guard ends by another way than "Klang behalten": whatever the plug-in does then, the AI's sound is never
        // heard above the guard's ceiling (master -30: -25 dBFS), and a held or a new note sounds again.
        for (const std::string way : { "undo", "state", "program", "reset", "bypass", "delete" })
        {
            auto g = std::make_unique<SqnProcessor>();
            g->prepareToPlay (48000.0, 256);
            CHECK (g->session().execute (sqn::SetSetting { sqn::Setting::MasterGainDb, -30.0 }).ok);
            juce::MemoryBlock own;
            g->getStateInformation (own);
            g->session().setMcpMark (true);
            sqn::SlotId osc = 0;
            for (const auto& slot : g->session().document().slots)
                if (slot.role == sqn::Role::Osc)
                    osc = slot.id;
            CHECK (g->session().execute (sqn::SetFormula { osc, "sin1(ph) * 1000.0" }).ok);
            g->session().setMcpMark (false);
            juce::AudioBuffer<float> buffer (2, 256);
            float most = 0.0f, last = 0.0f;
            bool first = true;
            const auto blocks = [&] (int n, bool bypassed)
            {
                for (int i = 0; i < n; ++i)
                {
                    juce::MidiBuffer midi;
                    if (std::exchange (first, false))
                        midi.addEvent (juce::MidiMessage::noteOn (1, 48, 1.0f), 0);
                    bypassed ? g->processBlockBypassed (buffer, midi) : g->processBlock (buffer, midi);
                    last = buffer.getMagnitude (0, 256);
                    most = std::max (most, last);
                }
            };
            blocks (100, false);
            most = 0.0f;
            blocks (50, false);
            const float ceiling = juce::Decibels::decibelsToGain (-25.0f) * 1.001f;
            CHECK (most > 0.5f * ceiling && most <= ceiling);  // loud, and held
            if (way == "state")
                g->setStateInformation (own.getData(), static_cast<int> (own.getSize()));
            else if (way == "program")
                g->setCurrentProgram (1);
            else
                CHECK (g->session().undo().ok);
            CHECK (! g->session().guarded());
            blocks (2, false);  // in the middle of the fade
            if (way == "reset")
                g->reset();
            if (way == "bypass")
                blocks (3, true);
            if (way == "delete")
            {
                g.reset();  // goes away while the fade runs
                continue;
            }
            blocks (100, false);
            CHECK (most <= ceiling || way == "program");  // (a factory preset brings its own, levelled, sound)
            if (way == "program")
                CHECK (most < 0.9f);
            if (way == "undo" || way == "state")
                CHECK (last > 0.0f);  // the held key sounds again, with the person's own sound
            // a copy of the track has no guard either
            juce::MemoryBlock copy;
            g->getStateInformation (copy);
            SqnProcessor second;
            second.setStateInformation (copy.getData(), static_cast<int> (copy.getSize()));
            CHECK (! second.session().guarded());
        }
        const auto list = post (port, "tools/call", "list_instances", "\"name\":\"list_instances\",");
        CHECK (list.contains (a->mcp().instanceId().c_str()) && list.contains (b->mcp().instanceId().c_str()));
        CHECK (list.contains ("Kick track"));
        {  // an AU host may name the track from a thread of its own, while the list is read (ThreadSanitizer sees a race)
            std::atomic<bool> stop { false };
            std::thread host ([&]
            {
                for (int i = 0; ! stop; ++i)
                {
                    juce::AudioProcessor::TrackProperties renamed;
                    renamed.name = juce::String (i % 2 != 0 ? "Kick track, renamed by a host thread" : "Kick track");
                    b->updateTrackProperties (renamed);
                    std::this_thread::sleep_for (std::chrono::microseconds (100));
                }
            });
            for (int i = 0; i < 5; ++i)
                CHECK (post (port, "tools/call", "list_instances", "\"name\":\"list_instances\",").contains ("Kick track"));
            stop = true;
            host.join();
        }
        const juce::String idB (b->mcp().instanceId());
        const auto call = "\"name\":\"get_status\",\"arguments\":{\"instance_id\":\"" + idB + "\"},";
        CHECK (post (port, "tools/call", "get_status", call).contains ("\"published\":true"));

        // Changes: refused while confirmation mode has no UI, then a proposal, then direct with the mode off.
        {
            const auto osc = [&] () -> const sqn::SlotDoc&
            {
                for (const auto& slot : b->session().document().slots)
                    if (slot.role == sqn::Role::Osc)
                        return slot;
                return b->session().document().slots.front();
            };
            const auto write = [&] (const juce::String& text)
            {
                const int rev = (int) b->session().contentRevision();
                return post (port, "tools/call", "set_formula", "\"name\":\"set_formula\",\"arguments\":{\"instance_id\":\"" + idB + "\",\"revision\":"
                                                             + juce::String (rev) + ",\"slot\":" + juce::String ((int) osc().id)
                                                             + ",\"text\":\"" + text + "\"},");
            };
            const auto formula = [&] { return juce::String (osc().formula); };
            const auto before = formula();
            CHECK (write ("sin1(ph * 2)").contains ("SQN-M009"));
            CHECK (formula() == before && b->mcp().proposals().empty());
            b->mcp().setConfirmUi (true);
            CHECK (write ("sin1(ph * 2)").contains ("\"state\":\"waiting\""));
            CHECK (formula() == before && b->mcp().proposals().size() == 1);
            CHECK (b->mcp().mcpState().proposals.size() == 1 && b->mcp().mcpState().proposals[0].before && b->mcp().mcpState().proposals[0].after);
            CHECK (ui::mcpBadge (b->mcp().mcpState()).warn && ! b->mcp().mcpState().log.empty());
            CHECK (b->mcp().accept (b->mcp().proposals()[0].id) == sqn::mcp::AcceptStatus::Accepted);
            CHECK (formula() == "sin1(ph * 2)" && b->session().topStepIsMcp());
            CHECK (write ("sin1(ph * 3)").contains ("waiting"));
            CHECK (b->mcp().reject (b->mcp().proposals().back().id));
            CHECK (formula() == "sin1(ph * 2)");
            CHECK (write ("sin1(ph * 3)").contains ("waiting") && b->mcp().proposals().back().state == sqn::mcp::ProposalState::Waiting);
            CHECK (b->mcp().renewMcpToken() && b->mcp().proposals().back().revoked);
            CHECK (b->mcp().accept (b->mcp().proposals().back().id) == sqn::mcp::AcceptStatus::Revoked && formula() == "sin1(ph * 2)");
            ui::UserSettings::set (ui::McpLink::kConfirmKey, "0");
            CHECK (write ("sin1(ph * 4)").contains ("\"changed\":true"));
            CHECK (formula() == "sin1(ph * 4)");
            // A preset keeps being the origin of the sound, and its change is a step MCP may take back.
            const auto load = post (port, "tools/call", "load_preset", "\"name\":\"load_preset\",\"arguments\":{\"instance_id\":\"" + idB + "\",\"revision\":"
                                                                      + juce::String ((int) b->session().contentRevision()) + ",\"id\":\"factory:bass\"},");
            CHECK (load.contains ("\"changed\":true") && b->presets().key() == "factory:bass" && b->session().topStepIsMcp());
            ui::UserSettings::set (ui::McpLink::kConfirmKey, "1");
        }
        b.reset();
        CHECK (post (port, "tools/call", "get_status", call).contains ("SQN-M005"));

        // A state from another thread waits for the message thread. Whatever the AI asks is answered after it is applied,
        // also when the request is served before the processor hears of the load (here: only the server's jobs run).
        {
            auto doc = sqn::initDocument();
            doc.name = "Waiting sound";
            const auto state = sqn::serializePatch (doc);
            std::thread loader ([&] { a->setStateInformation (state.data(), (int) state.size()); });
            untilWaiting (*a);
            const auto answer = post (port, "tools/call", "list_instances", "\"name\":\"list_instances\",",
                                      [] { ui::McpLink::service().tick(); juce::Thread::sleep (2); });
            CHECK (answer.contains ("Waiting sound"));
            loader.join();

            // Accepting a proposal applies the load first: the proposal is for the sound that is about to go.
            pump (1500);  // the limit of changes per second
            a->mcp().setConfirmUi (true);
            uint32_t osc = 0;
            for (const auto& slot : a->session().document().slots)
                if (slot.role == sqn::Role::Osc)
                    osc = slot.id;
            const auto asked = post (port, "tools/call", "set_formula", "\"name\":\"set_formula\",\"arguments\":{\"instance_id\":\"" + juce::String (a->mcp().instanceId()) + "\",\"revision\":"
                                                        + juce::String ((int) a->session().contentRevision()) + ",\"slot\":" + juce::String ((int) osc) + ",\"text\":\"sin1(ph * 5)\"},");
            CHECK (asked.contains ("waiting"));
            const auto proposals = a->mcp().proposals();
            const auto proposal = proposals.empty() ? std::string() : proposals.back().id;
            doc.name = "Another sound";
            const auto other = sqn::serializePatch (doc);
            std::thread second ([&] { a->setStateInformation (other.data(), (int) other.size()); });
            untilWaiting (*a);
            CHECK (a->mcp().accept (proposal) == sqn::mcp::AcceptStatus::Expired);
            CHECK (a->session().document().name == "Another sound");
            second.join();

            // "Klang behalten" while a load waits: the load comes first, so nothing old is released in its place.
            aiGain (*a, 3.0);
            doc.name = "Third sound";
            const auto third = sqn::serializePatch (doc);
            const auto label = measuredGuard (*a);
            std::thread last ([&] { a->setStateInformation (third.data(), (int) third.size()); });
            untilWaiting (*a);
            const auto releases = a->session().releases();
            a->mcp().keepSound (label);
            CHECK (a->session().document().name == "Third sound" && a->session().releases() == releases);
            last.join();
        }

        ui::UserSettings::set (ui::McpLink::kEnabledKey, "0");
        pumpUntil ([&] { return ! a->mcp().attached() && ! service.status().running; });
        CHECK (! a->mcp().attached() && ! service.status().running);
        ui::UserSettings::set (ui::McpLink::kEnabledKey, "1");
        pumpUntil ([&] { return service.status().running; });
        CHECK (service.status().running);
    }
    testWaitingLoadsKeepTheNote();
    CHECK (! service.status().running);  // the last instance is gone: port and threads with it

    // A start that fails is a problem the panel and the status line show, not "starting" for ever.
    {
        dir.getChildFile ("mcp").deleteRecursively();
        CHECK (dir.getChildFile ("mcp").replaceWithText ("in the way"));
        auto c = std::make_unique<SqnProcessor>();
        pumpUntil ([&] { return ! c->mcp().mcpState().server.problem.empty(); });
        const auto state = c->mcp().mcpState();
        CHECK (state.access && ! state.server.running && ! state.server.problem.empty());
        CHECK (ui::mcpBadge (state).warn);
        c.reset();
        dir.getChildFile ("mcp").deleteFile();
    }
    dir.deleteRecursively();
    std::printf ("mcp plugin tests: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
