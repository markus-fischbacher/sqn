#include "ThemeManager.h"

#include <algorithm>

#include "UserSettings.h"
#include "sqn/curves.h"

namespace ui
{
namespace
{
const char* const kReadme =
    "Sine Qua Non - eigene Themes / own themes\n"
    "\n"
    "DE: Lege hier Dateien mit der Endung .json ab. Jede Datei ist ein Theme (Farben, Schriften, Formen). Kopiere _vorlage.json,\n"
    "    gib der Kopie einen neuen Namen, ändere \"id\" und \"name\" und passe die Werte an. Gespeicherte Änderungen siehst Du sofort.\n"
    "    Dateien, die mit _ beginnen, werden nicht gelesen. Es werden höchstens 64 Dateien mit je 256 KB gelesen.\n"
    "    Fehler zeigt SQN mit einer Kennung (SQN-T001 bis SQN-T008) und einer Hilfeseite. Ein kaputtes Theme stürzt nie ab:\n"
    "    es gilt Neon Cyber oder das zuletzt gültige Theme.\n"
    "\n"
    "EN: Put files ending in .json here. Each file is one theme (colours, fonts, shapes). Copy _vorlage.json, rename the copy,\n"
    "    change \"id\" and \"name\" and adjust the values. You see saved changes immediately.\n"
    "    Files starting with _ are not read. At most 64 files of 256 KB each are read.\n"
    "    SQN reports errors with an ID (SQN-T001 to SQN-T008) and a help page. A broken theme never crashes anything:\n"
    "    Neon Cyber or the last valid theme is used.\n";
}

ThemeManager::ThemeManager()
{
    createFolderOnce();
    glowSetting() = juce::jlimit (0, 2, UserSettings::get ("glow", "2").getIntValue());
    animateCurvesSetting() = UserSettings::get ("animateCurves", "1") != "0";
    curveHoldSetting() = sqn::curves::clampHold (UserSettings::get ("curveHoldBeats", "3").getFloatValue());
    signature = signatureOf (listFolder());
    cat = sqn::buildThemeCatalog (readFolder());
    selected = UserSettings::get ("theme", "neon-cyber").toStdString();
    const std::string file = UserSettings::get ("themeFile").toStdString();

    // Start: the chosen theme, or Neon Cyber with one message if it is gone or broken. The choice is not overwritten: when the
    // file comes back it is used again.
    const sqn::ThemeEntry* e = cat.find (selected);
    if (e == nullptr)
    {
        active = "neon-cyber";
        e = cat.find (active);
        if (selected.rfind ("user:", 0) == 0)
        {
            bool found = false;
            for (const auto& r : cat.rejected)
                if (r.file == file && ! r.diagnostics.empty())
                    startupNotices.push_back (r.diagnostics[0]), found = true;
            if (! found)
                startupNotices.push_back (sqn::makeDiagnostic (sqn::ErrorId::TFileUnreadable, 0, 1, { file.empty() ? selected : file, "0" }));
        }
    }
    else
    {
        active = e->key;
        if (! e->diagnostics.empty())
            startupNotices.push_back (e->diagnostics[0]);
    }
    for (const auto& d : cat.builtinProblems)
        startupNotices.push_back (d);
    if (e != nullptr)
    {
        themeStorage() = e->theme;
        activeFile = e->builtin ? std::string() : e->file;
    }
}

ThemeManager::~ThemeManager()
{
    stopTimer();
    themeStorage() = sqn::neonCyberTheme();  // nothing left to watch: the next window starts from the default again
    releaseFontCache();
}

void ThemeManager::addListener (Listener* l)
{
    listeners.push_back (l);
    if (! isTimerRunning())
        startTimer (1000);
    if (! startupNotices.empty())  // shown once, to the first window
    {
        const auto n = std::move (startupNotices);
        startupNotices.clear();
        for (const auto& d : n)
            l->themeNotice (d);
    }
}

void ThemeManager::removeListener (Listener* l)
{
    listeners.erase (std::remove (listeners.begin(), listeners.end(), l), listeners.end());
    if (listeners.empty())
        stopTimer();
}

juce::File ThemeManager::themesFolder() const { return UserSettings::folder().getChildFile ("Themes"); }

// First start: the folder with a README and a template (a copy of Neon Cyber). Never written again, never overwritten.
void ThemeManager::createFolderOnce()
{
    const auto dir = themesFolder();
    if (dir.exists() || ! dir.createDirectory().wasOk())
        return;
    dir.getChildFile ("README.txt").replaceWithText (juce::String::fromUTF8 (kReadme));
    if (const char* t = sqn::builtinThemeFile ("neon-cyber"))
        dir.getChildFile ("_vorlage.json").replaceWithText (juce::String::fromUTF8 (t));
}

// The theme files in the folder, by name: not "_vorlage.json" (a template) and no macOS "._" files, at most 64 (the rest is skipped).
std::vector<juce::File> ThemeManager::listFolder() const
{
    juce::Array<juce::File> files;
    themesFolder().findChildFiles (files, juce::File::findFiles, false, "*.json");
    std::vector<juce::File> list;
    for (const auto& f : files)
        if (! f.getFileName().startsWithChar ('_') && ! f.getFileName().startsWithChar ('.'))
            list.push_back (f);
    std::sort (list.begin(), list.end(), [] (const juce::File& x, const juce::File& y) { return x.getFileName() < y.getFileName(); });
    if (list.size() > static_cast<size_t> (sqn::kMaxThemeFiles))
        list.resize (static_cast<size_t> (sqn::kMaxThemeFiles));
    return list;
}

juce::String ThemeManager::signatureOf (const std::vector<juce::File>& list)
{
    juce::String sig;
    for (const auto& f : list)
        sig << f.getFileName() << '|' << f.getSize() << '|' << f.getLastModificationTime().toMilliseconds() << ';';
    return sig;
}

std::vector<sqn::ThemeSource> ThemeManager::readFolder() const
{
    std::vector<sqn::ThemeSource> out;
    for (const auto& f : listFolder())
    {
        sqn::ThemeSource s;
        s.file = f.getFileName().toStdString();
        if (f.getSize() > static_cast<juce::int64> (sqn::kMaxThemeFileBytes))
            s.tooLarge = true;  // not read at all
        else
        {
            juce::MemoryBlock mb;
            if (f.loadFileAsData (mb))
                s.bytes.assign (static_cast<const char*> (mb.getData()), mb.getSize());
            else
                s.readable = false;
        }
        out.push_back (std::move (s));
    }
    return out;
}

void ThemeManager::timerCallback()
{
    bool any = false;
    for (auto* l : std::vector<Listener*> (listeners))
        any = any || l->themeWatcherActive();
    if (! any)
        return;
    // The cheap part first: names, sizes, times. Only a change reads the files.
    if (signatureOf (listFolder()) != signature)
        rescanNow();
}

void ThemeManager::rescanNow()
{
    signature = signatureOf (listFolder());
    cat = sqn::buildThemeCatalog (readFolder());

    const std::string oldActive = active;
    const sqn::ThemeEntry* here = cat.find (active);
    if (here == nullptr && ! activeFile.empty())  // the id inside the file was edited: follow the file
        for (const auto& e : cat.entries)
            if (! e.builtin && e.file == activeFile)
                here = &e;
    if (const sqn::ThemeEntry* wanted = cat.find (selected); wanted != nullptr && selected != active)
        here = wanted;  // the chosen theme was missing or broken at the start and is valid now

    if (here != nullptr)
    {
        if (selected == oldActive && here->key != oldActive)
            selected = here->key, store();
        active = here->key;
        activeFile = here->builtin ? std::string() : here->file;
        if (here->theme != theme())
        {
            apply (here->theme);
            if (! here->diagnostics.empty())
                notice (here->diagnostics[0]);
        }
        return;
    }
    // The active user theme is gone or no longer valid: the last valid one stays (a half-saved file must not flash Neon Cyber).
    for (const auto& r : cat.rejected)
        if (r.file == activeFile && ! r.diagnostics.empty())
        {
            notice (r.diagnostics[0]);
            return;
        }
    if (! activeFile.empty())
        notice (sqn::makeDiagnostic (sqn::ErrorId::TFileUnreadable, 0, 1, { activeFile, "0" }));
}

bool ThemeManager::select (const std::string& key)
{
    const sqn::ThemeEntry* e = cat.find (key);
    if (e == nullptr)
        return false;
    active = selected = e->key;
    activeFile = e->builtin ? std::string() : e->file;
    store();
    apply (e->theme);
    if (! e->diagnostics.empty())
        notice (e->diagnostics[0]);
    return true;
}

void ThemeManager::setGlow (int v)
{
    glowSetting() = juce::jlimit (0, 2, v);
    UserSettings::set ("glow", juce::String (glowSetting()));
    for (auto* l : std::vector<Listener*> (listeners))
        l->themeChanged();
}

void ThemeManager::setAnimateCurves (bool on)
{
    animateCurvesSetting() = on;
    UserSettings::set ("animateCurves", on ? "1" : "0");
    for (auto* l : std::vector<Listener*> (listeners))
        l->themeChanged();
}

void ThemeManager::store()
{
    UserSettings::set ("theme", juce::String (selected));
    UserSettings::set ("themeFile", juce::String (activeFile));
}

void ThemeManager::apply (const sqn::Theme& t)
{
    themeStorage() = t;
    for (auto* l : std::vector<Listener*> (listeners))
        l->themeChanged();
}

void ThemeManager::notice (const sqn::Diagnostic& d)
{
    for (auto* l : std::vector<Listener*> (listeners))
        l->themeNotice (d);
}
}
