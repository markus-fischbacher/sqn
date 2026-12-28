// Patch graph and canvas commands (package 8): which cables a patch has, which connections are possible, what a cable edit does to
// the document (with undo), node positions and their round trip through the patch file.
#include <algorithm>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <cstdio>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "sqn/engine.h"
#include "sqn/graph.h"
#include "sqn/patch_file.h"
#include "sqn/session.h"
#include "sqn/ui_logic.h"

static int gFailures = 0, gChecks = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

namespace {
using namespace sqn;

Document makeDoc(const std::vector<std::pair<Role, std::string>>& slots) {
    Document d;
    for (const auto& s : slots) {
        SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back(sd);
    }
    return d;
}
PortRef out(const Document& d, int slotNumber) { return {CanvasKind::Slot, d.slots[static_cast<size_t>(slotNumber - 1)].id, PortFn::Out}; }
PortRef readIn(const Document& d, int slotNumber) { return {CanvasKind::Slot, d.slots[static_cast<size_t>(slotNumber - 1)].id, PortFn::Read}; }
PortRef inOf(CanvasKind k, uint32_t id, PortFn fn) { return {k, id, fn}; }
bool hasEdge(const Graph& g, const PortRef& from, const PortRef& to) {
    for (const GraphEdge& e : g.edges)
        if (e.from == from && e.to == to) return true;
    return false;
}
const GraphEdge* findEdge(const Graph& g, const PortRef& from, const PortRef& to) {
    for (const GraphEdge& e : g.edges)
        if (e.from == from && e.to == to) return &e;
    return nullptr;
}
// Applies a command like the UI does (through the session, so that undo is tested too).
bool run(Session& s, const std::optional<Command>& c) { return c && s.execute(*c).ok; }

void testFormulaEdits() {
    CHECK(formulaWithRead("", "s1") == "s1");
    CHECK(formulaWithRead("0", "s1") == "s1");
    CHECK(formulaWithRead("sin(tau * ph)", "s2") == "sin(tau * ph) + s2");
    CHECK(formulaWithRead("  tanh(k1 * x)  ", "m1") == "tanh(k1 * x) + m1");
    CHECK(formulaWithRead("x > 0.5", "s1") == "(x > 0.5) + s1");  // comparison binds weaker than +
    CHECK(formulaWithoutRead("sin(tau * ph) + s2", "s2") == "sin(tau * ph)");
    CHECK(formulaWithoutRead("s1 + a", "s1") == "a");
    CHECK(formulaWithoutRead("a + s1 + b", "s1") == "a + b");
    CHECK(formulaWithoutRead("a + s1 - b", "s1") == "a - b");
    CHECK(formulaWithoutRead("(a + s1)", "s1") == "(a)");
    CHECK(formulaWithoutRead("s1", "s1") == "0");
    CHECK(formulaWithoutRead("s1 * 3", "s1") == "0 * 3");  // not a plain sum term: the read becomes 0, the formula stays valid
    CHECK(formulaWithoutRead("a * s1", "s1") == "a * 0");
    CHECK(formulaWithoutRead("s1 + s1", "s1") == "0");
    CHECK(formulaWithoutRead("s12 + s1x + s2", "s1") == "s12 + s1x + s2");  // only the exact name
    CHECK(formulaWithoutRead("1e3 + s2", "e3") == "1e3 + s2");  // a number is not a name
    // Round trip for the common case.
    CHECK(formulaWithoutRead(formulaWithRead("sin(tau * ph)", "s3"), "s3") == "sin(tau * ph)");
}

void testGraph() {
    Document d = makeDoc({{Role::Pitch, "0"}, {Role::Osc, "sin(tau * ph)"}, {Role::Amp, "exp(-t * 3)"}, {Role::Shaper, "tanh(2 * s2) * s3"}});
    d.slots[1].pitchSource = d.slots[0].id;
    Graph g = buildGraph(d);
    // nodes: 4 slots, the pad, 8 macros, the output (no morph nodes yet)
    CHECK(g.nodes.size() == 4 + 1 + 8 + 1);
    CHECK(g.find(CanvasKind::Output, 1) && g.find(CanvasKind::Xy, 1) && g.find(CanvasKind::Macro, 8) && !g.find(CanvasKind::Morph, 1));
    // cables: s2 -> s4, s3 -> s4 (reads), Pitch -> Osc (pitch source)
    CHECK(hasEdge(g, out(d, 2), readIn(d, 4)) && hasEdge(g, out(d, 3), readIn(d, 4)));
    const GraphEdge* ps = findEdge(g, out(d, 1), inOf(CanvasKind::Slot, d.slots[1].id, PortFn::PitchSource));
    CHECK(ps && ps->kind == EdgeKind::PitchSource && ps->type == SignalType::Pitch);
    const GraphEdge* e24 = findEdge(g, out(d, 2), readIn(d, 4));
    CHECK(e24 && e24->type == SignalType::Audio && e24->kind == EdgeKind::Read);
    CHECK(findEdge(g, out(d, 3), readIn(d, 4))->type == SignalType::Control);
    // the output: the last Osc/Shaper (audio) and the Amp slot (voice), nothing else
    CHECK(hasEdge(g, out(d, 4), inOf(CanvasKind::Output, 1, PortFn::AudioIn)));
    CHECK(hasEdge(g, out(d, 3), inOf(CanvasKind::Output, 1, PortFn::VoiceIn)));
    CHECK(!hasEdge(g, out(d, 2), inOf(CanvasKind::Output, 1, PortFn::AudioIn)));
    // a read to the right is a formula error, not a cable
    d.slots[1].formula = "s4";
    CHECK(buildGraph(d).edges.size() == g.edges.size());
    // a bound constant is no cable; a macro that drives a knob a formula reads is a derived cable, a direct m1 is an editable one
    d.slots[1].formula = "sin(tau * ph) * m2 + k1";
    d.macroBindings.push_back({0, 2, 0.0f, 1.0f});
    g = buildGraph(d);
    const PortRef m3{CanvasKind::Macro, 3, PortFn::Out}, m2{CanvasKind::Macro, 2, PortFn::Out};
    CHECK(findEdge(g, m3, readIn(d, 2)) && findEdge(g, m3, readIn(d, 2))->kind == EdgeKind::Derived && findEdge(g, m3, readIn(d, 2))->viaKnob == 0);
    CHECK(findEdge(g, m2, readIn(d, 2)) && findEdge(g, m2, readIn(d, 2))->kind == EdgeKind::Read);
    CHECK(findEdge(g, m2, readIn(d, 2))->type == SignalType::Control);
    // an empty patch has only the fixed nodes
    CHECK(buildGraph(Document{}).edges.empty());
    // edge types follow the source role
    CHECK(signalOf(Role::Osc) == SignalType::Audio && signalOf(Role::Shaper) == SignalType::Audio && signalOf(Role::Pitch) == SignalType::Pitch);
    for (Role r : {Role::Amp, Role::Filter, Role::Gate, Role::NoteIndex}) CHECK(signalOf(r) == SignalType::Control);
}

void testMorphGraph() {
    Document d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Osc, "morph1 + xy"}, {Role::Amp, "exp(-t)"}});
    MorphDoc m;
    m.present = true;
    m.a.ref = d.slots[0].id;
    m.b.ref = d.slots[1].id;
    d.morphs[0] = m;
    d.xy.corners = true;
    for (size_t i = 0; i < 4; ++i) d.xy.corner[i].ref = d.slots[i % 2].id;
    Graph g = buildGraph(d);
    CHECK(g.find(CanvasKind::Morph, 1));
    CHECK(hasEdge(g, out(d, 1), inOf(CanvasKind::Morph, 1, PortFn::MorphA)) && hasEdge(g, out(d, 2), inOf(CanvasKind::Morph, 1, PortFn::MorphB)));
    CHECK(findEdge(g, out(d, 1), inOf(CanvasKind::Morph, 1, PortFn::MorphA))->kind == EdgeKind::MorphInput);
    CHECK(hasEdge(g, {CanvasKind::Morph, 1, PortFn::Out}, readIn(d, 3)));
    CHECK(hasEdge(g, {CanvasKind::Xy, 1, PortFn::Out}, readIn(d, 3)));
    CHECK(findEdge(g, out(d, 1), inOf(CanvasKind::Xy, 1, PortFn::CornerA))->kind == EdgeKind::Corner);
    CHECK(findEdge(g, {CanvasKind::Morph, 1, PortFn::Out}, readIn(d, 3))->type == SignalType::Audio);
    // default places: the morph node sits in a column of its own behind the slots it reads, so its cables run forward like all others
    {
        const auto s2 = nodePos(d, CanvasKind::Slot, d.slots[1].id), s3 = nodePos(d, CanvasKind::Slot, d.slots[2].id), mp = nodePos(d, CanvasKind::Morph, 1);
        CHECK(mp.x >= s2.x + kNodeW && mp.x + kNodeW <= s3.x);
        CHECK(mp.y > s2.y);
        CHECK(nodePos(d, CanvasKind::Slot, d.slots[0].id).x < s2.x && s3.x > s2.x);
        CHECK(nodePos(d, CanvasKind::Output, 1).x > nodePos(d, CanvasKind::Slot, d.slots[3].id).x + kNodeW);
    }
    // a control formula adds the position port and what it reads
    d.morphs[0].control = "s4 + m1";  // reads a slot to the right of the node's place: still shown, it is derived and the control formula reads s of any slot below the reader
    g = buildGraph(d);
    CHECK(g.port({CanvasKind::Morph, 1, PortFn::MorphPos}));
    CHECK(hasEdge(g, {CanvasKind::Macro, 1, PortFn::Out}, inOf(CanvasKind::Morph, 1, PortFn::MorphPos)));
}

