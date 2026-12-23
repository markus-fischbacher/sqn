// Tests of the operators of language version 2 (SPEC docs/SPEC-formelsprache-v2.0.md, section 10): noise, pink, randstep,
// logistic, lorenz, phasor. Golden values come from the independent Python reimplementation
// (core/tools/ref_operators_v2.py -> operators_v2_golden.inc) and are compared bit for bit.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "sqn/commands.h"
#include "sqn/cost.h"
#include "sqn/curves.h"
#include "sqn/document.h"
#include "sqn/engine.h"
#include "sqn/exec.h"
#include "sqn/patch_file.h"
#include "sqn/random_ops.h"
#include "sqn/session.h"

#include "operators_v2_golden.inc"

static int gFailures = 0, gChecks = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

namespace {
using namespace sqn;

// ---------------------------------------------------------------- helpers

struct Fnv {
    uint64_t h = 0xcbf29ce484222325ull;
    void word(uint64_t w) { h = (h ^ w) * 0x100000001b3ull; }
    void sample(float x) {
        uint32_t b;
        std::memcpy(&b, &x, 4);
        word(b);
    }
    void number(double x) {
        uint64_t b;
        std::memcpy(&b, &x, 8);
        word(b);
    }
};

// Runs a compiled formula for n samples with fixed values of k1 and k2, a fresh state with the given seed (all
// operators). `slow`: compiled for a control-rate slot.
std::vector<float> run(const std::string& formula, int sr, int n, float k1 = 0, float k2 = 0, uint64_t seed = 0, bool slow = false,
                       EvalMode mode = EvalMode::Block, int block = kMaxBlock, OpState* state = nullptr) {
    CompileOptions opt;
    opt.audioRate = !slow;
    const CompileResult r = compileFormula(formula, opt);
    CHECK(r.ok);
    std::vector<float> out(static_cast<size_t>(n));
    if (!r.ok) return out;
    std::vector<float> in(3 * kMaxBlock), scratch(static_cast<size_t>(kMaxTemps) * kMaxBlock);
    std::fill(in.begin(), in.begin() + kMaxBlock, k1);
    std::fill(in.begin() + kMaxBlock, in.begin() + 2 * kMaxBlock, k2);
    ExecContext ctx;
    ctx.scratch = scratch.data();
    ctx.dt = 1.0 / sr;
    ctx.inputs[kInKnob0] = in.data();
    ctx.inputs[kInKnob0 + 1] = in.data() + kMaxBlock;
    OpState own[kMaxStateful];
    OpState* ops = state ? state : own;
    if (!state)
        for (OpState& o : own) o.seed = seed;
    for (int pos = 0; pos < n;) {
        const int c = std::min(block, n - pos);
        execute(r.program, ctx, c, out.data() + pos, mode, MathKind::Sqn, nullptr, ops);
        pos += c;
    }
    return out;
}

uint64_t hashOf(const std::vector<float>& v) {
    Fnv f;
    for (float x : v) f.sample(x);
    return f.h;
}

// ---------------------------------------------------------------- golden values

void testGolden() {
    for (const SeedRow& s : kSeedRows) CHECK(rnd::seedFor(rnd::seedBase(s.slot, s.call), s.note, s.unison) == s.seed);
    CHECK(kStreamSeed == rnd::seedFor(rnd::seedBase(1, 0), 57, 0));
    // The five values of the spec (3.1).
    const int32_t spec[5] = {6430888, -1148770, -7945123, 7900088, -6604407};
    for (int i = 0; i < 5; ++i) CHECK(rnd::randomInt(0, static_cast<uint64_t>(i)) == spec[i] && kRandomInts[i] == spec[i]);

    // Pink filter: the seven values of the spec (3.2), before the factor 0.1.
    const double specPink[7] = {0x1.4a02016303e8cp+0,  0x1.39180efdf37f1p-1, -0x1.427c25f06be19p+0, 0x1.eceae93c6d4adp-1,
                                -0x1.42e21192bf10ep-1, -0x1.45b9dab9033e1p+1, -0x1.4081a1f47a1a5p-2};
    double b[7] = {};
    int row = 0;
    for (int i = 0; i < 10000; ++i) {
        const double y = rnd::pinkFilter(b, static_cast<double>(rnd::randomValue(0, static_cast<uint64_t>(i))));
        if (row < 7 && i == kPinkY[row].step) {
            CHECK(y == kPinkY[row].y && y == specPink[row]);
            ++row;
        }
    }
    CHECK(row == 7);

    for (const NoiseRow& r : kNoiseRows) {
        CHECK(hashOf(run("noise()", r.sr, 20000, 0, 0, kStreamSeed)) == r.noise);
        CHECK(hashOf(run("pink()", r.sr, 20000, 0, 0, kStreamSeed)) == r.pink);
    }
    for (const StepRow& r : kStepRows) CHECK(hashOf(run("randstep(k1)", r.sr, 20000, r.rate, 0, kStreamSeed, r.slow)) == r.hash);
    for (const LogisticRow& r : kLogisticRows) CHECK(hashOf(run("logistic(k1, k2)", r.sr, 10000, r.r, r.rate, kStreamSeed, r.slow)) == r.hash);

    // Test values of the spec (4.1): r = 3.9 from x = 0.3 (in double), and (4.2) x of the Lorenz system from (1, 1, 1).
    const double specLogistic[4] = {0x1.a353f7ced9168p-1, 0x1.2800ee3c891d6p-1, 0x1.e702a2049f51fp-1, 0x1.c61e10d02edc6p-1};
    double x = 0.3;
    row = 0;
    for (int i = 1; i <= 10000; ++i) {
        x = rnd::logisticStep(3.9, x);
        if (row < 4 && i == kLogisticX[row].step) {
            CHECK(x == kLogisticX[row].x && x == specLogistic[row]);
            ++row;
        }
    }
    CHECK(row == 4);
    const double specLorenz[3] = {0x1.0c828005149c9p+0, 0x1.7d16f90fdcb22p+2, -0x1.f5db46327d40fp+2};
    rnd::Lorenz p{1.0, 1.0, 1.0};
    row = 0;
    for (int i = 1; i <= 10000; ++i) {
        p = rnd::lorenzStep(p);
        if (row < 3 && i == kLorenzX[row].step) {
            CHECK(p.x == kLorenzX[row].x && p.x == specLorenz[row]);
            ++row;
        }
    }
    CHECK(row == 3);

    // The 64 start points and the first 10 000 values from each of them.
    Fnv starts;
    for (const rnd::Lorenz& q : rnd::kLorenzStart) starts.number(q.x), starts.number(q.y), starts.number(q.z);
    CHECK(starts.h == kLorenzStartHash);
    for (int j = 0; j < 64; ++j) {
        rnd::Lorenz q = rnd::kLorenzStart[static_cast<size_t>(j)];
        Fnv f;
        for (int i = 0; i < 10000; ++i) q = rnd::lorenzStep(q), f.number(q.x);
        CHECK(f.h == kLorenzRunHashes[j]);
    }
    for (const LorenzOpRow& r : kLorenzOpRows) CHECK(hashOf(run("lorenz(k1)", r.sr, 20000, r.freq, 0, r.seed, r.slow)) == r.hash);

    for (const PhasorRow& r : kPhasorRows) {
        OpState ops[kMaxStateful];
        CHECK(hashOf(run("phasor(k1)", r.sr, 20000, r.f, 0, 0, false, EvalMode::Block, kMaxBlock, ops)) == r.hash);
        CHECK(ops[0].b[0] == r.phase);
    }
    {
        OpState op;
        Fnv f;
        for (int i = 0; i < 10000000; ++i) {
            const float v = rnd::phasor(op, 440.7f, 1.0 / 48000.0);
            if (i % 1000 == 0) f.sample(v);
        }
        CHECK(f.h == kPhasorLongHash);
        CHECK(op.b[0] == kPhasorLongPhase);
    }
    // First value exactly 0, always below 1, also for tiny negative frequencies.
    for (float f : {440.0f, -1e-30f, -1e-7f, 20000.0f, -20000.0f}) {
        const std::vector<float> v = run("phasor(k1)", 44100, 100000, f);
        CHECK(v[0] == 0.0f);
        CHECK(std::all_of(v.begin(), v.end(), [](float y) { return y >= 0.0f && y < 1.0f; }));
    }

    // Both executors and every block size give the same bits, also in one formula with all six.
    const std::string all = "noise() + pink() + randstep(k1) + logistic(3.9, k1) + lorenz(k2) + phasor(k2)";
    const std::vector<float> ref = run(all, 48000, 20000, 9000.0f, 800.0f, 5);
    for (int block : {1, 7, 128}) CHECK(run(all, 48000, 20000, 9000.0f, 800.0f, 5, false, EvalMode::Block, block) == ref);
    CHECK(run(all, 48000, 20000, 9000.0f, 800.0f, 5, false, EvalMode::PerSample, 33) == ref);
}

// ---------------------------------------------------------------- totality

void testTotality() {
    const float inf = std::numeric_limits<float>::infinity();
    const float values[] = {0.0f, -0.0f, 1e30f, -1e30f, 1e-30f, -1e-30f, std::numeric_limits<float>::quiet_NaN(), inf, -inf, 3.9f, 48000.0f};
    for (const bool slow : {false, true})
        for (const char* f : {"randstep(k1)", "logistic(k1, k2)", "lorenz(k1)", "phasor(k1)"})
            for (float a : values)
                for (float b : values) {
                    OpState ops[kMaxStateful];
                    const std::vector<float> v = run(f, slow ? 1500 : 48000, 2000, a, b, 0, slow, EvalMode::Block, kMaxBlock, ops);
                    bool ok = true;
                    for (float y : v) ok = ok && std::isfinite(y) && std::fabs(y) <= 1.0f;
                    ok = ok && std::isfinite(ops[0].v);
                    for (double s : ops[0].b) ok = ok && std::isfinite(s);
                    if (!ok) std::printf("  %s with %g, %g\n", f, static_cast<double>(a), static_cast<double>(b));
                    CHECK(ok);
                    if (std::string(f) != "logistic(k1, k2)") break;
                }
    // A broken Lorenz state goes back to the start point.
    OpState s;
    s.seed = 3;
    (void)rnd::lorenz(s, 100.0f, 1.0 / 48000.0, false);
    const uint64_t j = s.n;
    for (double bad : {1e200, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN(), 5000.0}) {
        s.b[0] = bad;
        rnd::lorenzAdvance(s);
        const rnd::Lorenz first = rnd::lorenzStep(rnd::kLorenzStart[j]);
        CHECK(s.b[0] == first.x && s.b[2] == first.y && s.b[4] == rnd::kLorenzStart[j].x);
    }
}

// ---------------------------------------------------------------- checker

std::string codeOf(const std::string& f, bool audio = true, int version = 2) {
    CompileOptions opt;
    opt.audioRate = audio;
    opt.languageVersion = version;
    const CompileResult r = compileFormula(f, opt);
    return r.ok ? "ok" : r.errors.front().code;
}

void testChecker() {
    for (const char* f : {"noise()", "pink()", "randstep(2)", "logistic(3.9, 2)", "lorenz(1)", "phasor(1)"}) {
        CHECK(codeOf(f) == "ok");
        CHECK(codeOf(f, true, 1) == "SQN-P015");  // a version 1 patch does not know the names
        CHECK(usesLanguage2(f));
    }
    CHECK(codeOf("noise()", false) == "SQN-P041" && codeOf("pink()", false) == "SQN-P041");
    for (const char* f : {"randstep(2)", "logistic(3.9, 2)", "lorenz(1)", "phasor(1)"}) CHECK(codeOf(f, false) == "ok");
    CHECK(codeOf("noise(1)") == "SQN-P016" && codeOf("pink(k1)") == "SQN-P016" && codeOf("randstep()") == "SQN-P016");
    CHECK(codeOf("noise") == "SQN-P017");
    for (const char* f : {"sin1(ph) + 1", "noise + 1", "xnoise(1)", "2.0 * k1", "integ(1)", ""}) CHECK(!usesLanguage2(f));
    CHECK(usesLanguage2("1 +  lorenz \n (2"));  // also a formula with another error
    std::string many = "noise()";
    for (int i = 0; i < 15; ++i) many += " + noise()";
    CHECK(codeOf(many) == "ok");
    CHECK(codeOf(many + " + noise()") == "SQN-P026");
    // Two calls in one formula are two different noises; the numbers follow the text, not the order of evaluation.
    const CompileResult r = compileFormula("randstep(randstep(1)) - noise()");
    CHECK(r.ok && r.program.randomCall == (std::vector<uint8_t>{1, 0, 2}));
    CHECK(r.program.stateful.size() == 3);
}

// ---------------------------------------------------------------- engine: voices and seeds

SlotDef slot(Role r, const char* f, uint32_t id = 0, int pitchSource = -1) {
    SlotDef s;
    s.role = r;
    s.formula = f;
    s.id = id;
    s.pitchSource = pitchSource;
    return s;
}
PatchDef patchOf(std::vector<SlotDef> slots) {
    PatchDef p;
    p.name = "t";
    p.slots = std::move(slots);
    return p;
}

struct Event {
    int at;
    std::function<void(Synth&)> act;
};

// Both channels, interleaved. `block` 0 = random sizes. Events sit on multiples of 6144 (every tested block size divides it).
std::vector<float> render(const PatchDef& def, int total, int block, const std::vector<Event>& events, double sr = 48000.0,
                          const std::function<void(Synth&)>& setup = {}) {
    Synth s;
    s.prepare(sr);
    PatchCompileResult r = compilePatch(def);
    CHECK(r.patch != nullptr && r.errors.empty() && r.nodeErrors.empty());
    if (!r.patch) {
        if (!r.errors.empty()) std::printf("  %s\n", r.errors[0].diag.message.c_str());
        return {};
    }
    s.setPatch(std::move(r.patch));
    s.setLimiterEnabled(false);
    if (setup) setup(s);
    std::vector<float> out, l(2048), rr(2048);
    uint64_t rng = 12345;
    size_t next = 0;
    for (int pos = 0; pos < total;) {
        while (next < events.size() && events[next].at <= pos) events[next++].act(s);
        int n = block;
        if (block == 0) {
            rng = rnd::mix(rng);
            n = 1 + static_cast<int>(rng % 700);
        }
        n = std::min(n, total - pos);
        if (next < events.size()) n = std::min(n, events[next].at - pos);
        s.process(l.data(), rr.data(), n);
        for (int i = 0; i < n; ++i) out.push_back(l[static_cast<size_t>(i)]), out.push_back(rr[static_cast<size_t>(i)]);
        pos += n;
    }
    return out;
}

double maxDiff(const std::vector<float>& a, const std::vector<float>& b, size_t from = 0) {
    if (a.size() != b.size()) return 1e9;
    double m = 0.0;
    for (size_t i = from; i < a.size(); ++i) m = std::max(m, static_cast<double>(std::fabs(a[i] - b[i])));
    return m;
}

Event on(int at, int note, float vel = 0.8f) { return {at, [=](Synth& s) { s.noteOn(note, vel); }}; }
Event off(int at, int note) { return {at, [=](Synth& s) { s.noteOff(note); }}; }

void testRepeatability() {
    PatchDef p = patchOf({
        slot(Role::NoteIndex, "floor(2 * randstep(5) + 2)"),
        slot(Role::Pitch, "0.3 * lorenz(3) + 0.1 * logistic(3.8, 9) + 0.05 * phasor(2)"),
        slot(Role::Osc, "0.3 * noise() + 0.5 * pink() + 0.2 * sin1(ph) + 0.1 * lorenz(330) + 0.1 * sin1(phasor(freq * 1.41))", 0, 1),
        slot(Role::Shaper, "tanh(x + 0.3 * noise() + 0.1 * randstep(20000) + 0.1 * logistic(3.9, 30000) + 0.1 * pink())"),
        slot(Role::Amp, "clamp(0.6 + 0.3 * randstep(30), 0, 1) * (gate + (1 - gate) * exp(-t_off * 20))"),
        slot(Role::Filter, "24 + 12 * lorenz(2) + 6 * randstep(40)"),
    });
    p.slots[3].oversample = 2;
    p.unison = 3;
    p.unisonDetuneCents = 10.0f;
    p.unisonWidth = 0.8f;
    p.morphs[0].present = true;
    p.morphs[0].a = {false, 2};
    p.morphs[0].b = {false, 3};
    p.morphs[0].control = "0.5 + 0.5 * randstep(12)";
    p.slots.push_back(slot(Role::Shaper, "morph1 * 0.9 + 0.01 * noise()"));
    const std::vector<Event> ev = {on(0, 48), on(6144, 55), off(12288, 48), on(18432, 48), off(24576, 55)};
    const std::vector<float> ref = render(p, 36864, 128, ev);
    double peak = 0;
    bool finite = true;
    for (float x : ref) peak = std::max(peak, static_cast<double>(std::fabs(x))), finite = finite && std::isfinite(x);
    CHECK(finite && peak > 0.05);
    CHECK(render(p, 36864, 128, ev) == ref);  // the same again: no randomness from outside
    for (int block : {1, 2048, 0}) {
        const double d = maxDiff(render(p, 36864, block, ev), ref);
        if (d != 0.0) std::printf("  block %d: difference %g\n", block, d);
        CHECK(d == 0.0);
    }
}

void testSeeds() {
    const std::vector<Event> one = {on(0, 48)};
    const auto osc = [](const char* f, uint32_t id = 0) { return patchOf({slot(Role::Osc, f, id)}); };
    for (const char* f : {"0.2 * noise()", "0.5 * pink()", "0.2 * randstep(3000)", "0.2 * logistic(3.9, 3000)", "0.2 * lorenz(400)"}) {
        const std::vector<float> a = render(osc(f), 6144, 128, one);
        CHECK(maxDiff(a, render(osc(f), 6144, 128, one)) == 0.0);
        CHECK(maxDiff(a, render(osc(f), 6144, 128, {on(0, 49)})) > 1e-3);      // another key
        CHECK(maxDiff(a, render(osc(f), 6144, 128, {on(0, 48, 0.3f)})) == 0.0);  // velocity does not count
        CHECK(maxDiff(a, render(osc(f, 9), 6144, 128, one)) > 1e-3);             // another slot
    }
    // Two calls differ.
    CHECK(maxDiff(render(osc("0.2 * noise() - 0.2 * noise()"), 6144, 128, one), render(osc("0"), 6144, 128, one)) > 1e-3);
    // Two slots differ; moving a slot (same id, other place) changes nothing.
    const PatchDef ab = patchOf({slot(Role::Osc, "0.2 * noise()", 4), slot(Role::Osc, "0.2 * noise()", 7), slot(Role::Shaper, "s1 - s2", 8)});
    CHECK(maxDiff(render(ab, 6144, 128, one), render(osc("0"), 6144, 128, one)) > 1e-3);
    const PatchDef first = patchOf({slot(Role::Osc, "0.2 * noise()", 4), slot(Role::Amp, "1", 2)});
    const PatchDef moved = patchOf({slot(Role::Amp, "1", 2), slot(Role::Osc, "0.2 * noise()", 4)});
    CHECK(maxDiff(render(first, 6144, 128, one), render(moved, 6144, 128, one)) == 0.0);
    // A parameter morph calculates with the slot id of slot A.
    PatchDef morph = patchOf({slot(Role::Osc, "0.2 * noise()", 4), slot(Role::Osc, "0.2 * noise()", 7), slot(Role::Shaper, "morph1", 8)});
    morph.morphs[0].present = true;
    morph.morphs[0].a = {false, 0};
    morph.morphs[0].b = {false, 1};
    morph.morphs[0].method = NodeMethod::Params;
    morph.morphs[0].pos = 1.0f;
    CHECK(maxDiff(render(morph, 6144, 128, one), render(osc("0.2 * noise()", 4), 6144, 128, one)) < 1e-6);
    // Two unison voices differ: without detune two equal noises would be exactly sqrt(2) times one voice.
    PatchDef uni = osc("0.2 * noise()");
    uni.unison = 2;
    const std::vector<float> u = render(uni, 24000, 128, one), m = render(osc("0.2 * noise()"), 24000, 128, one);
    double uu = 0, mm = 0, um = 0;
    for (size_t i = 0; i < u.size(); ++i) uu += double(u[i]) * u[i], mm += double(m[i]) * m[i], um += double(u[i]) * m[i];
    CHECK(um / std::sqrt(uu * mm) < 0.9);
}

void testVoices() {
    const PatchDef p = patchOf({slot(Role::Osc, "0.1 * noise() + 0.1 * randstep(700) + 0.1 * lorenz(90) + 0.1 * sin1(phasor(73)) + 0.1 * logistic(3.9, 500) + 0.1 * pink()")});
    const std::vector<float> held = render(p, 24576, 128, {on(0, 48)});
    // Release and sustain pedal have no effect (no Amp: the voice fades on release, so compare with an Amp of 1).
    PatchDef amp = p;
    amp.slots.push_back(slot(Role::Amp, "1"));
    const std::vector<float> a = render(amp, 24576, 128, {on(0, 48)});
    CHECK(maxDiff(a, render(amp, 24576, 128, {on(0, 48), off(6144, 48)})) == 0.0);
    CHECK(maxDiff(a, render(amp, 24576, 128, {on(0, 48), {6144, [](Synth& s) { s.sustainPedal(127); }}, off(12288, 48)})) == 0.0);
    // Legato: the same voice plays on, the seed is that of the first key.
    const auto legato = [](Synth& s) { s.setVoiceMode(VoiceMode::Legato); };
    CHECK(maxDiff(held, render(p, 24576, 128, {on(0, 48), on(6144, 55), on(12288, 60)}, 48000.0, legato)) == 0.0);
    // Mono retrigger starts again with the seed of the new key: after the 2 ms fade, minus the fading old note, it is the
    // new note alone (all linear: the DC filter is the only thing after the voices).
    const auto mono = [](Synth& s) { s.setVoiceMode(VoiceMode::Mono); };
    const std::vector<float> fadeOnly = render(p, 24576, 128, {on(0, 48), {6144, [](Synth& s) { s.allSoundOff(); }}});
    const std::vector<float> fresh = render(p, 24576, 128, {on(6144, 55)});
    const auto minus = [](std::vector<float> x, const std::vector<float>& y) {
        for (size_t i = 0; i < x.size() && i < y.size(); ++i) x[i] -= y[i];
        return x;
    };
    CHECK(maxDiff(minus(render(p, 24576, 128, {on(0, 48), on(6144, 55)}, 48000.0, mono), fadeOnly), fresh) < 1e-5);
    // Voice stealing with one voice: the same (the old voice keeps its state while it fades, the new one starts fresh).
    const auto single = [](Synth& s) { s.setPolyphony(1); };
    CHECK(maxDiff(minus(render(p, 24576, 128, {on(0, 48), on(6144, 55)}, 48000.0, single), fadeOnly), fresh) < 1e-5);

    // Bypass: the state stands still while the slot is off and goes on from there.
    const PatchDef n = patchOf({slot(Role::Osc, "0.2 * noise()")});
    const std::vector<float> ref = render(n, 96000, 128, {on(0, 48)});
    const std::vector<float> by = render(n, 96000, 128, {on(0, 48), {6144, [](Synth& s) { s.setSlotBypass(1); }}, {18432, [](Synth& s) { s.setSlotBypass(0); }}});
    // Find the number of samples the slot stood still, long after it is back (the DC filter has forgotten).
    const int from = 72000;
    int shift = -1;
    for (int d = 1; d <= 12288 && shift < 0; ++d) {
        double m = 0;
        for (int i = from; i < from + 500 && m < 1e-6; ++i) m = std::max(m, static_cast<double>(std::fabs(by[static_cast<size_t>(2 * i)] - ref[static_cast<size_t>(2 * (i - d))])));
        if (m < 1e-6) shift = d;
    }
    CHECK(shift > 10000);  // about the 12 288 samples of the pause, minus the fades
}

// ---------------------------------------------------------------- patches, documents

std::string replaceIn(std::string s, const std::string& a, const std::string& b) {
    const size_t at = s.find(a);
    CHECK(at != std::string::npos);
    if (at != std::string::npos) s.replace(at, a.size(), b);
    return s;
}

void testVersions() {
    const std::string v1 =
        "{\"format\": \"sqn-patch\", \"formatVersion\": 1, \"languageVersion\": 1, \"slots\": [{\"id\": 1, \"role\": \"osc\", \"formula\": \"sin1(ph)\"}, "
        "{\"id\": 2, \"role\": \"osc\", \"formula\": \"noise()\"}]}";
    ParseResult r = parsePatch(v1);
    CHECK(r.ok);
    // The typo of an old patch stays a typo: version 1, unknown function.
    CHECK(languageVersionFor(r.doc) == 1 && !usesLanguage2(r.doc));
    const std::string saved = serializePatch(r.doc);
    CHECK(saved.find("\"languageVersion\": 1,") != std::string::npos);
    CHECK(parsePatch(saved).doc == r.doc);
    Session s;
    CHECK(s.loadFromBytes(v1).ok);
    CHECK(serializePatch(s.document()) == saved);
    const auto unknown = [&] {
        for (const SlotProblem& p : s.status().slots)
            for (const auto& e : p.errors)
                if (p.slot == 2 && e.code == "SQN-P015") return true;
        return false;
    };
    CHECK(unknown());
    // Editing a formula to use a new name makes the patch version 2, undo brings version 1 back.
    CHECK(s.execute(SetFormula{1, "0.5 * pink()"}).ok);
    CHECK(languageVersionFor(s.document()) == 2 && !unknown());
    CHECK(serializePatch(s.document()).find("\"languageVersion\": 2,") != std::string::npos);
    CHECK(s.undo().ok);
    CHECK(serializePatch(s.document()) == saved && unknown());
    CHECK(s.redo().ok);
    ParseResult two = parsePatch(serializePatch(s.document()));
    CHECK(two.ok && languageVersionFor(two.doc) == 2 && serializePatch(two.doc) == serializePatch(s.document()));
    // Version 2 is written only while a name is used.
    Document d = two.doc;
    d.slots[0].formula = "sin1(ph)";
    d.slots[1].formula = "tri(ph)";
    CHECK(serializePatch(d).find("\"languageVersion\": 1,") != std::string::npos);
    // A new document: typing the name is enough, a control formula counts too.
    Document n;
    SlotDoc sd;
    sd.id = 1;
    sd.formula = "sin1(ph)";
    n.slots = {sd};
    CHECK(serializePatch(n).find("\"languageVersion\": 1,") != std::string::npos);
    n.morphs[1].present = true;
    n.morphs[1].a = {false, 1};
    n.morphs[1].b = {false, 1};
    n.morphs[1].control = "randstep(2)";
    CHECK(serializePatch(n).find("\"languageVersion\": 2,") != std::string::npos);
    CHECK(parsePatch(serializePatch(n)).ok);
    CHECK(parsePatch(replaceIn(serializePatch(n), "\"languageVersion\": 2", "\"languageVersion\": 3")).errors[0].code == "SQN-F011");
    // toPatchDef carries the slot ids, so the seeds survive a save and a move.
    CHECK(toPatchDef(two.doc).slots[0].id == 1 && toPatchDef(two.doc).slots[1].id == 2);
    // Morph control formula in a morph node: noise is not allowed there (slow rate).
    PatchDef bad = patchOf({slot(Role::Osc, "sin1(ph)"), slot(Role::Osc, "tri(ph)")});
    bad.morphs[0].present = true;
    bad.morphs[0].a = {false, 0};
    bad.morphs[0].b = {false, 1};
    bad.morphs[0].control = "noise()";
    const PatchCompileResult br = compilePatch(bad);
    CHECK(br.nodeErrors.size() == 1 && br.nodeErrors[0].diag.message.find("SQN-P041") != std::string::npos);
}

// The curve shows what the first hit of the example note plays: the same seeds as the synth.
void testCurve() {
    Document d;
    SlotDoc a;
    a.id = 5;
    a.formula = "randstep(0)";
    d.slots = {a};
    curves::CurveSource src;
    CHECK(src.update(d));
    const curves::Curve c = src.curve(d, 0);
    CHECK(c.valid && !c.fallback);
    const float want = rnd::randomValue(rnd::seedFor(rnd::seedBase(5, 0), static_cast<int>(curves::kExampleNote), 0), 0);
    CHECK(c.y[0] == want && c.y[curves::kPoints - 1] == want);
    const std::vector<float> s = render(toPatchDef(d), 64, 64, {on(0, static_cast<int>(curves::kExampleNote), 1.0f)});
    // First sample of the left channel: the value, panned to the middle (the DC filter passes the first sample unchanged).
    CHECK(std::fabs(s[0] - want * 0.70710678f * 0.5f) < 1e-6f);
}

// ---------------------------------------------------------------- cost

void testCost() {
    for (Op op : {Op::Noise, Op::Pink, Op::Randstep, Op::Logistic, Op::Lorenz, Op::Phasor}) CHECK(cost::opCost(op).audio > 0 && cost::opCost(op).control > 0);
    // The estimate never depends on a knob.
    PatchDef p = patchOf({slot(Role::Osc, "lorenz(k1) + logistic(k2, k1) + randstep(k1)")});
    const double low = cost::estimate(*compilePatch(p).patch).perVoice;
    p.knobs[0] = 2000.0f;
    CHECK(cost::estimate(*compilePatch(p).patch).perVoice == low);
    // Effect on the voice count: two lorenz calls keep 32 voices, eight do not.
    const auto voices = [](int calls) {
        std::string f = "lorenz(100)";
        for (int i = 1; i < calls; ++i) f += " + lorenz(" + std::to_string(100 + i) + ")";
        return cost::estimate(*compilePatch(patchOf({slot(Role::Osc, f.c_str())})).patch).maxVoices;
    };
    std::printf("  max voices with 1, 2, 4, 8 lorenz calls: %d %d %d %d\n", voices(1), voices(2), voices(4), voices(8));
    CHECK(voices(1) == 32 && voices(2) == 32 && voices(8) < 32);
}

// ---------------------------------------------------------------- sample rates

void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<double> w = std::polar(1.0, -2.0 * 3.14159265358979323846 / static_cast<double>(len));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> u = 1.0;
            for (size_t k = 0; k < len / 2; ++k, u *= w) {
                const auto x = a[i + k], y = a[i + k + len / 2] * u;
                a[i + k] = x + y;
                a[i + k + len / 2] = x - y;
            }
        }
    }
}

