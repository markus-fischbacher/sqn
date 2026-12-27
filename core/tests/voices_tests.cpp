// Tests for package 4, step a: voices, modes (Poly/Mono/Legato), glide, pitch bend, tuning, host transport and
// sample-accurate events. Same style as tests.cpp: no framework, a check macro, non-zero exit code on failure.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "sqn/engine.h"
#include "sqn/exec.h"
#include "sqn/formula.h"
#include "sqn/patches.h"
#include "sqn/index.h"
#define SQN_ROWCOVER_NAME "sqn_voices_tests"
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

constexpr double kSr = 48000.0;

PatchDef probePatch(const char* osc = "0.5 * sin1(ph)") {
    PatchDef p;
    p.name = "probe";
    p.slots = {{Role::Osc, osc, -1}};
    return p;
}

// Amplitude ramps up with integ(1) (state): a restart of the state would show as a dip. Also reads freq, note, vel, beat.
PatchDef statefulProbe() {
    PatchDef p;
    p.name = "stateful";
    p.slots = {
        {Role::Pitch, "0.1 * sin(tau * 4 * t)"},
        {Role::Amp, "gate + (1 - gate) * exp(-t_off * 30)"},
        {Role::Osc, "0.3 * sin1(ph) * min(integ(1) * 50, 1) * (0.6 + 0.2 * sin1(freq / 700) + 0.1 * sin1(mtof(note) / 900) + 0.1 * vel)", 0},
        {Role::Filter, "30 + 10 * vel"},
    };
    return p;
}

PatchDef beatProbe() {
    PatchDef p;
    p.name = "beat";
    p.slots = {{Role::Osc, "0.3 * sin1(ph) * (0.6 + 0.3 * sin1(beat * 0.5) + 0.05 * beat_frac + 0.01 * bar)", -1}};
    return p;
}

struct Rig {
    Synth s;
    std::vector<float> l, r, out;
    explicit Rig(const PatchDef& def, double sr = kSr, EvalMode mode = EvalMode::Block) {
        s.prepare(sr);
        s.setPatch(compilePatch(def).patch);
        s.setEvalMode(mode);
        l.resize(4096);
        r.resize(4096);
    }
    void run(int n, const HostInfo* host = nullptr, const MidiEvent* ev = nullptr, int numEv = 0) {
        while (n > 0) {
            const int c = std::min(n, 4096);
            s.process(l.data(), r.data(), c, host, ev, numEv);
            out.insert(out.end(), l.begin(), l.begin() + c);
            host = nullptr;  // the host info and the events belong to the first call only
            ev = nullptr;
            numEv = 0;
            n -= c;
        }
    }
    int held() const {
        int c = 0;
        for (int i = 0; i < s.voicePoolSize(); ++i) {
            const VoiceInfo v = s.voiceInfo(i);
            c += (v.active && v.gate && !v.fading) ? 1 : 0;
        }
        return c;
    }
    // The first held voice.
    VoiceInfo heldVoice() const {
        for (int i = 0; i < s.voicePoolSize(); ++i) {
            const VoiceInfo v = s.voiceInfo(i);
            if (v.active && v.gate && !v.fading) return v;
        }
        return {};
    }
};

// Frequency from positive-going zero crossings with linear interpolation.
double estimateFreq(const std::vector<float>& x, size_t from, size_t to, double sr) {
    double first = -1, last = -1;
    int count = 0;
    for (size_t i = from + 1; i < to; ++i) {
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            const double t = static_cast<double>(i - 1) + static_cast<double>(-x[i - 1]) / static_cast<double>(x[i] - x[i - 1]);
            if (count == 0) first = t;
            last = t;
            ++count;
        }
    }
    return count > 1 ? (count - 1) * sr / (last - first) : 0.0;
}

double midiToHz(double note, double a4 = 440.0) { return a4 * std::pow(2.0, (note - 69.0) / 12.0); }
bool close(double a, double b, double rel) { return std::fabs(a - b) <= rel * std::fabs(b); }
bool allFinite(const std::vector<float>& v) {
    for (float x : v)
        if (!(x - x == 0.0f)) return false;
    return true;
}

// ---------------------------------------------------------------- scripts

struct Cmd {
    enum K { Off, On, AllOff, Bend, Mode, Glide, BendRange, Tuning, Poly } k;
    int pos;
    int note;
    float v;
};
bool isSetting(Cmd::K k) { return k == Cmd::Mode || k == Cmd::Glide || k == Cmd::BendRange || k == Cmd::Tuning || k == Cmd::Poly; }

void sortScript(std::vector<Cmd>& c) {
    // Settings before MIDI events at the same position (events API and immediate API then agree).
    std::stable_sort(c.begin(), c.end(), [](const Cmd& a, const Cmd& b) {
        if (a.pos != b.pos) return a.pos < b.pos;
        return isSetting(a.k) && !isSetting(b.k);
    });
}

void applySetting(Synth& s, const Cmd& c) {
    switch (c.k) {
        case Cmd::Mode: s.setVoiceMode(static_cast<VoiceMode>(c.note)); break;
        case Cmd::Glide: s.setGlideTime(c.v); break;
        case Cmd::BendRange: s.setPitchBendRange(c.v); break;
        case Cmd::Tuning: s.setTuning(c.v); break;
        case Cmd::Poly: s.setPolyphony(c.note); break;
        default: break;
    }
}

MidiEvent toEvent(const Cmd& c, int offset) {
    MidiEvent e;
    e.offset = offset;
    e.note = c.note;
    e.value = c.v;
    e.type = c.k == Cmd::On ? MidiEvent::Type::NoteOn
             : c.k == Cmd::Off ? MidiEvent::Type::NoteOff
             : c.k == Cmd::AllOff ? MidiEvent::Type::AllNotesOff
                                  : MidiEvent::Type::PitchBend;
    if (c.k == Cmd::On && c.v <= 0.0f) e.type = MidiEvent::Type::NoteOff;
    return e;
}

