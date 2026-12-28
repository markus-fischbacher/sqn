// The simple editor (package 8): header with preset, undo/redo, master and meter; slot list on the left; macros, settings
// and used knobs on the right; status line at the bottom. The patch canvas comes in Phase 2.
#pragma once
#include "AboutPanel.h"
#include "AppUi.h"
#include "CanvasView.h"
#include "DiagnosticsPanel.h"
#include "FormulaAssist.h"
#include "HelpPanel.h"
#include "LibraryPanel.h"
#include "McpPanel.h"
#include "MorphPanel.h"
#include "PluginProcessor.h"
#include "StatusMeters.h"
#include "PresetBrowser.h"
#include "SidePanels.h"
#include "SimpleView.h"
#include "SlotPanel.h"
#include "TemplatePicker.h"
#include "ThemeDraw.h"
#include "ThemeManager.h"
#include "TourPanel.h"
#include "Ui.h"

#include <optional>

namespace ui
{
// Writes a file completely or not at all (the old one stays). False: not written.
bool writeWholeFile (const juce::File&, const std::string&);

// Level bar with peak hold. Values in dBFS, -60..0.
class MeterBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    void update (float peakLinear, float dtSeconds);
    void paint (juce::Graphics&) override;
    float levelDb = -90.0f, holdDb = -90.0f;
    std::function<void()> onClick;  // "Kein Ton?"
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }

private:
    float holdAge = 0.0f;
    GlowCache glow;
};

// The gear in the header: opens the plug-in settings (language). Drawn from the theme's colours, no glyph needed.
class GearButton : public juce::Button
{
public:
    GearButton() : juce::Button ({}) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
};

// A header button that shows a symbol instead of its text in the compact layout (SPEC-oberflaeche 8: below 960x600 the header has no
// labels, only symbols with a tooltip). In the compact mode the button text is empty; the tooltip says what the symbol does.
class HeaderButton : public juce::TextButton
{
public:
    enum class Icon { Undo, Redo, Reference, Theme, Panic, View };
    explicit HeaderButton (Icon i) : icon (i) {}
    void setIconMode (bool on) { if (iconMode != on) { iconMode = on; repaint(); } }
    bool iconMode_() const { return iconMode; }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    Icon icon;
    bool iconMode = false;
};

// Clip lamp: lights up when a sample reached 0 dBFS, stays on until clicked (peak hold for clipping).
class ClipLamp : public juce::Component, public juce::SettableTooltipClient
{
public:
    bool lit = false;
    std::function<void()> onReset;
    GlowCache glow;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { lit = false; repaint(); if (onReset) onReset(); }
};
}

inline constexpr int kReferenceFirstId = 2;  // menu id of the first reference entry (1 = overview)
inline constexpr int kSignalFlowId = 900;    // menu id of the signal flow guide (above every reference entry)
inline constexpr int kBlockFirstId = 1000;   // the blocks of the library

// The tab bar: tells the editor when the tab changed (the canvas tab takes the whole width, the others share the right side).
class ViewTabs : public juce::TabbedComponent
{
public:
    using juce::TabbedComponent::TabbedComponent;
    std::function<void()> onChange;
    juce::TabBarButton* createTabButton (const juce::String& name, int) override { return new ui::TabButton (name, getTabbedButtonBar()); }
    void setCompact (bool on)
    {
        for (int i = 0; i < getNumTabs(); ++i)
            if (auto* b = dynamic_cast<ui::TabButton*> (getTabbedButtonBar().getTabButton (i)))
                b->compact = on;
        getTabbedButtonBar().resized();
        getTabbedButtonBar().repaint();
    }
    void currentTabChanged (int, const juce::String&) override { if (onChange) onChange(); }
};

inline constexpr int kTabEffects = 4, kTabCanvas = 5, kTabDice = 6;  // tab indices: 0 Klang, 1 Regler, 2 Morph, 3 Funktionen, 4 Effekte, 5 Canvas, 6 Würfel

class SqnEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, public ui::Navigator, private sqn::Listener, private juce::AsyncUpdater, private juce::Timer, private ui::ThemeManager::Listener, private ui::LangListener, private juce::ChangeListener
{
public:
    explicit SqnEditor (SqnProcessor&);
    ~SqnEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;  // the size, shown briefly while the window is resized
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;  // the app: a key of the computer keyboard went up
    void lookAndFeelChanged() override;

