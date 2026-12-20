#include "PluginEditor.h"

#include "HelpPages.h"
#include "sqn/reference_catalog.h"

namespace ui
{
void MeterBar::update (float peakLinear, float dt)
{
    const float db = juce::Decibels::gainToDecibels (peakLinear, -90.0f);
    levelDb = db > levelDb ? db : juce::jmax (db, levelDb - 40.0f * dt);  // fast attack, 40 dB/s fall
    if (db >= holdDb)
    {
        holdDb = db;
        holdAge = 0.0f;
    }
    else if ((holdAge += dt) > 1.5f)
        holdDb = juce::jmax (db, holdDb - 20.0f * dt);
    repaint();
}

void MeterBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0, 5);
    const float corner = juce::jmin (theme().radiusControl, r.getHeight() * 0.5f);
    const auto level = levelDb > -3.0f ? col::error() : levelDb > -12.0f ? col::warn() : col::good();
    glow.paint (g, r, corner, level, juce::jlimit (0.0f, 1.0f, (levelDb + 60.0f) / 60.0f));  // a halo that grows with the level
    g.setColour (col::field());
    g.fillRoundedRectangle (r, corner);
    auto x = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    g.setColour (level);
    g.fillRoundedRectangle (r.withRight (x (levelDb)), corner);
    g.setColour (col::text());
    if (holdDb > -59.0f)
        g.fillRect (x (holdDb) - 1.0f, r.getY(), 2.0f, r.getHeight());
    g.setColour (col::line());
    g.drawRoundedRectangle (r, corner, theme().borderWidth);
}

void ClipLamp::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    if (lit)
        glow.paint (g, r, r.getHeight() * 0.5f, col::error(), 1.0f);
    g.setColour (lit ? col::error() : col::line());
    g.fillEllipse (r);
}
}

// ------------------------------------------------------------------------------------------------ editor

SqnEditor::SqnEditor (SqnProcessor& p)
    : AudioProcessorEditor (p),
      proc (p),
      master (p, sqn::Setting::MasterGainDb, "Master", " dB", {}, [this] (const sqn::CommandResult& r) { showMessage (r); }),
      slots (p, [this] (const sqn::CommandResult& r) { showMessage (r); }, [this] (const sqn::Diagnostic& d) { showHelp (d); },
             [this] (const juce::KeyPress& k) { return handleShortcut (k); }),
      sound (p, [this] (const sqn::CommandResult& r) { showMessage (r); }),
      knobs (p, [this] (const sqn::CommandResult& r) { showMessage (r); })
{
    setLookAndFeel (look);
    setWantsKeyboardFocus (true);

    title.setText ("Sine Qua Non", juce::dontSendNotification);
    subtitle.setText (ui::tr ("Formel-Synthesizer", "formula synthesizer"), juce::dontSendNotification);

    presetButton.onClick = [this] { presetMenu(); };
    presetButton.setTooltip (ui::tr ("Preset wählen, Patch laden oder speichern", "Choose a preset, load or save a patch"));
    undoButton.setButtonText (ui::tr ("Zurück", "Undo"));
    redoButton.setButtonText (ui::tr ("Wieder", "Redo"));
    undoButton.setTooltip (ui::tr ("Rückgängig (Cmd/Strg+Z)", "Undo (Cmd/Ctrl+Z)"));
    redoButton.setTooltip (ui::tr ("Wiederholen (Umschalt+Cmd/Strg+Z)", "Redo (Shift+Cmd/Ctrl+Z)"));
    undoButton.onClick = [this] { undo(); };
    redoButton.onClick = [this] { redo(); };
    referenceButton.setButtonText (ui::tr ("Referenz", "Reference"));
    referenceButton.setTooltip (ui::tr ("Alle Funktionen, Eingänge und Konstanten der Formelsprache", "All functions, inputs and constants of the formula language"));
    referenceButton.onClick = [this] { referenceMenu(); };
    helpButton.setButtonText (ui::tr ("Hilfe", "Help"));
    helpButton.onClick = [this] { if (statusHasHelp) showHelp (statusHelp); };
    helpButton.setVisible (false);

    themeButton.onClick = [this] { themeMenu(); };
    themeButton.setTooltip (ui::tr ("Aussehen (Theme) wählen, Glow einstellen, eigene Themes", "Choose the look (theme), set the glow, your own themes"));

    cost.setJustificationType (juce::Justification::centredRight);

    lamp.setTooltip (ui::tr ("Übersteuert (0 dBFS). Klick löscht die Anzeige.", "Clipped (0 dBFS). Click to clear."));
    meter.setTooltip (ui::tr ("Ausgangspegel mit Spitzenhalt", "Output level with peak hold"));

    tabs.setTabBarDepth (28);
    tabs.addTab (ui::tr ("Klang", "Sound"), ui::col::bg(), &soundView, false);  // the tab colour is set again by applyTheme()
    tabs.addTab (ui::tr ("Regler k1–k64", "Knobs k1–k64"), ui::col::bg(), &knobs, false);

    soundView.setViewedComponent (&sound, false);
    soundView.setScrollBarsShown (true, false);
    soundView.setScrollBarThickness (14);  // content below the fold must be easy to see at the minimum size
    slotView.setScrollBarThickness (14);
    slotView.setViewedComponent (&slots, false);
    slotView.setScrollBarsShown (true, false);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &subtitle, &presetButton, &undoButton, &redoButton, &referenceButton, &themeButton, &master, &meter, &lamp,
                                                                        &slotView, &tabs, &status, &cost, &helpButton })
        addAndMakeVisible (c);

    proc.session().addListener (this);
    applyTheme();
    refreshNow();

    setResizable (true, true);
    setResizeLimits (800, 500, 4000, 3000);
    setSize (960, 600);
    startTimerHz (30);
    themes->addListener (this);  // last: it may deliver a message right away (a chosen theme that is gone)
}

