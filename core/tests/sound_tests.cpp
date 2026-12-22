// Tests for package 4, step b: filter types, unison, output stage (DC, master gain, limiter), automatic oversampling.
// Same style as tests.cpp: no framework, a check macro, non-zero exit code on failure.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "sqn/engine.h"
#include "sqn/patches.h"
#define SQN_ROWCOVER_NAME "sqn_sound_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

// ---------------------------------------------------------------- allocation counter (as in tests.cpp)

static std::atomic<long> gAllocations{0};
static std::atomic<bool> gCountAllocations{false};

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void* operator new(std::size_t n) {
    if (gCountAllocations.load(std::memory_order_relaxed)) gAllocations.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return operator new(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    if (gCountAllocations.load(std::memory_order_relaxed)) gAllocations.fetch_add(1, std::memory_order_relaxed);
    return std::malloc(n ? n : 1);
}
void* operator new[](std::size_t n, const std::nothrow_t& t) noexcept { return operator new(n, t); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static int gFailures = 0;
static int gChecks = 0;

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

constexpr double kCeiling = 0.891;  // default limiter ceiling

struct Rig {
    Synth s;
    std::vector<float> l, r;
    explicit Rig(const PatchDef& def, double sr = 48000.0, EvalMode mode = EvalMode::Block) {
        s.prepare(sr);
        auto c = compilePatch(def);
        if (!c.patch) {
            std::printf("patch does not compile: %s\n", c.errors.empty() ? "?" : c.errors[0].diag.message.c_str());
            std::exit(2);
        }
        s.setPatch(std::move(c.patch));
        s.setEvalMode(mode);
    }
    // Renders n samples in calls of at most `block` samples and appends them to l and r.
    void run(int n, int block = 512) {
        std::vector<float> a(static_cast<size_t>(block)), b(static_cast<size_t>(block));
        while (n > 0) {
            const int c = std::min(n, block);
            s.process(a.data(), b.data(), c);
            l.insert(l.end(), a.begin(), a.begin() + c);
            r.insert(r.end(), b.begin(), b.begin() + c);
            n -= c;
        }
    }
};

bool finiteAndBounded(const std::vector<float>& l, const std::vector<float>& r, double limit) {
    for (size_t i = 0; i < l.size(); ++i)
        if (!std::isfinite(l[i]) || !std::isfinite(r[i]) || std::fabs(l[i]) > limit || std::fabs(r[i]) > limit) return false;
    return true;
}
bool finiteAndBounded(const Rig& g, double limit) { return finiteAndBounded(g.l, g.r, limit); }

double rms(const std::vector<float>& x, size_t from) {
    double s = 0;
    for (size_t i = from; i < x.size(); ++i) s += static_cast<double>(x[i]) * x[i];
    return std::sqrt(s / static_cast<double>(x.size() - from));
}

double toDb(double ratio) { return 20.0 * std::log10(ratio); }

// ---------------------------------------------------------------- 1. filter response

PatchDef filterPatch(FilterType t, float res, const std::string& cutoff, bool withFilter = true, const char* osc = "0.2 * sin1(ph)") {
    PatchDef p;
    p.name = "filter";
    p.slots = {{Role::Osc, osc, -1}};
    if (withFilter) p.slots.push_back({Role::Filter, cutoff});
    p.filterType = t;
    p.filterResonance = res;
    return p;
}

// Gain of the filter for a tone at the note's pitch; the cutoff is `st` semitones above the note.
// `osc` is the oscillator formula (a small amplitude keeps a strongly resonant filter below the limiter).
double gainDb(FilterType t, float res, double st, int note, double sr, const char* osc = "0.2 * sin1(ph)") {
    Rig f(filterPatch(t, res, std::to_string(st), true, osc), sr), ref(filterPatch(t, res, "0", false, osc), sr);
    for (Rig* g : {&f, &ref}) {
        g->s.noteOn(note, 1.0f);
        g->run(static_cast<int>(sr * 0.6));
    }
    return toDb(rms(f.l, f.l.size() / 2) / rms(ref.l, ref.l.size() / 2));
}

// Analog second-order state-variable response at r = f / fc, damping k (Q = 1 / k).
double analogDb(FilterType t, double k, double r) {
    const double re = 1.0 - r * r, im = k * r;
    const double den = std::sqrt(re * re + im * im);
    const double num = t == FilterType::LowPass ? 1.0 : (t == FilterType::HighPass ? r * r : k * r);
    return toDb(num / den);
}

void testFilterResponse() {
    const double rates[] = {44100.0, 48000.0, 96000.0};
    const float resButter = 1.0f - 0.70710678f;  // k = sqrt 2
    double worstAtCutoff = 0, worstAround = 0, spread = 0;
    for (FilterType t : {FilterType::LowPass, FilterType::HighPass, FilterType::BandPass}) {
        for (int note : {57, 69, 81, 93}) {  // 220 Hz .. 1.76 kHz
            double mins = 1e9, maxs = -1e9;
            for (double sr : rates) {
                // At the cutoff the gain is 1/k (low and high pass) or 1 (band pass, normalised): -3.01 dB for Butterworth.
                const double want = t == FilterType::BandPass ? 0.0 : -3.0103;
                const double got = gainDb(t, resButter, 0.0, note, sr);
                worstAtCutoff = std::max(worstAtCutoff, std::fabs(got - want));
                // One octave away on both sides: compared with the analog response.
                for (double st : {12.0, -12.0}) {
                    const double r = std::pow(2.0, -st / 12.0);
                    const double g2 = gainDb(t, resButter, st, note, sr);
                    worstAround = std::max(worstAround, std::fabs(g2 - analogDb(t, std::sqrt(2.0), r)));
                }
                mins = std::min(mins, got);
                maxs = std::max(maxs, got);
            }
            spread = std::max(spread, maxs - mins);
        }
    }
    std::printf("filter: worst deviation at the cutoff %.3f dB, one octave away %.3f dB (vs analog), across 44.1/48/96 kHz %.3f dB\n",
                worstAtCutoff, worstAround, spread);
    CHECK(worstAtCutoff < 0.05);
    CHECK(worstAround < 0.6);
    CHECK(spread < 0.05);

    // Resonance: Q = 1 / k at the cutoff, from 0.5 (res 0) to 25 (res 0.98 and above).
    CHECK(std::fabs(gainDb(FilterType::BandPass, 0.0f, 0.0, 69, 48000.0) - 0.0) < 0.05);   // band pass is always 1 at the cutoff
    CHECK(std::fabs(gainDb(FilterType::LowPass, 0.0f, 0.0, 69, 48000.0) - toDb(0.5)) < 0.05);
    CHECK(std::fabs(gainDb(FilterType::LowPass, 0.9f, 0.0, 69, 48000.0) - toDb(1.0 / 0.2)) < 0.1);
    CHECK(std::fabs(gainDb(FilterType::LowPass, 1.0f, 0.0, 69, 48000.0, "0.01 * sin1(ph)") - toDb(25.0)) < 0.2);
}

// ---------------------------------------------------------------- 2. output always finite and below the ceiling

void testFinite() {
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"1e30 * sin1(ph)", "120 * sin(tau * 50 * t)"},   // huge input, cutoff sweeping far beyond Nyquist and below 20 Hz
        {"3e38 * sin1(ph)", "-300"},                       // at the float limit, cutoff at the lower clamp
        {"sin1(ph) / 0", "500"},                           // division by zero: infinity from the Osc
        {"0.9 * sin1(ph)", "200 * sin(tau * 3000 * t)"},  // cutoff wildly modulated
    };
    for (double sr : {22050.0, 44100.0, 48000.0, 96000.0})
        for (FilterType t : {FilterType::LowPass, FilterType::HighPass, FilterType::BandPass})
            for (const auto& c : cases)
                for (float res : {0.0f, 0.5f, 1.0f}) {
                    PatchDef p;
                    p.name = "finite";
                    p.slots = {{Role::Osc, c.first, -1}, {Role::Filter, c.second}};
                    p.filterType = t;
                    p.filterResonance = res;
                    p.unison = 8;
                    p.unisonDetuneCents = 30.0f;
                    p.unisonWidth = 1.0f;
                    Rig g(p, sr);
                    g.s.setPolyphony(32);
                    g.s.setMasterGainDb(12.0f);
                    for (int n = 0; n < 8; ++n) g.s.noteOn(24 + 7 * n, 1.0f);
                    g.run(static_cast<int>(sr * 0.25), 100);
                    CHECK(finiteAndBounded(g, kCeiling));
                }
    // Hot but ordinary signal: the limiter must hold at the ceiling, also after a ceiling change.
    PatchDef p;
    p.slots = {{Role::Osc, "30 * sin1(ph)", -1}};
    p.unison = 8;
    p.unisonDetuneCents = 20.0f;
    p.unisonWidth = 1.0f;
    Rig g(p);
    g.s.setPolyphony(32);
    g.s.setMasterGainDb(12.0f);
    for (int n = 0; n < 4; ++n) g.s.noteOn(40 + 5 * n, 1.0f);
    g.run(48000);
    double peak = 0;
    for (float v : g.l) peak = std::max(peak, static_cast<double>(std::fabs(v)));
    std::printf("limiter: peak with 32 hot voices %.5f (ceiling %.3f)\n", peak, kCeiling);
    CHECK(peak <= kCeiling && peak > 0.85);
    g.s.setLimiterCeilingDb(-6.0f);
    g.l.clear();
    g.r.clear();
    g.run(48000);
    peak = 0;
    for (float v : g.l) peak = std::max(peak, static_cast<double>(std::fabs(v)));
    const double c6 = std::pow(10.0, -6.0 / 20.0);
    CHECK(peak <= c6 * 1.0001 && peak > c6 * 0.95);
    // The default ceiling is -1 dBFS (0.891 is -1.004 dBFS).
    CHECK(std::fabs(toDb(kCeiling) + 1.0) < 0.01);
}

