#include "sqn/graph.h"

#include <algorithm>
#include <cmath>

#include "sqn/effects.h"

namespace sqn {

namespace {

bool isIdentStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

struct Ident {
    size_t pos, len;
};
// Names in a formula text (tolerant of errors, like scanFormula): letters and digits after a letter; numbers are skipped whole.
std::vector<Ident> scanIdents(std::string_view t) {
    std::vector<Ident> out;
    size_t i = 0;
    while (i < t.size()) {
        const char c = t[i];
        if (isIdentStart(c)) {
            const size_t b = i;
            while (i < t.size() && (isIdentStart(t[i]) || isDigit(t[i]))) ++i;
            out.push_back({b, i - b});
        } else if (isDigit(c) || (c == '.' && i + 1 < t.size() && isDigit(t[i + 1]))) {
            while (i < t.size() && isDigit(t[i])) ++i;
            if (i < t.size() && t[i] == '.') {
                ++i;
                while (i < t.size() && isDigit(t[i])) ++i;
            }
            if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
                size_t j = i + 1;
                if (j < t.size() && (t[j] == '+' || t[j] == '-')) ++j;
                if (j < t.size() && isDigit(t[j])) {
                    while (j < t.size() && isDigit(t[j])) ++j;
                    i = j;
                }
            }
        } else {
            ++i;
        }
    }
    return out;
}

// "s3" -> ('s', 3); "morph2" -> ("morph", 2). Returns the number, or 0 if `name` is not prefix + a number in [1, max].
int numbered(std::string_view name, std::string_view prefix, int max) {
    if (name.size() <= prefix.size() || name.substr(0, prefix.size()) != prefix) return 0;
    int n = 0;
    for (char c : name.substr(prefix.size())) {
        if (!isDigit(c) || n > 1000) return 0;
        n = n * 10 + (c - '0');
    }
    if (name[prefix.size()] == '0') return 0;
    return n >= 1 && n <= max ? n : 0;
}

struct Reads {
    std::vector<int> slots;  // 1-based
    std::vector<int> macros, knobs, morphs;
    bool xy = false, xyX = false, xyY = false;
    bool x = false;  // a Shaper's `x`: a signal path without a cable
};
void add(std::vector<int>& v, int n) {
    if (std::find(v.begin(), v.end(), n) == v.end()) v.push_back(n);
}
Reads readsOf(const std::string& text) {
    Reads r;
    for (const Ident& id : scanIdents(text)) {
        const std::string_view n(text.data() + id.pos, id.len);
        if (n == "xy") r.xy = true;
        else if (n == "x") r.x = true;
        else if (n == "xy_x") r.xyX = true;
        else if (n == "xy_y") r.xyY = true;
        else if (int k = numbered(n, "morph", kNumMorphs)) add(r.morphs, k);
        else if (int k = numbered(n, "s", kNumSlots)) add(r.slots, k);
        else if (int k = numbered(n, "m", kNumMacros)) add(r.macros, k);
        else if (int k = numbered(n, "k", kNumKnobs)) add(r.knobs, k);
    }
    return r;
}

// ---- the places of nodes in the chain
int slotNumber(const Document& d, SlotId id) { return d.slotIndex(id) + 1; }  // 0 = unknown

int lageOfInput(const Document& d, const NodeInputDoc& in);
// The "place" of a morph node: the largest slot number among its inputs (SPEC-formelsprache "Verkettung: nur vorwärts").
int morphLage(const Document& d, int k /*0-based*/) {
    const MorphDoc& m = d.morphs[static_cast<size_t>(k)];
    if (!m.present) return 0;
    return std::max(lageOfInput(d, m.a), lageOfInput(d, m.b));
}
int lageOfInput(const Document& d, const NodeInputDoc& in) {
    if (in.ref == 0) return 0;
    if (!in.morph) return slotNumber(d, in.ref);
    const int k = static_cast<int>(in.ref) - 1;
    return k >= 0 && k < kNumMorphs ? morphLage(d, k) : 0;
}
int xyLage(const Document& d) {
    int l = 0;
    if (d.xy.corners)
        for (const NodeInputDoc& c : d.xy.corner) l = std::max(l, lageOfInput(d, c));
    return l;
}

UnitGroup unitOfInput(const Document& d, const NodeInputDoc& in) {
    if (in.ref == 0) return UnitGroup::None;
    if (!in.morph) {
        const int i = d.slotIndex(in.ref);
        return i < 0 ? UnitGroup::None : unitGroupOf(d.slots[static_cast<size_t>(i)].role);
    }
    const int k = static_cast<int>(in.ref) - 1;
    if (k < 0 || k >= kNumMorphs || !d.morphs[static_cast<size_t>(k)].present) return UnitGroup::None;
    return unitOfInput(d, d.morphs[static_cast<size_t>(k)].a);
}
SignalType typeOfUnit(UnitGroup u) { return u == UnitGroup::Pitch ? SignalType::Pitch : (u == UnitGroup::Amp || u == UnitGroup::Filter) ? SignalType::Control : SignalType::Audio; }
SignalType morphType(const Document& d, int k) { return typeOfUnit(unitOfInput(d, d.morphs[static_cast<size_t>(k)].a)); }
SignalType xyType(const Document& d) { return d.xy.corners ? typeOfUnit(unitOfInput(d, d.xy.corner[0])) : SignalType::Audio; }

bool nodeExists(const Document& d, CanvasKind kind, uint32_t id) {
    switch (kind) {
        case CanvasKind::Slot: return d.slotIndex(id) >= 0;
        case CanvasKind::Morph: return id >= 1 && id <= static_cast<uint32_t>(kNumMorphs) && d.morphs[id - 1].present;
        case CanvasKind::Macro: return id >= 1 && id <= static_cast<uint32_t>(kNumMacros);
        case CanvasKind::Xy:
        case CanvasKind::Output: return id == 1;
        case CanvasKind::Effect: return id >= 1 && id <= 3;
    }
    return false;
}

SignalType outType(const Document& d, const PortRef& p) {
    switch (p.kind) {
        case CanvasKind::Slot: {
            const int i = d.slotIndex(p.id);
            return i < 0 ? SignalType::Audio : signalOf(d.slots[static_cast<size_t>(i)].role);
        }
        case CanvasKind::Morph: return p.id >= 1 && p.id <= static_cast<uint32_t>(kNumMorphs) ? morphType(d, static_cast<int>(p.id) - 1) : SignalType::Audio;
        case CanvasKind::Xy: return p.fn == PortFn::XyPosOut ? SignalType::Control : xyType(d);
        case CanvasKind::Macro: return SignalType::Control;
        case CanvasKind::Output:
        case CanvasKind::Effect: return SignalType::Audio;
    }
    return SignalType::Audio;
}

// How many reads of a morph node or the pad come from a slot at or before the node's place: the forward rule (SQN-P037).
int forwardViolations(const Document& d) {
    int n = 0;
    for (size_t i = 0; i < d.slots.size(); ++i) {
        const Reads r = readsOf(effectiveFormula(d, d.slots[i]));
        const int num = static_cast<int>(i) + 1;
        for (int k : r.morphs)
            if (d.morphs[static_cast<size_t>(k - 1)].present && morphLage(d, k - 1) >= num) ++n;
        if (r.xy && xyLage(d) >= num) ++n;
    }
    return n;
}

}  // namespace

