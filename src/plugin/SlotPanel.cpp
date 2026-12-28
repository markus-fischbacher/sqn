#include "SlotPanel.h"
#include "FormulaAssist.h"
#include "UserSettings.h"
#include "sqn/graph.h"
#include "sqn/number_knob.h"
#include "sqn/reference_catalog.h"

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
    const auto* doc = assist != nullptr ? assist->documentNow() : nullptr;
    const auto h = sqn::hoverHelp (text.toStdString(), static_cast<size_t> (text.substring (0, charIndex).getNumBytesAsUTF8()), lang(),
                                   assist != nullptr ? assist->blockLibrary() : nullptr, doc);
    if (! h)
        return {};
    juce::String s;
    if (h->param)  // a knob or macro: its name and what the control shows, then the reference's line
        s = tr (Text::formula_hover_value, { { "name", controlTitle (*doc, *h->param) }, { "value", juce::String (h->value, 3) } }) + "\n";
    s += juce::String::fromUTF8 (h->sig.c_str()) + ": " + juce::String::fromUTF8 (h->shortText.c_str());
    if (! h->unit.empty())
        s += "\n" + tr (Text::formula_hover_unit, { { "unit", juce::String::fromUTF8 (h->unit.c_str()) } });
    const auto target = targetAt (charIndex);
    if (! h->page.empty() || target)
    {
#if JUCE_MAC
        const juce::String mod = "Cmd";
#else
        const juce::String mod = lang() == sqn::Lang::De ? "Strg" : "Ctrl";
#endif
        s += "\n" + tr (target ? Text::formula_hover_jump : Text::formula_hover_help, { { "mod", mod } });
    }
    return s;
}

// The character under a point, -1 unless the point is on a word itself (not on the empty space behind the text).
int FormulaEditor::wordCharAt (juce::Point<int> p) const
{
    const int idx = getTextIndexAt (p);
    const auto w = sqn::wordRangeAt (getText().toStdString(), static_cast<size_t> (getText().substring (0, idx).getNumBytesAsUTF8()));
    if (w.empty())
        return -1;
    const auto utf8 = getText().toStdString();
    const auto rects = getTextBounds ({ charIndexOfByte (utf8, w.begin), charIndexOfByte (utf8, w.end) });
    return rects.containsPoint (p.x, p.y) ? idx : -1;
}

juce::String FormulaEditor::getTooltip()
{
    const int idx = wordCharAt (getMouseXYRelative());
    return idx < 0 ? juce::String() : hoverTextAt (idx);
}

void FormulaEditor::hoverAt (int charIndex)
{
    if (assist == nullptr)
        return;
    std::optional<sqn::ParamRef> ref;
    if (charIndex >= 0)
    {
        const auto text = getText().toStdString();
        const auto w = sqn::wordRangeAt (text, static_cast<size_t> (getText().substring (0, charIndex).getNumBytesAsUTF8()));
        ref = sqn::paramRefOfWord (std::string_view (text).substr (static_cast<size_t> (w.begin), static_cast<size_t> (w.end - w.begin)));
    }
    assist->hoverParam (*this, ref);
}

void FormulaEditor::mouseMove (const juce::MouseEvent& e)
{
    juce::TextEditor::mouseMove (e);
    hoverAt (wordCharAt (e.getEventRelativeTo (this).getPosition()));
}

void FormulaEditor::mouseExit (const juce::MouseEvent& e)
{
    juce::TextEditor::mouseExit (e);
    hoverAt (-1);
}

std::optional<sqn::Target> FormulaEditor::targetAt (int charIndex) const
{
    const auto* doc = assist != nullptr ? assist->documentNow() : nullptr;
    if (doc == nullptr || charIndex < 0)
        return std::nullopt;
    const auto text = getText();
    const auto utf8 = text.toStdString();
    const auto w = sqn::wordRangeAt (utf8, static_cast<size_t> (text.substring (0, charIndex).getNumBytesAsUTF8()));
    return sqn::targetOfWord (*doc, std::string_view (utf8).substr (static_cast<size_t> (w.begin), static_cast<size_t> (w.end - w.begin)));
}

