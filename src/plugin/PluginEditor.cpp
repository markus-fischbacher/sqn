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
    g.setColour (col::field);
    g.fillRoundedRectangle (r, 3.0f);
    auto x = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    g.setColour (levelDb > -3.0f ? col::error : levelDb > -12.0f ? col::warn : col::good);
    g.fillRoundedRectangle (r.withRight (x (levelDb)), 3.0f);
    g.setColour (col::text);
    if (holdDb > -59.0f)
        g.fillRect (x (holdDb) - 1.0f, r.getY(), 2.0f, r.getHeight());
    g.setColour (col::line);
    g.drawRoundedRectangle (r, 3.0f, 1.0f);
}

void ClipLamp::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    g.setColour (lit ? col::error : col::line);
    g.fillEllipse (r);
}

namespace
{
// Help page viewer: the Markdown of the error page in a read-only text field (scrolls, text can be copied).
class HelpWindow : public juce::DocumentWindow
{
public:
    HelpWindow (const juce::String& title, const std::vector<sqn::HelpLine>& lines, std::function<void()> closed)
        : DocumentWindow (title, col::bg, DocumentWindow::closeButton), onClosed (std::move (closed))
    {
        setLookAndFeel (look);
        text.setMultiLine (true, true);
        text.setReadOnly (true);
        text.setScrollbarsShown (true);
        text.setColour (juce::TextEditor::backgroundColourId, col::panel);
        for (const auto& l : lines)
        {
            if (l.kind == sqn::HelpLine::Kind::Heading)
                text.setFont (juce::FontOptions (l.level == 1 ? 22.0f : 17.0f, juce::Font::bold));
            else if (l.kind == sqn::HelpLine::Kind::Code)
                text.setFont (mono (14.0f));
            else
                text.setFont (juce::FontOptions (15.0f));
            text.setColour (juce::TextEditor::textColourId, l.kind == sqn::HelpLine::Kind::Heading ? col::accent : l.kind == sqn::HelpLine::Kind::Code ? col::good : col::text);
            text.insertTextAtCaret (juce::String::fromUTF8 (l.text.c_str()) + "\n");
        }
        text.moveCaretToTop (false);
        text.setSize (520, 420);
        setContentNonOwned (&text, true);
        setUsingNativeTitleBar (true);
        setResizable (true, false);
        setResizeLimits (320, 200, 1200, 1000);
        centreWithSize (520, 420);
        setVisible (true);
    }
    ~HelpWindow() override { setLookAndFeel (nullptr); }
    void closeButtonPressed() override { juce::MessageManager::callAsync ([f = onClosed] { f(); }); }

private:
    juce::SharedResourcePointer<Look> look;
    juce::TextEditor text;
    std::function<void()> onClosed;
};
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
    title.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, ui::col::accent);
    subtitle.setText (ui::tr ("Formel-Synthesizer", "formula synthesizer"), juce::dontSendNotification);
    subtitle.setFont (juce::FontOptions (12.0f));
    subtitle.setColour (juce::Label::textColourId, ui::col::dim);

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

    status.setFont (juce::FontOptions (13.0f));
    cost.setFont (juce::FontOptions (13.0f));
    cost.setColour (juce::Label::textColourId, ui::col::warn);
    cost.setJustificationType (juce::Justification::centredRight);

    lamp.setTooltip (ui::tr ("Übersteuert (0 dBFS). Klick löscht die Anzeige.", "Clipped (0 dBFS). Click to clear."));
    meter.setTooltip (ui::tr ("Ausgangspegel mit Spitzenhalt", "Output level with peak hold"));

    tabs.setTabBarDepth (28);
    tabs.addTab (ui::tr ("Klang", "Sound"), ui::col::bg, &soundView, false);
    tabs.addTab (ui::tr ("Regler k1–k64", "Knobs k1–k64"), ui::col::bg, &knobs, false);

    soundView.setViewedComponent (&sound, false);
    soundView.setScrollBarsShown (true, false);
    soundView.setScrollBarThickness (14);  // content below the fold must be easy to see at the minimum size
    slotView.setScrollBarThickness (14);
    slotView.setViewedComponent (&slots, false);
    slotView.setScrollBarsShown (true, false);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &subtitle, &presetButton, &undoButton, &redoButton, &referenceButton, &master, &meter, &lamp,
                                                                        &slotView, &tabs, &status, &cost, &helpButton })
        addAndMakeVisible (c);

    proc.session().addListener (this);
    refreshNow();

    setResizable (true, true);
    setResizeLimits (800, 500, 4000, 3000);
    setSize (960, 600);
    startTimerHz (30);
}

