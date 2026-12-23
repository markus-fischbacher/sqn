// Own deterministic float math for the SQN interpreter prototype.
//
// Why this exists: the C library math functions (sin, exp, ...) of macOS,
// Windows and Linux differ in the last bits. These functions only use
// +, -, *, / and integer conversions, so with -ffp-contract=off and no
// fast-math they give bit-identical results on every platform. They are
// also written so that compilers can auto-vectorize loops that call them
// (no branches, only selects).
//
// Accuracy target for the prototype: about 1e-6 absolute (sin, cos, tanh)
// or relative (exp, log). The tests measure it against double precision.
#pragma once

#include <bit>
#include <cmath>
#include <cstdint>

namespace sqn::math {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTau = 6.28318530717958647692f;
inline constexpr float kHalfPi = 1.57079632679489661923f;
inline constexpr float kLn2 = 0.69314718055994530942f;
inline constexpr float kLog2e = 1.44269504088896340736f;

// floor() for all floats. Exact: values with |x| >= 2^23 are already whole
// numbers, NaN passes through.
inline float floor(float x) {
    const float ax = std::fabs(x);
    const bool small = ax < 8388608.0f;
    const float xs = small ? x : 0.0f;  // keep the int conversion in range
    const float f = static_cast<float>(static_cast<int32_t>(xs));
    const float fl = (f > xs) ? f - 1.0f : f;
    return small ? fl : x;
}

// 2^x. Splits x into a whole part (put into the exponent bits) and a rest
// in [-0.5, 0.5] (a polynomial of degree 7, error about 1e-9).
inline float exp2(float x) {
    x = (x == x) ? x : 0.0f;  // NaN would reach an int conversion (undefined behaviour); same rule as sin()
    x = x < -126.0f ? -126.0f : x;
    x = x > 127.0f ? 127.0f : x;
    const float i = floor(x + 0.5f);
    const float f = (x - i) * kLn2;  // e^f with f in [-0.347, 0.347]
    float p = 1.0f / 5040.0f;
    p = p * f + 1.0f / 720.0f;
    p = p * f + 1.0f / 120.0f;
    p = p * f + 1.0f / 24.0f;
    p = p * f + 1.0f / 6.0f;
    p = p * f + 0.5f;
    p = p * f + 1.0f;
    p = p * f + 1.0f;
    const int32_t bits = (static_cast<int32_t>(i) + 127) << 23;
    return p * std::bit_cast<float>(bits);
}

// e^x. Splits x = n*ln2 + r with a two-part ln2 (Cody-Waite, n*kLn2Hi is
// exact), so large x keep full accuracy; e^r with a polynomial of degree 7.
inline float exp(float x) {
    constexpr float kLn2Hi = 0.693145751953125f;
    constexpr float kLn2Lo = 1.428606765330187045e-06f;
    x = (x == x) ? x : 0.0f;  // NaN would reach an int conversion (undefined behaviour); same rule as sin()
    x = x < -87.0f ? -87.0f : x;
    x = x > 88.0f ? 88.0f : x;
    const float n = floor(x * kLog2e + 0.5f);
    float r = x - n * kLn2Hi;
    r = r - n * kLn2Lo;
    float p = 1.0f / 5040.0f;
    p = p * r + 1.0f / 720.0f;
    p = p * r + 1.0f / 120.0f;
    p = p * r + 1.0f / 24.0f;
    p = p * r + 1.0f / 6.0f;
    p = p * r + 0.5f;
    p = p * r + 1.0f;
    p = p * r + 1.0f;
    const int32_t bits = (static_cast<int32_t>(n) + 127) << 23;
    return p * std::bit_cast<float>(bits);
}

// Natural logarithm for x > 0. Values <= 0 (and denormals) are treated as
// the smallest normal float, so the result is always finite.
inline float log(float x) {
    x = (x < 1.17549435e-38f) ? 1.17549435e-38f : x;  // <= 0 and denormals
    x = (x == x) ? x : 1.0f;                            // NaN -> log(1) = 0
    x = (x > 3.40282347e+38f) ? 3.40282347e+38f : x;    // +inf
    const int32_t bits = std::bit_cast<int32_t>(x);
    float e = static_cast<float>(((bits >> 23) & 0xff) - 127);
    float m = std::bit_cast<float>((bits & 0x007fffff) | 0x3f800000);  // [1, 2)
    const bool big = m > 1.41421356f;
    m = big ? m * 0.5f : m;
    e = big ? e + 1.0f : e;
    // ln(m) = 2 * atanh(s), s = (m - 1) / (m + 1), |s| <= 0.1716
    const float s = (m - 1.0f) / (m + 1.0f);
    const float s2 = s * s;
    float p = 1.0f / 9.0f;
    p = p * s2 + 1.0f / 7.0f;
    p = p * s2 + 1.0f / 5.0f;
    p = p * s2 + 1.0f / 3.0f;
    p = p * s2 + 1.0f;
    return e * kLn2 + 2.0f * s * p;
}

inline float log2(float x) { return log(x) * kLog2e; }

// sin(x) in radians. Reduces x to r in [-pi/2, pi/2] with a three-part pi
// (Cody-Waite, products stay exact for |k| < 2^15), then a polynomial of
// degree 11 (error about 6e-8). Precision drops for |x| above about 1e5,
// where float itself can no longer place the angle well.
inline float sin(float x) {
    constexpr float kPiA = 3.140625f;
    constexpr float kPiB = 9.67502593994140625e-04f;
    constexpr float kPiC = 1.509957990978376432e-07f;
    x = (x == x) ? x : 0.0f;
    x = x > 1.0e5f ? 1.0e5f : x;
    x = x < -1.0e5f ? -1.0e5f : x;
    const float k = floor(x * (1.0f / kPi) + 0.5f);
    float r = x - k * kPiA;
    r = r - k * kPiB;
    r = r - k * kPiC;
    const float r2 = r * r;
    float p = -1.0f / 39916800.0f;
    p = p * r2 + 1.0f / 362880.0f;
    p = p * r2 - 1.0f / 5040.0f;
    p = p * r2 + 1.0f / 120.0f;
    p = p * r2 - 1.0f / 6.0f;
    p = p * r2 + 1.0f;
    const float s = r * p;
    const bool odd = (static_cast<int32_t>(k) & 1) != 0;
    return odd ? -s : s;
}

inline float cos(float x) { return sin(x + kHalfPi); }

// tanh. Small inputs use the series (keeps relative accuracy near 0),
// larger ones (e^2x - 1) / (e^2x + 1). Saturates at |x| = 9.
inline float tanh(float x) {
    x = (x == x) ? x : 0.0f;
    x = x > 9.0f ? 9.0f : x;
    x = x < -9.0f ? -9.0f : x;
    const float x2 = x * x;
    float p = 62.0f / 2835.0f;
    p = p * x2 - 17.0f / 315.0f;
    p = p * x2 + 2.0f / 15.0f;
    p = p * x2 - 1.0f / 3.0f;
    p = p * x2 + 1.0f;
    const float series = x * p;
    const float e = exp2(2.0f * kLog2e * x);
    const float ratio = (e - 1.0f) / (e + 1.0f);
    return std::fabs(x) < 0.25f ? series : ratio;
}

// ---- Functions in turns (1 turn = one full period) and inverse trigonometry.

// Default tuning of A4 in Hz; the engine setting (Synth::setTuning) and ExecContext::a4 override it at runtime.
inline constexpr float kDefaultA4 = 440.0f;

inline constexpr float kQuarterPi = 0.78539816339744830962f;

// Reduces a phase in turns to r in [-0.25, 0.25] with sin1(x) = sin(2*pi*r) exactly mirrored (so sin1(0.5) = 0).
inline float turnsToQuarter(float x) {
    x = (x == x) ? x : 0.0f;
    float r = x - floor(x + 0.5f);               // [-0.5, 0.5]
    r = r > 0.25f ? 0.5f - r : r;
    return r < -0.25f ? -0.5f - r : r;
}

// Triangle wave in turns: 0 at 0, 1 at 0.25, 0 at 0.5, -1 at 0.75 (same phase as sin1, within 1e-6 of
// (2/pi) * arcsin(sin1(x))). Only +, -, *, floor: bit-identical everywhere.
inline float tri(float x) {
    x = (x == x) ? x : 0.0f;
    float d = x - 0.25f;
    d = d - floor(d + 0.5f);  // [-0.5, 0.5]
    return 1.0f - 4.0f * std::fabs(d);
}

// arctan(x) for all x: reciprocal for |x| > 1, then the identity atan(t) = pi/4 + atan((t-1)/(t+1)) for
// t > tan(pi/8), then the Taylor series on |u| <= 0.4142 (error below 1e-8).
inline float atan(float x) {
    x = (x == x) ? x : 0.0f;
    const float ax = std::fabs(x);
    const bool inv = ax > 1.0f;
    const float t = inv ? 1.0f / ax : ax;
    const bool hi = t > 0.41421356f;
    const float u = hi ? (t - 1.0f) / (t + 1.0f) : t;
    const float z = u * u;
    float p = 1.0f / 17.0f;
    p = p * z - 1.0f / 15.0f;
    p = p * z + 1.0f / 13.0f;
    p = p * z - 1.0f / 11.0f;
    p = p * z + 1.0f / 9.0f;
    p = p * z - 1.0f / 7.0f;
    p = p * z + 1.0f / 5.0f;
    p = p * z - 1.0f / 3.0f;
    p = p * z + 1.0f;
    float r = u * p;
    r = hi ? r + kQuarterPi : r;
    r = inv ? kHalfPi - r : r;
    return x < 0.0f ? -r : r;
}

// arcsin and arccos: the argument is clamped to [-1, 1] first (rounding must never give NaN).
inline float asin(float x) {
    x = (x == x) ? x : 0.0f;
    x = x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x);
    const float d = std::sqrt((1.0f - x) * (1.0f + x));  // exact 1-x near 1, no cancellation
    return atan(x / (d < 1e-30f ? 1e-30f : d));
}