    // The same for the editor's shortcuts and for the text fields inside it.
    bool handleShortcut (const juce::KeyPress&);
    void undo();
    void redo();

    // The two views of the same document (SPEC-oberflaeche section 2). The choice is a setting of the person (global, kept in
    // settings.xml as "view"), never part of the patch or the host state; a new user starts in Simple.
    enum class View { Simple, Expert };
    View view() const { return currentView; }
    void setView (View);  // shows it and remembers the choice
    static View storedView();
    // What storedView() returns when nothing is stored. The tests and the gallery of the expert view set Expert, in one place.
    static void setDefaultViewForTests (View v) { defaultView() = v; }
    ui::SimpleView* simpleView() { return simple.get(); }  // null in the expert view
    juce::Button& viewButtonForTest() { return viewButton; }
    ui::SettingControl& masterForTest() { return master; }
    juce::Button& showExpertButtonForTest() { return showExpertButton; }
    void showProblemInExpert();  // the status line's button in the simple view

    // For the smoke test (and nothing else): the parts of the UI, and an immediate refresh instead of the queued one.
    ui::SlotList& slotList() { return slots; }
    ui::KnobPanel& knobPanel() { return knobs; }
    ui::SoundPanel& soundPanel() { return sound; }
    juce::String statusText() const { return status.getText(); }
    juce::String costText() const { return cost.getText(); }
    juce::String voicesLabelText() const { return sound.voicesLabelText(); }
    void refreshNow() { cancelPendingUpdate(); handleAsyncUpdate(); }
    // Presets (PluginEditorPresets.cpp): the browser layer, the arrows of the header, the "More" menu, import and drop.
    void openPresets();
    void closePresets();
    ui::PresetBrowser* presetBrowser() { return browser.get(); }
    void stepPreset (int step);  // -1 previous, +1 next, through the filtered list
    void importPresets (const juce::StringArray& files);
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
    juce::PopupMenu buildPresetMenu();
    void applyPresetChoice (int menuId);
    juce::TextButton& presetNameButton() { return presetButton; }
    juce::Button& presetArrow (int step) { return step < 0 ? previousPreset : nextPreset; }
    // What "load from file" and "save to file" do with the file the dialog returned (tests call them without a dialog).
    void loadPatchFile (const juce::File&);
    void savePatchFile (juce::File);
    juce::PopupMenu buildReferenceMenu();
    std::string referenceChoiceFile (int menuId) const;  // "reference/clamp.md"
    static bool hasHelpPage (const std::string& file);  // embedded, in the UI language
    std::string statusHelpFile() const { return ! statusPage.empty() ? statusPage : statusHasHelp ? sqn::helpPageFile (statusHelp) : std::string(); }
    // "Kein Ton?" (SPEC-oberflaeche): the status line says on its own why played notes stay silent. askNoSound() is what a click on
    // the meter or the MIDI lamp and the gear menu do: it answers also when nothing is being played. soundTick() is the timer's part.
    void askNoSound();
    void soundTick();
    ui::MidiLampDisplay& midiLampDisplay() { return midiLamp; }  // tests
    ui::CpuDisplay& cpuDisplay() { return cpu; }                 // tests
    static constexpr int kNoSoundMenuId = 5;  // in the settings menu
    static constexpr int kFirstStepsMenuId = 6;  // in the settings menu: the start page of the help, in both views
    juce::Component& meterForTest() { return meter; }
    // The short tour (docs/PLAN.md "Die erste Minute", TourPanel.h). It starts by itself once per person, when an editor is on
    // the screen and the start choice is done, and again only from the gear menu. tourTick() is the timer's part.
    static constexpr int kTourMenuId = 7;  // in the settings menu
    void startTour (bool fromMenu);
    void endTour();
    void tourTick (bool onScreen);
    static bool autoTour;  // false in the tests that put editors on the screen
    ui::TourCard* tourCard() { return tour.get(); }
    ui::TourFrame& tourFrame() { return tourMark; }
    // Opens a file the help wrote (only on a click). Tests put their own in.
    std::function<bool (const juce::File&)> openExternally = [] (const juce::File& f) { return f.startAsProcess(); };
    void openHelpInBrowser (const std::string& page, const std::string& markdown);
    bool helpButtonVisible() const { return helpButton.isVisible(); }
    // The help lives inside the editor (an overlay child), never in a window of its own.
    ui::HelpPanel* helpPanel() { return helpOverlay.get(); }
    bool showHelpPage (const std::string& file) { return openHelpPage (file); }
    void closeHelp();
    juce::Viewport& slotViewport() { return slotView; }
    juce::Viewport& soundViewport() { return soundView; }
    ui::MorphPanel& morphPanel() { return morph; }
    ui::EffectsPanel& effectsPanel() { return effects; }
    ui::DicePanel& dicePanel() { return dicePanel_; }  // the expert view's tab; the simple view has its own (simpleView()->dice())
    // "Rolling … (try 2 of 8)" from 0.3 s of a throw on, else "". Once shown it stays at least half a second: no flicker.
    juce::String diceProgressText();
    static constexpr double kDiceShowAfterMs = 300.0, kDiceShownAtLeastMs = 500.0;
    ui::MacroLearn& macroLearn() { return learn; }
    // The library (blocks and whole sounds): over the slot column, expert view only. Cmd/Ctrl+B, the button beside "add slot",
    // the preset menu. Opening reads the Blocks folder again.
    void openLibrary();
    void closeLibrary();
    ui::LibraryPanel* libraryPanel() { return library.get(); }
    // Commands of the preset menu. High numbers: the ids 1, 2, ... choose a factory preset by its place (applyPresetChoice).
    static constexpr int kLoadFileMenuId = 1000, kSaveFileMenuId = 1001, kTemplatesMenuId = 1002, kLibraryMenuId = 1003;
    // AI access (SPEC-mcp section 7): opened from the settings menu or the button in the status line, never by itself.
    void openMcpPanel (ui::McpPanel::Page);
    void closeMcpPanel();
    ui::McpPanel* mcpPanel() { return mcpOverlay.get(); }
    juce::TextButton& mcpBadgeButton() { return mcpButton; }
    juce::TextButton& keepSoundButton() { return keepButton; }  // "Klang behalten", in the status line while the guard is on
    std::function<double()> keepClockMs = [] { return juce::Time::getMillisecondCounterHiRes(); };  // the tests put their own in
    void setMcpHostForTest (ui::McpHost& h) { closeMcpPanel(); mcpHost = &h; updateMcpBadge(); }
    void updateMcpBadge();
    static constexpr int kMcpMenuId = 30;  // in the settings menu
    // The start choice: an overlay inside the editor while a new instance has not chosen yet. Tests drive it through these.
    ui::TemplatePicker* templatePicker() { return picker.get(); }
    void closeTemplatePicker();
    void showSlotStatus (const juce::String& text, const sqn::Diagnostic* d) { showStatusMessage (text, d); }
    bool sizeOverlayShown() const { return sizeShownUntil > 0.0 && juce::Time::getMillisecondCounterHiRes() < sizeShownUntil; }
    juce::String sizeOverlayText() const;  // what the overlay draws (tests)
    juce::TooltipWindow& tooltipWindow() { return tooltips; }  // tests
    // Jumps (ui::Navigator).
    bool canGoTo (const sqn::Target&) const override;
    juce::String targetTitle (const sqn::Target&) const override;
    bool goTo (const sqn::Target&) override;
    ui::JumpMark& jumpMark() { return mark; }  // tests
    void showTab (int i) { tabs.setCurrentTabIndex (i); }  // 0 = Klang, 1 = Regler, 2 = Morph, 3 = Funktionen, 4 = Effekte, 5 = Canvas, 6 = Würfel
    ui::CanvasView& canvasView() { return canvas; }
    bool canvasWide() const { return tabs.getCurrentTabIndex() == kTabCanvas; }  // the canvas tab replaces the slot list while it is shown
    ui::FormulaAssist& formulaAssist() { return assist; }
    ui::FunctionPanel& functionPanel() { return functions; }
    int currentTab() const { return tabs.getCurrentTabIndex(); }
    // Themes: the menu behind the header button (ids: 1000+ themes, 2000+ glow, 3000 folder, 4000+ notices) and its choice.
    ui::ThemeManager& themeManager() { return *themes; }
    juce::PopupMenu buildThemeMenu();
    void applyThemeChoice (int menuId);
    // Settings (gear): the language, global for all instances (ids 1 = Deutsch, 2 = English, 3 = System), 20 = animate the curves (live markers).
    juce::PopupMenu buildSettingsMenu();
    void applySettingsChoice (int menuId);
    // Window (package 9): zoom 75-200 % of the whole interface (global setting), compact layout below 960x600, window size kept.
    // The zoom is the editor's own scale (setScaleFactor); the editor's width and height stay in logical points, the window is that times
    // the zoom. The display's HiDPI scale (100/150/200 %) is the operating system's and comes on top without this class doing anything.
    int zoomPercent() const { return zoomPct; }       // the chosen one
    float zoomScale() const { return zoomEff; }        // the applied one (limited by the display)
    void setZoomPercent (int percent);
    juce::PopupMenu buildZoomMenu() const;             // ids 1.. = the steps, the current one ticked
    bool compactLayout() const { return compact; }
    // The user area of the display the window is on, in points. Tests set it to simulate another display (a small notebook, a monitor change).
    // It is the same for all editors of the process (a new one must see it from its first line), so the tests set it once for all.
    static void forceDisplay (juce::Rectangle<int> userArea) { displayOverride() = userArea; }
    void setDisplayForTest (juce::Rectangle<int> userArea) { forceDisplay (userArea); displayMaybeChanged(); }
    static bool storeWindowSize;                       // false in the tests that set sizes all the time: they must not leave one behind
    void saveWindowSize();                             // writes the logical size to the user settings now (otherwise a moment after the last change)
    std::function<void (float)> onZoomApplied;         // the standalone app's window follows the zoom
    juce::String zoomButtonText() const { return zoomButton.getButtonText(); }
    juce::Button& headerButton (int i) { return i == 0 ? static_cast<juce::Button&> (undoButton) : i == 1 ? static_cast<juce::Button&> (redoButton) : i == 2 ? static_cast<juce::Button&> (referenceButton) : i == 3 ? static_cast<juce::Button&> (themeButton) : static_cast<juce::Button&> (panicButton); }
    juce::Button& panicButtonForTest() { return panicButton; }
    void panic();  // the Panic button and (standalone app) Esc: all notes and effect tails stop at once
    juce::String referenceMenuFirstText() { const auto m = buildReferenceMenu(); juce::PopupMenu::MenuItemIterator it (m); return it.next() ? it.getItem().text : juce::String(); }  // tests
    juce::String themeButtonText() const { return themeButton.getButtonText(); }
    bool statusHelpVisible() const { return helpButton.isVisible(); }

