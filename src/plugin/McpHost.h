// SPDX-License-Identifier: AGPL-3.0-only
// What the "AI access" panel (McpPanel) shows and can do. McpLink implements it with the server of the process; the
// tests and the picture gallery use a made-up one. Message thread only.
#pragma once

#include <string>
#include <vector>

#include "sqn/mcp/server.h"

namespace ui
{
enum class McpSwitch
{
    Access,   // "KI-Zugriff": off by default
    Audio,    // "send audio to the AI": off by default
    Confirm,  // ask before every change: ON by default
};

struct McpState
{
    bool access = false, audio = false, confirm = true;
    sqn::mcp::ServerStatus server;
    int wishedPort = sqn::mcp::kDefaultPort;
    std::vector<sqn::mcp::Proposal> proposals;  // oldest first, of this instance
    std::vector<sqn::mcp::LogEntry> log;        // newest last, of the process
    long long nowMs = 0;                        // the clock the log times are compared with
    size_t droppedChanges = 0;                  // older changes that had to leave the log
    double louder = 0.0;                        // without confirmation: a change made the sound this much louder (dB)
    bool guarded = false;                       // unreleased changes of the AI: the guard is on (also with access off)
    sqn::mcp::Measure releaseMeasure = sqn::mcp::Measure::Pending;
    double releaseRiseDb = 0.0;                 // releasing makes it this much louder
};

class McpHost
{
public:
    virtual ~McpHost() = default;
    virtual McpState mcpState() = 0;
    virtual void setMcpSwitch (McpSwitch, bool on) = 0;
    virtual std::string mcpToken() = 0;  // "" = none yet; only for the person's screen and clipboard
    virtual bool renewMcpToken() = 0;
    virtual sqn::mcp::AcceptStatus acceptProposal (const std::string& id) = 0;
    virtual bool rejectProposal (const std::string& id) = 0;
    virtual void clearDecidedProposals() = 0;
    virtual void dismissLouderNotice() {}
    virtual void keepSound() {}  // "Klang behalten": only ever from a click of the person
};
}
