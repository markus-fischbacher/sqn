// Tests of the command layer (document.h, commands.h, session.h): invariants of undo/redo under random command
// sequences (including invalid ones), gestures, history bound, publishing, fallback for broken formulas, bindings.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sqn/engine.h"
#include "sqn/patches.h"
#include "sqn/session.h"
#define SQN_ROWCOVER_NAME "sqn_command_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

namespace {
using namespace sqn;

int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

#if defined(__SANITIZE_ADDRESS__)
#define SQN_SLOW 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define SQN_SLOW 1
#endif
#endif
#ifdef SQN_SLOW
constexpr int kSequences = 400;
#else
constexpr int kSequences = 3000;
#endif

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {}
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    int below(int n) { return n <= 0 ? 0 : static_cast<int>(next() % static_cast<uint64_t>(n)); }
    bool chance(int percent) { return below(100) < percent; }
    template <class T, size_t N>
    const T& pick(const T (&a)[N]) { return a[below(static_cast<int>(N))]; }
};

// Same hash as the benchmark (FNV-1a over the output bits), for "sounds the same" checks.
uint64_t renderHash(std::unique_ptr<Patch> patch, float macro0 = 0.0f) {
    Synth synth;
    synth.prepare(48000.0);
    synth.setPatch(std::move(patch));
    synth.setMath(MathKind::Sqn);
    synth.setMacro(0, macro0);
    std::vector<float> l(128), r(128);
    uint64_t h = 1469598103934665603ull;
    for (int b = 0; b < 750; ++b) {
        if (b == 0) synth.noteOn(36, 0.9f);
        if (b == 50) synth.noteOn(43, 0.6f);
        if (b == 400) synth.noteOff(36);
        if (b == 500) synth.noteOff(43);
        synth.process(l.data(), r.data(), 128);
        for (int i = 0; i < 128; ++i) {
            uint32_t bits[2];
            std::memcpy(&bits[0], &l[static_cast<size_t>(i)], 4);
            std::memcpy(&bits[1], &r[static_cast<size_t>(i)], 4);
            for (uint32_t w : bits)
                for (int k = 0; k < 4; ++k) {
                    h ^= (w >> (8 * k)) & 0xffu;
                    h *= 1099511628211ull;
                }
        }
    }
    return h;
}
uint64_t renderHash(const Document& d) { return renderHash(compilePatch(toPatchDef(d)).patch); }

// A tiny well-formed patch: Osc with a bound-able constant, Amp.
Document basicDoc() {
    PatchDef p;
    p.name = "basic";
    p.slots = {{Role::Osc, "0.5 * sin1(ph)", -1}, {Role::Amp, "exp(-t * 4.0)", -1}};
    return fromPatchDef(p);
}

SetParamRange range(int index, float lo, float hi, bool macro = false) {
    SetParamRange c;
    c.kind = macro ? ParamKind::Macro : ParamKind::Knob;
    c.index = index;
    c.min = lo;
    c.max = hi;
    return c;
}

// ---------------------------------------------------------------- random commands

const char* const kFormulas[] = {"sin1(ph)", "0.5 * sin1(ph)", "s1 * 0.5", "s2", "s3 + 0.25", "tanh(x * 2.5)", "1.0 - exp(-t * 8.0)",
                                 "k1 * m1", "((", "$", "", "0.25 + 0.75 * k3", "1.0", "saw(ph) * 0.3", "s8", "log(t", "0.3 + 0.2 + 0.1"};
const char* const kNames[] = {"", "Drive", "abcdefghijklmnopqrstuvwxyz", "a\tb", ("Gr\xC3\xB6\xC3\x9F" "e"), "\xC3", "Cut"};
const float kValues[] = {0.0f, 0.5f, 1.0f, 2.0f, -3.0f, NAN, INFINITY, 1e9f, 0.25f, 0.75f};

Command randomCommand(Rng& r, const Document& d, int depth);

SlotId pickSlot(Rng& r, const Document& d) {
    if (!d.slots.empty() && r.chance(80)) return d.slots[static_cast<size_t>(r.below(static_cast<int>(d.slots.size())))].id;
    return static_cast<SlotId>(r.below(30));
}

SlotDoc randomSlot(Rng& r, const Document& d) {
    SlotDoc s;
    s.role = static_cast<Role>(r.below(6));
    s.formula = r.pick(kFormulas);
    s.name = r.pick(kNames);
    if (r.chance(20)) s.oversample = r.pick({1, 2, 4, 8, 3});
    if (r.chance(20)) s.pitchSource = pickSlot(r, d);
    s.adaa = r.chance(50);
    return s;
}

Command randomCommand(Rng& r, const Document& d, int depth) {
    const ParamKind kind = r.chance(70) ? ParamKind::Knob : ParamKind::Macro;
    const int pidx = r.chance(90) ? r.below(kind == ParamKind::Knob ? 8 : 8) : r.below(80) - 8;
    switch (r.below(28)) {
        case 0: return SetPatchName{r.chance(90) ? std::string("patch ") + std::to_string(r.below(5)) : std::string(80, 'x')};
        case 1: return SetSetting{static_cast<Setting>(r.below(5)), r.chance(90) ? r.below(300) / 10.0 - 2.0 : static_cast<double>(NAN)};
        case 2: return AddSlot{0, r.below(12) - 2, randomSlot(r, d)};
        case 3: return RemoveSlot{pickSlot(r, d)};
        case 4: return MoveSlot{pickSlot(r, d), r.below(11) - 2};
        case 5:
        case 6: return SetFormula{pickSlot(r, d), r.chance(97) ? std::string(r.pick(kFormulas)) : std::string(20000, 'a')};
        case 7: return SetRole{pickSlot(r, d), static_cast<Role>(r.below(6))};
        case 8: {
            const SlotOption o = static_cast<SlotOption>(r.below(3));
            const int v = o == SlotOption::PitchSource ? static_cast<int>(pickSlot(r, d)) : o == SlotOption::Oversample ? r.pick({1, 2, 4, 8, 3, 0, -1}) : r.below(2);
            return SetSlotOption{pickSlot(r, d), o, v};
        }
        case 9: return SetSlotName{pickSlot(r, d), r.pick(kNames)};
        case 10:
        case 11: return SetParam{kind, pidx, r.chance(60) ? static_cast<float>(r.below(1000)) / 1000.0f : r.pick(kValues)};
        case 12: return SetParamDefault{kind, pidx, r.pick(kValues)};
        case 13: return RenameParam{kind, pidx, r.pick(kNames)};
        case 14: return ResetParam{kind, pidx};
        case 15: return BindConstant{0, pickSlot(r, d), r.below(4), r.below(6)};
        case 16: {
            ConstId id = static_cast<ConstId>(r.below(8));
            if (!d.bindings.empty() && r.chance(80)) id = d.bindings[static_cast<size_t>(r.below(static_cast<int>(d.bindings.size())))].id;
            return UnbindConstant{id};
        }
        case 17: {
            ReplaceSlots c{d.slots, d.bindings};
            if (r.chance(30) && c.slots.size() > 1) std::swap(c.slots.front(), c.slots.back());
            if (r.chance(20) && c.slots.size() > 1) c.slots[1].id = c.slots[0].id;  // invalid
            return c;
        }
        case 18: {
            if (r.chance(50)) {
                const auto refs = referencePatches();
                Document p = fromPatchDef(refs[static_cast<size_t>(r.below(static_cast<int>(refs.size())))]);
                if (r.chance(20) && p.slots.size() > 1) p.slots[1].id = p.slots[0].id;  // invalid
                return makeSetPatch(std::move(p));
            }
            return SetPatchName{"x"};
        }
        case 19: {
            const float lo = r.pick(kValues), hi = r.pick(kValues);
            return SetParamRange{kind, pidx, lo, hi, r.chance(30) ? std::optional<float>(r.pick(kValues)) : std::nullopt, std::nullopt};
        }
        case 21: return BindMacro{r.below(10) - 1, r.below(10) - 1, r.pick(kValues), r.pick(kValues)};
        case 22: return UnbindMacro{r.below(10) - 1};
        case 24: return BindEffectMacro{r.below(kFxCount + 2) - 1, r.below(10) - 1, r.pick(kValues), r.pick(kValues)};
        case 25: return UnbindEffectMacro{r.below(kFxCount + 2) - 1};
        case 26: return BindResonanceMacro{r.below(10) - 1, r.pick(kValues), r.pick(kValues)};
        case 27: return UnbindResonanceMacro{};
        case 20: return makeFormulaEdit(d, pickSlot(r, d), r.chance(97) ? std::string(r.pick(kFormulas)) : std::string(20000, 'a'));
        default: {
            if (depth >= 5) return ResetParam{kind, pidx};
            std::vector<Command> items;
            for (int n = r.below(4), i = 0; i < n; ++i) items.push_back(randomCommand(r, d, depth + 1));
            return makeBatch(std::move(items));
        }
    }
}

