// "Delete a slot": the opposite of "drop a node onto a cable" (graph_splice.cpp). The cable A -> N -> B becomes A -> B.
//
// A, what N takes as its signal, is one source of the same signal type as N's output, among the cables into N and, for a Shaper,
// its `x`:
//   1. a plain term at the end of the formula (`... + s1`), or the formula is just that name: that is what a cable writes;
//   2. else a Shaper's `x`;
//   3. else the slot, morph node or pad written last. Macros and the pad position count in rule 1 only: elsewhere they are settings.
// A slot that is switched off takes nothing: a Shaper passes `x` on, every other slot is its neutral value.
//
// B reads A instead of N wherever checkConnection allows it. What cannot be joined is cut as "disconnect" would cut it. A morph node
// or the pad cannot lose an input: then nothing is deleted. A Shaper's `x` that was N is followed too, so that no other signal slips in.
#include "sqn/graph.h"

#include <algorithm>

#include "sqn/engine.h"
#include "sqn/session.h"  // ampCannotFall

namespace sqn {

namespace {

bool wordChar(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// Calls `f(start, length)` for every run of letters, digits and `_`.
template <class F>
void eachWord(const std::string& text, F f) {
    for (size_t i = 0; i < text.size();) {
        if (!wordChar(text[i])) {
            ++i;
            continue;
        }
        const size_t start = i;
        while (i < text.size() && wordChar(text[i])) ++i;
        f(start, i - start);
    }
}

bool reads(const std::string& text, const std::string& name) {
    bool found = false;
    eachWord(text, [&](size_t at, size_t n) { found = found || text.compare(at, n, name) == 0; });
    return found;
}

std::string renamed(const std::string& text, const std::string& from, const std::string& to) {
    std::string out;
    size_t done = 0;
    eachWord(text, [&](size_t at, size_t n) {
        if (text.compare(at, n, from) != 0) return;
        out += text.substr(done, at - done) + to;
        done = at + n;
    });
    return out + text.substr(done);
}

struct Source {
    PortRef from;
    std::string token;  // as a formula writes it
    bool viaX = false;
};

std::optional<Source> signalOfSlot(const Document& d, const Graph& g, int n) {
    const SlotDoc& s = d.slots[static_cast<size_t>(n)];
    const int x = s.role == Role::Shaper ? xSourceSlot(d.slots, n) : -1;
    const PortRef xFrom = x >= 0 ? PortRef{CanvasKind::Slot, d.slots[static_cast<size_t>(x)].id, PortFn::Out} : PortRef{};
    if (s.bypass) {
        if (x < 0) return std::nullopt;
        return Source{xFrom, readTokenFor(d, xFrom), true};
    }
    const SignalType type = signalOf(s.role);
    const PortRef in{CanvasKind::Slot, s.id, PortFn::Read};
    std::vector<Source> sources;
    for (const GraphEdge& e : g.edges)
        if (e.to == in && e.kind == EdgeKind::Read && e.type == type) {
            sources.push_back({e.from, readTokenFor(d, e.from)});
            if (e.from.fn == PortFn::XyPosOut) sources.push_back({e.from, "xy_y"});
        }
    const std::string& text = s.formula;
    // 1. the term at the end
    const size_t last = text.find_last_not_of(" \t\r\n");
    for (const Source& c : sources) {
        if (last == std::string::npos || last + 1 < c.token.size()) break;
        const size_t at = last + 1 - c.token.size();
        if (text.compare(at, c.token.size(), c.token) != 0 || (at > 0 && wordChar(text[at - 1]))) continue;
        const size_t before = at == 0 ? std::string::npos : text.find_last_not_of(" \t\r\n", at - 1);
        if (before == std::string::npos || text[before] == '+') return c;
    }
    // 2. a Shaper's x
    if (x >= 0 && reads(effectiveFormula(d, s), "x")) return Source{xFrom, readTokenFor(d, xFrom), true};
    // 3. written last
    std::optional<Source> found;
    eachWord(text, [&](size_t at, size_t len) {
        for (const Source& c : sources)
            if (c.from.kind != CanvasKind::Macro && c.from.fn == PortFn::Out && text.compare(at, len, c.token) == 0) found = c;
    });
    return found;
}

// A product with the factor 0 (`0`, `0 * 0.5`): what a cut of a factor leaves. Silent, not loud.
bool plainlyZero(const std::string& text) {
    if (text.find_first_of("()+-/^") != std::string::npos) return false;
    for (size_t at = 0; at <= text.size();) {
        const size_t end = std::min(text.find('*', at), text.size());
        const size_t from = text.find_first_not_of(" \t\r\n", at);
        if (from < end && text[from] == '0' && text.find_first_not_of(" \t\r\n", from + 1) >= end) return true;
        at = end + 1;
    }
    return false;
}

int lastSound(const Document& d) {
    for (int i = static_cast<int>(d.slots.size()) - 1; i >= 0; --i)
        if (const Role r = d.slots[static_cast<size_t>(i)].role; r == Role::Osc || r == Role::Shaper) return i;
    return -1;
}

}  // namespace

DeletePlan planDeleteSlot(const Document& d, SlotId slot) {
    DeletePlan plan;
    const int n = d.slotIndex(slot);
    if (n < 0) {
        plan.issue = DeleteIssue::NoSuchSlot;
        return plan;
    }
    const SlotDoc& gone = d.slots[static_cast<size_t>(n)];
    const Graph g = buildGraph(d);
    const std::optional<Source> a = signalOfSlot(d, g, n);
    const PortRef out{CanvasKind::Slot, slot, PortFn::Out};
    const std::string mine = readTokenFor(d, out);
    const bool one = gone.bypass && (gone.role == Role::Amp || gone.role == Role::Gate);  // the neutral value of a switched-off slot

    Document next = d;
    std::vector<Command> items;
    bool ok = true;
    auto push = [&](Command c) {
        ok = ok && applyCommand(next, c, false).ok;
        items.push_back(std::move(c));
    };
    auto effect = [&](DeleteEffect::Kind kind, PortRef target, PortRef source = {}) {
        const DeleteEffect e{kind, target, source};
        if (std::find(plan.effects.begin(), plan.effects.end(), e) == plan.effects.end()) plan.effects.push_back(e);
    };
    // `name` (what reads the deleted slot: `sN`, or `x`) in a formula: by A, by the neutral 1, or cut.
    auto rewrite = [&](std::string& text, const std::string& name, const PortRef& target, bool allowed) {
        using K = DeleteEffect::Kind;
        if (a && !(one && name != "x") && allowed) {
            text = renamed(text, name, a->token);
            effect(K::Joined, target, a->from);
        } else if (one && name != "x") {
            text = renamed(text, name, "1");
            effect(K::Constant, target);
        } else {
            text = formulaWithoutRead(text, name);
            effect(K::Cut, target);
        }
    };

    // slot formulas, `x` and pitch sources
    for (size_t i = 0; i < d.slots.size(); ++i) {
        if (static_cast<int>(i) == n) continue;
        const SlotDoc& b = d.slots[i];
        const PortRef in{CanvasKind::Slot, b.id, PortFn::Read};
        const bool allowed = a && checkConnection(d, a->from, in) == ConnectIssue::None;
        std::string text = b.formula;
        if (reads(text, mine)) rewrite(text, mine, in, allowed);
        if (b.role == Role::Shaper && xSourceSlot(d.slots, static_cast<int>(i)) == n && (b.bypass || reads(effectiveFormula(d, b), "x"))) {
            auto rest = d.slots;
            rest.erase(rest.begin() + n);
            const int j = xSourceSlot(rest, static_cast<int>(i) - 1);
            const PortRef now = j >= 0 ? PortRef{CanvasKind::Slot, rest[static_cast<size_t>(j)].id, PortFn::Out} : PortRef{};
            const bool same = a && j >= 0 && now == a->from;
            if (reads(effectiveFormula(d, b), "x")) {
                if (same)
                    effect(DeleteEffect::Kind::Joined, in, a->from);  // `x` follows by itself
                else
                    rewrite(text, "x", in, allowed && !reads(b.formula, a->token));
            }
            if (b.bypass) {
                if (same)
                    effect(DeleteEffect::Kind::Joined, in, a->from);
                else if (j >= 0)
                    effect(DeleteEffect::Kind::Passes, in, now);
                else
                    effect(DeleteEffect::Kind::Cut, in);
            }
        }
        if (text != b.formula) push(makeFormulaEdit(next, b.id, text));
        if (b.pitchSource == slot) {
            const PortRef pitch{CanvasKind::Slot, b.id, PortFn::PitchSource};
            if (a && checkConnection(d, a->from, pitch) == ConnectIssue::None) {
                push(SetSlotOption{b.id, SlotOption::PitchSource, static_cast<int>(a->from.id)});
                effect(DeleteEffect::Kind::Joined, pitch, a->from);
            } else {
                push(SetSlotOption{b.id, SlotOption::PitchSource, 0});
                effect(DeleteEffect::Kind::PlainNote, pitch);
            }
        }
    }

    // morph nodes and the pad: inputs can only be joined, a control formula like a slot
    auto join = [&](NodeInputDoc& in, const PortRef& target) {
        if (in.morph || in.ref != slot) return true;
        if (!a || (a->from.kind != CanvasKind::Slot && a->from.kind != CanvasKind::Morph) || a->from.fn != PortFn::Out) return false;
        const PortRef from = a->from;
        if (const ConnectIssue why = checkConnection(d, from, target); why != ConnectIssue::None && why != ConnectIssue::AlreadyConnected) return false;
        in.morph = from.kind == CanvasKind::Morph, in.ref = from.id;
        effect(DeleteEffect::Kind::Joined, target, from);
        return true;
    };
    for (int k = 0; k < kNumMorphs; ++k) {
        const MorphDoc& m = d.morphs[static_cast<size_t>(k)];
        if (!m.present) continue;
        const uint32_t id = static_cast<uint32_t>(k + 1);
        MorphDoc to = m;
        const bool first = join(to.a, {CanvasKind::Morph, id, PortFn::MorphA});
        const bool second = join(to.b, {CanvasKind::Morph, id, PortFn::MorphB});
        if (!first || !second) plan.nodes.push_back(id);
        if (reads(m.control, mine)) {
            const PortRef target{CanvasKind::Morph, id, PortFn::MorphPos};
            rewrite(to.control, mine, target, a.has_value());
            if (to.control == "0") to.control.clear();  // nothing left: the position is the knob's again
        }
        if (!(to == m)) push(SetMorph{k, to});
    }
    if (d.xy.corners) {
        XyDoc to = d.xy;
        const PortFn corners[4] = {PortFn::CornerA, PortFn::CornerB, PortFn::CornerC, PortFn::CornerD};
        bool joined = true;
        for (size_t c = 0; c < 4; ++c) joined = join(to.corner[c], {CanvasKind::Xy, 1, corners[c]}) && joined;
        if (!joined) plan.nodes.push_back(0);
        if (!(to == d.xy)) push(SetXy{to});
    }
    auto refuse = [&](DeleteIssue why) {
        plan.issue = why;
        plan.command.reset();
        plan.effects.clear();
        return plan;
    };
    if (!plan.nodes.empty()) return refuse(DeleteIssue::NodeNeedsIt);

    // In a layout the user has touched nothing jumps: a node without a stored place gets the one it has now. Otherwise the default
    // places close up by themselves.
    if (!d.canvas.empty())
        for (const GraphNode& node : g.nodes) {
            if (node.kind == CanvasKind::Effect || (node.kind == CanvasKind::Slot && node.id == slot) || d.canvasPos(node.kind, node.id)) continue;
            const Point2 at = nodePos(d, node.kind, node.id);
            push(SetNodePos{node.kind, node.id, at.x, at.y, false});
        }
    push(RemoveSlot{slot});
    Command all = makeBatch(std::move(items));
    Document after = d;
    const CommandResult applied = applyCommand(after, all);
    if (!ok || !applied.ok) {
        plan.errors = applied.errors;
        return refuse(DeleteIssue::Refused);
    }
    // Never leave a patch that compiles worse than before.
    const PatchCompileResult was = compilePatch(toPatchDef(d)), is = compilePatch(toPatchDef(after));
    if (is.errors.size() > was.errors.size() || is.nodeErrors.size() > was.nodeErrors.size() || (was.patch && !is.patch)) {
        for (const auto& e : is.errors) plan.errors.push_back(e.diag);
        for (const auto& e : is.nodeErrors) plan.errors.push_back(e.diag);
        return refuse(DeleteIssue::Refused);
    }
    // A cut must not take the fall out of an Amp (`exp(-s2)` would become `exp(-0)`, full level until the engine gives up after 30 s).
    for (const DeleteEffect& e : plan.effects) {
        if (e.kind != DeleteEffect::Kind::Cut || e.target.kind != CanvasKind::Slot) continue;
        const SlotDoc& b = after.slots[static_cast<size_t>(after.slotIndex(e.target.id))];
        if (b.role == Role::Amp && !b.bypass && !plainlyZero(b.formula) && ampCannotFall(b.formula)) {
            plan.errors.push_back(makeDiagnostic(ErrorId::AmpNoRelease, 0, 1));
            return refuse(DeleteIssue::Refused);
        }
    }
    // The deleted slot made the sound, and what makes it now is not what stood in for it.
    if (lastSound(d) == n) {
        const int j = lastSound(after);
        if (j >= 0) {
            const PortRef now{CanvasKind::Slot, after.slots[static_cast<size_t>(j)].id, PortFn::Out};
            if (!a || !(a->from == now)) effect(DeleteEffect::Kind::Output, {CanvasKind::Output, 1, PortFn::AudioIn}, now);
        }
    }
    plan.command = std::move(all);
    return plan;
}

}  // namespace sqn