// ---------------------------------------------------------------- 3. output stage: master gain, limiter transparency, DC

void testOutputStage() {
    PatchDef p;
    p.slots = {{Role::Osc, "0.1 * sin1(ph)", -1}};
    Rig a(p), b(p);
    b.s.setMasterGainDb(0.0f);  // +6 dB against the default -6.02 dB
    a.s.noteOn(60, 1.0f);
    b.s.noteOn(60, 1.0f);
    a.run(24000);
    b.run(24000);
    const double ratio = rms(b.l, 12000) / rms(a.l, 12000);
    CHECK(std::fabs(toDb(ratio) - 6.0206) < 0.01);
    // Below the knee the limiter does nothing: the signal is 0.1 * 0.7071 * 0.5 (pan, gain), way below 0.445.
    double peak = 0;
    for (size_t i = 12000; i < a.l.size(); ++i) peak = std::max(peak, static_cast<double>(std::fabs(a.l[i])));
    CHECK(std::fabs(peak - 0.1 * 0.70710678 * 0.5) < 2e-4);

    // Master gain -90 dB or lower is silence; the change is smoothed (no step larger than a few percent per sample).
    Rig m(p);
    m.s.noteOn(60, 1.0f);
    m.run(4800);
    m.s.setMasterGainDb(-90.0f);
    m.l.clear();
    m.run(48000);
    double maxStep = 0;
    for (size_t i = 1; i < m.l.size(); ++i) maxStep = std::max(maxStep, static_cast<double>(std::fabs(m.l[i] - m.l[i - 1])));
    CHECK(maxStep < 0.01);
    CHECK(std::fabs(m.l.back()) < 1e-6f);

    // DC: an Osc with a constant offset (+0.3) comes out without DC (5 Hz filter, settles in about 0.5 s).
    PatchDef dc;
    dc.slots = {{Role::Osc, "0.3 + 0.1 * sin1(ph)", -1}};
    Rig d(dc);
    d.s.noteOn(69, 1.0f);
    d.run(48000 * 3);
    double mean = 0;
    for (size_t i = d.l.size() - 48000; i < d.l.size(); ++i) mean += d.l[i];
    CHECK(std::fabs(mean / 48000.0) < 1e-3);
}