// ---------------------------------------------------------------- tests

void testRandomSequences() {
    long executed = 0, invalid = 0, noops = 0;
    for (int seq = 0; seq < kSequences; ++seq) {
        Rng r(static_cast<uint64_t>(seq) + 1);
        const auto refs = referencePatches();
        Document d0 = r.chance(30) ? basicDoc() : fromPatchDef(refs[static_cast<size_t>(r.below(static_cast<int>(refs.size())))]);
        PatchExchange ex;
        Session s(d0, &ex, 100000);
        const bool gestures = r.chance(40);
        std::vector<Document> before;  // document before every history step (only without gestures)
        std::vector<Document> after;
        bool open = false;
        for (int i = 0; i < 25; ++i) {
            if (gestures && r.chance(25)) {
                if (open) s.endGesture();
                else s.beginGesture();
                open = !open;
            }
            Command cmd = randomCommand(r, s.document(), 0);
            const Document prev = s.document();
            const uint64_t rev = s.revision();
            CommandResult res = s.execute(cmd);
            ++executed;
            if (!res.ok) {
                ++invalid;
                CHECK(prev == s.document() && s.revision() == rev && !res.errors.empty());
                CHECK(res.errors[0].code.rfind("SQN-C", 0) == 0);
            } else if (!res.changed) {
                ++noops;
                CHECK(prev == s.document() && s.revision() == rev);
            } else {
                CHECK(!(prev == s.document()) && s.revision() == rev + 1);
                if (!gestures) {
                    before.push_back(prev);
                    after.push_back(s.document());
                }
            }
            CHECK(validateDocument(s.document()).empty());
            // Resolved + inverse: replaying them on a copy gives the same documents.
            if (res.ok && res.changed) {
                Document copy = prev;
                CHECK(applyCommand(copy, res.resolved).ok && copy == s.document());
                auto inv = applyCommand(copy, res.inverse, false);
                if (!(inv.ok && copy == prev)) std::printf("  seq %d cmd#%zu inverse#%zu ok=%d %s\n", seq, cmd.v.index(), res.inverse.v.index(), inv.ok, inv.ok ? "" : inv.errors[0].code.c_str());
                CHECK(inv.ok && copy == prev);
            }
        }
        if (open) s.endGesture();
        const Document last = s.document();
        if (!gestures) {
            CHECK(s.undoDepth() == before.size());
            for (size_t k = before.size(); k-- > 0;) {
                CHECK(s.undo().ok);
                CHECK(s.document() == before[k]);
            }
        } else {
            while (s.canUndo()) CHECK(s.undo().ok);
        }
        CHECK(s.document() == d0);
        CHECK(!s.canUndo());
        CHECK(!s.undo().ok);
        if (!gestures) {
            for (size_t k = 0; k < after.size(); ++k) {
                CHECK(s.redo().ok);
                CHECK(s.document() == after[k]);
            }
        } else {
            while (s.canRedo()) CHECK(s.redo().ok);
        }
        CHECK(s.document() == last);
        CHECK(!s.canRedo());
        CHECK(validateDocument(s.document()).empty());
    }
    std::printf("  %ld commands (%ld invalid, %ld no-ops) in %d sequences\n", executed, invalid, noops, kSequences);
    CHECK(invalid > executed / 10 && invalid < executed * 9 / 10);  // the generator really mixes valid and invalid
}

void testGestures() {
    Session s(basicDoc(), nullptr, 50);
    s.beginGesture();
    for (int i = 0; i < 1000; ++i) s.execute(SetParam{ParamKind::Knob, 3, static_cast<float>(i) / 1000.0f});
    s.endGesture();
    CHECK(s.undoDepth() == 1);
    CHECK(s.document().knobs[3].value == 0.999f);
    s.undo();
    CHECK(s.document().knobs[3].value == 0.0f && s.undoDepth() == 0);
    s.redo();
    CHECK(s.document().knobs[3].value == 0.999f);

    // Two knobs and a formula in one gesture: one step; an empty gesture adds none.
    s.beginGesture();
    s.execute(SetParam{ParamKind::Knob, 1, 0.5f});
    s.execute(SetParam{ParamKind::Knob, 2, 0.5f});
    s.execute(SetParam{ParamKind::Knob, 1, 0.6f});
    s.beginGesture();  // nested
    s.execute(SetParam{ParamKind::Macro, 0, 0.5f});
    s.endGesture();
    CHECK(s.inGesture());
    s.endGesture();
    CHECK(!s.inGesture());
    s.beginGesture();
    s.execute(SetParam{ParamKind::Knob, 1, 0.6f});  // no-op
    s.endGesture();
    CHECK(s.undoDepth() == 2);
    s.undo();
    CHECK(s.document().knobs[1].value == 0.0f && s.document().knobs[2].value == 0.0f && s.document().macros[0].value == 0.0f);
    CHECK(s.document().knobs[3].value == 0.999f);

    // Without a gesture every command is its own step. Undo closes an open gesture, a new command clears redo.
    s.execute(SetParam{ParamKind::Knob, 5, 1.0f});
    s.execute(SetParam{ParamKind::Knob, 5, 0.5f});
    CHECK(s.undoDepth() == 3);
    s.beginGesture();
    s.execute(SetParam{ParamKind::Knob, 6, 1.0f});
    CHECK(s.undoDepth() == 4 && s.canUndo());
    s.undo();
    CHECK(!s.inGesture() && s.document().knobs[6].value == 0.0f && s.canRedo());
    s.execute(SetParam{ParamKind::Knob, 7, 1.0f});
    CHECK(!s.canRedo());

    // An invalid command inside a gesture changes nothing and records nothing.
    const size_t depth = s.undoDepth();
    s.beginGesture();
    CHECK(!s.execute(SetParam{ParamKind::Knob, 99, 1.0f}).ok);
    s.endGesture();
    CHECK(s.undoDepth() == depth);
}

