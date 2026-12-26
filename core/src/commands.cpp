#include "sqn/commands.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <unordered_set>

#include "sqn/json.h"

namespace sqn {

Command bindSettingMacro(Setting setting, int macro, float lo, float hi) {
    if (setting == Setting::FilterResonance) return BindResonanceMacro{macro, lo, hi};
    return BindEffectMacro{isEffectSetting(setting) ? static_cast<int>(effectOf(setting)) : -1, macro, lo, hi};  // -1: refused (SQN-C012)
}
Command unbindSettingMacro(Setting setting) {
    if (setting == Setting::FilterResonance) return UnbindResonanceMacro{};
    return UnbindEffectMacro{isEffectSetting(setting) ? static_cast<int>(effectOf(setting)) : -1};
}
Command makeBatch(std::vector<Command> items) {
    return Batch{std::make_shared<const std::vector<Command>>(std::move(items))};
}
Command makeSetPatch(Document d) { return SetPatch{std::make_shared<const Document>(std::move(d))}; }
Command makeFormulaEdit(const Document& d, SlotId slot, std::string text) {
    const int i = d.slotIndex(slot);
    if (i < 0) return SetFormula{slot, std::move(text)};
    std::string old = d.slots[static_cast<size_t>(i)].formula;
    return makeBatch({SetFormula{slot, std::move(text)}, RebindConstants{slot, std::move(old)}});
}

namespace {

std::string numText(float v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", static_cast<double>(v));
    return buf;
}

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
    for (MorphDoc& m : d.morphs) m.control = remapSlotReads(m.control, map);  // a control formula reads slots too
}

// What undoes a change of the chain: the exact slots, and the control formulas as they were (remapping rewrites those too).
Command snapshotChain(const Document& d, const Document& after) {
    std::vector<Command> items{snapshotSlots(d)};
    for (size_t k = 0; k < d.morphs.size(); ++k)
        if (d.morphs[k].control != after.morphs[k].control) items.push_back(SetMorph{static_cast<int>(k), d.morphs[k]});
    return items.size() == 1 ? items.front() : makeBatch(std::move(items));
}

std::vector<double> literalValues(const std::string& text) {
    std::vector<double> out;
    for (const auto& sp : scanFormula(text).literals) out.push_back(json::parseNumber(text.substr(static_cast<size_t>(sp.pos), static_cast<size_t>(sp.len))));
    return out;
}

// Old literal index -> new literal index (-1 = lost), and which of the matches are an edited number.
struct LiteralMatch {
    std::vector<int> toNew;
    std::vector<bool> edited;
};
LiteralMatch matchLiterals(const std::vector<double>& a, const std::vector<double>& b) {
    const size_t n = a.size(), m = b.size();
    LiteralMatch r{std::vector<int>(n, -1), std::vector<bool>(n, false)};
    // shortcut: above the cap only equal counts are matched (by position); upgrade if long formulas need more.
    constexpr size_t kCap = 1024;  // the table of (n+1)*(m+1) uint16 stays below 2 MiB
    if (n > kCap || m > kCap) {
        for (size_t i = 0; n == m && i < n; ++i) r.toNew[i] = static_cast<int>(i), r.edited[i] = a[i] != b[i];
        return r;
    }
    std::vector<uint16_t> t((n + 1) * (m + 1), 0);
    auto at = [&](size_t i, size_t j) -> uint16_t& { return t[i * (m + 1) + j]; };
    for (size_t i = n; i-- > 0;)
        for (size_t j = m; j-- > 0;) at(i, j) = a[i] == b[j] ? static_cast<uint16_t>(at(i + 1, j + 1) + 1) : std::max(at(i + 1, j), at(i, j + 1));
    std::vector<std::pair<int, int>> anchors;  // equal values, in order
    for (size_t i = 0, j = 0; i < n && j < m;) {
        if (a[i] == b[j]) anchors.push_back({static_cast<int>(i++), static_cast<int>(j++)});
        else if (at(i + 1, j) >= at(i, j + 1)) ++i;
        else ++j;
    }
    for (auto [i, j] : anchors) r.toNew[static_cast<size_t>(i)] = j;
    anchors.insert(anchors.begin(), {-1, -1});
    anchors.push_back({static_cast<int>(n), static_cast<int>(m)});
    for (size_t k = 0; k + 1 < anchors.size(); ++k) {  // gaps of equal size between anchors: edited numbers
        const int oi = anchors[k].first + 1, ni = anchors[k].second + 1;
        const int on = anchors[k + 1].first - oi, nn = anchors[k + 1].second - ni;
        if (on == nn)
            for (int x = 0; x < on; ++x) r.toNew[static_cast<size_t>(oi + x)] = ni + x, r.edited[static_cast<size_t>(oi + x)] = true;
    }
    return r;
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
        const int n = k == ParamKind::Knob ? kNumKnobs : k == ParamKind::Macro ? kNumMacros : k == ParamKind::Morph ? kNumMorphs : 1;
        if (index < 0 || index >= n) {
            fail(ErrorId::CmdParamIndex, {std::to_string(index + 1)});
            return nullptr;
        }
        switch (k) {
            case ParamKind::Knob: return &d.knobs[static_cast<size_t>(index)];
            case ParamKind::Macro: return &d.macros[static_cast<size_t>(index)];
            case ParamKind::Morph: return &d.morphs[static_cast<size_t>(index)].pos;
            case ParamKind::XyX: return &d.xy.x;
            case ParamKind::XyY: return &d.xy.y;
        }
        return nullptr;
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
        const Document before = d;  // exact texts, also for reads beyond the last slot that remapping leaves alone
        std::vector<int> moved(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) moved[static_cast<size_t>(i)] = i < index ? i : i + 1;
        remapFormulas(d, moved);
        d.slots.insert(d.slots.begin() + index, std::move(s));
        inverse = snapshotChain(before, d);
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
        // A morph node or the pad that reads it would lose its input (and with it the morph and its automation): refuse and say who.
        std::string nodes;
        auto reads = [&](const NodeInputDoc& in) { return !in.morph && in.ref == c.slot; };
        for (size_t k = 0; k < d.morphs.size(); ++k)
            if (d.morphs[k].present && (reads(d.morphs[k].a) || reads(d.morphs[k].b))) nodes += (nodes.empty() ? "" : ", ") + std::string("morph") + std::to_string(k + 1);
        if (d.xy.corners && std::any_of(d.xy.corner.begin(), d.xy.corner.end(), reads)) nodes += (nodes.empty() ? "" : ", ") + std::string("xy");
        if (!nodes.empty()) return fail(ErrorId::CmdSlotReadByNode, {std::to_string(c.slot), nodes});
        const Document before = d;
        std::vector<int> moved(d.slots.size());
        for (size_t k = 0; k < moved.size(); ++k) moved[k] = static_cast<int>(k) < i ? static_cast<int>(k) : static_cast<int>(k) - 1;
        moved[static_cast<size_t>(i)] = -1;
        d.slots.erase(d.slots.begin() + i);
        remapFormulas(d, moved);
        std::erase_if(d.bindings, [&](const ConstBinding& b) { return b.slot == c.slot; });
        inverse = snapshotChain(before, d);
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
            case SlotOption::Bypass:
                inverse = SetSlotOption{c.slot, c.option, s->bypass ? 1 : 0};
                s->bypass = c.value != 0;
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
    bool operator()(const SetParamRange& c) {
        ParamDoc* p = param(c.kind, c.index);
        if (!p) return false;
        if (c.kind != ParamKind::Knob) return fail(ErrorId::CmdMacroRangeFixed);  // macros, morph positions and the pad are fixed at 0..1
        if (!std::isfinite(c.min) || !std::isfinite(c.max)) return fail(ErrorId::CmdValueNotFinite);
        if (c.min < -kMaxKnobAbs || c.max > kMaxKnobAbs) return fail(ErrorId::CmdValueOutOfRange, {"-1e+06", "1e+06"});
        if (!(c.min < c.max)) return fail(ErrorId::CmdBadRange, {numText(c.min), numText(c.max)});
        inverse = SetParamRange{c.kind, c.index, p->min, p->max, p->value, p->def};
        p->min = c.min;
        p->max = c.max;
        p->value = c.value ? *c.value : std::clamp(p->value, c.min, c.max);
        p->def = c.def ? *c.def : std::clamp(p->def, c.min, c.max);
        resolved = SetParamRange{c.kind, c.index, c.min, c.max, p->value, p->def};
        return true;
    }
    bool operator()(const RebindConstants& c) {
        SlotDoc* s = slot(c.slot);
        if (!s) return noSlot(c.slot);
        if (c.oldFormula.size() > kMaxFormulaBytes) return fail(ErrorId::CmdFormulaTooLong, {std::to_string(kMaxFormulaBytes)});
        const std::vector<double> oldLits = literalValues(c.oldFormula), newLits = literalValues(s->formula);
        const LiteralMatch m = matchLiterals(oldLits, newLits);
        std::vector<Command> undo{snapshotSlots(d)};
        for (ConstBinding& b : d.bindings) {
            if (b.slot != c.slot || b.ordinal < 0 || b.ordinal >= static_cast<int>(oldLits.size())) continue;  // other slot, or already dangling
            const size_t o = static_cast<size_t>(b.ordinal);
            int to = m.toNew[o];
            if (to >= 0 && m.edited[o]) {  // the number was edited: it becomes the knob's value and default
                const double v = newLits[static_cast<size_t>(to)];
                if (!std::isfinite(v) || std::fabs(v) > kMaxKnobAbs) {
                    to = -1;
                } else {
                    ParamDoc& k = d.knobs[static_cast<size_t>(b.knob)];
                    undo.push_back(SetParamRange{ParamKind::Knob, b.knob, k.min, k.max, k.value, k.def});
                    if (v < k.min || v > k.max) {
                        const ParamDoc r = rangeFor(static_cast<float>(v));
                        k.min = std::min(k.min, r.min);
                        k.max = std::max(k.max, r.max);
                    }
                    k.value = k.def = static_cast<float>(v);
                }
            }
            b.ordinal = to >= 0 ? to : kDanglingOrdinal + static_cast<int>(b.id);
        }
        inverse = makeBatch(std::move(undo));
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
    bool operator()(const BindMacro& c) {
        if (c.knob < 0 || c.knob >= kNumKnobs) return fail(ErrorId::CmdParamIndex, {std::to_string(c.knob + 1)});
        if (c.macro < 0 || c.macro >= kNumMacros) return fail(ErrorId::CmdParamIndex, {std::to_string(c.macro + 1)});
        for (float v : {c.lo, c.hi}) {
            if (!std::isfinite(v)) return fail(ErrorId::CmdValueNotFinite);
            if (v < -kMaxKnobAbs || v > kMaxKnobAbs) return fail(ErrorId::CmdValueOutOfRange, {numText(-kMaxKnobAbs), numText(kMaxKnobAbs)});
        }
        auto it = std::find_if(d.macroBindings.begin(), d.macroBindings.end(), [&](const MacroBinding& b) { return b.knob == c.knob; });
        if (it != d.macroBindings.end()) {
            inverse = BindMacro{it->knob, it->macro, it->lo, it->hi};
            *it = {c.knob, c.macro, c.lo, c.hi};
        } else {
            inverse = UnbindMacro{c.knob};
            d.macroBindings.push_back({c.knob, c.macro, c.lo, c.hi});
            std::sort(d.macroBindings.begin(), d.macroBindings.end(), [](auto& a, auto& b) { return a.knob < b.knob; });
        }
        return true;
    }
    bool operator()(const UnbindMacro& c) {
        const auto it = std::find_if(d.macroBindings.begin(), d.macroBindings.end(), [&](const MacroBinding& b) { return b.knob == c.knob; });
        if (it == d.macroBindings.end()) {
            if (c.knob < 0 || c.knob >= kNumKnobs) return fail(ErrorId::CmdParamIndex, {std::to_string(c.knob + 1)});
            inverse = UnbindMacro{c.knob};  // nothing to remove: a no-op
            return true;
        }
        inverse = BindMacro{it->knob, it->macro, it->lo, it->hi};
        d.macroBindings.erase(it);
        return true;
    }
    bool operator()(const BindEffectMacro& c) {
        if (c.fx < 0 || c.fx >= kFxCount) return fail(ErrorId::CmdParamIndex, {std::to_string(c.fx + 1)});
        if (c.macro < 0 || c.macro >= kNumMacros) return fail(ErrorId::CmdParamIndex, {std::to_string(c.macro + 1)});
        const FxInfo& fi = fxInfo(static_cast<Fx>(c.fx));
        for (float v : {c.lo, c.hi}) {
            if (!std::isfinite(v)) return fail(ErrorId::CmdValueNotFinite);
            if (v < fi.min || v > fi.max) return fail(ErrorId::CmdValueOutOfRange, {numText(static_cast<float>(fi.min)), numText(static_cast<float>(fi.max))});
        }
        auto it = std::find_if(d.fxMacroBindings.begin(), d.fxMacroBindings.end(), [&](const FxMacroBinding& b) { return b.fx == c.fx; });
        if (it != d.fxMacroBindings.end()) {
            inverse = BindEffectMacro{it->fx, it->macro, it->lo, it->hi};
            *it = {c.fx, c.macro, c.lo, c.hi};
        } else {
            inverse = UnbindEffectMacro{c.fx};
            d.fxMacroBindings.push_back({c.fx, c.macro, c.lo, c.hi});
            std::sort(d.fxMacroBindings.begin(), d.fxMacroBindings.end(), [](auto& a, auto& b) { return a.fx < b.fx; });
        }
        return true;
    }
    bool operator()(const UnbindEffectMacro& c) {
        const auto it = std::find_if(d.fxMacroBindings.begin(), d.fxMacroBindings.end(), [&](const FxMacroBinding& b) { return b.fx == c.fx; });
        if (it == d.fxMacroBindings.end()) {
            if (c.fx < 0 || c.fx >= kFxCount) return fail(ErrorId::CmdParamIndex, {std::to_string(c.fx + 1)});
            inverse = UnbindEffectMacro{c.fx};  // nothing to remove: a no-op
            return true;
        }
        inverse = BindEffectMacro{it->fx, it->macro, it->lo, it->hi};
        d.fxMacroBindings.erase(it);
        return true;
    }
    bool operator()(const BindResonanceMacro& c) {
        if (c.macro < 0 || c.macro >= kNumMacros) return fail(ErrorId::CmdParamIndex, {std::to_string(c.macro + 1)});
        for (float v : {c.lo, c.hi}) {
            if (!std::isfinite(v)) return fail(ErrorId::CmdValueNotFinite);
            if (v < 0.0f || v > 1.0f) return fail(ErrorId::CmdValueOutOfRange, {numText(0.0f), numText(1.0f)});
        }
        if (const MacroBind& r = d.resonanceMacro; r.macro >= 0)
            inverse = BindResonanceMacro{r.macro, r.lo, r.hi};
        else
            inverse = UnbindResonanceMacro{};
        d.resonanceMacro = {c.macro, c.lo, c.hi};
        return true;
    }
    bool operator()(const UnbindResonanceMacro&) {
        if (const MacroBind& r = d.resonanceMacro; r.macro >= 0)
            inverse = BindResonanceMacro{r.macro, r.lo, r.hi};
        else
            inverse = UnbindResonanceMacro{};  // nothing to remove: a no-op
        d.resonanceMacro = {};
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
    bool operator()(const SetBlocks& c) {
        inverse = SetBlocks{d.blocks};
        d.blocks = c.blocks;
        std::sort(d.blocks.begin(), d.blocks.end(), [](const BlockCopy& a, const BlockCopy& b) { return a.id < b.id; });
        return true;  // validateDocument checks them
    }
    bool operator()(const SetMorph& c) {
        if (c.index < 0 || c.index >= kNumMorphs) return fail(ErrorId::CmdParamIndex, {std::to_string(c.index + 1)});
        inverse = SetMorph{c.index, d.morphs[static_cast<size_t>(c.index)]};
        MorphDoc& m = d.morphs[static_cast<size_t>(c.index)];
        m = c.morph;
        if (m.method == NodeMethod::Params) m.mix = MixKind::Auto;  // a parameter morph has no mix (the file does not store it)
        return true;
    }
    bool operator()(const SetXy& c) {
        inverse = SetXy{d.xy};
        d.xy = c.xy;
        return true;
    }
    bool operator()(const SetDiceLocks& c) {
        inverse = SetDiceLocks{d.locks};
        d.locks = c.locks;
        std::sort(d.locks.slots.begin(), d.locks.slots.end());
        d.locks.slots.erase(std::unique(d.locks.slots.begin(), d.locks.slots.end()), d.locks.slots.end());
        std::sort(d.locks.knobs.begin(), d.locks.knobs.end());
        d.locks.knobs.erase(std::unique(d.locks.knobs.begin(), d.locks.knobs.end()), d.locks.knobs.end());
        resolved = SetDiceLocks{d.locks};
        return true;  // validateDocument checks the values
    }
    bool operator()(const SetDiceInfo& c) {
        inverse = SetDiceInfo{d.dice};
        d.dice = c.info;
        return true;
    }
    bool operator()(const SetNodePos& c) {
        uint32_t maxId = 1;
        switch (c.kind) {
            case CanvasKind::Slot:
                if (!slot(c.id)) return noSlot(c.id);
                break;
            case CanvasKind::Morph: maxId = kNumMorphs; break;
            case CanvasKind::Macro: maxId = kNumMacros; break;
            case CanvasKind::Xy:
            case CanvasKind::Output: break;
            case CanvasKind::Effect: return fail(ErrorId::CmdParamIndex, {std::to_string(c.id)});  // placed by itself
            default: return fail(ErrorId::CmdBadDocument);
        }
        if (c.kind != CanvasKind::Slot && (c.id < 1 || c.id > maxId)) return fail(ErrorId::CmdParamIndex, {std::to_string(c.id)});
        if (!c.clear) {
            if (!std::isfinite(c.x) || !std::isfinite(c.y)) return fail(ErrorId::CmdValueNotFinite);
            if (std::fabs(c.x) > kMaxCanvasCoord || std::fabs(c.y) > kMaxCanvasCoord) return fail(ErrorId::CmdValueOutOfRange, {"-100000", "100000"});
        }
        if (const CanvasPos* old = d.canvasPos(c.kind, c.id)) inverse = SetNodePos{c.kind, c.id, old->x, old->y, false};
        else inverse = SetNodePos{c.kind, c.id, 0.0f, 0.0f, true};
        if (c.clear) d.clearCanvasPos(c.kind, c.id);
        else d.setCanvasPos(c.kind, c.id, c.x, c.y);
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
    r.changed = !(next == doc) || !sameSource(next.source, doc.source);  // loading an equal preset still changes the origin
    r.resolved = std::move(a.resolved);
    r.inverse = std::move(a.inverse);
    doc = std::move(next);
    return r;
}

namespace {
struct Mask {
    uint32_t operator()(const SetPatchName&) const { return ChangeName; }
    uint32_t operator()(const SetSetting& c) const { return isEffectSetting(c.setting) ? ChangeEffects : ChangeSettings; }
    uint32_t operator()(const AddSlot&) const { return ChangeSlots; }
    uint32_t operator()(const RemoveSlot&) const { return ChangeSlots | ChangeBindings; }
    uint32_t operator()(const MoveSlot&) const { return ChangeSlots; }
    uint32_t operator()(const SetFormula&) const { return ChangeSlots; }
    uint32_t operator()(const SetRole&) const { return ChangeSlots; }
    uint32_t operator()(const SetSlotOption&) const { return ChangeSlots; }
    uint32_t operator()(const SetSlotName&) const { return ChangeSlots; }
    uint32_t operator()(const SetParam& c) const {
        return c.kind == ParamKind::Knob ? ChangeKnobs : c.kind == ParamKind::Macro ? ChangeMacros : ChangeMorphs;
    }
    uint32_t operator()(const SetParamDefault& c) const { return (*this)(SetParam{c.kind, 0, 0}); }
    uint32_t operator()(const RenameParam& c) const { return (*this)(SetParam{c.kind, 0, 0}); }
    uint32_t operator()(const ResetParam& c) const { return (*this)(SetParam{c.kind, 0, 0}); }
    uint32_t operator()(const SetParamRange& c) const { return c.kind == ParamKind::Knob ? ChangeKnobs : ChangeMorphs; }
    uint32_t operator()(const RebindConstants&) const { return ChangeBindings | ChangeKnobs; }
    uint32_t operator()(const BindConstant&) const { return ChangeBindings; }
    uint32_t operator()(const UnbindConstant&) const { return ChangeBindings; }
    uint32_t operator()(const BindMacro&) const { return ChangeBindings; }
    uint32_t operator()(const UnbindMacro&) const { return ChangeBindings; }
    uint32_t operator()(const BindEffectMacro&) const { return ChangeEffects; }
    uint32_t operator()(const UnbindEffectMacro&) const { return ChangeEffects; }
    uint32_t operator()(const BindResonanceMacro&) const { return ChangeSettings | ChangeBindings; }  // part of the compiled patch
    uint32_t operator()(const UnbindResonanceMacro&) const { return ChangeSettings | ChangeBindings; }
    uint32_t operator()(const ReplaceSlots&) const { return ChangeSlots | ChangeBindings; }
    uint32_t operator()(const SetPatch&) const { return ChangeAll; }
    uint32_t operator()(const SetBlocks&) const { return ChangeSlots; }
    uint32_t operator()(const SetMorph&) const { return ChangeNodes; }
    uint32_t operator()(const SetXy&) const { return ChangeNodes; }
    uint32_t operator()(const SetNodePos&) const { return ChangeLayout; }
    uint32_t operator()(const SetDiceLocks&) const { return ChangeDice; }
    uint32_t operator()(const SetDiceInfo&) const { return ChangeDice; }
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
    uint64_t operator()(const SetNodePos& c) const { return (4ull << 56) | (static_cast<uint64_t>(c.kind) << 32) | c.id; }
    template <class T> uint64_t operator()(const T&) const { return 0; }
};
}  // namespace

std::vector<Diagnostic> boundConstantWarnings(const Document& d, const Command& cmd) {
    auto live = [](const Document& doc, const ConstBinding& b) {
        const int i = doc.slotIndex(b.slot);
        return i >= 0 && b.ordinal < static_cast<int>(scanFormula(doc.slots[static_cast<size_t>(i)].formula).literals.size());
    };
    Document after = d;
    if (!applyCommand(after, cmd, false).ok) return {};
    std::vector<Diagnostic> out;
    for (const ConstBinding& b : d.bindings) {
        if (!live(d, b)) continue;
        const auto it = std::find_if(after.bindings.begin(), after.bindings.end(), [&](const ConstBinding& x) { return x.id == b.id; });
        if (it == after.bindings.end() || !live(after, *it)) out.push_back(err(ErrorId::CmdConstantWouldBeLost, {std::to_string(b.knob + 1), std::to_string(b.slot)}));
    }
    return out;
}

uint32_t changeMask(const Command& cmd) { return std::visit(Mask{}, cmd.v); }
uint64_t coalesceKey(const Command& cmd) { return std::visit(Key{}, cmd.v); }

}  // namespace sqn
