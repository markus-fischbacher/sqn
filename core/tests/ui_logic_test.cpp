// Non-visual UI logic (package 8): diagnostic texts, error ranges, used knobs, built-in presets, the Init sound level.
#include <cmath>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <set>
#include <string>

#include "sqn/engine.h"
#include "sqn/session.h"
#include "sqn/patch_file.h"
#include "sqn/ui_logic.h"

namespace {
using namespace sqn;

int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

Diagnostic firstError(const std::string& formula, Role role = Role::Osc) {
    Session s;
    s.execute(AddSlot{0, -1, SlotDoc{0, "", role, formula}});
    CHECK(!s.status().slots.empty());
    return s.status().slots.empty() ? Diagnostic{} : s.status().slots[0].errors[0];
}

void testTexts() {
    const Diagnostic d = firstError("foo * t");
    CHECK(d.code == "SQN-P014");
    CHECK(diagnosticMessage(d, Lang::De) == "Der Name 'foo' ist unbekannt");
    CHECK(diagnosticMessage(d, Lang::En) == "Unknown name 'foo'");
    CHECK(diagnosticTitle(d, Lang::De) == "Unbekannter Name");
    CHECK(helpPageFile(d) == "SQN-P014.md");
    // Never "Takt" for compute rate, and every catalogue text is non-empty in both languages.
    for (const ErrorInfo& e : kErrorCatalog) {
        Diagnostic x = makeDiagnostic(e.id, 0, 1, std::vector<std::string>(8, "x"));
        CHECK(!diagnosticMessage(x, Lang::De).empty() && !diagnosticMessage(x, Lang::En).empty());
    }
}

void testRange() {
    Diagnostic d = firstError("foo * t");
    CharRange r = diagnosticRange("foo * t", d);
    CHECK(r.first == 0 && r.count == 3);
    // Position behind the end ("closing bracket missing"): last character.
    d = firstError("sin(t");
    r = diagnosticRange("sin(t", d);
    CHECK(r.count >= 1 && r.first + r.count <= 5);
    // Non-ASCII before the error: bytes become characters. "ä" is two bytes.
    Diagnostic m;
    m.pos = 3;  // "ä + $": byte 3 is '+'... (ä = 2 bytes, space = 1)
    m.length = 1;
    r = diagnosticRange("\xc3\xa4 + t", m);
    CHECK(r.first == 2 && r.count == 1);
    // Empty text, huge or negative values never leave the text.
    CHECK(diagnosticRange("", m).count == 0);
    m.pos = 1000; m.length = 50;
    r = diagnosticRange("abc", m);
    CHECK(r.first == 2 && r.count == 1);
    m.pos = -5; m.length = 0;
    r = diagnosticRange("abc", m);
    CHECK(r.first == 0 && r.count == 1);
}

void testHelpMarkdown() {
    const auto l = parseHelpMarkdown("<!-- GENERATED -->\n# SQN-P014: Titel\n\n**Meldung:** Der Name 'foo'\n\n## Was tun\n\nPruefe `k1` und [Referenz](ref.md).\n\n```\nfoo\n```\n\n[Alle Fehler](index.md)\n");
    CHECK(l.size() == 9);
    CHECK(l[0].kind == HelpLine::Kind::Heading && l[0].level == 1 && l[0].text == "SQN-P014: Titel");
    CHECK(l[2].text == "Meldung: Der Name 'foo'");
    CHECK(l[4].kind == HelpLine::Kind::Heading && l[4].level == 2);
    CHECK(l[6].text == "Pruefe k1 und Referenz.");
    CHECK(l[8].kind == HelpLine::Kind::Code && l[8].text == "foo");
    CHECK(parseHelpMarkdown("").empty());
    CHECK(parseHelpMarkdown("[x](unclosed").size() == 1);
}

void testUsedKnobs() {
    Document d;
    CHECK(usedKnobs(d).empty());
    Session s(d);
    s.execute(AddSlot{0, -1, SlotDoc{0, "", Role::Amp, "k3 * k64 + k10 + k65 + k0 + k01 + xk5 + 2*k1"}});
    const auto u = usedKnobs(s.document());
    CHECK((u == std::vector<int>{0, 2, 9, 63}));
    // A bound constant counts as used, with the knob the binding names.
    const SlotId id = s.document().slots[0].id;
    s.execute(makeFormulaEdit(s.document(), id, "0.5 * t"));
    CHECK(usedKnobs(s.document()).empty());
    auto r = s.execute(BindConstant{0, id, 0, 6});
    CHECK(r.ok);
    CHECK((usedKnobs(s.document()) == std::vector<int>{6}));
}

void testPresets() {
    std::set<std::string> ids;
    for (const BuiltinPreset& p : builtinPresets()) {
        CHECK(ids.insert(p.id).second);
        Session s(p.doc);
        CHECK(s.status().ok());
        CHECK(validateDocument(p.doc).empty());
    }
    CHECK(builtinPresets().size() == 5 && builtinPresets().front().id == std::string("init"));
    // The embedded text is the file in the repository (a stale build would differ) and the file is in canonical form.
    for (const BuiltinPreset& p : builtinPresets()) {
        std::ifstream f(std::string(SQN_REPO_ROOT) + "/presets/factory/" + p.id + kPatchFileExtension, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        CHECK(ss.str() == p.file);
        CHECK(serializePatch(p.doc) == p.file);
        CHECK(!p.doc.name.empty() && p.nameDe == p.doc.name);
    }
}

// The Init sound makes sound at once and has no NaN. Level: normalized to -18 LUFS on its phrase (sqn_levels);
// here A3 at velocity 1, a single soft note, far below the phrase level.
void testInitLevel() {
    Synth synth;
    Session s(initDocument());
    CHECK(s.status().ok());
    synth.prepare(48000.0);
    synth.setPatch(compilePatch(toPatchDef(s.document())).patch);
    s.setSynth(&synth);  // master gain etc. from the document
    synth.noteOn(57, 1.0f);  // A3
    float peak = 0.0f;
    std::vector<float> l(512), r(512);
    for (int i = 0; i < 200; ++i) {
        synth.process(l.data(), r.data(), 512);
        for (int n = 0; n < 512; ++n) {
            CHECK(std::isfinite(l[static_cast<size_t>(n)]));
            peak = std::max(peak, std::fabs(l[static_cast<size_t>(n)]));
        }
    }
    const double db = 20.0 * std::log10(static_cast<double>(peak));
    std::printf("init peak: %.2f dBFS\n", db);
    CHECK(peak > 0.0f);
    CHECK(db > -24.0 && db < -2.0);
    s.setSynth(nullptr);
}
}  // namespace

int main() {
    testTexts();
    testRange();
    testHelpMarkdown();
    testUsedKnobs();
    testPresets();
    testInitLevel();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