void testHistoryBound() {
    Session s(basicDoc(), nullptr, 5);
    CHECK(s.maxHistory() == 5);
    for (int i = 1; i <= 20; ++i) s.execute(SetParam{ParamKind::Knob, 0, static_cast<float>(i) / 20.0f});
    CHECK(s.undoDepth() == 5);
    for (int i = 0; i < 5; ++i) CHECK(s.undo().ok);
    CHECK(!s.canUndo() && s.document().knobs[0].value == 0.75f);
    CHECK(Session().maxHistory() == kDefaultHistoryDepth && kDefaultHistoryDepth == 200);
    Session z(basicDoc(), nullptr, 0);  // 0 is raised to 1
    z.execute(SetParam{ParamKind::Knob, 0, 1.0f});
    z.execute(SetParam{ParamKind::Knob, 0, 0.5f});
    CHECK(z.undoDepth() == 1);
}

void testPublishing() {
    PatchExchange ex;
    Session s(basicDoc(), &ex);
    std::unique_ptr<Patch> p0(ex.takePending());
    CHECK(p0 != nullptr && s.status().ok());
    CHECK(renderHash(compilePatch(toPatchDef(s.document())).patch) == renderHash(std::move(p0)));

    CHECK(s.execute(SetFormula{1, "0.25 * sin1(ph)"}).changed);
    std::unique_ptr<Patch> p1(ex.takePending());
    CHECK(p1 != nullptr);
    const uint64_t h1 = renderHash(std::move(p1));
    CHECK(h1 == renderHash(s.document()));

    // No-op and invalid commands publish nothing.
    CHECK(!s.execute(SetFormula{1, "0.25 * sin1(ph)"}).changed);
    CHECK(!s.execute(SetFormula{77, "1"}).ok);
    CHECK(ex.takePending() == nullptr);

    // Undo and redo publish too.
    s.undo();
    std::unique_ptr<Patch> p2(ex.takePending());
    CHECK(p2 && renderHash(std::move(p2)) == renderHash(s.document()) && renderHash(s.document()) != h1);
    s.redo();
    std::unique_ptr<Patch> p3(ex.takePending());
    CHECK(p3 && renderHash(std::move(p3)) == h1);

    // Load: the patch is there synchronously and the history is gone.
    CHECK(s.load(fromPatchDef(kickPatch())).ok);
    std::unique_ptr<Patch> p4(ex.takePending());
    CHECK(p4 != nullptr && !s.canUndo() && !s.canRedo());
    CHECK(renderHash(std::move(p4)) == renderHash(s.document()));
    Document bad = basicDoc();
    bad.slots[1].id = bad.slots[0].id;
    CHECK(!s.load(bad).ok && ex.takePending() == nullptr);

    // The reference patches go through the document bit-identically (golden hashes of the core README).
    CHECK(renderHash(fromPatchDef(kickPatch())) == 0x9e7f9d79ff714aefull);
    CHECK(renderHash(fromPatchDef(bassPatch())) == 0x75e6e0111cd59febull);
    CHECK(renderHash(fromPatchDef(padPatch())) == 0x27947519231769cbull);
}

bool hasProblem(const CompileStatus& st, SlotId id, const char* code) {
    for (const SlotProblem& p : st.slots)
        if (p.slot == id)
            for (const Diagnostic& e : p.errors)
                if (e.code == code) return true;
    return false;
}

void testBrokenFormulas() {
    PatchExchange ex;
    Session s(basicDoc(), &ex);
    delete ex.takePending();
    const uint64_t good = renderHash(s.document());

    // A typo is stored, reported, and the last good formula keeps playing.
    auto r = s.execute(SetFormula{1, "0.5 * sin1(ph"});
    CHECK(r.ok && r.changed);
    CHECK(s.document().slots[0].formula == "0.5 * sin1(ph");
    CHECK(!s.status().ok() && s.status().published && hasProblem(s.status(), 1, "SQN-P009") && s.status().slots[0].usingFallback);
    std::unique_ptr<Patch> p(ex.takePending());
    CHECK(p && renderHash(std::move(p)) == good);
    // Other slots still change while slot 1 is broken.
    s.execute(SetFormula{2, "exp(-t * 9.0)"});
    p.reset(ex.takePending());
    CHECK(p && renderHash(std::move(p)) != good);
    // Fixing the typo clears the problem; undo of the fix brings the problem back.
    s.execute(SetFormula{1, "0.5 * sin1(ph)"});
    CHECK(s.status().ok());
    delete ex.takePending();
    s.undo();
    CHECK(hasProblem(s.status(), 1, "SQN-P009"));
    delete ex.takePending();

    // A whole patch with a broken formula sounds the same through SetPatch as through load(): it never borrows the formula
    // that the patch before had in the slot with the same id.
    {
        Document broken = basicDoc();
        broken.slots[1].formula = "((";
        PatchExchange ex1, ex2;
        Session viaCommand(basicDoc(), &ex1), viaLoad(basicDoc(), &ex2);
        CHECK(viaCommand.execute(makeSetPatch(broken)).ok && viaLoad.load(broken).ok);
        std::unique_ptr<Patch> a(ex1.takePending()), b(ex2.takePending());
        CHECK(a && b);
        const uint64_t loaded = renderHash(std::move(b));
        CHECK(renderHash(std::move(a)) == loaded && loaded != good);
    }

    // A new slot that never compiled plays "0" (silence in that slot), the rest keeps working.
    CHECK(s.execute(SetFormula{1, "sin1(ph)"}).ok);
    CHECK(s.execute(AddSlot{0, -1, SlotDoc{0, "", Role::Filter, "(((", 0, 1, true}}).ok);
    CHECK(s.status().published && s.status().slots.size() == 1 && s.status().slots[0].slot == 3);
    delete ex.takePending();
    // A formula that reads to the right is an ordinary stored error.
    CHECK(s.execute(SetFormula{1, "s2"}).ok && hasProblem(s.status(), 1, "SQN-P021"));
    delete ex.takePending();
    // Slot-structure problems (no Osc at all) are reported and nothing is published.
    CHECK(s.execute(SetRole{1, Role::Pitch}).ok);
    CHECK(!s.status().published && !s.status().patch.empty() && s.status().patch[0].code == "SQN-P029");
    CHECK(ex.takePending() == nullptr);
    CHECK(s.execute(SetRole{1, Role::Osc}).ok && s.status().published);
}

