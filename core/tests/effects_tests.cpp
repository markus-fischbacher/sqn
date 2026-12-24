// Effects (Phase 2, package 11): chorus, delay, reverb. Off = bypass, block-size independence (bit-identical), finite output under
// fuzz, bounded feedback, tails, clicks at switching, tempo sync, patch file format 3, host parameter list, cost rule.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "sqn/cost.h"
#include "sqn/effects.h"
#include "sqn/engine.h"
#include "sqn/host_params.h"
#include "sqn/patch_file.h"
#include "sqn/patches.h"
#include "sqn/session.h"
#define SQN_ROWCOVER_NAME "sqn_effects_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

static int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

using namespace sqn;

namespace {

constexpr double kSr = 48000.0;
constexpr size_t kLead = 2400;  // silence before an impulse: longer than the switch fade-in

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 1) {}
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double unit() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
    uint32_t below(uint32_t n) { return static_cast<uint32_t>(next() % n); }
};

FxValues values(std::initializer_list<std::pair<Fx, double>> set) {
    FxValues v = fxDefaults();
    for (const auto& p : set) v[static_cast<size_t>(p.first)] = static_cast<float>(p.second);
    return v;
}
FxValues allOn() {
    return values({{Fx::ChorusOn, 1}, {Fx::DelayOn, 1}, {Fx::ReverbOn, 1}});
}

void setAll(Synth& s, const FxValues& v) {
    for (int i = 0; i < kFxCount; ++i) s.setEffect(static_cast<Fx>(i), v[static_cast<size_t>(i)]);
}

PatchDef tonePatch() {
    PatchDef p;
    p.name = "tone";
    p.slots = {{Role::Amp, "gate + (1 - gate) * exp(-t_off * 8)"}, {Role::Osc, "0.4 * sin1(ph) + 0.2 * sin1(2 * ph)", -1}};
    return p;
}

struct Rig {
    Synth s;
    explicit Rig(double sr = kSr, const PatchDef& def = tonePatch()) {
        s.prepare(sr);
        s.setPatch(compilePatch(def).patch);
    }
};

struct Out {
    std::vector<float> l, r;
    void add(const float* a, const float* b, int n) {
        l.insert(l.end(), a, a + n);
        r.insert(r.end(), b, b + n);
    }
    bool operator==(const Out& o) const { return l == o.l && r == o.r; }
};

// Renders `total` samples in calls of `block` samples with a fixed event list (absolute sample positions) and fixed host tempo.
Out render(Rig& g, int total, int block, const std::vector<std::pair<int, MidiEvent>>& events, bool useHost = false, double bpm = 133.0) {
    Out out;
    std::vector<float> a(static_cast<size_t>(block)), b(static_cast<size_t>(block));
    for (int pos = 0; pos < total; pos += block) {
        const int n = std::min(block, total - pos);
        std::vector<MidiEvent> ev;
        for (const auto& e : events)
            if (e.first >= pos && e.first < pos + n) {
                MidiEvent m = e.second;
                m.offset = e.first - pos;
                ev.push_back(m);
            }
        HostInfo h;
        h.tempoKnown = true;
        h.bpm = bpm;
        h.positionKnown = true;
        h.playing = true;
        h.beatPosition = static_cast<double>(pos) / kSr * bpm / 60.0;
        g.s.process(a.data(), b.data(), n, useHost ? &h : nullptr, ev.data(), static_cast<int>(ev.size()));
        out.add(a.data(), b.data(), n);
    }
    return out;
}

std::vector<std::pair<int, MidiEvent>> noteScript() {
    std::vector<std::pair<int, MidiEvent>> e;
    auto on = [&](int at, int note) { e.push_back({at, MidiEvent{0, MidiEvent::Type::NoteOn, note, 0.9f}}); };
    auto off = [&](int at, int note) { e.push_back({at, MidiEvent{0, MidiEvent::Type::NoteOff, note, 0.0f}}); };
    on(100, 57), on(5000, 64), off(14400, 57), off(19200, 64), on(30001, 45), off(36000, 45);
    return e;
}

bool allFinite(const Out& o) {
    for (size_t i = 0; i < o.l.size(); ++i)
        if (!std::isfinite(o.l[i]) || !std::isfinite(o.r[i])) return false;
    return true;
}
double peak(const std::vector<float>& x, size_t a, size_t b) {
    double p = 0;
    for (size_t i = a; i < std::min(b, x.size()); ++i) p = std::max(p, static_cast<double>(std::fabs(x[i])));
    return p;
}
double rms(const std::vector<float>& x, size_t a, size_t b) {
    double s = 0;
    b = std::min(b, x.size());
    for (size_t i = a; i < b; ++i) s += static_cast<double>(x[i]) * x[i];
    return std::sqrt(s / static_cast<double>(std::max<size_t>(1, b - a)));
}
double db(double x) { return 20.0 * std::log10(std::max(x, 1e-12)); }
double maxJump(const std::vector<float>& x, size_t a, size_t b) {
    double m = 0;
    for (size_t i = std::max<size_t>(a, 1); i < std::min(b, x.size()); ++i) m = std::max(m, static_cast<double>(std::fabs(x[i] - x[i - 1])));
    return m;
}

// ---------------------------------------------------------------- tables

void testTables() {
    CHECK(kFxCount == 19);
    for (int i = 0; i < kFxCount; ++i) {
        const FxInfo& f = fxInfo(static_cast<Fx>(i));
        CHECK(f.min < f.max && f.def >= f.min && f.def <= f.max);
        CHECK(std::strlen(f.hostName) > 0 && std::strlen(f.hostName) <= 14);
        for (int j = i + 1; j < kFxCount; ++j) CHECK(std::strcmp(f.name, fxInfo(static_cast<Fx>(j)).name) != 0 && std::strcmp(f.hostId, fxInfo(static_cast<Fx>(j)).hostId) != 0);
        // The patch setting is the same control (name, range, default).
        const SettingInfo& si = settingInfo(settingOf(static_cast<Fx>(i)));
        CHECK(std::strcmp(si.name, f.name) == 0 && si.min == f.min && si.max == f.max && si.def == f.def && si.integer == f.integer);
    }
    CHECK(fxInfo(Fx::DelayFeedback).max < 1.0);  // feedback is always below 100 %
    for (int i = 1; i < kDelayNoteCount; ++i) CHECK(delayNoteBeats(i) > delayNoteBeats(i - 1));
    CHECK(delayNoteBeats(5) == 0.5 && delayNoteBeats(8) == 1.0);
    // everything is off by default
    const FxValues d = fxDefaults();
    CHECK(d[static_cast<size_t>(Fx::ChorusOn)] == 0 && d[static_cast<size_t>(Fx::DelayOn)] == 0 && d[static_cast<size_t>(Fx::ReverbOn)] == 0);
}

// ---------------------------------------------------------------- off = bypass

void testBypass() {
    // The chain alone: all off does not touch a single sample, and says it is not active.
    {
        EffectsChain c;
        c.prepare(kSr);
        c.setValues(fxDefaults());
        std::vector<float> l(500), r(500);
        for (size_t i = 0; i < l.size(); ++i) l[i] = static_cast<float>(std::sin(0.1 * static_cast<double>(i))), r[i] = -l[i] * 0.5f;
        const auto l0 = l, r0 = r;
        c.process(l.data(), r.data(), 500);
        CHECK(l == l0 && r == r0 && !c.active());
    }
    // Whole synth: effects on for a while, then off; after the fade (50 ms) the output is bit-identical to a synth that never had any.
    Rig plain, used;
    const auto script = noteScript();
    const Out a = render(plain, 60000, 256, script);
    // 1) phase: on, 2) off (a single block boundary), compare the end of the render
    Out b;
    {
        std::vector<float> l(256), r(256);
        int pos = 0;
        for (; pos < 60000; pos += 256) {
            if (pos == 0) setAll(used.s, allOn());
            if (pos == 10240) setAll(used.s, fxDefaults());
            const int n = std::min(256, 60000 - pos);
            std::vector<MidiEvent> ev;
            for (const auto& e : script)
                if (e.first >= pos && e.first < pos + n) {
                    MidiEvent m = e.second;
                    m.offset = e.first - pos;
                    ev.push_back(m);
                }
            used.s.process(l.data(), r.data(), n, nullptr, ev.data(), static_cast<int>(ev.size()));
            b.add(l.data(), r.data(), n);
        }
    }
    CHECK(a.l.size() == b.l.size());
    bool differsWhileOn = false;
    for (size_t i = 5000; i < 10000; ++i) differsWhileOn = differsWhileOn || a.l[i] != b.l[i];
    CHECK(differsWhileOn);
    // The effects are gone a few hundred ms after switching off. What stays is the memory of the output stage (the 5 Hz DC filter,
    // 32 ms time constant), which decays: 0.5 s later the two renders agree to 1e-6, and the effect chain no longer runs.
    double worst = 0;
    for (size_t i = 10240 + 24000; i < a.l.size(); ++i) worst = std::max(worst, static_cast<double>(std::max(std::fabs(a.l[i] - b.l[i]), std::fabs(a.r[i] - b.r[i]))));
    CHECK(worst < 1e-6);
}

// ---------------------------------------------------------------- block size independence

void testBlockSizes() {
    struct Case {
        const char* name;
        FxValues v;
    };
    const std::vector<Case> cases = {
        {"chorus", values({{Fx::ChorusOn, 1}, {Fx::ChorusMix, 0.6}, {Fx::ChorusRate, 2.3}, {Fx::ChorusDepth, 0.9}})},
        {"delay free", values({{Fx::DelayOn, 1}, {Fx::DelaySync, 0}, {Fx::DelayTimeMs, 137}, {Fx::DelayFeedback, 0.7}})},
        {"delay sync ping-pong", values({{Fx::DelayOn, 1}, {Fx::DelayNote, 4}, {Fx::DelayPingPong, 1}, {Fx::DelayFeedback, 0.6}, {Fx::DelayLowCut, 300}, {Fx::DelayHighCut, 3000}})},
        {"reverb low", values({{Fx::ReverbOn, 1}, {Fx::ReverbQuality, 0}, {Fx::ReverbMix, 0.5}})},
        {"reverb normal", values({{Fx::ReverbOn, 1}, {Fx::ReverbQuality, 1}, {Fx::ReverbDecay, 4.0}, {Fx::ReverbPredelay, 37}, {Fx::ReverbMix, 0.5}})},
        {"reverb high", values({{Fx::ReverbOn, 1}, {Fx::ReverbQuality, 2}, {Fx::ReverbDamping, 0.9}, {Fx::ReverbMix, 0.5}})},
        {"all", values({{Fx::ChorusOn, 1}, {Fx::DelayOn, 1}, {Fx::ReverbOn, 1}, {Fx::ReverbMix, 0.4}, {Fx::DelayPingPong, 1}})},
    };
    const auto script = noteScript();
    for (const Case& c : cases) {
        for (const bool host : {false, true}) {
            Out ref;
            for (const int block : {4096, 1, 7, 64, 333}) {
                Rig g;
                setAll(g.s, c.v);
                const Out o = render(g, 40000, block, script, host);
                CHECK(allFinite(o));
                if (block == 4096) {
                    ref = o;
                    CHECK(peak(o.l, 0, o.l.size()) > 0.01);
                } else if (!(o == ref)) {
                    std::printf("  block size %d differs for %s (host %d)\n", block, c.name, host);
                    CHECK(false);
                }
            }
        }
    }
}

// ---------------------------------------------------------------- finite output and bounded feedback under fuzz

