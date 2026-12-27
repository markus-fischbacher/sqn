#include "HelpPanel.h"

namespace ui
{
namespace
{
using sqn::md::Block;
constexpr float kText = 15.0f;

// The bundled fonts have no italic style, so italic text is shown upright.
juce::Font fontFor (float size, bool bold, bool, bool code, bool underline = false)
{
    auto f = code ? mono (size - 1.0f, bold) : uiFont (size, bold);
    f.setUnderline (underline);
    return f;
}
}

// One laid-out piece of text with its link areas.
struct HelpItem
{
    enum class Deco { None, CodeBox, Rule, Marker, Cell, HeadCell };
    Deco deco = Deco::None;
    juce::Rectangle<float> area;  // background / border / rule
    juce::Point<float> origin;    // where the text layout is drawn
    juce::TextLayout layout;
    struct Link { juce::Range<int> chars; std::string target; };
    std::vector<Link> links;
    juce::String marker;          // Marker: bullet or number, drawn at `area`
    int textStart = -1, textLen = 0;  // where this item's text sits in the flat plain text of the page (-1: none)
};

class HelpBody : public juce::Component
{
public:
    explicit HelpBody (HelpPanel& o) : owner (o) {}

    void setDocument (const sqn::md::Document* d) { doc = d; selA = selB = -1; layoutFor (getWidth()); }

    // Lays out for `width` and returns the height.
    int layoutFor (int width)
    {
        items.clear();
        text = {};
        float y = 6.0f;
        const float w = (float) juce::jmax (120, width - 16);
        const float x0 = 8.0f;
        if (doc == nullptr)
            return 0;
        for (const Block& b : doc->blocks)
        {
            switch (b.kind)
            {
                case Block::Kind::Heading:
                {
                    y += b.level == 1 ? 0.0f : 14.0f;
                    const float size = b.level == 1 ? 24.0f : b.level == 2 ? 18.0f : 16.0f;
                    y = addText (b.spans, x0, y, w, size, true, b.level == 1 ? col::accent() : col::text(), Deco::None) + 6.0f;
                    break;
                }
                case Block::Kind::Paragraph:
                    y = addText (b.spans, x0, y, w, kText, false, col::text(), Deco::None) + 8.0f;
                    break;
                case Block::Kind::Bullet:
                case Block::Kind::Numbered:
                {
                    auto& m = items.emplace_back();
                    m.deco = HelpItem::Deco::Marker;
                    m.marker = b.kind == Block::Kind::Bullet ? juce::String::fromUTF8 ("\xe2\x80\xa2") : juce::String (b.number) + ".";
                    m.area = { x0 + 4.0f, y, 22.0f, 20.0f };
                    m.textStart = text.length();
                    m.textLen = b.kind == Block::Kind::Bullet ? 2 : (juce::String (b.number) + ". ").length();
                    text += b.kind == Block::Kind::Bullet ? juce::String ("- ") : juce::String (b.number) + ". ";
                    y = addText (b.spans, x0 + 28.0f, y, w - 28.0f, kText, false, col::text(), Deco::None) + 4.0f;
                    break;
                }
                case Block::Kind::Code:
                {
                    juce::AttributedString as;
                    as.setWordWrap (juce::AttributedString::WordWrap::byChar);
                    as.setLineSpacing (1.0f);
                    juce::String t;
                    for (size_t i = 0; i < b.lines.size(); ++i)
                        t += juce::String::fromUTF8 (b.lines[i].c_str()) + (i + 1 < b.lines.size() ? "\n" : "");
                    as.append (t, fontFor (kText, false, false, true), col::good());
                    auto& it = items.emplace_back();
                    it.textStart = text.length();
                    it.textLen = t.length();
                    text += t;
                    it.layout.createLayout (as, w - 20.0f);
                    const float h = it.layout.getHeight();
                    it.deco = HelpItem::Deco::CodeBox;
                    it.area = { x0, y, w, h + 14.0f };
                    it.origin = { x0 + 10.0f, y + 7.0f };
                    y += h + 14.0f + 10.0f;
                    break;
                }
                case Block::Kind::Rule:
                {
                    auto& it = items.emplace_back();
                    it.deco = HelpItem::Deco::Rule;
                    it.area = { x0, y + 6.0f, w, 1.0f };
                    y += 16.0f;
                    break;
                }
                case Block::Kind::Table:
                    y = addTable (b, x0, y, w) + 12.0f;
                    break;
            }
            if (b.kind == Block::Kind::Bullet || b.kind == Block::Kind::Numbered || b.kind == Block::Kind::Table)
                text += "\n";
            else if (b.kind != Block::Kind::Rule)
                text += "\n\n";
        }
        text = text.trimCharactersAtEnd ("\n");
        selA = juce::jmin (selA, text.length());
        selB = juce::jmin (selB, text.length());
        return (int) std::ceil (y) + 8;
    }

