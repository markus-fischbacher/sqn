// SPDX-License-Identifier: AGPL-3.0-only
// Developer tools only (SQN_DEV_TOOLS=ON, never in CI artefacts or releases; ctest sqn_dev_tools_guard scans for the marker strings).
// The dev mailbox: a plain folder, no socket, no network. tools/live-test/run.py writes one command file per job into
//   <user dir>/dev/commands/<id>.json      {"cmd": "...", ...arguments}
// and waits for
//   <user dir>/dev/results/<id>.json       {"ok": true, ...} or {"ok": false, "error": "..."}
// (<user dir> = ui::UserSettings::folder(), SQN_USER_DIR overrides). Live cannot choose a preset in the plug-in, rename a knob or bind a
// macro, and its Remote Script cannot read what the plug-in did with the host's automation: this can.
//
// With several instances in one host a command says which one it means: "to", "not" or "where" (see addressedTo).
//
// Threads: everything runs on the message thread (the processor's 30 Hz timer calls poll() every 200 ms). The audio thread never
// touches it; the only link is the processor's existing counter of ignored host moves (serviceIgnoredAutomation, message thread).
// The mailbox is inert until the folder dev/commands exists (run.py creates it), so a developer build used by hand does nothing.
#pragma once
#if defined(SQN_DEV_TOOLS)
#include <juce_core/juce_core.h>

#include <vector>

class SqnProcessor;

namespace ui::dev
{
class DevMailbox
{
public:
    explicit DevMailbox (SqnProcessor& p) : proc (p) {}

    // Message thread. Takes the oldest command file that is there (an atomic rename claims it, so two instances never both run one).
    void poll();
    // Runs one command; returns the result object. Public for the tests.
    juce::var handle (const juce::var& command);
    // Called by the processor each time it reports an ignored host move (the moment the status message would be shown).
    void noteIgnoredAutomation (bool effect, int index, int macro);

    static juce::File folder();

private:
    juce::var state() const;

    SqnProcessor& proc;
    const juce::String instance = juce::Uuid().toString();
    struct Ignored { bool effect; int index; int macro; double ms; };
    std::vector<Ignored> ignored;
};
}  // namespace ui::dev
#endif
