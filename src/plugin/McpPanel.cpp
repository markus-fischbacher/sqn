// SPDX-License-Identifier: AGPL-3.0-only
#include "McpPanel.h"

#include <algorithm>

#include "McpChanges.h"
#include "sqn/document.h"
#include "ThemeDraw.h"

namespace ui
{
namespace
{
constexpr int kGap = 6, kRow = 28, kPreviewLines = 8, kPreviewChars = 420;

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

juce::String clientName (const std::string& client)
{
    const auto name = visibleText (utf8 (client));
    return name.isEmpty() ? tr (Text::mcp_client_unknown) : name.length() > 40 ? name.substring (0, 40) + " ..." : name;
}

// Empty: not one of the tools.
juce::String knownTool (const std::string& tool)
{
    static const std::pair<const char*, Text> names[] = {
        { "set_formula", Text::mcp_tool_set_formula }, { "edit_slots", Text::mcp_tool_edit_slots }, { "set_knob", Text::mcp_tool_set_knob },
        { "set_macro", Text::mcp_tool_set_macro }, { "set_constant_binding", Text::mcp_tool_set_constant_binding },
        { "number_to_knob", Text::mcp_tool_number_to_knob }, { "set_setting", Text::mcp_tool_set_setting },
        { "set_effect", Text::mcp_tool_set_effect }, { "set_morph", Text::mcp_tool_set_morph }, { "insert_block", Text::mcp_tool_insert_block },
        { "roll_dice", Text::mcp_tool_roll_dice }, { "undo", Text::mcp_tool_undo }, { "load_preset", Text::mcp_tool_load_preset },
        { "load_patch", Text::mcp_tool_load_patch }, { "save_preset", Text::mcp_tool_save_preset },
        { "list_instances", Text::mcp_tool_list_instances }, { "get_status", Text::mcp_tool_get_status }, { "get_patch", Text::mcp_tool_get_patch },
        { "validate_formula", Text::mcp_tool_validate_formula }, { "list_blocks", Text::mcp_tool_list_blocks }, { "get_block", Text::mcp_tool_get_block },
        { "list_presets", Text::mcp_tool_list_presets }, { "get_preset", Text::mcp_tool_get_preset }, { "get_proposal", Text::mcp_tool_get_proposal },
        { "render_preview", Text::mcp_tool_render_preview }, { "get_reference", Text::mcp_tool_get_reference } };
    for (const auto& [name, text] : names)
        if (tool == name)
            return tr (text);
    return {};
}

juce::String toolName (const std::string& tool)
{
    const auto name = knownTool (tool);
    return name.isNotEmpty() ? name : visibleText (utf8 (tool));
}

// What the log calls a request: a tool, a method of the protocol, or the address of something looked up.
juce::String requestName (const std::string& what)
{
    if (what == "server/discover" || what == "initialize")
        return tr (Text::mcp_log_method_discover);
    if (what == "tools/list")
        return tr (Text::mcp_log_method_tools);
    if (what.starts_with ("sqn://") || what.starts_with ("resources/"))
        return tr (Text::mcp_log_method_lookup);
    const auto name = knownTool (what);
    return name.isNotEmpty() ? name : tr (Text::mcp_log_method_other);
}

juce::String proposalText (const sqn::mcp::Proposal& p)
{
    if (p.before == nullptr || p.after == nullptr)
        return tr (Text::mcp_incomplete);
    if (p.tool == "save_preset")
        return p.newSound ? describeNewPreset (*p.after) : describeSave (*p.after);
    auto changes = describeChanges (*p.before, *p.after);
    if (changes.isEmpty())
        changes = tr (Text::mcp_no_change);
    if (p.tool == "load_preset" || p.tool == "load_patch")
        changes = tr (Text::mcp_loads, { { "name", visibleText (utf8 (p.after->name)) } }) + "\n" + tr (Text::mcp_whole_sound) + "\n" + changes;
    else if (p.tool == "roll_dice")
        changes = tr (Text::mcp_whole_sound) + "\n" + changes;
    else if (p.tool == "undo")
        changes = tr (Text::mcp_undo_change) + "\n" + changes;
    return changes;
}

// The first lines of a long text; true: something was left out.
bool cut (juce::String& text)
{
    auto lines = juce::StringArray::fromLines (text);
    bool shortened = false;
    if (lines.size() > kPreviewLines)
    {
        lines.removeRange (kPreviewLines, lines.size());
        text = lines.joinIntoString ("\n");
        shortened = true;
    }
    if (text.length() > kPreviewChars)
    {
        text = text.substring (0, kPreviewChars);
        shortened = true;
    }
    if (shortened)
        text += " ...";
    return shortened;
}

// Proposals quote the client. The box would wrap a long line and the row below would stand there like SQN's own words, so
// the line is broken here and every part that goes on carries the mark. SQN's own sentences are left to the box.
juce::String markedRows (const juce::String& text, const juce::Font& font, int width)
{
    const juce::String mark ("  | ");
    const auto fits = [&] (const juce::String& s) { return juce::GlyphArrangement::getStringWidth (font, s) <= static_cast<float> (width); };
    juce::StringArray own;
    for (const auto id : { Text::mcp_whole_sound, Text::mcp_undo_change, Text::mcp_no_change, Text::mcp_blocks_changed, Text::mcp_other_changed,
                           Text::mcp_new_sound, Text::mcp_new_rest, Text::mcp_incomplete })
        own.addLines (tr (id));
    juce::StringArray rows;
    for (const auto& line : juce::StringArray::fromLines (text))
    {
        if (own.contains (line))
        {
            rows.add (line);
            continue;
        }
        auto prefix = line.startsWith (mark) ? mark : juce::String();
        auto rest = line.substring (prefix.length());
        while (rest.length() > 1)
        {
            // Never measures much more than a row: a formula of thousands of characters would else take seconds.
            int reach = 32;
            while (reach < rest.length() && fits (prefix + rest.substring (0, reach)))
                reach *= 2;
            if (reach >= rest.length() && fits (prefix + rest))
                break;
            int low = 1, high = juce::jmin (reach, rest.length()) - 1;  // the most characters that fit, one at least
            while (low < high)
            {
                const int mid = (low + high + 1) / 2;
                if (fits (prefix + rest.substring (0, mid)))
                    low = mid;
                else
                    high = mid - 1;
            }
            const int blank = rest.substring (0, low + 1).lastIndexOfChar (' ');
            const int end = blank > 0 ? blank : low;
            rows.add (prefix + rest.substring (0, end).trimEnd());
            rest = rest.substring (end).trimStart();
            prefix = mark;
        }
        rows.add (prefix + rest);
    }
    return rows.joinIntoString ("\n");
}

int textHeight (const juce::String& text, const juce::Font& font, int width)
{
    juce::AttributedString a;
    a.append (text, font, juce::Colours::black);  // theme-exempt: measured, never drawn
    a.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout layout;
    layout.createLayout (a, static_cast<float> (juce::jmax (20, width)));
    return juce::roundToInt (std::ceil (layout.getHeight()));
}
}  // namespace

McpBadge mcpBadge (const McpState& s)
{
    McpBadge b;
    const auto waiting = std::count_if (s.proposals.begin(), s.proposals.end(), [] (const auto& p) { return p.state == sqn::mcp::ProposalState::Waiting; });
    long long last = 0;
    for (const auto& e : s.log)
        if (e.status == 200 && ! e.what.empty())  // only requests that passed the token
            last = juce::jmax (last, e.unixMs);
    if (waiting > 0)
    {
        b.text = tr (Text::mcp_badge_waiting, { { "n", juce::String (static_cast<int> (waiting)) } });
        b.warn = true;
    }
    else if (s.louder > 0.0)
    {
        b.text = tr (Text::mcp_badge_louder);
        b.warn = true;
    }
    else if (s.access && (! s.server.problem.empty() || ! s.server.warning.empty()))
    {
        b.text = tr (Text::mcp_badge_problem);
        b.warn = true;
    }
    else if (s.access)
        b.text = tr (last != 0 && s.nowMs - last < kMcpConnectedMs ? Text::mcp_badge_connected : Text::mcp_badge_on);
    b.lit = last != 0 && s.nowMs - last < kMcpActiveMs;
    return b;
}

// The scrolled part: components in rows, laid out top to bottom.
class McpPanel::Body : public juce::Component
{
public:
    struct Cell
    {
        juce::Component* component;
        int width;  // 0: takes what is left
    };
    struct Row
    {
        std::vector<Cell> cells;
        std::function<int (int width)> height;
        int gapAfter = kGap;
    };