// Mean power density (per Hz) in the octave-third bands, averaged over several seeds and windows.
std::vector<double> bands(const std::string& f, int sr, const std::vector<double>& centres, float k1, float k2, double seconds, double* rms) {
    constexpr size_t kN = 16384;
    std::vector<double> power(centres.size(), 0.0);
    double sq = 0, count = 0;
    for (uint64_t seed = 1; seed <= 4; ++seed) {
        const std::vector<float> x = run(f, sr, static_cast<int>(seconds * sr), k1, k2, rnd::mix(seed));
        for (float v : x) sq += double(v) * v, count += 1;
        std::vector<double> spec(kN / 2, 0.0);
        int windows = 0;
        for (size_t at = 0; at + kN <= x.size(); at += kN / 2, ++windows) {
            std::vector<std::complex<double>> a(kN);
            double wsum = 0;
            for (size_t i = 0; i < kN; ++i) {
                const double w = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(i) / kN);
                a[i] = w * x[at + i];
                wsum += w * w;
            }
            fft(a);
            for (size_t i = 0; i < kN / 2; ++i) spec[i] += std::norm(a[i]) / (wsum * sr);
        }
        for (size_t b = 0; b < centres.size(); ++b) {
            const double lo = centres[b] * std::pow(2.0, -1.0 / 6), hi = centres[b] * std::pow(2.0, 1.0 / 6);
            double s = 0;
            int n = 0;
            for (size_t i = 1; i < kN / 2; ++i) {
                const double hz = static_cast<double>(i) * sr / kN;
                if (hz >= lo && hz < hi) s += spec[i], ++n;
            }
            power[b] += s / std::max(n, 1) / std::max(windows, 1) / 4.0;
        }
    }
    if (rms) *rms = std::sqrt(sq / count);
    return power;
}

