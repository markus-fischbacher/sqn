#include "sqn/effects.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "sqn/math.h"

namespace sqn {

namespace {

// name, host ID, host name (at most 14 characters), min, max, default, integer, log scale (frequencies).
// Starting values are deliberately modest (SPEC-effekte "Vorschläge"): Maxx decides by ear.
constexpr FxInfo kFx[kFxCount] = {
    {"chorus_on", "fx_chorus_on", "Chorus On", 0, 1, 0, true},
    {"chorus_mix", "fx_chorus_mix", "Chorus Mix", 0, 1, 0.3, false},
    {"chorus_rate_hz", "fx_chorus_rate", "Chorus Rate", 0.05, 5, 0.6, false},
    {"chorus_depth", "fx_chorus_depth", "Chorus Depth", 0, 1, 0.5, false},
    {"delay_on", "fx_delay_on", "Delay On", 0, 1, 0, true},
    {"delay_mix", "fx_delay_mix", "Delay Mix", 0, 1, 0.25, false},
    {"delay_sync", "fx_delay_sync", "Delay Sync", 0, 1, 1, true},
    {"delay_time_ms", "fx_delay_time", "Delay Time", 1, 2000, 350, false},
    {"delay_note", "fx_delay_note", "Delay Note", 0, kDelayNoteCount - 1, 5, true},
    {"delay_feedback", "fx_delay_fb", "Delay Feedback", 0, kMaxDelayFeedback, 0.35, false},
    {"delay_pingpong", "fx_delay_pp", "Delay PingPong", 0, 1, 0, true},
    {"delay_lowcut_hz", "fx_delay_lowcut", "Delay LowCut", 20, 1000, 20, false, true},
    {"delay_highcut_hz", "fx_delay_highcut", "Delay HighCut", 1000, 20000, 6000, false, true},
    {"reverb_on", "fx_reverb_on", "Reverb On", 0, 1, 0, true},
    {"reverb_mix", "fx_reverb_mix", "Reverb Mix", 0, 1, 0.2, false},
    {"reverb_decay_s", "fx_reverb_decay", "Reverb Decay", 0.2, 10, 2.0, false},
    {"reverb_damping", "fx_reverb_damp", "Reverb Damp", 0, 1, 0.5, false},
    {"reverb_predelay_ms", "fx_reverb_pre", "Reverb PreDly", 0, 100, 10, false},
    {"reverb_quality", "fx_reverb_qual", "Reverb Quality", 0, kReverbQualities - 1, 1, true},
};

constexpr double kBeats[kDelayNoteCount] = {0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 4.0};
constexpr const char* kNoteNames[kDelayNoteCount] = {"1/32", "1/16T", "1/16", "1/8T", "1/16.", "1/8", "1/4T", "1/8.", "1/4", "1/2T", "1/4.", "1/2", "1/1"};

inline size_t uz(int i) { return static_cast<size_t>(i); }

uint32_t pow2AtLeast(uint32_t n) {
    uint32_t p = 16;
    while (p < n) p <<= 1;
    return p;
}

bool isPrime(uint32_t n) {
    if (n < 2) return false;
    for (uint32_t d = 2; d * d <= n; ++d)
        if (n % d == 0) return false;
    return true;
}
uint32_t primeAbove(uint32_t n) {
    while (!isPrime(n)) ++n;
    return n;
}

// A delay line as a ring buffer of a power-of-two size. at(k) is the sample written k+1 writes ago.
struct Ring {
    std::vector<float> d;
    uint32_t mask = 0, w = 0;
    void alloc(uint32_t minLen) {
        d.assign(pow2AtLeast(minLen), 0.0f);
        mask = static_cast<uint32_t>(d.size()) - 1;
        w = 0;
    }
    void clear() {
        std::fill(d.begin(), d.end(), 0.0f);
        w = 0;
    }
    void push(float x) {
        d[w] = x;
        w = (w + 1) & mask;
    }
    float at(uint32_t k) const { return d[(w - 1 - k) & mask]; }
};

// Value `delay` samples ago (before the current sample is pushed), cubic (Catmull-Rom) between the four nearest samples.
// delay >= 2 and delay + 3 <= size.
// `valid`: how many samples were written since the ring was started over; older ones are stale and read as 0.
inline float readCubic(const Ring& r, float delay, uint32_t valid = 0xffffffffu) {
    const float u = delay - 1.0f;
    const uint32_t k = static_cast<uint32_t>(u);
    const float f = u - static_cast<float>(k);
    const float ym1 = k - 1 < valid ? r.at(k - 1) : 0.0f, y0 = k < valid ? r.at(k) : 0.0f, y1 = k + 1 < valid ? r.at(k + 1) : 0.0f, y2 = k + 2 < valid ? r.at(k + 2) : 0.0f;
    const float c1 = 0.5f * (y1 - ym1);
    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
    return ((c3 * f + c2) * f + c1) * f + y0;
}

// ---------------------------------------------------------------- chorus

// Two taps per channel of a modulated delay (centre 14 ms, up to +-6 ms), the taps of one channel swing in opposite directions,
// the channels are a quarter turn apart (stereo width). The LFO always starts at phase 0 (fixed seed).
struct Chorus {
    Ring ring[2];
    double sr = 48000.0;
    double phase = 0.0, inc = 0.0;
    float depthCur = 0.5f, depthTgt = 0.5f, smooth = 0.002f, base = 0.0f, sweep = 0.0f;

