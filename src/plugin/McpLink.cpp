// SPDX-License-Identifier: AGPL-3.0-only
#include "McpLink.h"

#include <cstdlib>

#include "PluginProcessor.h"
#include "Ui.h"
#include "UserSettings.h"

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

sqn::CommandResult McpLink::undo() { return proc.session().undo(); }
sqn::CommandResult McpLink::loadPreset (const sqn::PresetEntry& p) { return proc.presetsAsIs().load (p); }
sqn::CommandResult McpLink::loadSound (sqn::Document d) { return proc.presetsAsIs().loadSound (std::move (d)); }
bool McpLink::confirmRequired() { return UserSettings::get (kConfirmKey) != "0"; }
bool McpLink::audioAllowed() { return UserSettings::get (kAudioKey) == "1"; }
bool McpLink::diceBusy() { return proc.dice().rolling(); }
sqn::Lang McpLink::language() { return ui::lang(); }
const sqn::BlockLibrary& McpLink::blockLibrary() { return proc.blockLibrary(); }

std::vector<sqn::mcp::Proposal> McpLink::proposals() const
{
    return attached() ? service().proposals().list (id) : std::vector<sqn::mcp::Proposal>();
}
sqn::mcp::AcceptStatus McpLink::accept (const std::string& proposalId)
{
    return attached() ? service().proposals().accept (proposalId) : sqn::mcp::AcceptStatus::Unknown;
}
bool McpLink::reject (const std::string& proposalId) { return attached() && service().proposals().reject (proposalId); }

std::string McpLink::displayName()
{
    if (trackName.isNotEmpty())
        return trackName.toStdString();
    const auto& patch = proc.session().document().name;
    return patch.empty() ? std::string ("Sine Qua Non") : patch;
}
}
