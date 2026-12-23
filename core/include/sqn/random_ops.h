// Operators of language version 2: noise, pink noise, random steps, logistic map, Lorenz system and phase counter
// (SPEC docs/SPEC-formelsprache-v2.0.md). The spec is authoritative down to the order of the arithmetic steps: a
// product written as (a * b) * c must not be re-associated, the results have to be the same bit for bit everywhere.
//
// Only + - * / on float and double and unsigned integer arithmetic, no system math. Every argument is checked first
// (NaN and infinity become 0, then the allowed range), so no operator can produce NaN or infinity. Both executors and
// the curve preview call these very functions, one per sample or control tick, so the block size changes nothing.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>

#include "program.h"

namespace sqn::rnd {

inline constexpr uint64_t kGolden = 0x9E3779B97F4A7C15ull;

// The finalizer of SplitMix64 (public domain), modulo 2^64.
constexpr uint64_t mix(uint64_t z) {
    z = z + kGolden;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

// seed = mix(mix(mix(mix(slot_id) ^ call) ^ note) ^ unison). The first two steps do not depend on the note, the
// compiled patch keeps them (seedBase), a new voice finishes them (seedFor).
constexpr uint64_t seedBase(uint32_t slotId, uint32_t call) { return mix(mix(slotId) ^ call); }
constexpr uint64_t seedFor(uint64_t base, int note, int unison) { return mix(mix(base ^ static_cast<uint64_t>(note)) ^ static_cast<uint64_t>(unison)); }

// Random value i of a seed: a whole number of 24 bits, -8388608 .. 8388607, and as -1 .. just below 1 (exact in float).
constexpr int32_t randomInt(uint64_t seed, uint64_t i) { return static_cast<int32_t>(mix(seed + i * kGolden) >> 40) - 8388608; }
inline float randomValue(uint64_t seed, uint64_t i) { return static_cast<float>(randomInt(seed, i)) / 8388608.0f; }

// Argument of an operator: NaN and infinity are 0, then the allowed range.
inline double arg(float x, double lo, double hi) {
    double v = (x - x == 0.0f) ? static_cast<double>(x) : 0.0;
    v = v < lo ? lo : v;
    return v > hi ? hi : v;
}

// Ranges of the arguments (slow = control-rate slot or control formula of a node).
inline constexpr double kMaxStepRate = 48000.0, kMaxStepRateSlow = 1000.0;
inline constexpr double kMaxLorenzFreq = 2000.0, kMaxLorenzFreqSlow = 100.0;
inline constexpr double kMaxPhasorFreq = 20000.0;

// ---- noise() and pink(): a raster of 48 000 values per second, whatever the rate of the slot.

inline constexpr uint64_t kRasterHz = 48000;

// The rate of the slot as a whole number.
inline uint64_t wholeRate(double dt) {
    const double sr = dt > 0.0 ? 1.0 / dt : 1.0;
    return sr < 1.0 ? 1u : (sr > 1e9 ? 1000000000u : static_cast<uint64_t>(sr + 0.5));
}

inline float noise(OpState& s, double dt) {
    const uint64_t i = (s.n * kRasterHz) / wholeRate(dt);
    ++s.n;
    return randomValue(s.seed, i);
}

// One raster step of the pink filter (six one-pole low-passes, one direct and one delayed part). b[0..6] = b0..b6.
// Returns y, before the factor 0.1. The values are our own fit (core/tools/design_pink.py).
inline double pinkFilter(double (&b)[7], double w) {
    b[0] = 0.99812100 * b[0] + w * 0.07260166;
    b[1] = 0.99051735 * b[1] + w * 0.08375607;
    b[2] = 0.96389146 * b[2] + w * 0.15303775;
    b[3] = 0.86967900 * b[3] + w * 0.29020443;
    b[4] = 0.58338401 * b[4] + w * 0.55258918;
    b[5] = -0.92218048 * b[5] + w * (-0.08682029);
    const double y = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.61615585;
    b[6] = w * 0.14028770;
    return y;
}

// The filter runs on the raster: as many steps per sample as the raster index has moved (none or several).
inline float pink(OpState& s, double dt) {
    const uint64_t sr = wholeRate(dt);
    const uint64_t i = (s.n * kRasterHz) / sr;
    uint64_t j = s.n == 0 ? 0 : ((s.n - 1) * kRasterHz) / sr + 1;
    ++s.n;
    for (; j <= i; ++j) {
        const double v = pinkFilter(s.b, static_cast<double>(randomValue(s.seed, j))) * 0.1;
        s.held = static_cast<float>(v > 1.0 ? 1.0 : (v < -1.0 ? -1.0 : v));
    }
    return s.held;
}

// ---- randstep(rate): the value j of the seed, j counts up `rate` times per second.

inline float randstep(OpState& s, float rate, double dt, bool slow) {
    const float out = randomValue(s.seed, s.n);
    double u = s.b[1] + arg(rate, 0.0, slow ? kMaxStepRateSlow : kMaxStepRate) * dt;
    while (u >= 1.0) u = u - 1.0, ++s.n;
    s.b[1] = u;
    return out;
}

// ---- logistic(r, rate): x = (r * x) * (1 - x), kept inside (0, 1).

inline constexpr double kLogisticEdge = 1e-6;

inline double logisticStep(double r, double x) {
    x = (r * x) * (1.0 - x);
    x = x < kLogisticEdge ? kLogisticEdge : x;
    return x > 1.0 - kLogisticEdge ? 1.0 - kLogisticEdge : x;
}

inline double logisticStart(uint64_t seed) { return 0.1 + 0.8 * (static_cast<double>(mix(seed) >> 11) * 0x1p-53); }

inline float logistic(OpState& s, float r, float rate, double dt, bool slow) {
    if (!s.flag) {
        s.flag = true;
        s.b[0] = logisticStart(s.seed);
    }
    const float out = static_cast<float>(2.0 * s.b[0] - 1.0);
    const double rr = arg(r, 3.57, 4.0);
    double u = s.b[1] + arg(rate, 0.0, slow ? kMaxStepRateSlow : kMaxStepRate) * dt;
    while (u >= 1.0) u = u - 1.0, s.b[0] = logisticStep(rr, s.b[0]);
    s.b[1] = u;
    return out;
}

// ---- lorenz(freq): Runge-Kutta 4 with a fixed step, x interpolated between two steps.

struct Lorenz {
    double x, y, z;
};

inline constexpr double kLorenzH = 0.02;
inline constexpr double kLorenzStepsPerCycle = 37.5;  // 0.75 time units per oscillation, divided by h
inline constexpr int kLorenzStarts = 64;

constexpr Lorenz lorenzSlope(const Lorenz& s) { return {10.0 * (s.y - s.x), s.x * (28.0 - s.z) - s.y, s.x * s.y - (8.0 / 3.0) * s.z}; }

constexpr Lorenz lorenzStep(const Lorenz& s) {
    constexpr double h = kLorenzH;
    const Lorenz a = lorenzSlope(s);
    const Lorenz b = lorenzSlope({s.x + 0.5 * h * a.x, s.y + 0.5 * h * a.y, s.z + 0.5 * h * a.z});
    const Lorenz c = lorenzSlope({s.x + 0.5 * h * b.x, s.y + 0.5 * h * b.y, s.z + 0.5 * h * b.z});
    const Lorenz e = lorenzSlope({s.x + h * c.x, s.y + h * c.y, s.z + h * c.z});
    return {s.x + h / 6.0 * (a.x + 2.0 * b.x + 2.0 * c.x + e.x), s.y + h / 6.0 * (a.y + 2.0 * b.y + 2.0 * c.y + e.y),
            s.z + h / 6.0 * (a.z + 2.0 * b.z + 2.0 * c.z + e.z)};
}

// Start points: P_j = state after 1000 + 500 j steps from (1, 1, 1). Computed once when the library is loaded
// (never on the audio thread), see random_ops.cpp.
extern const std::array<Lorenz, kLorenzStarts> kLorenzStart;

// Layout in OpState: b[0] = x (the newer step), b[1] = u, b[2] = y, b[3] = z, b[4] = x of the older step, n = index j.
inline void lorenzRestart(OpState& s) {
    const Lorenz& p = kLorenzStart[s.n];
    const Lorenz next = lorenzStep(p);
    s.b[4] = p.x;
    s.b[0] = next.x, s.b[2] = next.y, s.b[3] = next.z;
}

inline void lorenzAdvance(OpState& s) {
    const Lorenz next = lorenzStep({s.b[0], s.b[2], s.b[3]});
    // NaN fails every comparison, infinity fails the difference.
    if (!(next.x - next.x == 0.0 && next.y - next.y == 0.0 && next.z - next.z == 0.0 && next.x <= 1000.0 && next.x >= -1000.0)) {
        lorenzRestart(s);
        return;
    }
    s.b[4] = s.b[0];
    s.b[0] = next.x, s.b[2] = next.y, s.b[3] = next.z;
}

inline float lorenz(OpState& s, float freq, double dt, bool slow) {
    if (!s.flag) {
        s.flag = true;
        s.n = mix(s.seed) % kLorenzStarts;
        lorenzRestart(s);
    }
    double out = (s.b[4] + (s.b[0] - s.b[4]) * s.b[1]) / 20.0;
    out = out > 1.0 ? 1.0 : (out < -1.0 ? -1.0 : out);
    double u = s.b[1] + kLorenzStepsPerCycle * arg(freq, 0.0, slow ? kMaxLorenzFreqSlow : kMaxLorenzFreq) * dt;
    while (u >= 1.0) u = u - 1.0, lorenzAdvance(s);
    s.b[1] = u;
    return static_cast<float>(out);
}

// ---- phasor(f): a phase from 0 to just below 1 that runs f times per second (negative f: backwards).

inline float phasor(OpState& s, float f, double dt) {
    float out = static_cast<float>(s.b[0]);
    if (out >= 1.0f) out = 0x1.fffffep-1f;
    double p = s.b[0] + arg(f, -kMaxPhasorFreq, kMaxPhasorFreq) * dt;
    p = p - std::floor(p);
    if (p >= 1.0) p = 0.0;
    s.b[0] = p;
    return out;
}

// One sample of any of the operators above; a and b are its arguments in order.
inline float step(Op op, OpState& s, float a, float b, double dt, bool slow) {
    switch (op) {
        case Op::Noise: return noise(s, dt);
        case Op::Pink: return pink(s, dt);
        case Op::Randstep: return randstep(s, a, dt, slow);
        case Op::Logistic: return logistic(s, a, b, dt, slow);
        case Op::Lorenz: return lorenz(s, a, dt, slow);
        case Op::Phasor: return phasor(s, a, dt);
        default: return 0.0f;
    }
}

}  // namespace sqn::rnd
