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
