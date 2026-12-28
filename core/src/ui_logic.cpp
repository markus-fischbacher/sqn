#include "sqn/ui_logic.h"

#include <algorithm>

#include "sqn/patch_file.h"
#include "sqn/reference_catalog.h"

namespace sqn {

std::string diagnosticTitle(const Diagnostic& d, Lang lang) {
    const ErrorInfo& e = errorInfo(d.id);
    return lang == Lang::De ? e.titleDe : e.titleEn;
}

std::string diagnosticMessage(const Diagnostic& d, Lang lang) { return renderMessage(d.id, d.args, static_cast<char>(lang)); }

std::string helpPageFile(const Diagnostic& d) { return d.code + ".md"; }

namespace {
// The identifier (letters, digits, underscore) around `pos`; a position just behind a word counts for that word.
std::string wordAt(std::string_view t, size_t pos) {
    auto isWord = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
    if (pos > t.size()) pos = t.size();
    size_t b = pos, e = pos;
    while (b > 0 && isWord(t[b - 1])) --b;
    while (e < t.size() && isWord(t[e])) ++e;
    return std::string(t.substr(b, e - b));
}
}  // namespace

std::string referenceTooltip(std::string_view formula, size_t pos, Lang lang) {
    const ReferenceInfo* r = findReference(wordAt(formula, pos).c_str());
    if (!r) return {};
    return std::string(r->sig) + ": " + (lang == Lang::De ? r->shortDe : r->shortEn);
}

std::string referencePageFile(std::string_view word) {
    const std::string w(word);
    const ReferenceInfo* r = findReference(w.c_str());
    return r ? std::string("reference/") + r->name + ".md" : std::string();
}

CharRange diagnosticRange(const std::string& text, const Diagnostic& d) {
    // Character index of a byte offset: count the bytes that are not UTF-8 continuation bytes.
    auto charIndex = [&](size_t byteEnd) {
        int n = 0;
        for (size_t i = 0; i < byteEnd && i < text.size(); ++i)
            if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) ++n;
        return n;
    };
    const int total = charIndex(text.size());
    if (total == 0) return {};
    const size_t pos = static_cast<size_t>(std::max(d.pos, 0));
    const size_t end = pos + static_cast<size_t>(std::max(d.length, 1));
    int first = charIndex(pos);
    int last = charIndex(end);  // exclusive
    first = std::min(first, total - 1);
    last = std::clamp(last, first + 1, total);
    return {first, last - first};
}

namespace {

// Calls fn(word) for every name in the slot formulas (bound constants filled in). Digits first, like "2k3", are a number
// followed by a word and are skipped whole.
template <typename Fn>
void forEachFormulaName(const Document& d, Fn fn, SlotId only = 0) {
    auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    for (const SlotDoc& s : d.slots) {
        if (only != 0 && s.id != only) continue;
        const std::string t = effectiveFormula(d, s);
        size_t i = 0;
        while (i < t.size()) {
            if (!letter(t[i]) && !digit(t[i])) { ++i; continue; }
            size_t j = i;
            while (j < t.size() && (letter(t[j]) || digit(t[j]))) ++j;
            if (letter(t[i])) fn(std::string_view(t).substr(i, j - i));
            i = j;
        }
    }
}

// The number of "k12" or "m3" (prefix + 1..count without a leading zero), or 0.
int numberedName(std::string_view w, char prefix, int count) {
    if (w.size() < 2 || w.size() > 3 || w[0] != prefix || w[1] == '0') return 0;
    int n = 0;
    for (size_t i = 1; i < w.size(); ++i) {
        if (w[i] < '0' || w[i] > '9') return 0;
        n = n * 10 + (w[i] - '0');
    }
    return n >= 1 && n <= count ? n : 0;
}

std::vector<int> ascending(const std::vector<bool>& used) {
    std::vector<int> out;
    for (size_t i = 0; i < used.size(); ++i)
        if (used[i]) out.push_back(static_cast<int>(i));
    return out;
}

}  // namespace

std::vector<int> usedKnobs(const Document& d) { return usedKnobs(d, 0); }

std::vector<int> usedKnobs(const Document& d, SlotId slot) {
    std::vector<bool> used(kNumKnobs, false);
    for (const ConstBinding& b : d.bindings)
        if (b.knob >= 0 && b.knob < kNumKnobs && d.slotIndex(b.slot) >= 0 && (slot == 0 || b.slot == slot)) used[static_cast<size_t>(b.knob)] = true;
    forEachFormulaName(d, [&](std::string_view w) {
        if (const int n = numberedName(w, 'k', kNumKnobs)) used[static_cast<size_t>(n - 1)] = true;
    }, slot);
    return ascending(used);
}

std::vector<int> usedMacros(const Document& d) {
    std::vector<bool> used(kNumMacros, false);
    forEachFormulaName(d, [&](std::string_view w) {
        if (const int n = numberedName(w, 'm', kNumMacros)) used[static_cast<size_t>(n - 1)] = true;
    });
    const std::vector<int> knobs = usedKnobs(d);
    for (const MacroBinding& b : d.macroBindings)
        if (b.macro >= 0 && b.macro < kNumMacros && std::find(knobs.begin(), knobs.end(), b.knob) != knobs.end())
            used[static_cast<size_t>(b.macro)] = true;
    for (const FxMacroBinding& b : d.fxMacroBindings)
        if (b.macro >= 0 && b.macro < kNumMacros) used[static_cast<size_t>(b.macro)] = true;
    if (const int m = d.resonanceMacro.macro; m >= 0 && m < kNumMacros) used[static_cast<size_t>(m)] = true;
    return ascending(used);
}

bool usesXyPad(const Document& d) {
    bool position = false, mix = false;
    forEachFormulaName(d, [&](std::string_view w) {
        position = position || w == "xy_x" || w == "xy_y";
        mix = mix || w == "xy";
    });
    return position || (d.xy.corners && mix);
}

namespace {
// presets/factory/*.sqnpatch embedded by CMake (core/CMakeLists.txt), menu order.
struct FactoryFile {
    const char* id;
    const char* bytes;
};
const FactoryFile kFactoryFiles[] = {
#include "factory_presets.inc"
};
const FactoryFile kTemplateFiles[] = {
#include "template_presets.inc"
};
}  // namespace

const std::vector<BuiltinTemplate>& builtinTemplates() {
    static const std::vector<BuiltinTemplate> list = [] {
        std::vector<BuiltinTemplate> v;
        for (const FactoryFile& f : kTemplateFiles) v.push_back({f.id, parsePatch(f.bytes).doc});  // checked by sqn_ui_logic_tests
        return v;
    }();
    return list;
}

const BuiltinTemplate* findTemplate(std::string_view id) {
    for (const BuiltinTemplate& t : builtinTemplates())
        if (id == t.id) return &t;
    return nullptr;
}

const std::vector<BuiltinPreset>& builtinPresets() {
    static const std::vector<BuiltinPreset> list = [] {
        std::vector<BuiltinPreset> v;
        for (const FactoryFile& f : kFactoryFiles) {
            const ParseResult pr = parsePatch(f.bytes);  // checked by sqn_ui_logic_tests: every file parses and compiles
            v.push_back({f.id, pr.doc.name, pr.doc.name, pr.doc, f.bytes});
        }
        return v;
    }();
    return list;
}

Document initDocument() { return builtinPresets().front().doc; }

}  // namespace sqn
