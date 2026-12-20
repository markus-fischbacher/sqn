// Tests for the Note-Index role (package 4, step c): scale table, step rule, pitch rule with Pitch slot, bend and glide,
// rounding, block-size independence, both executors, allocation, settings and file format.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>

#include "sqn/commands.h"
#include "sqn/engine.h"
#include "sqn/patch_file.h"
#include "sqn/scale.h"
#include "sqn/index.h"

static std::atomic<long> gAllocations{0};
static std::atomic<bool> gCountAllocations{false};
void* operator new(std::size_t n) {
    if (gCountAllocations.load(std::memory_order_relaxed)) gAllocations.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

static int gFailures = 0, gChecks = 0;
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

// Note-Index from knob k1 (the step), a sine oscillator. Extra slots can be prepended by the caller.
PatchDef stepPatch(const char* indexFormula = "k1") {
    PatchDef p;
    p.name = "step";
    p.slots = {{Role::NoteIndex, indexFormula}, {Role::Osc, "0.5 * sin1(ph)", -1}};
    return p;
}

std::unique_ptr<Patch> build(const PatchDef& def) {
    PatchCompileResult r = compilePatch(def);
    if (!r.patch) std::printf("compile failed: %s\n", r.errors.empty() ? "?" : r.errors[0].diag.message.c_str());
    return std::move(r.patch);
}

struct Rig {
    Synth s;
    std::vector<float> l, r;
    explicit Rig(const PatchDef& def, EvalMode mode = EvalMode::Block) {
        s.prepare(kSr);
        s.setPatch(build(def));
        s.setEvalMode(mode);
        l.resize(8192), r.resize(8192);
    }
    std::vector<float> run(int n) {
        std::vector<float> out;
        while (n > 0) {
            const int c = std::min(n, 8192);
            s.process(l.data(), r.data(), c);
            out.insert(out.end(), l.begin(), l.begin() + c);
            n -= c;
        }
        return out;
    }
};

// Frequency by counting rising zero crossings (about 0.3 % resolution at 330 Hz over 0.5 s; a semitone is 5.9 %).
double freqOf(const std::vector<float>& x) {
    int c = 0;
    for (size_t i = 1; i < x.size(); ++i) c += (x[i - 1] < 0.0f && x[i] >= 0.0f) ? 1 : 0;
    return c / (static_cast<double>(x.size()) / kSr);
}

double hz(double semis) { return 440.0 * std::pow(2.0, (semis - 69.0) / 12.0); }
bool near(double f, double expect) {
    const bool ok = std::fabs(f / expect - 1.0) < 0.012;
    if (!ok) std::printf("  measured %.2f Hz, expected %.2f Hz\n", f, expect);
    return ok;
}

// Plays `note` for 0.6 s after the setup and measures the last 0.5 s.
double played(Rig& rig, int note) {
    rig.s.noteOn(note, 0.8f);
    rig.run(4800);
    return freqOf(rig.run(24000));
}

void testScaleTable() {
    namespace sc = scale;
    CHECK(sc::count() == 10);
    for (int i = 0; i < sc::count(); ++i) {
        const auto& in = sc::info(i);
        CHECK(in.count >= 1 && in.count <= sc::kMaxTones && in.tones[0] == 0);
        for (int k = 1; k < in.count; ++k) CHECK(in.tones[k] > in.tones[k - 1] && in.tones[k] < 12);
    }
    CHECK(settingInfo(Setting::Scale).max == sc::count() - 1);  // the setting range covers the whole table
    // chromatic: step = semitones
    for (int st = -20; st <= 20; ++st) CHECK(sc::stepOffset(0, 0, 60, st) == st);
    // C major from C4: degrees; negative steps go down, an octave is 7 steps
    const int major[] = {0, 2, 4, 5, 7, 9, 11, 12, 14};
    for (int st = 0; st <= 8; ++st) CHECK(sc::stepOffset(1, 0, 60, st) == major[st]);
    CHECK(sc::stepOffset(1, 0, 60, -1) == -1 && sc::stepOffset(1, 0, 60, -2) == -3 && sc::stepOffset(1, 0, 60, -7) == -12 &&
          sc::stepOffset(1, 0, 60, -8) == -13 && sc::stepOffset(1, 0, 60, 14) == 24);
    CHECK(sc::stepOffset(1, 0, 64, 1) == 1);   // E in C major: next degree is F
    CHECK(sc::stepOffset(1, 0, 64, 0) == 0);   // step 0 is always the played note
    CHECK(sc::stepOffset(1, 0, 63, 0) == 0 && sc::stepOffset(1, 0, 63, 1) == 2);  // D# is outside C major: stays 1 above D, next tone E is 2 up
    // another root: D major, played D4 (62): D E F# G
    CHECK(sc::stepOffset(1, 2, 62, 2) == 4 && sc::stepOffset(1, 2, 62, 3) == 5);
    CHECK(sc::stepOffset(1, 0, 62, 2) == 3);   // the same note in C major (D E F): second step is F
    // chords wrap by octave after three steps; negative steps go down into the previous octave
    CHECK(sc::stepOffset(8, 0, 60, 1) == 4 && sc::stepOffset(8, 0, 60, 2) == 7 && sc::stepOffset(8, 0, 60, 3) == 12 &&
          sc::stepOffset(8, 0, 60, 4) == 16 && sc::stepOffset(8, 0, 60, -1) == -5 && sc::stepOffset(8, 0, 60, -3) == -12);
    CHECK(sc::stepOffset(7, 9, 57, 5) == 12);  // A minor pentatonic from A: five steps are an octave
    // notes below the root and negative note numbers: floor division, no mirroring
    CHECK(sc::stepOffset(1, 7, 55, 1) == 2 && sc::stepOffset(1, 7, 54, 0) == 0);
    CHECK(sc::stepOffset(1, 0, -5, 2) == sc::stepOffset(1, 0, 7, 2));
    // out of range values are limited, not undefined; every table entry and root is safe
    for (int i = 0; i < sc::count(); ++i)
        for (int root = -1; root <= 12; ++root)
            for (int note : {-300, 0, 61, 127, 400}) {
                CHECK(std::abs(sc::stepOffset(i, root, note, 1 << 30)) < 2000);
                CHECK(std::abs(sc::stepOffset(i, root, note, -(1 << 30))) < 2000);
            }
    CHECK(sc::stepOffset(99, 0, 60, 3) == 3);  // unknown scale = chromatic
}

void testPitchRules() {
    {   // step 4 in C major from C4: E4 + nothing else
        PatchDef d = stepPatch();
        d.scale = 1;
        d.knobs[0] = 2.0f;
        Rig rig(d);
        CHECK(near(played(rig, 60), hz(64)));  // third degree of C major: E
        rig.s.setKnob(0, 0.0f);
        rig.s.allNotesOff();
        rig.run(48000);
        CHECK(near(played(rig, 60), hz(60)));  // step 0: the played note
    }
    {   // the step changes while the note holds: pitch follows at the next control tick
        PatchDef d = stepPatch();
        d.scale = 1;
        Rig rig(d);
        rig.s.setKnob(0, 0.0f);
        rig.s.noteOn(60, 0.8f);
        const double f0 = freqOf((rig.run(4800), rig.run(9600)));
        rig.s.setKnob(0, 4.0f);
        rig.run(2400);
        const double f1 = freqOf(rig.run(9600));
        CHECK(near(f0, hz(60)) && near(f1, hz(67)));  // 4 steps in C major from C: G
    }
    {   // rounding: half away from zero; large values are limited and stay finite
        PatchDef d = stepPatch();
        d.knobs[0] = 2.5f;
        Rig rig(d);
        CHECK(near(played(rig, 60), hz(63)));  // 2.5 -> 3
        Rig rig2(d);
        rig2.s.setKnob(0, -2.5f);
        CHECK(near(played(rig2, 60), hz(57)));  // -2.5 -> -3
        Rig rig3(d);
        rig3.s.setKnob(0, 1e9f);
        const auto x = rig3.run(100), y = (rig3.s.noteOn(60, 0.8f), rig3.run(4800));
        bool finite = true;
        for (float v : y) finite = finite && std::isfinite(v) && std::fabs(v) <= 1.0f;
        CHECK(finite && !x.empty());
    }
    {   // with a Pitch slot, bend and A4: all add up in semitones: step 3 + Pitch 12 + bend 2 = 17
        PatchDef d;
        d.slots = {{Role::NoteIndex, "3"}, {Role::Pitch, "12"}, {Role::Osc, "0.5 * sin1(ph)", 1}};
        Rig rig(d);
        CHECK(near(played(rig, 48), hz(48 + 3 + 12)));
        rig.s.setPitchBendRange(2.0f);
        rig.s.pitchBend(1.0f);
        rig.run(9600);
        CHECK(near(freqOf(rig.run(24000)), hz(48 + 3 + 12 + 2)));
        rig.s.setTuning(430.0f);
        rig.run(2400);
        CHECK(near(freqOf(rig.run(24000)), 430.0 * std::pow(2.0, (48 + 3 + 12 + 2 - 69) / 12.0)));
    }
    {   // an Osc without pitch source also follows the step (freq includes it), and a formula reading freq sees it
        PatchDef d;
        d.slots = {{Role::NoteIndex, "5"}, {Role::Osc, "0.5 * sin1(ph)", -1}};
        Rig rig(d);
        CHECK(near(played(rig, 50), hz(55)));
    }
    {   // Legato: the glide goes to the new note, the step is relative to the new note at once
        PatchDef d = stepPatch("3");
        d.scale = 1;  // C major: from G (67) three steps are C (72)... G A B C
        Rig rig(d);
        rig.s.setVoiceMode(VoiceMode::Legato);
        rig.s.setGlideTime(0.0f);
        rig.s.noteOn(60, 0.8f);  // C + 3 steps = F
        rig.run(9600);
        CHECK(near(freqOf(rig.run(24000)), hz(65)));
        rig.s.noteOn(67, 0.8f);  // legato: same voice, G + 3 steps = C
        rig.run(2400);
        CHECK(near(freqOf(rig.run(24000)), hz(72)));
        int active = 0;
        for (int i = 0; i < rig.s.voicePoolSize(); ++i) active += rig.s.voiceInfo(i).active ? 1 : 0;
        CHECK(active == 1);
    }
    {   // a slot can read the Note-Index slot: Pitch reads s1 (the integer step), so the pitch adds 2 + 2
        PatchDef d;
        d.slots = {{Role::NoteIndex, "2"}, {Role::Pitch, "s1"}, {Role::Osc, "0.5 * sin1(ph)", 1}};
        Rig rig(d);
        CHECK(near(played(rig, 60), hz(64)));
    }
    {   // the step follows the sounding note of every voice (poly): two notes, two different pitches
        PatchDef d = stepPatch("note - 58");  // 60 -> 2, 64 -> 6
        Rig rig(d);
        rig.s.noteOn(60, 0.8f);
        rig.run(4800);
        const double fa = freqOf(rig.run(24000));
        rig.s.allNotesOff();
        rig.run(48000);
        const double fb = played(rig, 64);
        CHECK(near(fa, hz(62)) && near(fb, hz(70)));
    }
}

// Arpeggio on the beat: floor(beat * 4) mod 4 gives steps 0 1 2 3 0 ... (every 16th note at 120 BPM = 125 ms).
PatchDef arpPatch() {
    PatchDef p;
    p.name = "arp";
    p.slots = {{Role::NoteIndex, "mod(floor(beat * 4), 4)"},
               {Role::Amp, "gate + (1 - gate) * exp(-t_off * 20)"},
               {Role::Pitch, "0.05 * sin(tau * 5 * t)"},
               {Role::Osc, "0.4 * sin1(ph)", 2},
               {Role::Filter, "24 + 0.1 * s1"}};
    p.scale = 6;
    p.scaleRoot = 9;
    return p;
}

std::vector<float> renderArp(int block, EvalMode mode, VoiceMode vm = VoiceMode::Poly) {
    Rig rig(arpPatch(), mode);
    rig.s.setVoiceMode(vm);
    rig.s.setGlideTime(0.02f);
    std::vector<float> out;
    std::vector<float> l(uz(block)), r(uz(block));
    const int total = 96000;
    int pos = 0;
    while (pos < total) {
        std::vector<MidiEvent> ev;
        const int n = std::min(block, total - pos);
        for (int t : {500, 20000, 30001, 52000})
            if (t >= pos && t < pos + n) {
                MidiEvent e;
                e.offset = t - pos;
                e.type = MidiEvent::Type::NoteOn;
                e.note = t == 20000 ? 57 : (t == 30001 ? 64 : 48);
                e.value = 0.7f;
                ev.push_back(e);
            }
        if (pos <= 70000 && pos + n > 70000) {
            MidiEvent e;
            e.offset = 70000 - pos;
            e.type = MidiEvent::Type::AllNotesOff;
            ev.push_back(e);
        }
        rig.s.process(l.data(), r.data(), n, nullptr, ev.data(), static_cast<int>(ev.size()));
        out.insert(out.end(), l.begin(), l.begin() + n);
        pos += n;
    }
    return out;
}

void testIndependence() {
    for (VoiceMode vm : {VoiceMode::Poly, VoiceMode::Legato}) {
        const auto ref = renderArp(128, EvalMode::Block, vm);
        double energy = 0;
        for (float v : ref) energy += static_cast<double>(v) * v;
        CHECK(energy > 100.0);
        // Events and chunk boundaries sit at the same sample positions for every block size; the output must be bit-identical.
        // (A block boundary that is not a multiple of 128 moves the chunk starts, which must not change one bit.)
        for (int block : {1, 7, 64, 100, 127, 129, 500, 4096}) CHECK(renderArp(block, EvalMode::Block, vm) == ref);
        CHECK(renderArp(128, EvalMode::PerSample, vm) == ref);  // both executors are bit-identical
    }
    // The staircase really steps: the arp plays different pitches in different 125 ms slots.
    Rig rig(arpPatch());
    rig.s.noteOn(57, 0.8f);
    std::vector<double> f;
    for (int i = 0; i < 4; ++i) {
        rig.run(1200);
        f.push_back(freqOf(rig.run(3600)));
        rig.run(1200);
    }
    CHECK(f[0] != f[1] && f[1] != f[2]);
}

void testAllocation() {
    Synth s;
    s.prepare(kSr);
    s.setPatch(build(arpPatch()));
    std::vector<float> l(256), r(256);
    gAllocations = 0;
    gCountAllocations = true;
    for (int b = 0; b < 200; ++b) {
        s.noteOn(40 + b % 30, 0.7f);
        if (b % 5 == 4) s.allNotesOff();
        s.setVoiceMode(static_cast<VoiceMode>(b % 3));
        s.process(l.data(), r.data(), 256);
    }
    gCountAllocations = false;
    CHECK(gAllocations.load() == 0);
}

void testCompilerAndFormat() {
    {   // forbidden inputs: freq, other slots. Allowed: time, note, vel, gate, knobs, macros
        PatchDef d;
        d.slots = {{Role::Pitch, "0"}, {Role::NoteIndex, "freq"}, {Role::Osc, "sin1(ph)", -1}};
        auto r = compilePatch(d);
        CHECK(!r.patch && r.errors.size() == 1 && r.errors[0].diag.code == "SQN-P035" && r.errors[0].slot == 1);
        d.slots[1].formula = "s1";
        r = compilePatch(d);
        CHECK(!r.patch && r.errors.size() == 1 && r.errors[0].diag.code == "SQN-P035");
        d.slots[1].formula = "floor(t * 4) + note * 0 + vel * 0 + gate + beat_frac + k1 + m1 + bar";
        CHECK(compilePatch(d).patch != nullptr);
        d.slots.push_back({Role::NoteIndex, "1"});  // a second Note-Index slot
        r = compilePatch(d);
        CHECK(!r.patch && r.errors.size() == 1);
    }
    {   // settings: stored by name, defaults chromatic and C, additive to the format
        Document doc = fromPatchDef(stepPatch());
        CHECK(doc.setting(Setting::Scale) == 0 && doc.setting(Setting::ScaleRoot) == 0);
        Command c = SetSetting{Setting::Scale, 2.0};
        CHECK(applyCommand(doc, c).ok && doc.setting(Setting::Scale) == 2);
        CHECK(applyCommand(doc, SetSetting{Setting::ScaleRoot, 9.0}).ok);
        CHECK(!applyCommand(doc, SetSetting{Setting::Scale, 10.0}).ok && !applyCommand(doc, SetSetting{Setting::ScaleRoot, 12.0}).ok);
        CHECK(applyCommand(doc, SetSetting{Setting::ScaleRoot, 3.4}).ok && doc.setting(Setting::ScaleRoot) == 3);  // integer: rounded
        CHECK(applyCommand(doc, SetSetting{Setting::ScaleRoot, 9.0}).ok);
        const PatchDef pd = toPatchDef(doc);
        CHECK(pd.scale == 2 && pd.scaleRoot == 9);
        CHECK(compilePatch(pd).patch->scale == 2 && compilePatch(pd).patch->scaleRoot == 9);
        const std::string text = serializePatch(doc);
        CHECK(text.find("\"scale\": 2") != std::string::npos && text.find("\"scale_root\": 9") != std::string::npos);
        CHECK(text.find("\"role\": \"note_index\"") != std::string::npos);
        const ParseResult back = parsePatch(text);
        CHECK(back.ok && back.warnings.empty() && back.doc == doc);
        // a file without the settings (older version) loads with the defaults
        std::string old = text;
        const size_t from = old.rfind(',', old.find("\"scale\"")), to = old.find('\n', old.find("\"scale_root\""));
        old.erase(from, to - from);
        const ParseResult o = parsePatch(old);
        CHECK(o.ok && o.warnings.empty() && o.doc.setting(Setting::Scale) == 0 && o.doc.setting(Setting::ScaleRoot) == 0);
    }
    {   // cost: the slot adds its model cost, the patch stays valid and cheap
        auto a = build(stepPatch());
        PatchDef plain;
        plain.slots = {{Role::Osc, "0.5 * sin1(ph)", -1}};
        auto b = build(plain);
        CHECK(a->costPerVoice > b->costPerVoice && a->costPerVoice < b->costPerVoice + 20.0);
        CHECK(a->maxVoices == 32);
    }
}

}  // namespace

int main() {
    testScaleTable();
    testPitchRules();
    testIndependence();
    testAllocation();
    testCompilerAndFormat();
    std::printf("noteindex: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
