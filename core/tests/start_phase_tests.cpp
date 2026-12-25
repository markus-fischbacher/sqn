// The patch setting "start of the oscillation: same / varying" (`start_phase`, patch format 5): file, commands, sound
// (where a strike starts and what that depends on, unison, legato, stolen voices, the first samples) and dice.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "sqn/commands.h"
#include "sqn/dice.h"
#include "sqn/engine.h"
#include "sqn/patch_file.h"
#include "sqn/session.h"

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

constexpr int kSr = 48000;
constexpr size_t kStart = static_cast<size_t>(Setting::StartPhase);

std::string replace(std::string s, const std::string& from, const std::string& to) {
    const size_t at = s.find(from);
    if (at == std::string::npos) return s;
    return s.replace(at, from.size(), to);
}

PatchDef patch(const std::string& osc, bool varying, int unison = 1, const char* amp = "gate + (1 - gate) * exp(-t_off * 200)") {
    PatchDef d;
    d.name = "phase";
    d.slots = {{Role::Amp, amp}, {Role::Osc, osc, -1}};
    d.unison = unison;
    d.unisonDetuneCents = unison > 1 ? 12.0f : 0.0f;
    d.unisonWidth = unison > 1 ? 0.7f : 0.0f;
    d.varyingStartPhase = varying;
    return d;
}

struct Note {
    int at, len, note;
};

struct Opts {
    int block = 128;
    VoiceMode mode = VoiceMode::Poly;
    int polyphony = 16;
    bool host = false;      // a playing host transport
    double hostBeat = 4.0;  // its position at sample 0
    bool hold = false;      // the app with its transport stopped
    double sr = kSr;
};

struct Audio {
    std::vector<float> l, r;
    bool operator==(const Audio&) const = default;
    bool finite() const {
        return std::all_of(l.begin(), l.end(), [](float v) { return std::isfinite(v); }) && std::all_of(r.begin(), r.end(), [](float v) { return std::isfinite(v); });
    }
};

Audio render(const PatchDef& def, const std::vector<Note>& notes, int frames, const Opts& o = {}) {
    Synth synth;
    synth.prepare(o.sr);
    synth.setVoiceMode(o.mode);
    synth.setPolyphony(o.polyphony);
    synth.setLimiterEnabled(false);
    PatchCompileResult c = compilePatch(def);
    Audio out;
    out.l.assign(static_cast<size_t>(frames), 0.0f);
    out.r = out.l;
    if (!c.patch) {
        CHECK(false);
        return out;
    }
    synth.setPatch(std::move(c.patch));
    std::vector<MidiEvent> block;
    for (int pos = 0; pos < frames; pos += o.block) {
        const int n = std::min(o.block, frames - pos);
        block.clear();
        for (const Note& note : notes)
            for (const bool on : {false, true}) {
                const int at = on ? note.at : note.at + note.len;
                if (at < pos || at >= pos + n) continue;
                MidiEvent e;
                e.type = on ? MidiEvent::Type::NoteOn : MidiEvent::Type::NoteOff;
                e.note = note.note;
                e.value = 1.0f;
                e.offset = at - pos;
                block.push_back(e);
            }
        std::stable_sort(block.begin(), block.end(), [](const MidiEvent& a, const MidiEvent& b) { return a.offset < b.offset; });
        HostInfo host;
        host.tempoKnown = true;
        host.bpm = 120.0;
        host.playing = o.host;
        host.holdBeat = o.hold;
        host.positionKnown = o.host || o.hold;
        host.beatPosition = o.hold ? 0.0 : o.hostBeat + pos * 2.0 / o.sr;
        synth.process(out.l.data() + pos, out.r.data() + pos, n, o.host || o.hold ? &host : nullptr, block.data(), static_cast<int>(block.size()));
    }
    return out;
}

float maxDiff(const std::vector<float>& a, size_t aFrom, const std::vector<float>& b, size_t bFrom, size_t n) {
    float m = 0.0f;
    for (size_t i = 0; i < n; ++i) m = std::max(m, std::fabs(a[aFrom + i] - b[bFrom + i]));
    return m;
}
float maxStep(const std::vector<float>& x, size_t from, size_t to) {
    float m = 0.0f;
    for (size_t i = std::max<size_t>(from, 1); i < to; ++i) m = std::max(m, std::fabs(x[i] - x[i - 1]));
    return m;
}

// The same key twice, far enough apart that the first voice and the DC filter are quiet again.
constexpr int kLen = 6000, kSecond = 96000, kFrames = kSecond + kLen, kCmp = 4800;
const std::vector<Note> kTwice = {{0, kLen, 57}, {kSecond, kLen, 57}};

