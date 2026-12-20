#include "SlotPanel.h"

namespace ui
{
namespace
{
constexpr sqn::Role kRoles[] = { sqn::Role::Osc, sqn::Role::Pitch, sqn::Role::Amp, sqn::Role::Filter, sqn::Role::Shaper, sqn::Role::Gate, sqn::Role::NoteIndex };

juce::String roleText (sqn::Role r)
{
    switch (r)
    {
        case sqn::Role::Osc: return tr ("Osc (Oszillator)", "Osc (oscillator)");
        case sqn::Role::Pitch: return tr ("Pitch (Tonhöhe)", "Pitch");
        case sqn::Role::Amp: return tr ("Amp (Lautstärke)", "Amp (loudness)");
        case sqn::Role::Filter: return "Filter";
        case sqn::Role::Shaper: return tr ("Shaper (Verzerrer)", "Shaper (distortion)");
        case sqn::Role::Gate: return "Gate";
        case sqn::Role::NoteIndex: return tr ("Note-Index (Skalenstufe)", "Note-Index (step)");
    }
    return {};
}

const char* defaultFormula (sqn::Role r)
{
    switch (r)
    {
        case sqn::Role::Osc: return "sin(tau * ph)";
        case sqn::Role::Pitch: return "0";
        case sqn::Role::Amp: return "gate";
        case sqn::Role::Filter: return "48";
        case sqn::Role::Shaper: return "tanh(x)";
        case sqn::Role::Gate: return "1";
        case sqn::Role::NoteIndex: return "0";
    }
    return "0";
}

void styleLabel (juce::Label& l, float size, juce::Colour c)
{
    l.setFont (uiFont (size));
    l.setColour (juce::Label::textColourId, c);
    l.setMinimumHorizontalScale (1.0f);
}
}

// ------------------------------------------------------------------------------------------------ FormulaEditor

FormulaEditor::FormulaEditor()
{
    setMultiLine (true, true);
    setReturnKeyStartsNewLine (true);
    setScrollbarsShown (true);
    setInputRestrictions (8000);
    addAndMakeVisible (overlay);
    applyTheme();
}

void FormulaEditor::applyTheme()
{
    applyFontToAllText (mono (14.0f), true);
    setTextToShowWhenEmpty (tr ("Formel", "Formula"), col::dim());
}

void FormulaEditor::lookAndFeelChanged()
{
    juce::TextEditor::lookAndFeelChanged();
    applyTheme();
}

void FormulaEditor::resized()
{
    juce::TextEditor::resized();
    overlay.setBounds (getLocalBounds());
}

void FormulaEditor::setErrorRange (juce::Range<int> r)
{
    if (r == errorRange)
        return;
    errorRange = r;
    overlay.repaint();
}

void FormulaEditor::Overlay::paint (juce::Graphics& g)
{
    if (owner.errorRange.isEmpty())
        return;
    g.setColour (col::error());
    for (const auto& r : owner.getTextBounds (owner.errorRange))
        g.fillRect (r.getX(), r.getBottom() - 2, juce::jmax (r.getWidth(), 6), 2);
}

juce::String FormulaEditor::getTooltip()
{
    const auto text = getText();
    const int idx = getTextIndexAt (getMouseXYRelative());
    const auto bytePos = static_cast<size_t> (text.substring (0, idx).getNumBytesAsUTF8());
    return juce::String::fromUTF8 (sqn::referenceTooltip (text.toStdString(), bytePos, lang()).c_str());
}

bool FormulaEditor::keyPressed (const juce::KeyPress& k)
{
    if (onShortcut && onShortcut (k))
        return true;
    if (onTouched)
        onTouched();
    return juce::TextEditor::keyPressed (k);
}

// ------------------------------------------------------------------------------------------------ SlotRow

SlotRow::SlotRow (SqnProcessor& p, sqn::SlotId id, std::function<void (const sqn::CommandResult&)> re,
                  std::function<void (const sqn::Diagnostic&)> sh, std::function<bool (const juce::KeyPress&)> shortcut)
    : proc (p), id_ (id), reportError (std::move (re)), showHelp (std::move (sh))
{
    formula.onShortcut = std::move (shortcut);
    for (auto r : kRoles)
        role.addItem (roleText (r), static_cast<int> (r) + 1);
    role.onChange = [this]
    {
        if (! refreshing)
            run (sqn::SetRole { id_, static_cast<sqn::Role> (role.getSelectedId() - 1) });
    };

    name.setInputRestrictions (sqn::kMaxSlotNameChars);
    auto commitName = [this]
    {
        if (! refreshing)
            run (sqn::SetSlotName { id_, name.getText().toStdString() });
    };
    name.onReturnKey = commitName;
    name.onFocusLost = commitName;

    up.setTooltip (tr ("Slot nach oben", "Move slot up"));
    down.setTooltip (tr ("Slot nach unten", "Move slot down"));
    remove.setTooltip (tr ("Slot entfernen", "Remove slot"));
    up.onClick = [this]
    {
        flush();
        const int i = proc.session().document().slotIndex (id_);
        if (i > 0)
            run (sqn::MoveSlot { id_, i - 1 });
    };
    down.onClick = [this]
    {
        flush();
        const int i = proc.session().document().slotIndex (id_);
        if (i >= 0)
            run (sqn::MoveSlot { id_, i + 1 });
    };
    remove.onClick = [this] { flush(); run (sqn::RemoveSlot { id_ }); };

    auto touched = [this]
    {
        if (refreshing)
            return;
        pending = true;  // "maybe changed": flush() compares with the document, and refresh() leaves the field alone
        startTimer (350);  // commit after a typing pause: one undo step per burst, not per key
    };
    formula.onTextChange = touched;
    formula.onTouched = touched;
    formula.onFocusLost = [this] { flush(); };

    pitchLabel.setText (tr ("Tonhöhe von", "Pitch from"), juce::dontSendNotification);
    pitch.onChange = [this]
    {
        if (! refreshing)
            run (sqn::SetSlotOption { id_, sqn::SlotOption::PitchSource, pitch.getSelectedId() - 1 });  // item id = slot id + 1, 1 = none
    };

    osLabel.setText (tr ("Überabtastung", "Oversampling"), juce::dontSendNotification);
    oversample.addItem (tr ("Automatisch", "Automatic"), 1);
    oversample.addItem (tr ("Aus (1×)", "Off (1×)"), 2);
    oversample.addItem (juce::String::fromUTF8 ("2×"), 3);  // plain "2×" in a char* literal would be read as Latin-1 and show as "2Ã—"
    oversample.addItem (juce::String::fromUTF8 ("4×"), 4);
    oversample.addItem (juce::String::fromUTF8 ("8×"), 5);
    static constexpr int factors[] = { 0, 1, 2, 4, 8 };
    oversample.onChange = [this]
    {
        if (! refreshing)
            run (sqn::SetSlotOption { id_, sqn::SlotOption::Oversample, factors[juce::jlimit (0, 4, oversample.getSelectedId() - 1)] });
    };
    role.setTooltip (tr ("Rolle des Slots: was die Formel im Klang macht", "Role of the slot: what its formula does in the sound"));
    pitch.setTooltip (tr ("Welcher Pitch-Slot die Tonhöhe für diesen Oszillator liefert", "Which Pitch slot drives this oscillator"));
    oversample.setTooltip (tr ("Überabtastung gegen Aliasing: höher klingt sauberer und kostet Rechenzeit", "Oversampling against aliasing: higher sounds cleaner and costs CPU time"));
    adaa.setButtonText ("ADAA");
    adaa.setTooltip (tr ("Weniger Aliasing bei tanh und clamp", "Less aliasing for tanh and clamp"));
    adaa.onClick = [this]
    {
        if (! refreshing)
            run (sqn::SetSlotOption { id_, sqn::SlotOption::Adaa, adaa.getToggleState() ? 1 : 0 });
    };

    errorLabel.setJustificationType (juce::Justification::topLeft);
    help.setButtonText (tr ("Hilfe", "Help"));
    help.onClick = [this] { if (hasError) showHelp (shownError); };
    help.setVisible (false);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &index, &role, &name, &up, &down, &remove, &formula, &pitchLabel, &pitch, &osLabel,
                                                                        &oversample, &adaa, &errorLabel, &help })
        addAndMakeVisible (c);
    applyTheme();
    refresh();
}