    void prepare(double rate) {
        sr = rate;
        const uint32_t len = static_cast<uint32_t>(0.021 * sr) + 8;
        ring[0].alloc(len);
        ring[1].alloc(len);
        base = static_cast<float>(0.014 * sr);
        sweep = static_cast<float>(0.006 * sr);
        smooth = 1.0f - math::exp(-1.0f / static_cast<float>(0.02 * sr));
    }
    void set(double rateHz, double depth) {
        inc = rateHz / sr;
        depthTgt = static_cast<float>(depth);
    }
    void reset() {
        ring[0].clear();
        ring[1].clear();
        phase = 0.0;
        depthCur = depthTgt;
    }
    uint32_t tailSamples(double seconds) const { return static_cast<uint32_t>((seconds < 0.03 ? 0.03 : 0.05) * sr) + 1; }
    void step(float inL, float inR, float& wl, float& wr) {
        depthCur += (depthTgt - depthCur) * smooth;
        const float x = kTauF * static_cast<float>(phase);
        const float s = math::sin(x), c = math::sin(x + math::kHalfPi);
        const float sw = sweep * depthCur;
        wl = 0.5f * (readCubic(ring[0], base + sw * s) + readCubic(ring[0], base - sw * s));
        wr = 0.5f * (readCubic(ring[1], base + sw * c) + readCubic(ring[1], base - sw * c));
        ring[0].push(inL);
        ring[1].push(inR);
        phase += inc;
        if (phase >= 1.0) phase -= 1.0;
    }
    static constexpr float kTauF = math::kTau;
};

// ---------------------------------------------------------------- delay

// Stereo delay, two read taps so that a new time crossfades (50 ms) instead of gliding in pitch, high- and low-cut in the
// feedback, ping-pong blended in and out smoothly. Feedback is always below 1 (clamped to kMaxDelayFeedback).
struct Delay {
    Ring ring[2];
    double sr = 48000.0;
    uint32_t valid = 0;  // samples written since the last reset: older ones are not read (they would be stale)
    float maxDelay = 0.0f, tgt = 0.0f, delA = -1.0f, delB = 0.0f, xf = 0.0f, xfStep = 0.0f;
    bool xfActive = false;
    float fbCur = 0.0f, fbTgt = 0.0f, ppCur = 0.0f, ppTgt = 0.0f, smooth = 0.002f;
    float kLow = 0.0f, kHigh = 1.0f;
    float lc[2] = {0, 0}, hc[2] = {0, 0};
    double timeSeconds = 0.35;

