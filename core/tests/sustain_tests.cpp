// Tests for package 15 (SPEC 1.1.1): mod wheel `modwheel` (CC 1) and the sustain pedal (CC 64), with CC 120, 121 and 123.
// Same style as voices_tests.cpp: no framework, a check macro, non-zero exit code on failure.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "sqn/engine.h"
#include "sqn/formula.h"
#define SQN_ROWCOVER_NAME "sqn_sustain_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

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
using T = MidiEvent::Type;

constexpr double kSr = 48000.0;

// A voice that ends only when it is quiet: Amp with a release, so a released voice stays active for a while.
PatchDef probe(const char* amp = "gate + (1 - gate) * exp(-t_off * 2)") {
    PatchDef p;
    p.name = "probe";
    p.slots = {{Role::Amp, amp}, {Role::Osc, "0.3 * sin1(ph)", -1}};
    return p;
}

// Reads `modwheel` in every role that may read it.
PatchDef wheelEverywhere() {
    PatchDef p;
    p.name = "wheel";
    p.slots = {
        {Role::Pitch, "2 * modwheel"},
        {Role::Amp, "(gate + (1 - gate) * exp(-t_off * 30)) * (0.4 + 0.6 * modwheel)"},
        {Role::Osc, "0.3 * sin1(ph + 0.1 * modwheel)", 0},
        {Role::Shaper, "tanh(x * (1 + 2 * modwheel))"},
        {Role::Filter, "20 + 30 * modwheel"},
    };
    return p;
}

MidiEvent ev(int offset, T type, int note = 0, float value = 0.0f) {
    MidiEvent e;
    e.offset = offset;
    e.type = type;
    e.note = note;
    e.value = value;
    return e;
}
MidiEvent on(int at, int note, float vel = 0.8f) { return ev(at, T::NoteOn, note, vel); }
MidiEvent off(int at, int note) { return ev(at, T::NoteOff, note); }
MidiEvent pedal(int at, bool down) { return ev(at, T::Sustain, 0, down ? 127.0f : 0.0f); }
MidiEvent wheel(int at, int v) { return ev(at, T::ModWheel, 0, static_cast<float>(v)); }

struct Rig {
    Synth s;
    std::vector<float> l, r;
    explicit Rig(const PatchDef& def, VoiceMode mode = VoiceMode::Poly, double sr = kSr) {
        s.prepare(sr);
        s.setPatch(compilePatch(def).patch);
        s.setVoiceMode(mode);
    }
    // Renders n samples in calls of at most 4096; the events keep their offsets (relative to the start of this run). `l` and `r`
    // hold the n samples of this run afterwards.
    void run(int n, std::vector<MidiEvent> evs = {}) {
        std::vector<float> tl(4096), tr(4096), al, ar;
        int pos = 0;
        size_t next = 0;
        while (pos < n) {
            const int c = std::min(4096, n - pos);
            std::vector<MidiEvent> part;
            while (next < evs.size() && evs[next].offset < pos + c) {
                part.push_back(evs[next++]);
                part.back().offset -= pos;
            }
            s.process(tl.data(), tr.data(), c, nullptr, part.data(), static_cast<int>(part.size()));
            al.insert(al.end(), tl.begin(), tl.begin() + c);
            ar.insert(ar.end(), tr.begin(), tr.begin() + c);
            pos += c;
        }
        if (n == 0) s.process(tl.data(), tr.data(), 0, nullptr, evs.data(), static_cast<int>(evs.size()));
        l = std::move(al);
        r = std::move(ar);
    }
    int count(bool wantGate, bool wantSustained) const {
        int c = 0;
        for (int i = 0; i < s.voicePoolSize(); ++i) {
            const VoiceInfo v = s.voiceInfo(i);
            c += (v.active && !v.fading && v.gate == wantGate && v.sustained == wantSustained) ? 1 : 0;
        }
        return c;
    }
    int held() const { return count(true, false); }
    int pedalHeld() const { return count(true, true); }
    int releasing() const { return count(false, false); }
    VoiceInfo find(int note, bool fading = false) const {
        VoiceInfo best;
        uint64_t bestT = 0;
        for (int i = 0; i < s.voicePoolSize(); ++i) {
            const VoiceInfo v = s.voiceInfo(i);
            if (v.active && v.note == note && v.fading == fading && (!best.active || v.tSamples < bestT)) best = v, bestT = v.tSamples;
        }
        return best;
    }
};

