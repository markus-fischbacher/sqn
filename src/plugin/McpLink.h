// SPDX-License-Identifier: AGPL-3.0-only
// One instance's connection to the MCP server of the process (core/include/sqn/mcp, docs/SPEC-mcp-v0.1.md).
//
// The server is OFF unless the person switched "KI-Zugriff" on: the user setting "mcp_enabled" = "1" (global for the
// installation, never in a patch or project, so a foreign project cannot switch it on). While it is off there is no
// instance id, no socket, no thread and no token file. Everything here runs on the message thread, driven by the
// processor's timer, so a plug-in scan never starts anything from a constructor.
#pragma once

#include <juce_core/juce_core.h>

#include <mutex>
#include <string>

#include "McpHost.h"

class SqnProcessor;

namespace ui
{
class McpLink : private sqn::mcp::InstanceHost, public McpHost
{
public:
    static constexpr const char* kEnabledKey = "mcp_enabled";
    static constexpr const char* kAudioKey = "mcp_audio";      // "1": the AI may get the sound of a preview
    static constexpr const char* kConfirmKey = "mcp_confirm";  // "0": changes apply without asking (on by default)
    static constexpr const char* kBasicKey = "mcp_basic";      // "1": the server offers only the basic tools
    static constexpr int kTicksPerCheck = 30;  // the switch is read once a second at 30 Hz

    explicit McpLink (SqnProcessor& p) : proc (p) {}
    ~McpLink() override { detach(); }
    McpLink (const McpLink&) = delete;
    McpLink& operator= (const McpLink&) = delete;

    void tick();    // every timer step: follows the switch, serves waiting requests
    void detach();  // first thing when the processor goes away
    // Any thread: the AU wrapper passes the host's call on where it arrives (the VST3 wrapper moves it to the message thread).
    void setTrackName (const juce::String& name)
    {
        const std::lock_guard<std::mutex> lock (trackNameMutex);
        trackName = name;
    }

    bool attached() const { return ! id.empty(); }
    const std::string& instanceId() const { return id; }

    // ---- Confirmation mode, for the UI (message thread). A UI that shows the proposals and offers "accept" and "reject"
    // says so with setConfirmUi; until then every change is refused while confirmation mode is on.
    void setConfirmUi (bool present) { confirmUi = present; }
    std::vector<sqn::mcp::Proposal> proposals() const;
    sqn::mcp::AcceptStatus accept (const std::string& proposalId);
    bool reject (const std::string& proposalId);

    // ---- McpHost, for the panel
    McpState mcpState() override;
    void setMcpSwitch (McpSwitch, bool on) override;
    std::string mcpToken() override;
    bool renewMcpToken() override;
    sqn::mcp::AcceptStatus acceptProposal (const std::string& proposalId) override { return accept (proposalId); }
    bool rejectProposal (const std::string& proposalId) override { return reject (proposalId); }
    void clearDecidedProposals() override;
    void dismissLouderNotice() override;
    void keepSound (uint64_t measured) override;

    // The one server of this process. Made at the first use (it starts nothing by itself).
    static sqn::mcp::Service& service();

private:
    sqn::Session& session() override;
    void applyPending() override;
    std::string displayName() override;
    bool renderingOffline() override;
    sqn::CommandResult execute (const sqn::Command&) override;
    sqn::CommandResult undo (std::span<const sqn::Setting> keep) override;
    sqn::CommandResult loadPreset (const sqn::PresetEntry&) override;
    sqn::CommandResult loadSound (sqn::Document) override;
    bool confirmRequired() override;
    bool canConfirm() override { return confirmUi; }
    bool audioAllowed() override;
    bool diceBusy() override;
    sqn::Lang language() override;
    const sqn::BlockLibrary& blockLibrary() override;

    SqnProcessor& proc;
    std::string id;
    std::mutex trackNameMutex;  // never taken by the audio thread
    juce::String trackName;
    bool confirmUi = false;
    int ticks = 0;
};
}