    void prepare(double rate) {
        sr = rate;
        const uint32_t len = static_cast<uint32_t>(kMaxDelaySeconds * sr) + 16;
        ring[0].alloc(len);
        ring[1].alloc(len);
        maxDelay = static_cast<float>(std::min(kMaxDelaySeconds * sr, static_cast<double>(ring[0].d.size()) - 8.0));
        xfStep = 1.0f / static_cast<float>(0.05 * sr);
        smooth = 1.0f - math::exp(-1.0f / static_cast<float>(0.02 * sr));
    }
    void set(double seconds, double feedback, bool pingPong, double lowCutHz, double highCutHz) {
        timeSeconds = seconds;
        tgt = std::clamp(static_cast<float>(seconds * sr), 8.0f, maxDelay);
        fbTgt = static_cast<float>(std::min(feedback, kMaxDelayFeedback));
        ppTgt = pingPong ? 1.0f : 0.0f;
        kLow = 1.0f - math::exp(-math::kTau * static_cast<float>(lowCutHz / sr));
        kHigh = 1.0f - math::exp(-math::kTau * static_cast<float>(std::min(highCutHz, 0.45 * sr) / sr));
    }
    void reset() {
        valid = 0;
        delA = -1.0f;
        xfActive = false;
        xf = 0.0f;
        fbCur = fbTgt;
        ppCur = ppTgt;
        lc[0] = lc[1] = hc[0] = hc[1] = 0.0f;
        // The ring is not cleared (4 s of memory): `valid` hides what is stale.
    }
    float tap(const Ring& r, float d) const { return readCubic(r, d, valid); }
    // Seconds until the echoes are `db` dB down.
    double tail(double db) const {
        const double fb = std::min(fbTgt, 0.9999f);
        const double repeats = fb > 1e-4 ? std::min(std::log(std::pow(10.0, -db / 20.0)) / std::log(fb), 600.0) : 0.0;
        return timeSeconds * (repeats + 1.0);
    }
    uint32_t tailSamples(double) const { return static_cast<uint32_t>(std::min(tail(100.0), 600.0) * sr) + 1; }
    void step(float inL, float inR, float& wl, float& wr) {
        if (delA < 0.0f) delA = tgt;
        if (xfActive) {
            xf += xfStep;
            if (xf >= 1.0f) {
                delA = delB;
                xfActive = false;
                xf = 0.0f;
            }
        }
        if (!xfActive && delA != tgt) {
            delB = tgt;
            xf = 0.0f;
            xfActive = true;
        }
        float y[2];
        for (int c = 0; c < 2; ++c) {
            const float a = tap(ring[c], delA);
            y[c] = xfActive ? a + (tap(ring[c], delB) - a) * xf : a;
        }
        fbCur += (fbTgt - fbCur) * smooth;
        ppCur += (ppTgt - ppCur) * smooth;
        float f[2];
        for (int c = 0; c < 2; ++c) {
            float v = y[c];
            lc[c] += kLow * (v - lc[c]);
            v -= lc[c];
            hc[c] += kHigh * (v - hc[c]);
            f[c] = hc[c];
        }
        const float pp = ppCur, fb = std::min(fbCur, static_cast<float>(kMaxDelayFeedback));
        const float iL = inL + pp * (0.5f * (inL + inR) - inL);  // ping-pong: the input goes to the left line only (as a mono sum)
        const float iR = inR * (1.0f - pp);
        ring[0].push(iL + fb * (f[0] + pp * (f[1] - f[0])));
        ring[1].push(iR + fb * (f[1] + pp * (f[0] - f[1])));
        if (valid < 0x7fffffffu) ++valid;
        wl = y[0];
        wr = y[1];
    }
};

// ---------------------------------------------------------------- reverb

// Feedback delay network (FDN): 4, 8 or 16 delay lines with prime lengths, mixed by an orthogonal Hadamard matrix (it loses no
// energy; the decay comes only from the per-line gain), a low-pass per line (damping: highs die faster than lows), slowly
// modulated read positions (no metallic ringing), predelay and 1 to 3 allpass diffusers on the input. Odd lines go to the right
// output, even lines to the left. The modulation phases are fixed (no random numbers).
struct Reverb {
    static constexpr int kMaxLines = 16;
    static constexpr int kTable = 1024;
    double sr = 48000.0;
    int n = 8, q = 1, pendingQ = 1;
    float qGain = 1.0f, qStep = 0.01f;
    float qIn = 1.0f;  // input fade after a quality change; 1 (no effect) otherwise
    std::vector<float> mem;  // kMaxLines lines of `stride` floats
    uint32_t stride = 0, mask = 0, w = 0;
    std::array<uint32_t, kMaxLines> len{};
    std::array<float, kMaxLines> lp{}, g{}, gT{};
    std::array<double, kMaxLines> ph{}, phInc{};
    std::vector<float> table;
    Ring pre[2];
    struct Allpass {
        Ring r;
        uint32_t len = 1;
        float g = 0.5f;
    };
    Allpass ap[2][3];
    int numAp = 2;
    uint32_t preSamples = 0;
    float damp = 0.5f, gSmooth = 0.001f, modDepth = 0.0f, inGain = 0.5f, outGain = 0.5f;
    float decay = 2.0f, predelayMs = 10.0f;
    bool moving = false;

