// SPDX-License-Identifier: AGPL-3.0-only
#include "McpLink.h"

#include <cstdlib>

#include "PluginProcessor.h"
#include "Ui.h"
#include "UserSettings.h"
#include "sqn/mcp/token.h"

namespace ui
{
sqn::mcp::Service& McpLink::service()
{
    static sqn::mcp::Service s ([]
    {
        sqn::mcp::ServerOptions o;
        o.userDir = std::filesystem::path (std::u8string (reinterpret_cast<const char8_t*> (UserSettings::folder().getFullPathName().toRawUTF8())));
       #if defined(SQN_DEV_TOOLS) || defined(SQN_MCP_TEST_PORT)
        // For developer and test builds: another wish port, so a test run never takes the port of a running synth.
        if (const char* p = std::getenv ("SQN_MCP_PORT"))
            o.basePort = juce::String (p).getIntValue();
       #endif
       #if defined(JucePlugin_VersionString)
        o.protocol.version = JucePlugin_VersionString;
       #endif
        return o;
    }());
    return s;
}

void McpLink::tick()
{
    if (ticks++ % kTicksPerCheck == 0)
    {
        const bool wanted = UserSettings::get (kEnabledKey) == "1";
        // Kept in the server, not asked per request: listing the tools must not wait for the message thread.
        service().setBasicTools (UserSettings::get (kBasicKey) == "1");
        if (wanted && ! attached())
            id = service().attach (*this);
        else if (! wanted)
            detach();
    }
    if (attached())
        service().tick();
}

void McpLink::detach()
{
    if (! attached())
        return;
    service().detach (id);
    id.clear();
}

sqn::Session& McpLink::session() { return proc.session(); }
void McpLink::applyPending() { proc.applyWaitingLoads(); }
bool McpLink::renderingOffline() { return proc.isNonRealtime(); }
// Not proc.execute: it applies waiting loads, and one that arrives after the request was checked must come after it.
// Like proc.execute it closes an open wheel gesture first, so the command is its own undo step.
sqn::CommandResult McpLink::execute (const sqn::Command& c)
{
    proc.interruptStepEdit();
    return proc.session().execute (c);
}

sqn::CommandResult McpLink::undo (std::span<const sqn::Setting> keep)
{
    proc.interruptStepEdit();
    return proc.session().undo (keep);
}
sqn::CommandResult McpLink::loadPreset (const sqn::PresetEntry& p) { return proc.presetsAsIs().load (p); }
sqn::CommandResult McpLink::loadSound (sqn::Document d) { return proc.presetsAsIs().loadSound (std::move (d)); }
bool McpLink::confirmRequired() { return UserSettings::get (kConfirmKey) != "0"; }
bool McpLink::audioAllowed() { return UserSettings::get (kAudioKey) == "1"; }
bool McpLink::diceBusy() { return proc.dice().rolling(); }
sqn::Lang McpLink::language() { return ui::lang(); }
const sqn::BlockLibrary& McpLink::blockLibrary() { return proc.blockLibrary(); }

std::vector<sqn::mcp::Proposal> McpLink::proposals() const
{
    return attached() ? service().listProposals (id) : std::vector<sqn::mcp::Proposal>();
}
sqn::mcp::AcceptStatus McpLink::accept (const std::string& proposalId)
{
    if (! attached())
        return sqn::mcp::AcceptStatus::Unknown;
    proc.interruptStepEdit();  // the click comes after the wheel: that step is finished
    return service().acceptProposal (proposalId);
}
bool McpLink::reject (const std::string& proposalId) { return attached() && service().rejectProposal (proposalId); }

McpState McpLink::mcpState()
{
    McpState s;
    s.access = UserSettings::get (kEnabledKey) == "1";
    s.audio = audioAllowed();
    s.confirm = confirmRequired();
    s.basic = UserSettings::get (kBasicKey) == "1";
    s.nowMs = juce::Time::currentTimeMillis();
    const auto guard = proc.guard().view();
    s.guarded = guard.guarded;
    s.releaseMeasure = guard.measure;
    s.releaseRiseDb = guard.riseDb;
    s.releaseMeasured = guard.measured;
    if (attached())
    {
        s.server = service().status();
        s.proposals = proposals();
        s.log = service().log();
        s.droppedChanges = service().droppedChanges();
        s.louder = service().louderNotice (id);
    }
    else if (s.access && ticks > 0)
        s.server.problem = "could not start";  // tried and got no instance id: not "starting" for ever
    return s;
}

void McpLink::setMcpSwitch (McpSwitch which, bool on)
{
    const char* key = which == McpSwitch::Access ? kEnabledKey : which == McpSwitch::Audio ? kAudioKey
                    : which == McpSwitch::Basic ? kBasicKey : kConfirmKey;
    UserSettings::set (key, on ? "1" : "0");
    if (which == McpSwitch::Basic)
        service().setBasicTools (on);
    if (which == McpSwitch::Access)
    {
        ticks = 0;  // the switch counts at once, not after the next second
        tick();
    }
}

std::string McpLink::mcpToken() { return attached() ? sqn::mcp::readToken (service().userDir()) : std::string(); }
bool McpLink::renewMcpToken() { return attached() && service().renewToken(); }

void McpLink::clearDecidedProposals()
{
    if (attached())
        service().clearDecidedProposals (id);
}

void McpLink::dismissLouderNotice()
{
    if (attached())
        service().dismissLouderNotice (id);
}

void McpLink::keepSound (uint64_t measured)
{
    // A load that waits replaces the sound. Keep was clicked for the old one: the new one has not been heard.
    applyPending();
    // The label may be older than the session (an AI, the host, the sample rate): then this starts the next measurement.
    const auto guard = proc.guard().view();
    if (! guard.guarded || guard.measured != measured || guard.measure == sqn::mcp::Measure::Pending)
        return;
    proc.interruptStepEdit();  // release() closes the session's gesture: the host's ends with it
    proc.session().release();
    dismissLouderNotice();
}

std::string McpLink::displayName()
{
    {
        const std::lock_guard<std::mutex> lock (trackNameMutex);
        if (trackName.isNotEmpty())
            return trackName.toStdString();
    }
    const auto& patch = proc.session().document().name;
    return patch.empty() ? std::string ("Sine Qua Non") : patch;
}
}