void testFuzz() {
    Rng rng(7);
    for (int run = 0; run < 24; ++run) {
        EffectsChain c;
        const double sr = run % 3 == 0 ? 44100.0 : run % 3 == 1 ? 48000.0 : 96000.0;
        c.prepare(sr);
        std::vector<float> l, r;
        bool ok = true;
        for (int blockNo = 0; blockNo < 60; ++blockNo) {
            FxValues v{};
            for (int i = 0; i < kFxCount; ++i) {
                const FxInfo& f = fxInfo(static_cast<Fx>(i));
                const uint32_t k = rng.below(10);
                double x = f.min + rng.unit() * (f.max - f.min);
                if (k == 0) x = f.min;
                if (k == 1) x = f.max;
                if (k == 2) x = f.max * 100.0 + 5.0;  // out of range: clamped
                if (k == 3) x = std::nan("");
                if (f.integer) x = std::floor(x + 0.5);
                v[static_cast<size_t>(i)] = static_cast<float>(x);
            }
            c.setBpm(rng.below(4) == 0 ? 1e9 : 20.0 + rng.unit() * 280.0);
            c.setValues(v);
            const int n = rng.below(5) == 0 ? 0 : static_cast<int>(1 + rng.below(1500));
            l.assign(static_cast<size_t>(n), 0.0f);
            r.assign(static_cast<size_t>(n), 0.0f);
            for (int i = 0; i < n; ++i) {
                const uint32_t k = rng.below(1000);
                float x = static_cast<float>(rng.unit() * 2.0 - 1.0);
                if (k == 0) x = 1e30f;
                if (k == 1) x = -3e38f;
                if (k == 2) x = std::nanf("");
                if (k == 3) x = INFINITY;
                if (blockNo % 7 == 3) x = 0.0f;  // silence: idle detection
                l[static_cast<size_t>(i)] = x;
                r[static_cast<size_t>(i)] = k % 5 == 0 ? -x : static_cast<float>(rng.unit() - 0.5);
            }
            const bool wasActive = c.active();  // a fully bypassed chain leaves the (hostile) input alone: the output stage guards it
            c.process(l.data(), r.data(), n);
            for (int i = 0; i < n && wasActive; ++i) {
                const bool fin = std::isfinite(l[static_cast<size_t>(i)]) && std::isfinite(r[static_cast<size_t>(i)]);
                if (!fin && ok) {
                    std::printf("  non-finite output: run %d block %d sample %d (%g, %g); values:", run, blockNo, i, static_cast<double>(l[static_cast<size_t>(i)]), static_cast<double>(r[static_cast<size_t>(i)]));
                    for (int q = 0; q < kFxCount; ++q) std::printf(" %g", static_cast<double>(v[static_cast<size_t>(q)]));
                    std::printf("\n");
                }
                ok = ok && fin;
            }
        }
        CHECK(ok);
    }
    // Feedback at the top of the range stays bounded and decays: an impulse of 1 never gets above a few, and is quiet later.
    for (const int pp : {0, 1}) {
        EffectsChain c;
        c.prepare(kSr);
        c.setBpm(120.0);
        c.setValues(values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelaySync, 0}, {Fx::DelayTimeMs, 20}, {Fx::DelayFeedback, 1.0 /* clamped to the maximum */}, {Fx::DelayPingPong, pp}, {Fx::DelayHighCut, 20000}}));
        std::vector<float> l(static_cast<size_t>(kSr) * 40), r(static_cast<size_t>(kSr) * 40);
        l[0] = r[0] = 1.0f;
        for (size_t at = 0; at < l.size(); at += 480) c.process(l.data() + at, r.data() + at, 480);
        const double early = std::max(peak(l, 0, 48000), peak(r, 0, 48000));
        CHECK(early > 0.5 && early < 2.0);
        const double late = std::max(peak(l, l.size() - 4800, l.size()), peak(r, r.size() - 4800, r.size()));
        CHECK(late < 0.05 * early);  // 0.95^(40 s / 20 ms) is far below
    }
}

// ---------------------------------------------------------------- tails

// An impulse through the chain; the output may not be above the -80 dB line after the reported tail length.
void testTails() {
    struct Case {
        const char* name;
        FxValues v;
    };
    const std::vector<Case> cases = {
        {"delay 350 ms fb 0.35", values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelaySync, 0}})},
        {"delay 120 ms fb 0.9", values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelaySync, 0}, {Fx::DelayTimeMs, 120}, {Fx::DelayFeedback, 0.9}, {Fx::DelayHighCut, 20000}})},
        {"reverb 2 s", values({{Fx::ReverbOn, 1}, {Fx::ReverbMix, 1}})},
        {"reverb 6 s high", values({{Fx::ReverbOn, 1}, {Fx::ReverbMix, 1}, {Fx::ReverbDecay, 6}, {Fx::ReverbQuality, 2}, {Fx::ReverbDamping, 0.2}})},
        {"reverb 0.3 s low", values({{Fx::ReverbOn, 1}, {Fx::ReverbMix, 1}, {Fx::ReverbDecay, 0.3}, {Fx::ReverbQuality, 0}})},
        {"all", allOn()},
    };
    for (const Case& cs : cases) {
        EffectsChain c;
        c.prepare(kSr);
        c.setBpm(120.0);
        FxValues v = cs.v;
        v[static_cast<size_t>(Fx::ChorusMix)] = 1.0f;
        c.setValues(v);
        const double tail = effectsTailSeconds(v, 120.0);
        CHECK(tail > 0.0 && tail <= kMaxTailSeconds);
        const size_t total = static_cast<size_t>((tail + 2.0) * kSr);
        std::vector<float> l(total), r(total);
        l[kLead] = r[kLead] = 1.0f;  // after the switch fade-in (the delay hears its input through it)
        for (size_t at = 0; at < total; at += 512) c.process(l.data() + at, r.data() + at, static_cast<int>(std::min<size_t>(512, total - at)));
        const double early = std::max(peak(l, kLead + 100, kLead + 24000), peak(r, kLead + 100, kLead + 24000));
        const size_t from = static_cast<size_t>(tail * kSr);
        const double late = std::max(peak(l, from, total), peak(r, from, total));
        std::printf("  tail %-22s reported %.2f s, peak before %.4f, after %.2e (%.0f dB)\n", cs.name, tail, early, late, db(late / early));
        CHECK(early > 1e-3);
        if (tail < kMaxTailSeconds) CHECK(db(late / early) < -70.0);  // the reported length (-80 dB, in RMS terms) leaves at most -70 dB peaks
    }
    // The tail is cut at 10 s, off effects add nothing, the length follows the tempo of a synced delay.
    CHECK(effectsTailSeconds(values({{Fx::ReverbOn, 1}, {Fx::ReverbDecay, 10}, {Fx::DelayOn, 1}, {Fx::DelayFeedback, 0.95}}), 120.0) == kMaxTailSeconds);
    CHECK(effectsTailSeconds(fxDefaults(), 120.0) == 0.0);
    const FxValues sync = values({{Fx::DelayOn, 1}, {Fx::DelaySync, 1}, {Fx::DelayNote, 8}, {Fx::DelayFeedback, 0.2}});
    CHECK(effectsTailSeconds(sync, 60.0) > 1.9 * effectsTailSeconds(sync, 120.0) * 0.99);
    // Through the Synth (the number the plugin gives the host)
    Synth s;
    s.prepare(kSr);
    CHECK(s.effectsTailSeconds() == 0.0);
    setAll(s, values({{Fx::ReverbOn, 1}, {Fx::ReverbDecay, 3}}));
    CHECK(std::fabs(s.effectsTailSeconds() - (0.010 + 4.0)) < 1e-6);
    s.setEffect(Fx::ReverbDecay, std::nanf(""));  // ignored
    CHECK(std::fabs(s.effectsTailSeconds() - (0.010 + 4.0)) < 1e-6);
    // After the tail the effect stops by itself: no sound and no state (idle): input silence gives exact zeros.
    EffectsChain c;
    c.prepare(kSr);
    c.setValues(values({{Fx::ReverbOn, 1}, {Fx::ReverbMix, 1}, {Fx::DelayOn, 1}, {Fx::ChorusOn, 1}}));
    std::vector<float> l(static_cast<size_t>(kSr * 14)), r(l.size());
    l[10] = r[10] = 1.0f;
    for (size_t at = 0; at < l.size(); at += 480) c.process(l.data() + at, r.data() + at, 480);
    CHECK(peak(l, l.size() - 24000, l.size()) == 0.0 && peak(r, r.size() - 24000, r.size()) == 0.0);
}

// ---------------------------------------------------------------- clicks

void testSwitching() {
    // A held sine through chorus + delay + reverb; the largest sample step must not jump when something is switched.
    struct Change {
        const char* name;
        std::vector<std::pair<Fx, double>> set;
    };
    const std::vector<Change> changes = {
        {"reverb off", {{Fx::ReverbOn, 0}}},
        {"delay off", {{Fx::DelayOn, 0}}},
        {"chorus off", {{Fx::ChorusOn, 0}}},
        {"all off", {{Fx::ChorusOn, 0}, {Fx::DelayOn, 0}, {Fx::ReverbOn, 0}}},
        {"reverb quality", {{Fx::ReverbQuality, 2}}},
        {"reverb decay", {{Fx::ReverbDecay, 8.0}, {Fx::ReverbDamping, 0.9}}},
        {"delay time", {{Fx::DelaySync, 0}, {Fx::DelayTimeMs, 777}}},
        {"delay note", {{Fx::DelayNote, 2}}},
        {"ping-pong", {{Fx::DelayPingPong, 1}}},
        {"mixes", {{Fx::ChorusMix, 1.0}, {Fx::DelayMix, 0.9}, {Fx::ReverbMix, 0.9}}},
        {"chorus depth", {{Fx::ChorusDepth, 1.0}, {Fx::ChorusRate, 4.0}}},
        {"feedback", {{Fx::DelayFeedback, 0.9}}},
        {"cuts", {{Fx::DelayLowCut, 800}, {Fx::DelayHighCut, 1500}}},
    };
    for (const Change& ch : changes) {
        Rig g;
        FxValues v = allOn();
        v[static_cast<size_t>(Fx::ChorusMix)] = 0.5f;
        setAll(g.s, v);
        g.s.noteOn(57, 0.8f);  // A3: 220 Hz
        Out o;
        std::vector<float> a(256), b(256);
        for (int blk = 0; blk < 400; ++blk) {
            if (blk == 200)
                for (const auto& p : ch.set) g.s.setEffect(p.first, static_cast<float>(p.second));
            g.s.process(a.data(), b.data(), 256);
            o.add(a.data(), b.data(), 256);
        }
        const size_t sw = 200 * 256;
        const double before = std::max(maxJump(o.l, 20000, sw), maxJump(o.r, 20000, sw));
        const double after = std::max(maxJump(o.l, sw, o.l.size()), maxJump(o.r, sw, o.r.size()));
        std::printf("  switch %-16s largest step before %.4f, after %.4f\n", ch.name, before, after);
        CHECK(allFinite(o));
        // A tone with a full wet signal has steps of this size anyway; a click would be several times bigger.
        CHECK(after < 2.0 * before + 0.01);
    }
    // A reverb that is switched off while it rings fades out in 50 ms and then costs nothing.
    {
        EffectsChain c;
        c.prepare(kSr);
        c.setValues(values({{Fx::ReverbOn, 1}, {Fx::ReverbMix, 1}}));
        std::vector<float> l(24000), r(24000);
        for (size_t i = 0; i < 4800; ++i) l[i] = r[i] = static_cast<float>(0.5 * std::sin(0.05 * static_cast<double>(i)));
        c.process(l.data(), r.data(), 24000);
        CHECK(c.active());
        c.setValues(fxDefaults());
        std::vector<float> a(24000), b(24000);
        c.process(a.data(), b.data(), 24000);
        CHECK(!c.active());
        CHECK(peak(a, 3000, 24000) == 0.0);  // after 50 ms the (dry) input is silence and the wet part is gone
    }
}