void testStrikes() {
    for (const char* osc : {"0.5 * sin(tau * ph)", "0.5 * blsaw(ph)", "0.5 * blsqr(ph, 0.3)", "0.5 * bltri(ph)"})
        for (const int unison : {1, 4}) {
            const Audio same = render(patch(osc, false, unison), kTwice, kFrames);
            const Audio vary = render(patch(osc, true, unison), kTwice, kFrames);
            CHECK(same.finite() && vary.finite());
            CHECK(maxDiff(same.l, 0, same.l, kSecond, kCmp) < 0.005f);  // every strike alike (a band-limited edge moves by a hair)
            CHECK(maxDiff(vary.l, 0, vary.l, kSecond, kCmp) > 0.05f);    // every strike elsewhere
            CHECK(maxDiff(vary.l, 0, same.l, 0, kCmp) > 0.05f);
        }
    // The formulas that do not read `ph` keep their own start: phasor() and t. With an Amp that rises from 0, bit for bit.
    for (const char* osc : {"0.5 * sin(tau * phasor(freq))", "0.5 * sin(tau * freq * t)"})
        CHECK(render(patch(osc, true, 1, "min(t * 200, 1)"), {{0, kLen, 57}}, kLen) == render(patch(osc, false, 1, "min(t * 200, 1)"), {{0, kLen, 57}}, kLen));
}

void testSlotsAndUnison() {
    // One offset for all Osc slots of a voice: two equal oscillators, one inverted, still cancel.
    PatchDef two = patch("0.5 * blsaw(ph)", true, 4);
    two.slots.push_back({Role::Osc, "s2 - 0.5 * blsaw(ph)", -1});
    const Audio a = render(two, {{0, kLen, 57}}, kLen);
    CHECK(maxDiff(a.l, 0, std::vector<float>(kLen, 0.0f), 0, kLen) < 1.0e-6f);
    // Every unison voice has its own offset: a chord and its repeat differ, and the attack varies in level.
    const PatchDef wide = patch("0.4 * blsaw(ph)", true, 7);
    std::vector<Note> notes;
    for (int i = 0; i < 16; ++i) notes.push_back({i * 24000, 4000, 57});
    const Audio w = render(wide, notes, 16 * 24000);
    float lo = 1.0e9f, hi = 0.0f;
    for (int i = 0; i < 16; ++i) {
        float peak = 0.0f;
        for (int k = 0; k < 1440; ++k) peak = std::max(peak, std::fabs(w.l[static_cast<size_t>(i * 24000 + k)]));
        lo = std::min(lo, peak), hi = std::max(hi, peak);
    }
    CHECK(hi > 1.2f * lo);
    CHECK(w.finite() && hi < 2.0f);
}

void testWhatItDependsOn() {
    const PatchDef d = patch("0.5 * sin(tau * ph)", true, 4);
    std::vector<Note> notes;
    for (int i = 0; i < 20; ++i) notes.push_back({i * 9001, 4000, 57 + i % 3});
    const int frames = 20 * 9001;
    Opts play;
    play.host = true;
    const Audio ref = render(d, notes, frames, play);
    // Playback and offline render at the same song position: the same, whatever the block size.
    for (const int block : {1, 331, 1024, 4096}) {
        Opts o = play;
        o.block = block;
        CHECK(render(d, notes, frames, o) == ref);
    }
    // A clip moved by one bar sounds different, and the same again at its new place.
    Opts moved = play;
    moved.hostBeat = 8.0;
    const Audio m = render(d, notes, frames, moved);
    CHECK(maxDiff(ref.l, 0, m.l, 0, static_cast<size_t>(frames)) > 0.05f);
    CHECK(render(d, notes, frames, moved) == m);
    // Without a host position (offline tools, a stopped host) the internal counter runs on: a fresh engine repeats,
    // a note struck later starts elsewhere.
    CHECK(render(d, notes, frames) == render(d, notes, frames));
    Opts stopped;
    const Audio early = render(d, {{0, 4000, 57}}, 4000, stopped);
    const Audio late = render(d, {{48000, 4000, 57}}, 52000, stopped);
    CHECK(maxDiff(early.l, 0, late.l, 48000, 4000) > 0.05f);
    // The app with its transport stopped: the beat stands still, strikes still vary, and a run is repeatable.
    Opts hold;
    hold.hold = true;
    const Audio h = render(d, kTwice, kFrames, hold);
    CHECK(maxDiff(h.l, 0, h.l, kSecond, kCmp) > 0.05f);
    CHECK(render(d, kTwice, kFrames, hold) == h);
    Opts holdBlocks = hold;
    holdBlocks.block = 37;
    CHECK(render(d, kTwice, kFrames, holdBlocks) == h);
    const PatchDef same = patch("0.5 * sin(tau * ph)", false, 4);
    const Audio s = render(same, kTwice, kFrames, hold);
    CHECK(maxDiff(s.l, 0, s.l, kSecond, kCmp) < 1.0e-4f);
    // Other sample rates and extreme positions stay finite.
    for (const double sr : {44100.0, 96000.0, 192000.0}) {
        Opts o = play;
        o.sr = sr;
        o.hostBeat = -1.0e8;
        CHECK(render(d, {{0, 4000, 57}}, 4000, o).finite());
        o.hostBeat = 9.0e8;
        CHECK(render(d, {{0, 4000, 57}}, 4000, o).finite());
    }
}

