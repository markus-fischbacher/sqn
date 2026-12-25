// Tests of the band-limited waves blsaw, blsqr, bltri (SPEC docs/SPEC-formelsprache-v2.0.md, sections 5 and 10). Golden
// values come from the independent Python reimplementation (core/tools/ref_operators_v2.py -> operators_v2_golden.inc)
// and are compared bit for bit. Numbers are printed so a failing run shows them.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "alias_measure.h"
#include "sqn/cost.h"
#include "sqn/curves.h"
#include "sqn/document.h"
#include "sqn/engine.h"
#include "sqn/exec.h"
#include "sqn/math.h"
#include "sqn/waves.h"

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

constexpr double kPi = math::kPiD;
using OpFn = float (*)(const waves::Tables&, OpState&, float, float, float, double);
float opSaw(const waves::Tables& t, OpState& s, float ph, float, float f, double dt) { return waves::blsaw(t, s, ph, f, dt); }
float opSqr(const waves::Tables& t, OpState& s, float ph, float w, float f, double dt) { return waves::blsqr(t, s, ph, w, f, dt); }
float opTri(const waves::Tables& t, OpState& s, float ph, float, float f, double dt) { return waves::bltri(t, s, ph, f, dt); }
constexpr OpFn kOps[3] = {opSaw, opSqr, opTri};
const char* const kNames[3] = {"blsaw", "blsqr", "bltri"};

uint64_t hashOf(const std::vector<float>& v) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (float x : v) {
        uint32_t b;
        std::memcpy(&b, &x, 4);
        h = (h ^ b) * 0x100000001b3ull;
    }
    return h;
}

// The phase inputs of the golden streams (the same code as bl_phases in the Python script).
std::vector<float> goldenPhases(int kind, int sr, int n) {
    std::vector<float> out(static_cast<size_t>(n));
    if (kind == 1) {
        for (int i = 0; i < n; ++i) out[static_cast<size_t>(i)] = static_cast<float>(static_cast<double>(rnd::mix(static_cast<uint64_t>(i)) >> 40) / 16777216.0);
        return out;
    }
    if (kind == 2) return std::vector<float>(static_cast<size_t>(n), 0.3f);
    const double f0 = kind == 0 ? 5.0 : (kind == 3 ? -30.0 : (kind == 4 ? 14.0 : 300.0));
    const double f1 = kind == 0 ? 24000.0 : (kind == 3 ? -5000.0 : (kind == 4 ? 21.0 : 300.0));
    double p = 0.0;
    for (int i = 0; i < n; ++i) {
        out[static_cast<size_t>(i)] = static_cast<float>(p);
        if (kind == 5 && (i % 97 == 96 || i % 970 == 97)) p = waves::wrap(p + 0.4);
        p = waves::wrap(p + (f0 + (f1 - f0) * i / n) / sr);
    }
    return out;
}

// ---------------------------------------------------------------- golden values

