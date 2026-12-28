#include "CanvasView.h"
#include "SidePanels.h"

#include <cmath>

namespace ui
{
namespace
{
using sqn::kHeadH;
constexpr float kPortR = 4.6f;
constexpr int kToolbarH = 32, kHintH = 34;

float textWidth (const juce::Font& f, const juce::String& t)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, t, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}

float distanceToSegment (juce::Point<float> p, juce::Point<float> a, juce::Point<float> b)
{
    const auto ab = b - a;
    const float len2 = ab.x * ab.x + ab.y * ab.y;
    const float t = len2 <= 0.0f ? 0.0f : juce::jlimit (0.0f, 1.0f, ((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / len2);
    return p.getDistanceFrom (a + ab * t);
}
}

juce::Path CanvasView::Geom::path() const
{
    juce::Path p;
    if (line.empty())
        return p;
    p.startNewSubPath (line.front());
    for (size_t i = 1; i < line.size(); ++i)
        p.lineTo (line[i]);
    return p;
}

// The point a share `t` of the way along the line (by length, so that the signal dots move evenly).
juce::Point<float> CanvasView::Geom::at (float t) const
{
    if (line.size() < 2)
        return start();
    float total = 0.0f;
    for (size_t i = 1; i < line.size(); ++i)
        total += line[i - 1].getDistanceFrom (line[i]);
    float left = juce::jlimit (0.0f, 1.0f, t) * total;
    for (size_t i = 1; i < line.size(); ++i)
    {
        const float piece = line[i - 1].getDistanceFrom (line[i]);
        if (left <= piece && piece > 0.0f)
            return line[i - 1] + (line[i] - line[i - 1]) * (left / piece);
        left -= piece;
    }
    return end();
}

struct CanvasView::KnobPopup : juce::Component
{
    KnobPopup (SqnProcessor& p, sqn::CanvasKind k, uint32_t i, std::function<void (const sqn::CommandResult&)> re, MacroLearn& ml) : kind (k), id (i)
    {
        if (kind == sqn::CanvasKind::Macro)
        {
            macro = std::make_unique<ParamControl> (p, sqn::ParamKind::Macro, static_cast<int> (id) - 1, true, std::move (re), ml);
            addAndMakeVisible (*macro);
            return;
        }
        effect = std::make_unique<EffectsPanel> (p, std::move (re));
        effect->setOnly (static_cast<int> (id));
        view.setViewedComponent (effect.get(), false);
        view.setScrollBarsShown (true, false);
        addAndMakeVisible (view);
    }
    void refresh()
    {
        if (macro != nullptr)
            macro->refresh();
        else
            effect->refresh();
    }
    // As large as the controls need; a long list scrolls.
    void fit (juce::Rectangle<int> area)
    {
        if (macro != nullptr)
        {
            setSize (104, ParamControl::kMacroCellHeight + 10);
            return;
        }
        const int h = effect->preferredHeight();
        setSize (juce::jmin (400, area.getWidth()), juce::jmin (h + 10, area.getHeight()));
        effect->setSize (view.getWidth() - (h > view.getHeight() ? view.getScrollBarThickness() : 0), h);
    }
    void resized() override
    {
        const auto r = getLocalBounds().reduced (6, 5);
        if (macro != nullptr)
            macro->setBounds (r);
        else
            view.setBounds (r);
    }
    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (col::raised());
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (col::accent());
        g.drawRoundedRectangle (r, 6.0f, 1.5f);
    }
    const sqn::CanvasKind kind;
    const uint32_t id;
    std::unique_ptr<ParamControl> macro;
    std::unique_ptr<EffectsPanel> effect;
    juce::Viewport view;  // after `effect`: it lets go of the panel first
};

void CanvasView::openControls (sqn::CanvasKind kind, uint32_t id)
{
    if (knob != nullptr && knob->kind == kind && knob->id == id)
        return;
    knob = std::make_unique<KnobPopup> (proc, kind, id, reportError, learn);
    addAndMakeVisible (*knob);
    placeKnob();
}

void CanvasView::closeKnob() { knob.reset(); }

ParamControl* CanvasView::openedKnob() const { return knob != nullptr ? knob->macro.get() : nullptr; }
EffectsPanel* CanvasView::openedEffect() const { return knob != nullptr ? knob->effect.get() : nullptr; }

void CanvasView::placeKnob()
{
    if (knob == nullptr)
        return;
    const auto r = nodeRect (knob->kind, knob->id);
    const auto node = juce::Rectangle<float> (toScreen (r.getTopLeft()), toScreen (r.getBottomRight())).toNearestInt();
    const auto area = canvasArea();
    knob->fit (area);
    knob->setVisible (area.intersects (node));
    // Beside the node, not over it: the second click of a double-click must reach the node.
    constexpr int gap = 4;
    const int w = knob->getWidth(), h = knob->getHeight();
    auto at = juce::Rectangle<int> (node.getCentreX() - w / 2, node.getBottom() + gap, w, h);
    if (at.getBottom() > area.getBottom())
    {
        if (node.getY() - gap - h >= area.getY())
            at.setY (node.getY() - gap - h);
        else
            at.setPosition (node.getX() - gap - w >= area.getX() ? node.getX() - gap - w : node.getRight() + gap, node.getCentreY() - h / 2);
    }
    knob->setBounds (at.constrainedWithin (area));
}

CanvasView::CanvasView (SqnProcessor& p, sqn::curves::CurveSource& cs, std::function<void (const sqn::CommandResult&)> re, MacroLearn& ml)
    : proc (p), learn (ml), reportError (std::move (re)), curveSource (cs)
{
    setWantsKeyboardFocus (true);
    setTitle ("Canvas");
    addAndMakeVisible (fitAllBtn);
    addAndMakeVisible (fitSelBtn);
    addAndMakeVisible (arrangeBtn);
    arrangeBtn.onClick = [this] { arrange(); };
    fitAllBtn.onClick = [this] { fitAll(); };
    fitSelBtn.onClick = [this] { fitSelection(); };
    retext();
    refresh();
}

CanvasView::~CanvasView() { stopTimer(); }

void CanvasView::applyTheme() { updateTimer(); }

void CanvasView::retext()
{
    fitAllBtn.setButtonText (tr (Text::canvas_fit_all));
    fitAllBtn.setTooltip (tr (Text::canvas_fit_all_tooltip));
    fitSelBtn.setButtonText (tr (Text::canvas_fit_selection));
    fitSelBtn.setTooltip (tr (Text::canvas_fit_selection_tooltip));
    arrangeBtn.setButtonText (tr (Text::canvas_arrange));
    arrangeBtn.setTooltip (tr (Text::canvas_arrange_tooltip));
    closeKnob();  // its texts are in the old language
    resized();
    repaint();
}

// ---------------------------------------------------------------- view

juce::Rectangle<int> CanvasView::canvasArea() const { return getLocalBounds().withTrimmedTop (kToolbarH).withTrimmedBottom (kHintH); }

juce::Point<float> CanvasView::toScreen (juce::Point<float> c) const
{
    const auto a = canvasArea().getPosition().toFloat();
    return a + (c - origin) * zoom_;
}
juce::Point<float> CanvasView::toCanvas (juce::Point<float> s) const
{
    const auto a = canvasArea().getPosition().toFloat();
    return origin + (s - a) / zoom_;
}

void CanvasView::resized()
{
    auto bar = getLocalBounds().removeFromTop (kToolbarH).reduced (4, 3);
    const auto fitW = [&] (const juce::TextButton& b) { return juce::jmax (90, static_cast<int> (std::ceil (textWidth (uiFont (13.0f), b.getButtonText()))) + 26); };
    fitAllBtn.setBounds (bar.removeFromLeft (fitW (fitAllBtn)));
    bar.removeFromLeft (6);
    fitSelBtn.setBounds (bar.removeFromLeft (fitW (fitSelBtn)));
    bar.removeFromLeft (6);
    arrangeBtn.setBounds (bar.removeFromLeft (fitW (arrangeBtn)));
    if (needsFit && canvasArea().getWidth() > 50 && canvasArea().getHeight() > 50)
    {
        needsFit = false;
        fitAll();
    }
    placeKnob();
}

juce::Rectangle<float> CanvasView::contentBounds() const
{
    juce::Rectangle<float> r;
    bool first = true;
    for (const auto& v : views)
    {
        r = first ? v.rect : r.getUnion (v.rect);
        first = false;
    }
    return r;
}

void CanvasView::zoomToRect (juce::Rectangle<float> r, float maxZoom)
{
    const auto a = canvasArea().toFloat();
    if (r.isEmpty() || a.isEmpty())
        return;
    const float margin = 24.0f;
    // Readable first: below 0.55 the text is too small, so a wide patch gets that zoom and is panned instead.
    const float fit = juce::jmin ((a.getWidth() - 2 * margin) / r.getWidth(), (a.getHeight() - 2 * margin) / r.getHeight());
    zoom_ = juce::jlimit (0.55f, maxZoom, fit);
    zoom_ = juce::jlimit (kMinZoom, kMaxZoom, zoom_);
    const juce::Point<float> size (a.getWidth() / zoom_, a.getHeight() / zoom_);
    origin.x = r.getWidth() <= size.x ? r.getCentreX() - size.x * 0.5f : r.getX() - margin / zoom_;
    origin.y = r.getHeight() <= size.y ? r.getCentreY() - size.y * 0.5f : r.getY() - margin / zoom_;
    placeKnob();
    repaint();
}

void CanvasView::fitAll() { zoomToRect (contentBounds(), 1.25f); }

void CanvasView::fitSelection()
{
    sqn::CanvasKind k;
    uint32_t id;
    if (selectedNode (k, id))
        zoomToRect (nodeRect (k, id).expanded (12.0f), 1.6f);
}

void CanvasView::arrange()
{
    const auto area = canvasArea().toFloat();
    std::vector<sqn::Command> changes;
    for (const auto& c : sqn::arrangeCanvas (proc.session().document(), area.getWidth(), area.getHeight()))
        changes.push_back (c);
    if (! changes.empty())
    {
        if (const auto r = proc.execute (sqn::makeBatch (std::move (changes))); ! r.ok)
            return;
        refresh();
    }
    fitAll();
}

// The cable under the middle of the dragged node (its inner half, so that passing by does not count), and what dropping there
// would do. A cable where it works comes before a nearer one where it does not.
void CanvasView::findSplice()
{
    hasSplice = false;
    hintText = {};
    const auto* v = viewOf (dragKind, dragId);
    if (v == nullptr)
        return;
    const auto core = v->rect.reduced (v->rect.getWidth() * 0.25f, v->rect.getHeight() * 0.25f);
    const auto centre = v->rect.getCentre();
    const auto& d = proc.session().document();
    float best = 1.0e9f;
    bool bestWorks = false;
    for (const auto& e : graph_.edges)
    {
        if ((e.from.kind == dragKind && e.from.id == dragId) || (e.to.kind == dragKind && e.to.id == dragId))
            continue;
        const auto line = geomOf (e).line;
        float distance = 1.0e9f;
        for (size_t i = 1; i < line.size(); ++i)
            if (core.intersects (juce::Line<float> (line[i - 1], line[i])))
                distance = juce::jmin (distance, distanceToSegment (centre, line[i - 1], line[i]));
        if (distance >= 1.0e9f)
            continue;
        sqn::SplicePlan plan;
        plan.issue = sqn::SpliceIssue::NotHere;
        if (dragKind == sqn::CanvasKind::Slot)
        {
            plan = sqn::planSplice (d, e, dragId);
            if (plan.issue == sqn::SpliceIssue::NotHere)
                continue;
        }
        const bool works = plan.issue == sqn::SpliceIssue::None;
        if (! hasSplice || (works && ! bestWorks) || (works == bestWorks && distance < best))
        {
            best = distance;
            bestWorks = works;
            hasSplice = true;
            spliceEdge = e;
            splice = std::move (plan);
        }
    }
    if (hasSplice)
        hintText = splice.command ? tr (Text::canvas_splice_over, { { "node", nodeName (dragKind, dragId) }, { "from", nodeName (spliceEdge.from.kind, spliceEdge.from.id) }, { "to", nodeName (spliceEdge.to.kind, spliceEdge.to.id) } })
                                  : spliceText (spliceEdge, splice);
}

// What was done, or why it cannot be.
juce::String CanvasView::spliceText (const sqn::GraphEdge& e, const sqn::SplicePlan& p) const
{
    if (dragKind != sqn::CanvasKind::Slot)
        return tr (Text::canvas_splice_only_slots);
    const auto node = nodeName (dragKind, dragId), from = nodeName (e.from.kind, e.from.id), to = nodeName (e.to.kind, e.to.id);
    switch (p.issue)
    {
        case sqn::SpliceIssue::Derived: return tr (Text::canvas_splice_derived);
        case sqn::SpliceIssue::ShaperInput: return tr (Text::canvas_splice_x);
        case sqn::SpliceIssue::TargetReadsIt: return tr (Text::canvas_splice_reads, { { "to", to }, { "node", node } });
        case sqn::SpliceIssue::Rule: return tr (Text::canvas_splice_rule, { { "reason", issueText (p.connect) } });
        case sqn::SpliceIssue::NotHere: return {};
        case sqn::SpliceIssue::None: break;
    }
    auto text = tr (Text::canvas_splice_done, { { "node", node }, { "from", from }, { "to", to } });
    if (p.replaced > 0)  // the formula of the target changed: say how
        text += " " + tr (Text::canvas_splice_replaced, { { "to", to }, { "new", node }, { "old", from }, { "count", juce::String (p.replaced) } });
    if (p.viaX)  // nothing was added to its formula: say what it takes the source as
        text += " " + tr (Text::canvas_splice_via_x, { { "node", node }, { "old", from } });
    if (p.added)
        text += " " + tr (Text::canvas_splice_added, { { "node", node }, { "old", from } });
    return text;
}

bool CanvasView::spliceTarget (sqn::GraphEdge& edge, sqn::SpliceIssue& issue) const
{
    if (! hasSplice)
        return false;
    edge = spliceEdge;
    issue = splice.issue;
    return true;
}

// ---------------------------------------------------------------- context menu

juce::PopupMenu CanvasView::buildMenu (juce::Point<float> screen)
{
    const Hit h = hitAt (screen);
    if (h.kind == Hit::Node)
        selectNode (h.nodeKind, h.nodeId);
    else if (h.kind == Hit::Edge)
        selectEdge (graph_.edges[static_cast<size_t> (h.edge)]);
    return menuFor (h, screen);
}

juce::PopupMenu CanvasView::buildSelectionMenu()
{
    Hit h;
    auto at = canvasArea().toFloat().getCentre();
    if (sel == Sel::Node)
    {
        h.kind = Hit::Node;
        h.nodeKind = selKind;
        h.nodeId = selId;
        at = toScreen (nodeRect (selKind, selId).getCentre());
    }
    else if (sel == Sel::Edge)
        for (size_t i = 0; i < graph_.edges.size(); ++i)
            if (graph_.edges[i] == selEdge)
            {
                h.kind = Hit::Edge;
                h.edge = static_cast<int> (i);
                at = toScreen (geomOf (selEdge).at (0.5f));
            }
    return menuFor (h, at);
}

juce::PopupMenu CanvasView::menuFor (const Hit& h, juce::Point<float> screen)
{
    menuHit = h;
    menuPatch = proc.session().patchRevision();
    menuPoint = toCanvas (screen);
    menuCuts.clear();
    juce::PopupMenu m;
    m.setLookAndFeel (&getLookAndFeel());
    const auto& d = proc.session().document();
    constexpr int kWhy = kCut + 500;  // the line that says why the entry above is off

    // "Disconnect" for one cable.
    auto cut = [&] (const sqn::GraphEdge& e, const juce::String& label)
    {
        sqn::DisconnectIssue issue = sqn::DisconnectIssue::None;
        const bool can = sqn::disconnectCommand (d, e, &issue).has_value();
        menuCuts.push_back (e);
        m.addItem (kCut + static_cast<int> (menuCuts.size()) - 1, label, can);
        if (! can)
            m.addItem (kWhy, tr (issue == sqn::DisconnectIssue::NeedsInput ? Text::canvas_menu_why_input : issue == sqn::DisconnectIssue::ShaperInput ? Text::canvas_menu_why_x : Text::canvas_menu_why_shown), false);
    };
    // Several cables from one node into one place (a macro through two knobs) read the same: offered once.
    std::vector<const sqn::GraphEdge*> offered;
    auto twin = [&] (const sqn::GraphEdge& e)
    {
        for (const auto* o : offered)
            if (o->from == e.from && o->to.kind == e.to.kind && o->to.id == e.to.id && o->kind == e.kind && (e.kind == sqn::EdgeKind::Derived || o->to.fn == e.to.fn))
                return true;
        offered.push_back (&e);
        return false;
    };
    auto cutFrom = [&] (const sqn::GraphEdge& e)
    {
        // The pitch cable and the inputs of a morph node or the pad are named, so that two cables from one node can be told apart.
        auto name = nodeName (e.from.kind, e.from.id);
        if (e.to.fn == sqn::PortFn::MorphA) name += " (A)";
        if (e.to.fn == sqn::PortFn::MorphB) name += " (B)";
        if (e.to.fn >= sqn::PortFn::CornerA && e.to.fn <= sqn::PortFn::CornerD)
            name += juce::String (" (") + juce::String::charToString (static_cast<juce::juce_wchar> ('A' + (static_cast<int> (e.to.fn) - static_cast<int> (sqn::PortFn::CornerA)))) + ")";
        cut (e, tr (e.to.fn == sqn::PortFn::PitchSource ? Text::canvas_menu_cut_pitch_from : Text::canvas_menu_cut_from, { { "name", name } }));
    };

    if (h.kind == Hit::Port)
    {
        bool any = false;
        for (const auto& e : graph_.edges)
            if (e.to == h.port)
            {
                any = true;
                if (! twin (e))
                    cutFrom (e);
            }
            else if (e.from == h.port)
            {
                any = true;
                cut (e, tr (Text::canvas_menu_cut_to, { { "name", nodeName (e.to.kind, e.to.id) } }));
            }
        if (! any)
        {
            m.addItem (kWhy, tr (Text::canvas_menu_cut), false);
            m.addItem (kWhy, tr (Text::canvas_menu_why_none), false);
        }
        m.addSeparator();
    }
    else if (h.kind == Hit::Edge)
    {
        cut (graph_.edges[static_cast<size_t> (h.edge)], tr (Text::canvas_menu_cut));
        m.addSeparator();
    }
    else if (h.kind == Hit::Node)
    {
        if (h.nodeKind == sqn::CanvasKind::Slot)
        {
            const int i = d.slotIndex (h.nodeId);
            if (i >= 0)
            {
                m.addItem (kOpen, tr (Text::canvas_menu_open));
                m.addItem (kSwitch, tr (d.slots[static_cast<size_t> (i)].bypass ? Text::canvas_menu_switch_on : Text::canvas_menu_switch_off));
                const auto plan = sqn::planDeleteSlot (d, h.nodeId);
                m.addItem (kDeleteSlot, tr (Text::canvas_menu_delete_slot), plan.command.has_value());
                if (! plan.command)
                    m.addItem (kWhy, deleteRefusal (plan), false);
                m.addSeparator();
            }
        }
        else if (h.nodeKind == sqn::CanvasKind::Morph)
        {
            m.addItem (kDeleteMorph, tr (Text::canvas_menu_delete_morph));
            m.addSeparator();
        }
        bool any = false;
        for (const auto& e : graph_.edges)
            if (e.to.kind == h.nodeKind && e.to.id == h.nodeId)
            {
                any = true;
                if (! twin (e))
                    cutFrom (e);
            }
        if (any)
            m.addSeparator();
        menuTargets.clear();
        if (h.nodeKind == sqn::CanvasKind::Macro)
        {
            menuTargets = addGoToMenu (m, *this, d, { sqn::TargetKind::Macro, static_cast<int> (h.nodeId) - 1 });
            m.addSeparator();
        }
        m.addItem (kZoom, tr (Text::canvas_fit_selection));
    }
    else
    {
        const bool room = d.slots.size() < static_cast<size_t> (sqn::kNumSlots);
        m.addItem (kAddSlot, tr (Text::canvas_menu_add_slot), room);
        if (! room)
            m.addItem (kWhy, tr (Text::canvas_menu_why_full), false);
        m.addSeparator();
    }
    m.addItem (kArrange, tr (Text::canvas_arrange));
    m.addItem (kShowAll, tr (Text::canvas_fit_all));
    return m;
}

void CanvasView::performMenu (int itemId)
{
    if (proc.session().patchRevision() != menuPatch)  // the host may have changed the preset under the open menu
        return;
    if (applyGoToChoice (*this, menuTargets, itemId))
        return;
    const auto run = [this] (const sqn::Command& cmd)
    {
        const auto r = proc.execute (cmd);
        if (! r.ok && reportError)
            reportError (r);
        refresh();
        return r.ok;
    };
    const auto& d = proc.session().document();
    switch (itemId)
    {
        case kOpen:
            if (onOpenSlot)
                onOpenSlot (menuHit.nodeId);
            break;
        case kSwitch:
            if (const int i = d.slotIndex (menuHit.nodeId); i >= 0)
                run (sqn::SetSlotOption { menuHit.nodeId, sqn::SlotOption::Bypass, d.slots[static_cast<size_t> (i)].bypass ? 0 : 1 });
            break;
        case kDeleteSlot:
            deleteSlot (menuHit.nodeId);
            break;
        case kDeleteMorph:
            selectNode (menuHit.nodeKind, menuHit.nodeId);
            deleteSelection();
            break;
        case kZoom: fitSelection(); break;
        case kArrange: arrange(); break;
        case kShowAll: fitAll(); break;
        case kAddSlot:
        {
            // The same new slot as the button of the slot list, placed where the menu was opened.
            const auto id = d.nextSlotId;
            const float x = juce::jlimit (-sqn::kMaxCanvasCoord, sqn::kMaxCanvasCoord, std::round (menuPoint.x)),
                        y = juce::jlimit (-sqn::kMaxCanvasCoord, sqn::kMaxCanvasCoord, std::round (menuPoint.y));
            if (run (sqn::makeBatch ({ sqn::AddSlot { id, -1, SlotList::newSlot (d) }, sqn::SetNodePos { sqn::CanvasKind::Slot, id, x, y, false } })))
                selectNode (sqn::CanvasKind::Slot, id);
            break;
        }
        default:
            if (const int i = itemId - kCut; i >= 0 && i < static_cast<int> (menuCuts.size()))
                cutEdge (menuCuts[static_cast<size_t> (i)]);
            break;
    }
}

void CanvasView::openMenu (juce::PopupMenu menu, juce::Point<float> screen)
{
    const auto area = localAreaToGlobal (juce::Rectangle<int> (juce::roundToInt (screen.x), juce::roundToInt (screen.y), 1, 1));
    if (showMenu)
    {
        showMenu (*this, std::move (menu), area);
        return;
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (area),
                        [safe = juce::Component::SafePointer<CanvasView> (this)] (int r)
                        {
                            if (safe != nullptr && r != 0)
                                safe->performMenu (r);
                        });
}

// ---------------------------------------------------------------- the small curves

// The values the curves depend on, besides what the curve source compiles (formulas, roles, nodes).
void CanvasView::refreshMiniCurves()
{
    const auto& d = proc.session().document();
    curveSource.update (d);
    std::vector<float> key { static_cast<float> (curveSource.compileCount()), curveHoldSetting(),
                             static_cast<float> (d.setting (sqn::Setting::FilterType)), static_cast<float> (sqn::effectiveSetting (d, sqn::Setting::FilterResonance)) };
    for (int k = 0; k < sqn::kNumKnobs; ++k)
        key.push_back (sqn::curves::effectiveKnob (d, k));
    for (const auto& macro : d.macros)
        key.push_back (macro.value);
    for (const auto& morph : d.morphs)
        key.push_back (morph.pos.value);
    key.push_back (d.xy.x.value);
    key.push_back (d.xy.y.value);
    if (key != miniKey)
    {
        miniKey = std::move (key);
        minis.clear();
    }
}

juce::Rectangle<float> CanvasView::miniRect (uint32_t slot) const
{
    const auto* v = viewOf (sqn::CanvasKind::Slot, slot);
    if (v == nullptr || ! v->node.curve)
        return {};
    return { v->rect.getX() + 7.0f, v->rect.getY() + sqn::kSlotH - 14.0f, v->rect.getWidth() - 14.0f, sqn::kCurveH - 3.0f };
}

const sqn::curves::Curve* CanvasView::miniCurve (uint32_t slot)
{
    refreshMiniCurves();
    const auto& d = proc.session().document();
    const int i = d.slotIndex (slot);
    if (i < 0 || miniRect (slot).isEmpty())
        return nullptr;
    auto it = minis.find (slot);
    if (it == minis.end())
    {
        it = minis.emplace (slot, curveSource.curve (d, i, curveHoldSetting())).first;
        ++miniComputes;
    }
    return &it->second;
}

void CanvasView::paintMini (juce::Graphics& g, const NodeView& v)
{
    const auto box = miniRect (v.node.id);
    if (box.isEmpty() || ! showMiniCurves || zoom_ < kMiniMinZoom)
        return;
    g.setColour (col::curveBg());
    g.fillRoundedRectangle (box, 2.0f);
    const auto& d = proc.session().document();
    const int i = d.slotIndex (v.node.id);
    auto it = minis.find (v.node.id);
    if (it == minis.end() && i >= 0)
    {
        it = minis.emplace (v.node.id, curveSource.curve (d, i, curveHoldSetting())).first;
        ++miniComputes;
    }
    if (it == minis.end() || ! it->second.valid)
        return;
    const auto& c = it->second;
    const auto inner = box.reduced (2.0f, 2.5f);
    const bool stairs = c.role == sqn::Role::Gate || c.role == sqn::Role::NoteIndex;
    juce::Path path;
    float lastY = 0.0f;
    for (int n = 0; n < sqn::curves::kPoints; ++n)
    {
        const float x = inner.getX() + juce::jlimit (0.0f, 1.0f, c.normX (c.x[static_cast<size_t> (n)])) * inner.getWidth();
        const float y = inner.getBottom() - juce::jlimit (0.0f, 1.0f, c.normY (c.y[static_cast<size_t> (n)])) * inner.getHeight();
        if (n == 0)
            path.startNewSubPath (x, y);
        else
        {
            if (stairs)
                path.lineTo (x, lastY);
            path.lineTo (x, y);
        }
        lastY = y;
    }
    // Colour and line style say the signal type, as on the cables.
    const auto type = sqn::signalOf (c.role);
    g.setColour (signalColour (type).withMultipliedAlpha (c.fallback ? 0.45f : 1.0f));
    const juce::PathStrokeType stroke (1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    if (type == sqn::SignalType::Audio)
        g.strokePath (path, stroke);
    else
    {
        const float dashes[2] = { type == sqn::SignalType::Pitch ? 5.0f : 1.6f, type == sqn::SignalType::Pitch ? 2.5f : 2.0f };
        juce::Path dashed;
        stroke.createDashedStroke (dashed, path, dashes, 2);
        g.fillPath (dashed);
    }
}

void CanvasView::zoomAt (juce::Point<float> screen, float factor)
{
    if (! (factor > 0.0f) || ! std::isfinite (factor))
        return;
    const auto before = toCanvas (screen);
    zoom_ = juce::jlimit (kMinZoom, kMaxZoom, zoom_ * factor);
    const auto a = canvasArea().getPosition().toFloat();
    origin = before - (screen - a) / zoom_;  // the canvas point under the cursor stays under it
    placeKnob();
    repaint();
}

void CanvasView::panBy (float dx, float dy)
{
    origin.x -= dx / zoom_;
    origin.y -= dy / zoom_;
    placeKnob();
    repaint();
}

void CanvasView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        zoomAt (e.position, std::exp (juce::jlimit (-0.7f, 0.7f, (w.isReversed ? -1.0f : 1.0f) * w.deltaY * 1.5f)));
        return;
    }
    const float k = 400.0f * (w.isReversed ? -1.0f : 1.0f);
    panBy (w.deltaX * k, w.deltaY * k);
}

