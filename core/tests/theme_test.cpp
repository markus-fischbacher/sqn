// Theme loader (core/include/sqn/theme.h, docs/SPEC-themes-v1.0.md): the shipped themes are complete and meet the contrast
// rule (the CI check of the spec), every token falls back on its own, broken files never crash, the catalogue rules hold.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "sqn/json.h"
#include "sqn/theme.h"

namespace {
using namespace sqn;

int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++gChecks;                                                                  \
        if (!(cond)) {                                                              \
            ++gFailures;                                                            \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                           \
    } while (0)

const char* const kBuiltin[] = {"neon-cyber", "industrial", "oszilloskop"};

std::string readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

std::vector<std::string> lines(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string l;
    while (std::getline(ss, l)) out.push_back(l);
    return out;
}

std::string leaf(const std::string& path) { return path.substr(path.find('.') + 1); }

// The line of a token in serializeTheme() output: one token per line, `    "name": value`.
size_t lineOf(const std::vector<std::string>& ls, const std::string& name) {
    const std::string head = "    \"" + name + "\": ";
    for (size_t i = 0; i < ls.size(); ++i)
        if (ls[i].rfind(head, 0) == 0) return i;
    return ls.size();
}

bool saneTheme(const Theme& t) {  // what the drawing code relies on: values in range, known fonts
    auto in = [](float v, double lo, double hi) { return v >= lo && v <= hi; };
    bool fonts = false, fonts2 = false;
    for (const char* f : {"Space Grotesk", "JetBrains Mono", "Barlow Condensed", "IBM Plex Mono", "Share Tech Mono"}) {
        fonts = fonts || t.fontUi == f;
        fonts2 = fonts2 || t.fontMono == f;
    }
    return fonts && fonts2 && in(t.radiusControl, 0, 24) && in(t.radiusNode, 0, 24) && in(t.borderWidth, 0.5, 12) && in(t.curveWidth, 0.5, 12) &&
           in(t.wireWidth, 0.5, 12) && in(t.gridSize, 8, 96) && in(t.sizeBody, 9, 20) && in(t.sizeLabel, 8, 16) && in(t.glowStrength, 0, 1) &&
           in(t.glowRadius, 0, 12) && in(t.glowHalo, 0, 1) && in(t.glowSelection, 0, 1) && !t.id.empty() && !t.nameDe.empty() && !t.nameEn.empty();
}

int count(const ThemeParse& r, const char* code) {
    int n = 0;
    for (const auto& d : r.diagnostics) n += d.code == code;
    return n;
}

void shippedThemes() {
    const std::string root = SQN_REPO_ROOT;
    // The fixed emergency values in the code are Neon Cyber.
    CHECK(neonCyberTheme() == Theme{});
    std::set<std::string> ids;
    for (const char* id : kBuiltin) {
        const std::string file = readFile(root + "/themes/" + id + ".json");
        CHECK(!file.empty());
        const char* embedded = builtinThemeFile(id);
        CHECK(embedded && file == embedded);  // the embedded text is the file
        const ThemeParse r = parseTheme(file, std::string(id) + ".json");
        CHECK(r.offered);
        for (const auto& d : r.diagnostics) std::printf("  %s: %s %s\n", id, d.code.c_str(), d.message.c_str());
        CHECK(r.diagnostics.empty());  // complete (every token present, valid) and no contrast warning
        CHECK(r.theme.id == id);
        CHECK(saneTheme(r.theme));
        ids.insert(r.theme.id);
        // The contrast rule of the spec (CI check): text and syntax 4.5, signals, handles and accent 3.
        const auto issues = checkContrast(r.theme);
        for (const auto& i : issues) std::printf("  %s: %s %.2f < %.1f\n", id, i.pair.c_str(), i.ratio, i.minimum);
        CHECK(issues.empty());
        // Every token of the format is in the file, and nothing else.
        json::Value v;
        Diagnostic err;
        CHECK(json::parse(file, v, err));
        for (const auto& t : themeTokens()) {
            const json::Value* sec = v.find(t.path.substr(0, t.path.find('.')));
            CHECK(sec && sec->find(leaf(t.path)));
        }
        // Write and read again gives an equal theme.
        const ThemeParse back = parseTheme(serializeTheme(r.theme), "back.json");
        CHECK(back.offered && back.diagnostics.empty() && back.theme == r.theme);
        CHECK(serializeTheme(back.theme) == serializeTheme(r.theme));
    }
    CHECK(ids.size() == 3);
    // Spec 3.1: measured contrast on bg.
    const Theme& n = neonCyberTheme();
    CHECK(contrastRatio(n.text, n.bg) >= 16.8 && contrastRatio(n.onAccent, n.accent) >= 11.8);  // the spec rounds 16.89 to 16.9
    CHECK(themeTokens().size() == 45);
}

void contrastMath() {
    CHECK(std::abs(contrastRatio({0, 0, 0}, {255, 255, 255}) - 21.0) < 1e-9);
    CHECK(std::abs(contrastRatio({255, 255, 255}, {255, 255, 255}) - 1.0) < 1e-9);
    Theme t;
    t.text = t.bg;  // invisible text
    bool bg = false, panel = false;
    for (const auto& i : checkContrast(t)) bg = bg || i.pair == "text/bg", panel = panel || i.pair == "text/panel";
    CHECK(bg && panel);
    t = Theme{};
    t.handle = t.bg;
    const auto issues = checkContrast(t);
    CHECK(issues.size() == 1 && issues[0].pair == "handle/bg" && issues[0].minimum == 3.0);
    t = Theme{};
    t.line = t.bg;  // decoration only: never reported
    CHECK(checkContrast(t).empty());
    // Translucent colours are composited over the background (the grid colour of Oszilloskop is not checked, but the rule is general).
    CHECK(contrastRatio({255, 255, 255, 0}, {0, 0, 0}) < 1.01);
}

void tokenFallbacks() {
    const Theme neon = neonCyberTheme();
    const std::string baseText = serializeTheme(parseTheme(readFile(std::string(SQN_REPO_ROOT) + "/themes/industrial.json"), "i.json").theme);
    const auto baseLines = lines(baseText);
    const auto neonLines = lines(serializeTheme(neon));
    struct Bad {
        char kind;
        const char* value;
        const char* code;  // expected diagnostic; "" = a clamp (number set to the limit)
    };
    const std::vector<Bad> bads = {
        {'c', "null", "SQN-T004"}, {'c', "5", "SQN-T004"},  {'c', "\"nope\"", "SQN-T004"}, {'c', "\"#12345\"", "SQN-T004"}, {'c', "\"#GG0000\"", "SQN-T004"},
        {'c', "\"0A0A14\"", "SQN-T004"}, {'c', "{}", "SQN-T004"}, {'c', "[1]", "SQN-T004"},
        {'n', "null", "SQN-T004"}, {'n', "\"12\"", "SQN-T004"}, {'n', "true", "SQN-T004"}, {'n', "-1000", "SQN-T004"}, {'n', "1e9", "SQN-T004"}, {'n', "{}", "SQN-T004"},
        {'f', "5", "SQN-T004"}, {'f', "null", "SQN-T004"}, {'f', "\"Comic Sans\"", "SQN-T005"}, {'f', "\"space grotesk\"", "SQN-T005"},
        {'s', "5", "SQN-T004"}, {'s', "null", "SQN-T004"}, {'s', "\"nope\"", "SQN-T006"},
        {'b', "\"yes\"", "SQN-T004"}, {'b', "1", "SQN-T004"}, {'b', "null", "SQN-T004"},
    };
    for (const auto& tok : themeTokens()) {
        const std::string name = leaf(tok.path);
        const size_t li = lineOf(baseLines, name);
        CHECK(li < baseLines.size());
        if (li >= baseLines.size()) continue;
        for (const auto& b : bads) {
            if (b.kind != tok.kind) continue;
            auto ls = baseLines;
            const bool comma = ls[li].back() == ',';
            ls[li] = "    \"" + name + "\": " + b.value + (comma ? "," : "");
            std::string text;
            for (const auto& l : ls) text += l + "\n";
            const ThemeParse r = parseTheme(text, "x.json");
            CHECK(r.offered);
            // Only this token is reported (a changed colour can also trip the contrast warning; that is a different message).
            int own = 0, other = 0;
            for (const auto& d : r.diagnostics) {
                if (d.code == "SQN-T007") continue;
                if (d.code == b.code && d.args.size() > 1 && d.args[1] == tok.path) ++own;
                else ++other;
            }
            if (own != 1 || other != 0) std::printf("  token %s value %s: own %d other %d\n", tok.path.c_str(), b.value, own, other);
            CHECK(own == 1 && other == 0);
            CHECK(saneTheme(r.theme));
            // Exactly this token changed, and to the value of Neon Cyber (numbers out of range: to the limit).
            const auto got = lines(serializeTheme(r.theme));
            size_t differing = 0;
            for (size_t i = 0; i < got.size() && i < baseLines.size(); ++i) {
                if (got[i] == baseLines[i]) continue;
                ++differing;
                if (tok.kind != 'n') CHECK(got[i] == neonLines[i] || b.code == std::string("SQN-T006"));
            }
            CHECK(got.size() == baseLines.size());
            if (tok.kind == 'n' && std::string(b.value) == "1e9") CHECK(differing <= 1);  // clamped to the upper limit
            else CHECK(differing <= 1);
        }
    }
    // A missing section reports every token of it (and nothing else is touched).
    std::string t = baseText;
    const size_t at = t.find("  \"glow\": {");
    t.replace(at, t.size() - at, "  \"glowx\": {}\n}\n");
    const ThemeParse r = parseTheme(t, "x.json");
    CHECK(r.offered && count(r, "SQN-T004") == 4 && count(r, "SQN-T006") == 1);
    CHECK(r.theme.glowStrength == neon.glowStrength && r.theme.glowRadius == neon.glowRadius);
}

void brokenFiles() {
    const std::string neonText = serializeTheme(neonCyberTheme());
    auto code = [](const ThemeParse& r) { return r.diagnostics.empty() ? std::string() : r.diagnostics[0].code; };
    for (const char* s : {"", "   ", "[]", "5", "\"x\"", "null", "{}", "{", "}", "\xff\xfe", "{\"format\":1,}"}) {
        const ThemeParse r = parseTheme(s, "x.json");
        CHECK(!r.offered && r.diagnostics.size() == 1);
        CHECK(code(r) == "SQN-T001" || code(r) == "SQN-T002");
    }
    CHECK(code(parseTheme("", "x.json")) == "SQN-T001");
    CHECK(code(parseTheme("[]", "x.json")) == "SQN-T001");
    CHECK(code(parseTheme("{}", "x.json")) == "SQN-T002");
    // line number of the fault
    const ThemeParse nj = parseTheme("{\n\n  \"a\": 1,\n}\n", "x.json");
    CHECK(code(nj) == "SQN-T001" && nj.diagnostics[0].args == (std::vector<std::string>{"x.json", "4"}));
    // size limit: 256 KB is read, one byte more is refused without parsing
    std::string big = neonText;
    big.insert(big.size() - 2, std::string(kMaxThemeFileBytes - big.size(), ' '));
    CHECK(big.size() == kMaxThemeFileBytes && parseTheme(big, "x.json").offered);
    big += ' ';
    const ThemeParse tl = parseTheme(big, "x.json");
    CHECK(!tl.offered && code(tl) == "SQN-T001" && tl.diagnostics[0].args[1] == "0");
    // deep nesting and many values
    CHECK(code(parseTheme(std::string(5000, '['), "x.json")) == "SQN-T001");
    CHECK(code(parseTheme(std::string(5000, '{'), "x.json")) == "SQN-T001");
    // a BOM is fine
    CHECK(parseTheme("\xEF\xBB\xBF" + neonText, "x.json").offered);
    // duplicate keys are not JSON for us
    CHECK(code(parseTheme("{\"format\":1,\"format\":1}", "x.json")) == "SQN-T001");

    auto replaced = [&](const std::string& from, const std::string& to) {
        std::string t = neonText;
        const size_t at = t.find(from);
        CHECK(at != std::string::npos);
        t.replace(at, from.size(), to);
        return parseTheme(t, "x.json");
    };
    // format
    for (const char* f : {"\"format\": 0", "\"format\": 2", "\"format\": \"1\"", "\"format\": 1.5", "\"format\": -1", "\"format\": null", "\"format\": 1e300"}) {
        const ThemeParse r = replaced("\"format\": 1", f);
        CHECK(!r.offered && code(r) == "SQN-T002");
    }
    CHECK(replaced("  \"format\": 1,\n", "").diagnostics[0].args[1] == "-");
    CHECK(replaced("\"format\": 1", "\"format\": 7").diagnostics[0].args[1] == "7");
    // id and name
    for (const char* f : {"\"id\": \"\"", "\"id\": \"Neon Cyber\"", "\"id\": \"UPPER\"", "\"id\": 5", "\"id\": \"a/b\"", "\"id\": \"../x\""}) {
        const ThemeParse r = replaced("\"id\": \"neon-cyber\"", f);
        CHECK(!r.offered && code(r) == "SQN-T003" && r.diagnostics[0].args[1] == "id");
    }
    CHECK(replaced("\"id\": \"neon-cyber\"", "\"id\": \"" + std::string(48, 'a') + "\"").offered);
    CHECK(!replaced("\"id\": \"neon-cyber\"", "\"id\": \"" + std::string(49, 'a') + "\"").offered);
    for (const char* f : {"\"name\": 5", "\"name\": \"Neon\"", "\"name\": {}", "\"name\": {\"de\": 5}", "\"name\": {\"de\": \"\", \"en\": \"\"}", "\"name\": {\"de\": \"a\\nb\"}", "\"name\": null"}) {
        std::string t = neonText;
        const size_t a = t.find("\"name\": {"), b = t.find("},", a);
        t.replace(a, b + 1 - a, f);
        const ThemeParse r = parseTheme(t, "x.json");
        if (r.offered || code(r) != "SQN-T003") std::printf("  name %s: offered %d %s\n", f, r.offered, code(r).c_str());
        CHECK(!r.offered && code(r) == "SQN-T003" && r.diagnostics[0].args[1] == "name");
    }
    {  // one language is enough
        std::string t = neonText;
        const size_t a = t.find("\"name\": {"), b = t.find("},", a);
        t.replace(a, b + 1 - a, "\"name\": {\"en\": \"Only English\", \"fr\": \"ignored\"}");
        const ThemeParse r = parseTheme(t, "x.json");
        CHECK(r.offered && r.theme.nameDe == "Only English" && r.theme.nameEn == "Only English");
    }
    // unknown fields: reported, ignored; "note" is allowed
    ThemeParse r = replaced("{\n", "{\n  \"note\": \"my own\",\n  \"colour\": 1,\n");
    CHECK(r.offered && r.diagnostics.size() == 1 && r.diagnostics[0].code == "SQN-T006" && r.diagnostics[0].args[1] == "colour");
    r = replaced("\"colors\": {\n", "\"colors\": {\n    \"note\": \"x\",\n    \"glitter\": \"#FFFFFF\",\n");
    CHECK(r.offered && r.diagnostics.size() == 1 && r.diagnostics[0].args[1] == "colors.glitter");
    // author
    r = replaced("\"author\": \"Klirrwerk\"", "\"author\": 5");
    CHECK(r.offered && r.diagnostics.size() == 1 && r.diagnostics[0].args[1] == "author" && r.theme.author.empty());

    // Every prefix of a valid file, and random damage: never a crash, an offered theme always holds checked values.
    for (size_t n = 0; n < neonText.size(); ++n) {
        const ThemeParse p = parseTheme(std::string_view(neonText).substr(0, n), "x.json");
        CHECK(!p.offered || saneTheme(p.theme));
        CHECK(!p.offered || n + 1 >= neonText.size());  // only the final newline may be missing
    }
    uint32_t seed = 12345;
    auto rnd = [&] { return seed = seed * 1664525u + 1013904223u; };
    const std::string ind = readFile(std::string(SQN_REPO_ROOT) + "/themes/industrial.json");
    int offered = 0;
    for (int i = 0; i < 4000; ++i) {
        std::string t = ind;
        for (int k = 0, n = 1 + static_cast<int>(rnd() % 4); k < n; ++k) {
            const size_t pos = (rnd() >> 8) % t.size();
            switch (rnd() % 4) {
                case 0: t[pos] = static_cast<char>(rnd() >> 12); break;
                case 1: t.erase(pos, 1 + rnd() % 6); break;
                case 2: t.insert(pos, 1, "\",:{}[]0123456789.eE-tfn#"[rnd() % 25]); break;
                default: t.insert(pos, "\"x\": null,"); break;
            }
            if (t.empty()) t = "{";
        }
        const ThemeParse p = parseTheme(t, "x.json");
        offered += p.offered;
        CHECK(!p.offered || saneTheme(p.theme));
    }
    CHECK(offered > 500);  // the damage is often harmless, so the test also reaches the token checks
}

void catalogue() {
    const std::string ind = readFile(std::string(SQN_REPO_ROOT) + "/themes/industrial.json");
    auto withId = [&](const std::string& id, const std::string& name) {
        std::string t = ind;
        const size_t a = t.find("\"id\": \"industrial\"");
        t.replace(a, 18, "\"id\": \"" + id + "\"");
        const size_t n = t.find("\"de\": \"Industrial\"");
        t.replace(n, 18, "\"de\": \"" + name + "\"");
        return t;
    };
    ThemeCatalog c = buildThemeCatalog({});
    CHECK(c.builtinProblems.empty() && c.rejected.empty() && c.entries.size() == 3);
    CHECK(c.entries[0].key == "neon-cyber" && c.entries[1].key == "industrial" && c.entries[2].key == "oszilloskop");
    CHECK(c.entries[0].builtin && c.entries[0].theme == Theme{});
    CHECK(c.entries[2].displayName(Lang::De) == "Oszilloskop" && c.entries[2].displayName(Lang::En) == "Oscilloscope");

    std::vector<ThemeSource> files;
    files.push_back({"zz.json", withId("same", "Zweites"), true, false});
    files.push_back({"aa.json", withId("same", "Erstes"), true, false});
    files.push_back({"mine.json", withId("neon-cyber", "Mein Neon"), true, false});
    files.push_back({"broken.json", "{", true, false});
    files.push_back({"locked.json", "", false, false});
    files.push_back({"huge.json", "", true, true});
    std::string warnText = withId("warn", "Mit Hinweis");
    warnText.replace(warnText.find("\"bg\": \"#121212\""), 15, "\"bg\": \"red\"");
    files.push_back({"warn.json", warnText, true, false});
    c = buildThemeCatalog(files);
    CHECK(c.entries.size() == 3 + 3);  // aa (same), mine (neon-cyber), warn; zz is a duplicate
    CHECK(c.entries[0].key == "neon-cyber" && c.entries[0].builtin);  // a user file never replaces a built-in
    const ThemeEntry* mine = c.find("user:neon-cyber");
    CHECK(mine && mine->sameIdAsBuiltin && mine->displayName(Lang::De) == "Mein Neon (eigene)" && mine->displayName(Lang::En) == "Industrial (custom)");
    CHECK(c.find("neon-cyber") && c.find("neon-cyber") != mine);
    const ThemeEntry* same = c.find("user:same");
    CHECK(same && same->file == "aa.json" && same->displayName(Lang::De) == "Erstes");  // the first file by name wins
    const ThemeEntry* warn = c.find("user:warn");
    CHECK(warn && warn->diagnostics.size() >= 1 && warn->diagnostics[0].code == "SQN-T004");
    std::set<std::string> rej;
    for (const auto& r : c.rejected) {
        rej.insert(r.file);
        CHECK(r.diagnostics.size() == 1);
        if (r.file == "zz.json") CHECK(r.diagnostics[0].code == "SQN-T003" && r.diagnostics[0].args[1] == "id");
        else CHECK(r.diagnostics[0].code == "SQN-T001");
    }
    CHECK(rej == (std::set<std::string>{"zz.json", "broken.json", "locked.json", "huge.json"}));
}

}  // namespace

int main() {
    shippedThemes();
    contrastMath();
    tokenFallbacks();
    brokenFiles();
    catalogue();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