// ---------------------------------------------------------------- 4. unison

PatchDef unisonPatch(const std::string& osc, int voices, float detune, float width) {
    PatchDef p;
    p.name = "unison";
    p.slots = {{Role::Osc, osc, -1}};
    p.unison = voices;
    p.unisonDetuneCents = detune;
    p.unisonWidth = width;
    return p;
}

struct MidSide {
    double mid, side;
};
MidSide midSide(const Rig& g, size_t from) {
    double m = 0, s = 0;
    for (size_t i = from; i < g.l.size(); ++i) {
        const double a = g.l[i] + g.r[i], b = g.l[i] - g.r[i];
        m += a * a;
        s += b * b;
    }
    const double n = static_cast<double>(g.l.size() - from);
    return {std::sqrt(m / n), std::sqrt(s / n)};
}

void testUnison() {
    // Mono below 120 Hz: stereo spread of 8 detuned voices, tones at 30 Hz to 100 Hz. The side signal (L - R) must be far
    // below the middle (L + R) there, and the middle must equal the one of the same patch without spread.
    // The crossover is 4th order (24 dB per octave) with its corner at 120 Hz: the side signal is -6 dB at 120 Hz, about
    // -19 dB at 77 Hz and below -30 dB at 58 Hz and lower.
    double worstSideDb = -1e9, worstMidDiff = 0;
    for (int note : {16, 22, 28, 34}) {  // 20.6, 29, 41, 58 Hz
        Rig wide(unisonPatch("0.3 * sin1(ph)", 8, 12.0f, 1.0f)), mono(unisonPatch("0.3 * sin1(ph)", 8, 12.0f, 0.0f));
        for (Rig* g : {&wide, &mono}) {
            g->s.noteOn(note, 1.0f);
            g->run(96000);
        }
        const MidSide w = midSide(wide, 48000), m = midSide(mono, 48000);
        worstSideDb = std::max(worstSideDb, toDb(w.side / w.mid));
        worstMidDiff = std::max(worstMidDiff, std::fabs(toDb(w.mid / m.mid)));
    }
    std::printf("unison: side/middle below 120 Hz at most %.1f dB, middle against the same patch without spread at most %.2f dB off\n",
                worstSideDb, worstMidDiff);
    CHECK(worstSideDb < -20.0);
    CHECK(worstMidDiff < 0.5);
    {
        Rig w(unisonPatch("0.3 * sin1(ph)", 8, 12.0f, 1.0f));  // 77 Hz
        w.s.noteOn(39, 1.0f);
        w.run(96000);
        const MidSide ms = midSide(w, 48000);
        std::printf("unison: side/middle at 77 Hz %.1f dB\n", toDb(ms.side / ms.mid));
        CHECK(toDb(ms.side / ms.mid) < -12.0);
    }
    // One octave above the crossover and higher the spread is there.
    for (int note : {60, 84}) {
        Rig wide(unisonPatch("0.3 * sin1(ph)", 8, 12.0f, 1.0f));
        wide.s.noteOn(note, 1.0f);
        wide.run(96000);
        const MidSide w = midSide(wide, 48000);
        CHECK(toDb(w.side / w.mid) > -12.0);
    }
    // Width 0 or one voice: no crossover, left and right are identical.
    for (const PatchDef& p : {unisonPatch("0.3 * sin1(ph)", 8, 12.0f, 0.0f), unisonPatch("0.3 * sin1(ph)", 1, 0.0f, 1.0f)}) {
        Rig g(p);
        g.s.noteOn(48, 1.0f);
        g.run(9600);
        CHECK(g.l == g.r);
    }
    // Level: the sum of N voices keeps about the same level as one (1 / sqrt N, spread phases).
    {
        Rig one(unisonPatch("0.3 * sin1(ph)", 1, 0.0f, 0.0f)), many(unisonPatch("0.3 * sin1(ph)", 8, 0.0f, 0.0f));
        one.s.noteOn(60, 1.0f);
        many.s.noteOn(60, 1.0f);
        one.run(48000);
        many.run(48000);
        const double d = toDb(rms(many.l, 24000) / rms(one.l, 24000));
        std::printf("unison: 8 voices without detune are %.2f dB against 1 voice\n", d);
        CHECK(std::fabs(d) < 2.7);
    }
    // Counts toward the limit: 8 unison voices of one note, polyphony 8 -> one note fills it; the second yields the first.
    {
        Rig g(unisonPatch("0.3 * sin1(ph)", 8, 5.0f, 0.5f));
        g.s.setPolyphony(8);
        g.s.noteOn(60, 1.0f);
        g.run(480);
        int sounding = 0;
        for (int i = 0; i < g.s.voicePoolSize(); ++i) sounding += (g.s.voiceInfo(i).active && !g.s.voiceInfo(i).fading) ? 1 : 0;
        CHECK(sounding == 8);
        g.s.noteOn(64, 1.0f);
        g.run(480);
        sounding = 0;
        for (int i = 0; i < g.s.voicePoolSize(); ++i) sounding += (g.s.voiceInfo(i).active && !g.s.voiceInfo(i).fading) ? 1 : 0;
        CHECK(sounding == 8);
    }
    // Deterministic: the same notes give the same bits in every run, whatever notes were played before on another synth.
    {
        auto render = [] {
            Rig g(unisonPatch("0.3 * sin1(ph) + 0.2 * (2 * ph - 1)", 5, 17.0f, 0.7f));
            g.s.noteOn(55, 0.7f);
            g.run(4800);
            g.s.noteOn(59, 0.9f);
            g.run(4800);
            return std::make_pair(g.l, g.r);
        };
        CHECK(render() == render());
    }
    // Settings on the synth replace the patch values for new notes, and can be given back to the patch.
    {
        Rig g(unisonPatch("0.3 * sin1(ph)", 1, 0.0f, 0.0f));
        g.s.setUnison(6, 10.0f, 1.0f);
        g.s.noteOn(60, 1.0f);
        g.run(480);
        int n = 0;
        for (int i = 0; i < g.s.voicePoolSize(); ++i) n += g.s.voiceInfo(i).active ? 1 : 0;
        CHECK(n == 6);
        g.s.allNotesOff();
        g.s.useUnisonFromPatch();
        g.s.setUnison(100, -5.0f, 9.0f);  // clamped to 8 voices
        g.s.useUnisonFromPatch();
        g.run(48000);  // the first note ends
        g.s.noteOn(62, 1.0f);
        g.run(480);
        n = 0;
        for (int i = 0; i < g.s.voicePoolSize(); ++i) n += (g.s.voiceInfo(i).active && g.s.voiceInfo(i).gate) ? 1 : 0;
        CHECK(n == 1);
    }
}