// A note half way between two 1/960 beats (unquantised playing; 25 of 50 samples at 96 kHz and 120 BPM): the song position
// comes with the last bits of wherever playback started, and must not decide which way the rounding goes.
void testHalfTick() {
    const PatchDef d = patch("0.5 * sin(tau * ph)", true);
    Opts play;
    play.host = true;
    play.sr = 96000.0;
    int elsewhere = 0;
    for (int k = 0; k < 100; ++k) {
        const int at = 25 + 50 * k;
        const Audio a = render(d, {{at, 400, 57}}, at + 400, play);
        for (const int lead : {997, 12345}) {  // the same note at the same place, playback started a little earlier
            Opts early = play;
            early.hostBeat = play.hostBeat - lead * 2.0 / play.sr;
            const Audio b = render(d, {{at + lead, 400, 57}}, at + lead + 400, early);
            elsewhere += maxDiff(a.l, static_cast<size_t>(at), b.l, static_cast<size_t>(at + lead), 400) > 0.01f ? 1 : 0;
        }
    }
    CHECK(elsewhere == 0);
}

void testModesAndSteps() {
    // Legato: the voice goes on, the phase does not jump. Glide off and on.
    for (const float glide : {0.0f, 0.05f}) {
        PatchDef d = patch("0.5 * sin(tau * ph)", true);
        Synth synth;
        synth.prepare(kSr);
        synth.setVoiceMode(VoiceMode::Legato);
        synth.setGlideTime(glide);
        synth.setLimiterEnabled(false);
        synth.setPatch(compilePatch(d).patch);
        std::vector<float> l(12000), r(12000);
        synth.noteOn(57, 1.0f);
        synth.process(l.data(), r.data(), 5003);
        synth.noteOn(64, 1.0f);
        synth.process(l.data() + 5003, r.data() + 5003, 12000 - 5003);
        CHECK(maxStep(l, 5000, 5100) <= 1.05f * maxStep(l, 5200, 12000));
    }
    // A stolen voice and a mono retrigger: the old voice fades, the new one rises; no step beyond the two of them.
    for (const VoiceMode mode : {VoiceMode::Poly, VoiceMode::Mono}) {
        Opts o;
        o.mode = mode;
        o.polyphony = 1;
        for (int at = 5000; at < 5400; at += 37) {
            const Audio a = render(patch("0.5 * sin(tau * ph)", true), {{0, 12000, 57}, {at, 6000, 64}}, 12000, o);
            CHECK(maxStep(a.l, static_cast<size_t>(at), static_cast<size_t>(at) + 200) < 0.06f);
        }
    }
}

// An Amp that is open from the first sample: a wave that starts away from zero must not click.
void testNoteStart() {
    for (const char* amp : {"gate", "1.0", "exp(-t * 3)"})
        for (const char* osc : {"0.5 * sin(tau * ph)", "0.5 * cos(tau * ph)"}) {
            float worst = 0.0f;
            for (int i = 0; i < 24; ++i) {
                const Audio a = render(patch(osc, true, 1, amp), {{i * 1201, 4000, 45}}, i * 1201 + 2000);
                CHECK(a.finite());
                worst = std::max(worst, maxStep(a.l, static_cast<size_t>(i) * 1201, static_cast<size_t>(i) * 1201 + 200));
            }
            CHECK(worst < 0.025f);  // half of full scale over 32 samples is 0.016 per sample, plus the wave itself
        }
    // Without an Amp slot the gate is the envelope: the same rise.
    PatchDef bare;
    bare.slots = {{Role::Osc, "0.5 * cos(tau * ph)", -1}};
    bare.varyingStartPhase = true;
    float worst = 0.0f;
    for (int i = 0; i < 24; ++i) {
        const Audio a = render(bare, {{i * 1201, 4000, 45}}, i * 1201 + 2000);
        worst = std::max(worst, maxStep(a.l, static_cast<size_t>(i) * 1201, static_cast<size_t>(i) * 1201 + 200));
    }
    CHECK(worst < 0.025f);
    // An Amp that rises by itself is left alone: with the offset written into the formula the same samples come out.
    PatchDef ramp = patch("0.5 * sin(tau * ph)", true, 1, "min(t * 200, 1)");
    const Audio a = render(ramp, {{0, 4000, 57}}, 4000);
    const Audio same = render(patch("0.5 * sin(tau * ph)", false, 1, "min(t * 200, 1)"), {{0, 4000, 57}}, 4000);
    float level = 0.0f;
    for (int i = 0; i < 8; ++i) level = std::max(level, std::fabs(a.l[static_cast<size_t>(i)]));
    CHECK(level < 0.03f && same.finite());
    // A shaper with ADAA and oversampling on the first samples: finite and bounded.
    PatchDef shaped = patch("blsaw(ph)", true, 4, "gate");
    shaped.slots.push_back({Role::Shaper, "tanh(20 * s2)"});
    for (int i = 0; i < 24; ++i) {
        const Audio x = render(shaped, {{i * 1201, 2000, 81}}, i * 1201 + 500);
        CHECK(x.finite() && maxDiff(x.l, 0, std::vector<float>(x.l.size(), 0.0f), 0, x.l.size()) < 2.0f);
    }
}

