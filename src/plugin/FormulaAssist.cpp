#include "FormulaAssist.h"

#include <cstring>

namespace ui
{
namespace
{
// Characters before byte offset `byteEnd` of UTF-8 text (continuation bytes do not count).
int charIndexOfByte (const std::string& s, size_t byteEnd)
{
    int n = 0;
    for (size_t i = 0; i < byteEnd && i < s.size(); ++i)
        if ((static_cast<unsigned char> (s[i]) & 0xC0) != 0x80)
            ++n;
    return n;
}

size_t byteOfChar (const juce::String& t, int charIndex) { return static_cast<size_t> (t.substring (0, charIndex).getNumBytesAsUTF8()); }

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str(), static_cast<int> (s.size())); }
}

// ------------------------------------------------------------------------------------------------ CompletionPopup

CompletionPopup::CompletionPopup()
{
    setMouseClickGrabsKeyboardFocus (false);  // the formula field keeps the focus: every key still goes to it
    setWantsKeyboardFocus (false);
    setVisible (false);
}

void CompletionPopup::setItems (std::vector<sqn::Completion> v, int selected)
{
    items = std::move (v);
    first = 0;
    select (selected);
    repaint();
}

void CompletionPopup::select (int i)
{
    if (items.empty())
        return;
    sel = juce::jlimit (0, count() - 1, i);
    if (sel < first)
        first = sel;
    if (sel >= first + kMaxRows)
        first = sel - kMaxRows + 1;
    first = juce::jlimit (0, juce::jmax (0, count() - kMaxRows), first);
    repaint();
}

juce::Rectangle<int> CompletionPopup::rowBounds (int row) const
{
    return { 1, 1 + (row - first) * kRowHeight, getWidth() - 2, kRowHeight };
}

int CompletionPopup::rowAt (juce::Point<int> p) const
{
    const int r = first + (p.y - 1) / kRowHeight;
    return p.y >= 1 && r < count() && r < first + kMaxRows ? r : -1;
}

void CompletionPopup::paint (juce::Graphics& g)
{
    const float radius = theme().radiusControl;
    g.setColour (col::raised());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), radius);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), radius, theme().borderWidth);
    for (int i = first; i < juce::jmin (count(), first + kMaxRows); ++i)
    {
        const auto r = rowBounds (i);
        const bool on = i == sel;
        if (on)
        {
            g.setColour (col::accent().withAlpha (0.28f));
            g.fillRoundedRectangle (r.toFloat().reduced (2.0f, 1.0f), radius);
        }
        const auto& c = items[static_cast<size_t> (i)];
        auto inner = r.reduced (8, 0);
        g.setFont (mono (13.0f, on));
        g.setColour (col::syntax (c.kind));
        const auto nameArea = inner.removeFromLeft (kNameWidth);
        g.drawText (utf8 (c.name), nameArea, juce::Justification::centredLeft, true);
        g.setFont (uiFont (12.0f));
        g.setColour (on ? col::text() : col::dim());
        g.drawText (utf8 (c.shortText), inner, juce::Justification::centredLeft, true);
    }
    if (count() > kMaxRows)  // there is more: a thin bar at the right edge
    {
        const float h = static_cast<float> (visibleRows() * kRowHeight);
        const float total = static_cast<float> (count());
        g.setColour (col::dim().withAlpha (0.6f));
        g.fillRoundedRectangle (static_cast<float> (getWidth() - 5), 1.0f + h * static_cast<float> (first) / total, 3.0f, h * static_cast<float> (kMaxRows) / total, 1.5f);
    }
}

void CompletionPopup::mouseMove (const juce::MouseEvent& e)
{
    const int r = rowAt (e.getPosition());
    if (r >= 0 && r != sel)
        select (r);
}

void CompletionPopup::mouseDown (const juce::MouseEvent& e)
{
    const int r = rowAt (e.getPosition());
    if (r >= 0 && onPick)
        onPick (r);
}

void CompletionPopup::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    if (count() <= kMaxRows)
        return;
    first = juce::jlimit (0, count() - kMaxRows, first + (w.deltaY > 0 ? -1 : 1));
    repaint();
}

// ------------------------------------------------------------------------------------------------ HintBar

HintBar::HintBar()
{
    setInterceptsMouseClicks (false, false);
    setVisible (false);
}

void HintBar::setHint (const sqn::ArgumentHint& h)
{
    hint = h;
    repaint();
}