bool FormulaEditor::commandClickAt (int charIndex)
{
    if (const auto target = targetAt (charIndex))
        if (auto* nav = findParentComponentOfClass<Navigator>(); nav != nullptr && nav->goTo (*target))
            return true;
    if (assist == nullptr)
        return false;
    const auto text = getText();
    const auto utf8 = text.toStdString();
    const auto w = sqn::wordRangeAt (utf8, static_cast<size_t> (text.substring (0, charIndex).getNumBytesAsUTF8()));
    if (w.empty())
        return false;
    return assist->openHelpFor (*this, sqn::helpPageOfWord (utf8.substr (static_cast<size_t> (w.begin), static_cast<size_t> (w.end - w.begin)), assist->blockLibrary()));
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

int FormulaEditor::numberCharAt (juce::Point<int> where) const
{
    const auto text = getText();
    const auto utf8 = text.toStdString();
    for (const auto& span : sqn::scanFormula (utf8).literals)
    {
        const int from = charIndexOfByte (utf8, span.pos), to = charIndexOfByte (utf8, span.pos + span.len);
        for (const auto& r : getTextBounds ({ from, to }))
            if (r.expanded (2).contains (where))
                return from;
    }
    return -1;
}

void FormulaEditor::addPopupMenuItems (juce::PopupMenu& m, const juce::MouseEvent* e)
{
    // With a mouse the number under it counts, with the keyboard the one at the caret.
    menuAt = e != nullptr ? numberCharAt (e->getEventRelativeTo (this).getPosition()) : getCaretPosition();
    if (e != nullptr && menuAt < 0)  // not on a number: maybe on a name that leads somewhere
        menuAt = wordCharAt (e->getEventRelativeTo (this).getPosition());
    m = buildMenu (menuAt);
}

juce::PopupMenu FormulaEditor::buildMenu (int at)
{
    menuAt = at;
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    if (const auto target = targetAt (at); target && findParentComponentOfClass<Navigator>() != nullptr)
    {
        const auto text = getText().toStdString();
        const auto w = sqn::wordRangeAt (text, static_cast<size_t> (getText().substring (0, at).getNumBytesAsUTF8()));
        m.addItem (kGoToId, tr (Text::goto_word, { { "name", juce::String (text.substr (static_cast<size_t> (w.begin), static_cast<size_t> (w.end - w.begin))) } }));
        m.addSeparator();
    }
    if (extendMenu && at >= 0)
    {
        const int before = m.getNumItems();
        extendMenu (m, at);
        if (m.getNumItems() > before)
            m.addSeparator();
    }
    // The field's own entries (which are enabled is JUCE's business), with our texts so that both languages are complete.
    juce::PopupMenu own;
    juce::TextEditor::addPopupMenuItems (own, nullptr);
    const std::pair<int, Text> names[] = { { juce::StandardApplicationCommandIDs::cut, Text::field_cut }, { juce::StandardApplicationCommandIDs::copy, Text::field_copy },
                                           { juce::StandardApplicationCommandIDs::paste, Text::field_paste }, { juce::StandardApplicationCommandIDs::del, Text::field_delete },
                                           { juce::StandardApplicationCommandIDs::selectAll, Text::field_select_all }, { juce::StandardApplicationCommandIDs::undo, Text::field_undo },
                                           { juce::StandardApplicationCommandIDs::redo, Text::field_redo } };
    for (juce::PopupMenu::MenuItemIterator it (own); it.next();)
    {
        auto item = it.getItem();
        for (const auto& [id, key] : names)
            if (item.itemID == id)
                item.text = tr (key);
        m.addItem (std::move (item));
    }
    return m;
}

void FormulaEditor::performPopupMenuAction (int itemId)
{
    if (itemId == kGoToId)
    {
        const auto target = targetAt (menuAt);
        if (auto* nav = findParentComponentOfClass<Navigator>(); target && nav != nullptr)
            nav->goTo (*target);
        return;
    }
    if (itemId >= kTurnItem)
    {
        if (menuAction)
            menuAction (itemId, menuAt);
        return;
    }
    if (onTouched)
        onTouched();
    juce::TextEditor::performPopupMenuAction (itemId);
}

bool FormulaEditor::keyPressed (const juce::KeyPress& k)
{
    if (onShortcut && onShortcut (k))
        return true;
    if (k == juce::KeyPress (juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier, 0))
    {
        const auto carets = getTextBounds ({ juce::jmax (0, getCaretPosition() - 1), juce::jmax (1, getCaretPosition()) });
        const auto caret = carets.isEmpty() ? juce::Rectangle<int> (0, 0, 1, 1) : carets.getRectangle (0);
        auto menu = buildMenu (getCaretPosition());
        if (showKeyMenu)
            showKeyMenu (*this, std::move (menu), localAreaToGlobal (caret));
        else
            menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (caret)),
                                [safe = juce::Component::SafePointer<FormulaEditor> (this)] (int r)
                                {
                                    if (safe != nullptr && r != 0)
                                        safe->performPopupMenuAction (r);
                                });
        return true;
    }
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


