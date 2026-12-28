// The patch as a graph: what the canvas shows (package 8, SPEC-oberflaeche section 6). JUCE-free, so the core tests cover it on every platform.
//
// One source of truth: the graph is derived from the Document on every call (buildGraph), nothing is stored. Nodes are the slots, the
// morph nodes, the XY pad, the eight macros and the output. A cable is something the patch really reads:
//   * a slot formula reads `s2`, `m1`, `morph1`, `xy`, `xy_x` (a "Read" cable),
//   * an Osc slot takes its pitch from a Pitch slot (`pitchSource`),
//   * a Shaper's `x` comes from the nearest Osc or Shaper slot below (also through a switched-off Shaper, which passes it on),
//   * a morph node or a pad corner takes a slot or morph node as input,
//   * a macro drives a knob that a formula reads (derived, not editable here),
//   * a macro drives the filter resonance (into the Filter slot) or a setting of an effect (into that effect's node, behind the output),
//   * the output takes the sound and the voice controls (derived).
// A change of a cable is a Command (connectCommand / disconnectCommand): the canvas has no state of its own. Why: Undo, Redo, host
// gestures and MCP changes then work exactly as for the slot list. Rules and the mapping of a cable to a formula edit: core/docs/commands.md
// ("Canvas") and SPEC-oberflaeche section 6.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "commands.h"
#include "document.h"