    void paint (juce::Graphics& g) override
    {
        for (const auto& it : items)
        {
            switch (it.deco)
            {
                case HelpItem::Deco::CodeBox:
                    g.setColour (col::field());
                    g.fillRoundedRectangle (it.area, theme().radiusControl);
                    g.setColour (col::line());
                    g.drawRoundedRectangle (it.area, theme().radiusControl, 1.0f);
                    break;
                case HelpItem::Deco::Rule:
                    g.setColour (col::line());
                    g.fillRect (it.area);
                    break;
                case HelpItem::Deco::Marker:
                    g.setColour (col::accent());
                    g.setFont (uiFont (kText));
                    g.drawText (it.marker, it.area, juce::Justification::topRight, false);
                    break;
                case HelpItem::Deco::HeadCell:
                    g.setColour (col::raised());
                    g.fillRect (it.area);
                    g.setColour (col::line());
                    g.drawRect (it.area, 1.0f);
                    break;
                case HelpItem::Deco::Cell:
                    g.setColour (col::line());
                    g.drawRect (it.area, 1.0f);
                    break;
                case HelpItem::Deco::None:
                    break;
            }
            if (selA != selB && selA >= 0)
            {
                g.setColour (col::accent().withAlpha (0.38f));
                for (const auto& r : selectionRects (it))
                    g.fillRect (r);
            }
            if (it.layout.getNumLines() > 0)
                it.layout.draw (g, juce::Rectangle<float> (it.origin.x, it.origin.y, it.layout.getWidth(), it.layout.getHeight()));
        }
    }

    // The link at a point (body coordinates), or empty.
    std::string linkAt (juce::Point<float> p) const
    {
        for (const auto& it : items)
            for (const auto& l : it.links)
                for (const auto& r : linkRects (it, l))
                    if (r.contains (p))
                        return l.target;
        return {};
    }
    // For tests: how many link areas the page has.
    int linkAreaCount() const
    {
        int n = 0;
        for (const auto& it : items)
            for (const auto& l : it.links)
                n += (int) linkRects (it, l).size();
        return n;
    }
    juce::Point<float> firstLinkCentre() const
    {
        juce::Point<float> c { -1.0f, -1.0f };
        bool found = false;
        for (const auto& it : items)
            for (const auto& l : it.links)
            {
                const auto rs = linkRects (it, l);
                if (! found && ! rs.empty())
                    c = rs.front().getCentre(), found = true;
            }
        return c;
    }