// ---------------------------------------------------------------- graph

// Another preset or patch came in under a drag (the host, undo): what was picked up is gone, though its number may exist again.
void CanvasView::dropStaleDrag()
{
    if ((drag != Drag::Cable && drag != Drag::Node) || proc.session().patchRevision() == dragPatch)
        return;
    drag = Drag::None;
    dragMoved = false;
    hasSplice = false;
    checks.clear();
    routedBoxes.clear();
    hintText = {};
}

void CanvasView::refresh()
{
    dropStaleDrag();
    const auto& d = proc.session().document();
    graph_ = sqn::buildGraph (d);
    rebuildViews();
    updateFlow (clockMs());
    if (sel == Sel::Node && graph_.find (selKind, selId) == nullptr)
        sel = Sel::None;
    if (sel == Sel::Edge && std::find (graph_.edges.begin(), graph_.edges.end(), selEdge) == graph_.edges.end())
        sel = Sel::None;
    if (knob != nullptr && graph_.find (knob->kind, knob->id) == nullptr)
        closeKnob();  // no macro drives the effect any more: its node is gone
    if (knob != nullptr)
        knob->refresh();
    placeKnob();
    updateTimer();
    repaint();
}

void CanvasView::rebuildViews()
{
    const auto& d = proc.session().document();
    std::vector<NodeView> next;
    for (const auto& n : graph_.nodes)
    {
        NodeView v;
        v.node = n;
        float w, h;
        sqn::nodeSize (n, w, h);
        const auto p = n.kind == sqn::CanvasKind::Effect ? sqn::effectNodePos (d, graph_, n.id) : sqn::nodePos (d, n.kind, n.id);
        v.rect = { p.x, p.y, w, h };
        if (drag == Drag::Node && n.kind == dragKind && n.id == dragId)
            if (const auto* old = viewOf (n.kind, n.id))
                v.rect = old->rect;  // the node under the mouse keeps its dragged place until the mouse is released
        next.push_back (std::move (v));
    }
    views = std::move (next);
    routeAll();
}

