// The user help (docs/help) as a whole:
//  - German and English have the same pages, the same heading structure, the same links and the same formula examples.
//  - Every error ID of the catalogue has its page in both languages.
//  - Every link leads to a page the plug-in ships (rules of src/plugin/CMakeLists.txt), and every guide page can be
//    reached from the first-steps page.
//  - Every formula written in a help page compiles and, put into a patch in its role, makes sound.
// Error pages show formulas that are wrong on purpose; error_catalog_test.cpp checks those.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "render_lib.h"
#include "sqn/error_catalog.h"
#include "sqn/formula.h"
#include "sqn/markdown.h"
#include "sqn/reference_catalog.h"
#include "sqn/session.h"
#include "sqn/ui_logic.h"

namespace fs = std::filesystem;
using namespace sqn;

namespace {
int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++gChecks;                                                                  \
        if (!(cond)) {                                                              \
            ++gFailures;                                                            \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                           \
    } while (0)

// Guide pages carry a translated file name; everything else is named the same in both languages.
const std::map<std::string, std::string> kEnglishName = {
    {"guide/erste-schritte.md", "guide/first-steps.md"}, {"guide/oberflaeche.md", "guide/screen.md"},
    {"guide/formeln-aendern.md", "guide/change-formula.md"}, {"guide/signalfluss.md", "guide/signal-flow.md"},
    {"guide/kein-ton.md", "guide/no-sound.md"}, {"guide/wuerfel.md", "guide/dice.md"},
    {"guide/diagnose.md", "guide/diagnostics.md"},
    {"guide/glossar.md", "guide/glossary.md"}, {"guide/bedienung.md", "guide/controls.md"},
    {"guide/ki-zugriff.md", "guide/ai-access.md"},
};
std::string english(const std::string& key) {
    const auto it = kEnglishName.find(key);
    return it == kEnglishName.end() ? key : it->second;
}

struct Page {
    std::string key;  // as the plug-in knows it: "SQN-P014.md", "errors/index.md", "guide/...", "reference/..."
    md::Document doc;
    bool shipped = true;  // the draft/ folders never go into the plug-in
};

std::map<std::string, Page> load(const std::string& lang) {
    std::map<std::string, Page> out;
    const fs::path root = fs::path(SQN_REPO_ROOT) / "docs" / "help" / lang;
    for (const auto& e : fs::recursive_directory_iterator(root)) {
        if (e.path().extension() != ".md") continue;
        std::ifstream f(e.path(), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        Page p;
        p.key = fs::relative(e.path(), root).generic_string();
        p.shipped = p.key.find("draft/") == std::string::npos;
        if (p.key.rfind("errors/SQN-", 0) == 0) p.key = p.key.substr(7);
        p.doc = md::parse(ss.str());
        out[p.key] = std::move(p);
    }
    return out;
}

template <class Fn>
void forEachSpans(const md::Block& b, Fn fn) {
    fn(b.spans);
    for (const auto& c : b.header) fn(c);
    for (const auto& row : b.rows)
        for (const auto& c : row) fn(c);
}

std::vector<std::string> links(const Page& p) {
    std::vector<std::string> out;
    for (const auto& b : p.doc.blocks)
        forEachSpans(b, [&](const md::Spans& spans) {
            for (const auto& s : spans)
                if (!s.link.empty() && !md::isExternal(s.link)) out.push_back(md::resolveLink(p.key, s.link));
        });
    return out;
}

std::vector<int> headings(const Page& p) {
    std::vector<int> out;
    for (const auto& b : p.doc.blocks)
        if (b.kind == md::Block::Kind::Heading) out.push_back(b.level);
    return out;
}

// Code spans that are notation, not something to type: placeholders (`f`, `n`), signatures, a piece to append, a
// sign of its own. Each one is listed by name, so a new formula is never skipped by accident.
const std::set<std::string> kNotation = {
    "freq / Samplerate", "freq / sample rate", "s(n\xe2\x88\x92" "1)", "s(n-1)", "* exp(-t * 3)", "phasor(f)", "sqr(ph, breite)", "sqr(ph, width)",
    "exp2(n / 12.0)", "log2(f / 440.0)", "x = r * x * (1 - x)", "0^y", "^",
};

// A code span or code block is a formula if it calls something or calculates. Names on their own (`t`, `k1`, `ph`) and
// the diagrams with arrows are not.
bool looksLikeFormula(const std::string& s) {
    if (kNotation.count(s)) return false;
    if (s.find("-->") != std::string::npos || s.find("  |") != std::string::npos) return false;
    for (size_t i = 1; i < s.size(); ++i)
        if (s[i] == '(' && (std::isalnum(static_cast<unsigned char>(s[i - 1])) || s[i - 1] == '_')) return true;
    for (const char* op : {" * ", " + ", " - ", " / ", " < ", " > ", "^"})
        if (s.find(op) != std::string::npos) return true;
    return false;
}

struct Example {
    std::string text, role;  // role: of a reference example, else empty (found by compiling)
    int slot = 0;
};

std::vector<Example> examples(const Page& p) {
    std::vector<Example> out;
    const bool error = p.key.rfind("SQN-", 0) == 0 || p.key.rfind("errors/", 0) == 0;
    if (error) return out;
    const ReferenceInfo* ref = nullptr;
    for (int i = 0; i < kReferenceCatalogSize; ++i)
        if (p.key == std::string("reference/") + kReferenceCatalog[i].name + ".md") ref = &kReferenceCatalog[i];
    for (const auto& b : p.doc.blocks) {
        if (b.kind == md::Block::Kind::Code) {
            std::string text;
            for (const auto& line : b.lines) text += (text.empty() ? "" : " ") + line;
            if (ref != nullptr && text == ref->exampleFormula)
                out.push_back({text, ref->exampleRole, ref->exampleSlot});
            else if (looksLikeFormula(text))
                out.push_back({text, "", 0});
            continue;
        }
        // The line with the call signature ("clamp(x, lo, hi)") names its arguments; it is not a formula to type.
        const std::string start = b.spans.empty() ? std::string() : b.spans.front().text;
        if (b.kind == md::Block::Kind::Bullet && (start.rfind("Schreibweise", 0) == 0 || start.rfind("Syntax", 0) == 0)) continue;
        forEachSpans(b, [&](const md::Spans& spans) {
            for (const auto& s : spans)
                if (s.code && looksLikeFormula(s.text)) out.push_back({s.text, "", 0});
        });
    }
    return out;
}

CompileOptions optionsFor(const std::string& role, int index) {
    CompileOptions o;
    o.slotIndex = index;
    o.allowPhase = role == "Osc";
    o.allowX = role == "Shaper";
    o.noteIndex = role == "NoteIndex";
    o.xSource = role == "Shaper" ? 0 : -1;
    o.morphLage.fill(0);
    o.xyLage = 0;
    return o;
}

Role roleOf(const std::string& r) {
    if (r == "Osc") return Role::Osc;
    if (r == "Pitch") return Role::Pitch;
    if (r == "Amp") return Role::Amp;
    if (r == "Filter") return Role::Filter;
    if (r == "Shaper") return Role::Shaper;
    if (r == "Gate") return Role::Gate;
    return Role::NoteIndex;
}

// A patch with the formula in its role. Slots before it are plain sines (for `s1`, morph nodes and the pad).
PatchDef patchFor(const std::string& formula, const std::string& role, int slot) {
    const std::string sine = "sin(tau * ph)";
    PatchDef p;
    if (role == "NoteIndex") p.slots.push_back({Role::NoteIndex, formula, -1});
    if (role == "Pitch" && slot <= 1) {
        p.slots.push_back({Role::Pitch, formula, -1});
        p.slots.push_back({Role::Osc, sine, 0});
    } else if (role == "Osc" && slot <= 1) {
        p.slots.push_back({Role::Osc, formula, -1});
    } else {
        const int before = std::max(1, slot - 1);
        for (int i = 0; i < before; ++i) p.slots.push_back({Role::Osc, sine, -1});
        if (role != "NoteIndex") p.slots.push_back({roleOf(role), formula, -1});
        if (role == "Pitch") p.slots.push_back({Role::Osc, sine, static_cast<int>(p.slots.size()) - 1});
    }
    if (role != "Amp") p.slots.push_back({Role::Amp, "gate", -1});
    if (formula.find("morph") != std::string::npos) {
        p.morphs[0].present = true;
        p.morphs[0].a = {false, 0};
        p.morphs[0].b = {false, p.slots.size() > 2 ? 1 : 0};
    }
    if (formula == "xy") {
        p.xy.corners = true;
        for (auto& c : p.xy.corner) c = {false, 0};
    }
    return p;
}

// Peak of one second of C3, with the knobs and macros at `turn` and the mod wheel up if `turn` > 0.
float peak(const PatchDef& def, float turn, bool& finite, std::string& error) {
    PatchDef p = def;
    p.knobs.fill(turn);
    const auto compiled = compilePatch(p);
    if (!compiled.errors.empty()) {
        error = compiled.errors.front().diag.message;
        return 0.0f;
    }
    render::Options o;
    o.tailSeconds = 0.2;
    o.macros.fill(turn);
    long long frames = 0;
    auto events = toEvents({{0.0, 1.0, 48, 100.0}}, o.sampleRate, &frames, o.tailSeconds);
    const auto a = render::renderEvents(p, events, frames, o, [turn](Synth& s) {
        if (turn > 0.0f) s.modWheel(127);
    });
    float m = 0.0f;
    finite = true;
    for (const auto* ch : {&a.l, &a.r})
        for (const float v : *ch) {
            finite &= std::isfinite(v);
            m = std::max(m, std::fabs(v));
        }
    return m;
}

void checkExample(const std::string& where, const Example& e) {
    std::vector<std::pair<std::string, int>> roles;
    if (!e.role.empty())
        roles.push_back({e.role, e.slot});
    else
        for (const char* r : {"Osc", "Pitch", "Amp", "Filter", "Shaper", "Gate", "NoteIndex"}) roles.push_back({r, 3});
    // Without a stated role: the roles the formula compiles in; `ph` means an Osc, `x` a Shaper.
    std::string why = "compiles in no role";
    for (const auto& [role, slot] : roles) {
        const auto c = compileFormula(e.text, optionsFor(role, slot - 1));
        if (!c.ok) {
            if (!c.errors.empty()) why = c.errors[0].message;
            continue;
        }
        const int at = !e.role.empty() ? e.slot : e.text.find("s1") != std::string::npos ? 2 : e.text.find("morph") != std::string::npos ? 3 : 1;
        bool finite = true;
        std::string error;
        const float p = peak(patchFor(e.text, role, at), 0.5f, finite, error);
        CHECK(finite);
        if (finite && p > 1.0e-3f) {  // -60 dBFS, the floor of the level meter
            ++gChecks;
            return;
        }
        why = error.empty() ? "silent as " + role : error;
    }
    ++gChecks;
    ++gFailures;
    std::printf("FAIL %s: `%s`: %s\n", where.c_str(), e.text.c_str(), why.c_str());
}
}  // namespace

int main() {
    const auto de = load("de"), en = load("en");

    // Same pages, same structure.
    std::set<std::string> deKeys, enKeys;
    for (const auto& [k, p] : de) deKeys.insert(english(k));
    for (const auto& [k, p] : en) enKeys.insert(k);
    for (const auto& k : deKeys)
        if (!enKeys.count(k)) std::printf("  only German: %s\n", k.c_str());
    for (const auto& k : enKeys)
        if (!deKeys.count(k)) std::printf("  only English: %s\n", k.c_str());
    CHECK(deKeys == enKeys);

    std::set<std::string> formulas;
    int compared = 0;
    for (const auto& [key, p] : de) {
        const auto it = en.find(english(key));
        if (it == en.end()) continue;
        ++compared;
        if (headings(p) != headings(it->second)) std::printf("  headings differ: %s\n", key.c_str());
        CHECK(headings(p) == headings(it->second));
        std::vector<std::string> a = links(p), b = links(it->second);
        for (auto& l : a) l = english(l);
        std::sort(a.begin(), a.end());
        std::sort(b.begin(), b.end());
        if (key.find("index.md") == std::string::npos) {  // the indexes are sorted by their translated titles
            if (a != b) std::printf("  links differ: %s\n", key.c_str());
            CHECK(a == b);
        }
        std::multiset<std::string> x, y;
        for (const auto& e : examples(p)) x.insert(e.text);
        for (const auto& e : examples(it->second)) y.insert(e.text);
        if (x != y) std::printf("  formula examples differ: %s\n", key.c_str());
        CHECK(x == y);
    }

    // Every error ID has its page.
    for (int i = 0; i < kErrorCatalogSize; ++i) {
        const std::string page = std::string(kErrorCatalog[i].code) + ".md";
        CHECK(de.count(page) == 1 && en.count(page) == 1);
    }

    // Links lead to shipped pages; the guide is connected.
    for (const auto* lang : {&de, &en}) {
        for (const auto& [key, p] : *lang) {
            if (!p.shipped) continue;
            for (const auto& target : links(p)) {
                const auto t = lang->find(target);
                const bool ok = t != lang->end() && t->second.shipped;
                if (!ok) std::printf("  dead link: %s -> '%s'\n", key.c_str(), target.c_str());
                CHECK(ok);
            }
        }
        std::set<std::string> seen;
        std::vector<std::string> open = {lang == &de ? "guide/erste-schritte.md" : "guide/first-steps.md"};
        while (!open.empty()) {
            const std::string k = open.back();
            open.pop_back();
            const auto it = lang->find(k);
            if (it == lang->end() || !seen.insert(k).second) continue;
            for (const auto& l : links(it->second)) open.push_back(l);
        }
        for (const auto& [key, p] : *lang)
            if (key.rfind("guide/", 0) == 0) {
                if (!seen.count(key)) std::printf("  not reachable from the first steps: %s\n", key.c_str());
                CHECK(seen.count(key) == 1);
            }
    }

    // Every formula example compiles and sounds.
    std::set<std::string> done;
    int found = 0;
    for (const auto* lang : {&de, &en})
        for (const auto& [key, p] : *lang)
            for (const auto& e : examples(p)) {
                ++found;
                if (done.insert(e.role + std::to_string(e.slot) + e.text).second) checkExample(key, e);
            }
    CHECK(found > 200);

    // What the help says about knobs: typing a number into a formula does not make a knob for it.
    const BuiltinTemplate* empty = findTemplate("empty");
    CHECK(empty != nullptr);
    if (empty != nullptr) {
        Session session(empty->doc);
        CHECK(usedKnobs(session.document()).empty());
        CHECK(session.execute(SetFormula{session.document().slots[1].id, "0.25 * sin(tau * ph)"}).ok);
        CHECK(usedKnobs(session.document()).empty());
    }

    std::printf("%d pages compared, %d formula examples (%zu different), %d checks, %d failures\n", compared, found, done.size(), gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