SqnEditor::~SqnEditor()
{
    themes->removeListener (this);
    stopTimer();
    cancelPendingUpdate();
    slots.flush();  // a formula typed a moment ago must not get lost when the window closes
    proc.session().removeListener (this);
    helpOverlay.reset();
    setLookAndFeel (nullptr);
}

void SqnEditor::paint (juce::Graphics& g)
{
    g.fillAll (ui::col::bg());
    ui::paintBackground (g, getLocalBounds().withTrimmedTop (48).withTrimmedBottom (30));
    g.setColour (ui::col::panel());  // header and status line are panels (SPEC-themes 3.1)
    g.fillRect (0, 0, getWidth(), 48);
    g.fillRect (0, getHeight() - 30, getWidth(), 30);
    g.setColour (ui::col::line());
    g.drawHorizontalLine (48, 0.0f, static_cast<float> (getWidth()));
    g.drawHorizontalLine (getHeight() - 30, 0.0f, static_cast<float> (getWidth()));
    ui::paintDecoration (g, { 0, 49, getWidth(), 3 });
}

void SqnEditor::paintOverChildren (juce::Graphics& g)
{
    if (juce::Time::getMillisecondCounterHiRes() >= sizeShownUntil)
        return;
    const auto text = juce::String (getWidth()) + juce::String (juce::CharPointer_UTF8 (" \xc3\x97 ")) + juce::String (getHeight());
    auto r = juce::Rectangle<int> (86, 22).withCentre ({ getWidth() / 2, getHeight() / 2 });
    g.setColour (ui::col::panel().withAlpha (0.92f));
    g.fillRoundedRectangle (r.toFloat(), ui::theme().radiusControl);
    g.setColour (ui::col::accent());
    g.drawRoundedRectangle (r.toFloat(), ui::theme().radiusControl, ui::theme().borderWidth);
    g.setColour (ui::col::text());
    g.setFont (ui::uiFont (13.0f));
    g.drawText (text, r, juce::Justification::centred);
}