// Colours and fonts from the theme: once at the start and again whenever the theme changes (lookAndFeelChanged).
void SlotRow::applyTheme()
{
    styleLabel (index, 16.0f, col::accent());
    styleLabel (pitchLabel, 12.0f, col::dim());
    styleLabel (osLabel, 12.0f, col::dim());
    styleLabel (errorLabel, 13.0f, col::error());
    name.applyFontToAllText (uiFont (14.0f), true);
    name.setTextToShowWhenEmpty (tr ("Name (optional)", "Name (optional)"), col::dim());
    formula.setColour (juce::TextEditor::outlineColourId, hasError ? col::error() : col::line());
}
void SlotRow::run (const sqn::Command& c)
{
    const auto r = proc.execute (c);
    if (! r.ok)
        reportError (r);
}

void SlotRow::flush()
{
    stopTimer();
    if (! pending)
        return;
    pending = false;
    const auto& d = proc.session().document();
    const int idx = d.slotIndex (id_);
    if (idx < 0 || d.slots[static_cast<size_t> (idx)].formula == formula.getText().toStdString())
        return;
    proc.beginEdit();
    const auto r = proc.execute (sqn::makeFormulaEdit (d, id_, formula.getText().toStdString()));
    proc.endEdit();
    if (! r.ok)
        reportError (r);
}