    // The standalone app's parts (null in a plug-in), the audio settings overlay and the about dialog. Tests drive them through these.
    ui::AppBar* appBar() { return appBarPtr.get(); }
    ui::AppKeyboard* appKeyboard() { return appKeys.get(); }
    ui::AudioSettingsPanel* audioSettings() { return audioPanel.get(); }
    void openAudioSettings();
    void closeAudioSettings();
    void setKeyboardShown (bool shown);
    bool keyboardShown() const { return keyboardVisible; }
    void appTick();  // what the timer does for the app (computer keys still down, MIDI learn messages); tests call it
    void showAbout();
    void closeAbout();
    ui::AboutPanel* aboutPanel() { return about.get(); }
    static juce::String aboutVersion();  // version and commit
    static juce::String aboutText();     // all the dialog says, as plain text

    // "Save diagnostics" (PluginEditorDiagnostics.cpp): a text file for a bug report, saved by the person. Nothing is sent.
    static constexpr int kDiagnosticsMenuId = 16;  // in the settings menu
    void openDiagnostics();
    void closeDiagnostics();
    ui::DiagnosticsPanel* diagnosticsPanel() { return diagnostics.get(); }
    void saveDiagnosticsFile (juce::File);  // what the file dialog does with the chosen place
    // What the file says about the computer. Tests put invented values here, so that their pictures hold nothing of the real one.
    struct DiagnosticsSystem
    {
        juce::String os, cpu;
        int physicalCores = 0, logicalCores = 0, memoryMb = 0;
    };
    static std::optional<DiagnosticsSystem>& diagnosticsSystemForTest() { static std::optional<DiagnosticsSystem> s; return s; }
    // The dialog for that place: it gets the suggested file and calls `chosen`. Tests replace it; empty = the system's.
    std::function<void (const juce::File& suggested, std::function<void (juce::File)> chosen)> pickDiagnosticsFile;

private:
    void documentChanged (const sqn::ChangeInfo&) override { triggerAsyncUpdate(); }
    void changeListenerCallback (juce::ChangeBroadcaster*) override;  // the dice: only their own parts
    void openDiceHelp();
    void showDiceMessage();
    void themeChanged() override;
    void themeNotice (const sqn::Diagnostic& d) override { showNotice (d); }
    bool themeWatcherActive() override { return isShowing(); }
    void languageChanged() override;
    void applyTexts();  // every text of the editor's own parts; the panels do their own (retext)
    void applyTheme();
    void themeMenu();
    void settingsMenu();
    void showNotice (const sqn::Diagnostic&);
    void updateThemeButton();
    void handleAsyncUpdate() override;
    void timerCallback() override;
    void refreshStatus();
    void showHoveredParam();
    void layoutSlots();
    void layoutFooter();
    void applyView();
    void updateViewButton();
    void applyZoom();
    void applyHeaderMode();
    void displayMaybeChanged();
    juce::Rectangle<int> displayArea() const;
    float displayPixelScale() const;
    void zoomMenu();
    void layoutApp (juce::Rectangle<int>& area);  // the app bar and the keyboard strip take their rows from `area`
    void showMessage (const sqn::CommandResult&);
    void showMessage (const juce::String& text);
    void showStatusMessage (const juce::String& text, const sqn::Diagnostic* d);  // with a help page when there is a diagnostic
    void learnChanged();
    void openTemplatePicker();
    void nextTourStep();
    void showTourStep();
    void layoutTour();
    void raiseTour();
    bool tourCovered() const;
    juce::Rectangle<int> tourTarget() const;
    juce::Component* tourPart() const;  // the dice or a macro of the current view, to scroll it into sight
    void applyStartChoice (const sqn::Document&);
    bool openHelpPage (const std::string& file);
    void showHelp (const sqn::Diagnostic&);
    void referenceMenu();
    void presetMenu();
    void chooseImport();
    void updatePresetHeader();
    void switchPreset (const std::function<sqn::CommandResult()>&);
    void loadPreset (const sqn::PresetEntry&);
    void initialisePreset();
    void loadFile();
    void saveFile();
    juce::String costMessage() const;
    bool audioOutputMissing() const;          // standalone app only
    juce::String diagnosticsText() const;
    void chooseDiagnosticsFile();
    sqn::SoundChain soundChain() const;
    juce::String noSoundSentence (const sqn::NoSound&) const;
    juce::String noSoundHint (int& slot) const;  // "" = nothing to say; `slot`: the slot the sentence names, -1 = none