// ---------------------------------------------------------------- 5. block-size independence, executors, allocation

PatchDef hotPatch(FilterType t) {
    PatchDef p;
    p.name = "hot";
    p.slots = {
        {Role::Pitch, "0.1 * sin(tau * 4 * t)"},
        {Role::Amp, "gate + (1 - gate) * exp(-t_off * 20)"},
        {Role::Osc, "4 * sin1(ph) + 2 * (2 * ph - 1)", 0},
        {Role::Shaper, "tanh(k1 * x)"},  // automatic oversampling
        {Role::Filter, "24 + 30 * sin(tau * 2 * t)"},
    };
    p.knobs[0] = 3.0f;
    p.unison = 4;
    p.unisonDetuneCents = 15.0f;
    p.unisonWidth = 0.9f;
    p.filterResonance = 0.8f;
    p.filterType = t;
    return p;
}

struct Ev {
    int at;
    MidiEvent::Type type;
    int note;
    float value;
};

// Plays the same events (at absolute sample positions) with the given call sizes; returns the left and right channel.
std::pair<std::vector<float>, std::vector<float>> renderSplit(const PatchDef& def, const std::vector<int>& sizes, EvalMode mode,
                                                              double sr = 48000.0, int total = 14000) {
    Rig g(def, sr, mode);
    g.s.setPolyphony(12);
    using T = MidiEvent::Type;
    const std::vector<Ev> evs = {{0, T::NoteOn, 40, 0.9f},   {300, T::NoteOn, 47, 0.7f},  {1500, T::NoteOn, 52, 1.0f},
                                 {4000, T::NoteOn, 33, 0.8f}, {4100, T::NoteOn, 64, 0.6f}, {5000, T::NoteOff, 40, 0.0f},
                                 {5000, T::NoteOn, 71, 0.9f}, {6000, T::NoteOff, 47, 0.0f}, {7000, T::PitchBend, 0, 0.5f},
                                 {9000, T::NoteOff, 52, 0.0f}, {12000, T::AllNotesOff, 0, 0.0f}};
    std::vector<float> L, R, a(2048), b(2048);
    int pos = 0;
    size_t k = 0;
    while (pos < total) {
        const int c = std::min({sizes[k++ % sizes.size()], total - pos, 2048});
        std::vector<MidiEvent> me;
        for (const Ev& e : evs)
            if (e.at >= pos && e.at < pos + c) {
                MidiEvent m;
                m.offset = e.at - pos;
                m.type = e.type;
                m.note = e.note;
                m.value = e.value;
                me.push_back(m);
            }
        g.s.process(a.data(), b.data(), c, nullptr, me.data(), static_cast<int>(me.size()));
        L.insert(L.end(), a.begin(), a.begin() + c);
        R.insert(R.end(), b.begin(), b.begin() + c);
        pos += c;
    }
    return {L, R};
}