// Views and graph nodes are in the same order, so the router gets one box per node. While a node is dragged its own cables are the
// plain curve (quick, and they follow the hand); the others stay where they are.
void CanvasView::routeAll()
{
    if (views.size() != graph_.nodes.size())
        return;
    if (drag == Drag::Node && dragMoved && graph_.edges == routedEdges && cables.size() == graph_.edges.size())
    {
        for (size_t i = 0; i < graph_.edges.size(); ++i)
        {
            const auto& e = graph_.edges[i];
            const auto* a = viewOf (e.from.kind, e.from.id);
            const auto* b = viewOf (e.to.kind, e.to.id);
            if (a != nullptr && b != nullptr && ((e.from.kind == dragKind && e.from.id == dragId) || (e.to.kind == dragKind && e.to.id == dragId)))
            {
                const auto from = portPos (*a, e.from), to = portPos (*b, e.to);
                cables[i] = sqn::curveCable ({ from.x, from.y }, { to.x, to.y });
                routedBoxes.clear();  // routed anew after the drag, wherever the node ends up
            }
        }
        return;
    }
    std::vector<sqn::Box> boxes;
    for (const auto& v : views)
        boxes.push_back ({ v.rect.getX(), v.rect.getY(), v.rect.getWidth(), v.rect.getHeight() });
    // refresh() also runs when only a value moves (a knob under automation): the same nodes and cables need no new way.
    std::vector<float> key;
    for (const auto& b : boxes)
        key.insert (key.end(), { b.x, b.y, b.w, b.h });
    if (key == routedBoxes && graph_.edges == routedEdges && cables.size() == graph_.edges.size())
        return;
    routedBoxes = std::move (key);
    routedEdges = graph_.edges;
    cables = sqn::routeCables (graph_, boxes);
}

