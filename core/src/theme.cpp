#include "sqn/theme.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>

#include "sqn/json.h"

namespace sqn {

namespace {

using json::Value;
using Type = Value::Type;

struct BuiltinThemeFile {
    const char* id;
    const char* text;
};
constexpr BuiltinThemeFile kBuiltinThemes[] = {
#include "builtin_themes.inc"
};

// ---------------------------------------------------------------- token tables (the single list of the format)

struct ColorTok {
    const char* section;
    const char* name;
    Rgba Theme::* member;
};
const ColorTok kColors[] = {
    {"colors", "bg", &Theme::bg},
    {"colors", "panel", &Theme::panel},
    {"colors", "field", &Theme::field},
    {"colors", "curveBg", &Theme::curveBg},
    {"colors", "raised", &Theme::raised},
    {"colors", "line", &Theme::line},
    {"colors", "text", &Theme::text},
    {"colors", "dim", &Theme::dim},
    {"colors", "accent", &Theme::accent},
    {"colors", "onAccent", &Theme::onAccent},
    {"colors", "signalAudio", &Theme::signalAudio},
    {"colors", "signalPitch", &Theme::signalPitch},
    {"colors", "signalControl", &Theme::signalControl},
    {"colors", "handle", &Theme::handle},
    {"colors", "good", &Theme::good},
    {"colors", "warn", &Theme::warn},
    {"colors", "error", &Theme::error},
    {"syntax", "function", &Theme::synFunction},
    {"syntax", "stateful", &Theme::synStateful},
    {"syntax", "input", &Theme::synInput},
    {"syntax", "knob", &Theme::synKnob},
    {"syntax", "constant", &Theme::synConstant},
    {"syntax", "number", &Theme::synNumber},
    {"syntax", "operator", &Theme::synOperator},
    {"syntax", "comment", &Theme::synComment},
    {"geometry", "gridColor", &Theme::gridColor},
};

struct NumTok {
    const char* section;
    const char* name;
    float Theme::* member;
    double lo, hi;
};
// Limits: a typo like wireWidth 400 must not make the canvas unusable (spec 3.3, 3.4, 3.6).
const NumTok kNumbers[] = {
    {"geometry", "radiusControl", &Theme::radiusControl, 0, 24},
    {"geometry", "radiusNode", &Theme::radiusNode, 0, 24},
    {"geometry", "borderWidth", &Theme::borderWidth, 0.5, 12},
    {"geometry", "curveWidth", &Theme::curveWidth, 0.5, 12},
    {"geometry", "wireWidth", &Theme::wireWidth, 0.5, 12},
    {"geometry", "gridSize", &Theme::gridSize, 8, 96},
    {"fonts", "sizeBody", &Theme::sizeBody, 9, 20},
    {"fonts", "sizeLabel", &Theme::sizeLabel, 8, 16},
    {"glow", "strength", &Theme::glowStrength, 0, 1},
    {"glow", "radius", &Theme::glowRadius, 0, 12},
    {"glow", "halo", &Theme::glowHalo, 0, 1},
    {"glow", "selection", &Theme::glowSelection, 0, 1},
};

struct FontTok {
    const char* name;
    std::string Theme::* member;
};
const FontTok kFonts[] = {{"ui", &Theme::fontUi}, {"mono", &Theme::fontMono}};
const char* const kFontNames[] = {"Space Grotesk", "JetBrains Mono", "Barlow Condensed", "IBM Plex Mono", "Share Tech Mono"};

struct SwitchTok {
    const char* name;
    std::vector<const char*> values;
    void (*apply)(Theme&, int);
};
const SwitchTok kSwitches[] = {
    {"background", {"dots", "grid", "none"}, [](Theme& t, int i) { t.background = static_cast<ThemeBackground>(i); }},
    {"nodeHead", {"filled", "outline"}, [](Theme& t, int i) { t.nodeHead = static_cast<ThemeNodeHead>(i); }},
    {"wireEnds", {"round", "square", "plug"}, [](Theme& t, int i) { t.wireEnds = static_cast<ThemeWireEnds>(i); }},
    {"decoration", {"none", "hazardStripes"}, [](Theme& t, int i) { t.decoration = static_cast<ThemeDecoration>(i); }},
};
int switchIndexOf(const Theme& t, size_t s) {
    switch (s) {
        case 0: return static_cast<int>(t.background);
        case 1: return static_cast<int>(t.nodeHead);
        case 2: return static_cast<int>(t.wireEnds);
        default: return static_cast<int>(t.decoration);
    }
}

constexpr const char* kSections[] = {"colors", "syntax", "geometry", "fonts", "style", "glow"};
constexpr const char* kTopKeys[] = {"format", "id", "name", "author", "note", "colors", "syntax", "geometry", "fonts", "style", "glow"};

bool inSection(const char* section, const char* name) {
    for (const auto& c : kColors) if (!std::strcmp(c.section, section) && !std::strcmp(c.name, name)) return true;
    for (const auto& n : kNumbers) if (!std::strcmp(n.section, section) && !std::strcmp(n.name, name)) return true;
    if (!std::strcmp(section, "fonts"))
        for (const auto& f : kFonts) if (!std::strcmp(f.name, name)) return true;
    if (!std::strcmp(section, "style")) {
        if (!std::strcmp(name, "signalDots")) return true;
        for (const auto& s : kSwitches) if (!std::strcmp(s.name, name)) return true;
    }
    return false;
}

// ---------------------------------------------------------------- helpers

std::string num1(double v) {  // one decimal, rounded down (so a failing "4.5" never shows as passing), independent of the locale
    const long t = static_cast<long>(std::floor(v * 10.0 + 1e-9));
    return std::to_string(t / 10) + "." + std::to_string(t % 10);
}

bool hexDigit(char c, unsigned& v) {
    if (c >= '0' && c <= '9') return v = static_cast<unsigned>(c - '0'), true;
    if (c >= 'a' && c <= 'f') return v = static_cast<unsigned>(c - 'a' + 10), true;
    if (c >= 'A' && c <= 'F') return v = static_cast<unsigned>(c - 'A' + 10), true;
    return false;
}

bool parseColor(const std::string& s, Rgba& out) {
    if ((s.size() != 7 && s.size() != 9) || s[0] != '#') return false;
    unsigned v[8] = {};
    for (size_t i = 1; i < s.size(); ++i)
        if (!hexDigit(s[i], v[i - 1])) return false;
    out.r = static_cast<uint8_t>(v[0] * 16 + v[1]);
    out.g = static_cast<uint8_t>(v[2] * 16 + v[3]);
    out.b = static_cast<uint8_t>(v[4] * 16 + v[5]);
    out.a = s.size() == 9 ? static_cast<uint8_t>(v[6] * 16 + v[7]) : uint8_t{255};
    return true;
}

bool validId(const std::string& s) {
    if (s.empty() || s.size() > 48) return false;
    for (char c : s)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    return true;
}

bool plainText(const std::string& s, size_t maxBytes) {  // no control characters (valid UTF-8 is guaranteed by the JSON reader)
    if (s.size() > maxBytes) return false;
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c < 0x20 || c == 0x7F) return false;
    }
    return true;
}