inline float acos(float x) {
    x = (x == x) ? x : 0.0f;
    x = x > 1.0f ? 1.0f : (x < -1.0f ? -1.0f : x);
    const float den = 1.0f + x;
    return 2.0f * atan(std::sqrt((1.0f - x) / (den < 1e-30f ? 1e-30f : den)));
}

// ---- Sine in double precision, for the tables of the band-limited waves (built off the audio thread).

inline constexpr double kPiD = 3.14159265358979323846;
inline constexpr double kTauD = 6.28318530717958647692;

// sin(2 pi t), t in turns: folded to a quarter turn, then the Taylor series up to x^21 (error below 1e-16). Only
// + - * / and floor, so it is bit-identical on every platform.
inline double sinTurnD(double t) {
    double r = t - std::floor(t + 0.5);  // [-0.5, 0.5)
    const bool negative = r < 0.0;
    r = negative ? -r : r;
    r = r > 0.25 ? 0.5 - r : r;
    const double x = r * kTauD, x2 = x * x;
    double p = 1.0 / 51090942171709440000.0;  // 1 / 21!
    p = p * x2 - 1.0 / 121645100408832000.0;
    p = p * x2 + 1.0 / 355687428096000.0;
    p = p * x2 - 1.0 / 1307674368000.0;
    p = p * x2 + 1.0 / 6227020800.0;
    p = p * x2 - 1.0 / 39916800.0;
    p = p * x2 + 1.0 / 362880.0;
    p = p * x2 - 1.0 / 5040.0;
    p = p * x2 + 1.0 / 120.0;
    p = p * x2 - 1.0 / 6.0;
    p = p * x2 + 1.0;
    const double s = x * p;
    return negative ? -s : s;
}