    void prepare(double rate) {
        sr = rate;
        const uint32_t maxLen = static_cast<uint32_t>(0.095 * sr) + 64;
        stride = pow2AtLeast(maxLen);
        mask = stride - 1;
        mem.assign(static_cast<size_t>(stride) * kMaxLines, 0.0f);
        for (int c = 0; c < 2; ++c) {
            pre[c].alloc(static_cast<uint32_t>(0.1 * sr) + 8);
            for (int k = 0; k < 3; ++k) ap[c][k].r.alloc(static_cast<uint32_t>(0.02 * sr) + 8);
        }
        table.assign(kTable + 2, 0.0f);
        for (int k = 0; k < kTable + 2; ++k) table[uz(k)] = math::sin(math::kTau * static_cast<float>(k) / static_cast<float>(kTable));
        gSmooth = 1.0f - math::exp(-1.0f / static_cast<float>(0.05 * sr));
        qStep = 1.0f / static_cast<float>(0.03 * sr);
        configure(1);
    }
    // Sets up the lines of quality `quality` and clears all state.
    void configure(int quality) {
        q = pendingQ = quality;
        n = quality == 0 ? 4 : quality == 1 ? 8 : 16;
        numAp = quality + 1;
        std::fill(mem.begin(), mem.end(), 0.0f);
        w = 0;
        uint32_t prev = 0;
        for (int i = 0; i < n; ++i) {
            // 30 ms .. 84 ms, spaced evenly on a log scale, then the next prime above: lengths that never share a divisor.
            const float ms = 30.0f * math::exp(math::log(2.8f) * static_cast<float>(i) / static_cast<float>(n - 1));
            uint32_t l = primeAbove(std::max(static_cast<uint32_t>(ms * 0.001f * static_cast<float>(sr)), prev + 1));
            l = std::min(l, stride - 64);
            len[uz(i)] = l;
            prev = l;
            ph[uz(i)] = static_cast<double>(i) / static_cast<double>(n);  // fixed start phases
            phInc[uz(i)] = (0.15 + 0.037 * i) / sr;
            lp[uz(i)] = 0.0f;
        }
        modDepth = quality == 0 ? 0.0f : static_cast<float>(0.0005 * sr);
        const float apMs[3] = {5.3f, 7.9f, 11.7f};
        const float apG[3] = {0.6f, 0.55f, 0.5f};
        for (int c = 0; c < 2; ++c) {
            pre[c].clear();
            for (int k = 0; k < 3; ++k) {
                ap[c][k].r.clear();
                ap[c][k].len = primeAbove(static_cast<uint32_t>(apMs[k] * (c == 0 ? 1.0f : 1.13f) * 0.001f * static_cast<float>(sr)));
                ap[c][k].g = apG[k];
            }
        }
        inGain = 0.5f;
        outGain = 1.0f / std::sqrt(static_cast<float>(n / 2));
        setGains(true);
    }
    void setGains(bool jump) {
        for (int i = 0; i < n; ++i) gT[uz(i)] = math::exp(-6.907755f * static_cast<float>(len[uz(i)]) / static_cast<float>(sr * static_cast<double>(decay)));
        if (jump) g = gT;
        moving = false;
        for (int i = 0; i < n; ++i) moving = moving || g[uz(i)] != gT[uz(i)];
    }
    void set(double decaySeconds, double damping, double predelay, int quality) {
        decay = static_cast<float>(decaySeconds);
        predelayMs = static_cast<float>(predelay);
        preSamples = static_cast<uint32_t>(predelay * 0.001 * sr);
        // damping 0..1 -> cutoff 18 kHz .. 1 kHz (exponential), one-pole coefficient
        const float fc = 18000.0f * math::exp(-damping_ln18 * static_cast<float>(damping));
        damp = math::exp(-math::kTau * std::min(fc, static_cast<float>(0.45 * sr)) / static_cast<float>(sr));
        pendingQ = std::clamp(quality, 0, kReverbQualities - 1);
        setGains(false);
    }
    static constexpr float damping_ln18 = 2.8903718f;
    void reset() { configure(pendingQ); qGain = qIn = 1.0f; }
    uint32_t tailSamples(double) const { return static_cast<uint32_t>((static_cast<double>(predelayMs) * 0.001 + static_cast<double>(decay) * (100.0 / 60.0) + 0.1) * sr) + 1; }