void testBindings() {
    PatchExchange ex;
    Session s(basicDoc(), &ex);
    delete ex.takePending();
    const uint64_t h0 = renderHash(s.document());
    auto r = s.execute(BindConstant{0, 1, 0, 9});
    CHECK(r.ok && s.document().bindings.size() == 1 && s.document().bindings[0].id == 1);
    s.execute(SetParam{ParamKind::Knob, 9, 0.5f});
    delete ex.takePending();
    CHECK(effectiveFormula(s.document(), s.document().slots[0]) == "k10 * sin1(ph)");
    CHECK(renderHash(s.document()) == h0);  // 0.5 bound to a knob at 0.5: same sound
    s.execute(SetParam{ParamKind::Knob, 9, 0.25f});
    CHECK(renderHash(s.document()) != h0);

    // Rules: one knob per constant and one constant per knob.
    CHECK(s.execute(BindConstant{0, 1, 0, 3}).errors[0].code == "SQN-C017");
    CHECK(s.execute(BindConstant{0, 2, 0, 9}).errors[0].code == "SQN-C016");
    CHECK(s.execute(BindConstant{0, 2, 5, 4}).errors[0].code == "SQN-C015");
    CHECK(s.execute(BindConstant{0, 2, 0, 64}).errors[0].code == "SQN-C012");
    CHECK(s.execute(UnbindConstant{99}).errors[0].code == "SQN-C014");

    // Ids are stable: unbind, bind again gives a new id; undo and redo give back the same ones.
    CHECK(s.execute(BindConstant{0, 2, 0, 4}).resolved.v.index() == Command(BindConstant{}).v.index());
    CHECK(s.document().bindings.size() == 2 && s.document().bindings[1].id == 2);
    CHECK(s.execute(UnbindConstant{2}).ok);
    CHECK(s.execute(BindConstant{0, 2, 0, 4}).ok && s.document().bindings.back().id == 3);
    s.undo();
    s.undo();
    CHECK(s.document().bindings.size() == 2 && s.document().bindings.back().id == 2);
    s.redo();
    s.redo();
    CHECK(s.document().bindings.back().id == 3);

    // Typed positions: an error after a bound constant is reported where the user typed it.
    s.execute(SetFormula{1, "0.5 * sin1(ph) + $"});  // "0.5" is compiled as "k10": three characters become three
    CHECK(s.status().slots.size() == 1 && s.status().slots[0].errors[0].code == "SQN-P001" && s.status().slots[0].errors[0].pos == 17);
    s.execute(SetFormula{1, "0.5 + $ * 0.25"});  // ordinals: 0.5 is bound (k10), 0.25 is not
    CHECK(s.status().slots[0].errors[0].pos == 6);
    // A binding whose constant vanished stays and is reported.
    s.execute(SetFormula{1, "sin1(ph)"});
    CHECK(s.status().danglingBindings.size() == 1 && s.status().danglingBindings[0] == 1 && s.status().published);
    CHECK(effectiveFormula(s.document(), s.document().slots[0]) == "sin1(ph)");

    // Removing a slot removes its bindings; undo brings them back with the same ids.
    const Document before = s.document();
    CHECK(s.execute(RemoveSlot{2}).ok && s.document().bindings.size() == 1);
    s.undo();
    CHECK(s.document() == before);
}

// A knob driven by a macro (SPEC-oberflaeche 3): reads lo + m * (hi - lo), its own value is ignored, undo restores everything.
void testMacroBindings() {
    PatchDef p;
    p.name = "mb";
    p.slots = {{Role::Osc, "k1 * sin1(ph)", -1}, {Role::Amp, "exp(-t * 4.0)", -1}};
    Document d = fromPatchDef(p);
    d.knobs[0].value = d.knobs[0].def = 0.7f;
    auto plain = [&](float v) { Document x = d; x.knobs[0].value = x.knobs[0].def = v; return renderHash(x); };
    PatchExchange ex;
    Session s(d, &ex);
    delete ex.takePending();
    const uint64_t h0 = renderHash(s.document());
    CHECK(h0 == plain(0.7f));

    auto r = s.execute(BindMacro{0, 0, 0.2f, 0.9f});
    CHECK(r.ok && r.changed && s.document().macroBindings.size() == 1);
    delete ex.takePending();
    CHECK(s.status().ok());
    // macro at 0 -> lo, macro at 1 -> hi; the knob's own value (0.7) does not count; halfway is the middle
    CHECK(renderHash(compilePatch(toPatchDef(s.document())).patch, 0.0f) == plain(0.2f));
    CHECK(renderHash(compilePatch(toPatchDef(s.document())).patch, 1.0f) == plain(0.9f));
    CHECK(renderHash(compilePatch(toPatchDef(s.document())).patch, 0.0f) != h0);
    s.execute(SetParam{ParamKind::Knob, 0, 0.1f});
    CHECK(renderHash(compilePatch(toPatchDef(s.document())).patch, 1.0f) == plain(0.9f));

    // replace the binding (range dragged), then remove it; every step has an inverse
    CHECK(s.execute(BindMacro{0, 2, 0.5f, 0.1f}).ok);
    CHECK(s.document().macroBindings.size() == 1 && s.document().macroBindings[0].macro == 2 && s.document().macroBindings[0].lo == 0.5f);
    CHECK(s.execute(BindMacro{0, 2, 0.5f, 0.1f}).changed == false);
    CHECK(s.execute(UnbindMacro{0}).ok && s.document().macroBindings.empty());
    CHECK(s.execute(UnbindMacro{0}).changed == false);
    CHECK(s.undo().ok && s.document().macroBindings.size() == 1 && s.document().macroBindings[0].hi == 0.1f);
    CHECK(s.undo().ok && s.document().macroBindings[0].macro == 0 && s.document().macroBindings[0].hi == 0.9f);
    CHECK(s.undo().ok && s.document().knobs[0].value == 0.7f && ! s.document().macroBindings.empty());
    CHECK(s.undo().ok && s.document().macroBindings.empty());
    CHECK(s.redo().ok && s.document().macroBindings.size() == 1);

    // checks: indices and numbers
    CHECK(s.execute(BindMacro{64, 0, 0.0f, 1.0f}).errors[0].code == "SQN-C012");
    CHECK(s.execute(BindMacro{0, 8, 0.0f, 1.0f}).errors[0].code == "SQN-C012");
    CHECK(s.execute(BindMacro{0, 0, NAN, 1.0f}).errors[0].code == "SQN-C010");
    CHECK(s.execute(BindMacro{0, 0, 0.0f, 2.0e6f}).errors[0].code == "SQN-C011");
    CHECK(s.execute(UnbindMacro{-1}).errors[0].code == "SQN-C012");

    // the file keeps it (format 2), a patch without bindings still writes format 1
    const std::string text = serializePatch(s.document());
    CHECK(text.find("\"macroBindings\"") != std::string::npos && text.find("\"formatVersion\": 2") != std::string::npos);
    auto back = parsePatch(text);
    CHECK(back.ok && back.doc.macroBindings == s.document().macroBindings && back.warnings.empty());
    CHECK(serializePatch(back.doc) == text);
    CHECK(serializePatch(d).find("\"formatVersion\": 1") != std::string::npos);
    std::string v1 = text;
    v1.replace(v1.find("\"formatVersion\": 2"), 18, "\"formatVersion\": 1");
    auto old = parsePatch(v1);
    CHECK(old.ok && old.doc.macroBindings.empty() && ! old.warnings.empty());  // unknown in format 1: ignored with a warning
    std::string bad = text;
    bad.replace(bad.find("\"m1\""), 4, "\"m9\"");
    CHECK(! parsePatch(bad).ok);
}