// ---------------------------------------------------------------- vocabulary

SignalType signalOf(Role role) {
    switch (role) {
        case Role::Osc:
        case Role::Shaper: return SignalType::Audio;
        case Role::Pitch: return SignalType::Pitch;
        default: return SignalType::Control;
    }
}
UnitGroup unitGroupOf(Role role) {
    switch (role) {
        case Role::Osc:
        case Role::Shaper: return UnitGroup::Audio;
        case Role::Pitch: return UnitGroup::Pitch;
        case Role::Amp: return UnitGroup::Amp;
        case Role::Filter: return UnitGroup::Filter;
        default: return UnitGroup::None;
    }
}
bool isOutputPort(PortFn fn) { return fn == PortFn::Out || fn == PortFn::XyPosOut; }
bool isConnectable(PortFn fn) {
    switch (fn) {
        case PortFn::Read:
        case PortFn::PitchSource:
        case PortFn::MorphA:
        case PortFn::MorphB:
        case PortFn::CornerA:
        case PortFn::CornerB:
        case PortFn::CornerC:
        case PortFn::CornerD: return true;
        default: return false;
    }
}

const GraphNode* Graph::find(CanvasKind kind, uint32_t id) const {
    for (const GraphNode& n : nodes)
        if (n.kind == kind && n.id == id) return &n;
    return nullptr;
}
const GraphPort* Graph::port(const PortRef& p) const {
    if (const GraphNode* n = find(p.kind, p.id))
        for (const GraphPort& q : n->ports)
            if (q.fn == p.fn && q.param == p.param) return &q;
    return nullptr;
}

// ---------------------------------------------------------------- graph