    SqnProcessor& proc;
    juce::SharedResourcePointer<ui::ThemeManager> themes;  // before the look: the look is built from the theme it loads
    juce::SharedResourcePointer<ui::Look> look;
    std::vector<sqn::Diagnostic> themeNotices;  // what the menu lists under "Hinweise"
    ui::JumpMark mark;
    int sideTab = 0;  // the last tab beside the slot list (not the wide canvas)
    juce::TooltipWindow tooltips { this, 600 };

    juce::Label title, subtitle, status, cost;
    juce::TextButton presetButton, zoomButton, helpButton, mcpButton, keepButton;
    double keepQuietUntil = 0.0;
    uint64_t keepMeasured = 0;  // the measurement the label of keepButton says
    void updateKeepButton (const ui::McpState&);
    ui::McpHost* mcpHost = nullptr;
    std::unique_ptr<ui::McpPanel> mcpOverlay;
    juce::Rectangle<int> mcpArea;  // where the panel goes: the right side between header and status line
    int mcpTicks = 0;
    ui::ArrowButton previousPreset { -1 }, nextPreset { 1 };
    sqn::PresetFilter presetFilter;  // until the window closes (section 5)
    std::unique_ptr<ui::PresetBrowser> browser;
    ui::HeaderButton undoButton { ui::HeaderButton::Icon::Undo }, redoButton { ui::HeaderButton::Icon::Redo },
        referenceButton { ui::HeaderButton::Icon::Reference }, themeButton { ui::HeaderButton::Icon::Theme }, panicButton { ui::HeaderButton::Icon::Panic },
        viewButton { ui::HeaderButton::Icon::View };
    juce::TextButton showExpertButton;
    ui::GearButton settingsButton;
    ui::SettingControl master;
    ui::MeterBar meter;
    ui::ClipLamp lamp;
    ui::MidiLampDisplay midiLamp { proc };  // the two displays at the right end of the status line (StatusMeters.h)
    ui::CpuDisplay cpu { proc };
    ui::MacroLearn learn;  // before the panels: they keep a reference
    ui::FormulaAssist assist { *this };  // popup and hint are children of the window; before the slot list, which points at it
    ui::SlotList slots;
    juce::Component slotColumn;  // the left side: the scrolling list and, under it, the fixed row of buttons (one branch for Tab)
    juce::Viewport slotView;
    ui::SoundPanel sound;
    juce::Viewport soundView;
    ui::KnobPanel knobs;
    ui::MorphPanel morph;
    juce::Viewport morphView;
    ui::EffectsPanel effects;
    juce::Viewport effectsView;
    ui::FunctionPanel functions { assist };
    std::unique_ptr<ui::TemplatePicker> picker;
    ui::CanvasView canvas;
    ui::DicePanel dicePanel_;
    juce::Viewport diceView;
    juce::String diceProgress;
    double diceProgressSince = 0.0;
    ViewTabs tabs { juce::TabbedButtonBar::TabsAtTop };