CanvasView::NodeView* CanvasView::viewOf (sqn::CanvasKind k, uint32_t id)
{
    for (auto& v : views)
        if (v.node.kind == k && v.node.id == id)
            return &v;
    return nullptr;
}
const CanvasView::NodeView* CanvasView::viewOf (sqn::CanvasKind k, uint32_t id) const
{
    for (const auto& v : views)
        if (v.node.kind == k && v.node.id == id)
            return &v;
    return nullptr;
}

juce::Rectangle<float> CanvasView::nodeRect (sqn::CanvasKind k, uint32_t id) const
{
    const auto* v = viewOf (k, id);
    return v != nullptr ? v->rect : juce::Rectangle<float>();
}

juce::Point<float> CanvasView::portPos (const NodeView& v, const sqn::PortRef& port) const
{
    const auto p = sqn::portPoint (v.node, { v.rect.getX(), v.rect.getY(), v.rect.getWidth(), v.rect.getHeight() }, port);
    return { p.x, p.y };
}

juce::Point<float> CanvasView::portScreenPos (const sqn::PortRef& p) const
{
    const auto* v = viewOf (p.kind, p.id);
    return v != nullptr ? toScreen (portPos (*v, p)) : juce::Point<float>();
}

CanvasView::Geom CanvasView::geomOf (const sqn::GraphEdge& e) const
{
    Geom g;
    for (size_t i = 0; i < graph_.edges.size() && i < cables.size(); ++i)
        if (graph_.edges[i] == e)
            for (const auto& p : cables[i].line)
                g.line.push_back ({ p.x, p.y });
    return g;
}

bool CanvasView::portConnected (const sqn::PortRef& p) const
{
    for (const auto& e : graph_.edges)
        if (e.from == p || e.to == p)
            return true;
    return false;
}

bool CanvasView::portLit (const sqn::PortRef& p) const
{
    if (drag != Drag::Cable)
        return false;
    for (const auto& c : checks)
        if (c.to == p)
            return c.issue == sqn::ConnectIssue::None;
    return false;
}
bool CanvasView::portGreyed (const sqn::PortRef& p) const
{
    if (drag != Drag::Cable)
        return false;
    for (const auto& c : checks)
        if (c.to == p)
            return c.issue != sqn::ConnectIssue::None;
    return false;
}

// ---------------------------------------------------------------- selection

bool CanvasView::selectedNode (sqn::CanvasKind& k, uint32_t& id) const
{
    k = selKind, id = selId;
    return sel == Sel::Node;
}
bool CanvasView::selectedEdge (sqn::GraphEdge& e) const
{
    e = selEdge;
    return sel == Sel::Edge;
}
void CanvasView::selectNode (sqn::CanvasKind k, uint32_t id)
{
    sel = Sel::Node, selKind = k, selId = id;
    repaint();
}
void CanvasView::selectEdge (const sqn::GraphEdge& e)
{
    sel = Sel::Edge, selEdge = e;
    repaint();
}
void CanvasView::clearSelection()
{
    sel = Sel::None;
    repaint();
}

// ---------------------------------------------------------------- texts

juce::String CanvasView::issueText (sqn::ConnectIssue i)
{
    switch (i)
    {
        case sqn::ConnectIssue::Backward: return tr (Text::canvas_hint_backward);
        case sqn::ConnectIssue::WrongType: return tr (Text::canvas_hint_wrong_type);
        case sqn::ConnectIssue::WrongUnit: return tr (Text::canvas_hint_wrong_unit);
        case sqn::ConnectIssue::NoteIndex: return tr (Text::canvas_hint_note_index);
        case sqn::ConnectIssue::NodeNotAllowed: return tr (Text::canvas_hint_node_not_allowed);
        case sqn::ConnectIssue::PadNeedsCorners: return tr (Text::canvas_hint_pad_needs_corners);
        case sqn::ConnectIssue::AlreadyConnected: return tr (Text::canvas_hint_already);
        case sqn::ConnectIssue::SameNode: return tr (Text::canvas_hint_same_node);
        case sqn::ConnectIssue::None:
        case sqn::ConnectIssue::NotAnOutput:
        case sqn::ConnectIssue::NotAnInput:
        case sqn::ConnectIssue::NoSuchNode: break;
    }
    return tr (Text::canvas_hint_not_input);
}

juce::String CanvasView::signalName (sqn::SignalType t)
{
    return tr (t == sqn::SignalType::Audio ? Text::canvas_legend_audio : t == sqn::SignalType::Pitch ? Text::canvas_legend_pitch : Text::canvas_legend_control);
}

juce::Colour CanvasView::signalColour (sqn::SignalType t) const
{
    return t == sqn::SignalType::Audio ? col::signalAudio() : t == sqn::SignalType::Pitch ? col::signalPitch() : col::signalControl();
}

juce::String CanvasView::nodeName (sqn::CanvasKind k, uint32_t id) const
{
    switch (k)
    {
        case sqn::CanvasKind::Slot: return tr (Text::canvas_name_slot, { { "n", juce::String (proc.session().document().slotIndex (id) + 1) } });
        case sqn::CanvasKind::Morph: return tr (Text::canvas_name_morph, { { "n", juce::String (id) } });
        case sqn::CanvasKind::Macro:
        {
            const auto text = tr (Text::canvas_name_macro, { { "n", juce::String (id) } });
            const sqn::ParamRef ref { sqn::ParamKind::Macro, static_cast<int> (id) - 1 };
            return sqn::paramAlias (proc.session().document(), ref, lang()).empty() ? text : text + " " + controlTitle (proc.session().document(), ref);
        }
        case sqn::CanvasKind::Xy: return tr (Text::canvas_name_xy);
        case sqn::CanvasKind::Output: return tr (Text::canvas_name_output);
        case sqn::CanvasKind::Effect: return effectName (id);
    }
    return {};
}

juce::String CanvasView::portName (const sqn::PortRef& p) const
{
    switch (p.fn)
    {
        case sqn::PortFn::Out: return tr (Text::canvas_port_out);
        case sqn::PortFn::XyPosOut: return tr (Text::canvas_port_xy);
        case sqn::PortFn::Read: return tr (Text::canvas_port_formula);
        case sqn::PortFn::PitchSource: return tr (Text::canvas_port_pitch);
        case sqn::PortFn::MorphA: case sqn::PortFn::CornerA: return "A";
        case sqn::PortFn::MorphB: case sqn::PortFn::CornerB: return "B";
        case sqn::PortFn::CornerC: return "C";
        case sqn::PortFn::CornerD: return "D";
        case sqn::PortFn::MorphPos: return tr (Text::canvas_port_pos);
        case sqn::PortFn::AudioIn: return tr (Text::canvas_port_audio);
        case sqn::PortFn::VoiceIn: return tr (Text::canvas_port_voice);
        case sqn::PortFn::Resonance: return tr (Text::canvas_port_resonance);
        case sqn::PortFn::EffectParam: return effectSettingName (p.param);
    }
    return {};
}

juce::String CanvasView::effectName (uint32_t node) { return tr (node == 1 ? Text::fx_chorus : node == 2 ? Text::fx_delay : Text::fx_reverb); }

