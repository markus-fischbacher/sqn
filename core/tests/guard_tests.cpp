// SPDX-License-Identifier: AGPL-3.0-only
// The guard for changes of an AI that the person has not released (SPEC-mcp 3.4): what the Synth does with it, and every
// way into and out of it in the Session.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "sqn/dice.h"
#include "sqn/engine.h"
#include "sqn/mcp/loudness.h"
#include "sqn/preset_session.h"
#include "sqn/session.h"

namespace {
long long allocations = 0;
bool counting = false;
}  // namespace

void* operator new(std::size_t n) {
    if (counting) ++allocations;
    if (void* p = std::malloc(n ? n : 1)) return p;
    std::abort();
}
void* operator new[](std::size_t n) { return operator new(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    if (counting) ++allocations;
    return std::malloc(n ? n : 1);
}
void* operator new[](std::size_t n, const std::nothrow_t& t) noexcept { return operator new(n, t); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { std::free(p); }

using namespace sqn;

namespace {

int checks = 0, failures = 0;
#define CHECK(c) \
    do { \
        ++checks; \
        if (!(c)) ++failures, std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); \
    } while (0)

double amp(double db) { return std::pow(10.0, db / 20.0); }

constexpr double kRate = 48000.0;
constexpr unsigned kSeeds = 400;  // of testRandomOrder, about ten seconds
constexpr int kBlock = 128;

// A running synth with one held note of `formula`.
struct Player {
    std::unique_ptr<Synth> synth = std::make_unique<Synth>();
    std::vector<float> l = std::vector<float>(kBlock), r = std::vector<float>(kBlock);
    bool started = false;

    explicit Player(const char* formula = "sin1(ph) * 1000.0", bool guard = false, float masterDb = -6.0206f) {
        PatchDef d;
        d.slots = {{Role::Osc, formula, -1}};
        synth->setMasterGainDb(masterDb);
        synth->setGuard(guard);
        synth->prepare(kRate);
        synth->setPatch(compilePatch(d).patch);
    }
    // Renders `seconds`; the samples of the left side are appended to `out`.
    void run(double seconds, std::vector<float>* out = nullptr) {
        for (int pos = 0; pos < static_cast<int>(seconds * kRate); pos += kBlock) {
            MidiEvent e;
            e.type = MidiEvent::Type::NoteOn;
            e.note = 45;
            e.value = 1.0f;
            const int events = started ? 0 : 1;
            started = true;
            counting = true;
            synth->process(l.data(), r.data(), kBlock, nullptr, &e, events);
            counting = false;
            if (out) out->insert(out->end(), l.begin(), l.end());
        }
    }
    double peak(double seconds) {
        std::vector<float> x;
        run(seconds, &x);
        double p = 0;
        for (float v : x) p = std::max(p, static_cast<double>(std::fabs(v)));
        return p;
    }
};

double largestStep(const std::vector<float>& x) {
    double s = 0;
    for (size_t i = 1; i < x.size(); ++i) s = std::max(s, static_cast<double>(std::fabs(x[i] - x[i - 1])));
    return s;
}

void testEngine() {
    // The ceiling is min(person's, master + 5 dB), far below -24 dB too.
    for (const float master : {-6.0206f, -30.0f, -60.0f}) {
        Player p("sin1(ph) * 1000.0", true, master);
        p.run(0.2);
        const double top = std::min(amp(-1.0), amp(master + 5.0));
        const double peak = p.peak(0.3);
        CHECK(peak <= top * 1.001 && peak > top * 0.9);
    }
    {  // the person's own, lower ceiling stays
        Player p("sin1(ph) * 1000.0", true);
        p.synth->setLimiterCeilingDb(-12.0f);
        p.run(0.2);
        CHECK(p.peak(0.2) <= amp(-12.0) * 1.001);
    }
    {  // limiter off: forced on, and off again after the guard
        Player p("sin1(ph) * 1000.0", true, -30.0f);
        p.synth->setLimiterEnabled(false);
        p.run(0.2);
        CHECK(p.peak(0.2) <= amp(-25.0) * 1.001);
        p.synth->setGuard(false);
        p.run(0.5);
        CHECK(p.peak(0.2) > 5.0);
    }
    {  // the master moves while it plays (the person or the host's automation)
        Player p("sin1(ph) * 1000.0", true);
        p.run(0.2);
        for (const float master : {-30.0f, -12.0f, -48.0f, -6.0f}) {
            p.synth->setMasterGainDb(master);
            p.run(0.4);
            const double top = std::min(amp(-1.0), amp(master + 5.0));
            const double peak = p.peak(0.2);
            CHECK(peak <= top * 1.001 && peak > top * 0.9);
        }
    }
    {  // master muted: silence, nothing broken
        Player p("sin1(ph) * 1000.0", true, -200.0f);
        p.run(0.2);
        const double peak = p.peak(0.2);
        CHECK(peak >= 0.0 && peak < 1e-4);
    }
    {  // without the guard, and after it, the output is bit for bit the usual one
        std::vector<float> never, after;
        Player a("sin1(ph) * 3.0"), b("sin1(ph) * 3.0");
        a.run(0.5);
        b.run(0.25);
        b.synth->setGuard(true);
        b.run(0.125);
        b.synth->setGuard(false);
        b.run(0.125);
        a.run(1.0);
        b.run(1.0);
        a.run(0.5, &never);
        b.run(0.5, &after);
        CHECK(never == after);
    }
    // A reset (the host's, or bypass) in the middle of a ramp neither drops the guard nor leaves the ramp hanging.
    for (const int blocks : {1, 4, 40}) {
        Player p("sin1(ph) * 1000.0", false, -30.0f);
        p.run(0.2);
        const double open = p.peak(0.2);
        const auto reset = [&] {
            p.synth->requestReset();
            p.started = false;  // the voices are gone: a new note
        };
        const auto few = [&] { p.run(blocks * kBlock / kRate); };
        p.synth->setGuard(true);
        few();
        reset();
        p.run(0.2);
        CHECK(p.peak(0.2) <= amp(-25.0) * 1.001 && p.peak(0.2) > amp(-25.0) * 0.9);
        p.synth->setGuard(false);
        few();
        reset();
        p.run(0.5);
        CHECK(p.peak(0.2) > open * 0.99);
    }
    // Switching does not click, wherever in the wave it happens: a hard switch would jump by 0.4 and more, the ramps stay
    // below a hundredth of full scale per sample.
    for (const bool limiter : {true, false}) {
        double on = 0, off = 0;
        for (int phase = 0; phase < 8; ++phase) {
            Player p("sin1(ph)", false, -30.0f);
            p.synth->setPatchGainDb(24.0f);
            p.synth->setLimiterEnabled(limiter);
            p.run(0.3 + 0.0027 * phase);
            std::vector<float> a, b;
            p.run(0.02, &a);
            const float last = a.back();
            std::vector<float> in{last}, out;
            p.synth->setGuard(true);
            p.run(0.1, &in);
            out.push_back(in.back());
            p.synth->setGuard(false);
            p.run(0.2, &out);
            on = std::max(on, largestStep(in));
            off = std::max(off, largestStep(out));
            CHECK(std::fabs(in.back()) <= amp(-25.0) * 1.001);
        }
        std::printf("click (limiter %s): largest step on %.4f, off %.4f\n", limiter ? "on" : "off", on, off);
        CHECK(on < 0.015 && off < 0.015);
    }
    CHECK(allocations == 0);
}

// ---------------------------------------------------------------- the session

void ai(Session& s, const Command& c) {
    s.setMcpMark(true);
    CHECK(s.execute(c).ok);
    s.setMcpMark(false);
}
SetParam knob(int index, float value) { return SetParam{ParamKind::Knob, index, value}; }

void testSession() {
    const std::string mark = "ai_unreleased";
    {  // in by a change of the AI, out only by the button; the person's knobs and saving leave it
        Session s(initDocument());
        CHECK(!s.guarded() && s.saveState() == s.save());
        s.execute(knob(0, 0.3f));
        CHECK(!s.guarded());
        ai(s, SetSlotName{s.document().slots[0].id, "x"});
        ai(s, knob(1, 0.4f));
        CHECK(s.guarded());
        s.execute(knob(2, 0.5f));
        s.executeFromHost(knob(3, 0.5f));
        s.executeFromHost(SetSetting{Setting::MasterGainDb, -20});
        CHECK(s.guarded());
        const uint64_t content = s.contentRevision();
        s.release();
        CHECK(!s.guarded() && s.contentRevision() == content && s.saveState() == s.save());
        // below the kept state is a state nobody kept; the way back to it is free again
        CHECK(s.undo().ok && s.guarded());
        CHECK(s.redo().ok && !s.guarded());
    }
    {  // what cannot be heard does not switch it on
        Session s(initDocument());
        ai(s, SetPatchName{"other"});
        ai(s, SetNodePos{CanvasKind::Output, 1, 5, 5, false});
        CHECK(!s.guarded());
    }
    {  // undo and redo carry it
        Session s(initDocument());
        ai(s, knob(0, 0.3f));
        s.release();
        ai(s, knob(0, 0.6f));
        CHECK(s.guarded());
        CHECK(s.undo().ok && !s.guarded());  // back to the released sound
        CHECK(s.redo().ok && s.guarded());
        CHECK(s.undo().ok && s.undo().ok && !s.guarded());  // back to before the AI
        CHECK(s.redo().ok && !s.guarded() && s.redo().ok && s.guarded());
        // the AI's own undo goes back to the mark that was there before
        s.setMcpMark(true);
        CHECK(s.undo().ok);
        s.setMcpMark(false);
        CHECK(!s.guarded());
    }
    {  // many steps of the AI joined to one keep it
        Session s(initDocument(), nullptr, 8);
        s.execute(knob(0, 0.1f));
        for (int i = 0; i < 60; ++i) ai(s, knob(1, i % 2 ? 0.2f : 0.3f));
        CHECK(s.guarded());
        while (s.canUndo()) CHECK(s.undo().ok);
        CHECK(!s.guarded());
        while (s.canRedo()) CHECK(s.redo().ok);
        CHECK(s.guarded());
    }
    {  // the state of the plug-in and the app keeps it, a preset file does not
        Session s(initDocument());
        ai(s, knob(0, 0.3f));
        const std::string state = s.saveState(), file = s.save();
        CHECK(state.find(mark) != std::string::npos && file.find(mark) == std::string::npos);
        Session t(initDocument());
        std::vector<Diagnostic> warnings;
        CHECK(t.loadState(state, &warnings).ok && warnings.empty() && t.guarded() && t.document() == s.document());
        CHECK(t.saveState() == state);
        CHECK(t.loadState(file).ok && !t.guarded());  // a state without it, also an older one
        CHECK(t.loadState(state).ok && t.guarded());
        CHECK(t.loadFromBytes(state).ok && !t.guarded());  // read as a file: only an ignored field
    }
    {  // presets: the person's choice is theirs, the AI's is not; A/B and "back to original" carry it
        Session s(initDocument());
        PresetSession presets(s);
        PresetEntry other;
        other.doc = initDocument();
        other.doc.name = "other";
        other.doc.knobs[0].value = 0.7f;
        other.key = "factory:other";
        s.setMcpMark(true);
        CHECK(presets.load(other).ok);
        s.setMcpMark(false);
        CHECK(s.guarded());
        s.execute(knob(1, 0.9f));
        CHECK(presets.backToOriginal().ok && s.guarded());  // the original is what the AI loaded
        CHECK(presets.selectAb(1).ok && !s.guarded());
        CHECK(presets.selectAb(0).ok && s.guarded());
        CHECK(presets.load(other).ok);  // the same content again: nothing happens, it stays
        Document fresh = initDocument();
        fresh.knobs[0].value = 0.2f;
        CHECK(presets.loadSound(fresh).ok && !s.guarded());
        CHECK(s.undo().ok && s.guarded());  // back to the AI's sound
        CHECK(s.redo().ok && !s.guarded());
        CHECK(s.load(initDocument()).ok && !s.guarded());  // a project or file load
    }
    {  // the Synth is told at once
        Synth synth;
        synth.prepare(kRate);
        PatchExchange exchange;
        synth.attachExchange(&exchange);
        Session s(initDocument(), &exchange);
        s.setSynth(&synth);
        s.execute(SetFormula{s.document().slots.back().id, "sin1(ph) * 1000.0"});
        std::vector<float> l(kBlock), r(kBlock);
        const auto peak = [&](int blocks) {
            double p = 0;
            MidiEvent e;
            e.type = MidiEvent::Type::NoteOn;
            e.note = 45;
            e.value = 1.0f;
            synth.process(l.data(), r.data(), kBlock, nullptr, &e, 1);
            for (int b = 0; b < blocks; ++b) synth.process(l.data(), r.data(), kBlock);
            for (int b = 0; b < 50; ++b) {
                synth.process(l.data(), r.data(), kBlock);
                for (float v : l) p = std::max(p, static_cast<double>(std::fabs(v)));
            }
            return p;
        };
        ai(s, SetSetting{Setting::PatchGainDb, 3.0});
        s.executeFromHost(SetSetting{Setting::MasterGainDb, -30});
        CHECK(peak(100) <= amp(-25.0) * 1.001);
        s.release();
        CHECK(peak(100) > amp(-2.0));
        s.setSynth(nullptr);
    }
}

// The dice (spec 3.4): only a throw that leaves nothing of the AI ends the guard. And what moves parts around keeps it.
void testPartsOfTheAi() {
    const auto thrown = [](const Session& s, DiceMode mode) {
        DiceRequest q;
        q.type = DiceType::Bass;
        q.mode = mode;
        q.strength = 50;
        q.seed = 7;
        DiceCandidate c = diceCandidate(s.document(), q, 0);
        CHECK(c.ok);
        return c.doc;
    };
    const auto osc = [](const Session& s) {
        for (const SlotDoc& d : s.document().slots)
            if (d.role == Role::Osc) return d.id;
        return SlotId{0};
    };
    {
        Session s(initDocument());
        CHECK(s.aiAfterThrow(s.document()) == nullptr);
        ai(s, SetFormula{osc(s), "0.3 * sin1(ph * 2.0)"});
        CHECK(s.aiAfterThrow(thrown(s, DiceMode::New)) == nullptr);   // nothing of the AI stays
        CHECK(thrown(s, DiceMode::Mutate).ai == s.document().ai);  // a mutation is the same sound, changed
        s.execute(SetDiceLocks{DiceLocks{{osc(s)}, {}}});  // the person locks the AI's formula
        CHECK(s.guarded() && s.aiAfterThrow(thrown(s, DiceMode::New)) != nullptr);
        s.release();
        CHECK(s.aiAfterThrow(thrown(s, DiceMode::New)) == nullptr);
    }
    {  // a locked slot the AI did not touch does not count
        Session s(initDocument());
        s.execute(SetDiceLocks{DiceLocks{{osc(s)}, {}}});
        ai(s, SetPatchName{"x"});
        ai(s, knob(20, 0.5f));
        CHECK(s.guarded() && s.aiAfterThrow(thrown(s, DiceMode::New)) == nullptr);
    }
    {  // effects stay through a throw: with one the AI changed, the guard stays
        Session s(initDocument());
        ai(s, SetSetting{Setting::ReverbOn, 1.0});
        CHECK(s.aiAfterThrow(thrown(s, DiceMode::New)) != nullptr);
        // one the person set before the AI came is theirs
        Session t(initDocument());
        t.execute(SetSetting{Setting::ReverbOn, 1.0});
        ai(t, SetFormula{osc(t), "0.3 * sin1(ph * 2.0)"});
        CHECK(t.aiAfterThrow(thrown(t, DiceMode::New)) == nullptr);
        // after a reload nothing says what was there before: it counts
        Session u(initDocument());
        CHECK(u.loadState(s.saveState()).ok && u.guarded() && u.aiAfterThrow(thrown(u, DiceMode::New)) != nullptr);
    }
    {  // what the dice wrote themselves is not the AI's: the next full throw releases
        Session s(initDocument());
        ai(s, SetFormula{osc(s), "0.3 * sin1(ph * 2.0)"});
        s.execute(SetDiceLocks{DiceLocks{{osc(s)}, {}}});
        Document d = thrown(s, DiceMode::New);
        d.ai = s.aiAfterThrow(d);
        CHECK(d.ai != nullptr && d.ai->personGain == d.setting(Setting::PatchGainDb));  // a throw brings its level, as a load does
        s.execute(makeSetPatch(d));
        s.execute(SetDiceLocks{});
        CHECK(s.guarded() && s.aiAfterThrow(thrown(s, DiceMode::New)) == nullptr);
    }
    {  // bindings the AI made: they stay through a throw with their locked slot or knob, and so does the guard
        for (const bool macro : {false, true}) {
            Session s(initDocument());
            if (macro) {
                ai(s, BindMacro{4, 0, 1.0f, 1.0f});
                s.execute(SetDiceLocks{DiceLocks{{}, {4}}});
            } else {
                ai(s, SetFormula{osc(s), "0.5 * sin1(ph)"});
                s.release();
                s.execute(SetDiceLocks{DiceLocks{{osc(s)}, {}}});
                ai(s, BindConstant{0, osc(s), 0, 20});
            }
            CHECK(s.guarded() && s.aiAfterThrow(thrown(s, DiceMode::New)) != nullptr);
        }
    }
    {  // a macro the AI put on the resonance goes with a throw, and stays with a locked Filter
        for (const bool locked : {false, true}) {
            Session s(initDocument());
            CHECK(s.execute(makeSetPatch(thrown(s, DiceMode::New))).ok);  // a sound with a Filter
            SlotId filter = 0;
            for (const SlotDoc& d : s.document().slots)
                if (d.role == Role::Filter) filter = d.id;
            CHECK(filter != 0);
            if (locked) s.execute(SetDiceLocks{DiceLocks{{filter}, {}}});
            ai(s, BindResonanceMacro{0, 0.2f, 0.9f});
            CHECK(s.guarded() && (s.aiAfterThrow(thrown(s, DiceMode::New)) != nullptr) == locked);
        }
    }
    {  // copying A to B, a morph and an inserted slot keep the AI's parts: the guard stays
        Session s(initDocument());
        PresetSession presets(s);
        ai(s, SetFormula{osc(s), "0.3 * sin1(ph * 2.0)"});
        presets.copyAbToOther();
        presets.selectAb(1);
        CHECK(s.guarded());
        s.execute(AddSlot{0, -1, SlotDoc{0, "", Role::Shaper, "tanh(x)"}});
        CHECK(s.guarded());
        MorphDoc m;
        m.present = true;
        m.a = {false, s.document().slots[0].id};
        m.b = {false, s.document().slots[0].id};
        s.execute(SetMorph{0, m});
        CHECK(s.guarded());
    }
}

// "Klang behalten" makes the sound the person's own: what warnings and the gain bound compare with (spec 3.4).
void testReleaseSetsReference() {
    Session s(initDocument());
    const SlotId osc = s.document().slots[0].id;
    const auto gain = [&] { return s.document().setting(Setting::PatchGainDb); };
    const auto formula = [](const Document& d) { return d.slots[0].formula; };
    const std::string mine = formula(s.document());
    const double before = gain();
    s.execute(SetSetting{Setting::Unison, 1.0});  // something of the person's, so that there is a step to go back to
    ai(s, SetFormula{osc, "0.3 * sin1(ph * 2.0)"});
    ai(s, SetSetting{Setting::PatchGainDb, before + 4.0});
    CHECK(formula(s.personSound()) == mine && s.personPatchGain() == before && s.releases() == 0);
    s.release();
    CHECK(s.releases() == 1 && s.personSound() == s.document() && s.personPatchGain() == before + 4.0);
    // a change of the AI after it is compared with the kept sound
    ai(s, SetFormula{osc, "0.5 * sin1(ph)"});
    CHECK(formula(s.personSound()) == "0.3 * sin1(ph * 2.0)");
    // undo over the release: the sound and the references are those of the step the person goes back to
    CHECK(s.undo().ok && !s.guarded() && s.personSound() == s.document());
    // back to a step of the AI: that one was never kept and does not become the person's
    CHECK(s.undo().ok && s.guarded() && gain() == before);
    CHECK(s.personPatchGain() == before && formula(s.personSound()) == "0.3 * sin1(ph * 2.0)");  // the level is that of the state
    CHECK(s.redo().ok && !s.guarded() && s.personPatchGain() == before + 4.0 && s.personSound() == s.document());
    // saved and loaded: the kept sound is the person's, without a guard
    Session t(initDocument());
    CHECK(t.loadState(s.saveState()).ok && !t.guarded());
    CHECK(t.personSound() == t.document() && t.personPatchGain() == s.personPatchGain());
    // the bytes from a copy are those of the session, guarded or not
    CHECK(Session::stateBytes(s.document(), s.guarded()) == s.saveState());
    ai(s, knob(3, 0.5f));
    CHECK(s.guarded() && Session::stateBytes(s.document(), s.guarded()) == s.saveState() && s.saveState() != s.save());
}

// Undo, redo and A/B between the steps of an AI make nothing the person's: the +6 dB bound cannot be ratcheted up
// (spec 3.4), and the sound the warnings compare with stays.
void testOwnSoundStays() {
    for (const bool ab : {false, true}) {
        Session s(initDocument());
        PresetSession presets(s);
        const auto gain = [&] { return s.document().setting(Setting::PatchGainDb); };
        const double start = gain();
        const Document own = s.document();
        for (int round = 0; round < 3; ++round) {
            ai(s, SetSetting{Setting::PatchGainDb, std::min(24.0, gain() + 5.9)});
            if (ab) {
                presets.selectAb(1);
                presets.selectAb(0);
            } else {
                CHECK(s.undo().ok && s.redo().ok);
            }
            CHECK(s.personPatchGain() == start && s.personSound() == own);
        }
        // the person turns the level themselves: that counts
        s.execute(SetSetting{Setting::PatchGainDb, -3.0});
        CHECK(s.guarded() && s.personPatchGain() == -3.0 && s.personSound() == s.document());
    }
    {  // redo of an AI step after the person's undo took it away
        Session s(initDocument());
        const Document own = s.document();
        ai(s, SetSetting{Setting::PatchGainDb, own.setting(Setting::PatchGainDb) + 5.0});
        CHECK(s.undo().ok && !s.guarded() && s.redo().ok && s.guarded());
        CHECK(s.personSound() == own && s.personPatchGain() == own.setting(Setting::PatchGainDb));
    }
    {  // a project that is loaded is the person's, also one that was saved under the guard
        Session s(initDocument()), t(initDocument());
        ai(s, SetSetting{Setting::PatchGainDb, 3.0});
        ai(t, SetSetting{Setting::PatchGainDb, 5.0});
        CHECK(t.loadState(s.saveState()).ok && t.guarded());
        CHECK(t.personSound() == t.document() && t.personPatchGain() == 3.0);
    }
}

// ---------------------------------------------------------------- the guard ends: what sounded under it goes first

constexpr const char* kLoud = "sin1(ph) * 1000.0";

// A session with a playing Synth, as in the plug-in. The sound of the person is quiet, the master at -30.
struct Live {
    PatchExchange exchange;
    Session s{initDocument(), &exchange};
    std::unique_ptr<Synth> synth = std::make_unique<Synth>();
    SlotId osc = 0, amp = 0;
    double ownPeak = 0.0;
    Live() {
        for (const SlotDoc& d : s.document().slots) {
            if (d.role == Role::Osc) osc = d.id;
            if (d.role == Role::Amp) amp = d.id;
        }
        synth->attachExchange(&exchange);
        synth->prepare(kRate);
        s.setSynth(synth.get());
        s.load(s.document());
        s.execute(SetSetting{Setting::MasterGainDb, -30.0});
        on();
        run(0.3);
        ownPeak = peak(0.3);
        off();
        run(2.0);
    }
    ~Live() { s.setSynth(nullptr); }
    void event(MidiEvent::Type type, int note) {
        MidiEvent e;
        e.type = type;
        e.note = note;
        e.value = 1.0f;
        float l[kBlock], r[kBlock];
        synth->process(l, r, kBlock, nullptr, &e, 1);
    }
    void on(int note = 45) { event(MidiEvent::Type::NoteOn, note); }
    void off(int note = 45) { event(MidiEvent::Type::NoteOff, note); }
    double peak(double seconds) {
        double p = 0.0;
        float l[kBlock], r[kBlock];
        for (int i = 0; i < static_cast<int>(seconds * kRate / kBlock); ++i) {
            synth->process(l, r, kBlock);
            for (int k = 0; k < kBlock; ++k) p = std::max(p, static_cast<double>(std::fabs(l[k])));
        }
        exchange.collectGarbage();
        return p;
    }
    void run(double seconds) { peak(seconds); }
    // Never louder than the guard allows, from here on for `seconds`.
    bool held(double seconds) { return peak(seconds) <= amp_(-25.0) * 1.001; }
    static double amp_(double db) { return std::pow(10.0, db / 20.0); }
};

void testGuardEnds() {
    const auto loud = [](Live& v) { ai(v.s, SetFormula{v.osc, kLoud}); };
    {  // the AI alone: a sound that never ends, one note of the person, undone twice
        Live v;
        ai(v.s, SetFormula{v.amp, "1.0"});
        loud(v);
        v.on();
        v.off();
        v.run(0.5);
        CHECK(v.peak(0.2) > v.ownPeak);  // it drones, held by the guard
        CHECK(v.s.undo().ok && v.s.undo().ok && !v.s.guarded());
        CHECK(v.held(1.0));
        CHECK(v.peak(0.5) < 1e-4);  // and it is gone
    }
    {  // the person undoes with a key held: the old sound goes, the key strikes anew with the own sound
        Live v;
        loud(v);
        v.on();
        v.run(0.5);
        CHECK(v.s.undo().ok && !v.s.guarded());
        CHECK(v.held(0.3));
        const double after = v.peak(0.3);
        CHECK(after > 0.5 * v.ownPeak && after < 2.0 * v.ownPeak);
    }
    {  // the person loads a sound while the AI's plays (no burst while the old voices fade)
        Live v;
        loud(v);
        v.on();
        v.run(0.5);
        v.s.execute(switchPatchCommand(v.s.document(), initDocument()));
        CHECK(!v.s.guarded() && v.held(1.0));
    }
    for (const bool load : {false, true}) {  // echoes of the AI sound, then undo or a load
        Live v;
        ai(v.s, SetSetting{Setting::DelayOn, 1.0});
        ai(v.s, SetSetting{Setting::DelayFeedback, 0.95});
        ai(v.s, SetSetting{Setting::DelayMix, 1.0});
        loud(v);
        v.on();
        v.run(1.0);
        v.off();
        v.run(0.5);
        CHECK(v.peak(0.3) > 0.0);
        if (load) v.s.execute(switchPatchCommand(v.s.document(), initDocument()));
        else while (v.s.guarded()) CHECK(v.s.undo().ok);
        CHECK(v.held(2.0));
        CHECK(v.peak(0.5) < 1e-4);
    }
    {  // several undos in a row, and a new note in the middle of the fade: it is of the new sound and stays
        Live v;
        loud(v);
        ai(v.s, SetFormula{v.osc, "sin1(ph) * 900.0"});
        v.on();
        v.run(0.3);
        CHECK(v.s.undo().ok && v.s.guarded() && v.s.undo().ok && !v.s.guarded());
        v.on(57);
        CHECK(v.held(0.3));
        CHECK(v.peak(0.3) > 0.5 * v.ownPeak);
    }
    {  // on again while the old sound still runs out: the ceiling never rises
        Live v;
        loud(v);
        v.on();
        v.run(0.3);
        CHECK(v.s.undo().ok);
        v.run(0.01);
        loud(v);
        CHECK(v.s.guarded());
        v.on(57);
        CHECK(v.held(1.0));
    }
    {  // nothing is processed between the change and the end of the guard, then a reset
        Live v;
        loud(v);
        v.on();
        v.run(0.3);
        CHECK(v.s.undo().ok);
        v.synth->requestReset();
        v.on();
        CHECK(v.held(0.2) && v.peak(0.3) > 0.5 * v.ownPeak);
    }
    {  // a Synth that was not running: prepare starts empty, nothing hangs
        Live v;
        loud(v);
        v.on();
        CHECK(v.s.undo().ok);
        v.synth->prepare(kRate);
        v.on();
        CHECK(v.peak(0.3) > 0.5 * v.ownPeak);
    }
    {  // "Klang behalten" interrupts nothing, but a voice of an earlier step that rings on is not what was kept
        Live v;
        ai(v.s, SetFormula{v.amp, "1.0"});
        loud(v);
        v.on();
        v.off();
        v.run(0.3);
        ai(v.s, SetFormula{v.amp, "min(t * 200.0, 1.0) * exp(-t_off * 8.0)"});  // the AI makes it end again: the drone plays on
        ai(v.s, SetFormula{v.osc, "sin1(ph)"});
        v.run(0.3);
        v.s.release();
        v.run(0.5);  // the voice and the rest in the DC filter are gone
        CHECK(!v.s.guarded() && v.peak(0.5) < 1e-4);
    }
}

// "Klang behalten": only what the kept patch itself plays may get louder.
void testKeepRaisesOnlyTheKeptSound() {
    constexpr const char* kQuiet = "sin1(ph) * 0.01";
    for (const Setting fx : {Setting::DelayOn, Setting::ReverbOn}) {  // echoes and reverb of a loud step, then a quiet one
        Live v;
        ai(v.s, SetSetting{fx, 1.0});
        if (fx == Setting::DelayOn) {
            ai(v.s, SetSetting{Setting::DelayFeedback, 0.95});
            ai(v.s, SetSetting{Setting::DelayMix, 1.0});
        } else {
            ai(v.s, SetSetting{Setting::ReverbDecay, 10.0});
            ai(v.s, SetSetting{Setting::ReverbMix, 1.0});
        }
        ai(v.s, SetFormula{v.osc, kLoud});
        v.on();
        v.run(1.0);
        v.off();
        v.run(0.2);
        ai(v.s, SetFormula{v.osc, kQuiet});
        CHECK(v.peak(0.4) > 0.1 * v.ownPeak);  // the tail is still there
        v.s.release();
        CHECK(v.held(0.2));
        v.run(0.5);  // the rest in the DC filter
        CHECK(v.peak(1.0) < 1e-3 * v.ownPeak);
    }
    for (const VoiceMode mode : {VoiceMode::Poly, VoiceMode::Mono, VoiceMode::Legato}) {  // a key held over two versions
        Live v;
        v.synth->setVoiceMode(mode);
        ai(v.s, SetFormula{v.osc, kLoud});
        v.on();
        v.run(0.3);
        ai(v.s, SetFormula{v.osc, kQuiet});
        v.run(0.3);
        CHECK(v.peak(0.2) > v.ownPeak);  // the key still plays the loud version
        v.s.release();
        CHECK(v.held(0.05));
        v.run(0.3);
        const double kept = v.peak(0.3);
        CHECK(kept > 0.0 && kept < 0.1 * v.ownPeak);  // struck anew with the kept sound
        v.off();
        v.run(1.0);
        CHECK(v.peak(0.3) < 1e-4);  // and the key still ends it
    }
    {  // the knobs changed, not the patch: the echoes of the louder setting go, the held note stays as it is
        Live v;
        ai(v.s, SetSetting{Setting::DelayOn, 1.0});
        ai(v.s, SetSetting{Setting::DelayFeedback, 0.95});
        ai(v.s, SetFormula{v.osc, "sin1(ph) * (0.01 + k1 * k1 * 1000.0)"});
        ai(v.s, SetParam{ParamKind::Knob, 0, 1.0f});
        v.on();
        v.run(1.0);
        v.off();
        ai(v.s, SetParam{ParamKind::Knob, 0, 0.0f});
        v.run(0.3);
        v.s.release();
        CHECK(v.held(0.2));
        CHECK(v.peak(1.0) < 0.1 * v.ownPeak);
    }
    // The key was struck after the last change of the sound: "Klang behalten" changes nothing but the ceiling. The sound
    // stays under half the guard's ceiling, where the limiter does nothing, so the samples must be the same.
    {
        Live keeps, waits;
        for (Live* v : {&keeps, &waits}) {
            ai(v->s, SetFormula{v->osc, "sin1(ph) * 0.2"});
            v->on();
            v->run(0.7);
        }
        keeps.s.release();
        bool same = true;
        double p = 0.0;
        for (int i = 0; i < 400; ++i) {
            float al[kBlock], ar[kBlock], bl[kBlock], br[kBlock];
            keeps.synth->process(al, ar, kBlock);
            waits.synth->process(bl, br, kBlock);
            same = same && std::memcmp(al, bl, sizeof al) == 0 && std::memcmp(ar, br, sizeof ar) == 0;
            for (float x : al) p = std::max(p, static_cast<double>(std::fabs(x)));
        }
        CHECK(same && p > 0.0);
    }
    {  // the same patch, but a knob went up and back while the key was held: what the voice kept of it goes
        Live v;
        ai(v.s, SetFormula{v.osc, "sin1(ph) * (0.005 + integ(max(0.0, 0.2 - abs(k1 - 0.5)) * 25000.0))"});
        ai(v.s, SetParam{ParamKind::Knob, 0, 0.0f});
        v.on();
        v.run(0.3);
        ai(v.s, SetParam{ParamKind::Knob, 0, 0.5f});
        v.run(0.3);
        ai(v.s, SetParam{ParamKind::Knob, 0, 0.0f});
        v.run(0.3);
        CHECK(v.peak(0.2) > v.ownPeak);
        v.s.release();
        CHECK(v.held(0.05));
        v.run(0.5);
        const double kept = v.peak(0.3);
        CHECK(kept > 0.0 && kept < 0.1 * v.ownPeak);
    }
    {  // echoes of a voice that was still silent when its patch was replaced
        Live v;
        ai(v.s, SetSetting{Setting::DelayOn, 1.0});
        ai(v.s, SetSetting{Setting::DelayFeedback, 0.95});
        ai(v.s, SetSetting{Setting::DelayMix, 0.6});
        ai(v.s, SetFormula{v.osc, "sin1(ph) * 1000.0 * min(1.0, max(0.0, (t - 2.0) * 100.0))"});
        v.on();
        v.run(0.5);
        ai(v.s, SetFormula{v.osc, "sin1(ph) * 0.005"});
        v.run(3.0);
        v.off();
        v.run(0.2);
        v.s.release();
        CHECK(v.held(0.2));
        v.run(0.5);
        CHECK(v.peak(1.0) < 0.1 * v.ownPeak);
    }
    for (const bool limiter : {true, false}) {  // a note that starts as the guard comes on is under the ceiling from its first sample
        Live v;
        v.synth->setLimiterEnabled(limiter);
        v.run(0.1);
        ai(v.s, SetFormula{v.osc, kLoud});
        MidiEvent e;
        e.type = MidiEvent::Type::NoteOn;
        e.note = 57;
        e.value = 1.0f;
        float l[kBlock], r[kBlock];
        double p = 0.0;
        for (int i = 0; i < 20; ++i) {
            v.synth->process(l, r, kBlock, nullptr, &e, i == 0 ? 1 : 0);
            for (float x : l) p = std::max(p, static_cast<double>(std::fabs(x)));
        }
        CHECK(p > 0.5 * v.ownPeak && p <= Live::amp_(-25.0) * 1.001);
    }
}

// "Klang behalten" releases the state that is heard and what the person makes of it, no other state of the AI.
void testReleaseIsThisStateOnly() {
    const auto formula = [](const Session& s, SlotId id) { return s.document().slots[static_cast<size_t>(s.document().slotIndex(id))].formula; };
    const std::string loud = kLoud;
    const SlotId osc = initDocument().slots[0].id;
    for (const bool knobOnly : {false, true}) {  // the person edits, keeps that, then takes their own edit back
        Session s(initDocument());
        ai(s, SetFormula{osc, loud});
        if (knobOnly) s.execute(knob(0, 0.3f));
        else s.execute(SetFormula{osc, "0.3 * sin1(ph)"});
        s.release();
        CHECK(!s.guarded());
        CHECK(s.undo().ok && s.guarded() && formula(s, osc) == loud);
        CHECK(s.redo().ok && !s.guarded());  // the kept state again
        s.execute(knob(1, 0.77f));
        CHECK(!s.guarded());
        CHECK(s.undo().ok);
        CHECK(!s.guarded());
        CHECK(s.redo().ok);
        CHECK(!s.guarded());
    }
    {  // keep after an undo: the later state of the AI stays unreleased
        Session s(initDocument());
        ai(s, SetFormula{osc, "0.3 * sin1(ph)"});
        ai(s, SetFormula{osc, loud});
        CHECK(s.undo().ok);
        s.release();
        CHECK(s.redo().ok && s.guarded() && s.undo().ok && !s.guarded() && s.undo().ok && !s.guarded());
    }
    {  // A/B: the copy of the AI's sound made before is its own state
        Session s(initDocument());
        PresetSession presets(s);
        ai(s, SetFormula{osc, loud});
        presets.copyAbToOther();
        CHECK(presets.selectAb(1).ok && s.guarded());
        s.execute(SetFormula{osc, "0.3 * sin1(ph)"});
        s.release();
        CHECK(presets.selectAb(0).ok && s.guarded() && formula(s, osc) == loud);
        CHECK(presets.selectAb(1).ok && !s.guarded());
    }
    {  // in the middle of a gesture
        Session s(initDocument());
        ai(s, SetFormula{osc, loud});
        s.beginGesture();
        s.execute(knob(0, 0.3f));
        s.release();
        s.execute(knob(0, 0.6f));
        s.endGesture();
        CHECK(!s.guarded() && s.undo().ok && !s.guarded() && s.undo().ok && s.undo().ok);
    }
    {  // the person's level follows their own undo and redo, the steps of an AI do not move it
        Session s(initDocument());
        const double start = s.personPatchGain();
        ai(s, SetFormula{osc, "0.9 * sin1(ph)"});
        s.execute(SetSetting{Setting::PatchGainDb, 18.0});
        CHECK(s.personPatchGain() == 18.0);
        CHECK(s.undo().ok && s.guarded() && s.personPatchGain() == start);
        CHECK(s.redo().ok && s.personPatchGain() == 18.0);
        ai(s, SetSetting{Setting::PatchGainDb, -12.0});
        CHECK(s.personPatchGain() == 18.0 && s.undo().ok && s.personPatchGain() == 18.0);
        CHECK(s.undo().ok && s.personPatchGain() == start && s.undo().ok && !s.guarded() && s.personPatchGain() == start);
    }
}

// Undo, a load: the old sound goes, also where only the new one has an effect on that could take it in.
void testCutFeedsNoNewEcho() {
    Live v;
    ai(v.s, SetFormula{v.osc, kLoud});
    v.on();
    v.run(0.5);
    Document quiet = initDocument();
    quiet.slots[0].formula = "sin1(ph) * 0.005";
    quiet.settings[static_cast<size_t>(Setting::MasterGainDb)] = -30.0;
    quiet.settings[static_cast<size_t>(Setting::DelayOn)] = 1.0;
    quiet.settings[static_cast<size_t>(Setting::DelayMix)] = 0.6;
    CHECK(PresetSession(v.s).loadSound(quiet).ok && !v.s.guarded());
    v.run(0.15);
    CHECK(v.peak(2.0) < 0.1 * v.ownPeak);
}

// What a loud voice leaves in the DC filter must not come through at "Klang behalten", also when the voice is gone already.
void testKeepAfterPanic() {
    for (int blocks = 1; blocks <= 20; ++blocks) {
        Live v;
        ai(v.s, SetFormula{v.osc, "sin1(ph) * 100000.0"});
        v.on();
        v.run(0.3);
        ai(v.s, SetFormula{v.osc, "sin1(ph) * 0.005"});
        v.synth->requestPanic();
        float l[kBlock], r[kBlock];
        for (int i = 0; i < blocks; ++i) v.synth->process(l, r, kBlock);
        v.s.release();
        CHECK(v.held(0.3));
    }
}

// What the history does not know of: values the host moved. And steps that do not change the sound.
void testReleaseBySound() {
    const SlotId osc = initDocument().slots[0].id;
    for (const bool editAfter : {false, true}) {  // the person turns the AI's knob down through the host, keeps, undo, redo
        Session s(initDocument());
        ai(s, knob(0, 0.0f));
        ai(s, SetFormula{osc, "sin1(ph) * (0.005 + k1 * 1000.0)"});
        ai(s, knob(0, 1.0f));
        CHECK(s.executeFromHost(knob(0, 0.0f)).ok);
        s.release();
        if (editAfter) s.execute(knob(1, 0.77f));
        CHECK(!s.guarded());
        if (editAfter) CHECK(s.undo().ok);
        CHECK(s.undo().ok);
        CHECK(s.redo().ok && s.guarded() && s.document().knobs[0].value > 0.9f);
        if (editAfter) CHECK(s.redo().ok && s.guarded());
    }
    for (int step = 0; step < 4; ++step) {  // undo of a step that cannot be heard leaves the kept sound kept
        Session s(initDocument());
        ai(s, SetFormula{osc, "0.3 * sin1(ph)"});
        if (step == 0) CHECK(s.execute(SetNodePos{CanvasKind::Slot, osc, 10.0f, 20.0f, false}).ok);
        if (step == 1) CHECK(s.execute(SetPatchName{"x"}).ok);
        if (step == 2) CHECK(s.execute(SetSetting{Setting::MasterGainDb, -31.0}).ok);
        if (step == 3) CHECK(s.execute(SetDiceLocks{DiceLocks{{osc}, {}}}).ok);
        s.release();
        CHECK(s.undo().ok && !s.guarded());
        CHECK(s.redo().ok && !s.guarded());
    }
    {  // "back to original" where the original is the kept sound
        Session s(initDocument());
        PresetSession presets(s);
        Document other = initDocument();
        other.knobs[0].value = 0.7f;
        s.setMcpMark(true);
        CHECK(presets.loadSound(other).ok);
        s.setMcpMark(false);
        s.release();
        s.execute(knob(0, 0.2f));
        CHECK(presets.backToOriginal().ok && !s.guarded());
    }
}

// Random order of what an AI, a person and a host do, fixed seed. After every step nothing may sound over the larger of the
// guard's ceiling and what the current patch alone gives with fresh voices; and a loud formula is only ever without the guard
// if it was kept. Loud formulas come from the AI only, so both hold in every state, kept loud ones too.
void testRandomOrder() {
    const std::string quiet = "sin1(ph) * 0.005", loud = kLoud;
    const std::string later = "sin1(ph) * (0.005 + 1000.0 * min(1.0, max(0.0, t - 0.3)))";
    // Loud only in a voice that lived through a value that is gone again: a knob, a macro, the pad, the tuning.
    const std::array<std::string, 4> remembers = {"sin1(ph) * (0.005 + integ(max(0.0, 0.2 - abs(k1 - 0.5)) * 25000.0))",
                                                  "sin1(ph) * (0.005 + integ(max(0.0, 0.2 - abs(m1 - 0.5)) * 25000.0))",
                                                  "sin1(ph) * (0.005 + integ(max(0.0, 0.2 - abs(xy_x - 0.9)) * 25000.0))",
                                                  "sin1(ph) * (0.005 + integ(max(0.0, 3.0 - abs(freq - 120.0)) * 2000.0))"};
    const auto moved = [](int what, bool there) -> Command {  // the value `remembers[what]` reads
        if (what == 0) return SetParam{ParamKind::Knob, 0, there ? 0.5f : 0.0f};
        if (what == 1) return SetParam{ParamKind::Macro, 0, there ? 0.5f : 0.0f};
        if (what == 2) return SetParam{ParamKind::XyX, 0, there ? 0.9f : 0.1f};
        return SetSetting{Setting::TuningA4, there ? 480.0 : 440.0};
    };
    for (const std::string& r : remembers) {  // a formula with a mistake would leave the last good one playing
        PatchDef def;
        def.slots = {{Role::Osc, r, -1}};
        CHECK(compilePatch(def).patch != nullptr);
    }
    int broken = 0, keptStates = 0;
    for (unsigned seed = 1; seed <= kSeeds && broken == 0; ++seed) {
        std::mt19937 g(seed);
        const auto pick = [&](int n) { return static_cast<int>(g() % static_cast<unsigned>(n)); };
        Live v;
        PresetSession presets(v.s);
        v.s.execute(SetFormula{v.osc, quiet});
        std::set<std::string> kept;
        std::set<int> keys;
        bool was = false;  // the guard at the last block that was rendered
        const auto robot = [&](const Command& c) {  // the AI; some of its commands do not fit what the dice left
            v.s.setMcpMark(true);
            v.s.execute(c);
            v.s.setMcpMark(false);
        };
        const auto osc = [&] {
            for (const SlotDoc& d : v.s.document().slots)
                if (d.role == Role::Osc) return d;
            return SlotDoc{};
        };
        const auto formula = [&](const std::string& text) { return SetFormula{osc().id, text}; };
        const auto keep = [&] {
            if (!v.s.guarded()) return;
            kept.insert(osc().formula);
            ++keptStates;
            v.s.release();
        };
        const auto render = [&](double seconds) {
            double p = 0.0;
            float l[kBlock], r[kBlock];
            for (int i = 0; i < static_cast<int>(seconds * kRate / kBlock); ++i) {
                v.synth->process(l, r, kBlock);
                for (float x : l) p = std::max(p, static_cast<double>(std::fabs(x)));
            }
            v.exchange.collectGarbage();
            return p;
        };
        const auto hold = [&](int key) {
            if (keys.insert(key).second) v.on(key);
        };
        for (int step = 0; step < 40 && broken == 0; ++step) {
            const double master = v.s.document().setting(Setting::MasterGainDb);
            const int op = pick(31);
            switch (op) {
                case 0: robot(formula(loud)); break;
                case 1: robot(formula(quiet)); break;
                case 2: robot(formula(remembers[static_cast<size_t>(pick(4))])); break;
                case 3: robot(formula(later)); break;
                case 4: robot(moved(pick(4), pick(2) == 0)); break;
                case 5: v.s.executeFromHost(moved(pick(2), pick(2) == 0)); break;
                case 6: robot(SetSetting{Setting::DelayOn, static_cast<double>(pick(2))}); break;
                case 7: robot(SetSetting{Setting::DelayFeedback, 0.95}); break;
                case 8: robot(SetSetting{Setting::ReverbOn, static_cast<double>(pick(2))}); break;
                case 9: v.s.execute(formula(quiet)); break;
                case 10: v.s.execute(knob(1, pick(2) ? 0.3f : 0.7f)); break;
                case 11: v.s.execute(SetParam{ParamKind::Morph, 0, pick(2) ? 0.3f : 0.7f}); break;
                case 12: case 13: v.s.undo(); break;
                case 14: case 15: v.s.redo(); break;
                case 16: case 17: case 18: keep(); break;
                case 19: presets.selectAb(pick(2)); break;
                case 20: presets.copyAbToOther(); break;
                case 21: v.s.execute(switchPatchCommand(v.s.document(), initDocument())); break;
                case 22: {  // a new throw of the dice
                    DiceRequest q;
                    q.type = DiceType::Bass;
                    q.seed = g();
                    DiceCandidate c = diceCandidate(v.s.document(), q, 0);
                    if (!c.ok) break;
                    c.doc.ai = v.s.aiAfterThrow(c.doc);
                    v.s.execute(switchPatchCommand(v.s.document(), c.doc));
                    break;
                }
                case 23: v.synth->requestPanic(); break;
                case 24: v.synth->requestReset(), keys.clear(); break;
                case 25: case 26: case 27: case 28: {  // a voice remembers a value that goes there and back, then Keep
                    const int what = op - 25;
                    robot(moved(what, false));
                    robot(formula(remembers[static_cast<size_t>(what)]));
                    if (keys.count(45) != 0) v.off(45), keys.erase(45);
                    hold(45);  // struck after the formula: only the value changes from here
                    // The tuning goes to the Synth directly, as a setting the app sets itself does: no new patch tells of it.
                    if (what == 3) v.synth->setTuning(480.0f);
                    else robot(moved(what, true));
                    render(0.2);
                    if (what == 3) v.synth->setTuning(440.0f);
                    else robot(moved(what, false));
                    render(0.1);
                    was = v.s.guarded();
                    keep();
                    break;
                }
                default: break;  // only the notes below
            }
            if (pick(6) == 0) continue;  // the next step comes before the audio thread looks
            // Without the guard before and after, what rings on is the person's own, however loud: start it anew.
            if (!was && !v.s.guarded()) {
                v.synth->requestReset();
                keys.clear();
            }
            if (v.s.document().setting(Setting::MasterGainDb) != master) render(0.05);  // their own volume glides over 10 ms
            const int key = 45 + 7 * pick(2);
            if (keys.count(key) == 0 && pick(2) == 0) hold(key);
            else if (keys.count(key) != 0 && pick(3) == 0) v.off(key), keys.erase(key);
            if (!was && v.s.guarded()) render(0.02);  // the ceiling glides down for what already played
            was = v.s.guarded();
            const double p = render(pick(4) == 0 ? 0.4 : 0.06);
            const std::string now = osc().formula;
            if (!v.s.guarded() && (now == loud || now == later) && kept.count(now) == 0) {
                std::printf("seed %u step %d op %d: a loud formula without the guard that was never kept\n", seed, step, op);
                ++broken;
            }
            // The guard's ceiling: 5 dB above the person's master (their undo may move it), at most their limiter's.
            const double ceiling = Live::amp_(std::min(v.s.document().setting(Setting::MasterGainDb) + 5.0, v.s.document().setting(Setting::LimiterCeilingDb)));
            if (p <= ceiling * 1.001) continue;
            double alone = 0.0;
            if (!v.s.guarded()) {
                const Document& d = v.s.document();
                Synth fresh;
                applyEngineSettings(d, fresh);
                applyParams(d, fresh);
                fresh.prepare(kRate);
                fresh.setPatch(compilePatch(toPatchDef(d)).patch);
                float l[kBlock], r[kBlock];
                for (int i = 0; i < static_cast<int>(1.5 * kRate / kBlock); ++i) {
                    MidiEvent e[2];
                    for (int k = 0; k < 2; ++k) e[k].type = MidiEvent::Type::NoteOn, e[k].note = 45 + 7 * k, e[k].value = 1.0f;
                    fresh.process(l, r, kBlock, nullptr, e, i == 0 ? 2 : 0);
                    for (float x : l) alone = std::max(alone, static_cast<double>(std::fabs(x)));
                }
            }
            if (p > std::max(ceiling, alone) * 1.05) {
                std::printf("seed %u step %d op %d: peak %.1f dBFS, allowed %.1f (guard %d)\n", seed, step, op, 20.0 * std::log10(p),
                            20.0 * std::log10(std::max(ceiling, alone)), static_cast<int>(v.s.guarded()));
                ++broken;
            }
        }
    }
    CHECK(broken == 0 && keptStates > 100);
}

void testReleaseRise() {
    Document d = initDocument();
    d.slots.back().formula = "sin1(ph) * 1000.0";
    const auto never = [] { return false; };
    const auto low = mcp::releaseRise(d, -30.0, never), usual = mcp::releaseRise(initDocument(), -6.0206, never);
    CHECK(low && *low > 15.0);
    CHECK(usual && *usual < 0.5);
    CHECK(!mcp::releaseRise(d, -30.0, [] { return true; }));
}

}  // namespace

int main() {
    testEngine();
    testSession();
    testPartsOfTheAi();
    testReleaseSetsReference();
    testOwnSoundStays();
    testGuardEnds();
    testKeepRaisesOnlyTheKeptSound();
    testReleaseIsThisStateOnly();
    testReleaseBySound();
    testKeepAfterPanic();
    testCutFeedsNoNewEcho();
    testRandomOrder();
    testReleaseRise();
    std::printf("guard tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