    View currentView = View::Expert;
    std::unique_ptr<ui::SimpleView> simple;  // built when the simple view is shown, gone in the expert view
    juce::Viewport simplePort;               // scrolls it in a window too low for it
    bool hasProblem = false;                 // the status line reports something the expert view can show
    static View& defaultView() { static View v = View::Simple; return v; }

    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<ui::AboutPanel> about;  // the "about" dialog (AboutPanel.h)
    std::unique_ptr<ui::HelpPanel> helpOverlay;
    std::unique_ptr<ui::TourCard> tour;
    ui::TourFrame tourMark;
    bool tourAsk = true;  // not yet looked whether this person has seen the tour
    std::unique_ptr<ui::LibraryPanel> library;
    juce::Rectangle<int> libraryArea;  // the slot column (left), where the library goes
    std::unique_ptr<ui::AppBar> appBarPtr;
    std::unique_ptr<ui::AppKeyboard> appKeys;
    std::unique_ptr<ui::AudioSettingsPanel> audioPanel;
    std::unique_ptr<ui::DiagnosticsPanel> diagnostics;
    bool keyboardVisible = true;
    bool wasLearning = false;
    std::string learnTarget;
    unsigned learnChangesAtStart = 0;
    sqn::Diagnostic statusHelp;
    bool statusHasHelp = false;
    std::string statusPage, transientPage;  // a guide page instead of an error page ("Kein Ton?")
    sqn::SilenceMonitor silence;
    juce::String shownHint;
    int hintSlot = -1;
    uint64_t askedRevision = 0;
    bool errorsWereHeld = false;
    juce::String transient;
    sqn::Diagnostic transientDiag;  // a message with a help page (theme problems)
    bool transientHasDiag = false;
    bool transientInfo = false, transientIsError = false;  // how the transient message is coloured (plain information / an error with its help page)
    bool learnMessageShown = false;
    double transientUntil = 0.0;
    double sizeShownUntil = 0.0;
    int lastWidth = 0, lastHeight = 0;  // the size overlay appears only when these change
    int zoomPct = 100;
    float zoomEff = 1.0f;
    bool compact = false;
    bool windowReady = false;  // the constructor is done: from here a size change is the person's and gets stored
    bool sizeDirty = false;
    double sizeDirtyAt = 0.0;
    static juce::Rectangle<int>& displayOverride() { static juce::Rectangle<int> r; return r; }
    juce::Rectangle<int> lastDisplayArea;
    float lastDisplayScale = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SqnEditor)
};