// ------------------------------------------------------------------------------------------------ SlotLegend

namespace
{
constexpr float kLegendPad = 8.0f, kLegendGap = 8.0f, kLegendRowGap = 3.0f;

float textWidth (const juce::Font& f, const juce::String& t)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, t, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}
}

void SlotLegend::setEntries (std::vector<Entry> e)
{
    if (e == entries)
        return;
    entries = std::move (e);
    relayout();
    repaint();
}

// One pass over the entries: the first column is as wide as the widest name, the text wraps in the rest. Returns the height.
float SlotLegend::layoutLines (int width, std::vector<Line>* out) const
{
    const auto font = uiFont (12.0f), bold = uiFont (12.0f, true);
    const float w = static_cast<float> (width);
    float nameW = 0.0f;
    for (const auto& e : entries)
        if (e.kind != Entry::Kind::Heading && e.kind != Entry::Kind::Paragraph)
            nameW = juce::jmax (nameW, textWidth (bold, e.name));
    nameW = juce::jmin (std::ceil (nameW) + 2.0f, w * 0.3f);
    float y = kLegendPad;
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const auto& e = entries[i];
        Line l;
        l.entry = static_cast<int> (i);
        juce::AttributedString as;
        as.setWordWrap (juce::AttributedString::byWord);
        float x0 = kLegendPad, tw = w - 2.0f * kLegendPad;
        if (e.kind == Entry::Kind::Heading)
        {
            if (i > 0)
                y += 4.0f;
            as.append (e.text, bold, col::text());
        }
        else if (e.kind == Entry::Kind::Paragraph)
        {
            as.append (e.text, font, col::dim());
        }
        else
        {
            x0 = kLegendPad + nameW + kLegendGap;
            tw = w - kLegendPad - x0;
            if (e.kind == Entry::Kind::Output)
            {
                as.append (e.unit + "\n", bold, col::text());
                as.append (e.text, font, col::text());
            }
            else
            {
                as.append (e.text, font, col::text());
                if (e.unit.isNotEmpty())
                    as.append (" [" + e.unit + "]", font, col::dim());
            }
        }
        tw = juce::jmax (tw, 40.0f);
        l.layout.createLayout (as, tw);
        const float h = juce::jmax (l.layout.getHeight(), font.getHeight() + 2.0f);
        l.nameBox = { kLegendPad, y, nameW, h };
        l.textBox = { x0, y, tw, h };
        y += h + (e.kind == Entry::Kind::Heading ? 2.0f : kLegendRowGap);
        if (out != nullptr)
            out->push_back (std::move (l));
    }
    return y - kLegendRowGap + kLegendPad;
}

void SlotLegend::relayout()
{
    lines.clear();
    if (getWidth() > 0)
        layoutLines (getWidth(), &lines);
}

int SlotLegend::heightFor (int width) const
{
    return entries.empty() ? 0 : static_cast<int> (std::ceil (layoutLines (juce::jmax (width, 1), nullptr)));
}

void SlotLegend::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::field());
    g.fillRoundedRectangle (r, theme().radiusControl);
    g.setColour (col::line());
    g.drawRoundedRectangle (r, theme().radiusControl, theme().borderWidth);
    const auto bold = uiFont (12.0f, true);
    for (const auto& l : lines)
    {
        const auto& e = entries[static_cast<size_t> (l.entry)];
        if (e.kind == Entry::Kind::Input || e.kind == Entry::Kind::Output)
        {
            g.setColour (e.insert.isNotEmpty() ? col::accent() : e.kind == Entry::Kind::Output ? col::text() : col::dim());
            g.setFont (bold);
            g.drawFittedText (e.name, l.nameBox.toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
        }
        l.layout.draw (g, l.textBox);
    }
}

int SlotLegend::hitEntry (juce::Point<int> p) const
{
    for (const auto& l : lines)
        if (entries[static_cast<size_t> (l.entry)].insert.isNotEmpty() && l.nameBox.expanded (2.0f, 1.0f).contains (p.toFloat()))
            return l.entry;
    return -1;
}

