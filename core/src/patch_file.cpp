#include "sqn/patch_file.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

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

// ---------------------------------------------------------------- reader

struct Loader {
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
            unknown(e, p, {"id", "role", "name", "formula", "pitchSource", "oversample", "adaa"});
            d.slots.push_back(std::move(s));
        }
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

const std::vector<Migration>& builtinMigrations() {
    static const std::vector<Migration> none;  // format version 1 is the first one
    return none;
}

std::string serializePatch(const Document& d) {
    std::string o;
    o.reserve(4096);
    o += "{\n";
    textField(o, 1, "format", "sqn-patch");
    indent(o, 1), key(o, "formatVersion"), o += std::to_string(kPatchFormatVersion) + ",\n";
    indent(o, 1), key(o, "languageVersion"), o += std::to_string(kPatchLanguageVersion) + ",\n";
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
    // `limiter` is written only when it is off (SPEC 1.0.8): files with the limiter on, the default, stay byte-identical to
    // what older versions wrote, so existing presets and archive patches do not change.
    std::vector<int> written;
    for (int i = 0; i < kSettingCount; ++i)
        if (!(static_cast<Setting>(i) == Setting::Limiter && d.settings[static_cast<size_t>(i)] >= 0.5)) written.push_back(i);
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
            o += i + 1 < d.slots.size() ? "},\n" : "}\n";
        }
        indent(o, 1), o += "],\n";
    }
    writeParams(o, "knobs", "k", d.knobs.data(), d.knobs.size(), false);
    o += ",\n";
    writeParams(o, "macros", "m", d.macros.data(), d.macros.size(), true);
    o += ",\n";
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
    const Value* slotsV = root.find("slots");
    if (!slotsV) return L.fail(ErrorId::FMissingField, {"slots"}), done();
    if (const Value* x = root.find("name"); x && !L.getString(x, "name", d.name)) return done();
    if (!L.meta(root.find("meta"), d.meta) || !L.settings(root.find("settings"), d) || !L.slots(slotsV, d) ||
        !L.params(root.find("knobs"), "knobs", 'k', d.knobs.data(), kNumKnobs, -kMaxKnobAbs, kMaxKnobAbs) ||
        !L.params(root.find("macros"), "macros", 'm', d.macros.data(), kNumMacros, 0.0, 1.0) || !L.bindings(root.find("bindings"), d))
        return done();
    L.unknown(root, "", {"format", "formatVersion", "languageVersion", "name", "meta", "settings", "slots", "knobs", "macros", "bindings"});

    for (const SlotDoc& s : d.slots) d.nextSlotId = std::max(d.nextSlotId, s.id + 1);
    for (const ConstBinding& b : d.bindings) d.nextConstId = std::max(d.nextConstId, b.id + 1);
    if (auto errs = validateDocument(d); !errs.empty()) return L.failed = true, L.err = std::move(errs.front()), done();
    res.doc = std::move(d);
    return done();
}

}  // namespace sqn