namespace sqn {

// Three kinds of signal. They are never told apart by colour alone: line style and port shape differ too (SPEC-oberflaeche 6).
//   audio: solid line, circle (Osc, Shaper, a morph of audio);  pitch: dashed, diamond (Pitch);  control: dotted, square (Amp, Filter, Gate, Note-Index, macros).
enum class SignalType : uint8_t { Audio, Pitch, Control };
SignalType signalOf(Role role);

// Morph nodes mix only inputs of the same unit (SPEC-formelsprache "Rollen und Einheiten"): Osc and Shaper are one group "Audio".
enum class UnitGroup : uint8_t { Audio, Pitch, Amp, Filter, None };  // None: Gate and Note-Index (not allowed in a morph)
UnitGroup unitGroupOf(Role role);

// What a port does. Every node has at most one port per function, so (node, function) names a port.
enum class PortFn : uint8_t {
    Out,          // the node's output (slot, morph node, pad, macro)
    XyPosOut,     // pad: its position `xy_x`, `xy_y` as a control signal
    Read,         // slot: the formula reads this (a cable here adds a read to the formula)
    PitchSource,  // Osc slot: the Pitch slot that drives the phase
    MorphA, MorphB,
    CornerA, CornerB, CornerC, CornerD,
    MorphPos,     // morph node: the control formula reads this (only shown while a control formula exists; not connectable)
    AudioIn,      // output: the sound (not connectable)
    VoiceIn,      // output: the slots that shape the voice (Amp, Filter, Gate, Note-Index; not connectable)
    Resonance,    // Filter slot: the filter resonance, while a macro drives it (not connectable)
    EffectParam,  // effect node: one setting a macro drives, named by `param` (not connectable)
};
bool isOutputPort(PortFn fn);
bool isConnectable(PortFn fn);  // can the user drag a cable onto it

struct PortRef {
    CanvasKind kind = CanvasKind::Slot;
    uint32_t id = 0;
    PortFn fn = PortFn::Out;
    int param = -1;  // EffectParam: the Setting (document.h), so that a node can have one port per driven setting
    bool operator==(const PortRef&) const = default;
};
struct GraphPort {
    PortFn fn = PortFn::Out;
    SignalType type = SignalType::Audio;  // for an input: the shape it is drawn with; what it accepts is decided by checkConnection
    int param = -1;                       // EffectParam: the Setting
};
struct GraphNode {
    CanvasKind kind = CanvasKind::Slot;
    uint32_t id = 0;
    int slotIndex = -1;  // slots: position 0..7 (slot number = slotIndex + 1)
    Role role = Role::Osc;  // slots
    std::vector<GraphPort> ports;  // inputs first (top to bottom), then outputs
    // Slot: there is room for the small curve. False only where a stored place puts another node right under this one (a layout made
    // before nodes had curves): then the node stays small rather than cover it.
    bool curve = false;
};

enum class EdgeKind : uint8_t {
    Read,         // a formula reads the source: removable with a cable edit
    PitchSource,  // removable
    MorphInput,   // replaceable, not removable (a morph node needs both inputs)
    Corner,       // replaceable, not removable (the pad needs all four corners)
    Derived,      // macro -> knob -> formula, a control formula, the output: shown, not editable on the canvas
    ShaperInput,  // a Shaper's `x`: the slot numbers decide where it comes from, so it cannot be cut or spliced. Not there if the formula reads that slot as `sN`
};
struct GraphEdge {
    PortRef from, to;
    SignalType type = SignalType::Audio;
    EdgeKind kind = EdgeKind::Read;
    int viaKnob = -1;  // Derived by a macro binding: the knob (0-based)
    bool operator==(const GraphEdge&) const = default;
};

struct Graph {
    std::vector<GraphNode> nodes;  // slots in order, then morph nodes, the pad, the macros, the output
    std::vector<GraphEdge> edges;
    const GraphNode* find(CanvasKind kind, uint32_t id) const;
    const GraphPort* port(const PortRef&) const;
};
Graph buildGraph(const Document& d);

// ---- signal flow: on which cables the canvas lets its dots travel (SPEC-oberflaeche section 6)
// What the live voices say right now (the canvas builds it from LiveSnapshot and holds each flag for a moment).
struct FlowState {
    bool sounding = false;               // at least one voice sounds, release tail included
    bool level = false;                  // some voice's Amp level is above the threshold
    std::array<bool, kNumSlots> slot{};  // the published output of the slot at this position is above the threshold in some voice
};
inline constexpr float kFlowThreshold = 1.0e-4f;  // -80 dB; for slot outputs and the Amp level
// One flag per entry of `g.edges` (g = buildGraph(d)). A cable flows if a voice sounds, its source delivers something and its target
// takes part in the sound. Morph and pad weights come from the positions in the document; with a control formula (not evaluated here) both morph inputs count.
std::vector<bool> flowingEdges(const Document& d, const Graph& g, const FlowState& s);

// ---- sizes and default places (canvas units). The canvas draws nodes with these sizes and places a node without a stored position
// by defaultNodePos(): slots left to right in the order of their number, macros above, morph nodes and the pad below, the output right.
inline constexpr float kNodeW = 108.0f, kSlotH = 58.0f, kMorphH = 58.0f, kXyH = 74.0f, kMacroW = 52.0f, kMacroH = 26.0f, kOutputW = 88.0f, kOutputH = 58.0f;
inline constexpr float kCurveH = 22.0f;  // the strip of the small curve a slot node may have below its ports
inline constexpr float kColumn = 164.0f;  // distance between two slot columns (the gap is room for the cables)
void nodeSize(CanvasKind kind, float& w, float& h);
void nodeSize(const GraphNode& node, float& w, float& h);  // an effect node is as tall as its ports need
struct Point2 {
    float x = 0, y = 0;
    bool operator==(const Point2&) const = default;
};
Point2 defaultNodePos(const Document& d, CanvasKind kind, uint32_t id);
Point2 nodePos(const Document& d, CanvasKind kind, uint32_t id);  // stored, else default
// The effect nodes stand in a column of their own behind everything else, one below the other. `graph` = buildGraph(d).
Point2 effectNodePos(const Document& d, const Graph& graph, uint32_t id);

// ---- where the cables run (graph_route.cpp). The canvas draws these lines and the tests count on them.
struct Box { float x = 0, y = 0, w = 0, h = 0; };
inline constexpr float kHeadH = 18.0f;  // the head line of a node; ports start below it
// Where a port sits on a node drawn at `box`.
Point2 portPoint(const GraphNode& node, const Box& box, const PortRef& port);
// A cable as a line from the output port to the input port.
struct Cable {
    std::vector<Point2> line;
    bool routed = false;  // the plain curve would have run through a node, so this goes around in the free lanes
};
// The plain curve between two ports (what a cable looks like when nothing is in its way, and while one is dragged).
Cable curveCable(Point2 from, Point2 to);
// One cable per entry of `graph.edges`; `boxes` has one entry per graph.nodes. A cable runs through no node where a way exists.
// Deterministic (whole canvas units, fixed order), so Mac and Windows draw the same.
std::vector<Cable> routeCables(const Graph& graph, const std::vector<Box>& boxes);
// Does the line run through one of the boxes? (Touching an edge, as at a port, does not count.)
bool runsThrough(const std::vector<Point2>& line, const Box& box);
// How often two cables with different sources cross.
int crossingCount(const Graph& graph, const std::vector<Cable>& cables);

// ---- "Arrange" (graph_arrange.cpp)
// "Show all" zooms out no further: below, the text is too small to read, and what does not fit is out of view.
inline constexpr float kMinFitZoom = 0.55f;

// How a layout (the positions in the document) does: faults, crossings, cable length and the zoom at which all of it fits the area.
struct LayoutScore {
    int overlaps = 0, throughNodes = 0, backward = 0, crossings = 0;
    int detours = 0;  // cables of the signal itself (not from macros) that have to go around a node
    float length = 0.0f, zoom = 0.0f;
};
LayoutScore scoreLayout(const Document& d, float areaW, float areaH);
// The positions that arrange the canvas for an area of this size (in canvas units at zoom 1): the changes against what is stored,
// empty when there is nothing to do. The caller puts them in one Batch (one undo step). Effect nodes place themselves.
std::vector<SetNodePos> arrangeCanvas(const Document& d, float areaW, float areaH);

// ---- connections
enum class ConnectIssue : uint8_t {
    None,
    NotAnOutput,      // the cable does not start at an output
    NotAnInput,       // the target is not an input a cable can go to
    SameNode,
    Backward,         // "A slot reads only slots with a smaller number" (also nodes: their place is the largest slot number among their inputs)
    WrongType,        // the Pitch input takes only Pitch slots
    WrongUnit,        // a morph node or pad mixes only signals of one unit
    NoteIndex,        // a Note-Index slot runs before everything: it reads only macros and the pad position
    NodeNotAllowed,   // Gate and Note-Index slots are not allowed as morph inputs
    PadNeedsCorners,  // the pad has no corners yet (set them in the Morph tab first)
    AlreadyConnected,
    NoSuchNode,
};
// Can a cable from output `from` go to input `to` of this patch? None = yes. Impossible connections are refused here, not only in the UI.
ConnectIssue checkConnection(const Document& d, const PortRef& from, const PortRef& to);
// All input ports a cable from `from` could end at (the ones that light up while dragging), and the refused ones with their reason (greyed
// out, the first reason of the first refused port in the row is the hint).
struct PortCheck {
    PortRef to;
    ConnectIssue issue = ConnectIssue::None;
};
std::vector<PortCheck> checkAllInputs(const Document& d, const PortRef& from);

// The edit for a new cable (the command to execute with Session::execute, one undo step). nullopt with `issue` set if impossible.
//   Read: the target formula gets `+ <source>` (a formula that is only `0` or empty becomes `<source>`; one with comparison or logic
//   operators is put in brackets first). The Pitch input sets the pitch source. A morph or pad input is replaced (SetMorph / SetXy).
std::optional<Command> connectCommand(const Document& d, const PortRef& from, const PortRef& to, ConnectIssue* issue = nullptr);

enum class DisconnectIssue : uint8_t { None, Derived, NeedsInput, ShaperInput, NoSuchEdge };
// The edit that removes a cable. Read: every read of the source is taken out of the formula (a simple `+ s1` term disappears, otherwise the
// read becomes `0`, so the formula stays valid). A morph input and a pad corner cannot be removed (replace the cable instead); derived cables
// belong to a macro binding or to the output.
std::optional<Command> disconnectCommand(const Document& d, const GraphEdge& e, DisconnectIssue* issue = nullptr);
// Delete on a selected morph node removes the node (SetMorph with present = false); false for everything else (a slot cannot be removed here).
std::optional<Command> removeNodeCommand(const Document& d, CanvasKind kind, uint32_t id);

// Drop a node onto a cable (graph_splice.cpp): slot `slot` is switched in between, A -> B becomes A -> slot -> B, under the rules of
// checkConnection. In a formula EVERY read of the source is replaced (`replaced` says how often); `added`: the slot got `+ A`;
// `viaX`: nothing was added because it is a Shaper that takes A as its `x`.
enum class SpliceIssue : uint8_t {
    None,
    NotHere,        // not a slot, not a cable of this patch, or the slot is already one end of it: nothing to say
    Derived,        // the cable only shows something (macro via knob, resonance, effects, output)
    ShaperInput,    // the cable is a Shaper's `x`: the slot numbers decide what comes in there
    Rule,           // one of the two new connections is not allowed: `connect` says why
    TargetReadsIt,  // the target reads the slot already
};
struct SplicePlan {
    SpliceIssue issue = SpliceIssue::None;
    ConnectIssue connect = ConnectIssue::None;
    std::optional<Command> command;  // one Batch
    int replaced = 0;
    bool added = false;
    bool viaX = false;
};
SplicePlan planSplice(const Document& d, const GraphEdge& edge, SlotId slot);

// Delete a slot and join its cables (graph_delete.cpp), the opposite of planSplice: A -> slot -> B becomes A -> B. A is what the slot
// takes as its signal (SPEC-oberflaeche section 6 has the rule); what cannot be joined is cut as "disconnect" would.
enum class DeleteIssue : uint8_t {
    None,
    NoSuchSlot,
    NodeNeedsIt,  // a morph node or the pad reads the slot and nothing can take its place (`nodes` names them)
    Refused,      // the patch would not compile any more, or the edit itself is not allowed (`errors`)
};
struct DeleteEffect {
    enum class Kind : uint8_t {
        Joined,     // `target` takes `source` instead of the deleted slot
        Cut,        // `target` no longer hears it
        Constant,   // the slot was switched off and gave 1: `target` now has that 1 written out
        PlainNote,  // `target` (an Osc) follows the played note again
        Passes,     // `target` is a switched-off Shaper: it now passes `source` on
        Output,     // the sound of the patch now comes from `source`, which is not what stood in for the deleted slot
    };
    Kind kind = Kind::Cut;
    PortRef target;  // slot, morph node (input or control formula) or pad corner
    PortRef source;  // Joined, Passes, Output
    bool operator==(const DeleteEffect&) const = default;
};
struct DeletePlan {
    DeleteIssue issue = DeleteIssue::None;
    std::optional<Command> command;  // one Batch: the cables, then RemoveSlot
    std::vector<DeleteEffect> effects;
    std::vector<uint32_t> nodes;     // NodeNeedsIt: morph node numbers, 0 = the pad
    std::vector<Diagnostic> errors;  // Refused
};
DeletePlan planDeleteSlot(const Document& d, SlotId slot);

// Formula text edits behind the cable commands, public for tests. The token is the name that is read (`s2`, `m1`, `morph1`, `xy`, `xy_x`).
std::string formulaWithRead(const std::string& text, std::string_view token);
std::string formulaWithoutRead(const std::string& text, std::string_view token);
std::string readTokenFor(const Document& d, const PortRef& from);

// True when the slot with the 0-based index `slotIndex` may read the output of a morph node (id 1..4) or of the XY pad (id 1): the node exists
// and all its inputs lie in slots below this one (the same rule the cables follow). For the legend of a slot.
bool nodeReadableBySlot(const Document& d, CanvasKind kind, uint32_t id, int slotIndex);

// The effect node a setting of an effect belongs to (1 chorus, 2 delay, 3 reverb).
uint32_t effectNodeOf(Setting s);

}  // namespace sqn