void SlotLegend::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (hitEntry (e.getPosition()) >= 0 ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void SlotLegend::mouseDown (const juce::MouseEvent& e)
{
    const int i = hitEntry (e.getPosition());
    if (i >= 0 && onInsert)
        onInsert (entries[static_cast<size_t> (i)].insert);
}

bool SlotLegend::clickName (const juce::String& insertText)
{
    if (insertText.isEmpty() || ! onInsert)
        return false;
    for (const auto& e : entries)
        if (e.insert == insertText)
        {
            onInsert (insertText);
            return true;
        }
    return false;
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
    formula.extendMenu = [this] (juce::PopupMenu& m, int at) { addNumberItems (m, at); };
    formula.menuAction = [this] (int, int at)
    {
        proc.beginEdit();  // takes over a project state that waits from a thread of the host, before the check
        if (proc.session().patchRevision() == menuPatch)  // the host may have changed the preset under the open menu
            turnNumberIntoKnob (at);
        proc.endEdit();
    };
    role.onChange = [this]
    {
        if (! refreshing)
            run (sqn::SetRole { id_, static_cast<sqn::Role> (role.getSelectedId() - 1) });
    };

    name.setInputRestrictions (sqn::kMaxSlotNameChars);
    auto commitName = [this]
    {
        if (! refreshing && ! otherSound())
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
    help.onClick = [this] { if (hasError || warned) showHelp (shownError); };
    update.onClick = [this] { updateBlock(); };
    addChildComponent (updateLabel);
    addChildComponent (update);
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
            case StatusDot::State::Warn:
                if (warned)
                    showStatus (tr (Text::slot_status_warn_block, { { "n", n }, { "message", msg (shownError) }, { "code", juce::String (shownError.code) } }), &shownError);
                else
                    showStatus (tr (Text::slot_status_warn_dangling, { { "n", n } }), nullptr);
                break;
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

    legendToggle.setClickingTogglesState (true);
    addAndMakeVisible (lock);
    lock.onClick = [this] { proc.dice().setSlotsLocked ({ id_ }, lock.state() != LockButton::State::Locked); };
    legendToggle.onClick = [this]
    {
        setLegendShown (legendToggle.getToggleState());
        if (onLegendToggled)
            onLegendToggled (id_, legendOn);
    };
    legendView.onInsert = [this] (const juce::String& t)
    {
        formula.grabKeyboardFocus();
        formula.insertTextAtCaret (t);  // like typing: the text-change callback commits it after the pause, one undo step
    };
    legendView.setVisible (false);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &index, &dot, &power, &role, &name, &legendToggle, &up, &down, &remove, &formula, &curves, &legendView,
                                                                        &pitchLabel, &pitch, &osLabel, &oversample, &adaa, &errorLabel, &help })
        addAndMakeVisible (c);
    legendView.setVisible (false);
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
    legendToggle.setButtonText (tr (Text::slot_legend_button));
    legendToggle.setTooltip (tr (Text::slot_legend_tooltip));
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
    update.setButtonText (tr (Text::lib_update));
    update.setTooltip (tr (Text::lib_update_tooltip));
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
    styleLabel (errorLabel, 13.0f, warned ? col::warn() : col::error());
    styleLabel (updateLabel, 13.0f, col::warn());
    name.applyFontToAllText (uiFont (14.0f), true);
    name.setTextToShowWhenEmpty (tr (Text::slot_name_placeholder), col::dim());  // setting the colour again needs the text
    formula.setColour (juce::TextEditor::outlineColourId, hasError ? col::error() : col::line());
    legendToggle.setColour (juce::TextButton::buttonOnColourId, col::accent());
    legendToggle.setColour (juce::TextButton::textColourOnId, col::onAccent());
}
void SlotRow::run (const sqn::Command& c)
{
    const auto r = proc.execute (c);
    if (! r.ok)
        reportError (r);
}

bool SlotRow::otherSound() const { return proc.session().patchRevision() != shownPatch; }

namespace
{
// The number at a character of the field, if the field shows the formula of the document (nothing typed is waiting).
int numberOfField (const sqn::Document& d, sqn::SlotId slot, const juce::String& field, int at)
{
    const int i = d.slotIndex (slot);
    if (i < 0 || d.slots[static_cast<size_t> (i)].formula != field.toStdString())
        return -1;
    return sqn::numberAt (d.slots[static_cast<size_t> (i)].formula, static_cast<size_t> (field.substring (0, at).getNumBytesAsUTF8()));
}
juce::String knobName (const sqn::Document& d, int knob) { return controlTitle (d, { sqn::ParamKind::Knob, knob }); }
juce::String whyNot (const sqn::Document& d, const sqn::NumberKnobPlan& p)
{
    using I = sqn::NumberKnobIssue;
    switch (p.issue)
    {
        case I::AlreadyKnob: return tr (Text::number_why_already, { { "knob", knobName (d, p.knob) } });
        case I::Calculation: return tr (Text::number_why_calculation);
        case I::MorphShape: return tr (Text::number_why_morph);
        case I::TooExpensive: return tr (Text::number_why_expensive);
        case I::TooLarge: return tr (Text::number_why_large);
        case I::NoFreeKnob: return tr (Text::number_why_no_knob);
        case I::FormulaError: return tr (Text::number_why_formula);
        case I::None:
        case I::NoNumber: break;
    }
    return {};
}
}