void testSampleRates() {
    const std::vector<double> centres = {125, 250, 500, 1000, 2000, 4000, 8000, 10000, 16000};
    struct Case {
        const char* f;
        float k1, k2;
        double low, high;  // allowed difference to 48 kHz in dB, up to 8 kHz and above
    };
    // Limits from the measurement (printed below) with room for the random spread of the estimate; above 8 kHz the
    // raster hold costs up to 2 dB at 96 kHz (spec 3.1).
    for (const Case& c : {Case{"noise()", 0, 0, 0.8, 2.0}, Case{"pink()", 0, 0, 0.8, 2.0}, Case{"randstep(k1)", 4000, 0, 1.0, 2.5},
                          Case{"logistic(k1, k2)", 3.9f, 3000, 1.0, 2.5}, Case{"lorenz(k1)", 500, 0, 1.5, 0}}) {
        double rms48 = 0;
        const std::vector<double> ref = bands(c.f, 48000, centres, c.k1, c.k2, 2.0, &rms48);
        for (int sr : {44100, 96000}) {
            double rms = 0, worstLow = 0, worstHigh = 0;
            const std::vector<double> got = bands(c.f, sr, centres, c.k1, c.k2, 2.0, &rms);
            for (size_t b = 0; b < centres.size(); ++b) {
                // Lorenz has nothing above about six times its frequency; only bands with sound count.
                if (ref[b] < 1e-4 * *std::max_element(ref.begin(), ref.end())) continue;
                const double d = std::fabs(10.0 * std::log10(got[b] / ref[b]));
                (centres[b] <= 8000 ? worstLow : worstHigh) = std::max(centres[b] <= 8000 ? worstLow : worstHigh, d);
            }
            const double level = 20.0 * std::log10(rms / rms48);
            std::printf("  %-18s %6d Hz: third bands within %.2f dB up to 8 kHz, %.2f dB above, level %+.2f dB\n", c.f, sr, worstLow, worstHigh, level);
            CHECK(worstLow <= c.low && worstHigh <= c.high && std::fabs(level) < 0.5);
        }
        std::printf("  %-18s  48000 Hz: RMS %.4f\n", c.f, rms48);
    }
    // Levels of the spec: noise 0.577 (-4.8 dBFS), pink 0.18 at every rate, peak never above 1.
    for (int sr : {44100, 48000, 96000, 192000}) {
        for (const auto& [f, want] : {std::pair<const char*, double>{"noise()", 0.577}, {"pink()", 0.180}}) {
            const std::vector<float> x = run(f, sr, sr * 10, 0, 0, 7);
            double sq = 0, peak = 0;
            for (float v : x) sq += double(v) * v, peak = std::max(peak, double(std::fabs(v)));
            CHECK(std::fabs(std::sqrt(sq / static_cast<double>(x.size())) - want) < 0.005);
            CHECK(peak <= 1.0);
        }
    }
    // The pink filter at 48 kHz: -3.01 dB per octave within 0.1 dB from 20 Hz to 20 kHz (computed from its values).
    const double p[6] = {0.99812100, 0.99051735, 0.96389146, 0.86967900, 0.58338401, -0.92218048};
    const double g[6] = {0.07260166, 0.08375607, 0.15303775, 0.29020443, 0.55258918, -0.08682029};
    std::vector<double> dev;
    for (int i = 0; i <= 240; ++i) {
        const double f = 20.0 * std::pow(1000.0, i / 240.0);
        const std::complex<double> z = std::polar(1.0, -2.0 * 3.14159265358979323846 * f / 48000.0);
        std::complex<double> h = 0.61615585 + 0.14028770 * z;
        for (int k = 0; k < 6; ++k) h += g[k] / (1.0 - p[k] * z);
        dev.push_back(20.0 * std::log10(std::abs(h)) + 10.0 * std::log10(f));
    }
    const auto [lo, hi] = std::minmax_element(dev.begin(), dev.end());
    std::printf("  pink filter at 48 kHz: deviation +-%.4f dB\n", (*hi - *lo) / 2);
    CHECK((*hi - *lo) / 2 <= 0.1);
}

}  // namespace

int main() {
    testGolden();
    testTotality();
    testChecker();
    testRepeatability();
    testSeeds();
    testVoices();
    testVersions();
    testCurve();
    testCost();
    testSampleRates();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