// Renders a script. useEvents: MIDI-like commands go through process(..., events) with sample offsets; otherwise through
// the immediate API, with the call split at the command. Settings always split the call (they apply per call).
std::vector<float> renderScript(const PatchDef& def, EvalMode mode, const std::vector<Cmd>& cmds, int total,
                                const std::vector<int>& sizes, bool useEvents, bool useHost, double sr = kSr) {
    Synth s;
    s.prepare(sr);
    s.setPatch(compilePatch(def).patch);
    s.setEvalMode(mode);
    std::vector<float> out, l(2048), r(2048);
    size_t next = 0, si = 0;
    int pos = 0;
    const double step = 133.0 / 60.0 / sr;
    while (pos < total) {
        // Commands at this position that must be applied between calls.
        while (next < cmds.size() && cmds[next].pos <= pos && (isSetting(cmds[next].k) || !useEvents)) {
            const Cmd& c = cmds[next++];
            if (isSetting(c.k)) applySetting(s, c);
            else if (c.k == Cmd::On && c.v > 0.0f) s.noteOn(c.note, c.v);
            else if (c.k == Cmd::Off || c.k == Cmd::On) s.noteOff(c.note);
            else if (c.k == Cmd::AllOff) s.allNotesOff();
            else s.pitchBend(c.v);
        }
        int n = std::min({sizes[si++ % sizes.size()], total - pos, 2048});
        // Split at the next setting (and at the next MIDI command when using the immediate API).
        for (size_t j = next; j < cmds.size(); ++j) {
            if (cmds[j].pos >= pos + n) break;
            if (isSetting(cmds[j].k) || !useEvents) {
                n = std::max(1, cmds[j].pos - pos);
                break;
            }
        }
        std::vector<MidiEvent> ev;
        if (useEvents) {
            size_t j = next;
            while (j < cmds.size() && cmds[j].pos < pos + n && !isSetting(cmds[j].k)) {
                ev.push_back(toEvent(cmds[j], cmds[j].pos - pos));
                ++j;
            }
            // A setting inside the block was handled by the split above, so every event up to here belongs to it.
            next = j;
        }
        HostInfo h;
        h.tempoKnown = h.positionKnown = h.playing = true;
        h.bpm = 133.0;
        h.beatPosition = step * static_cast<double>(pos);
        h.beatsPerBar = 3.0;
        s.process(l.data(), r.data(), n, useHost ? &h : nullptr, ev.data(), static_cast<int>(ev.size()));
        for (int i = 0; i < n; ++i) {
            out.push_back(l[uz(i)]);
            out.push_back(r[uz(i)]);
        }
        pos += n;
    }
    return out;
}

struct Lcg {
    uint32_t s;
    explicit Lcg(uint32_t seed) : s(seed) {}
    uint32_t next() { return s = s * 1664525u + 1013904223u; }
    int below(int n) { return static_cast<int>((next() >> 8) % static_cast<uint32_t>(n)); }
    float unit() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
};

// A random but reproducible script touching every feature. wild: extreme values (huge, negative, NaN) on purpose.
std::vector<Cmd> randomScript(uint32_t seed, int total, bool wild) {
    Lcg g(seed);
    std::vector<Cmd> c;
    c.push_back({Cmd::Mode, 0, g.below(3), 0.0f});
    const int count = 30 + g.below(40);
    for (int i = 0; i < count; ++i) {
        const int pos = g.below(total);
        const int k = g.below(100);
        const float nan = std::nanf("");
        if (k < 30) c.push_back({Cmd::On, pos, 24 + g.below(70), wild && g.below(8) == 0 ? (g.below(2) ? nan : 5.0f) : 0.2f + 0.8f * g.unit()});
        else if (k < 50) c.push_back({Cmd::Off, pos, 24 + g.below(70), 0.0f});
        else if (k < 62) c.push_back({Cmd::Bend, pos, 0, wild && g.below(6) == 0 ? (g.below(2) ? nan : 1e30f) : 2.0f * g.unit() - 1.0f});
        else if (k < 68) c.push_back({Cmd::Mode, pos, g.below(3), 0.0f});
        else if (k < 73) c.push_back({Cmd::Glide, pos, 0, wild && g.below(4) == 0 ? (g.below(2) ? nan : -5.0f) : 0.12f * g.unit()});
        else if (k < 78) c.push_back({Cmd::BendRange, pos, 0, wild && g.below(4) == 0 ? 1e9f : 24.0f * g.unit()});
        else if (k < 82) c.push_back({Cmd::Tuning, pos, 0, wild && g.below(4) == 0 ? 0.0f : 415.0f + 50.0f * g.unit()});
        else if (k < 90) c.push_back({Cmd::Poly, pos, wild ? g.below(200) - 20 : 1 + g.below(10), 0.0f});
        else c.push_back({Cmd::AllOff, pos, 0, 0.0f});
    }
    sortScript(c);
    return c;
}

std::vector<std::vector<int>> splitConfigs() {
    std::vector<int> random;
    Lcg g(12345);
    for (int i = 0; i < 400; ++i) random.push_back(1 + g.below(700));
    return {{1}, {7}, {32}, {33}, {129}, {500}, {2048}, random};
}

// ---------------------------------------------------------------- tests