// ---------------------------------------------------------------- pedal in Poly

void testPolyPedal() {
    Rig g(probe());
    g.run(100, {pedal(0, true), on(10, 60), off(50, 60)});
    VoiceInfo v = g.find(60);
    CHECK(g.pedalHeld() == 1 && g.releasing() == 0);
    CHECK(v.gate && v.sustained && v.tOffSamples == 0);  // for every formula it looks like a pressed key
    g.run(1000);
    v = g.find(60);
    CHECK(v.gate && v.sustained && v.tOffSamples == 0);
    // The pedal goes up in the middle of a block: the release starts in exactly that sample.
    g.run(200, {pedal(120, false)});
    v = g.find(60);
    CHECK(!v.gate && !v.sustained && v.tOffSamples == 200 - 120);
    CHECK(g.pedalHeld() == 0 && !g.s.pedalDown());

    // Key released while the pedal is up: released at once; a pedal pressed later does not bring it back.
    Rig h(probe());
    h.run(100, {on(0, 60), off(50, 60)});
    CHECK(h.releasing() == 1);
    h.run(100, {pedal(10, true)});
    CHECK(h.releasing() == 1 && h.pedalHeld() == 0);

    // A key that is still down stays held after the pedal goes up; the pedal-held one is released.
    Rig k(probe());
    k.run(100, {pedal(0, true), on(1, 60), on(2, 64), off(10, 60)});
    CHECK(k.held() == 1 && k.pedalHeld() == 1);
    k.run(100, {pedal(5, false)});
    CHECK(k.held() == 1 && k.releasing() == 1 && k.pedalHeld() == 0);
    CHECK(k.find(64).gate && !k.find(60).gate);

    // Same sample, host order decides: note off before pedal down releases, pedal down before note off holds.
    Rig a(probe()), b(probe());
    a.run(50, {on(0, 60)});
    a.run(50, {off(10, 60), pedal(10, true)});
    b.run(50, {on(0, 60)});
    b.run(50, {pedal(10, true), off(10, 60)});
    CHECK(a.releasing() == 1 && a.pedalHeld() == 0);
    CHECK(b.releasing() == 0 && b.pedalHeld() == 1);
}

void testRestrike() {
    Rig g(probe());
    g.run(200, {pedal(0, true), on(1, 60), off(50, 60)});
    CHECK(g.pedalHeld() == 1);
    g.run(200, {on(0, 60)});
    // The old voice is released normally (no fade), the key has a new voice. At most one pedal-held voice per key.
    CHECK(g.held() == 1 && g.releasing() == 1 && g.pedalHeld() == 0);
    CHECK(g.s.activeVoices() == 2);
    g.run(200, {off(0, 60), on(100, 60), off(150, 60)});
    CHECK(g.pedalHeld() == 1 && g.releasing() == 2);
    // Unison: all voices of the note are one unit.
    Rig u(probe());
    u.s.setUnison(3, 10.0f, 0.5f);
    u.run(100, {pedal(0, true), on(1, 60), off(20, 60)});
    CHECK(u.pedalHeld() == 3);
    u.run(100, {pedal(10, false)});
    CHECK(u.pedalHeld() == 0 && u.releasing() == 3);
}

// ---------------------------------------------------------------- Mono and Legato

