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

}  // namespace sqn::math