// 1. The same script gives the same bits for any split into process() calls, with all features, in both executors.
void testBlockSizeIndependence() {
    std::vector<PatchDef> patches = {bassPatch(), padPatch(), statefulProbe(), beatProbe()};
    const int total = 40000;
    const auto configs = splitConfigs();
    for (const PatchDef& def : patches)
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            const auto script = randomScript(seed * 977 + static_cast<uint32_t>(def.slots.size()), total, false);
            const bool host = def.name == "beat" || seed == 2;
            const auto base = renderScript(def, EvalMode::Block, script, total, {128}, true, host);
            double energy = 0;
            for (float x : base) energy += static_cast<double>(x) * x;
            CHECK(energy > 0.1);
            CHECK(allFinite(base));
            for (const auto& cfg : configs) {
                const auto got = renderScript(def, EvalMode::Block, script, total, cfg, true, host);
                const bool same = got == base;
                if (!same) {
                    size_t i = 0;
                    while (i < base.size() && got[i] == base[i]) ++i;
                    std::printf("  block-size dependence: patch %s seed %u size %d, first difference at sample %zu\n", def.name.c_str(), seed, cfg[0], i / 2);
                }
                CHECK(same);
            }
            // Events with offsets equal the immediate API split at the same positions.
            CHECK(renderScript(def, EvalMode::Block, script, total, {128}, false, host) == base);
            // Both executors are bit-identical.
            CHECK(renderScript(def, EvalMode::PerSample, script, total, {128}, true, host) == base);
        }
}

// 2. Output is always finite, also with extreme and NaN settings and events, and at other sample rates.
void testAlwaysFinite() {
    std::vector<PatchDef> patches = referencePatches();
    patches.push_back(statefulProbe());
    patches.push_back(probePatch("3.0e38 * sin1(ph)"));
    int run = 0;
    for (const PatchDef& def : patches)
        for (uint32_t seed = 100; seed < 108; ++seed) {
            const double sr = seed % 3 == 0 ? 44100.0 : (seed % 3 == 1 ? 96000.0 : 48000.0);
            const auto script = randomScript(seed + 31 * static_cast<uint32_t>(run++), 30000, true);
            const auto out = renderScript(def, EvalMode::Block, script, 30000, {97}, true, true, sr);
            CHECK(allFinite(out));
            float peak = 0.0f;
            for (float x : out) peak = std::max(peak, std::fabs(x));
            CHECK(peak <= 1.0f);
        }
}

// 3. No allocation on the audio path: note storms, steals, mode changes, setting changes, host info.
void testNoAllocation() {
    for (const PatchDef& def : {padPatch(), statefulProbe(), bassPatch()}) {
        Synth s;
        s.prepare(kSr);
        s.setPatch(compilePatch(def).patch);
        std::vector<float> l(256), r(256);
        s.setPolyphony(4);
        std::vector<MidiEvent> ev;
        Lcg g(5);
        for (int i = 0; i < 60; ++i) {
            MidiEvent e;
            e.offset = g.below(256);
            e.type = i % 7 == 6 ? MidiEvent::Type::PitchBend : (i % 3 == 2 ? MidiEvent::Type::NoteOff : MidiEvent::Type::NoteOn);
            e.note = 30 + g.below(60);
            e.value = e.type == MidiEvent::Type::PitchBend ? 2.0f * g.unit() - 1.0f : 0.5f;
            ev.push_back(e);
        }
        std::stable_sort(ev.begin(), ev.end(), [](const MidiEvent& a, const MidiEvent& b) { return a.offset < b.offset; });
        gAllocations = 0;
        gCountAllocations = true;
        for (int b = 0; b < 60; ++b) {
            s.setVoiceMode(static_cast<VoiceMode>(b % 3));
            s.setGlideTime(0.01f * static_cast<float>(b % 5));
            s.setPitchBendRange(static_cast<float>(b % 25));
            s.setTuning(430.0f + static_cast<float>(b % 20));
            s.setPolyphony(1 + (b * 7) % 32);
            HostInfo h;
            h.tempoKnown = h.positionKnown = true;
            h.playing = b % 4 != 0;
            h.bpm = 90.0 + b;
            h.beatPosition = b * 0.37;
            h.beatsPerBar = 3 + b % 3;
            s.process(l.data(), r.data(), 256, &h, ev.data(), static_cast<int>(ev.size()));
            s.noteOn(40 + b % 30, 0.7f);
            s.noteOff(41 + b % 30);
            s.pitchBend(0.5f);
            if (b % 20 == 19) s.allNotesOff();
        }
        gCountAllocations = false;
        CHECK(gAllocations.load() == 0);
    }
}

// 4. A steal fades exactly 2 ms (96 samples at 48 kHz), starting at the event's sample, whatever the block size.
void testStealFade() {
    for (int split : {1, 5, 96, 1000, 2048}) {
        Rig rig(probePatch());
        rig.s.setPolyphony(2);
        MidiEvent on[2] = {{0, MidiEvent::Type::NoteOn, 60, 1.0f}, {5, MidiEvent::Type::NoteOn, 64, 1.0f}};
        rig.run(1000, nullptr, on, 2);  // two voices: the limit
        CHECK(rig.s.activeVoices() == 2);
        MidiEvent third{0, MidiEvent::Type::NoteOn, 67, 1.0f};  // steals the oldest at its first sample
        rig.run(1, nullptr, &third, 1);
        int done = 1;
        while (done < 95) {  // 95 samples after the start: the stolen voice is still fading
            const int n = std::min(split, 95 - done);
            rig.run(n);
            done += n;
        }
        CHECK(rig.s.activeVoices() == 3);
        rig.run(1);  // sample 96: faded out, exactly 2 ms
        CHECK(rig.s.activeVoices() == 2);
    }
}

