#include "sqn/patch_file.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#include "dice_patch.h"

namespace sqn {

namespace {

using json::Value;
using Type = Value::Type;

constexpr int64_t kMaxId = 1000000000;  // ids stay far from uint32 overflow
constexpr int64_t kMaxOrdinal = kMaxId + kDanglingOrdinal;  // dangling bindings sit at kDanglingOrdinal + id

const char* roleKey(Role r) {
    switch (r) {
        case Role::Osc: return "osc";
        case Role::Pitch: return "pitch";
        case Role::Amp: return "amp";
        case Role::Filter: return "filter";
        case Role::Shaper: return "shaper";
        case Role::Gate: return "gate";
        case Role::NoteIndex: return "note_index";
    }
    return "osc";
}
bool roleFromKey(std::string_view s, Role& out) {
    for (Role r : {Role::Osc, Role::Pitch, Role::Amp, Role::Filter, Role::Shaper, Role::Gate, Role::NoteIndex})
        if (s == roleKey(r)) return out = r, true;
    return false;
}

// ---------------------------------------------------------------- writer

void indent(std::string& o, int n) { o.append(static_cast<size_t>(n) * 2, ' '); }
void key(std::string& o, const char* k) {
    json::writeString(o, k);
    o += ": ";
}
void textField(std::string& o, int ind, const char* k, const std::string& v, bool last = false) {
    indent(o, ind);
    key(o, k);
    json::writeString(o, v);
    o += last ? "\n" : ",\n";
}

void writeParams(std::string& o, const char* name, const char* prefix, const ParamDoc* p, size_t n, bool macro_) {
    indent(o, 1);
    key(o, name);
    std::vector<size_t> used;
    for (size_t i = 0; i < n; ++i)
        if (p[i].value != 0.0f || std::signbit(p[i].value) || p[i].def != 0.0f || std::signbit(p[i].def) || !p[i].name.empty() || p[i].min != 0.0f || p[i].max != 1.0f)
            used.push_back(i);
    if (used.empty()) {
        o += "{}";
        return;
    }
    o += "{\n";
    for (size_t j = 0; j < used.size(); ++j) {
        const ParamDoc& d = p[used[j]];
        indent(o, 2);
        json::writeString(o, prefix + std::to_string(used[j] + 1));
        o += ": {\"value\": ";
        json::writeFloat(o, d.value);
        o += ", \"default\": ";
        json::writeFloat(o, d.def);
        if (macro_ ? false : (d.min != 0.0f || d.max != 1.0f)) {
            o += ", \"min\": ";
            json::writeFloat(o, d.min);
            o += ", \"max\": ";
            json::writeFloat(o, d.max);
        }
        if (!d.name.empty()) {
            o += ", \"name\": ";
            json::writeString(o, d.name);
        }
        o += j + 1 < used.size() ? "},\n" : "}\n";
    }
    indent(o, 1);
    o += "}";
}

// Nodes (format 2). A source is {"slot": id} or {"morph": n}.
void writeSource(std::string& o, const NodeInputDoc& in) {
    o += in.morph ? "{\"morph\": " : "{\"slot\": ";
    o += std::to_string(in.ref) + "}";
}
const char* mixKey(MixKind m) { return m == MixKind::Linear ? "linear" : m == MixKind::EqualPower ? "equal_power" : "auto"; }
// A regler object like a macro's; written whole when anything differs from the default (value, default, name).
bool reglerUsed(const ParamDoc& p, float standard) { return p.value != standard || p.def != standard || !p.name.empty(); }
void writeRegler(std::string& o, const ParamDoc& d) {
    o += "{\"value\": ";
    json::writeFloat(o, d.value);
    o += ", \"default\": ";
    json::writeFloat(o, d.def);
    if (!d.name.empty()) {
        o += ", \"name\": ";
        json::writeString(o, d.name);
    }
    o += "}";
}

// ---------------------------------------------------------------- reader

struct Loader {
    bool fxBindings = true;  // the file is format 3 or newer: a macro binding may name an effect control ("setting")
    bool resonanceBinding = true;  // the file is format 5 or newer: a macro binding may name "filter_resonance"
    bool nodes = true;  // the file is format 2 or newer: "morphs" and "xy" are known (in a format 1 file they are unknown fields)
    std::vector<Diagnostic> warnings;
    Diagnostic err;
    bool failed = false;

    bool fail(ErrorId id, std::vector<std::string> args = {}) {
        for (std::string& a : args)
            if (a.size() > 64) a.resize(64);
        if (!failed) err = makeDiagnostic(id, 0, 1, std::move(args));
        failed = true;
        return false;
    }
    void warn(const std::string& path) {
        if (warnings.size() < 100) warnings.push_back(makeDiagnostic(ErrorId::FUnknownField, 0, 1, {path.substr(0, 64)}));
    }

