#include "LibraryPanel.h"

#include <cctype>
#include <iterator>

#include "HelpPages.h"
#include "SlotPanel.h"

namespace ui
{
namespace
{
constexpr int kHeaderRow = 24, kNoteRow = 44, kTopLine = 24, kRowPad = 4;
constexpr sqn::BlockCategory kCategories[] = { sqn::BlockCategory::Template, sqn::BlockCategory::Chaos,  sqn::BlockCategory::Physics,
                                               sqn::BlockCategory::Sequence, sqn::BlockCategory::Rhythm, sqn::BlockCategory::Fractal };
constexpr sqn::Role kAllRoles[] = { sqn::Role::Osc, sqn::Role::Pitch, sqn::Role::Amp, sqn::Role::Filter, sqn::Role::Shaper, sqn::Role::Gate, sqn::Role::NoteIndex };

void styleLabel (juce::Label& l, float size, juce::Colour c)
{
    l.setFont (uiFont (size));
    l.setColour (juce::Label::textColourId, c);
    l.setMinimumHorizontalScale (1.0f);
}

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

juce::String rolesText (uint8_t roles)
{
    juce::StringArray names;
    for (auto r : kAllRoles)
        if ((roles >> static_cast<int> (r)) & 1)
            names.add (roleDisplayName (r));
    return names.joinIntoString (", ");
}

// Text from a block file inside Markdown: every punctuation mark is taken literally (no links, no emphasis).
juce::String escaped (const std::string& s)
{
    std::string out;
    for (const char c : s)
    {
        if (c == '\n' || c == '\r')
        {
            out += ' ';
            continue;
        }
        if (static_cast<unsigned char> (c) < 0x80 && std::ispunct (static_cast<unsigned char> (c)))
            out += '\\';
        out += c;
    }
    return utf8 (out);
}
}

juce::String categoryName (sqn::BlockCategory c)
{
    switch (c)
    {
        case sqn::BlockCategory::Template: return tr (Text::lib_cat_template);
        case sqn::BlockCategory::Chaos: return tr (Text::lib_cat_chaos);
        case sqn::BlockCategory::Physics: return tr (Text::lib_cat_physics);
        case sqn::BlockCategory::Sequence: return tr (Text::lib_cat_sequence);
        case sqn::BlockCategory::Rhythm: return tr (Text::lib_cat_rhythm);
        case sqn::BlockCategory::Fractal: return tr (Text::lib_cat_fractal);
    }
    return {};
}

juce::String blockHelpMarkdown (const sqn::BlockDef& b, sqn::Lang l)
{
    juce::String md;
    md << "# " << escaped (b.name.in (l)) << "\n\n" << escaped (b.tooltip.in (l)) << "\n\n";
    md << "`" << utf8 (sqn::blockSignature (b)) << "`\n\n";
    md << "## " << tr (Text::lib_help_params) << "\n\n";
    for (const auto& p : b.params)
    {
        md << "- **" << utf8 (p.id) << "**";
        if (p.knob)
            md << " (" << escaped (p.name.in (l)) << "): " << escaped (p.tooltip.in (l)) << " "
               << tr (Text::lib_help_range, { { "min", juce::String (p.min) }, { "max", juce::String (p.max) }, { "def", juce::String (p.def) } });
        else
            md << ": " << tr (Text::lib_help_signal, { { "signal", utf8 (p.signal) } });
        md << "\n";
    }
    md << "\n## " << tr (Text::lib_help_roles) << "\n\n" << rolesText (b.roles) << "\n\n";
    md << blockFormulaMarkdown (b);
    return md;
}

juce::String blockFormulaMarkdown (const sqn::BlockDef& b)
{
    juce::String md;
    md << "## " << tr (Text::lib_help_formula) << "\n\n```\n" << utf8 (b.formula) << "\n```\n\n";
    md << tr (Text::lib_help_version, { { "version", juce::String (b.version) }, { "author", escaped (b.author) } }) << "\n";
    return md;
}

// ------------------------------------------------------------------------------------------------ rows

// A category header, a block, a whole sound or a note about a file that could not be used.
class LibraryPanel::Row : public juce::Component, public juce::SettableTooltipClient
{
public:
    Row (LibraryPanel& o, LibraryPanel::RowInfo i) : info (std::move (i)), owner (o)
    {
        setTitle (info.name);
        const bool item = info.kind == RowInfo::Kind::Block || info.kind == RowInfo::Kind::Sound;
        if (item)
        {
            const bool sound = info.kind == RowInfo::Kind::Sound;
            listenBtn.onClick = [this, sound] { owner.listen (info.id, sound); };
            useBtn.onClick = [this, sound] { owner.use (info.id, sound); };
            addAndMakeVisible (listenBtn);
            addAndMakeVisible (useBtn);
            setTooltip (info.detail);
            if (! info.help.empty())
            {
                helpBtn.setButtonText ("?");
                helpBtn.setTooltip (tr (Text::common_help));
                helpBtn.setTitle (tr (Text::common_help) + ": " + info.name);
                helpBtn.onClick = [this] { if (owner.actions.openPage) owner.actions.openPage (info.help); };
                addAndMakeVisible (helpBtn);
            }
        }
        if (info.kind == RowInfo::Kind::Note)
        {
            useBtn.setButtonText (tr (Text::common_help));
            useBtn.onClick = [this] { if (owner.actions.showHelp) owner.actions.showHelp (note); };
            addAndMakeVisible (useBtn);
        }
    }