// 5. Lowering the polyphony at runtime fades out the oldest voices.
void testPolyphonyChange() {
    Rig rig(probePatch());
    rig.s.setPolyphony(16);
    for (int i = 0; i < 8; ++i) rig.s.noteOn(50 + i, 0.8f);
    rig.run(256);
    CHECK(rig.held() == 8);
    rig.s.setPolyphony(3);
    rig.run(1);
    CHECK(rig.held() == 3);
    rig.run(200);
    CHECK(rig.s.activeVoices() == 3);
    // The newest three survive.
    int notes = 0;
    for (int i = 0; i < rig.s.voicePoolSize(); ++i) {
        const VoiceInfo v = rig.s.voiceInfo(i);
        if (v.active) notes += v.note >= 55 ? 1 : 0;
    }
    CHECK(notes == 3);
    rig.s.setPolyphony(1000);  // clamped, no crash
    rig.s.setPolyphony(-4);
    rig.run(10);
    CHECK(rig.held() == 1);

    // 32 and 1 with a chord (7.5-7.7): 32 takes all 32 of 40 keys, 1 keeps only the newest.
    for (const int voices : {32, 1}) {
        Rig c(probePatch());
        c.s.setPolyphony(voices);
        for (int i = 0; i < 40; ++i) c.s.noteOn(40 + i, 0.8f);
        c.run(200);  // the yielding voices fade within 96 samples
        CHECK(c.held() == voices && c.s.activeVoices() == voices);
        int newest = 0;
        for (int i = 0; i < c.s.voicePoolSize(); ++i) {
            const VoiceInfo v = c.s.voiceInfo(i);
            if (v.active) newest += v.note >= 80 - voices ? 1 : 0;
        }
        CHECK(newest == voices);
    }
}

// The pool of the product holds 64 voices: 32 sounding plus up to 32 fading (SPEC formula language 1.0, delay memory; E10).
// More note-ons than that in one block cut the oldest fading voices; the 32 newest notes are the ones that stay.
void testVoicePool() {
    Rig rig(probePatch());
    CHECK(rig.s.voicePoolSize() == 64);
    rig.s.setPolyphony(32);
    std::vector<MidiEvent> ev(96);
    for (int i = 0; i < 96; ++i) {
        ev[static_cast<size_t>(i)].type = MidiEvent::Type::NoteOn;
        ev[static_cast<size_t>(i)].note = 20 + i;
        ev[static_cast<size_t>(i)].value = 0.8f;
    }
    rig.run(64, nullptr, ev.data(), 96);
    CHECK(rig.held() == 32 && rig.s.activeVoices() == 64);
    for (float x : rig.out) CHECK(std::isfinite(x));
    rig.run(64);
    CHECK(rig.s.activeVoices() == 32);  // the 2 ms fades are over
    int newest = 0;
    for (int i = 0; i < rig.s.voicePoolSize(); ++i) {
        const VoiceInfo v = rig.s.voiceInfo(i);
        if (v.active) newest += v.note >= 20 + 96 - 32 ? 1 : 0;
    }
    CHECK(newest == 32);

    // A larger pool (measurements only) still plays up to the engine limit; a small one never drops a new note.
    Synth big(kMaxVoicePool), small(8);
    for (Synth* s : {&big, &small}) {
        s->prepare(kSr);
        s->setPatch(compilePatch(probePatch()).patch);
        s->setCostLimit(false);
        s->setPolyphony(128);
        for (int i = 0; i < 100; ++i) s->noteOn(20 + i, 0.8f);
    }
    std::vector<float> l(256), r(256);
    big.process(l.data(), r.data(), 256);
    small.process(l.data(), r.data(), 256);
    CHECK(big.activeVoices() == 100);
    CHECK(small.activeVoices() == 8);
    bool lastThere = false;
    for (int i = 0; i < small.voicePoolSize(); ++i) lastThere = lastThere || (small.voiceInfo(i).active && small.voiceInfo(i).note == 119);
    CHECK(lastThere);
}

// A released voice ends after the same silent time at every sample rate (E11), so a sound whose Amp closes between its
// steps keeps its tail at 96 kHz too.
void testReleaseEndAtEveryRate() {
    PatchDef p = probePatch();
    p.slots.push_back({Role::Amp, "clamp((0.02 - t) * 1000, 0, 1)", -1});
    const auto endSeconds = [&](double sr) {
        Rig rig(p, sr);
        rig.s.noteOn(60, 1.0f);
        rig.s.noteOff(60);
        int n = 0;
        while (rig.s.activeVoices() > 0 && n < 100000) {
            rig.run(1);
            ++n;
        }
        return n / sr;
    };
    const double base = endSeconds(48000.0);
    CHECK(base > 0.02 && base < 0.03);
    // At 96 and 192 kHz the control ticks fall on the same times as at 48 kHz, so the end does too. In the 44.1 family they
    // do not quite, and the end may move by up to one control period.
    for (const double sr : {96000.0, 192000.0}) CHECK(std::fabs(endSeconds(sr) - base) < 1.0e-4);
    for (const double sr : {44100.0, 88200.0}) CHECK(std::fabs(endSeconds(sr) - base) < 7.0e-4);
}