void testConnections() {
    Document d = makeDoc({{Role::Pitch, "0"}, {Role::Osc, "sin(tau * ph)"}, {Role::Amp, "exp(-t)"}, {Role::Shaper, "tanh(x)"}, {Role::NoteIndex, "0"}});
    // forward only: slot 3 can feed slot 4, not slot 2 or itself
    CHECK(checkConnection(d, out(d, 3), readIn(d, 4)) == ConnectIssue::None);
    CHECK(checkConnection(d, out(d, 3), readIn(d, 2)) == ConnectIssue::Backward);
    CHECK(checkConnection(d, out(d, 3), readIn(d, 3)) == ConnectIssue::SameNode);
    CHECK(checkConnection(d, out(d, 4), readIn(d, 3)) == ConnectIssue::Backward);
    // an input is no start, an output is no target
    CHECK(checkConnection(d, readIn(d, 1), readIn(d, 4)) == ConnectIssue::NotAnOutput);
    CHECK(checkConnection(d, out(d, 1), out(d, 4)) == ConnectIssue::NotAnInput);
    CHECK(checkConnection(d, out(d, 1), inOf(CanvasKind::Output, 1, PortFn::AudioIn)) == ConnectIssue::NotAnInput);
    // the pitch input takes only Pitch slots to the left
    const PortRef pitchIn{CanvasKind::Slot, d.slots[1].id, PortFn::PitchSource};
    CHECK(checkConnection(d, out(d, 1), pitchIn) == ConnectIssue::None);
    CHECK(checkConnection(d, out(d, 3), pitchIn) == ConnectIssue::WrongType);
    CHECK(checkConnection(d, out(d, 1), {CanvasKind::Slot, d.slots[3].id, PortFn::PitchSource}) == ConnectIssue::NotAnInput);  // no such port on a Shaper
    // a Note-Index slot reads only macros and the pad position
    CHECK(checkConnection(d, out(d, 1), readIn(d, 5)) == ConnectIssue::NoteIndex);
    CHECK(checkConnection(d, {CanvasKind::Macro, 2, PortFn::Out}, readIn(d, 5)) == ConnectIssue::None);
    CHECK(checkConnection(d, {CanvasKind::Xy, 1, PortFn::XyPosOut}, readIn(d, 5)) == ConnectIssue::None);
    // macros can feed any slot, already there = refused
    CHECK(checkConnection(d, {CanvasKind::Macro, 1, PortFn::Out}, readIn(d, 1)) == ConnectIssue::None);
    d.slots[3].formula = "tanh(x) + s2";
    CHECK(checkConnection(d, out(d, 2), readIn(d, 4)) == ConnectIssue::AlreadyConnected);
    // the pad without corners takes no cable; morph nodes: units must match
    CHECK(checkConnection(d, out(d, 2), inOf(CanvasKind::Xy, 1, PortFn::CornerA)) == ConnectIssue::PadNeedsCorners);
    Document m = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "tanh(x)"}, {Role::Amp, "1"}, {Role::Osc, "morph1"}});
    MorphDoc md;
    md.present = true;
    md.a.ref = m.slots[0].id;
    md.b.ref = m.slots[1].id;
    m.morphs[0] = md;
    const PortRef morphA{CanvasKind::Morph, 1, PortFn::MorphA}, morphB{CanvasKind::Morph, 1, PortFn::MorphB};
    CHECK(checkConnection(m, out(m, 3), morphA) == ConnectIssue::None);       // Shaper is audio like Osc
    CHECK(checkConnection(m, out(m, 4), morphA) == ConnectIssue::WrongUnit);  // Amp is not
    CHECK(checkConnection(m, out(m, 1), morphA) == ConnectIssue::AlreadyConnected);
    CHECK(checkConnection(m, {CanvasKind::Macro, 1, PortFn::Out}, morphB) == ConnectIssue::WrongType);
    // the node's place moves right with its inputs: slot 5 reads morph1, so slot 5 as input would be a loop (and slot 4 is the wrong unit anyway)
    m.slots.push_back(m.slots[2]);
    m.slots.back().id = m.nextSlotId++;
    m.slots.back().role = Role::Osc;
    m.slots.back().formula = "0";
    CHECK(checkConnection(m, out(m, 6), morphB) == ConnectIssue::Backward);  // morph1 is read by slot 5; its place would become 6
    // Gate and Note-Index are not allowed in a morph
    Document gdoc = makeDoc({{Role::Gate, "1"}, {Role::Gate, "1"}, {Role::Gate, "1"}});
    (void)gdoc;
    // all inputs for a drag: lit and greyed
    const auto all = checkAllInputs(d, out(d, 3));
    int lit = 0, greyed = 0;
    for (const PortCheck& pc : all) (pc.issue == ConnectIssue::None ? lit : greyed)++;
    CHECK(lit >= 1 && greyed >= 3);
    for (const PortCheck& pc : all)
        if (pc.to.kind == CanvasKind::Slot && pc.to.fn == PortFn::Read && pc.to.id == d.slots[1].id) CHECK(pc.issue == ConnectIssue::Backward);
}

