// Band-limited waves of language version 2: blsaw(ph), blsqr(ph, width), bltri(ph)
// (SPEC docs/SPEC-formelsprache-v2.0.md, section 5). The spec is authoritative down to the order of the arithmetic steps.
//
// Each wave is a set of 28 ready-made tables with N harmonics. The operator measures the frequency from the phase it gets,
// picks the two tables below the limit and crossfades between them, so nothing above the limit is ever read and gliding
// switches nothing. The tables are computed once, with our own sine and only + - * /, so they are bit-identical
// everywhere. They are built by the first compileFormula() that uses one of the waves, never on the audio thread, and
// shared by all voices and plugin instances.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "program.h"
#include "random_ops.h"

namespace sqn::waves {

inline constexpr int kSize = 4096;  // values per table
inline constexpr int kSteps = 28;
// Number of harmonics of each table.
inline constexpr std::array<int, kSteps> kHarmonics = {1,  2,  3,  4,  5,   6,   8,   10,  12,  16,  20,  24,  32,  40,
                                                       48, 64, 80, 96, 128, 160, 192, 256, 320, 384, 512, 640, 768, 1024};
inline constexpr int kMaxHarmonics = 1024;
inline constexpr double kMaxHz = 20000.0;    // no harmonic above min(kMaxHz, kMaxRatio * rate of the slot)
inline constexpr double kMaxRatio = 0.45;

// THE damping decision (L12, a start value until the listening comparison): the harmonics n <= dampedAbove(N) of a table
// with N harmonics keep their full strength, those above get the Lanczos factor sin(a)/a, a = pi (n - n0) / (N + 1 - n0).
// Top quarter: 3 * N / 4. All harmonics: 0. No damping: N. Changing it changes the golden values of the tests
// (core/tools/ref_operators_v2.py has the same line).
inline constexpr int dampedAbove(int harmonics) { return 3 * harmonics / 4; }
using DampingRule = int (*)(int harmonics);

struct Tables {
    float saw[kSteps][kSize];
    float tri[kSteps][kSize];
    uint8_t step[kMaxHarmonics + 1];  // step[n]: index of the largest table with at most n harmonics (n >= 1)
};

// Fills `t`. Takes some milliseconds; never call it on the audio thread.
void build(Tables& t, DampingRule rule);
// The shared tables with dampedAbove(), built at the first call (thread safe, but it blocks: not for the audio thread).
const Tables& tables();

// Phase 0 .. just below 1 of a finite number.
inline double wrap(double x) {
    x = x - std::floor(x);
    return x >= 1.0 ? 0.0 : x;  // a tiny negative number rounds up to 1
}

// Phase and table position of one sample. OpState: flag = a last phase exists, b[0] = last phase.
struct Position {
    double phase;
    double q;  // harmonics that fit below the limit, at most kMaxHarmonics; below 1: silence
};

// The frequency is measured from the circular distance to the last phase; the first sample takes the input `freq`.
inline Position measure(OpState& s, float ph, float freq, double dt) {
    const double p = wrap(rnd::arg(ph, -3.5e38, 3.5e38));
    const double sr = static_cast<double>(rnd::wholeRate(dt));
    double f;
    if (s.flag) {
        double d = p - s.b[0];
        d = d - std::floor(d + 0.5);
        f = std::fabs(d) * sr;
    } else {
        f = std::fabs(rnd::arg(freq, -3.5e38, 3.5e38));
    }
    s.flag = true;
    s.b[0] = p;
    const double share = kMaxRatio * sr;
    const double limit = share < kMaxHz ? share : kMaxHz;
    double q = limit / (f > 1e-6 ? f : 1e-6);
    if (q > kMaxHarmonics) q = kMaxHarmonics;
    return {p, q};
}

// Linear interpolation in one table, p in [0, 1).
inline double read(const float* t, double p) {
    const double pos = p * kSize;
    const int k = static_cast<int>(pos);
    const double r = pos - k;
    const double a = t[k & (kSize - 1)], b = t[(k + 1) & (kSize - 1)];
    return a + r * (b - a);
}

// The crossfade of the two tables for q >= 1: T(i-1) + w * (T(i) - T(i-1)), T(-1) is silence.
struct Blend {
    int i;
    double w;
};
inline Blend blendFor(const Tables& t, double q) {
    const int i = t.step[static_cast<int>(q)];
    if (i == kSteps - 1) return {i, 1.0};  // q = 1024: the last table (blend() reads only that one)
    const double lo = kHarmonics[static_cast<size_t>(i)], hi = kHarmonics[static_cast<size_t>(i) + 1];
    const double w = (q - lo) / (hi - lo);
    return {i, w < 0.0 ? 0.0 : (w > 1.0 ? 1.0 : w)};
}
inline double blend(const float (&wave)[kSteps][kSize], const Blend& b, double p) {
    const double hi = read(wave[b.i], p);
    if (b.i == kSteps - 1) return hi;
    const double lo = b.i > 0 ? read(wave[b.i - 1], p) : 0.0;
    return lo + b.w * (hi - lo);
}

inline float blsaw(const Tables& t, OpState& s, float ph, float freq, double dt) {
    const Position x = measure(s, ph, freq, dt);
    if (x.q < 1.0) return 0.0f;
    return static_cast<float>(blend(t.saw, blendFor(t, x.q), x.phase));
}

inline float bltri(const Tables& t, OpState& s, float ph, float freq, double dt) {
    const Position x = measure(s, ph, freq, dt);
    if (x.q < 1.0) return 0.0f;
    return static_cast<float>(blend(t.tri, blendFor(t, x.q), x.phase));
}

// Difference of two saws: blsaw(ph + 0.5 - width) - blsaw(ph + 0.5) + 2 * width - 1, one phase history (that of ph).
inline float blsqr(const Tables& t, OpState& s, float ph, float width, float freq, double dt) {
    const Position x = measure(s, ph, freq, dt);
    if (x.q < 1.0) return 0.0f;
    const double w = rnd::arg(width, 0.0, 1.0);
    const Blend b = blendFor(t, x.q);
    const double first = blend(t.saw, b, wrap(x.phase + 0.5 - w)), second = blend(t.saw, b, wrap(x.phase + 0.5));
    return static_cast<float>(((first - second) + 2.0 * w) - 1.0);
}

// One sample of any of the three; a, b, c are the operands of the instruction (the last one is always `freq`).
inline float step(Op op, const Tables& t, OpState& s, float a, float b, float c, double dt) {
    switch (op) {
        case Op::BlSaw: return blsaw(t, s, a, b, dt);
        case Op::BlSqr: return blsqr(t, s, a, b, c, dt);
        case Op::BlTri: return bltri(t, s, a, b, dt);
        default: return 0.0f;
    }
}

}  // namespace sqn::waves