void SlotRow::refresh()
{
    const auto& d = proc.session().document();
    const int idx = d.slotIndex (id_);
    if (idx < 0)
        return;
    const auto& s = d.slots[static_cast<size_t> (idx)];
    const juce::ScopedValueSetter<bool> guard (refreshing, true);

    index.setText ("s" + juce::String (idx + 1), juce::dontSendNotification);
    role.setSelectedId (static_cast<int> (s.role) + 1, juce::dontSendNotification);
    if (! name.hasKeyboardFocus (true))
        name.setText (juce::String::fromUTF8 (s.name.c_str()), false);
    if (! pending)
    {
        const auto text = juce::String::fromUTF8 (s.formula.c_str());
        if (formula.getText() != text)
        {
            const int caret = formula.getCaretPosition();
            formula.setText (text, false);
            formula.setCaretPosition (juce::jmin (caret, text.length()));
        }
    }
    up.setEnabled (idx > 0);
    down.setEnabled (idx + 1 < static_cast<int> (d.slots.size()));

    const bool isOsc = s.role == sqn::Role::Osc, isShaper = s.role == sqn::Role::Shaper;
    pitchLabel.setVisible (isOsc);
    pitch.setVisible (isOsc);
    osLabel.setVisible (isShaper);
    oversample.setVisible (isShaper);
    adaa.setVisible (isShaper);
    if (isOsc)
    {
        pitch.clear (juce::dontSendNotification);
        pitch.addItem (tr ("Normale Note", "Plain note"), 1);
        for (int i = 0; i < idx; ++i)
            if (d.slots[static_cast<size_t> (i)].role == sqn::Role::Pitch)
                pitch.addItem ("s" + juce::String (i + 1) + (d.slots[static_cast<size_t> (i)].name.empty() ? juce::String() : " " + juce::String::fromUTF8 (d.slots[static_cast<size_t> (i)].name.c_str())),
                               static_cast<int> (d.slots[static_cast<size_t> (i)].id) + 1);
        pitch.setSelectedId (static_cast<int> (s.pitchSource) + 1, juce::dontSendNotification);
    }
    if (isShaper)
    {
        const int os = s.oversample;
        oversample.setSelectedId (os == 0 ? 1 : os == 1 ? 2 : os == 2 ? 3 : os == 4 ? 4 : 5, juce::dontSendNotification);
        adaa.setToggleState (s.adaa, juce::dontSendNotification);
    }

    // Error display: the first error of this slot, in everyday words, with the position marked and the help page one click away.
    hasError = false;
    juce::String text;
    juce::Range<int> range;
    for (const auto& sp : proc.session().status().slots)
        if (sp.slot == id_ && ! sp.errors.empty())
        {
            shownError = sp.errors[0];
            hasError = true;
            text = tr ("Fehler", "Error");
            const bool inSync = formula.getText().toStdString() == s.formula;  // positions refer to the stored text
            if (inSync)
            {
                const auto cr = sqn::diagnosticRange (s.formula, shownError);
                range = { cr.first, cr.first + cr.count };
                text += tr (" bei Zeichen ", " at character ") + juce::String (cr.first + 1);
            }
            text += ": " + msg (shownError) + " (" + shownError.code + ")";
            if (sp.errors.size() > 1)
                text += tr (" – und ", " – and ") + juce::String (static_cast<int> (sp.errors.size()) - 1) + tr (" weitere", " more");
            if (sp.usingFallback)
                text += tr (". Bis es stimmt, klingt der letzte funktionierende Stand weiter.", ". Until it is fixed, the last working version keeps playing.");
            break;
        }
    errorLabel.setText (text, juce::dontSendNotification);
    help.setVisible (hasError);
    formula.setErrorRange (range);
    formula.setColour (juce::TextEditor::outlineColourId, hasError ? col::error() : col::line());
    formula.repaint();
}