SqnEditor::~SqnEditor()
{
    stopTimer();
    cancelPendingUpdate();
    slots.flush();  // a formula typed a moment ago must not get lost when the window closes
    proc.session().removeListener (this);
    helpWindow.reset();
    setLookAndFeel (nullptr);
}

void SqnEditor::paint (juce::Graphics& g)
{
    g.fillAll (ui::col::bg);
    g.setColour (ui::col::line);
    g.drawHorizontalLine (48, 0.0f, static_cast<float> (getWidth()));
    g.drawHorizontalLine (getHeight() - 30, 0.0f, static_cast<float> (getWidth()));
}

void SqnEditor::paintOverChildren (juce::Graphics& g)
{
    if (juce::Time::getMillisecondCounterHiRes() >= sizeShownUntil)
        return;
    const auto text = juce::String (getWidth()) + juce::String (juce::CharPointer_UTF8 (" \xc3\x97 ")) + juce::String (getHeight());
    auto r = juce::Rectangle<int> (86, 22).withCentre ({ getWidth() / 2, getHeight() / 2 });
    g.setColour (ui::col::panel.withAlpha (0.92f));
    g.fillRoundedRectangle (r.toFloat(), 4.0f);
    g.setColour (ui::col::accent);
    g.drawRoundedRectangle (r.toFloat(), 4.0f, 1.0f);
    g.setColour (ui::col::text);
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (text, r, juce::Justification::centred);
}

void SqnEditor::resized()
{
    if (isShowing())
        sizeShownUntil = juce::Time::getMillisecondCounterHiRes() + 1200.0;
    auto r = getLocalBounds();
    auto head = r.removeFromTop (48).reduced (10, 6);
    auto name = head.removeFromLeft (150);
    title.setBounds (name.removeFromTop (26));
    subtitle.setBounds (name);
    head.removeFromLeft (8);
    // At the minimum width (800) the header is tight: the buttons and the meter get narrower so "Master" keeps room (found by sqn_ui_tests).
    const bool narrow = getWidth() < 900;
    presetButton.setBounds (head.removeFromLeft (narrow ? 140 : 190).reduced (0, 5));
    head.removeFromLeft (6);
    undoButton.setBounds (head.removeFromLeft (narrow ? 58 : 62).reduced (0, 5));
    head.removeFromLeft (4);
    redoButton.setBounds (head.removeFromLeft (narrow ? 58 : 62).reduced (0, 5));
    head.removeFromLeft (4);
    referenceButton.setBounds (head.removeFromLeft (narrow ? 80 : 84).reduced (0, 5));
    lamp.setBounds (head.removeFromRight (20).reduced (0, 8));
    meter.setBounds (head.removeFromRight (narrow ? 60 : 130));
    head.removeFromRight (10);
    master.setBounds (head.removeFromRight (juce::jmin (300, head.getWidth())).withHeight (ui::SettingControl::kHeight).withY (head.getY() + 5));

    auto foot = r.removeFromBottom (30).reduced (10, 3);
    foot.removeFromRight (18);  // the window's resize grip sits in the corner: keep the message clear of it
    cost.setBounds (foot.removeFromRight (juce::jmin (360, foot.getWidth() / 2)));
    if (helpButton.isVisible())
        helpButton.setBounds (foot.removeFromRight (60));
    status.setBounds (foot);

    auto right = r.removeFromRight (juce::jlimit (340, 440, getWidth() * 36 / 100));
    tabs.setBounds (right.reduced (4));
    slotView.setBounds (r.reduced (4));
    layoutSlots();
}

