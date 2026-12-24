// Settings of the person, not of a patch: global for all instances and the standalone app, kept on disk in
// <user data>/Klirrwerk/SQN/settings.xml (macOS: ~/Library/Klirrwerk/SQN/, JUCE's userApplicationDataDirectory; the developer-only dev mailbox uses its "dev" subfolder).
// Message thread only.
// SQN_USER_DIR overrides the folder (tests, screenshots: they must never touch the real one). Never written by the audio thread,
// never read by the engine: it holds look and language only. No network, no telemetry.
#pragma once
#include <juce_data_structures/juce_data_structures.h>

#include <optional>

namespace ui
{
class UserSettings
{
public:
    static juce::File folder();  // created when something is written
    static juce::String get (const juce::String& key, const juce::String& fallback = {});
    static bool set (const juce::String& key, const juce::String& value);  // false: not written (the old file stands)
};

// One value that is offered again and again (the app's current sound, once a second and at quit): written when it differs from
// what is known to be on the disk. A write that failed counts as not done, so the next offer tries again.
class KeptSetting
{
public:
    explicit KeptSetting (juce::String k) : key (std::move (k)) {}
    void offer (const juce::String& value)
    {
        if ((! written || value != *written) && UserSettings::set (key, value))
            written = value;
    }

private:
    const juce::String key;
    std::optional<juce::String> written;
};
}