void testBlockSizeAndExecutors() {
    std::srand(11);
    std::vector<int> random;
    for (int i = 0; i < 200; ++i) random.push_back(1 + std::rand() % 2048);
    for (FilterType t : {FilterType::LowPass, FilterType::HighPass, FilterType::BandPass}) {
        const PatchDef def = hotPatch(t);
        const auto ref = renderSplit(def, {14000}, EvalMode::Block);
        CHECK(finiteAndBounded(ref.first, ref.second, kCeiling));
        for (const std::vector<int>& sizes : {std::vector<int>{1}, {7}, {64}, {128}, {333}, {1024}, {2048}, random}) {
            const auto got = renderSplit(def, sizes, EvalMode::Block);
            CHECK(got.first == ref.first && got.second == ref.second);
        }
        // Both executors give the same bits.
        const auto ps = renderSplit(def, {128}, EvalMode::PerSample);
        CHECK(ps.first == ref.first && ps.second == ref.second);
        // Other sample rates: still finite and bounded, and block-size independent.
        for (double sr : {44100.0, 96000.0}) {
            const auto a = renderSplit(def, {14000}, EvalMode::Block, sr), b = renderSplit(def, random, EvalMode::Block, sr);
            CHECK(a.first == b.first && a.second == b.second);
        }
    }
}

