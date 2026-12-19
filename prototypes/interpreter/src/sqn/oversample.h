// Oversampling for one slot: polyphase IIR halfband filters, cascaded for 2x, 4x and 8x.
//
// Why IIR allpass halfbands: they are causal and have a very short delay (a few samples at the
// slot rate), so the plugin can report latency 0. A linear-phase FIR with the same sharpness
// would delay the signal by tens of samples. The price: the phase is not linear (a small, smooth
// phase bend towards the top of the band), which is fine for a synth voice.
//
// A halfband is H(z) = 1/2 * (A0(z^2) + z^-1 * A1(z^2)): two chains of first-order allpass
// sections (a + z^-1) / (1 + a z^-1), run at the lower rate. Upsampling by 2 sends each input
// sample through both chains (A0 gives the even output sample, A1 the odd one). Downsampling
// sends the even input samples through A0 and the odd ones through A1 (delayed by one) and
// averages. Stage 0 works between the base rate and 2x and is the sharp one; stages 1 and 2
// (4x, 8x) have much wider transition bands and need fewer sections.
//
// Coefficients come from tools/design_halfband.py (own minimax fit, no third-party code).
// Pass band: up to 0.4167 of the base rate (20 kHz at 48 kHz). Stopband at least:
//   stage 0: -80 dB from 0.2917 of its output rate, stage 1: -89 dB from 0.375, stage 2: -94 dB from 0.4375.
// Only + - * / on floats, so the result is bit-identical on every platform.
#pragma once

namespace sqn {

inline constexpr int kMaxOsLog2 = 3;       // up to 8x
inline constexpr int kOsStateFloats = 16;  // 10 allpass states + 3 delays, rounded up

struct OsState {
    float s[kOsStateFloats] = {};
};

namespace os_detail {

struct Stage {
    int n;           // number of allpass sections; even indices form chain A0, odd indices chain A1
    float a[5];
};

inline constexpr Stage kStages[kMaxOsLog2] = {
    {5, {0.060964577f, 0.220706033f, 0.429997998f, 0.650585232f, 0.876499733f}},
    {3, {0.070189493f, 0.284994651f, 0.684466676f, 0.0f, 0.0f}},
    {2, {0.112465849f, 0.540771383f, 0.0f, 0.0f, 0.0f}},
};
// State layout: section states of stage 0, then stage 1, then stage 2, then one delay per stage (down only).
inline constexpr int kStateOffset[kMaxOsLog2] = {0, 5, 8};
inline constexpr int kDelayOffset = 10;

// One allpass section: y = a*x + s, then s = x - a*y.
inline float section(float a, float x, float& s) {
    const float y = a * x + s;
    s = x - a * y;
    return y;
}

// Runs x through the sections of one chain (first = 0 for A0, 1 for A1).
inline float chain(int stage, int first, float x, float* st) {
    const Stage& g = kStages[stage];
    for (int k = first; k < g.n; k += 2) x = section(g.a[k], x, st[k]);
    return x;
}

// Keeps the filter states bounded whatever comes in (slot outputs are sanitized, but can be huge).
inline float bound(float x) { return x > 1e6f ? 1e6f : (x < -1e6f ? -1e6f : x); }

}  // namespace os_detail

// m input samples -> m * 2^log2 output samples. Stateful, call with consecutive blocks.
inline void osUp(OsState& state, int log2, const float* in, int m, float* out) {
    using namespace os_detail;
    const int factor = 1 << log2;
    float a[1 << kMaxOsLog2], b[1 << kMaxOsLog2];
    for (int i = 0; i < m; ++i) {
        a[0] = bound(in[i]);
        int count = 1;
        for (int st = 0; st < log2; ++st) {
            float* s = state.s + kStateOffset[st];
            for (int k = 0; k < count; ++k) {
                b[2 * k] = chain(st, 0, a[k], s);
                b[2 * k + 1] = chain(st, 1, a[k], s);
            }
            count *= 2;
            for (int k = 0; k < count; ++k) a[k] = b[k];
        }
        for (int k = 0; k < factor; ++k) out[i * factor + k] = a[k];
    }
}

// m * 2^log2 input samples -> m output samples.
inline void osDown(OsState& state, int log2, const float* in, int m, float* out) {
    using namespace os_detail;
    const int factor = 1 << log2;
    float a[1 << kMaxOsLog2];
    for (int i = 0; i < m; ++i) {
        for (int k = 0; k < factor; ++k) a[k] = bound(in[i * factor + k]);
        int count = factor;
        for (int st = log2 - 1; st >= 0; --st) {
            float* s = state.s + kStateOffset[st];
            float& delay = state.s[kDelayOffset + st];
            count /= 2;
            for (int k = 0; k < count; ++k) {
                const float even = chain(st, 0, a[2 * k], s);
                const float odd = chain(st, 1, a[2 * k + 1], s);
                a[k] = 0.5f * (even + delay);
                delay = odd;
            }
        }
        out[i] = a[0];
    }
}

}  // namespace sqn