struct Parser {
    const std::string& file;
    ThemeParse& out;
    Theme& t;

    void add(ErrorId id, std::vector<std::string> args) {
        args.insert(args.begin(), file);
        out.diagnostics.push_back(makeDiagnostic(id, 0, 1, std::move(args)));
    }
    void badToken(const std::string& path) { add(ErrorId::TTokenInvalid, {path}); }
};

const Value* member(const Value* obj, const char* key) { return obj && obj->type == Type::Object ? obj->find(key) : nullptr; }

void parseSection(Parser& p, const Value& root, const char* section) {
    const Value* obj = member(&root, section);
    const bool ok = obj && obj->type == Type::Object;
    auto path = [&](const char* name) { return std::string(section) + "." + name; };
    if (ok)
        for (const auto& m : obj->members)
            if (m.first != "note" && !inSection(section, m.first.c_str())) p.add(ErrorId::TUnknownEntry, {path(m.first.c_str())});

    for (const auto& c : kColors) {
        if (std::strcmp(c.section, section)) continue;
        const Value* v = member(obj, c.name);
        Rgba rgba;
        if (v && v->type == Type::String && parseColor(v->text, rgba)) p.t.*c.member = rgba;
        else p.badToken(path(c.name));  // the field keeps the Neon Cyber value from the base theme
    }
    for (const auto& n : kNumbers) {
        if (std::strcmp(n.section, section)) continue;
        const Value* v = member(obj, n.name);
        if (!v || v->type != Type::Number) {
            p.badToken(path(n.name));
            continue;
        }
        const double d = v->asDouble();
        const double c = std::clamp(d, n.lo, n.hi);
        if (c != d) p.badToken(path(n.name));  // out of the limits: set to the limit, still reported
        p.t.*n.member = static_cast<float>(c);
    }
    if (!std::strcmp(section, "fonts"))
        for (const auto& f : kFonts) {
            const Value* v = member(obj, f.name);
            if (!v || v->type != Type::String) {
                p.badToken(path(f.name));
                continue;
            }
            bool known = false;
            for (const char* n : kFontNames) known = known || v->text == n;
            if (known) p.t.*f.member = v->text;
            else p.add(ErrorId::TFontUnknown, {path(f.name), kThemeFontNames});
        }
    if (!std::strcmp(section, "style")) {
        for (const auto& s : kSwitches) {
            const Value* v = member(obj, s.name);
            if (!v || v->type != Type::String) {
                p.badToken(path(s.name));
                continue;
            }
            bool known = false;
            for (size_t i = 0; i < s.values.size(); ++i)
                if (v->text == s.values[i]) known = true, s.apply(p.t, static_cast<int>(i));
            if (!known) p.add(ErrorId::TUnknownEntry, {path(s.name)});
        }
        const Value* v = member(obj, "signalDots");
        if (v && v->type == Type::Bool) p.t.signalDots = v->boolean;
        else p.badToken(path("signalDots"));
    }
}