void testNoAllocation() {
    Rig g(hotPatch(FilterType::BandPass));
    g.s.setPolyphony(32);
    std::vector<float> l(256), r(256);
    g.s.process(l.data(), r.data(), 256);
    gAllocations = 0;
    gCountAllocations = true;
    for (int i = 0; i < 200; ++i) {
        if (i % 7 == 0) g.s.noteOn(30 + (i * 5) % 60, 0.8f);
        if (i % 11 == 0) g.s.setUnison(1 + i % 8, static_cast<float>(i % 50), 0.5f);
        if (i % 13 == 0) g.s.setMasterGainDb(static_cast<float>(-20 + i % 30));
        if (i % 17 == 0) g.s.setLimiterCeilingDb(-1.0f - static_cast<float>(i % 6));
        if (i % 19 == 0) g.s.useUnisonFromPatch();
        g.s.process(l.data(), r.data(), 1 + (i * 37) % 256);
    }
    gCountAllocations = false;
    CHECK(gAllocations.load() == 0);
}

// ---------------------------------------------------------------- limiter switch (SPEC 1.0.8)

void testLimiterSwitch() {
    PatchDef hot;
    hot.slots = {{Role::Osc, "30 * sin1(ph)", -1}};
    auto render = [&](int startAt, bool endOn, int block, bool startOn = true) {
        Rig g(hot);
        g.s.setMasterGainDb(0.0f);
        g.s.setLimiterEnabled(startOn);
        g.s.noteOn(48, 1.0f);
        g.s.noteOn(55, 1.0f);
        g.run(startAt, 512);  // the switch point is a call boundary in every variant
        g.s.setLimiterEnabled(endOn);
        g.run(24000, block);
        return std::make_pair(g.l, g.r);
    };
    auto peakOf = [](const std::vector<float>& v, size_t from) {
        double p = 0;
        for (size_t i = from; i < v.size(); ++i) p = std::max(p, static_cast<double>(std::fabs(v[i])));
        return p;
    };
    auto maxStep = [](const std::vector<float>& v, size_t from, size_t to) {
        double m = 0;
        for (size_t i = from + 1; i < to; ++i) m = std::max(m, static_cast<double>(std::fabs(v[i] - v[i - 1])));
        return m;
    };
    const auto on = render(4096, true, 512), off = render(4096, false, 512, false);
    std::printf("limiter switch: on peak %.3f, off peak %.3f\n", peakOf(on.first, 4096), peakOf(off.first, 4096));
    CHECK(peakOf(on.first, 0) <= kCeiling);
    CHECK(peakOf(off.first, 0) > 1.0);  // off: above 0 dBFS is allowed
    for (float v : off.first) CHECK(std::isfinite(v));
    // Quiet signal: on and off are bit-identical (the limiter does nothing below half the ceiling).
    PatchDef quiet;
    quiet.slots = {{Role::Osc, "0.1 * sin1(ph)", -1}};
    Rig qa(quiet), qb(quiet);
    qb.s.setLimiterEnabled(false);
    qa.s.noteOn(60, 1.0f);
    qb.s.noteOn(60, 1.0f);
    qa.run(9600);
    qb.run(9600);
    CHECK(qa.l == qb.l && qa.r == qb.r);
    // No click: switching while playing never makes a step bigger than the larger of the two steady signals' own steps.
    const size_t from = 4096, to = 4096 + 2400;
    const double steady = std::max(maxStep(on.first, from, to), maxStep(off.first, from, to));
    const auto toOff = render(4096, false, 512, true), toOn = render(4096, true, 512, false);
    const double s1 = maxStep(toOff.first, from, to), s2 = maxStep(toOn.first, from, to);
    std::printf("limiter switch: max step steady %.4f, on->off %.4f, off->on %.4f\n", steady, s1, s2);
    CHECK(s1 <= steady * 1.05 && s2 <= steady * 1.05);
    CHECK(peakOf(toOn.first, 4096 + 1000) <= kCeiling);  // after the 10 ms crossfade the ceiling holds again
    CHECK(peakOf(toOff.first, 4096 + 1000) > 1.0);
    // Block-size independence of the crossfade, with the switch at the same call boundary.
    for (int block : {1, 7, 100, 4096}) {
        const auto a = render(4096, false, block, true);
        CHECK(a.first == toOff.first && a.second == toOff.second);
    }
}

