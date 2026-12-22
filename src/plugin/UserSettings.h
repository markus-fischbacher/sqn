// Settings of the person, not of a patch: global for all instances and the standalone app, kept on disk in
// <user data>/Klirrwerk/SQN/settings.xml (macOS: ~/Library/Klirrwerk/SQN/, JUCE's userApplicationDataDirectory; the developer-only dev mailbox uses its "dev" subfolder).
// Message thread only.
// SQN_USER_DIR overrides the folder (tests, screenshots: they must never touch the real one). Never written by the audio thread,
// never read by the engine: it holds look and language only. No network, no telemetry.
#pragma once
#include <juce_data_structures/juce_data_structures.h>

namespace ui
{
class UserSettings
{
public:
    static juce::File folder();  // created when something is written
    static juce::String get (const juce::String& key, const juce::String& fallback = {});
    static void set (const juce::String& key, const juce::String& value);
};
}