ThemeParse parseImpl(std::string_view bytes, const std::string& file, const Theme& base) {
    ThemeParse out;
    out.theme = base;
    Parser p{file, out, out.theme};
    auto reject = [&](ErrorId id, std::vector<std::string> args) {
        out.offered = false;
        out.diagnostics.clear();
        p.add(id, std::move(args));
        return out;
    };
    if (bytes.size() > kMaxThemeFileBytes) return reject(ErrorId::TFileUnreadable, {"0"});
    if (bytes.substr(0, 3) == "\xEF\xBB\xBF") bytes.remove_prefix(3);  // editors on Windows add a BOM
    Value root;
    Diagnostic err;
    if (!json::parse(bytes, root, err)) {
        int line = 1;
        for (size_t i = 0; i < bytes.size() && i < static_cast<size_t>(std::max(err.pos, 0)); ++i) line += bytes[i] == '\n';
        return reject(ErrorId::TFileUnreadable, {std::to_string(line)});
    }
    if (root.type != Type::Object) return reject(ErrorId::TFileUnreadable, {"1"});

    const Value* fmt = root.find("format");
    if (!fmt || fmt->type != Type::Number || !fmt->isInteger() || fmt->asDouble() < 1 || fmt->asDouble() > kThemeFormatVersion) {
        std::string found = "-";
        if (fmt && fmt->type == Type::Number && fmt->isInteger() && std::fabs(fmt->asDouble()) < 1e9) found = std::to_string(static_cast<long long>(fmt->asDouble()));
        return reject(ErrorId::TFormatUnknown, {found});
    }
    const Value* id = root.find("id");
    if (!id || id->type != Type::String || !validId(id->text)) return reject(ErrorId::TRequiredMissing, {"id"});
    const Value* name = root.find("name");
    std::string de, en;
    bool nameOk = name && name->type == Type::Object;
    if (nameOk) {
        for (const auto& m : name->members) {
            if (m.first != "de" && m.first != "en") continue;
            if (m.second.type != Type::String || !plainText(m.second.text, 96)) nameOk = false;
            else (m.first == "de" ? de : en) = m.second.text;
        }
        nameOk = nameOk && (!de.empty() || !en.empty());
    }
    if (!nameOk) return reject(ErrorId::TRequiredMissing, {"name"});

    out.offered = true;
    out.theme.id = id->text;
    out.theme.nameDe = de.empty() ? en : de;  // a missing language falls back to the other
    out.theme.nameEn = en.empty() ? de : en;
    out.theme.author.clear();
    if (const Value* a = root.find("author")) {
        if (a->type == Type::String && plainText(a->text, 96)) out.theme.author = a->text;
        else p.badToken("author");
    }
    for (const auto& m : root.members) {
        bool known = false;
        for (const char* k : kTopKeys) known = known || m.first == k;
        if (!known) p.add(ErrorId::TUnknownEntry, {m.first});
    }
    for (const char* s : kSections) parseSection(p, root, s);

    const auto issues = checkContrast(out.theme);
    if (!issues.empty()) {
        std::string pairs;
        for (const auto& i : issues) pairs += (pairs.empty() ? "" : ", ") + i.pair + " " + num1(i.ratio);
        p.add(ErrorId::TContrastLow, {pairs});
    }
    return out;
}

