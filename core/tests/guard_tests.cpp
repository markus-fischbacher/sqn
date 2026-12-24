// SPDX-License-Identifier: AGPL-3.0-only
// The guard for changes of an AI that the person has not released (SPEC-mcp 3.4): what the Synth does with it, and every
// way into and out of it in the Session.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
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
        // released stays released through the person's undo and redo of their own steps
        CHECK(s.undo().ok && !s.guarded());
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
        CHECK(d.ai != nullptr && d.ai->serial == s.document().ai->serial);
        s.execute(makeSetPatch(d));
        s.execute(SetDiceLocks{});
        CHECK(s.guarded() && s.aiAfterThrow(thrown(s, DiceMode::New)) == nullptr);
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
    CHECK(s.undo().ok && s.guarded() && gain() == before && s.personPatchGain() == before && s.personSound() == s.document());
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
    testReleaseRise();
    std::printf("guard tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