// Switching an effect on while a tone is held (the chain alone, default and full wet mix). The effect starts empty: without the
// input fade its first echoes would arrive after the output fade and begin in the middle of a waveform.
void testSwitchOn() {
    struct Case {
        const char* name;
        Fx on, mix;
        int quality;
    };
    const Case cases[] = {{"reverb low", Fx::ReverbOn, Fx::ReverbMix, 0}, {"reverb normal", Fx::ReverbOn, Fx::ReverbMix, 1},
                          {"reverb high", Fx::ReverbOn, Fx::ReverbMix, 2}, {"chorus", Fx::ChorusOn, Fx::ChorusMix, 1}};
    for (const Case& c : cases) {
        for (double mix : {1.0, fxInfo(c.mix).def}) {
            double worst = 0.0;
            // Several switch positions and both a low and a high tone: the size of a step depends on where in the waveform it falls.
            for (double hz : {220.0, 1000.0})
                for (size_t phase = 0; phase < 8; ++phase) {
                    const size_t sw = 24000 + phase * 27, total = 72000;
                    std::vector<float> l(total), r(total);
                    for (size_t i = 0; i < total; ++i) l[i] = r[i] = static_cast<float>(0.5 * std::sin(6.283185307 * hz * static_cast<double>(i) / kSr));
                    EffectsChain fx;
                    fx.prepare(kSr);
                    FxValues v = values({{c.mix, mix}, {Fx::ReverbQuality, static_cast<double>(c.quality)}});
                    fx.setValues(v);
                    fx.process(l.data(), r.data(), static_cast<int>(sw));
                    v[static_cast<size_t>(c.on)] = 1.0f;
                    fx.setValues(v);
                    fx.process(l.data() + sw, r.data() + sw, static_cast<int>(total - sw));
                    // Against the larger of the dry tone's and the settled effect's own steps.
                    const double own = std::max({maxJump(l, sw - 4800, sw), maxJump(l, total - 9600, total), maxJump(r, total - 9600, total)});
                    worst = std::max({worst, maxJump(l, sw, total - 9600) / own, maxJump(r, sw, total - 9600) / own});
                }
            std::printf("  switch on %-14s mix %.2f: largest step %.2f x of the tone's own\n", c.name, mix, worst);
            CHECK(worst < 1.3);
        }
    }
}

// Every change between the reverb qualities (0 low, 1 normal, 2 high), on a held tone and in the ringing tail. The chain alone,
// wet only, so nothing dry hides a click. A change fades the old reverb out in 30 ms and starts the new one empty.
void testReverbQuality() {
    constexpr size_t fade = 1440;  // 30 ms at 48 kHz
    auto step = [](const Out& o, size_t a, size_t b) { return std::max(maxJump(o.l, a, b), maxJump(o.r, a, b)); };
    auto level = [](const Out& o, size_t a, size_t b) { return std::max(peak(o.l, a, b), peak(o.r, a, b)); };
    // A 220 Hz tone that stops at `toneEnd`; the quality goes from `from` to `to` at sample `sw`.
    auto run = [](int from, int to, size_t sw, size_t toneEnd, size_t total) {
        EffectsChain c;
        c.prepare(kSr);
        FxValues v = values({{Fx::ReverbOn, 1}, {Fx::ReverbMix, 1}, {Fx::ReverbQuality, static_cast<double>(from)}});
        c.setValues(v);
        std::vector<float> l(total), r(total);
        for (size_t i = 0; i < std::min(toneEnd, total); ++i) l[i] = r[i] = static_cast<float>(0.5 * std::sin(6.283185307 * 220.0 * static_cast<double>(i) / kSr));
        c.process(l.data(), r.data(), static_cast<int>(sw));
        v[static_cast<size_t>(Fx::ReverbQuality)] = static_cast<float>(to);
        c.setValues(v);
        c.process(l.data() + sw, r.data() + sw, static_cast<int>(total - sw));
        Out o;
        o.l = l, o.r = r;
        return o;
    };
    for (int from = 0; from < kReverbQualities; ++from) {
        for (int to = 0; to < kReverbQualities; ++to) {
            if (from == to) continue;
            double worstHeld = 0.0, worstTail = 0.0, worstFade = 0.0;
            // Four switch positions: the size of a step depends on where in the waveform it falls.
            for (size_t phase = 0; phase < 4; ++phase) {
                // held: the largest step stays that of the settled tone (the old quality before, the new one at the end)
                const size_t sw = 48000 + phase * 55, total = 96000;
                const Out o = run(from, to, sw, total, total);
                const Out ref = run(from, from, sw, total, total);
                const double steady = std::max(step(o, sw - 4800, sw), step(o, total - 9600, total));
                worstHeld = std::max(worstHeld, step(o, sw, total) / steady);
                // the fade out is a straight 30 ms ramp of what the old quality would have played
                double off = 0.0;
                for (size_t i = 0; i < fade; ++i) {
                    const double g = 1.0 - static_cast<double>(i + 1) / static_cast<double>(fade);
                    off = std::max({off, std::fabs(o.l[sw + i] - g * ref.l[sw + i]), std::fabs(o.r[sw + i] - g * ref.r[sw + i])});
                }
                worstFade = std::max(worstFade, off / level(ref, sw, sw + fade));
                CHECK(level(o, sw + fade, sw + 2 * fade) < 0.01 * level(o, sw - 4800, sw));  // the new reverb starts empty
                CHECK(level(o, total - 9600, total) > 0.3 * level(o, sw - 4800, sw));       // and fills up again

                // tail: the tone stopped 0.5 s ago; measured against the tail's own step size, no absolute allowance
                const size_t end = 24000, at = 48000 + phase * 55;
                const Out t = run(from, to, at, end, 72000);
                const double tailStep = step(t, at - 4800, at);
                CHECK(level(t, at - 4800, at) > 0.01);  // the tail is really ringing when the quality changes
                worstTail = std::max(worstTail, step(t, at, 72000) / tailStep);
            }
            std::printf("  reverb quality %d -> %d: largest step held %.2f x, tail %.2f x of before; fade off the ramp by %.1e\n", from, to, worstHeld, worstTail, worstFade);
            CHECK(worstHeld < 1.6);
            CHECK(worstTail < 1.2);
            CHECK(worstFade < 0.02);  // the rest of the dry path (the mix smoother has not quite reached 100 %) stays in both
        }
    }
    // "High sounds denser": normalised echo density of the impulse response, 40..240 ms (share of samples beyond one
    // standard deviation, relative to noise = 1). It rises clearly from low over normal to high.
    double density[kReverbQualities];
    for (int q = 0; q < kReverbQualities; ++q) {
        EffectsChain c;
        c.prepare(kSr);
        c.setValues(values({{Fx::ReverbOn, 1}, {Fx::ReverbMix, 1}, {Fx::ReverbQuality, static_cast<double>(q)}}));
        std::vector<float> l(16000), r(16000);
        l[kLead] = r[kLead] = 1.0f;
        c.process(l.data(), r.data(), 16000);
        const size_t a = kLead + 1920, b = kLead + 11520;
        double beyond = 0.0;
        for (const std::vector<float>* x : {&l, &r}) {
            const double sd = rms(*x, a, b);
            for (size_t i = a; i < b; ++i) beyond += std::fabs((*x)[i]) > sd ? 1.0 : 0.0;
        }
        density[q] = beyond / static_cast<double>(2 * (b - a)) / 0.3173;
    }
    std::printf("  reverb echo density low %.2f, normal %.2f, high %.2f\n", density[0], density[1], density[2]);
    CHECK(density[1] > 1.5 * density[0]);
    CHECK(density[2] > 1.3 * density[1]);
}

// ---------------------------------------------------------------- preset change: tails ring out, nothing is cut
void testPresetChange() {
    const std::vector<std::pair<int, MidiEvent>> script = {{100, MidiEvent{0, MidiEvent::Type::NoteOn, 57, 0.9f}}, {14400, MidiEvent{0, MidiEvent::Type::NoteOff, 57, 0.0f}}};
    const FxValues wet = values({{Fx::DelayOn, 1}, {Fx::DelayMix, 0.6}, {Fx::DelayFeedback, 0.5}, {Fx::ReverbOn, 1}, {Fx::ReverbMix, 0.6}, {Fx::ReverbDecay, 3.0}, {Fx::ChorusOn, 1}});
    // A: the new preset turns every effect off. B: the same, but the user switches the effects off with their own controls.
    PatchDef quick = tonePatch();  // the note dies quickly, so that only the effects are left to hear after it
    quick.slots[0].formula = "gate + (1 - gate) * exp(-t_off * 80)";
    for (int mode = 0; mode < 3; ++mode) {
        Rig g(kSr, quick);
        setAll(g.s, wet);
        Out o = render(g, 24000, 256, script);  // note ends at 0.3 s, then 0.2 s of silence: only the tails sound
        const double tailBefore = rms(o.l, 19200, 24000);
        FxValues next = wet;  // mode 2: the preset keeps the reverb on but with other settings
        if (mode < 2) next = fxDefaults();
        else {
            next[static_cast<size_t>(Fx::ReverbDecay)] = 6.0f;
            next[static_cast<size_t>(Fx::ReverbDamping)] = 0.9f;
            next[static_cast<size_t>(Fx::DelayTimeMs)] = 700.0f;
            next[static_cast<size_t>(Fx::DelaySync)] = 0.0f;
            next[static_cast<size_t>(Fx::ChorusMix)] = 0.9f;
        }
        setAll(g.s, next);
        if (mode != 1) g.s.markEffectsPatchSwap();
        Out p = render(g, 6 * 48000, 256, {});
        const double soon = rms(p.l, 2400, 14400);          // 50..300 ms after the change
        const double jumpBefore = std::max(maxJump(o.l, 9000, 24000), maxJump(o.r, 9000, 24000));
        const double jumpAfter = std::max(maxJump(p.l, 0, p.l.size()), maxJump(p.r, 0, p.r.size()));
        const char* names[] = {"preset turns effects off", "user turns effects off", "preset keeps the reverb on"};
        std::printf("  %-28s tail before %.1f dB, 50..300 ms after %.1f dB, last second %.1f dB, largest step %.5f (before %.5f)\n", names[mode], db(tailBefore), db(soon), db(rms(p.l, 5 * 48000, 6 * 48000)), jumpAfter, jumpBefore);
        CHECK(allFinite(p));
        CHECK(tailBefore > 1e-3);
        CHECK(jumpAfter <= 2.0 * jumpBefore + 0.002);  // no click, in none of the three
        if (mode == 1) CHECK(soon < 0.02 * tailBefore);  // the user control fades in 50 ms
        else CHECK(soon > 0.3 * tailBefore);              // the tail goes on after a preset change
        if (mode == 0) {
            // it decays naturally and stops (the reverb of 3 s, the delay of 350 ms at 0.5 are below -80 dB after 6 s), then costs nothing
            CHECK(rms(p.l, 5 * 48000, 6 * 48000) < 1e-4);
            CHECK(!g.s.fxActiveForTest());
            // decaying monotonically in coarse steps: no new energy appears
            CHECK(rms(p.l, 24000, 48000) < rms(p.l, 2400, 14400) + 1e-9);
        }
    }
    // A preset change with a new patch (Session path): SetPatch carries the swap flag, a single setting change does not.
    {
        Rig g(kSr, quick);
        PatchExchange ex;  // the patches the session publishes are not taken: the rig keeps its tone patch
        Session sess(&ex);
        sess.setSynth(&g.s);
        Document d = sess.document();
        d.settings[static_cast<size_t>(Setting::ReverbOn)] = 1;
        d.settings[static_cast<size_t>(Setting::ReverbMix)] = 0.6;
        CHECK(sess.execute(makeSetPatch(d)).ok);
        Out o = render(g, 24000, 256, script);
        CHECK(rms(o.l, 19200, 24000) > 1e-4);
        CHECK(sess.execute(makeSetPatch(Document{})).ok);  // effects off in the new preset
        Out p = render(g, 24000, 256, {});
        CHECK(rms(p.l, 2400, 14400) > 0.3 * rms(o.l, 19200, 24000));
        CHECK(sess.execute(SetSetting{Setting::ReverbOn, 1.0}).ok);  // user switches on, then off
        const std::vector<std::pair<int, MidiEvent>> shortNote = {{100, MidiEvent{0, MidiEvent::Type::NoteOn, 57, 0.9f}}, {2000, MidiEvent{0, MidiEvent::Type::NoteOff, 57, 0.0f}}};
        Out q = render(g, 9600, 256, shortNote);
        CHECK(sess.execute(SetSetting{Setting::ReverbOn, 0.0}).ok);
        Out r = render(g, 24000, 256, {});
        CHECK(rms(q.l, 7200, 9600) > 1e-4);
        CHECK(rms(r.l, 2400, 24000) < 0.02 * rms(q.l, 7200, 9600));  // a user switch fades out in 50 ms
    }
}

