#include "SlotPanel.h"
#include "FormulaAssist.h"

namespace ui
{
juce::String roleDisplayName (sqn::Role r)
{
    switch (r)
    {
        case sqn::Role::Osc: return tr (Text::role_osc);
        case sqn::Role::Pitch: return tr (Text::role_pitch);
        case sqn::Role::Amp: return tr (Text::role_amp);
        case sqn::Role::Filter: return "Filter";
        case sqn::Role::Shaper: return tr (Text::role_shaper);
        case sqn::Role::Gate: return "Gate";
        case sqn::Role::NoteIndex: return tr (Text::role_note_index);
    }
    return {};
}

namespace
{
constexpr sqn::Role kRoles[] = { sqn::Role::Osc, sqn::Role::Pitch, sqn::Role::Amp, sqn::Role::Filter, sqn::Role::Shaper, sqn::Role::Gate, sqn::Role::NoteIndex };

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
    // The field's own text is invisible: the overlay draws every character again in its syntax colour (same font, same place).
    setColour (juce::TextEditor::textColourId, juce::Colour());
    setColour (juce::TextEditor::highlightedTextColourId, juce::Colour());
    applyColourToAllText (juce::Colour(), true);
    applyFontToAllText (mono (14.0f), true);
    applyTexts();
}

// The placeholder is set together with its colour, so a theme change and a language change both go through here.
void FormulaEditor::applyTexts()
{
    setTextToShowWhenEmpty (tr (Text::slot_formula_placeholder), col::dim());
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

namespace
{
int charIndexOfByte (const std::string& s, int byteEnd)
{
    int n = 0;
    for (int i = 0; i < byteEnd && i < static_cast<int> (s.size()); ++i)
        if ((static_cast<unsigned char> (s[static_cast<size_t> (i)]) & 0xC0) != 0x80)
            ++n;
    return n;
}
}

void FormulaEditor::Overlay::paint (juce::Graphics& g)
{
    const auto text = owner.getText();
    if (text.isNotEmpty())
    {
        const std::string utf8 = text.toStdString();
        const auto font = mono (14.0f);  // the same as applyTheme() gives the field
        g.setFont (font);
        const int ascent = static_cast<int> (font.getAscent());
        for (const auto& s : sqn::syntaxSpans (utf8))
        {
            const int from = charIndexOfByte (utf8, s.begin), to = charIndexOfByte (utf8, s.end);
            g.setColour (col::syntax (s.kind));
            const auto rects = owner.getTextBounds ({ from, to });
            if (rects.getNumRectangles() == 1)
            {
                const auto r = rects.getRectangle (0);
                g.drawSingleLineText (text.substring (from, to), r.getX(), r.getY() + ascent);
            }
            else  // a name that wraps over two lines: character by character
                for (int c = from; c < to; ++c)
                    for (const auto& r : owner.getTextBounds ({ c, c + 1 }))
                        g.drawSingleLineText (text.substring (c, c + 1), r.getX(), r.getY() + ascent);
        }
    }
    if (owner.errorRange.isEmpty())
        return;
    g.setColour (col::error());
    for (const auto& r : owner.getTextBounds (owner.errorRange))
        g.fillRect (r.getX(), r.getBottom() - 2, juce::jmax (r.getWidth(), 6), 2);
}

juce::Colour FormulaEditor::syntaxColourAt (int charIndex) const
{
    const auto text = getText();
    const std::string utf8 = text.toStdString();
    for (const auto& s : sqn::syntaxSpans (utf8))
        if (charIndex >= charIndexOfByte (utf8, s.begin) && charIndex < charIndexOfByte (utf8, s.end))
            return col::syntax (s.kind);
    return col::text();
}

// Hover help: signature, one-liner, unit, and the "?" line for the help page (SPEC-oberflaeche section 4, decision 8).
juce::String FormulaEditor::hoverTextAt (int charIndex) const
{
    const auto text = getText();
    const auto h = sqn::hoverHelp (text.toStdString(), static_cast<size_t> (text.substring (0, charIndex).getNumBytesAsUTF8()), lang());
    if (! h)
        return {};
    auto s = juce::String::fromUTF8 (h->sig.c_str()) + ": " + juce::String::fromUTF8 (h->shortText.c_str());
    if (! h->unit.empty())
        s += "\n" + tr (Text::formula_hover_unit, { { "unit", juce::String::fromUTF8 (h->unit.c_str()) } });
    if (! h->page.empty())
    {
#if JUCE_MAC
        const juce::String mod = "Cmd";
#else
        const juce::String mod = lang() == sqn::Lang::De ? "Strg" : "Ctrl";
#endif
        s += "\n" + tr (Text::formula_hover_help, { { "mod", mod } });
    }
    return s;
}

juce::String FormulaEditor::getTooltip()
{
    const auto p = getMouseXYRelative();
    const int idx = getTextIndexAt (p);
    // Only on the word itself, not on the empty space behind the text.
    const auto w = sqn::wordRangeAt (getText().toStdString(), static_cast<size_t> (getText().substring (0, idx).getNumBytesAsUTF8()));
    if (w.empty())
        return {};
    const auto utf8 = getText().toStdString();
    const auto rects = getTextBounds ({ charIndexOfByte (utf8, w.begin), charIndexOfByte (utf8, w.end) });
    if (! rects.containsPoint (p.x, p.y))
        return {};
    return hoverTextAt (idx);
}

bool FormulaEditor::commandClickAt (int charIndex)
{
    if (assist == nullptr)
        return false;
    const auto text = getText();
    const auto utf8 = text.toStdString();
    const auto w = sqn::wordRangeAt (utf8, static_cast<size_t> (text.substring (0, charIndex).getNumBytesAsUTF8()));
    if (w.empty())
        return false;
    return assist->openHelpFor (*this, sqn::referencePageFile (utf8.substr (static_cast<size_t> (w.begin), static_cast<size_t> (w.end - w.begin))));
}

void FormulaEditor::mouseDown (const juce::MouseEvent& e)
{
    // Cmd-click (Ctrl-click on Windows) on a name: its help page. Anything else is a normal click.
    if (e.mods.isCommandDown() && ! e.mods.isPopupMenu() && commandClickAt (getTextIndexAt (e.getPosition())))
        return;
    juce::TextEditor::mouseDown (e);
}

void FormulaEditor::mouseUp (const juce::MouseEvent& e)
{
    juce::TextEditor::mouseUp (e);
    updateAssist();
}

void FormulaEditor::focusGained (FocusChangeType t)
{
    juce::TextEditor::focusGained (t);
    if (assist != nullptr)
        assist->fieldFocusGained (*this);
}

void FormulaEditor::focusLost (FocusChangeType t)
{
    juce::TextEditor::focusLost (t);
    if (assist != nullptr)
        assist->fieldFocusLost (*this);
}

void FormulaEditor::updateAssist()
{
    if (assist != nullptr)
        assist->update (*this);
}

void FormulaEditor::insertTextAtCaret (const juce::String& t)
{
    juce::TextEditor::insertTextAtCaret (t);
    updateAssist();
}

void FormulaEditor::replaceRange (juce::Range<int> range, const juce::String& text, int caretFromEnd)
{
    setHighlightedRegion (range);
    juce::TextEditor::insertTextAtCaret (text);
    setCaretPosition (getCaretPosition() - caretFromEnd);
    if (onTouched)
        onTouched();
    updateAssist();
}

bool FormulaEditor::keyPressed (const juce::KeyPress& k)
{
    if (onShortcut && onShortcut (k))
        return true;
    if (assist != nullptr && assist->handleKey (*this, k))
        return true;
    // Tab never leaves the field: an unhandled key goes back to the host, and Live uses Tab to switch its own view.
    if (k.getKeyCode() == juce::KeyPress::tabKey)
        return true;
    if (onTouched)
        onTouched();
    const bool handled = juce::TextEditor::keyPressed (k);
    updateAssist();  // the caret may have moved without a change of the text
    return handled;
}

// ------------------------------------------------------------------------------------------------ StatusDot

void StatusDot::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    if (hasKeyboardFocus (true))
    {
        g.setColour (col::accent());
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), theme().radiusControl, theme().borderWidth);
    }
    paintMark (g, getLocalBounds().toFloat().reduced (3.0f), state_, highlighted || down);
}

void PowerButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    if (hasKeyboardFocus (true))
    {
        g.setColour (col::accent());
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), theme().radiusControl, theme().borderWidth);
    }
    auto r = getLocalBounds().toFloat().reduced (5.0f);
    const float side = juce::jmin (r.getWidth(), r.getHeight());
    r = juce::Rectangle<float> (side, side).withCentre (r.getCentre());
    const auto colour = on_ ? col::accent() : col::dim();
    g.setColour (highlighted || down ? colour.brighter (0.25f) : colour);
    const float stroke = juce::jmax (1.5f, side * 0.14f);
    // The ring is open at the top (a gap of 60 degrees); the bar stands in the gap. Off: the ring only, thinner.
    juce::Path ring;
    const float gap = juce::MathConstants<float>::pi / 3.0f;
    ring.addCentredArc (r.getCentreX(), r.getCentreY(), side * 0.5f - stroke * 0.5f, side * 0.5f - stroke * 0.5f, 0.0f, gap * 0.5f, juce::MathConstants<float>::twoPi - gap * 0.5f, true);
    g.strokePath (ring, juce::PathStrokeType (on_ ? stroke : stroke * 0.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (on_)
        g.drawLine (r.getCentreX(), r.getY(), r.getCentreX(), r.getCentreY(), stroke);
    else
        g.drawLine (r.getCentreX() - side * 0.22f, r.getCentreY(), r.getCentreX() + side * 0.22f, r.getCentreY(), stroke * 0.7f);  // a dash: off
}

void StatusDot::paintMark (juce::Graphics& g, juce::Rectangle<float> r, State state, bool lit)
{
    const float side = juce::jmin (r.getWidth(), r.getHeight());
    r = juce::Rectangle<float> (side, side).withCentre (r.getCentre());
    const auto colour = state == State::Ok ? col::good() : state == State::Warn ? col::warn() : state == State::Error ? col::error() : col::dim();
    const float stroke = juce::jmax (1.5f, side * 0.14f);
    g.setColour (lit ? colour.brighter (0.2f) : colour);
    const auto c = r.getCentre();
    juce::Path glyph;
    if (state == State::Warn)  // triangle with an exclamation mark
    {
        juce::Path tri;
        tri.addTriangle (c.x, r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getBottom());
        g.fillPath (tri.createPathWithRoundedCorners (2.0f));
        g.setColour (col::bg());
        g.fillRect (c.x - stroke * 0.5f, r.getY() + side * 0.36f, stroke, side * 0.30f);
        g.fillRect (c.x - stroke * 0.5f, r.getY() + side * 0.74f, stroke, stroke);
        return;
    }
    if (state == State::Pending)  // a ring: nothing to say yet
    {
        g.drawEllipse (r.reduced (stroke * 0.5f), stroke * 0.8f);
        return;
    }
    g.fillEllipse (r);
    g.setColour (col::bg());
    if (state == State::Ok)  // check
    {
        glyph.startNewSubPath (r.getX() + side * 0.26f, r.getY() + side * 0.52f);
        glyph.lineTo (r.getX() + side * 0.43f, r.getY() + side * 0.69f);
        glyph.lineTo (r.getX() + side * 0.75f, r.getY() + side * 0.33f);
    }
    else  // cross
    {
        glyph.startNewSubPath (r.getX() + side * 0.30f, r.getY() + side * 0.30f);
        glyph.lineTo (r.getX() + side * 0.70f, r.getY() + side * 0.70f);
        glyph.startNewSubPath (r.getX() + side * 0.70f, r.getY() + side * 0.30f);
        glyph.lineTo (r.getX() + side * 0.30f, r.getY() + side * 0.70f);
    }
    g.strokePath (glyph, juce::PathStrokeType (stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// ------------------------------------------------------------------------------------------------ SlotRow

SlotRow::SlotRow (SqnProcessor& p, sqn::curves::CurveSource& cs, sqn::SlotId id, std::function<void (const sqn::CommandResult&)> re,
                  std::function<void (const sqn::Diagnostic&)> sh, std::function<bool (const juce::KeyPress&)> shortcut, ShowStatus ss)
    : proc (p), id_ (id), reportError (std::move (re)), showHelp (std::move (sh)), showStatus (std::move (ss)), curves (p, cs, id)
{
    formula.onShortcut = std::move (shortcut);
    formula.slotInfo = [this]
    {
        const auto& d = proc.session().document();
        const int i = d.slotIndex (id_);
        return FormulaEditor::SlotInfo { i >= 0 ? d.slots[static_cast<size_t> (i)].role : sqn::Role::Osc, juce::jmax (0, i) };
    };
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
        typedAt = juce::Time::getMillisecondCounterHiRes();
        startTimer (kCommitPauseMs);  // commit after a typing pause: one undo step per burst, not per key
    };
    formula.onTextChange = touched;
    formula.onTouched = touched;
    reveal.onTime = [this] { refresh(); };
    formula.onFocusLost = [this] { flush(); };

    pitch.onChange = [this]
    {
        if (! refreshing)
            run (sqn::SetSlotOption { id_, sqn::SlotOption::PitchSource, pitch.getSelectedId() - 1 });  // item id = slot id + 1, 1 = none
    };

    static constexpr int factors[] = { 0, 1, 2, 4, 8 };
    oversample.onChange = [this]
    {
        if (! refreshing)
            run (sqn::SetSlotOption { id_, sqn::SlotOption::Oversample, factors[juce::jlimit (0, 4, oversample.getSelectedId() - 1)] });
    };
    adaa.setButtonText ("ADAA");
    adaa.onClick = [this]
    {
        if (! refreshing)
            run (sqn::SetSlotOption { id_, sqn::SlotOption::Adaa, adaa.getToggleState() ? 1 : 0 });
    };

    errorLabel.setJustificationType (juce::Justification::topLeft);
    help.onClick = [this] { if (hasError) showHelp (shownError); };
    help.setVisible (false);
    dot.onClick = [this]
    {
        const auto& d = proc.session().document();
        const int idx = d.slotIndex (id_);
        if (idx < 0 || ! showStatus)
            return;
        const auto n = juce::String (idx + 1);
        switch (dot.state())
        {
            case StatusDot::State::Error:
                showStatus (tr (Text::slot_status_error, { { "n", n }, { "message", msg (shownError) }, { "code", juce::String (shownError.code) } }), &shownError);
                break;
            case StatusDot::State::Warn: showStatus (tr (Text::slot_status_warn_dangling, { { "n", n } }), nullptr); break;
            case StatusDot::State::Pending: showStatus (tr (Text::slot_status_pending, { { "n", n } }), nullptr); break;
            case StatusDot::State::Ok:
                showStatus (tr (Text::slot_status_ok, { { "n", n }, { "rate", tr (sqn::isAudioRate (d.slots[static_cast<size_t> (idx)].role) ? Text::slot_rate_fast : Text::slot_rate_slow) } }), nullptr);
                break;
        }
    };

    power.onClick = [this]
    {
        if (refreshing)
            return;
        flush();
        run (sqn::SetSlotOption { id_, sqn::SlotOption::Bypass, power.isOn() ? 1 : 0 });  // on -> off and back, one undo step each
    };

    for (juce::Component* c : std::initializer_list<juce::Component*> { &index, &dot, &power, &role, &name, &up, &down, &remove, &formula, &curves, &pitchLabel, &pitch, &osLabel,
                                                                        &oversample, &adaa, &errorLabel, &help })
        addAndMakeVisible (c);
    applyTexts();
    applyTheme();
    refresh();
}

// The texts of the row: once at the start and again when the language changes (the items are rebuilt, refresh() selects them again).
void SlotRow::applyTexts()
{
    role.clear (juce::dontSendNotification);
    for (auto r : kRoles)
        role.addItem (roleDisplayName (r), static_cast<int> (r) + 1);
    oversample.clear (juce::dontSendNotification);
    oversample.addItem (tr (Text::slot_os_auto), 1);
    oversample.addItem (tr (Text::slot_os_off), 2);
    oversample.addItem (juce::String::fromUTF8 ("2×"), 3);  // plain "2×" in a char* literal would be read as Latin-1 and show as "2Ã—"
    oversample.addItem (juce::String::fromUTF8 ("4×"), 4);
    oversample.addItem (juce::String::fromUTF8 ("8×"), 5);
    up.setTooltip (tr (Text::slot_up));
    power.setTooltip (tr (power.isOn() ? Text::slot_bypass_on_tooltip : Text::slot_bypass_off_tooltip));
    down.setTooltip (tr (Text::slot_down));
    remove.setTooltip (tr (Text::slot_remove));
    pitchLabel.setText (tr (Text::slot_pitch_from), juce::dontSendNotification);
    osLabel.setText (tr (Text::slot_oversampling), juce::dontSendNotification);
    role.setTooltip (tr (Text::slot_role_tooltip));
    pitch.setTooltip (tr (Text::slot_pitch_tooltip));
    oversample.setTooltip (tr (Text::slot_os_tooltip));
    adaa.setTooltip (tr (Text::slot_adaa_tooltip));
    help.setButtonText (tr (Text::common_help));
    name.setTextToShowWhenEmpty (tr (Text::slot_name_placeholder), col::dim());
    formula.applyTexts();
}

void SlotRow::retext()
{
    applyTexts();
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
    name.setTextToShowWhenEmpty (tr (Text::slot_name_placeholder), col::dim());  // setting the colour again needs the text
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
    curves.refresh();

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
    power.setOn (! s.bypass);
    power.setTooltip (tr (s.bypass ? Text::slot_bypass_off_tooltip : Text::slot_bypass_on_tooltip));
    // A switched-off slot keeps its formula; header and formula are drawn dimmed (the switch and the row buttons stay readable).
    const float alpha = s.bypass ? kBypassAlpha + 0.1f : 1.0f;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &index, &role, &name, &formula, &curves, &pitchLabel, &pitch, &osLabel, &oversample, &adaa })
        c->setAlpha (alpha);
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
        pitch.addItem (tr (Text::slot_plain_note), 1);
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
    heldBack = false;
    juce::String text;
    juce::Range<int> range;
    const double wait = typedAt + kErrorDelayMs - juce::Time::getMillisecondCounterHiRes();
    for (const auto& sp : proc.session().status().slots)
        if (sp.slot == id_ && ! sp.errors.empty())
        {
            if (wait > 0.0)
            {
                heldBack = true;
                reveal.startTimer (static_cast<int> (wait) + 1);
                break;
            }
            shownError = sp.errors[0];
            hasError = true;
            const bool inSync = formula.getText().toStdString() == s.formula;  // positions refer to the stored text
            const bool more = sp.errors.size() > 1;
            juce::String position;
            if (inSync)
            {
                const auto cr = sqn::diagnosticRange (s.formula, shownError);
                range = { cr.first, cr.first + cr.count };
                position = juce::String (cr.first + 1);
            }
            const auto key = inSync ? (more ? Text::slot_error_at_more : Text::slot_error_at) : (more ? Text::slot_error_plain_more : Text::slot_error_plain);
            text = tr (key, { { "position", position }, { "message", msg (shownError) }, { "code", juce::String (shownError.code) },
                              { "count", juce::String (static_cast<int> (sp.errors.size()) - 1) } });
            if (sp.usingFallback)
                text += ". " + tr (Text::slot_fallback);
            break;
        }
    errorLabel.setText (text, juce::dontSendNotification);
    {
        // The mark: error (revealed), pending (an error is held back while typing), warning (a knob lost its number), else fine.
        bool dangling = false;
        for (sqn::ConstId cid : proc.session().status().danglingBindings)
            for (const auto& b : d.bindings)
                dangling = dangling || (b.id == cid && b.slot == id_);
        const auto state = hasError ? StatusDot::State::Error : heldBack ? StatusDot::State::Pending : dangling ? StatusDot::State::Warn : StatusDot::State::Ok;
        dot.setState (state);
        const auto stateText = state == StatusDot::State::Error ? Text::slot_state_error : state == StatusDot::State::Warn ? Text::slot_state_warn
                             : state == StatusDot::State::Pending ? Text::slot_state_pending : Text::slot_state_ok;
        dot.setTooltip (tr (Text::slot_status_tooltip, { { "n", juce::String (idx + 1) }, { "state", tr (stateText) } }));
    }
    help.setVisible (hasError);
    formula.setErrorRange (range);
    formula.setColour (juce::TextEditor::outlineColourId, hasError ? col::error() : heldBack ? col::dim() : col::line());
    formula.repaint();
}

void SlotRow::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    auto top = r.removeFromTop (26);
    index.setBounds (top.removeFromLeft (34));
    dot.setBounds (top.removeFromLeft (24));
    power.setBounds (top.removeFromLeft (26));  // 26 x 26: above the 18 pt minimum, also in the narrowest window
    top.removeFromLeft (4);
    role.setBounds (top.removeFromLeft (140));
    top.removeFromLeft (8);
    remove.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    down.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    up.setBounds (top.removeFromRight (28));
    top.removeFromRight (8);
    name.setBounds (top);
    r.removeFromTop (4);
    auto block = r.removeFromTop (84);  // the formula and, to its right, the curve of the slot
    curves.setBounds (block.removeFromRight (juce::jlimit (150, 250, r.getWidth() * 2 / 5)));
    block.removeFromRight (6);
    formula.setBounds (block);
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
                    std::function<bool (const juce::KeyPress&)> sc, SlotRow::ShowStatus ss)
    : proc (p), reportError (std::move (re)), showHelp (std::move (sh)), shortcut (std::move (sc)), showStatus (std::move (ss))
{
    applyTexts();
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

void SlotList::setAssist (FormulaAssist* a)
{
    assist = a;
    for (auto* r : rows)
        r->formulaField().assist = a;
}

void SlotList::applyTexts()
{
    add.setButtonText (tr (Text::slots_add));
    add.setTooltip (tr (Text::slots_add_tooltip));
}

void SlotList::retext()
{
    applyTexts();
    for (auto* r : rows)
        r->retext();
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
        {
            addAndMakeVisible (rows.add (new SlotRow (proc, curveSource, s.id, reportError, showHelp, shortcut, showStatus)));
            rows.getLast()->formulaField().assist = assist;
        }
    }
    curveSource.update (d);  // compiles only when a formula, role or node changed, not for a knob move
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