void testMonoPedal() {
    Rig g(probe(), VoiceMode::Mono);
    g.run(100, {pedal(0, true), on(1, 60), on(20, 64), off(40, 64)});
    // The key 64 is up but held by the pedal: it stays on the stack and keeps sounding.
    VoiceInfo v = g.find(64);
    CHECK(v.active && v.gate && v.tOffSamples == 0 && g.held() == 1);
    // Pedal up: 64 leaves the stack, 60 is still down and the sound jumps back to it (a new start with its velocity).
    g.run(100, {pedal(10, false)});
    CHECK(g.held() == 1 && g.find(60).gate && g.find(60).tSamples == 90);
    CHECK(!g.find(64, false).active || g.find(64, false).fading);

    // All keys up and the pedal holds the last: release only when the pedal goes up.
    Rig h(probe(), VoiceMode::Mono);
    h.run(100, {on(0, 60), pedal(5, true), off(10, 60)});
    CHECK(h.held() == 1 && h.find(60).tOffSamples == 0);
    h.run(100, {pedal(50, false)});
    CHECK(h.releasing() == 1 && h.find(60).tOffSamples == 50);

    // Pedal-held keys with the sounding one on top: pedal up with the top still pressed changes nothing.
    Rig k(probe(), VoiceMode::Mono);
    k.run(100, {pedal(0, true), on(1, 60), off(5, 60), on(10, 64)});
    k.run(100, {pedal(10, false)});
    CHECK(k.held() == 1 && k.find(64).tSamples == 190);
}

void testLegatoPedal() {
    Rig g(probe(), VoiceMode::Legato);
    g.run(100, {pedal(0, true), on(1, 60), off(20, 60)});
    VoiceInfo v = g.find(60);
    CHECK(v.gate && v.tOffSamples == 0);
    // With the pedal down every new key counts as an overlapping one: same voice, no restart, t keeps running.
    g.run(100, {on(0, 67)});
    v = g.find(67);
    CHECK(g.s.activeVoices() == 1 && v.gate && v.tSamples == 199);
    g.run(100, {off(0, 67), pedal(50, false)});
    CHECK(g.releasing() == 1 && g.held() == 0);
}

// ---------------------------------------------------------------- stealing

void testStealOrder() {
    // Polyphony 3, key and pedal choreography: A (60) played, B (61) pedal-held, C (62) released but the newest.
    Rig g(probe("gate + (1 - gate) * exp(-t_off * 0.5)"));
    g.s.setPolyphony(3);
    g.run(100, {on(0, 60), on(1, 61), on(2, 62), off(10, 62), pedal(20, true), off(30, 61)});
    CHECK(g.held() == 1 && g.pedalHeld() == 1 && g.releasing() == 1);
    g.run(10, {on(0, 70)});  // steals the released C, not the older A or B
    CHECK(g.find(62, true).active && g.find(61).sustained && g.find(60).gate && !g.find(60).fading);
    g.run(200);
    g.run(10, {on(0, 71)});  // next: the pedal-held B before the played A
    CHECK(g.find(61, true).active && !g.find(60).fading && g.find(60).gate);
    g.run(10, {on(0, 72)});  // only played voices are left: the oldest, A
    CHECK(g.find(60, true).active);
}

// ---------------------------------------------------------------- CC 120, 121, 123

