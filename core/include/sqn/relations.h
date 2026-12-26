// What belongs together in a patch, for jumping there: the formulas that read a knob or macro, the macro that drives a control,
// what a macro drives, and the thing a word of a formula names. JUCE-free. Uses come from the formula's tokens (k1 is not k10),
// with a number that is a knob (constant binding) counted as that knob.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sqn/formula_assist.h"

namespace sqn {

enum class TargetKind { Slot, Knob, Macro, Setting, Morph, Xy };

struct Target {
    TargetKind kind = TargetKind::Slot;
    // Slot: SlotId. Knob, macro, morph node: 0-based. Setting: sqn::Setting. Xy: 0 = xy_x, 1 = xy_y.
    int index = 0;
    bool operator==(const Target&) const = default;
};

namespace detail {
inline bool readsWord(const std::string& formula, std::string_view name) {
    for (const SyntaxSpan& s : syntaxSpans(formula))
        if (std::string_view(formula).substr(static_cast<size_t>(s.begin), static_cast<size_t>(s.end - s.begin)) == name) return true;
    return false;
}
// The slots and morph control formulas that read `name`, in that order.
inline void addReaders(const Document& d, const std::string& name, std::vector<Target>& out) {
    for (const SlotDoc& s : d.slots)
        if (readsWord(effectiveFormula(d, s), name)) out.push_back({TargetKind::Slot, static_cast<int>(s.id)});
    for (int i = 0; i < kNumMorphs; ++i) {
        const MorphDoc& m = d.morphs[static_cast<size_t>(i)];
        if (m.present && readsWord(m.control, name)) out.push_back({TargetKind::Morph, i});
    }
}
}  // namespace detail

// Everything that belongs to a knob, a macro or a setting a macro can drive. Empty for other targets and unused controls.
inline std::vector<Target> relationsOf(const Document& d, Target from) {
    std::vector<Target> out;
    if (from.kind == TargetKind::Knob) {
        detail::addReaders(d, paramId({ParamKind::Knob, from.index}), out);
        for (const MacroBinding& b : d.macroBindings)
            if (b.knob == from.index) out.push_back({TargetKind::Macro, b.macro});
    } else if (from.kind == TargetKind::Macro) {
        detail::addReaders(d, paramId({ParamKind::Macro, from.index}), out);
        for (int k = 0; k < kNumKnobs; ++k)
            for (const MacroBinding& b : d.macroBindings)
                if (b.macro == from.index && b.knob == k) out.push_back({TargetKind::Knob, k});
        for (int s = 0; s < kSettingCount; ++s)
            if (const Setting set = static_cast<Setting>(s); takesMacro(set) && settingMacro(d, set).macro == from.index)
                out.push_back({TargetKind::Setting, s});
    } else if (from.kind == TargetKind::Setting) {
        const Setting set = static_cast<Setting>(from.index);
        if (takesMacro(set))
            if (const int m = settingMacro(d, set).macro; m >= 0) out.push_back({TargetKind::Macro, m});
    }
    return out;
}

// The thing a word of a formula names: k1, m1, s2 (an existing slot), morph1 (an existing node), xy_x, xy_y.
inline std::optional<Target> targetOfWord(const Document& d, std::string_view word) {
    if (const auto p = paramRefOfWord(word))
        return Target{p->kind == ParamKind::Macro ? TargetKind::Macro : TargetKind::Knob, p->index};
    if (word == "xy_x" || word == "xy_y") return Target{TargetKind::Xy, word == "xy_y" ? 1 : 0};
    const auto numbered = [word](std::string_view prefix, int count) {
        if (word.size() != prefix.size() + 1 || word.substr(0, prefix.size()) != prefix) return -1;
        const int n = word.back() - '0';
        return n >= 1 && n <= count ? n - 1 : -1;
    };
    if (const int i = numbered("s", static_cast<int>(d.slots.size())); i >= 0 && i < 9)
        return Target{TargetKind::Slot, static_cast<int>(d.slots[static_cast<size_t>(i)].id)};
    if (const int i = numbered("morph", kNumMorphs); i >= 0 && d.morphs[static_cast<size_t>(i)].present)
        return Target{TargetKind::Morph, i};
    return std::nullopt;
}

}  // namespace sqn