// 6. Mono: note stack with last-note priority, retrigger, return to a held note.
void testMono() {
    Rig rig(probePatch());
    rig.s.setVoiceMode(VoiceMode::Mono);
    rig.s.noteOn(60, 0.5f);
    rig.run(2400);
    CHECK(rig.held() == 1 && rig.heldVoice().note == 60 && rig.heldVoice().tSamples == 2400);
    rig.s.noteOn(64, 0.6f);  // retrigger: new voice, t starts at 0, old voice fades
    rig.run(100);
    CHECK(rig.held() == 1 && rig.heldVoice().note == 64 && rig.heldVoice().tSamples == 100);
    CHECK(rig.s.activeVoices() == 1);  // the old one was faded out within 96 samples
    rig.run(1000);
    rig.s.noteOn(67, 0.7f);
    rig.run(1000);
    CHECK(rig.heldVoice().note == 67 && std::fabs(rig.heldVoice().velocity - 0.7f) < 1e-6f);
    rig.s.noteOff(64);  // not the sounding note: only leaves the stack
    rig.run(100);
    CHECK(rig.held() == 1 && rig.heldVoice().note == 67 && rig.heldVoice().tSamples == 1100);
    rig.s.noteOff(67);  // back to 60 (64 is gone), retriggered with its own velocity
    rig.run(50);
    CHECK(rig.held() == 1 && rig.heldVoice().note == 60 && rig.heldVoice().tSamples == 50 && std::fabs(rig.heldVoice().velocity - 0.5f) < 1e-6f);
    rig.s.noteOn(60, 0.9f);  // same key again: moves to the top, retriggers
    rig.run(10);
    CHECK(rig.held() == 1 && rig.heldVoice().tSamples == 10);
    rig.s.noteOff(60);  // last key: the voice is released
    rig.run(10);
    CHECK(rig.held() == 0);
    // Pitch: the retriggered note sounds at its own frequency.
    Rig f(probePatch());
    f.s.setVoiceMode(VoiceMode::Mono);
    f.s.noteOn(57, 1.0f);
    f.run(4800);
    f.s.noteOn(69, 1.0f);
    f.run(200);
    const size_t at = f.out.size();
    f.run(9600);
    CHECK(close(estimateFreq(f.out, at, f.out.size(), kSr), 440.0, 0.01));
    f.s.noteOff(69);  // back to 57
    f.run(200);
    const size_t at2 = f.out.size();
    f.run(9600);
    CHECK(close(estimateFreq(f.out, at2, f.out.size(), kSr), 220.0, 0.01));
    // All notes off clears the stack.
    f.s.allNotesOff();
    f.run(300);
    CHECK(f.s.activeVoices() == 0);
}

// 7. Legato: no retrigger, gate stays 1, t keeps running, stateful operators keep their state, glide in semitones.
void testLegato() {
    Rig rig(statefulProbe());
    rig.s.setVoiceMode(VoiceMode::Legato);
    rig.s.setGlideTime(0.1f);
    rig.s.noteOn(60, 0.5f);
    rig.run(4800);
    VoiceInfo v = rig.heldVoice();
    CHECK(v.note == 60 && v.tSamples == 4800 && v.semis == 60.0f);
    const size_t at = rig.out.size();
    rig.s.noteOn(72, 0.9f);  // overlapping key: legato transition
    rig.run(1);
    v = rig.heldVoice();
    CHECK(rig.held() == 1 && rig.s.activeVoices() == 1);
    CHECK(v.gate && v.tSamples == 4801 && v.tOffSamples == 0 && v.note == 72 && std::fabs(v.velocity - 0.5f) < 1e-6f);  // vel stays that of the first note
    rig.run(2399);  // 50 ms: halfway (constant time, linear in semitones)
    v = rig.heldVoice();
    CHECK(std::fabs(v.semis - 66.0f) < 0.01f);
    rig.run(2400);  // 100 ms: arrived
    v = rig.heldVoice();
    CHECK(v.semis == 72.0f && v.tSamples == 4800 + 4800);
    // The amplitude ramp (integ state) never restarted: no dip in the 20 ms after the transition.
    float before = 0.0f, after = 0.0f;
    for (size_t i = at - 960; i < at; ++i) before = std::max(before, std::fabs(rig.out[i]));
    for (size_t i = at; i < at + 960; ++i) after = std::max(after, std::fabs(rig.out[i]));
    CHECK(before > 0.01f && after > 0.5f * before);
    // Same with Mono: the retrigger restarts t and the ramp, so the first 5 ms are much quieter.
    Rig mono(statefulProbe());
    mono.s.setVoiceMode(VoiceMode::Mono);
    mono.s.noteOn(60, 0.5f);
    mono.run(4800);
    const size_t m0 = mono.out.size();
    mono.s.noteOn(72, 0.5f);
    mono.run(240);
    float monoPeak = 0.0f;
    for (size_t i = m0 + 100; i < m0 + 240; ++i) monoPeak = std::max(monoPeak, std::fabs(mono.out[i]));
    float legPeak = 0.0f;
    for (size_t i = at + 100; i < at + 240; ++i) legPeak = std::max(legPeak, std::fabs(rig.out[i]));
    CHECK(legPeak > 3.0f * monoPeak);

    // Release the top key while another is held: glide back, still no retrigger.
    rig.s.noteOn(67, 0.4f);
    rig.run(10);
    rig.s.noteOff(67);
    rig.run(1);
    v = rig.heldVoice();
    CHECK(rig.held() == 1 && v.note == 72 && v.gate && v.tSamples > 9600);
    rig.s.noteOff(72);
    rig.run(1);
    v = rig.heldVoice();
    CHECK(v.note == 60 || rig.held() == 1);  // 60 is still on the stack
    rig.s.noteOff(60);  // the last key: gate falls
    rig.run(100);
    CHECK(rig.held() == 0 && rig.s.activeVoices() == 1);
    // A new note while the released voice still rings starts a new voice (nothing to glide from).
    rig.s.noteOn(64, 1.0f);
    rig.run(10);
    CHECK(rig.held() == 1 && rig.heldVoice().tSamples == 10 && rig.heldVoice().semis == 64.0f);

    // Frequency check: no glide jumps at once, with glide it arrives at the new pitch.
    for (float glide : {0.0f, 0.05f}) {
        Rig f(probePatch());
        f.s.setVoiceMode(VoiceMode::Legato);
        f.s.setGlideTime(glide);
        f.s.noteOn(57, 1.0f);
        f.run(4800);
        f.s.noteOn(69, 1.0f);
        f.run(4800);
        const size_t a = f.out.size();
        f.run(9600);
        CHECK(close(estimateFreq(f.out, a, f.out.size(), kSr), 440.0, 0.01));
    }
    // vel stays that of the first note, so a vel-dependent amplitude does not step at the transition.
    Rig vr(probePatch("sin1(ph) * vel"));
    vr.s.setVoiceMode(VoiceMode::Legato);
    vr.s.noteOn(69, 0.8f);
    vr.run(4800);
    const size_t v0 = vr.out.size();
    vr.s.noteOn(69 + 12, 0.1f);
    vr.run(4800);
    float pk0 = 0.0f, pk1 = 0.0f;
    for (size_t i = v0 - 960; i < v0; ++i) pk0 = std::max(pk0, std::fabs(vr.out[i]));
    for (size_t i = v0; i < v0 + 960; ++i) pk1 = std::max(pk1, std::fabs(vr.out[i]));
    CHECK(vr.heldVoice().velocity == 0.8f && pk1 > 0.8f * pk0);
    // Poly mode ignores the glide time.
    Rig poly(probePatch());
    poly.s.setGlideTime(1.0f);
    poly.s.noteOn(69, 1.0f);
    poly.run(2400);
    CHECK(poly.heldVoice().semis == 69.0f);
}

