// Tests of the cost rule (cost.h, SPEC "Rechenkosten und Stimmenzahl"): the estimate is deterministic and well behaved,
// worst-case patches get fewer voices or are rejected, reference patches keep 32 voices, the Synth plays at most the
// allowed number of voices (also after a patch swap, with unison), the Session reports a yellow message with an ID.
//
// The calibration against the real engine is NOT done here (timing is too noisy for CI): `sqn_bench --cost` does that
// locally. These tests pin the model numbers, so changing a weight is a visible decision (update the golden values).
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "worst_case.h"
#include "sqn/cost.h"
#include "sqn/engine.h"
#include "sqn/patches.h"
#include "sqn/session.h"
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
#define CHECK_NEAR(a, b, tol)                                                                              \
    do {                                                                                                   \
        ++gChecks;                                                                                         \
        if (!(std::fabs((a) - (b)) <= (tol))) {                                                            \
            ++gFailures;                                                                                   \
            std::printf("FAIL %s:%d  %s = %.6f, expected %.6f\n", __FILE__, __LINE__, #a, (double)(a), (double)(b)); \
        }                                                                                                  \
    } while (0)

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {}
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    int below(int n) { return n <= 0 ? 0 : static_cast<int>(next() % static_cast<uint64_t>(n)); }
};

// ---- patches

// 8 slots at the per-slot limits (256 nodes each), like `sqn_bench --worst-case`.
PatchDef worstPatch(const std::vector<Role>& roles, bool expensive, int os) {
    PatchDef p;
    p.name = "worst";
    p.skipCostRejection = true;
    int pitchSlot = -1;
    for (size_t s = 0; s < roles.size(); ++s) {
        if (roles[s] == Role::Pitch && pitchSlot < 0) pitchSlot = static_cast<int>(s);
        worst::Gen g(expensive ? worst::kExpensive : worst::kCheap, static_cast<int>(s), roles[s] == Role::Osc);
        SlotDef sd;
        sd.role = roles[s];
        sd.formula = g.build(kMaxNodes);
        if (roles[s] == Role::Osc) sd.pitchSource = pitchSlot;
        if (roles[s] == Role::Shaper) sd.oversample = os;
        p.slots.push_back(sd);
    }
    for (int i = 0; i < kNumKnobs; ++i) p.knobs[static_cast<size_t>(i)] = 0.3f + 0.07f * static_cast<float>(i % 11);
    return p;
}
const std::vector<Role> kRealistic = {Role::Pitch, Role::Pitch, Role::Osc, Role::Shaper, Role::Amp, Role::Filter, Role::Gate, Role::Pitch};
const std::vector<Role> kAllShaper = {Role::Osc,    Role::Shaper, Role::Shaper, Role::Shaper,
                                      Role::Shaper, Role::Shaper, Role::Shaper, Role::Shaper};

// n different pow terms on a Shaper input (about 78 model ns each at 8x), as a balanced sum (depth limit).
std::string powSum(const char* in, int n) {
    std::vector<std::string> t;
    for (int i = 1; i <= n; ++i) t.push_back(std::string("pow(abs(") + in + ") + " + std::to_string(i * 13) + ".5, 1.3)");
    while (t.size() > 1) {
        std::vector<std::string> next;
        for (size_t i = 0; i + 1 < t.size(); i += 2) next.push_back("(" + t[i] + " + " + t[i + 1] + ")");
        if (t.size() % 2) next.push_back(t.back());
        t = std::move(next);
    }
    return t[0];
}
// Costs about n * 78 model ns per voice: a few voices fit, not 32.
PatchDef heavyPatch(int terms) {
    PatchDef p;
    p.name = "heavy";
    p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, powSum("s1", terms), -1, 8, true}};
    return p;
}

std::unique_ptr<Patch> compiled(const PatchDef& d) {
    auto r = compilePatch(d);
    if (!r.patch) std::printf("patch %s does not compile: %s\n", d.name.c_str(), r.errors.empty() ? "?" : r.errors[0].diag.message.c_str());
    return std::move(r.patch);
}