void testCommandsAndUndo() {
    Document d = makeDoc({{Role::Pitch, "12"}, {Role::Osc, "sin(tau * ph)"}, {Role::Amp, "exp(-t)"}, {Role::Shaper, "tanh(2 * x)"}});
    Session s(d);
    const std::string before = serializePatch(s.document());
    // connect s2 -> s4: the formula of slot 4 reads s2; one undo step brings the old text back
    ConnectIssue why = ConnectIssue::None;
    auto c = connectCommand(s.document(), out(s.document(), 2), readIn(s.document(), 4), &why);
    CHECK(c && why == ConnectIssue::None);
    CHECK(run(s, c));
    CHECK(s.document().slots[3].formula == "tanh(2 * x) + s2");
    CHECK(hasEdge(buildGraph(s.document()), out(s.document(), 2), readIn(s.document(), 4)));
    CHECK(s.undoDepth() == 1);
    // disconnect it again
    const Graph g = buildGraph(s.document());
    const GraphEdge* e = findEdge(g, out(s.document(), 2), readIn(s.document(), 4));
    CHECK(e && run(s, disconnectCommand(s.document(), *e)));
    CHECK(s.document().slots[3].formula == "tanh(2 * x)");
    CHECK(s.undoDepth() == 2);
    CHECK(s.undo().ok && s.undo().ok);
    CHECK(serializePatch(s.document()) == before);
    // impossible connections create no command
    CHECK(!connectCommand(s.document(), out(s.document(), 4), readIn(s.document(), 2), &why) && why == ConnectIssue::Backward);
    CHECK(s.undoDepth() == 0);
    // pitch source: set and clear
    CHECK(run(s, connectCommand(s.document(), out(s.document(), 1), {CanvasKind::Slot, s.document().slots[1].id, PortFn::PitchSource})));
    CHECK(s.document().slots[1].pitchSource == s.document().slots[0].id);
    const Graph pg = buildGraph(s.document());  // the edge points into this graph: keep it alive
    const GraphEdge* pe = findEdge(pg, out(s.document(), 1), {CanvasKind::Slot, s.document().slots[1].id, PortFn::PitchSource});
    CHECK(pe && run(s, disconnectCommand(s.document(), *pe)));
    CHECK(s.document().slots[1].pitchSource == 0);
    // a bound constant survives the edit (makeFormulaEdit keeps the bindings)
    s.execute(BindConstant{0, s.document().slots[3].id, 0, 5});  // the 2 in tanh(2 * x) -> k6 (0 and 1 would not get a knob, 2 does by hand)
    CHECK(run(s, connectCommand(s.document(), out(s.document(), 3), readIn(s.document(), 4))));
    CHECK(s.document().slots[3].formula == "tanh(2 * x) + s3" && s.document().bindings.size() == 1);
    // derived cables, morph inputs and corners cannot be cut on the canvas
    Document m = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Osc, "morph1"}});
    MorphDoc md;
    md.present = true;
    md.a.ref = m.slots[0].id;
    md.b.ref = m.slots[1].id;
    m.morphs[0] = md;
    const Graph mg = buildGraph(m);
    DisconnectIssue di = DisconnectIssue::None;
    CHECK(!disconnectCommand(m, *findEdge(mg, out(m, 1), {CanvasKind::Morph, 1, PortFn::MorphA}), &di) && di == DisconnectIssue::NeedsInput);
    CHECK(!disconnectCommand(m, *findEdge(mg, out(m, 3), {CanvasKind::Output, 1, PortFn::AudioIn}) , &di) && di == DisconnectIssue::Derived);
    // replacing a morph input is a SetMorph, undoable
    Session ms(m);
    CHECK(run(ms, connectCommand(ms.document(), out(ms.document(), 2), {CanvasKind::Morph, 1, PortFn::MorphA})));
    CHECK(ms.document().morphs[0].a.ref == ms.document().slots[1].id && ms.undo().ok && ms.document().morphs[0].a.ref == ms.document().slots[0].id);
}

void testMorphReplaceAndRemove() {
    Document m = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "x"}, {Role::Osc, "morph1"}});
    MorphDoc md;
    md.present = true;
    md.a.ref = m.slots[0].id;
    md.b.ref = m.slots[1].id;
    m.morphs[0] = md;
    Session s(m);
    // replace input B by slot 3 (a Shaper: same unit)
    CHECK(run(s, connectCommand(s.document(), out(s.document(), 3), {CanvasKind::Morph, 1, PortFn::MorphB})));
    CHECK(s.document().morphs[0].b.ref == s.document().slots[2].id);
    CHECK(s.undo().ok && s.document().morphs[0].b.ref == s.document().slots[1].id);
    // slot 4 reads morph1: taking slot 4 itself is impossible (it would read its own input), nothing outside the chain is
    CHECK(checkConnection(s.document(), out(s.document(), 4), {CanvasKind::Morph, 1, PortFn::MorphB}) != ConnectIssue::None);
    // delete the node: one undo step
    CHECK(run(s, removeNodeCommand(s.document(), CanvasKind::Morph, 1)));
    CHECK(!s.document().morphs[0].present);
    CHECK(s.undo().ok && s.document().morphs[0].present);
    CHECK(!removeNodeCommand(s.document(), CanvasKind::Slot, s.document().slots[0].id));
}

void testPositions() {
    Document d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Amp, "exp(-t)"}});
    Session s(d);
    const auto sid = s.document().slots[1].id;
    // defaults: slots left to right in the order of their number, the output right of the last slot, macros above
    const auto p1 = nodePos(s.document(), CanvasKind::Slot, s.document().slots[0].id), p2 = nodePos(s.document(), CanvasKind::Slot, sid);
    CHECK(p2.x > p1.x && std::fabs(p2.y - p1.y) < 0.01f);
    CHECK(nodePos(s.document(), CanvasKind::Output, 1).x > p2.x + kNodeW - 1);
    CHECK(nodePos(s.document(), CanvasKind::Macro, 1).y < p1.y);
    // a gesture of moves is one undo step, and the first move can be undone back to "no stored position"
    s.beginGesture();
    for (int i = 1; i <= 5; ++i) CHECK(s.execute(SetNodePos{CanvasKind::Slot, sid, 100.0f + static_cast<float>(i), 40.0f}).ok);
    s.endGesture();
    CHECK(s.undoDepth() == 1);
    CHECK(s.document().canvasPos(CanvasKind::Slot, sid) && s.document().canvasPos(CanvasKind::Slot, sid)->x == 105.0f);
    CHECK(nodePos(s.document(), CanvasKind::Slot, sid).y == 40.0f);
    const uint64_t rev = s.revision();
    CHECK(!s.execute(SetNodePos{CanvasKind::Slot, sid, 105.0f, 40.0f}).changed);  // same place: no history entry
    CHECK(s.revision() == rev);
    // the move compiles nothing (the published patch stays the same)
    CHECK(changeMask(SetNodePos{}) == ChangeLayout);
    // round trip through the file: byte-identical, and the loaded patch has the same positions
    s.execute(SetNodePos{CanvasKind::Output, 1, -20.5f, 3.25f});
    s.execute(SetNodePos{CanvasKind::Macro, 3, 0.0f, 0.0f});
    const std::string bytes = s.save();
    CHECK(bytes.find("\"layout\"") != std::string::npos && bytes.find("\"slot2\": [105, 40]") != std::string::npos);
    const ParseResult pr = parsePatch(bytes);
    CHECK(pr.ok && pr.doc.canvas == s.document().canvas);
    CHECK(serializePatch(pr.doc) == bytes);
    // undo: back to the default places, and the file has no layout again
    CHECK(s.undo().ok && s.undo().ok && s.undo().ok);
    CHECK(s.document().canvas.empty());
    CHECK(s.save().find("layout") == std::string::npos);
    // a removed slot keeps no entry in the file but gets it back with undo
    Session r(d);
    const auto first = r.document().slots[0].id;
    r.execute(SetNodePos{CanvasKind::Slot, first, 7.0f, 8.0f});
    CHECK(r.execute(RemoveSlot{r.document().slots[1].id}).ok);  // slot 2 (Amp, nobody reads it)
    CHECK(r.save().find("slot1") != std::string::npos);
    // invalid input: a node that does not exist, a coordinate that is not finite or too large
    CHECK(!r.execute(SetNodePos{CanvasKind::Slot, 999, 0, 0}).ok);
    CHECK(!r.execute(SetNodePos{CanvasKind::Morph, 5, 0, 0}).ok && !r.execute(SetNodePos{CanvasKind::Macro, 0, 0, 0}).ok);
    CHECK(!r.execute(SetNodePos{CanvasKind::Output, 1, std::nanf(""), 0}).ok);
    CHECK(!r.execute(SetNodePos{CanvasKind::Output, 1, 1.0e9f, 0}).ok);
}