void SqnEditor::resized()
{
    // The size overlay is for a real size change only (not for the re-layouts a document change causes).
    if (isShowing() && (getWidth() != lastWidth || getHeight() != lastHeight))
        sizeShownUntil = juce::Time::getMillisecondCounterHiRes() + 1200.0;
    lastWidth = getWidth();
    lastHeight = getHeight();
    updateThemeButton();
    auto r = getLocalBounds();
    auto head = r.removeFromTop (48).reduced (10, 6);
    auto name = head.removeFromLeft (150);
    title.setBounds (name.removeFromTop (26));
    subtitle.setBounds (name);
    head.removeFromLeft (8);
    // At the minimum width (800) the header is tight: the buttons and the meter get narrower so "Master" keeps room (found by sqn_ui_tests).
    // Three tiers: at the minimum width the theme button shows only "Theme" and the meter is short; the name needs the wide header.
    const bool narrow = getWidth() < 900, wide = getWidth() >= 1100;
    presetButton.setBounds (head.removeFromLeft (narrow ? 116 : wide ? 190 : 150).reduced (0, 5));
    head.removeFromLeft (6);
    undoButton.setBounds (head.removeFromLeft (narrow ? 58 : 62).reduced (0, 5));
    head.removeFromLeft (4);
    redoButton.setBounds (head.removeFromLeft (narrow ? 58 : 62).reduced (0, 5));
    head.removeFromLeft (4);
    referenceButton.setBounds (head.removeFromLeft (narrow ? 80 : 84).reduced (0, 5));
    head.removeFromLeft (4);
    themeButton.setBounds (head.removeFromLeft (narrow ? 56 : wide ? 120 : 64).reduced (0, 5));
    lamp.setBounds (head.removeFromRight (20).reduced (0, 8));
    meter.setBounds (head.removeFromRight (narrow ? 56 : wide ? 130 : 80));
    head.removeFromRight (10);
    master.setBounds (head.removeFromRight (juce::jmin (300, head.getWidth())).withHeight (ui::SettingControl::kHeight).withY (head.getY() + 5));

    r.removeFromBottom (30);
    layoutFooter();

    auto right = r.removeFromRight (juce::jlimit (340, 440, getWidth() * 36 / 100));
    tabs.setBounds (right.reduced (4));
    slotView.setBounds (r.reduced (4));
    layoutSlots();
    if (helpOverlay != nullptr)
        helpOverlay->setBounds (getLocalBounds());
}

// Status line, help button and cost message. The only part refreshStatus() has to re-lay out.
void SqnEditor::layoutFooter()
{
    auto foot = getLocalBounds().removeFromBottom (30).reduced (10, 3);
    foot.removeFromRight (18);  // the window's resize grip sits in the corner: keep the message clear of it
    cost.setBounds (foot.removeFromRight (juce::jmin (360, foot.getWidth() / 2)));
    if (helpButton.isVisible())
        helpButton.setBounds (foot.removeFromRight (60));
    status.setBounds (foot);
}

// Only the size: setBounds (0, 0, ...) would put the viewed component back to the top and undo the user's scrolling.
// The Viewport keeps the position inside the content when the content gets shorter.
void SqnEditor::layoutSlots()
{
    slots.setSize (slotView.getMaximumVisibleWidth(), slots.preferredHeight());
    sound.setSize (soundView.getMaximumVisibleWidth(), ui::SoundPanel::kPreferredHeight);
}

void SqnEditor::handleAsyncUpdate()
{
    const auto& d = proc.session().document();
    presetButton.setButtonText (juce::String::fromUTF8 (d.name.empty() ? "–" : d.name.c_str()) + juce::String (juce::CharPointer_UTF8 ("  \xe2\x96\xbe")));
    undoButton.setEnabled (proc.session().canUndo());
    redoButton.setEnabled (proc.session().canRedo());
    master.refresh();
    slots.refresh();
    layoutSlots();
    sound.refresh();
    knobs.refresh();
    refreshStatus();
}

// The yellow message of the cost rule (SQN-P034, text from the catalogue) while the voice count is lowered, else empty.
juce::String SqnEditor::costMessage() const
{
    const auto& st = proc.session().status();
    if (! st.cost.limited)
        return {};
    return ui::msg (st.limitNote) + " (" + st.limitNote.code + ")";
}