    bool needType(const Value* v, Type t, const std::string& path) {
        if (v && v->type == t) return true;
        return fail(ErrorId::FWrongType, {path});
    }
    bool getString(const Value* v, const std::string& path, std::string& out) {
        if (!needType(v, Type::String, path)) return false;
        out = v->text;
        return true;
    }
    bool getBool(const Value* v, const std::string& path, bool& out) {
        if (!needType(v, Type::Bool, path)) return false;
        out = v->boolean;
        return true;
    }
    bool getInt(const Value* v, const std::string& path, int64_t lo, int64_t hi, int64_t& out) {
        if (!needType(v, Type::Number, path)) return false;
        const double d = v->asDouble();
        if (!v->isInteger() || d < static_cast<double>(lo) || d > static_cast<double>(hi)) return fail(ErrorId::FBadValue, {path});
        out = static_cast<int64_t>(d);
        return true;
    }
    bool getDouble(const Value* v, const std::string& path, double lo, double hi, double& out) {
        if (!needType(v, Type::Number, path)) return false;
        out = v->asDouble();
        if (out < lo || out > hi) return fail(ErrorId::FBadValue, {path});
        return true;
    }
    bool getFloat(const Value* v, const std::string& path, double lo, double hi, float& out) {
        if (!needType(v, Type::Number, path)) return false;
        out = v->asFloat();  // from the text, so a float written by us reads back bit-identically
        if (!std::isfinite(out) || out < lo || out > hi) return fail(ErrorId::FBadValue, {path});
        return true;
    }
    // Reports members that are not in `known`.
    void unknown(const Value& obj, const std::string& path, std::initializer_list<const char*> known) {
        for (const auto& m : obj.members) {
            bool ok = false;
            for (const char* k : known) ok = ok || m.first == k;
            if (!ok) warn(path.empty() ? m.first : path + "." + m.first);
        }
    }
    // "k12" with prefix 'k' and n = 64 -> 11. -1 if the key is not of that form.
    static int poolIndex(const std::string& k, char prefix, int n) {
        if (k.size() < 2 || k.size() > 3 || k[0] != prefix || k[1] == '0') return -1;
        int v = 0;
        for (size_t i = 1; i < k.size(); ++i) {
            if (k[i] < '0' || k[i] > '9') return -1;
            v = v * 10 + (k[i] - '0');
        }
        return v >= 1 && v <= n ? v - 1 : -1;
    }

    bool params(const Value* v, const std::string& path, char prefix, ParamDoc* out, int n, double lo, double hi) {
        if (!v) return true;
        if (!needType(v, Type::Object, path)) return false;
        for (const auto& m : v->members) {
            const std::string p = path + "." + m.first;
            const int idx = poolIndex(m.first, prefix, n);
            if (idx < 0) return fail(ErrorId::FBadValue, {p});
            const Value& e = m.second;
            if (!needType(&e, Type::Object, p)) return false;
            ParamDoc& d = out[idx];
            if (prefix == 'k') {  // macros have the fixed range 0..1
                if (const Value* x = e.find("min"); x && !getFloat(x, p + ".min", lo, hi, d.min)) return false;
                if (const Value* x = e.find("max"); x && !getFloat(x, p + ".max", lo, hi, d.max)) return false;
            }
            const Value* val = e.find("value");
            const Value* def = e.find("default");
            if (val && !getFloat(val, p + ".value", lo, hi, d.value)) return false;
            if (def && !getFloat(def, p + ".default", lo, hi, d.def)) return false;
            if (prefix == 'k' && !e.find("min") && !e.find("max")) {  // hand-written or older file: pick a round range that fits
                const ParamDoc rv = rangeFor(d.value), rd = rangeFor(def ? d.def : d.value);
                d.min = std::min(rv.min, rd.min);
                d.max = std::max(rv.max, rd.max);
            }
            if (!def) d.def = d.value;  // hand-written files: a missing one of the two takes the other
            if (!val && def) d.value = d.def;
            if (const Value* nm = e.find("name"); nm && !getString(nm, p + ".name", d.name)) return false;
            unknown(e, p, prefix == 'k' ? std::initializer_list<const char*>{"value", "default", "name", "min", "max"} : std::initializer_list<const char*>{"value", "default", "name"});
        }
        return true;
    }

    bool source(const Value* v, const std::string& path, NodeInputDoc& out) {
        if (!v) return fail(ErrorId::FMissingField, {path});
        if (!needType(v, Type::Object, path)) return false;
        const Value* sl = v->find("slot");
        const Value* mo = v->find("morph");
        if ((sl != nullptr) == (mo != nullptr) || v->members.size() != 1) return fail(ErrorId::FBadValue, {path});
        int64_t n = 0;
        if (sl) {
            if (!getInt(sl, path + ".slot", 1, kMaxId, n)) return false;
        } else if (!getInt(mo, path + ".morph", 1, kNumMorphs, n)) {
            return false;
        }
        out.morph = mo != nullptr;
        out.ref = static_cast<uint32_t>(n);
        return true;
    }
    bool regler(const Value* v, const std::string& path, ParamDoc& d, float standard) {
        if (!needType(v, Type::Object, path)) return false;
        d.value = d.def = standard;
        const Value* val = v->find("value");
        const Value* def = v->find("default");
        if (val && !getFloat(val, path + ".value", 0.0, 1.0, d.value)) return false;
        if (def && !getFloat(def, path + ".default", 0.0, 1.0, d.def)) return false;
        if (!def) d.def = val ? d.value : standard;
        if (!val && def) d.value = d.def;
        if (const Value* nm = v->find("name"); nm && !getString(nm, path + ".name", d.name)) return false;
        unknown(*v, path, {"value", "default", "name"});
        return true;
    }
    bool mix(const Value* v, const std::string& path, MixKind& out) {
        if (!v) return true;
        std::string t;
        if (!getString(v, path, t)) return false;
        if (t == "auto") out = MixKind::Auto;
        else if (t == "linear") out = MixKind::Linear;
        else if (t == "equal_power") out = MixKind::EqualPower;
        else return fail(ErrorId::FBadValue, {path});
        return true;
    }
    bool morphs(const Value* v, Document& d) {
        if (!v) return true;
        if (!nodes) return warn("morphs"), true;
        if (!needType(v, Type::Object, "morphs")) return false;
        for (const auto& m : v->members) {
            const std::string p = "morphs." + m.first;
            const int idx = m.first.size() == 6 && m.first.compare(0, 5, "morph") == 0 ? m.first[5] - '1' : -1;
            if (idx < 0 || idx >= kNumMorphs) return fail(ErrorId::FBadValue, {p});
            const Value& e = m.second;
            if (!needType(&e, Type::Object, p)) return false;
            MorphDoc& o = d.morphs[static_cast<size_t>(idx)];
            o.present = true;
            if (!source(e.find("a"), p + ".a", o.a) || !source(e.find("b"), p + ".b", o.b)) return false;
            if (const Value* x = e.find("method")) {
                std::string t;
                if (!getString(x, p + ".method", t)) return false;
                if (t == "crossfade") o.method = NodeMethod::Crossfade;
                else if (t == "params") o.method = NodeMethod::Params;
                else return fail(ErrorId::FBadValue, {p + ".method"});
            }
            if (!mix(e.find("mix"), p + ".mix", o.mix)) return false;
            if (const Value* x = e.find("pos"); x && !regler(x, p + ".pos", o.pos, 0.0f)) return false;
            if (const Value* x = e.find("control")) {
                if (!getString(x, p + ".control", o.control)) return false;
                if (o.control.size() > static_cast<size_t>(kMaxMorphControlChars) * 4) return fail(ErrorId::FBadValue, {p + ".control"});
            }
            if (o.method == NodeMethod::Params) o.mix = MixKind::Auto;
            unknown(e, p, {"a", "b", "method", "mix", "pos", "control"});
        }
        return true;
    }
    bool xy(const Value* v, Document& d) {
        if (!v) return true;
        if (!nodes) return warn("xy"), true;
        if (!needType(v, Type::Object, "xy")) return false;
        XyDoc& o = d.xy;
        if (const Value* x = v->find("x"); x && !regler(x, "xy.x", o.x, 0.5f)) return false;
        if (const Value* x = v->find("y"); x && !regler(x, "xy.y", o.y, 0.5f)) return false;
        int have = 0;
        const char* const names[4] = {"a", "b", "c", "d"};
        for (int i = 0; i < 4; ++i)
            if (const Value* x = v->find(names[i])) {
                ++have;
                if (!source(x, std::string("xy.") + names[i], o.corner[static_cast<size_t>(i)])) return false;
            }
        if (have != 0 && have != 4) return fail(ErrorId::FBadValue, {"xy"});  // all four corners or none
        o.corners = have == 4;
        if (!mix(v->find("mix"), "xy.mix", o.mix)) return false;
        unknown(*v, "xy", {"x", "y", "a", "b", "c", "d", "mix"});
        return true;
    }