// 8. Pitch bend: range setting, smoothing, effect on freq (and the sound).
void testPitchBend() {
    // Default range +-2: full bend up = +2 semitones.
    Rig rig(probePatch());
    rig.s.noteOn(69, 1.0f);
    rig.run(4800);
    const size_t a = rig.out.size();
    rig.run(9600);
    CHECK(close(estimateFreq(rig.out, a, rig.out.size(), kSr), 440.0, 0.005));
    rig.s.pitchBend(1.0f);
    rig.run(1);
    CHECK(rig.s.pitchBendSemitones() > 0.0f && rig.s.pitchBendSemitones() < 0.05f);  // smoothed: no jump
    rig.run(240);                                                                       // 5 ms: about 63 %
    CHECK(rig.s.pitchBendSemitones() > 1.0f && rig.s.pitchBendSemitones() < 1.5f);
    rig.run(24000);
    CHECK(rig.s.pitchBendSemitones() == 2.0f);  // settles exactly
    const size_t b = rig.out.size();
    rig.run(9600);
    CHECK(close(estimateFreq(rig.out, b, rig.out.size(), kSr), midiToHz(71), 0.005));
    // Range 24: bend -0.5 = one octave down, +1 = two octaves up.
    rig.s.setPitchBendRange(24.0f);
    rig.s.pitchBend(-0.5f);
    rig.run(48000);
    const size_t c = rig.out.size();
    rig.run(9600);
    CHECK(close(estimateFreq(rig.out, c, rig.out.size(), kSr), 220.0, 0.005));
    rig.s.pitchBend(1.0f);
    rig.run(48000);
    const size_t d = rig.out.size();
    rig.run(9600);
    CHECK(close(estimateFreq(rig.out, d, rig.out.size(), kSr), 1760.0, 0.005));
    // Range 0 = no effect. Out of range values are clamped.
    rig.s.setPitchBendRange(0.0f);
    rig.run(48000);
    CHECK(rig.s.pitchBendSemitones() == 0.0f);
    rig.s.setPitchBendRange(100.0f);
    rig.s.pitchBend(5.0f);
    rig.run(96000);
    CHECK(rig.s.pitchBendSemitones() == 24.0f);

    // The freq input includes the bend: freq * t as the phase of a sine is exact for a constant bend.
    Rig f(probePatch("0.5 * sin1(freq * t)"));
    f.s.setPitchBendRange(12.0f);
    f.s.pitchBend(1.0f);
    f.run(48000);  // let the bend settle before the note
    f.s.noteOn(69, 1.0f);
    f.run(100);
    const size_t e = f.out.size();
    f.run(9600);
    CHECK(close(estimateFreq(f.out, e, f.out.size(), kSr), 880.0, 0.01));
}

// 9. Tuning A4: freq, mtof and ftom follow the setting; default 440; clamped; both executors equal.
void testTuning() {
    for (EvalMode mode : {EvalMode::Block, EvalMode::PerSample}) {
        for (float a4 : {440.0f, 432.0f, 415.0f, 466.0f}) {
            Rig f(probePatch("0.5 * sin1(freq * t)"), kSr, mode);
            f.s.setTuning(a4);
            f.s.noteOn(69, 1.0f);
            f.run(200);
            const size_t at = f.out.size();
            f.run(9600);
            CHECK(close(estimateFreq(f.out, at, f.out.size(), kSr), a4, 0.01));
            Rig m(probePatch("0.5 * sin1(mtof(note) * t)"), kSr, mode);  // mtof reads the same setting
            m.s.setTuning(a4);
            m.s.noteOn(81, 1.0f);
            m.run(200);
            const size_t at2 = m.out.size();
            m.run(9600);
            CHECK(close(estimateFreq(m.out, at2, m.out.size(), kSr), 2.0 * a4, 0.01));
        }
    }
    // The tuning applies to ordinary notes too (phase of an Osc without pitch source).
    Rig p(probePatch());
    p.s.setTuning(432.0f);
    p.s.noteOn(69, 1.0f);
    p.run(200);
    const size_t at = p.out.size();
    p.run(9600);
    CHECK(close(estimateFreq(p.out, at, p.out.size(), kSr), 432.0, 0.005));
    // Direct executor check: mtof and ftom with ExecContext::a4, never constant-folded.
    CompileResult c = compileFormula("mtof(69) + ftom(432) * 0");
    CHECK(c.ok && c.program.code.size() >= 2);
    float in[kNumInputs][kMaxBlock] = {};
    ExecContext ctx;
    std::vector<float> scratch(kMaxTemps * kMaxBlock);
    ctx.scratch = scratch.data();
    for (int i = 0; i < kNumInputs; ++i) ctx.inputs[i] = in[i];
    float a[kMaxBlock], b[kMaxBlock];
    ctx.a4 = 432.0f;
    execute(c.program, ctx, 4, a, EvalMode::Block, MathKind::Sqn);
    execute(c.program, ctx, 4, b, EvalMode::PerSample, MathKind::Sqn);
    CHECK(std::memcmp(a, b, sizeof(float) * 4) == 0 && std::fabs(a[0] - 432.0f) < 0.01f);
    CompileResult g = compileFormula("ftom(432)");
    execute(g.program, ctx, 1, a, EvalMode::Block, MathKind::Sqn);
    CHECK(std::fabs(a[0] - 69.0f) < 1e-3f);
    ctx.a4 = 440.0f;
    execute(g.program, ctx, 1, a, EvalMode::Block, MathKind::Sqn);
    CHECK(std::fabs(a[0] - (69.0f + 12.0f * std::log2(432.0f / 440.0f))) < 1e-3f);
    // Out of range tuning is clamped (400..480), NaN ignored.
    Rig q(probePatch());
    q.s.setTuning(1000.0f);
    q.s.noteOn(69, 1.0f);
    q.run(200);
    const size_t at3 = q.out.size();
    q.run(9600);
    CHECK(close(estimateFreq(q.out, at3, q.out.size(), kSr), 480.0, 0.01));
    q.s.setTuning(std::nanf(""));
    q.run(9600);
    CHECK(allFinite(q.out));
}