int soundingVoices(const Synth& s) {
    int n = 0;
    for (int i = 0; i < s.voicePoolSize(); ++i) {
        const VoiceInfo v = s.voiceInfo(i);
        n += (v.active && !v.fading) ? 1 : 0;
    }
    return n;
}

void run(Synth& s, int blocks) {
    std::vector<float> l(128), r(128);
    for (int b = 0; b < blocks; ++b) {
        s.process(l.data(), r.data(), 128);
        for (int i = 0; i < 128; ++i) CHECK(std::isfinite(l[static_cast<size_t>(i)]) && std::isfinite(r[static_cast<size_t>(i)]));
    }
}

// ---- tests

void testGolden() {
    // The model numbers (ns per voice and sample, with the safety factor). A change of a weight changes these.
    const struct { const char* name; double cost; } ref[] = {{"kick", 50.197500}, {"bass", 53.381563}, {"pad", 37.382188}};
    const std::vector<PatchDef> refs = referencePatches();
    for (const auto& g : ref) {
        const PatchDef* d = findPatch(refs, g.name);
        CHECK(d != nullptr);
        auto p = compiled(*d);
        const cost::Estimate e = cost::estimate(*p);
        CHECK_NEAR(e.perVoice, g.cost, 1e-4);
        CHECK(e.maxVoices == kProductPolyphony && !e.rejected);  // reference patches keep full polyphony
        CHECK(p->maxVoices == kProductPolyphony && p->costPerVoice == e.perVoice);
    }
    // Worst cases of `sqn_bench --worst-case` (they use the same formula generator).
    const struct { const char* name; std::vector<Role> roles; bool expensive; int os; double cost; int voices; } worstCases[] = {
        {"cheap realistic 4x", kRealistic, false, 4, 357.125313, 14},
        {"expensive realistic 4x", kRealistic, true, 4, 2507.963125, 2},
        {"expensive 1 Osc + 7 Shaper 8x", kAllShaper, true, 8, 27478.560000, 0},
    };
    for (const auto& w : worstCases) {
        auto p = compiled(worstPatch(w.roles, w.expensive, w.os));
        const cost::Estimate e = cost::estimate(*p);
        CHECK_NEAR(e.perVoice, w.cost, 1e-4);
        CHECK(e.maxVoices == w.voices);
        CHECK(e.rejected == (w.voices == 0));
    }
}

void testDeterministic() {
    // Same patch -> the same bits, whatever else happened before (no state, no clock, no machine data).
    const PatchDef d = worstPatch(kRealistic, true, 4);
    const double a = cost::estimate(*compiled(d)).perVoice;
    for (int i = 0; i < 3; ++i) CHECK(cost::estimate(*compiled(d)).perVoice == a);
    CHECK(cost::voicesFor(0.0) == kProductPolyphony);
    CHECK(cost::voicesFor(cost::kBudget / 32.0) == 32);
    CHECK(cost::voicesFor(cost::kBudget / 32.0 * 1.0001) == 31);
    CHECK(cost::voicesFor(cost::kBudget) == 1);
    CHECK(cost::voicesFor(cost::kBudget * 1.0001) == 0);
    CHECK(cost::voicesFor(1e-9) == kProductPolyphony);
}

void testRejection() {
    // Two 8x Shaper slots with 36 pow each: one voice is over the whole budget.
    PatchDef d;
    d.name = "too much";
    d.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, powSum("s1", 36), -1, 8, true}, {Role::Shaper, powSum("s2", 36), -1, 8, true}};
    const auto r = compilePatch(d);
    CHECK(!r.patch);
    CHECK(r.errors.size() == 1 && r.errors[0].diag.id == ErrorId::PatchTooExpensive);
    CHECK(r.errors[0].diag.code == "SQN-P033");
    CHECK(r.errors[0].slot == 1 || r.errors[0].slot == 2);  // the slot with the largest share (the first one, equal shares)
    d.skipCostRejection = true;  // measurement mode: the patch exists, with one voice
    auto p = compiled(d);
    CHECK(p && p->maxVoices == 1 && p->costPerVoice > cost::kBudget);
    // The whole worst cases of the bench are rejected or limited, never accepted with 32 voices.
    CHECK(compiled(worstPatch(kAllShaper, false, 4))->maxVoices < 8);
}