juce::String HintBar::argText() const
{
    return hint.argBegin >= 0 ? utf8 (hint.sig.substr (static_cast<size_t> (hint.argBegin), static_cast<size_t> (hint.argEnd - hint.argBegin))) : juce::String();
}

namespace
{
float textWidthOf (const juce::Font& f, const juce::String& t)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, t, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}
}

int HintBar::preferredWidth() const { return static_cast<int> (textWidthOf (mono (13.0f, true), sigText())) + 20; }

void HintBar::paint (juce::Graphics& g)
{
    const float radius = theme().radiusControl;
    g.setColour (col::raised());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), radius);
    g.setColour (col::line());
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), radius, theme().borderWidth);
    const auto sig = sigText();
    const int b = hint.argBegin < 0 ? sig.length() : charIndexOfByte (hint.sig, static_cast<size_t> (hint.argBegin));
    const int e = hint.argBegin < 0 ? sig.length() : charIndexOfByte (hint.sig, static_cast<size_t> (hint.argEnd));
    const auto normal = mono (13.0f), bold = mono (13.0f, true);
    const juce::String pre = sig.substring (0, b), arg = sig.substring (b, e), post = sig.substring (e);
    float x = 10.0f;
    const float y = static_cast<float> (getHeight()) * 0.5f + normal.getAscent() * 0.5f - normal.getDescent() * 0.5f;
    g.setFont (normal);
    g.setColour (col::dim());
    g.drawSingleLineText (pre, static_cast<int> (x), static_cast<int> (y));
    x += textWidthOf (normal, pre);
    g.setFont (bold);
    g.setColour (col::accent());
    g.drawSingleLineText (arg, static_cast<int> (x), static_cast<int> (y));
    x += textWidthOf (bold, arg);
    g.setFont (normal);
    g.setColour (col::dim());
    g.drawSingleLineText (post, static_cast<int> (x), static_cast<int> (y));
}

// ------------------------------------------------------------------------------------------------ FormulaAssist

FormulaAssist::FormulaAssist (juce::Component& h) : host (h)
{
    host.addChildComponent (popup);
    host.addChildComponent (hintBar);
    popup.onPick = [this] (int i)
    {
        popup.select (i);
        acceptSelected();
    };
}

FormulaAssist::~FormulaAssist()
{
    stopTimer();
    host.removeChildComponent (&popup);
    host.removeChildComponent (&hintBar);
}

FormulaEditor* FormulaAssist::activeField() const
{
    if (auto* f = active.getComponent())
        return f;
    return fallbackField ? fallbackField() : nullptr;
}

void FormulaAssist::hoverParam (FormulaEditor& f, std::optional<sqn::ParamRef> p)
{
    const auto before = hoveredParam();
    hoverField = &f;
    hovered = p;
    const bool same = before.has_value() == p.has_value() && (! p || (before->kind == p->kind && before->index == p->index));
    if (! same && onHoverParam)
        onHoverParam();
}

void FormulaAssist::hide()
{
    popup.setVisible (false);
    hintBar.setVisible (false);
    stopTimer();
}

void FormulaAssist::fieldFocusGained (FormulaEditor& f)
{
    if (active != &f)
    {
        active = &f;
        if (onActiveChanged)
            onActiveChanged();
    }
}

void FormulaAssist::fieldFocusLost (FormulaEditor&) { hide(); }

bool FormulaAssist::openHelpFor (FormulaEditor&, const std::string& page) { return ! page.empty() && openHelpPage && openHelpPage (page); }

void FormulaAssist::timerCallback()
{
    if (auto* f = active.getComponent())
        update (*f);  // follows scrolling and changes made from outside (undo); hides when nothing is left to show
    else
        hide();
}

void FormulaAssist::place (juce::Component& c, juce::Rectangle<int> caret, int w, int h)
{
    const auto bounds = host.getLocalBounds().reduced (4);
    w = juce::jmin (w, bounds.getWidth());
    int x = juce::jlimit (bounds.getX(), juce::jmax (bounds.getX(), bounds.getRight() - w), caret.getX());
    int y = &c == &popup ? caret.getBottom() + 2 : caret.getY() - h - 2;  // the list below the line, the hint above it
    if (&c == &popup && y + h > bounds.getBottom())
        y = caret.getY() - h - 2;
    if (&c == &hintBar && y < bounds.getY())
        y = caret.getBottom() + 2;
    y = juce::jlimit (bounds.getY(), juce::jmax (bounds.getY(), bounds.getBottom() - h), y);
    c.setBounds (x, y, w, h);
    c.toFront (false);
}