    void step(float inL, float inR, float& wl, float& wr) {
        // quality change: fade out, switch (state cleared), fade in. The input fades in too: the new lines are empty, so their
        // first echoes arrive after the output fade is over and would start in the middle of a waveform (a click).
        if (pendingQ != q) {
            qGain -= qStep;
            if (qGain <= 0.0f) {
                const int target = pendingQ;
                configure(target);
                qGain = qIn = 0.0f;
            }
        } else if (qGain < 1.0f) {
            qGain = std::min(1.0f, qGain + qStep);
        }
        if (moving) {
            bool still = false;
            for (int i = 0; i < n; ++i) {
                float& gi = g[uz(i)];
                gi += (gT[uz(i)] - gi) * gSmooth;
                if (std::fabs(gT[uz(i)] - gi) < 1e-7f) gi = gT[uz(i)];
                still = still || gi != gT[uz(i)];
            }
            moving = still;
        }
        // input: predelay, then allpass diffusion per channel
        qIn = std::min(1.0f, qIn + qStep);
        float in[2] = {inL * qIn, inR * qIn};
        for (int c = 0; c < 2; ++c) {
            float x = preSamples > 0 ? pre[c].at(preSamples - 1) : in[c];
            pre[c].push(in[c]);
            if (preSamples == 0) x = in[c];
            for (int k = 0; k < numAp; ++k) {
                Allpass& a = ap[c][k];
                const float d = a.r.at(a.len - 1);
                const float v = x + a.g * d;
                x = d - a.g * v;
                a.r.push(v);
            }
            in[c] = x;
        }
        // read the lines
        float x[kMaxLines], y[kMaxLines];
        float sumL = 0.0f, sumR = 0.0f;
        for (int i = 0; i < n; ++i) {
            const float* line = mem.data() + static_cast<size_t>(i) * stride;
            float d = static_cast<float>(len[uz(i)]);
            if (modDepth > 0.0f) {
                double& p = ph[uz(i)];
                const float t = static_cast<float>(p) * static_cast<float>(kTable);
                const int ip = static_cast<int>(t);
                const float fr = t - static_cast<float>(ip);
                d += modDepth * (table[uz(ip)] + (table[uz(ip + 1)] - table[uz(ip)]) * fr);
                p += phInc[uz(i)];
                if (p >= 1.0) p -= 1.0;
            }
            const uint32_t di = static_cast<uint32_t>(d);
            const float f = d - static_cast<float>(di);
            const float a = line[(w - di) & mask], b = line[(w - di - 1) & mask];
            const float v = a + (b - a) * f;
            x[i] = v;
            if (i & 1) sumR += v; else sumL += v;
            float& l = lp[uz(i)];
            l = (1.0f - damp) * v + damp * l;
            y[i] = g[uz(i)] * l;
        }
        // Hadamard mix (orthogonal, scaled by 1/sqrt(n))
        for (int h = 1; h < n; h <<= 1)
            for (int i = 0; i < n; i += 2 * h)
                for (int j = i; j < i + h; ++j) {
                    const float a = y[j], b = y[j + h];
                    y[j] = a + b;
                    y[j + h] = a - b;
                }
        const float scale = 1.0f / std::sqrt(static_cast<float>(n));
        for (int i = 0; i < n; ++i) {
            float* line = mem.data() + static_cast<size_t>(i) * stride;
            const float inj = in[i & 1] * ((i & 2) ? -inGain : inGain);
            line[w] = y[i] * scale + inj;
        }
        w = (w + 1) & mask;
        wl = sumL * outGain * qGain;
        wr = sumR * outGain * qGain;
    }
};

}  // namespace

// ---------------------------------------------------------------- chain

struct EffectsChain::Impl {
    // Per effect: on/off fade, idle detection, dry/wet.
    struct Common {
        bool on = false, running = false, idle = false, bad = false;
        float feed = 0.0f;  // input gain: follows `gain`, and goes to 0 while ringing out (both as fast as `gain` moves)
        float gain = 0.0f, mixCur = 0.0f, mixTgt = 0.0f, sideLp = 0.0f;
        float lastM = -1.0f, gDry = 1.0f, gWet = 0.0f;  // equal-power gains for the mix m (cached: they only change while m moves)
        uint32_t silent = 0;
        // Ring-out after a preset change turned the effect off: no input, settings frozen, dry returns smoothly, then it stops.
        bool drain = false;
        float drainDry = 1.0f;
        float dryOff = 0.0f;  // what is left of drainDry after the effect was switched on again during the ring-out
        uint32_t drainCount = 0;
    };
    double sr = 48000.0, bpm = 120.0;
    FxValues v = fxDefaults();
    bool haveValues = false;
    float onStep = 0.001f, mixSmooth = 0.002f, sideCoef = 0.015f;
    Chorus chorus;
    Delay delay;
    Reverb reverb;
    Common cc, cd, cr;
    bool prepared = false;
    int wetLeft = 0, wetTotal = 1;  // flush(): samples left of the fade of the wet part