void testEngineCap() {
    auto make = [] { return compiled(heavyPatch(8)); };
    const int limit = make()->maxVoices;
    CHECK(limit >= 2 && limit < 16);

    Synth s;
    s.prepare(48000.0);
    s.setPatch(make());
    s.setPolyphony(32);
    for (int n = 0; n < 32; ++n) s.noteOn(30 + n, 0.8f);
    run(s, 5);  // fades of the stolen voices (2 ms) are over
    CHECK(soundingVoices(s) == limit);
    CHECK(s.effectivePolyphony() == limit);

    // Lowering the user's polyphony below the limit still works, raising it again returns to the limit.
    s.setPolyphony(1);
    run(s, 5);
    CHECK(soundingVoices(s) == 1 && s.effectivePolyphony() == 1);
    s.setPolyphony(32);
    for (int n = 0; n < 32; ++n) s.noteOn(50 + n, 0.8f);
    run(s, 5);
    CHECK(soundingVoices(s) == limit);

    // Measurements may switch the rule off.
    Synth m;
    m.prepare(48000.0);
    m.setPatch(make());
    m.setCostLimit(false);
    m.setPolyphony(32);
    for (int n = 0; n < 32; ++n) m.noteOn(30 + n, 0.8f);
    run(m, 5);
    CHECK(soundingVoices(m) == 32);

    // Unison voices count: a note takes at most `limit` voices.
    PatchDef u = heavyPatch(8);
    u.unison = 8;
    u.unisonDetuneCents = 10.0f;
    u.unisonWidth = 0.5f;
    Synth us;
    us.prepare(48000.0);
    us.setPatch(compiled(u));
    us.setPolyphony(32);
    for (int n = 0; n < 6; ++n) us.noteOn(40 + n, 0.8f);
    run(us, 5);
    CHECK(soundingVoices(us) <= us.currentPatch()->maxVoices);

    // A cheap patch keeps what the user set.
    Synth c;
    c.prepare(48000.0);
    c.setPatch(compiled(kickPatch()));
    c.setPolyphony(32);
    for (int n = 0; n < 40; ++n) c.noteOn(20 + n, 0.8f);
    run(c, 2);
    CHECK(soundingVoices(c) == 32);
}