    // The sentence and the reason wrap: the row is as high as its texts need at this width, however long a block file made them.
    static juce::TextLayout wrapped (const juce::String& text, juce::Colour colour, int width)
    {
        juce::AttributedString a;
        a.setWordWrap (juce::AttributedString::byWord);
        a.append (text, uiFont (12.0f), colour);
        juce::TextLayout l;
        l.createLayout (a, static_cast<float> (juce::jmax (40, width)));
        return l;
    }
    static int textHeight (const juce::String& text, int width)
    {
        return text.isEmpty() ? 0 : static_cast<int> (std::ceil (wrapped (text, col::dim(), width).getHeight())) + 2;
    }
    int preferredHeight (int width) const
    {
        if (info.kind == RowInfo::Kind::Header)
            return kHeaderRow;
        if (info.kind == RowInfo::Kind::Note)
            return juce::jmax (kNoteRow, textHeight (info.name, width - 78) + 8);
        return 2 * kRowPad + kTopLine + 2 + textHeight (info.detail, width - 16) + textHeight (info.reason, width - 16) + 2;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().reduced (6, 0);
        if (info.kind == RowInfo::Kind::Header)
        {
            g.setFont (uiFont (12.0f, true));
            g.setColour (col::accent());
            g.drawText (info.name, r.withTrimmedTop (6), juce::Justification::centredLeft, true);
            g.setColour (col::line());
            g.fillRect (r.getX(), getHeight() - 1, r.getWidth(), 1);
            return;
        }
        if (info.kind == RowInfo::Kind::Note)
        {
            wrapped (info.name, col::warn(), getWidth() - 78).draw (g, r.withTrimmedRight (66).reduced (0, 4).toFloat());
            return;
        }
        const bool usable = info.reason.isEmpty();
        if (usable && isMouseOver (true))
        {
            g.setColour (col::raised());
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (2.0f, 1.0f), theme().radiusControl);
        }
        r.reduce (2, kRowPad);
        auto top = r.removeFromTop (kTopLine);
        top.removeFromRight (buttonsWidth() + 6);
        g.setFont (uiFont (14.0f, true));
        g.setColour (usable ? col::text() : col::dim());
        const int nameW = juce::jmin (top.getWidth(), juce::GlyphArrangement::getStringWidthInt (uiFont (14.0f, true), info.name) + 8);
        g.drawText (info.name, top.removeFromLeft (nameW), juce::Justification::centredLeft, true);
        g.setFont (uiFont (11.0f));
        g.setColour (col::dim());
        g.drawText (kindText, top, juce::Justification::centredLeft, true);
        r.removeFromTop (2);
        const int textW = getWidth() - 16;
        wrapped (info.detail, col::dim(), textW).draw (g, r.removeFromTop (textHeight (info.detail, textW)).toFloat());
        if (! usable)
            wrapped (info.reason, col::warn(), textW).draw (g, r.removeFromTop (textHeight (info.reason, textW)).toFloat());
        g.setColour (col::line().withAlpha (0.5f));
        g.fillRect (6, getHeight() - 1, getWidth() - 12, 1);
    }