void testStructure() {
    Session s(basicDoc());
    // Ids of slots are never reused.
    CHECK(s.execute(AddSlot{0, 1, SlotDoc{0, "", Role::Pitch, "0.0", 0, 1, true}}).resolved.v.index() == Command(AddSlot{}).v.index());
    CHECK(s.document().slots[1].id == 3 && s.document().slots[2].id == 2);
    CHECK(s.execute(RemoveSlot{3}).ok);
    CHECK(s.execute(AddSlot{}).ok && s.document().slots.back().id == 4);
    s.undo();
    s.undo();
    s.undo();
    CHECK(s.document().slots.size() == 2);
    s.redo();
    s.redo();
    s.redo();
    CHECK(s.document().slots.back().id == 4 && s.document().slots.size() == 3);
    CHECK(s.execute(RemoveSlot{4}).ok);

    // Limits and index errors.
    Session t(basicDoc());
    for (int i = 0; i < 6; ++i) CHECK(t.execute(AddSlot{}).ok);
    CHECK(t.execute(AddSlot{}).errors[0].code == "SQN-C003");
    CHECK(t.execute(MoveSlot{1, 8}).errors[0].code == "SQN-C002" && t.execute(MoveSlot{1, -1}).errors[0].code == "SQN-C002");
    CHECK(Session(basicDoc()).execute(AddSlot{0, 9, {}}).errors[0].code == "SQN-C002");

    // Pitch sources: only an Osc, only a Pitch slot to its left; moving or removing the source is rejected.
    Session p(basicDoc());
    CHECK(p.execute(AddSlot{0, 0, SlotDoc{0, "", Role::Pitch, "0.0", 0, 1, true}}).ok);  // id 3 at index 0
    CHECK(p.execute(SetSlotOption{1, SlotOption::PitchSource, 3}).ok);
    CHECK(p.execute(SetSlotOption{1, SlotOption::PitchSource, 2}).errors[0].code == "SQN-C006");  // Amp is no Pitch slot
    CHECK(p.execute(SetSlotOption{2, SlotOption::PitchSource, 3}).errors[0].code == "SQN-C005");  // Amp has no pitch source
    CHECK(p.execute(RemoveSlot{3}).errors[0].code == "SQN-C006");
    CHECK(p.execute(MoveSlot{3, 2}).errors[0].code == "SQN-C006");
    CHECK(p.execute(SetRole{3, Role::Amp}).errors[0].code == "SQN-C006");
    CHECK(p.execute(SetRole{1, Role::Shaper}).ok && p.document().slots[1].pitchSource == 0);  // own option cleared
    p.undo();
    CHECK(p.document().slots[1].pitchSource == 3);
    CHECK(p.execute(SetSlotOption{1, SlotOption::Oversample, 2}).errors[0].code == "SQN-C005");
    CHECK(p.execute(SetSlotOption{2, SlotOption::Oversample, 2}).errors[0].code == "SQN-C005");
    // Group: clear the source, then remove the Pitch slot (one undo step).
    CHECK(p.execute(makeBatch({SetSlotOption{1, SlotOption::PitchSource, 0}, RemoveSlot{3}})).ok);
    CHECK(p.document().slots.size() == 2 && p.undoDepth() == 3);
    p.undo();
    CHECK(p.document().slots.size() == 3 && p.document().slots[1].pitchSource == 3);

    // Forward-only chaining: structure changes that make a formula read to its right are rejected.
    Session c(basicDoc());
    CHECK(c.execute(SetFormula{2, "s1 * 0.5"}).ok);
    CHECK(c.execute(MoveSlot{1, 1}).errors[0].code == "SQN-C007");
    CHECK(c.execute(RemoveSlot{1}).errors[0].code == "SQN-C021");  // slot 2 reads it
    CHECK(c.execute(AddSlot{0, 0, {}}).ok);                          // inserting on the left moves the reader right, s1 stays a read to the left
    // A formula that already reads to the right is not made worse and not blamed: it is stored with an error.
    Session f(basicDoc());
    CHECK(f.execute(SetFormula{1, "s2"}).ok && hasProblem(f.status(), 1, "SQN-P021"));
    CHECK(f.execute(MoveSlot{2, 0}).ok);  // now the reader is slot 2 and s2... it reads s2 = itself, still an error, no new one

    // Setting and name rules.
    Session v(basicDoc());
    CHECK(v.execute(SetSetting{Setting::Unison, 3.4}).ok && v.document().setting(Setting::Unison) == 3.0);
    CHECK(v.execute(SetSetting{Setting::Unison, 0.0}).errors[0].code == "SQN-C011");
    CHECK(v.execute(SetSetting{Setting::UnisonWidth, 1.5}).errors[0].code == "SQN-C011");
    CHECK(v.execute(SetSetting{Setting::UnisonWidth, NAN}).errors[0].code == "SQN-C010");
    CHECK(v.execute(RenameParam{ParamKind::Knob, 0, "Gr\xC3\xB6\xC3\x9F" "e"}).ok);  // 5 characters, 7 bytes
    CHECK(v.execute(RenameParam{ParamKind::Macro, 0, std::string(14, 'a')}).ok);
    CHECK(v.execute(RenameParam{ParamKind::Macro, 0, std::string(15, 'a')}).errors[0].code == "SQN-C008");
    CHECK(v.execute(RenameParam{ParamKind::Macro, 0, "a\nb"}).errors[0].code == "SQN-C009");
    CHECK(v.execute(SetParam{ParamKind::Macro, 0, 1.5f}).errors[0].code == "SQN-C011");
    CHECK(v.execute(SetParam{ParamKind::Knob, 0, 5.0f}).errors[0].code == "SQN-C011");  // default range 0..1
    CHECK(v.execute(range(0, 0.0f, 10.0f)).ok);
    CHECK(v.execute(SetParam{ParamKind::Knob, 0, 5.0f}).ok && v.execute(SetParamDefault{ParamKind::Knob, 0, 2.0f}).ok);
    CHECK(v.execute(ResetParam{ParamKind::Knob, 0}).ok && v.document().knobs[0].value == 2.0f);
    v.undo();
    CHECK(v.document().knobs[0].value == 5.0f);
    CHECK(v.execute(makeBatch({})).ok && !v.execute(makeBatch({})).changed);
    std::vector<Command> many(kMaxBatchCommands + 1, ResetParam{ParamKind::Knob, 1});
    CHECK(v.execute(makeBatch(many)).errors[0].code == "SQN-C020");
    Command deep = ResetParam{ParamKind::Knob, 1};
    for (int i = 0; i < 6; ++i) deep = makeBatch({deep});
    CHECK(v.execute(deep).errors[0].code == "SQN-C020");

    // SetPatch (dice, load) is one undoable step and keeps allocating fresh ids.
    Session w(basicDoc());
    w.execute(AddSlot{});
    const Document old = w.document();
    CHECK(w.execute(makeSetPatch(fromPatchDef(padPatch()))).ok);
    CHECK(w.document().name == "pad" && w.undoDepth() == 2);
    w.undo();
    CHECK(w.document() == old);
    w.redo();
    CHECK(w.execute(AddSlot{}).ok && w.document().slots.back().id > w.document().slots[0].id);
}

// Moving, inserting and removing slots must not change what a formula reads: only the digits of `sN` change.
void testSlotRewrite() {
    PatchDef p;
    p.slots = {{Role::Pitch, "t", -1}, {Role::Osc, "sin1(ph)", -1}, {Role::Amp, "  s2*  s1 + s2", -1}};
    Session s(fromPatchDef(p));
    const Document d0 = s.document();
    CHECK(s.execute(MoveSlot{1, 1}).ok);  // Pitch behind Osc
    CHECK(s.document().slots[2].formula == "  s1*  s2 + s1");
    s.undo();
    CHECK(s.document() == d0 && s.document().slots[2].formula == "  s2*  s1 + s2");
    CHECK(s.execute(AddSlot{0, 0, SlotDoc{0, "", Role::Filter, "1.0", 0, 1, true}}).ok);
    CHECK(s.document().slots[3].formula == "  s3*  s2 + s3");
    s.undo();
    CHECK(s.document() == d0);
    // Delete: refused while another formula reads the slot, and it names the readers.
    auto r = s.execute(RemoveSlot{2});
    CHECK(!r.ok && r.errors[0].code == "SQN-C021" && r.errors[0].args[1] == "3" && s.document() == d0);
    CHECK(s.execute(RemoveSlot{3}).ok);
    // Unreferenced slot in front of a reader: the reader's numbers follow.
    PatchDef q;
    q.slots = {{Role::Filter, "1.0", -1}, {Role::Osc, "sin1(ph)", -1}, {Role::Amp, "s2", -1}};
    Session t(fromPatchDef(q));
    CHECK(t.execute(RemoveSlot{1}).ok && t.document().slots[1].formula == "s1");
    t.undo();
    CHECK(t.document().slots[2].formula == "s2");
    // The sound stays the same when slots are moved around (Pitch slot moved away and back).
    const uint64_t h = renderHash(d0);
    Session m(d0);
    CHECK(m.execute(MoveSlot{1, 1}).ok && renderHash(m.document()) == h);
}