    template <typename T> T* own (T* c, const juce::String& id = {})
    {
        owned.add (c);
        c->setComponentID (id);
        addAndMakeVisible (c);
        return c;
    }
    juce::Label* label (const juce::String& text, juce::Colour colour, const juce::String& id = {}, bool bold = false)
    {
        auto* l = own (new juce::Label ({}, text), id);
        l->setFont (uiFont (13.0f, bold));
        l->setColour (juce::Label::textColourId, colour);
        l->setJustificationType (juce::Justification::topLeft);
        l->setMinimumHorizontalScale (1.0f);
        rows.push_back ({ { { l, 0 } }, [text, font = uiFont (13.0f, bold)] (int w) { return textHeight (text, font, w - 10) + 4; } });
        return l;
    }
    juce::TextButton* button (const juce::String& text, const juce::String& id, std::function<void()> onClick)
    {
        auto* b = own (new juce::TextButton (text), id);
        b->onClick = std::move (onClick);
        b->setMouseClickGrabsKeyboardFocus (false);  // Tab reaches it; a click leaves the keys where they are
        return b;
    }
    juce::ToggleButton* toggle (const juce::String& text, const juce::String& id, bool on, std::function<void (bool)> changed)
    {
        auto* b = own (new juce::ToggleButton (text), id);
        b->setToggleState (on, juce::dontSendNotification);
        b->setColour (juce::ToggleButton::textColourId, col::text());
        b->setColour (juce::ToggleButton::tickColourId, col::accent());
        b->setColour (juce::ToggleButton::tickDisabledColourId, col::dim());
        b->setMouseClickGrabsKeyboardFocus (false);
        b->onClick = [b, f = std::move (changed)] { f (b->getToggleState()); };
        rows.push_back ({ { { b, 0 } }, [] (int) { return kRow; } });
        return b;
    }
    // Plain text that can be selected: what a client wrote never becomes anything else.
    juce::TextEditor* field (const juce::String& text, const juce::String& id, bool monospaced)
    {
        auto* e = own (new juce::TextEditor(), id);
        e->setMultiLine (true, true);
        e->setReadOnly (true);
        e->setCaretVisible (false);
        e->setScrollbarsShown (true);
        e->setFont (monospaced ? mono (12.0f) : uiFont (13.0f));
        e->setColour (juce::TextEditor::textColourId, col::text());
        e->setText (text, false);
        return e;
    }
    void row (std::vector<Cell> cells, int height = kRow, int gapAfter = kGap)
    {
        rows.push_back ({ std::move (cells), [height] (int) { return height; }, gapAfter });
    }
    void space (int height) { rows.push_back ({ {}, [height] (int) { return height; }, 0 }); }