    template <class E>
    void run(E& e, Common& c, float* l, float* r, int n, bool monoBass) {
        if (!c.running) {
            if (!c.on) return;
            c.running = true;
            c.idle = false;
            c.silent = 0;
            c.gain = c.feed = 0.0f;
            c.mixCur = c.mixTgt;
            c.lastM = -1.0f;
            c.sideLp = 0.0f;
            e.reset();
        }
        const uint32_t tailN = e.tailSamples(0.0);
        const uint32_t drainN = std::max(tailN, static_cast<uint32_t>(0.2 * sr));
        for (int i = 0; i < n; ++i) {
            if (c.drain) {
                if (++c.drainCount > drainN) {
                    c = Common{};  // done: bypassed (the dry signal is back at full level since long)
                    e.reset();
                    break;
                }
                c.drainDry += (1.0f - c.drainDry) * mixSmooth;
            } else if (c.on) {
                if (c.gain < 1.0f) c.gain = std::min(1.0f, c.gain + onStep);
            } else {
                c.gain -= onStep;
                if (c.gain <= 0.0f) {
                    c.gain = 0.0f;
                    c.running = false;
                    break;
                }
            }
            c.mixCur += (c.mixTgt - c.mixCur) * mixSmooth;
            if (std::fabs(c.mixTgt - c.mixCur) < 1e-5f) c.mixCur = c.mixTgt;
            const float m = c.mixCur * c.gain;
            if (m != c.lastM && !c.drain) {  // Dry/Wet crossfade with equal power: the level stays about the same for unrelated signals
                c.lastM = m;
                const float ang = m * (math::kPi * 0.5f);
                c.gDry = m >= 1.0f ? 0.0f : math::sin(ang + math::kHalfPi);
                c.gWet = m <= 0.0f ? 0.0f : math::sin(ang);
            }
            const float inL = l[i], inR = r[i];
            // What the effect itself hears follows the switch fade (50 ms), and fades out and back in around a ring-out. An effect
            // starts with empty buffers, and a hard cut of the input comes out again later (chorus, delay, reverb): both are
            // edges in the middle of a waveform.
            c.feed += std::clamp((c.drain ? 0.0f : c.gain) - c.feed, -onStep, onStep);
            const float eL = inL * c.feed, eR = inR * c.feed;
            const bool quiet = std::fabs(eL) <= 1e-7f && std::fabs(eR) <= 1e-7f;
            if (c.idle && !quiet) {
                c.idle = false;
                c.silent = 0;
                c.sideLp = 0.0f;
                e.reset();
            }
            float wl = 0.0f, wr = 0.0f;
            if (!c.idle) {
                e.step(eL, eR, wl, wr);
                if (quiet) {
                    if (++c.silent > tailN) c.idle = true;
                } else {
                    c.silent = 0;
                }
                if (monoBass) {  // below 120 Hz the stereo width of the wet signal is pulled to the middle
                    const float mid = 0.5f * (wl + wr);
                    float side = 0.5f * (wl - wr);
                    c.sideLp += sideCoef * (side - c.sideLp);
                    side -= c.sideLp;
                    wl = mid + side;
                    wr = mid - side;
                }
                if (!(wl - wl == 0.0f) || !(wr - wr == 0.0f)) {
                    wl = wr = 0.0f;
                    c.bad = true;
                }
            }
            c.dryOff -= c.dryOff * mixSmooth;
            if (std::fabs(c.dryOff) < 1e-5f) c.dryOff = 0.0f;
            const float dry = c.drain ? c.drainDry : c.gDry + c.dryOff;
            const float wet = wetLeft > 0 ? c.gWet * (static_cast<float>(wetLeft - i) / static_cast<float>(wetTotal)) : c.gWet;
            l[i] = inL * dry + wl * wet;
            r[i] = inR * dry + wr * wet;
        }
        if (c.bad) {  // a non-finite value was seen: start the effect over (clean state), nothing bad leaves it
            c.bad = false;
            e.reset();
            c.sideLp = 0.0f;
        }
    }

    void runAll(float* l, float* r, int n) {
        run(chorus, cc, l, r, n, true);
        run(delay, cd, l, r, n, false);
        run(reverb, cr, l, r, n, true);
    }
    // The end of a flush: every effect starts over with empty buffers, its input fading in as after switching it on.
    template <class E>
    static void empty(E& e, Common& c) {
        e.reset();
        c.feed = c.sideLp = 0.0f;
        c.idle = false;
        c.silent = 0;
    }