    int buttonsWidth() const { return 76 + 4 + 84 + (info.help.empty() ? 0 : 28 + 4); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 4);
        if (info.kind == RowInfo::Kind::Note)
        {
            useBtn.setBounds (r.removeFromRight (60).withSizeKeepingCentre (60, 24));
            return;
        }
        auto top = r.removeFromTop (24);
        useBtn.setBounds (top.removeFromRight (84));
        top.removeFromRight (4);
        listenBtn.setBounds (top.removeFromRight (76));
        top.removeFromRight (4);
        if (! info.help.empty())
            helpBtn.setBounds (top.removeFromRight (28));
    }

    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && ! e.mods.isPopupMenu() && getLocalBounds().contains (e.getPosition()))
            click();
    }
    bool click()
    {
        if ((info.kind != RowInfo::Kind::Block && info.kind != RowInfo::Kind::Sound) || info.reason.isNotEmpty())
            return false;
        owner.use (info.id, info.kind == RowInfo::Kind::Sound);  // may delete this row: nothing after it
        return true;
    }
    // Tab moves through the buttons: the list follows.
    void focusOfChildComponentChanged (juce::Component::FocusChangeType) override
    {
        if (! hasKeyboardFocus (true))
            return;
        const auto view = owner.viewport.getViewArea();
        if (getY() < view.getY())
            owner.viewport.setViewPosition (0, getY());
        else if (getBottom() > view.getBottom())
            owner.viewport.setViewPosition (0, getBottom() - view.getHeight());
    }

    RowInfo info;
    juce::String kindText;
    sqn::Diagnostic note;
    juce::TextButton listenBtn, useBtn;
    juce::TextButton helpBtn;

private:
    LibraryPanel& owner;
};

// ------------------------------------------------------------------------------------------------ the F9 question

LibraryPanel::Confirm::Confirm()
{
    question.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (question);
    addAndMakeVisible (yes);
    addAndMakeVisible (no);
}

void LibraryPanel::Confirm::paint (juce::Graphics& g)
{
    g.fillAll (col::bg().withAlpha (0.85f));
    g.setColour (col::panel());
    g.fillRoundedRectangle (card.toFloat(), theme().radiusNode);
    g.setColour (col::accent());
    g.drawRoundedRectangle (card.toFloat(), theme().radiusNode, theme().borderWidth);
}

void LibraryPanel::Confirm::resized()
{
    card = getLocalBounds().withSizeKeepingCentre (juce::jmin (getWidth() - 24, 380), 150);
    auto r = card.reduced (14, 12);
    auto buttons = r.removeFromBottom (30);
    question.setBounds (r);
    no.setBounds (buttons.removeFromRight ((buttons.getWidth() - 8) / 2));
    buttons.removeFromRight (8);
    yes.setBounds (buttons);
}

// ------------------------------------------------------------------------------------------------ panel

LibraryPanel::LibraryPanel (SqnProcessor& p, Actions a) : proc (p), actions (std::move (a))
{
    setWantsKeyboardFocus (true);
    setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);  // Tab stays in the list while it is open
    openFolder = [] (const juce::File& f) { f.revealToUser(); };
    close.onClick = [this] { actions.close(); };
    folder.onClick = [this] { openFolder (blocksFolder()); };
    target.onChange = [this]
    {
        const auto& d = proc.session().document();
        const int i = target.getSelectedId() - 1;
        if (i >= 0 && i < static_cast<int> (d.slots.size()))
            targetSlot = d.slots[static_cast<size_t> (i)].id;
        say ({});
        updateRows();
    };
    category.onChange = [this] { rebuild(); };
    viewport.setViewedComponent (&list, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (14);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &close, &targetLabel, &target, &category, &viewport, &message, &folder })
        addAndMakeVisible (c);
    addChildComponent (confirm);
    confirm.yes.onClick = [this]
    {
        const auto id = confirm.id;
        confirm.setVisible (false);
        use (id, false, true);
    };
    confirm.no.onClick = [this] { confirm.setVisible (false); };
    applyTheme();
    retext();
}

LibraryPanel::~LibraryPanel()
{
    stopListening();
}

