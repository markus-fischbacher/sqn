#include "sqn/blocks.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "sqn/json.h"
#include "sqn/param_names.h"
#include "sqn/patch_file.h"

namespace sqn {

namespace {

using json::Value;
using Type = Value::Type;

struct BuiltinFile {
    const char* id;
    const char* text;
};
const BuiltinFile kBuiltinBlocks[] = {
#include "builtin_blocks.inc"
};

constexpr const char* kRoleKeys[kBlockRoleCount] = {"osc", "pitch", "amp", "filter", "shaper", "gate", "note_index"};
constexpr const char* kCategoryKeys[] = {"template", "chaos", "physics", "sequence", "rhythm", "fractal"};

int roleIndex(std::string_view s) {
    for (int i = 0; i < kBlockRoleCount; ++i)
        if (s == kRoleKeys[i]) return i;
    return -1;
}
uint8_t bitOf(Role r) { return static_cast<uint8_t>(1u << static_cast<int>(r)); }

// Removes control characters (C0, DEL, C1) from valid UTF-8; returns the number of characters that are left.
int clean(std::string& s) {
    std::string out;
    int chars = 0;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4;
        const bool control = c < 0x20 || c == 0x7f || (c == 0xC2 && i + 1 < s.size() && static_cast<unsigned char>(s[i + 1]) < 0xA0);
        if (!control) out.append(s, i, n), ++chars;
        i += n;
    }
    s = std::move(out);
    return chars;
}

// At most 64 bytes for a message, cut between UTF-8 characters.
std::string cut(std::string s) {
    size_t n = std::min<size_t>(s.size(), 64);
    while (n < s.size() && n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    s.resize(n);
    return s;
}

// MIDI note number of "C2" (middle C is C4 = 60, sharps `s` or `#`, flats `b`); -1 if not a note.
int noteNumber(std::string_view s) {
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7};  // A B C D E F G
    if (s.size() < 2 || s[0] < 'A' || s[0] > 'G') return -1;
    int semis = base[s[0] - 'A'];
    size_t i = 1;
    if (s[i] == 's' || s[i] == '#') ++semis, ++i;
    else if (s[i] == 'b') --semis, ++i;
    bool negative = false;
    if (i < s.size() && s[i] == '-') negative = true, ++i;
    if (i + 1 != s.size() || s[i] < '0' || s[i] > '9') return -1;
    const int octave = negative ? -(s[i] - '0') : s[i] - '0';
    const int note = (octave + 1) * 12 + semis;
    return note >= 0 && note <= 127 ? note : -1;
}

bool isInputName(std::string_view s) {
    for (const char* n : {"x", "t", "t_off", "gate", "beat", "beat_frac", "bar", "note", "freq", "vel", "sr", "modwheel", "ph"})
        if (s == n) return true;
    return false;
}

// True if `text` names something of the patch: k.., m.., s.., morph.., the pad.
bool readsPatch(std::string_view t) {
    size_t i = 0;
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    auto word = [&](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || digit(c); };
    while (i < t.size()) {
        if (!word(t[i])) {
            ++i;
            continue;
        }
        const size_t from = i;
        while (i < t.size() && word(t[i])) ++i;
        const std::string_view w = t.substr(from, i - from);
        if (w == "xy" || w == "xy_x" || w == "xy_y") return true;
        for (std::string_view p : {std::string_view("k"), std::string_view("m"), std::string_view("s"), std::string_view("morph")})
            if (w.size() > p.size() && w.substr(0, p.size()) == p && w.find_first_not_of("0123456789", p.size()) == std::string_view::npos) return true;
    }
    return false;
}

struct Reader {
    const std::string& file;
    std::vector<Diagnostic>& out;
    bool failed = false;