    int layout (int width)
    {
        int y = kGap;
        for (const auto& r : rows)
        {
            const int h = r.height (width);
            int fixed = 0, flexible = 0;
            for (const auto& c : r.cells)
                (c.width > 0 ? fixed : flexible) += c.width > 0 ? c.width : 1;
            const int gaps = kGap * juce::jmax (0, static_cast<int> (r.cells.size()) - 1);
            const int rest = flexible > 0 ? (width - fixed - gaps) / flexible : 0;
            int x = 0;
            for (const auto& c : r.cells)
            {
                const int w = c.width > 0 ? c.width : rest;
                c.component->setBounds (x, y, w, h);
                x += w + kGap;
            }
            y += h + r.gapAfter;
        }
        return y;
    }

    juce::OwnedArray<juce::Component> owned;
    std::vector<Row> rows;
};

McpPanel::McpPanel (McpHost& h, std::function<void()> close, std::function<void()> help) : host (h), onClose (std::move (close)), onHelp (std::move (help))
{
    copyText = [] (const juce::String& t) { juce::SystemClipboard::copyTextToClipboard (t); };
    setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);
    closeButton.onClick = [this] { if (onClose) onClose(); };
    helpButton.onClick = [this] { if (onHelp) onHelp(); };
    tabProposals.onClick = [this] { showPage (Page::Proposals); };
    tabSetup.onClick = [this] { showPage (Page::Setup); };
    tabLog.onClick = [this] { showPage (Page::Log); };
    for (auto* b : { &closeButton, &helpButton, &tabProposals, &tabSetup, &tabLog })
    {
        b->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    closeButton.setComponentID ("close");
    helpButton.setComponentID ("help");
    tabProposals.setComponentID ("tabProposals");
    tabSetup.setComponentID ("tabSetup");
    tabLog.setComponentID ("tabLog");
    addAndMakeVisible (title);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (12);
    addAndMakeVisible (view);
    state = host.mcpState();
    retext();
}

McpPanel::~McpPanel() { view.setViewedComponent (nullptr, false); }

void McpPanel::showPage (Page p)
{
    if (p != current)
    {
        tokenShown = askRenew = askConfirmOff = false;  // the token is hidden again when the page is left
        note = {};
        view.setViewPosition (0, 0);
    }
    current = p;
    built = {};
    refresh();
}

void McpPanel::retext()
{
    title.setText (tr (Text::mcp_title), juce::dontSendNotification);
    title.setFont (uiFont (17.0f, true));
    title.setColour (juce::Label::textColourId, col::accent());
    closeButton.setButtonText (tr (Text::mcp_close));
    helpButton.setButtonText (tr (Text::mcp_help));
    helpButton.setTooltip (tr (Text::mcp_help_tooltip));
    tabSetup.setButtonText (tr (Text::mcp_tab_setup));
    tabLog.setButtonText (tr (Text::mcp_tab_log));
    note = {};
    built = {};
    refresh();
}

juce::String McpPanel::signature (const McpState& s) const
{
    juce::String o;
    for (const bool flag : { s.access, s.audio, s.confirm, s.basic, s.server.running, s.server.starting, tokenShown, askRenew, askConfirmOff })
        o << (flag ? "1" : "0");
    o << static_cast<int> (current) << "," << s.server.port << "," << utf8 (s.server.problem) << utf8 (s.server.warning) << note << getWidth() << "x" << getHeight();
    for (const auto& p : s.proposals)
        o << utf8 (p.id) << static_cast<int> (p.state) << static_cast<int> (p.measure) << (p.failed ? "!" : "") << p.louderDb << (expanded.count (p.id) != 0 ? "+" : "-");
    for (const auto& p : s.proposals)
        o << (p.newSound ? "n" : "-");
    o << s.louder << "," << static_cast<int> (s.droppedChanges) << "," << static_cast<int> (s.guarded) << static_cast<int> (s.releaseMeasure) << s.releaseRiseDb << ":" << static_cast<juce::int64> (s.releaseMeasured);
    if (current == Page::Log && ! s.log.empty())
        o << static_cast<int> (s.log.size()) << juce::String (static_cast<juce::int64> (s.log.back().unixMs)) << s.log.back().count;
    return o;
}

void McpPanel::refresh()
{
    state = host.mcpState();
    const auto waiting = std::count_if (state.proposals.begin(), state.proposals.end(), [] (const auto& p) { return p.state == sqn::mcp::ProposalState::Waiting; });
    tabProposals.setButtonText (waiting > 0 ? tr (Text::mcp_tab_proposals_n, { { "n", juce::String (static_cast<int> (waiting)) } }) : tr (Text::mcp_tab_proposals));
    tabProposals.setToggleState (current == Page::Proposals, juce::dontSendNotification);
    tabSetup.setToggleState (current == Page::Setup, juce::dontSendNotification);
    tabLog.setToggleState (current == Page::Log, juce::dontSendNotification);
    juce::String list = state.louder > 0.0 ? "!" : "";
    if (state.guarded)
        list << "guard" << static_cast<int> (state.releaseMeasure) << ":" << static_cast<juce::int64> (state.releaseMeasured) << ";";
    for (const auto& p : state.proposals)
        list << utf8 (p.id) << static_cast<int> (p.state) << static_cast<int> (p.measure) << ";";
    if (list != listed)
    {
        listed = list;
        quietUntil = clockMs() + kQuietMs;
    }
    const auto now = signature (state);
    if (now != built && getWidth() > 0)
    {
        built = now;
        rebuild();
    }
}

void McpPanel::rebuild()
{
    const auto scroll = view.getViewPosition();
    // Which part had the keyboard: it gets it back, so using the keys survives a rebuild.
    juce::String focused, focusedKey;  // a button of a proposal goes by the proposal, never by its place in the list
    if (auto* f = juce::Component::getCurrentlyFocusedComponent(); f != nullptr && body != nullptr && body->isParentOf (f))
    {
        focusedKey = f->getProperties()["key"].toString();
        focused = focusedKey.isEmpty() ? f->getComponentID() : juce::String();
    }
    view.setViewedComponent (nullptr, false);
    body = std::make_unique<Body>();
    if (current == Page::Proposals)
        buildProposals (state);
    else if (current == Page::Setup)
        buildSetup (state);
    else
        buildLog (state);
    const int width = view.getWidth() - view.getScrollBarThickness() - 4;
    const int height = body->layout (width);
    body->setSize (width, height);
    view.setViewedComponent (body.get(), false);
    view.setViewPosition (scroll);
    if (focused.isNotEmpty())
        if (auto* f = find (focused); f != nullptr && f->isShowing())
            f->grabKeyboardFocus();
    if (focusedKey.isNotEmpty())
        for (auto* c : body->owned)
            if (c->getProperties()["key"].toString() == focusedKey && c->isShowing() && c->isEnabled())
                c->grabKeyboardFocus();
}

void McpPanel::buildProposals (const McpState& s)
{
    auto& b = *body;
    b.toggle (tr (Text::mcp_confirm), "confirm", s.confirm, [this] (bool on)
    {
        if (on)
        {
            host.setMcpSwitch (McpSwitch::Confirm, true);
            askConfirmOff = false;
        }
        else
            askConfirmOff = true;  // switching it off asks once more
        built = {};
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<McpPanel> (this)] { if (safe != nullptr) safe->refresh(); });
    });
    const auto later = [this]  // a button rebuilds the page it sits on: not from inside its own click
    {
        built = {};
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<McpPanel> (this)] { if (safe != nullptr) safe->refresh(); });
    };
    if (askConfirmOff)
    {
        b.label (tr (Text::mcp_confirm_ask), col::warn(), "confirmAsk");
        auto* yes = b.button (tr (Text::mcp_confirm_yes), "confirmYes", [this, later] { host.setMcpSwitch (McpSwitch::Confirm, false); askConfirmOff = false; later(); });
        auto* no = b.button (tr (Text::mcp_cancel), "confirmNo", [this, later] { askConfirmOff = false; later(); });
        b.row ({ { yes, 0 }, { no, 110 } });
    }
    else if (! s.confirm)
        b.label (tr (Text::mcp_confirm_off_note), col::warn(), "confirmOffNote");
    if (! s.access)
        b.label (tr (Text::mcp_access_off_note), col::dim(), "offNote");
    const int width = getWidth() - 56;
    // Rows whose text comes and goes keep the height of the longest one: nothing below them moves under the mouse.
    const auto steady = [&b] (const juce::String& text, juce::Colour colour, const juce::String& id, std::initializer_list<juce::String> possible)
    {
        b.label (text, colour, id);
        const std::vector<juce::String> all (possible);
        b.rows.back().height = [all, font = uiFont (13.0f)] (int w)
        {
            int h = 0;
            for (const auto& t : all)
                h = juce::jmax (h, textHeight (t, font, w - 10));
            return h + 4;
        };
    };
    if (s.guarded)
    {
        b.label (tr (Text::mcp_guard), col::warn(), "guard");
        const auto louder = tr (Text::mcp_guard_louder, { { "db", juce::String (s.releaseRiseDb, 1) } });
        const auto line = s.releaseMeasure == sqn::mcp::Measure::Pending ? tr (Text::mcp_measuring)
                        : s.releaseMeasure == sqn::mcp::Measure::Failed  ? tr (Text::mcp_guard_failed)
                        : s.releaseRiseDb >= 3.0                          ? louder
                                                                          : tr (Text::mcp_guard_same);
        steady (line, s.releaseMeasure == sqn::mcp::Measure::Done && s.releaseRiseDb < 3.0 ? col::dim() : col::warn(), "guardLine",
                { tr (Text::mcp_measuring), tr (Text::mcp_guard_failed), louder, tr (Text::mcp_guard_same) });
        auto* keep = b.button (tr (Text::mcp_keep), "keep", [this, later, measured = s.releaseMeasured]
        {
            if (clockMs() < quietUntil)
                return;
            host.keepSound (measured);
            later();
        });
        keep->setEnabled (s.releaseMeasure != sqn::mcp::Measure::Pending);
        b.row ({ { keep, 180 } });
    }
    if (s.louder > 0.0)
    {
        b.label (tr (Text::mcp_notice, { { "db", juce::String (s.louder, 1) } }), col::warn(), "notice");
        b.row ({ { b.button (tr (Text::mcp_notice_ok), "noticeOk", [this, later] { host.dismissLouderNotice(); later(); }), 180 } });
    }
    if (s.proposals.empty())
    {
        if (note.isNotEmpty())
            b.label (note, col::warn(), "note");
        b.label (tr (Text::mcp_no_proposals), col::dim(), "empty");
        return;
    }
    // One row: how proposals work, or the answer to the last click in its place.
    const bool newSounds = std::any_of (s.proposals.begin(), s.proposals.end(), [] (const auto& p) { return p.newSound; });
    const auto how = tr (newSounds ? Text::mcp_proposals_note_new : Text::mcp_proposals_note);
    steady (note.isEmpty() ? how : note, note.isEmpty() ? col::dim() : col::warn(), note.isEmpty() ? "hint" : "note",
            { how, tr (Text::mcp_state_busy), tr (Text::mcp_state_failed), tr (Text::mcp_state_expired), tr (Text::mcp_state_revoked), tr (Text::mcp_incomplete),
              tr (Text::mcp_list_changed) });
    int n = 0;
    bool decided = false;
    for (const auto& p : s.proposals)
    {
        // A decided proposal keeps its place and its size: only the buttons give way to what became of it.
        const auto index = juce::String (n++);
        const auto key = utf8 (p.id);
        const bool waiting = p.state == sqn::mcp::ProposalState::Waiting;
        const auto what = tr (Text::mcp_proposal_title,
                              { { "client", clientName (p.client) }, { "what", p.newSound ? tr (Text::mcp_tool_save_new) : toolName (p.tool) } });
        b.space (4);
        b.label (what, waiting ? col::text() : col::dim(), "title" + index, true);

        const bool complete = p.before != nullptr && p.after != nullptr;
        const bool gainUp = complete && p.after->setting (sqn::Setting::PatchGainDb) > p.before->setting (sqn::Setting::PatchGainDb) + 0.05;
        juce::String loud;
        if (p.measure == sqn::mcp::Measure::Pending)
            loud = tr (Text::mcp_measuring);
        else if (p.measure == sqn::mcp::Measure::Failed)
            loud = tr (Text::mcp_measure_failed);
        else if (p.louderDb > 0.0)
            loud = tr (Text::mcp_louder_measured, { { "db", juce::String (p.louderDb, 1) } });
        else if (gainUp)
            loud = tr (Text::mcp_louder);
        else
            loud = tr (Text::mcp_measure_quiet);
        const bool warns = p.measure == sqn::mcp::Measure::Failed || p.louderDb > 0.0 || gainUp;
        if (p.newSound)  // not compared with the playing sound: it was matched to the factory level
        {
            const auto level = tr (Text::mcp_new_level, { { "lufs", juce::String (p.lufs, 1) } });
            steady (level, col::dim(), "louder" + index, { level });
        }
        else
            steady (loud, warns ? col::warn() : col::dim(), "louder" + index,
                    { tr (Text::mcp_measuring), tr (Text::mcp_measure_failed), tr (Text::mcp_louder_measured, { { "db", "100.0" } }), tr (Text::mcp_louder),
                      tr (Text::mcp_measure_quiet) });

        auto shown = proposalText (p);
        const auto text = shown;
        const bool longText = cut (shown);
        const bool open = expanded.count (p.id) != 0;
        if (open)
            shown = text;
        shown = markedRows (shown, uiFont (13.0f), width - 32);  // room for the box's edges
        auto* field = b.field (shown, "change" + index, false);
        // As high as its text: everything shown can be read without scrolling inside the box.
        field->setBounds (0, 0, width, 30);
        b.row ({ { field, 0 } }, juce::jmax (30, field->getTextHeight() + 12));
        if (longText)
            b.label (tr (Text::mcp_read_first), col::dim(), "readFirst" + index);

        const auto toggleAll = [this, id = p.id, later]
        {
            if (expanded.erase (id) == 0)
            {
                expanded.insert (id);
                seen.insert (id);
            }
            later();
        };
        std::vector<Body::Cell> cells;
        if (waiting)
        {
            auto* yes = b.button (tr (Text::mcp_accept), "accept" + index, [this, id = p.id, later]
            {
                if (clockMs() < quietUntil)
                {
                    note = tr (Text::mcp_list_changed);
                    later();
                    return;
                }
                const auto r = host.acceptProposal (id);
                quietUntil = clockMs() + kQuietMs;
                note = r == sqn::mcp::AcceptStatus::Busy         ? tr (Text::mcp_state_busy)
                       : r == sqn::mcp::AcceptStatus::Failed     ? tr (Text::mcp_state_failed)
                       : r == sqn::mcp::AcceptStatus::Expired    ? tr (Text::mcp_state_expired)
                       : r == sqn::mcp::AcceptStatus::Revoked    ? tr (Text::mcp_state_revoked)
                       : r == sqn::mcp::AcceptStatus::Incomplete ? tr (Text::mcp_incomplete)
                                                                 : juce::String();
                later();
            });
            auto* no = b.button (tr (Text::mcp_reject), "reject" + index, [this, id = p.id, later]
            {
                host.rejectProposal (id);
                quietUntil = clockMs() + kQuietMs;
                note = {};
                later();
            });
            yes->setEnabled (complete && p.measure != sqn::mcp::Measure::Pending && (! longText || seen.count (p.id) != 0));
            yes->getProperties().set ("key", "accept:" + key);
            no->getProperties().set ("key", "reject:" + key);
            cells = { { yes, 110 }, { no, 100 } };
        }
        else
        {
            decided = true;
            auto* became = b.own (new juce::Label ({}, tr (p.failed                                         ? Text::mcp_state_failed
                                                           : p.state == sqn::mcp::ProposalState::Accepted ? Text::mcp_state_accepted
                                                           : p.state == sqn::mcp::ProposalState::Rejected ? Text::mcp_state_rejected
                                                           : p.revoked                                    ? Text::mcp_state_revoked
                                                           : p.timedOut                                   ? Text::mcp_state_timeout
                                                                                                          : Text::mcp_state_expired)),
                                  "state" + index);
            became->setFont (uiFont (13.0f));
            became->setColour (juce::Label::textColourId, col::dim());
            cells = { { became, 216 } };
        }
        if (longText)
        {
            auto* all = b.button (tr (open ? Text::mcp_show_less : Text::mcp_show_all), "all" + index, toggleAll);
            all->getProperties().set ("key", "all:" + key);
            cells.push_back ({ all, 0 });
        }
        b.row (std::move (cells));
    }
    if (decided)
    {
        auto* clear = b.button (tr (Text::mcp_clear), "clear", [this, later] { host.clearDecidedProposals(); note = {}; later(); });
        b.row ({ { clear, 180 } });
    }
}