void SlotRow::addNumberItems (juce::PopupMenu& m, int at)
{
    flush();  // typed text counts: the menu speaks about the formula as it is now
    menuPatch = proc.session().patchRevision();
    const auto& d = proc.session().document();
    const int number = numberOfField (d, id_, formula.getText(), at);
    if (number < 0)
        return;
    const auto plan = sqn::planNumberKnob (d, id_, number);
    const auto text = juce::String (plan.number);
    // No free knob and a formula with an error can be put right by the person: the entry stays on and says it when chosen.
    const bool on = plan.issue == sqn::NumberKnobIssue::None || plan.issue == sqn::NumberKnobIssue::NoFreeKnob || plan.issue == sqn::NumberKnobIssue::FormulaError;
    m.addItem (FormulaEditor::kTurnItem, tr (on ? Text::number_turn : Text::number_off, { { "number", text } }), on);
    if (! on)
        m.addItem (FormulaEditor::kTurnItem + 1, whyNot (d, plan), false);
}

void SlotRow::turnNumberIntoKnob (int at)
{
    flush();
    const auto& d = proc.session().document();
    const int number = numberOfField (d, id_, formula.getText(), at);
    if (number < 0)
        return;
    const auto plan = sqn::planNumberKnob (d, id_, number);
    if (plan.issue != sqn::NumberKnobIssue::None)
    {
        if (showStatus)
            showStatus (whyNot (d, plan).trim(), nullptr);
        return;
    }
    proc.beginEdit();
    const auto r = proc.execute (*plan.command);  // formula and knob: one undo step
    proc.endEdit();
    if (! r.ok)
    {
        reportError (r);
        return;
    }
    if (showStatus)
    {
        const int i = proc.session().document().slotIndex (id_);
        const int factor = i >= 0 ? proc.session().document().slots[static_cast<size_t> (i)].oversample : 0;
        showStatus (plan.pinnedOversampling ? tr (Text::number_done_pinned, { { "number", juce::String (plan.number) }, { "knob", knobName (proc.session().document(), plan.knob) },
                                                                              { "factor", factor == 1 ? tr (Text::slot_os_off) : juce::String (factor) + juce::String::fromUTF8 ("×") } })
                                            : tr (Text::number_done, { { "number", juce::String (plan.number) }, { "knob", knobName (proc.session().document(), plan.knob) } }),
                    nullptr);
    }
}

void SlotRow::flush()
{
    stopTimer();
    if (! pending)
        return;
    pending = false;
    const auto& d = proc.session().document();
    const int idx = d.slotIndex (id_);
    if (otherSound() || idx < 0 || d.slots[static_cast<size_t> (idx)].formula == formula.getText().toStdString())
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
    const bool replaced = otherSound();
    if (replaced)
    {
        shownPatch = proc.session().patchRevision();
        pending = false;
        stopTimer();
        typedAt = -1.0e9;
    }

    index.setText ("s" + juce::String (idx + 1), juce::dontSendNotification);
    role.setSelectedId (static_cast<int> (s.role) + 1, juce::dontSendNotification);
    if (replaced || ! name.hasKeyboardFocus (true))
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
    showSlotLock (lock, d, id_);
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
    // A warning of the slot (SQN-P044: a block makes it compute at the fast rate) takes the line while there is no error.
    warned = false;
    if (! hasError && ! heldBack)
        for (const auto& sp : proc.session().status().warnings)
            if (sp.slot == id_ && ! sp.errors.empty())
            {
                shownError = sp.errors[0];
                warned = true;
                text = msg (shownError) + " (" + juce::String (shownError.code) + ")";
                break;
            }
    errorLabel.setColour (juce::Label::textColourId, warned ? col::warn() : col::error());
    errorLabel.setText (text, juce::dontSendNotification);
    errorLabel.setTooltip (text);  // the whole message where the line is too short for it
    updateBlockHint();
    {
        // The mark: error (revealed), pending (an error is held back while typing), warning (a knob lost its number), else fine.
        bool dangling = false;
        for (sqn::ConstId cid : proc.session().status().danglingBindings)
            for (const auto& b : d.bindings)
                dangling = dangling || (b.id == cid && b.slot == id_);
        const auto state = hasError ? StatusDot::State::Error : heldBack ? StatusDot::State::Pending : dangling || warned ? StatusDot::State::Warn : StatusDot::State::Ok;
        dot.setState (state);
        const auto stateText = state == StatusDot::State::Error ? Text::slot_state_error : state == StatusDot::State::Warn ? (warned ? Text::slot_state_note : Text::slot_state_warn)
                             : state == StatusDot::State::Pending ? Text::slot_state_pending : Text::slot_state_ok;
        dot.setTooltip (tr (Text::slot_status_tooltip, { { "n", juce::String (idx + 1) }, { "state", tr (stateText) } }));
    }
    help.setVisible (hasError || warned);
    formula.setErrorRange (range);
    formula.setColour (juce::TextEditor::outlineColourId, hasError ? col::error() : heldBack ? col::dim() : col::line());
    formula.repaint();
    updateLegend();
}