    bool fail(ErrorId id, std::vector<std::string> args = {}) {
        args.insert(args.begin(), file);
        for (std::string& a : args) a = cut(std::move(a));
        out.push_back(makeDiagnostic(id, 0, 1, std::move(args)));
        failed = true;
        return false;
    }
    bool field(const std::string& f) { return fail(ErrorId::BFieldInvalid, {f}); }
    void unknown(const Value& obj, const std::string& path, std::initializer_list<const char*> known) {
        for (const auto& m : obj.members) {
            bool ok = false;
            for (const char* k : known) ok = ok || m.first == k;
            if (ok || out.size() >= 100) continue;
            std::string p = path.empty() ? m.first : path + "." + m.first;
            clean(p);
            out.push_back(makeDiagnostic(ErrorId::BUnknownField, 0, 1, {cut(file), cut(p)}));
        }
    }
    bool text(const Value* v, const std::string& path, std::string& s) {
        if (!v || v->type != Type::String) return field(path);
        s = v->text;
        return true;
    }
    bool number(const Value* v, const std::string& path, double lo, double hi, double& d) {
        if (!v || v->type != Type::Number || !(v->asDouble() >= lo && v->asDouble() <= hi)) return field(path);
        d = v->asDouble();
        return true;
    }
    // {"de": ..., "en": ...}, each 1..maxChars characters; `error` is reported on failure.
    bool both(const Value* v, const std::string& path, int maxChars, BlockText& t, ErrorId error) {
        const Value* de = v && v->type == Type::Object ? v->find("de") : nullptr;
        const Value* en = v && v->type == Type::Object ? v->find("en") : nullptr;
        if (!de || !en || de->type != Type::String || en->type != Type::String) return fail(error, {path});
        t.de = de->text, t.en = en->text;
        for (std::string* s : {&t.de, &t.en}) {
            const int n = clean(*s);
            if (n < 1 || n > maxChars) return fail(error, {path});
        }
        unknown(*v, path, {"de", "en"});
        return true;
    }

    bool param(const Value& v, size_t index, BlockDef& b) {
        const std::string path = "params[" + std::to_string(index) + "]";
        auto bad = [&] { return fail(ErrorId::BParamInvalid, {path}); };
        BlockParam p;
        const Value* id = v.type == Type::Object ? v.find("id") : nullptr;
        const Value* type = v.type == Type::Object ? v.find("type") : nullptr;
        if (!id || id->type != Type::String || !type || type->type != Type::String || !isBlockName(id->text)) return bad();
        p.id = id->text;
        for (const BlockParam& q : b.params)
            if (q.id == p.id) return bad();
        if (type->text == "signal") {
            const Value* s = v.find("signal");
            p.knob = false;
            if (!s || s->type != Type::String || !isInputName(s->text)) return bad();
            p.signal = s->text;
            unknown(v, path, {"id", "type", "signal"});
        } else if (type->text == "knob") {
            if (!both(v.find("tooltip"), path + ".tooltip", kMaxBlockTooltipChars, p.tooltip, ErrorId::BTooltipInvalid)) return false;
            const Value* name = v.find("name");
            if (!name || !both(name, path + ".name", kMaxKnobNameChars, p.name, ErrorId::BParamInvalid)) return name ? false : bad();
            float* const values[3] = {&p.min, &p.max, &p.def};
            const char* const keys[3] = {"min", "max", "default"};
            for (int i = 0; i < 3; ++i) {
                const Value* x = v.find(keys[i]);
                if (!x || x->type != Type::Number || !(std::fabs(x->asDouble()) <= static_cast<double>(kMaxKnobAbs))) return bad();
                *values[i] = x->asFloat();
            }
            if (!(p.min < p.max) || p.def < p.min || p.def > p.max) return bad();
            unknown(v, path, {"id", "type", "name", "tooltip", "min", "max", "default"});
        } else {
            return bad();
        }
        b.params.push_back(std::move(p));
        return true;
    }

    bool preview(const Value* v, BlockDef& b) {
        if (!v || v->type != Type::Object) return field("preview");
        const Value* note = v->find("note");
        if (!note || note->type != Type::String || (b.previewNote = noteNumber(note->text)) < 0) return field("preview.note");
        const Value* slots = v->find("slots");
        if (!slots || slots->type != Type::Array || slots->items.empty() || slots->items.size() > static_cast<size_t>(kNumSlots))
            return field("preview.slots");
        bool hasCall = false;
        for (size_t i = 0; i < slots->items.size(); ++i) {
            const std::string path = "preview.slots[" + std::to_string(i) + "]";
            const Value& s = slots->items[i];
            if (s.type != Type::Object) return field(path);
            BlockPreviewSlot slot;
            std::string role;
            if (!text(s.find("role"), path + ".role", role) || !text(s.find("formula"), path + ".formula", slot.formula)) return false;
            const int r = roleIndex(role);
            if (r < 0) return field(path + ".role");
            slot.role = static_cast<Role>(r);
            if (slot.formula.size() > static_cast<size_t>(kMaxSourceLength)) return field(path + ".formula");
            if (const Value* x = s.find("pitchSource")) {
                double d = 0;
                if (!number(x, path + ".pitchSource", 0, kNumSlots, d) || !x->isInteger()) return x->isInteger() ? false : field(path + ".pitchSource");
                slot.pitchSource = static_cast<int>(d);
            }
            hasCall = hasCall || slot.formula.find("{call}") != std::string::npos;
            unknown(s, path, {"role", "formula", "pitchSource"});
            b.preview.push_back(std::move(slot));
        }
        if (!hasCall) return field("preview.slots");
        unknown(*v, "preview", {"note", "slots"});
        return true;
    }