Graph buildGraph(const Document& d) {
    Graph g;
    for (size_t i = 0; i < d.slots.size(); ++i) {
        const SlotDoc& s = d.slots[i];
        GraphNode n;
        n.kind = CanvasKind::Slot, n.id = s.id, n.slotIndex = static_cast<int>(i), n.role = s.role;
        const SignalType t = signalOf(s.role);
        if (s.role == Role::Osc) n.ports.push_back({PortFn::PitchSource, SignalType::Pitch});
        n.ports.push_back({PortFn::Read, t});
        n.ports.push_back({PortFn::Out, t});
        g.nodes.push_back(std::move(n));
    }
    for (int k = 0; k < kNumMorphs; ++k) {
        const MorphDoc& m = d.morphs[static_cast<size_t>(k)];
        if (!m.present) continue;
        GraphNode n;
        n.kind = CanvasKind::Morph, n.id = static_cast<uint32_t>(k + 1);
        const SignalType t = morphType(d, k);
        n.ports.push_back({PortFn::MorphA, t});
        n.ports.push_back({PortFn::MorphB, t});
        if (!m.control.empty()) n.ports.push_back({PortFn::MorphPos, SignalType::Control});
        n.ports.push_back({PortFn::Out, t});
        g.nodes.push_back(std::move(n));
    }
    {
        GraphNode n;
        n.kind = CanvasKind::Xy, n.id = 1;
        const SignalType t = xyType(d);
        for (PortFn f : {PortFn::CornerA, PortFn::CornerB, PortFn::CornerC, PortFn::CornerD}) n.ports.push_back({f, t});
        n.ports.push_back({PortFn::Out, t});
        n.ports.push_back({PortFn::XyPosOut, SignalType::Control});
        g.nodes.push_back(std::move(n));
    }
    for (uint32_t m = 1; m <= static_cast<uint32_t>(kNumMacros); ++m) {
        GraphNode n;
        n.kind = CanvasKind::Macro, n.id = m;
        n.ports.push_back({PortFn::Out, SignalType::Control});
        g.nodes.push_back(std::move(n));
    }
    {
        GraphNode n;
        n.kind = CanvasKind::Output, n.id = 1;
        n.ports.push_back({PortFn::AudioIn, SignalType::Audio});
        n.ports.push_back({PortFn::VoiceIn, SignalType::Control});
        g.nodes.push_back(std::move(n));
    }

    auto edge = [&](PortRef from, PortRef to, EdgeKind kind, int knob = -1) {
        GraphEdge e;
        e.from = from, e.to = to, e.kind = kind, e.viaKnob = knob;
        e.type = outType(d, from);
        if (std::find(g.edges.begin(), g.edges.end(), e) == g.edges.end()) g.edges.push_back(e);
    };
    auto morphOut = [](int k) { return PortRef{CanvasKind::Morph, static_cast<uint32_t>(k), PortFn::Out}; };
    auto macroOut = [](int m) { return PortRef{CanvasKind::Macro, static_cast<uint32_t>(m), PortFn::Out}; };
    auto slotOut = [&](int number) { return PortRef{CanvasKind::Slot, d.slots[static_cast<size_t>(number - 1)].id, PortFn::Out}; };

    for (size_t i = 0; i < d.slots.size(); ++i) {
        const SlotDoc& s = d.slots[i];
        const PortRef to{CanvasKind::Slot, s.id, PortFn::Read};
        const int num = static_cast<int>(i) + 1;
        const Reads r = readsOf(effectiveFormula(d, s));
        for (int n : r.slots)
            if (n < num) edge(slotOut(n), to, EdgeKind::Read);  // a read to the right is a formula error, not a cable (no backward cables)
        for (int m : r.macros) edge(macroOut(m), to, EdgeKind::Read);
        for (int k : r.morphs)
            if (d.morphs[static_cast<size_t>(k - 1)].present && morphLage(d, k - 1) < num) edge(morphOut(k), to, EdgeKind::Read);
        if (r.xy && xyLage(d) < num) edge({CanvasKind::Xy, 1, PortFn::Out}, to, EdgeKind::Read);
        if (r.xyX || r.xyY) edge({CanvasKind::Xy, 1, PortFn::XyPosOut}, to, EdgeKind::Read);
        for (int k : r.knobs)
            for (const MacroBinding& b : d.macroBindings)
                if (b.knob == k - 1) edge(macroOut(b.macro + 1), to, EdgeKind::Derived, b.knob);
        if (s.role == Role::Shaper && (r.x || s.bypass)) {  // `x`, also through a switched-off Shaper
            const int j = xSourceSlot(d.slots, static_cast<int>(i));
            if (j >= 0 && std::none_of(g.edges.begin(), g.edges.end(), [&](const GraphEdge& e) { return e.to == to && e.from == slotOut(j + 1); }))
                edge(slotOut(j + 1), to, EdgeKind::ShaperInput);
        }
        if (s.role == Role::Osc && s.pitchSource != 0) edge({CanvasKind::Slot, s.pitchSource, PortFn::Out}, {CanvasKind::Slot, s.id, PortFn::PitchSource}, EdgeKind::PitchSource);
    }
    for (int k = 0; k < kNumMorphs; ++k) {
        const MorphDoc& m = d.morphs[static_cast<size_t>(k)];
        if (!m.present) continue;
        const uint32_t id = static_cast<uint32_t>(k + 1);
        auto input = [&](const NodeInputDoc& in, PortFn fn) {
            if (in.ref == 0) return;
            const PortRef from = in.morph ? PortRef{CanvasKind::Morph, in.ref, PortFn::Out} : PortRef{CanvasKind::Slot, in.ref, PortFn::Out};
            edge(from, {CanvasKind::Morph, id, fn}, EdgeKind::MorphInput);
        };
        input(m.a, PortFn::MorphA);
        input(m.b, PortFn::MorphB);
        if (!m.control.empty()) {  // what the control formula reads (the position is theirs: derived)
            const Reads r = readsOf(m.control);
            const PortRef to{CanvasKind::Morph, id, PortFn::MorphPos};
            for (int n : r.slots)
                if (n <= static_cast<int>(d.slots.size())) edge(slotOut(n), to, EdgeKind::Derived);
            for (int mm : r.macros) edge(macroOut(mm), to, EdgeKind::Derived);
            if (r.xyX || r.xyY) edge({CanvasKind::Xy, 1, PortFn::XyPosOut}, to, EdgeKind::Derived);
        }
    }
    if (d.xy.corners) {
        const PortFn fns[4] = {PortFn::CornerA, PortFn::CornerB, PortFn::CornerC, PortFn::CornerD};
        for (size_t c = 0; c < 4; ++c) {
            const NodeInputDoc& in = d.xy.corner[c];
            if (in.ref == 0) continue;
            edge(in.morph ? PortRef{CanvasKind::Morph, in.ref, PortFn::Out} : PortRef{CanvasKind::Slot, in.ref, PortFn::Out}, {CanvasKind::Xy, 1, fns[c]}, EdgeKind::Corner);
        }
    }
    // The output: the sound comes from the last Osc or Shaper slot; Amp, Filter, Gate and Note-Index shape the voice.
    int lastSound = -1;
    for (size_t i = 0; i < d.slots.size(); ++i)
        if (d.slots[i].role == Role::Osc || d.slots[i].role == Role::Shaper) lastSound = static_cast<int>(i);
    for (size_t i = 0; i < d.slots.size(); ++i) {
        const Role r = d.slots[i].role;
        if (static_cast<int>(i) == lastSound) edge({CanvasKind::Slot, d.slots[i].id, PortFn::Out}, {CanvasKind::Output, 1, PortFn::AudioIn}, EdgeKind::Derived);
        else if (r == Role::Amp || r == Role::Filter || r == Role::Gate || r == Role::NoteIndex) edge({CanvasKind::Slot, d.slots[i].id, PortFn::Out}, {CanvasKind::Output, 1, PortFn::VoiceIn}, EdgeKind::Derived);
    }
    // The filter resonance, while a macro drives it: into the Filter slot (without one there is no filter to drive).
    if (const int m = d.resonanceMacro.macro; m >= 0 && m < kNumMacros)
        for (GraphNode& n : g.nodes)
            if (n.kind == CanvasKind::Slot && n.role == Role::Filter) {
                n.ports.insert(n.ports.end() - 1, {PortFn::Resonance, SignalType::Control});
                edge(macroOut(m + 1), {CanvasKind::Slot, n.id, PortFn::Resonance}, EdgeKind::Derived);
                break;
            }
    // One node per effect that is on or that a macro drives, one port per driven setting.
    for (int i = kFirstEffectSetting; i < kSettingCount; ++i) {
        const Setting s = static_cast<Setting>(i);
        const int m = settingMacro(d, s).macro;
        const bool driven = m >= 0 && m < kNumMacros;
        const bool isSwitch = s == Setting::ChorusOn || s == Setting::DelayOn || s == Setting::ReverbOn;
        if (!driven && !(isSwitch && d.setting(s) >= 0.5)) continue;
        const uint32_t id = effectNodeOf(s);
        auto it = std::find_if(g.nodes.begin(), g.nodes.end(), [&](const GraphNode& n) { return n.kind == CanvasKind::Effect && n.id == id; });
        if (it == g.nodes.end()) {
            GraphNode n;
            n.kind = CanvasKind::Effect, n.id = id;
            g.nodes.push_back(std::move(n));
            it = g.nodes.end() - 1;
        }
        if (!driven) continue;
        it->ports.push_back({PortFn::EffectParam, SignalType::Control, i});
        edge(macroOut(m + 1), {CanvasKind::Effect, id, PortFn::EffectParam, i}, EdgeKind::Derived);
    }
    // Room for the small curve under a slot node: unless something stands there.
    std::vector<Box> boxes;
    for (const GraphNode& n : g.nodes) {
        if (n.kind == CanvasKind::Effect) continue;  // they stand to the right of everything
        const Point2 p = nodePos(d, n.kind, n.id);
        float w, h;
        nodeSize(n.kind, w, h);
        boxes.push_back({p.x, p.y, w, h});
    }
    for (GraphNode& n : g.nodes) {
        if (n.kind != CanvasKind::Slot) continue;
        const Point2 p = nodePos(d, n.kind, n.id);
        n.curve = std::none_of(boxes.begin(), boxes.end(), [&](const Box& o) {
            return o.x < p.x + kNodeW && p.x < o.x + o.w && o.y < p.y + kSlotH + kCurveH && p.y + kSlotH < o.y + o.h;
        });
    }
    return g;
}