void FormulaAssist::update (FormulaEditor& f)
{
    if (active != &f)
    {
        active = &f;
        if (onActiveChanged)
            onActiveChanged();
    }
    const auto full = f.getText();
    const std::string text = full.toStdString();
    const size_t caretByte = byteOfChar (full, f.getCaretPosition());
    const auto info = f.slotInfo ? f.slotInfo() : FormulaEditor::SlotInfo {};

    // Where the caret is, in the window; nothing is shown while it is scrolled out of sight.
    auto caret = host.getLocalArea (&f, f.getCaretRectangle());
    bool inView = f.isVisible();
    if (auto* vp = f.findParentComponentOfClass<juce::Viewport>())
        if (auto* viewed = vp->getViewedComponent())
            inView = inView && vp->getViewArea().intersects (viewed->getLocalArea (&f, f.getCaretRectangle()));
    if (! inView)
    {
        hide();
        return;
    }

    if (dismissed && text != dismissedText)
        dismissed = false;
    bool showPopup = false;
    if (! dismissed && f.getHighlightedRegion().getLength() == 0)
    {
        list = sqn::completions (text, caretByte, info.role, info.index, lang(), blockLibrary(), documentNow());
        showPopup = ! list.items.empty();
    }
    if (showPopup)
    {
        int keep = 0;
        if (popup.isVisible() && popup.count() > 0)
            for (size_t i = 0; i < list.items.size(); ++i)
                if (list.items[i].name == popup.item (popup.selected()).name)
                    keep = static_cast<int> (i);
        popup.setItems (list.items, keep);
        place (popup, caret, juce::jmin (460, host.getWidth() - 16), 2 + popup.visibleRows() * CompletionPopup::kRowHeight);
        popup.setVisible (true);
    }
    else
        popup.setVisible (false);

    const auto h = showPopup ? std::nullopt : sqn::argumentHint (text, caretByte, blockLibrary(), lang());
    if (h)
    {
        hintBar.setHint (*h);
        place (hintBar, caret, hintBar.preferredWidth(), HintBar::kHeight);
        hintBar.setVisible (true);
    }
    else
        hintBar.setVisible (false);

    if (popup.isVisible() || hintBar.isVisible())
        startTimer (200);
    else
        stopTimer();
}

bool FormulaAssist::handleKey (FormulaEditor& f, const juce::KeyPress& k)
{
    const auto full = f.getText();
    if (k == juce::KeyPress (juce::KeyPress::F1Key))
    {
        const auto page = sqn::helpPageAtCaret (full.toStdString(), byteOfChar (full, f.getCaretPosition()), blockLibrary());
        return openHelpFor (f, page);
    }
    if (! popup.isVisible() || popup.count() == 0)
        return false;
    if (k == juce::KeyPress (juce::KeyPress::escapeKey))
    {
        dismissed = true;
        dismissedText = full.toStdString();
        update (f);
        return true;
    }
    if (k.getModifiers().isAnyModifierKeyDown())
        return false;
    const int code = k.getKeyCode();
    if (code == juce::KeyPress::downKey || code == juce::KeyPress::upKey)
    {
        const int n = popup.count();
        popup.select ((popup.selected() + (code == juce::KeyPress::downKey ? 1 : n - 1)) % n);
        return true;
    }
    if (code == juce::KeyPress::pageDownKey || code == juce::KeyPress::pageUpKey)
    {
        popup.select (popup.selected() + (code == juce::KeyPress::pageDownKey ? 1 : -1) * CompletionPopup::kMaxRows);
        return true;
    }
    if (code == juce::KeyPress::tabKey || code == juce::KeyPress::returnKey)
    {
        acceptSelected();
        return true;
    }
    return false;
}