void testFileRules() {
    const char* base = R"X({"format": "sqn-patch", "formatVersion": 1, "languageVersion": 1, "name": "t",
  "slots": [{"id": 1, "role": "osc", "formula": "sin(tau * ph)"}],
  "layout": %s})X";
    auto parse = [&](const char* layout) {
        char buf[2048];
        std::snprintf(buf, sizeof buf, base, layout);
        return parsePatch(buf);
    };
    CHECK(parse(R"({"slot1": [10, 20], "out": [300.5, 20], "xy": [1, 2], "morph4": [0, 0], "m8": [5, 5]})").ok);
    CHECK(!parse(R"({"slot2": [10, 20]})").ok);          // no such slot
    CHECK(!parse(R"({"slot01": [10, 20]})").ok);         // not a number as written by us
    CHECK(!parse(R"({"morph5": [10, 20]})").ok);
    CHECK(!parse(R"({"m9": [10, 20]})").ok);
    CHECK(!parse(R"({"foo": [10, 20]})").ok);
    CHECK(!parse(R"({"slot1": [10]})").ok);
    CHECK(!parse(R"({"slot1": [10, "a"]})").ok);
    CHECK(!parse(R"({"slot1": [1e9, 0]})").ok);          // beyond the canvas
    CHECK(!parse(R"([1])").ok);
    // an optional field of format 1: a patch with a layout but without nodes is still format 1
    const auto ok = parse(R"({"slot1": [10, 20]})");
    CHECK(ok.ok && serializePatch(ok.doc).find("\"formatVersion\": 1") != std::string::npos);
    // a patch without positions is written as before (no layout key): all factory presets are byte-identical
    for (const BuiltinPreset& p : builtinPresets()) CHECK(serializePatch(p.doc).find("layout") == std::string::npos);
}
// ---- signal flow: which cables the canvas lets its dots travel on
FlowState allSound() {
    FlowState f;
    f.sounding = f.level = true;
    f.slot.fill(true);
    return f;
}
// The flag of the cable from -> to; -1 if the patch has no such cable.
int flowAt(const Document& d, const FlowState& f, const PortRef& from, const PortRef& to) {
    const Graph g = buildGraph(d);
    const std::vector<bool> flows = flowingEdges(d, g, f);
    for (size_t i = 0; i < g.edges.size(); ++i)
        if (g.edges[i].from == from && g.edges[i].to == to) return flows.size() == g.edges.size() ? static_cast<int>(flows[i]) : -2;
    return -1;
}
int countFlows(const Document& d, const FlowState& f) {
    int n = 0;
    for (bool b : flowingEdges(d, buildGraph(d), f)) n += b;
    return n;
}
const PortRef kOut{CanvasKind::Output, 1, PortFn::AudioIn}, kVoice{CanvasKind::Output, 1, PortFn::VoiceIn};
PortRef macroOut(uint32_t m) { return {CanvasKind::Macro, m, PortFn::Out}; }

void testFlowChain() {
    Document d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(s1 * 2)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "s2 * 0.5"}, {Role::Amp, "1"}});
    FlowState f = allSound();
    CHECK(flowAt(d, f, out(d, 1), readIn(d, 2)) == 1 && flowAt(d, f, out(d, 2), readIn(d, 4)) == 1 && flowAt(d, f, out(d, 4), kOut) == 1 && flowAt(d, f, out(d, 5), kVoice) == 1);
    // silence: nothing, whatever the slots last said
    f.sounding = false;
    CHECK(countFlows(d, f) == 0);
    // a silent source: only its own cable stops
    f = allSound();
    f.slot[0] = false;
    CHECK(flowAt(d, f, out(d, 1), readIn(d, 2)) == 0 && flowAt(d, f, out(d, 2), readIn(d, 4)) == 1);
    // the Amp at 0: the cable into the output rests, the rest goes on
    f = allSound();
    f.level = false;
    CHECK(flowAt(d, f, out(d, 4), kOut) == 0 && flowAt(d, f, out(d, 2), readIn(d, 4)) == 1);
    // a closed Gate does the same; switched off it is out of the way
    Document c = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Gate, "0"}});
    f = allSound();
    CHECK(flowAt(c, f, out(c, 1), kOut) == 1);
    f.slot[1] = false;
    CHECK(flowAt(c, f, out(c, 1), kOut) == 0 && flowAt(c, f, out(c, 2), kVoice) == 0);
    c.slots[1].bypass = true;
    CHECK(flowAt(c, f, out(c, 1), kOut) == 1);
    // Pitch, Filter and Note-Index are settings: 0 is one too. Switched off they set nothing.
    Document z = makeDoc({{Role::Filter, "0"}, {Role::Pitch, "0"}, {Role::NoteIndex, "0"}, {Role::Osc, "sin(tau * ph)"}});
    f.slot.fill(false);
    for (int i = 1; i <= 3; ++i) {
        const int before = countFlows(z, f);
        z.slots[static_cast<size_t>(i - 1)].bypass = true;
        CHECK(countFlows(z, f) == before - (i == 2 ? 0 : 1));  // no Osc takes its pitch from slot 2, so it has no cable
    }
    // a slot that nothing reads takes no part: what goes into it does not flow
    Document u = makeDoc({{Role::Osc, "sin(tau * ph) * m1"}, {Role::Shaper, "s1 + m2"}, {Role::Osc, "tri(ph)"}});
    CHECK(flowAt(u, allSound(), out(u, 1), readIn(u, 2)) == 0);
    CHECK(flowAt(u, allSound(), macroOut(1), readIn(u, 1)) == 0 && flowAt(u, allSound(), macroOut(2), readIn(u, 2)) == 0);
    CHECK(flowAt(u, allSound(), out(u, 3), kOut) == 1);
}

void testFlowBypass() {
    // switched off in the middle: the Shaper ignores its formula's input and passes `x` (the slot below) on
    Document d = makeDoc({{Role::Osc, "sin(tau * ph) * m1"}, {Role::Osc, "tri(ph) * m2"}, {Role::Shaper, "s1 * 2 + m3"}, {Role::Shaper, "tanh(s3)"}});
    CHECK(flowAt(d, allSound(), out(d, 1), readIn(d, 3)) == 1 && flowAt(d, allSound(), macroOut(2), readIn(d, 2)) == 0);
    d.slots[2].bypass = true;
    CHECK(flowAt(d, allSound(), out(d, 1), readIn(d, 3)) == 0 && flowAt(d, allSound(), macroOut(3), readIn(d, 3)) == 0);  // ignored
    CHECK(flowAt(d, allSound(), macroOut(1), readIn(d, 1)) == 0);  // so slot 1 takes no part
    CHECK(flowAt(d, allSound(), macroOut(2), readIn(d, 2)) == 1);  // slot 2 is what passes through
    CHECK(flowAt(d, allSound(), out(d, 3), readIn(d, 4)) == 1);    // the cable behind it shows the audio that passes
    FlowState f = allSound();
    f.slot[2] = false;  // nothing comes through
    CHECK(flowAt(d, f, out(d, 3), readIn(d, 4)) == 0);
    // switched off at the end
    d.slots[2].bypass = false;
    d.slots[3].bypass = true;
    CHECK(flowAt(d, allSound(), out(d, 3), readIn(d, 4)) == 1);  // the switched-off Shaper ignores its formula and passes `x`, slot 3, on
    CHECK(flowAt(d, allSound(), out(d, 4), kOut) == 1);          // it passes slot 3 on
    CHECK(flowAt(d, allSound(), out(d, 1), readIn(d, 3)) == 1);
    // switched-off slots that are no Shaper are no source, although they publish their neutral value (Amp and Gate: 1)
    Document n = makeDoc({{Role::Amp, "1"}, {Role::Osc, "sin(tau * ph) * s1"}});
    CHECK(flowAt(n, allSound(), out(n, 1), readIn(n, 2)) == 1 && flowAt(n, allSound(), out(n, 1), kVoice) == 1);
    n.slots[0].bypass = true;
    CHECK(flowAt(n, allSound(), out(n, 1), readIn(n, 2)) == 0 && flowAt(n, allSound(), out(n, 1), kVoice) == 0);
    n.slots[1].bypass = true;
    CHECK(flowAt(n, allSound(), out(n, 2), kOut) == 0);
    // `x` without a cable: the Osc below a Shaper takes part, so what goes into it flows
    Document x = makeDoc({{Role::Osc, "sin(tau * ph) * m1"}, {Role::Shaper, "tanh(2 * x)"}});
    CHECK(flowAt(x, allSound(), macroOut(1), readIn(x, 1)) == 1);
}