// ---------------------------------------------------------------- tempo sync

void testSync() {
    // An impulse through a synced delay (1/8 at 120 BPM = 250 ms) and through the same time in ms: same samples.
    auto run = [](const FxValues& v, double bpm) {
        EffectsChain c;
        c.prepare(kSr);
        c.setBpm(bpm);
        c.setValues(v);
        std::vector<float> l(64000 + kLead), r(64000 + kLead);
        l[kLead] = r[kLead] = 1.0f;  // after the switch fade-in (the delay hears its input through it)
        c.process(l.data(), r.data(), static_cast<int>(l.size()));
        return l;
    };
    const auto a = run(values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelaySync, 1}, {Fx::DelayNote, 5}, {Fx::DelayFeedback, 0}}), 120.0);
    const auto b = run(values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelaySync, 0}, {Fx::DelayTimeMs, 250}, {Fx::DelayFeedback, 0}}), 77.0);
    CHECK(a == b);
    size_t at = 0;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::fabs(a[i]) > std::fabs(a[at])) at = i;
    CHECK(at >= kLead + 11990 && at <= kLead + 12010);  // 250 ms after the impulse
    // 1/8 and 1/4. at two tempos: the echo comes after that many beats.
    for (double bpm : {120.0, 90.0})
        for (const auto& note : {std::pair<int, double>{5, 0.5}, std::pair<int, double>{10, 1.5}}) {
            const auto x = run(values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelaySync, 1}, {Fx::DelayNote, note.first}, {Fx::DelayFeedback, 0}}), bpm);
            size_t top = 0;
            for (size_t i = 0; i < x.size(); ++i)
                if (std::fabs(x[i]) > std::fabs(x[top])) top = i;
            const double expected = note.second * 60.0 / bpm * kSr;
            std::printf("  sync %s at %.0f bpm: echo after %zu samples (expected %.0f)\n", delayNoteName(note.first), bpm, top - kLead, expected);
            CHECK(std::fabs(static_cast<double>(top - kLead) - expected) <= 10.0);
        }
    // a tempo change moves the echo with a crossfade, not a jump: no large step in a held tone
    EffectsChain c;
    c.prepare(kSr);
    c.setBpm(100.0);
    c.setValues(values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelayFeedback, 0.6}}));
    std::vector<float> l(96000), r(96000);
    for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = static_cast<float>(0.4 * std::sin(0.0288 * static_cast<double>(i)));
    for (size_t at2 = 0; at2 < l.size(); at2 += 480) {
        if (at2 == 48000) c.setBpm(140.0);
        c.process(l.data() + at2, r.data() + at2, 480);
    }
    CHECK(maxJump(l, 50000, 96000) < 1.5 * maxJump(l, 20000, 48000) + 0.01);
}

// ---------------------------------------------------------------- levels

void testLevel() {
    // Wet signal level with pink-ish noise and a held chord: documents the starting values (docs/messwerte).
    Rng rng(3);
    for (const char* which : {"chorus", "delay", "reverb"}) {
        FxValues v = fxDefaults();
        if (std::strcmp(which, "chorus") == 0) v = values({{Fx::ChorusOn, 1}, {Fx::ChorusMix, 1}});
        if (std::strcmp(which, "delay") == 0) v = values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelayFeedback, 0}});
        if (std::strcmp(which, "reverb") == 0) v = values({{Fx::ReverbOn, 1}, {Fx::ReverbMix, 1}});
        EffectsChain c;
        c.prepare(kSr);
        c.setValues(v);
        std::vector<float> l(96000), r(96000), dl, dr;
        float lp = 0, lp2 = 0;
        for (size_t i = 0; i < l.size(); ++i) {
            const float w = static_cast<float>(rng.unit() * 2.0 - 1.0);
            lp += 0.1f * (w - lp), lp2 += 0.1f * (static_cast<float>(rng.unit() * 2.0 - 1.0) - lp2);
            l[i] = 0.5f * lp * 3.0f;
            r[i] = 0.5f * lp2 * 3.0f;
        }
        dl = l, dr = r;
        c.process(l.data(), r.data(), 96000);
        const double in = 0.5 * (rms(dl, 48000, 96000) + rms(dr, 48000, 96000)), out = 0.5 * (rms(l, 48000, 96000) + rms(r, 48000, 96000));
        std::printf("  level %-7s wet 100%%: input %.4f, output %.4f (%.1f dB)\n", which, in, out, db(out / in));
        CHECK(db(out / in) > -9.0 && db(out / in) < 3.0);
    }
}

// ---------------------------------------------------------------- settings, patch file, host parameters, cost

bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

void testDocumentAndFile() {
    Document d = fromPatchDef(kickPatch());
    const std::string plain = serializePatch(d);
    CHECK(has(plain, "\"formatVersion\": 1") && !has(plain, "chorus") && !has(plain, "delay_") && !has(plain, "reverb"));
    CHECK(usesEffects(d) == false);

    PatchExchange ex;
    Session s(d, &ex);
    std::unique_ptr<Patch> first(ex.takePending());
    CHECK(first != nullptr);
    Synth synth;
    synth.prepare(kSr);
    s.setSynth(&synth);
    CHECK(synth.effectsTailSeconds() == 0.0);

    // An effect setting is a values-only change: no recompile, no new patch for the audio thread, but the Synth has it.
    const uint64_t rev = s.revision();
    CHECK(s.execute(SetSetting{Setting::ReverbOn, 1}).ok);
    CHECK(s.revision() == rev + 1 && ex.takePending() == nullptr);
    CHECK(synth.effectsTailSeconds() > 2.0);
    CHECK(!s.execute(SetSetting{Setting::ReverbDecay, 99.0}).ok);  // out of range is refused like every setting
    CHECK(s.execute(SetSetting{Setting::ReverbDecay, 2.5}).ok);
    CHECK(s.execute(SetSetting{Setting::DelayOn, 1}).ok && s.execute(SetSetting{Setting::DelayNote, 8.4}).ok);
    CHECK(s.document().setting(Setting::DelayNote) == 8.0);  // integer settings are rounded
    const std::string withFx = s.save();
    CHECK(has(withFx, "\"formatVersion\": 3") && has(withFx, "\"reverb_on\": 1") && has(withFx, "\"delay_on\": 1") && has(withFx, "\"delay_note\": 8"));
    CHECK(!has(withFx, "chorus"));  // still default: not written
    CHECK(has(withFx, "\"master_gain_db\""));
    const ParseResult back = parsePatch(withFx);
    CHECK(back.ok && back.warnings.empty() && back.doc == s.document() && serializePatch(back.doc) == withFx);
    CHECK(usesEffects(back.doc));

    // Undo takes the effect back, the file goes back to version 1, byte-identical to the plain one.
    CHECK(s.undo().ok && s.undo().ok && s.undo().ok && s.undo().ok);
    CHECK(synth.effectsTailSeconds() == 0.0 && s.save() == plain);

    // Old files (format 1 and 2) load with the effects off; nothing changes in the document.
    const ParseResult old = parsePatch(plain);
    CHECK(old.ok && old.doc.setting(Setting::ReverbOn) == 0 && old.doc.setting(Setting::ChorusMix) == fxInfo(Fx::ChorusMix).def);
    auto swap = [](std::string text, const std::string& from, const std::string& to) {
        const size_t at = text.find(from);
        if (at == std::string::npos) std::printf("test bug: '%s' not found\n", from.c_str());
        else text.replace(at, from.size(), to);
        return text;
    };
    const std::string v2 = swap(plain, "\"formatVersion\": 1", "\"formatVersion\": 2");
    CHECK(parsePatch(v2).ok && parsePatch(v2).doc == old.doc);
    // A format 3 file: range and type checks like every setting; an unknown effect key is a warning.
    CHECK(!parsePatch(swap(withFx, "\"reverb_on\": 1", "\"reverb_on\": 7")).ok);
    CHECK(!parsePatch(swap(withFx, "\"delay_note\": 8", "\"delay_note\": 8.5")).ok);
    const ParseResult u = parsePatch(swap(withFx, "\"delay_on\": 1", "\"delay_on\": 1, \"delay_wobble\": 3"));
    CHECK(u.ok && u.warnings.size() == 1 && u.warnings[0].code == "SQN-F015");
    // A patch from a newer SQN (format 4) is still refused.
    CHECK(!parsePatch(swap(withFx, "\"formatVersion\": 3", "\"formatVersion\": 6")).ok);
    // Effects are part of a loaded document: SetPatch/load puts them into the Synth too.
    CHECK(s.load(back.doc).ok);
    CHECK(synth.effectsTailSeconds() > 2.0);
    CHECK(s.load(old.doc).ok && synth.effectsTailSeconds() == 0.0);
}