void SqnEditor::layoutSlots()
{
    slots.setBounds (0, 0, slotView.getMaximumVisibleWidth(), slots.preferredHeight());
    sound.setBounds (0, 0, soundView.getMaximumVisibleWidth(), ui::SoundPanel::kPreferredHeight);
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
    juce::Colour colour = ui::col::good;

    if (transient.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() < transientUntil)
    {
        text = transient;
        colour = ui::col::error;
    }
    else if (! st.patch.empty())
    {
        statusHelp = st.patch[0];
        statusHasHelp = true;
        text = ui::msg (st.patch[0]) + " (" + st.patch[0].code + ")";
        colour = ui::col::error;
    }
    else if (const sqn::Diagnostic* tooExpensive = findDiagnostic (st, sqn::ErrorId::PatchTooExpensive))
    {
        // SQN-P033: the whole patch is over the budget. The message says so in plain words; the slot with the largest share is marked.
        statusHelp = *tooExpensive;
        statusHasHelp = true;
        text = ui::msg (*tooExpensive) + " (" + tooExpensive->code + ")";
        colour = ui::col::error;
    }
    else if (! st.slots.empty())
    {
        text = ui::tr ("Fehler in ", "Errors in ") + juce::String (static_cast<int> (st.slots.size())) + ui::tr (" Slot(s). Der letzte funktionierende Klang bleibt.", " slot(s). The last working sound stays.");
        colour = ui::col::error;
    }
    else if (proc.session().holdsRejectedState())
    {
        text = ui::tr ("Der gespeicherte Zustand konnte nicht geladen werden. Er bleibt unverändert erhalten, bis Du etwas änderst.",
                       "The saved state could not be loaded. It is kept unchanged until you change something.");
        colour = ui::col::warn;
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
    resized();
}

void SqnEditor::showMessage (const sqn::CommandResult& r)
{
    if (! r.errors.empty())
        showMessage (ui::msg (r.errors[0]) + " (" + r.errors[0].code + ")");
}

void SqnEditor::showMessage (const juce::String& text)
{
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

bool SqnEditor::keyPressed (const juce::KeyPress& k) { return handleShortcut (k); }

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
    showHelpFile (sqn::helpPageFile (d), juce::String (d.code));
}

// Opens an embedded help page in the UI language; `file` is "SQN-P014.md" or "reference/clamp.md".
void SqnEditor::showHelpFile (const std::string& file, const juce::String& pageTitle)
{
    const char* langCode = ui::lang() == sqn::Lang::De ? "de" : "en";
    for (int i = 0; i < sqn_help::kPageCount; ++i)
        if (file == sqn_help::kPages[i].file && std::string (langCode) == sqn_help::kPages[i].lang)
        {
            helpWindow.reset();
            helpWindow = std::make_unique<ui::HelpWindow> (pageTitle, sqn::parseHelpMarkdown (sqn_help::kPages[i].text),
                                                           [safe = juce::Component::SafePointer<SqnEditor> (this)] { if (safe != nullptr) safe->helpWindow.reset(); });
            return;
        }
    showMessage (ui::tr ("Zu dieser Meldung gibt es noch keine Hilfeseite: ", "There is no help page for this message yet: ") + pageTitle);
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
        const juce::String pageTitle = r == 1 ? ui::tr ("Referenz", "Reference") : juce::String::fromUTF8 (sqn::kReferenceCatalog[r - kReferenceFirstId].display);
        safe->showHelpFile (safe->referenceChoiceFile (r), pageTitle);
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