void testGolden() {
    const auto start = std::chrono::steady_clock::now();
    auto built = std::make_unique<waves::Tables>();
    waves::build(*built, waves::dampedAbove);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const waves::Tables& t = waves::tables();
    std::printf("  tables: %zu bytes, built in %.1f ms\n", sizeof(waves::Tables), ms);
    CHECK(std::memcmp(&t, built.get(), sizeof t) == 0);

    auto words = [](const float* v) { return hashOf(std::vector<float>(v, v + waves::kSize)); };
    for (int i = 0; i < waves::kSteps; ++i) {
        CHECK(words(t.saw[i]) == kSawTableHashes[i]);
        CHECK(words(t.tri[i]) == kTriTableHashes[i]);
    }
    // The values of the spec (5.2): N = 1, 2, 8 are tables; N = 46 is not in the list, so the series is summed here.
    CHECK(std::fabs(t.saw[0][1024] - 0.405285f) < 5e-7f);
    CHECK(std::fabs(t.saw[1][1024] - 0.636620f) < 5e-7f);
    CHECK(std::fabs(t.saw[6][512] - 0.244790f) < 5e-7f);
    double sum = 0;
    for (int n = 1, N = 46; n <= N; ++n) {
        const int n0 = waves::dampedAbove(N);
        const double a = n > n0 ? kPi * (n - n0) / (N + 1 - n0) : 0.0;
        sum += ((n & 1) ? 1.0 : -1.0) * (n > n0 ? std::sin(a) / a : 1.0) * std::sin(2 * kPi * n * 0.25) / n;
    }
    CHECK(std::fabs(2 / kPi * sum - 0.500431) < 5e-7);
    // Our double sine against the library one.
    double worst = 0;
    for (int i = -9000; i <= 9000; ++i) worst = std::max(worst, std::fabs(math::sinTurnD(i / 3000.0) - std::sin(2 * kPi * (i / 3000.0))));
    CHECK(worst < 1e-14);  // the library gets a rounded 2 pi t

    // Peaks (5.2 "Spitze"): saw, pulse of width 0.1, and the worst width. The spec's row for the worst width says 1.22 /
    // 1.18 / 1.16 for N = 48, 192, 1024, which only holds away from widths near 0 and 1.
    const double peaks[6][4] = {{1, 0.405, 1.051, 1.077}, {2, 0.732, 1.120, 1.284}, {10, 1.065, 1.330, 1.338},
                                {48, 1.151, 1.174, 1.348}, {192, 1.168, 1.174, 1.348}, {1024, 1.163, 1.164, 1.327}};
    for (const auto& row : peaks) {
        const int i = t.step[static_cast<int>(row[0])];
        CHECK(waves::kHarmonics[static_cast<size_t>(i)] == static_cast<int>(row[0]));
        const float* s = t.saw[i];
        auto pulse = [&](int w) {  // width = w / 4096
            double m = 0;
            for (int k = 0; k < 4096; ++k)
                m = std::max(m, std::fabs(double(s[(k + 2048 - w) & 4095]) - s[(k + 2048) & 4095] + 2.0 * w / 4096 - 1));
            return m;
        };
        double saw = 0, any = 0;
        for (int k = 0; k < 4096; ++k) saw = std::max(saw, std::fabs(double(s[k])));
        for (int w = 0; w <= 4096; w += 2) any = std::max(any, pulse(w));
        CHECK(std::fabs(saw - row[1]) < 0.002);
        CHECK(std::fabs(std::max(pulse(409), pulse(410)) - row[2]) < 0.002);
        CHECK(std::fabs(any - row[3]) < 0.002);
    }

    for (const BlRow& r : kBlRows) {
        const std::vector<float> ph = goldenPhases(r.phases, r.sr, 20000);
        for (int w = 0; w < 3; ++w) {
            OpState s;
            std::vector<float> out(ph.size());
            for (size_t i = 0; i < ph.size(); ++i) out[i] = kOps[w](t, s, ph[i], r.width, r.first, 1.0 / r.sr);
            if (hashOf(out) != r.hash[w]) std::printf("  stream %d, %d Hz: %s differs\n", r.phases, r.sr, kNames[w]);
            CHECK(hashOf(out) == r.hash[w]);
        }
    }
}

// ---------------------------------------------------------------- formulas: executors, block sizes, totality

// Runs a compiled formula with fixed values of k1, k2 and freq.
std::vector<float> run(const std::string& formula, int sr, int n, float k1, float k2, float freq, EvalMode mode = EvalMode::Block,
                       int block = kMaxBlock, OpState* state = nullptr) {
    const CompileResult r = compileFormula(formula);
    CHECK(r.ok);
    std::vector<float> out(static_cast<size_t>(n));
    if (!r.ok) return out;
    std::vector<float> in(3 * kMaxBlock), scratch(static_cast<size_t>(kMaxTemps) * kMaxBlock);
    std::fill(in.begin(), in.begin() + kMaxBlock, k1);
    std::fill(in.begin() + kMaxBlock, in.begin() + 2 * kMaxBlock, k2);
    std::fill(in.begin() + 2 * kMaxBlock, in.end(), freq);
    ExecContext ctx;
    ctx.scratch = scratch.data();
    ctx.dt = 1.0 / sr;
    ctx.inputs[kInKnob0] = in.data();
    ctx.inputs[kInKnob0 + 1] = in.data() + kMaxBlock;
    ctx.inputs[kInFreq] = in.data() + 2 * kMaxBlock;
    OpState own[kMaxStateful];
    OpState* ops = state ? state : own;
    for (int pos = 0; pos < n;) {
        const int c = std::min(block, n - pos);
        execute(r.program, ctx, c, out.data() + pos, mode, MathKind::Sqn, nullptr, ops);
        pos += c;
    }
    return out;
}

