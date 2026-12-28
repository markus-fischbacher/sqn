#include "MorphPanel.h"

namespace ui
{
namespace
{
constexpr int kNone = 1, kSlotBase = 10, kNodeBase = 30;
}

// ------------------------------------------------------------------------------------------------ XyPad

XyPad::XyPad (SqnProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    refresh();
}

void XyPad::refresh()
{
    const auto& d = proc.session().document();
    x = d.xy.x.value;
    y = d.xy.y.value;
    hasTargets = d.xy.corners;
    repaint();
}

juce::Point<float> XyPad::pointForValue (float vx, float vy) const
{
    const auto f = field().reduced (kDot);  // the dot stays inside the frame at the edges
    return { f.getX() + vx * f.getWidth(), f.getBottom() - vy * f.getHeight() };
}

void XyPad::setFromPoint (juce::Point<float> p)
{
    const auto f = field().reduced (kDot);
    const float nx = juce::jlimit (0.0f, 1.0f, (p.x - f.getX()) / f.getWidth());
    const float ny = juce::jlimit (0.0f, 1.0f, (f.getBottom() - p.y) / f.getHeight());
    x = nx;
    y = ny;
    const auto r1 = proc.execute (sqn::SetParam { sqn::ParamKind::XyX, 0, nx });
    const auto r2 = proc.execute (sqn::SetParam { sqn::ParamKind::XyY, 0, ny });
    juce::ignoreUnused (r1, r2);
    repaint();
}

void XyPad::mouseDown (const juce::MouseEvent& e)
{
    dragging = true;
    proc.beginEdit();
    // With Shift held the dot does not jump to the click: the fine drag starts where it is.
    pointer.start (e.position, e.mods.isShiftDown() ? pointForValue (x, y) : e.position);
    if (! e.mods.isShiftDown())
        setFromPoint (e.position);
}
void XyPad::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging)
        setFromPoint (pointer.move (e.position, e.mods.isShiftDown(), field().reduced (kDot)));
}
void XyPad::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
    {
        dragging = false;
        proc.endEdit();
    }
}
void XyPad::mouseDoubleClick (const juce::MouseEvent&)
{
    proc.beginEdit();
    proc.execute (sqn::ResetParam { sqn::ParamKind::XyX, 0 });
    proc.execute (sqn::ResetParam { sqn::ParamKind::XyY, 0 });
    proc.endEdit();
}

void XyPad::paint (juce::Graphics& g)
{
    const auto f = field();
    const float corner = juce::jmin (theme().radiusControl, 8.0f);
    g.setColour (col::curveBg());
    g.fillRoundedRectangle (f, corner);
    g.setColour (col::gridColour());
    g.drawLine (f.getCentreX(), f.getY(), f.getCentreX(), f.getBottom(), theme().borderWidth);
    g.drawLine (f.getX(), f.getCentreY(), f.getRight(), f.getCentreY(), theme().borderWidth);
    g.setColour (hasKeyboardFocus (true) ? col::accent() : col::line());
    g.drawRoundedRectangle (f, corner, theme().borderWidth);
    // the four targets in the corners (A top left, B top right, C bottom left, D bottom right), dim until all four are set
    g.setFont (labelFont (true));
    g.setColour (hasTargets ? col::text() : col::dim());
    const int s = 16;
    g.drawText ("A", juce::Rectangle<int> (s, s).withPosition (f.getTopLeft().toInt() + juce::Point<int> (4, 2)), juce::Justification::centred);
    g.drawText ("B", juce::Rectangle<int> (s, s).withPosition (f.getTopRight().toInt() + juce::Point<int> (-4 - s, 2)), juce::Justification::centred);
    g.drawText ("C", juce::Rectangle<int> (s, s).withPosition (f.getBottomLeft().toInt() + juce::Point<int> (4, -2 - s)), juce::Justification::centred);
    g.drawText ("D", juce::Rectangle<int> (s, s).withPosition (f.getBottomRight().toInt() + juce::Point<int> (-4 - s, -2 - s)), juce::Justification::centred);
    const auto c = pointForValue (x, y);
    g.setColour (col::handle());
    g.fillEllipse (c.x - kDot, c.y - kDot, 2.0f * kDot, 2.0f * kDot);
    g.setColour (col::bg());
    g.drawEllipse (c.x - kDot, c.y - kDot, 2.0f * kDot, 2.0f * kDot, 1.5f);
}

