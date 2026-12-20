#include "sqn/commands.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <unordered_set>

namespace sqn {

Command makeBatch(std::vector<Command> items) {
    return Batch{std::make_shared<const std::vector<Command>>(std::move(items))};
}
Command makeSetPatch(Document d) { return SetPatch{std::make_shared<const Document>(std::move(d))}; }

namespace {

Diagnostic err(ErrorId id, std::vector<std::string> args = {}) { return makeDiagnostic(id, 0, 1, std::move(args)); }

Command snapshotSlots(const Document& d) { return ReplaceSlots{d.slots, d.bindings}; }

// Slots whose formula reads a slot at or right of itself (`sN` with N above its own index).
std::unordered_set<SlotId> forwardReaders(const Document& d) {
    std::unordered_set<SlotId> out;
    for (size_t i = 0; i < d.slots.size(); ++i)
        for (const auto& r : scanFormula(d.slots[i].formula).slotReads)
            if (r.n > static_cast<int>(i)) out.insert(d.slots[i].id);
    return out;
}

bool affectsChain(const Command& c) {
    if (std::holds_alternative<AddSlot>(c.v) || std::holds_alternative<RemoveSlot>(c.v) ||
        std::holds_alternative<MoveSlot>(c.v) || std::holds_alternative<ReplaceSlots>(c.v))
        return true;
    if (const auto* b = std::get_if<Batch>(&c.v); b && b->items)
        for (const Command& x : *b->items)
            if (affectsChain(x)) return true;
    return false;
}

// After the slots changed position: every formula keeps pointing at the same slots. `newIndexOf[i]` is the new index of
// the slot that was at old index i (-1 = removed). Only digits of `sN` change; the rest of the text stays as typed.
void remapFormulas(Document& d, const std::vector<int>& newIndexOf) {
    std::vector<int> map(newIndexOf.size() + 1, 0);
    for (size_t i = 0; i < newIndexOf.size(); ++i) map[i + 1] = newIndexOf[i] + 1;
    for (SlotDoc& s : d.slots) s.formula = remapSlotReads(s.formula, map);
}

struct Applier {
    Document& d;
    int depth;
    Command resolved, inverse;
    std::optional<Diagnostic> error;

    bool fail(ErrorId id, std::vector<std::string> args = {}) {
        error = err(id, std::move(args));
        return false;
    }
    SlotDoc* slot(SlotId id) {
        const int i = d.slotIndex(id);
        return i < 0 ? nullptr : &d.slots[static_cast<size_t>(i)];
    }
    bool noSlot(SlotId id) { return fail(ErrorId::CmdSlotNotFound, {std::to_string(id)}); }
    ParamDoc* param(ParamKind k, int index) {
        const int n = k == ParamKind::Knob ? kNumKnobs : kNumMacros;
        if (index < 0 || index >= n) {
            fail(ErrorId::CmdParamIndex, {std::to_string(index + 1)});
            return nullptr;
        }
        return k == ParamKind::Knob ? &d.knobs[static_cast<size_t>(index)] : &d.macros[static_cast<size_t>(index)];
    }