namespace
{
// The key of a role in the reference catalog (kRoleOutputs, the "roles" column of kReferenceCatalog).
const char* roleKey (sqn::Role r)
{
    switch (r)
    {
        case sqn::Role::Osc: return "Osc";
        case sqn::Role::Pitch: return "Pitch";
        case sqn::Role::Amp: return "Amp";
        case sqn::Role::Filter: return "Filter";
        case sqn::Role::Shaper: return "Shaper";
        case sqn::Role::Gate: return "Gate";
        case sqn::Role::NoteIndex: return "NoteIndex";
    }
    return "";
}

bool roleReads (const char* roles, const char* key)  // "all" or "Osc|Pitch|..."
{
    if (std::strcmp (roles, "all") == 0)
        return true;
    const juce::String list = juce::String ("|") + roles + "|";
    return list.contains (juce::String ("|") + key + "|");
}

// Catalog texts are Markdown-light (`code`): the legend shows them plain.
juce::String plainText (const char* utf8) { return juce::String::fromUTF8 (utf8).replace ("`", ""); }
}

// The legend of the slot, for its current role: the inputs the catalog allows in the role, the earlier slots, the output of the role.
void SlotRow::updateLegend()
{
    if (! legendOn)
        return;
    const auto& d = proc.session().document();
    const int idx = d.slotIndex (id_);
    if (idx < 0)
        return;
    const auto& slot = d.slots[static_cast<size_t> (idx)];
    const char* key = roleKey (slot.role);
    const bool de = lang() == sqn::Lang::De;
    using E = SlotLegend::Entry;
    std::vector<E> out;
    out.push_back ({ E::Kind::Heading, {}, {}, tr (Text::legend_inputs), {} });
    for (const auto& r : sqn::kReferenceCatalog)
    {
        if (std::strcmp (r.kind, "input") != 0 || ! roleReads (r.roles, key))
            continue;
        const juce::String refName = r.name;
        const auto text = plainText (de ? r.shortDe : r.shortEn);
        const auto unit = plainText (de ? r.unitDe : r.unitEn);
        if (refName == "s")
        {
            for (int i = 0; i < idx; ++i)
            {
                const auto& from = d.slots[static_cast<size_t> (i)];
                const auto* ro = sqn::findRoleOutput (roleKey (from.role));
                const auto sName = "s" + juce::String (i + 1);
                out.push_back ({ E::Kind::Input, sName, sName,
                                 tr (Text::legend_slot_entry, { { "n", juce::String (i + 1) }, { "role", roleDisplayName (from.role) },
                                                                { "name", from.name.empty() ? juce::String() : juce::String::fromUTF8 (" \xe2\x80\x9e") + juce::String::fromUTF8 (from.name.c_str()) + juce::String::fromUTF8 ("\xe2\x80\x9c") },
                                                                { "unit", ro != nullptr ? plainText (de ? ro->unitDe : ro->unitEn) : juce::String() } }),
                                 {} });
            }
            if (idx == 0)
                out.push_back ({ E::Kind::Input, juce::String::fromUTF8 ("s1 \xe2\x80\xa6"), {}, tr (Text::legend_slots_none_first), {} });
        }
        else if (refName == "morph")
        {
            for (int k = 1; k <= sqn::kNumMorphs; ++k)
                if (sqn::nodeReadableBySlot (d, sqn::CanvasKind::Morph, static_cast<uint32_t> (k), idx))
                    out.push_back ({ E::Kind::Input, "morph" + juce::String (k), "morph" + juce::String (k), text, unit });
        }
        else if (refName == "xy")
        {
            if (sqn::nodeReadableBySlot (d, sqn::CanvasKind::Xy, 1, idx))
                out.push_back ({ E::Kind::Input, "xy", "xy", text, unit });
        }
        else
        {
            out.push_back ({ E::Kind::Input, plainText (r.display), refName == "k" ? "k1" : refName == "m" ? "m1" : refName, text, unit });
        }
    }
    if (slot.role == sqn::Role::NoteIndex)
        out.push_back ({ E::Kind::Input, juce::String::fromUTF8 ("s1 \xe2\x80\xa6"), {}, tr (Text::legend_slots_none_note_index), {} });
    out.push_back ({ E::Kind::Heading, {}, {}, tr (Text::legend_output), {} });
    if (const auto* ro = sqn::findRoleOutput (key))
        out.push_back ({ E::Kind::Output, roleDisplayName (slot.role), {}, plainText (de ? ro->textDe : ro->textEn),
                         tr (Text::legend_output_head, { { "unit", plainText (de ? ro->unitDe : ro->unitEn) }, { "range", plainText (de ? ro->rangeDe : ro->rangeEn) } }) });
    out.push_back ({ E::Kind::Paragraph, {}, {}, tr (Text::legend_click_hint), {} });
    legendView.setEntries (std::move (out));
}