    bool meta(const Value* v, PatchMeta& out) {
        if (!v) return true;
        if (!needType(v, Type::Object, "meta")) return false;
        if (const Value* x = v->find("author"); x && !getString(x, "meta.author", out.author)) return false;
        if (const Value* x = v->find("description"); x && !getString(x, "meta.description", out.description)) return false;
        if (const Value* x = v->find("licence"); x && !getString(x, "meta.licence", out.licence)) return false;
        if (const Value* t = v->find("tags")) {
            if (!needType(t, Type::Array, "meta.tags")) return false;
            if (t->items.size() > static_cast<size_t>(kMaxTags)) return fail(ErrorId::FBadValue, {"meta.tags"});
            for (size_t i = 0; i < t->items.size(); ++i) {
                out.tags.emplace_back();
                if (!getString(&t->items[i], "meta.tags[" + std::to_string(i) + "]", out.tags.back())) return false;
            }
        }
        unknown(*v, "meta", {"author", "description", "licence", "tags"});
        return true;
    }

    bool settings(const Value* v, Document& d) {
        if (!v) return true;
        if (!needType(v, Type::Object, "settings")) return false;
        for (const auto& m : v->members) {
            int idx = -1;
            for (int i = 0; i < kSettingCount; ++i)
                if (m.first == settingInfo(static_cast<Setting>(i)).name) idx = i;
            if (idx < 0) {
                warn("settings." + m.first);
                continue;
            }
            const SettingInfo& si = settingInfo(static_cast<Setting>(idx));
            const std::string p = "settings." + m.first;
            double x = 0;
            if (!getDouble(&m.second, p, si.min, si.max, x)) return false;
            if (si.integer && x != std::floor(x)) return fail(ErrorId::FBadValue, {p});
            d.settings[static_cast<size_t>(idx)] = x;
        }
        return true;
    }

    bool slots(const Value* v, Document& d) {
        if (!needType(v, Type::Array, "slots")) return false;
        if (v->items.size() > static_cast<size_t>(kNumSlots)) {
            failed = true;
            err = makeDiagnostic(ErrorId::CmdSlotLimit, 0, 1, {std::to_string(kNumSlots)});
            return false;
        }
        for (size_t i = 0; i < v->items.size(); ++i) {
            const std::string p = "slots[" + std::to_string(i) + "]";
            const Value& e = v->items[i];
            if (!needType(&e, Type::Object, p)) return false;
            SlotDoc s;
            int64_t n = 0;
            const Value* id = e.find("id");
            const Value* role = e.find("role");
            const Value* formula = e.find("formula");
            if (!id) return fail(ErrorId::FMissingField, {p + ".id"});
            if (!role) return fail(ErrorId::FMissingField, {p + ".role"});
            if (!formula) return fail(ErrorId::FMissingField, {p + ".formula"});
            if (!getInt(id, p + ".id", 1, kMaxId, n)) return false;
            s.id = static_cast<SlotId>(n);
            std::string r;
            if (!getString(role, p + ".role", r)) return false;
            if (!roleFromKey(r, s.role)) return fail(ErrorId::FBadValue, {p + ".role"});
            if (!getString(formula, p + ".formula", s.formula)) return false;
            if (const Value* x = e.find("name"); x && !getString(x, p + ".name", s.name)) return false;
            if (const Value* x = e.find("pitchSource")) {
                if (!getInt(x, p + ".pitchSource", 0, kMaxId, n)) return false;
                s.pitchSource = static_cast<SlotId>(n);
            }
            if (const Value* x = e.find("oversample")) {
                if (!getInt(x, p + ".oversample", 0, 8, n)) return false;
                if (n != 0 && n != 1 && n != 2 && n != 4 && n != 8) return fail(ErrorId::FBadValue, {p + ".oversample"});
                s.oversample = static_cast<int>(n);
            }
            if (const Value* x = e.find("adaa"); x && !getBool(x, p + ".adaa", s.adaa)) return false;
            if (const Value* x = e.find("bypass"); x && !getBool(x, p + ".bypass", s.bypass)) return false;
            unknown(e, p, {"id", "role", "name", "formula", "pitchSource", "oversample", "adaa", "bypass"});
            d.slots.push_back(std::move(s));
        }
        return true;
    }

