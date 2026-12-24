#include "UserSettings.h"

namespace ui
{
juce::File UserSettings::folder()
{
    if (const char* e = std::getenv ("SQN_USER_DIR"))
        return juce::File (e);
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Klirrwerk").getChildFile ("SQN");
}

namespace
{
juce::PropertiesFile::Options options()
{
    juce::PropertiesFile::Options o;
    o.storageFormat = juce::PropertiesFile::storeAsXML;
    return o;
}
}

// A fresh PropertiesFile each time: the file is tiny, and another instance (or the app) may have written it in between.
juce::String UserSettings::get (const juce::String& key, const juce::String& fallback)
{
    const auto f = folder().getChildFile ("settings.xml");
    if (! f.existsAsFile())
        return fallback;
    juce::PropertiesFile p (f, options());
    return p.getValue (key, fallback);
}

bool UserSettings::set (const juce::String& key, const juce::String& value)
{
    const auto dir = folder();
    if (! dir.createDirectory().wasOk())
        return false;
    juce::PropertiesFile p (dir.getChildFile ("settings.xml"), options());
    p.setValue (key, value);
    return p.saveIfNeeded();
}
}