// ---------------------------------------------------------------- 6. automatic oversampling factor

int autoLog2(const std::string& shaper, int explicitOs = 0, bool* isAuto = nullptr) {
    PatchDef p;
    p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Osc, "sin1(2.01 * ph)", -1}, {Role::Pitch, "0"}, {Role::Shaper, shaper, -1, explicitOs}};
    auto c = compilePatch(p);
    if (!c.patch) {
        std::printf("does not compile: %s (%s)\n", shaper.c_str(), c.errors.empty() ? "?" : c.errors[0].diag.message.c_str());
        return -1;
    }
    if (isAuto) *isAuto = c.patch->slots[3].osAuto;
    return c.patch->slots[3].osLog2;
}

void testAutoOversampling() {
    // No distortion: 1x.
    CHECK(autoLog2("x * 0.5") == 0);
    CHECK(autoLog2("x + 0.25") == 0);
    CHECK(autoLog2("x * exp(-t * 5)") == 0);           // the nonlinear part acts on time, not on the signal
    CHECK(autoLog2("x * clamp(integ(2.0), 0, 1)") == 0);
    // Light distortion (smooth, numbers up to 4): 2x.
    CHECK(autoLog2("tanh(2 * x)") == 1);
    CHECK(autoLog2("tanh(1.5 * x) / tanh(1.5)") == 1);
    CHECK(autoLog2("x * s1") == 1);                      // ring modulation of two audio signals
    CHECK(autoLog2("abs(x)") == 1);
    // Strong distortion: a number above 4, a knob or macro (up to 30 while playing), or any jump: 4x.
    CHECK(autoLog2("tanh(8 * x)") == 2);
    CHECK(autoLog2("tanh(k1 * x)") == 2);
    CHECK(autoLog2("tanh(m1 * x)") == 2);
    CHECK(autoLog2("clamp(x * 6, -1, 1)") == 2);
    CHECK(autoLog2("sin(tau * x)") == 2);                // tau = 6.28
    CHECK(autoLog2("sign(x)") == 2);
    CHECK(autoLog2("floor(x * 3) / 3") == 2);
    CHECK(autoLog2("select(x - 0.2, 1, -1)") == 2);
    CHECK(autoLog2("x + (x > 0.1)") == 2);
    // Explicit settings always win, in both directions, and are not marked automatic.
    bool a = true;
    CHECK(autoLog2("tanh(k1 * x)", 1, &a) == 0 && !a);
    CHECK(autoLog2("x * 0.5", 8, &a) == 3 && !a);
    CHECK(autoLog2("tanh(2 * x)", 4, &a) == 2 && !a);
    CHECK(autoLog2("tanh(k1 * x)", 0, &a) == 2 && a);
    // Only Shaper slots oversample; Osc with automatic stays 1x, Osc with 2x is an error.
    {
        PatchDef p;
        p.slots = {{Role::Osc, "tanh(k1 * sin1(ph))", -1}};
        auto c = compilePatch(p);
        CHECK(c.patch && c.patch->slots[0].osLog2 == 0 && !c.patch->slots[0].osAuto);
        p.slots[0].oversample = 2;
        CHECK(!compilePatch(p).patch);
        p.slots[0].oversample = 3;
        CHECK(!compilePatch(p).patch);
    }
    // The automatic choice sounds exactly like the same factor set by hand.
    {
        PatchDef x, y;
        x.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, "tanh(6 * x)", -1, 0}};
        y.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, "tanh(6 * x)", -1, 4}};
        Rig gx(x), gy(y);
        gx.s.noteOn(80, 1.0f);
        gy.s.noteOn(80, 1.0f);
        gx.run(4800);
        gy.run(4800);
        CHECK(gx.l == gy.l && gx.r == gy.r);
    }
}