    // "macroBindings": [{"knob": "k3", "macro": "m1", "min": 0, "max": 1}] (format 2): the knob reads min + m * (max - min).
    bool macroBindings(const Value* v, Document& d) {
        if (!v) return true;
        if (!nodes) return warn("macroBindings"), true;
        if (!needType(v, Type::Array, "macroBindings")) return false;
        if (v->items.size() > static_cast<size_t>(kNumKnobs + kFxCount + 1)) return fail(ErrorId::FBadValue, {"macroBindings"});
        for (size_t i = 0; i < v->items.size(); ++i) {
            const std::string p = "macroBindings[" + std::to_string(i) + "]";
            const Value& e = v->items[i];
            if (!needType(&e, Type::Object, p)) return false;
            if (e.find("setting")) {  // an effect control (format 3): {"setting": "delay_lowcut_hz", "macro": "m1", "min": 20, "max": 1000}
                if (!fxBindings) return fail(ErrorId::FBadValue, {p + ".setting"});
                for (const char* f : {"macro", "min", "max"})
                    if (!e.find(f)) return fail(ErrorId::FMissingField, {p + "." + f});
                if (e.find("knob")) return fail(ErrorId::FBadValue, {p + ".knob"});  // a binding drives a knob or a setting, not both
                std::string sn, m;
                if (!getString(e.find("setting"), p + ".setting", sn) || !getString(e.find("macro"), p + ".macro", m)) return false;
                if (sn == settingInfo(Setting::FilterResonance).name) {
                    const int macro = poolIndex(m, 'm', kNumMacros);
                    if (!resonanceBinding || d.resonanceMacro.macro >= 0) return fail(ErrorId::FBadValue, {p + ".setting"});
                    if (macro < 0) return fail(ErrorId::FBadValue, {p + ".macro"});
                    double lo = 0, hi = 0;
                    if (!getDouble(e.find("min"), p + ".min", 0, 1, lo) || !getDouble(e.find("max"), p + ".max", 0, 1, hi)) return false;
                    d.resonanceMacro = {macro, static_cast<float>(lo), static_cast<float>(hi)};
                    unknown(e, p, {"setting", "macro", "min", "max"});
                    continue;
                }
                int fx = -1;
                for (int i = 0; i < kFxCount; ++i)
                    if (sn == fxInfo(static_cast<Fx>(i)).name) fx = i;
                if (fx < 0) return fail(ErrorId::FBadValue, {p + ".setting"});
                FxMacroBinding b;
                b.fx = fx;
                b.macro = poolIndex(m, 'm', kNumMacros);
                if (b.macro < 0) return fail(ErrorId::FBadValue, {p + ".macro"});
                const FxInfo& fi = fxInfo(static_cast<Fx>(fx));
                double lo = 0, hi = 0;
                if (!getDouble(e.find("min"), p + ".min", fi.min, fi.max, lo) || !getDouble(e.find("max"), p + ".max", fi.min, fi.max, hi)) return false;
                b.lo = static_cast<float>(lo);
                b.hi = static_cast<float>(hi);
                unknown(e, p, {"setting", "macro", "min", "max"});
                for (const FxMacroBinding& o : d.fxMacroBindings)
                    if (o.fx == fx) return fail(ErrorId::FBadValue, {p + ".setting"});  // at most one per control
                d.fxMacroBindings.push_back(b);
                continue;
            }
            for (const char* f : {"knob", "macro", "min", "max"})
                if (!e.find(f)) return fail(ErrorId::FMissingField, {p + "." + f});
            MacroBinding b;
            std::string k, m;
            if (!getString(e.find("knob"), p + ".knob", k) || !getString(e.find("macro"), p + ".macro", m)) return false;
            b.knob = poolIndex(k, 'k', kNumKnobs);
            b.macro = poolIndex(m, 'm', kNumMacros);
            if (b.knob < 0) return fail(ErrorId::FBadValue, {p + ".knob"});
            if (b.macro < 0) return fail(ErrorId::FBadValue, {p + ".macro"});
            double lo = 0, hi = 0;
            if (!getDouble(e.find("min"), p + ".min", -kMaxKnobAbs, kMaxKnobAbs, lo) || !getDouble(e.find("max"), p + ".max", -kMaxKnobAbs, kMaxKnobAbs, hi)) return false;
            b.lo = static_cast<float>(lo);
            b.hi = static_cast<float>(hi);
            unknown(e, p, {"knob", "macro", "min", "max"});
            for (const MacroBinding& o : d.macroBindings)
                if (o.knob == b.knob) return fail(ErrorId::FBadValue, {p + ".knob"});  // at most one per knob
            d.macroBindings.push_back(b);
        }
        // The order in a file means nothing; the document keeps both lists sorted.
        std::sort(d.macroBindings.begin(), d.macroBindings.end(), [](const auto& a, const auto& b) { return a.knob < b.knob; });
        std::sort(d.fxMacroBindings.begin(), d.fxMacroBindings.end(), [](const auto& a, const auto& b) { return a.fx < b.fx; });
        return true;
    }