void FormulaAssist::acceptSelected()
{
    auto* f = active.getComponent();
    if (f == nullptr || ! popup.isVisible() || popup.count() == 0)
        return;
    const std::string text = f->getText().toStdString();
    const auto edit = sqn::applyCompletion (text, list, list.items[static_cast<size_t> (popup.selected())]);
    // Only the word is replaced (not the whole text): one small edit, the rest of the field is left alone.
    const size_t b = static_cast<size_t> (list.wordBegin), oldEnd = static_cast<size_t> (list.wordEnd);
    const size_t tail = text.size() - oldEnd;
    const std::string replacement = edit.text.substr (b, edit.text.size() - b - tail);
    const int total = charIndexOfByte (edit.text, edit.text.size());
    dismissed = true;  // the choice is made: the new text does not open the list again
    dismissedText = edit.text;
    f->replaceRange ({ charIndexOfByte (text, b), charIndexOfByte (text, oldEnd) }, utf8 (replacement), total - charIndexOfByte (edit.text, edit.caret));
}

bool FormulaAssist::insertFromPanel (const sqn::ReferenceInfo& r)
{
    auto* f = activeField();
    if (f == nullptr)
        return false;
    if (active != f)
    {
        active = f;
        if (onActiveChanged)
            onActiveChanged();
    }
    const auto ins = sqn::panelInsertion (r);
    f->grabKeyboardFocus();
    f->replaceRange (f->getHighlightedRegion(), utf8 (ins.text), ins.caretFromEnd);
    return true;
}

// ------------------------------------------------------------------------------------------------ FunctionPanel

class FunctionPanel::List : public juce::Component, public juce::TooltipClient
{
public:
    explicit List (FunctionPanel& o) : owner (o)
    {
        setWantsKeyboardFocus (true);        // reachable with Tab; a mouse click keeps the focus in the formula field
        setMouseClickGrabsKeyboardFocus (false);
        setTitle (tr (Text::functions_list_name));
    }
    static constexpr int kHeaderHeight = 26, kEntryHeight = 42;
    std::vector<RowInfo> rows;
    int hover = -1, current = -1;

    int rowTop (int i) const
    {
        int y = 0;
        for (int k = 0; k < i; ++k)
            y += rows[static_cast<size_t> (k)].header ? kHeaderHeight : kEntryHeight;
        return y;
    }
    int rowHeight (int i) const { return rows[static_cast<size_t> (i)].header ? kHeaderHeight : kEntryHeight; }
    int totalHeight() const { return rowTop (static_cast<int> (rows.size())); }
    int rowAt (int y) const
    {
        int top = 0;
        for (int i = 0; i < static_cast<int> (rows.size()); ++i)
        {
            if (y >= top && y < top + rowHeight (i))
                return i;
            top += rowHeight (i);
        }
        return -1;
    }
    void setRows (std::vector<RowInfo> r)
    {
        rows = std::move (r);
        hover = current = -1;
        setSize (getWidth(), totalHeight());
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        const auto clip = g.getClipBounds();
        int y = 0;
        for (int i = 0; i < static_cast<int> (rows.size()); ++i)
        {
            const auto& row = rows[static_cast<size_t> (i)];
            const int h = rowHeight (i);
            if (y + h >= clip.getY() && y <= clip.getBottom())
            {
                auto r = juce::Rectangle<int> (0, y, getWidth(), h);
                if (row.header)
                {
                    g.setFont (uiFont (12.0f, true));
                    g.setColour (row.enabled ? col::accent() : col::dim());
                    g.drawText (row.title, r.reduced (6, 0).withTrimmedTop (6), juce::Justification::centredLeft, true);
                    g.setColour (col::line());
                    g.fillRect (r.getX() + 6, r.getBottom() - 1, r.getWidth() - 12, 1);
                }
                else
                {
                    const float alpha = row.enabled ? 1.0f : 0.5f;
                    if (i == hover && row.enabled)
                    {
                        g.setColour (col::raised());
                        g.fillRoundedRectangle (r.toFloat().reduced (2.0f, 1.0f), theme().radiusControl);
                    }
                    if (i == current && hasKeyboardFocus (false))
                    {
                        g.setColour (col::accent());
                        g.drawRoundedRectangle (r.toFloat().reduced (2.0f, 1.0f), theme().radiusControl, theme().borderWidth);
                    }
                    auto inner = r.reduced (8, 3);
                    g.setFont (mono (13.0f));
                    g.setColour (col::syntax (row.ref != nullptr ? kindOf (*row.ref) : sqn::SyntaxKind::Plain).withMultipliedAlpha (alpha));
                    g.drawText (row.title, inner.removeFromTop (18), juce::Justification::centredLeft, true);
                    g.setFont (uiFont (12.0f));
                    g.setColour (col::dim().withMultipliedAlpha (row.enabled ? 1.0f : 0.9f));
                    g.drawText (row.detail, inner, juce::Justification::centredLeft, true);
                }
            }
            y += h;
        }
    }
    static sqn::SyntaxKind kindOf (const sqn::ReferenceInfo& r)
    {
        const juce::String k (r.kind);
        if (k == "function") return sqn::SyntaxKind::Function;
        if (k == "stateful") return sqn::SyntaxKind::Stateful;
        if (k == "constant") return sqn::SyntaxKind::Constant;
        return juce::String (r.name) == "k" || juce::String (r.name) == "m" ? sqn::SyntaxKind::Knob : sqn::SyntaxKind::Input;
    }
    void mouseMove (const juce::MouseEvent& e) override { setHover (rowAt (e.y)); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const int i = rowAt (e.y);
        if (i >= 0)
        {
            current = i;
            owner.clickRow (i);
        }
    }
    bool keyPressed (const juce::KeyPress& k) override
    {
        auto step = [this] (int dir)
        {
            int i = current;
            do
                i += dir;
            while (i >= 0 && i < static_cast<int> (rows.size()) && rows[static_cast<size_t> (i)].header);
            if (i >= 0 && i < static_cast<int> (rows.size()))
            {
                current = i;
                scrollIntoView();
                repaint();
            }
        };
        if (k == juce::KeyPress::downKey) { step (1); return true; }
        if (k == juce::KeyPress::upKey) { step (-1); return true; }
        if ((k == juce::KeyPress::returnKey || k == juce::KeyPress::spaceKey) && current >= 0)
        {
            owner.clickRow (current);
            return true;
        }
        return false;
    }
    void focusGained (FocusChangeType) override
    {
        if (current < 0)
            for (int i = 0; i < static_cast<int> (rows.size()); ++i)
                if (! rows[static_cast<size_t> (i)].header) { current = i; break; }
        repaint();
    }
    void focusLost (FocusChangeType) override { repaint(); }
    juce::String getTooltip() override { return owner.tooltipForRow (rowAt (getMouseXYRelative().y)); }

private:
    void setHover (int i)
    {
        if (i != hover)
        {
            hover = i;
            repaint();
        }
    }
    void scrollIntoView()
    {
        if (auto* vp = findParentComponentOfClass<juce::Viewport>())
        {
            const int top = rowTop (current), h = rowHeight (current);
            auto v = vp->getViewArea();
            if (top < v.getY())
                vp->setViewPosition (0, top);
            else if (top + h > v.getBottom())
                vp->setViewPosition (0, top + h - v.getHeight());
        }
    }
    FunctionPanel& owner;
};