uint64_t twoNotes(Synth& syn) {
    std::vector<float> l(256), r(256);
    uint64_t h = 1469598103934665603ull;
    for (int b = 0; b < 40; ++b) {
        if (b == 0) syn.noteOn(48, 0.8f);
        if (b == 5) syn.noteOn(55, 0.8f);
        syn.process(l.data(), r.data(), 256);
        for (int i = 0; i < 256; ++i) {
            uint32_t w;
            std::memcpy(&w, &l[static_cast<size_t>(i)], 4);
            h = (h ^ w) * 1099511628211ull;
        }
    }
    return h;
}

void testEngineSettings() {
    Document doc = basicDoc();
    auto make = [&](Synth& syn) {
        syn.prepare(48000.0);
        syn.setPatch(compilePatch(toPatchDef(doc)).patch);
    };
    Synth plain, viaSession, manual;
    make(plain);
    make(viaSession);
    make(manual);
    Session s(doc);
    s.setSynth(&viaSession);
    CHECK(s.execute(SetSetting{Setting::TuningA4, 432.0}).ok);
    CHECK(s.execute(SetSetting{Setting::VoiceMode, 1}).ok);
    CHECK(s.execute(SetSetting{Setting::Polyphony, 4}).ok);
    CHECK(s.execute(SetSetting{Setting::GlideTime, 0.2}).ok && s.execute(SetSetting{Setting::PitchBendRange, 12}).ok);
    manual.setTuning(432.0f);
    manual.setVoiceMode(VoiceMode::Mono);
    manual.setPolyphony(4);
    manual.setGlideTime(0.2f);
    manual.setPitchBendRange(12.0f);
    const uint64_t hp = twoNotes(plain), hs = twoNotes(viaSession), hm = twoNotes(manual);
    CHECK(hs == hm && hs != hp);
    // Undo everything: back to the engine defaults.
    for (int i = 0; i < 5; ++i) s.undo();
    Synth back;
    make(back);
    s.setSynth(&back);  // attaching applies the current (default) settings at once
    CHECK(twoNotes(back) == hp);
    CHECK(!s.execute(SetSetting{Setting::TuningA4, 500.0}).ok && !s.execute(SetSetting{Setting::Polyphony, 33.0}).ok);
    CHECK(settingInfo(Setting::Polyphony).def == 16 && settingInfo(Setting::PitchBendRange).def == 2 && settingInfo(Setting::TuningA4).def == 440);
}

struct Spy : Listener {
    std::vector<ChangeInfo> seen;
    Session* s = nullptr;
    std::string reentrant;
    bool removeSelf = false;
    void documentChanged(const ChangeInfo& i) override {
        seen.push_back(i);
        if (s) {
            auto r = s->execute(SetParam{ParamKind::Knob, 0, 1.0f});
            if (!r.ok) reentrant = r.errors[0].code;
            s->undo();
            s->load(Document());
        }
        if (removeSelf) s->removeListener(this);
    }
};

void testListeners() {
    Session s(basicDoc());
    Spy spy;
    s.addListener(&spy);
    s.addListener(&spy);  // twice: still one entry
    s.execute(SetParam{ParamKind::Knob, 0, 1.0f});
    s.execute(SetFormula{1, "(("});
    s.execute(SetParam{ParamKind::Knob, 0, 1.0f});  // no-op: no notification
    s.execute(SetParam{ParamKind::Knob, 99, 1.0f});  // invalid: none
    s.undo();
    s.redo();
    CHECK(spy.seen.size() == 4);
    CHECK(spy.seen[0].mask == ChangeKnobs && spy.seen[0].cause == Cause::Command && spy.seen[0].revision == 1);
    CHECK(spy.seen[1].mask == (ChangeSlots | ChangeStatus) && spy.seen[1].revision == 2);
    CHECK(spy.seen[2].cause == Cause::Undo && (spy.seen[2].mask & ChangeSlots) && (spy.seen[2].mask & ChangeStatus));
    CHECK(spy.seen[3].cause == Cause::Redo && spy.seen[3].revision == 4);
    s.load(basicDoc());
    CHECK(spy.seen.back().cause == Cause::Load && spy.seen.back().mask == ChangeAll);

    // Commands from inside a notification are refused (SQN-C018) and change nothing.
    Session t(basicDoc());
    Spy spy2;
    spy2.s = &t;
    t.addListener(&spy2);
    const Document before = t.document();
    t.execute(SetParam{ParamKind::Knob, 5, 0.5f});
    CHECK(spy2.reentrant == "SQN-C018" && spy2.seen.size() == 1);
    CHECK(t.document().knobs[5].value == 0.5f && t.document().knobs[0].value == 0.0f);
    t.removeListener(&spy2);
    Spy spy3;
    spy3.s = &t;
    spy3.removeSelf = true;
    t.addListener(&spy3);
    t.execute(SetParam{ParamKind::Knob, 6, 0.5f});
    t.execute(SetParam{ParamKind::Knob, 7, 0.5f});
    CHECK(spy3.seen.size() == 1);
}

}  // namespace


// ---------------------------------------------------------------- parameter pool (package 6)

uint64_t fnv(uint64_t h, float v) {
    uint32_t w;
    std::memcpy(&w, &v, 4);
    for (int k = 0; k < 4; ++k) {
        h ^= (w >> (8 * k)) & 0xffu;
        h *= 1099511628211ull;
    }
    return h;
}

// Osc whose level is the bound knob k1 and a macro in the Amp slot; k1 moves at the given sample positions, either by
// event (sample accurate) or, when `viaAtomics` is set, by setKnob() between process() calls that end at those positions.
uint64_t renderAutomation(int block, bool viaAtomics) {
    Document d = basicDoc();  // "0.5 * sin1(ph)" and "exp(-t * 4.0)"
    d.slots[0].formula = "k1 * sin1(ph) * (0.5 + m1)";
    d.knobs[0].value = d.knobs[0].def = 0.25f;
    PatchExchange ex;
    Synth synth;
    synth.prepare(48000.0);
    synth.attachExchange(&ex);
    Session s(d, &ex);
    s.setSynth(&synth);
    const int total = 4096;
    const int steps[][2] = {{100, 50}, {777, 100}, {2000, 25}, {2001, 90}};  // {position, value * 100}
    std::vector<float> l(total), r(total);
    synth.noteOn(48, 0.8f);
    uint64_t h = 1469598103934665603ull;
    for (int pos = 0; pos < total;) {
        int n = std::min(block, total - pos);
        std::vector<MidiEvent> ev;
        for (const auto& st : steps) {
            if (viaAtomics) {
                if (st[0] == pos) synth.setKnob(0, static_cast<float>(st[1]) / 100.0f);       // taken over at the start of the next call
                else if (st[0] > pos && st[0] < pos + n) n = st[0] - pos;  // end the call right before the next change
            } else if (st[0] >= pos && st[0] < pos + n) {
                ev.push_back({st[0] - pos, MidiEvent::Type::Knob, 0, static_cast<float>(st[1]) / 100.0f});
            }
        }
        synth.process(l.data() + pos, r.data() + pos, n, nullptr, ev.data(), static_cast<int>(ev.size()));
        pos += n;
    }
    for (int i = 0; i < total; ++i) h = fnv(fnv(h, l[static_cast<size_t>(i)]), r[static_cast<size_t>(i)]);
    return h;
}