void testSampleRates() {
    // The cap scales with 48000 / rate; validity does not.
    const double c = cost::kBudget / 20.0;  // 20 voices at 48 kHz
    CHECK(cost::voicesAtRate(c, 48000.0) == 20);
    CHECK(cost::voicesAtRate(c, 44100.0) == 21);
    CHECK(cost::voicesAtRate(c, 96000.0) == 10);
    CHECK(cost::voicesAtRate(c, 192000.0) == 5);
    CHECK(cost::voicesAtRate(cost::kBudget, 192000.0) == 1);  // valid at 48 kHz: at least one voice at any rate
    CHECK(cost::voicesAtRate(0.001, 192000.0) == kProductPolyphony);
    auto heavy = [] { return compiled(heavyPatch(8)); };
    const int at48 = heavy()->maxVoices;
    CHECK(compilePatch(heavyPatch(8)).patch != nullptr);  // compile result does not depend on any rate
    for (double sr : {44100.0, 48000.0, 96000.0, 192000.0}) {
        const int expect = cost::voicesAtRate(heavy()->costPerVoice, sr);
        Synth s;
        s.prepare(sr);
        s.setPatch(heavy());
        s.setPolyphony(32);
        for (int n = 0; n < 32; ++n) s.noteOn(30 + n, 0.8f);
        run(s, 8);
        CHECK(s.effectivePolyphony() == expect && soundingVoices(s) == expect);
        Session ses(fromPatchDef(heavyPatch(8)));
        ses.setSampleRate(sr);
        CHECK(ses.status().cost.maxVoices == expect);
    }
    CHECK(cost::voicesAtRate(heavy()->costPerVoice, 96000.0) <= at48 / 2 + 1);
    // A Session with a Synth takes the rate from it and follows changes (status change, listeners told).
    Synth s;
    s.prepare(96000.0);
    Session ses(fromPatchDef(heavyPatch(8)));
    ses.setSynth(&s);
    const int m96 = ses.status().cost.maxVoices;
    CHECK(m96 == cost::voicesAtRate(heavy()->costPerVoice, 96000.0));
    struct L : Listener {
        uint32_t mask = 0;
        void documentChanged(const ChangeInfo& i) override { mask = i.mask; }
    } l;
    ses.addListener(&l);
    ses.setSampleRate(48000.0);
    CHECK(ses.status().cost.maxVoices == at48 && (l.mask & ChangeStatus) != 0);
}

void testPatchSwap() {
    PatchExchange ex;
    Synth s;
    s.prepare(48000.0);
    s.attachExchange(&ex);
    s.setPolyphony(32);
    ex.publish(compiled(kickPatch()));
    run(s, 1);
    for (int n = 0; n < 24; ++n) s.noteOn(30 + n, 0.8f);
    run(s, 2);
    CHECK(soundingVoices(s) == 24);
    auto heavy = compiled(heavyPatch(8));
    const int limit = heavy->maxVoices;
    ex.publish(std::move(heavy));
    run(s, 5);  // the new patch comes in at the start of the call, voices above its limit fade out
    CHECK(soundingVoices(s) == limit);
    for (int n = 0; n < 10; ++n) s.noteOn(60 + n, 0.8f);
    run(s, 5);
    CHECK(soundingVoices(s) == limit);
}

// presets/test/heavy.sqnpatch is used by Maxx's test protocol (step 6): it must parse and trigger the yellow cost message.
void testHeavyTestPatch() {
    std::ifstream f(std::string(SQN_REPO_ROOT) + "/presets/test/heavy.sqnpatch");
    std::stringstream buf;
    buf << f.rdbuf();
    CHECK(!buf.str().empty());
    Session s(initDocument());
    s.setSampleRate(48000.0);
    CHECK(s.loadFromBytes(buf.str()).ok);
    const CompileStatus& st = s.status();
    CHECK(st.published && st.slots.empty());
    CHECK(st.cost.limited && st.cost.maxVoices >= 1 && st.cost.maxVoices < 32);
    CHECK(st.limitNote.code == "SQN-P034");
}

// E12 (2026-12-28): the weights of the functions were lowered. Every one stays at least twice (with the safety factor)
// what one instruction was measured to cost on the M3 Pro (ns per voice and sample, `sqn_bench --cost-ops`, 48
// distinct terms each; docs/messwerte-phase5.md, 1a), so the worst admitted patch does not come from them.
void testWeightsAboveMeasured() {
    const struct { Op op; double measured; } fns[] = {
        {Op::Sin, 0.96}, {Op::Cos, 1.00}, {Op::Tanh, 1.31}, {Op::Exp, 0.98}, {Op::Exp2, 0.88}, {Op::Log, 0.76},
        {Op::Log2, 0.78}, {Op::Sin1, 1.48}, {Op::Cos1, 1.50}, {Op::Arcsin, 1.39}, {Op::Arccos, 1.30}, {Op::Arctan, 0.97},
        {Op::Mtof, 1.02}, {Op::Ftom, 0.96}, {Op::Db, 0.88}, {Op::Floor, 0.27}, {Op::Ceil, 0.29}, {Op::Round, 0.43},
        {Op::Frac, 0.28}, {Op::Tri, 0.43}, {Op::Saw, 0.35}};
    for (const auto& f : fns) CHECK(cost::opCost(f.op).audio * cost::model().safety >= 2.0 * f.measured);
    // No room there (measured about as high as the table): not lowered.
    CHECK(cost::opCost(Op::Pow).audio >= 9.5 && cost::opCost(Op::Tan).audio >= 8.3);
    CHECK(cost::opCost(Op::TanhAdaa).audio >= 7.5 && cost::opCost(Op::ClampAdaa).audio >= 3.8);
}