// ---- First-order ADAA (antiderivative anti-aliasing) for tanh and clamp.
//
// Instead of f(x[n]) the output is the average of f between x[n-1] and x[n]:
// (F(x[n]) - F(x[n-1])) / (x[n] - x[n-1]) with F' = f. That smooths the sharp
// bends of the curve and removes most of the aliasing a plain call would create.
// All of it is double precision and uses only + - * /, so it is bit-identical
// on every platform. Double, because F(x[n]) and F(x[n-1]) are nearly equal and
// their difference loses about 7 digits in float (audible noise at small steps).

// Below this step the quotient is replaced by f at the midpoint (the two agree to O(step^2)).
inline constexpr double kAdaaEps = 1e-5;

// e^x for x in [-80, 0], relative error about 3e-13 (degree 10).
inline double expNegD(double x) {
    const double y = x * 1.4426950408889634 - 0.5;  // round(x * log2 e), x <= 0
    const int n = static_cast<int>(y);
    const double r = x - n * 0.6931471805599453;  // |r| <= 0.347
    double p = 1.0 / 3628800.0;
    p = p * r + 1.0 / 362880.0;
    p = p * r + 1.0 / 40320.0;
    p = p * r + 1.0 / 5040.0;
    p = p * r + 1.0 / 720.0;
    p = p * r + 1.0 / 120.0;
    p = p * r + 1.0 / 24.0;
    p = p * r + 1.0 / 6.0;
    p = p * r + 0.5;
    p = p * r + 1.0;
    p = p * r + 1.0;
    return p * std::bit_cast<double>(static_cast<int64_t>(n + 1023) << 52);
}

