// A whole patch changes while notes sound (SPEC-presetverwaltung 9.1): sounding and releasing voices fade out in 10 ms,
// held keys (pedal included) restart with the new patch, effect tails ring on. A formula edit keeps the old behaviour,
// except that a newer version never waits for an old note.
// Most checks compare with a fresh Synth that plays the new patch from the restart point. The limiter is off, so the
// output stage is linear and the only difference left is the tail of its DC filter (see onlyDcLeft).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "sqn/document.h"
#include "sqn/engine.h"
#include "sqn/session.h"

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

#define SQN_ROWCOVER_NAME "sqn_patch_change_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

namespace {

using namespace sqn;
using T = MidiEvent::Type;

constexpr double kSr = 48000.0;
constexpr int kFade = 480;  // 10 ms at 48 kHz
constexpr int kBlock = 64;

// An Osc with a gate envelope and a release. `ratio` makes every version a different sound.
PatchDef tone(double ratio, double level = 0.2, const char* amp = "gate + (1 - gate) * exp(-t_off * 4.0)") {
    PatchDef p;
    p.name = "tone";
    p.slots = {{Role::Amp, amp}, {Role::Osc, std::to_string(level) + " * sin1(" + std::to_string(ratio) + " * ph)", -1}};
    return p;
}

std::unique_ptr<Patch> build(const PatchDef& d) {
    PatchCompileResult r = compilePatch(d);
    if (!r.patch) {
        ++gFailures;
        std::printf("FAIL patch does not compile\n");
    }
    return std::move(r.patch);
}

MidiEvent ev(T type, int note = 0, float value = 0.0f) {
    MidiEvent e;
    e.type = type;
    e.note = note;
    e.value = value;
    return e;
}
MidiEvent on(int note, float vel = 0.8f) { return ev(T::NoteOn, note, vel); }
MidiEvent off(int note) { return ev(T::NoteOff, note); }
MidiEvent pedal(bool down) { return ev(T::Sustain, 0, down ? 127.0f : 0.0f); }

// One Synth with its exchange, the left channel recorded.
struct Rig {
    PatchExchange exchange;
    Synth synth;
    std::vector<float> out;
    explicit Rig(const PatchDef& d, int pool = kVoicePool) : synth(pool) {
        synth.prepare(kSr);
        synth.setLimiterEnabled(false);
        synth.attachExchange(&exchange);
        synth.setPatch(build(d));
    }
    void publish(const PatchDef& d, bool whole) { exchange.publish(build(d), whole); }
    // Renders n samples; the events apply at the first one.
    void run(int n, std::vector<MidiEvent> events = {}, int block = kBlock) {
        std::vector<float> l(static_cast<size_t>(block)), r(static_cast<size_t>(block));
        for (int done = 0; done < n;) {
            const int c = std::min(block, n - done);
            synth.process(l.data(), r.data(), c, nullptr, events.data(), static_cast<int>(events.size()));
            events.clear();
            for (int i = 0; i < c; ++i) {
                if (!std::isfinite(l[static_cast<size_t>(i)]) || !std::isfinite(r[static_cast<size_t>(i)])) ++gFailures;
                out.push_back(l[static_cast<size_t>(i)]);
            }
            done += c;
        }
    }
    VoiceInfo first() const {  // the lowest of them, a silent VoiceInfo if there is none
        const auto v = playing();
        return v.empty() ? VoiceInfo{} : v.front();
    }
    std::vector<VoiceInfo> playing() const {  // sounding voices that are not on their way out, by note
        std::vector<VoiceInfo> v2;
        for (int i = 0; i < synth.voicePoolSize(); ++i) {
            const VoiceInfo v = synth.voiceInfo(i);
            if (v.active && !v.fading) v2.push_back(v);
        }
        std::sort(v2.begin(), v2.end(), [](const VoiceInfo& a, const VoiceInfo& b) { return a.note < b.note; });
        return v2;
    }
};

std::vector<int> notesOf(const Rig& r) {
    std::vector<int> n;
    for (const VoiceInfo& v : r.playing()) n.push_back(v.note);
    return n;
}

// The output of a fresh Synth that plays `d` and gets `events` at sample 0.
std::vector<float> fresh(const PatchDef& d, std::vector<MidiEvent> events, int n) {
    Rig r(d);
    r.run(n, std::move(events));
    return r.out;
}

// From sample `from` on, x (read from `start`) must be `ref` plus at most what the DC filter still remembers of the old
// sound: a difference that shrinks by the filter's factor r = 1 - 2 pi 5 / sr per sample and does nothing else.
bool onlyDcLeft(const std::vector<float>& x, size_t start, const std::vector<float>& ref, size_t from, size_t len) {
    const double r = 1.0 - 2.0 * 3.14159265358979 * 5.0 / kSr;
    double prev = 0.0, worst = 0.0, size = 0.0;
    for (size_t i = from; i < len; ++i) {
        const double d = static_cast<double>(x[start + i]) - ref[i];
        if (i > from) worst = std::max(worst, std::fabs(d - r * prev));
        size = std::max(size, std::fabs(d));
        prev = d;
    }
    return worst <= 2e-6 && size <= 0.02;
}

double maxStep(const std::vector<float>& x, size_t a, size_t b) {
    double m = 0.0;
    for (size_t i = a + 1; i < b; ++i) m = std::max(m, std::fabs(static_cast<double>(x[i]) - x[i - 1]));
    return m;
}
double peak(const std::vector<float>& x, size_t a, size_t b) {
    double m = 0.0;
    for (size_t i = a; i < b; ++i) m = std::max(m, std::fabs(static_cast<double>(x[i])));
    return m;
}

// ----------------------------------------------------------------

// Several whole-patch changes under one held note: each time the newest patch is what is heard.
void severalWholeChanges() {
    Rig a(tone(1.0));
    a.run(2048, {on(57)});
    for (double ratio : {1.5, 2.0, 0.75, 3.0, 1.25}) {
        const size_t at = a.out.size();
        a.publish(tone(ratio), true);
        a.run(4096);
        CHECK(a.synth.activeVoices() == 1);  // the old voice is gone
        CHECK((notesOf(a) == std::vector<int>{57}));
        CHECK(a.first().velocity == 0.8f);
        CHECK(a.first().tSamples == 4096);  // started anew at the change
        CHECK(onlyDcLeft(a.out, at, fresh(tone(ratio), {on(57)}, 4096), kFade, 4096));
        CHECK(!onlyDcLeft(a.out, at, fresh(tone(ratio * 1.1), {on(57)}, 4096), kFade, 4096));  // the check can tell sounds apart
    }
    a.run(256, {off(57)});
    CHECK(a.playing().size() == 1 && !a.first().gate);  // the note-off reaches the restarted voice
}

// Formula edits while notes are held: held notes keep their formula, a new note always gets the newest one.
void manyEditsNeverWait() {
    const std::vector<double> ratio{1.0, 1.5, 2.0, 0.75, 3.0, 1.25, 2.5, 0.5};
    Rig a(tone(ratio[0], 0.05));
    std::vector<std::vector<float>> parts;
    std::vector<size_t> starts;
    const size_t total = 1024 * ratio.size() + 2048;
    for (size_t i = 0; i < ratio.size(); ++i) {
        if (i > 0) a.publish(tone(ratio[i], 0.05), false);
        const int note = 48 + static_cast<int>(i) * 3;
        starts.push_back(a.out.size());
        a.run(1024, {on(note)});
        parts.push_back(fresh(tone(ratio[i], 0.05), {on(note)}, static_cast<int>(total - starts.back())));
    }
    a.run(2048);
    // The sum of fresh Synths, one per note with its own version, is what was played (the output stage is linear).
    double worst = 0.0;
    for (size_t n = 0; n < total; ++n) {
        double sum = 0.0;
        for (size_t i = 0; i < parts.size(); ++i)
            if (n >= starts[i]) sum += parts[i][n - starts[i]];
        worst = std::max(worst, std::fabs(a.out[n] - sum));
    }
    CHECK(worst < 1e-5);
    CHECK(a.synth.activeVoices() == static_cast<int>(ratio.size()));  // nothing faded

    // Several edits between two notes: the last one counts.
    Rig b(tone(1.0));
    b.run(1024, {on(57)});
    for (double r : {1.5, 2.0, 0.75, 2.5}) {
        b.publish(tone(r), false);
        b.run(kBlock);
    }
    const size_t at = b.out.size();
    b.run(2048, {on(64)});
    const auto held = fresh(tone(1.0), {on(57)}, static_cast<int>(at + 2048));
    const auto neu = fresh(tone(2.5), {on(64)}, 2048);
    double w = 0.0;
    for (size_t n = 0; n < 2048; ++n) w = std::max(w, std::fabs(static_cast<double>(b.out[at + n]) - held[at + n] - neu[n]));
    CHECK(w < 1e-5);
}

// Releasing voices fade out and do not come back.
void releaseVoicesFade() {
    Rig a(tone(1.0, 0.2, "gate + (1 - gate) * exp(-t_off * 0.5)"));
    a.run(1024, {on(57), on(60)});
    a.run(1024, {off(57), off(60)});
    CHECK(a.synth.activeVoices() == 2);
    a.publish(tone(2.0), true);
    a.run(kBlock);
    CHECK(a.synth.activeVoices() == 2 && a.playing().empty());  // both fading
    a.run(kFade - kBlock - 1);
    CHECK(a.synth.activeVoices() == 2);
    a.run(1);
    CHECK(a.synth.activeVoices() == 0);  // exactly 10 ms
    const size_t at = a.out.size();
    a.run(1024);
    CHECK(peak(a.out, at, a.out.size()) < 0.02);  // only the DC filter's tail
}

// Notes the pedal holds restart too and stay held until the pedal goes up.
void pedalHeld() {
    for (VoiceMode mode : {VoiceMode::Poly, VoiceMode::Mono, VoiceMode::Legato}) {
        Rig a(tone(1.0));
        a.synth.setVoiceMode(mode);
        a.run(512, {pedal(true)});
        a.run(512, {on(57, 0.6f)});
        a.run(512, {off(57)});
        a.publish(tone(2.0), true);
        a.run(2048);
        CHECK(a.synth.activeVoices() == 1);
        CHECK(a.playing().size() == 1 && a.first().gate && a.first().velocity == 0.6f);
        CHECK(a.first().sustained == (mode == VoiceMode::Poly));  // Mono and Legato keep the pedal state on the note stack
        CHECK(onlyDcLeft(a.out, 1536, fresh(tone(2.0), {on(57, 0.6f)}, 2048), kFade, 2048));
        a.run(64, {pedal(false)});
        CHECK(a.playing().empty() || !a.first().gate);
    }
    // A key released without the pedal is gone, also if the pedal goes down afterwards.
    Rig b(tone(1.0));
    b.run(512, {on(57)});
    b.run(64, {off(57)});
    b.run(64, {pedal(true)});
    b.publish(tone(2.0), true);
    b.run(kFade + 64);
    CHECK(b.synth.activeVoices() == 0);
    // All notes off and all sound off leave nothing to restart.
    for (T type : {T::AllNotesOff, T::AllSoundOff}) {
        Rig c(tone(1.0));
        c.run(512, {on(57)});
        c.run(64, {ev(type)});
        c.publish(tone(2.0), true);
        c.run(2048);
        CHECK(c.playing().empty());
    }
    // Panic in the same call as the change wins.
    Rig d(tone(1.0));
    d.run(512, {on(57)});
    d.synth.requestPanic();
    d.publish(tone(2.0), true);
    d.run(2048);
    CHECK(d.synth.activeVoices() == 0);
}

// Mono and Legato: the last pressed key sounds, the others stay on the stack. The new patch's mode counts.
void monoAndLegato() {
    for (VoiceMode mode : {VoiceMode::Mono, VoiceMode::Legato}) {
        for (VoiceMode before : {VoiceMode::Poly, mode}) {
            Rig a(tone(1.0));
            a.synth.setVoiceMode(before);
            a.run(512, {on(64, 0.5f)});
            a.run(512, {on(60, 0.7f)});
            a.synth.setVoiceMode(mode);  // as the Session does: settings first, then the patch
            const size_t at = a.out.size();
            a.publish(tone(2.0), true);
            a.run(2048);
            CHECK((notesOf(a) == std::vector<int>{60}));  // the last pressed, not the highest
            CHECK(a.first().mono && a.first().velocity == 0.7f);
            CHECK(a.synth.activeVoices() == 1);
            CHECK(onlyDcLeft(a.out, at, fresh(tone(2.0), {on(60, 0.7f)}, 2048), kFade, 2048));
            a.run(512, {off(60)});
            CHECK((notesOf(a) == std::vector<int>{64}));  // back to the key still held
            CHECK(a.first().gate);
            a.run(512, {off(64)});
            CHECK(a.playing().empty() || !a.first().gate);
        }
    }
    // Mono to Poly: every held key sounds.
    Rig b(tone(1.0));
    b.synth.setVoiceMode(VoiceMode::Mono);
    b.run(512, {on(64)});
    b.run(512, {on(60)});
    b.synth.setVoiceMode(VoiceMode::Poly);
    b.publish(tone(2.0), true);
    b.run(1024);
    CHECK((notesOf(b) == std::vector<int>{60, 64}));
    CHECK(b.synth.activeVoices() == 2);
}

void unisonAndVoiceCount() {
    PatchDef three = tone(1.0, 0.1);
    three.unison = 3;
    three.unisonDetuneCents = 12.0f;
    three.unisonWidth = 0.8f;
    Rig a(tone(1.0));
    a.run(512, {on(57), on(64)});
    a.publish(three, true);
    a.run(2048);
    CHECK(a.synth.activeVoices() == 6);
    CHECK((notesOf(a) == std::vector<int>{57, 57, 57, 64, 64, 64}));
    CHECK(onlyDcLeft(a.out, 512, fresh(three, {on(57), on(64)}, 2048), kFade, 2048));
    a.publish(tone(2.0), true);  // and back to one voice per note
    a.run(2048);
    CHECK(a.synth.activeVoices() == 2);

    // Fewer voices than held keys: the last pressed ones win, none is started only to be stolen again.
    Rig b(tone(1.0, 0.05));
    b.run(256, {on(72)});
    b.run(256, {on(50)});
    b.run(256, {on(60)});
    b.run(256, {on(40)});
    b.synth.setPolyphony(2);
    const size_t at = b.out.size();
    b.publish(tone(2.0, 0.05), true);
    b.run(2048);
    CHECK((notesOf(b) == std::vector<int>{40, 60}));
    CHECK(b.synth.activeVoices() == 2);
    CHECK(onlyDcLeft(b.out, at, fresh(tone(2.0, 0.05), {on(60), on(40)}, 2048), kFade, 2048));

    // Unison wider than the voice limit: one key, as many voices as fit.
    Rig c(tone(1.0, 0.05));
    c.run(256, {on(50), on(60)});
    c.synth.setPolyphony(2);
    c.publish(three, true);
    c.run(1024);
    CHECK((notesOf(c) == std::vector<int>{60, 60}));
}

void changeDuringFade() {
    Rig a(tone(1.0));
    a.run(1024, {on(57)});
    a.publish(tone(1.5), true);
    a.run(128);
    a.publish(tone(2.0), true);
    a.run(128);
    CHECK(a.synth.activeVoices() == 3 && a.playing().size() == 1);
    const size_t at = a.out.size();
    a.publish(tone(3.0), true);
    a.run(2048);
    CHECK(a.synth.activeVoices() == 1);
    CHECK(onlyDcLeft(a.out, at, fresh(tone(3.0), {on(57)}, 2048), kFade, 2048));
    // A formula edit during the fade does not disturb it.
    Rig b(tone(1.0));
    b.run(1024, {on(57)});
    b.publish(tone(1.5), true);
    b.run(128);
    b.publish(tone(2.0), false);
    b.run(2048);
    CHECK(b.synth.activeVoices() == 1);
    CHECK(onlyDcLeft(b.out, 1024, fresh(tone(1.5), {on(57)}, 2176), kFade, 2176));
}

// A whole change that a later edit replaces before the audio thread saw it is still a whole change.
void coalescing() {
    Rig a(tone(1.0));
    a.run(1024, {on(57)});
    a.publish(tone(1.5), true);
    a.publish(tone(2.0), false);
    a.publish(tone(2.5), false);
    a.run(2048);
    CHECK(a.synth.activeVoices() == 1);
    CHECK(a.first().tSamples == 2048);
    CHECK(onlyDcLeft(a.out, 1024, fresh(tone(2.5), {on(57)}, 2048), kFade, 2048));
    // And the edit after that is an edit again.
    a.publish(tone(3.0), false);
    a.run(64);
    CHECK(a.first().tSamples == 2112);
}

// The old voice keeps the values it had while it fades, so no value of the new patch can make it jump.
void noClick() {
    PatchDef quiet;  // a knob as gain, a macro as brightness, a bypassable shaper
    quiet.name = "a";
    quiet.slots = {{Role::Amp, "gate"}, {Role::Osc, "0.02 * k1 * sin1(ph + m1 * sin1(ph))", -1}, {Role::Shaper, "tanh(20.0 * x)"}};
    quiet.slots[2].bypass = true;
    quiet.knobs[0] = 1.0f;
    PatchDef loud = quiet;
    loud.slots[2].bypass = false;
    loud.slots[1].formula = "0.02 * k1 * sin1(2.0 * ph + m1 * sin1(ph))";
    loud.knobs[0] = 30.0f;
    for (int where : {0, 37, 91, 160, 333}) {  // different points of the old wave
        Rig a(quiet);
        a.synth.setKnob(0, 1.0f);
        a.synth.setMacro(0, 0.0f);
        a.run(4800 + where, {on(45)});
        const double oldStep = maxStep(a.out, 2400, a.out.size()), oldPeak = peak(a.out, 2400, a.out.size());
        a.synth.setKnob(0, 30.0f);
        a.synth.setMacro(0, 1.0f);
        const size_t at = a.out.size();
        a.publish(loud, true);
        a.run(4800);
        const double newStep = maxStep(a.out, at + 2400, a.out.size());
        // The transition is the sum of the fading old sound and the new one, so its step is at most the two steps added,
        // plus what the raised-cosine fade itself moves per sample (its slope is pi / (2 * length) of the old peak).
        const double bound = oldStep + newStep + oldPeak * 3.14159265358979 / (2.0 * kFade) + 1e-5;
        CHECK(maxStep(a.out, at - 1, at + kFade + 1) <= bound);
        CHECK(std::fabs(static_cast<double>(a.out[at]) - a.out[at - 1]) <= oldStep + 1e-5);  // no jump at the change itself
        CHECK(oldPeak < 0.02 && newStep > 4.0 * oldStep);  // the test is sharp: new values on the old voice would show
    }
}

// A change at the start of a call gives the same samples for any block size.
void blockSizes() {
    std::vector<float> first;
    for (int block : {1, 64, 2048}) {
        PatchDef three = tone(2.0, 0.1);
        three.unison = 2;
        three.unisonDetuneCents = 9.0f;
        three.unisonWidth = 1.0f;
        three.slots.push_back({Role::Filter, "24.0"});
        Rig a(tone(1.0));
        a.run(4096, {on(57), on(61)}, block);
        a.publish(three, true);
        a.run(4096, {}, block);
        a.publish(tone(0.5), false);
        a.run(4096, {on(70)}, block);
        if (first.empty()) first = a.out;
        CHECK(a.out == first);
    }
}

// Delay memory, many old patches, a full retire list: nothing is lost or freed too early (run under ASan).
void memory() {
    {
        Rig a(tone(1.0, 0.001, "gate"), kMaxVoicePool);  // more voices than the product has: many old patches at once
        a.synth.setPolyphony(kMaxPolyphony);
        a.synth.setCostLimit(false);
        for (int i = 0; i < 100; ++i) {  // a hundred versions, each held by one note
            a.publish(tone(1.0 + 0.01 * i, 0.001, "gate"), false);
            a.run(kBlock, {on(i)});
        }
        CHECK(a.synth.activeVoices() == 100);
        a.run(512, {ev(T::AllSoundOff)});  // more old patches end at once than the retire list holds
        a.run(512);
        a.publish(tone(2.0, 0.001, "gate"), false);  // collects, the rest follows
        a.run(512);
        a.publish(tone(3.0, 0.001, "gate"), false);
        const size_t at = a.out.size();
        a.run(512, {on(57)});
        CHECK(peak(a.out, at, a.out.size()) > 0.0);
        CHECK(a.synth.activeVoices() == 1);
    }
    {
        auto wet = [](double ratio) {
            PatchDef d = tone(ratio, 0.001, "gate");
            d.slots.push_back({Role::Shaper, "x + 0.3 * delay(x, 0.01)"});
            return d;
        };
        Rig a(wet(1.0));
        for (int i = 0; i < 200; ++i) {
            if (i % 3 == 0) a.publish(wet(1.0 + 0.01 * i), i % 2 == 0);
            if (i % 7 == 0) a.publish(tone(1.0 + 0.01 * i, 0.001), true);
            std::vector<MidiEvent> e{i % 5 < 3 ? on(36 + i % 24) : off(36 + (i * 7) % 24)};
            if (i % 31 == 0) e.push_back(pedal((i / 31) % 2 == 0));
            a.run(i % 4 == 0 ? 17 : 640, e);
        }
        a.publish(wet(2.0), true);  // destroyed with a change still pending and old voices alive
        CHECK(a.synth.activeVoices() > 0);
    }
}

// ---------------------------------------------------------------- through the command layer

Document docOf(const PatchDef& d, const std::string& name) {
    Document doc = fromPatchDef(d);
    doc.name = name;
    return doc;
}

struct Studio {
    PatchExchange exchange;
    Session session{&exchange};
    Synth synth;
    std::vector<float> out;
    Studio() {
        synth.prepare(kSr);
        synth.attachExchange(&exchange);
        session.setSynth(&synth);
    }
    ~Studio() { session.setSynth(nullptr); }
    void run(int n, std::vector<MidiEvent> events = {}) {
        std::vector<float> l(kBlock), r(kBlock);
        for (int done = 0; done < n; done += kBlock) {
            synth.process(l.data(), r.data(), kBlock, nullptr, events.data(), static_cast<int>(events.size()));
            events.clear();
            out.insert(out.end(), l.begin(), l.end());
        }
    }
    uint64_t age() const {  // samples since the voice that is not fading started
        uint64_t t = 0;
        for (int i = 0; i < synth.voicePoolSize(); ++i)
            if (const VoiceInfo v = synth.voiceInfo(i); v.active && !v.fading) t = v.tSamples;
        return t;
    }
};

void commandLayer() {
    Studio s;
    CHECK(s.session.load(docOf(tone(1.0), "one")).ok);
    s.run(640, {on(57)});
    auto restarted = [&](auto&& change) {
        s.run(640);
        CHECK(s.age() >= 640);
        change();
        s.run(640);
        return s.age() == 640;
    };
    CHECK(restarted([&] { CHECK(s.session.execute(makeSetPatch(docOf(tone(2.0), "two"))).ok); }));
    CHECK(restarted([&] { CHECK(s.session.undo().changed); }));  // undo of a preset load
    CHECK(restarted([&] { CHECK(s.session.redo().changed); }));
    CHECK(restarted([&] { CHECK(s.session.execute(makeBatch({makeSetPatch(docOf(tone(1.5), "three"))})).ok); }));
    CHECK(restarted([&] { CHECK(s.session.loadFromBytes(Session(docOf(tone(1.25), "four")).save()).ok); }));  // state load
    // Edits, values and settings are not a new patch.
    const SlotId osc = s.session.document().slots[1].id;
    CHECK(!restarted([&] { CHECK(s.session.execute(makeFormulaEdit(s.session.document(), osc, "0.1 * sin1(ph)")).ok); }));
    CHECK(!restarted([&] { CHECK(s.session.undo().changed); }));
    CHECK(!restarted([&] { CHECK(s.session.execute(SetParam{ParamKind::Knob, 0, 0.5}).ok); }));
    CHECK(!restarted([&] { CHECK(s.session.execute(SetSetting{Setting::PatchGainDb, -3.0}).ok); }));
    CHECK(!restarted([&] { CHECK(s.session.execute(SetSlotOption{osc, SlotOption::Bypass, 1}).ok); }));
    CHECK(!restarted([&] { CHECK(s.session.execute(SetSlotOption{osc, SlotOption::Bypass, 0}).ok); }));
    CHECK(!restarted([&] { CHECK(s.session.execute(SetPatchName{"renamed"}).ok); }));

    // A new patch that cannot be compiled publishes nothing. The edit that makes it playable brings the restart.
    Document broken = docOf(tone(1.0), "no osc");
    broken.slots.pop_back();
    CHECK(!restarted([&] { CHECK(s.session.execute(makeSetPatch(broken)).ok); }));
    CHECK(!s.session.status().published);
    CHECK(restarted([&] {
        SlotDoc o;
        o.role = Role::Osc;
        o.formula = "0.2 * sin1(ph)";
        AddSlot add;
        add.slot = o;
        CHECK(s.session.execute(add).ok);
    }));
    CHECK(s.session.status().published);

    // The voice mode of the new patch is in force for the restart.
    CHECK(s.session.load(docOf(tone(1.0), "poly")).ok);
    s.run(640, {on(64)});
    Document mono = docOf(tone(2.0), "mono");
    mono.settings[static_cast<size_t>(Setting::VoiceMode)] = static_cast<double>(VoiceMode::Mono);
    CHECK(s.session.execute(makeSetPatch(mono)).ok);
    s.run(640);
    CHECK(s.synth.activeVoices() == 1);
}

// Hall and delay tails ring on over a preset change, also if the new patch has the effect off.
void effectTail() {
    for (bool newHasDelay : {true, false}) {
        Studio s;
        Document wet = docOf(tone(1.0, 0.3, "gate"), "wet");
        wet.settings[static_cast<size_t>(Setting::DelayOn)] = 1;
        wet.settings[static_cast<size_t>(Setting::DelaySync)] = 0;
        wet.settings[static_cast<size_t>(Setting::DelayTimeMs)] = 250;
        wet.settings[static_cast<size_t>(Setting::DelayMix)] = 0.5;
        CHECK(s.session.load(wet).ok);
        s.run(4800, {on(57)});
        s.run(640, {off(57)});
        Document next = wet;
        next.name = "next";
        next.settings[static_cast<size_t>(Setting::DelayOn)] = newHasDelay ? 1 : 0;
        CHECK(s.session.execute(makeSetPatch(next)).ok);
        const size_t at = s.out.size();
        s.run(14400);
        CHECK(peak(s.out, at + 2400, at + 14400) > 0.02);  // the first echo still comes, 250 ms after the note
    }
}

}  // namespace

int main() {
    SQN_COVERS ("P3-1.4");
    severalWholeChanges();
    SQN_COVERS_END ();
    manyEditsNeverWait();
    releaseVoicesFade();
    pedalHeld();
    monoAndLegato();
    unisonAndVoiceCount();
    changeDuringFade();
    coalescing();
    SQN_COVERS ("P3-1.4");
    noClick();
    SQN_COVERS_END ();
    blockSizes();
    memory();
    commandLayer();
    SQN_COVERS ("P3-1.4");
    effectTail();
    SQN_COVERS_END ();
    std::printf("patch_change: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
