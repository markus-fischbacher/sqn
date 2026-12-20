// Patch commands: every change to a Document is a Command value. applyCommand() validates, applies atomically and
// returns the inverse (for undo). Pure functions on values, no threads, no JUCE: Session (session.h) adds history,
// publishing and listeners. Contract: core/docs/commands.md.
#pragma once

#include <memory>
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
enum class SlotOption : uint8_t { PitchSource, Oversample, Adaa };
struct SetSlotOption { SlotId slot = 0; SlotOption option = SlotOption::Oversample; int value = 0; };  // PitchSource: SlotId or 0
struct SetSlotName { SlotId slot = 0; std::string name; };

enum class ParamKind : uint8_t { Knob, Macro };
struct SetParam { ParamKind kind = ParamKind::Knob; int index = 0; float value = 0.0f; };  // index 0-based (k1 = 0)
struct SetParamDefault { ParamKind kind = ParamKind::Knob; int index = 0; float value = 0.0f; };
struct RenameParam { ParamKind kind = ParamKind::Knob; int index = 0; std::string name; };
struct ResetParam { ParamKind kind = ParamKind::Knob; int index = 0; };  // value := default

struct BindConstant { ConstId id = 0; SlotId slot = 0; int ordinal = 0; int knob = 0; };  // id 0 = allocate
struct UnbindConstant { ConstId id = 0; };

// Replaces slots and bindings as a whole. This is the inverse of every slot-structure command, and it is also a
// valid command for a UI that rebuilds the row (checked like everything else).
struct ReplaceSlots { std::vector<SlotDoc> slots; std::vector<ConstBinding> bindings; };
// Loads or dices a whole patch (undoable). Counters of the current document are kept, so ids are never reused.
struct SetPatch { std::shared_ptr<const Document> doc; };

struct Command;
// All-or-nothing group, in order. Inverse = the inverses in reverse order.
struct Batch { std::shared_ptr<const std::vector<Command>> items; };

struct Command {
    using Variant = std::variant<SetPatchName, SetSetting, AddSlot, RemoveSlot, MoveSlot, SetFormula, SetRole,
                                 SetSlotOption, SetSlotName, SetParam, SetParamDefault, RenameParam, ResetParam,
                                 BindConstant, UnbindConstant, ReplaceSlots, SetPatch, Batch>;
    Variant v;
    Command() : v(SetPatchName{}) {}
    template <class T, class = std::enable_if_t<!std::is_same_v<std::decay_t<T>, Command>>>
    Command(T&& t) : v(std::forward<T>(t)) {}  // NOLINT: implicit on purpose, execute(SetParam{...})
};

Command makeBatch(std::vector<Command> items);
Command makeSetPatch(Document d);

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
    ChangeAll = 127,
};
uint32_t changeMask(const Command& cmd);

// Merge key for gesture coalescing: equal keys (same knob, same slot formula, same setting) are one edit.
// 0 = never merged.
uint64_t coalesceKey(const Command& cmd);

}  // namespace sqn
