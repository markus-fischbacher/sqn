// Non-visual UI logic (package 8): diagnostic texts, error ranges, used knobs, built-in presets, the Init sound level.
#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <cstdio>
#include <set>
#include <string>

#include "sqn/preset_library.h"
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

#define CHECKM(cond, ...)                                                       \
    do {                                                                        \
        ++gChecks;                                                              \
        if (!(cond)) {                                                          \
            ++gFailures;                                                        \
            std::printf("FAIL %s:%d  %s   ", __FILE__, __LINE__, #cond);        \
            std::printf(__VA_ARGS__);                                           \
            std::printf("\n");                                                  \
        }                                                                       \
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

// What the simple view offers: only macros and an XY pad that change something.
void testUsedMacrosAndXy() {
    Session s{Document{}};
    s.execute(AddSlot{0, -1, SlotDoc{0, "", Role::Amp, "0.5 * t"}});
    CHECK(usedMacros(s.document()).empty() && !usesXyPad(s.document()));
    const SlotId id = s.document().slots[0].id;
    // read by a formula; "m9", "m0" and names that only contain m2 are not macros
    s.execute(makeFormulaEdit(s.document(), id, "m3 * m8 + m9 + m0 + xm2"));
    CHECK((usedMacros(s.document()) == std::vector<int>{2, 7}));
    // a binding to a knob nothing reads changes nothing; once the knob is read it does
    s.execute(makeFormulaEdit(s.document(), id, "0.5 * t"));
    CHECK(s.execute(BindMacro{4, 1, 0.0f, 1.0f}).ok);
    CHECK(usedMacros(s.document()).empty());
    s.execute(makeFormulaEdit(s.document(), id, "k5 * t"));
    CHECK((usedMacros(s.document()) == std::vector<int>{1}));
    // an effect control driven by a macro counts
    CHECK(s.execute(BindEffectMacro{0, 5, 0.0f, 1.0f}).ok);
    CHECK((usedMacros(s.document()) == std::vector<int>{1, 5}));
    // the XY pad: the position names count on their own, `xy` only with the four corners
    s.execute(makeFormulaEdit(s.document(), id, "xy_x * t"));
    CHECK(usesXyPad(s.document()));
    s.execute(makeFormulaEdit(s.document(), id, "xy * t"));
    CHECK(!usesXyPad(s.document()));
}

// SQN-P040: a warning when Amp reads nothing that changes after the release; never for a formula that can fall.
void testAmpNoRelease() {
    auto warns = [](const char* amp) {
        PatchDef p;
        p.slots = {{Role::Amp, amp}, {Role::Osc, "sin1(ph)", -1}};
        Session s(fromPatchDef(p));
        const bool w = s.status().ampNoRelease;
        CHECK(s.status().published && (!w || s.status().ampNote.code == "SQN-P040"));
        return w;
    };
    CHECK(warns("1"));
    CHECK(warns("0.5"));
    CHECK(warns("k1"));
    CHECK(warns("2.5e-1 * vel + m1"));
    CHECK(warns("clamp(vel * 1.5, 0.0, 1.0)"));
    CHECK(!warns("gate"));
    CHECK(!warns("gate + (1 - gate) * exp(-t_off * 8)"));
    CHECK(!warns("exp(-t * 3)"));
    CHECK(!warns("k1 * smooth(gate, 0.01)"));
    CHECK(!warns("(t < 1.0) * 1.0"));
    // no Amp slot at all: no warning
    PatchDef p;
    p.slots = {{Role::Osc, "sin1(ph)", -1}};
    Session s(fromPatchDef(p));
    CHECK(!s.status().ampNoRelease);
}

void testPresets() {
    std::set<std::string> ids;
    for (const BuiltinPreset& p : builtinPresets()) {
        CHECK(ids.insert(p.id).second);
        Session s(p.doc);
        CHECK(s.status().ok());
        CHECK(!s.status().ampNoRelease);  // no false SQN-P040 for a factory preset
        CHECK(validateDocument(p.doc).empty());
    }
    CHECK(builtinPresets().size() == 100 && builtinPresets().front().id == std::string("init"));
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

// Every start template compiles without a message and sounds at once (C2 for a second): the start choice never gives a silent patch.
void testTemplates() {
    const auto& list = builtinTemplates();
    CHECK(list.size() == 11 && list.back().id == std::string("empty"));
    std::set<std::string> ids;
    for (const BuiltinTemplate& t : list) {
        CHECK(ids.insert(t.id).second);
        CHECK(findTemplate(t.id) == &t);
        CHECK(validateDocument(t.doc).empty());
        std::ifstream f(std::string(SQN_REPO_ROOT) + "/presets/templates/" + t.id + kPatchFileExtension, std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        CHECK(parsePatch(ss.str()).ok && parsePatch(ss.str()).doc == t.doc);  // the embedded text is the file
        Synth synth;
        Session s(t.doc);
        CHECKM(s.status().ok(), "template %s: %zu slot problems", t.id, s.status().slots.size());
        CHECKM(!s.status().ampNoRelease, "template %s: false SQN-P040", t.id);
        synth.prepare(48000.0);
        synth.setPatch(compilePatch(toPatchDef(s.document())).patch);
        s.setSynth(&synth);
        synth.noteOn(36, 1.0f);
        float peak = 0.0f;
        bool finite = true;
        std::vector<float> l(512), r(512);
        for (int i = 0; i < 94; ++i) {
            synth.process(l.data(), r.data(), 512);
            for (int n = 0; n < 512; ++n) {
                finite = finite && std::isfinite(l[static_cast<size_t>(n)]) && std::isfinite(r[static_cast<size_t>(n)]);
                peak = std::max(peak, std::fabs(l[static_cast<size_t>(n)]));
            }
        }
        CHECKM(finite && peak > 0.02f && peak < 1.0f, "template %s peak %.4f", t.id, static_cast<double>(peak));
        s.setSynth(nullptr);
    }
    CHECK(findTemplate("nope") == nullptr);
}

// Factory presets and start templates (all but `empty`, which has nothing to control) give the simple view 2 to 4 named macros. At
// the stored positions every bound knob reads exactly the value the sound had before it got macros, so it sounds as before.
void testShippedMacros() {
    struct Sound {
        const char* id;
        std::vector<std::pair<int, float>> before;  // knob (1-based), the value the sound plays with
        int resonanceMacro = 0;                     // macro (1-based) that drives the filter resonance, 0 = none
        float resonance = 0.0f;                     // the resonance the sound plays with, if a macro drives it
    };
    const Sound sounds[] = {
        {"init", {{2, 0.3f}, {3, 12.0f}}},
        {"kick", {{1, 3.0f}, {5, 0.0f}}},
        {"bass", {{1, 1.5f}, {5, 12.0f}, {6, 20.0f}}, 1, 0.35f},
        {"arp", {{3, 24.0f}, {5, 0.7f}}},
        {"pad", {{1, 44.0f}, {2, 14.0f}, {4, 3.0f}}, 1, 0.15f},
        {"heartbeat", {{1, 1.25f}, {2, 0.035f}}},
        {"waterdrop", {{1, 6.0f}, {2, 9.0f}}},
        {"siren", {{1, 7.0f}, {2, 0.6f}, {3, 0.25f}}},
        {"arpeggio", {{1, 3.0f}, {2, 6.0f}, {3, 1.0f}}},
        {"rollercoaster", {{1, 12.0f}, {2, 0.3f}}},
        {"piano", {{1, 1.2f}, {2, 1.0f}}},
        {"distortion", {{1, 6.0f}, {2, 30.0f}}},
        {"inverse", {{1, 1.5f}, {3, 30.0f}}},
        {"gravity", {{1, 2.5f}, {2, 0.0f}}},
        {"finalboss", {{1, 6.0f}, {2, 1.8f}}},
    };
    std::vector<std::pair<std::string, const Document*>> shipped;
    // Init and the first four factory presets (programs 1-4): their macros were added to sounds that existed, so the values
    // before are checked here. The bank's macros: sqn_bank_tests (named and bound) and testBankMacros.
    for (const BuiltinPreset& p : builtinPresets())
        if (programOfPreset(kFactoryKeyPrefix + std::string(p.id)) <= 4) shipped.push_back({p.id, &p.doc});
    for (const BuiltinTemplate& t : builtinTemplates())
        if (std::string(t.id) != "empty") shipped.push_back({t.id, &t.doc});
    CHECK(shipped.size() == std::size(sounds));
    CHECK(findTemplate("empty")->doc.macroBindings.empty());
    for (const auto& [id, doc] : shipped) {
        const auto it = std::find_if(std::begin(sounds), std::end(sounds), [&](const Sound& s) { return id == s.id; });
        CHECKM(it != std::end(sounds), "%s: no expected values", id.c_str());
        if (it == std::end(sounds)) continue;
        std::set<int> used;
        for (const MacroBinding& b : doc->macroBindings) used.insert(b.macro);
        const MacroBind& res = doc->resonanceMacro;
        CHECKM(res.macro == it->resonanceMacro - 1, "%s: resonance macro %d", id.c_str(), res.macro + 1);
        if (res.macro >= 0) {
            used.insert(res.macro);
            // Bit for bit what the engine read before the binding: the setting, as a float.
            const float read = res.lo + doc->macros[static_cast<size_t>(res.macro)].value * (res.hi - res.lo);
            CHECKM(read == it->resonance && static_cast<float>(doc->setting(Setting::FilterResonance)) == it->resonance,
                   "%s: resonance reads %.9g, was %.9g", id.c_str(), static_cast<double>(read), static_cast<double>(it->resonance));
        }
        CHECKM(used.size() >= 2 && used.size() <= 4, "%s: %zu bound macros", id.c_str(), used.size());
        CHECK(doc->fxMacroBindings.empty());
        for (int m = 0; m < kNumMacros; ++m) {
            const ParamDoc& md = doc->macros[static_cast<size_t>(m)];
            CHECKM(used.count(m) == (md.name.empty() ? 0u : 1u), "%s: M%d named without a binding or bound without a name", id.c_str(), m + 1);
            CHECKM(md.value == md.def, "%s: M%d value and default differ", id.c_str(), m + 1);
        }
        CHECKM(doc->macroBindings.size() == it->before.size(), "%s: %zu bindings", id.c_str(), doc->macroBindings.size());
        for (const auto& [knob, value] : it->before) {
            const ParamDoc& k = doc->knobs[static_cast<size_t>(knob - 1)];
            const auto b = std::find_if(doc->macroBindings.begin(), doc->macroBindings.end(), [&](const MacroBinding& x) { return x.knob == knob - 1; });
            CHECKM(b != doc->macroBindings.end(), "%s: k%d is not bound", id.c_str(), knob);
            if (b == doc->macroBindings.end()) continue;
            const float read = b->lo + doc->macros[static_cast<size_t>(b->macro)].value * (b->hi - b->lo);
            CHECKM(read == value && k.value == value && k.def == value, "%s: k%d reads %.9g, stored %.9g, was %.9g", id.c_str(), knob,
                   static_cast<double>(read), static_cast<double>(k.value), static_cast<double>(value));
            CHECKM(std::min(b->lo, b->hi) >= k.min && std::max(b->lo, b->hi) <= k.max, "%s: k%d macro range leaves the knob range", id.c_str(), knob);
        }
    }
}

// The simple view shows the macros that move something (usedMacros): for every factory preset exactly its named ones.
void testBankMacros() {
    for (const BuiltinPreset& p : builtinPresets()) {
        std::vector<int> named;
        for (int m = 0; m < kNumMacros; ++m)
            if (!p.doc.macros[static_cast<size_t>(m)].name.empty()) named.push_back(m);
        CHECKM(named.size() >= 2 && named.size() <= 5 && usedMacros(p.doc) == named, "%s: %zu named, %zu used", p.id, named.size(), usedMacros(p.doc).size());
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
    testUsedKnobs();
    testUsedMacrosAndXy();
    testPresets();
    testBankMacros();
    testAmpNoRelease();
    testTemplates();
    testShippedMacros();
    testInitLevel();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
