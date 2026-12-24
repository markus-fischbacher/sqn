// Patch commands: every change to a Document is a Command value. applyCommand() validates, applies atomically and
// returns the inverse (for undo). Pure functions on values, no threads, no JUCE: Session (session.h) adds history,
// publishing and listeners. Contract: core/docs/commands.md.
#pragma once

#include <memory>
#include <optional>
#include <type_traits>
#include <variant>
#include <vector>

#include "document.h"

namespace sqn {

inline constexpr size_t kMaxBatchCommands = 1024;
inline constexpr int kMaxBatchDepth = 4;

struct SetPatchName { std::string name; };
struct SetSetting { Setting setting = Setting::Unison; double value = 0.0; };  // integer settings are rounded

// Slots are addressed by SlotId, never by index.
struct AddSlot {
    SlotId id = 0;   // 0 = allocate (the resolved command carries the allocated id, so redo reuses it)
    int index = -1;  // insert position 0..size, -1 = at the end
    SlotDoc slot;    // slot.id is ignored
};
struct RemoveSlot { SlotId slot = 0; };  // also removes the slot's bindings
struct MoveSlot { SlotId slot = 0; int toIndex = 0; };  // index in the row after the move
struct SetFormula { SlotId slot = 0; std::string text; };  // errors in the text do not make this invalid
struct SetRole { SlotId slot = 0; Role role = Role::Osc; };  // clears the slot's own options that no longer fit
enum class SlotOption : uint8_t { PitchSource, Oversample, Adaa, Bypass };
struct SetSlotOption { SlotId slot = 0; SlotOption option = SlotOption::Oversample; int value = 0; };  // PitchSource: SlotId or 0; Bypass: 1 = slot off, 0 = on
struct SetSlotName { SlotId slot = 0; std::string name; };

// Morph: the position of morph node `index` (0 = morph1), XyX/XyY: the pad position (index 0). All three run from 0 to 1 like macros.
enum class ParamKind : uint8_t { Knob, Macro, Morph, XyX, XyY };
struct SetParam { ParamKind kind = ParamKind::Knob; int index = 0; float value = 0.0f; };  // index 0-based (k1 = 0)
struct SetParamDefault { ParamKind kind = ParamKind::Knob; int index = 0; float value = 0.0f; };
struct RenameParam { ParamKind kind = ParamKind::Knob; int index = 0; std::string name; };
struct ResetParam { ParamKind kind = ParamKind::Knob; int index = 0; };  // value := default
// Range of a pool knob (macros are fixed at 0..1: SQN-C023). min < max, both within ±kMaxKnobAbs (SQN-C022/C011).
// Without `value`/`def` they are clamped into the new range; with them they are taken as given (the inverse does that,
// and the UI, to move range and value in one step). The resolved command always carries both.
struct SetParamRange { ParamKind kind = ParamKind::Knob; int index = 0; float min = 0.0f, max = 1.0f; std::optional<float> value = std::nullopt, def = std::nullopt; };

// Drives pool knob `knob` by macro `macro`: the knob reads lo + m * (hi - lo). Replaces an earlier binding of the knob (the inverse
// restores it). UnbindMacro removes it; the knob then reads its own value again.
struct BindMacro { int knob = 0; int macro = 0; float lo = 0.0f, hi = 1.0f; };  // both 0-based
struct UnbindMacro { int knob = 0; };
// The same for an effect control (SPEC-effekte section 9): `fx` is an sqn::Fx (0-based). The control reads fxMacroValue(fx, lo, hi, m) and its own setting does
// not count while bound. lo and hi lie within the control's range (SQN-C011), either order. Values only: no recompile (ChangeEffects).
struct BindEffectMacro { int fx = 0; int macro = 0; float lo = 0.0f, hi = 1.0f; };
struct UnbindEffectMacro { int fx = 0; };
// The same for the filter resonance: it reads lo + m * (hi - lo), lo and hi within 0..1; the setting filter_resonance keeps
// its own value, which counts again after unbinding.
struct BindResonanceMacro { int macro = 0; float lo = 0.0f, hi = 1.0f; };
struct UnbindResonanceMacro {};

struct BindConstant { ConstId id = 0; SlotId slot = 0; int ordinal = 0; int knob = 0; };  // id 0 = allocate
struct UnbindConstant { ConstId id = 0; };
// Re-matches the constant bindings of one slot after its formula text changed: `oldFormula` is the text the bindings
// were made for, the slot's current formula is the new one. Rule (details in core/docs/commands.md): literals with the
// same number keep their binding in order of appearance (longest common sequence of values); between two such anchors,
// as many old as new literals mean "the number was edited": the binding stays, the knob takes the new number as value
// and default (text = default value); anything else is lost, the binding becomes dangling (never silently deleted).
// Always issued together with SetFormula in one Batch, see makeFormulaEdit().
struct RebindConstants { SlotId slot = 0; std::string oldFormula; };

// Morph nodes and the XY pad (SPEC "Morph-Knoten und XY-Pad (1.1.0)"). SetMorph sets a node as a whole (index 0 = morph1; the
// MorphDoc carries `present`, so this also removes a node), SetXy the pad. Their inputs are checked like everything else
// (SQN-C025/C026). The position has its own commands: SetParam with ParamKind::Morph / XyX / XyY.
struct SetMorph { int index = 0; MorphDoc morph; };
struct SetXy { XyDoc xy; };

// Position of a canvas node (package 8). `clear` removes the stored position (the node returns to its default place; the inverse of
// the first move). Slot: id = SlotId, morph 1..4, macro 1..8, pad and output 1. A drag is a gesture: the moves merge into one undo
// step. Never recompiles: the position has no effect on the sound.
struct SetNodePos { CanvasKind kind = CanvasKind::Slot; uint32_t id = 0; float x = 0.0f, y = 0.0f; bool clear = false; };

// The dice (SPEC-wuerfel 12): the locks of the user, and what the last throw was built from. Neither recompiles. The
// throw itself is a SetPatch (dice.h diceCommand).
struct SetDiceLocks { DiceLocks locks; };  // sorted and made unique by the command
struct SetDiceInfo { DiceInfo info; };

// Replaces slots and bindings as a whole. This is the inverse of every slot-structure command, and it is also a
// valid command for a UI that rebuilds the row (checked like everything else).
struct ReplaceSlots { std::vector<SlotDoc> slots; std::vector<ConstBinding> bindings; };
// Loads or dices a whole patch (undoable). Counters of the current document are kept, so ids are never reused.
struct SetPatch { std::shared_ptr<const Document> doc; };

// Replaces the block copies of the patch as a whole (sorted by id by the command). The formulas call them. A Session adds
// this by itself to a command that writes a block call (blocks.h completeBlockCopies), BlockLibrary::makeInsertCommand
// has it in its batch.
struct SetBlocks { std::vector<BlockCopy> blocks; };

struct Command;
// All-or-nothing group, in order. Inverse = the inverses in reverse order.
struct Batch { std::shared_ptr<const std::vector<Command>> items; };

struct Command {
    using Variant = std::variant<SetPatchName, SetSetting, AddSlot, RemoveSlot, MoveSlot, SetFormula, SetRole, SetDiceLocks, SetDiceInfo,
                                 SetSlotOption, SetSlotName, SetParam, SetParamDefault, RenameParam, ResetParam,
                                 SetParamRange, BindConstant, UnbindConstant, RebindConstants, ReplaceSlots, SetPatch, Batch, SetMorph, SetXy, BindMacro, UnbindMacro, SetNodePos, BindEffectMacro, UnbindEffectMacro, SetBlocks,
                                 BindResonanceMacro, UnbindResonanceMacro>;
    Variant v;
    Command() : v(SetPatchName{}) {}
    template <class T, class = std::enable_if_t<!std::is_same_v<std::decay_t<T>, Command>>>
    Command(T&& t) : v(std::forward<T>(t)) {}  // NOLINT: implicit on purpose, execute(SetParam{...})
};

// Bind or unbind the macro of a setting that takesMacro() (document.h): the command of the effect controls or of the resonance.
Command bindSettingMacro(Setting setting, int macro, float lo, float hi);
Command unbindSettingMacro(Setting setting);
Command makeBatch(std::vector<Command> items);
Command makeSetPatch(Document d);
// SetFormula + RebindConstants for the slot's current text: the way to edit a formula that may have bound constants.
Command makeFormulaEdit(const Document& d, SlotId slot, std::string text);
// Warnings before a command: the bound constants it would remove or make dangling (SQN-C024, one per constant, args:
// knob number, slot id). Empty if the command is invalid or harms none. Nothing is changed. The core does not know which
// knobs the host automates: the plugin shows the warning for those (or for all). Not an error: execute() still works.
std::vector<Diagnostic> boundConstantWarnings(const Document& d, const Command& cmd);

struct CommandResult {
    bool ok = true;       // false: nothing changed, `errors` has SQN-Cnnn
    bool changed = false; // ok but a no-op (same value) has changed == false: no history entry, no publish
    std::vector<Diagnostic> errors;
    Command resolved;     // the command with allocated ids filled in; replaying it gives the same result
    Command inverse;      // undoes `resolved`
};

// Validates and applies `cmd` to `doc`. On error `doc` is untouched. Never throws for bad input.
// checkChain: reject add/remove/move that make a formula read a slot to its right (SQN-C007). The session turns it
// off for undo and redo, which restore states that were valid before.
CommandResult applyCommand(Document& doc, const Command& cmd, bool checkChain = true);

// What a command touches, for listeners.
enum ChangeMask : uint32_t {
    ChangeName = 1, ChangeSlots = 2, ChangeKnobs = 4, ChangeMacros = 8, ChangeSettings = 16, ChangeBindings = 32,
    ChangeStatus = 64,  // the compile status (errors, fallback, published) differs
    ChangeMorphs = 128, // a morph position or the pad position (values only, like knobs: no recompile)
    ChangeNodes = 256,  // a morph node or the pad as a whole (recompile)
    ChangeEffects = 512,  // an effect setting (chorus, delay, reverb): values only, like knobs: no recompile
    ChangeLayout = 1024, // a canvas node position (no recompile, no effect on the sound)
    ChangeDice = 2048,   // dice locks or dice info (no recompile, no effect on the sound)
    ChangeAll = 4095,  // (ChangeBindings also covers macro bindings)
};
uint32_t changeMask(const Command& cmd);

// Merge key for gesture coalescing: equal keys (same knob, same slot formula, same setting) are one edit.
// 0 = never merged.
uint64_t coalesceKey(const Command& cmd);

}  // namespace sqn