void McpPanel::buildSetup (const McpState& s)
{
    auto& b = *body;
    const auto later = [this]
    {
        built = {};
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<McpPanel> (this)] { if (safe != nullptr) safe->refresh(); });
    };
    b.toggle (tr (Text::mcp_access), "access", s.access, [this, later] (bool on) { host.setMcpSwitch (McpSwitch::Access, on); tokenShown = askRenew = false; later(); });
    b.label (tr (Text::mcp_privacy), col::dim(), "privacy");
    const auto renewRows = [this, &b, later]  // beside the port warning if there is one, else at the end of the steps
    {
        if (askRenew)
        {
            b.label (tr (Text::mcp_renew_ask), col::warn(), "renewAsk");
            auto* yes = b.button (tr (Text::mcp_renew_yes), "renewYes", [this, later]
            {
                note = tr (host.renewMcpToken() ? Text::mcp_renewed : Text::mcp_renew_failed);
                askRenew = tokenShown = false;
                view.setViewPosition (0, 0);
                later();
            });
            auto* no = b.button (tr (Text::mcp_cancel), "renewNo", [this, later] { askRenew = false; later(); });
            b.row ({ { yes, 0 }, { no, 110 } });
        }
        else
            b.row ({ { b.button (tr (Text::mcp_renew), "renew", [this, later] { askRenew = true; later(); }), 180 } });
    };
    if (! s.access)
        b.label (tr (Text::mcp_status_off), col::dim(), "status");
    else if (! s.server.problem.empty())
        b.label (tr (s.server.problem == "no free port" ? Text::mcp_problem_port : s.server.problem == "no token file" ? Text::mcp_problem_token : Text::mcp_problem_other),
                 col::error(), "status");
    else if (! s.server.running)
        b.label (tr (Text::mcp_status_starting), col::dim(), "status");
    else
        b.label (tr (Text::mcp_status_running), col::good(), "status");
    if (s.access && ! s.server.warning.empty())
    {
        b.label (tr (Text::mcp_warn_port, { { "wished", juce::String (s.wishedPort) }, { "port", juce::String (s.server.port) } }), col::warn(), "warning");
        renewRows();
    }
    if (note.isNotEmpty())
        b.label (note, col::accent(), "note");

    if (s.access && s.server.running)
    {
        const auto address = "http://127.0.0.1:" + juce::String (s.server.port) + "/mcp";
        b.label (tr (Text::mcp_step1), col::text());
        b.label (tr (Text::mcp_step2), col::text());
        auto* addressField = b.field (address, "address", true);
        auto* copyAddress = b.button (tr (Text::mcp_copy), "copyAddress", [this, address, later] { copy (address); later(); });
        b.row ({ { addressField, 0 }, { copyAddress, 90 } });
        b.label (tr (Text::mcp_step3), col::text());
        auto* token = b.field (tokenShown ? juce::String (host.mcpToken()) : juce::String::repeatedString ("*", 24), "token", true);
        auto* reveal = b.button (tr (tokenShown ? Text::mcp_hide_token : Text::mcp_show_token), "reveal", [this, later] { tokenShown = ! tokenShown; later(); });
        b.row ({ { token, 0 }, { reveal, 90 } }, tokenShown ? 44 : kRow);
        auto* copyToken = b.button (tr (Text::mcp_copy), "copyToken", [this, later] { copy (juce::String (host.mcpToken())); later(); });
        auto* copyHeader = b.button (tr (Text::mcp_copy_header), "copyHeader", [this, later] { copy ("Bearer " + juce::String (host.mcpToken())); later(); });
        b.row ({ { copyToken, 110 }, { copyHeader, 0 } });
        b.label (tr (Text::mcp_token_secret), col::dim());
        b.label (tr (Text::mcp_step4), col::text());
        b.label (tr (Text::mcp_desktop_note), col::dim());
        if (s.server.warning.empty())
            renewRows();
    }
    b.space (8);
    b.toggle (tr (Text::mcp_audio), "audio", s.audio, [this, later] (bool on) { host.setMcpSwitch (McpSwitch::Audio, on); later(); });
    b.label (tr (Text::mcp_audio_hint), col::dim());
    b.label (tr (Text::mcp_audio_honest), col::dim(), "audioHonest");
    b.space (8);
    b.toggle (tr (Text::mcp_basic), "basic", s.basic, [this, later] (bool on) { host.setMcpSwitch (McpSwitch::Basic, on); later(); });
    b.label (tr (Text::mcp_basic_hint), col::dim(), "basicHint");
}