    // ---- selection: a [lo, hi) range of the flat plain text of the page
    const juce::String& pageText() const { return text; }
    juce::String selectedText() const { return hasSelection() ? text.substring (juce::jmin (selA, selB), juce::jmax (selA, selB)) : juce::String(); }
    bool hasSelection() const { return selA >= 0 && selB >= 0 && selA != selB; }
    void selectAll() { selA = 0; selB = text.length(); repaint(); }
    void clearSelection() { selA = selB = -1; repaint(); }
    void selectBetween (juce::Point<float> a, juce::Point<float> b) { selA = indexAt (a); selB = indexAt (b); repaint(); }
    // Left edge of the character `index` (body coordinates), for tests.
    juce::Point<float> pointForIndex (int index) const
    {
        for (const auto& it : items)
        {
            if (it.textStart < 0 || it.layout.getNumLines() == 0 || index < it.textStart || index >= it.textStart + it.textLen)
                continue;
            const int local = index - it.textStart;
            for (const auto& line : it.layout)
                for (const auto* run : line.runs)
                    if (run != nullptr && run->stringRange.contains (local) && local - run->stringRange.getStart() < run->glyphs.size())
                    {
                        const auto& gl = run->glyphs.getReference (local - run->stringRange.getStart());
                        const auto lb = line.getLineBounds();
                        return { it.origin.x + gl.anchor.x + 0.5f, it.origin.y + lb.getCentreY() };
                    }
        }
        return { -1.0f, -1.0f };
    }
    // Synthesised mouse input for tests (a click, or a drag from a to b).
    void simulateClick (juce::Point<float> p) { auto e = makeEvent (p, p, false, 1); mouseDown (e); mouseUp (e); }
    void simulateDrag (juce::Point<float> a, juce::Point<float> b)
    {
        mouseDown (makeEvent (a, a, false, 1));
        mouseDrag (makeEvent (b, a, true, 1));
        mouseUp (makeEvent (b, a, true, 1));
    }
    void simulateDoubleClick (juce::Point<float> p) { mouseDoubleClick (makeEvent (p, p, false, 2)); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        owner.grabKeyboardFocus();  // so Cmd+C / Cmd+A reach the panel and not the host
        beginDragAutoRepeat (40);
        if (e.mods.isPopupMenu())
        {
            owner.showContextMenu();
            return;
        }
        clearSelection();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || ! e.mouseWasDraggedSinceMouseDown())
            return;
        selA = indexAt (e.mouseDownPosition);
        selB = indexAt (e.position);
        if (auto* vp = findParentComponentOfClass<juce::Viewport>())
        {
            const auto ev = e.getEventRelativeTo (vp);
            vp->autoScroll (ev.x, ev.y, 20, 12);
        }
        repaint();
    }
    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())
            return;
        const int i = indexAt (e.position);
        if (i < 0 || i >= text.length())
            return;
        auto isWord = [] (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c) || c == '_'; };
        if (! isWord (text[i]))
            return;
        int a = i, b = i + 1;
        while (a > 0 && isWord (text[a - 1])) --a;
        while (b < text.length() && isWord (text[b])) ++b;
        selA = a;
        selB = b;
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (linkAt (e.position).empty() ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasDraggedSinceMouseDown() || e.mods.isPopupMenu() || e.getNumberOfClicks() > 1)
            return;
        const auto t = linkAt (e.position);
        if (! t.empty())
            owner.followLink (t);
    }