    bool definition(const Value& root, BlockDef& b) {
        const Value* f = root.find("format");
        if (!f || f->type != Type::String || f->text != "sqn-block") return fail(ErrorId::BFormatUnknown, {"format"});
        const struct {
            const char* key;
            int newest;
            int* into;
        } versions[] = {{"formatVersion", kBlockFormatVersion, nullptr}, {"languageVersion", kPatchLanguageVersion, &b.languageVersion}};
        for (const auto& v : versions) {
            const Value* x = root.find(v.key);
            if (!x || x->type != Type::Number || !x->isInteger() || x->asDouble() < 1) return field(v.key);
            if (x->asDouble() > v.newest) return fail(ErrorId::BFormatUnknown, {std::string(v.key) + " " + x->text});
            if (v.into) *v.into = static_cast<int>(x->asDouble());
        }

        if (!text(root.find("id"), "id", b.id)) return false;
        if (!isBlockName(b.id)) {
            std::string shown = b.id;
            clean(shown);
            return fail(ErrorId::BIdInvalid, {shown});
        }
        double version = 0;
        const Value* vv = root.find("version");
        if (!number(vv, "version", 1, kMaxBlockVersion, version)) return false;
        if (!vv->isInteger()) return field("version");
        b.version = static_cast<int>(version);
        if (!both(root.find("name"), "name", kMaxBlockNameChars, b.name, ErrorId::BFieldInvalid)) return false;
        if (!both(root.find("tooltip"), "tooltip", kMaxBlockTooltipChars, b.tooltip, ErrorId::BTooltipInvalid)) return false;

        std::string category;
        if (!text(root.find("category"), "category", category)) return false;
        int c = -1;
        for (int i = 0; i < 6; ++i)
            if (category == kCategoryKeys[i]) c = i;
        if (c < 0) return field("category");
        b.category = static_cast<BlockCategory>(c);

        const Value* roles = root.find("roles");
        if (!roles || roles->type != Type::Array || roles->items.empty()) return field("roles");
        for (const Value& r : roles->items) {
            const int i = r.type == Type::String ? roleIndex(r.text) : -1;
            if (i < 0 || (b.roles & (1u << i))) return field("roles");
            b.roles = static_cast<uint8_t>(b.roles | (1u << i));
        }

        const Value* params = root.find("params");
        if (!params || params->type != Type::Array) return field("params");
        if (params->items.size() > static_cast<size_t>(kMaxBlockParams)) return fail(ErrorId::BParamInvalid, {"params"});
        for (size_t i = 0; i < params->items.size(); ++i)
            if (!param(params->items[i], i, b)) return false;

        if (!text(root.find("formula"), "formula", b.formula)) return false;
        if (b.formula.size() > static_cast<size_t>(kMaxSourceLength)) return field("formula");
        if (!number(root.find("maxFrequencyHz"), "maxFrequencyHz", 0.0, kMaxBlockFrequencyHz, b.maxFrequencyHz)) return false;
        if (const Value* x = root.find("nonlinearity")) {
            if (x->type != Type::String || (x->text != "none" && x->text != "strong")) return field("nonlinearity");
            b.strongNonlinearity = x->text == "strong";
        }
        if (const Value* x = root.find("insert")) {
            if (x->type != Type::Object) return field("insert");
            for (const auto& m : x->members) {
                const int r = roleIndex(m.first);
                if (r < 0 || !(b.roles & (1u << r))) return field("insert");
                if (!text(&m.second, "insert", b.insert[static_cast<size_t>(r)])) return false;
                if (b.insert[static_cast<size_t>(r)].empty() || b.insert[static_cast<size_t>(r)].size() > static_cast<size_t>(kMaxSourceLength))
                    return field("insert");
            }
        }
        if (!preview(root.find("preview"), b)) return false;
        for (auto [key, into] : {std::pair<const char*, std::string*>{"author", &b.author}, {"licence", &b.licence}})
            if (const Value* x = root.find(key)) {
                if (!text(x, key, *into)) return false;
                if (clean(*into) > 64) return field(key);
            }
        unknown(root, "", {"format", "formatVersion", "languageVersion", "id", "version", "name", "tooltip", "category", "roles", "params",
                           "formula", "maxFrequencyHz", "nonlinearity", "insert", "preview", "author", "licence"});
        return true;
    }