juce::String McpPanel::logText (const McpState& s) const
{
    juce::StringArray lines;
    for (auto it = s.log.rbegin(); it != s.log.rend(); ++it)
    {
        const auto& e = *it;
        const auto time = juce::Time (static_cast<juce::int64> (e.unixMs)).formatted ("%H:%M:%S");
        const auto who = e.what.empty() ? tr (Text::mcp_log_stranger) : clientName (e.client);
        auto line = time + "  " + who;
        if (! e.what.empty())
            line += "  " + requestName (e.what);
        if (! e.error.empty())
            line += "  " + tr (Text::mcp_log_refused) + " (" + utf8 (e.error) + ")";
        else if (e.status != 200 && e.status != 202)
            line += "  " + tr (Text::mcp_log_refused) + " (" + juce::String (e.status) + ")";
        else
            line += "  " + tr (Text::mcp_log_ok);
        const auto extra = utf8 (e.note);
        if (extra == "proposal")
            line += "  " + tr (Text::mcp_log_proposal);
        else if (extra.startsWith ("louder "))
            line += "  " + tr (Text::mcp_log_louder, { { "db", extra.substring (7) } });
        else if (extra == "audio sent")
            line += "  " + tr (Text::mcp_log_audio);
        else if (extra.startsWith ("saved preset "))
            line += "  " + tr (Text::mcp_log_saved, { { "name", visibleText (extra.substring (13)) } });
        if (e.count > 1)
            line += "  x" + juce::String (e.count);
        lines.add (line);
    }
    if (s.droppedChanges > 0)
        lines.add (tr (Text::mcp_log_dropped, { { "n", juce::String (static_cast<int> (s.droppedChanges)) } }));
    return lines.isEmpty() ? tr (Text::mcp_log_empty) : lines.joinIntoString ("\n");
}

