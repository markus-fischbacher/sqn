// SPDX-License-Identifier: AGPL-3.0-only
// A made-up server for the tests and the picture gallery: nothing opens a socket, nothing is read from disk.
#pragma once

#include <algorithm>
#include <memory>

#include "McpHost.h"
#include "sqn/document.h"

namespace ui
{
struct McpFakeHost : McpHost
{
    McpState state;
    std::string token = "made-up-token-for-tests-and-pictures-only", calls;
    sqn::mcp::AcceptStatus answer = sqn::mcp::AcceptStatus::Accepted;

    McpState mcpState() override { return state; }
    void setMcpSwitch (McpSwitch s, bool on) override
    {
        (s == McpSwitch::Access ? state.access : s == McpSwitch::Audio ? state.audio : s == McpSwitch::Basic ? state.basic : state.confirm) = on;
        calls += std::string ("switch") + std::to_string (static_cast<int> (s)) + (on ? "+ " : "- ");
    }
    std::string mcpToken() override { return token; }
    bool renewMcpToken() override
    {
        token = "another-made-up-token";
        calls += "renew ";
        return true;
    }
    sqn::mcp::AcceptStatus acceptProposal (const std::string& id) override
    {
        calls += "accept:" + id + " ";
        if (answer == sqn::mcp::AcceptStatus::Accepted)
            set (id, sqn::mcp::ProposalState::Accepted);
        return answer;
    }
    bool rejectProposal (const std::string& id) override
    {
        calls += "reject:" + id + " ";
        set (id, sqn::mcp::ProposalState::Rejected);
        return true;
    }
    void clearDecidedProposals() override
    {
        std::erase_if (state.proposals, [] (const auto& p) { return p.state != sqn::mcp::ProposalState::Waiting; });
        calls += "clear ";
    }
    void dismissLouderNotice() override
    {
        state.louder = 0.0;
        calls += "dismiss ";
    }
    void keepSound (uint64_t) override { calls += "keep "; state.guarded = false; }
    void set (const std::string& id, sqn::mcp::ProposalState s)
    {
        for (auto& p : state.proposals)
            if (p.id == id)
                p.state = s;
    }

    void running (int port = sqn::mcp::kDefaultPort)
    {
        state.access = true;
        state.server.running = true;
        state.server.port = port;
    }
    void propose (const std::string& tool, const sqn::Document& before, const sqn::Document* after, const std::string& client = "Claude Code")
    {
        sqn::mcp::Proposal p;
        p.id = "p" + std::to_string (state.proposals.size() + 1);
        p.tool = tool;
        p.client = client;
        p.before = std::make_shared<const sqn::Document> (before);
        if (after != nullptr)
            p.after = std::make_shared<const sqn::Document> (*after);
        state.proposals.push_back (std::move (p));
    }
    // A few lines for the log page.
    void logSome()
    {
        state.nowMs = 1798100000000LL;
        const auto add = [this] (long long ago, std::string client, std::string what, std::string error, std::string note, int status, int count)
        {
            sqn::mcp::LogEntry e;
            e.unixMs = state.nowMs - ago;
            e.client = std::move (client);
            e.what = std::move (what);
            e.error = std::move (error);
            e.note = std::move (note);
            e.status = status;
            e.count = count;
            state.log.push_back (std::move (e));
        };
        add (90000, {}, {}, {}, {}, 401, 3);
        add (60000, "Claude Code", "list_instances", {}, {}, 200, 1);
        add (45000, "Claude Code", "render_audio", {}, "audio sent", 200, 1);
        add (30000, "Claude Code", "set_formula", "SQN-M014", {}, 200, 1);
        add (20000, "Claude Code", "set_formula", {}, "proposal", 200, 1);
        add (400, "Claude Code", "save_preset", {}, "saved preset Warm Pad", 200, 1);
    }
};
}