// 10b. holdBeat (the standalone app's stopped transport): beat stands still for any block size; without it the counter runs on.
void testHoldBeat() {
    for (int block : {1, 7, 64, 512, 4096}) {
        Rig rig(beatProbe());
        HostInfo run;
        run.tempoKnown = true;
        run.bpm = 120.0;
        run.playing = true;
        rig.run(48000, &run);
        const double at = rig.s.beatPosition();
        CHECK(std::fabs(at - 2.0) < 1e-9);
        HostInfo held = run;
        held.playing = false;
        held.holdBeat = true;
        for (int i = 0; i < 20000 / block + 1; ++i) rig.run(block, &held);
        CHECK(rig.s.beatPosition() == at);
        run.positionKnown = true;  // a start: back to 0, running again
        run.beatPosition = 0.0;
        rig.run(block, &run);
        CHECK(rig.s.beatPosition() < 0.2);  // 4096 samples = 0.17 beats
        run.positionKnown = false;
        rig.run(48000 - block, &run);
        CHECK(std::fabs(rig.s.beatPosition() - 2.0) < 1e-6);
    }
    // the output holds its beat-dependent value while held, and the sound is finite
    Rig q(beatProbe());
    q.s.noteOn(60, 1.0f);
    HostInfo held;
    held.tempoKnown = true;
    held.holdBeat = true;
    q.run(4000, &held);  // one call (the rig hands the host info to the first call only)
    CHECK(allFinite(q.out));
    CHECK(q.s.beatPosition() == 0.0);
}

// 10. Beat counter: internal at 120 BPM, runs on at the last tempo when stopped, snaps to the host when playing.
void testBeatCounter() {
    Rig rig(beatProbe());
    CHECK(rig.s.beatPosition() == 0.0);
    rig.run(48000);  // no host at all: 120 BPM = 2 beats per second
    CHECK(std::fabs(rig.s.beatPosition() - 2.0) < 1e-9);

    HostInfo h;
    h.tempoKnown = true;
    h.bpm = 90.0;
    h.playing = false;  // stopped: the counter keeps running at the host tempo, not at the host position
    h.positionKnown = true;
    h.beatPosition = 500.0;
    rig.run(48000, &h);
    CHECK(std::fabs(rig.s.beatPosition() - 3.5) < 1e-9);
    HostInfo unknown;  // no tempo known: the last known tempo (90) stays
    rig.run(48000, &unknown);
    CHECK(std::fabs(rig.s.beatPosition() - 5.0) < 1e-9);

    h.playing = true;  // starts: snap to the host position
    h.beatPosition = 100.0;
    rig.run(24000, &h);
    CHECK(std::fabs(rig.s.beatPosition() - 100.75) < 1e-9);
    // While playing and consistent with the counter, nothing snaps (jitter below a millionth of a beat is ignored).
    h.beatPosition = 100.75 + 1e-9;
    rig.run(48000, &h);
    CHECK(std::fabs(rig.s.beatPosition() - (100.75 + 1.5)) < 1e-6);
    // A jump (loop, locate) snaps again.
    h.beatPosition = 8.0;
    rig.run(1000, &h);
    CHECK(std::fabs(rig.s.beatPosition() - (8.0 + 1000.0 * 90.0 / 60.0 / kSr)) < 1e-9);
    // A tempo change applies from the next call, the position continues.
    const double before = rig.s.beatPosition();
    h.bpm = 180.0;
    h.beatPosition = before;
    rig.run(48000, &h);
    CHECK(std::fabs(rig.s.beatPosition() - (before + 3.0)) < 1e-9);
    // Stopped again: continues from here at 180.
    h.playing = false;
    rig.run(48000, &h);
    CHECK(std::fabs(rig.s.beatPosition() - (before + 6.0)) < 1e-9);
    // Garbage host values are ignored.
    HostInfo bad;
    bad.tempoKnown = bad.positionKnown = bad.playing = true;
    bad.bpm = std::nan("");
    bad.beatPosition = std::numeric_limits<double>::infinity();
    bad.beatsPerBar = -3.0;
    const double p = rig.s.beatPosition();
    rig.run(1000, &bad);
    CHECK(std::fabs(rig.s.beatPosition() - (p + 1000.0 * 180.0 / 60.0 / kSr)) < 1e-9);
    CHECK(allFinite(rig.out));
    // Time signature: the output depends on `bar`, which wraps at the numerator.
    HostInfo three, four;
    three.beatsPerBar = 3.0;
    four.beatsPerBar = 4.0;
    Rig r3(beatProbe()), r4(beatProbe());
    r3.s.noteOn(60, 1.0f);
    r4.s.noteOn(60, 1.0f);
    r3.run(48000 * 2, &three);
    r4.run(48000 * 2, &four);
    CHECK(r3.out != r4.out);
    Rig r4b(beatProbe());
    r4b.s.noteOn(60, 1.0f);
    r4b.run(48000 * 2);  // default is 4/4
    CHECK(r4b.out == r4.out);
    // The same offline: a stopped host counter starts at 0 for every instance (bounce = playback).
    HostInfo stopped;
    stopped.tempoKnown = true;
    stopped.bpm = 120.0;
    Rig s1(beatProbe()), s2(beatProbe());
    s1.s.noteOn(60, 1.0f);
    s2.s.noteOn(60, 1.0f);
    s1.run(5000, &stopped);
    for (int i = 0; i < 5; ++i) s2.run(1000, &stopped);
    CHECK(s1.out == s2.out);
}