// The names the Effects tab gives the controls.
juce::String CanvasView::effectSettingName (int setting)
{
    using S = sqn::Setting;
    static constexpr std::pair<S, Text> names[] = {
        { S::ChorusOn, Text::fx_onoff },
        { S::DelayOn, Text::fx_onoff },
        { S::ReverbOn, Text::fx_onoff },
        { S::ChorusMix, Text::fx_mix },
        { S::DelayMix, Text::fx_mix },
        { S::ReverbMix, Text::fx_mix },
        { S::ChorusRate, Text::fx_chorus_rate },
        { S::ChorusDepth, Text::fx_chorus_depth },
        { S::DelaySync, Text::fx_delay_sync },
        { S::DelayTimeMs, Text::fx_delay_time },
        { S::DelayNote, Text::fx_delay_note },
        { S::DelayFeedback, Text::fx_delay_feedback },
        { S::DelayPingPong, Text::fx_delay_pingpong },
        { S::DelayLowCut, Text::fx_delay_lowcut },
        { S::DelayHighCut, Text::fx_delay_highcut },
        { S::ReverbDecay, Text::fx_reverb_decay },
        { S::ReverbDamping, Text::fx_reverb_damping },
        { S::ReverbPredelay, Text::fx_reverb_predelay },
        { S::ReverbQuality, Text::fx_reverb_quality },
    };
    for (const auto& [s, text] : names)
        if (static_cast<int> (s) == setting)
            return tr (text);
    return {};
}

juce::String CanvasView::hintFor() const
{
    // While a cable is dragged the reason for the greyed-out inputs is shown at once (the forward rule first: it is the one people meet).
    for (const auto& c : checks)
        if (c.issue == sqn::ConnectIssue::Backward)
            return issueText (c.issue);
    return {};
}

// ---------------------------------------------------------------- hit test

CanvasView::Hit CanvasView::hitAt (juce::Point<float> s) const
{
    Hit h;
    const float tol = juce::jmax (8.0f, kPortR * zoom_ * 1.6f);
    float best = tol;
    for (const auto& v : views)
        for (const auto& p : v.node.ports)
        {
            const sqn::PortRef ref { v.node.kind, v.node.id, p.fn, p.param };
            const float dist = toScreen (portPos (v, ref)).getDistanceFrom (s);
            if (dist <= best)
            {
                best = dist;
                h.kind = Hit::Port;
                h.port = ref;
            }
        }
    if (h.kind == Hit::Port)
        return h;
    const auto c = toCanvas (s);
    for (size_t i = views.size(); i-- > 0;)
        if (views[i].rect.contains (c))
        {
            h.kind = Hit::Node;
            h.nodeKind = views[i].node.kind;
            h.nodeId = views[i].node.id;
            return h;
        }
    const float edgeTol = juce::jmax (6.0f, 3.0f * zoom_);
    float bestEdge = edgeTol;
    for (size_t i = 0; i < graph_.edges.size(); ++i)
    {
        const auto g = geomOf (graph_.edges[i]);
        for (size_t k = 1; k < g.line.size(); ++k)
        {
            const float dist = distanceToSegment (s, toScreen (g.line[k - 1]), toScreen (g.line[k]));
            if (dist <= bestEdge)
            {
                bestEdge = dist;
                h.kind = Hit::Edge;
                h.edge = static_cast<int> (i);
            }
        }
    }
    return h;
}

// ---------------------------------------------------------------- mouse

void CanvasView::press (juce::Point<float> s, bool spaceHeld)
{
    grabKeyboardFocus();
    hintText = {};
    dragPatch = proc.session().patchRevision();
    if (spaceHeld)
    {
        drag = Drag::Pan;
        panLast = s;
        repaint();
        return;
    }
    const Hit h = hitAt (s);
    if (knob != nullptr && ! (h.kind == Hit::Node && h.nodeKind == knob->kind && h.nodeId == knob->id))
        closeKnob();
    switch (h.kind)
    {
        case Hit::Port:
        {
            if (sqn::isOutputPort (h.port.fn))
            {
                drag = Drag::Cable;
                cableFrom = h.port;
                cableEnd = s;
                checks = sqn::checkAllInputs (proc.session().document(), h.port);
                hintText = hintFor();
                repaint();
                return;
            }
            for (const auto& e : graph_.edges)  // a click on a connected input selects its cable
                if (e.to == h.port)
                {
                    selectEdge (e);
                    return;
                }
            // an unconnected input: the node under it is meant
            selectNode (h.port.kind, h.port.id);
            return;
        }
        case Hit::Node:
        {
            selectNode (h.nodeKind, h.nodeId);
            if (h.nodeKind == sqn::CanvasKind::Effect)
            {
                openControls (h.nodeKind, h.nodeId);
                return;  // it cannot be dragged: it stands behind everything by itself
            }
            drag = Drag::Node;
            dragKind = h.nodeKind;
            dragId = h.nodeId;
            dragGrab = toCanvas (s) - nodeRect (h.nodeKind, h.nodeId).getPosition();
            dragMoved = false;
            return;
        }
        case Hit::Edge: selectEdge (graph_.edges[static_cast<size_t> (h.edge)]); return;
        case Hit::None:
            clearSelection();
            drag = Drag::Pan;  // the empty canvas can be dragged like a map (a second way next to Space + drag)
            panLast = s;
            return;
    }
}

void CanvasView::dragTo (juce::Point<float> s)
{
    dropStaleDrag();
    switch (drag)
    {
        case Drag::Cable:
        {
            cableEnd = s;
            const Hit h = hitAt (s);
            if (h.kind == Hit::Port && ! sqn::isOutputPort (h.port.fn))
            {
                for (const auto& c : checks)
                    if (c.to == h.port && c.issue != sqn::ConnectIssue::None)
                        hintText = issueText (c.issue);
            }
            else
                hintText = hintFor();
            repaint();
            break;
        }
        case Drag::Node:
        {
            auto* v = viewOf (dragKind, dragId);
            if (v == nullptr)
                break;
            auto p = toCanvas (s) - dragGrab;
            p.x = juce::jlimit (-sqn::kMaxCanvasCoord, sqn::kMaxCanvasCoord, std::round (p.x));
            p.y = juce::jlimit (-sqn::kMaxCanvasCoord, sqn::kMaxCanvasCoord, std::round (p.y));
            if (p != v->rect.getPosition())
            {
                v->rect.setPosition (p);
                dragMoved = true;
                placeKnob();
                routeAll();
                findSplice();
                repaint();
            }
            break;
        }
        case Drag::Pan:
            panBy (s.x - panLast.x, s.y - panLast.y);
            panLast = s;
            break;
        case Drag::None: break;
    }
}

void CanvasView::connect (const sqn::PortRef& from, const sqn::PortRef& to)
{
    const auto& d = proc.session().document();
    sqn::ConnectIssue issue = sqn::ConnectIssue::None;
    const auto cmd = sqn::connectCommand (d, from, to, &issue);
    if (! cmd)
    {
        setHint (issueText (issue));
        return;
    }
    const auto r = proc.execute (*cmd);
    if (! r.ok)
    {
        if (reportError)
            reportError (r);
        return;
    }
    refresh();
    for (const auto& e : graph_.edges)
        if (e.from == from && e.to == to)
            selectEdge (e);
    if (to.fn == sqn::PortFn::Read)
        setHint (tr (Text::canvas_msg_read_added, { { "n", nodeName (to.kind, to.id).fromFirstOccurrenceOf (" ", false, false) }, { "name", nodeName (from.kind, from.id) } }));
    else
        setHint (tr (Text::canvas_msg_connected, { { "from", nodeName (from.kind, from.id) }, { "to", nodeName (to.kind, to.id) } }));
}

void CanvasView::release (juce::Point<float> s)
{
    dropStaleDrag();
    const Drag was = drag;
    drag = Drag::None;
    switch (was)
    {
        case Drag::Cable:
        {
            const Hit h = hitAt (s);
            const auto from = cableFrom;
            checks.clear();
            if (h.kind == Hit::Port && ! sqn::isOutputPort (h.port.fn))
                connect (from, h.port);
            else
                hintText = {};
            repaint();
            break;
        }
        case Drag::Node:
        {
            juce::String done;
            if (! dragMoved && dragKind == sqn::CanvasKind::Macro)
                openKnob (static_cast<int> (dragId) - 1);
            if (dragMoved)
            {
                if (hasSplice)
                    findSplice();  // against the formulas as they are now: something else may have edited one since the last move
                const auto r = nodeRect (dragKind, dragId);
                sqn::Command cmd = sqn::SetNodePos { dragKind, dragId, r.getX(), r.getY(), false };
                if (hasSplice)
                {
                    done = spliceText (spliceEdge, splice);
                    if (splice.command)
                        cmd = sqn::makeBatch ({ cmd, *splice.command });  // place and cables: one undo step
                }
                const auto res = proc.execute (cmd);
                if (! res.ok)
                {
                    if (reportError)
                        reportError (res);
                    done = {};
                }
            }
            dragMoved = false;
            hasSplice = false;
            refresh();
            setHint (done);
            break;
        }
        case Drag::Pan:
        case Drag::None: break;
    }
}