void testExecutors() {
    const std::string all = "blsaw(phasor(k1)) + 0.5 * blsqr(phasor(k1 * 1.5), k2) + bltri(phasor(k1 * 0.5) + 0.1 * blsaw(phasor(3.0)))";
    const std::vector<float> ref = run(all, 48000, 20000, 700.0f, 0.2f, 700.0f);
    for (int block : {1, 7, 128}) CHECK(run(all, 48000, 20000, 700.0f, 0.2f, 700.0f, EvalMode::Block, block) == ref);
    CHECK(run(all, 48000, 20000, 700.0f, 0.2f, 700.0f, EvalMode::PerSample, 33) == ref);
    // The first sample takes `freq` (here the limit is 20000 / 9000 = 2.2 harmonics), later samples the measured phase.
    const std::vector<float> a = run("blsaw(phasor(k1) + 0.25)", 48000, 3, 100.0f, 0, 9000.0f);
    const std::vector<float> b = run("blsaw(phasor(k1) + 0.25)", 48000, 3, 100.0f, 0, 100.0f);
    CHECK(a[0] != b[0] && a[1] == b[1] && a[2] == b[2]);
    CHECK(std::fabs(a[0] - (0.636620f + 0.0f)) < 0.3f && std::fabs(b[0] - 0.5f) < 0.01f);
}

void testTotality() {
    const float inf = std::numeric_limits<float>::infinity();
    const float values[] = {0.0f, -0.0f, 1e30f, -1e30f, 1e-30f, -1e-30f, std::numeric_limits<float>::quiet_NaN(), inf, -inf, 0.5f, 1.0f, -1.0f, 3.4e38f};
    const waves::Tables& t = waves::tables();
    bool ok = true;
    for (int w = 0; w < 3; ++w)
        for (float ph : values)
            for (float width : values)
                for (float freq : values) {
                    OpState s;
                    for (int i = 0; i < 4; ++i) {  // the same and a jumping phase
                        const float y = kOps[w](t, s, i == 3 ? 0.77f : ph, width, freq, 1.0 / 48000.0);
                        const bool fine = std::isfinite(y) && std::fabs(y) < 1.4f && s.b[0] >= 0.0 && s.b[0] < 1.0;
                        if (!fine) std::printf("  %s(%g, %g), freq %g: %g\n", kNames[w], static_cast<double>(ph), static_cast<double>(width), static_cast<double>(freq), static_cast<double>(y));
                        ok = ok && fine;
                    }
                }
    CHECK(ok);
    // Above the limit there is silence, also the constant part of a pulse.
    OpState s;
    CHECK(waves::blsqr(t, s, 0.3f, 0.1f, 20001.0f, 1.0 / 48000.0) == 0.0f);
}

// ---------------------------------------------------------------- table switching

void testSwitching() {
    const waves::Tables& t = waves::tables();
    // Sweeping the number of harmonics at a fixed phase: the output moves continuously, also into the last table, whose
    // blend runs from q = 1024 to 1280 (5.1, step 4).
    double worst = 0, atTop = 0;
    for (int k = 0; k < 4096; k += 1) {
        const double p = k / 4096.0;
        double last = 0;
        for (double q = 1.0; q <= waves::kTopHarmonics; q += q < 40 ? 0.01 : 1.0) {
            const double v = waves::blend(t.saw, waves::blendFor(t, q), p);
            // a step of q changes w by dq / (N(i+1) - N(i)), so the change is bounded by the two neighbour tables
            if (q > 1.0) worst = std::max(worst, std::fabs(v - last) / (q < 40 ? 0.01 : 1.0));
            last = v;
        }
        const double below = waves::blend(t.saw, waves::blendFor(t, 1023.999999), p), top = waves::blend(t.saw, waves::blendFor(t, 1024.0), p);
        atTop = std::max(atTop, std::fabs(top - below));
        // below the blend only the second largest table, from its end on exactly the last one
        CHECK(top == waves::read(t.saw[waves::kSteps - 2], p));
        CHECK(waves::blend(t.saw, waves::blendFor(t, waves::kTopHarmonics), p) == waves::read(t.saw[waves::kSteps - 1], p));
    }
    std::printf("  blsaw: change per harmonic of q at most %.3f, step at q = 1024 (f about 19.5 Hz): %.6f\n", worst, atTop);
    CHECK(worst < 1.0);
    CHECK(atTop < 1e-5);
}

// ---------------------------------------------------------------- phase jumps