void testResets() {
    {  // CC 123: held and pedal-held voices are released normally, the pedal goes up
        Rig g(probe());
        g.run(100, {pedal(0, true), on(1, 60), off(20, 60), on(30, 64)});
        CHECK(g.pedalHeld() == 1 && g.held() == 1);
        g.run(100, {ev(10, T::AllNotesOff)});
        CHECK(g.releasing() == 2 && g.held() == 0 && g.pedalHeld() == 0 && !g.s.pedalDown());
        CHECK(g.s.activeVoices() == 2);  // a release, not a cut
        g.run(100, {on(0, 65), off(20, 65)});  // the pedal is up: no hold
        CHECK(g.releasing() == 3);
        g.run(10, {pedal(0, true)});  // a later CC 64 presses it again
        CHECK(g.s.pedalDown());
    }
    {  // CC 120: everything fades out in 2 ms, pedal up
        Rig g(probe());
        g.run(100, {pedal(0, true), on(1, 60), off(20, 60), on(30, 64)});
        g.run(10, {ev(0, T::AllSoundOff)});
        CHECK(!g.s.pedalDown() && g.s.activeVoices() == 2);
        g.run(85);  // 95 samples after the event
        CHECK(g.s.activeVoices() == 2);
        g.run(1);  // sample 96
        CHECK(g.s.activeVoices() == 0);
    }
    {  // CC 121: pedal up, wheel 0, held keys stay
        Rig g(probe());
        g.run(100, {wheel(0, 127), pedal(0, true), on(1, 60), off(20, 60), on(30, 64)});
        g.run(5000);
        CHECK(g.s.modWheelValue() == 1.0f);
        g.s.pitchBend(1.0f);
        g.run(10, {ev(0, T::ResetControllers)});
        CHECK(!g.s.pedalDown() && g.held() == 1 && g.releasing() == 1 && g.pedalHeld() == 0);
        g.run(4800);  // smoothed, not a jump
        CHECK(g.s.modWheelValue() < 0.01f);
        g.run(20000);
        CHECK(g.s.modWheelValue() == 0.0f && g.s.pitchBendSemitones() == 0.0f);
        CHECK(g.held() == 1);
    }
    {  // transport and patch swap do not touch the pedal and the wheel
        Rig g(probe());
        g.run(10, {wheel(0, 64), pedal(0, true)});
        std::vector<float> tmp(200);
        HostInfo h;
        h.tempoKnown = h.positionKnown = true;
        h.playing = false;
        g.s.process(tmp.data(), tmp.data() + 100, 100, &h, nullptr, 0);
        h.playing = true;
        g.s.process(tmp.data(), tmp.data() + 100, 100, &h, nullptr, 0);
        g.s.setPatch(compilePatch(wheelEverywhere()).patch);
        g.run(4800);
        CHECK(g.s.pedalDown() && std::fabs(g.s.modWheelValue() - 64.0f / 127.0f) < 0.001f);
    }
    {  // prepare() starts with wheel 0 and pedal up
        Rig g(probe());
        g.run(10, {wheel(0, 127), pedal(0, true)});
        g.run(1000);
        g.s.prepare(44100.0);
        CHECK(!g.s.pedalDown() && g.s.modWheelValue() == 0.0f);
    }
}

// ---------------------------------------------------------------- mod wheel

void testWheel() {
    // Every role reads it.
    CHECK(compilePatch(wheelEverywhere()).patch != nullptr);
    for (Role r : {Role::Pitch, Role::Amp, Role::Filter, Role::Gate, Role::NoteIndex, Role::Osc, Role::Shaper}) {
        PatchDef p;
        p.name = "role";
        if (r == Role::Shaper) p.slots = {{Role::Osc, "sin1(ph)", -1}, {r, "x * modwheel"}};
        else if (r == Role::Osc) p.slots = {{r, "sin1(ph) * modwheel", -1}};
        else p.slots = {{r, "modwheel"}, {Role::Osc, "sin1(ph)", -1}};
        CHECK(compilePatch(p).patch != nullptr);
    }

    // Time constant: after 10 ms the value is 1 - 1/e of the way, and it settles exactly.
    Rig g(probe());
    g.run(1, {wheel(0, 127)});
    g.run(479);  // 480 samples = 10 ms in total
    CHECK(std::fabs(g.s.modWheelValue() - (1.0f - std::exp(-1.0f))) < 0.005f);
    g.run(48000);
    CHECK(g.s.modWheelValue() == 1.0f);
    // Value 64 is 64/127; out-of-range and non-finite values are limited.
    g.run(10, {wheel(0, 64)});
    g.run(48000);
    CHECK(g.s.modWheelValue() == 64.0f / 127.0f);
    g.run(10, {ev(0, T::ModWheel, 0, 1e30f)});
    g.run(48000);
    CHECK(g.s.modWheelValue() == 1.0f);
    g.run(10, {ev(0, T::ModWheel, 0, NAN)});
    g.run(48000);
    CHECK(g.s.modWheelValue() == 0.0f);
    g.run(10, {ev(0, T::ModWheel, 0, -5.0f)});
    g.run(48000);
    CHECK(g.s.modWheelValue() == 0.0f);

    // The formula sees it: Amp = modwheel, a held note gets louder as the wheel goes up, a new note sees the current value at once.
    PatchDef amp = probe("modwheel");
    Rig a(amp);
    a.run(4800, {on(0, 69)});
    float quiet = 0.0f;
    for (int i = 0; i < 4800; ++i) quiet = std::max(quiet, std::fabs(a.l[static_cast<size_t>(i)]));
    CHECK(quiet == 0.0f);
    a.run(48000, {wheel(0, 127)});
    float loud = 0.0f;
    for (int i = 40000; i < 48000; ++i) loud = std::max(loud, std::fabs(a.l[static_cast<size_t>(i)]));
    CHECK(loud > 0.05f);
    a.run(2000, {on(0, 72)});  // new voice: starts at the wheel position, not at 0
    float fresh = 0.0f;
    for (int i = 0; i < 200; ++i) fresh = std::max(fresh, std::fabs(a.l[static_cast<size_t>(i)]));
    CHECK(fresh > 0.05f);
}