void testFastPath() {
    // Knob and macro edits do not recompile: nothing new is published once a Synth is attached.
    PatchExchange ex;
    Synth synth;
    synth.attachExchange(&ex);
    Document d = basicDoc();
    d.slots[0].formula = "k1 * sin1(ph) * (0.5 + m1)";
    Session s(d, &ex);
    s.setSynth(&synth);
    std::vector<float> l(256), r(256);
    synth.process(l.data(), r.data(), 128);  // picks up the first patch
    CHECK(ex.takePending() == nullptr);
    CHECK(s.execute(SetParam{ParamKind::Knob, 0, 0.5f}).changed);
    CHECK(s.execute(SetParam{ParamKind::Macro, 0, 0.5f}).changed);
    CHECK(s.execute(RenameParam{ParamKind::Knob, 0, "Level"}).changed);
    CHECK(s.execute(range(0, 0.0f, 4.0f)).changed);
    CHECK(ex.takePending() == nullptr);
    // A formula edit still publishes, a setting that is part of the patch too.
    CHECK(s.execute(SetFormula{1, "k1 * sin1(ph)"}).changed);
    std::unique_ptr<Patch> p(ex.takePending());
    CHECK(p != nullptr);
    CHECK(s.execute(SetSetting{Setting::UnisonWidth, 0.5}).changed);
    std::unique_ptr<Patch> p2(ex.takePending());
    CHECK(p2 != nullptr);
    // Without a Synth the old behaviour stays: every change is published (tests and dry runs read the patch).
    PatchExchange ex2;
    Session t(d, &ex2);
    delete ex2.takePending();
    t.execute(SetParam{ParamKind::Knob, 0, 0.5f});
    std::unique_ptr<Patch> q(ex2.takePending());
    CHECK(q && q->knobs[0] == 0.5f);

    // The live value is what sounds: same output as a patch compiled with the value (one voice, one second of notes).
    auto renderWith = [&](bool live) {
        Document dd = basicDoc();
        dd.slots[0].formula = "k1 * sin1(ph)";
        dd.knobs[0].value = dd.knobs[0].def = 0.25f;
        PatchExchange e;
        Synth sy;
        sy.prepare(48000.0);
        sy.attachExchange(&e);
        Session ss(dd, &e);
        ss.setSynth(&sy);
        if (live) ss.execute(SetParam{ParamKind::Knob, 0, 0.75f});
        else {
            Document x = dd;
            x.knobs[0].value = 0.75f;
            ss.load(x);
        }
        sy.noteOn(55, 0.7f);
        uint64_t h = 1469598103934665603ull;
        std::vector<float> a(512), b(512);
        for (int i = 0; i < 20; ++i) {
            sy.process(a.data(), b.data(), 512);
            for (int k = 0; k < 512; ++k) h = fnv(fnv(h, a[static_cast<size_t>(k)]), b[static_cast<size_t>(k)]);
        }
        return h;
    };
    CHECK(renderWith(true) == renderWith(false));

    // Sample-accurate events: the output does not depend on how the block is split. Atomic changes are taken over at
    // the start of a process() call, so when the calls end exactly at the change positions the output is the same.
    const uint64_t whole = renderAutomation(4096, false);
    for (int block : {1, 7, 64, 127, 128, 129, 500, 1024}) CHECK(renderAutomation(block, false) == whole);
    CHECK(renderAutomation(4096, true) == whole);
    CHECK(renderAutomation(333, true) == whole);
    CHECK(whole != 0);
}

void testHost() {
    Session s(basicDoc());
    CHECK(s.execute(SetParam{ParamKind::Knob, 0, 0.1f}).ok);
    const size_t depth = s.undoDepth();
    struct L : Listener {
        Cause last = Cause::Command;
        int n = 0;
        void documentChanged(const ChangeInfo& i) override { last = i.cause; ++n; }
    } l;
    s.addListener(&l);
    CHECK(s.executeFromHost(SetParam{ParamKind::Knob, 0, 0.9f}).changed);
    CHECK(l.n == 1 && l.last == Cause::Host && s.document().knobs[0].value == 0.9f && s.undoDepth() == depth);  // not in the history
    CHECK(s.executeFromHost(SetSetting{Setting::MasterGainDb, -12.0}).changed && s.document().setting(Setting::MasterGainDb) == -12.0);
    CHECK(!s.executeFromHost(SetFormula{1, "1"}).ok);  // only values
    CHECK(!s.executeFromHost(SetParam{ParamKind::Knob, 0, 5.0f}).ok);  // still validated
    // Output stage settings reach the Synth.
    Synth synth;
    s.setSynth(&synth);
    CHECK(s.execute(SetSetting{Setting::LimiterCeilingDb, -3.0}).ok && !s.execute(SetSetting{Setting::LimiterCeilingDb, 1.0}).ok);
}

void testRange() {
    ParamDoc p;
    p.min = 20.0f;
    p.max = 120.0f;
    CHECK(paramFromNorm(p, 0.0f) == 20.0f && paramFromNorm(p, 1.0f) == 120.0f && paramFromNorm(p, 0.5f) == 70.0f);
    CHECK(paramFromNorm(p, -1.0f) == 20.0f && paramFromNorm(p, 7.0f) == 120.0f && paramFromNorm(p, NAN) == 20.0f);
    CHECK(paramToNorm(p, 70.0f) == 0.5f && paramToNorm(p, 5.0f) == 0.0f && paramToNorm(p, 500.0f) == 1.0f);
    CHECK(rangeFor(0.3f).min == 0.0f && rangeFor(0.3f).max == 1.0f && rangeFor(1.0f).max == 1.0f);
    CHECK(rangeFor(440.0f).max == 1000.0f && rangeFor(-0.2f).min == -1.0f && rangeFor(-30.0f).min == -100.0f);

    Session s(basicDoc());
    CHECK(s.document().knobs[0].min == 0.0f && s.document().knobs[0].max == 1.0f);
    CHECK(s.execute(SetParam{ParamKind::Knob, 0, 0.5f}).ok);
    // Range commands: the value follows (clamped), the inverse restores everything, also for a disjoint new range.
    CHECK(s.execute(range(0, 5.0f, 10.0f)).ok);
    CHECK(s.document().knobs[0].value == 5.0f && s.document().knobs[0].def == 5.0f);
    s.undo();
    CHECK(s.document().knobs[0].value == 0.5f && s.document().knobs[0].min == 0.0f && s.document().knobs[0].max == 1.0f);
    s.redo();
    CHECK(s.document().knobs[0].value == 5.0f);
    CHECK(s.execute(SetParamRange{ParamKind::Knob, 0, 0.0f, 1.0f, 0.25f, 0.5f}).ok && s.document().knobs[0].value == 0.25f);
    // Errors.
    CHECK(s.execute(range(0, 3.0f, 3.0f)).errors[0].code == "SQN-C022");
    CHECK(s.execute(range(0, 3.0f, 2.0f)).errors[0].code == "SQN-C022");
    CHECK(s.execute(range(0, 0.0f, 2e6f)).errors[0].code == "SQN-C011");
    CHECK(s.execute(range(0, NAN, 1.0f)).errors[0].code == "SQN-C010");
    CHECK(s.execute(range(0, 0.0f, 1.0f, true)).errors[0].code == "SQN-C023");
    CHECK(s.execute(range(64, 0.0f, 1.0f)).errors[0].code == "SQN-C012");
    CHECK(s.execute(SetParamRange{ParamKind::Knob, 0, 0.0f, 1.0f, 2.0f, std::nullopt}).errors[0].code == "SQN-C011");  // explicit value outside
    CHECK(s.execute(SetParam{ParamKind::Knob, 0, 1.5f}).errors[0].code == "SQN-C011");
    CHECK(s.execute(SetParamDefault{ParamKind::Knob, 0, -0.5f}).errors[0].code == "SQN-C011");
    // Presets get a range that fits their numbers.
    PatchDef pd;
    pd.slots = {{Role::Osc, "k1 * sin1(ph)", -1}, {Role::Amp, "1", -1}};
    pd.knobs[0] = 440.0f;
    pd.knobs[1] = -0.3f;
    pd.knobs[2] = 0.3f;
    const Document fd = fromPatchDef(pd);
    CHECK(validateDocument(fd).empty() && fd.knobs[0].max == 1000.0f && fd.knobs[1].min == -1.0f && fd.knobs[2].max == 1.0f);
}

