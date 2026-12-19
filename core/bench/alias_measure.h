// Aliasing measurement shared by the benchmark (--alias) and the tests.
//
// A sine of frequency f0 goes through the Shaper tanh(k*x)/tanh(k), rendered by the real engine
// (Pitch + Osc + Shaper slots, 48 kHz). The output is windowed (4-term Blackman-Harris, sidelobes
// below -92 dB) and transformed. Odd harmonics of f0 below Nyquist are wanted; every other bin
// outside +-6 bins of them (and of DC) is alias or noise. Result: the strongest such bin
// relative to the fundamental, in dB, once up to 20 kHz (what is audible) and once over the whole band.
// The whole-band number is worse by design: a halfband filter cannot tell a harmonic just above
// Nyquist (25 kHz) from its alias just below (23 kHz); that alias stays above 20 kHz.
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>

#include "sqn/engine.h"

namespace alias {

inline void fft(std::vector<std::complex<double>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * 3.14159265358979323846 / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

struct Result {
    double upTo20k, fullBand;
};

// oversample: 1, 2, 4 or 8.
inline Result measure(double f0, float k, int oversample, bool adaa) {
    const double sr = 48000.0;
    // The note is A4 (440 Hz); the Pitch slot moves it to f0 (semitones, constant).
    char pitch[64];
    std::snprintf(pitch, sizeof pitch, "%.9f", 12.0 * std::log2(f0 / 440.0));
    sqn::PatchDef def;
    def.name = "alias-test";
    const std::string ks = std::to_string(k);
    def.slots = {{sqn::Role::Pitch, pitch},
                 {sqn::Role::Osc, "sin(tau * ph)", 0},
                 {sqn::Role::Shaper, "tanh(" + ks + " * s2) / tanh(" + ks + ")"}};
    def.slots[2].oversample = oversample;
    def.slots[2].adaa = adaa;
    sqn::Synth synth;
    synth.prepare(sr);
    synth.setPatch(sqn::compilePatch(def).patch);
    synth.noteOn(69, 1.0f);

    constexpr int kWarmup = 4096, kN = 16384;
    std::vector<float> l(128), r(128);
    std::vector<std::complex<double>> x;
    x.reserve(kN);
    for (int done = 0; done < kWarmup + kN; done += 128) {
        synth.process(l.data(), r.data(), 128);
        for (int i = 0; i < 128; ++i)
            if (done + i >= kWarmup) x.emplace_back(l[static_cast<size_t>(i)], 0.0);
    }
    for (int i = 0; i < kN; ++i) {  // Blackman-Harris window
        const double w = 2.0 * 3.14159265358979323846 * i / kN;
        x[static_cast<size_t>(i)] *= 0.35875 - 0.48829 * std::cos(w) + 0.14128 * std::cos(2 * w) - 0.01168 * std::cos(3 * w);
    }
    fft(x);

    const int half = kN / 2;
    int peak = 1;
    for (int b = 1; b < half; ++b)
        if (std::abs(x[static_cast<size_t>(b)]) > std::abs(x[static_cast<size_t>(peak)])) peak = b;
    // Fundamental bin position with parabolic interpolation of the log magnitudes.
    const double la = std::log(std::abs(x[static_cast<size_t>(peak - 1)])), lb = std::log(std::abs(x[static_cast<size_t>(peak)])),
                 lc = std::log(std::abs(x[static_cast<size_t>(peak + 1)]));
    const double fb = peak + 0.5 * (la - lc) / (la - 2 * lb + lc);

    std::vector<bool> wanted(static_cast<size_t>(half) + 1, false);
    for (int b = 0; b <= 6; ++b) wanted[static_cast<size_t>(b)] = true;  // DC
    for (int h = 1; h * fb < half; h += 2)
        for (int b = static_cast<int>(h * fb) - 6; b <= static_cast<int>(h * fb) + 7; ++b)
            if (b >= 0 && b <= half) wanted[static_cast<size_t>(b)] = true;
    double worst = 1e-30, worst20k = 1e-30;
    const int bin20k = static_cast<int>(20000.0 / sr * kN);
    for (int b = 0; b < half; ++b)
        if (!wanted[static_cast<size_t>(b)]) {
            const double m = std::abs(x[static_cast<size_t>(b)]);
            worst = std::max(worst, m);
            if (b <= bin20k) worst20k = std::max(worst20k, m);
        }
    const double ref = std::abs(x[static_cast<size_t>(peak)]);
    return {20.0 * std::log10(worst20k / ref), 20.0 * std::log10(worst / ref)};
}

}  // namespace alias