    // "layout": {"slot3": [x, y], "morph1": [x, y], "xy": [x, y], "m2": [x, y], "out": [x, y]}: node positions of the canvas (any format
    // version: an optional field that does not change the sound). Slot keys name a slot id that must exist.
    bool layout(const Value* v, Document& d) {
        if (!v) return true;
        if (!needType(v, Type::Object, "layout")) return false;
        if (v->members.size() > 64) return fail(ErrorId::FBadValue, {"layout"});
        for (const auto& m : v->members) {
            const std::string p = "layout." + m.first;
            const std::string& k = m.first;
            auto number = [&](const char* prefix, uint32_t lo, uint32_t hi, uint32_t& out) {
                const size_t n = std::char_traits<char>::length(prefix);
                if (k.size() <= n || k.compare(0, n, prefix) != 0 || k.size() > n + 10) return false;
                uint64_t x = 0;
                for (size_t i = n; i < k.size(); ++i) {
                    if (k[i] < '0' || k[i] > '9' || (i == n && k[i] == '0')) return false;
                    x = x * 10 + static_cast<uint64_t>(k[i] - '0');
                }
                if (x < lo || x > hi) return false;
                out = static_cast<uint32_t>(x);
                return true;
            };
            CanvasKind kind = CanvasKind::Slot;
            uint32_t id = 0;
            if (k == "xy") kind = CanvasKind::Xy, id = 1;
            else if (k == "out") kind = CanvasKind::Output, id = 1;
            else if (number("slot", 1, 1000000000u, id)) kind = CanvasKind::Slot;
            else if (number("morph", 1, kNumMorphs, id)) kind = CanvasKind::Morph;
            else if (number("m", 1, kNumMacros, id)) kind = CanvasKind::Macro;
            else return fail(ErrorId::FBadValue, {p});
            if (kind == CanvasKind::Slot && d.slotIndex(id) < 0) return fail(ErrorId::FBadValue, {p});
            const Value& e = m.second;
            if (!needType(&e, Type::Array, p) || e.items.size() != 2) return fail(ErrorId::FWrongType, {p});
            float x = 0, y = 0;
            if (!getFloat(&e.items[0], p + "[0]", -kMaxCanvasCoord, kMaxCanvasCoord, x) || !getFloat(&e.items[1], p + "[1]", -kMaxCanvasCoord, kMaxCanvasCoord, y)) return false;
            d.setCanvasPos(kind, id, x, y);
        }
        return true;
    }

    bool blocks_ = true;  // the file is format 4 or newer
    // "blocks": {"heartbeat": {"version": 1, "params": [..], "formula": "..", "maxFrequencyHz": 400, "roles": [..]}} (format 4).
    // Shape and sizes only: a copy whose formula is no good is an error of the slot that calls it (SQN-P043), not of the file.
    bool blockCopies(const Value* v, Document& d) {
        if (!v) return true;
        if (!blocks_) return warn("blocks"), true;
        if (!needType(v, Type::Object, "blocks")) return false;
        if (v->members.size() > static_cast<size_t>(kMaxBlocksPerPatch)) return fail(ErrorId::FBadValue, {"blocks"});
        for (const auto& m : v->members) {
            const std::string p = "blocks." + m.first;
            const Value& e = m.second;
            if (!needType(&e, Type::Object, p)) return false;
            for (const char* f : {"version", "params", "formula", "maxFrequencyHz"})
                if (!e.find(f)) return fail(ErrorId::FMissingField, {p + "." + f});
            BlockCopy b;
            b.id = m.first;
            int64_t n = 0;
            if (!getInt(e.find("version"), p + ".version", 1, kMaxBlockVersion, n)) return false;
            b.version = static_cast<int>(n);
            const Value* params = e.find("params");
            if (!needType(params, Type::Array, p + ".params")) return false;
            if (params->items.size() > static_cast<size_t>(kMaxBlockParams)) return fail(ErrorId::FBadValue, {p + ".params"});
            for (const Value& x : params->items) {
                b.params.emplace_back();
                if (!getString(&x, p + ".params", b.params.back())) return false;
            }
            if (!getString(e.find("formula"), p + ".formula", b.formula)) return false;
            if (!getDouble(e.find("maxFrequencyHz"), p + ".maxFrequencyHz", 0.0, kMaxBlockFrequencyHz, b.maxFrequencyHz)) return false;
            if (const Value* roles = e.find("roles")) {  // absent: every role the language allows
                if (!needType(roles, Type::Array, p + ".roles")) return false;
                b.roles = 0;
                for (const Value& x : roles->items) {
                    Role r{};
                    if (!needType(&x, Type::String, p + ".roles")) return false;
                    if (!roleFromKey(x.text, r)) return fail(ErrorId::FBadValue, {p + ".roles"});
                    b.roles = static_cast<uint8_t>(b.roles | (1u << static_cast<int>(r)));
                }
                if (!b.roles) return fail(ErrorId::FBadValue, {p + ".roles"});
            }
            unknown(e, p, {"version", "params", "formula", "maxFrequencyHz", "roles"});
            d.blocks.push_back(std::move(b));
        }
        std::sort(d.blocks.begin(), d.blocks.end(), [](const BlockCopy& a, const BlockCopy& b) { return a.id < b.id; });
        // Copies no formula calls are dropped here as they are on saving (`d.slots` is read already): otherwise a loaded
        // document would differ from what it saves.
        std::vector<BlockCopy> used;
        for (const BlockCopy* b : usedBlocks(d)) used.push_back(*b);
        d.blocks = std::move(used);
        return true;
    }