// ---------------------------------------------------------------- signal flow

std::vector<bool> flowingEdges(const Document& d, const Graph& g, const FlowState& s) {
    std::vector<bool> flows(g.edges.size(), false);
    if (!s.sounding) return flows;

    const int ns = std::min(static_cast<int>(d.slots.size()), kNumSlots);
    auto slot = [&](int i) -> const SlotDoc& { return d.slots[static_cast<size_t>(i)]; };
    auto audioRole = [](Role r) { return r == Role::Osc || r == Role::Shaper; };

    // `x` of a Shaper (xSourceSlot). A bypassed Shaper passes it on, whatever its formula says.
    std::array<int, kNumSlots> xFrom{};  // the slot whose signal enters here as `x`, -1 = none
    xFrom.fill(-1);
    for (int i = 0; i < ns; ++i)
        if (slot(i).role == Role::Shaper && (slot(i).bypass || readsOf(effectiveFormula(d, slot(i))).x)) xFrom[static_cast<size_t>(i)] = xSourceSlot(d.slots, i);

    // Positions: the other input of a morph node at 0 or 1 has weight 0 (the engine snaps the last 1e-4, engine_nodes.cpp kEndSnap).
    auto low = [](float p) { return !(p >= 1.0e-4f); };
    auto high = [](float p) { return p > 1.0f - 1.0e-4f; };
    auto morphWeighted = [&](int k, PortFn fn) {
        if (!d.morphs[static_cast<size_t>(k)].control.empty()) return true;  // a control formula replaces the position: either input may be in
        const float p = d.morphs[static_cast<size_t>(k)].pos.value;
        return fn == PortFn::MorphA ? !high(p) : !low(p);
    };
    auto cornerWeighted = [&](PortFn fn) {  // A top left, B top right, C bottom left, D bottom right
        const bool left = fn == PortFn::CornerA || fn == PortFn::CornerC, top = fn == PortFn::CornerA || fn == PortFn::CornerB;
        const float x = d.xy.x.value, y = d.xy.y.value;
        return (left ? !high(x) : !low(x)) && (top ? !low(y) : !high(y));
    };
    // A node whose inputs do not fit together is silent (SQN error at compile time).
    auto morphWorks = [&](int k) {
        const MorphDoc& m = d.morphs[static_cast<size_t>(k)];
        const UnitGroup a = unitOfInput(d, m.a);
        return m.present && a != UnitGroup::None && a == unitOfInput(d, m.b);
    };
    bool padWorks = d.xy.corners;
    for (size_t c = 0; padWorks && c < 4; ++c)
        padWorks = unitOfInput(d, d.xy.corner[c]) != UnitGroup::None && unitOfInput(d, d.xy.corner[c]) == unitOfInput(d, d.xy.corner[0]);

    // Who reads each slot. The engine does not publish a value for a slot that only morph nodes read (live.h), and a slot that
    // only parameter morphs read is not run at all (its knobs are what counts, so switching it off changes nothing).
    std::array<bool, kNumSlots> nodeRead{}, paramRead{}, otherRead{}, crossRead{};
    for (const GraphEdge& e : g.edges) {
        const int i = e.from.kind == CanvasKind::Slot ? d.slotIndex(e.from.id) : -1;
        if (i < 0 || i >= ns) continue;
        const size_t u = static_cast<size_t>(i);
        if (e.kind == EdgeKind::MorphInput) {
            nodeRead[u] = true;
            (d.morphs[e.to.id - 1].method == NodeMethod::Params ? paramRead : crossRead)[u] = true;
        } else if (e.kind == EdgeKind::Corner)
            nodeRead[u] = crossRead[u] = true;
        else
            otherRead[u] = true;
    }
    for (int i = 0; i < ns; ++i)
        if (const int from = xFrom[static_cast<size_t>(i)]; from >= 0) otherRead[static_cast<size_t>(from)] = true;
    auto paramOnly = [&](int i) { const size_t u = static_cast<size_t>(i); return paramRead[u] && !crossRead[u] && !otherRead[u]; };

    auto slotDelivers = [&](int i) {
        const size_t u = static_cast<size_t>(i);
        if (paramOnly(i)) return true;
        // Switched off: not a source of its own. Only a Shaper can still have audio passing through.
        if (slot(i).bypass) return slot(i).role == Role::Shaper && xFrom[u] >= 0 && s.slot[u];
        const Role r = slot(i).role;
        if (r == Role::Pitch || r == Role::Filter || r == Role::NoteIndex) return true;  // a setting, 0 included (Filter 0 = cutoff at the played note)
        return s.slot[u] || (nodeRead[u] && !otherRead[u] && audioRole(r));  // no published value: assume it sounds
    };
    std::array<bool, kNumMorphs> morphDelivers{};
    auto inputDelivers = [&](const NodeInputDoc& in) {
        if (in.ref == 0) return false;
        if (in.morph) return in.ref <= static_cast<uint32_t>(kNumMorphs) && morphDelivers[in.ref - 1];
        const int i = d.slotIndex(in.ref);
        return i >= 0 && i < ns && slotDelivers(i);
    };
    for (int k = 0; k < kNumMorphs; ++k) {  // a morph node reads only morph nodes with a lower number
        const MorphDoc& m = d.morphs[static_cast<size_t>(k)];
        morphDelivers[static_cast<size_t>(k)] = morphWorks(k) && ((morphWeighted(k, PortFn::MorphA) && inputDelivers(m.a)) || (morphWeighted(k, PortFn::MorphB) && inputDelivers(m.b)));
    }
    bool padDelivers = false;
    for (size_t c = 0; padWorks && c < 4; ++c)
        padDelivers = padDelivers || (cornerWeighted(static_cast<PortFn>(static_cast<size_t>(PortFn::CornerA) + c)) && inputDelivers(d.xy.corner[c]));

    // Does the node at the end of the cable use what comes in there?
    auto uses = [&](const GraphEdge& e) {
        switch (e.to.kind) {
            case CanvasKind::Slot: {
                const int i = d.slotIndex(e.to.id);
                // switched off: the formula does not run, only what a Shaper passes on still comes in
                const bool passed = slot(i).bypass && e.to.fn == PortFn::Read && e.from.kind == CanvasKind::Slot && d.slotIndex(e.from.id) == xFrom[static_cast<size_t>(i)];
                return !slot(i).bypass || passed || paramOnly(i);
            }
            case CanvasKind::Morph: return e.to.fn == PortFn::MorphPos || (morphWorks(static_cast<int>(e.to.id) - 1) && morphWeighted(static_cast<int>(e.to.id) - 1, e.to.fn));
            case CanvasKind::Xy: return padWorks && cornerWeighted(e.to.fn);
            case CanvasKind::Macro:
            case CanvasKind::Output: break;
            case CanvasKind::Effect: {  // the setting counts while its effect is on (the switch itself always does)
                const Setting on = e.to.id == 1 ? Setting::ChorusOn : e.to.id == 2 ? Setting::DelayOn : Setting::ReverbOn;
                return e.to.param == static_cast<int>(on) || effectiveSetting(d, on) >= 0.5;
            }
        }
        return true;
    };

    // Which nodes take part: backwards from the output, along the cables that are used (and along `x`).
    std::array<bool, kNumSlots> slotPart{};
    std::array<bool, kNumMorphs> morphPart{};
    bool padPart = false;
    auto takesPart = [&](const PortRef& p) {
        switch (p.kind) {
            case CanvasKind::Slot: return static_cast<bool>(slotPart[static_cast<size_t>(d.slotIndex(p.id))]);
            case CanvasKind::Morph: return static_cast<bool>(morphPart[p.id - 1]);
            case CanvasKind::Xy: return padPart;
            case CanvasKind::Output:
            case CanvasKind::Effect: return true;
            case CanvasKind::Macro: break;
        }
        return false;
    };
    for (bool more = true; more;) {
        more = false;
        auto mark = [&](bool& flag) { more = more || !flag, flag = true; };
        for (const GraphEdge& e : g.edges) {
            if (!takesPart(e.to) || !uses(e)) continue;
            if (e.from.kind == CanvasKind::Slot) mark(slotPart[static_cast<size_t>(d.slotIndex(e.from.id))]);
            else if (e.from.kind == CanvasKind::Morph) mark(morphPart[e.from.id - 1]);
            else if (e.from.kind == CanvasKind::Xy && e.from.fn == PortFn::Out) mark(padPart);  // the pad's position is not its sound
        }
        for (int i = 0; i < ns; ++i)
            if (slotPart[static_cast<size_t>(i)] && xFrom[static_cast<size_t>(i)] >= 0) mark(slotPart[static_cast<size_t>(xFrom[static_cast<size_t>(i)])]);
    }

    bool open = s.level;  // Amp and Gate multiply the sound: at 0 nothing reaches the output
    for (int i = 0; i < ns; ++i)
        if (slot(i).role == Role::Gate && !slot(i).bypass) open = open && s.slot[static_cast<size_t>(i)];

    for (size_t n = 0; n < g.edges.size(); ++n) {
        const GraphEdge& e = g.edges[n];
        if (!takesPart(e.to) || !uses(e)) continue;
        bool source = true;  // macros and the pad position are control values that are being read, also at 0
        if (e.from.kind == CanvasKind::Slot) {
            const int i = d.slotIndex(e.from.id);
            source = slotDelivers(i) || (e.to.fn == PortFn::MorphPos && !slot(i).bypass);  // a position is read at 0 too
        } else if (e.from.kind == CanvasKind::Morph)
            source = morphDelivers[e.from.id - 1];
        else if (e.from.kind == CanvasKind::Xy && e.from.fn == PortFn::Out)
            source = padDelivers;
        flows[n] = source && (e.to.fn != PortFn::AudioIn || open);
    }
    return flows;
}