void testFlowNodes() {
    Document d = makeDoc({{Role::Osc, "sin(tau * ph) * m1"}, {Role::Osc, "tri(ph) * m2"}, {Role::Shaper, "morph1"}});
    MorphDoc m;
    m.present = true;
    m.a.ref = d.slots[0].id;
    m.b.ref = d.slots[1].id;
    d.morphs[0] = m;
    const PortRef a = inOf(CanvasKind::Morph, 1, PortFn::MorphA), b = inOf(CanvasKind::Morph, 1, PortFn::MorphB), node{CanvasKind::Morph, 1, PortFn::Out};
    auto at = [&](float pos, int wantA, int wantB) {
        d.morphs[0].pos.value = pos;
        CHECK(flowAt(d, allSound(), out(d, 1), a) == wantA && flowAt(d, allSound(), out(d, 2), b) == wantB);
        CHECK(flowAt(d, allSound(), macroOut(1), readIn(d, 1)) == wantA && flowAt(d, allSound(), macroOut(2), readIn(d, 2)) == wantB);
        CHECK(flowAt(d, allSound(), node, readIn(d, 3)) == 1);
    };
    at(0.0f, 1, 0);
    at(0.5f, 1, 1);
    at(1.0f, 0, 1);
    // the engine publishes no value for a slot that only a morph node reads: an Osc there counts as sounding, ...
    d.morphs[0].pos.value = 0.0f;
    FlowState f = allSound();
    f.slot[0] = f.slot[1] = false;
    CHECK(flowAt(d, f, out(d, 1), a) == 1 && flowAt(d, f, node, readIn(d, 3)) == 1);
    // ... but not one that is switched off
    d.slots[0].bypass = true;
    CHECK(flowAt(d, allSound(), out(d, 1), a) == 0 && flowAt(d, allSound(), node, readIn(d, 3)) == 0);
    d.morphs[0].method = NodeMethod::Params;  // a parameter morph runs no input slot: switching one off changes nothing
    CHECK(flowAt(d, allSound(), out(d, 1), a) == 1 && flowAt(d, allSound(), macroOut(1), readIn(d, 1)) == 1);

    // the pad: only the corners with weight
    Document p = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Osc, "saw(ph)"}, {Role::Osc, "square(ph)"}, {Role::Shaper, "xy + xy_x"}});
    p.xy.corners = true;
    for (size_t i = 0; i < 4; ++i) p.xy.corner[i].ref = p.slots[i].id;
    const PortFn corner[4] = {PortFn::CornerA, PortFn::CornerB, PortFn::CornerC, PortFn::CornerD};
    auto pad = [&](float x, float y, const std::string& want) {
        p.xy.x.value = x, p.xy.y.value = y;
        std::string got;
        for (int i = 0; i < 4; ++i) got += flowAt(p, allSound(), out(p, i + 1), inOf(CanvasKind::Xy, 1, corner[i])) == 1 ? '1' : '0';
        CHECK(got == want);
        CHECK(flowAt(p, allSound(), {CanvasKind::Xy, 1, PortFn::XyPosOut}, readIn(p, 5)) == 1);
    };
    pad(0.5f, 0.5f, "1111");
    pad(0.0f, 1.0f, "1000");  // A top left
    pad(1.0f, 1.0f, "0100");
    pad(0.0f, 0.0f, "0010");
    pad(1.0f, 0.0f, "0001");
    pad(0.0f, 0.5f, "1010");

    // a macro that drives a knob is read, at 0 too; so is a control formula
    Document k = makeDoc({{Role::Osc, "sin(tau * ph) * k1"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "morph1"}, {Role::Amp, "1"}});
    k.macros[0].value = 0.0f;
    k.macroBindings.push_back({0, 0, 0.0f, 1.0f});
    CHECK(flowAt(k, allSound(), macroOut(1), readIn(k, 1)) == 0);  // slot 1 is not read yet
    MorphDoc km;
    km.present = true;
    km.a.ref = k.slots[0].id;
    km.b.ref = k.slots[1].id;
    km.control = "m2 * s4";
    k.morphs[0] = km;
    const PortRef pos = inOf(CanvasKind::Morph, 1, PortFn::MorphPos);
    // the control formula replaces the position (0 here): both inputs count
    CHECK(flowAt(k, allSound(), out(k, 1), inOf(CanvasKind::Morph, 1, PortFn::MorphA)) == 1 && flowAt(k, allSound(), out(k, 2), inOf(CanvasKind::Morph, 1, PortFn::MorphB)) == 1);
    CHECK(flowAt(k, allSound(), macroOut(1), readIn(k, 1)) == 1 && flowAt(k, allSound(), macroOut(2), pos) == 1);
    FlowState zero = allSound();
    zero.slot[3] = false;
    CHECK(flowAt(k, zero, out(k, 4), pos) == 1);
}

}  // namespace

// A macro on the filter resonance or an effect setting shows as a cable, and no cable runs through a node.
void testSettingCables() {
    Document d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Filter, "20.0"}, {Role::Amp, "exp(-t * 3)"}});
    CHECK(buildGraph(d).find(CanvasKind::Effect, 1) == nullptr);
    {  // an effect that is on has a node, without ports as long as no macro turns anything there
        Document on = d;
        on.settings[static_cast<size_t>(Setting::ReverbOn)] = 1.0;
        const Graph with = buildGraph(on);
        const GraphNode* reverb = with.find(CanvasKind::Effect, 3);
        CHECK(reverb && reverb->ports.empty() && !with.find(CanvasKind::Effect, 1) && !with.find(CanvasKind::Effect, 2));
        CHECK(with.edges.size() == buildGraph(d).edges.size());
    }
    d.resonanceMacro = {4, 0.2f, 0.9f};
    d.settings[static_cast<size_t>(Setting::ReverbOn)] = 1.0;
    d.fxMacroBindings.push_back({static_cast<int>(Setting::ReverbMix) - kFirstEffectSetting, 1, 0.0f, 1.0f});
    d.fxMacroBindings.push_back({static_cast<int>(Setting::ReverbDecay) - kFirstEffectSetting, 2, 0.2f, 4.0f});
    d.fxMacroBindings.push_back({static_cast<int>(Setting::DelayMix) - kFirstEffectSetting, 3, 0.0f, 0.5f});
    const Graph g = buildGraph(d);
    const PortRef reso{CanvasKind::Slot, d.slots[1].id, PortFn::Resonance};
    const PortRef mix = {CanvasKind::Effect, 3, PortFn::EffectParam, static_cast<int>(Setting::ReverbMix)};
    const PortRef decay = {CanvasKind::Effect, 3, PortFn::EffectParam, static_cast<int>(Setting::ReverbDecay)};
    const PortRef dmix = {CanvasKind::Effect, 2, PortFn::EffectParam, static_cast<int>(Setting::DelayMix)};
    for (const auto& [from, to] : {std::pair{5, reso}, std::pair{2, mix}, std::pair{3, decay}, std::pair{4, dmix}}) {
        const GraphEdge* e = findEdge(g, macroOut(static_cast<uint32_t>(from)), to);
        CHECK(e && e->kind == EdgeKind::Derived && e->type == SignalType::Control);
        CHECK(g.port(to) != nullptr);
    }
    CHECK(g.find(CanvasKind::Effect, 2) && g.find(CanvasKind::Effect, 3) && !g.find(CanvasKind::Effect, 1));
    // behind the output, one below the other, and never stored
    const Point2 delay = effectNodePos(d, g, 2), reverb = effectNodePos(d, g, 3), out = nodePos(d, CanvasKind::Output, 1);
    CHECK(delay.x > out.x && delay.x == reverb.x && reverb.y > delay.y);
    CHECK(!applyCommand(d, SetNodePos{CanvasKind::Effect, 2, 1.0f, 1.0f}).ok);
    // the delay is off: nothing flows into its cable
    const std::vector<bool> flow = flowingEdges(d, g, allSound());
    for (size_t i = 0; i < g.edges.size(); ++i)
        if (g.edges[i].to.kind == CanvasKind::Effect) CHECK(flow[i] == (g.edges[i].to.id == 3));
}

std::vector<Box> boxesOf(const Document& d, const Graph& g) {
    std::vector<Box> boxes;
    for (const GraphNode& n : g.nodes) {
        const Point2 p = n.kind == CanvasKind::Effect ? effectNodePos(d, g, n.id) : nodePos(d, n.kind, n.id);
        float w, h;
        nodeSize(n, w, h);
        boxes.push_back({p.x, p.y, w, h});
    }
    return boxes;
}