    bool operator()(const SetPatchName& c) {
        inverse = SetPatchName{d.name};
        d.name = c.name;
        return true;
    }
    bool operator()(const SetSetting& c) {
        if (static_cast<int>(c.setting) >= kSettingCount) return fail(ErrorId::CmdBadDocument);
        if (!std::isfinite(c.value)) return fail(ErrorId::CmdValueNotFinite);
        const SettingInfo& si = settingInfo(c.setting);
        const double v = si.integer ? std::round(c.value) : c.value;
        double& slotValue = d.settings[static_cast<size_t>(c.setting)];
        inverse = SetSetting{c.setting, slotValue};
        resolved = SetSetting{c.setting, v};
        slotValue = v;
        return true;
    }
    bool operator()(const AddSlot& c) {
        if (d.slots.size() >= static_cast<size_t>(kNumSlots)) return fail(ErrorId::CmdSlotLimit, {std::to_string(kNumSlots)});
        const int n = static_cast<int>(d.slots.size());
        const int index = c.index < 0 ? n : c.index;
        if (index > n) return fail(ErrorId::CmdIndexOutOfRange, {std::to_string(c.index), std::to_string(n)});
        SlotDoc s = c.slot;
        s.id = c.id != 0 ? c.id : d.nextSlotId;
        d.nextSlotId = std::max(d.nextSlotId, s.id + 1);
        resolved = AddSlot{s.id, index, s};
        inverse = snapshotSlots(d);  // exact texts, also for reads beyond the last slot that remapping leaves alone
        std::vector<int> moved(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) moved[static_cast<size_t>(i)] = i < index ? i : i + 1;
        remapFormulas(d, moved);
        d.slots.insert(d.slots.begin() + index, std::move(s));
        return true;
    }
    bool operator()(const RemoveSlot& c) {
        const int i = d.slotIndex(c.slot);
        if (i < 0) return noSlot(c.slot);
        // Other slots that read it would silently read something else: refuse and say who.
        std::string readers;
        for (size_t k = 0; k < d.slots.size(); ++k)
            if (static_cast<int>(k) != i)
                for (const auto& r : scanFormula(d.slots[k].formula).slotReads)
                    if (r.n == i + 1) {
                        readers += (readers.empty() ? "" : ", ") + std::to_string(d.slots[k].id);
                        break;
                    }
        if (!readers.empty()) return fail(ErrorId::CmdSlotReferenced, {std::to_string(c.slot), readers});
        inverse = snapshotSlots(d);
        std::vector<int> moved(d.slots.size());
        for (size_t k = 0; k < moved.size(); ++k) moved[k] = static_cast<int>(k) < i ? static_cast<int>(k) : static_cast<int>(k) - 1;
        moved[static_cast<size_t>(i)] = -1;
        d.slots.erase(d.slots.begin() + i);
        remapFormulas(d, moved);
        std::erase_if(d.bindings, [&](const ConstBinding& b) { return b.slot == c.slot; });
        return true;
    }
    bool operator()(const MoveSlot& c) {
        const int i = d.slotIndex(c.slot);
        if (i < 0) return noSlot(c.slot);
        const int n = static_cast<int>(d.slots.size());
        if (c.toIndex < 0 || c.toIndex >= n) return fail(ErrorId::CmdIndexOutOfRange, {std::to_string(c.toIndex), std::to_string(n - 1)});
        inverse = MoveSlot{c.slot, i};
        std::vector<int> moved(static_cast<size_t>(n));
        for (int k = 0; k < n; ++k) {
            int to = k;
            if (k == i) to = c.toIndex;
            else if (i < c.toIndex && k > i && k <= c.toIndex) to = k - 1;
            else if (i > c.toIndex && k < i && k >= c.toIndex) to = k + 1;
            moved[static_cast<size_t>(k)] = to;
        }
        SlotDoc s = std::move(d.slots[static_cast<size_t>(i)]);
        d.slots.erase(d.slots.begin() + i);
        d.slots.insert(d.slots.begin() + c.toIndex, std::move(s));
        remapFormulas(d, moved);
        return true;
    }
    bool operator()(const SetFormula& c) {
        SlotDoc* s = slot(c.slot);
        if (!s) return noSlot(c.slot);
        if (c.text.size() > kMaxFormulaBytes) return fail(ErrorId::CmdFormulaTooLong, {std::to_string(kMaxFormulaBytes)});
        inverse = SetFormula{c.slot, s->formula};
        s->formula = c.text;
        return true;
    }
    bool operator()(const SetRole& c) {
        SlotDoc* s = slot(c.slot);
        if (!s) return noSlot(c.slot);
        inverse = snapshotSlots(d);
        s->role = c.role;
        if (c.role != Role::Osc) s->pitchSource = 0;
        if (c.role != Role::Shaper) s->oversample = 0;
        return true;
    }
    bool operator()(const SetSlotOption& c) {
        SlotDoc* s = slot(c.slot);
        if (!s) return noSlot(c.slot);
        switch (c.option) {
            case SlotOption::PitchSource:
                if (c.value < 0) return fail(ErrorId::CmdBadPitchSource, {std::to_string(c.slot)});
                inverse = SetSlotOption{c.slot, c.option, static_cast<int>(s->pitchSource)};
                s->pitchSource = static_cast<SlotId>(c.value);
                break;
            case SlotOption::Oversample:
                inverse = SetSlotOption{c.slot, c.option, s->oversample};
                s->oversample = c.value;
                break;
            case SlotOption::Adaa:
                inverse = SetSlotOption{c.slot, c.option, s->adaa ? 1 : 0};
                s->adaa = c.value != 0;
                break;
            default: return fail(ErrorId::CmdBadDocument);
        }
        return true;
    }
    bool operator()(const SetSlotName& c) {
        SlotDoc* s = slot(c.slot);
        if (!s) return noSlot(c.slot);
        inverse = SetSlotName{c.slot, s->name};
        s->name = c.name;
        return true;
    }
    bool operator()(const SetParam& c) {
        ParamDoc* p = param(c.kind, c.index);
        if (!p) return false;
        inverse = SetParam{c.kind, c.index, p->value};
        p->value = c.value;
        return true;
    }
    bool operator()(const SetParamDefault& c) {
        ParamDoc* p = param(c.kind, c.index);
        if (!p) return false;
        inverse = SetParamDefault{c.kind, c.index, p->def};
        p->def = c.value;
        return true;
    }
    bool operator()(const RenameParam& c) {
        ParamDoc* p = param(c.kind, c.index);
        if (!p) return false;
        inverse = RenameParam{c.kind, c.index, p->name};
        p->name = c.name;
        return true;
    }
    bool operator()(const ResetParam& c) {
        ParamDoc* p = param(c.kind, c.index);
        if (!p) return false;
        inverse = SetParam{c.kind, c.index, p->value};
        resolved = SetParam{c.kind, c.index, p->def};
        p->value = p->def;
        return true;
    }
    bool operator()(const BindConstant& c) {
        SlotDoc* s = slot(c.slot);
        if (!s) return noSlot(c.slot);
        if (c.knob < 0 || c.knob >= kNumKnobs) return fail(ErrorId::CmdParamIndex, {std::to_string(c.knob + 1)});
        const int count = static_cast<int>(scanFormula(s->formula).literals.size());
        // An explicit id means "restore" (undo of an unbind): that binding may be dangling, so no ordinal check.
        if (c.ordinal < 0 || (c.id == 0 && c.ordinal >= count)) return fail(ErrorId::CmdBadConstantOrdinal, {std::to_string(c.ordinal), std::to_string(count)});
        for (const ConstBinding& b : d.bindings) {
            if (b.slot == c.slot && b.ordinal == c.ordinal) return fail(ErrorId::CmdConstantAlreadyBound, {std::to_string(c.ordinal)});
            if (b.knob == c.knob) return fail(ErrorId::CmdKnobAlreadyBound, {std::to_string(c.knob + 1)});
        }
        const ConstId id = c.id != 0 ? c.id : d.nextConstId;
        d.nextConstId = std::max(d.nextConstId, id + 1);
        d.bindings.push_back({id, c.slot, c.ordinal, c.knob});  // a duplicate id is caught by validateDocument
        std::sort(d.bindings.begin(), d.bindings.end(), [](auto& a, auto& b) { return a.id < b.id; });  // so undo of an unbind restores the same order
        resolved = BindConstant{id, c.slot, c.ordinal, c.knob};
        inverse = UnbindConstant{id};
        return true;
    }
    bool operator()(const UnbindConstant& c) {
        const auto it = std::find_if(d.bindings.begin(), d.bindings.end(), [&](const ConstBinding& b) { return b.id == c.id; });
        if (it == d.bindings.end()) return fail(ErrorId::CmdConstantNotFound, {std::to_string(c.id)});
        inverse = BindConstant{it->id, it->slot, it->ordinal, it->knob};
        d.bindings.erase(it);
        return true;
    }
    bool operator()(const ReplaceSlots& c) {
        inverse = snapshotSlots(d);
        d.slots = c.slots;
        d.bindings = c.bindings;
        for (const SlotDoc& s : d.slots) d.nextSlotId = std::max(d.nextSlotId, s.id + 1);
        for (const ConstBinding& b : d.bindings) d.nextConstId = std::max(d.nextConstId, b.id + 1);
        return true;
    }
    bool operator()(const SetPatch& c) {
        if (!c.doc) return fail(ErrorId::CmdBadDocument);
        inverse = makeSetPatch(d);
        Document next = *c.doc;
        next.nextSlotId = std::max({d.nextSlotId, next.nextSlotId, SlotId{1}});
        next.nextConstId = std::max({d.nextConstId, next.nextConstId, ConstId{1}});
        for (const SlotDoc& s : next.slots) next.nextSlotId = std::max(next.nextSlotId, s.id + 1);
        for (const ConstBinding& b : next.bindings) next.nextConstId = std::max(next.nextConstId, b.id + 1);
        d = std::move(next);
        return true;
    }
    bool operator()(const Batch& c) {
        const size_t n = c.items ? c.items->size() : 0;
        if (depth >= kMaxBatchDepth || n > kMaxBatchCommands) return fail(ErrorId::CmdBatchTooLarge, {std::to_string(kMaxBatchCommands)});
        std::vector<Command> fwd, inv;
        for (size_t i = 0; i < n; ++i) {
            Applier sub{d, depth + 1, {}, {}, {}};
            sub.resolved = (*c.items)[i];
            if (!std::visit(sub, (*c.items)[i].v)) {
                error = sub.error;
                return false;
            }
            fwd.push_back(std::move(sub.resolved));
            inv.push_back(std::move(sub.inverse));
        }
        std::reverse(inv.begin(), inv.end());
        resolved = makeBatch(std::move(fwd));
        inverse = makeBatch(std::move(inv));
        return true;
    }
};

}  // namespace

CommandResult applyCommand(Document& doc, const Command& cmd, bool checkChain) {
    CommandResult r;
    Document next = doc;
    Applier a{next, 0, cmd, {}, {}};
    bool ok = std::visit(a, cmd.v);
    std::vector<Diagnostic> errors;
    if (!ok) {
        errors.push_back(*a.error);
    } else {
        errors = validateDocument(next);
        if (errors.empty() && checkChain && affectsChain(cmd)) {
            const auto before = forwardReaders(doc);
            for (SlotId id : forwardReaders(next))
                if (!before.count(id)) {
                    errors.push_back(err(ErrorId::CmdChainForwardRead, {std::to_string(id)}));
                    break;
                }
        }
    }
    if (!errors.empty()) {
        r.ok = false;
        r.errors = std::move(errors);
        return r;
    }
    r.changed = !(next == doc);
    r.resolved = std::move(a.resolved);
    r.inverse = std::move(a.inverse);
    doc = std::move(next);
    return r;
}

namespace {
struct Mask {
    uint32_t operator()(const SetPatchName&) const { return ChangeName; }
    uint32_t operator()(const SetSetting&) const { return ChangeSettings; }
    uint32_t operator()(const AddSlot&) const { return ChangeSlots; }
    uint32_t operator()(const RemoveSlot&) const { return ChangeSlots | ChangeBindings; }
    uint32_t operator()(const MoveSlot&) const { return ChangeSlots; }
    uint32_t operator()(const SetFormula&) const { return ChangeSlots; }
    uint32_t operator()(const SetRole&) const { return ChangeSlots; }
    uint32_t operator()(const SetSlotOption&) const { return ChangeSlots; }
    uint32_t operator()(const SetSlotName&) const { return ChangeSlots; }
    uint32_t operator()(const SetParam& c) const { return c.kind == ParamKind::Knob ? ChangeKnobs : ChangeMacros; }
    uint32_t operator()(const SetParamDefault& c) const { return (*this)(SetParam{c.kind, 0, 0}); }
    uint32_t operator()(const RenameParam& c) const { return (*this)(SetParam{c.kind, 0, 0}); }
    uint32_t operator()(const ResetParam& c) const { return (*this)(SetParam{c.kind, 0, 0}); }
    uint32_t operator()(const BindConstant&) const { return ChangeBindings; }
    uint32_t operator()(const UnbindConstant&) const { return ChangeBindings; }
    uint32_t operator()(const ReplaceSlots&) const { return ChangeSlots | ChangeBindings; }
    uint32_t operator()(const SetPatch&) const { return ChangeAll; }
    uint32_t operator()(const Batch& b) const {
        uint32_t m = 0;
        if (b.items)
            for (const Command& c : *b.items) m |= std::visit(*this, c.v);
        return m;
    }
};
struct Key {
    uint64_t operator()(const SetParam& c) const { return (1ull << 56) | (static_cast<uint64_t>(c.kind) << 32) | static_cast<uint32_t>(c.index); }
    uint64_t operator()(const SetSetting& c) const { return (2ull << 56) | static_cast<uint32_t>(c.setting); }
    uint64_t operator()(const SetFormula& c) const { return (3ull << 56) | c.slot; }
    template <class T> uint64_t operator()(const T&) const { return 0; }
};
}  // namespace

uint32_t changeMask(const Command& cmd) { return std::visit(Mask{}, cmd.v); }
uint64_t coalesceKey(const Command& cmd) { return std::visit(Key{}, cmd.v); }

}  // namespace sqn