void LibraryPanel::retext()
{
    title.setText (tr (Text::lib_title), juce::dontSendNotification);
    targetLabel.setText (tr (Text::lib_target), juce::dontSendNotification);
    close.setButtonText (tr (Text::lib_close));
    folder.setButtonText (tr (Text::lib_folder));
    folder.setTooltip (tr (Text::lib_folder_tooltip));
    target.setTooltip (tr (Text::lib_target_tooltip));
    category.setTooltip (tr (Text::lib_category_tooltip));
    const int chosen = juce::jmax (1, category.getSelectedId());
    category.clear (juce::dontSendNotification);
    category.addItem (tr (Text::lib_cat_all), 1);
    int id = 2;
    for (auto c : kCategories)
        category.addItem (categoryName (c), id++);
    category.setSelectedId (chosen, juce::dontSendNotification);
    confirm.yes.setButtonText (tr (Text::lib_version_yes));
    confirm.no.setButtonText (tr (Text::lib_version_no));
    confirm.setVisible (false);
    say ({});
    rebuild();
    refresh();
}

void LibraryPanel::applyTheme()
{
    styleLabel (title, 16.0f, col::accent());
    styleLabel (targetLabel, 12.0f, col::dim());
    styleLabel (message, 12.0f, col::warn());
    styleLabel (confirm.question, 14.0f, col::text());
}

void LibraryPanel::lookAndFeelChanged()
{
    applyTheme();
    layoutRows();  // another font: other line breaks
    repaint();
}

void LibraryPanel::setTarget (sqn::SlotId id)
{
    targetSlot = id;
    refresh();
}

// The slot choice follows the document; then the rows follow the chosen slot's role.
void LibraryPanel::refresh()
{
    const auto& d = proc.session().document();
    int index = d.slotIndex (targetSlot);
    if (index < 0 && ! d.slots.empty())
        index = 0, targetSlot = d.slots.front().id;
    target.clear (juce::dontSendNotification);
    for (size_t i = 0; i < d.slots.size(); ++i)
    {
        const auto& s = d.slots[i];
        auto text = "s" + juce::String (static_cast<int> (i) + 1) + juce::String::fromUTF8 (" \xc2\xb7 ") + roleDisplayName (s.role);
        if (! s.name.empty())
            text << " " << utf8 (s.name);
        target.addItem (text, static_cast<int> (i) + 1);
    }
    target.setSelectedId (index + 1, juce::dontSendNotification);
    updateRows();
}

namespace
{
bool hasSoundPage (const std::string& file)
{
    for (int i = 0; i < sqn_help::kPageCount; ++i)
        if (file == sqn_help::kPages[i].file)
            return true;
    return false;
}
}

void LibraryPanel::rebuild()
{
    const auto& lib = proc.blockLibrary();
    const int chosen = category.getSelectedId() - 2;  // -1: all
    const auto l = lang();
    rows.clear();
    auto add = [this] (RowInfo i) -> Row&
    {
        auto* row = rows.add (new Row (*this, std::move (i)));
        list.addAndMakeVisible (row);
        return *row;
    };
    for (int c = 0; c < static_cast<int> (std::size (kCategories)); ++c)
    {
        if (chosen >= 0 && c != chosen)
            continue;
        const auto cat = kCategories[c];
        sqn::BlockFilter filter;
        filter.category = cat;
        const auto blocks = lib.list (filter);
        std::vector<const sqn::Sound*> sounds;
        for (const auto& s : sqn::builtinSounds())
            if (s.category == cat)
                sounds.push_back (&s);
        if (blocks.empty() && sounds.empty())
            continue;
        add ({ RowInfo::Kind::Header, {}, categoryName (cat), {}, {} });
        for (const auto& b : blocks)
        {
            auto& row = add ({ RowInfo::Kind::Block, b.id, utf8 (b.name.in (l)), utf8 (b.tooltip.in (l)), {}, "block/" + b.id + ".md" });
            row.kindText = tr (b.builtin ? Text::lib_kind_block : Text::lib_kind_block_user);
        }
        for (const auto* s : sounds)
        {
            const auto page = "sounds/" + s->id + ".md";  // the start templates have none
            auto& row = add ({ RowInfo::Kind::Sound, s->id, utf8 (s->name.in (l)), utf8 (s->tooltip.in (l)), {}, hasSoundPage (page) ? page : std::string() });
            row.kindText = tr (Text::lib_kind_sound);
        }
    }
    if (! lib.diagnostics().empty())
    {
        add ({ RowInfo::Kind::Header, {}, tr (Text::lib_notes), {}, {} });
        for (const auto& d : lib.diagnostics())
        {
            auto& row = add ({ RowInfo::Kind::Note, {}, msg (d) + " (" + juce::String (d.code) + ")", {}, {} });
            row.note = d;
        }
    }
    updateRows();
}