    // ---- the formulas themselves: the same parser, checker and cost rule as for a user's formula

    bool formulaError(const char* where, const Diagnostic& e) {
        // SQN-P043 wraps the error found inside the block formula: name the inner one.
        return fail(ErrorId::BFormulaInvalid, {where, e.id == ErrorId::BlockCopyInvalid && e.args.size() > 1 ? e.args[1] : e.code});
    }

    bool formulas(const BlockDef& b) {
        const std::vector<BlockCopy> only = {b.copy()};
        // The block formula in every declared role: a call with knobs (not constants, nothing is folded away) and signals.
        std::string call = b.id + "(";
        int knob = 0;
        for (const BlockParam& p : b.params) call += (call.back() == '(' ? "" : ", ") + (p.knob ? "k" + std::to_string(++knob) : p.signal);
        call += ")";
        for (int r = 0; r < kBlockRoleCount; ++r) {
            if (!(b.roles & (1u << r))) continue;
            const Role role = static_cast<Role>(r);
            CompileOptions o;
            o.allowPhase = role == Role::Osc;
            o.allowX = role == Role::Shaper;
            o.noteIndex = role == Role::NoteIndex;
            o.blocks = &only;
            o.roleBit = bitOf(role);
            o.audioRate = isAudioRate(role);
            o.languageVersion = b.languageVersion;  // a version 1 file must not use the names of version 2
            const CompileResult c = compileFormula(call, o);
            if (!c.ok) return formulaError("formula", c.errors.front());
            const std::string& insert = b.insert[static_cast<size_t>(r)];
            if (insert.empty()) continue;
            // `insert`: only {knob} placeholders, nothing of the patch, and it calls its own block.
            std::vector<int> knobs;
            for (const BlockParam& p : b.params)
                if (p.knob) knobs.push_back(static_cast<int>(knobs.size()));
            std::string bare = insert;
            for (const BlockParam& p : b.params)
                if (p.knob)
                    for (size_t at; (at = bare.find("{" + p.id + "}")) != std::string::npos;) bare.replace(at, p.id.size() + 2, " 1 ");
            if (readsPatch(bare)) return fail(ErrorId::BFormulaInvalid, {"insert", errorInfo(ErrorId::UnknownName).code});
            const std::string text = blockInsertText(b, role, knobs);
            if (text.size() > static_cast<size_t>(kMaxSourceLength)) return fail(ErrorId::BFormulaInvalid, {"insert", errorInfo(ErrorId::SourceTooLong).code});
            const CompileResult i = compileFormula(text, o);
            if (!i.ok) return formulaError("insert", i.errors.front());
            const std::vector<std::string> calls = calledNames(text);
            if (std::find(calls.begin(), calls.end(), b.id) == calls.end()) return fail(ErrorId::BFormulaInvalid, {"insert", errorInfo(ErrorId::UnknownFunction).code});
        }
        // `preview`: a whole patch that has to compile (roles, pitch sources, cost).
        if (b.languageVersion < 2)
            for (const BlockPreviewSlot& s : b.preview)
                if (usesLanguage2(s.formula)) return fail(ErrorId::BFormulaInvalid, {"preview", errorInfo(ErrorId::UnknownName).code});
        const Document d = blockPreview(b);
        if (auto errs = validateDocument(d); !errs.empty()) return fail(ErrorId::BFormulaInvalid, {"preview", errs.front().code});
        const PatchCompileResult res = compilePatch(toPatchDef(d));
        if (!res.patch) return formulaError("preview", res.errors.front().diag);
        return true;
    }
};

// `name`, else "name 2", "name 3", ..., at most kMaxKnobNameChars characters.
std::string freeName(const std::string& name, const std::vector<std::string>& taken) {
    std::string out = name;
    for (int n = 2; std::find(taken.begin(), taken.end(), out) != taken.end(); ++n) {
        const std::string suffix = " " + std::to_string(n);
        std::string base = name;
        auto chars = [](const std::string& s) { return std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }); };
        while (chars(base) + static_cast<long>(suffix.size()) > kMaxKnobNameChars) {
            while (!base.empty() && (static_cast<unsigned char>(base.back()) & 0xC0) == 0x80) base.pop_back();
            if (!base.empty()) base.pop_back();
        }
        out = base + suffix;
    }
    return out;
}

