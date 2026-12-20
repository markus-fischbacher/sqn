#include "sqn/ui_logic.h"

#include <algorithm>

#include "sqn/patches.h"

namespace sqn {

std::string diagnosticTitle(const Diagnostic& d, Lang lang) {
    const ErrorInfo& e = errorInfo(d.id);
    return lang == Lang::De ? e.titleDe : e.titleEn;
}

std::string diagnosticMessage(const Diagnostic& d, Lang lang) { return renderMessage(d.id, d.args, static_cast<char>(lang)); }

std::string helpPageFile(const Diagnostic& d) { return d.code + ".md"; }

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
// `**x**` -> x, `code` -> code, [text](link) -> text.
std::string plainInline(std::string_view in) {
    std::string out;
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '*' && i + 1 < in.size() && in[i + 1] == '*') { ++i; continue; }
        if (in[i] == '`') continue;
        if (in[i] == '[') {
            const size_t close = in.find("](", i);
            const size_t end = close == std::string_view::npos ? close : in.find(')', close);
            if (end != std::string_view::npos) {
                out += in.substr(i + 1, close - i - 1);
                i = end;
                continue;
            }
        }
        out += in[i];
    }
    return out;
}
}  // namespace

std::vector<HelpLine> parseHelpMarkdown(std::string_view md) {
    std::vector<HelpLine> out;
    bool code = false;
    size_t pos = 0;
    while (pos <= md.size()) {
        size_t nl = md.find('\n', pos);
        if (nl == std::string_view::npos) nl = md.size();
        std::string_view line = md.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.rfind("```", 0) == 0) { code = !code; continue; }
        HelpLine h;
        if (code) {
            h.kind = HelpLine::Kind::Code;
            h.text = std::string(line);
        } else if (line.rfind("<!--", 0) == 0 || line.find("](index.md)") != std::string_view::npos) {
            continue;
        } else if (line.rfind("#", 0) == 0) {
            size_t n = 0;
            while (n < line.size() && line[n] == '#') ++n;
            h.kind = HelpLine::Kind::Heading;
            h.level = n == 1 ? 1 : 2;
            h.text = plainInline(line.substr(n < line.size() && line[n] == ' ' ? n + 1 : n));
        } else {
            h.text = plainInline(line);
            if (h.text.empty() && (out.empty() || (out.back().kind == HelpLine::Kind::Body && out.back().text.empty()))) continue;
        }
        out.push_back(std::move(h));
        if (pos > md.size()) break;
    }
    while (!out.empty() && out.back().kind == HelpLine::Kind::Body && out.back().text.empty()) out.pop_back();
    return out;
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

Document initDocument() {
    PatchDef p;
    p.name = "Init";
    p.slots = {
        {Role::Amp, "min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * k3))"},
        {Role::Osc, "k1 * (sin(tau * ph) + k2 * sin(2 * tau * ph))", -1},
    };
    p.knobs[0] = 0.6f;   // k1 level
    p.knobs[1] = 0.3f;   // k2 second harmonic
    p.knobs[2] = 12.0f;  // k3 release speed (higher = shorter)
    return fromPatchDef(p);
}

const std::vector<BuiltinPreset>& builtinPresets() {
    static const std::vector<BuiltinPreset> list = [] {
        std::vector<BuiltinPreset> v;
        v.push_back({"init", "Init", "Init", initDocument()});
        v.push_back({"kick", "Kick", "Kick", fromPatchDef(kickPatch())});
        v.push_back({"bass", "Bass", "Bass", fromPatchDef(bassPatch())});
        v.push_back({"pad", "Pad", "Pad", fromPatchDef(padPatch())});
        return v;
    }();
    return list;
}

}  // namespace sqn