void testRouting() {
    // the box test itself
    const Box box{10, 10, 20, 20};
    CHECK(runsThrough({{0, 20}, {40, 20}}, box) && !runsThrough({{0, 10}, {40, 10}}, box) && !runsThrough({{0, 0}, {40, 0}}, box));
    CHECK(!runsThrough({{30, 20}, {40, 20}}, box));
    int patches = 0, cables = 0, routed = 0;
    std::vector<std::filesystem::path> files;
    for (const char* sub : {"factory", "templates"})
        for (const auto& e : std::filesystem::directory_iterator(std::filesystem::path(SQN_REPO_ROOT) / "presets" / sub))
            if (e.path().extension() == kPatchFileExtension) files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        std::ifstream in(file, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), {});
        const ParseResult r = parsePatch(bytes);
        CHECK(r.ok);
        const Graph g = buildGraph(r.doc);
        const auto boxes = boxesOf(r.doc, g);
        const auto lines = routeCables(g, boxes);
        const auto again = routeCables(g, boxes);
        CHECK(lines.size() == g.edges.size());
        ++patches;
        for (size_t i = 0; i < lines.size(); ++i) {
            ++cables;
            routed += lines[i].routed ? 1 : 0;
            CHECK(lines[i].line.size() >= 2 && lines[i].line == again[i].line);
            for (size_t b = 0; b < boxes.size(); ++b)
                if (runsThrough(lines[i].line, boxes[b])) {
                    ++gFailures;
                    std::printf("FAIL %s: cable %zu runs through node %zu\n", file.filename().string().c_str(), i, b);
                }
        }
    }
    std::printf("routing: %d patches, %d cables, %d routed around nodes\n", patches, cables, routed);
    CHECK(patches > 40 && routed > 0 && routed < cables);
}

// A Shaper's `x` has a cable from the nearest Osc or Shaper below.
void testShaperInput() {
    auto cable = [](const Document& d, int from, int to) -> const GraphEdge* {
        static Graph g;
        g = buildGraph(d);
        return findEdge(g, out(d, from), readIn(d, to));
    };
    auto count = [](const Document& d) {
        int n = 0;
        for (const GraphEdge& e : buildGraph(d).edges) n += e.kind == EdgeKind::ShaperInput;
        return n;
    };
    Document d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * x)"}, {Role::Amp, "exp(-t)"}, {Role::Shaper, "x * s3"}});
    CHECK(count(d) == 2);
    CHECK(cable(d, 1, 2) && cable(d, 1, 2)->kind == EdgeKind::ShaperInput && cable(d, 1, 2)->type == SignalType::Audio);
    CHECK(cable(d, 2, 4) && cable(d, 2, 4)->kind == EdgeKind::ShaperInput);  // past the Amp
    const GraphEdge x = *cable(d, 1, 2);
    DisconnectIssue why = DisconnectIssue::None;
    CHECK(!disconnectCommand(d, x, &why) && why == DisconnectIssue::ShaperInput);
    // read as sN too: one cable, the ordinary one; cutting it leaves x
    Document both = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "x * 0.5 + s1"}});
    CHECK(count(both) == 0 && cable(both, 1, 2) && cable(both, 1, 2)->kind == EdgeKind::Read);
    const auto cut = disconnectCommand(both, *cable(both, 1, 2));
    CHECK(cut && applyCommand(both, *cut).ok && count(both) == 1);
    // a switched-off Shaper passes x on, whatever its formula says; a switched-off source still is the source
    Document off = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * ph)"}});
    CHECK(count(off) == 0);
    off.slots[1].bypass = true;
    off.slots[0].bypass = true;
    CHECK(count(off) == 1 && flowAt(off, allSound(), out(off, 1), readIn(off, 2)) == 0);  // a switched-off Osc delivers nothing
    off.slots[0].bypass = false;
    CHECK(flowAt(off, allSound(), out(off, 1), readIn(off, 2)) == 1);
    // nothing below: no cable
    CHECK(count(makeDoc({{Role::Shaper, "tanh(x)"}, {Role::Osc, "tri(ph)"}})) == 0);
    // nothing can be dropped onto it
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Amp, "exp(-t)"}, {Role::Shaper, "tanh(2 * x)"}});
    const SplicePlan p = planSplice(d, *cable(d, 1, 3), d.slots[1].id);
    CHECK(p.issue == SpliceIssue::ShaperInput && !p.command);
    // and a target that hears the slot as x already takes no second read of it
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * ph)"}, {Role::Shaper, "x + s1"}});
    CHECK(planSplice(d, *cable(d, 1, 3), d.slots[1].id).issue == SpliceIssue::TargetReadsIt);
}

// Drop a node onto a cable: switched in between, under the rules of the cables.
void testSplice() {
    auto edge = [](const Document& d, const PortRef& from, const PortRef& to) {
        const Graph g = buildGraph(d);
        const GraphEdge* e = findEdge(g, from, to);
        CHECK(e != nullptr);
        return e ? *e : GraphEdge{};
    };
    auto applied = [](Document d, const SplicePlan& p) {
        CHECK(p.issue == SpliceIssue::None && p.command.has_value());
        if (p.command) CHECK(applyCommand(d, *p.command).ok);
        return d;
    };
    // a filter curve between an Osc and ... every read of the source in the target is replaced, however often
    Document d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * ph)"}, {Role::Shaper, "s1 * 0.5 + clamp(s1, -0.2, 0.2) + s1x"}});
    SplicePlan p = planSplice(d, edge(d, out(d, 1), readIn(d, 3)), d.slots[1].id);
    Document next = applied(d, p);
    CHECK(p.replaced == 2 && p.added);
    CHECK(next.slots[1].formula == "tanh(2 * ph) + s1");
    CHECK(next.slots[2].formula == "s2 * 0.5 + clamp(s2, -0.2, 0.2) + s1x");  // only the exact name
    // one command: undo brings both formulas back
    Session session;
    CHECK(session.load(d).ok && session.execute(*p.command).ok && session.undoDepth() == 1 && session.undo().ok && session.document() == d);
    // a Shaper that already takes the source as x gets nothing added
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * x)"}, {Role::Amp, "s1"}});
    p = planSplice(d, edge(d, out(d, 1), readIn(d, 3)), d.slots[1].id);
    next = applied(d, p);
    CHECK(!p.added && p.viaX && p.replaced == 1 && next.slots[1].formula == "tanh(2 * x)" && next.slots[2].formula == "s2");
    // the pitch input
    d = makeDoc({{Role::Pitch, "0"}, {Role::Pitch, "1"}, {Role::Osc, "sin(tau * ph)"}});
    d.slots[2].pitchSource = d.slots[0].id;
    p = planSplice(d, edge(d, out(d, 1), {CanvasKind::Slot, d.slots[2].id, PortFn::PitchSource}), d.slots[1].id);
    next = applied(d, p);
    CHECK(next.slots[2].pitchSource == next.slots[1].id && next.slots[1].formula == "1 + s1");
    // a macro's read cable
    d = makeDoc({{Role::Amp, "exp(-t)"}, {Role::Filter, "m1 * 40 + m1"}});
    p = planSplice(d, edge(d, macroOut(1), readIn(d, 2)), d.slots[0].id);
    next = applied(d, p);
    CHECK(p.replaced == 2 && next.slots[0].formula == "exp(-t) + m1" && next.slots[1].formula == "s1 * 40 + s1");
    // refused: backwards, the target reads it already, a cable that only shows something, its own cable
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Amp, "s1"}, {Role::Osc, "tri(ph)"}});
    p = planSplice(d, edge(d, out(d, 1), readIn(d, 2)), d.slots[2].id);
    CHECK(p.issue == SpliceIssue::Rule && p.connect == ConnectIssue::Backward && !p.command);
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Amp, "s1 + s2"}});
    CHECK(planSplice(d, edge(d, out(d, 1), readIn(d, 3)), d.slots[1].id).issue == SpliceIssue::TargetReadsIt);
    CHECK(planSplice(d, edge(d, out(d, 2), readIn(d, 3)), d.slots[1].id).issue == SpliceIssue::NotHere);
    const Graph g = buildGraph(d);
    for (const GraphEdge& e : g.edges)
        if (e.kind == EdgeKind::Derived && !(e.from.kind == CanvasKind::Slot && e.from.id == d.slots[1].id)) CHECK(planSplice(d, e, d.slots[1].id).issue == SpliceIssue::Derived);
}

