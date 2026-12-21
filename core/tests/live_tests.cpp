// Tests for the live markers (core/include/sqn/live.h): the snapshot the audio thread writes and the UI reads.
// Same style as voices_tests.cpp: no framework, a check macro, non-zero exit code on failure.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

#include "sqn/engine.h"
#include "sqn/live.h"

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

PatchDef probe() {
    PatchDef p;
    p.name = "probe";
    p.slots = {{Role::Amp, "gate + (1 - gate) * exp(-t_off * 2)"}, {Role::Osc, "0.3 * sin1(ph)", -1}};
    return p;
}

struct Rig {
    Synth synth;
    std::vector<float> l = std::vector<float>(4096), r = std::vector<float>(4096);
    explicit Rig(const PatchDef& d = probe()) {
        synth.prepare(kSr);
        synth.setPatch(compilePatch(d).patch);
    }
    void run(int samples, const std::vector<MidiEvent>& ev = {}) {
        synth.process(l.data(), r.data(), samples, nullptr, ev.data(), static_cast<int>(ev.size()));
    }
    LiveState state() {
        LiveState s;
        CHECK(synth.live().read(s));
        return s;
    }
};
MidiEvent on(int note, int offset = 0) { return {offset, T::NoteOn, note, 0.8f}; }
MidiEvent off(int note, int offset = 0) { return {offset, T::NoteOff, note, 0.0f}; }

void writerReaderConsistency() {
    // One writer, one reader: every state the reader accepts is one the writer wrote whole (all fields from the same publish).
    LiveSnapshot snap;
    std::atomic<bool> stop{false};
    std::atomic<int> torn{0}, reads{0};
    std::thread reader([&] {
        while (!stop.load()) {
            LiveState s;
            if (!snap.read(s)) continue;
            ++reads;
            const uint32_t k = s.serial;
            bool ok = s.count == k % 5 && s.beat == static_cast<double>(k) * 0.5;
            for (uint32_t i = 0; i < s.count && ok; ++i)
                ok = s.voice[i].id == k + i && s.voice[i].note == static_cast<int>(k) + 3 && s.voice[i].t == static_cast<float>(k) &&
                     s.voice[i].level == static_cast<float>(k) * 2.0f;
            if (!ok) ++torn;
        }
    });
    for (uint32_t k = 1; k <= 300000; ++k) {
        LiveState s;
        s.serial = k;
        s.count = k % 5 > kLiveMaxVoices ? kLiveMaxVoices : k % 5;
        s.beat = static_cast<double>(k) * 0.5;
        for (uint32_t i = 0; i < s.count; ++i) {
            s.voice[i].id = k + i;
            s.voice[i].note = static_cast<int>(k) + 3;
            s.voice[i].t = static_cast<float>(k);
            s.voice[i].level = static_cast<float>(k) * 2.0f;
        }
        snap.publish(s);
    }
    stop = true;
    reader.join();
    CHECK(torn.load() == 0);
    CHECK(reads.load() > 0);
    LiveState last;
    CHECK(snap.read(last) && last.serial == 300000u);
}

void emptyAndFirstNote() {
    auto pg = std::make_unique<Rig>();
    Rig& g = *pg;
    g.run(256);
    CHECK(g.state().count == 0);
    g.run(256, {on(60)});
    auto s = g.state();
    CHECK(s.count == 1 && s.voice[0].note == 60 && s.voice[0].gate == 1);
    CHECK(s.voice[0].t > 0.0f && s.voice[0].tOff == 0.0f);
    CHECK(std::fabs(s.voice[0].t - 256.0 / kSr) < 1e-6);
    CHECK(s.voice[0].level > 0.99f);
}

void atMostFourNewestFirst() {
    auto pg = std::make_unique<Rig>();
    Rig& g = *pg;
    std::vector<uint32_t> ids;
    for (int i = 0; i < 6; ++i) {
        g.run(128, {on(60 + i)});
        ids.push_back(g.state().voice[0].id);
    }
    auto s = g.state();
    CHECK(s.count == kLiveMaxVoices);
    CHECK(s.voice[0].note == 65 && s.voice[1].note == 64 && s.voice[2].note == 63 && s.voice[3].note == 62);
    CHECK(s.voice[0].id > s.voice[1].id && s.voice[1].id > s.voice[2].id && s.voice[2].id > s.voice[3].id);
    CHECK(s.voice[0].t < s.voice[1].t && s.voice[1].t < s.voice[3].t);  // newest has run the shortest
    CHECK(s.voice[0].id == ids[5]);
}

void releaseMovesIntoRelease() {
    auto pg = std::make_unique<Rig>();
    Rig& g = *pg;
    g.run(2400, {on(60)});
    g.run(2400, {off(60)});
    auto s = g.state();
    CHECK(s.count == 1 && s.voice[0].gate == 0);
    CHECK(s.voice[0].tOff > 0.0f && s.voice[0].tOff < s.voice[0].t);
    CHECK(s.voice[0].level < 1.0f && s.voice[0].level > 0.0f);  // exp(-t_off * 2) after 50 ms
    const float first = s.voice[0].tOff;
    g.run(2400);
    s = g.state();
    CHECK(s.voice[0].tOff > first);
    for (int i = 0; i < 1200 && g.state().count > 0; ++i) g.run(512);  // the release ends, the voice goes
    CHECK(g.state().count == 0);
}

void unisonIsOneMarker() {
    PatchDef p = probe();
    p.unison = 4;
    p.unisonDetuneCents = 10.0f;
    auto pg = std::make_unique<Rig>(p);
    Rig& g = *pg;
    g.run(256, {on(60)});
    CHECK(g.synth.activeVoices() == 4);
    CHECK(g.state().count == 1);
    g.run(256, {on(64)});
    auto s = g.state();
    CHECK(s.count == 2 && s.voice[0].note == 64 && s.voice[1].note == 60);
}

void soundDoesNotDependOnIt() {
    // The writer only reads: two runs, one with a reader hammering the snapshot, give the same samples.
    auto pa = std::make_unique<Rig>(), pb = std::make_unique<Rig>();  // a Synth is large: not twice on the stack
    Rig &a = *pa, &b = *pb;
    std::vector<float> ra, rb;
    for (int blk = 0; blk < 50; ++blk) {
        const std::vector<MidiEvent> ev = blk == 0 ? std::vector<MidiEvent>{on(60), on(67)} : blk == 20 ? std::vector<MidiEvent>{off(60)} : std::vector<MidiEvent>{};
        a.run(256, ev);
        b.run(256, ev);
        LiveState s;
        (void)b.synth.live().read(s);
        ra.insert(ra.end(), a.l.begin(), a.l.begin() + 256);
        rb.insert(rb.end(), b.l.begin(), b.l.begin() + 256);
    }
    CHECK(ra == rb);
}
}  // namespace

int main() {
    writerReaderConsistency();
    emptyAndFirstNote();
    atMostFourNewestFirst();
    releaseMovesIntoRelease();
    unisonIsOneMarker();
    soundDoesNotDependOnIt();
    std::printf("live tests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