// The hint "the library has a newer version of this block" with its button. Never on its own: only the button changes the patch.
void SlotRow::updateBlockHint()
{
    const auto* newer = proc.blockLibrary().newerVersion (proc.session().document(), id_);
    const bool shown = newer != nullptr;
    newerBlock = shown ? newer->id : std::string();
    if (shown)
        updateLabel.setText (tr (Text::lib_update_hint, { { "name", juce::String::fromUTF8 (newer->name.in (lang()).c_str()) } }), juce::dontSendNotification);
    if (shown != updateLabel.isVisible())
    {
        updateLabel.setVisible (shown);
        update.setVisible (shown);
        resized();
    }
}

void SlotRow::updateBlock()
{
    flush();
    if (newerBlock.empty())
        return;
    const auto r = proc.blockLibrary().makeUpdateCommand (proc.session().document(), newerBlock);
    if (r.ok)
        run (r.command);
    else if (! r.errors.empty())
        showStatus (tr (Text::lib_update_failed, { { "message", msg (r.errors[0]) + " (" + juce::String (r.errors[0].code) + ")" } }), &r.errors[0]);
}

void SlotRow::setLegendShown (bool on)
{
    legendOn = on;
    legendToggle.setToggleState (on, juce::dontSendNotification);
    legendView.setVisible (on);
    updateLegend();
    resized();
}

int SlotRow::curveWidthFor (int contentWidth)
{
    return juce::jlimit (kCurveMinWidth, kCurveMaxWidth, contentWidth / 2);  // half the row: the envelope handles need room (Maxx, 22.12.2026)
}

int SlotRow::preferredHeight (int width) const
{
    return kHeight - (kBlockHeight - blockHeight()) - (28 - optionsHeight()) + (newerBlock.empty() ? 0 : kUpdateHeight) + (legendOn ? legendView.heightFor (width - 16) + 4 : 0);
}

void SlotRow::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    if (! newerBlock.empty())  // the newer-version hint sits at the bottom, everything above it stays where it is
    {
        auto line = r.removeFromBottom (kUpdateHeight);
        update.setBounds (line.removeFromRight (110).reduced (0, 2));
        line.removeFromRight (6);
        updateLabel.setBounds (line);
    }
    auto top = r.removeFromTop (26);
    index.setBounds (top.removeFromLeft (34));
    dot.setBounds (top.removeFromLeft (24));
    power.setBounds (top.removeFromLeft (26));  // 26 x 26: above the 18 pt minimum, also in the narrowest window
    top.removeFromLeft (4);
    {
        // In the narrowest row the role box gives the lock its room, so that the name field stays (48 points).
        const int rest = top.getWidth() - 8 - 100 - 36 - 30;  // gap, the three buttons, a compact legend toggle, the lock
        role.setBounds (top.removeFromLeft (juce::jlimit (110, 140, rest - 48)));
    }
    top.removeFromLeft (8);
    remove.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    down.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    up.setBounds (top.removeFromRight (28));
    top.removeFromRight (8);
    {
        // The name field keeps at least 120 points: in a narrow row the toggle shrinks to an "i" (its tooltip says what it is).
        const auto full = tr (Text::slot_legend_button);
        const int fullW = juce::jlimit (60, 90, juce::roundToInt (textWidth (uiFont (13.0f), full)) + 24);
        const bool compact = top.getWidth() - fullW - 8 < 120;
        legendToggle.setButtonText (compact ? juce::String ("i") : full);
        legendToggle.setBounds (top.removeFromRight (compact ? 28 : fullW));
        top.removeFromRight (8);
    }
    lock.setBounds (top.removeFromRight (24));
    top.removeFromRight (6);
    name.setBounds (top);
    r.removeFromTop (4);
    auto block = r.removeFromTop (blockHeight());  // the formula and, to its right, the curve of the slot
    curves.setBounds (block.removeFromRight (curveWidthFor (r.getWidth())));
    block.removeFromRight (6);
    formula.setBounds (block);
    r.removeFromTop (4);
    if (legendOn)
    {
        legendView.setBounds (r.removeFromTop (legendView.heightFor (r.getWidth())));
        r.removeFromTop (4);
    }
    auto opts = r.removeFromTop (juce::jmax (0, optionsHeight() - 4));
    auto oscOpts = opts;  // an Osc and a Shaper never show both, so each starts at the left: in a narrow row ADAA was cut off
    pitchLabel.setBounds (oscOpts.removeFromLeft (90));
    pitch.setBounds (oscOpts.removeFromLeft (180));
    osLabel.setBounds (opts.removeFromLeft (100));
    oversample.setBounds (opts.removeFromLeft (130));
    opts.removeFromLeft (10);
    adaa.setBounds (opts.removeFromLeft (80));
    r.removeFromTop (juce::jmin (4, optionsHeight()));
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
    legendsDefault = UserSettings::get ("slot_legends", "0") == "1";
    applyTexts();
    buttons.library.onClick = [this] { if (onLibrary) onLibrary(); };
    buttons.add.onClick = [this]
    {
        flush();
        const auto s = newSlot (proc.session().document());
        const auto res = proc.execute (sqn::AddSlot { 0, -1, s });
        if (! res.ok)
            reportError (res);
        else if (onSlotAdded)
            onSlotAdded();
    };
}