void testHold() {
    constexpr double dt = 1.0 / 48000.0;
    // q of every sample of a phase sequence; 100 Hz gives q = 200.
    auto qOf = [&](const std::vector<double>& steps) {
        OpState s;
        std::vector<double> q;
        double p = 0.0;
        for (double step : steps) {
            p = waves::wrap(p + step);
            q.push_back(waves::measure(s, static_cast<float>(p), 100.0f, dt).q);
        }
        return q;
    };
    const double calm = 100.0 * dt, jump = 0.3;  // 0.3 turns in a sample are 14.4 kHz
    const std::vector<double> one = qOf({calm, calm, jump, calm, calm});
    for (double q : one) CHECK(std::fabs(q - 200.0) < 0.1);
    // Never twice in a row: a tone that really is that high is followed after one sample.
    const std::vector<double> high = qOf({calm, calm, jump, jump, jump});
    CHECK(std::fabs(high[2] - 200.0) < 0.1 && std::fabs(high[3] - 20000.0 / 14400.0) < 0.01 && std::fabs(high[4] - high[3]) < 0.01);
    // The first value is not measured, so the second sample is never held back to it.
    CHECK(std::fabs(qOf({calm, jump})[1] - 20000.0 / 14400.0) < 0.01);
    // Less than a tenth of the rate, or less than double: measured as it is.
    CHECK(std::fabs(qOf({calm, calm, 0.09})[2] - 20000.0 / (0.09 * 48000.0)) < 0.1);
    CHECK(std::fabs(qOf({calm, 0.2, 0.39})[2] - 20000.0 / (0.39 * 48000.0)) < 0.01);
}

// ---------------------------------------------------------------- engine