    // Takes the new on/off state of one effect. Returns true when its other settings may be applied (false: it rings out, settings frozen).
    static bool takeOn(Common& c, bool wantOn, bool patchSwap) {
        if (c.drain) {
            if (!wantOn) return false;  // still ringing out
            c.drain = false;            // switched on again before it ended: it just goes on
            c.dryOff = c.drainDry - c.gDry;  // the dry signal moves back smoothly
            c.on = true;
            return true;
        }
        if (patchSwap && c.on && !wantOn && c.running) {  // a new preset turns it off: ring out instead of fading
            c.drain = true;
            c.drainDry = c.gDry + c.dryOff;
            c.drainCount = 0;
            c.on = false;
            return false;
        }
        c.on = wantOn;
        return true;
    }
    void applyValues(bool patchSwap = false) {
        const auto V = [this](Fx f) { return static_cast<double>(v[uz(static_cast<int>(f))]); };
        if (takeOn(cc, V(Fx::ChorusOn) >= 0.5, patchSwap)) {
            cc.mixTgt = static_cast<float>(V(Fx::ChorusMix));
            chorus.set(V(Fx::ChorusRate), V(Fx::ChorusDepth));
        }
        if (takeOn(cd, V(Fx::DelayOn) >= 0.5, patchSwap)) {
            cd.mixTgt = static_cast<float>(V(Fx::DelayMix));
            applyDelayTime();
        }
        if (takeOn(cr, V(Fx::ReverbOn) >= 0.5, patchSwap)) {
            cr.mixTgt = static_cast<float>(V(Fx::ReverbMix));
            reverb.set(V(Fx::ReverbDecay), V(Fx::ReverbDamping), V(Fx::ReverbPredelay), static_cast<int>(std::lround(V(Fx::ReverbQuality))));
        }
    }
    void applyDelayTime() {
        if (cd.drain) return;
        const auto V = [this](Fx f) { return static_cast<double>(v[uz(static_cast<int>(f))]); };
        const double seconds = V(Fx::DelaySync) >= 0.5 ? delayNoteBeats(static_cast<int>(std::lround(V(Fx::DelayNote)))) * 60.0 / bpm : V(Fx::DelayTimeMs) * 0.001;
        delay.set(seconds, V(Fx::DelayFeedback), V(Fx::DelayPingPong) >= 0.5, V(Fx::DelayLowCut), V(Fx::DelayHighCut));
    }
};

const FxInfo& fxInfo(Fx f) { return kFx[static_cast<size_t>(f)]; }

namespace {
bool logUsable(double lo, double hi) { return lo > 0.0 && hi > lo; }
}  // namespace

double fxFromNorm(const FxInfo& fi, double norm) {
    const double n = norm == norm ? std::clamp(norm, 0.0, 1.0) : 0.0;
    if (n <= 0.0) return fi.min;  // the ends are exact, whatever the log function does in between
    if (n >= 1.0) return fi.max;
    if (fi.logScale && logUsable(fi.min, fi.max))
        return std::clamp(fi.min * static_cast<double>(math::exp(static_cast<float>(n) * math::log(static_cast<float>(fi.max / fi.min)))), fi.min, fi.max);
    return std::clamp(fi.min + n * (fi.max - fi.min), fi.min, fi.max);
}

double fxToNorm(const FxInfo& fi, double value) {
    if (!(value == value)) return 0.0;
    if (value <= fi.min) return 0.0;
    if (value >= fi.max) return 1.0;
    if (fi.logScale && logUsable(fi.min, fi.max))
        return std::clamp(static_cast<double>(math::log(static_cast<float>(value / fi.min))) / static_cast<double>(math::log(static_cast<float>(fi.max / fi.min))), 0.0, 1.0);
    return std::clamp((value - fi.min) / (fi.max - fi.min), 0.0, 1.0);
}

double fxMacroValue(Fx f, double lo, double hi, double m) {
    const FxInfo& fi = fxInfo(f);
    const double t = m == m ? std::clamp(m, 0.0, 1.0) : 0.0;
    double v;
    if (fi.logScale && logUsable(std::min(lo, hi), std::max(lo, hi)) && lo > 0.0 && hi > 0.0)
        v = lo * static_cast<double>(math::exp(static_cast<float>(t) * math::log(static_cast<float>(hi / lo))));
    else
        v = lo + t * (hi - lo);
    if (!(v == v)) v = fi.def;
    v = std::clamp(v, fi.min, fi.max);
    return fi.integer ? std::floor(v + 0.5) : v;
}
double delayNoteBeats(int index) { return kBeats[std::clamp(index, 0, kDelayNoteCount - 1)]; }
const char* delayNoteName(int index) { return kNoteNames[std::clamp(index, 0, kDelayNoteCount - 1)]; }

FxValues fxDefaults() {
    FxValues v{};
    for (int i = 0; i < kFxCount; ++i) v[uz(i)] = static_cast<float>(kFx[i].def);
    return v;
}

double effectsTailSeconds(const FxValues& v, double bpm) {
    auto V = [&](Fx f) { return static_cast<double>(v[uz(static_cast<int>(f))]); };
    double total = 0.0;
    if (V(Fx::ChorusOn) >= 0.5) total += 0.03;
    if (V(Fx::DelayOn) >= 0.5) {
        const double t = V(Fx::DelaySync) >= 0.5 ? delayNoteBeats(static_cast<int>(std::lround(V(Fx::DelayNote)))) * 60.0 / std::clamp(bpm, 1.0, 999.0) : V(Fx::DelayTimeMs) * 0.001;
        const double time = std::min(t, kMaxDelaySeconds);
        const double fb = std::clamp(V(Fx::DelayFeedback), 0.0, kMaxDelayFeedback);
        const double repeats = fb > 1e-4 ? std::log(1e-4) / std::log(fb) : 0.0;  // -80 dB
        total += time * (repeats + 1.0);
    }
    if (V(Fx::ReverbOn) >= 0.5) total += V(Fx::ReverbPredelay) * 0.001 + V(Fx::ReverbDecay) * (80.0 / 60.0);  // RT60 is -60 dB
    return std::min(total, kMaxTailSeconds);
}

EffectsChain::EffectsChain() : impl_(new Impl) {}
EffectsChain::~EffectsChain() { delete impl_; }

void EffectsChain::prepare(double sampleRate) {
    Impl& s = *impl_;
    s.sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    s.onStep = 1.0f / static_cast<float>(0.05 * s.sr);
    s.mixSmooth = 1.0f - math::exp(-1.0f / static_cast<float>(0.02 * s.sr));
    s.sideCoef = 1.0f - math::exp(-math::kTau * static_cast<float>(120.0 / s.sr));
    s.chorus.prepare(s.sr);
    s.delay.prepare(s.sr);
    s.reverb.prepare(s.sr);
    s.cc = s.cd = s.cr = Impl::Common{};
    s.wetLeft = 0;
    s.prepared = true;
    s.applyValues();
    s.chorus.reset();
    s.delay.reset();
    s.reverb.reset();
}

void EffectsChain::setValues(const FxValues& in, bool patchSwap) {
    Impl& s = *impl_;
    FxValues v{};
    for (int i = 0; i < kFxCount; ++i) {
        const FxInfo& fi = kFx[i];
        const float x = in[uz(i)];
        v[uz(i)] = x == x ? static_cast<float>(std::clamp(static_cast<double>(x), fi.min, fi.max)) : static_cast<float>(fi.def);
    }
    if (s.haveValues && v == s.v) return;
    s.v = v;
    s.haveValues = true;
    if (s.prepared) s.applyValues(patchSwap);
}

void EffectsChain::setBpm(double bpm) {
    Impl& s = *impl_;
    const double b = bpm >= 1.0 && bpm <= 999.0 ? bpm : 120.0;
    if (b == s.bpm) return;
    s.bpm = b;
    if (s.prepared) s.applyDelayTime();
}

void EffectsChain::clear() {
    Impl& s = *impl_;
    if (!s.prepared) return;
    s.wetLeft = 0;
    for (Impl::Common* c : {&s.cc, &s.cd, &s.cr}) {
        const bool on = c->on;
        const float mix = c->mixTgt;
        *c = Impl::Common{};
        c->on = on;
        c->mixTgt = mix;
    }
    s.chorus.reset();
    s.delay.reset();
    s.reverb.reset();
}

void EffectsChain::flush(int samples) {
    if (!impl_->prepared || !active() || impl_->wetLeft > 0) return;
    impl_->wetLeft = impl_->wetTotal = std::max(1, samples);
}

bool EffectsChain::flushing() const { return impl_->wetLeft > 0; }

bool EffectsChain::active() const { return impl_->cc.running || impl_->cd.running || impl_->cr.running || impl_->cc.on || impl_->cd.on || impl_->cr.on; }

void EffectsChain::process(float* l, float* r, int n) noexcept {
    Impl& s = *impl_;
    if (!s.prepared || !(s.cc.running || s.cd.running || s.cr.running || s.cc.on || s.cd.on || s.cr.on)) {
        s.wetLeft = 0;  // nothing left that could hold a tail
        return;
    }
    // The voice mix may hold huge values or NaN (the output stage guards them as well): the effects only ever see finite input.
    for (int i = 0; i < n; ++i) {
        float a = l[i], b = r[i];
        a = a > 1e30f ? 1e30f : (a < -1e30f ? -1e30f : a);
        b = b > 1e30f ? 1e30f : (b < -1e30f ? -1e30f : b);
        l[i] = a == a ? a : 0.0f;
        r[i] = b == b ? b : 0.0f;
    }
    if (s.wetLeft == 0) {
        s.runAll(l, r, n);
        return;
    }
    const int m = std::min(n, s.wetLeft);
    s.runAll(l, r, m);
    s.wetLeft -= m;
    if (s.wetLeft > 0) return;
    Impl::empty(s.chorus, s.cc);
    Impl::empty(s.delay, s.cd);
    Impl::empty(s.reverb, s.cr);
    if (n > m) s.runAll(l + m, r + m, n - m);
}

}  // namespace sqn