void CanvasView::hover (juce::Point<float> s)
{
    const Hit h = hitAt (s);
    const auto& d = proc.session().document();
    juce::String tip;
    if (h.kind == Hit::Port)
    {
        const auto* port = graph_.port (h.port);
        tip = tr (Text::canvas_port_tooltip, { { "node", nodeName (h.port.kind, h.port.id) }, { "port", portName (h.port) }, { "signal", signalName (port != nullptr ? port->type : sqn::SignalType::Audio) } });
    }
    else if (h.kind == Hit::Node)
    {
        if (h.nodeKind == sqn::CanvasKind::Slot)
        {
            const int i = d.slotIndex (h.nodeId);
            const auto& st = proc.session().status();
            bool err = false, warn = false;
            for (const auto& sp : st.slots)
                err = err || (sp.slot == h.nodeId && ! sp.errors.empty());
            for (const auto id : st.danglingBindings)
                for (const auto& b : d.bindings)
                    warn = warn || (b.id == id && b.slot == h.nodeId);
            tip = tr (Text::canvas_node_slot_tooltip, { { "node", nodeName (h.nodeKind, h.nodeId) }, { "role", i >= 0 ? roleDisplayName (d.slots[static_cast<size_t> (i)].role) : juce::String() },
                                                        { "state", tr (err ? Text::slot_state_error : warn ? Text::slot_state_warn : Text::slot_state_ok) } });
        }
        else if (h.nodeKind == sqn::CanvasKind::Effect)
            tip = tr (Text::canvas_node_effect_tooltip, { { "node", nodeName (h.nodeKind, h.nodeId) } });
        else
            tip = tr (h.nodeKind == sqn::CanvasKind::Morph ? Text::canvas_node_morph_tooltip : h.nodeKind == sqn::CanvasKind::Macro ? Text::canvas_node_macro_tooltip : Text::canvas_node_tooltip, { { "node", nodeName (h.nodeKind, h.nodeId) } });
    }
    else if (h.kind == Hit::Edge)
    {
        const auto& e = graph_.edges[static_cast<size_t> (h.edge)];
        const bool derived = e.kind == sqn::EdgeKind::Derived || e.kind == sqn::EdgeKind::MorphInput || e.kind == sqn::EdgeKind::Corner;
        auto to = nodeName (e.to.kind, e.to.id);
        if (e.to.fn == sqn::PortFn::Resonance || e.to.fn == sqn::PortFn::EffectParam)  // which setting the macro drives
            to += ": " + (e.to.fn == sqn::PortFn::Resonance ? tr (Text::canvas_port_resonance_long) : portName (e.to));
        tip = tr (e.kind == sqn::EdgeKind::ShaperInput ? Text::canvas_edge_tooltip_x : derived ? Text::canvas_edge_tooltip_derived : Text::canvas_edge_tooltip,
                  { { "from", nodeName (e.from.kind, e.from.id) }, { "to", to }, { "signal", signalName (e.type) } });
    }
    if (tip != hoverTip)
        hoverTip = tip;
}

void CanvasView::doubleClick (juce::Point<float> s)
{
    const Hit h = hitAt (s);
    if (h.kind == Hit::Node && h.nodeKind == sqn::CanvasKind::Slot && onOpenSlot)
        onOpenSlot (h.nodeId);
    if (h.kind == Hit::Node && h.nodeKind == sqn::CanvasKind::Macro)
    {
        closeKnob();
        if (auto* nav = findParentComponentOfClass<Navigator>())
            nav->goTo ({ sqn::TargetKind::Macro, static_cast<int> (h.nodeId) - 1 });
    }
    if (h.kind == Hit::Node && h.nodeKind == sqn::CanvasKind::Effect)
    {
        closeKnob();
        const auto* v = viewOf (h.nodeKind, h.nodeId);
        using S = sqn::Setting;
        const auto mix = h.nodeId == 1 ? S::ChorusMix : h.nodeId == 2 ? S::DelayMix : S::ReverbMix;
        int setting = -1;  // the line of the node that was meant
        float best = 0.0f;
        for (const auto& p : v->node.ports)
            if (const float away = std::abs (portPos (*v, { h.nodeKind, h.nodeId, p.fn, p.param }).y - toCanvas (s).y); setting < 0 || away < best)
                setting = p.param, best = away;
        if (auto* nav = findParentComponentOfClass<Navigator>(); nav != nullptr)
            nav->goTo ({ sqn::TargetKind::Setting, setting >= 0 ? setting : static_cast<int> (mix) });
    }
}

sqn::DisconnectIssue CanvasView::cutEdge (const sqn::GraphEdge& e)
{
    const auto& d = proc.session().document();
    sqn::DisconnectIssue issue = sqn::DisconnectIssue::None;
    const auto cmd = sqn::disconnectCommand (d, e, &issue);
    if (! cmd)
    {
        setHint (tr (issue == sqn::DisconnectIssue::NeedsInput ? Text::canvas_hint_needs_input : issue == sqn::DisconnectIssue::ShaperInput ? Text::canvas_hint_x : Text::canvas_hint_derived));
        return issue;
    }
    const auto r = proc.execute (*cmd);
    if (! r.ok)
    {
        if (reportError)
            reportError (r);
        return issue;
    }
    const auto from = e.from, to = e.to;
    sel = Sel::None;
    refresh();
    // A Shaper that also takes the source as `x` keeps the cable.
    const bool kept = std::any_of (graph_.edges.begin(), graph_.edges.end(), [&] (const auto& o) { return o.from == from && o.to == to && o.kind == sqn::EdgeKind::ShaperInput; });
    if (to.fn == sqn::PortFn::Read)
        setHint (tr (kept ? Text::canvas_msg_read_kept_x : Text::canvas_msg_read_removed, { { "n", nodeName (to.kind, to.id).fromFirstOccurrenceOf (" ", false, false) }, { "name", nodeName (from.kind, from.id) } }));
    else
        setHint ({});
    return issue;
}

bool CanvasView::deleteSelection()
{
    if (sel == Sel::Edge)
    {
        cutEdge (selEdge);
        return true;
    }
    if (sel == Sel::Node && selKind == sqn::CanvasKind::Slot)
    {
        deleteSlot (selId);
        return true;
    }
    if (sel == Sel::Node)
    {
        if (const auto cmd = sqn::removeNodeCommand (proc.session().document(), selKind, selId))
        {
            const auto id = selId;
            const auto r = proc.execute (*cmd);
            if (! r.ok && reportError)
                reportError (r);
            else
            {
                sel = Sel::None;
                refresh();
                setHint (tr (Text::canvas_hint_node_removed, { { "n", juce::String (id) } }));
            }
        }
        return true;  // a macro, the pad and the output cannot be removed here: nothing happens, the key is still ours
    }
    return false;
}

// The slot goes, its cables are joined or cut (planDeleteSlot): one command, and the line under the canvas says which.
void CanvasView::deleteSlot (uint32_t id)
{
    if (flushEdits)
        flushEdits();  // a formula typed a moment ago is rewritten too, and must not come back over the result
    const auto plan = sqn::planDeleteSlot (proc.session().document(), id);
    if (! plan.command)
    {
        if (plan.issue != sqn::DeleteIssue::NoSuchSlot)
            setHint (deleteRefusal (plan));
        return;
    }
    // its number and role of now: the slots behind it move up
    const auto& d = proc.session().document();
    const int at = d.slotIndex (id);
    const auto name = nodeName (sqn::CanvasKind::Slot, id);
    const auto role = juce::String (sqn::roleName (d.slots[static_cast<size_t> (at)].role));
    const bool moved = at + 1 < static_cast<int> (d.slots.size());
    const auto r = proc.execute (*plan.command);
    if (! r.ok && reportError)
    {
        reportError (r);
        return;
    }
    clearSelection();
    refresh();
    setHint (deleteText (name, role, moved, plan));
}

juce::String CanvasView::deleteRefusal (const sqn::DeletePlan& p) const
{
    if (p.issue == sqn::DeleteIssue::NodeNeedsIt)
    {
        juce::StringArray names;
        for (const auto k : p.nodes)
            names.add (k == 0 ? nodeName (sqn::CanvasKind::Xy, 1) : nodeName (sqn::CanvasKind::Morph, k));
        return tr (Text::canvas_delete_node, { { "names", names.joinIntoString (", ") } });
    }
    return tr (Text::canvas_delete_refused, { { "reason", p.errors.empty() ? juce::String() : msg (p.errors.front()) } });
}

// Called after the edit: the numbers are the ones the canvas shows now.
juce::String CanvasView::deleteText (const juce::String& name, const juce::String& role, bool moved, const sqn::DeletePlan& p) const
{
    juce::StringArray lines;
    lines.add (tr (Text::canvas_delete_done, { { "node", name }, { "role", role } }));
    if (moved)
        lines.add (tr (Text::canvas_delete_moved));
    for (const auto& e : p.effects)
    {
        const auto to = nodeName (e.target.kind, e.target.id);
        const auto from = nodeName (e.source.kind, e.source.id);
        using K = sqn::DeleteEffect::Kind;
        const auto key = e.kind == K::Joined ? Text::canvas_delete_joined : e.kind == K::Cut ? Text::canvas_delete_cut
                       : e.kind == K::Constant ? Text::canvas_delete_one : e.kind == K::PlainNote ? Text::canvas_delete_note
                       : e.kind == K::Passes ? Text::canvas_delete_passes : Text::canvas_delete_output;
        lines.addIfNotAlreadyThere (tr (key, { { "to", to }, { "from", from } }));
    }
    return lines.joinIntoString (" ");
}

