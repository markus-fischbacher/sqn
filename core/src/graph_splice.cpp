// "Drop a node onto a cable": the slot is switched in between. The cable A -> B becomes A -> N -> B. Only what a person could do by
// hand with two cable drags, under the same rules (checkConnection), as one command.
//   * N: the dropped slot. It gets `+ A` in its formula (the ordinary read cable), unless it takes A already (it reads it, or it is
//     a Shaper whose `x` is A).
//   * B: what the cable led to now leads from N. In a formula EVERY read of A is replaced by N: the one cable stands for all of them.
//     The number of places is reported, so that the caller can say it.
//   * Refused: cables that only show something (macro via knob, resonance, effects, output), a Shaper's `x` cable (the slot numbers
//     decide it), and a B that reads N already, as `sN` or as `x` (two reads would add up to something nobody asked for).
#include "sqn/graph.h"

#include <algorithm>

namespace sqn {

namespace {

bool wordChar(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// Replaces the name `from` (a whole word) by `to`; returns how often.
int renameReads(std::string& text, const std::string& from, const std::string& to) {
    std::string out;
    int count = 0;
    size_t i = 0;
    while (i < text.size()) {
        if (!wordChar(text[i])) {
            out += text[i++];
            continue;
        }
        const size_t start = i;
        while (i < text.size() && wordChar(text[i])) ++i;
        const std::string word = text.substr(start, i - start);
        count += word == from;
        out += word == from ? to : word;
    }
    text = out;
    return count;
}

int readCount(std::string text, const std::string& token) { return renameReads(text, token, token); }

// Does the slot take the signal of slot `from` as it is: it reads it, or it is a Shaper whose `x` is that slot.
bool takesAlready(const Document& d, int n, const PortRef& from, bool& viaX) {
    const SlotDoc& s = d.slots[static_cast<size_t>(n)];
    if (readCount(s.formula, readTokenFor(d, from)) > 0) return true;
    if (s.role != Role::Shaper || from.kind != CanvasKind::Slot || readCount(effectiveFormula(d, s), "x") == 0) return false;
    const int i = xSourceSlot(d.slots, n);
    return viaX = i >= 0 && d.slots[static_cast<size_t>(i)].id == from.id;
}

}  // namespace

SplicePlan planSplice(const Document& d, const GraphEdge& edge, SlotId slot) {
    SplicePlan plan;
    auto refuse = [&](SpliceIssue why, ConnectIssue connect = ConnectIssue::None) {
        plan.issue = why;
        plan.connect = connect;
        plan.command.reset();
        return plan;
    };
    const int n = d.slotIndex(slot);
    const Graph g = buildGraph(d);
    if (n < 0 || std::find(g.edges.begin(), g.edges.end(), edge) == g.edges.end()) return refuse(SpliceIssue::NotHere);
    const PortRef from = edge.from, to = edge.to;
    if ((from.kind == CanvasKind::Slot && from.id == slot) || (to.kind == CanvasKind::Slot && to.id == slot)) return refuse(SpliceIssue::NotHere);
    if (edge.kind == EdgeKind::Derived) return refuse(SpliceIssue::Derived);
    // No slot can get between a source and the `x` it feeds: an Osc or Shaper numbered in between would be `x` already.
    if (edge.kind == EdgeKind::ShaperInput) return refuse(SpliceIssue::ShaperInput);

    std::vector<Command> items;
    Document next = d;
    const PortRef in{CanvasKind::Slot, slot, PortFn::Read}, out{CanvasKind::Slot, slot, PortFn::Out};
    if (!takesAlready(d, n, from, plan.viaX)) {
        ConnectIssue why = ConnectIssue::None;
        const auto first = connectCommand(d, from, in, &why);
        if (!first) return refuse(SpliceIssue::Rule, why);
        if (!applyCommand(next, *first).ok) return refuse(SpliceIssue::Rule);
        items.push_back(*first);
        plan.added = true;
    }
    if (edge.kind == EdgeKind::Read) {
        const SlotDoc& b = next.slots[static_cast<size_t>(next.slotIndex(to.id))];
        const std::string mine = readTokenFor(next, out);
        const GraphEdge heard{out, to, SignalType::Audio, EdgeKind::ShaperInput};  // it hears the slot as `x` already
        if (readCount(b.formula, mine) > 0 || std::any_of(g.edges.begin(), g.edges.end(), [&](const GraphEdge& e) { return e.from == heard.from && e.to == heard.to && e.kind == heard.kind; }))
            return refuse(SpliceIssue::TargetReadsIt);
        if (const ConnectIssue why = checkConnection(next, out, to); why != ConnectIssue::None) return refuse(SpliceIssue::Rule, why);
        std::string text = b.formula;
        plan.replaced = renameReads(text, readTokenFor(next, from), mine);
        if (plan.replaced == 0) return refuse(SpliceIssue::NotHere);
        items.push_back(makeFormulaEdit(next, b.id, text));
    } else {
        ConnectIssue why = ConnectIssue::None;
        const auto second = connectCommand(next, out, to, &why);
        if (!second) return refuse(SpliceIssue::Rule, why);
        items.push_back(*second);
    }
    plan.command = makeBatch(std::move(items));
    Document after = d;
    if (!applyCommand(after, *plan.command).ok) return refuse(SpliceIssue::Rule);
    return plan;
}

}  // namespace sqn