// Macros drive effect controls (SPEC-effekte section 9): commands, priority over automation, the value a macro makes, file round trip.
void testMacroBinding() {
    // The value a macro makes: linear, geometric for the Hz controls, rounded for switches and choices, clamped, either direction.
    CHECK(fxMacroValue(Fx::ReverbDecay, 1.0, 5.0, 0.5) == 3.0);
    CHECK(fxMacroValue(Fx::ReverbDecay, 5.0, 1.0, 0.25) == 4.0);  // lo > hi turns it around
    CHECK(fxMacroValue(Fx::ReverbDecay, 1.0, 5.0, 7.0) == 5.0 && fxMacroValue(Fx::ReverbDecay, 1.0, 5.0, -1.0) == 1.0);
    CHECK(fxMacroValue(Fx::ReverbOn, 0, 1, 0.49) == 0.0 && fxMacroValue(Fx::ReverbOn, 0, 1, 0.5) == 1.0);
    CHECK(fxMacroValue(Fx::DelayNote, 0, 12, 0.5) == 6.0 && fxMacroValue(Fx::DelayNote, 0, 12, 1.0) == 12.0);
    CHECK(fxMacroValue(Fx::DelayLowCut, 20, 20, 0.7) == 20.0);
    CHECK(std::fabs(fxMacroValue(Fx::DelayHighCut, 1000, 16000, 0.5) - 4000.0) < 1.0);  // geometric mean, not 8500
    CHECK(fxMacroValue(Fx::DelayHighCut, 1000, 20000, 0.0) == 1000.0 && fxMacroValue(Fx::DelayHighCut, 1000, 20000, 1.0) == 20000.0);

    Document d = fromPatchDef(kickPatch());
    PatchExchange ex;
    Session s(d, &ex);
    std::unique_ptr<Patch> first(ex.takePending());
    Synth synth;
    synth.prepare(kSr);
    s.setSynth(&synth);

    // Commands: values only (no recompile), validated, undoable, a no-op unbind changes nothing.
    CHECK(s.execute(SetSetting{Setting::ReverbOn, 1}).ok);
    const double tailOwn = synth.effectsTailSeconds();  // decay 2 s
    const uint64_t rev = s.revision();
    auto r = s.execute(BindEffectMacro{static_cast<int>(Fx::ReverbDecay), 1, 0.5f, 6.0f});
    CHECK(r.ok && r.changed && s.revision() == rev + 1 && ex.takePending() == nullptr);
    CHECK(s.document().fxMacroBindings.size() == 1 && usesEffects(s.document()));
    CHECK(s.execute(BindEffectMacro{static_cast<int>(Fx::ReverbDecay), 1, 0.5f, 6.0f}).changed == false);
    CHECK(s.execute(BindEffectMacro{-1, 0, 0.0f, 1.0f}).errors[0].code == "SQN-C012");
    CHECK(s.execute(BindEffectMacro{kFxCount, 0, 0.0f, 1.0f}).errors[0].code == "SQN-C012");
    CHECK(s.execute(BindEffectMacro{static_cast<int>(Fx::ReverbDecay), 8, 0.5f, 6.0f}).errors[0].code == "SQN-C012");
    CHECK(s.execute(BindEffectMacro{static_cast<int>(Fx::ReverbDecay), 0, NAN, 8.0f}).errors[0].code == "SQN-C010");
    CHECK(s.execute(BindEffectMacro{static_cast<int>(Fx::ReverbDecay), 0, 0.5f, 11.0f}).errors[0].code == "SQN-C011");  // beyond the control's range
    CHECK(s.execute(UnbindEffectMacro{kFxCount}).errors[0].code == "SQN-C012");
    CHECK(s.execute(UnbindEffectMacro{static_cast<int>(Fx::ChorusMix)}).changed == false);

    // The macro (m2 = index 1) sets the decay: 0.5 + m * 5.5 seconds; the tail follows it, the setting's own value (2 s) does not count.
    CHECK(s.execute(SetParam{ParamKind::Macro, 1, 0.0f}).ok);
    const double tailLow = synth.effectsTailSeconds();
    CHECK(s.execute(SetParam{ParamKind::Macro, 1, 1.0f}).ok);
    const double tailHigh = synth.effectsTailSeconds();
    CHECK(tailLow < tailOwn && tailOwn < tailHigh);
    // Priority over automation: the host moves the control, the Synth keeps the macro's value (the document keeps the host's value).
    synth.setEffect(Fx::ReverbDecay, 3.0f);
    CHECK(synth.effectsTailSeconds() == tailHigh);
    CHECK(s.execute(SetSetting{Setting::ReverbDecay, 9.0}).ok && synth.effectsTailSeconds() == tailHigh && s.document().setting(Setting::ReverbDecay) == 9.0);
    CHECK(effectiveSetting(s.document(), Setting::ReverbDecay) == 6.0);
    int mac = -1;
    CHECK(effectiveSetting(s.document(), Setting::ReverbDecay, &mac) == 6.0 && mac == 1);
    CHECK(effectiveSetting(s.document(), Setting::ReverbMix, &mac) == fxInfo(Fx::ReverbMix).def && mac == -1);
    // Unbound again: the control's own value (9 s) rules.
    CHECK(s.execute(UnbindEffectMacro{static_cast<int>(Fx::ReverbDecay)}).ok && s.document().fxMacroBindings.empty());
    CHECK(synth.effectsTailSeconds() > tailHigh);
    CHECK(s.undo().ok);  // the unbind
    CHECK(s.document().fxMacroBindings.size() == 1 && synth.effectsTailSeconds() == tailHigh);

    // A switch: the macro turns the effect on above one half; its host cost follows.
    CHECK(s.execute(UnbindEffectMacro{static_cast<int>(Fx::ReverbDecay)}).ok);
    CHECK(s.execute(SetSetting{Setting::ReverbOn, 0}).ok && s.execute(SetSetting{Setting::ReverbDecay, 2.0}).ok);
    CHECK(s.execute(BindEffectMacro{static_cast<int>(Fx::ReverbOn), 3, 0.0f, 1.0f}).ok);
    CHECK(s.execute(SetParam{ParamKind::Macro, 3, 0.4f}).ok && synth.effectsTailSeconds() == 0.0 && synth.effectsCostNs() == 0.0);
    CHECK(s.execute(SetParam{ParamKind::Macro, 3, 0.6f}).ok && synth.effectsTailSeconds() > 2.0 && synth.effectsCostNs() > 0.0);
    CHECK(s.status().cost.maxVoices <= cost::voicesAtRate(s.status().cost.costPerVoice, kSr));

    // File: format 3 even when every setting is default; the entry names the control; round trip is byte-identical.
    Document b = fromPatchDef(kickPatch());
    Session t(b, nullptr);
    CHECK(t.execute(BindMacro{0, 0, 0.0f, 1.0f}).ok);  // a knob binding next to it (written first)
    CHECK(has(t.save(), "\"formatVersion\": 2"));
    CHECK(t.execute(BindEffectMacro{static_cast<int>(Fx::DelayLowCut), 2, 20.0f, 1000.0f}).ok && t.execute(BindEffectMacro{static_cast<int>(Fx::ChorusMix), 0, 0.0f, 0.5f}).ok);
    const std::string text = t.save();
    CHECK(has(text, "\"formatVersion\": 3") && has(text, "\"setting\": \"chorus_mix\"") && has(text, "\"setting\": \"delay_lowcut_hz\", \"macro\": \"m3\""));
    CHECK(text.find("\"knob\": \"k1\"") < text.find("\"setting\": \"chorus_mix\"") && text.find("chorus_mix\"") < text.find("delay_lowcut_hz\""));
    const ParseResult back = parsePatch(text);
    CHECK(back.ok && back.warnings.empty() && back.doc == t.document() && serializePatch(back.doc) == text);
    CHECK(back.doc.fxMacroBindings.size() == 2 && back.doc.fxMacroBindings[0].fx == static_cast<int>(Fx::ChorusMix) && back.doc.fxMacroBindings[1].hi == 1000.0f);
    // Loading it into a Session with a Synth hands the binding to the Synth.
    Synth synth2;
    synth2.prepare(kSr);
    Session u(back.doc, nullptr);
    u.setSynth(&synth2);
    CHECK(u.execute(SetSetting{Setting::DelayOn, 1}).ok);
    // Old files: no binding, nothing changes. A binding to an effect in a format 2 file or with bad content is an error, not a silent change.
    auto swap = [](std::string x, const std::string& from, const std::string& to) {
        const size_t at = x.find(from);
        if (at == std::string::npos) std::printf("test bug: '%s' not found\n", from.c_str());
        else x.replace(at, from.size(), to);
        return x;
    };
    CHECK(!parsePatch(swap(text, "\"formatVersion\": 3", "\"formatVersion\": 2")).ok);
    CHECK(!parsePatch(swap(text, "chorus_mix", "chorus_wobble")).ok);
    CHECK(!parsePatch(swap(text, "\"chorus_mix\", \"macro\": \"m1\"", "\"chorus_mix\", \"macro\": \"m9\"")).ok);
    CHECK(!parsePatch(swap(text, "\"max\": 1000", "\"max\": 1001")).ok);  // beyond the control's range (20 .. 1000)
    CHECK(!parsePatch(swap(text, "{\"setting\": \"delay_lowcut_hz\"", "{\"setting\": \"chorus_mix\"")).ok);  // twice the same control
    CHECK(!parsePatch(swap(text, "{\"setting\": \"delay_lowcut_hz\"", "{\"knob\": \"k2\", \"setting\": \"delay_lowcut_hz\"")).ok);
    Document plainDoc = fromPatchDef(kickPatch());
    CHECK(serializePatch(plainDoc).find("setting\"") == std::string::npos && has(serializePatch(plainDoc), "\"formatVersion\": 1"));
    // A patch swap brings the new patch's bindings and drops the old ones.
    CHECK(u.load(plainDoc).ok && u.document().fxMacroBindings.empty());
}


// ---------------------------------------------------------------- measured: what the hand test 7.1 (chorus) and 7.3 (delay) listen for

// A small FFT (radix 2, in place) for the measurements below. n must be a power of two.
void fft(std::vector<std::complex<double>>& x) {
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<double> w(std::cos(-2.0 * 3.14159265358979323846 / static_cast<double>(len)), std::sin(-2.0 * 3.14159265358979323846 / static_cast<double>(len)));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> wk(1.0, 0.0);
            for (size_t k = 0; k < len / 2; ++k) {
                const std::complex<double> a = x[i + k], b = x[i + k + len / 2] * wk;
                x[i + k] = a + b;
                x[i + k + len / 2] = a - b;
                wk *= w;
            }
        }
    }
}

// Power spectrum (Hann window) of x[from, from + n): bin k is k * sr / n Hz.
std::vector<double> powerSpectrum(const std::vector<float>& x, size_t from, size_t n) {
    std::vector<std::complex<double>> c(n);
    for (size_t i = 0; i < n; ++i) c[i] = static_cast<double>(x[from + i]) * (0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(i) / static_cast<double>(n)));
    fft(c);
    std::vector<double> p(n / 2);
    for (size_t k = 0; k < p.size(); ++k) p[k] = std::norm(c[k]);
    return p;
}
double bandPower(const std::vector<double>& p, double lo, double hi, double sr) {
    const double hz = sr / (2.0 * static_cast<double>(p.size()));
    double s = 0;
    for (size_t k = 0; k < p.size(); ++k) {
        const double f = static_cast<double>(k) * hz;
        if (f >= lo && f < hi) s += p[k];
    }
    return s;
}

struct StereoSig {
    std::vector<float> l, r;
};
// Runs a mono signal (the same in both channels) through the chain in blocks of 480.
StereoSig throughChain(const FxValues& v, const std::vector<float>& in, double bpm = 120.0) {
    EffectsChain c;
    c.prepare(kSr);
    c.setBpm(bpm);
    c.setValues(v);
    StereoSig o{in, in};
    for (size_t at = 0; at < in.size(); at += 480) c.process(o.l.data() + at, o.r.data() + at, static_cast<int>(std::min<size_t>(480, in.size() - at)));
    return o;
}
std::vector<float> sineSum(std::initializer_list<std::pair<double, double>> partials, size_t n) {  // {Hz, amplitude}
    std::vector<float> x(n, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        double s = 0;
        for (const auto& p : partials) s += p.second * std::sin(2.0 * 3.14159265358979323846 * p.first * static_cast<double>(i) / kSr);
        x[i] = static_cast<float>(s);
    }
    return x;
}
// Side (L - R) against mid (L + R) in dB over x[from, to): 0 dB = fully wide, -inf = mono.
double sideToMidDb(const StereoSig& s, size_t from, size_t to) {
    double m = 0, d = 0;
    for (size_t i = from; i < std::min(to, s.l.size()); ++i) {
        const double a = s.l[i], b = s.r[i];
        m += (a + b) * (a + b);
        d += (a - b) * (a - b);
    }
    return 10.0 * std::log10(std::max(d, 1e-30) / std::max(m, 1e-30));
}
// The periods (in samples) of the rising zero crossings of x[from, to), with linear interpolation between samples.
std::vector<double> risingPeriods(const std::vector<float>& x, size_t from, size_t to) {
    std::vector<double> t, per;
    for (size_t i = std::max<size_t>(from, 1); i < std::min(to, x.size()); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) t.push_back(static_cast<double>(i - 1) + static_cast<double>(-x[i - 1]) / static_cast<double>(x[i] - x[i - 1]));
    for (size_t i = 1; i < t.size(); ++i) per.push_back(t[i] - t[i - 1]);
    return per;
}