// Documents the rule of RebindConstants in examples. The slot formula is edited through makeFormulaEdit (one step).
void testRebind() {
    auto make = [](const char* f) {
        Document d = basicDoc();
        d.slots[0].formula = f;
        return d;
    };
    auto edit = [](Session& s, const std::string& text) { return s.execute(makeFormulaEdit(s.document(), 1, text)); };
    auto ordinals = [](const Document& d) {
        std::vector<int> o;
        for (const ConstBinding& b : d.bindings) o.push_back(b.ordinal);
        return o;
    };

    // "0.5 * sin1(ph) + 0.25": bind 0.5 -> k1 (ordinal 0) and 0.25 -> k2 (ordinal 1).
    Session s(make("0.5 * sin1(ph) + 0.25"));
    s.execute(BindConstant{0, 1, 0, 0});
    s.execute(BindConstant{0, 1, 1, 1});
    // 1. A number is inserted in front: the others keep their knob (same values, shifted ordinals).
    const size_t depth0 = s.undoDepth();
    CHECK(edit(s, "2.0 * 0.5 * sin1(ph) + 0.25").ok);
    CHECK(ordinals(s.document()) == std::vector<int>({1, 2}) && s.document().bindings[0].knob == 0 && s.document().bindings[1].knob == 1);
    CHECK(effectiveFormula(s.document(), s.document().slots[0]) == "2.0 * k1 * sin1(ph) + k2");
    CHECK(s.undoDepth() == depth0 + 1);  // formula and rebind are one step
    s.undo();
    CHECK(ordinals(s.document()) == std::vector<int>({0, 1}) && s.document().slots[0].formula == "0.5 * sin1(ph) + 0.25");
    s.redo();
    CHECK(ordinals(s.document()) == std::vector<int>({1, 2}));
    // 2. A number is edited in place: the binding stays, the knob takes the new number (value and default), range grows.
    CHECK(edit(s, "2.0 * 0.5 * sin1(ph) + 3.0").ok);
    CHECK(ordinals(s.document()) == std::vector<int>({1, 2}));
    CHECK(s.document().knobs[1].value == 3.0f && s.document().knobs[1].def == 3.0f && s.document().knobs[1].max == 10.0f);
    CHECK(s.document().knobs[0].value == 0.0f);  // untouched
    s.undo();
    CHECK(s.document().knobs[1].value == 0.0f && s.document().knobs[1].max == 1.0f);
    s.redo();
    // 3. A bound number is deleted: the binding becomes dangling (and is reported), nothing is dropped. The warning
    //    comes before and names it. Putting the number back does not re-capture it by accident.
    const auto w = boundConstantWarnings(s.document(), makeFormulaEdit(s.document(), 1, "2.0 * sin1(ph) + 3.0"));
    CHECK(w.size() == 1 && w[0].code == "SQN-C024" && w[0].args[0] == "1");
    CHECK(edit(s, "2.0 * sin1(ph) + 3.0").ok);
    CHECK(s.document().bindings.size() == 2 && s.document().bindings[0].ordinal >= kDanglingOrdinal && s.document().bindings[1].ordinal == 1);
    CHECK(s.status().danglingBindings.size() == 1 && s.status().published);
    CHECK(edit(s, "2.0 * 0.5 * sin1(ph) + 3.0").ok && s.document().bindings[0].ordinal >= kDanglingOrdinal);
    CHECK(s.document().bindings[1].ordinal == 2);
    // The same edit without rebinding (plain SetFormula) would shift knobs silently: that is what the warning check sees too.
    CHECK(boundConstantWarnings(s.document(), SetFormula{1, "sin1(ph)"}).size() == 1);  // only the live one
    CHECK(boundConstantWarnings(s.document(), SetParam{ParamKind::Knob, 0, 0.5f}).empty());
    CHECK(boundConstantWarnings(s.document(), RemoveSlot{99}).empty());  // invalid command: nothing to warn about
    // 4. Different counts without a matching number: lost (conservative), the text keeps its numbers, no knob jumps.
    Session t(make("0.5 * sin1(ph)"));
    t.execute(BindConstant{0, 1, 0, 0});
    CHECK(edit(t, "0.7 * sin1(ph) + 0.1").ok);
    CHECK(t.document().bindings[0].ordinal >= kDanglingOrdinal && t.document().knobs[0].value == 0.0f);
    // 5. Repeated equal values: order decides.
    Session u(make("0.5 + 0.5 + 0.5"));
    u.execute(BindConstant{0, 1, 1, 7});
    CHECK(edit(u, "0.5 + 0.5").ok);  // a number at the end went away: the middle one is still the second
    CHECK(ordinals(u.document()) == std::vector<int>({1}));
    // 6. Other slots and unrelated edits: nothing changes, no history entry for a rebind that changes nothing alone.
    Session v(make("0.5 * sin1(ph)"));
    v.execute(BindConstant{0, 2, 0, 0});  // bound in slot 2 ("exp(-t * 4.0)" has the literal 4.0)
    CHECK(edit(v, "0.9 * sin1(ph)").ok && v.document().bindings[0].ordinal == 0 && v.document().bindings[0].slot == 2);
    // Errors: unknown slot; no extra literals.
    Document dd = make("1");
    CHECK(applyCommand(dd, RebindConstants{99, "1"}).errors[0].code == "SQN-C001");
    CHECK(applyCommand(dd, RebindConstants{1, std::string(20000, '1')}).errors[0].code == "SQN-C013");
    // Typed positions of errors still work with rebound constants (status refers to the text as typed).
    Session e(make("0.5 * sin1(ph)"));
    e.execute(BindConstant{0, 1, 0, 0});
    edit(e, "0.5 * 2.0 * sin1(ph) + $");
    CHECK(e.status().slots.size() == 1 && e.status().slots[0].errors[0].pos == 23);
}

int main() {
    std::printf("random command sequences\n");
    testRandomSequences();
    std::printf("gestures, history bound\n");
    testGestures();
    testHistoryBound();
    std::printf("publishing, broken formulas, bindings\n");
    testPublishing();
    testBrokenFormulas();
    testBindings();
    SQN_COVERS ("P2-3.1");
    testMacroBindings();
    SQN_COVERS_END ();
    std::printf("structure, listeners\n");
    testStructure();
    testListeners();
    testSlotRewrite();
    testEngineSettings();
    std::printf("parameter pool\n");
    testFastPath();
    testRange();
    testHost();
    testRebind();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