// ---------------------------------------------------------------- sizes and places

void nodeSize(CanvasKind kind, float& w, float& h) {
    switch (kind) {
        case CanvasKind::Slot: w = kNodeW, h = kSlotH; break;
        case CanvasKind::Morph: w = kNodeW, h = kMorphH; break;
        case CanvasKind::Xy: w = kNodeW, h = kXyH; break;
        case CanvasKind::Macro: w = kMacroW, h = kMacroH; break;
        case CanvasKind::Output: w = kOutputW, h = kOutputH; break;
        case CanvasKind::Effect: w = kNodeW, h = kHeadH + 24.0f; break;
    }
}

void nodeSize(const GraphNode& node, float& w, float& h) {
    nodeSize(node.kind, w, h);
    if (node.curve) h += kCurveH;
    if (node.kind == CanvasKind::Effect) h = kHeadH + 10.0f + 16.0f * static_cast<float>(std::max<size_t>(1, node.ports.size()));  // without ports: one line for dry/wet
}

uint32_t effectNodeOf(Setting s) {
    return s < Setting::DelayOn ? 1u : s < Setting::ReverbOn ? 2u : 3u;
}

Point2 effectNodePos(const Document& d, const Graph& graph, uint32_t id) {
    float right = 0.0f, top = 0.0f;
    for (const GraphNode& n : graph.nodes) {
        if (n.kind == CanvasKind::Effect) continue;
        float w, h;
        nodeSize(n, w, h);
        const Point2 p = nodePos(d, n.kind, n.id);
        right = std::max(right, p.x + w);
        if (n.kind == CanvasKind::Output) top = p.y;
    }
    float y = top;
    for (const GraphNode& n : graph.nodes) {
        if (n.kind != CanvasKind::Effect) continue;
        if (n.id == id) break;
        float w, h;
        nodeSize(n, w, h);
        y += h + 14.0f;
    }
    return {right + kColumn - kNodeW, y};
}