void SlotRow::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    auto top = r.removeFromTop (26);
    index.setBounds (top.removeFromLeft (34));
    role.setBounds (top.removeFromLeft (170));
    top.removeFromLeft (8);
    remove.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    down.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    up.setBounds (top.removeFromRight (28));
    top.removeFromRight (8);
    name.setBounds (top);
    r.removeFromTop (4);
    formula.setBounds (r.removeFromTop (46));
    r.removeFromTop (4);
    auto opts = r.removeFromTop (24);
    pitchLabel.setBounds (opts.removeFromLeft (90));
    pitch.setBounds (opts.removeFromLeft (180));
    osLabel.setBounds (opts.removeFromLeft (100));
    oversample.setBounds (opts.removeFromLeft (130));
    opts.removeFromLeft (10);
    adaa.setBounds (opts.removeFromLeft (80));
    r.removeFromTop (4);
    help.setBounds (r.removeFromRight (60).removeFromTop (24));
    r.removeFromRight (6);
    errorLabel.setBounds (r);
}

void SlotRow::paint (juce::Graphics& g)
{
    const float radius = theme().radiusNode;  // a slot block is the counterpart of a canvas node
    g.setColour (col::panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), radius);
    g.setColour (hasError ? col::error().withAlpha (0.6f) : col::line());
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f), radius, theme().borderWidth);
}

// ------------------------------------------------------------------------------------------------ SlotList

SlotList::SlotList (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re, std::function<void (const sqn::Diagnostic&)> sh,
                    std::function<bool (const juce::KeyPress&)> sc)
    : proc (p), reportError (std::move (re)), showHelp (std::move (sh)), shortcut (std::move (sc))
{
    add.setButtonText (tr ("+ Slot hinzufügen", "+ Add slot"));
    add.setTooltip (tr ("Neuen Slot am Ende der Liste anhängen", "Append a new slot at the end of the list"));
    add.onClick = [this]
    {
        flush();
        const auto& d = proc.session().document();
        sqn::Role pick = sqn::Role::Osc;  // the first role that is not used yet (every role exists at most once)
        for (auto r : kRoles)
        {
            bool used = false;
            for (const auto& s : d.slots)
                used |= s.role == r;
            if (! used) { pick = r; break; }
        }
        sqn::SlotDoc s;
        s.role = pick;
        s.formula = defaultFormula (pick);
        const auto res = proc.execute (sqn::AddSlot { 0, -1, s });
        if (! res.ok)
            reportError (res);
    };
    addAndMakeVisible (add);
}

void SlotList::flush()
{
    for (auto* r : rows)
        r->flush();
}

int SlotList::preferredHeight() const { return rows.size() * SlotRow::kHeight + 44; }

void SlotList::refresh()
{
    const auto& d = proc.session().document();
    bool same = rows.size() == static_cast<int> (d.slots.size());
    for (int i = 0; same && i < rows.size(); ++i)
        same = rows[i]->id() == d.slots[static_cast<size_t> (i)].id;
    if (! same)
    {
        // Rebuild; rows of unchanged slots could be kept, but a slot move is rare and the rebuild is simple.
        flush();
        rows.clear();
        for (const auto& s : d.slots)
            addAndMakeVisible (rows.add (new SlotRow (proc, s.id, reportError, showHelp, shortcut)));
    }
    for (auto* r : rows)
        r->refresh();
    add.setEnabled (d.slots.size() < static_cast<size_t> (sqn::kNumSlots));
    resized();
}

void SlotList::resized()
{
    int y = 0;
    for (auto* r : rows)
    {
        r->setBounds (0, y, getWidth(), SlotRow::kHeight);
        y += SlotRow::kHeight;
    }
    add.setBounds (8, y + 8, 180, 28);
}
}
