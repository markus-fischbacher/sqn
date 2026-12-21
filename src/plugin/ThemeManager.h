// Themes at run time: finds the built-in themes and the files in the user's Themes folder, applies the chosen one, tells the
// editors when it changes, watches the folder while a window is visible, and stores the choice (global, not per patch).
// One instance per process (juce::SharedResourcePointer), message thread only. The format and all checks live in core
// (sqn/theme.h): here is only files, timers and the hand-over to the UI. Rules: docs/SPEC-themes-v1.0.md sections 4 to 6.
#pragma once
#include <juce_core/juce_core.h>

#include <string>
#include <vector>

#include "Ui.h"

namespace ui
{
class ThemeManager : private juce::Timer
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void themeChanged() = 0;                          // the theme or the glow setting changed: restyle and repaint
        virtual void themeNotice (const sqn::Diagnostic&) {}      // a message for the status line (with its help page)
        virtual bool themeWatcherActive() { return true; }        // false while the window is hidden: the folder is not polled then
    };

    ThemeManager();
    ~ThemeManager() override;

    void addListener (Listener*);
    void removeListener (Listener*);

    const sqn::ThemeCatalog& catalog() const { return cat; }
    const std::string& activeKey() const { return active; }
    // The choice of the person (what is stored): differs from activeKey() while that theme is missing or broken.
    const std::string& selectedKey() const { return selected; }
    bool select (const std::string& key);  // a pick from the menu: applies, stores, reports warnings of the theme

    int glow() const { return glowSetting(); }  // 0 off, 1 weak, 2 full
    void setGlow (int);
    void setAnimateCurves (bool);  // "Kurven animieren" (settings menu): stored like the glow, tells the listeners

    juce::File themesFolder() const;
    void rescanNow();  // also what the one-second poll does when the folder changed

private:
    void timerCallback() override;
    void createFolderOnce();
    std::vector<juce::File> listFolder() const;
    static juce::String signatureOf (const std::vector<juce::File>&);
    std::vector<sqn::ThemeSource> readFolder() const;
    void apply (const sqn::Theme&);
    void notice (const sqn::Diagnostic&);
    void store();

    sqn::ThemeCatalog cat;
    std::string active = "neon-cyber", selected = "neon-cyber", activeFile;
    juce::String signature;
    std::vector<Listener*> listeners;
    std::vector<sqn::Diagnostic> startupNotices;  // shown once to the first window
};
}