void LibraryPanel::updateRows()
{
    const auto& d = proc.session().document();
    const int index = d.slotIndex (targetSlot);
    const auto& lib = proc.blockLibrary();
    for (auto* row : rows)
    {
        const bool sound = row->info.kind == RowInfo::Kind::Sound;
        if (! sound && row->info.kind != RowInfo::Kind::Block)
            continue;
        juce::String reason;
        if (! sound)
        {
            const auto* b = lib.get (row->info.id);
            if (index < 0)
                reason = tr (Text::lib_no_slot);
            else if (b != nullptr && ((b->roles >> static_cast<int> (d.slots[static_cast<size_t> (index)].role)) & 1) == 0)
                reason = tr (Text::lib_wrong_role, { { "role", roleDisplayName (d.slots[static_cast<size_t> (index)].role) }, { "roles", rolesText (b->roles) } });
        }
        row->info.reason = reason;
        const bool playing = juce::String (listening) == rowKey (row->info.id, sound);
        row->listenBtn.setButtonText (tr (playing ? Text::lib_stop : Text::lib_listen));
        row->listenBtn.setTooltip (tr (Text::lib_listen_tooltip));
        row->listenBtn.setToggleState (playing, juce::dontSendNotification);
        row->useBtn.setButtonText (tr (sound ? Text::lib_load : Text::lib_insert));
        row->useBtn.setTooltip (sound ? tr (Text::lib_load_tooltip) : tr (Text::lib_insert_tooltip, { { "n", juce::String (index + 1) } }));
        row->useBtn.setEnabled (reason.isEmpty());
        row->repaint();
    }
    layoutRows();
}

void LibraryPanel::layoutRows()
{
    auto height = [this] (int w)
    {
        int h = 0;
        for (auto* r : rows)
            h += r->preferredHeight (w);
        return h;
    };
    int w = juce::jmax (0, viewport.getWidth());
    if (height (w) > viewport.getHeight())
        w = juce::jmax (0, w - viewport.getScrollBarThickness());
    list.setSize (w, height (w));
    int y = 0;
    for (auto* r : rows)
    {
        r->setBounds (0, y, w, r->preferredHeight (w));
        r->resized();  // the same size with new texts: lay the buttons out again
        y += r->getHeight();
    }
}

void LibraryPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::bg());
    g.setColour (col::panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), theme().radiusNode);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), theme().radiusNode, theme().borderWidth);
}

void LibraryPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    auto top = r.removeFromTop (26);
    close.setBounds (top.removeFromRight (90));
    title.setBounds (top);
    r.removeFromTop (4);
    auto filters = r.removeFromTop (26);
    targetLabel.setBounds (filters.removeFromLeft (60));
    target.setBounds (filters.removeFromLeft ((filters.getWidth() - 8) / 2 + 20));
    filters.removeFromLeft (8);
    category.setBounds (filters);
    r.removeFromTop (6);
    auto foot = r.removeFromBottom (28);
    folder.setBounds (foot.removeFromRight (130).reduced (0, 2));
    foot.removeFromRight (6);
    message.setBounds (foot);
    r.removeFromBottom (4);
    viewport.setBounds (r);
    confirm.setBounds (getLocalBounds());
    layoutRows();
}

bool LibraryPanel::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey)
        return false;
    if (confirm.isVisible())
        confirm.setVisible (false);
    else
        actions.close();
    return true;
}

int LibraryPanel::rowCount() const { return rows.size(); }
LibraryPanel::RowInfo LibraryPanel::rowInfo (int i) const { return rows[i]->info; }
int LibraryPanel::findRow (const std::string& id) const
{
    for (int i = 0; i < rows.size(); ++i)
        if (rows[i]->info.id == id && rows[i]->info.kind != RowInfo::Kind::Header)
            return i;
    return -1;
}
juce::Button* LibraryPanel::useButton (int i) { return i >= 0 && i < rows.size() && rows[i]->useBtn.getParentComponent() != nullptr ? &rows[i]->useBtn : nullptr; }
juce::Button* LibraryPanel::helpButton (int i) { return i >= 0 && i < rows.size() && rows[i]->helpBtn.getParentComponent() != nullptr ? &rows[i]->helpBtn : nullptr; }
juce::Button* LibraryPanel::listenButton (int i) { return i >= 0 && i < rows.size() && rows[i]->listenBtn.getParentComponent() != nullptr ? &rows[i]->listenBtn : nullptr; }
juce::Rectangle<int> LibraryPanel::rowBounds (int i) const { return i >= 0 && i < rows.size() ? rows[i]->getBounds() : juce::Rectangle<int>(); }
bool LibraryPanel::clickRow (int i) { return i >= 0 && i < rows.size() && rows[i]->click(); }