// ---------------------------------------------------------------- block-size independence

struct Timed {
    int at;
    MidiEvent e;
};

std::vector<Timed> randomScript(uint32_t seed, int total) {
    uint32_t s = seed;
    auto next = [&] { return s = s * 1664525u + 1013904223u; };
    auto below = [&](int n) { return static_cast<int>((next() >> 8) % static_cast<uint32_t>(n)); };
    std::vector<Timed> v;
    for (int i = 0; i < 90; ++i) {
        const int at = below(total);
        MidiEvent e;
        switch (below(11)) {
            case 0: case 1: case 2: e = on(0, 40 + below(30), 0.2f + 0.1f * static_cast<float>(below(8))); break;
            case 3: case 4: e = off(0, 40 + below(30)); break;
            case 5: case 6: e = wheel(0, below(128)); break;
            case 7: case 8: e = pedal(0, below(2) == 1); break;
            case 9: e = ev(0, below(2) ? T::ResetControllers : T::AllSoundOff); break;
            default: e = ev(0, T::AllNotesOff); break;
        }
        v.push_back({at, e});
    }
    std::stable_sort(v.begin(), v.end(), [](const Timed& a, const Timed& b) { return a.at < b.at; });
    return v;
}

std::vector<float> renderSplit(const std::vector<Timed>& script, VoiceMode mode, int total, int block, double sr) {
    Rig g(wheelEverywhere(), mode, sr);
    g.s.setPolyphony(5);
    std::vector<float> out;
    size_t next = 0;
    int pos = 0;
    int k = 0;
    while (pos < total) {
        // 4096 means "one call"; 7 and 64 cycle through a few odd sizes as well.
        int n = block == 7 ? 7 + (k++ % 3) : block;
        n = std::min(n, total - pos);
        std::vector<MidiEvent> evs;
        while (next < script.size() && script[next].at < pos + n) {
            MidiEvent e = script[next++].e;
            e.offset = script[next - 1].at - pos;
            evs.push_back(e);
        }
        g.run(n, evs);
        for (int i = 0; i < n; ++i) {
            out.push_back(g.l[static_cast<size_t>(i)]);
            out.push_back(g.r[static_cast<size_t>(i)]);
        }
        pos += n;
    }
    return out;
}

void testBlockIndependence() {
    const int total = 12000;
    for (VoiceMode mode : {VoiceMode::Poly, VoiceMode::Mono, VoiceMode::Legato})
        for (uint32_t seed : {1u, 2u, 3u}) {
            const double sr = seed == 2 ? 44100.0 : 48000.0;
            const auto script = randomScript(seed * 7919u + static_cast<uint32_t>(mode), total);
            const auto ref = renderSplit(script, mode, total, 4096, sr);
            bool finite = true, loud = false;
            for (float x : ref) {
                finite = finite && std::isfinite(x);
                loud = loud || std::fabs(x) > 0.01f;
            }
            CHECK(finite && loud);
            for (int block : {1, 7, 64}) CHECK(renderSplit(script, mode, total, block, sr) == ref);
        }
}

// The immediate API does the same as the events.
void testImmediateApi() {
    Rig a(probe()), b(probe());
    a.run(100, {pedal(0, true), on(0, 60), wheel(0, 100), off(50, 60)});
    b.s.sustainPedal(127);
    b.s.noteOn(60, 0.8f);
    b.s.modWheel(100);
    b.run(50);
    b.s.noteOff(60);
    b.run(50);
    CHECK(a.pedalHeld() == 1 && b.pedalHeld() == 1);
    CHECK(a.s.modWheelValue() > 0.0f && std::fabs(a.s.modWheelValue() - b.s.modWheelValue()) < 1e-6f);
    b.s.sustainPedal(0);
    CHECK(b.releasing() == 1);
}

}  // namespace