// ------------------------------------------------------------------------------------------------ MorphPanel

MorphPanel::MorphPanel (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re, MacroLearn& ml)
    : proc (p), reportError (std::move (re)), learn (ml), xyPad (p)
{
    for (auto* l : { &xyTitle, &cornersTitle, &nodesTitle })
        addAndMakeVisible (l);
    addAndMakeVisible (xyPad);
    addAndMakeVisible (clearCorners);
    clearCorners.onClick = [this]
    {
        const auto& d = proc.session().document();
        sqn::XyDoc xy = d.xy;
        xy.corners = false;
        xy.corner = {};
        const auto r = proc.execute (sqn::SetXy { xy });
        if (! r.ok)
            reportError (r);
    };
    build();
    applyTheme();
}

// Controls with a text are made anew when the language changes.
void MorphPanel::build()
{
    xyTitle.setText (tr (Text::morph_xy_title), juce::dontSendNotification);
    cornersTitle.setText (tr (Text::morph_xy_corners), juce::dontSendNotification);
    nodesTitle.setText (tr (Text::morph_nodes_title), juce::dontSendNotification);
    nodesTitle.setTooltip (tr (Text::morph_node_tooltip));
    xyPad.setTooltip (tr (Text::morph_xy_tooltip));
    clearCorners.setButtonText (juce::String (juce::CharPointer_UTF8 ("\xe2\x9c\x95")));
    clearCorners.setTooltip (tr (Text::morph_xy_clear));
    corners.clear();
    nodes.clear();
    sourcesKey = {};
    for (int i = 0; i < 4; ++i)
    {
        auto* row = corners.add (new CornerRow);
        const juce::String name (juce::String::charToString (static_cast<juce::juce_wchar> ('A' + i)));
        row->label.setText (name, juce::dontSendNotification);
        row->label.setJustificationType (juce::Justification::centred);
        row->combo.setTooltip (tr (Text::morph_corner_tooltip, { { "corner", name } }));
        row->combo.onChange = [this] { if (! refreshing) commitCorners(); };
        addAndMakeVisible (row->label);
        addAndMakeVisible (row->combo);
    }
    for (int n = 0; n < sqn::kNumMorphs; ++n)
    {
        auto* row = nodes.add (new NodeRow);
        row->pos = std::make_unique<ParamControl> (proc, sqn::ParamKind::Morph, n, false, reportError, learn);
        const auto nn = juce::String (n + 1);
        row->a.setTooltip (tr (Text::morph_source_tooltip, { { "which", "A" }, { "n", nn } }));
        row->b.setTooltip (tr (Text::morph_source_tooltip, { { "which", "B" }, { "n", nn } }));
        row->method.addItem (tr (Text::morph_method_crossfade), 1);
        row->method.addItem (tr (Text::morph_method_params), 2);
        row->method.setSelectedId (1, juce::dontSendNotification);
        row->method.setTooltip (tr (Text::morph_method_tooltip));
        row->remove.setTooltip (tr (Text::morph_remove_tooltip, { { "n", nn } }));
        for (auto* c : { &row->a, &row->b, &row->method })
            c->onChange = [this, n] { if (! refreshing) commitNode (n); };
        row->remove.onClick = [this, n]
        {
            auto& r = *nodes[n];
            r.a.setSelectedId (kNone, juce::dontSendNotification);
            r.b.setSelectedId (kNone, juce::dontSendNotification);
            commitNode (n);
        };
        addAndMakeVisible (*row->pos);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &row->a, &row->b, &row->method, &row->remove })
            addAndMakeVisible (c);
    }
    refresh();
    resized();
}

void MorphPanel::retext() { build(); }

void MorphPanel::applyTheme()
{
    for (auto* l : { &xyTitle, &nodesTitle })
    {
        l->setFont (uiFont (14.0f, true));
        l->setColour (juce::Label::textColourId, col::accent());
    }
    cornersTitle.setFont (uiFont (12.0f));
    cornersTitle.setColour (juce::Label::textColourId, col::dim());
    for (auto* c : corners)
    {
        c->label.setFont (uiFont (13.0f, true));
        c->label.setColour (juce::Label::textColourId, col::dim());
    }
}