FunctionPanel::FunctionPanel (FormulaAssist& a) : assist (a)
{
    list = std::make_unique<List> (*this);
    view.setViewedComponent (list.get(), false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (14);
    search.setMultiLine (false);
    search.setEscapeAndReturnKeysConsumed (false);
    search.onTextChange = [this] { refresh(); };
    search.onEscapeKey = [this] { search.setText ("", true); };
    roleLine.setMinimumHorizontalScale (1.0f);
    emptyLabel.setJustificationType (juce::Justification::centred);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &roleLine, &search, &view, &emptyLabel })
        addAndMakeVisible (c);
    lookAndFeelChanged();
    retext();
}

FunctionPanel::~FunctionPanel() = default;

void FunctionPanel::retext()
{
    search.setTextToShowWhenEmpty (tr (Text::functions_search_placeholder), col::dim());
    search.setTooltip (tr (Text::functions_search_tooltip));
    list->setTitle (tr (Text::functions_list_name));
    shownIndex = -2;  // force a rebuild with the new language
    refresh();
}

// Colours and fonts from the theme, again whenever it changes.
void FunctionPanel::lookAndFeelChanged()
{
    roleLine.setFont (uiFont (12.0f));
    roleLine.setColour (juce::Label::textColourId, col::dim());
    emptyLabel.setFont (uiFont (13.0f));
    emptyLabel.setColour (juce::Label::textColourId, col::dim());
    search.applyFontToAllText (uiFont (13.0f), true);
    search.setTextToShowWhenEmpty (tr (Text::functions_search_placeholder), col::dim());
}