// The pool knobs that a block may take: nothing reads them, nothing is bound to them, untouched.
std::vector<int> freeKnobs(const Document& d) {
    std::array<bool, kNumKnobs> used{};
    auto reads = [&](const std::string& f) {
        size_t i = 0;
        auto word = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
        while (i < f.size()) {
            if (!word(f[i])) {
                ++i;
                continue;
            }
            const size_t from = i;
            while (i < f.size() && word(f[i])) ++i;
            if (i - from < 2 || i - from > 3 || f[from] != 'k') continue;
            int n = 0;
            for (size_t k = from + 1; k < i; ++k) n = f[k] >= '0' && f[k] <= '9' ? n * 10 + (f[k] - '0') : kNumKnobs + 1;
            if (n >= 1 && n <= kNumKnobs) used[static_cast<size_t>(n - 1)] = true;
        }
    };
    for (const SlotDoc& s : d.slots) reads(s.formula);
    for (const MorphDoc& m : d.morphs) reads(m.control);
    for (const ConstBinding& b : d.bindings) used[static_cast<size_t>(b.knob)] = true;
    for (const MacroBinding& b : d.macroBindings) used[static_cast<size_t>(b.knob)] = true;
    std::vector<int> out;
    for (int k = 0; k < kNumKnobs; ++k)
        if (!used[static_cast<size_t>(k)] && d.knobs[static_cast<size_t>(k)] == ParamDoc{}) out.push_back(k);
    return out;
}

// The errors of all slot formulas and of the patch, with broken formulas replaced by "0" so that the later checks run.
std::vector<SlotError> patchErrors(const Document& d) {
    PatchDef def = toPatchDef(d);
    std::vector<SlotError> out;
    for (int round = 0; round < 3; ++round) {
        const PatchCompileResult res = compilePatch(def);
        bool replaced = false;
        for (const SlotError& e : res.errors) {
            out.push_back(e);
            if (e.slot >= 0 && e.slot < static_cast<int>(def.slots.size()) && def.slots[static_cast<size_t>(e.slot)].formula != "0") {
                def.slots[static_cast<size_t>(e.slot)].formula = "0";
                replaced = true;
            }
        }
        if (res.patch || !replaced) break;
    }
    return out;
}

// Puts `copy` into the list (sorted by id), replacing one with the same id.
void putCopy(std::vector<BlockCopy>& list, const BlockCopy& copy) {
    auto it = std::lower_bound(list.begin(), list.end(), copy.id, [](const BlockCopy& a, const std::string& id) { return a.id < id; });
    if (it != list.end() && it->id == copy.id) *it = copy;
    else list.insert(it, copy);
}

// Drops copies no slot of `d` calls, if there are more than a patch may hold. False if still too many.
bool fitCopies(std::vector<BlockCopy>& list, const Document& d) {
    if (list.size() <= static_cast<size_t>(kMaxBlocksPerPatch)) return true;
    std::vector<std::string> called;
    for (const SlotDoc& s : d.slots)
        for (std::string& n : calledNames(s.formula)) called.push_back(std::move(n));
    std::erase_if(list, [&](const BlockCopy& c) { return std::find(called.begin(), called.end(), c.id) == called.end(); });
    return list.size() <= static_cast<size_t>(kMaxBlocksPerPatch);
}

}  // namespace

BlockCopy BlockDef::copy() const {
    BlockCopy c;
    c.id = id;
    c.version = version;
    for (const BlockParam& p : params) c.params.push_back(p.id);
    c.formula = formula;
    c.maxFrequencyHz = maxFrequencyHz;
    c.roles = roles;
    return c;
}