Point2 defaultNodePos(const Document& d, CanvasKind kind, uint32_t id) {
    constexpr float rowSlots = 96.0f, rowMacros = 8.0f, rowBelow = 200.0f;
    const int n = static_cast<int>(d.slots.size());
    // A morph node (or a pad with corners) gets a column of its own right after the slot it reads last, in the row below, so its cables
    // run forward like all others: the slots behind it move one column to the right. Nodes with the same place share the column.
    std::vector<int> lages;
    auto note = [&](int lage) {
        if (lage >= 1 && std::find(lages.begin(), lages.end(), lage) == lages.end()) lages.push_back(lage);
    };
    for (int k = 0; k < kNumMorphs; ++k) note(morphLage(d, k));
    if (d.xy.corners) note(xyLage(d));
    std::sort(lages.begin(), lages.end());
    auto slotColumn = [&](int index) {
        int c = index;
        for (int l : lages) c += l <= index ? 1 : 0;
        return c;
    };
    auto nodeColumn = [&](int lage) {
        const auto it = std::find(lages.begin(), lages.end(), lage);
        return it == lages.end() ? 0 : lage + static_cast<int>(it - lages.begin());
    };
    switch (kind) {
        case CanvasKind::Slot: return {static_cast<float>(slotColumn(std::max(0, d.slotIndex(id)))) * kColumn, rowSlots};
        case CanvasKind::Macro: return {static_cast<float>(id - 1) * (kMacroW + 6.0f), rowMacros};
        case CanvasKind::Output: return {static_cast<float>(std::max(1, n) + static_cast<int>(lages.size())) * kColumn + 8.0f, rowSlots};
        case CanvasKind::Effect: return effectNodePos(d, buildGraph(d), id);
        case CanvasKind::Morph:
        case CanvasKind::Xy: break;
    }
    // Where two nodes of the row below would overlap, the later one moves down.
    struct R { float x, y, w, h; };
    std::vector<R> placed;
    auto place = [&](CanvasKind k, uint32_t i) -> Point2 {
        const int lage = k == CanvasKind::Xy ? xyLage(d) : morphLage(d, static_cast<int>(i) - 1);
        float w, h;
        nodeSize(k, w, h);
        float x = static_cast<float>(nodeColumn(lage)) * kColumn, y = rowBelow;
        if (k == CanvasKind::Xy && lage < 1) y = rowBelow + 120.0f;  // a pad without corners has no cables: out of the way below the first slot
        for (bool moved = true; moved;) {
            moved = false;
            for (const R& r : placed)
                if (x < r.x + r.w + 6 && r.x < x + w + 6 && y < r.y + r.h + 6 && r.y < y + h + 6) y = r.y + r.h + 10, moved = true;
        }
        placed.push_back({x, y, w, h});
        return {x, y};
    };
    for (int k = 0; k < kNumMorphs; ++k) {
        if (!d.morphs[static_cast<size_t>(k)].present) continue;
        const Point2 p = place(CanvasKind::Morph, static_cast<uint32_t>(k + 1));
        if (kind == CanvasKind::Morph && id == static_cast<uint32_t>(k + 1)) return p;
    }
    const Point2 p = place(CanvasKind::Xy, 1);
    return kind == CanvasKind::Xy ? p : Point2{};
}

Point2 nodePos(const Document& d, CanvasKind kind, uint32_t id) {
    if (const CanvasPos* p = d.canvasPos(kind, id)) return {p->x, p->y};
    return defaultNodePos(d, kind, id);
}

// ---------------------------------------------------------------- connections

namespace {
int cornerIndex(PortFn fn) { return static_cast<int>(fn) - static_cast<int>(PortFn::CornerA); }
}  // namespace

std::string readTokenFor(const Document& d, const PortRef& from) {
    switch (from.kind) {
        case CanvasKind::Slot: return "s" + std::to_string(d.slotIndex(from.id) + 1);
        case CanvasKind::Morph: return "morph" + std::to_string(from.id);
        case CanvasKind::Macro: return "m" + std::to_string(from.id);
        case CanvasKind::Xy: return from.fn == PortFn::XyPosOut ? "xy_x" : "xy";
        case CanvasKind::Output:
        case CanvasKind::Effect: break;
    }
    return {};
}