bool CanvasView::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress (juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier, 0))
    {
        auto menu = buildSelectionMenu();
        openMenu (std::move (menu), sel == Sel::Node ? toScreen (nodeRect (selKind, selId).getCentre()) : canvasArea().toFloat().getCentre());
        return true;
    }
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
        return deleteSelection();
    if (k == juce::KeyPress::escapeKey && knob != nullptr)
    {
        closeKnob();
        grabKeyboardFocus();
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- timer (moving signal dots, only while visible)

void CanvasView::updateTimer()
{
    const bool run = isShowing() && theme().signalDots && animateCurvesSetting() && ! graph_.edges.empty();
    if (run && ! isTimerRunning())
        startTimerHz (15);
    else if (! run)
    {
        stopTimer();
        restDots();
    }
}

void CanvasView::restDots()
{
    const bool moved = phase > 0.0f || std::find (flow.begin(), flow.end(), true) != flow.end();
    soundingUntil = levelUntil = 0.0;
    slotUntil.fill (0.0);
    phase = 0.0f;
    flow.assign (graph_.edges.size(), false);
    if (moved)
        repaint (canvasArea());
}

bool CanvasView::updateFlow (double now)
{
    sqn::FlowState s;
    s.sounding = now < soundingUntil;
    s.level = now < levelUntil;
    for (size_t i = 0; i < slotUntil.size(); ++i)
        s.slot[i] = now < slotUntil[i];
    auto next = sqn::flowingEdges (proc.session().document(), graph_, s);
    if (next == flow)
        return false;
    flow = std::move (next);
    return true;
}

void CanvasView::tickDots()
{
    if (! animateCurvesSetting() || ! isShowing())
    {
        updateTimer();
        return;
    }
    const double now = clockMs();
    sqn::LiveState live;
    // Only a fresh snapshot counts: when the host stops calling the plugin, the last one stays and the dots come to rest.
    if (proc.liveSnapshot().read (live) && live.serial != liveSerial)
    {
        liveSerial = live.serial;
        if (live.count == 0)  // the last voice ended: at rest at once, nothing is held over to the next note
        {
            soundingUntil = levelUntil = 0.0;
            slotUntil.fill (0.0);
        }
        for (uint32_t v = 0; v < live.count; ++v)
        {
            const auto& voice = live.voice[v];
            soundingUntil = now + kFlowHoldMs;
            if (voice.level > sqn::kFlowThreshold)
                levelUntil = now + kFlowHoldMs;
            for (size_t i = 0; i < slotUntil.size(); ++i)
                if (std::abs (voice.slot[i]) > sqn::kFlowThreshold)
                    slotUntil[i] = now + kFlowHoldMs;
        }
    }
    const bool changed = updateFlow (now);
    const bool moving = std::find (flow.begin(), flow.end(), true) != flow.end();
    phase = moving ? std::fmod (phase + 0.03f, 1.0f) : 0.0f;
    if (moving || changed)  // once more when the last cable stops, then nothing
        repaint (canvasArea());
}

bool CanvasView::edgeFlows (const sqn::GraphEdge& e) const
{
    for (size_t i = 0; i < graph_.edges.size() && i < flow.size(); ++i)
        if (graph_.edges[i] == e)
            return flow[i];
    return false;
}

// ---------------------------------------------------------------- painting

void CanvasView::paintGrid (juce::Graphics& g, juce::Rectangle<int> area) const
{
    const auto& t = theme();
    if (t.background == sqn::ThemeBackground::None)
        return;
    const float step = juce::jmax (4.0f, t.gridSize) * zoom_;
    if (step < 6.0f)
        return;  // too dense to be a help
    g.setColour (col::gridColour());
    const auto a = area.getPosition().toFloat();
    const float ox = std::fmod (-origin.x * zoom_, step), oy = std::fmod (-origin.y * zoom_, step);
    const float startX = a.x + (ox < 0 ? ox + step : ox), startY = a.y + (oy < 0 ? oy + step : oy);
    if (t.background == sqn::ThemeBackground::Grid)
    {
        for (float x = startX; x < static_cast<float> (area.getRight()); x += step)
            g.fillRect (x, static_cast<float> (area.getY()), 1.0f, static_cast<float> (area.getHeight()));
        for (float y = startY; y < static_cast<float> (area.getBottom()); y += step)
            g.fillRect (static_cast<float> (area.getX()), y, static_cast<float> (area.getWidth()), 1.0f);
        return;
    }
    for (float y = startY; y < static_cast<float> (area.getBottom()); y += step)
        for (float x = startX; x < static_cast<float> (area.getRight()); x += step)
            g.fillRect (x - 1.0f, y - 1.0f, 2.0f, 2.0f);
}

void CanvasView::paintPort (juce::Graphics& g, juce::Point<float> c, sqn::SignalType t, bool filled, int state) const
{
    const auto colour = state == 2 ? col::dim().withAlpha (0.45f) : signalColour (t);
    const float r = kPortR;
    juce::Path shape;
    switch (t)
    {
        case sqn::SignalType::Audio: shape.addEllipse (c.x - r, c.y - r, 2 * r, 2 * r); break;
        case sqn::SignalType::Pitch: shape.addQuadrilateral (c.x, c.y - r * 1.35f, c.x + r * 1.35f, c.y, c.x, c.y + r * 1.35f, c.x - r * 1.35f, c.y); break;
        case sqn::SignalType::Control: shape.addRectangle (c.x - r * 0.9f, c.y - r * 0.9f, r * 1.8f, r * 1.8f); break;
    }
    if (state == 1)
    {
        g.setColour (col::accent());
        juce::Path ring;
        ring.addEllipse (c.x - r * 2.0f, c.y - r * 2.0f, r * 4.0f, r * 4.0f);
        g.strokePath (ring, juce::PathStrokeType (1.8f));
    }
    g.setColour (col::panel());
    g.fillPath (shape);
    g.setColour (colour);
    if (filled || state == 1)
        g.fillPath (shape);
    else
        g.strokePath (shape, juce::PathStrokeType (1.6f));
    if (state == 2)
        g.strokePath (shape, juce::PathStrokeType (1.2f));
}

void CanvasView::paintWireEnd (juce::Graphics& g, juce::Point<float> p, juce::Colour c) const
{
    const float w = theme().wireWidth;
    g.setColour (c);
    switch (theme().wireEnds)
    {
        case sqn::ThemeWireEnds::Round: g.fillEllipse (p.x - w * 1.3f, p.y - w * 1.3f, w * 2.6f, w * 2.6f); break;
        case sqn::ThemeWireEnds::Square: g.fillRect (p.x - w * 1.2f, p.y - w * 1.2f, w * 2.4f, w * 2.4f); break;
        case sqn::ThemeWireEnds::Plug:
            g.fillRoundedRectangle (p.x - w * 2.4f, p.y - w * 1.4f, w * 2.4f, w * 2.8f, 1.5f);
            g.fillRect (p.x - w * 3.6f, p.y - w * 0.5f, w * 1.2f, w);
            break;
    }
}

void CanvasView::paintEdge (juce::Graphics& g, const sqn::GraphEdge& e, bool selected, bool moving) const
{
    const auto geom = geomOf (e);
    const bool derived = e.kind == sqn::EdgeKind::Derived;
    const float width = theme().wireWidth * (derived ? 0.75f : 1.0f);
    const auto colour = signalColour (e.type).withAlpha (derived ? 0.7f : 1.0f);
    const auto path = geom.path();
    if (glowStrength() > 0.0f && theme().glowHalo > 0.0f)  // the halo: a wide, faint stroke behind the cable (no blur needed, so nothing to cache)
    {
        g.setColour (colour.withAlpha (juce::jlimit (0.0f, 1.0f, theme().glowHalo * glowStrength())));
        g.strokePath (path, juce::PathStrokeType (width * 3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    if (selected)
    {
        g.setColour (col::accent());
        g.strokePath (path, juce::PathStrokeType (width + 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (colour);
    if (e.type == sqn::SignalType::Audio)
        g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    else
    {
        juce::Path dashed;
        const float dashes[2] = { e.type == sqn::SignalType::Pitch ? 8.0f : width * 0.8f, e.type == sqn::SignalType::Pitch ? 5.0f : width * 2.2f };
        juce::PathStrokeType (width, juce::PathStrokeType::curved, e.type == sqn::SignalType::Pitch ? juce::PathStrokeType::butt : juce::PathStrokeType::rounded).createDashedStroke (dashed, path, dashes, 2);
        g.fillPath (dashed);
    }
    paintWireEnd (g, geom.start(), colour);
    paintWireEnd (g, geom.end(), colour);
    if (theme().signalDots)  // the signal on its way: three dots along the cable
        for (int k = 0; k < 3; ++k)
        {
            const float t = std::fmod ((moving ? phase : 0.0f) + static_cast<float> (k) / 3.0f, 1.0f);
            const auto p = geom.at (t);
            g.setColour (col::text().withAlpha (0.9f));
            g.fillEllipse (p.x - width * 0.7f, p.y - width * 0.7f, width * 1.4f, width * 1.4f);
        }
}

void CanvasView::paintNode (juce::Graphics& g, const NodeView& v, bool selected)
{
    const auto& n = v.node;
    const auto& d = proc.session().document();
    const auto r = v.rect;
    const float radius = theme().radiusNode;
    const bool stripes = theme().decoration == sqn::ThemeDecoration::HazardStripes;

    if (selected)
    {
        selectionGlow.paint (g, r, radius, col::accent(), theme().glowSelection);
        if (stripes)
            paintDecoration (g, { static_cast<int> (r.getX()), static_cast<int> (r.getBottom()) + 3, static_cast<int> (r.getWidth()), 4 });
    }

    if (n.kind == sqn::CanvasKind::Macro)
    {
        bool used = false;
        for (const auto& e : graph_.edges)
            used = used || (e.from.kind == n.kind && e.from.id == n.id);
        g.setColour (col::panel());
        g.fillRoundedRectangle (r, juce::jmin (radius, 8.0f));
        g.setColour (selected ? col::accent() : used ? col::signalControl() : col::line());
        g.drawRoundedRectangle (r, juce::jmin (radius, 8.0f), selected ? 2.0f : theme().borderWidth);
        g.setColour (used ? col::text() : col::dim());
        const auto id = "m" + juce::String (n.id);
        const auto alias = juce::String::fromUTF8 (sqn::paramAlias (d, { sqn::ParamKind::Macro, static_cast<int> (n.id) - 1 }, lang()).c_str());
        if (alias.isEmpty())
        {
            g.setFont (mono (11.0f, true));
            g.drawText (id, r.withTrimmedRight (8.0f), juce::Justification::centred);
        }
        else  // the node is small: the name on top (shortened), the id under it
        {
            auto text = r.withTrimmedRight (7.0f).withTrimmedLeft (2.0f).reduced (0.0f, 1.0f);
            g.setFont (uiFont (10.0f));
            g.drawText (alias, text.removeFromTop (13.0f), juce::Justification::centred, true);
            g.setColour (col::dim());
            g.setFont (mono (9.0f));
            g.drawText ("(" + id + ")", text, juce::Justification::centred, false);
        }
    }
    else
    {
        g.setColour (col::panel());
        g.fillRoundedRectangle (r, radius);
        const bool filledHead = theme().nodeHead == sqn::ThemeNodeHead::Filled;
        const auto head = r.withHeight (kHeadH);
        const bool accentHead = filledHead && stripes;  // the industrial look: yellow heads with dark text
        if (filledHead)
        {
            juce::Path hp;
            hp.addRoundedRectangle (head.getX(), head.getY(), head.getWidth(), head.getHeight(), radius, radius, true, true, false, false);
            g.setColour (accentHead ? col::accent() : col::raised());
            g.fillPath (hp);
        }
        else
        {
            g.setColour (col::accent().withAlpha (0.8f));
            g.drawHorizontalLine (static_cast<int> (r.getY() + kHeadH), r.getX() + 1.0f, r.getRight() - 1.0f);
        }
        g.setColour (selected ? col::accent() : col::line());
        g.drawRoundedRectangle (r, radius, selected ? 2.0f : theme().borderWidth);

        const auto headText = accentHead ? col::onAccent() : col::text();
        auto inner = head.reduced (6.0f, 0.0f);
        g.setColour (headText);
        if (n.kind == sqn::CanvasKind::Slot)
        {
            const int idx = d.slotIndex (n.id);
            bool err = false, warn = false;
            const auto& st = proc.session().status();
            for (const auto& sp : st.slots)
                err = err || (sp.slot == n.id && ! sp.errors.empty());
            for (const auto id : st.danglingBindings)
                for (const auto& b : d.bindings)
                    warn = warn || (b.id == id && b.slot == n.id);
            const auto state = err ? StatusDot::State::Error : warn ? StatusDot::State::Warn : StatusDot::State::Ok;
            const auto mark = inner.removeFromRight (kHeadH - 5.0f);
            StatusDot::paintMark (g, mark.reduced (1.0f), state, false);
            g.setColour (headText);
            g.setFont (uiFont (11.0f, true));
            g.drawText (juce::String (idx + 1) + "  " + juce::String (sqn::roleName (n.role)), inner, juce::Justification::centredLeft, true);
            paintMini (g, v);
            if (idx >= 0)  // the name, or else the start of the formula, along the bottom
            {
                const auto& s = d.slots[static_cast<size_t> (idx)];
                const bool named = ! s.name.empty();
                g.setColour (named ? col::text() : col::dim());
                g.setFont (named ? uiFont (10.0f) : mono (9.0f));
                g.drawText (juce::String::fromUTF8 ((named ? s.name : s.formula).c_str()), r.withTrimmedTop (r.getHeight() - 15.0f).reduced (7.0f, 0.0f), juce::Justification::centredLeft, true);
            }
        }
        else
        {
            g.setFont (uiFont (11.0f, true));
            g.drawText (nodeName (n.kind, n.id), inner, juce::Justification::centredLeft, true);
            if (n.kind == sqn::CanvasKind::Effect && n.ports.empty())  // on, and no macro turns anything there
            {
                const auto mix = n.id == 1 ? sqn::Setting::ChorusMix : n.id == 2 ? sqn::Setting::DelayMix : sqn::Setting::ReverbMix;
                auto line = r.withTrimmedTop (kHeadH).reduced (7.0f, 0.0f);
                g.setColour (col::dim());
                g.setFont (labelFont());
                g.drawText (tr (Text::fx_mix), line, juce::Justification::centredLeft, true);
                g.setFont (mono (9.0f));
                g.drawText (juce::String (d.setting (mix), 2), line, juce::Justification::centredRight, true);
            }
            if (n.kind == sqn::CanvasKind::Morph)
            {
                const auto& m = d.morphs[n.id - 1];
                g.setColour (col::dim());
                g.setFont (mono (9.0f));
                g.drawText (juce::String (m.pos.value, 2), r.withTrimmedTop (r.getHeight() - 14.0f).reduced (7.0f, 0.0f), juce::Justification::centredRight, true);
            }
        }
    }

    // ports and their labels
    for (const auto& p : n.ports)
    {
        const sqn::PortRef ref { n.kind, n.id, p.fn, p.param };
        const auto c = portPos (v, ref);
        const int state = portLit (ref) ? 1 : portGreyed (ref) ? 2 : 0;
        paintPort (g, c, p.type, portConnected (ref), state);
        if (n.kind == sqn::CanvasKind::Macro)
            continue;
        const bool out = sqn::isOutputPort (p.fn);
        if (p.fn == sqn::PortFn::Out)
            continue;  // the one plain output of a node needs no name
        g.setColour (state == 2 ? col::dim().withAlpha (0.5f) : col::dim());
        g.setFont (labelFont());
        const float labelW = n.kind == sqn::CanvasKind::Effect ? r.getWidth() - 14.0f : 46.0f;
        const auto box = juce::Rectangle<float> (out ? c.x - 8.0f - labelW : c.x + 8.0f, c.y - 6.0f, labelW, 12.0f);
        g.drawText (portName (ref), box, out ? juce::Justification::centredRight : juce::Justification::centredLeft, true);
    }
}

void CanvasView::paintLegend (juce::Graphics& g, juce::Rectangle<int> area) const
{
    // The three signal types by line style, port shape and colour: the key to the picture, and the proof that colour is never the only sign.
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (area);
    float x = static_cast<float> (area.getRight());
    const float cy = static_cast<float> (area.getCentreY());
    const sqn::SignalType order[3] = { sqn::SignalType::Control, sqn::SignalType::Pitch, sqn::SignalType::Audio };
    g.setFont (labelFont());
    for (auto t : order)
    {
        const auto name = signalName (t);
        const float tw = std::ceil (textWidth (labelFont(), name)) + 2.0f;
        x -= tw;
        g.setColour (col::dim());
        g.drawText (name, juce::Rectangle<float> (x, cy - 8.0f, tw, 16.0f), juce::Justification::centredLeft);
        x -= 14.0f;
        const juce::Point<float> c (x + 4.0f, cy);
        paintPort (g, c, t, true, 0);
        x -= 6.0f;
        // line sample, drawn the way a cable is
        juce::Path line;
        line.startNewSubPath (x - 34.0f, cy);
        line.lineTo (x, cy);
        g.setColour (signalColour (t));
        const float w = theme().wireWidth;
        if (t == sqn::SignalType::Audio)
            g.strokePath (line, juce::PathStrokeType (w));
        else
        {
            juce::Path dashed;
            const float dashes[2] = { t == sqn::SignalType::Pitch ? 8.0f : w * 0.8f, t == sqn::SignalType::Pitch ? 5.0f : w * 2.2f };
            juce::PathStrokeType (w).createDashedStroke (dashed, line, dashes, 2);
            g.fillPath (dashed);
        }
        x -= 34.0f + 16.0f;
    }
}

void CanvasView::paint (juce::Graphics& g)
{
    refreshMiniCurves();
    g.fillAll (col::bg());
    const auto area = canvasArea();
    paintGrid (g, area);

    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (area);
        g.addTransform (juce::AffineTransform::translation (-origin.x, -origin.y).scaled (zoom_).translated (static_cast<float> (area.getX()), static_cast<float> (area.getY())));
        // cables first (derived ones under the real ones), then the nodes on top, then the cable being dragged
        for (const auto& e : graph_.edges)
            if (e.kind == sqn::EdgeKind::Derived)
                paintEdge (g, e, sel == Sel::Edge && e == selEdge, edgeFlows (e));
        for (const auto& e : graph_.edges)
            if (e.kind != sqn::EdgeKind::Derived)
                paintEdge (g, e, sel == Sel::Edge && e == selEdge, edgeFlows (e));
        if (hasSplice)  // the cable the dragged node lies on: a broad light under it, amber where dropping would not switch it in
        {
            const auto geom = geomOf (spliceEdge);
            const juce::PathStrokeType broad (theme().wireWidth * 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            if (splice.command)
            {
                g.setColour (col::accent().withAlpha (0.45f));
                g.strokePath (geom.path(), broad);
            }
            else  // not only by colour (some themes warn in their accent): broken up
            {
                const float dashes[2] = { 7.0f, 6.0f };
                juce::Path dashed;
                juce::PathStrokeType (broad.getStrokeThickness()).createDashedStroke (dashed, geom.path(), dashes, 2);
                g.setColour (col::error().withAlpha (0.7f));
                g.fillPath (dashed);
            }
        }
        for (const auto& v : views)
        {
            // A bypassed slot (switched off) is drawn dimmed; its cables stay.
            const int bi = v.node.kind == sqn::CanvasKind::Slot ? proc.session().document().slotIndex (v.node.id) : -1;
            const bool off = bi >= 0 && proc.session().document().slots[static_cast<size_t> (bi)].bypass;
            if (off)
                g.beginTransparencyLayer (kBypassAlpha);
            paintNode (g, v, sel == Sel::Node && v.node.kind == selKind && v.node.id == selId);
            if (off)
                g.endTransparencyLayer();
        }
        if (drag == Drag::Cable)
        {
            const auto* port = graph_.port (cableFrom);
            const auto* v = viewOf (cableFrom.kind, cableFrom.id);
            if (port != nullptr && v != nullptr)
            {
                const auto from = portPos (*v, cableFrom), to = toCanvas (cableEnd);
                Geom geom;
                for (const auto& p : sqn::curveCable ({ from.x, from.y }, { to.x, to.y }).line)
                    geom.line.push_back ({ p.x, p.y });
                const float w = theme().wireWidth;
                g.setColour (signalColour (port->type));
                juce::Path dashed;
                const float dashes[2] = { 6.0f, 4.0f };
                juce::PathStrokeType (w).createDashedStroke (dashed, geom.path(), dashes, 2);
                g.fillPath (dashed);
                paintWireEnd (g, geom.end(), signalColour (port->type));
            }
        }
    }

    // toolbar (legend right) and the hint bar
    paintLegend (g, getLocalBounds().removeFromTop (kToolbarH).withTrimmedLeft (arrangeBtn.getRight() + 12).reduced (6, 0));
    auto bar = getLocalBounds().removeFromBottom (kHintH);
    g.setColour (col::panel());
    g.fillRect (bar);
    g.setColour (col::line());
    g.drawHorizontalLine (bar.getY(), 0.0f, static_cast<float> (getWidth()));
    const bool refused = hintText.isNotEmpty();
    g.setColour (refused ? col::warn() : col::dim());
    g.setFont (uiFont (11.0f));
    g.drawFittedText (refused ? hintText : tr (Text::canvas_help_default), bar.reduced (10, 2), juce::Justification::centredLeft, 2, 0.85f);
}
}  // namespace ui
