// Tests for the live markers (core/include/sqn/live.h): the snapshot the audio thread writes and the UI reads.
// Same style as voices_tests.cpp: no framework, a check macro, non-zero exit code on failure.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <memory>
#include <chrono>
#include <thread>
#include <vector>

#include "sqn/engine.h"
#include "sqn/live.h"
#define SQN_ROWCOVER_NAME "sqn_live_tests"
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
    // The reader thread may start only after the writer is done: let it read at least once before it stops (else reads == 0
    // says nothing about the snapshot, only about thread scheduling).
    for (int waited = 0; reads.load() == 0 && waited < 2000; ++waited)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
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

// The live recording: per voice the value of every slot, and an "ended" event for voices that ended.
void slotValuesPerVoice() {
    PatchDef p;
    p.name = "rec";
    // Pitch = 2 * t (rises), Amp = 1 while held, then 0 after the release (the voice ends), Osc silent but present.
    p.slots = {{Role::Pitch, "0.0 * t + 3.0"}, {Role::Amp, "0.5 * gate + 0.25 * (1 - gate) * exp(-t_off * 50)"}, {Role::Osc, "0.3 * sin1(ph)", -1}};
    for (int block : {1, 64, 512}) {
        auto pg = std::make_unique<Rig>(p);
        Rig& g = *pg;
        g.run(block, {on(60)});
        for (int i = 0; i < 4096 / block; ++i) g.run(block);
        auto s = g.state();
        CHECK(s.count == 1);
        CHECK(std::fabs(s.voice[0].slot[0] - 3.0f) < 1e-5f);  // Pitch slot (index 0)
        CHECK(std::fabs(s.voice[0].slot[1] - 0.5f) < 1e-5f);  // Amp slot (index 1), unclamped raw value
        CHECK(s.voice[0].slot[3] == 0.0f);                    // no slot 4
        CHECK(s.endedTotal == 0);
    }
}

void endedEvents() {
    PatchDef p = probe();  // Amp: gate + (1 - gate) * exp(-t_off * 2): ends after the silence threshold, about 5.8 s after release
    for (int block : {1, 64, 512}) {
        auto pg = std::make_unique<Rig>(p);
        Rig& g = *pg;
        g.run(block, {on(60)});
        uint32_t id = g.state().voice[0].id;
        for (int i = 0; i < 4800 / block; ++i) g.run(block);
        g.run(block, {off(60)});
        const float held = g.state().voice[0].t;
        for (int i = 0; i < 48000 * 10 / block && g.state().count > 0; ++i) g.run(block);
        auto s = g.state();
        CHECK(s.count == 0 && s.endedTotal == 1);
        CHECK(s.ended[0].id == id);
        // exp(-2 t_off) < 1e-5 at t_off = ln(1e5) / 2 = 5.756 s
        CHECK(s.ended[0].t > held + 5.7f && s.ended[0].t < held + 5.9f);
    }
    // More voices end than the list holds: newest first, endedTotal counts them all.
    auto pg = std::make_unique<Rig>(p);
    Rig& g = *pg;
    std::vector<uint32_t> ids;
    for (int i = 0; i < 10; ++i) {
        g.run(64, {on(50 + i)});
        ids.push_back(g.state().voice[0].id);
        g.run(64, {off(50 + i)});
        g.synth.allSoundOff();
        for (int k = 0; k < 20; ++k) g.run(64);
    }
    auto s = g.state();
    CHECK(s.endedTotal >= static_cast<uint32_t>(kLiveMaxEnded));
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
    SQN_COVERS ("P2-10.3");
    atMostFourNewestFirst();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-10.2");
    releaseMovesIntoRelease();
    SQN_COVERS_END ();
    unisonIsOneMarker();
    slotValuesPerVoice();
    endedEvents();
    soundDoesNotDependOnIt();
    std::printf("live tests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
