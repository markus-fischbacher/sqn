// The patch document: the editable, serializable state of one patch on the message thread.
//
// A Document is a plain value (no pointers, no references into it), cheap enough to copy (8 slots, 72 short
// strings). The command layer (commands.h) is the only writer; the audio thread never sees a Document, only the
// immutable compiled Patch (engine.h) built from it. Contract and rules: core/docs/commands.md.
#pragma once

#include <array>
#include <bitset>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "dice_doc.h"
#include "effects.h"
#include "engine.h"

namespace sqn {

using SlotId = uint32_t;   // stable, never reused inside a document lineage, 0 = none
using ConstId = uint32_t;  // stable id of a constant<->knob binding, same rules

inline constexpr int kMaxKnobNameChars = 14;   // also macros: they sit in narrow DAW fields
inline constexpr int kMaxSlotNameChars = 24;
inline constexpr int kMaxPatchNameChars = 64;
// Formula text is stored even when it has errors, so it needs a hard bound (the language limit of 4096 gives a
// readable error SQN-P018 at compile time; this one only stops absurd input).
inline constexpr size_t kMaxFormulaBytes = 16384;
inline constexpr float kMaxKnobAbs = 1e6f;
inline constexpr int kDanglingOrdinal = 65536;  // far above the literal count a 16 KiB formula can have

struct SlotDoc {
    SlotId id = 0;
    std::string name;  // optional label, may be empty
    Role role = Role::Osc;
    std::string formula;  // as typed; may contain errors
    // Osc only: id of the Pitch slot to its left that drives the phase, 0 = plain note.
    // (By id, not by index, so moving slots does not silently re-point it.)
    SlotId pitchSource = 0;
    int oversample = 0;  // Shaper only: 0 = automatic (the compiler picks, SPEC 1.0.5), 1, 2, 4, 8
    bool adaa = true;    // only has an effect in Shaper slots
    bool bypass = false; // slot off: keeps its formula, acts as its neutral value (SPEC-formelsprache "Slot aus (Bypass)")
    bool operator==(const SlotDoc&) const = default;
};

// A pool knob (k1..k64) or a macro (m1..m8). The id is the index: these never move and are never reused.
//
// Range: `value` and `def` always lie in [min, max]. The host sees the knob as 0..1 and maps it linearly onto this
// range (paramFromNorm / paramToNorm). Why per knob: constants are 0.3 or 440 or 12, one fixed host range would
// make most of them unusable. Macros are fixed at 0..1.
struct ParamDoc {
    float value = 0.0f;
    float def = 0.0f;   // "reset" target
    std::string name;   // empty = unnamed ("k1")
    float min = 0.0f, max = 1.0f;
    bool operator==(const ParamDoc&) const = default;
};
// A round range that contains v: [0,1] or [-1,1] up to |v| = 1, else [0,10^n] or [-10^n,10^n] (v >= 0 / v < 0).
// Used when a knob takes over a number from a formula (fromPatchDef, RebindConstants).
ParamDoc rangeFor(float v);  // only min and max are set
// Host mapping: normalised 0..1 <-> value in [min,max]. Out-of-range input is clamped, NaN gives the default (0).
float paramFromNorm(const ParamDoc& p, float norm);
float paramToNorm(const ParamDoc& p, float value);
// The same mapping on plain numbers (no strings, safe on the audio thread).
float mapFromNorm(float min, float max, float norm);
float mapToNorm(float min, float max, float value);

// Binds the `ordinal`-th numeric literal (0-based, counted left to right) of a slot's formula to a pool knob: when
// the patch is compiled, that literal is replaced by `k<knob+1>`. The id is stable. If an edit removes the literal,
// the binding stays, is ignored by the compiler and reported as "dangling" (CompileStatus), so no automation is lost
// silently. Re-matching constants after an edit is the command RebindConstants (commands.h). It moves a lost binding
// to ordinal kDanglingOrdinal + id, so it can never hit another literal by accident.
struct ConstBinding {
    ConstId id = 0;
    SlotId slot = 0;
    int ordinal = 0;
    int knob = 0;  // 0-based
    bool operator==(const ConstBinding&) const = default;
};

// A pool knob driven by a macro: the knob reads lo + m * (hi - lo) (m = the macro's value) and its own value does not count while
// the binding exists. At most one per knob; a macro may drive many knobs. Sorted by knob. lo and hi lie within ±kMaxKnobAbs
// (they may be in either order: lo > hi turns the knob the other way). SPEC-oberflaeche section 3.
struct MacroBinding {
    int knob = 0;   // 0-based
    int macro = 0;  // 0-based
    float lo = 0.0f, hi = 1.0f;
    bool operator==(const MacroBinding&) const = default;
};
// An effect control driven by a macro (SPEC-effekte section 9): the control reads fxMacroValue(fx, lo, hi, m) (effects.h; linear lo + m * (hi - lo),
// geometric for the Hz controls, rounded for switches and choices) and its own setting does not count while the binding exists. At most one per
// control, sorted by fx, lo and hi within the control's range (in either order). The effects are values, not formula knobs, so this list is
// separate from macroBindings; the patch file writes both into "macroBindings" (format 3).
struct FxMacroBinding {
    int fx = 0;     // sqn::Fx, 0-based
    int macro = 0;  // 0-based
    float lo = 0.0f, hi = 1.0f;
    bool operator==(const FxMacroBinding&) const = default;
};

// Patch-wide numeric settings. To add one: a new enumerator before Count, a row in settingTable(), and the mapping
// in toPatchDef(). Nothing else (commands, undo, validation, notification all go through the table).
// The engine settings from Polyphony to TuningA4 and the output stage go to the Synth (applyEngineSettings), with the same ranges as its setters.
enum class Setting : uint8_t {
    Unison, UnisonDetuneCents, UnisonWidth, FilterResonance,
    Polyphony, VoiceMode, GlideTime, PitchBendRange, TuningA4,  // VoiceMode: 0 Poly, 1 Mono, 2 Legato
    FilterType,  // 0 low-pass, 1 high-pass, 2 band-pass (sqn::FilterType)
    MasterGainDb, LimiterCeilingDb,  // output stage (Synth setters); ceiling default -1 dBFS is provisional
    PatchGainDb,  // level normalization of the preset (sqn_levels writes it); not a host parameter, the user's master stays free
    Scale, ScaleRoot,  // Note-Index role: index into the scale table (scale.h, 0 = chromatic) and key root (pitch class 0..11, 0 = C)
    Limiter,  // output limiter 1 = on (default), 0 = off (SPEC 1.0.8); patch setting, not a host parameter
    StartPhase,  // start of the oscillation: 0 = same at every strike (default), 1 = varying (file format 5); not a host parameter
    // Effects (SPEC-effekte): the same order as sqn::Fx (effects.h), appended at the end. All host parameters (appended after the morphs).
    ChorusOn, ChorusMix, ChorusRate, ChorusDepth,
    DelayOn, DelayMix, DelaySync, DelayTimeMs, DelayNote, DelayFeedback, DelayPingPong, DelayLowCut, DelayHighCut,
    ReverbOn, ReverbMix, ReverbDecay, ReverbDamping, ReverbPredelay, ReverbQuality,
    Count
};
inline constexpr int kSettingCount = static_cast<int>(Setting::Count);

struct SettingInfo {
    const char* name;  // stable key for files and MCP
    double min, max, def;
    bool integer;  // values are rounded to whole numbers
    bool logScale = false;  // host parameter and UI knob map logarithmically (the stored value stays in plain units)
};
const SettingInfo& settingInfo(Setting s);
// The effect settings (ChorusOn .. ReverbQuality) are the sqn::Fx controls in the same order.
inline constexpr int kFirstEffectSetting = static_cast<int>(Setting::ChorusOn);
inline bool isEffectSetting(Setting s) { return static_cast<int>(s) >= kFirstEffectSetting; }
inline constexpr Fx effectOf(Setting s) { return static_cast<Fx>(static_cast<int>(s) - kFirstEffectSetting); }
inline constexpr Setting settingOf(Fx f) { return static_cast<Setting>(static_cast<int>(f) + kFirstEffectSetting); }

// Free text about the patch (file format `meta`). Never executed. No command edits it yet; a SetPatch (file load,
// preset) carries it. Limits: kMax*Chars below, at most kMaxTags tags.
inline constexpr int kMaxAuthorChars = 64;
inline constexpr int kMaxLicenceChars = 64;
inline constexpr int kMaxDescriptionChars = 1024;  // may contain line breaks
inline constexpr int kMaxTags = 16;
inline constexpr int kMaxTagChars = 32;
struct PatchMeta {
    std::string author, description, licence;
    std::vector<std::string> tags;
    bool empty() const { return author.empty() && description.empty() && licence.empty() && tags.empty(); }
    bool operator==(const PatchMeta&) const = default;
};

// Morph nodes and the XY pad (SPEC "Morph-Knoten und XY-Pad (1.1.0)"). A node belongs to the patch, not to a slot. Its inputs
// point to slots by id (so moving slots breaks nothing) or to a morph node with a lower number.
struct NodeInputDoc {
    bool morph = false;  // false: `ref` is a SlotId; true: `ref` is the morph node number 1..4
    uint32_t ref = 0;    // 0 = not set
    bool operator==(const NodeInputDoc&) const = default;
};
inline constexpr int kMaxMorphControlChars = 4096;  // the formula limit (SQN-P018) also holds for a control formula
struct MorphDoc {
    bool present = false;  // the node exists (a and b are set); the position `pos` exists as a host parameter either way
    NodeInputDoc a, b;
    NodeMethod method = NodeMethod::Crossfade;
    MixKind mix = MixKind::Auto;
    std::string control;  // control formula, "" = none; it replaces `pos` (may contain errors, like a slot formula)
    ParamDoc pos;         // morph position 0..1, default 0 (host parameter morph1..morph4)
    bool operator==(const MorphDoc&) const = default;
};
struct XyDoc {
    bool corners = false;  // A (top left), B (top right), C (bottom left), D (bottom right) are set, or none of them
    std::array<NodeInputDoc, 4> corner{};
    MixKind mix = MixKind::Auto;
    ParamDoc x, y;  // position 0..1, default 0.5 (host parameters xy_x, xy_y)
    XyDoc() { x.value = x.def = y.value = y.def = 0.5f; }
    bool operator==(const XyDoc&) const = default;
};
// The patch needs file format 2 (SPEC-patchformat 5): a morph node, or a pad that differs from the default.
struct Document;
bool usesNodes(const Document& d);
// The patch needs file format 3 (SPEC-patchformat 5): some effect setting differs from its default.
bool usesEffects(const Document& d);

// Position of a node in the patch canvas (package 8, SPEC-oberflaeche section 6c). Logical canvas units, not pixels; the view's zoom and
// scroll are not part of the patch. A node without an entry sits at its default place (graph.h defaultNodePos). Slots are addressed by
// SlotId (so moving slots keeps the place), the others by number: morph 1..4, macro 1..8, pad and output 1.
// Effect: the node of an effect that a macro drives (id 1 chorus, 2 delay, 3 reverb). It sits behind the output by itself, it has no
// stored position and never goes into a file.
enum class CanvasKind : uint8_t { Slot, Morph, Xy, Macro, Output, Effect };
inline constexpr float kMaxCanvasCoord = 100000.0f;
struct CanvasPos {
    CanvasKind kind = CanvasKind::Slot;
    uint32_t id = 0;
    float x = 0.0f, y = 0.0f;
    bool operator==(const CanvasPos&) const = default;
};

// Where a document came from (SPEC-presetverwaltung section 6). Bookkeeping like the id counters: not content, not saved,
// ignored by operator==. It travels with the document through undo, redo and A/B. Immutable.
struct Document;
struct PatchSource {
    std::string key;                             // "factory:<id>" or "user:<file name>"; "" = no origin
    uint64_t fileHash = 0;                       // user preset: hash of the file as read or written
    std::shared_ptr<const Document> original;    // what "changed" and "back to original" compare with
    std::shared_ptr<const Document> automated;   // the original with the values the host moved since (null: none)
    int program = 0;                             // DAW program number that stands for it, 0 = current sound
    int ab = 0;                                  // the A/B place (0 = A, 1 = B) that holds it
    bool byName = false;                         // loaded from a project: the origin is still to be found by name
};
// Null is only equal to null.
bool sameSource(const std::shared_ptr<const PatchSource>& a, const std::shared_ptr<const PatchSource>& b);

// Which parts of a sound the unreleased changes of an AI have written (Session::aiAfterThrow).
struct AiParts {
    std::set<uint32_t> slots;                 // slot ids
    std::bitset<64> knobs, macros, settings;  // by index
    std::bitset<8> morphs, morphPos;
    bool xy = false, xyPos = false, fx = false, resonance = false;  // fx, resonance: the macro that drives them
    std::vector<MacroBinding> macroBindings;  // the bindings it wrote
    std::vector<ConstBinding> bindings;
};

// See Document::ai. Immutable.
struct AiChange {
    double personGain = 0.0;  // the patch level the person last set in this sound (Session::personPatchGain)
    AiParts parts;
};

struct Document {
    std::shared_ptr<const PatchSource> source;  // may be null
    std::string name;
    PatchMeta meta;
    std::vector<SlotDoc> slots;  // s1 is the first entry
    std::array<ParamDoc, kNumKnobs> knobs{};
    std::array<ParamDoc, kNumMacros> macros{};
    // The copies of the blocks the formulas call (SPEC-bausteine section 7), sorted by id, at most kMaxBlocksPerPatch. A
    // copy that nothing calls any more stays (undo, typing) and is not saved.
    std::vector<BlockCopy> blocks;
    std::array<MorphDoc, kNumMorphs> morphs{};
    XyDoc xy;
    std::array<double, kSettingCount> settings{};  // filled with the defaults by the constructor
    std::vector<ConstBinding> bindings;
    std::vector<MacroBinding> macroBindings;
    std::vector<FxMacroBinding> fxMacroBindings;
    // The macro that drives the setting filter_resonance (macro < 0: none). lo and hi lie within 0..1; while bound, the
    // setting's own value does not count, but stays stored.
    MacroBind resonanceMacro;
    std::vector<CanvasPos> canvas;  // stored node positions, sorted by (kind, id), at most one per node; may hold entries of removed slots (undo)
    // Formulas of a version 1 file that already called a name of language version 2 (a typo at the time): slot id and text,
    // control formulas of morph nodes with id 0x100 + node number. As long as no other formula uses such a name, the names
    // stay unknown in this patch (SPEC v2 section 9, L13). Not saved: a version 1 file says it by its version number.
    std::vector<std::pair<uint32_t, std::string>> version1Formulas;
    // The dice (dice.h): what the last throw was built from, and the user's locks. No effect on the sound.
    DiceInfo dice;
    DiceLocks locks;
    // Allocation counters. They only grow, so ids are never reused. They are bookkeeping, not content:
    // operator== ignores them.
    SlotId nextSlotId = 1;
    ConstId nextConstId = 1;
    // The change of an AI this sound holds, null = none (Session::guarded). Bookkeeping like `source`: not saved, ignored by
    // operator==, travels with copies of the document (undo, redo, A/B, the dice's history).
    std::shared_ptr<const AiChange> ai;