void LibraryPanel::say (const juce::String& t)
{
    message.setText (t, juce::dontSendNotification);
    message.setTooltip (t);
}

void LibraryPanel::use (const std::string& id, bool sound, bool updateVersions)
{
    say ({});
    if (actions.flush)
        actions.flush();
    auto done = actions.done;  // `done` may delete this panel
    if (sound)
    {
        const auto* s = sqn::findSound (id);
        if (s == nullptr)
            return;
        stopListening();
        const auto name = utf8 (s->name.in (lang()));
        const auto r = proc.presets().loadSound (s->doc);  // like the start picker: no origin, the master stays
        if (r.ok)
            done (0, tr (Text::lib_loaded, { { "name", name } }));
        else if (! r.errors.empty())
            say (msg (r.errors[0]) + " (" + r.errors[0].code + ")");
        return;
    }
    const auto& lib = proc.blockLibrary();
    const auto* b = lib.get (id);
    if (b == nullptr)
        return;
    const auto name = utf8 (b->name.in (lang()));
    const auto& d = proc.session().document();
    const auto slot = targetSlot;
    const int index = d.slotIndex (slot);
    const auto insert = lib.makeInsertCommand (d, slot, id, lang(), updateVersions);
    if (! insert.ok)
    {
        if (insert.errors.empty())
            return;
        const auto& e = insert.errors[0];
        if (e.id == sqn::ErrorId::CmdBlockVersion && ! updateVersions)  // F9: ask first
        {
            confirm.id = id;
            confirm.question.setText (tr (Text::lib_version_question, { { "name", name } }), juce::dontSendNotification);
            confirm.setVisible (true);
            confirm.toFront (false);
            confirm.no.grabKeyboardFocus();
            return;
        }
        const auto text = msg (e) + " (" + juce::String (e.code) + ")";
        say (text);
        if (actions.statusMessage)
            actions.statusMessage (text, &e);
        return;
    }
    const auto lost = sqn::boundConstantWarnings (d, insert.command);
    stopListening();
    const auto r = proc.execute (insert.command);
    if (! r.ok)
    {
        if (! r.errors.empty())
            say (msg (r.errors[0]) + " (" + r.errors[0].code + ")");
        return;
    }
    auto text = tr (Text::lib_inserted, { { "name", name }, { "n", juce::String (index + 1) } });
    if (! lost.empty())
        text = msg (lost[0]) + " (" + lost[0].code + "). " + text;
    done (slot, text);
}

void LibraryPanel::listen (const std::string& id, bool sound)
{
    say ({});
    const auto key = rowKey (id, sound).toStdString();
    if (listening == key && proc.previewPlaying())
    {
        stopListening();  // the second click
        updateRows();
        return;
    }
    stopListening();
    bool started = false;
    double seconds = 0.0;
    juce::String name;
    if (sound)
    {
        if (const auto* s = sqn::findSound (id))
        {
            name = utf8 (s->name.in (lang()));
            seconds = s->previewSeconds;
            started = proc.startPreview (s->doc, s->previewNote, seconds);
        }
    }
    else if (const auto* b = proc.blockLibrary().get (id))
    {
        name = utf8 (b->name.in (lang()));
        seconds = sqn::kBlockPreviewSeconds;
        started = proc.startPreview (sqn::blockPreview (*b), b->previewNote, seconds);
    }
    if (started)
    {
        listening = key;
        // Should the audio thread not run (no device), the button must not stay at "stop" for ever.
        listenUntil = juce::Time::getMillisecondCounterHiRes() + 1000.0 * (seconds + sqn::PreviewPlayer::kMaxTailSeconds + 1.0);
        startTimerHz (10);
    }
    else
        say (tr (Text::lib_listen_failed, { { "name", name } }));
    updateRows();
}

void LibraryPanel::stopListening()
{
    stopTimer();
    if (! listening.empty())
        proc.stopPreview();
    listening.clear();
}

void LibraryPanel::timerCallback()
{
    if (listening.empty() || (proc.previewPlaying() && juce::Time::getMillisecondCounterHiRes() < listenUntil))
        return;
    stopListening();
    updateRows();
}
}