private:
    using Deco = HelpItem::Deco;

    // Appends the spans to an attributed string; link spans are recorded in `links`.
    static void buildText (const sqn::md::Spans& spans, float size, bool bold, juce::Colour colour, juce::AttributedString& as, std::vector<HelpItem::Link>& links)
    {
        for (const auto& s : spans)
        {
            const juce::String text = juce::String::fromUTF8 (s.text.c_str());
            const int start = as.getText().length();
            if (! s.link.empty())
            {
                const bool external = sqn::md::isExternal (s.link);
                if (external)  // shown as text only: the address stays visible, nothing is opened
                {
                    as.append (text + " (" + juce::String::fromUTF8 (s.link.c_str()) + ")", fontFor (size, bold || s.bold, s.italic, false, true), col::dim());
                }
                else
                {
                    as.append (text, fontFor (size, bold || s.bold, s.italic, false, true), col::accent());
                    links.push_back ({ { start, start + text.length() }, s.link });
                }
            }
            else
                as.append (text, fontFor (size, bold || s.bold, s.italic, s.code), s.code ? col::good() : colour);
        }
    }

    float addText (const sqn::md::Spans& spans, float x, float y, float w, float size, bool bold, juce::Colour colour, Deco)
    {
        auto& it = items.emplace_back();
        juce::AttributedString as;
        as.setLineSpacing (3.0f);
        buildText (spans, size, bold, colour, as, it.links);
        it.textStart = text.length();
        it.textLen = as.getText().length();
        text += as.getText();
        it.layout.createLayout (as, w);
        it.origin = { x, y };
        return y + it.layout.getHeight();
    }

    float addTable (const Block& b, float x, float y, float w)
    {
        const size_t cols = b.header.size();
        if (cols == 0)
            return y;
        constexpr float pad = 8.0f;
        // natural (single line) width of each column
        std::vector<float> natural (cols, 0.0f);
        auto measure = [&] (const sqn::md::Spans& s, size_t c)
        {
            juce::AttributedString as;
            std::vector<HelpItem::Link> dummy;
            buildText (s, kText, false, col::text(), as, dummy);
            as.setWordWrap (juce::AttributedString::WordWrap::none);
            juce::TextLayout l;
            l.createLayout (as, 100000.0f);
            natural[c] = juce::jmax (natural[c], l.getWidth() + 2.0f * pad + 2.0f);
        };
        for (size_t c = 0; c < cols; ++c)
            measure (b.header[c], c);
        for (const auto& r : b.rows)
            for (size_t c = 0; c < cols && c < r.size(); ++c)
                measure (r[c], c);
        std::vector<float> width (natural);
        float total = 0.0f;
        for (float n : natural)
            total += n;
        if (total > w)  // shrink: every column keeps up to 90 px, the rest is shared by how much each wants beyond that
        {
            std::vector<float> minW (cols), extra (cols);
            float minTotal = 0.0f, extraTotal = 0.0f;
            for (size_t c = 0; c < cols; ++c)
            {
                minW[c] = juce::jmin (natural[c], 90.0f);
                extra[c] = natural[c] - minW[c];
                minTotal += minW[c];
                extraTotal += extra[c];
            }
            const float room = juce::jmax (0.0f, w - minTotal);
            for (size_t c = 0; c < cols; ++c)
                width[c] = minW[c] + (extraTotal > 0.0f ? extra[c] * juce::jmin (1.0f, room / extraTotal) : 0.0f);
            if (minTotal > w)  // many narrow columns: equal split
                for (auto& v : width)
                    v = w / (float) cols;
        }
        auto addRow = [&] (const std::vector<sqn::md::Spans>& cells, bool head, float rowY)
        {
            float rowH = 0.0f;
            const size_t first = items.size();
            float cx = x;
            for (size_t c = 0; c < cols; ++c)
            {
                auto& it = items.emplace_back();
                juce::AttributedString as;
                as.setLineSpacing (2.0f);
                if (c < cells.size())
                    buildText (cells[c], kText, head, head ? col::accent() : col::text(), as, it.links);
                it.textStart = text.length();
                it.textLen = as.getText().length();
                text += as.getText();
                text += c + 1 < cols ? "\t" : "\n";
                it.layout.createLayout (as, juce::jmax (20.0f, width[c] - 2.0f * pad));
                it.origin = { cx + pad, rowY + 5.0f };
                it.area = { cx, rowY, width[c], 0.0f };
                rowH = juce::jmax (rowH, it.layout.getHeight() + 10.0f);
                cx += width[c];
            }
            for (size_t i = first; i < items.size(); ++i)
            {
                items[i].area.setHeight (rowH);
                items[i].deco = head ? Deco::HeadCell : Deco::Cell;
            }
            return rowY + rowH;
        };
        y = addRow (b.header, true, y);
        for (const auto& r : b.rows)
            y = addRow (r, false, y);
        return y;
    }

    // Link areas in body coordinates: one rectangle per run (or part of a line) that lies inside the link's characters.
    static std::vector<juce::Rectangle<float>> linkRects (const HelpItem& it, const HelpItem::Link& l)
    {
        std::vector<juce::Rectangle<float>> out;
        for (const auto& line : it.layout)
        {
            const auto lb = line.getLineBounds();
            for (const auto* run : line.runs)
            {
                if (run == nullptr || run->glyphs.isEmpty() || ! run->stringRange.intersects (l.chars))
                    continue;
                const auto& g0 = run->glyphs.getReference (0);
                const auto& g1 = run->glyphs.getReference (run->glyphs.size() - 1);
                const float x1 = g0.anchor.x, x2 = g1.anchor.x + g1.width;
                out.push_back ({ it.origin.x + x1, it.origin.y + lb.getY(), x2 - x1, lb.getHeight() });
            }
        }
        return out;
    }

    juce::MouseEvent makeEvent (juce::Point<float> p, juce::Point<float> down, bool dragged, int clicks)
    {
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                 this, this, now, down, now, clicks, dragged);
    }

    // Where the text of the item sits (body coordinates); the cell for table cells.
    static juce::Rectangle<float> itemRect (const HelpItem& it)
    {
        if (it.deco == Deco::Cell || it.deco == Deco::HeadCell)
            return it.area;
        return { it.origin.x, it.origin.y, juce::jmax (1.0f, it.layout.getWidth()), it.layout.getHeight() };
    }

    // Character index in the flat text nearest to a point (the gap between two characters, like a text cursor).
    int indexAt (juce::Point<float> p) const
    {
        const HelpItem* best = nullptr;
        float bestD = 1.0e30f;
        for (const auto& it : items)
        {
            if (it.textStart < 0 || it.layout.getNumLines() == 0)
                continue;
            const auto r = itemRect (it);
            const float dx = juce::jmax (r.getX() - p.x, 0.0f, p.x - r.getRight());
            const float dy = juce::jmax (r.getY() - p.y, 0.0f, p.y - r.getBottom());
            const float d = dx * dx + dy * dy * 4.0f;  // rows count more than columns: a click beside a line belongs to that line
            if (d < bestD)
                bestD = d, best = &it;
        }
        if (best == nullptr)
            return p.y < 0.0f ? 0 : text.length();
        const HelpItem& it = *best;
        if (p.y < it.origin.y)
            return it.textStart;
        // the line at the point's height (the last one if below)
        const juce::TextLayout::Line* line = nullptr;
        for (const auto& l : it.layout)
        {
            line = &l;
            const auto lb = l.getLineBounds();
            if (p.y <= it.origin.y + lb.getBottom())
                break;
        }
        if (line == nullptr)
            return it.textStart;
        const float x = p.x - it.origin.x;
        int idx = line->stringRange.getEnd();
        bool placed = false;
        for (const auto* run : line->runs)
        {
            if (run == nullptr)
                continue;
            for (int i = 0; i < run->glyphs.size() && ! placed; ++i)
            {
                const auto& gl = run->glyphs.getReference (i);
                if (x < gl.anchor.x + gl.width * 0.5f)
                    idx = run->stringRange.getStart() + i, placed = true;
            }
            if (placed)
                break;
        }
        if (! placed && ! line->runs.isEmpty() && line->runs.getLast() != nullptr)
            idx = juce::jmin (idx, line->stringRange.getEnd());
        return it.textStart + juce::jlimit (0, it.textLen, idx);
    }

    // Highlight rectangles of the selected part of an item (body coordinates).
    std::vector<juce::Rectangle<float>> selectionRects (const HelpItem& it) const
    {
        std::vector<juce::Rectangle<float>> out;
        if (it.textStart < 0)
            return out;
        const int lo = juce::jmax (juce::jmin (selA, selB), it.textStart) - it.textStart;
        const int hi = juce::jmin (juce::jmax (selA, selB), it.textStart + it.textLen) - it.textStart;
        if (lo >= hi)
            return out;
        if (it.layout.getNumLines() == 0)  // a list marker: highlighted when its whole text is
        {
            if (lo == 0 && hi == it.textLen)
                out.push_back (it.area);
            return out;
        }
        for (const auto& line : it.layout)
        {
            const auto lb = line.getLineBounds();
            for (const auto* run : line.runs)
            {
                if (run == nullptr || run->glyphs.isEmpty())
                    continue;
                const int rs = run->stringRange.getStart();
                const int a = juce::jmax (lo, rs) - rs, b = juce::jmin (hi, run->stringRange.getEnd()) - rs;
                if (a >= b || a >= run->glyphs.size())
                    continue;
                const auto& g0 = run->glyphs.getReference (a);
                const auto& g1 = run->glyphs.getReference (juce::jmin (b, run->glyphs.size()) - 1);
                const float x1 = g0.anchor.x, x2 = g1.anchor.x + g1.width;
                out.push_back ({ it.origin.x + x1, it.origin.y + lb.getY(), x2 - x1, lb.getHeight() });
            }
        }
        return out;
    }

    HelpPanel& owner;
    const sqn::md::Document* doc = nullptr;
    std::vector<HelpItem> items;
    juce::String text;  // the whole page as plain text (see HelpPanel::pageText)
    int selA = -1, selB = -1;  // selection: anchor and caret, indices into `text`
};