// ln(1 + t) for t in [0, 1], absolute error about 1e-14.
inline double log1pUnitD(double t) {
    const double u = 1.0 + t;
    const int64_t bits = std::bit_cast<int64_t>(u);
    double e = static_cast<double>(((bits >> 52) & 0x7ff) - 1023);
    double m = std::bit_cast<double>((bits & 0x000fffffffffffffll) | 0x3ff0000000000000ll);  // [1, 2)
    const bool big = m > 1.4142135623730951;
    m = big ? m * 0.5 : m;
    e = big ? e + 1.0 : e;
    const double s = (m - 1.0) / (m + 1.0);  // |s| <= 0.1716
    const double s2 = s * s;
    double p = 1.0 / 15.0;
    p = p * s2 + 1.0 / 13.0;
    p = p * s2 + 1.0 / 11.0;
    p = p * s2 + 1.0 / 9.0;
    p = p * s2 + 1.0 / 7.0;
    p = p * s2 + 1.0 / 5.0;
    p = p * s2 + 1.0 / 3.0;
    p = p * s2 + 1.0;
    return e * 0.6931471805599453 + 2.0 * s * p;
}

// ln(cosh(x)), the antiderivative of tanh, without overflow for large |x|.
inline double logCoshD(double x) {
    const double ax = x < 0.0 ? -x : x;
    return ax < 40.0 ? ax - 0.6931471805599453 + log1pUnitD(expNegD(-2.0 * ax)) : ax - 0.6931471805599453;
}

// Input limit of the ADAA ops (inf would give inf / inf; NaN passes on and is handled below).
inline float adaaLimit(float x) { return x > 1e30f ? 1e30f : (x < -1e30f ? -1e30f : x); }

// The second half of tanhAdaa: x and x1 are already limited, f = ln(cosh(x)), f1 = ln(cosh(x1)).
// Split off so the block executor can compute all ln(cosh) values in one vectorizable loop first.
inline float tanhAdaaOut(float x, float x1, double f, double f1) {
    const double dx = static_cast<double>(x) - static_cast<double>(x1);
    if (!(dx >= kAdaaEps || dx <= -kAdaaEps)) return tanh(x1 != x1 ? x : 0.5f * (x + x1));
    const double y = (f - f1) / dx;
    return static_cast<float>(y > 1.0 ? 1.0 : (y < -1.0 ? -1.0 : y));
}

// tanh(x) averaged over the step from x1 to x. f1 holds ln(cosh(x1)) from the last call and is
// updated (one ln(cosh) per sample). x1 = NaN means "no history yet" (note start): plain tanh(x).
inline float tanhAdaa(float x, float x1, double& f1) {
    x = adaaLimit(x);
    x1 = adaaLimit(x1);
    const double f = logCoshD(x);
    const float out = tanhAdaaOut(x, x1, f, f1);
    f1 = f;
    return out;
}

// clamp(x, lo, hi) averaged over the step from x1 to x (antiderivative of the hard clip).
inline float clampAdaa(float x, float x1, float lo, float hi) {
    x = x > 1e30f ? 1e30f : (x < -1e30f ? -1e30f : x);
    x1 = x1 > 1e30f ? 1e30f : (x1 < -1e30f ? -1e30f : x1);
    const double dx = static_cast<double>(x) - static_cast<double>(x1);
    if (!(dx >= kAdaaEps || dx <= -kAdaaEps) || !(lo <= hi)) {
        const float m = (x1 != x1) ? x : 0.5f * (x + x1);
        const float t = m < lo ? lo : m;
        return t > hi ? hi : t;
    }
    const double l = lo, h = hi;
    auto F = [&](double v) { return v < l ? l * v - 0.5 * l * l : (v > h ? h * v - 0.5 * h * h : 0.5 * v * v); };
    const double y = (F(x) - F(x1)) / dx;
    return static_cast<float>(y < l ? l : (y > h ? h : y));
}

}  // namespace sqn::math
