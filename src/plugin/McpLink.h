// SPDX-License-Identifier: AGPL-3.0-only
// One instance's connection to the MCP server of the process (core/include/sqn/mcp, docs/SPEC-mcp-v0.1.md).
//
// The server is OFF unless the person switched "KI-Zugriff" on: the user setting "mcp_enabled" = "1" (global for the
// installation, never in a patch or project, so a foreign project cannot switch it on). While it is off there is no
// instance id, no socket, no thread and no token file. Everything here runs on the message thread, driven by the
// processor's timer, so a plug-in scan never starts anything from a constructor.
#pragma once

#include <juce_core/juce_core.h>

#include <string>

#include "sqn/mcp/server.h"

class SqnProcessor;

namespace ui
{
class McpLink : private sqn::mcp::InstanceHost
{
public:
    static constexpr const char* kEnabledKey = "mcp_enabled";
    static constexpr int kTicksPerCheck = 30;  // the switch is read once a second at 30 Hz

    explicit McpLink (SqnProcessor& p) : proc (p) {}
    ~McpLink() override { detach(); }
    McpLink (const McpLink&) = delete;
    McpLink& operator= (const McpLink&) = delete;

    void tick();    // every timer step: follows the switch, serves waiting requests
    void detach();  // first thing when the processor goes away
    void setTrackName (const juce::String& name) { trackName = name; }

    bool attached() const { return ! id.empty(); }
    const std::string& instanceId() const { return id; }

    // The one server of this process. Made at the first use (it starts nothing by itself).
    static sqn::mcp::Service& service();

private:
    sqn::Session& session() override;
    void applyPending() override;
    std::string displayName() override;
    bool renderingOffline() override;
    sqn::CommandResult execute (const sqn::Command&) override;

    SqnProcessor& proc;
    std::string id;
    juce::String trackName;
    int ticks = 0;
};
}