// Every shipped sound keeps at least the voices it had in the first beta (v0.3.0-beta.1); limits below 32 are pinned.
void testShippedVoiceLimits() {
    const struct { const char* file; int beta, now; } limited[] = {
        {"factory/cellar-weather", 18, 19},      {"factory/golden-mist", 31, 32},     {"factory/grim-swirl", 24, 27},
        {"factory/jaw-motor", 28, 32},           {"factory/last-bounce", 31, 32},     {"factory/tin-lid", 28, 32},
        {"factory/triple-lift", 29, 31},         {"factory/wide-dawn", 29, 30},       {"science-draft/bandlimited-saw", 18, 27},
        {"science-draft/shepard-riser", 19, 27}, {"templates/shepard-riser", 19, 27}, {"test/heavy", 8, 8},
        // Factory presets added after the beta (programs 35 and up): no beta value, the measured limit in both columns.
        {"factory/bridge-pair", 24, 24},       {"factory/creased-iron", 25, 25},   {"factory/dovetail-joint", 29, 29},
        {"factory/long-stride", 25, 25},       {"factory/one-axle", 29, 29},       {"factory/plunger-parade", 30, 30},
        {"factory/rotating-hands", 25, 25},    {"factory/season-wheel", 30, 30},   {"factory/steam-ratchet", 29, 29},
        {"factory/taut-hide", 26, 26},         {"factory/warm-chimney", 25, 25},
        // Repaired candidates in presets/draft (mostly the price of more oversampling), never below 16.
        {"draft/bell-rope", 22, 22}, {"draft/billow-line", 28, 28}, {"draft/cane-pipe", 17, 17},
        {"draft/chrome-gills", 29, 29}, {"draft/endless-stair", 18, 18}, {"draft/grotto-chord", 22, 22},
        {"draft/lopsided-grin", 26, 26}, {"draft/plum-mallet", 22, 22}, {"draft/second-swimmer", 29, 29},
        {"draft/serrated-silk", 29, 29}, {"draft/slatted-sunlight", 23, 23}, {"draft/solar-bow", 24, 24},
        {"draft/trefoil-turn", 22, 22}};
    const std::filesystem::path root = std::filesystem::path(SQN_REPO_ROOT) / "presets";
    std::map<std::string, int> found;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(root)) {
        if (entry.path().extension() != ".sqnpatch") continue;
        std::ifstream f(entry.path(), std::ios::binary);
        std::stringstream buf;
        buf << f.rdbuf();
        Session s(initDocument());
        CHECK(s.loadFromBytes(buf.str()).ok && s.status().published);
        std::filesystem::path name = std::filesystem::relative(entry.path(), root);
        found[name.replace_extension().generic_string()] = s.status().cost.maxVoices;
    }
    CHECK(found.size() > 60);
    for (const auto& l : limited) {
        CHECK(found.count(l.file) == 1);
        if (found[l.file] != l.now) std::printf("limit of %s: %d, pinned %d\n", l.file, found[l.file], l.now);
        CHECK(l.now >= l.beta && found[l.file] == l.now);
        found.erase(l.file);
    }
    for (const auto& [name, voices] : found) {
        if (voices != kProductPolyphony) std::printf("limit of %s: %d\n", name.c_str(), voices);
        CHECK(voices == kProductPolyphony);
    }
}