std::string blockInsertText(const BlockDef& b, Role role, const std::vector<int>& knobs) {
    std::vector<std::pair<std::string, std::string>> names;
    size_t k = 0;
    for (const BlockParam& p : b.params)
        if (p.knob && k < knobs.size()) names.emplace_back(p.id, "k" + std::to_string(knobs[k++] + 1));
    const std::string& insert = b.insert[static_cast<size_t>(role)];
    if (insert.empty()) {
        std::string out = b.id + "(";
        size_t n = 0;
        for (size_t i = 0; i < b.params.size(); ++i) {
            out += i ? ", " : "";
            out += b.params[i].knob && n < names.size() ? names[n++].second : b.params[i].signal;
        }
        return out + ")";
    }
    std::string out;
    for (size_t i = 0; i < insert.size(); ++i) {
        const size_t close = insert[i] == '{' ? insert.find('}', i) : std::string::npos;
        if (close != std::string::npos) {
            const std::string key = insert.substr(i + 1, close - i - 1);
            const auto it = std::find_if(names.begin(), names.end(), [&](const auto& n) { return n.first == key; });
            if (it != names.end()) {
                out += it->second;
                i = close;
                continue;
            }
        }
        out += insert[i];  // an unknown placeholder stays and fails to compile
    }
    return out;
}

Document blockPreview(const BlockDef& b) {
    Document d;
    d.name = b.id;
    std::vector<int> knobs;
    for (const BlockParam& p : b.params) {
        if (!p.knob) continue;
        const int k = static_cast<int>(knobs.size());
        ParamDoc& doc = d.knobs[static_cast<size_t>(k)];
        doc.min = p.min, doc.max = p.max, doc.value = doc.def = p.def;
        knobs.push_back(k);
    }
    for (size_t i = 0; i < b.preview.size(); ++i) {
        const BlockPreviewSlot& s = b.preview[i];
        SlotDoc slot;
        slot.id = d.nextSlotId++;
        slot.role = s.role;
        const std::string call = blockInsertText(b, s.role, knobs);
        const bool alone = s.formula == "{call}";
        slot.formula = s.formula;
        for (size_t at = 0; (at = slot.formula.find("{call}", at)) != std::string::npos && slot.formula.size() <= kMaxFormulaBytes;) {
            const std::string with = alone ? call : "(" + call + ")";
            slot.formula.replace(at, 6, with);
            at += with.size();
        }
        slot.pitchSource = static_cast<SlotId>(s.pitchSource);
        d.slots.push_back(std::move(slot));
    }
    d.blocks = {b.copy()};
    return d;
}

BlockParse parseBlock(std::string_view bytes, const std::string& file) {
    BlockParse res;
    std::string shown = file;
    Reader r{shown, res.diagnostics};
    if (bytes.substr(0, 3) == "\xEF\xBB\xBF") bytes.remove_prefix(3);
    Value root;
    Diagnostic jerr;
    if (bytes.size() > kMaxBlockFileBytes || !json::parse(bytes, root, jerr) || root.type != Type::Object) {
        r.fail(ErrorId::BFileUnreadable);
        return res;
    }
    if (!r.definition(root, res.def) || !r.formulas(res.def)) {
        res.def = BlockDef{};
        return res;
    }
    res.offered = true;
    return res;
}

const char* builtinBlockFile(std::string_view id) {
    for (const BuiltinFile& b : kBuiltinBlocks)
        if (id == b.id) return b.text;
    return nullptr;
}
std::vector<std::string> builtinBlockIds() {
    std::vector<std::string> out;
    for (const BuiltinFile& b : kBuiltinBlocks) out.emplace_back(b.id);
    return out;
}

BlockLibrary::BlockLibrary(std::vector<BlockSource> userFiles) {
    for (const BuiltinFile& b : kBuiltinBlocks) {
        BlockParse p = parseBlock(b.text, std::string(b.id) + kBlockFileExtension);
        for (Diagnostic& d : p.diagnostics) diagnostics_.push_back(std::move(d));  // a test keeps this empty
        if (!p.offered) continue;
        p.def.builtin = true;
        blocks_.push_back(std::move(p.def));
    }
    const std::string_view ext = kBlockFileExtension;
    std::erase_if(userFiles, [&](const BlockSource& s) {
        return s.file.size() <= ext.size() || s.file.compare(s.file.size() - ext.size(), ext.size(), ext) != 0 || s.file[0] == '_' || s.file[0] == '.';
    });
    std::sort(userFiles.begin(), userFiles.end(), [](const BlockSource& a, const BlockSource& b) { return a.file < b.file; });
    if (userFiles.size() > static_cast<size_t>(kMaxBlockFiles)) userFiles.resize(static_cast<size_t>(kMaxBlockFiles));
    for (const BlockSource& s : userFiles) {
        if (!s.readable || s.tooLarge) {
            diagnostics_.push_back(makeDiagnostic(ErrorId::BFileUnreadable, 0, 1, {cut(s.file)}));
            continue;
        }
        BlockParse p = parseBlock(s.bytes, s.file);
        for (Diagnostic& d : p.diagnostics) diagnostics_.push_back(std::move(d));
        if (!p.offered) continue;
        if (get(p.def.id)) {
            diagnostics_.push_back(makeDiagnostic(ErrorId::BIdInvalid, 0, 1, {cut(s.file), p.def.id}));
            continue;
        }
        blocks_.push_back(std::move(p.def));
    }
}