// ------------------------------------------------------------------------------------------------ panel

HelpPanel::HelpPanel (Loader l, std::function<void()> c) : load (std::move (l)), onClose (std::move (c))
{
    setWantsKeyboardFocus (true);
    titleLabel.setMinimumHorizontalScale (0.8f);
    backButton.setButtonText (juce::String::fromUTF8 ("\xe2\x97\x80"));
    forwardButton.setButtonText (juce::String::fromUTF8 ("\xe2\x96\xb6"));
    applyTexts();
    backButton.onClick = [this] { goBack(); };
    forwardButton.onClick = [this] { goForward(); };
    closeButton.onClick = [this] { close(); };
    browserButton.onClick = [this]
    {
        std::string md;
        if (browse && ! history.empty() && this->load (currentFile(), md))
        {
            const auto action = browse;  // the action may close this panel
            const auto file = currentFile();
            action (file, md);
        }
    };
    addChildComponent (browserButton);
    for (juce::Component* c2 : std::initializer_list<juce::Component*> { &titleLabel, &backButton, &forwardButton, &closeButton, &viewport })
        addAndMakeVisible (c2);
    body = std::make_unique<HelpBody> (*this);
    viewport.setViewedComponent (body.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    applyTheme();
    updateButtons();
}

void HelpPanel::applyTheme()
{
    titleLabel.setFont (uiFont (17.0f, true));
    titleLabel.setColour (juce::Label::textColourId, col::accent());
}

// A theme change while the help is open: the layout holds fonts and colours, so lay the page out again.
void HelpPanel::lookAndFeelChanged()
{
    applyTheme();
    if (body != nullptr && viewport.getWidth() > 0)
    {
        const auto keep = viewport.getViewPosition();
        body->setSize (viewport.getMaximumVisibleWidth(), body->layoutFor (viewport.getMaximumVisibleWidth()));
        viewport.setViewPosition (keep);
    }
}

void HelpPanel::setBrowserAction (std::function<void (const std::string&, const std::string&)> action)
{
    browse = std::move (action);
    browserButton.setVisible (browse != nullptr);
    resized();
}

void HelpPanel::applyTexts()
{
    closeButton.setButtonText (tr (Text::help_close));
    backButton.setTooltip (tr (Text::help_back_tooltip));
    forwardButton.setTooltip (tr (Text::help_forward_tooltip));
    closeButton.setTooltip (tr (Text::help_close_tooltip));
    browserButton.setButtonText (tr (Text::help_browser));
    browserButton.setTooltip (tr (Text::help_browser_tooltip));
}

// The language changed: the buttons, and the page that is open is read again in the new language (history and scroll position stay).
void HelpPanel::retext()
{
    applyTexts();
    std::string md;
    if (pos >= 0 && load (history[(size_t) pos], md))
    {
        const auto keep = viewport.getViewPosition();
        show (history[(size_t) pos], md);
        viewport.setViewPosition (keep);
    }
}

HelpPanel::~HelpPanel() { viewport.setViewedComponent (nullptr, false); }

bool HelpPanel::open (const std::string& file)
{
    std::string md;
    if (! load (file, md))
        return false;
    if (pos >= 0 && history[(size_t) pos] == file)
    {
        show (file, md);
        return true;
    }
    history.resize ((size_t) pos + 1);
    history.push_back (file);
    pos = (int) history.size() - 1;
    show (file, md);
    return true;
}

void HelpPanel::followLink (const std::string& target)
{
    if (sqn::md::isExternal (target))
        return;  // never opened: no network, no browser
    const std::string file = sqn::md::resolveLink (currentFile(), target);
    if (! file.empty())
        open (file);
}

void HelpPanel::goBack()
{
    std::string md;
    if (canGoBack() && load (history[(size_t) pos - 1], md))
        show (history[(size_t) --pos], md);
}

void HelpPanel::goForward()
{
    std::string md;
    if (canGoForward() && load (history[(size_t) pos + 1], md))
        show (history[(size_t) ++pos], md);
}

void HelpPanel::show (const std::string&, const std::string& markdown)
{
    doc = sqn::md::parse (markdown);
    juce::String t;
    for (const auto& b : doc.blocks)
        if (b.kind == Block::Kind::Heading)
        {
            t = juce::String::fromUTF8 (sqn::md::plainText (b.spans).c_str());
            break;
        }
    titleLabel.setText (t, juce::dontSendNotification);
    body->setDocument (&doc);
    body->setSize (viewport.getMaximumVisibleWidth(), body->layoutFor (viewport.getMaximumVisibleWidth()));
    body->repaint();
    viewport.setViewPosition (0, 0);
    updateButtons();
    grabKeyboardFocus();
}

void HelpPanel::updateButtons()
{
    backButton.setEnabled (canGoBack());
    forwardButton.setEnabled (canGoForward());
}

void HelpPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::bg().withAlpha (0.86f));  // dims what is behind, in the theme's own colour
    g.setColour (col::panel());
    g.fillRoundedRectangle (card.toFloat(), theme().radiusNode);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (card.toFloat().reduced (0.5f), theme().radiusNode, theme().borderWidth);
}

