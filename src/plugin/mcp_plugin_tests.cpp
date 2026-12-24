// SPDX-License-Identifier: AGPL-3.0-only
// The MCP server inside the plug-in (McpLink.h): off by default, follows the switch through the processor's timer,
// lists the instances, closes the port with the last one. Needs SQN_USER_DIR (never the real folder) and SQN_MCP_PORT=0.
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <thread>

#include "PluginProcessor.h"
#include "UserSettings.h"
#include "sqn/patch_file.h"
#include "sqn/patches.h"

namespace
{
int failures = 0;
#define CHECK(cond) do { if (! (cond)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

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
            while (s.waitUntilReady (true, 3000) == 1)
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
        pump (1500);
        CHECK (a->mcp().attached() && service.status().running && service.status().port > 0);
        CHECK (dir.getChildFile ("mcp").getChildFile ("token").existsAsFile());
        auto b = std::make_unique<SqnProcessor>();
        juce::AudioProcessor::TrackProperties track;
        track.name = juce::String ("Kick track");
        b->updateTrackProperties (track);
        pump (200);  // the first timer step of the new instance attaches it
        CHECK (b->mcp().attached() && b->mcp().instanceId() != a->mcp().instanceId());

        const int port = service.status().port;
        const auto list = post (port, "tools/call", "list_instances", "\"name\":\"list_instances\",");
        CHECK (list.contains (a->mcp().instanceId().c_str()) && list.contains (b->mcp().instanceId().c_str()));
        CHECK (list.contains ("Kick track"));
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
            CHECK (b->mcp().accept (b->mcp().proposals()[0].id) == sqn::mcp::AcceptStatus::Accepted);
            CHECK (formula() == "sin1(ph * 2)" && b->session().topStepIsMcp());
            CHECK (write ("sin1(ph * 3)").contains ("waiting"));
            CHECK (b->mcp().reject (b->mcp().proposals().back().id));
            CHECK (formula() == "sin1(ph * 2)");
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
            juce::Thread::sleep (200);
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
            juce::Thread::sleep (200);
            CHECK (a->mcp().accept (proposal) == sqn::mcp::AcceptStatus::Expired);
            CHECK (a->session().document().name == "Another sound");
            second.join();
        }

        ui::UserSettings::set (ui::McpLink::kEnabledKey, "0");
        pump (1500);
        CHECK (! a->mcp().attached() && ! service.status().running);
        ui::UserSettings::set (ui::McpLink::kEnabledKey, "1");
        pump (1500);
        CHECK (service.status().running);
    }
    CHECK (! service.status().running);  // the last instance is gone: port and threads with it
    dir.deleteRecursively();
    std::printf ("mcp plugin tests: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
