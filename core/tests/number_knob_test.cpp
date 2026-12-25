// "Turn number into a knob" (number_knob.h): the rules, and the promise that the sound stays bit-identical, checked by
// turning every number of every factory preset and template into a knob, one at a time.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "render_lib.h"
#include "sqn/number_knob.h"
#include "sqn/patch_file.h"
#include "sqn/session.h"

using namespace sqn;
namespace fs = std::filesystem;

namespace {

int failures = 0;
#define CHECK_AT(x, what) \
    do { \
        if (!(x)) ++failures, std::printf("FAIL %s:%d %s: %s\n", __FILE__, __LINE__, #x, std::string(what).c_str()); \
    } while (false)
#define CHECK(x) CHECK_AT(x, "")

Document doc(std::vector<std::pair<Role, std::string>> slots) {
    Document d;
    SlotId id = 1;
    for (auto& [role, f] : slots) {
        SlotDoc s;
        s.id = id++, s.role = role, s.formula = f;
        d.slots.push_back(s);
    }
    return d;
}

render::Audio play(const Document& d, int note = 48) {
    long long frames = 0;
    std::vector<render::Note> notes = {{0.01, 0.35, note, 110}, {0.2, 0.3, note + 7, 80}};
    const auto ev = render::toEvents(notes, 48000.0, &frames, 0.25);
    render::Options o;
    o.settled = true;
    for (size_t i = 0; i < o.macros.size(); ++i) o.macros[i] = d.macros[i].value;
    return render::renderEvents(toPatchDef(d), ev, frames, o, [&](Synth& s) { applyEngineSettings(d, s); });
}

bool same(const render::Audio& a, const render::Audio& b) {
    return a.l.size() == b.l.size() && std::memcmp(a.l.data(), b.l.data(), a.l.size() * sizeof(float)) == 0 &&
           std::memcmp(a.r.data(), b.r.data(), a.r.size() * sizeof(float)) == 0;
}

Document applied(const Document& d, const NumberKnobPlan& p) {
    Document next = d;
    const CommandResult r = applyCommand(next, *p.command);
    CHECK(r.ok && r.changed);
    return next;
}

// Turns one number and, if SQN allows it, proves the sound.
NumberKnobPlan turn(const Document& d, int slot, int number, const render::Audio* before = nullptr, const std::string& what = {}) {
    const NumberKnobPlan p = planNumberKnob(d, d.slots[static_cast<size_t>(slot)].id, number);
    const std::string where = what + " slot " + std::to_string(slot + 1) + " '" + d.slots[static_cast<size_t>(slot)].formula + "' number " + std::to_string(number);
    if (p.issue != NumberKnobIssue::None) {
        CHECK_AT(!p.command, where);
        return p;
    }
    const Document next = applied(d, p);
    const ParamDoc& k = next.knobs[static_cast<size_t>(p.knob)];
    CHECK_AT(k.value == p.value && k.def == p.value && k.name.empty(), where);
    CHECK_AT(mapFromNorm(k.min, k.max, mapToNorm(k.min, k.max, k.value)) == k.value, where);  // what the host gives back
    CHECK_AT(same(before ? *before : play(d), play(next)), where);
    return p;
}

void rules() {
    Document d = doc({{Role::Osc, "sin(tau * ph) * 0.5 + (-0.25) * sin(tau * ph * 3) - 0.1"}, {Role::Amp, "gate * 0.8"}});
    CHECK(numberAt(d.slots[0].formula, d.slots[0].formula.find("0.5")) == 0);
    CHECK(numberAt(d.slots[0].formula, d.slots[0].formula.find("0.5") + 3) == 0);
    CHECK(numberAt(d.slots[0].formula, 0) == -1);
    CHECK(numberAt("k12 + s1", 1) == -1);  // the digits of a name are no number
    for (int n = 0; n < 4; ++n) CHECK(turn(d, 0, n).issue == NumberKnobIssue::None);
    {
        const NumberKnobPlan p = turn(d, 0, 1);  // the unary minus stays in front of the knob
        CHECK_AT(p.formula.find("(-k1)") != std::string::npos, p.formula);
        const Document next = applied(d, p);
        CHECK(next.knobs[0].value == 0.25f && next.knobs[0].min == 0.0f && next.knobs[0].max == 1.0f);
    }
    // ranges: the rule of rangeFor, and the power of two where the host's 0..1 would not give the number back
    for (const char* n : {"0", "1", "7.5", "440", "12345.678", "999999"}) {
        const Document x = doc({{Role::Osc, std::string("sin(tau * ph) * 0.001 * ") + n}});
        CHECK_AT(turn(x, 0, 1).issue == NumberKnobIssue::None, n);
    }
    CHECK(turn(doc({{Role::Osc, "sin(tau * ph) * 0.0 + 2000000.0 * 0.0"}}), 0, 1).issue == NumberKnobIssue::TooLarge);

    // powers: a whole exponent from 0 to 4 is multiplied out, so it stays a number; any other exponent may become a knob
    for (const char* f : {"sin(tau * ph) ^ 2", "sin(tau * ph) ^ 3", "pow(sin(tau * ph), 4)", "sin(tau * ph) ^ 1", "sin(tau * ph) ^ 0"}) {
        const Document x = doc({{Role::Osc, f}});
        CHECK_AT(turn(x, 0, 0).issue == NumberKnobIssue::Calculation, f);
    }
    CHECK(turn(doc({{Role::Osc, "abs(sin(tau * ph)) ^ 2.5"}}), 0, 0).issue == NumberKnobIssue::None);
    turn(doc({{Role::Osc, "0.7 ^ 2 * sin(tau * ph)"}}), 0, 0);
    turn(doc({{Role::Osc, "(2 * pi) * ph"}}), 0, 0);
    // state operators and functions with several arguments
    for (const char* f : {"delay(sin(tau * ph), 0.01)", "smooth(saw(ph), 0.002)", "clamp(saw(ph) * 3, -0.5, 0.5)", "hold(noise(), frac(t * 100.0) < 0.5)",
                          "randstep(8.0) * sin(tau * ph)"}) {
        const Document x = doc({{Role::Osc, f}});
        for (int n = 0; n < static_cast<int>(scanFormula(f).literals.size()); ++n) CHECK_AT(turn(x, 0, n).issue == NumberKnobIssue::None, f);
    }

    // a Shaper keeps its oversampling
    {
        const Document x = doc({{Role::Osc, "sin(tau * ph)"}, {Role::Shaper, "tanh(x * 2.0)"}});
        const NumberKnobPlan p = turn(x, 1, 0);
        CHECK(p.issue == NumberKnobIssue::None && p.pinnedOversampling);
        CHECK(applied(x, p).slots[1].oversample == 2);
    }
    // a broken formula, a broken formula elsewhere, a number that already has a knob, no number
    CHECK(turn(doc({{Role::Osc, "sin(0.5"}}), 0, 0).issue == NumberKnobIssue::FormulaError);
    CHECK(turn(doc({{Role::Osc, "sin(tau * ph) * 0.5"}, {Role::Amp, "gate *"}}), 0, 0).issue == NumberKnobIssue::None);
    CHECK(turn(doc({{Role::Osc, "sin(tau * ph)"}}), 0, 0).issue == NumberKnobIssue::NoNumber);
    {
        Document x = doc({{Role::Osc, "sin(tau * ph) * 0.5 + 0.25 * saw(ph)"}});
        x.knobs[7].value = 0.25f, x.knobs[7].def = 0.25f;
        x.bindings.push_back({1, 1, 1, 7});
        CHECK(turn(x, 0, 1).issue == NumberKnobIssue::AlreadyKnob);
        const NumberKnobPlan p = turn(x, 0, 0);  // the binding behind moves up
        CHECK(p.issue == NumberKnobIssue::None);
        const Document next = applied(x, p);
        CHECK(next.bindings.size() == 1 && next.bindings[0].ordinal == 0 && next.bindings[0].knob == 7);
    }
    // the free knob: the lowest one that nothing reads, drives, locks and nobody changed
    {
        Document x = doc({{Role::Osc, "sin(tau * ph) * k1 * 0.5"}});
        x.locks.knobs = {1};
        x.knobs[2].name = "Mine";
        x.macroBindings.push_back({3, 0, 0.0f, 1.0f});
        x.knobs[0].value = 1.0f;
        const NumberKnobPlan p = turn(x, 0, 0);
        CHECK(p.issue == NumberKnobIssue::None && p.knob == 4);
        for (int k = 0; k < kNumKnobs; ++k) x.knobs[static_cast<size_t>(k)].name = "n";
        CHECK(turn(x, 0, 0).issue == NumberKnobIssue::NoFreeKnob);
    }
    // morph nodes: the sound stays, or SQN says no
    {
        Document x = doc({{Role::Osc, "sin(tau * ph) * 0.5"}, {Role::Osc, "sin(tau * ph) * 0.5"}, {Role::Amp, "gate"}});
        x.morphs[0].present = true;
        x.morphs[0].a = {false, 1}, x.morphs[0].b = {false, 2};
        x.morphs[0].pos.value = 0.4f;
        x.slots.push_back({4, "", Role::Shaper, "morph1", 0, 0, true, false});
        const NumberKnobPlan p = turn(x, 0, 0);
        CHECK(p.issue == NumberKnobIssue::None);
        CHECK(applied(x, p).morphs[0].mix == MixKind::Linear);  // the same forms were mixed linearly, and still are
        x.morphs[0].method = NodeMethod::Params;
        CHECK(turn(x, 0, 0).issue == NumberKnobIssue::MorphShape);
    }
    // one undo step, and undo gives the document back
    {
        Session s(doc({{Role::Osc, "sin(tau * ph) * 0.5"}}));
        const Document before = s.document();
        const NumberKnobPlan p = planNumberKnob(before, before.slots[0].id, 0);
        CHECK(p.command && s.execute(*p.command).changed);
        CHECK(s.document().slots[0].formula == "sin(tau * ph) * k1");
        CHECK(s.undo().ok && s.document() == before && !s.canUndo());
        CHECK(s.redo().ok && s.document().slots[0].formula == "sin(tau * ph) * k1");
    }
}

void presets() {
    std::map<NumberKnobIssue, int> count;
    int files = 0, numbers = 0;
    for (const char* sub : {"factory", "templates"}) {
        std::vector<fs::path> list;
        for (const auto& e : fs::directory_iterator(fs::path(SQN_REPO_ROOT) / "presets" / sub))
            if (e.path().extension() == kPatchFileExtension) list.push_back(e.path());
        std::sort(list.begin(), list.end());
        for (const fs::path& file : list) {
            std::ifstream in(file, std::ios::binary);
            const std::string bytes((std::istreambuf_iterator<char>(in)), {});
            const ParseResult r = parsePatch(bytes);
            CHECK_AT(r.ok, file.string());
            if (!r.ok) continue;
            ++files;
            const render::Audio before = play(r.doc);
            for (int s = 0; s < static_cast<int>(r.doc.slots.size()); ++s) {
                const int n = static_cast<int>(scanFormula(r.doc.slots[static_cast<size_t>(s)].formula).literals.size());
                for (int i = 0; i < n; ++i, ++numbers) {
                    const NumberKnobPlan p = turn(r.doc, s, i, &before, file.filename().string());
                    ++count[p.issue];
                    if (p.issue != NumberKnobIssue::None && p.issue != NumberKnobIssue::AlreadyKnob)
                        std::printf("  %s slot %d number %s: refused (%d)\n", file.filename().string().c_str(), s + 1, p.number.c_str(), static_cast<int>(p.issue));
                }
            }
        }
    }
    std::printf("presets and templates: %d files, %d numbers", files, numbers);
    for (const auto& [issue, n] : count) std::printf(", issue %d: %d", static_cast<int>(issue), n);
    std::printf("\n");
    CHECK(files > 40 && count[NumberKnobIssue::None] > 100);
    CHECK(count[NumberKnobIssue::FormulaError] == 0 && count[NumberKnobIssue::NoNumber] == 0);
}

}  // namespace

int main() {
    rules();
    presets();
    std::printf("number knob tests: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