namespace
{
const sqn::Diagnostic* findDiagnostic (const sqn::CompileStatus& st, sqn::ErrorId id)
{
    for (const auto& s : st.slots)
        for (const auto& d : s.errors)
            if (d.id == id)
                return &d;
    return nullptr;
}
}

void SqnEditor::refreshStatus()
{
    const auto& st = proc.session().status();
    statusHasHelp = false;
    juce::String text;
    juce::Colour colour = ui::col::good();

    if (transient.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() < transientUntil)
    {
        text = transient;
        colour = transientHasDiag ? ui::col::warn() : ui::col::error();
        if (transientHasDiag)  // a message with a help page (theme problem)
        {
            statusHelp = transientDiag;
            statusHasHelp = true;
        }
    }
    else if (! st.patch.empty())
    {
        statusHelp = st.patch[0];
        statusHasHelp = true;
        text = ui::msg (st.patch[0]) + " (" + st.patch[0].code + ")";
        colour = ui::col::error();
    }
    else if (const sqn::Diagnostic* tooExpensive = findDiagnostic (st, sqn::ErrorId::PatchTooExpensive))
    {
        // SQN-P033: the whole patch is over the budget. The message says so in plain words; the slot with the largest share is marked.
        statusHelp = *tooExpensive;
        statusHasHelp = true;
        text = ui::msg (*tooExpensive) + " (" + tooExpensive->code + ")";
        colour = ui::col::error();
    }
    else if (! st.slots.empty())
    {
        text = ui::tr ("Fehler in ", "Errors in ") + juce::String (static_cast<int> (st.slots.size())) + ui::tr (" Slot(s). Der letzte funktionierende Klang bleibt.", " slot(s). The last working sound stays.");
        colour = ui::col::error();
    }
    else if (proc.session().holdsRejectedState())
    {
        text = ui::tr ("Der gespeicherte Zustand konnte nicht geladen werden. Er bleibt unverändert erhalten, bis Du etwas änderst.",
                       "The saved state could not be loaded. It is kept unchanged until you change something.");
        colour = ui::col::warn();
    }
    else
    {
        text = ui::tr ("Alle Formeln in Ordnung", "All formulas are fine");
        if (! st.danglingBindings.empty())
            text += ui::tr (". Regler ohne Zahl in der Formel: ", ". Knobs without a number in the formula: ") + juce::String (static_cast<int> (st.danglingBindings.size()));
    }
    status.setText (text, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, colour);
    helpButton.setVisible (statusHasHelp);
    cost.setText (costMessage(), juce::dontSendNotification);
    layoutFooter();
}

void SqnEditor::showMessage (const sqn::CommandResult& r)
{
    if (! r.errors.empty())
        showMessage (ui::msg (r.errors[0]) + " (" + r.errors[0].code + ")");
}

void SqnEditor::showMessage (const juce::String& text)
{
    transientHasDiag = false;
    transient = text;
    transientUntil = juce::Time::getMillisecondCounterHiRes() + 6000.0;
    refreshStatus();
}

void SqnEditor::timerCallback()
{
    meter.update (proc.takePeak(), 1.0f / 30.0f);
    if (sizeShownUntil > 0.0)
    {
        repaint();  // draws the size, and once more to remove it
        if (juce::Time::getMillisecondCounterHiRes() >= sizeShownUntil)
            sizeShownUntil = 0.0;
    }
    if (proc.takeClip() && ! lamp.lit)
    {
        lamp.lit = true;
        lamp.repaint();
    }
    if (transient.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() >= transientUntil)
    {
        transient = {};
        refreshStatus();
    }
}

// ------------------------------------------------------------------------------------------------ theme

// Fonts and colours of the editor's own parts. Runs at the start and on every theme change (lookAndFeelChanged); the children
// restyle themselves the same way.
void SqnEditor::applyTheme()
{
    title.setFont (ui::uiFont (20.0f, true));
    title.setColour (juce::Label::textColourId, ui::col::accent());
    subtitle.setFont (ui::uiFont (12.0f));
    subtitle.setColour (juce::Label::textColourId, ui::col::dim());
    status.setFont (ui::uiFont (13.0f));
    cost.setFont (ui::uiFont (13.0f));
    cost.setColour (juce::Label::textColourId, ui::col::warn());
    for (int i = 0; i < tabs.getNumTabs(); ++i)
        tabs.setTabBackgroundColour (i, ui::col::bg());
    updateThemeButton();
}