SlotDef slot(Role r, const std::string& f, int pitchSource = -1) {
    SlotDef s;
    s.role = r;
    s.formula = f;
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

// Both channels, interleaved. `block` 0 = random sizes. Events sit on multiples of 6144.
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

Event on(int at, int note) { return {at, [=](Synth& s) { s.noteOn(note, 0.8f); }}; }
Event off(int at, int note) { return {at, [=](Synth& s) { s.noteOff(note); }}; }

double maxStep(const std::vector<float>& v, int from, int to) {  // left channel
    double m = 0;
    for (int i = from + 1; i < to; ++i) m = std::max(m, static_cast<double>(std::fabs(v[static_cast<size_t>(2 * i)] - v[static_cast<size_t>(2 * i - 2)])));
    return m;
}

void testEngine() {
    PatchDef p = patchOf({
        slot(Role::Pitch, "2 * sin1(beat) + 24 * exp(-t * 30)"),
        slot(Role::Osc, "0.3 * blsaw(ph) + 0.2 * blsqr(ph, 0.5 + 0.45 * sin1(t)) + 0.3 * bltri(frac(2 * ph))", 0),
        slot(Role::Shaper, "x + 0.2 * blsaw(phasor(freq * 1.51)) + 0.1 * blsqr(phasor(311), 0.3)"),
        slot(Role::Amp, "gate + (1 - gate) * exp(-t_off * 20)"),
    });
    p.slots[2].oversample = 4;
    p.unison = 3;
    p.unisonDetuneCents = 12.0f;
    p.unisonWidth = 0.7f;
    const auto glide = [](Synth& s) {
        s.setVoiceMode(VoiceMode::Legato);
        s.setGlideTime(0.2f);
    };
    const std::vector<Event> ev = {on(0, 40), {6144, [](Synth& s) { s.pitchBend(1.0f); }}, on(12288, 76), off(24576, 76)};
    const std::vector<float> ref = render(p, 36864, 128, ev, 48000.0, glide);
    double peak = 0;
    bool finite = true;
    for (float x : ref) peak = std::max(peak, static_cast<double>(std::fabs(x))), finite = finite && std::isfinite(x);
    CHECK(finite && peak > 0.1);
    for (int block : {1, 2048, 0}) CHECK(render(p, 36864, block, ev, 48000.0, glide) == ref);

    // Note start, legato, mono retrigger, stealing and bypass: a slow triangle against the naive tri in the very same
    // events. A wrong table that clicks would give a larger step between two samples.
    struct Case {
        const char* name;
        std::vector<Event> events;
        std::function<void(Synth&)> setup;
    };
    const std::vector<Event> two = {on(0, 48), on(6144, 49)};
    const Case cases[] = {
        {"held", {on(0, 48)}, {}},
        {"legato", two, [](Synth& s) { s.setVoiceMode(VoiceMode::Legato); }},
        {"mono", two, [](Synth& s) { s.setVoiceMode(VoiceMode::Mono); }},
        {"steal", two, [](Synth& s) { s.setPolyphony(1); }},
        {"bypass", {on(0, 48), {6144, [](Synth& s) { s.setSlotBypass(1); }}, {18432, [](Synth& s) { s.setSlotBypass(0); }}}, {}},
    };
    for (const Case& c : cases) {
        const double band = maxStep(render(patchOf({slot(Role::Osc, "0.3 * bltri(ph)")}), 48000, 128, c.events, 48000.0, c.setup), 0, 48000);
        const double naive = maxStep(render(patchOf({slot(Role::Osc, "0.3 * tri(ph)")}), 48000, 128, c.events, 48000.0, c.setup), 0, 48000);
        std::printf("  %-6s largest sample step: bltri %.5f, tri %.5f\n", c.name, band, naive);
        CHECK(band < 1.2 * naive);  // a band-limited triangle turns its corners with up to about 1.12 times the slope
    }

    // Phase jumps: the frequency is held over the jump, so that sample reads the tables of the steady frequency too.
    const std::string jumping = "phasor(k1) + 0.3 * floor(2.0 * phasor(70.0))";
    const std::vector<float> ph = run(jumping, 48000, 48000, 110.0f, 0, 110.0f);
    const std::vector<float> y = run("blsaw(" + jumping + ")", 48000, 48000, 110.0f, 0, 110.0f);
    const waves::Tables& t = waves::tables();
    double worst = 0, between = 0;
    int jumps = 0;
    for (size_t i = 1; i < ph.size(); ++i) {
        double d = static_cast<double>(ph[i]) - ph[i - 1];
        d -= std::floor(d + 0.5);
        const double steady = waves::blend(t.saw, waves::blendFor(t, 20000.0 / 110.0), waves::wrap(ph[i]));
        const double off = std::fabs(y[i] - steady);
        if (std::fabs(d - 110.0 / 48000.0) > 0.01)
            ++jumps, worst = std::max(worst, off);
        else
            between = std::max(between, off);
    }
    std::printf("  phase jumps of 0.3 turns at 110 Hz: %d jumps, the jump sample is up to %.4f away from the steady table (others %.4f)\n", jumps, worst, between);
    CHECK(jumps > 100 && worst < 0.001 && between < 0.001);
}

// ---------------------------------------------------------------- aliasing

struct Spectrum {
    double worst, sum;  // strongest and summed non-harmonic power up to 20 kHz against the fundamental, dB
};

// A held note with the given formula in an Osc slot, its fundamental moved to f0 by a constant Pitch slot.
Spectrum aliasOf(const std::string& formula, double f0) {
    char pitch[64];
    std::snprintf(pitch, sizeof pitch, "%.9f", 12.0 * std::log2(f0 / 440.0));
    const std::vector<float> v = render(patchOf({slot(Role::Pitch, pitch), slot(Role::Osc, formula, 0)}), 4096 + 16384, 128, {on(0, 69)});
    constexpr int kN = 16384;
    std::vector<std::complex<double>> x(kN);
    for (int i = 0; i < kN; ++i) {
        const double w = 2 * kPi * i / kN;
        x[static_cast<size_t>(i)] = v[static_cast<size_t>(2 * (4096 + i))] * (0.35875 - 0.48829 * std::cos(w) + 0.14128 * std::cos(2 * w) - 0.01168 * std::cos(3 * w));
    }
    alias::fft(x);
    const double fb = f0 * kN / 48000.0;
    const int bin20k = static_cast<int>(20000.0 / 48000.0 * kN);
    double fundamental = 0, worst = 1e-30, bad = 0;
    for (int b = static_cast<int>(fb) - 4; b <= static_cast<int>(fb) + 5; ++b) fundamental = std::max(fundamental, std::norm(x[static_cast<size_t>(b)]));
    double whole = 0;  // power of the fundamental including the window's main lobe
    for (int b = static_cast<int>(fb) - 6; b <= static_cast<int>(fb) + 7; ++b) whole += std::norm(x[static_cast<size_t>(b)]);
    for (int b = 8; b <= bin20k; ++b) {
        const double h = std::round(b / fb);
        if (h >= 1 && std::fabs(b - h * fb) <= 7.0) continue;
        worst = std::max(worst, std::norm(x[static_cast<size_t>(b)]));
        bad += std::norm(x[static_cast<size_t>(b)]);
    }
    return {10 * std::log10(worst / fundamental), 10 * std::log10(std::max(bad, 1e-30) / whole)};
}

void testAliasing() {
    std::printf("  aliasing up to 20 kHz against the fundamental, strongest / sum, dB\n  %9s %16s %16s %16s %16s\n", "f0 Hz", "saw (naive)", "blsaw", "blsqr 0.2", "bltri");
    double worst[3] = {-300, -300, -300}, worstSum[3] = {-300, -300, -300};
    // Third-octave steps from 157 Hz to 12.7 kHz, and the three notes of the spec (5.2). Steps that divide the sample rate
    // are left out (the aliases would land on harmonics).
    for (double f : {157.5, 198.4, 315.0, 434.0, 630.0, 793.7, 1259.9, 1587.4, 2496.0, 3174.8, 5039.7, 6349.6, 9996.0, 12699.2}) {
        const Spectrum n = aliasOf("saw(ph)", f);
        const char* formulas[3] = {"blsaw(ph)", "blsqr(ph, 0.2)", "bltri(ph)"};
        std::printf("  %9.1f %7.1f /%7.1f", f, n.worst, n.sum);
        for (int w = 0; w < 3; ++w) {
            const Spectrum s = aliasOf(formulas[w], f);
            std::printf(" %7.1f /%7.1f", s.worst, s.sum);
            worst[w] = std::max(worst[w], s.worst);
            worstSum[w] = std::max(worstSum[w], s.sum);
        }
        std::printf("\n");
    }
    for (int w = 0; w < 3; ++w) {
        std::printf("  %s: worst %.1f dB, worst sum %.1f dB\n", kNames[w], worst[w], worstSum[w]);
        CHECK(worstSum[w] < -60.0);
    }

    // While gliding (10 Hz to 12 kHz and back, exponential, 1 s each way): everything that is not one of the wanted
    // harmonics. The wanted signal is the sum of the two tables' series at the frequency measured from the phase, computed
    // here with double sine; what is left is interpolation error, which includes all aliasing.
    const waves::Tables& t = waves::tables();
    constexpr int kN = 96000;
    for (int w : {0, 2}) {
        OpState s;
        double phase = 0, lastFloat = 0, error = 0, signal = 0;
        for (int i = 0; i < kN; ++i) {
            const double x = i < kN / 2 ? static_cast<double>(i) / (kN / 2) : static_cast<double>(kN - i) / (kN / 2);
            const double f = 10.0 * std::pow(1200.0, x);
            const float ph = static_cast<float>(phase);
            const float y = kOps[w](t, s, ph, 0.5f, static_cast<float>(f), 1.0 / 48000.0);
            phase = waves::wrap(phase + f / 48000.0);
            double d = static_cast<double>(ph) - lastFloat;
            d -= std::floor(d + 0.5);
            const double measured = i == 0 ? static_cast<double>(static_cast<float>(f)) : std::fabs(d) * 48000.0;
            lastFloat = ph;
            if (i % 37 != 0) continue;  // every 37th sample is enough for the sums
            const double q = std::min(waves::kTopHarmonics, 20000.0 / measured);
            const waves::Blend b = waves::blendFor(t, q);
            double want = 0;
            for (int table : {b.i, b.i - 1}) {
                const double g = table == b.i ? b.w : 1.0 - b.w;
                if (table < 0 || g == 0.0) continue;
                const int N = waves::kHarmonics[static_cast<size_t>(table)], n0 = waves::dampedAbove(N);
                double sum = 0;
                for (int n = 1; n <= N; n += w == 2 ? 2 : 1) {
                    const double a = n > n0 ? kPi * (n - n0) / (N + 1 - n0) : 0.0;
                    const double sign = w == 2 ? (((n - 1) / 2) & 1 ? -1.0 : 1.0) / (static_cast<double>(n) * n) : ((n & 1) ? 1.0 : -1.0) / n;
                    sum += sign * (n > n0 ? std::sin(a) / a : 1.0) * std::sin(2 * kPi * n * static_cast<double>(ph));
                }
                want += g * sum * (w == 2 ? 8 / (kPi * kPi) : 2 / kPi);
            }
            error += (y - want) * (y - want);
            signal += want * want;
        }
        const double db = 10 * std::log10(error / signal);
        std::printf("  %s gliding 10 Hz .. 12 kHz: everything but the wanted harmonics %.1f dB\n", kNames[w], db);
        CHECK(db < -60.0);
    }
}

// ---------------------------------------------------------------- sample rates, oversampled slots

void testLevels() {
    std::printf("  RMS at 44.1 / 48 / 96 kHz\n");
    for (float f : {55.0f, 440.0f, 1760.0f, 7040.0f})
        for (const char* formula : {"blsaw(phasor(k1))", "blsqr(phasor(k1), 0.25)", "bltri(phasor(k1))"}) {
            double db[3];
            int i = 0;
            for (int sr : {44100, 48000, 96000}) {
                const std::vector<float> v = run(formula, sr, 2 * sr, f, 0, f);
                double sq = 0;
                for (float y : v) sq += double(y) * y;
                db[i++] = 10 * std::log10(sq / static_cast<double>(v.size()));
            }
            std::printf("  %-26s %6.0f Hz: %6.2f %6.2f %6.2f dB\n", formula, static_cast<double>(f), db[0], db[1], db[2]);
            // 0.45 * 44100 is a little below 20 kHz, so one harmonic table can differ near the top.
            CHECK(std::fabs(db[0] - db[1]) < 0.2 && std::fabs(db[2] - db[1]) < 0.2);
        }
}

// An oversampled Shaper measures the frequency at its own rate, so up to 20 kHz stays.
void testOversampled() {
    for (int os : {1, 4}) {
        PatchDef p = patchOf({slot(Role::Osc, "0"), slot(Role::Shaper, "blsaw(phasor(1259.9))")});
        p.slots[1].oversample = os;
        const std::vector<float> v = render(p, 4096 + 16384, 128, {on(0, 69)});
        std::vector<std::complex<double>> x(16384);
        for (size_t i = 0; i < x.size(); ++i) x[i] = v[2 * (4096 + i)] * (0.5 - 0.5 * std::cos(2 * kPi * static_cast<double>(i) / 16384));
        alias::fft(x);
        auto mag = [&](int h) {
            const int b = static_cast<int>(h * 1259.9 * 16384 / 48000 + 0.5);
            return 20 * std::log10(std::abs(x[static_cast<size_t>(b)]) + 1e-30);
        };
        std::printf("  oversampling %d: harmonic 10 (12.6 kHz) %.1f dB below the fundamental\n", os, mag(1) - mag(10));
        CHECK(std::fabs((mag(1) - mag(10)) - 20.0) < 3.0);
    }
}

// ---------------------------------------------------------------- checker, curve, cost

std::string codeOf(const std::string& f, bool audio = true, int version = 2) {
    CompileOptions opt;
    opt.audioRate = audio;
    opt.languageVersion = version;
    const CompileResult r = compileFormula(f, opt);
    return r.ok ? "ok" : r.errors.front().code;
}

void testChecker() {
    for (const char* f : {"blsaw(ph)", "blsqr(ph, 0.5)", "bltri(ph)"}) {
        CompileOptions o;
        o.allowPhase = true;
        const CompileResult r = compileFormula(f, o);
        CHECK(r.ok && r.program.waves == &waves::tables() && r.program.reads(kInFreq) && r.program.stateful.size() == 1);
        CHECK(codeOf(f, true, 1) == "SQN-P015");
        CHECK(codeOf(f, false) == "SQN-P041");
        CHECK(usesLanguage2(f));
    }
    CHECK(codeOf("blsaw()") == "SQN-P016" && codeOf("blsqr(t)") == "SQN-P016" && codeOf("bltri(t, 1)") == "SQN-P016");
    CompileOptions slow;
    slow.audioRate = false;
    const char* replacement[3] = {"'saw'", "'sqr'", "'tri'"};
    const char* calls[3] = {"blsaw(t)", "blsqr(t, 0.5)", "bltri(t)"};
    for (int i = 0; i < 3; ++i) {
        const CompileResult r = compileFormula(calls[i], slow);
        CHECK(!r.ok && r.errors.front().message.find(replacement[i]) != std::string::npos);
    }
    CHECK(compileFormula("sin1(t)").program.waves == nullptr);
    // The waves have no seed and do not move the numbers of the random calls.
    const CompileResult r = compileFormula("noise() + blsaw(t) + noise()");
    CHECK(r.ok && r.program.randomCall.size() == 3 && r.program.randomCall[0] == 0 && r.program.randomCall[2] == 1);
    std::string many = "blsaw(t)";
    for (int i = 0; i < 15; ++i) many += " + bltri(t)";
    CHECK(codeOf(many) == "ok" && codeOf(many + " + blsaw(t)") == "SQN-P026");
}

void testCurve() {
    Document d;
    SlotDoc a;
    a.id = 1;
    a.formula = "blsaw(ph)";
    d.slots = {a};
    curves::CurveSource src;
    CHECK(src.update(d));
    const curves::Curve c = src.curve(d, 0);
    CHECK(c.valid && !c.fallback);
    // One period of A4 (440 Hz): 45.45 harmonics, between the tables with 32 and 40 (w towards 40).
    const waves::Tables& t = waves::tables();
    for (int i : {10, 32, 96}) {
        const float ph = static_cast<float>(i) / 127.0f;
        const double want = waves::blend(t.saw, waves::blendFor(t, 20000.0 / 440.0), ph);
        CHECK(std::fabs(c.y[static_cast<size_t>(i)] - want) < 0.01);
    }
}

void testCost() {
    for (Op op : {Op::BlSaw, Op::BlSqr, Op::BlTri}) CHECK(cost::opCost(op).audio > 0 && cost::opCost(op).control > 0);
    PatchDef p = patchOf({slot(Role::Osc, "blsaw(ph * k1) + blsqr(ph, k2) + bltri(ph)")});
    const double low = cost::estimate(*compilePatch(p).patch).perVoice;
    p.knobs[0] = 9.0f;
    p.knobs[1] = 0.9f;
    CHECK(cost::estimate(*compilePatch(p).patch).perVoice == low);
    const auto voices = [](const char* f, int calls) {
        std::string s = f;
        for (int i = 1; i < calls; ++i) s += std::string(" + ") + f;
        return cost::estimate(*compilePatch(patchOf({slot(Role::Osc, s)})).patch).maxVoices;
    };
    for (const char* f : {"blsaw(ph)", "blsqr(ph, 0.3)", "bltri(ph)"})
        std::printf("  max voices with 1, 4, 8, 16 calls of %-15s %d %d %d %d\n", f, voices(f, 1), voices(f, 4), voices(f, 8), voices(f, 16));
    CHECK(voices("blsaw(ph)", 4) == 32);
}

// ---------------------------------------------------------------- blocks and parameter morph

// A block may call the waves: it sounds bit for bit like the formula written by hand, and it keeps the role rule.
void testInBlock() {
    BlockCopy c;
    c.id = "hollow";
    c.params = {"width"};
    c.formula = "0.3 * blsqr(ph, width) + 0.2 * blsaw(phasor(freq * 1.5)) + 0.2 * bltri(ph)";
    c.maxFrequencyHz = 10;
    PatchDef call = patchOf({slot(Role::Osc, "hollow(0.2)")});
    call.blocks = {c};
    const PatchDef hand = patchOf({slot(Role::Osc, "0.3 * blsqr(ph, 0.2) + 0.2 * blsaw(phasor(freq * 1.5)) + 0.2 * bltri(ph)")});
    const std::vector<float> a = render(call, 8192, 128, {on(0, 57)});
    CHECK(!a.empty() && a == render(hand, 8192, 128, {on(0, 57)}));
    CompileOptions slow;
    slow.audioRate = false;
    slow.blocks = &call.blocks;
    const CompileResult r = compileFormula("hollow(0.2)", slow);
    CHECK(!r.ok && r.errors.front().code == "SQN-P042");
}

// A parameter morph between two formulas with a wave: the ends are the two slots, the middle is the middle width.
void testParamMorph() {
    PatchDef p = patchOf({slot(Role::Osc, "0.3 * blsqr(ph, k1)"), slot(Role::Osc, "0.3 * blsqr(ph, k2)"), slot(Role::Shaper, "morph1")});
    p.knobs[0] = 0.1f;
    p.knobs[1] = 0.5f;
    p.morphs[0].present = true;
    p.morphs[0].a = {false, 0};
    p.morphs[0].b = {false, 1};
    p.morphs[0].method = NodeMethod::Params;
    for (const auto& [pos, width] : {std::pair<float, float>{0.0f, 0.1f}, {0.5f, 0.3f}, {1.0f, 0.5f}}) {
        p.morphs[0].pos = pos;
        PatchDef one = patchOf({slot(Role::Osc, "0.3 * blsqr(ph, k1)")});
        one.knobs[0] = width;
        const std::vector<float> m = render(p, 8192, 128, {on(0, 57)}), want = render(one, 8192, 128, {on(0, 57)});
        double diff = m.size() == want.size() && !m.empty() ? 0.0 : 1e9, peak = 0;
        for (size_t i = 0; i < m.size() && i < want.size(); ++i) {
            diff = std::max(diff, static_cast<double>(std::fabs(m[i] - want[i])));
            peak = std::max(peak, static_cast<double>(std::fabs(m[i])));
        }
        CHECK(diff < 1e-6 && peak > 0.05);
    }
}

}  // namespace

int main() {
    testGolden();
    testExecutors();
    testTotality();
    testSwitching();
    testHold();
    testEngine();
    testAliasing();
    testLevels();
    testOversampled();
    testChecker();
    testCurve();
    testCost();
    testInBlock();
    testParamMorph();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