sqn::SlotDoc SlotList::newSlot (const sqn::Document& d)
{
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
    return s;
}

void SlotList::setAssist (FormulaAssist* a)
{
    assist = a;
    for (auto* r : rows)
        r->formulaField().assist = a;
}

void SlotList::applyTexts()
{
    buttons.add.setButtonText (tr (Text::slots_add));
    buttons.add.setTooltip (tr (Text::slots_add_tooltip));
    buttons.library.setButtonText (tr (Text::lib_button));
    buttons.library.setTooltip (tr (Text::lib_button_tooltip));
}

void SlotList::retext()
{
    applyTexts();
    for (auto* r : rows)
        r->retext();
}

std::unique_ptr<SlotRow> SlotList::makeGuest (sqn::SlotId id)
{
    auto row = std::make_unique<SlotRow> (proc, curveSource, id, reportError, showHelp, shortcut, showStatus);
    row->formulaField().assist = assist;
    row->setCompact();
    row->setLegendShown (legendFor (id));
    row->onLegendToggled = [this] (sqn::SlotId slot, bool on)  // the list shows the same
    {
        legendChoice[slot] = on;
        for (auto* r : rows)
            if (r->id() == slot)
                r->setLegendShown (on);
        if (onHeightChanged)
            onHeightChanged();
    };
    guest = row.get();
    return row;
}

void SlotList::flush()
{
    if (guest != nullptr)
        guest->flush();
    for (auto* r : rows)
        r->flush();
}

int SlotList::preferredHeight() const { return preferredHeight (getWidth()); }

int SlotList::preferredHeight (int width) const
{
    int h = 8;  // room below the last slot
    for (auto* r : rows)
        h += r->preferredHeight (width);
    return h;
}

bool SlotList::legendFor (sqn::SlotId id) const
{
    const auto it = legendChoice.find (id);
    return it != legendChoice.end() ? it->second : legendsDefault;
}

void SlotList::setLegendDefault (bool on)
{
    legendsDefault = on;
    legendChoice.clear();  // the default is for all slots again
    for (auto* r : rows)
        r->setLegendShown (on);
    if (onHeightChanged)
        onHeightChanged();
    else
        resized();
}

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
            rows.getLast()->onLegendToggled = [this] (sqn::SlotId id, bool on)
            {
                legendChoice[id] = on;
                if (onHeightChanged)
                    onHeightChanged();
                else
                    resized();
            };
            rows.getLast()->setLegendShown (legendFor (s.id));
        }
    }
    curveSource.update (d);  // compiles only when a formula, role or node changed, not for a knob move
    for (auto* r : rows)
        r->refresh();
    buttons.add.setEnabled (d.slots.size() < static_cast<size_t> (sqn::kNumSlots));
    resized();
}

void SlotList::resized()
{
    int y = 0;
    for (auto* r : rows)
    {
        const int h = r->preferredHeight (getWidth());
        r->setBounds (0, y, getWidth(), h);
        y += h;
    }
}
}