ConnectIssue checkConnection(const Document& d, const PortRef& from, const PortRef& to) {
    if (!isOutputPort(from.fn)) return ConnectIssue::NotAnOutput;
    if (!nodeExists(d, from.kind, from.id) || !nodeExists(d, to.kind, to.id)) return ConnectIssue::NoSuchNode;
    if (from.kind == CanvasKind::Output) return ConnectIssue::NotAnOutput;
    if (!isConnectable(to.fn)) return ConnectIssue::NotAnInput;
    if (from.kind == to.kind && from.id == to.id) return ConnectIssue::SameNode;
    const bool fromSlot = from.kind == CanvasKind::Slot;
    const int fromNum = fromSlot ? slotNumber(d, from.id) : 0;
    switch (to.fn) {
        case PortFn::Read: {
            if (to.kind != CanvasKind::Slot) return ConnectIssue::NotAnInput;
            const int i = d.slotIndex(to.id), num = i + 1;
            const SlotDoc& s = d.slots[static_cast<size_t>(i)];
            if (s.role == Role::NoteIndex && !(from.kind == CanvasKind::Macro || (from.kind == CanvasKind::Xy && from.fn == PortFn::XyPosOut))) return ConnectIssue::NoteIndex;
            if (fromSlot && fromNum >= num) return ConnectIssue::Backward;
            if (from.kind == CanvasKind::Morph && morphLage(d, static_cast<int>(from.id) - 1) >= num) return ConnectIssue::Backward;
            if (from.kind == CanvasKind::Xy && from.fn == PortFn::Out && xyLage(d) >= num) return ConnectIssue::Backward;
            const std::string text = effectiveFormula(d, s), tok = readTokenFor(d, from);
            for (const Ident& id : scanIdents(text))
                if (id.len == tok.size() && text.compare(id.pos, id.len, tok) == 0) return ConnectIssue::AlreadyConnected;
            return ConnectIssue::None;
        }
        case PortFn::PitchSource: {
            if (to.kind != CanvasKind::Slot) return ConnectIssue::NotAnInput;
            const int i = d.slotIndex(to.id);
            const SlotDoc& s = d.slots[static_cast<size_t>(i)];
            if (s.role != Role::Osc) return ConnectIssue::NotAnInput;
            if (!fromSlot || d.slots[static_cast<size_t>(fromNum - 1)].role != Role::Pitch) return ConnectIssue::WrongType;
            if (fromNum >= i + 1) return ConnectIssue::Backward;
            if (s.pitchSource == from.id) return ConnectIssue::AlreadyConnected;
            return ConnectIssue::None;
        }
        case PortFn::MorphA:
        case PortFn::MorphB: {
            if (to.kind != CanvasKind::Morph) return ConnectIssue::NotAnInput;
            const int k = static_cast<int>(to.id) - 1;
            const MorphDoc& m = d.morphs[static_cast<size_t>(k)];
            if (from.fn != PortFn::Out || (from.kind != CanvasKind::Slot && from.kind != CanvasKind::Morph)) return ConnectIssue::WrongType;
            if (from.kind == CanvasKind::Morph && static_cast<int>(from.id) - 1 >= k) return ConnectIssue::Backward;
            NodeInputDoc in;
            in.morph = from.kind == CanvasKind::Morph, in.ref = from.id;
            const UnitGroup u = unitOfInput(d, in);
            if (u == UnitGroup::None) return ConnectIssue::NodeNotAllowed;
            const NodeInputDoc& other = to.fn == PortFn::MorphA ? m.b : m.a;
            const NodeInputDoc& same = to.fn == PortFn::MorphA ? m.a : m.b;
            if (u != unitOfInput(d, other)) return ConnectIssue::WrongUnit;
            if (same == in) return ConnectIssue::AlreadyConnected;
            Document next = d;
            (to.fn == PortFn::MorphA ? next.morphs[static_cast<size_t>(k)].a : next.morphs[static_cast<size_t>(k)].b) = in;
            if (forwardViolations(next) > forwardViolations(d)) return ConnectIssue::Backward;
            return ConnectIssue::None;
        }
        default: break;
    }
    // corners
    if (to.kind != CanvasKind::Xy) return ConnectIssue::NotAnInput;
    if (!d.xy.corners) return ConnectIssue::PadNeedsCorners;
    if (from.fn != PortFn::Out || (from.kind != CanvasKind::Slot && from.kind != CanvasKind::Morph)) return ConnectIssue::WrongType;
    NodeInputDoc in;
    in.morph = from.kind == CanvasKind::Morph, in.ref = from.id;
    const UnitGroup u = unitOfInput(d, in);
    if (u == UnitGroup::None) return ConnectIssue::NodeNotAllowed;
    const int c = cornerIndex(to.fn);
    if (u != unitOfInput(d, d.xy.corner[static_cast<size_t>((c + 1) % 4)])) return ConnectIssue::WrongUnit;
    if (d.xy.corner[static_cast<size_t>(c)] == in) return ConnectIssue::AlreadyConnected;
    Document next = d;
    next.xy.corner[static_cast<size_t>(c)] = in;
    if (forwardViolations(next) > forwardViolations(d)) return ConnectIssue::Backward;
    return ConnectIssue::None;
}

std::vector<PortCheck> checkAllInputs(const Document& d, const PortRef& from) {
    std::vector<PortCheck> out;
    const Graph g = buildGraph(d);
    for (const GraphNode& n : g.nodes)
        for (const GraphPort& p : n.ports) {
            if (!isConnectable(p.fn)) continue;
            const PortRef to{n.kind, n.id, p.fn};
            out.push_back({to, checkConnection(d, from, to)});
        }
    return out;
}

// ---------------------------------------------------------------- formula edits

std::string formulaWithRead(const std::string& text, std::string_view token) {
    size_t b = text.find_first_not_of(" \t\r\n"), e = text.find_last_not_of(" \t\r\n");
    if (b == std::string::npos) return std::string(token);
    const std::string core = text.substr(b, e - b + 1);
    if (core == "0") return std::string(token);
    // Comparison and logic bind weaker than `+`: `a > b` would turn into `a > (b + s1)`. Everything else keeps its meaning without brackets.
    const bool wrap = core.find_first_of("<>=!&|") != std::string::npos;
    return (wrap ? "(" + core + ")" : core) + " + " + std::string(token);
}