void SqnEditor::lookAndFeelChanged()
{
    juce::AudioProcessorEditor::lookAndFeelChanged();
    applyTheme();
}

void SqnEditor::themeChanged()
{
    look->applyTheme();    // the colours of all JUCE widgets, then every component restyles itself in lookAndFeelChanged()
    sendLookAndFeelChange();
    refreshStatus();       // the status colour comes from the theme
    repaint();
}

void SqnEditor::updateThemeButton()
{
    const auto* e = themes->catalog().find (themes->activeKey());
    const juce::String name = e != nullptr ? juce::String::fromUTF8 (e->displayName (ui::lang()).c_str()) : juce::String ("Theme");
    // Only the wide header has room for the name.
    themeButton.setButtonText (getWidth() < 1100 ? juce::String ("Theme") : name + juce::String (juce::CharPointer_UTF8 ("  \xe2\x96\xbe")));
}

void SqnEditor::showNotice (const sqn::Diagnostic& d)
{
    transientDiag = d;
    transientHasDiag = true;
    transient = ui::msg (d) + " (" + d.code + ")";
    transientUntil = juce::Time::getMillisecondCounterHiRes() + 12000.0;
    refreshStatus();
}

juce::PopupMenu SqnEditor::buildThemeMenu()
{
    const juce::String warnSign = juce::String (juce::CharPointer_UTF8 ("\xe2\x9a\xa0 "));
    auto shorten = [] (juce::String t) { return t.length() > 100 ? t.substring (0, 99) + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")) : t; };
    const auto& cat = themes->catalog();
    juce::PopupMenu m;
    themeNotices.clear();
    int i = 0;
    for (const auto& e : cat.entries)
    {
        const bool warn = ! e.diagnostics.empty();
        m.addItem (1000 + i++, (warn ? warnSign : juce::String()) + juce::String::fromUTF8 (e.displayName (ui::lang()).c_str()), true, e.key == themes->activeKey());
        themeNotices.insert (themeNotices.end(), e.diagnostics.begin(), e.diagnostics.end());
    }
    for (const auto& r : cat.rejected)
        themeNotices.insert (themeNotices.end(), r.diagnostics.begin(), r.diagnostics.end());
    for (const auto& d : cat.builtinProblems)
        themeNotices.push_back (d);

    m.addSeparator();
    juce::PopupMenu glow;
    glow.addItem (2000, ui::tr ("Aus", "Off"), true, themes->glow() == 0);
    glow.addItem (2001, ui::tr ("Schwach", "Weak"), true, themes->glow() == 1);
    glow.addItem (2002, ui::tr ("Voll", "Full"), true, themes->glow() == 2);
    m.addSubMenu (ui::tr ("Glow", "Glow"), glow);
    m.addItem (3000, ui::tr ("Ordner mit eigenen Themes öffnen", "Open the folder with your themes"));
    if (! themeNotices.empty())
    {
        m.addSeparator();
        m.addSectionHeader (ui::tr ("Hinweise zu Themes", "Notes on themes"));
        for (size_t n = 0; n < themeNotices.size(); ++n)
            m.addItem (4000 + static_cast<int> (n), shorten (warnSign + ui::msg (themeNotices[n]) + " (" + themeNotices[n].code + ")"));
    }
    return m;
}

void SqnEditor::applyThemeChoice (int id)
{
    if (id >= 1000 && id < 2000)
    {
        const auto& entries = themes->catalog().entries;
        if (id - 1000 < static_cast<int> (entries.size()))
            themes->select (entries[static_cast<size_t> (id - 1000)].key);
    }
    else if (id >= 2000 && id <= 2002)
        themes->setGlow (id - 2000);
    else if (id == 3000)
        themes->themesFolder().revealToUser();
    else if (id >= 4000 && id - 4000 < static_cast<int> (themeNotices.size()))
        showNotice (themeNotices[static_cast<size_t> (id - 4000)]);
}

void SqnEditor::themeMenu()
{
    themes->rescanNow();  // the list is current when the menu opens, not up to a second old
    buildThemeMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&themeButton), [safe = juce::Component::SafePointer<SqnEditor> (this)] (int result)
    {
        if (safe != nullptr && result != 0)
            safe->applyThemeChoice (result);
    });
}