double luminance(Rgba c) {
    auto lin = [](uint8_t v) {
        const double s = v / 255.0;
        return s <= 0.03928 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b);
}

void colorText(std::string& o, Rgba c) {
    static const char* hex = "0123456789ABCDEF";
    o += '"';
    o += '#';
    for (uint8_t v : {c.r, c.g, c.b}) o += hex[v >> 4], o += hex[v & 15];
    if (c.a != 255) o += hex[c.a >> 4], o += hex[c.a & 15];
    o += '"';
}

}  // namespace

// ---------------------------------------------------------------- tokens, contrast

const std::vector<ThemeTokenInfo>& themeTokens() {
    static const std::vector<ThemeTokenInfo> list = [] {
        std::vector<ThemeTokenInfo> v;
        for (const char* s : kSections) {
            for (const auto& c : kColors) if (!std::strcmp(c.section, s)) v.push_back({std::string(s) + "." + c.name, 'c', 0, 0});
            for (const auto& n : kNumbers) if (!std::strcmp(n.section, s)) v.push_back({std::string(s) + "." + n.name, 'n', n.lo, n.hi});
            if (!std::strcmp(s, "fonts")) for (const auto& f : kFonts) v.push_back({std::string(s) + "." + f.name, 'f', 0, 0});
            if (!std::strcmp(s, "style")) {
                for (const auto& sw : kSwitches) v.push_back({std::string(s) + "." + sw.name, 's', 0, 0});
                v.push_back({"style.signalDots", 'b', 0, 0});
            }
        }
        return v;
    }();
    return list;
}