// "Delete a slot": the opposite of a splice.
void testDelete() {
    using K = DeleteEffect::Kind;
    auto formulas = [](const Document& d) {
        std::string s;
        for (const SlotDoc& slot : d.slots) s += (s.empty() ? "" : " | ") + slot.formula;
        return s;
    };
    // Deletes slot `number` through the session: one undo step, and undo gives the identical document.
    auto deleted = [&](const Document& d, int number) {
        const DeletePlan p = planDeleteSlot(d, d.slots[static_cast<size_t>(number - 1)].id);
        CHECK(p.issue == DeleteIssue::None && p.command.has_value());
        Session s;
        CHECK(s.load(d).ok && run(s, p.command));
        Document after = s.document();
        CHECK(after.slots.size() == d.slots.size() - 1 && s.undoDepth() == 1 && s.undo().ok && s.document() == d);
        CHECK(s.redo().ok && s.document() == after);
        return std::make_pair(after, p);
    };
    auto has = [](const DeletePlan& p, K kind) { return std::any_of(p.effects.begin(), p.effects.end(), [&](const DeleteEffect& e) { return e.kind == kind; }); };

    // A -> N -> B, every place of N
    Document d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * x)"}, {Role::Shaper, "s2 * 0.5 + s2"}});
    auto [after, p] = deleted(d, 2);
    CHECK(formulas(after) == "sin(tau * ph) | s1 * 0.5 + s1" && has(p, K::Joined) && p.effects.size() == 1);
    // nothing to join: cut as "disconnect" does
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "s1 + s2"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(formulas(after) == "sin(tau * ph) | s1" && has(p, K::Cut));
    // B reads A already: no doubling, the read of N is cut
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "s1 * s1"}, {Role::Shaper, "s2 + s1"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(formulas(after) == "sin(tau * ph) | s1" && has(p, K::Cut) && !has(p, K::Joined));
    // several sources: the term at the end, before a Shaper's x, before the one written last
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Osc, "s2 * 0.5 + s1"}, {Role::Shaper, "s3"}});
    std::tie(after, p) = deleted(d, 3);
    CHECK(formulas(after) == "sin(tau * ph) | tri(ph) | s1");
    d.slots[2].formula = "s1 * s2";
    std::tie(after, p) = deleted(d, 3);
    CHECK(formulas(after) == "sin(tau * ph) | tri(ph) | s2");
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "tanh(x * 3) * s1"}, {Role::Osc, "s3 * 0.5"}});
    std::tie(after, p) = deleted(d, 3);
    CHECK(formulas(after) == "sin(tau * ph) | tri(ph) | s2 * 0.5");  // x
    d.slots[2].formula = "tanh(x * 3) + s1";
    std::tie(after, p) = deleted(d, 3);
    CHECK(formulas(after) == "sin(tau * ph) | tri(ph) | s1 * 0.5");  // the added term
    // a macro counts only as a term of its own
    d = makeDoc({{Role::Amp, "exp(-t * m1)"}, {Role::Amp, "s1 * 0.5"}, {Role::Osc, "sin(tau * ph) * s2"}});
    std::tie(after, p) = deleted(d, 1);
    CHECK(after.slots[0].formula == "0 * 0.5" && has(p, K::Cut));
    d.slots[0].formula = "0.5 + m1";
    std::tie(after, p) = deleted(d, 1);
    CHECK(after.slots[0].formula == "m1 * 0.5" && has(p, K::Joined));
    // a source of another type is not joined
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Amp, "abs(s1)"}, {Role::Shaper, "s1 * s2"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.slots[1].formula == "s1 * 0" && has(p, K::Cut));

    // a Shaper's x: what the deleted slot took goes on, a stranger never slips in
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "tanh(3 * x)"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.slots[1].formula == "tanh(3 * 0)" && has(p, K::Cut));  // s1 does not become x by the way
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "x * 2"}, {Role::Shaper, "tanh(3 * x)"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.slots[1].formula == "tanh(3 * x)" && has(p, K::Joined));  // x follows by itself
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Osc, "s1 * 0.5"}, {Role::Shaper, "tanh(3 * x)"}});
    std::tie(after, p) = deleted(d, 3);
    CHECK(after.slots[2].formula == "tanh(3 * s1)" && has(p, K::Joined));  // not the tri that is now below

    // switched off: nothing changes in the sound
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(9 * x)"}, {Role::Shaper, "s2"}});
    d.slots[1].bypass = true;
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.slots[1].formula == "s1" && has(p, K::Joined));
    d = makeDoc({{Role::Amp, "exp(-t)"}, {Role::Osc, "sin(tau * ph) * s1"}});
    d.slots[0].bypass = true;
    std::tie(after, p) = deleted(d, 1);
    CHECK(after.slots[0].formula == "sin(tau * ph) * 1" && has(p, K::Constant));
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "s1 * 0.5"}, {Role::Shaper, "s1 + s2"}});
    d.slots[1].bypass = true;
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.slots[1].formula == "s1" && has(p, K::Cut));
    // a switched-off Shaper above passes something else on: said
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "1"}});
    d.slots[2].bypass = true;
    std::tie(after, p) = deleted(d, 2);
    CHECK(has(p, K::Passes) && after.slots[1].formula == "1");

    // the pitch input
    d = makeDoc({{Role::Pitch, "2"}, {Role::Pitch, "s1 * 2"}, {Role::Osc, "sin(tau * ph)"}});
    d.slots[2].pitchSource = d.slots[1].id;
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.slots[1].pitchSource == after.slots[0].id && has(p, K::Joined));
    std::tie(after, p) = deleted(after, 1);
    CHECK(after.slots[0].pitchSource == 0 && has(p, K::PlainNote));

    // the last sound slot: the message says where the sound comes from now
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(has(p, K::Output));
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * x)"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(p.effects.empty());
    // refused: what would not compile any more
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Amp, "gate"}});
    p = planDeleteSlot(d, d.slots[0].id);
    CHECK(p.issue == DeleteIssue::Refused && !p.command && !p.errors.empty());
    CHECK(planDeleteSlot(d, 999).issue == DeleteIssue::NoSuchSlot);

    // locks, positions, bound constants: all in the one step (undo is checked inside `deleted`)
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * x)"}, {Role::Shaper, "s2 * 0.25"}});
    d.locks.slots = {d.slots[1].id, d.slots[2].id};
    d.setCanvasPos(CanvasKind::Slot, d.slots[1].id, 400, 40);
    d.bindings.push_back({d.nextConstId++, d.slots[2].id, 0, 3});
    d.knobs[3].value = d.knobs[3].def = 0.25f;
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.slots[1].formula == "s1 * 0.25" && after.bindings.size() == 1 && after.bindings[0].slot == after.slots[1].id && after.bindings[0].ordinal == 0);

    // a touched layout: nothing jumps, also not what stood at its default place
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * x)"}, {Role::Shaper, "s2"}});
    d.setCanvasPos(CanvasKind::Slot, d.slots[2].id, 400, 40);
    std::tie(after, p) = deleted(d, 2);
    for (const auto& [kind, id] : {std::pair<CanvasKind, uint32_t>{CanvasKind::Output, 1}, {CanvasKind::Slot, after.slots[0].id}, {CanvasKind::Slot, after.slots[1].id}}) {
        const Point2 was = nodePos(d, kind, id), is = nodePos(after, kind, id);
        CHECK(was.x == is.x && was.y == is.y);
    }
    // ... an untouched one stays untouched
    d.canvas.clear();
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.canvas.empty());

    // an Amp must not lose its fall: exp(-0) would hold the note at full level
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Gate, "beat"}, {Role::Amp, "exp(-s2)"}});
    p = planDeleteSlot(d, d.slots[1].id);
    CHECK(p.issue == DeleteIssue::Refused && !p.command && p.errors.size() == 1 && p.errors[0].id == ErrorId::AmpNoRelease);
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Gate, "beat"}, {Role::Amp, "exp(-t) * s2"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(has(p, K::Cut));
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Gate, "beat"}, {Role::Amp, "s2"}});
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.slots[1].formula == "0" && has(p, K::Cut));

    // morph nodes and the pad: the input is joined, or nothing is deleted
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * x)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "morph1"}});
    d.morphs[0].present = true;
    d.morphs[0].a = {false, d.slots[1].id};
    d.morphs[0].b = {false, d.slots[2].id};
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.morphs[0].a == (NodeInputDoc{false, after.slots[0].id}) && after.slots[2].formula == "morph1" && has(p, K::Joined));
    p = planDeleteSlot(d, d.slots[2].id);  // tri takes nothing
    CHECK(p.issue == DeleteIssue::NodeNeedsIt && p.nodes == std::vector<uint32_t>{1} && !p.command);
    d.xy.corners = true;
    d.xy.corner = {NodeInputDoc{false, d.slots[0].id}, {false, d.slots[1].id}, {false, d.slots[2].id}, {false, d.slots[2].id}};
    p = planDeleteSlot(d, d.slots[2].id);
    CHECK(p.issue == DeleteIssue::NodeNeedsIt && p.nodes == (std::vector<uint32_t>{1, 0}));
    std::tie(after, p) = deleted(d, 2);
    CHECK(after.xy.corner[1] == (NodeInputDoc{false, after.slots[0].id}));
    // a control formula: its slot numbers move along, a read of the deleted slot is joined or cut
    d = makeDoc({{Role::Amp, "0.2"}, {Role::Amp, "exp(-t)"}, {Role::Amp, "0.5 * gate"}, {Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "morph1"}});
    d.morphs[0].present = true;
    d.morphs[0].a = {false, d.slots[3].id};
    d.morphs[0].b = {false, d.slots[4].id};
    d.morphs[0].control = "s3 * 2";
    std::tie(after, p) = deleted(d, 1);
    CHECK(after.morphs[0].control == "s2 * 2");
    std::tie(after, p) = deleted(d, 3);
    CHECK(after.morphs[0].control == "0 * 2" && has(p, K::Cut));
    d.morphs[0].control = "s3";
    std::tie(after, p) = deleted(d, 3);
    CHECK(after.morphs[0].control.empty());
    // ... and so do they when a slot is removed, moved or added by other commands
    d.morphs[0].control = "s3 * 2";
    for (const Command& c : {Command(RemoveSlot{d.slots[0].id}), Command(MoveSlot{d.slots[2].id, 0}), Command(AddSlot{0, 0, SlotDoc{0, "", Role::Amp, "1"}})}) {
        Session s;
        CHECK(s.load(d).ok && s.execute(c).ok && s.document().morphs[0].control != "s3 * 2" && s.undo().ok && s.document() == d);
    }

    // splice, then delete: the formulas of before
    auto back = [&](const Document& before, const PortRef& from, const PortRef& to, int node) {
        const Graph g = buildGraph(before);
        const GraphEdge* e = findEdge(g, from, to);
        CHECK(e != nullptr);
        if (!e) return;
        const SlotId id = before.slots[static_cast<size_t>(node - 1)].id;
        const SplicePlan sp = planSplice(before, *e, id);
        CHECK(sp.command.has_value());
        if (!sp.command) return;
        Document spliced = before;
        CHECK(applyCommand(spliced, *sp.command).ok);
        const DeletePlan dp = planDeleteSlot(spliced, id);
        CHECK(dp.command.has_value());
        if (!dp.command) return;
        CHECK(applyCommand(spliced, *dp.command).ok);
        Document without = before;  // the patch of before, without the node (which nothing read)
        CHECK(applyCommand(without, RemoveSlot{id}).ok);
        CHECK(spliced == without);
    };
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * ph)"}, {Role::Shaper, "s1 * 0.5 + clamp(s1, -0.2, 0.2)"}});
    back(d, out(d, 1), readIn(d, 3), 2);
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(2 * x)"}, {Role::Shaper, "s1"}});
    back(d, out(d, 1), readIn(d, 3), 2);
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph)"}, {Role::Shaper, "tanh(3 * x)"}, {Role::Shaper, "s1"}});
    back(d, out(d, 1), readIn(d, 4), 3);  // x of the node is not what it was put onto: it gets `+ s1`
    d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Osc, "tri(ph) * 0.5"}, {Role::Osc, "s1"}});
    back(d, out(d, 1), readIn(d, 3), 2);
    d = makeDoc({{Role::Pitch, "0"}, {Role::Pitch, "1"}, {Role::Osc, "sin(tau * ph)"}});
    d.slots[2].pitchSource = d.slots[0].id;
    back(d, out(d, 1), {CanvasKind::Slot, d.slots[2].id, PortFn::PitchSource}, 2);
    d = makeDoc({{Role::Amp, "exp(-t)"}, {Role::Filter, "m1 * 40 + m1"}});
    back(d, macroOut(1), readIn(d, 2), 1);
    d = makeDoc({{Role::Amp, "gate"}, {Role::Amp, "(t > 1)"}, {Role::Amp, "s1 > 0"}});
    back(d, out(d, 1), readIn(d, 3), 2);
}