// ------------------------------------------------------------------------------------------------ keyboard

bool SqnEditor::handleShortcut (const juce::KeyPress& k)
{
    const int c = k.getKeyCode();
    if (! k.getModifiers().isCommandDown())
        return false;
    if (c == 'Z' || c == 'z')
    {
        if (k.getModifiers().isShiftDown()) redo(); else undo();
        return true;
    }
    if (c == 'Y' || c == 'y')
    {
        redo();
        return true;
    }
    return false;
}

bool SqnEditor::keyPressed (const juce::KeyPress& k)
{
    if (helpOverlay != nullptr && k == juce::KeyPress::escapeKey)
    {
        closeHelp();
        return true;
    }
    return handleShortcut (k);
}

void SqnEditor::undo()
{
    slots.flush();
    proc.undo();
}

void SqnEditor::redo()
{
    slots.flush();
    proc.redo();
}

// ------------------------------------------------------------------------------------------------ help, presets, files

void SqnEditor::showHelp (const sqn::Diagnostic& d)
{
    if (! openHelpPage (sqn::helpPageFile (d)))
        showMessage (ui::tr ("Zu dieser Meldung gibt es noch keine Hilfeseite: ", "There is no help page for this message yet: ") + juce::String (d.code));
}

// Opens an embedded help page (in the UI language) in the overlay panel inside the editor; `file` is "SQN-P014.md" or "reference/clamp.md".
bool SqnEditor::openHelpPage (const std::string& file)
{
    if (! hasHelpPage (file))
        return false;
    if (helpOverlay == nullptr)
    {
        helpOverlay = std::make_unique<ui::HelpPanel> (
            [] (const std::string& f, std::string& md)
            {
                const char* langCode = ui::lang() == sqn::Lang::De ? "de" : "en";
                for (int i = 0; i < sqn_help::kPageCount; ++i)
                    if (f == sqn_help::kPages[i].file && std::string (langCode) == sqn_help::kPages[i].lang)
                    {
                        md = sqn_help::kPages[i].text;
                        return true;
                    }
                return false;
            },
            [safe = juce::Component::SafePointer<SqnEditor> (this)]
            {
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeHelp(); });  // not from inside its own button
            });
        addAndMakeVisible (*helpOverlay);
        helpOverlay->setBounds (getLocalBounds());
    }
    helpOverlay->toFront (true);
    return helpOverlay->open (file);
}

void SqnEditor::closeHelp()
{
    helpOverlay.reset();
    grabKeyboardFocus();
}

// Reference: the index first, then every entry (short text as the menu line), grouped like the index.
juce::PopupMenu SqnEditor::buildReferenceMenu()
{
    juce::PopupMenu m;
    m.addItem (1, ui::tr ("Übersicht", "Overview"));
    m.addSeparator();
    for (const char* kind : { "function", "stateful", "input", "constant" })
    {
        juce::PopupMenu sub;
        for (int i = 0; i < sqn::kReferenceCatalogSize; ++i)
            if (std::string (sqn::kReferenceCatalog[i].kind) == kind)
                sub.addItem (kReferenceFirstId + i, juce::String::fromUTF8 (sqn::kReferenceCatalog[i].display));
        const juce::String name = std::string (kind) == "function" ? ui::tr ("Funktionen", "Functions")
                                : std::string (kind) == "stateful" ? ui::tr ("Mit Zustand", "With state")
                                : std::string (kind) == "input"    ? ui::tr ("Eingänge", "Inputs")
                                                                   : ui::tr ("Konstanten", "Constants");
        m.addSubMenu (name, sub);
    }
    return m;
}

std::string SqnEditor::referenceChoiceFile (int r) const
{
    if (r == 1)
        return "reference/index.md";
    return std::string ("reference/") + sqn::kReferenceCatalog[r - kReferenceFirstId].name + ".md";
}