void testSession() {
    for (const PatchDef& d : referencePatches()) {
        Session s(fromPatchDef(d));
        CHECK(s.status().published && s.status().cost.maxVoices == 32 && !s.status().cost.limited && s.status().cost.costPerVoice > 0.0);
    }
    PatchExchange ex;
    Session s(fromPatchDef(heavyPatch(8)), &ex);
    const CompileStatus& st = s.status();
    CHECK(st.published && st.cost.limited);
    CHECK(st.cost.maxVoices >= 2 && st.cost.maxVoices < 16);
    CHECK(st.limitNote.code == "SQN-P034" && st.limitNote.args.size() == 1 && st.limitNote.args[0] == std::to_string(st.cost.maxVoices));
    CHECK(st.limitNote.message.find(std::to_string(st.cost.maxVoices)) != std::string::npos);
    CHECK(st.slots.empty() && st.patch.empty());  // a yellow note is not a slot error
    // The Polyphony setting at or below the limit: nothing is lowered, no note.
    const int limit = st.cost.maxVoices;
    CHECK(s.execute(SetSetting{Setting::Polyphony, static_cast<double>(limit)}).ok);
    CHECK(!s.status().cost.limited);
    CHECK(s.execute(SetSetting{Setting::Polyphony, static_cast<double>(limit + 1)}).ok);
    CHECK(s.status().cost.limited);
    // The change of the note is a status change for listeners (ChangeStatus).
    struct L : Listener {
        uint32_t mask = 0;
        void documentChanged(const ChangeInfo& i) override { mask = i.mask; }
    } l;
    s.addListener(&l);
    s.execute(SetSetting{Setting::Polyphony, 1.0});
    CHECK((l.mask & ChangeStatus) != 0);

    // A single voice over the budget: the edit is rejected for that slot, the last good formula stays.
    PatchDef d;
    d.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, powSum("s1", 36), -1, 8, true}, {Role::Shaper, "s2", -1, 8, true}};
    Session r(fromPatchDef(d));
    CHECK(r.status().published && r.status().cost.limited && r.status().cost.maxVoices == 1);
    const SlotId third = r.document().slots[2].id;
    CHECK(r.execute(SetFormula{third, powSum("s2", 36)}).ok);  // a valid document change ...
    CHECK(r.status().published);                                // ... the audio keeps a compiling version
    CHECK(r.status().slots.size() == 1 && r.status().slots[0].usingFallback);
    CHECK(!r.status().slots[0].errors.empty() && r.status().slots[0].errors[0].code == "SQN-P033");
    CHECK(r.status().cost.maxVoices == 1);
}

// ---- properties on random patches

const char* const kUnary[] = {"sin", "cos", "tanh", "exp", "log", "sqrt", "abs", "floor", "sign", "frac", "sin1", "tan", "arctan", "mtof"};
const char* const kLeaves[] = {"t", "gate", "k1", "k2", "beat", "vel", "note", "freq", "m1", "0.37", "2.5"};

std::string randomExpr(Rng& r, int depth, bool audioLeaf) {
    if (depth == 0 || r.below(5) == 0) {
        if (audioLeaf && r.below(2) == 0) return "ph";
        return kLeaves[r.below(11)];
    }
    switch (r.below(6)) {
        case 0: return "(" + randomExpr(r, depth - 1, audioLeaf) + " + " + randomExpr(r, depth - 1, audioLeaf) + ")";
        case 1: return "(" + randomExpr(r, depth - 1, audioLeaf) + " * " + randomExpr(r, depth - 1, audioLeaf) + ")";
        case 2: return "pow(abs(" + randomExpr(r, depth - 1, audioLeaf) + ") + 0.1, " + randomExpr(r, depth - 1, audioLeaf) + ")";
        case 3: return "(" + randomExpr(r, depth - 1, audioLeaf) + " / (1.5 + " + randomExpr(r, depth - 1, audioLeaf) + "))";
        case 4: return "smooth(" + randomExpr(r, depth - 1, audioLeaf) + ", 0.01)";
        default: {
            std::string f = kUnary[r.below(14)];
            return f + "(" + randomExpr(r, depth - 1, audioLeaf) + ")";
        }
    }
}