// Every slot of every shipped patch: deleting it gives a patch that compiles, or is refused with a reason.
void testDeleteShipped() {
    int slots = 0, done = 0, refused = 0, nodes = 0;
    std::vector<std::filesystem::path> files;
    for (const char* sub : {"factory", "templates"})
        for (const auto& e : std::filesystem::directory_iterator(std::filesystem::path(SQN_REPO_ROOT) / "presets" / sub))
            if (e.path().extension() == kPatchFileExtension) files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
        std::ifstream in(file, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), {});
        const ParseResult r = parsePatch(bytes);
        CHECK(r.ok);
        Session session;
        CHECK(session.load(r.doc).ok);
        const Document d = session.document();
        for (size_t i = 0; i < d.slots.size(); ++i) {
            ++slots;
            const DeletePlan p = planDeleteSlot(d, d.slots[i].id);
            if (!p.command) {
                const bool node = p.issue == DeleteIssue::NodeNeedsIt;
                ++(node ? nodes : refused);
                CHECK(node ? !p.nodes.empty() : p.issue == DeleteIssue::Refused && !p.errors.empty());
                continue;
            }
            ++done;
            CHECK(session.execute(*p.command).ok && session.undoDepth() == 1);
            const Document& after = session.document();
            const PatchCompileResult c = compilePatch(toPatchDef(after));
            CHECK(c.patch != nullptr && c.errors.empty() && c.nodeErrors.empty());
            CHECK(validateDocument(after).empty());
            for (size_t k = 0; k < after.slots.size(); ++k)
                for (const auto& read : scanFormula(after.slots[k].formula).slotReads) CHECK(read.n <= static_cast<int>(k));
            CHECK(session.undo().ok && session.document() == d);
        }
    }
    std::printf("delete: %zu patches, %d slots: %d deleted, %d refused (would not compile), %d refused (a node needs it)\n", files.size(), slots, done, refused, nodes);
    CHECK(done > 100);
}

// The strip for the small curve: every slot node has it, unless a stored place puts a node right under it.
void testCurveRoom() {
    Document d = makeDoc({{Role::Osc, "sin(tau * ph)"}, {Role::Amp, "gate"}});
    auto height = [](const Document& doc, uint32_t id) {
        const Graph g = buildGraph(doc);
        float w = 0, h = 0;
        for (const GraphNode& n : g.nodes)
            if (n.kind == CanvasKind::Slot && n.id == id) nodeSize(n, w, h);
        return h;
    };
    CHECK(height(d, d.slots[0].id) == kSlotH + kCurveH && height(d, d.slots[1].id) == kSlotH + kCurveH);
    // a layout from before the curves: slot 2 stacked close under slot 1
    CHECK(applyCommand(d, SetNodePos{CanvasKind::Slot, d.slots[0].id, 0.0f, 96.0f}).ok);
    CHECK(applyCommand(d, SetNodePos{CanvasKind::Slot, d.slots[1].id, 0.0f, 96.0f + kSlotH + 6.0f}).ok);
    CHECK(height(d, d.slots[0].id) == kSlotH && height(d, d.slots[1].id) == kSlotH + kCurveH);
}

int main() {
    testFormulaEdits();
    testGraph();
    testSettingCables();
    testRouting();
    testShaperInput();
    testSplice();
    testDelete();
    testDeleteShipped();
    testCurveRoom();
    testMorphGraph();
    testFlowChain();
    testFlowBypass();
    testFlowNodes();
    testConnections();
    testCommandsAndUndo();
    testMorphReplaceAndRemove();
    testPositions();
    testFileRules();
    std::printf("graph tests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