const BlockLibrary& BlockLibrary::builtin() {
    static const BlockLibrary library;
    return library;
}

std::vector<BlockSummary> BlockLibrary::list(const BlockFilter& filter) const {
    std::vector<BlockSummary> out;
    for (const BlockDef& b : blocks_) {
        if (filter.role && !(b.roles & bitOf(*filter.role))) continue;
        if (filter.category && b.category != *filter.category) continue;
        out.push_back({b.id, b.version, b.name, b.tooltip, b.category, b.roles, b.builtin});
    }
    return out;
}

const BlockDef* BlockLibrary::get(std::string_view id) const {
    for (const BlockDef& b : blocks_)
        if (b.id == id) return &b;
    return nullptr;
}

BlockInsert BlockLibrary::makeInsertCommand(const Document& doc, SlotId slot, std::string_view id, Lang lang, bool updateVersions) const {
    BlockInsert res;
    auto fail = [&](ErrorId e, std::vector<std::string> args) {
        res.errors.push_back(makeDiagnostic(e, 0, 1, std::move(args)));
        return res;
    };
    const BlockDef* b = get(id);
    if (!b) return fail(ErrorId::UnknownFunction, {cut(std::string(id))});
    const int index = doc.slotIndex(slot);
    if (index < 0) return fail(ErrorId::CmdSlotNotFound, {std::to_string(slot)});
    const Role role = doc.slots[static_cast<size_t>(index)].role;
    if (!(b->roles & bitOf(role))) return fail(ErrorId::BlockWrongRole, {b->id, roleName(role)});

    // One version of a block per patch (F9): another slot that calls a different copy has to agree to the switch.
    const BlockCopy copy = b->copy();
    for (const BlockCopy& have : doc.blocks) {
        if (have.id != b->id || have == copy || updateVersions) continue;
        for (const SlotDoc& s : doc.slots) {
            if (s.id == slot) continue;
            const std::vector<std::string> calls = calledNames(s.formula);
            if (std::find(calls.begin(), calls.end(), b->id) != calls.end())
                return fail(ErrorId::CmdBlockVersion, {b->id, std::to_string(have.version), std::to_string(copy.version)});
        }
    }

    const std::vector<int> pool = freeKnobs(doc);
    const size_t need = static_cast<size_t>(std::count_if(b->params.begin(), b->params.end(), [](const BlockParam& p) { return p.knob; }));
    if (pool.size() < need) return fail(ErrorId::CmdBlockKnobs, {b->id, std::to_string(need - pool.size())});

    std::vector<Command> items;
    std::vector<std::string> taken;
    for (const ParamDoc& k : doc.knobs)
        if (!k.name.empty()) {
            taken.push_back(k.name);
            taken.push_back(shownParamName(k.name, lang, false));  // nor a name that only reads like one of them
        }
    std::vector<int> knobs;
    for (const BlockParam& p : b->params) {
        if (!p.knob) continue;
        const int k = pool[knobs.size()];
        const std::string name = freeName(p.name.in(lang), taken);
        taken.push_back(name);
        knobs.push_back(k);
        items.push_back(SetParamRange{ParamKind::Knob, k, p.min, p.max, p.def, p.def});
        items.push_back(RenameParam{ParamKind::Knob, k, name});
    }
    const std::string text = blockInsertText(*b, role, knobs);

    Document next = doc;
    next.slots[static_cast<size_t>(index)].formula = text;
    std::vector<BlockCopy> copies = doc.blocks;
    putCopy(copies, copy);
    if (!fitCopies(copies, next)) return fail(ErrorId::CmdTooManyBlocks, {std::to_string(kMaxBlocksPerPatch)});
    items.push_back(SetBlocks{std::move(copies)});
    // The constants of the replaced formula are gone: their bindings stay as dangling ones (never silently moved to a
    // number of the new formula, never deleted).
    const size_t literals = scanFormula(doc.slots[static_cast<size_t>(index)].formula).literals.size();
    for (const ConstBinding& c : doc.bindings) {
        if (c.slot != slot || c.ordinal >= static_cast<int>(literals)) continue;
        items.push_back(UnbindConstant{c.id});
        items.push_back(BindConstant{c.id, slot, kDanglingOrdinal + static_cast<int>(c.id), c.knob});
    }
    items.push_back(SetFormula{slot, text});
    res.command = makeBatch(std::move(items));

    // Nothing changes if the patch gets an error it did not have: the slot too large or too expensive.
    next = doc;
    if (const CommandResult r = applyCommand(next, res.command); !r.ok) {
        res.errors = r.errors;
        return res;
    }
    const std::vector<SlotError> before = patchErrors(doc);
    for (const SlotError& e : patchErrors(next)) {
        const bool known = e.slot != index && std::any_of(before.begin(), before.end(), [&](const SlotError& o) { return o.slot == e.slot && o.diag.code == e.diag.code; });
        if (!known) res.errors.push_back(e.diag);
    }
    res.ok = res.errors.empty();
    return res;
}