void FunctionPanel::resized()
{
    auto r = getLocalBounds().reduced (4, 6);
    roleLine.setBounds (r.removeFromTop (20));
    r.removeFromTop (4);
    search.setBounds (r.removeFromTop (28));
    r.removeFromTop (6);
    view.setBounds (r);
    emptyLabel.setBounds (r.reduced (8, 20).withHeight (40));
    list->setSize (view.getMaximumVisibleWidth(), list->totalHeight());
}

int FunctionPanel::rowCount() const { return static_cast<int> (list->rows.size()); }
FunctionPanel::RowInfo FunctionPanel::rowInfo (int i) const { return list->rows[static_cast<size_t> (i)]; }
juce::Rectangle<int> FunctionPanel::rowBounds (int i) const { return { 0, list->rowTop (i), list->getWidth(), list->rowHeight (i) }; }
juce::Component& FunctionPanel::listComponent() { return *list; }

bool FunctionPanel::clickRow (int i)
{
    if (i < 0 || i >= rowCount())
        return false;
    const auto& row = list->rows[static_cast<size_t> (i)];
    if (row.header || ! row.enabled || row.ref == nullptr)
        return false;
    return assist.insertFromPanel (*row.ref);
}

juce::String FunctionPanel::tooltipForRow (int i) const
{
    if (i < 0 || i >= rowCount() || list->rows[static_cast<size_t> (i)].header)
        return {};
    const auto& row = list->rows[static_cast<size_t> (i)];
    const auto* r = row.ref;
    if (r == nullptr)
        return {};
    const bool de = lang() == sqn::Lang::De;
    auto s = juce::String::fromUTF8 (de ? r->sig : r->sigEn) + ": " + juce::String::fromUTF8 (de ? r->shortDe : r->shortEn);
    const juce::String unit = juce::String::fromUTF8 (de ? r->unitDe : r->unitEn);
    if (unit.isNotEmpty())
        s += "\n" + tr (Text::formula_hover_unit, { { "unit", unit } });
    s += "\n" + (row.enabled ? tr (Text::functions_row_tooltip) : row.detail);
    return s;
}

void FunctionPanel::refresh()
{
    auto* f = assist.activeField();
    const auto info = f != nullptr && f->slotInfo ? f->slotInfo() : FormulaEditor::SlotInfo {};
    const int index = f != nullptr ? info.index : -1;
    const bool de = lang() == sqn::Lang::De;
    const auto q = search.getText();
    if (index == shownIndex && info.role == shownRole && de == shownLangDe && q == shownQuery && list->rows.size() > 0)
        return;
    shownIndex = index;
    shownRole = info.role;
    shownLangDe = de;
    shownQuery = q;
    rebuild();
}

void FunctionPanel::rebuild()
{
    const auto role = shownRole;
    const bool haveSlot = shownIndex >= 0;
    roleLine.setText (haveSlot ? tr (Text::functions_for_slot, { { "n", juce::String (shownIndex + 1) }, { "role", roleDisplayName (role) } }) : tr (Text::functions_no_slot),
                      juce::dontSendNotification);
    std::vector<RowInfo> rows;
    for (const auto& g : sqn::panelGroups (role, lang(), shownQuery.toStdString()))
    {
        RowInfo head;
        head.header = true;
        head.enabled = g.allowed;
        head.title = g.allowed ? utf8 (g.title) : tr (Text::functions_not_for_role, { { "role", roleDisplayName (role) } });
        rows.push_back (head);
        for (const auto* r : g.rows)
        {
            RowInfo row;
            row.ref = r;
            row.enabled = g.allowed;
            row.title = utf8 (std::string (std::strcmp (r->kind, "function") == 0 || std::strcmp (r->kind, "stateful") == 0 ? (lang() == sqn::Lang::De ? r->sig : r->sigEn) : r->display));
            if (g.allowed)
                row.detail = juce::String::fromUTF8 (lang() == sqn::Lang::De ? r->shortDe : r->shortEn);
            else
            {
                juce::StringArray names;
                for (auto allowedRole : sqn::referenceRoles (*r))
                    names.add (roleDisplayName (allowedRole));
                row.detail = tr (Text::functions_only_in, { { "roles", names.joinIntoString (", ") } });
            }
            rows.push_back (row);
        }
    }
    list->setRows (std::move (rows));
    emptyLabel.setText (tr (Text::functions_no_match), juce::dontSendNotification);
    emptyLabel.setVisible (list->rows.empty());  // the list and its message never share the space
    view.setVisible (! list->rows.empty());
    resized();
}
}