bool SqnEditor::hasHelpPage (const std::string& file)
{
    const char* langCode = ui::lang() == sqn::Lang::De ? "de" : "en";
    for (int i = 0; i < sqn_help::kPageCount; ++i)
        if (file == sqn_help::kPages[i].file && std::string (langCode) == sqn_help::kPages[i].lang)
            return true;
    return false;
}

void SqnEditor::referenceMenu()
{
    buildReferenceMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&referenceButton), [safe = juce::Component::SafePointer<SqnEditor> (this)] (int r) {
        if (safe == nullptr || r == 0)
            return;
        safe->openHelpPage (safe->referenceChoiceFile (r));
    });
}

juce::PopupMenu SqnEditor::buildPresetMenu()
{
    juce::PopupMenu m;
    int id = 1;
    for (const auto& p : sqn::builtinPresets())
        m.addItem (id++, juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? p.nameDe.c_str() : p.nameEn.c_str()));
    m.addSeparator();
    m.addItem (100, ui::tr ("Patch aus Datei laden …", "Load patch from file …"));
    m.addItem (101, ui::tr ("Patch in Datei speichern …", "Save patch to file …"));
    return m;
}

void SqnEditor::applyPresetChoice (int result)
{
    if (result == 100)
        loadFile();
    else if (result == 101)
        saveFile();
    else
    {
        const auto& list = sqn::builtinPresets();
        if (result >= 1 && result <= static_cast<int> (list.size()))
            showMessage (proc.execute (sqn::makeSetPatch (list[static_cast<size_t> (result - 1)].doc)));  // undoable
    }
}

void SqnEditor::presetMenu()
{
    slots.flush();
    buildPresetMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton), [safe = juce::Component::SafePointer<SqnEditor> (this)] (int result)
    {
        if (safe != nullptr && result != 0)
            safe->applyPresetChoice (result);
    });
}

void SqnEditor::loadFile()
{
    chooser = std::make_unique<juce::FileChooser> (ui::tr ("Patch laden", "Load patch"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.sqnpatch");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<SqnEditor> (this)] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (safe == nullptr || f == juce::File())
            return;
        if (f.getSize() > static_cast<juce::int64> (sqn::kMaxPatchFileBytes))
        {
            safe->showMessage (ui::tr ("Die Datei ist zu groß für einen Patch.", "The file is too large for a patch."));
            return;
        }
        juce::MemoryBlock bytes;
        if (! f.loadFileAsData (bytes))
        {
            safe->showMessage (ui::tr ("Die Datei konnte nicht gelesen werden.", "The file could not be read."));
            return;
        }
        auto parsed = sqn::parsePatch (std::string_view (static_cast<const char*> (bytes.getData()), bytes.getSize()));
        if (! parsed.ok)
        {
            if (! parsed.errors.empty())
                safe->showMessage (ui::msg (parsed.errors[0]) + " (" + parsed.errors[0].code + ")");
            return;
        }
        safe->slots.flush();
        safe->showMessage (safe->proc.execute (sqn::makeSetPatch (std::move (parsed.doc))));  // undoable, like a preset
    });
}

void SqnEditor::saveFile()
{
    slots.flush();
    const auto& d = proc.session().document();
    const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::String::fromUTF8 (d.name.empty() ? "patch" : d.name.c_str()) + sqn::kPatchFileExtension);
    chooser = std::make_unique<juce::FileChooser> (ui::tr ("Patch speichern", "Save patch"), start, "*.sqnpatch");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<SqnEditor> (this)] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (safe == nullptr || f == juce::File())
            return;
        if (f.getFileExtension().isEmpty())
            f = f.withFileExtension (sqn::kPatchFileExtension);
        const std::string bytes = safe->proc.session().save();
        if (! f.replaceWithData (bytes.data(), bytes.size()))
            safe->showMessage (ui::tr ("Die Datei konnte nicht geschrieben werden.", "The file could not be written."));
    });
}

juce::AudioProcessorEditor* createSqnEditor (SqnProcessor& p) { return new SqnEditor (p); }