// ---------------------------------------------------------------- Panic (requestPanic)

float peakOf(const std::vector<float>& a, size_t from, size_t to) {
    float m = 0.0f;
    for (size_t i = from; i < std::min(to, a.size()); ++i) m = std::max(m, std::fabs(a[i]));
    return m;
}

void testPanic() {
    for (const int block : {1, 64, 512}) {
        // Amp `1`: a released note never ends. Panic must silence it anyway.
        Rig g(probe("1"));
        g.s.setEffect(Fx::ReverbOn, 1.0f);
        g.s.setEffect(Fx::ReverbMix, 0.5f);
        g.s.setEffect(Fx::ReverbDecay, 6.0f);
        g.s.setEffect(Fx::DelayOn, 1.0f);
        g.s.setEffect(Fx::DelayMix, 0.5f);
        g.s.setEffect(Fx::DelayFeedback, 0.8f);
        g.s.setEffect(Fx::ChorusOn, 1.0f);
        g.run(9600, {pedal(0, true), on(10, 60), off(2000, 60), on(2100, 64)});
        CHECK(g.s.activeVoices() == 2 && g.s.pedalDown());
        CHECK(peakOf(g.l, 5000, 9600) > 0.01f);
        g.s.requestPanic();
        std::vector<float> l(static_cast<size_t>(block)), r(static_cast<size_t>(block)), outL, outR;
        for (int done = 0; done < 48000; done += block) {
            g.s.process(l.data(), r.data(), block, nullptr, nullptr, 0);
            outL.insert(outL.end(), l.begin(), l.end());
            outR.insert(outR.end(), r.begin(), r.end());
        }
        bool finite = true;
        for (float x : outL) finite = finite && std::isfinite(x);
        for (float x : outR) finite = finite && std::isfinite(x);
        CHECK(finite);
        CHECK(g.s.activeVoices() == 0 && !g.s.pedalDown());
        // Voices are gone after 2 ms, the effects fade within 30 ms. What is left is the 5 Hz DC filter of the output stage settling
        // (below -68 dB after 40 ms, below -80 dB after 100 ms); no reverb or delay tail (that would ring for seconds).
        CHECK(peakOf(outL, 4800, outL.size()) < 1e-4f && peakOf(outR, 4800, outR.size()) < 1e-4f);
        CHECK(peakOf(outL, 1920, 4800) < 4e-4f && peakOf(outR, 1920, 4800) < 4e-4f);  // already gone 40 ms after Panic (-68 dB)
        // Without a click: the first samples go down smoothly (no step bigger than the signal's normal slope).
        float maxStep = 0.0f;
        for (size_t i = 1; i < 1920; ++i) maxStep = std::max(maxStep, std::fabs(outL[i] - outL[i - 1]));
        CHECK(maxStep < 0.05f);
        // The effects are on again afterwards: a new note sounds (and the tails are really empty, nothing old comes back).
        g.run(24000, {on(0, 67)});
        CHECK(peakOf(g.l, 12000, 24000) > 0.01f);
    }
    {  // CC 120 keeps the tail (spec effects), Panic does not
        Rig a(probe("gate")), b(probe("gate"));
        for (Rig* g : {&a, &b}) {
            g->s.setEffect(Fx::ReverbOn, 1.0f);
            g->s.setEffect(Fx::ReverbMix, 0.6f);
            g->s.setEffect(Fx::ReverbDecay, 6.0f);
            g->run(9600, {on(10, 60)});
        }
        a.run(4800, {ev(0, T::AllSoundOff)});
        a.run(4800);
        b.s.requestPanic();
        b.run(4800);
        b.run(4800);
        CHECK(peakOf(a.l, 0, 4800) > 1e-4f);
        CHECK(peakOf(b.l, 0, 4800) < 1e-4f);
    }
}

int main() {
    SQN_COVERS ("P2-6.8");
    testPolyPedal();
    SQN_COVERS_END ();
    testRestrike();
    testMonoPedal();
    testLegatoPedal();
    testStealOrder();
    testResets();
    testWheel();
    testBlockIndependence();
    testImmediateApi();
    SQN_COVERS ("P2-6.22");
    testPanic();
    SQN_COVERS_END ();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