// Item ids: 1 = nothing, 10 + i = slot i, 30 + m = morph node m. The nodes offered to node n are those below it; the pad takes all.
void MorphPanel::fillSources (juce::ComboBox& box, int nodeBelow)
{
    const auto& d = proc.session().document();
    box.clear (juce::dontSendNotification);
    box.addItem (tr (Text::morph_source_none), kNone);
    for (size_t i = 0; i < d.slots.size(); ++i)
        box.addItem ("s" + juce::String (static_cast<int> (i) + 1) + (d.slots[i].name.empty() ? juce::String() : " " + juce::String::fromUTF8 (d.slots[i].name.c_str())), kSlotBase + static_cast<int> (i));
    for (int m = 0; m < sqn::kNumMorphs; ++m)
        if (d.morphs[static_cast<size_t> (m)].present && (nodeBelow < 0 || m < nodeBelow))
            box.addItem ("morph" + juce::String (m + 1), kNodeBase + m);
}

sqn::NodeInputDoc MorphPanel::inputOf (int id) const
{
    const auto& d = proc.session().document();
    if (id >= kNodeBase)
        return { true, static_cast<uint32_t> (id - kNodeBase + 1) };
    if (id >= kSlotBase && id - kSlotBase < static_cast<int> (d.slots.size()))
        return { false, d.slots[static_cast<size_t> (id - kSlotBase)].id };
    return {};
}

int MorphPanel::idOf (const sqn::NodeInputDoc& in) const
{
    const auto& d = proc.session().document();
    if (in.ref == 0)
        return kNone;
    if (in.morph)
        return kNodeBase + static_cast<int> (in.ref) - 1;
    const int i = d.slotIndex (in.ref);
    return i >= 0 ? kSlotBase + i : kNone;
}

void MorphPanel::commitNode (int n)
{
    const auto& d = proc.session().document();
    auto& row = *nodes[n];
    sqn::MorphDoc m = d.morphs[static_cast<size_t> (n)];  // the position and the control formula stay
    const auto a = inputOf (row.a.getSelectedId()), b = inputOf (row.b.getSelectedId());
    if (a.ref != 0 && b.ref != 0)
    {
        m.present = true;
        m.a = a;
        m.b = b;
        m.method = row.method.getSelectedId() == 2 ? sqn::NodeMethod::Params : sqn::NodeMethod::Crossfade;
    }
    else if (m.present)  // one input cleared: the node goes away (the position parameter stays)
    {
        m.present = false;
        m.a = m.b = {};
        m.control.clear();
    }
    else
        return;  // half chosen: the choice stays in the boxes until the second one comes
    if (m == d.morphs[static_cast<size_t> (n)])
        return;
    const auto r = proc.execute (sqn::SetMorph { n, m });
    if (! r.ok)
    {
        reportError (r);
        refresh();
    }
}

void MorphPanel::commitCorners()
{
    const auto& d = proc.session().document();
    sqn::XyDoc xy = d.xy;
    std::array<sqn::NodeInputDoc, 4> in{};
    bool all = true;
    for (size_t i = 0; i < 4; ++i)
    {
        in[i] = inputOf (corners[static_cast<int> (i)]->combo.getSelectedId());
        all = all && in[i].ref != 0;
    }
    if (all)
    {
        xy.corners = true;
        xy.corner = in;
    }
    else if (xy.corners)
    {
        xy.corners = false;
        xy.corner = {};
    }
    else
        return;  // not all four chosen yet: the choice waits in the boxes
    if (xy == d.xy)
        return;
    const auto r = proc.execute (sqn::SetXy { xy });
    if (! r.ok)
    {
        reportError (r);
        refresh();
    }
}