// 11. Events with offsets start notes at the exact sample.
void testSampleAccurateStart() {
    Rig a(probePatch());
    MidiEvent on{777, MidiEvent::Type::NoteOn, 69, 1.0f};
    a.run(2000, nullptr, &on, 1);
    size_t first = 0;
    while (first < a.out.size() && a.out[first] == 0.0f) ++first;
    CHECK(first == 778);  // silent until the offset; the first voice sample is sin1(0) = 0, the next one is not
    // Offsets outside the block are clamped, events at the same offset keep their order.
    Rig b(probePatch());
    MidiEvent two[3] = {{5000, MidiEvent::Type::NoteOn, 60, 1.0f}, {5000, MidiEvent::Type::NoteOff, 60, 0.0f}, {-3, MidiEvent::Type::NoteOn, 62, 1.0f}};
    b.run(100, nullptr, two, 3);  // unsorted on purpose: must not crash or go back in time
    CHECK(allFinite(b.out));
    Rig c(probePatch());
    MidiEvent late{40, MidiEvent::Type::NoteOn, 60, 1.0f};
    c.s.process(c.l.data(), c.r.data(), 0, nullptr, &late, 1);  // empty block: applied at once
    CHECK(c.held() == 1);
    // Velocity 0 as note on is a note off.
    MidiEvent z{0, MidiEvent::Type::NoteOn, 60, 0.0f};
    c.run(10, nullptr, &z, 1);
    c.run(300);
    CHECK(c.s.activeVoices() == 0);
}

// 12. Mode switches while playing.
void testModeSwitch() {
    Rig rig(probePatch());
    rig.s.noteOn(60, 1.0f);
    rig.s.noteOn(64, 1.0f);
    rig.run(500);
    CHECK(rig.held() == 2);
    rig.s.setVoiceMode(VoiceMode::Mono);
    rig.s.noteOn(67, 1.0f);  // Mono does not touch the poly voices held before the switch
    rig.run(500);
    CHECK(rig.held() == 3);
    rig.s.noteOff(60);  // released by its own key
    rig.s.noteOff(64);
    rig.run(300);
    CHECK(rig.held() == 1 && rig.heldVoice().note == 67 && rig.heldVoice().mono);
    rig.s.setVoiceMode(VoiceMode::Poly);  // the mono voice is released by its key like any other
    rig.s.noteOff(67);
    rig.run(300);
    CHECK(rig.s.activeVoices() == 0);
    rig.s.setVoiceMode(VoiceMode::Legato);
    rig.s.noteOn(60, 1.0f);
    rig.s.setVoiceMode(VoiceMode::Mono);  // switching clears the stack: releasing still ends the voice
    rig.s.noteOff(60);
    rig.run(300);
    CHECK(rig.s.activeVoices() == 0);
    // The same key struck again after the switch (two keyboards or two MIDI channels on one note): the key that is let go
    // releases the voice from before the switch too, also when Mono or Legato then fall back to another held key.
    for (const VoiceMode mode : {VoiceMode::Mono, VoiceMode::Legato})
        for (const bool otherKey : {false, true}) {
            rig.s.setVoiceMode(VoiceMode::Poly);
            rig.s.noteOn(64, 1.0f);
            rig.run(100);
            rig.s.setVoiceMode(mode);
            if (otherKey) rig.s.noteOn(70, 1.0f);
            rig.s.noteOn(64, 1.0f);
            rig.run(100);
            rig.s.noteOff(64);
            rig.run(300);
            CHECK(rig.held() == (otherKey ? 1 : 0));
            if (otherKey) rig.s.noteOff(70);
            rig.run(300);
            CHECK(rig.s.activeVoices() == 0);
        }
}

}  // namespace

int main() {
    std::printf("voices: block-size independence\n");
    testBlockSizeIndependence();
    std::printf("voices: always finite\n");
    testAlwaysFinite();
    std::printf("voices: no allocation\n");
    testNoAllocation();
    std::printf("voices: steal fade, polyphony\n");
    testStealFade();
    SQN_COVERS ("P1-7.5–7.7");
    testPolyphonyChange();
    SQN_COVERS_END ();
    testVoicePool();
    testReleaseEndAtEveryRate();
    std::printf("voices: mono, legato, mode switch\n");
    SQN_COVERS ("P1-7.1–7.4, 10.9");
    testMono();
    testLegato();
    testModeSwitch();
    SQN_COVERS_END ();
    std::printf("voices: pitch bend, tuning\n");
    SQN_COVERS ("P1-7.5–7.7");
    testPitchBend();
    SQN_COVERS_END ();
    testTuning();
    std::printf("voices: beat counter, sample-accurate events\n");
    SQN_COVERS ("P2-6.10", "P1-8.5, 8.6");
    testBeatCounter();
    testHoldBeat();
    SQN_COVERS_END ();
    testSampleAccurateStart();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