void testChorusMeasured() {
    const size_t n = static_cast<size_t>(kSr) * 6;
    const size_t from = static_cast<size_t>(kSr) * 2;  // the chorus fades in over a few ms; judge the settled part
    const FxValues chorus = values({{Fx::ChorusOn, 1}});  // the defaults: mix 30 %, 0.6 Hz, depth 50 %
    // Wider: a mono chord has no side signal at all; with the chorus it has one that is clearly there, and it grows with depth.
    {
        const auto chord = sineSum({{220.0, 0.2}, {277.18, 0.2}, {329.63, 0.2}}, n);
        const StereoSig dry = throughChain(fxDefaults(), chord), wet = throughChain(chorus, chord);
        const double dryDb = sideToMidDb(dry, from, n), wetDb = sideToMidDb(wet, from, n);
        std::printf("  chorus: side against mid, off %.1f dB, default %.1f dB\n", dryDb, wetDb);
        CHECK(dryDb < -120.0);
        CHECK(wetDb > -24.0);
        const double shallow = sideToMidDb(throughChain(values({{Fx::ChorusOn, 1}, {Fx::ChorusMix, 1.0}, {Fx::ChorusDepth, 0.1}}), chord), from, n);
        const double deep = sideToMidDb(throughChain(values({{Fx::ChorusOn, 1}, {Fx::ChorusMix, 1.0}, {Fx::ChorusDepth, 0.9}}), chord), from, n);
        std::printf("  chorus: depth 0.1 -> side %.1f dB, depth 0.9 -> %.1f dB\n", shallow, deep);
        CHECK(deep > shallow + 3.0);  // depth is audible
        CHECK(allFinite(Out{wet.l, wet.r}));
    }
    // The settings a person would use: the defaults, and a stronger chorus. (At mix 100 % and depth 100 % the chorus is a wide
    // multi-voice vibrato; that is the effect, not noise, and a single tone can no longer be tracked there.)
    const FxValues strong = values({{Fx::ChorusOn, 1}, {Fx::ChorusMix, 0.5}, {Fx::ChorusDepth, 0.5}, {Fx::ChorusRate, 1.0}});
    const FxValues quick = values({{Fx::ChorusOn, 1}, {Fx::ChorusMix, 0.3}, {Fx::ChorusDepth, 0.5}, {Fx::ChorusRate, 2.0}});
    // No noise: a pure tone stays a pure tone. Everything outside a narrow band around it (the slow vibrato makes narrow sidebands)
    // is far below the tone.
    {
        const auto tone = sineSum({{1000.0, 0.5}}, n);
        for (const auto& cfg : {std::make_pair("default", chorus), std::make_pair("strong", strong)}) {
            const StereoSig o = throughChain(cfg.second, tone);
            const auto p = powerSpectrum(o.l, from, 32768);
            const double inBand = bandPower(p, 950.0, 1050.0, kSr), outside = bandPower(p, 20.0, 950.0, kSr) + bandPower(p, 1050.0, 22000.0, kSr);
            std::printf("  chorus %s: outside the tone %.1f dB\n", cfg.first, 10.0 * std::log10(outside / inBand));
            CHECK(10.0 * std::log10(outside / inBand) < -50.0);
        }
    }
    // No pitch jumps: the period of a held tone changes smoothly from one cycle to the next. A jump of the modulated delay of a
    // tenth of a sample would show as a step of the period above the limit; the real steps are ten times smaller.
    {
        const auto tone = sineSum({{1000.0, 0.5}}, n);
        // (A tone with the dry part in front: with the wet part as strong as the dry one the voices beat and the zero crossings of
        // the sum are no longer one per cycle, so this is measured for the dry-dominated settings.)
        for (const auto& cfg : {std::make_pair("default", chorus), std::make_pair("quick", quick)}) {
            const StereoSig o = throughChain(cfg.second, tone);
            for (const auto* ch : {&o.l, &o.r}) {
                const auto per = risingPeriods(*ch, from, n);
                double worst = 0, mean = 0;
                for (double q : per) mean += q;
                mean /= static_cast<double>(per.size());
                for (size_t i = 1; i < per.size(); ++i) worst = std::max(worst, std::fabs(per[i] - per[i - 1]) / mean);
                std::printf("  chorus %s: largest period step %.5f of a period (%zu periods)\n", cfg.first, worst, per.size());
                CHECK(per.size() > 3000 && worst < (std::strcmp(cfg.first, "default") == 0 ? 0.0005 : 0.004));  // a jump of one sample would be 0.02
            }
        }
    }
    // The rate is the rate: the side signal of a chord wobbles, and the wobble speed is proportional to the Rate setting (the beats between
    // the chord's tones and the modulated delays). Measured as the strongest frequency of the side signal's level, 10 ms steps.
    {
        const size_t N = static_cast<size_t>(kSr) * 12;
        const auto chord = sineSum({{220.0, 0.2}, {277.18, 0.2}, {329.63, 0.2}}, N);
        double ratio[3] = {};
        int i = 0;
        for (const double rate : {0.6, 1.0, 2.0}) {
            const StereoSig o = throughChain(values({{Fx::ChorusOn, 1}, {Fx::ChorusMix, 0.5}, {Fx::ChorusDepth, 0.3}, {Fx::ChorusRate, rate}}), chord);
            std::vector<std::complex<double>> e(1024);
            std::vector<double> env(1024);
            double mean = 0;
            for (size_t k = 0; k < 1024; ++k) {
                double sum = 0;
                const size_t at = 48000 + k * 480;
                for (size_t j = 0; j < 480 && at + j < N; ++j) sum += (static_cast<double>(o.l[at + j]) - o.r[at + j]) * (static_cast<double>(o.l[at + j]) - o.r[at + j]);
                env[k] = std::sqrt(sum / 480.0);
                mean += env[k] / 1024.0;
            }
            for (size_t k = 0; k < 1024; ++k) e[k] = (env[k] - mean) * (0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(k) / 1024.0));
            fft(e);
            double best = 0;
            size_t bk = 0;
            for (size_t k = 2; k < 200; ++k)
                if (std::norm(e[k]) > best) best = std::norm(e[k]), bk = k;
            const double wobbleHz = static_cast<double>(bk) * 100.0 / 1024.0;
            ratio[i++] = wobbleHz / rate;
            std::printf("  chorus rate %.1f Hz: the side signal wobbles at %.2f Hz (%.2f times the rate)\n", rate, wobbleHz, wobbleHz / rate);
        }
        for (double r : ratio) CHECK(r > 3.5 && r < 4.5);  // the same factor for every rate: the wobble follows the knob
    }
    // The bass stays in the middle: below about 120 Hz the width of the effect is pulled to the centre (SPEC-effekte 2), so a bass tone has
    // far less side signal than a tone above it, and its mono sum keeps its level.
    for (const auto& cfg : {std::make_pair("default", chorus), std::make_pair("strong", values({{Fx::ChorusOn, 1}, {Fx::ChorusMix, 0.6}, {Fx::ChorusDepth, 0.5}}))}) {
        const double b40 = sideToMidDb(throughChain(cfg.second, sineSum({{40.0, 0.4}}, n)), from, n);
        const double b60 = sideToMidDb(throughChain(cfg.second, sineSum({{60.0, 0.4}}, n)), from, n);
        const double high = sideToMidDb(throughChain(cfg.second, sineSum({{800.0, 0.4}}, n)), from, n);
        const StereoSig low = throughChain(cfg.second, sineSum({{60.0, 0.4}}, n));
        double monoSum = 0, left = 0;
        for (size_t k = from; k < n; ++k) monoSum += 0.25 * (static_cast<double>(low.l[k]) + low.r[k]) * (static_cast<double>(low.l[k]) + low.r[k]), left += static_cast<double>(low.l[k]) * low.l[k];
        const double monoLossDb = 10.0 * std::log10(monoSum / left);
        std::printf("  chorus %s: side against mid at 40 Hz %.1f dB, 60 Hz %.1f dB, 800 Hz %.1f dB; mono sum of 60 Hz %.2f dB\n", cfg.first, b40, b60, high, monoLossDb);
        CHECK(b60 < -20.0 && b40 < -20.0);
        CHECK(high > b60 + 10.0);
        CHECK(monoLossDb > -0.6);  // the bass does not thin out in mono
    }
}

// Energy of one echo: x[from, from + n) as a power spectrum: its total power and the share above 2 kHz.
struct EchoInfo {
    double power = 0, highShare = 0;
};
EchoInfo echoInfo(const std::vector<float>& x, size_t from, size_t n) {
    EchoInfo e;
    const auto p = powerSpectrum(x, from, n);
    const double all = bandPower(p, 0.0, 24000.0, kSr);
    e.power = all;
    e.highShare = bandPower(p, 2000.0, 24000.0, kSr) / std::max(all, 1e-30);
    return e;
}