void McpPanel::buildLog (const McpState& s)
{
    auto* field = body->field (logText (s), "log", false);
    body->row ({ { field, 0 } }, juce::jmax (120, view.getHeight() - 3 * kGap));
}

void McpPanel::copy (const juce::String& text)
{
    if (copyText)
        copyText (text);
    note = tr (Text::mcp_copied);
}

void McpPanel::paint (juce::Graphics& g)
{
    g.setColour (col::panel());
    g.fillRoundedRectangle (getLocalBounds().toFloat(), theme().radiusNode);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), theme().radiusNode, theme().borderWidth);
}

void McpPanel::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    auto head = r.removeFromTop (28);
    closeButton.setBounds (head.removeFromRight (96));
    head.removeFromRight (kGap);
    helpButton.setBounds (head.removeFromRight (64));
    title.setBounds (head);
    r.removeFromTop (kGap);
    auto tabs = r.removeFromTop (28);
    const int w = (tabs.getWidth() - 2 * kGap) / 3;
    tabProposals.setBounds (tabs.removeFromLeft (w));
    tabs.removeFromLeft (kGap);
    tabSetup.setBounds (tabs.removeFromLeft (w));
    tabs.removeFromLeft (kGap);
    tabLog.setBounds (tabs);
    r.removeFromTop (kGap);
    view.setBounds (r);
    built = {};
    refresh();
}

bool McpPanel::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey)
        return false;  // the editor has the others (undo, the app's keyboard)
    if (onClose)
        onClose();
    return true;
}

juce::Component* McpPanel::find (const juce::String& id)
{
    for (juce::Component* c : { static_cast<juce::Component*> (&closeButton), static_cast<juce::Component*> (&helpButton), static_cast<juce::Component*> (&tabProposals),
                                static_cast<juce::Component*> (&tabSetup), static_cast<juce::Component*> (&tabLog) })
        if (id.isNotEmpty() && c->getComponentID() == id)
            return c;
    if (body != nullptr)
        for (auto* c : body->owned)
            if (c->getComponentID() == id)
                return c;
    return nullptr;
}

juce::String McpPanel::shownText() const
{
    juce::StringArray all;
    if (body != nullptr)
        for (auto* c : body->owned)
        {
            if (auto* l = dynamic_cast<juce::Label*> (c))
                all.add (l->getText());
            else if (auto* e = dynamic_cast<juce::TextEditor*> (c))
                all.add (e->getText());
            else if (auto* b = dynamic_cast<juce::Button*> (c))
                all.add (b->getButtonText());
        }
    return all.joinIntoString ("\n");
}
}