double contrastRatio(Rgba fg, Rgba bg) {
    if (fg.a != 255) {  // composite over the background
        const double a = fg.a / 255.0;
        auto mix = [&](uint8_t f, uint8_t b) { return static_cast<uint8_t>(std::lround(f * a + b * (1.0 - a))); };
        fg = {mix(fg.r, bg.r), mix(fg.g, bg.g), mix(fg.b, bg.b), 255};
    }
    const double a = luminance(fg), b = luminance(bg);
    return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

std::vector<ContrastIssue> checkContrast(const Theme& t) {
    struct Pair {
        const char* name;
        Rgba Theme::* fg;
        Rgba Theme::* bg;
        double minimum;
    };
    static const Pair pairs[] = {
        {"text/bg", &Theme::text, &Theme::bg, 4.5},
        {"text/panel", &Theme::text, &Theme::panel, 4.5},
        {"text/field", &Theme::text, &Theme::field, 4.5},
        {"dim/bg", &Theme::dim, &Theme::bg, 4.5},
        {"dim/panel", &Theme::dim, &Theme::panel, 4.5},
        {"dim/field", &Theme::dim, &Theme::field, 4.5},
        {"onAccent/accent", &Theme::onAccent, &Theme::accent, 4.5},
        {"syntax.function/field", &Theme::synFunction, &Theme::field, 4.5},
        {"syntax.stateful/field", &Theme::synStateful, &Theme::field, 4.5},
        {"syntax.input/field", &Theme::synInput, &Theme::field, 4.5},
        {"syntax.knob/field", &Theme::synKnob, &Theme::field, 4.5},
        {"syntax.constant/field", &Theme::synConstant, &Theme::field, 4.5},
        {"syntax.number/field", &Theme::synNumber, &Theme::field, 4.5},
        {"syntax.operator/field", &Theme::synOperator, &Theme::field, 4.5},
        {"syntax.comment/field", &Theme::synComment, &Theme::field, 4.5},
        {"signalAudio/bg", &Theme::signalAudio, &Theme::bg, 3.0},
        {"signalPitch/bg", &Theme::signalPitch, &Theme::bg, 3.0},
        {"signalControl/bg", &Theme::signalControl, &Theme::bg, 3.0},
        {"handle/bg", &Theme::handle, &Theme::bg, 3.0},
        {"accent/bg", &Theme::accent, &Theme::bg, 3.0},
    };
    std::vector<ContrastIssue> issues;
    for (const auto& p : pairs) {
        const double r = contrastRatio(t.*p.fg, t.*p.bg);
        if (r < p.minimum) issues.push_back({p.name, r, p.minimum});
    }
    return issues;
}

// ---------------------------------------------------------------- loader, writer

ThemeParse parseTheme(std::string_view bytes, const std::string& file) { return parseImpl(bytes, file, neonCyberTheme()); }

std::string serializeTheme(const Theme& t) {
    std::string o = "{\n  \"format\": " + std::to_string(kThemeFormatVersion) + ",\n  \"id\": ";
    json::writeString(o, t.id);
    o += ",\n  \"name\": {\n    \"de\": ";
    json::writeString(o, t.nameDe);
    o += ",\n    \"en\": ";
    json::writeString(o, t.nameEn);
    o += "\n  },\n  \"author\": ";
    json::writeString(o, t.author);
    for (const char* s : kSections) {
        o += std::string(",\n  \"") + s + "\": {\n";
        bool first = true;
        auto line = [&](const char* name) -> std::string& {
            o += first ? "    \"" : ",\n    \"";
            first = false;
            o += name;
            o += "\": ";
            return o;
        };
        for (const auto& c : kColors) if (!std::strcmp(c.section, s)) colorText(line(c.name), t.*c.member);
        for (const auto& n : kNumbers) if (!std::strcmp(n.section, s)) json::writeFloat(line(n.name), t.*n.member);
        if (!std::strcmp(s, "fonts")) for (const auto& f : kFonts) json::writeString(line(f.name), t.*f.member);
        if (!std::strcmp(s, "style")) {
            for (size_t i = 0; i < std::size(kSwitches); ++i) json::writeString(line(kSwitches[i].name), kSwitches[i].values[static_cast<size_t>(switchIndexOf(t, i))]);
            line("signalDots") += t.signalDots ? "true" : "false";
        }
        o += "\n  }";
    }
    o += "\n}\n";
    return o;
}

const char* builtinThemeFile(const std::string& id) {
    for (const auto& b : kBuiltinThemes)
        if (id == b.id) return b.text;
    return nullptr;
}

namespace {
struct NeonState {
    Theme theme;
    bool ok = false;
};
const NeonState& neonState() {
    static const NeonState s = [] {
        NeonState n;
        const ThemeParse r = parseImpl(builtinThemeFile("neon-cyber") ? builtinThemeFile("neon-cyber") : "", "neon-cyber.json", Theme{});
        if (r.offered && r.diagnostics.empty() && r.theme.id == "neon-cyber") n.theme = r.theme, n.ok = true;  // else: the member initialisers (SQN-T008)
        return n;
    }();
    return s;
}
}  // namespace

const Theme& neonCyberTheme() { return neonState().theme; }

// ---------------------------------------------------------------- the list

std::string ThemeEntry::displayName(Lang lang) const {
    std::string n = lang == Lang::De ? theme.nameDe : theme.nameEn;
    if (n.empty()) n = lang == Lang::De ? theme.nameEn : theme.nameDe;
    if (sameIdAsBuiltin) n += lang == Lang::De ? " (eigene)" : " (custom)";
    return n;
}

const ThemeEntry* ThemeCatalog::find(const std::string& key) const {
    for (const auto& e : entries)
        if (e.key == key) return &e;
    return nullptr;
}

ThemeCatalog buildThemeCatalog(std::vector<ThemeSource> userFiles) {
    ThemeCatalog cat;
    for (const auto& b : kBuiltinThemes) {
        ThemeEntry e;
        e.builtin = true;
        e.key = b.id;
        e.file = std::string(b.id) + ".json";
        const bool neon = std::string(b.id) == "neon-cyber";
        if (neon && !neonState().ok) {
            e.theme = Theme{};
            cat.builtinProblems.push_back(makeDiagnostic(ErrorId::TBuiltinInvalid, 0, 1, {b.id}));
        } else {
            ThemeParse r = parseTheme(b.text, e.file);
            if (!r.offered || !r.diagnostics.empty() || r.theme.id != b.id) {
                cat.builtinProblems.push_back(makeDiagnostic(ErrorId::TBuiltinInvalid, 0, 1, {b.id}));
                continue;  // a broken Industrial or Oszilloskop is not offered
            }
            e.theme = std::move(r.theme);
        }
        cat.entries.push_back(std::move(e));
    }

    std::sort(userFiles.begin(), userFiles.end(), [](const ThemeSource& a, const ThemeSource& b) { return a.file < b.file; });
    std::vector<std::string> seen;
    for (auto& f : userFiles) {
        if (!f.readable || f.tooLarge) {
            cat.rejected.push_back({f.file, {makeDiagnostic(ErrorId::TFileUnreadable, 0, 1, {f.file, "0"})}});
            continue;
        }
        ThemeParse r = parseTheme(f.bytes, f.file);
        if (!r.offered) {
            cat.rejected.push_back({f.file, std::move(r.diagnostics)});
            continue;
        }
        if (std::find(seen.begin(), seen.end(), r.theme.id) != seen.end()) {
            cat.rejected.push_back({f.file, {makeDiagnostic(ErrorId::TRequiredMissing, 0, 1, {f.file, "id"})}});
            continue;
        }
        seen.push_back(r.theme.id);
        ThemeEntry e;
        e.key = "user:" + r.theme.id;
        e.file = f.file;
        for (const auto& b : kBuiltinThemes) e.sameIdAsBuiltin = e.sameIdAsBuiltin || r.theme.id == b.id;
        e.theme = std::move(r.theme);
        e.diagnostics = std::move(r.diagnostics);
        cat.entries.push_back(std::move(e));
    }
    return cat;
}

}  // namespace sqn