std::string blockSignature(const BlockDef& b) {
    std::string out = b.id + "(";
    for (size_t i = 0; i < b.params.size(); ++i) out += (i ? ", " : "") + b.params[i].id;
    return out + ")";
}

std::string blockDefaultCall(const BlockDef& b) {
    std::string out = b.id + "(";
    for (size_t i = 0; i < b.params.size(); ++i) {
        out += i ? ", " : "";
        if (b.params[i].knob) json::writeFloat(out, b.params[i].def);  // shortest text, independent of the locale
        else out += b.params[i].signal;
    }
    return out + ")";
}

const BlockDef* BlockLibrary::newerVersion(const Document& doc, SlotId slot) const {
    const int index = doc.slotIndex(slot);
    if (index < 0) return nullptr;
    for (const std::string& name : calledNames(doc.slots[static_cast<size_t>(index)].formula))
        for (const BlockCopy& have : doc.blocks)
            if (have.id == name)
                if (const BlockDef* b = get(name); b && b->version > have.version) return b;
    return nullptr;
}

BlockInsert BlockLibrary::makeUpdateCommand(const Document& doc, std::string_view id) const {
    BlockInsert res;
    const BlockDef* b = get(id);
    if (!b) {
        res.errors.push_back(makeDiagnostic(ErrorId::UnknownFunction, 0, 1, {cut(std::string(id))}));
        return res;
    }
    std::vector<BlockCopy> copies = doc.blocks;
    putCopy(copies, b->copy());
    res.command = Command{SetBlocks{std::move(copies)}};
    Document next = doc;
    if (const CommandResult r = applyCommand(next, res.command); !r.ok) {
        res.errors = r.errors;
        return res;
    }
    const std::vector<SlotError> before = patchErrors(doc);
    for (const SlotError& e : patchErrors(next))
        if (std::none_of(before.begin(), before.end(), [&](const SlotError& o) { return o.slot == e.slot && o.diag.code == e.diag.code; }))
            res.errors.push_back(e.diag);
    res.ok = res.errors.empty();
    return res;
}

BlockCompletion completeBlockCopies(const Document& before, const Document& after, const BlockLibrary& library) {
    BlockCompletion out;
    std::vector<BlockCopy> copies = after.blocks;
    auto find = [](const std::vector<BlockCopy>& list, const std::string& id) -> const BlockCopy* {
        for (const BlockCopy& c : list)
            if (c.id == id) return &c;
        return nullptr;
    };
    bool added = false;
    for (const SlotDoc& s : after.slots) {
        const int was = before.slotIndex(s.id);
        const bool edited = was < 0 || before.slots[static_cast<size_t>(was)].formula != s.formula;
        for (const std::string& name : calledNames(s.formula)) {
            if (find(copies, name)) continue;
            if (const BlockCopy* kept = find(before.blocks, name)) {
                putCopy(copies, *kept);
                added = true;
            } else if (edited) {
                if (const BlockDef* b = library.get(name)) {
                    putCopy(copies, b->copy());
                    added = true;
                }
            }
        }
    }
    if (!added) return out;
    if (!fitCopies(copies, after)) out.errors.push_back(makeDiagnostic(ErrorId::CmdTooManyBlocks, 0, 1, {std::to_string(kMaxBlocksPerPatch)}));
    else out.command = Command{SetBlocks{std::move(copies)}};
    return out;
}

}  // namespace sqn