// Hand test P1 7.1-7.4: "Filterart Hochpass und Bandpass: klingen anders, kein Knacken beim Umschalten". The filter type is part of the
// patch; a change reaches the audio thread through the patch exchange: a held note keeps playing with the old patch (bit-identical to a
// run without any change, so nothing can click), and the next notes use the new type.
PatchDef switchPatch(FilterType t) {
    return filterPatch(t, 0.3f, "5", true, "0.2 * (sin1(ph) + 0.5 * sin1(2 * ph) + 0.33 * sin1(3 * ph) + 0.25 * sin1(4 * ph))");
}

void testFilterTypeSwitch() {
    auto patch = [](FilterType t) { return switchPatch(t); };
    struct Run {
        Synth s;
        PatchExchange ex;
        std::vector<float> l, r;
        explicit Run(FilterType t) {
            s.prepare(48000.0);
            s.setPatch(compilePatch(switchPatch(t)).patch);
            s.attachExchange(&ex);
        }
        void run(int n) {
            std::vector<float> a(512), b(512);
            while (n > 0) {
                const int c = std::min(n, 512);
                s.process(a.data(), b.data(), c);
                l.insert(l.end(), a.begin(), a.begin() + c);
                r.insert(r.end(), b.begin(), b.begin() + c);
                n -= c;
            }
        }
    };
    const FilterType order[] = {FilterType::LowPass, FilterType::HighPass, FilterType::BandPass, FilterType::LowPass};
    Run changing(order[0]), control(order[0]);
    changing.s.noteOn(57, 0.9f);  // A3, held through all the changes
    control.s.noteOn(57, 0.9f);
    changing.run(12000);
    control.run(12000);
    for (int i = 1; i < 4; ++i) {
        changing.ex.publish(compilePatch(patch(order[i])).patch);
        changing.run(12000);
        control.run(12000);
    }
    CHECK(changing.l == control.l && changing.r == control.r);  // the held note is untouched: no click possible
    CHECK(finiteAndBounded(changing.l, changing.r, kCeiling));
    // The next note uses the new type: the same note through low-pass, high-pass and band-pass has three different levels, and the
    // way back to low-pass gives the first level again.
    double level[4];
    for (int i = 0; i < 4; ++i) {
        Run g(order[0]);
        g.ex.publish(compilePatch(patch(order[i])).patch);
        g.run(512);
        g.s.noteOn(57, 0.9f);
        g.run(24000);
        level[i] = rms(g.l, 12000);
        CHECK(finiteAndBounded(g.l, g.r, kCeiling));
    }
    std::printf("  filter types, level of the same note: low-pass %.3f, high-pass %.3f, band-pass %.3f, low-pass again %.3f\n", level[0], level[1], level[2], level[3]);
    CHECK(std::fabs(toDb(level[0] / level[1])) > 1.0 && std::fabs(toDb(level[0] / level[2])) > 1.0 && std::fabs(toDb(level[1] / level[2])) > 1.0);
    CHECK(level[3] == level[0]);
    // And a note played on a switching patch (the new type takes over at the note-on) has no jump either: from its start the output
    // is smooth (the largest step stays in the range of the held note's steps).
    Run g(order[0]);
    g.s.noteOn(57, 0.9f);
    g.run(12000);
    g.ex.publish(compilePatch(patch(order[1])).patch);
    g.s.noteOn(64, 0.9f);
    g.run(12000);
    double before = 0, after = 0;
    for (size_t i = 6001; i < 12000; ++i) before = std::max(before, static_cast<double>(std::fabs(g.l[i] - g.l[i - 1])));
    for (size_t i = 12000; i < 24000; ++i) after = std::max(after, static_cast<double>(std::fabs(g.l[i] - g.l[i - 1])));
    std::printf("  a new note on the new filter type: largest step before %.4f, after %.4f\n", before, after);
    CHECK(after < 3.0 * before + 0.01);
}

}  // namespace

int main() {
    SQN_COVERS ("P1-7.1–7.4, 10.9");
    testFilterResponse();
    testFilterTypeSwitch();
    SQN_COVERS_END ();
    testFinite();
    testOutputStage();
    SQN_COVERS ("P1-7.8");
    testUnison();
    SQN_COVERS_END ();
    testBlockSizeAndExecutors();
    testNoAllocation();
    testAutoOversampling();
    testLimiterSwitch();
    std::printf("sound tests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
