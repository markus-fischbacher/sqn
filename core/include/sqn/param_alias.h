// Knobs and macros by their two names: the fixed id that formulas use (k1, m1) and the alias a person gave them. The alias is only
// for display: files, formulas, commands and host parameter ids know the id. One place for the way there and back (hover help,
// completion, controls), JUCE-free.
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "sqn/commands.h"
#include "sqn/param_names.h"

namespace sqn {

struct ParamRef {
    ParamKind kind = ParamKind::Knob;  // Knob or Macro
    int index = 0;                     // 0-based
};

// "k1" / "m1": the spelling of the formula language.
inline std::string paramId(ParamRef p) { return (p.kind == ParamKind::Macro ? "m" : "k") + std::to_string(p.index + 1); }

// The knob or macro a word of a formula names ("k1" .. "k64", "m1" .. "m8").
inline std::optional<ParamRef> paramRefOfWord(std::string_view word) {
    if (word.size() < 2 || word.size() > 3 || (word[0] != 'k' && word[0] != 'm') || word[1] == '0') return std::nullopt;
    int n = 0;
    for (char c : word.substr(1)) {
        if (c < '0' || c > '9') return std::nullopt;
        n = n * 10 + (c - '0');
    }
    const bool macro = word[0] == 'm';
    if (n < 1 || n > (macro ? kNumMacros : kNumKnobs)) return std::nullopt;
    return ParamRef{macro ? ParamKind::Macro : ParamKind::Knob, n - 1};
}

// The alias as the person sees it (a shipped name in the language of the interface). Empty when the control has no name of its
// own, also when the name only repeats the id ("K1" on k1): the id must never show twice.
inline std::string paramAlias(const Document& d, ParamRef p, Lang lang) {
    const bool macro = p.kind == ParamKind::Macro;
    const std::string& stored = (macro ? d.macros[static_cast<size_t>(p.index)] : d.knobs[static_cast<size_t>(p.index)]).name;
    const std::string shown = shownParamName(stored, lang, macro);
    const std::string id = paramId(p);
    bool same = shown.size() == id.size();
    for (size_t i = 0; same && i < id.size(); ++i) same = (shown[i] | 0x20) == (id[i] | 0x20);
    return same ? std::string() : shown;
}

// The value the control shows: a knob that a macro drives shows what the macro makes of it.
inline float paramShownValue(const Document& d, ParamRef p) {
    if (p.kind == ParamKind::Macro) return d.macros[static_cast<size_t>(p.index)].value;
    for (const MacroBinding& b : d.macroBindings)
        if (b.knob == p.index) return b.lo + d.macros[static_cast<size_t>(b.macro)].value * (b.hi - b.lo);
    return d.knobs[static_cast<size_t>(p.index)].value;
}

}  // namespace sqn