void testDelayEchoes() {
    // A short noise burst (the same left and right) into a free-running delay of 250 ms, ping-pong, wet only. Echo k sits at k * 250 ms.
    const size_t T = 12000, win = 8192, len = T * 9;
    Rng rng(11);
    std::vector<float> burst(len, 0.0f);
    for (size_t i = 0; i < 600; ++i) burst[i] = static_cast<float>((rng.unit() * 2.0 - 1.0) * 0.5);
    auto base = [&](double fb, double pp, double highcut) {
        return values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1.0}, {Fx::DelaySync, 0}, {Fx::DelayTimeMs, 250}, {Fx::DelayFeedback, fb}, {Fx::DelayPingPong, pp}, {Fx::DelayHighCut, highcut}});
    };
    // Ping-pong: the echoes alternate between the channels (the dominant channel changes with every echo).
    {
        const StereoSig o = throughChain(base(0.6, 1, 3000), burst);
        int side[6] = {};
        for (int k = 1; k <= 5; ++k) {
            const size_t at = T * static_cast<size_t>(k) - 100;
            const double el = echoInfo(o.l, at, win).power, er = echoInfo(o.r, at, win).power;
            side[k] = el > 4.0 * er ? -1 : er > 4.0 * el ? 1 : 0;  // -1 left, 1 right, 0 no clear side
            std::printf("  ping-pong echo %d: left %.1f dB, right %.1f dB\n", k, db(std::sqrt(el)), db(std::sqrt(er)));
        }
        for (int k = 1; k <= 5; ++k) CHECK(side[k] != 0);
        for (int k = 2; k <= 5; ++k) CHECK(side[k] == -side[k - 1]);
    }
    // Without ping-pong the echoes stay in the middle (the same in both channels), so ping-pong really is what moves them.
    {
        const StereoSig o = throughChain(base(0.6, 0, 3000), burst);
        for (int k = 1; k <= 3; ++k) {
            const size_t at = T * static_cast<size_t>(k) - 100;
            const double el = echoInfo(o.l, at, win).power, er = echoInfo(o.r, at, win).power;
            CHECK(std::fabs(db(std::sqrt(el / er))) < 1.0);
        }
    }
    // Duller with every repeat: the share of the energy above 2 kHz falls from echo to echo (high cut 3 kHz in the feedback loop).
    // Also at the default high cut (6 kHz) it falls, only less.
    for (const double hc : {3000.0, 6000.0}) {
        const StereoSig o = throughChain(base(0.6, 1, hc), burst);
        double share[6] = {};
        for (int k = 1; k <= 5; ++k) {
            const size_t at = T * static_cast<size_t>(k) - 100;
            const EchoInfo a = echoInfo(o.l, at, win), b = echoInfo(o.r, at, win);
            share[k] = (a.highShare * a.power + b.highShare * b.power) / (a.power + b.power);
        }
        std::printf("  delay high cut %.0f Hz: share above 2 kHz per echo: %.3f %.3f %.3f %.3f %.3f\n", hc, share[1], share[2], share[3], share[4], share[5]);
        for (int k = 2; k <= 5; ++k) CHECK(share[k] < share[k - 1]);
        CHECK(share[5] < 0.7 * share[1]);
    }
    // The low cut takes the lows out of the echoes, and more with every repeat.
    {
        FxValues v = base(0.6, 1, 20000.0);
        v[static_cast<size_t>(Fx::DelayLowCut)] = 500.0f;
        const StereoSig o = throughChain(v, burst);
        double lowShare[4] = {};
        for (int k = 1; k <= 3; ++k) {
            const auto pl = powerSpectrum(o.l, T * static_cast<size_t>(k) - 100, win), pr = powerSpectrum(o.r, T * static_cast<size_t>(k) - 100, win);
            const double lowP = bandPower(pl, 0.0, 300.0, kSr) + bandPower(pr, 0.0, 300.0, kSr), all = bandPower(pl, 0.0, 24000.0, kSr) + bandPower(pr, 0.0, 24000.0, kSr);
            lowShare[k] = lowP / all;
        }
        std::printf("  delay low cut 500 Hz: share below 300 Hz per echo: %.4f %.4f %.4f\n", lowShare[1], lowShare[2], lowShare[3]);
        CHECK(lowShare[2] < lowShare[1] && lowShare[3] < lowShare[2]);
    }
    // Never rings up: with the feedback at the very top (the knob's end stop) and ping-pong on, every echo is quieter than the one
    // before, and the feedback range itself stays below 100 %.
    {
        CHECK(fxInfo(Fx::DelayFeedback).max < 1.0);
        const StereoSig o = throughChain(base(1.0 /* clamped to the maximum */, 1, 20000.0), burst);
        double prev = 1e9;
        for (int k = 1; k <= 8; ++k) {
            const size_t at = T * static_cast<size_t>(k) - 100;
            const double e = echoInfo(o.l, at, win).power + echoInfo(o.r, at, win).power;
            CHECK(e < prev);
            prev = e;
        }
    }
}

void testCost() {
    CHECK(cost::effectsNs(fxDefaults()) == 0.0);
    const FxValues one = values({{Fx::ReverbOn, 1}, {Fx::ReverbQuality, 0}}), two = values({{Fx::ReverbOn, 1}, {Fx::ReverbQuality, 2}});
    CHECK(cost::effectsNs(one) > 0.0 && cost::effectsNs(two) > cost::effectsNs(one));
    CHECK(cost::effectsNs(allOn()) > cost::effectsNs(values({{Fx::ReverbOn, 1}})));
    CHECK(cost::effectsNs(allOn()) < 0.1 * cost::kBudget);  // the effects stay a small part of the budget
    // The effects come off the budget: fewer (never zero) voices.
    const double c = 150.0;
    CHECK(cost::voicesAtRate(c, kSr, 0.0) == cost::voicesAtRate(c, kSr));
    CHECK(cost::voicesAtRate(c, kSr, cost::effectsNs(allOn())) <= cost::voicesAtRate(c, kSr, 0.0));
    CHECK(cost::voicesAtRate(c, kSr, 1e9) == 1);
    // The Synth uses it: a patch that fills the budget plays fewer voices with the reverb on.
    PatchDef heavy = kickPatch();
    heavy.skipCostRejection = true;
    heavy.unison = 1;
    Synth s;
    s.prepare(kSr);
    auto p = compilePatch(padPatch());
    CHECK(p.patch != nullptr);
    const double perVoice = p.patch->costPerVoice;
    s.setPatch(std::move(p.patch));
    s.setPolyphony(32);
    std::vector<float> l(64), r(64);
    s.process(l.data(), r.data(), 64);
    const int without = s.effectivePolyphony();
    CHECK(without == std::min(32, cost::voicesAtRate(perVoice, kSr)));
    setAll(s, allOn());
    s.process(l.data(), r.data(), 64);
    CHECK(s.effectivePolyphony() == std::min(32, cost::voicesAtRate(perVoice, kSr, s.effectsCostNs())));
    CHECK(s.effectivePolyphony() <= without && s.effectsCostNs() == cost::effectsNs(allOn()));
}

// Switching the delay on while a note is held: the delay line is fed with the 50 ms fade-in, so the first echo (one delay time later)
// fades in too and does not start with a hard edge.
void testDelayOnset() {
    Rig g;
    FxValues v = values({{Fx::DelayMix, 0.5}});
    setAll(g.s, v);
    g.s.noteOn(57, 0.8f);  // A3: 220 Hz
    Out o;
    std::vector<float> a(256), b(256);
    const int swBlk = 100;
    for (int blk = 0; blk < 300; ++blk) {
        if (blk == swBlk) g.s.setEffect(Fx::DelayOn, 1.0f);
        g.s.process(a.data(), b.data(), 256);
        o.add(a.data(), b.data(), 256);
    }
    const size_t sw = static_cast<size_t>(swBlk) * 256;
    const size_t echo = sw + static_cast<size_t>(0.25 * kSr);  // 1/8 at 120 bpm
    const double before = std::max(maxJump(o.l, 4000, sw), maxJump(o.r, 4000, sw));
    const double atEcho = std::max(maxJump(o.l, echo - 600, echo + 3000), maxJump(o.r, echo - 600, echo + 3000));
    std::printf("  delay switched on while held: largest step before %.4f, around the first echo %.4f\n", before, atEcho);
    CHECK(allFinite(o));
    CHECK(atEcho < 1.5 * before + 0.002);
}

// ---------------------------------------------------------------- macros and note values, measured in the audio (7.2, 7.13, 7.16, 7.17)

// A held sine (no release is reached): every step and every frequency in the output is known.
PatchDef sinePatch() {
    PatchDef p = tonePatch();
    p.slots[1].formula = "0.4 * sin1(ph)";
    return p;
}

// A synth driven by a Session, like the plugin: commands go to the document, the Synth follows. 256 samples per block.
struct Played {
    PatchExchange ex;
    Rig g;
    Session s;
    Out o;
    explicit Played(const Document& d = fromPatchDef(sinePatch())) : g(kSr, sinePatch()), s(d, &ex) {
        g.s.attachExchange(&ex);
        s.setSynth(&g.s);
        g.s.noteOn(57, 0.8f);  // A3: 220 Hz
    }
    void run(int blocks) {
        std::vector<float> a(256), b(256);
        for (int i = 0; i < blocks; ++i) {
            g.s.process(a.data(), b.data(), 256);
            o.add(a.data(), b.data(), 256);
        }
    }
    bool set(Setting what, double v) { return s.execute(SetSetting{what, v}).ok; }
    bool bind(Fx f, int macro, float lo, float hi) { return s.execute(BindEffectMacro{static_cast<int>(f), macro, lo, hi}).ok; }
    bool macro(int i, double v) { return s.execute(SetParam{ParamKind::Macro, i, static_cast<float>(v)}).ok; }
    // Moves macro i from `from` to `to`, one step per block.
    void sweep(int i, double from, double to, int blocks) {
        for (int k = 1; k <= blocks; ++k) {
            macro(i, from + (to - from) * k / blocks);
            run(1);
        }
    }
    double step(size_t a, size_t b) const { return std::max(maxJump(o.l, a, b), maxJump(o.r, a, b)); }
    size_t size() const { return o.l.size(); }
};

double maxDifference(const Out& x, const Out& y, size_t a, size_t b) {
    double m = 0;
    for (size_t i = a; i < b; ++i) m = std::max({m, static_cast<double>(std::fabs(x.l[i] - y.l[i])), static_cast<double>(std::fabs(x.r[i] - y.r[i]))});
    return m;
}

// The smallest share of the energy within 220 Hz +- 50 Hz in any window of 4096 samples from `from` on. A tone that changes its
// pitch (a delay time that glides instead of crossfading) leaves this band.
double toneShare(const std::vector<float>& x, size_t from, size_t to) {
    double worst = 1.0;
    for (size_t at = from; at + 4096 <= to; at += 1024) {
        const std::vector<double> p = powerSpectrum(x, at, 4096);
        worst = std::min(worst, bandPower(p, 170.0, 270.0, kSr) / (bandPower(p, 0.0, kSr, kSr) + 1e-30));
    }
    return worst;
}

// Changing the note value while the echoes sound (7.2): no click and no change of the echo's pitch.
void testNoteValuePitch() {
    Played p;
    CHECK(p.set(Setting::DelayOn, 1) && p.set(Setting::DelayMix, 1) && p.set(Setting::DelayFeedback, 0) && p.set(Setting::DelayNote, 5));
    p.run(500);  // longer than the longest delay used here, so that every tap reads a sounding tone
    const size_t from = p.size();
    const double steady = p.step(from - 9600, from);
    for (double note : {10.0, 5.0, 2.0, 8.0, 3.0, 5.0}) {  // 1/8, 1/4., 1/8, 1/16, 1/4, 1/8T, 1/8
        CHECK(p.set(Setting::DelayNote, note));
        p.run(60);
    }
    const double ratio = p.step(from, p.size()) / steady, share = toneShare(p.o.l, from - 4096, p.size());
    std::printf("  note value changes: largest step %.2f x of the steady echo, smallest energy share at 220 Hz %.4f\n", ratio, share);
    CHECK(steady > 0.001);
    CHECK(ratio < 1.2);
    CHECK(share > 0.99);
}

