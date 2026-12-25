// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/changes.h"

#include <algorithm>

#include "sqn/number_knob.h"
#include "tools_internal.h"

namespace sqn::mcp {
namespace {

std::string cut(const std::string& s) {
    const std::string clean = cleanText(s, kMaxFormulaBytes, true);
    if (clean.size() <= kSummaryText) return jsonString(clean);
    size_t n = kSummaryText;
    while (n > 0 && (static_cast<unsigned char>(clean[n]) & 0xC0) == 0x80) --n;  // not inside a character
    return jsonString(clean.substr(0, n) + " ...(+" + std::to_string(clean.size() - n) + " bytes not shown)");
}
std::string num(double v) { return numberJson(v); }

struct Lists {
    std::string loudness, removed, added, changed;
    size_t bytes = 0, omitted = 0;
    // Loudness is never left out: it is short and there are only a few such settings.
    void put(std::string& list, const std::string& item, bool always = false) {
        if (!always && bytes + item.size() > kSummaryBytes) {
            ++omitted;
            return;
        }
        bytes += item.size();
        list += (list.empty() ? "" : ",") + item;
    }
    void change(const std::string& what, const std::string& from, const std::string& to) {
        put(changed, "{\"what\":" + cut(what) + ",\"from\":" + from + ",\"to\":" + to + "}");
    }
};

bool loudness(Setting s) {
    return s == Setting::MasterGainDb || s == Setting::PatchGainDb || s == Setting::Limiter || s == Setting::LimiterCeilingDb;
}

std::string slotName(const SlotDoc& s) { return "slot " + std::to_string(s.id) + " (" + roleName(s.role) + (s.name.empty() ? "" : ", " + s.name) + ")"; }
std::string slotJson(const SlotDoc& s) {
    return "{\"slot\":" + std::to_string(s.id) + ",\"role\":" + jsonString(roleName(s.role)) + ",\"name\":" + cut(s.name) + ",\"formula\":" + cut(s.formula) + "}";
}

void params(Lists& l, const std::string& title, const ParamDoc& a, const ParamDoc& b) {
    if (a.name != b.name) l.change(title + " name", cut(a.name), cut(b.name));
    if (a.value != b.value) l.change(title, num(a.value), num(b.value));
    if (a.def != b.def) l.change(title + " default", num(a.def), num(b.def));
    if (a.min != b.min || a.max != b.max)
        l.change(title + " range", "[" + num(a.min) + "," + num(a.max) + "]", "[" + num(b.min) + "," + num(b.max) + "]");
}

std::string inputText(const NodeInputDoc& in) {
    return jsonString(in.ref == 0 ? std::string("none") : (in.morph ? "morph " : "slot ") + std::to_string(in.ref));
}

template <typename T, typename Text>
void listed(Lists& l, const std::string& what, const std::vector<T>& a, const std::vector<T>& b, const Text& text) {
    for (const T& x : a)
        if (std::find(b.begin(), b.end(), x) == b.end()) l.put(l.removed, "{\"what\":" + cut(what + " " + text(x)) + "}");
    for (const T& x : b)
        if (std::find(a.begin(), a.end(), x) == a.end()) l.put(l.added, "{\"what\":" + cut(what + " " + text(x)) + "}");
}

}  // namespace

std::string changeMembers(const Document& a, const Document& b) {
    Lists l;
    for (int i = 0; i < kSettingCount; ++i) {
        const auto s = static_cast<Setting>(i);
        if (a.setting(s) == b.setting(s)) continue;
        const std::string name = settingInfo(s).name;
        if (loudness(s))
            l.put(l.loudness, "{\"what\":" + jsonString(name) + ",\"from\":" + num(a.setting(s)) + ",\"to\":" + num(b.setting(s)) + "}", true);
        else
            l.change(name, num(a.setting(s)), num(b.setting(s)));
    }
    for (const SlotDoc& s : a.slots)
        if (b.slotIndex(s.id) < 0) l.put(l.removed, slotJson(s));
    for (size_t j = 0; j < b.slots.size(); ++j) {
        const SlotDoc& now = b.slots[j];
        const int i = a.slotIndex(now.id);
        if (i < 0) {
            l.put(l.added, slotJson(now));
            continue;
        }
        const SlotDoc& was = a.slots[static_cast<size_t>(i)];
        const std::string t = slotName(now);
        if (static_cast<size_t>(i) != j) l.change(t + " position", std::to_string(i + 1), std::to_string(j + 1));
        if (was.formula != now.formula) l.change(t + " formula", cut(was.formula), cut(now.formula));
        if (was.role != now.role) l.change(t + " role", jsonString(roleName(was.role)), jsonString(roleName(now.role)));
        if (was.name != now.name) l.change(t + " name", cut(was.name), cut(now.name));
        if (was.bypass != now.bypass) l.change(t + " bypass", was.bypass ? "true" : "false", now.bypass ? "true" : "false");
        if (was.oversample != now.oversample) l.change(t + " oversample", std::to_string(was.oversample), std::to_string(now.oversample));
        if (was.adaa != now.adaa) l.change(t + " adaa", was.adaa ? "true" : "false", now.adaa ? "true" : "false");
        if (was.pitchSource != now.pitchSource) l.change(t + " pitch source", std::to_string(was.pitchSource), std::to_string(now.pitchSource));
    }
    for (size_t k = 0; k < b.knobs.size(); ++k) params(l, "knob k" + std::to_string(k + 1), a.knobs[k], b.knobs[k]);
    // A knob a formula reads from now on is named in full: one with the default settings differs in nothing else.
    const auto readBefore = formulaKnobs(a), readAfter = formulaKnobs(b);
    for (size_t k = 0; k < b.knobs.size(); ++k) {
        if (readBefore[k] || !readAfter[k]) continue;
        const ParamDoc& p = b.knobs[k];
        l.put(l.added, "{\"what\":" + cut("knob k" + std::to_string(k + 1) + " in a formula") + ",\"value\":" + num(p.value) + ",\"range\":[" + num(p.min) +
                           "," + num(p.max) + "],\"name\":" + cut(p.name) + "}");
    }
    for (size_t m = 0; m < b.macros.size(); ++m) params(l, "macro m" + std::to_string(m + 1), a.macros[m], b.macros[m]);
    listed(l, "macro binding", a.macroBindings, b.macroBindings, [](const MacroBinding& m) {
        return "k" + std::to_string(m.knob + 1) + " to m" + std::to_string(m.macro + 1) + " " + numberJson(m.lo) + ".." + numberJson(m.hi);
    });
    listed(l, "effect binding", a.fxMacroBindings, b.fxMacroBindings, [](const FxMacroBinding& m) {
        return std::string(settingInfo(settingOf(static_cast<Fx>(m.fx))).name) + " to m" + std::to_string(m.macro + 1) + " " + numberJson(m.lo) + ".." +
               numberJson(m.hi);
    });
    const auto resonance = [](const Document& d) {  // at most one, listed like the others
        return d.resonanceMacro.macro < 0 ? std::vector<MacroBind>{} : std::vector<MacroBind>{d.resonanceMacro};
    };
    listed(l, "resonance binding", resonance(a), resonance(b), [](const MacroBind& m) {
        return "filter_resonance to m" + std::to_string(m.macro + 1) + " " + numberJson(m.lo) + ".." + numberJson(m.hi);
    });
    listed(l, "constant binding", a.bindings, b.bindings, [](const ConstBinding& c) {
        return "slot " + std::to_string(c.slot) + " number " + std::to_string(c.ordinal + 1) + " to k" + std::to_string(c.knob + 1);
    });
    for (size_t n = 0; n < b.morphs.size(); ++n) {
        const MorphDoc &was = a.morphs[n], &now = b.morphs[n];
        const std::string t = "morph " + std::to_string(n + 1);
        if (was.present != now.present) l.change(t, was.present ? "true" : "false", now.present ? "true" : "false");
        if (was.a != now.a) l.change(t + " input a", inputText(was.a), inputText(now.a));
        if (was.b != now.b) l.change(t + " input b", inputText(was.b), inputText(now.b));
        if (was.method != now.method) l.change(t + " method", std::to_string(static_cast<int>(was.method)), std::to_string(static_cast<int>(now.method)));
        if (was.mix != now.mix) l.change(t + " mix", std::to_string(static_cast<int>(was.mix)), std::to_string(static_cast<int>(now.mix)));
        if (was.control != now.control) l.change(t + " control", cut(was.control), cut(now.control));
        params(l, t + " position", was.pos, now.pos);
    }
    for (size_t c = 0; c < 4; ++c)
        if (a.xy.corner[c] != b.xy.corner[c]) l.change("xy corner " + std::to_string(c + 1), inputText(a.xy.corner[c]), inputText(b.xy.corner[c]));
    if (a.xy.mix != b.xy.mix) l.change("xy mix", std::to_string(static_cast<int>(a.xy.mix)), std::to_string(static_cast<int>(b.xy.mix)));
    params(l, "xy x", a.xy.x, b.xy.x);
    params(l, "xy y", a.xy.y, b.xy.y);
    if (a.name != b.name) l.change("patch name", cut(a.name), cut(b.name));
    if (a.meta.author != b.meta.author) l.change("author", cut(a.meta.author), cut(b.meta.author));
    if (a.meta.description != b.meta.description) l.change("description", cut(a.meta.description), cut(b.meta.description));
    if (a.meta.licence != b.meta.licence) l.change("licence", cut(a.meta.licence), cut(b.meta.licence));
    if (a.meta.tags != b.meta.tags) {
        const auto join = [](const std::vector<std::string>& tags) {
            std::string s;
            for (const std::string& t : tags) s += (s.empty() ? "" : ", ") + t;
            return s;
        };
        l.change("tags", cut(join(a.meta.tags)), cut(join(b.meta.tags)));
    }
    if (!(a.blocks == b.blocks)) l.put(l.changed, "{\"what\":\"block copies the formulas call\"}");
    if (l.loudness.empty() && l.removed.empty() && l.added.empty() && l.changed.empty())
        l.put(l.changed, a == b ? "{\"what\":\"nothing\"}" : "{\"what\":\"only parts without a sound (canvas, dice locks)\"}", true);
    return "\"loudness\":[" + l.loudness + "],\"removed\":[" + l.removed + "],\"added\":[" + l.added + "],\"changed\":[" + l.changed +
           "],\"omitted\":" + std::to_string(l.omitted);
}

}  // namespace sqn::mcp