double costOf(const PatchDef& d) {
    PatchDef q = d;
    q.skipCostRejection = true;
    auto c = compilePatch(q);
    return c.patch ? cost::estimate(*c.patch).perVoice : -1.0;
}

void testProperties() {
    Rng rng(20261220);
    int checked = 0;
    for (int it = 0; it < 600; ++it) {
        PatchDef d;
        d.slots.push_back({Role::Pitch, randomExpr(rng, 3, false), -1});
        SlotDef osc{Role::Osc, randomExpr(rng, 3, true), 0};
        d.slots.push_back(osc);
        d.slots.push_back({Role::Shaper, "tanh(" + randomExpr(rng, 2, false) + " * s2)", -1, 1 + 0, rng.below(2) == 0});
        d.slots.push_back({Role::Amp, randomExpr(rng, 2, false), -1});
        for (SlotDef& s : d.slots)
            if (s.role == Role::Shaper) s.oversample = 2;
        const double base = costOf(d);
        if (base < 0) continue;  // the random formula did not compile (that is fine, it is not what is tested)
        ++checked;
        CHECK(std::isfinite(base) && base > 0.0);
        const cost::Estimate e = cost::estimate(*[&] { PatchDef q = d; q.skipCostRejection = true; return compilePatch(q).patch; }());
        CHECK(e.maxVoices >= 0 && e.maxVoices <= kProductPolyphony && e.rejected == (e.maxVoices == 0));

        // Adding an instruction to any slot never lowers the estimate.
        for (size_t s = 0; s < d.slots.size(); ++s) {
            PatchDef more = d;
            more.slots[s].formula = "(" + more.slots[s].formula + ") + sin(t * 3.7)";
            const double c = costOf(more);
            CHECK(c < 0 || c >= base);
        }
        // More oversampling, a filter, unison with width, another slot: never cheaper.
        double prev = base;
        for (int os : {2, 4, 8}) {
            PatchDef q = d;
            for (SlotDef& s : q.slots)
                if (s.role == Role::Shaper) s.oversample = os;
            const double c = costOf(q);
            CHECK(c >= prev);
            prev = c;
        }
        PatchDef f = d;
        f.slots.push_back({Role::Filter, "12 + 2 * t", -1});
        CHECK(costOf(f) >= base);
        PatchDef u = f;
        u.unison = 4;
        u.unisonWidth = 0.8f;
        CHECK(costOf(u) >= costOf(f));
        PatchDef extra = d;
        extra.slots.push_back({Role::Pitch, "1", -1});
        CHECK(costOf(extra) >= base);
    }
    CHECK(checked > 300);
    // Every instruction has a finite, positive weight in both rates.
    for (int op = 0; op <= static_cast<int>(Op::Hold); ++op) {
        const cost::OpCost c = cost::opCost(static_cast<Op>(op));
        CHECK(std::isfinite(c.audio) && c.audio > 0.0 && std::isfinite(c.control) && c.control > 0.0);
    }
    // A patch with no slots at all (never compiled) and degenerate values stay sane.
    Patch empty;
    const cost::Estimate e = cost::estimate(empty);
    CHECK(std::isfinite(e.perVoice) && e.perVoice >= 0.0 && e.maxVoices >= 1);
}

}  // namespace

int main() {
    testGolden();
    testDeterministic();
    testRejection();
    testEngineCap();
    testSampleRates();
    testPatchSwap();
    testSession();
    testHeavyTestPatch();
    testWeightsAboveMeasured();
    testShippedVoiceLimits();
    testProperties();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