std::string formulaWithoutRead(const std::string& text, std::string_view token) {
    std::string t = text;
    std::vector<Ident> hits;
    for (const Ident& id : scanIdents(t))
        if (id.len == token.size() && t.compare(id.pos, id.len, token) == 0) hits.push_back(id);
    auto skipBack = [&](size_t i) {  // index of the last non-space char before i, or npos
        while (i > 0 && (t[i - 1] == ' ' || t[i - 1] == '\t')) --i;
        return i == 0 ? std::string::npos : i - 1;
    };
    auto skipFwd = [&](size_t i) {
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t')) ++i;
        return i;
    };
    for (size_t h = hits.size(); h-- > 0;) {
        const size_t pos = hits[h].pos, end = pos + hits[h].len;
        const size_t bk = skipBack(pos), fw = skipFwd(end);
        const char before = bk == std::string::npos ? '\0' : t[bk];
        const char after = fw >= t.size() ? '\0' : t[fw];
        // `... + s1` followed by the end, a bracket or another sum term: the term disappears.
        if (before == '+' && (after == '\0' || after == ')' || after == '+' || after == '-')) {
            const size_t bk2 = skipBack(bk);
            const char b2 = bk2 == std::string::npos ? '\0' : t[bk2];
            if (std::string("*/^(<>=!&|,%").find(b2) == std::string::npos || b2 == '\0') {
                t.erase(bk2 == std::string::npos ? 0 : bk2 + 1, end - (bk2 == std::string::npos ? 0 : bk2 + 1));
                continue;
            }
        }
        // `s1 + ...` at the start (or after a bracket or comma): the term and its plus disappear.
        if (after == '+' && (before == '\0' || before == '(' || before == ',')) {
            t.erase(pos, skipFwd(fw + 1) - pos);
            continue;
        }
        t.replace(pos, hits[h].len, "0");  // anywhere else the read keeps its place and counts as silence
    }
    const size_t b = t.find_first_not_of(" \t\r\n"), e = t.find_last_not_of(" \t\r\n");
    if (b == std::string::npos) return "0";
    return t.substr(b, e - b + 1);
}

// ---------------------------------------------------------------- commands

std::optional<Command> connectCommand(const Document& d, const PortRef& from, const PortRef& to, ConnectIssue* issue) {
    const ConnectIssue why = checkConnection(d, from, to);
    if (issue) *issue = why;
    if (why != ConnectIssue::None) return std::nullopt;
    switch (to.fn) {
        case PortFn::Read: {
            const SlotDoc& s = d.slots[static_cast<size_t>(d.slotIndex(to.id))];
            return makeFormulaEdit(d, s.id, formulaWithRead(s.formula, readTokenFor(d, from)));
        }
        case PortFn::PitchSource: return Command(SetSlotOption{to.id, SlotOption::PitchSource, static_cast<int>(from.id)});
        case PortFn::MorphA:
        case PortFn::MorphB: {
            const int k = static_cast<int>(to.id) - 1;
            MorphDoc m = d.morphs[static_cast<size_t>(k)];
            NodeInputDoc in;
            in.morph = from.kind == CanvasKind::Morph, in.ref = from.id;
            (to.fn == PortFn::MorphA ? m.a : m.b) = in;
            return Command(SetMorph{k, m});
        }
        default: {
            XyDoc xy = d.xy;
            NodeInputDoc in;
            in.morph = from.kind == CanvasKind::Morph, in.ref = from.id;
            xy.corner[static_cast<size_t>(cornerIndex(to.fn))] = in;
            return Command(SetXy{xy});
        }
    }
}

std::optional<Command> disconnectCommand(const Document& d, const GraphEdge& e, DisconnectIssue* issue) {
    auto fail = [&](DisconnectIssue why) -> std::optional<Command> {
        if (issue) *issue = why;
        return std::nullopt;
    };
    if (issue) *issue = DisconnectIssue::None;
    const Graph g = buildGraph(d);
    if (std::find(g.edges.begin(), g.edges.end(), e) == g.edges.end()) return fail(DisconnectIssue::NoSuchEdge);
    switch (e.kind) {
        case EdgeKind::Derived: return fail(DisconnectIssue::Derived);
        case EdgeKind::ShaperInput: return fail(DisconnectIssue::ShaperInput);
        case EdgeKind::MorphInput:
        case EdgeKind::Corner: return fail(DisconnectIssue::NeedsInput);
        case EdgeKind::PitchSource: return Command(SetSlotOption{e.to.id, SlotOption::PitchSource, 0});
        case EdgeKind::Read: {
            const int i = d.slotIndex(e.to.id);
            if (i < 0) return fail(DisconnectIssue::NoSuchEdge);
            const SlotDoc& s = d.slots[static_cast<size_t>(i)];
            return makeFormulaEdit(d, s.id, formulaWithoutRead(s.formula, readTokenFor(d, e.from)));
        }
    }
    return fail(DisconnectIssue::NoSuchEdge);
}

std::optional<Command> removeNodeCommand(const Document& d, CanvasKind kind, uint32_t id) {
    if (kind != CanvasKind::Morph || !nodeExists(d, kind, id)) return std::nullopt;
    MorphDoc m = d.morphs[id - 1];
    m.present = false;
    m.a = m.b = {};
    m.control.clear();
    return Command(SetMorph{static_cast<int>(id) - 1, m});
}

bool nodeReadableBySlot(const Document& d, CanvasKind kind, uint32_t id, int slotIndex) {
    const int num = slotIndex + 1;
    if (kind == CanvasKind::Morph) return id >= 1 && id <= kNumMorphs && d.morphs[id - 1].present && morphLage(d, static_cast<int>(id) - 1) < num;
    if (kind == CanvasKind::Xy) return d.xy.corners && xyLage(d) < num;
    return false;
}

}  // namespace sqn