// Reverb Mix bound to a macro (7.13): the sound is that of the mix the macro stands for, while the note plays.
void testMacroMixAudio() {
    Played bound, dry, half, wet;
    for (Played* p : {&bound, &dry, &half, &wet}) CHECK(p->set(Setting::ReverbOn, 1));
    CHECK(dry.set(Setting::ReverbMix, 0) && half.set(Setting::ReverbMix, 0.5) && wet.set(Setting::ReverbMix, 1));
    CHECK(bound.macro(0, 0.0) && bound.bind(Fx::ReverbMix, 0, 0.0f, 1.0f));
    for (Played* p : {&bound, &dry, &half, &wet}) p->run(200);
    const Played* expect[] = {&dry, &half, &wet, &dry};
    const double at[] = {0.0, 0.5, 1.0, 0.0};
    for (int k = 0; k < 4; ++k) {
        CHECK(bound.macro(0, at[k]));
        for (Played* p : {&bound, &dry, &half, &wet}) p->run(200);
        const size_t b = bound.size(), a = b - 9600;
        const double d = maxDifference(bound.o, expect[k]->o, a, b);
        std::printf("  macro %.1f: difference to the fixed mix %.1e, to the dry sound %.3f\n", at[k], d, maxDifference(bound.o, dry.o, a, b));
        CHECK(d < 1e-4);
    }
    const size_t b = wet.size(), a = b - 9600;
    CHECK(maxDifference(wet.o, dry.o, a, b) > 0.02 && maxDifference(half.o, dry.o, a, b) > 0.02 && maxDifference(half.o, wet.o, a, b) > 0.02);

    // 7.15: automation of the bound control (it writes the control's own value) does not change the sound; disconnected, the own value counts.
    for (const double v : {1.0, 0.3, 1.0}) {
        CHECK(bound.set(Setting::ReverbMix, v));
        for (Played* p : {&bound, &dry, &half, &wet}) p->run(200);
        const size_t e = bound.size();
        CHECK(maxDifference(bound.o, dry.o, e - 200 * 256, e) < 1e-4);
    }
    CHECK(bound.s.execute(UnbindEffectMacro{static_cast<int>(Fx::ReverbMix)}).ok);
    for (Played* p : {&bound, &dry, &half, &wet}) p->run(200);
    CHECK(maxDifference(bound.o, wet.o, bound.size() - 9600, bound.size()) < 1e-4);
}

// How far x[from, to) is from a clean 220 Hz sine: the largest second difference against that of a sine with the same peak.
// Levels may rise and fall while effects fade; a step or a cut of size d shows as a second difference of about d.
double kinks(const std::vector<float>& x, size_t from, size_t to) {
    double d2 = 0;
    for (size_t i = from; i < to; ++i) d2 = std::max(d2, std::fabs(static_cast<double>(x[i]) - 2.0 * x[i - 1] + x[i - 2]));
    const double w = 6.283185307 * 220.0 / kSr;
    return d2 / (w * w * peak(x, from, to));
}
// A clean sine is 1. The dry/wet smoother (20 ms, one pole) starts with a kink of its own when a level has to move; over the
// full range that adds at most this much. A step or a cut is far above it.
const double kKinkLimit = 1.0 + 1.0 / (0.02 * kSr * std::pow(6.283185307 * 220.0 / kSr, 2.0));

// A switch and a choice through their macros while the note plays (7.16).
void testMacroSwitchAudio() {
    // "Reverb On": flips at the middle of the macro, fading.
    for (double mix : {1.0, fxInfo(Fx::ReverbMix).def}) {
        Played p, dry;
        CHECK(p.set(Setting::ReverbMix, mix) && p.macro(1, 0.0) && p.bind(Fx::ReverbOn, 1, 0.0f, 1.0f));
        p.run(100), dry.run(100);
        p.sweep(1, 0.0, 0.49, 50), dry.run(50);
        CHECK(maxDifference(p.o, dry.o, 0, p.size()) == 0.0);  // below the middle: off
        const size_t on = p.size();
        p.sweep(1, 0.49, 1.0, 50);
        p.run(350);
        const double onStep = p.step(p.size() - 9600, p.size());
        const size_t off = p.size();
        dry.run(400);
        CHECK(maxDifference(p.o, dry.o, off - 9600, off) > 0.01);  // above the middle: on
        p.sweep(1, 1.0, 0.0, 50);
        p.run(100), dry.run(150);
        CHECK(maxDifference(p.o, dry.o, p.size() - 9600, p.size()) < 1e-4);
        const double ratio = p.step(on, p.size()) / std::max(dry.step(on - 9600, on), onStep);
        const double kink = std::max(kinks(p.o.l, on, p.size()), kinks(p.o.r, on, p.size()));
        std::printf("  macro switches the reverb on and off, mix %.2f: largest step %.2f x, second difference %.2f x\n", mix, ratio, kink);
        CHECK(ratio < 1.3);
        CHECK(kink < kKinkLimit);
    }
    // "Delay Note" over its whole range, up and down, slowly.
    Played p;
    CHECK(p.set(Setting::DelayOn, 1) && p.set(Setting::DelayMix, 1) && p.set(Setting::DelayFeedback, 0));
    CHECK(p.macro(2, 0.0) && p.bind(Fx::DelayNote, 2, 0.0f, static_cast<float>(kDelayNoteCount - 1)));
    p.run(500);  // longer than the longest note value (2 s)
    const size_t from = p.size();
    const double steady = p.step(from - 9600, from);
    Out before = p.o;
    p.sweep(2, 0.0, 1.0, 750);
    p.run(200);
    p.sweep(2, 1.0, 0.0, 750);
    const double ratio = p.step(from, p.size()) / steady, share = toneShare(p.o.l, from - 4096, p.size());
    std::printf("  macro steps through the note values: largest step %.2f x, smallest energy share at 220 Hz %.4f\n", ratio, share);
    CHECK(steady > 0.001);
    CHECK(ratio < 1.2);
    CHECK(share > 0.99);
}

// Saved and loaded again, and a change to a patch with other bindings while the note plays (7.17).
void testMacroState() {
    // A soft attack: a patch change restarts the held note, and a sine with a hard onset would have a kink of its own.
    PatchDef soft = sinePatch();
    soft.slots[0].formula = "smoothstep(0.0, 0.02, t)";
    const Document softDoc = fromPatchDef(soft);
    Played a(softDoc);
    CHECK(a.set(Setting::ReverbOn, 1) && a.set(Setting::DelayOn, 1));
    CHECK(a.bind(Fx::ReverbMix, 0, 0.1f, 0.9f) && a.bind(Fx::DelayMix, 1, 0.0f, 0.8f));
    CHECK(a.macro(0, 0.75) && a.macro(1, 0.25));
    const std::string saved = a.s.save();  // the plugin state is exactly this text (getStateInformation)
    Played b;
    CHECK(b.s.loadFromBytes(saved).ok);
    CHECK(b.s.document().macros == a.s.document().macros && b.s.document().fxMacroBindings == a.s.document().fxMacroBindings);
    CHECK(b.s.document().macros[0].value == 0.75f && b.s.document().macros[1].value == 0.25f);
    // It also sounds the same: two fresh synths, one with the original document, one with the loaded one.
    Played c(a.s.document()), d(b.s.document());
    c.run(200), d.run(200);
    CHECK(c.o == d.o);
    Played dry(softDoc);
    dry.run(200);
    CHECK(maxDifference(c.o, dry.o, 24000, c.size()) > 0.01);

    // The other patch: Chorus Mix on macro 1, Delay Mix on macro 3, the reverb off.
    Played other(softDoc);
    CHECK(other.set(Setting::ChorusOn, 1) && other.set(Setting::DelayOn, 1) && other.set(Setting::DelayNote, 8));
    CHECK(other.bind(Fx::ChorusMix, 0, 0.2f, 1.0f) && other.bind(Fx::DelayMix, 2, 0.0f, 1.0f));
    CHECK(other.macro(0, 1.0) && other.macro(2, 0.9));
    const Document next = other.s.document();
    c.run(200);
    for (int round = 0; round < 2; ++round) {
        const Document& to = round == 0 ? next : a.s.document();
        const size_t at = c.size();
        CHECK(c.s.load(to).ok);
        c.run(300);  // shorter than the reverb's ring-out: in the second round it is switched on again while it still rings
        const double kink = std::max(kinks(c.o.l, at, c.size()), kinks(c.o.r, at, c.size()));
        std::printf("  patch change %d with other effect bindings: second difference %.2f x of a clean 220 Hz sine\n", round, kink);
        CHECK(kink < kKinkLimit);
        CHECK(c.s.document().fxMacroBindings == to.fxMacroBindings);
        if (round != 0) continue;
        // The new bindings drive the sound, the old ones are gone.
        Played same(c.s.document()), moved(c.s.document()), old(c.s.document());
        CHECK(moved.macro(2, 0.0) && old.macro(1, 1.0));
        same.run(300), moved.run(300), old.run(300);
        CHECK(maxDifference(same.o, moved.o, 48000, same.size()) > 0.01);
        CHECK(same.o == old.o);
    }
}

// The Hz shown for the delay cuts is where they cut (7.18): an impulse, the second echo against the first one is one pass through the
// filters. At the displayed frequency it is 3 dB down (within what a one-pole filter at 48 kHz gives), far inside the passband it is not.
void testCutFrequencyShown() {
    const auto gainAt = [](Fx which, double cutHz, double atHz) {
        EffectsChain c;
        c.prepare(kSr);
        FxValues v = values({{Fx::DelayOn, 1}, {Fx::DelayMix, 1}, {Fx::DelaySync, 0}, {Fx::DelayTimeMs, 100}, {Fx::DelayFeedback, 0.5}, {Fx::DelayLowCut, 20}, {Fx::DelayHighCut, 20000}});
        v[static_cast<size_t>(which)] = static_cast<float>(cutHz);
        c.setValues(v);
        std::vector<float> l(48000 + 14400), r(l.size());
        l[48000] = r[48000] = 0.5f;
        c.process(l.data(), r.data(), static_cast<int>(l.size()));
        const auto level = [&](size_t from) {
            double re = 0, im = 0;
            for (size_t i = 0; i < 4700; ++i) {
                const double w = 6.283185307179586 * atHz * static_cast<double>(i) / kSr;
                re += l[from + i] * std::cos(w);
                im -= l[from + i] * std::sin(w);
            }
            return std::sqrt(re * re + im * im);
        };
        return level(48000 + 9600 - 50) / level(48000 + 4800 - 50) / 0.5;  // without the feedback factor
    };
    for (const double hz : {200.0, 800.0}) {
        const double at = gainAt(Fx::DelayLowCut, hz, hz), above = gainAt(Fx::DelayLowCut, hz, 8.0 * hz);
        std::printf("  delay low cut %.0f Hz: gain per echo %.3f at it, %.3f three octaves above\n", hz, at, above);
        CHECK(std::fabs(at - 0.707) < 0.06 && above > 0.9);  // 8x the cut, less the 20 kHz high cut at its top
    }
    for (const double hz : {2000.0, 5000.0}) {
        const double at = gainAt(Fx::DelayHighCut, hz, hz), below = gainAt(Fx::DelayHighCut, hz, hz / 8.0);
        std::printf("  delay high cut %.0f Hz: gain per echo %.3f at it, %.3f three octaves below\n", hz, at, below);
        CHECK(std::fabs(at - 0.707) < 0.06 && below > 0.93);
    }
}

}  // namespace

int main() {
    testTables();
    SQN_COVERS ("P2-7.7");
    testBypass();
    SQN_COVERS_END ();
    testBlockSizes();
    testFuzz();
    testTails();
    SQN_COVERS ("P2-7.2", "P2-7.5", "P2-7.7");
    testSwitching();
    testDelayOnset();
    SQN_COVERS ("P2-7.5");
    testReverbQuality();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.7");
    testSwitchOn();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.6", "P2-7.7");
    testPresetChange();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.2");
    testSync();
    SQN_COVERS_END ();
    testLevel();
    SQN_COVERS ("P2-7.1");
    testChorusMeasured();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.3");
    testDelayEchoes();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.2");
    testNoteValuePitch();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.13", "P2-7.15");
    testMacroMixAudio();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.16");
    testMacroSwitchAudio();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.17");
    testMacroState();
    SQN_COVERS_END ();
    testDocumentAndFile();
    SQN_COVERS ("P2-7.15", "P2-7.16", "P2-7.17", "P2-7.18");
    testMacroBinding();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-7.18");
    testCutFrequencyShown();
    SQN_COVERS_END ();
    testCost();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
