// Tests for the slot bypass (mute): neutral value per role, reads of a bypassed slot, block-size independence, no click when it
// toggles (crossfade), voice end without a running Amp, cost, patch file (optional field), command with undo.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "sqn/commands.h"
#include "sqn/document.h"
#include "sqn/engine.h"
#include "sqn/patch_file.h"
#include "sqn/session.h"
#define SQN_ROWCOVER_NAME "sqn_bypass_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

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

SlotDef slot(Role r, const char* f, int pitchSource = -1, bool bypass = false) {
    SlotDef s;
    s.role = r;
    s.formula = f;
    s.pitchSource = pitchSource;
    s.bypass = bypass;
    return s;
}

std::unique_ptr<Patch> build(const PatchDef& def) {
    PatchCompileResult r = compilePatch(def);
    if (!r.patch) std::printf("compile failed: %s\n", r.errors.empty() ? "?" : r.errors[0].diag.message.c_str());
    return std::move(r.patch);
}

// Left channel of one note (held for `holdSamples`, then released), rendered in blocks of `block` samples.
std::vector<float> render(const PatchDef& def, int total, int block, int holdSamples = 1 << 30) {
    Synth s;
    s.prepare(kSr);
    s.setPatch(build(def));
    std::vector<float> out, l(static_cast<size_t>(block)), r(static_cast<size_t>(block));
    s.noteOn(57, 0.8f);
    bool off = false;
    for (int pos = 0; pos < total; pos += block) {
        if (!off && pos >= holdSamples) s.noteOff(57), off = true;
        s.process(l.data(), r.data(), block);
        out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}

double maxDiff(const std::vector<float>& a, const std::vector<float>& b) {
    double m = 0.0;
    if (a.size() != b.size()) return 1e9;
    for (size_t i = 0; i < a.size(); ++i) m = std::max(m, static_cast<double>(std::fabs(a[i] - b[i])));
    return m;
}
double peak(const std::vector<float>& a, size_t from = 0, size_t to = ~size_t(0)) {
    double m = 0.0;
    for (size_t i = from; i < std::min(to, a.size()); ++i) m = std::max(m, static_cast<double>(std::fabs(a[i])));
    return m;
}

PatchDef with(std::vector<SlotDef> slots) {
    PatchDef p;
    p.name = "t";
    p.slots = std::move(slots);
    return p;
}

// `bypassed` has slot `at` switched off; `reference` is the patch as if the slot were not there. Equal in every block size.
void expectSame(const char* what, const PatchDef& bypassed, const PatchDef& reference) {
    const int total = 24576;
    const std::vector<float> ref = render(reference, total, 512);
    CHECK(peak(ref) > 0.01);  // the reference is not silent, so the comparison means something
    for (int block : {1, 64, 512}) {
        const double d = maxDiff(render(bypassed, total, block), ref);
        if (d > 1e-6) std::printf("  %s, block %d: max difference %g\n", what, block, d);
        CHECK(d <= 1e-6);
    }
}

void rolesTest() {
    // Osc -> contributes 0.
    expectSame("osc", with({slot(Role::Osc, "0.3 * sin1(ph)", -1, true), slot(Role::Osc, "s1 + 0.2 * sin1(3.0 * ph)")}),
               with({slot(Role::Osc, "0.0"), slot(Role::Osc, "s1 + 0.2 * sin1(3.0 * ph)")}));
    // Pitch -> 0 semitones, also when only read through sN and through the pitch source of an Osc.
    expectSame("pitch", with({slot(Role::Pitch, "7.0", -1, true), slot(Role::Osc, "0.3 * sin1(ph)", 0)}),
               with({slot(Role::Pitch, "0.0"), slot(Role::Osc, "0.3 * sin1(ph)", 0)}));
    // Amp -> 1: same as the patch without an Amp slot.
    expectSame("amp", with({slot(Role::Osc, "0.3 * sin1(ph)"), slot(Role::Amp, "exp(-t * 8.0)", -1, true)}),
               with({slot(Role::Osc, "0.3 * sin1(ph)")}));
    // Filter -> the signal passes unchanged.
    expectSame("filter", with({slot(Role::Osc, "0.3 * saw(ph)"), slot(Role::Filter, "-12.0", -1, true)}),
               with({slot(Role::Osc, "0.3 * saw(ph)")}));
    // Shaper -> y = x (also when its own formula would be oversampled).
    expectSame("shaper", with({slot(Role::Osc, "0.8 * sin1(ph)"), slot(Role::Shaper, "tanh(6.0 * x)", -1, true)}),
               with({slot(Role::Osc, "0.8 * sin1(ph)")}));
    // Gate -> 1 (open).
    expectSame("gate", with({slot(Role::Osc, "0.3 * sin1(ph)"), slot(Role::Gate, "0.5 + 0.5 * sin1(t * 5.0)", -1, true)}),
               with({slot(Role::Osc, "0.3 * sin1(ph)")}));
    // Note-Index -> plain note.
    expectSame("note-index", with({slot(Role::NoteIndex, "4.0", -1, true), slot(Role::Osc, "0.3 * sin1(ph)")}),
               with({slot(Role::Osc, "0.3 * sin1(ph)")}));
}

void readsTest() {
    // A slot that reads sN of a bypassed slot gets the neutral value.
    expectSame("read amp", with({slot(Role::Amp, "0.25", -1, true), slot(Role::Osc, "0.3 * sin1(ph) * s1")}),
               with({slot(Role::Amp, "1.0"), slot(Role::Osc, "0.3 * sin1(ph) * s1")}));
    expectSame("read gate", with({slot(Role::Gate, "0.25", -1, true), slot(Role::Osc, "0.3 * sin1(ph) * s1")}),
               with({slot(Role::Gate, "1.0"), slot(Role::Osc, "0.3 * sin1(ph) * s1")}));
    expectSame("read osc", with({slot(Role::Osc, "0.9 * sin1(ph)", -1, true), slot(Role::Osc, "0.3 * sin1(ph) + s1")}),
               with({slot(Role::Osc, "0.0"), slot(Role::Osc, "0.3 * sin1(ph) + s1")}));
    // Control-rate slot read by a control-rate slot (the tick values), then used as pitch source.
    expectSame("read pitch chain", with({slot(Role::Pitch, "12.0", -1, true), slot(Role::Pitch, "s1 + 1.0"), slot(Role::Osc, "0.3 * sin1(ph)", 1)}),
               with({slot(Role::Pitch, "0.0"), slot(Role::Pitch, "s1 + 1.0"), slot(Role::Osc, "0.3 * sin1(ph)", 1)}));
    // A Shaper read by sN gives x of the bypassed Shaper.
    expectSame("read shaper", with({slot(Role::Osc, "0.8 * sin1(ph)"), slot(Role::Shaper, "tanh(6.0 * x)", -1, true), slot(Role::Shaper, "0.5 * s2")}),
               with({slot(Role::Osc, "0.8 * sin1(ph)"), slot(Role::Shaper, "x"), slot(Role::Shaper, "0.5 * s2")}));
}

// The patch file and the document: PatchDef::bypass survives, a bypassed heavy slot is not counted in the cost.
void costTest() {
    PatchDef on = with({slot(Role::Osc, "0.8 * sin1(ph)"), slot(Role::Shaper, "tanh(6.0 * x) + sin1(x * 3.0) + exp(-abs(x))")});
    PatchDef off = on;
    off.slots[1].bypass = true;
    auto a = build(on), b = build(off);
    CHECK(a && b);
    CHECK(b->costPerVoice < a->costPerVoice);
    CHECK(b->maxVoices >= a->maxVoices);
    CHECK(b->bypassMask == 2u && a->bypassMask == 0u);
}

// No click when a slot toggles: Osc fades out and in (the mask comes from setSlotBypass, like host automation and the Session
// do it), the largest step between two samples stays small.
void clickTest() {
    for (int block : {64, 512}) {
        PatchDef on = with({slot(Role::Osc, "0.3 * sin1(ph)")});
        Synth s;
        s.prepare(kSr);
        s.setPatch(build(on));
        std::vector<float> out, l(static_cast<size_t>(block)), r(static_cast<size_t>(block));
        s.noteOn(57, 0.8f);
        auto run = [&](int blocks) {
            for (int i = 0; i < blocks; ++i) {
                s.process(l.data(), r.data(), block);
                out.insert(out.end(), l.begin(), l.end());
            }
        };
        const int per = 24576 / block;
        run(per);
        const size_t toggleAt = out.size();
        s.setSlotBypass(1);
        run(per);
        const size_t backAt = out.size();
        s.setSlotBypassBit(0, false);
        run(per);
        double steady = 0.0, worst = 0.0;
        for (size_t i = 1; i < toggleAt; ++i) steady = std::max(steady, static_cast<double>(std::fabs(out[i] - out[i - 1])));
        for (size_t i = toggleAt; i < out.size(); ++i) worst = std::max(worst, static_cast<double>(std::fabs(out[i] - out[i - 1])));
        bool finite = true;
        for (float x : out) finite = finite && std::isfinite(x);
        CHECK(finite);
        CHECK(steady > 0.001);
        CHECK(worst < 1.3 * steady);  // a hard switch would jump by the full amplitude (about 0.15 after the master gain)
        CHECK(peak(out, toggleAt + 1500, backAt) < 1e-3);  // after the fade the slot is silent
        CHECK(peak(out, toggleAt, toggleAt + block) < peak(out, 0, toggleAt));  // the fade starts in the very first block
        CHECK(peak(out, backAt + 1500) > 0.05);            // and it comes back
    }
    // Same fade whatever the block size: the toggle sits on a block boundary of both.
    auto fade = [](int block) {
        Synth s;
        s.prepare(kSr);
        s.setPatch(build(with({slot(Role::Osc, "0.3 * sin1(ph)")})));
        std::vector<float> out, l(static_cast<size_t>(block)), r(static_cast<size_t>(block));
        s.noteOn(57, 0.8f);
        for (int pos = 0; pos < 9216; pos += block) {
            if (pos == 4608) s.setSlotBypass(1);
            s.process(l.data(), r.data(), block);
            out.insert(out.end(), l.begin(), l.end());
        }
        return out;
    };
    CHECK(maxDiff(fade(64), fade(512)) < 1e-6);
    // Through the exchange (patch with the mask, no explicit mask): the new patch carries it.
    {
        PatchDef off = with({slot(Role::Osc, "0.3 * sin1(ph)", -1, true)});
        Synth s;
        s.prepare(kSr);
        PatchExchange ex;
        s.attachExchange(&ex);
        s.setPatch(build(with({slot(Role::Osc, "0.3 * sin1(ph)")})));
        std::vector<float> l(512), r(512);
        s.noteOn(57, 0.8f);
        for (int i = 0; i < 4; ++i) s.process(l.data(), r.data(), 512);
        ex.publish(build(off));
        for (int i = 0; i < 4; ++i) s.process(l.data(), r.data(), 512);
        CHECK(peak(std::vector<float>(l.begin() + 128, l.end())) < 1e-3);
    }
}

// The other roles, switched off and on again during a held note (P2-11.2), at several places in the waveform. For the roles that
// change the level or the shape, the largest step between two samples stays that of the steady sound. A hard change of the pitch
// keeps the waveform continuous and only kinks it, so there the second difference (the change of the step) is measured.
void roleClickTest() {
    struct Case {
        const char* name;
        std::vector<SlotDef> slots;
        size_t at;    // the slot that is switched
        bool pitched;  // measure the second difference
    };
    const SlotDef osc = slot(Role::Osc, "0.3 * sin1(ph)");
    const Case cases[] = {{"filter", {osc, slot(Role::Filter, "-24.0")}, 1, false},
                          {"shaper", {osc, slot(Role::Shaper, "0.2 * x")}, 1, false},
                          {"gate", {osc, slot(Role::Gate, "0.2")}, 1, false},
                          {"amp", {osc, slot(Role::Amp, "0.2")}, 1, false},
                          {"pitch", {slot(Role::Pitch, "24.0"), slot(Role::Osc, "0.3 * sin1(ph)", 0)}, 0, true},
                          {"note-index", {slot(Role::NoteIndex, "14.0"), osc}, 0, true}};
    constexpr int block = 64;
    for (const Case& c : cases) {
        double worstOff = 0.0, worstOn = 0.0;
        for (int phase = 0; phase < 8; ++phase) {
            Synth s;
            s.prepare(kSr);
            s.setPatch(build(with(c.slots)));
            std::vector<float> out, l(block), r(block);
            s.noteOn(57, 0.8f);
            auto run = [&](int blocks) {
                for (int i = 0; i < blocks; ++i) {
                    s.process(l.data(), r.data(), block);
                    out.insert(out.end(), l.begin(), l.end());
                }
            };
            run(384 + phase);
            const size_t off = out.size();
            s.setSlotBypass(1u << c.at);
            run(384);
            const size_t on = out.size();
            s.setSlotBypass(0);
            run(384);
            auto largest = [&](size_t from, size_t to) {
                double m = 0.0;
                for (size_t i = from; i < to; ++i) {
                    const double d = c.pitched ? out[i] - 2.0 * out[i - 1] + out[i - 2] : out[i] - out[i - 1];
                    m = std::max(m, std::fabs(d));
                }
                return m;
            };
            // The steady sound with the slot on (before) and off (the second half of the middle part).
            const double active = largest(off - 4800, off), bypassed = largest(on - 4800, on);
            const double steady = std::max(active, bypassed);
            CHECK(active > 1e-6 && bypassed > 1e-6);
            CHECK(std::max(active, bypassed) > 1.5 * std::min(active, bypassed));  // the switch really changes the sound
            worstOff = std::max(worstOff, largest(off, off + 4800) / steady);
            worstOn = std::max(worstOn, largest(on, out.size()) / steady);
        }
        std::printf("  %-11s switched off %.2f x, on again %.2f x of the steady sound\n", c.name, worstOff, worstOn);
        CHECK(worstOff < 1.3);
        CHECK(worstOn < 1.3);
    }
}

// An Amp that is switched off: the voice ends exactly as in a patch without an Amp slot: a few ms after note off (2 ms fade).
void voiceEndTest() {
    PatchDef withAmp = with({slot(Role::Osc, "0.3 * sin1(ph)"), slot(Role::Amp, "gate + (1.0 - gate) * exp(-t_off * 60.0)")});
    PatchDef ampOff = withAmp;
    ampOff.slots[1].bypass = true;
    PatchDef noAmp = with({slot(Role::Osc, "0.3 * sin1(ph)")});
    // Renders in blocks of 1 ms: the time the voice is still active after note off, and everything from the note off on.
    struct Release {
        int ms = 0;
        std::vector<float> out;
    };
    auto release = [&](const PatchDef& d) {
        Synth s;
        s.prepare(kSr);
        s.setPatch(build(d));
        std::vector<float> l(48), r(48);
        s.noteOn(57, 0.8f);
        for (int i = 0; i < 200; ++i) s.process(l.data(), r.data(), 48);
        s.noteOff(57);
        Release res;
        for (int i = 0; i < 500; ++i) {
            if (s.activeVoices() > 0) res.ms = i + 1;
            s.process(l.data(), r.data(), 48);
            res.out.insert(res.out.end(), l.begin(), l.end());
        }
        CHECK(s.activeVoices() == 0);
        return res;
    };
    // A patch without Amp: the voice fades out in 2 ms at note off. A switched-off Amp does the same, not the 30 s limit and
    // not the Amp's own release.
    const Release plain = release(noAmp), off = release(ampOff);
    release(withAmp);
    std::printf("  voice end after note off: no Amp %d ms, Amp switched off %d ms\n", plain.ms, off.ms);
    CHECK(plain.ms <= 40);
    CHECK(off.ms <= 40);
    CHECK(off.ms == plain.ms);
    CHECK(peak(plain.out, 0, 48) > 0.01);  // faded, not cut: the first ms after note off still sounds
    CHECK(maxDiff(off.out, plain.out) <= 1e-6);
    // A long Amp release that is still running when the Amp is switched off ends the voice at once (2 ms fade).
    {
        PatchDef slow = with({slot(Role::Osc, "0.3 * sin1(ph)"), slot(Role::Amp, "gate + (1.0 - gate) * exp(-t_off * 0.2)")});
        Synth s;
        s.prepare(kSr);
        s.setPatch(build(slow));
        s.setSlotBypass(0);
        std::vector<float> l(512), r(512);
        s.noteOn(57, 0.8f);
        for (int i = 0; i < 20; ++i) s.process(l.data(), r.data(), 512);
        s.noteOff(57);
        for (int i = 0; i < 40; ++i) s.process(l.data(), r.data(), 512);
        CHECK(s.activeVoices() == 1);  // still releasing
        s.setSlotBypass(2);
        for (int i = 0; i < 4; ++i) s.process(l.data(), r.data(), 480);  // 40 ms
        CHECK(s.activeVoices() == 0);
    }
}

// Patch file: "bypass": true only when set; old patches load with every slot on; round trip.
void fileTest() {
    PatchDef d = with({slot(Role::Osc, "0.3 * sin1(ph)"), slot(Role::Amp, "1.0", -1, true)});
    Document doc = fromPatchDef(d);
    CHECK(doc.slots[1].bypass && !doc.slots[0].bypass);
    const std::string text = serializePatch(doc);
    CHECK(text.find("\"bypass\": true") != std::string::npos);
    CHECK(text.find("\"bypass\": true") == text.rfind("\"bypass\""));  // only the one slot
    ParseResult r = parsePatch(text);
    CHECK(r.errors.empty());
    CHECK(r.doc.slots.size() == 2 && !r.doc.slots[0].bypass && r.doc.slots[1].bypass);
    CHECK(serializePatch(r.doc) == text);
    CHECK(text.find("\"formatVersion\": 1") != std::string::npos);  // an optional field: no version bump
    // Without the flag nothing is written, and a patch written before the field existed loads with every slot on.
    doc.slots[1].bypass = false;
    const std::string plain = serializePatch(doc);
    CHECK(plain.find("bypass") == std::string::npos);
    ParseResult old = parsePatch(plain);
    CHECK(old.errors.empty() && !old.doc.slots[0].bypass && !old.doc.slots[1].bypass);
    // A wrong type is a format error, not ignored.
    std::string bad = text;
    bad.replace(bad.find("\"bypass\": true"), 14, "\"bypass\": 1");
    CHECK(!parsePatch(bad).errors.empty());
}

// The command: one undo step, redo, the inverse restores, no-op is not a history entry; the engine sees it through the exchange.
void commandTest() {
    PatchExchange ex;
    Session s(fromPatchDef(with({slot(Role::Osc, "0.3 * sin1(ph)"), slot(Role::Amp, "0.5")})), &ex);
    const SlotId amp = s.document().slots[1].id;
    const size_t depth = s.undoDepth();
    CommandResult r = s.execute(SetSlotOption{amp, SlotOption::Bypass, 1});
    CHECK(r.ok && r.changed);
    CHECK(s.document().slots[1].bypass);
    CHECK(s.undoDepth() == depth + 1);
    CHECK(!s.execute(SetSlotOption{amp, SlotOption::Bypass, 1}).changed);  // same value: no entry
    CHECK(s.undoDepth() == depth + 1);
    Patch* published = ex.takePending();
    CHECK(published && published->bypassMask == 2u);
    delete published;
    CHECK(s.undo().ok);
    CHECK(!s.document().slots[1].bypass);
    CHECK(s.redo().ok);
    CHECK(s.document().slots[1].bypass);
    CHECK(!s.execute(SetSlotOption{9999, SlotOption::Bypass, 1}).ok);  // unknown slot
    // Changing the role keeps the switch (it belongs to the slot, not to the role).
    CHECK(s.execute(SetRole{amp, Role::Gate}).ok);
    CHECK(s.document().slots[1].bypass);
}
}  // namespace

int main() {
    SQN_COVERS ("P2-11.2");
    rolesTest();
    SQN_COVERS_END ();
    readsTest();
    costTest();
    SQN_COVERS ("P2-11.1");
    clickTest();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-11.2");
    roleClickTest();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-11.3");
    voiceEndTest();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-11.8");
    fileTest();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-11.4");
    commandTest();
    SQN_COVERS_END ();
    std::printf("bypass tests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