void MorphPanel::refresh()
{
    const auto& d = proc.session().document();
    const juce::ScopedValueSetter<bool> guard (refreshing, true);
    // Rebuild the choices only when the set of slots and nodes changed: a menu that is open must not be pulled away.
    std::string key;
    for (const auto& s : d.slots)
        key += "s" + std::to_string (s.id) + ":" + s.name + ";";
    for (const auto& m : d.morphs)
        key += m.present ? "M" : "-";
    if (key != sourcesKey)
    {
        sourcesKey = key;
        for (int n = 0; n < sqn::kNumMorphs; ++n)
        {
            const int a = nodes[n]->a.getSelectedId(), b = nodes[n]->b.getSelectedId();
            fillSources (nodes[n]->a, n);
            fillSources (nodes[n]->b, n);
            nodes[n]->a.setSelectedId (a > 0 ? a : kNone, juce::dontSendNotification);
            nodes[n]->b.setSelectedId (b > 0 ? b : kNone, juce::dontSendNotification);
        }
        for (auto* c : corners)
        {
            const int sel = c->combo.getSelectedId();
            fillSources (c->combo, -1);
            c->combo.setSelectedId (sel > 0 ? sel : kNone, juce::dontSendNotification);
        }
    }
    for (int n = 0; n < sqn::kNumMorphs; ++n)
    {
        const auto& m = d.morphs[static_cast<size_t> (n)];
        auto& row = *nodes[n];
        row.pos->refresh();
        if (m.present)
        {
            row.a.setSelectedId (idOf (m.a), juce::dontSendNotification);
            row.b.setSelectedId (idOf (m.b), juce::dontSendNotification);
            row.method.setSelectedId (m.method == sqn::NodeMethod::Params ? 2 : 1, juce::dontSendNotification);
        }
        row.remove.setEnabled (m.present);
    }
    if (d.xy.corners)
        for (int i = 0; i < 4; ++i)
            corners[i]->combo.setSelectedId (idOf (d.xy.corner[static_cast<size_t> (i)]), juce::dontSendNotification);
    clearCorners.setEnabled (d.xy.corners);
    xyPad.refresh();
}

void MorphPanel::setOnly (int part)
{
    only = part;
    const bool pad = part == kPadOnly;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &xyTitle, &xyPad, &cornersTitle, &clearCorners })
        c->setVisible (pad);
    for (auto* c : corners)
    {
        c->label.setVisible (pad);
        c->combo.setVisible (pad);
    }
    nodesTitle.setVisible (! pad);
    for (int i = 0; i < nodes.size(); ++i)
        for (juce::Component* c : std::initializer_list<juce::Component*> { nodes[i]->pos.get(), &nodes[i]->a, &nodes[i]->b, &nodes[i]->method, &nodes[i]->remove })
            c->setVisible (i == part - 1);
}

void MorphPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    if (only >= 1 && only < kPadOnly)
    {
        nodesTitle.setBounds (r.removeFromTop (22));
        layoutNode (*nodes[only - 1], r);
        return;
    }
    xyTitle.setBounds (r.removeFromTop (22));
    auto top = r.removeFromTop (144);
    const int side = juce::jmin (144, top.getWidth() / 2 - 4);
    xyPad.setBounds (top.removeFromLeft (side));
    top.removeFromLeft (10);
    cornersTitle.setBounds (top.removeFromTop (20));
    for (auto* c : corners)
    {
        auto line = top.removeFromTop (26);
        c->label.setBounds (line.removeFromLeft (22));
        c->combo.setBounds (line.reduced (0, 1));
    }
    clearCorners.setBounds (top.removeFromTop (26).removeFromLeft (34).reduced (0, 1));
    r.removeFromTop (10);
    nodesTitle.setBounds (r.removeFromTop (22));
    for (auto* row : nodes)
    {
        layoutNode (*row, r);
        r.removeFromTop (10);
    }
}

void MorphPanel::layoutNode (NodeRow& row, juce::Rectangle<int>& r)
{
    row.pos->setBounds (r.removeFromTop (ParamControl::kRowHeight));
    auto line = r.removeFromTop (28);
    row.remove.setBounds (line.removeFromRight (28).reduced (0, 1));
    line.removeFromRight (4);
    const int w = (line.getWidth() - 8) / 3;
    row.a.setBounds (line.removeFromLeft (w).reduced (0, 1));
    line.removeFromLeft (4);
    row.b.setBounds (line.removeFromLeft (w).reduced (0, 1));
    line.removeFromLeft (4);
    row.method.setBounds (line.reduced (0, 1));
}
}