    Document();
    int slotIndex(SlotId id) const;  // -1 if unknown
    double setting(Setting s) const { return settings[static_cast<size_t>(s)]; }
    bool operator==(const Document& o) const;
    const CanvasPos* canvasPos(CanvasKind kind, uint32_t id) const;  // null = default place
    void setCanvasPos(CanvasKind kind, uint32_t id, float x, float y);
    void clearCanvasPos(CanvasKind kind, uint32_t id);
};

// The language the formulas are compiled with: 2, or 1 while the patch only calls new names in the places where the
// version 1 file already had them.
int languageVersionFor(const Document& d);
// True if a formula or control formula calls a name of version 2, and the patch knows it: the file then says 2.
bool usesLanguage2(const Document& d);
// Every formula that calls a name of version 2, with the id used in Document::version1Formulas.
std::vector<std::pair<uint32_t, std::string>> language2Formulas(const Document& d);

// Conversion to and from the engine's patch description. toPatchDef() substitutes bound constants (see
// ConstBinding); formulas keep their error state, nothing is compiled here.
PatchDef toPatchDef(const Document& d);
Document fromPatchDef(const PatchDef& p);  // for presets and tests: new slot ids 1..n, knob defaults = values

// The names that a formula calls like a function (identifier followed by `(`), in order of first appearance, each once.
std::vector<std::string> calledNames(std::string_view formula);
// The copies that some slot formula calls: the ones a patch file holds.
std::vector<const BlockCopy*> usedBlocks(const Document& d);

// The effective formula text of a slot after constant binding.
std::string effectiveFormula(const Document& d, const SlotDoc& s);

// Pushes the document's engine settings (voices, mode, glide, pitch bend, A4) into a Synth. Message thread; the Synth
// setters are atomics. Session::setSynth() calls this after every change.
void applyEngineSettings(const Document& d, Synth& synth);  // also the effect macro bindings
// The settings a macro can drive: the effect controls and the filter resonance.
inline bool takesMacro(Setting s) { return isEffectSetting(s) || s == Setting::FilterResonance; }
// The binding of a setting (macro -1: none), whichever list of the document holds it.
MacroBind settingMacro(const Document& d, Setting s);
// The value a setting has right now: its own, or (bound to a macro) what the macro makes of it. `macroOut`: the macro (0-based) or -1.
double effectiveSetting(const Document& d, Setting s, int* macroOut = nullptr);
// Pushes the 64 knob and 8 macro values, the morph positions and the pad position into the Synth's live block (the fast path,
// no recompile).
void applyParams(const Document& d, Synth& synth);

// Rewrites every `sN` in `text` to `map[N]` (N = 1..map.size()-1; other N stay). Only the digit changes, all other
// characters of the text are kept as typed.
std::string remapSlotReads(const std::string& text, const std::vector<int>& map);

// Where numbers and slot reads are in a formula text (the same tokens the parser sees, but tolerant of errors).
struct FormulaScan {
    struct Span { int pos, len; };
    std::vector<Span> literals;  // numeric literals, left to right
    struct Read { int pos, n; };
    std::vector<Read> slotReads;  // every `sN` identifier: position and N (1-based)
};
FormulaScan scanFormula(std::string_view text);

// Structure and value check of a whole document (everything a command must keep true). Returns the first problem
// or an empty vector. Formulas are NOT checked: a formula with errors is valid document content.
std::vector<Diagnostic> validateDocument(const Document& d);

}  // namespace sqn