    bool bindings(const Value* v, Document& d) {
        if (!v) return true;
        if (!needType(v, Type::Array, "bindings")) return false;
        if (v->items.size() > static_cast<size_t>(kNumKnobs)) return fail(ErrorId::FBadValue, {"bindings"});  // one per knob at most
        for (size_t i = 0; i < v->items.size(); ++i) {
            const std::string p = "bindings[" + std::to_string(i) + "]";
            const Value& e = v->items[i];
            if (!needType(&e, Type::Object, p)) return false;
            ConstBinding b;
            int64_t n = 0;
            for (const char* f : {"id", "slot", "ordinal", "knob"})
                if (!e.find(f)) return fail(ErrorId::FMissingField, {p + "." + f});
            if (!getInt(e.find("id"), p + ".id", 1, kMaxId, n)) return false;
            b.id = static_cast<ConstId>(n);
            if (!getInt(e.find("slot"), p + ".slot", 1, kMaxId, n)) return false;
            b.slot = static_cast<SlotId>(n);
            if (!getInt(e.find("ordinal"), p + ".ordinal", 0, kMaxOrdinal, n)) return false;
            b.ordinal = static_cast<int>(n);
            std::string k;
            if (!getString(e.find("knob"), p + ".knob", k)) return false;
            b.knob = poolIndex(k, 'k', kNumKnobs);
            if (b.knob < 0) return fail(ErrorId::FBadValue, {p + ".knob"});
            unknown(e, p, {"id", "slot", "ordinal", "knob"});
            d.bindings.push_back(b);
        }
        return true;
    }
};

std::string versionText(const Value& v) { return v.type == Type::Number ? v.text : "?"; }

}  // namespace

// 1 -> 2 up to 4 -> 5 change nothing: each version is the one before plus optional fields (SPEC-patchformat 5), so only the number goes up.
const std::vector<Migration>& builtinMigrations() {
    static const std::vector<Migration> table = {{1, [](json::Value&) { return true; }}, {2, [](json::Value&) { return true; }}, {3, [](json::Value&) { return true; }},
                                                {4, [](json::Value&) { return true; }}};
    return table;
}

std::string serializePatch(const Document& d) {
    std::string o;
    o.reserve(4096);
    o += "{\n";
    textField(o, 1, "format", "sqn-patch");
    // The smallest version that can say it: 2 only with morph nodes or a pad that is not the default, so old presets stay
    // byte-identical and a patch without nodes still opens in older programs.
    const std::vector<const BlockCopy*> blocks = usedBlocks(d);  // unused copies are not saved
    indent(o, 1), key(o, "formatVersion"), o += std::to_string(d.resonanceMacro.macro >= 0 || d.setting(Setting::StartPhase) >= 0.5 ? 5 : !blocks.empty() ? 4 : usesEffects(d) ? 3 : (usesNodes(d) || !d.macroBindings.empty() ? 2 : 1)) + ",\n";
    indent(o, 1), key(o, "languageVersion"), o += std::to_string(usesLanguage2(d) ? 2 : 1) + ",\n";
    textField(o, 1, "name", d.name);
    if (!d.meta.empty()) {
        indent(o, 1), key(o, "meta"), o += "{\n";
        std::vector<std::string> parts;
        auto text = [&](const char* k, const std::string& v) {
            if (v.empty()) return;
            std::string p;
            indent(p, 2);
            key(p, k);
            json::writeString(p, v);
            parts.push_back(std::move(p));
        };
        text("author", d.meta.author);
        text("description", d.meta.description);
        text("licence", d.meta.licence);
        if (!d.meta.tags.empty()) {
            std::string p;
            indent(p, 2);
            key(p, "tags");
            p += "[";
            for (size_t i = 0; i < d.meta.tags.size(); ++i) {
                if (i) p += ", ";
                json::writeString(p, d.meta.tags[i]);
            }
            p += "]";
            parts.push_back(std::move(p));
        }
        for (size_t i = 0; i < parts.size(); ++i) o += parts[i] + (i + 1 < parts.size() ? ",\n" : "\n");
        indent(o, 1), o += "},\n";
    }
    indent(o, 1), key(o, "settings"), o += "{\n";
    // `limiter` is written only when it is off (SPEC 1.0.8), `start_phase` only when it varies, the effect settings only when they differ from their default
    // (SPEC-effekte): files without them stay byte-identical to what older versions wrote, so existing presets and archive
    // patches do not change.
    std::vector<int> written;
    for (int i = 0; i < kSettingCount; ++i) {
        const Setting st = static_cast<Setting>(i);
        if (st == Setting::Limiter && d.settings[static_cast<size_t>(i)] >= 0.5) continue;
        if (st == Setting::StartPhase && d.settings[static_cast<size_t>(i)] < 0.5) continue;  // same start: not written
        if (isEffectSetting(st) && d.settings[static_cast<size_t>(i)] == settingInfo(st).def) continue;
        written.push_back(i);
    }
    for (size_t n = 0; n < written.size(); ++n) {
        const int i = written[n];
        indent(o, 2);
        key(o, settingInfo(static_cast<Setting>(i)).name);
        json::writeDouble(o, d.settings[static_cast<size_t>(i)]);
        o += n + 1 < written.size() ? ",\n" : "\n";
    }
    indent(o, 1), o += "},\n";
    indent(o, 1), key(o, "slots");
    if (d.slots.empty()) o += "[],\n";
    else {
        o += "[\n";
        for (size_t i = 0; i < d.slots.size(); ++i) {
            const SlotDoc& s = d.slots[i];
            indent(o, 2);
            o += "{\"id\": " + std::to_string(s.id) + ", \"role\": \"" + roleKey(s.role) + "\"";
            if (!s.name.empty()) o += ", \"name\": ", json::writeString(o, s.name);
            o += ", \"formula\": ";
            json::writeString(o, s.formula);
            if (s.pitchSource != 0) o += ", \"pitchSource\": " + std::to_string(s.pitchSource);
            if (s.oversample != 0) o += ", \"oversample\": " + std::to_string(s.oversample);
            if (!s.adaa) o += ", \"adaa\": false";
            if (s.bypass) o += ", \"bypass\": true";
            o += i + 1 < d.slots.size() ? "},\n" : "}\n";
        }
        indent(o, 1), o += "],\n";
    }
    if (!blocks.empty()) {
        indent(o, 1), key(o, "blocks"), o += "{\n";
        for (size_t i = 0; i < blocks.size(); ++i) {
            const BlockCopy& b = *blocks[i];
            indent(o, 2);
            key(o, b.id.c_str());
            o += "{\"version\": " + std::to_string(b.version) + ", \"params\": [";
            for (size_t k = 0; k < b.params.size(); ++k) {
                if (k) o += ", ";
                json::writeString(o, b.params[k]);
            }
            o += "], \"formula\": ";
            json::writeString(o, b.formula);
            o += ", \"maxFrequencyHz\": ";
            json::writeDouble(o, b.maxFrequencyHz);
            if (b.roles != kBlockRolesAll) {
                o += ", \"roles\": [";
                bool first = true;
                for (int r = 0; r < kBlockRoleCount; ++r)
                    if (b.roles & (1u << r)) {
                        o += first ? "\"" : ", \"";
                        o += roleKey(static_cast<Role>(r));
                        o += "\"";
                        first = false;
                    }
                o += "]";
            }
            o += i + 1 < blocks.size() ? "},\n" : "}\n";
        }
        indent(o, 1), o += "},\n";
    }
    writeParams(o, "knobs", "k", d.knobs.data(), d.knobs.size(), false);
    o += ",\n";
    writeParams(o, "macros", "m", d.macros.data(), d.macros.size(), true);
    o += ",\n";
    if (usesNodes(d)) {
        bool any = false;
        for (size_t i = 0; i < d.morphs.size(); ++i) any = any || d.morphs[i].present;
        if (any) {
            indent(o, 1), key(o, "morphs"), o += "{\n";
            size_t left = 0;
            for (const MorphDoc& m : d.morphs) left += m.present;
            for (size_t i = 0; i < d.morphs.size(); ++i) {
                const MorphDoc& m = d.morphs[i];
                if (!m.present) continue;
                indent(o, 2);
                key(o, ("morph" + std::to_string(i + 1)).c_str());
                o += "{\"a\": ";
                writeSource(o, m.a);
                o += ", \"b\": ";
                writeSource(o, m.b);
                if (m.method == NodeMethod::Params) o += ", \"method\": \"params\"";
                else if (m.mix != MixKind::Auto) o += std::string(", \"mix\": \"") + mixKey(m.mix) + "\"";
                if (reglerUsed(m.pos, 0.0f)) o += ", \"pos\": ", writeRegler(o, m.pos);
                if (!m.control.empty()) o += ", \"control\": ", json::writeString(o, m.control);
                o += --left ? "},\n" : "}\n";
            }
            indent(o, 1), o += "},\n";
        }
        if (!(d.xy == XyDoc{})) {
            indent(o, 1), key(o, "xy"), o += "{";
            std::string parts;
            auto add = [&](const std::string& part) { parts += (parts.empty() ? "" : ", ") + part; };
            if (reglerUsed(d.xy.x, 0.5f)) {
                std::string t = "\"x\": ";
                writeRegler(t, d.xy.x);
                add(t);
            }
            if (reglerUsed(d.xy.y, 0.5f)) {
                std::string t = "\"y\": ";
                writeRegler(t, d.xy.y);
                add(t);
            }
            if (d.xy.corners)
                for (int i = 0; i < 4; ++i) {
                    std::string t = std::string("\"") + "abcd"[i] + "\": ";
                    writeSource(t, d.xy.corner[static_cast<size_t>(i)]);
                    add(t);
                }
            if (d.xy.mix != MixKind::Auto) add(std::string("\"mix\": \"") + mixKey(d.xy.mix) + "\"");
            o += parts + "},\n";
        }
    }
    const bool resonanceBound = d.resonanceMacro.macro >= 0;
    if (!d.macroBindings.empty() || !d.fxMacroBindings.empty() || resonanceBound) {  // knobs first (sorted by knob), then the resonance, then effect controls (sorted by control)
        indent(o, 1), key(o, "macroBindings"), o += "[\n";
        const size_t total = d.macroBindings.size() + d.fxMacroBindings.size() + (resonanceBound ? 1 : 0);
        size_t n = 0;
        auto range = [&](float lo, float hi) {
            o += ", \"min\": ";
            json::writeFloat(o, lo);
            o += ", \"max\": ";
            json::writeFloat(o, hi);
            o += ++n < total ? "},\n" : "}\n";
        };
        for (const MacroBinding& b : d.macroBindings) {
            indent(o, 2);
            o += "{\"knob\": \"k" + std::to_string(b.knob + 1) + "\", \"macro\": \"m" + std::to_string(b.macro + 1) + "\"";
            range(b.lo, b.hi);
        }
        if (resonanceBound) {
            indent(o, 2);
            o += std::string("{\"setting\": \"") + settingInfo(Setting::FilterResonance).name + "\", \"macro\": \"m" + std::to_string(d.resonanceMacro.macro + 1) + "\"";
            range(d.resonanceMacro.lo, d.resonanceMacro.hi);
        }
        for (const FxMacroBinding& b : d.fxMacroBindings) {
            indent(o, 2);
            o += std::string("{\"setting\": \"") + fxInfo(static_cast<Fx>(b.fx)).name + "\", \"macro\": \"m" + std::to_string(b.macro + 1) + "\"";
            range(b.lo, b.hi);
        }
        indent(o, 1), o += "],\n";
    }
    {
        std::vector<std::string> lines;  // positions of nodes that exist; those of removed slots (kept only for undo) are not written
        for (const CanvasPos& p : d.canvas) {
            std::string name;
            switch (p.kind) {
                case CanvasKind::Slot:
                    if (d.slotIndex(p.id) < 0) continue;
                    name = "slot" + std::to_string(p.id);
                    break;
                case CanvasKind::Morph: name = "morph" + std::to_string(p.id); break;
                case CanvasKind::Xy: name = "xy"; break;
                case CanvasKind::Macro: name = "m" + std::to_string(p.id); break;
                case CanvasKind::Output: name = "out"; break;
                case CanvasKind::Effect: continue;  // never stored
            }
            std::string t;
            indent(t, 2);
            key(t, name.c_str());
            t += "[";
            json::writeFloat(t, p.x);
            t += ", ";
            json::writeFloat(t, p.y);
            t += "]";
            lines.push_back(std::move(t));
        }
        if (!lines.empty()) {
            indent(o, 1), key(o, "layout"), o += "{\n";
            for (size_t i = 0; i < lines.size(); ++i) o += lines[i] + (i + 1 < lines.size() ? ",\n" : "\n");
            indent(o, 1), o += "},\n";
        }
    }
    writeDiceFields(o, d);
    indent(o, 1), key(o, "bindings");
    if (d.bindings.empty()) o += "[]\n";
    else {
        o += "[\n";
        for (size_t i = 0; i < d.bindings.size(); ++i) {
            const ConstBinding& b = d.bindings[i];
            indent(o, 2);
            o += "{\"id\": " + std::to_string(b.id) + ", \"slot\": " + std::to_string(b.slot) + ", \"ordinal\": " + std::to_string(b.ordinal) +
                 ", \"knob\": \"k" + std::to_string(b.knob + 1) + "\"" + (i + 1 < d.bindings.size() ? "},\n" : "}\n");
        }
        indent(o, 1), o += "]\n";
    }
    o += "}\n";
    return o;
}

ParseResult parsePatch(std::string_view bytes, const std::vector<Migration>& migrations) {
    ParseResult res;
    Loader L;
    auto done = [&]() -> ParseResult {
        res.warnings = std::move(L.warnings);
        if (L.failed) {
            res.errors.push_back(std::move(L.err));
            res.doc = Document{};
        } else {
            res.ok = true;
        }
        return std::move(res);
    };

    if (bytes.size() > kMaxPatchFileBytes) return L.fail(ErrorId::FFileTooLarge, {std::to_string(kMaxPatchFileBytes)}), done();
    if (bytes.substr(0, 3) == "\xEF\xBB\xBF") bytes.remove_prefix(3);  // editors on Windows add a BOM; we never write one

    Value root;
    Diagnostic jerr;
    if (!json::parse(bytes, root, jerr)) return L.failed = true, L.err = std::move(jerr), done();

    const Value* fmt = root.find("format");
    if (!fmt || fmt->type != Type::String || fmt->text != "sqn-patch") return L.fail(ErrorId::FNotAPatch), done();

    // Version rules: newer is rejected, older is upgraded step by step.
    Value* ver = nullptr;
    for (auto& m : root.members)
        if (m.first == "formatVersion") ver = &m.second;
    if (!ver) return L.fail(ErrorId::FMissingField, {"formatVersion"}), done();
    if (ver->type != Type::Number) return L.fail(ErrorId::FWrongType, {"formatVersion"}), done();
    if (!ver->isInteger() || ver->asDouble() < 0) return L.fail(ErrorId::FVersionBad, {versionText(*ver)}), done();
    if (ver->asDouble() > kPatchFormatVersion) return L.fail(ErrorId::FVersionNewer, {versionText(*ver), std::to_string(kPatchFormatVersion)}), done();
    L.blocks_ = ver->asDouble() >= 4;
    L.fxBindings = ver->asDouble() >= 3;
    L.resonanceBinding = ver->asDouble() >= 5;
    L.nodes = ver->asDouble() >= 2;  // before the migration changes the number: a format 1 file does not know the node fields
    for (int v = static_cast<int>(ver->asDouble()); v < kPatchFormatVersion; ++v) {
        const Migration* m = nullptr;
        for (const Migration& x : migrations)
            if (x.from == v) m = &x;
        if (!m) return L.fail(ErrorId::FVersionBad, {std::to_string(v)}), done();
        if (!m->run(root)) return L.fail(ErrorId::FMigrationFailed, {std::to_string(v)}), done();
        ver->text = std::to_string(v + 1);
    }

    const Value* lang = root.find("languageVersion");
    if (!lang) return L.fail(ErrorId::FMissingField, {"languageVersion"}), done();
    int64_t lv = 0;
    if (lang->type == Type::Number && lang->isInteger() && lang->asDouble() > kPatchLanguageVersion)
        return L.fail(ErrorId::FLanguageNewer, {lang->text, std::to_string(kPatchLanguageVersion)}), done();
    if (!L.getInt(lang, "languageVersion", 1, kPatchLanguageVersion, lv)) return done();

    Document d;
    if (Diagnostic e; !readDiceFields(root, d, e, L.warnings)) return L.failed = true, L.err = std::move(e), done();
    const Value* slotsV = root.find("slots");
    if (!slotsV) return L.fail(ErrorId::FMissingField, {"slots"}), done();
    if (const Value* x = root.find("name"); x && !L.getString(x, "name", d.name)) return done();
    if (!L.meta(root.find("meta"), d.meta) || !L.settings(root.find("settings"), d) || !L.slots(slotsV, d) || !L.blockCopies(root.find("blocks"), d) ||
        !L.params(root.find("knobs"), "knobs", 'k', d.knobs.data(), kNumKnobs, -kMaxKnobAbs, kMaxKnobAbs) ||
        !L.params(root.find("macros"), "macros", 'm', d.macros.data(), kNumMacros, 0.0, 1.0) || !L.morphs(root.find("morphs"), d) ||
        !L.xy(root.find("xy"), d) || !L.macroBindings(root.find("macroBindings"), d) || !L.layout(root.find("layout"), d) || !L.bindings(root.find("bindings"), d))
        return done();
    L.unknown(root, "", {"format", "formatVersion", "languageVersion", "name", "meta", "settings", "slots", "knobs", "macros", "morphs", "xy", "macroBindings", "layout", "bindings", "blocks"});

    for (const SlotDoc& s : d.slots) d.nextSlotId = std::max(d.nextSlotId, s.id + 1);
    for (const ConstBinding& b : d.bindings) d.nextConstId = std::max(d.nextConstId, b.id + 1);
    if (Diagnostic e; !checkDiceLockSlots(d, e)) return L.failed = true, L.err = std::move(e), done();
    if (lv == 1) d.version1Formulas = language2Formulas(d);  // a version 1 patch keeps sounding as before
    if (auto errs = validateDocument(d); !errs.empty()) return L.failed = true, L.err = std::move(errs.front()), done();
    res.doc = std::move(d);
    return done();
}

}  // namespace sqn