void HelpPanel::resized()
{
    const auto all = getLocalBounds();
    const int margin = all.getWidth() < 900 ? 14 : 28;
    card = all.reduced (margin, margin).withSizeKeepingCentre (juce::jmin (780, all.getWidth() - 2 * margin), all.getHeight() - 2 * margin);
    auto r = card.reduced (10, 8);
    auto head = r.removeFromTop (30);
    backButton.setBounds (head.removeFromLeft (34));
    head.removeFromLeft (4);
    forwardButton.setBounds (head.removeFromLeft (34));
    closeButton.setBounds (head.removeFromRight (86));
    head.removeFromRight (8);
    if (browse)
    {
        browserButton.setBounds (head.removeFromRight (150));
        head.removeFromRight (8);
    }
    head.removeFromLeft (8);
    titleLabel.setBounds (head);
    r.removeFromTop (6);
    viewport.setBounds (r);
    body->setSize (viewport.getMaximumVisibleWidth(), body->layoutFor (viewport.getMaximumVisibleWidth()));
}

bool HelpPanel::keyPressed (const juce::KeyPress& k)
{
    if (k.getModifiers().isCommandDown() && ! k.getModifiers().isAltDown())
    {
        const int c = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode());
        if (c == 'C')
        {
            copySelection();
            return true;
        }
        if (c == 'A')
        {
            selectAll();
            return true;
        }
    }
    if (k == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    if (k == juce::KeyPress (juce::KeyPress::leftKey, juce::ModifierKeys::altModifier, 0) || k == juce::KeyPress (juce::KeyPress::leftKey, juce::ModifierKeys::commandModifier, 0))
    {
        goBack();
        return true;
    }
    if (k == juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::altModifier, 0) || k == juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::commandModifier, 0))
    {
        goForward();
        return true;
    }
    const int page = viewport.getMaximumVisibleHeight() - 30;
    int dy = 0;
    if (k == juce::KeyPress::downKey) dy = 40;
    else if (k == juce::KeyPress::upKey) dy = -40;
    else if (k == juce::KeyPress::pageDownKey || k == juce::KeyPress::spaceKey) dy = page;
    else if (k == juce::KeyPress::pageUpKey) dy = -page;
    else if (k == juce::KeyPress::homeKey) dy = -1000000;
    else if (k == juce::KeyPress::endKey) dy = 1000000;
    if (dy != 0)
    {
        viewport.setViewPosition (0, juce::jmax (0, viewport.getViewPositionY() + dy));
        return true;
    }
    return true;  // the help is modal in spirit: no shortcut reaches the editor behind it
}