Document doc() {
    Document d = fromPatchDef(patch("0.5 * blsaw(ph)", false));
    for (size_t i = 0; i < d.slots.size(); ++i) d.slots[i].id = static_cast<SlotId>(i + 1);
    d.nextSlotId = 3;
    return d;
}

void testFileAndCommand() {
    Document d = doc();
    const std::string plain = serializePatch(d);
    CHECK(plain.find("start_phase") == std::string::npos && plain.find("\"formatVersion\": 1") != std::string::npos);
    CHECK(!toPatchDef(d).varyingStartPhase);
    d.settings[kStart] = 1;
    const std::string bytes = serializePatch(d);
    CHECK(bytes.find("\"formatVersion\": 5") != std::string::npos && bytes.find("\"start_phase\": 1") != std::string::npos);
    const ParseResult r = parsePatch(bytes);
    CHECK(r.ok && r.warnings.empty() && r.doc == d && serializePatch(r.doc) == bytes);
    CHECK(toPatchDef(d).varyingStartPhase && fromPatchDef(toPatchDef(d)).settings[kStart] == 1);
    CHECK(!parsePatch(replace(bytes, "\"formatVersion\": 5", "\"formatVersion\": 6")).ok);
    CHECK(!parsePatch(replace(bytes, "\"start_phase\": 1", "\"start_phase\": 2")).ok);
    CHECK(!parsePatch(replace(bytes, "\"start_phase\": 1", "\"start_phase\": 0.5")).ok);
    const ParseResult zero = parsePatch(replace(bytes, "\"start_phase\": 1", "\"start_phase\": 0"));
    CHECK(zero.ok && serializePatch(zero.doc) == plain);

    PatchExchange ex;
    Session s(doc(), &ex);
    const Document start = s.document();
    CHECK(s.execute(SetSetting{Setting::StartPhase, 1}).ok && s.undoDepth() == 1);
    CHECK(s.document().setting(Setting::StartPhase) == 1);
    const std::unique_ptr<Patch> published(ex.takePending());
    CHECK(published && published->varyingStartPhase);
    CHECK(s.undo().ok && s.document() == start);
    CHECK(s.redo().ok && s.document().setting(Setting::StartPhase) == 1);
}

// A new throw starts alike at every strike and does not depend on the switch before it; mutate leaves the switch alone.
void testDice() {
    for (const DiceType type : {DiceType::Kick, DiceType::Bass, DiceType::Arp, DiceType::Pad}) {
        DiceRequest q;
        q.type = type;
        q.strength = 100;
        for (int k = 0; k < 10; ++k) {
            q.seed = static_cast<uint64_t>(500 + k);
            q.mode = DiceMode::New;
            Document varying = doc();
            varying.settings[kStart] = 1;
            const DiceCandidate a = diceCandidate(doc(), q, 0), b = diceCandidate(varying, q, 0);
            CHECK(a.ok && b.ok && a.doc == b.doc && b.doc.settings[kStart] == 0);
            q.mode = DiceMode::Mutate;
            for (const int on : {0, 1}) {
                Document from = a.doc;
                from.settings[kStart] = on;
                const DiceCandidate m = diceCandidate(from, q, 0);
                if (m.ok) CHECK(m.doc.settings[kStart] == on);
            }
        }
    }
}

}  // namespace

int main() {
    testStrikes();
    testSlotsAndUnison();
    testWhatItDependsOn();
    testHalfTick();
    testModesAndSteps();
    testNoteStart();
    testFileAndCommand();
    testDice();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures ? 1 : 0;
}
