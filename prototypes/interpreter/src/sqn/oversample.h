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

// Runs x through the sections of one chain (FIRST = 0 for A0, 1 for A1) of stage ST. Stage and chain are
// template parameters, so the loop unrolls and the coefficients become constants.
template <int ST, int FIRST>
inline float chain(float x, float* st) {
    for (int k = FIRST; k < kStages[ST].n; k += 2) x = section(kStages[ST].a[k], x, st[k]);
    return x;
}

// Keeps the filter states bounded whatever comes in (slot outputs are sanitized, but can be huge).
inline float bound(float x) { return x > 1e6f ? 1e6f : (x < -1e6f ? -1e6f : x); }

// One input sample of stage ST (up): both chains, then the same for each of the two outputs in the next
// stage, down to the last stage L, which writes 2 samples. The unrolled recursion keeps every section's
// state in a register and lets the CPU overlap the independent chains (the old generic loops were
// latency- and overhead-bound). Each state still sees its input samples in the same order, so the
// result is bit-identical to running the stages one after the other.
template <int ST, int L>
inline void upRec(OsState& state, float x, float*& out) {
    float* s = state.s + kStateOffset[ST];
    const float y0 = chain<ST, 0>(x, s);
    const float y1 = chain<ST, 1>(x, s);
    if constexpr (ST + 1 < L) {
        upRec<ST + 1, L>(state, y0, out);
        upRec<ST + 1, L>(state, y1, out);
    } else {
        *out++ = y0;
        *out++ = y1;
    }
}

// The reverse (down): stage ST takes two samples (raw input at the last stage, else the results of two
// calls of the next stage) and returns one.
template <int ST, int L>
inline float downRec(OsState& state, const float*& in) {
    float x0, x1;
    if constexpr (ST + 1 < L) {
        x0 = downRec<ST + 1, L>(state, in);
        x1 = downRec<ST + 1, L>(state, in);
    } else {
        x0 = bound(in[0]);
        x1 = bound(in[1]);
        in += 2;
    }
    float* s = state.s + kStateOffset[ST];
    float& delay = state.s[kDelayOffset + ST];
    const float even = chain<ST, 0>(x0, s);
    const float odd = chain<ST, 1>(x1, s);
    const float r = 0.5f * (even + delay);
    delay = odd;
    return r;
}

// The block loops work on a local copy of the state: through the output pointer the compiler could not
// prove that stores to out[] leave the state alone, and would keep it in memory (store-forwarding stalls).
template <int L>
inline void upBlock(OsState& state, const float* __restrict in, int m, float* __restrict out) {
    OsState local = state;
    float* o = out;  // upRec advances a plain pointer (GCC cannot bind a reference to a restrict one)
    for (int i = 0; i < m; ++i) upRec<0, L>(local, bound(in[i]), o);
    state = local;
}

template <int L>
inline void downBlock(OsState& state, const float* __restrict in, int m, float* __restrict out) {
    OsState local = state;
    const float* p = in;
    for (int i = 0; i < m; ++i) out[i] = downRec<0, L>(local, p);
    state = local;
}

}  // namespace os_detail

// m input samples -> m * 2^log2 output samples. Stateful, call with consecutive blocks.
inline void osUp(OsState& state, int log2, const float* in, int m, float* out) {
    using namespace os_detail;
    switch (log2) {
        case 1: upBlock<1>(state, in, m, out); break;
        case 2: upBlock<2>(state, in, m, out); break;
        case 3: upBlock<3>(state, in, m, out); break;
        default: for (int i = 0; i < m; ++i) out[i] = bound(in[i]); break;
    }
}

// m * 2^log2 input samples -> m output samples.
inline void osDown(OsState& state, int log2, const float* in, int m, float* out) {
    using namespace os_detail;
    switch (log2) {
        case 1: downBlock<1>(state, in, m, out); break;
        case 2: downBlock<2>(state, in, m, out); break;
        case 3: downBlock<3>(state, in, m, out); break;
        default: for (int i = 0; i < m; ++i) out[i] = bound(in[i]); break;
    }
}

}  // namespace sqn