juce::String HelpPanel::pageText() const { return body->pageText(); }
juce::String HelpPanel::selectedText() const { return body->selectedText(); }
void HelpPanel::selectAll() { body->selectAll(); }
void HelpPanel::clearSelection() { body->clearSelection(); }

void HelpPanel::copySelection()
{
    const auto t = body->selectedText();
    if (t.isEmpty())
        return;
    if (clipboardSink)
        clipboardSink (t);
    else
        juce::SystemClipboard::copyTextToClipboard (t);
}

void HelpPanel::showContextMenu()
{
    juce::PopupMenu m;
    m.addItem (1, tr (Text::help_copy), body->hasSelection());
    m.addItem (2, tr (Text::help_select_all));
    m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<HelpPanel> (this)] (int r)
    {
        if (safe == nullptr)
            return;
        if (r == 1)
            safe->copySelection();
        else if (r == 2)
            safe->selectAll();
        if (r != 0)
            safe->grabKeyboardFocus();
    });
}

void HelpPanel::selectBetweenIndices (int from, int to)
{
    body->selectBetween (body->pointForIndex (from), body->pointForIndex (to));
}
juce::Point<float> HelpPanel::pointForIndex (int i) const { return body->pointForIndex (i); }
void HelpPanel::simulateDrag (juce::Point<float> a, juce::Point<float> b) { body->simulateDrag (a, b); }
void HelpPanel::simulateClick (juce::Point<float> p) { body->simulateClick (p); }
void HelpPanel::simulateDoubleClick (juce::Point<float> p) { body->simulateDoubleClick (p); }
juce::Point<float> HelpPanel::firstLinkPoint() const { return body->firstLinkCentre(); }

void HelpPanel::mouseDown (const juce::MouseEvent& e)
{
    if (! card.contains (e.getPosition()))
        close();
}

int HelpPanel::linkCount() const { return body->linkAreaCount(); }

bool HelpPanel::clickFirstLink()
{
    const auto c = body->firstLinkCentre();
    if (c.x < 0.0f)
        return false;
    const auto t = body->linkAt (c);
    followLink (t);
    return true;
}
}
