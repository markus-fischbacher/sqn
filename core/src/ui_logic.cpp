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

std::vector<int> usedKnobs(const Document& d) {
    std::vector<bool> used(kNumKnobs, false);
    for (const ConstBinding& b : d.bindings)
        if (b.knob >= 0 && b.knob < kNumKnobs && d.slotIndex(b.slot) >= 0) used[static_cast<size_t>(b.knob)] = true;
    for (const SlotDoc& s : d.slots) {
        const std::string t = effectiveFormula(d, s);
        size_t i = 0;
        while (i < t.size()) {
            const char c = t[i];
            const bool start = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
            const bool digit = c >= '0' && c <= '9';
            if (!start && !digit) { ++i; continue; }
            size_t j = i;
            while (j < t.size() && (((t[j] >= 'a' && t[j] <= 'z') || (t[j] >= 'A' && t[j] <= 'Z') || t[j] == '_') || (t[j] >= '0' && t[j] <= '9'))) ++j;
            // A word `k<n>`, n = 1..64 without a leading zero. (Digits first, like "2k3", are a number followed by a word: skipped whole.)
            if (start && t[i] == 'k' && j - i >= 2 && j - i <= 3 && t[i + 1] != '0') {
                int n = 0;
                bool ok = true;
                for (size_t m = i + 1; m < j; ++m) {
                    if (t[m] < '0' || t[m] > '9') { ok = false; break; }
                    n = n * 10 + (t[m] - '0');
                }
                if (ok && n >= 1 && n <= kNumKnobs) used[static_cast<size_t>(n - 1)] = true;
            }
            i = j;
        }
    }
    std::vector<int> out;
    for (int k = 0; k < kNumKnobs; ++k)
        if (used[static_cast<size_t>(k)]) out.push_back(k);
    return out;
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
