// Loudness measurement (ITU-R BS.1770-4) shared by the offline tools (core/tools/render_lib.h) and the dice safety net
// (docs/SPEC-wuerfel-v0.1.md 8 and 9). Only + - * / and the logarithm below, so the same samples give the same number
// on every machine of a processor family. JUCE-free, header only.
#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace sqn::meter {

// log2 of a positive, finite, normal double (no std::log: the dice decides by these numbers).
inline double log2Of(double x) {
    const uint64_t bits = std::bit_cast<uint64_t>(x);
    int e = static_cast<int>((bits >> 52) & 0x7ff) - 1023;
    double m = std::bit_cast<double>((bits & 0x000fffffffffffffull) | 0x3ff0000000000000ull);  // [1, 2)
    if (m > 1.4142135623730951) m *= 0.5, ++e;
    const double s = (m - 1.0) / (m + 1.0), z = s * s;  // ln m = 2 atanh(s), |s| <= 0.1716
    double p = 1.0 / 19.0;
    for (int k = 17; k >= 1; k -= 2) p = p * z + 1.0 / k;
    return static_cast<double>(e) + 2.0 * s * p * 1.4426950408889634;
}
inline double log10Of(double x) { return log2Of(x) * 0.30102999566398120; }
inline double toDb(double amplitude) { return amplitude > 1e-300 ? 20.0 * log10Of(amplitude) : -std::numeric_limits<double>::infinity(); }

struct Biquad {
    double b0, b1, b2, a1, a2;
};
// K-weighting at 48 kHz, the values printed in BS.1770-4 (Annex 1, tables 1 and 2).
inline constexpr Biquad kShelf48{1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585};
inline constexpr Biquad kRlb48{1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621};

inline void runBiquad(const Biquad& c, std::vector<double>& x) {  // transposed direct form II
    double z1 = 0, z2 = 0;
    for (double& v : x) {
        const double y = c.b0 * v + z1;
        z1 = c.b1 * v - c.a1 * y + z2;
        z2 = c.b2 * v - c.a2 * y;
        v = y;
    }
}

// Integrated loudness in LUFS of n stereo samples: K-weighting, mean square per 400 ms block with 75 % overlap, channel
// gains 1, absolute gate -70 LUFS, relative gate 10 LU below the mean of the blocks above the absolute gate.
// Returns -inf if nothing passes (shorter than 400 ms, or silent).
inline double integratedLufs(const float* l, const float* r, size_t n, double sampleRate, const Biquad& shelf, const Biquad& rlb) {
    const size_t blockLen = static_cast<size_t>(0.4 * sampleRate + 0.5), step = static_cast<size_t>(0.1 * sampleRate + 0.5);
    if (n < blockLen) return -std::numeric_limits<double>::infinity();
    std::vector<double> cum[2];
    for (int c = 0; c < 2; ++c) {
        const float* src = c == 0 ? l : r;
        std::vector<double> y(src, src + n);
        runBiquad(shelf, y);
        runBiquad(rlb, y);
        cum[c].assign(n + 1, 0.0);
        for (size_t i = 0; i < n; ++i) cum[c][i + 1] = cum[c][i] + y[i] * y[i];
    }
    std::vector<double> z;  // mean square, summed over the channels, per block
    for (size_t s = 0; s + blockLen <= n; s += step)
        z.push_back((cum[0][s + blockLen] - cum[0][s] + cum[1][s + blockLen] - cum[1][s]) / static_cast<double>(blockLen));
    auto lufs = [](double m) { return -0.691 + 10.0 * log10Of(m); };
    double sum = 0;
    size_t cnt = 0;
    for (double v : z)
        if (v > 0 && lufs(v) > -70.0) sum += v, ++cnt;
    if (!cnt) return -std::numeric_limits<double>::infinity();
    const double gate = lufs(sum / static_cast<double>(cnt)) - 10.0;
    sum = 0, cnt = 0;
    for (double v : z)
        if (v > 0 && lufs(v) > gate) sum += v, ++cnt;
    return cnt ? lufs(sum / static_cast<double>(cnt)) : -std::numeric_limits<double>::infinity();
}

}  // namespace sqn::meter
