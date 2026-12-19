// Tests for the interpreter prototype. No framework on purpose: one
// executable, a check macro, and a non-zero exit code on failure.

#include <algorithm>
#include <atomic>
#include <functional>
#include <iterator>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <random>
#include <string>
#include <vector>

#include "sqn/engine.h"
#include "sqn/exec.h"
#include "sqn/formula.h"
#include "sqn/math.h"
#include "sqn/patches.h"

// ---------------------------------------------------------------- allocation counter

static std::atomic<long> gAllocations{0};
static std::atomic<bool> gCountAllocations{false};

// Replacing the global operators with malloc/free is intended here.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void* operator new(std::size_t n) {
    if (gCountAllocations.load(std::memory_order_relaxed)) gAllocations.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

// ---------------------------------------------------------------- tiny test harness

static int gFailures = 0;
static int gChecks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++gChecks;                                                               \
        if (!(cond)) {                                                           \
            ++gFailures;                                                         \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
        }                                                                        \
    } while (0)

namespace {

using namespace sqn;

struct Evaluator {
    std::vector<float> inputs = std::vector<float>(static_cast<size_t>(kNumInputs) * kMaxBlock, 0.0f);
    std::vector<float> scratch = std::vector<float>(static_cast<size_t>(kMaxTemps) * kMaxBlock, 0.0f);

    void set(int id, float v) {
        for (int i = 0; i < kMaxBlock; ++i) inputs[static_cast<size_t>(id) * kMaxBlock + i] = v;
    }
    ExecContext ctx() {
        ExecContext c;
        for (int id = 0; id < kNumInputs; ++id) c.inputs[id] = inputs.data() + static_cast<size_t>(id) * kMaxBlock;
        c.scratch = scratch.data();
        return c;
    }
    float eval(const std::string& src, EvalMode mode = EvalMode::Block, MathKind math = MathKind::Sqn) {
        CompileResult r = compileFormula(src);
        if (!r.ok) {
            std::printf("  compile error in '%s': %s\n", src.c_str(), r.errors[0].message.c_str());
            return NAN;
        }
        float out[kMaxBlock];
        execute(r.program, ctx(), 4, out, mode, math);
        return out[0];
    }
};

bool near(float a, float b, float tol = 1e-5f) { return std::fabs(a - b) <= tol; }

std::string errorCode(const std::string& src, int slotIndex = kNumSlots) {
    CompileOptions opt;
    opt.slotIndex = slotIndex;
    CompileResult r = compileFormula(src, opt);
    return r.ok ? "ok" : r.errors[0].code;
}

void testParser() {
    Evaluator e;
    CHECK(near(e.eval("1 + 2 * 3"), 7.0f));
    CHECK(near(e.eval("(1 + 2) * 3"), 9.0f));
    CHECK(near(e.eval("-2^2"), -4.0f));          // unary minus binds weaker than ^
    CHECK(near(e.eval("2^3^2"), 512.0f));        // ^ is right associative
    CHECK(near(e.eval("2^-1"), 0.5f));
    CHECK(near(e.eval("pow(2, 10)"), 1024.0f, 1e-2f));
    CHECK(near(e.eval("clamp(5, 0, 1)"), 1.0f));
    CHECK(near(e.eval("mod(-1, 4)"), 3.0f));
    CHECK(near(e.eval("2.5e-1 * 4"), 1.0f));
    CHECK(near(e.eval("min(3, max(1, 2))"), 2.0f));

    e.set(kInPhase, 0.25f);
    CHECK(near(e.eval("sin(tau * ph)"), 1.0f));
    e.set(kInKnob0 + 2, 3.0f);
    CHECK(near(e.eval("k3 ^ 2"), 9.0f));
    CHECK(near(e.eval("k3 ^ 3"), 27.0f));
    CHECK(near(e.eval("k3 ^ 4"), 81.0f));
    CHECK(near(e.eval("k3 ^ 0"), 1.0f));
    CHECK(near(e.eval("k3 ^ 1"), 3.0f));
    CHECK(near(e.eval("k3"), 3.0f));

    // Constant folding leaves a single copy.
    CompileResult folded = compileFormula("sin(pi / 2) * 3 + 1");
    CHECK(folded.ok && folded.program.code.size() == 1 && folded.program.constants.size() == 1);
}

void testErrors() {
    CHECK(errorCode("") == "E102");
    CHECK(errorCode("1 +") == "E102");
    CHECK(errorCode("(1 + 2") == "E102");
    CHECK(errorCode("1 + 2)") == "E102");
    CHECK(errorCode("1,5 * t") == "E102");   // comma as decimal point
    CHECK(errorCode("1. * t") == "E108");
    CHECK(errorCode(".5 * t") == "E108");
    CHECK(errorCode("[t]") == "E109");
    CHECK(errorCode("{t}") == "E109");
    CHECK(errorCode("t $ 2") == "E101");
    CHECK(errorCode("foo") == "E103");
    CHECK(errorCode("foo(t)") == "E103");
    CHECK(errorCode("k65") == "E103");
    CHECK(errorCode("k0") == "E103");
    CHECK(errorCode("sin(t, t)") == "E104");
    CHECK(errorCode("clamp(t, 1)") == "E104");
    CHECK(errorCode("sin") == "E104");
    CHECK(errorCode("s1", 0) == "E107");     // slot 1 cannot read itself
    CHECK(errorCode("s3", 2) == "E107");     // slot 3 cannot read slot 3
    CHECK(errorCode("s2", 2) == "ok");       // slot 3 can read slot 2

    std::string deep;
    for (int i = 0; i < 40; ++i) deep += "(";
    deep += "t";
    for (int i = 0; i < 40; ++i) deep += ")";
    CHECK(errorCode(deep) == "E106");

    std::string longSum = "t";
    for (int i = 0; i < 200; ++i) longSum += " + t";
    CHECK(errorCode(longSum) == "E105");

    CHECK(errorCode(std::string(5000, '1')) == "E105");

    // Errors point at the right place.
    CompileResult r = compileFormula("sin(t) + bar");
    CHECK(!r.ok && r.errors[0].pos == 9 && r.errors[0].length == 3);
}

void testSafety() {
    Evaluator e;
    for (MathKind m : {MathKind::Std, MathKind::Sqn}) {
        // Division: |denominator| < 1e-9 becomes +-1e-9 (exactly 0 becomes +1e-9).
        CHECK(near(e.eval("1 / 0", EvalMode::Block, m), 1e9f, 1e3f));
        CHECK(near(e.eval("1 / (0 - 1e-12)", EvalMode::Block, m), -1e9f, 1e3f));
        CHECK(near(e.eval("1 / 1e-12", EvalMode::Block, m), 1e9f, 1e3f));
        CHECK(near(e.eval("6 / 3", EvalMode::Block, m), 2.0f));
        CHECK(e.eval("3e38 / 1e-12", EvalMode::Block, m) == 3.0e38f);     // overflow is limited, not inf
        CHECK(e.eval("(0 - 3e38) / 0", EvalMode::Block, m) == -3.0e38f);
        e.set(kInKnob0, 3.0e38f);
        CHECK(std::isfinite(e.eval("k1 / 0", EvalMode::Block, m)));
        CHECK(std::isfinite(e.eval("mod(k1, 0)", EvalMode::Block, m)));
        CHECK(std::isfinite(e.eval("k1 % 1e-12", EvalMode::Block, m)));
        CHECK(std::isfinite(e.eval("mod(3, 0)", EvalMode::Block, m)));
        CHECK(near(e.eval("mod(3, 0)", EvalMode::Block, m), 0.0f, 1e-3f));
        // log: argument floor 1e-30 (ln = -69.08).
        CHECK(near(e.eval("log(0)", EvalMode::Block, m), -69.0776f, 1e-2f));
        CHECK(near(e.eval("log(0 - 1)", EvalMode::Block, m), -69.0776f, 1e-2f));
        CHECK(near(e.eval("log(1e-35)", EvalMode::Block, m), -69.0776f, 1e-2f));
        CHECK(e.eval("sqrt(0 - 4)", EvalMode::Block, m) == 0.0f);
        CHECK(std::isfinite(e.eval("exp(1000)", EvalMode::Block, m)));
        e.set(kInKnob0, -2.0f);
        // pow: a whole exponent keeps the sign, otherwise |base| is used.
        CHECK(near(e.eval("pow(k1, 0.5)", EvalMode::Block, m), std::sqrt(2.0f), 1e-4f));
        CHECK(near(e.eval("pow(k1, 3)", EvalMode::Block, m), -8.0f, 1e-4f));
        CHECK(near(e.eval("pow(k1, 2)", EvalMode::Block, m), 4.0f, 1e-4f));
        CHECK(near(e.eval("pow(k1, 0 - 3)", EvalMode::Block, m), -0.125f, 1e-4f));
        CHECK(near(e.eval("(0 - 8) ^ (1 / 3)", EvalMode::Block, m), 2.0f, 1e-3f));
        e.set(kInKnob0, 0.0f);
        CHECK(e.eval("pow(k1, 0.5)", EvalMode::Block, m) == 0.0f);   // 0^y stays 0
    }

    // A patch full of dangerous formulas must still produce finite output.
    PatchDef p;
    p.name = "danger";
    p.slots = {{Role::Pitch, "1 / (t - t)"},
               {Role::Amp, "exp(1000) * log(0)"},
               {Role::Osc, "tan_missing_is_not_used + 0", 0}};
    CHECK(!compilePatch(p).patch);  // unknown name is rejected
    p.slots[2].formula = "pow(0 - ph, 0.5) + 1 / ph + log(ph)";
    p.slots.push_back({Role::Filter, "1e30 * s3"});
    auto c = compilePatch(p);
    CHECK(c.patch != nullptr);
    Synth s;
    s.prepare(48000.0);
    s.setPatch(std::move(c.patch));
    s.noteOn(60, 1.0f);
    std::vector<float> l(256), r(256);
    bool finite = true;
    for (int b = 0; b < 50; ++b) {
        s.process(l.data(), r.data(), 256);
        for (int i = 0; i < 256; ++i) finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]) &&
                                               std::fabs(l[i]) <= 1.0f && std::fabs(r[i]) <= 1.0f;
    }
    CHECK(finite);
}

void testMathAccuracy() {
    double maxSin = 0, maxCos = 0, maxTanh = 0, maxExp = 0, maxLog = 0;
    for (int i = -200000; i <= 200000; ++i) {
        const float x = static_cast<float>(i) * 0.0005f;  // -100..100
        maxSin = std::max(maxSin, std::fabs(math::sin(x) - std::sin(static_cast<double>(x))));
        maxCos = std::max(maxCos, std::fabs(math::cos(x) - std::cos(static_cast<double>(x))));
        maxTanh = std::max(maxTanh, std::fabs(math::tanh(x) - std::tanh(static_cast<double>(x))));
        const float xe = static_cast<float>(i) * 0.0004f;  // -80..80
        const double ex = std::exp(static_cast<double>(xe));
        maxExp = std::max(maxExp, std::fabs(math::exp(xe) - ex) / ex);
        const float xl = std::ldexp(1.0f + static_cast<float>(i + 200000) / 400001.0f, (i % 60));
        maxLog = std::max(maxLog, std::fabs(math::log(xl) - std::log(static_cast<double>(xl))));
    }
    std::printf("  own math max error: sin %.2e, cos %.2e, tanh %.2e (abs), exp %.2e (rel), log %.2e (abs)\n", maxSin,
                maxCos, maxTanh, maxExp, maxLog);
    CHECK(maxSin < 2e-5);  // input itself is only float-exact; error grows with |x|
    CHECK(maxCos < 2e-5);
    CHECK(maxTanh < 2e-6);
    CHECK(maxExp < 2e-6);
    CHECK(maxLog < 5e-6);

    // Near zero, relative accuracy matters too (small signals).
    double maxSinSmall = 0;
    for (int i = -10000; i <= 10000; ++i) {
        const float x = static_cast<float>(i) * 3.1415926f / 10000.0f;
        maxSinSmall = std::max(maxSinSmall, std::fabs(math::sin(x) - std::sin(static_cast<double>(x))));
    }
    CHECK(maxSinSmall < 3e-7);

    CHECK(math::floor(-0.5f) == -1.0f);
    CHECK(math::floor(2.0f) == 2.0f);
    CHECK(math::floor(-2.0f) == -2.0f);
    CHECK(math::floor(1e20f) == 1e20f);
    CHECK(std::isnan(math::floor(NAN)));
    CHECK(math::exp2(3.0f) == 8.0f);
}

// Random formulas: the compiler must never crash, and both executors must
// give bit-identical results for every valid formula.
void testFuzz() {
    std::mt19937 rng(1234);
    const char* atoms[] = {"t", "ph", "k1", "k2", "note", "vel", "1", "0", "2.5", "pi", "0.001", "s1"};
    const char* unary[] = {"sin", "cos", "tanh", "exp", "log", "sqrt", "abs", "floor", "-"};
    const char* binary[] = {"+", "-", "*", "/", "^", "%", "<", "<=", ">", ">=", "==", "!=", "pow", "min", "max", "mod"};
    std::function<std::string(int)> gen = [&](int depth) -> std::string {
        const int kind = depth > 6 ? 0 : static_cast<int>(rng() % 4);
        if (kind == 0) return atoms[rng() % std::size(atoms)];
        if (kind == 1) {
            const char* f = unary[rng() % std::size(unary)];
            return std::string(f) + "(" + gen(depth + 1) + ")";
        }
        if (kind == 2) {
            const char* op = binary[rng() % std::size(binary)];
            if (std::isalpha(static_cast<unsigned char>(op[0])))
                return std::string(op) + "(" + gen(depth + 1) + ", " + gen(depth + 1) + ")";
            return "(" + gen(depth + 1) + " " + op + " " + gen(depth + 1) + ")";
        }
        return std::string(rng() % 2 ? "clamp" : "select") + "(" + gen(depth + 1) + ", " + gen(depth + 1) + ", " +
               gen(depth + 1) + ")";
    };

    Evaluator e;
    for (int i = 0; i < kMaxBlock; ++i) {
        e.inputs[static_cast<size_t>(kInT) * kMaxBlock + i] = static_cast<float>(i) * 0.013f - 0.3f;
        e.inputs[static_cast<size_t>(kInPhase) * kMaxBlock + i] = static_cast<float>(i) / kMaxBlock;
        e.inputs[static_cast<size_t>(kInSlot0) * kMaxBlock + i] = std::sin(static_cast<float>(i) * 0.1f) * 3.0f;
    }
    e.set(kInKnob0, 0.7f);
    e.set(kInKnob0 + 1, -1.3f);
    e.set(kInNote, 60.0f);
    e.set(kInVel, 0.8f);

    int valid = 0, mismatches = 0;
    for (int n = 0; n < 3000; ++n) {
        const std::string src = gen(0);
        CompileOptions opt;
        opt.slotIndex = 1;
        CompileResult r = compileFormula(src, opt);
        if (!r.ok) continue;
        ++valid;
        for (MathKind m : {MathKind::Std, MathKind::Sqn}) {
            float a[kMaxBlock], b[kMaxBlock];
            execute(r.program, e.ctx(), kMaxBlock, a, EvalMode::Block, m);
            execute(r.program, e.ctx(), kMaxBlock, b, EvalMode::PerSample, m);
            if (std::memcmp(a, b, sizeof a) != 0) {
                if (mismatches++ < 3) std::printf("  mismatch: %s\n", src.c_str());
            }
        }
    }
    std::printf("  fuzz: %d valid random formulas, %d executor mismatches\n", valid, mismatches);
    CHECK(valid > 1000);
    CHECK(mismatches == 0);

    // Garbage input: must not crash, must report an error or compile.
    const char charset[] = "tk12345678.9+-*/%<>=!^(),[]{} sincoexplgqrabmdfh_$e";
    int rejected = 0;
    for (int n = 0; n < 20000; ++n) {
        std::string s;
        const int len = static_cast<int>(rng() % 40);
        for (int i = 0; i < len; ++i) s += charset[rng() % (sizeof charset - 1)];
        CompileResult r = compileFormula(s);
        rejected += r.ok ? 0 : 1;
        CHECK(r.ok || !r.errors.empty());
    }
    CHECK(rejected > 0);
}

void testEngine() {
    for (const PatchDef& def : referencePatches()) {
        auto c = compilePatch(def);
        CHECK(c.patch != nullptr);
        if (!c.patch) {
            for (auto& e : c.errors) std::printf("  %s slot %d: %s\n", def.name.c_str(), e.slot, e.diag.message.c_str());
            continue;
        }

        // Render the same notes twice: must be bit-identical (determinism),
        // and per-sample mode must match block mode.
        auto render = [&](EvalMode mode, bool countAllocs) {
            Synth s;
            s.prepare(48000.0);
            s.setPatch(compilePatch(def).patch);
            s.setEvalMode(mode);
            std::vector<float> out;
            std::vector<float> l(100), r(100);
            out.reserve(200 * 200);
            s.noteOn(48, 0.9f);
            s.noteOn(55, 0.7f);
            if (countAllocs) {
                gAllocations = 0;
                gCountAllocations = true;
            }
            for (int b = 0; b < 200; ++b) {
                if (b == 100) {
                    s.noteOff(48);
                    s.noteOff(55);
                }
                s.process(l.data(), r.data(), 100);  // odd block size on purpose
                out.insert(out.end(), l.begin(), l.end());
                out.insert(out.end(), r.begin(), r.end());
            }
            gCountAllocations = false;
            return out;
        };
        const auto a = render(EvalMode::Block, false);
        const auto b = render(EvalMode::Block, false);
        const auto c2 = render(EvalMode::PerSample, false);
        CHECK(a == b);
        CHECK(a == c2);

        double energy = 0;
        bool finite = true;
        for (float x : a) {
            energy += static_cast<double>(x) * x;
            finite = finite && std::isfinite(x) && std::fabs(x) <= 1.0f;
        }
        CHECK(finite);
        CHECK(energy > 1.0);  // it makes sound

        // No allocation on the audio path (process() only).
        Synth s;
        s.prepare(48000.0);
        s.setPatch(compilePatch(def).patch);
        std::vector<float> l(128), r(128);
        s.noteOn(48, 0.9f);
        gAllocations = 0;
        gCountAllocations = true;
        for (int i = 0; i < 50; ++i) s.process(l.data(), r.data(), 128);
        s.noteOn(50, 0.5f);
        s.noteOff(48);
        for (int i = 0; i < 50; ++i) s.process(l.data(), r.data(), 128);
        gCountAllocations = false;
        CHECK(gAllocations.load() == 0);
    }

    // Voice limit and stealing: unison voices count toward the limit.
    Synth s;
    s.prepare(48000.0);
    s.setPatch(compilePatch(padPatch()).patch);
    s.setPolyphony(8);
    std::vector<float> l(128), r(128);
    s.noteOn(60, 1.0f);
    s.noteOn(64, 1.0f);
    s.process(l.data(), r.data(), 128);
    CHECK(s.activeVoices() == 8);
    s.noteOn(67, 1.0f);  // steals the 4 voices of the oldest note with a 2 ms fade
    CHECK(s.activeVoices() == 12);
    for (int i = 0; i < 2; ++i) s.process(l.data(), r.data(), 128);  // > 2 ms
    CHECK(s.activeVoices() == 8);

    // Release ends the voice once the amp formula has decayed.
    Synth k;
    k.prepare(48000.0);
    k.setPatch(compilePatch(kickPatch()).patch);
    k.noteOn(36, 1.0f);
    k.process(l.data(), r.data(), 128);
    k.noteOff(36);
    for (int i = 0; i < 400; ++i) k.process(l.data(), r.data(), 128);
    CHECK(k.activeVoices() == 0);

    // Patch rules.
    PatchDef bad = bassPatch();
    bad.slots[2].pitchSource = 3;  // a later slot
    CHECK(compilePatch(bad).patch == nullptr);
}

// ---- Spec v0.1 alignment ------------------------------------------------

std::vector<float> renderLeft(const PatchDef& def, int note, int samples) {
    Synth s;
    s.prepare(48000.0);
    s.setPatch(compilePatch(def).patch);
    s.noteOn(note, 1.0f);
    std::vector<float> out, l(128), r(128);
    while (static_cast<int>(out.size()) < samples) {
        s.process(l.data(), r.data(), 128);
        out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}

int risingCrossings(const std::vector<float>& x, size_t from) {
    int c = 0;
    for (size_t i = from + 1; i < x.size(); ++i) c += (x[i - 1] < 0.0f && x[i] >= 0.0f) ? 1 : 0;
    return c;
}

double rms(const std::vector<float>& x, size_t from) {
    double e = 0;
    for (size_t i = from; i < x.size(); ++i) e += static_cast<double>(x[i]) * x[i];
    return std::sqrt(e / static_cast<double>(x.size() - from));
}

void testComparisonsAndOperators() {
    Evaluator e;
    CHECK(e.eval("1 < 2") == 1.0f && e.eval("2 < 1") == 0.0f && e.eval("1 < 1") == 0.0f);
    CHECK(e.eval("1 <= 1") == 1.0f && e.eval("2 <= 1") == 0.0f);
    CHECK(e.eval("2 > 1") == 1.0f && e.eval("1 > 1") == 0.0f);
    CHECK(e.eval("1 >= 1") == 1.0f && e.eval("0 >= 1") == 0.0f);
    CHECK(e.eval("2 == 2") == 1.0f && e.eval("2 == 3") == 0.0f);
    CHECK(e.eval("2 != 3") == 1.0f && e.eval("2 != 2") == 0.0f);
    CHECK(e.eval("1 + 1 == 2") == 1.0f);          // comparisons have the lowest precedence
    CHECK(e.eval("2 * 3 > 5") == 1.0f);
    CHECK(e.eval("2 ^ 2 < 5") == 1.0f);
    CHECK(e.eval("(1 < 2) < 3") == 1.0f);         // brackets make a chain legal
    CHECK(e.eval("-1 < 0") == 1.0f);
    CHECK(errorCode("1 < 2 < 3") == "E111");
    CHECK(errorCode("1 == 1 != 0") == "E111");
    CHECK(errorCode("1 < 2 == 1 > 0") == "E111");
    CHECK(errorCode("1 < 2 + 3") == "ok");
    CHECK(errorCode("1 = 2") == "E101");
    CHECK(errorCode("!1") == "E101");
    CHECK(errorCode("1 <") == "E102");

    // select: a if c >= 0.5, else b; both branches are always computed.
    CHECK(e.eval("select(1, 5, 7)") == 5.0f);
    CHECK(e.eval("select(0.5, 5, 7)") == 5.0f);
    CHECK(e.eval("select(0.49, 5, 7)") == 7.0f);
    CHECK(e.eval("select(0, 5, 7)") == 7.0f);
    CHECK(e.eval("select(0 - 1, 5, 7)") == 7.0f);
    CHECK(e.eval("select(2 > 1, 5, 7)") == 5.0f);
    CHECK(std::isfinite(e.eval("select(1, 2, 1 / 0)")));
    e.set(kInKnob0, 1.0f);
    CHECK(e.eval("select(k1, 5, 7)", EvalMode::PerSample) == 5.0f);
    CHECK(errorCode("select(1, 2)") == "E104");

    // % is mod() at * and / precedence, left associative.
    CHECK(near(e.eval("7 % 4"), 3.0f));
    CHECK(near(e.eval("-1 % 4"), 3.0f));
    CHECK(near(e.eval("2 * 7 % 4"), 2.0f));       // (2 * 7) % 4
    CHECK(near(e.eval("10 % 4 * 2"), 4.0f));      // (10 % 4) * 2
    CHECK(near(e.eval("1 + 7 % 4"), 4.0f));
    CHECK(near(e.eval("7 % 4 % 2"), 1.0f));
    CHECK(near(e.eval("5.5 % 2"), e.eval("mod(5.5, 2)")));
    CHECK(std::isfinite(e.eval("7 % 0")));

    // Unary plus, right associative ^.
    CHECK(near(e.eval("+3 * 2"), 6.0f));
    CHECK(near(e.eval("2 * +3"), 6.0f));
    CHECK(near(e.eval("-2^2"), -4.0f));
    CHECK(near(e.eval("2^3^2"), 512.0f));
}

void testPhaseInput() {
    CHECK(errorCode("sin(tau * ph)") == "ok");
    CHECK(errorCode("phase") == "E103");  // old name, no alias
    CompileOptions notOsc;
    notOsc.allowPhase = false;
    CHECK(!compileFormula("ph", notOsc).ok && compileFormula("ph", notOsc).errors[0].code == "E112");
    CHECK(compileFormula("t + 1", notOsc).ok);

    // Only Osc slots may read ph, checked per role.
    for (Role role : {Role::Pitch, Role::Amp, Role::Filter, Role::Shaper, Role::Gate}) {
        PatchDef p;
        p.slots = {{Role::Osc, "sin(tau * ph)"}, {role, "ph"}};
        auto c = compilePatch(p);
        CHECK(!c.patch && !c.errors.empty() && c.errors[0].slot == 1 && c.errors[0].diag.code == "E112");
    }
}

void testPitchSources() {
    // Role rates: only Osc and Shaper run at audio rate.
    CHECK(isAudioRate(Role::Osc) && isAudioRate(Role::Shaper));
    CHECK(!isAudioRate(Role::Pitch) && !isAudioRate(Role::Amp) && !isAudioRate(Role::Filter) &&
          !isAudioRate(Role::Gate));

    // Two Pitch slots (0 and +12 semitones), three Osc slots with different sources.
    PatchDef p;
    p.slots = {{Role::Pitch, "0"}, {Role::Pitch, "12"}, {Role::Osc, "sin(tau * ph)"}};
    auto codeOf = [](const PatchDef& d) {
        auto c = compilePatch(d);
        return c.patch ? std::string("ok") : c.errors[0].diag.code;
    };
    CHECK(codeOf(p) == "ok");  // several Pitch slots are allowed, no source = plain note
    const int samples = 48000;
    const size_t half = samples / 2;
    p.slots[2].pitchSource = 0;
    const int none = risingCrossings(renderLeft(p, 69, samples), half);
    CHECK(codeOf(p) == "ok");
    const int c0 = risingCrossings(renderLeft(p, 69, samples), half);
    p.slots[2].pitchSource = 1;
    const int c12 = risingCrossings(renderLeft(p, 69, samples), half);
    // 440 Hz over half a second = 220 periods; +12 semitones = 440.
    CHECK(std::abs(none - 220) <= 2 && std::abs(c0 - 220) <= 2);
    CHECK(std::abs(c12 - 440) <= 2);

    // Each Osc slot has its own phase: the second Osc (source +12) must not be disturbed by the first.
    PatchDef two;
    two.slots = {{Role::Pitch, "0"},
                 {Role::Pitch, "12"},
                 {Role::Osc, "sin(tau * ph)", 0},
                 {Role::Osc, "sin(tau * ph)", 1}};
    CHECK(codeOf(two) == "ok");
    CHECK(std::abs(risingCrossings(renderLeft(two, 69, samples), half) - 440) <= 2);

    // Validation: the source must be a Pitch slot with a lower number.
    PatchDef bad = p;
    bad.slots[2].pitchSource = 2;  // itself
    CHECK(codeOf(bad) == "E123");
    bad.slots[2].pitchSource = 3;  // later slot
    CHECK(codeOf(bad) == "E123");
    bad.slots.push_back({Role::Osc, "sin(tau * ph)", 2});  // source is an Osc slot
    bad.slots[2].pitchSource = 0;
    CHECK(codeOf(bad) == "E123");
    bad.slots[3].pitchSource = 1;
    CHECK(codeOf(bad) == "ok");
    PatchDef after = p;  // Pitch slot behind the Osc slot, used as source
    after.slots = {{Role::Osc, "sin(tau * ph)", 1}, {Role::Pitch, "0"}};
    CHECK(codeOf(after) == "E123");
    PatchDef twoAmps = p;
    twoAmps.slots.push_back({Role::Amp, "1"});
    twoAmps.slots.push_back({Role::Amp, "1"});
    CHECK(codeOf(twoAmps) == "E121");  // other roles stay single
}

void testControlRateInterpolation() {
    // An Osc reading a control-rate slot sees a linear ramp, not steps.
    PatchDef p;
    p.slots = {{Role::Pitch, "20 * t"}, {Role::Osc, "s1"}};
    const auto x = renderLeft(p, 60, 4096);
    int jumps = 0;
    for (size_t i = 1000; i < 3000; ++i) {
        const float d = x[i] - x[i - 1], dp = x[i - 1] - x[i - 2];
        jumps += std::fabs(d - dp) > 0.02f * std::fabs(d) ? 1 : 0;
    }
    CHECK(jumps == 0);
    CHECK(x[3000] - x[2000] != 0.0f);
}

void testFilterSemitones() {
    // Cutoff in semitones relative to the played note: with a sine at the note frequency, a cutoff of 0 gives the
    // same attenuation (1 / (2 - 2 * resonance) = 0.625) for every note, +48 passes it, -36 blocks it.
    auto level = [](int note, const char* filter) {
        PatchDef p;
        p.filterResonance = 0.2f;
        p.slots = {{Role::Osc, "sin(tau * ph)"}};
        const double dry = rms(renderLeft(p, note, 24000), 12000);
        if (filter) p.slots.push_back({Role::Filter, filter});
        return rms(renderLeft(p, note, 24000), 12000) / dry;
    };
    for (int note : {48, 60, 72}) {
        CHECK(std::fabs(level(note, "0") - 0.625) < 0.03);
        CHECK(level(note, "48") > 0.95);
        CHECK(level(note, "0 - 36") < 0.04);  // (the engine floors the cutoff at 20 Hz)
    }
    CHECK(std::fabs(level(60, "69 - note") - level(60, "9")) < 0.01);  // 69 - note: fixed 440 Hz, here 9 above C4
}

void testPatchExchange() {
    PatchExchange ex;
    Synth s;
    s.prepare(48000.0);
    s.attachExchange(&ex);
    ex.publish(compilePatch(bassPatch()).patch);
    std::vector<float> l(128), r(128);
    s.process(l.data(), r.data(), 128);
    CHECK(s.currentPatch() && s.currentPatch()->name == "bass");
    s.noteOn(40, 1.0f);
    ex.publish(compilePatch(kickPatch()).patch);
    gAllocations = 0;
    gCountAllocations = true;
    s.process(l.data(), r.data(), 128);
    gCountAllocations = false;
    CHECK(gAllocations.load() == 0);
    CHECK(s.currentPatch()->name == "kick");  // new notes use the new patch
    s.noteOff(40);
    for (int i = 0; i < 600; ++i) {
        s.process(l.data(), r.data(), 128);
        ex.collectGarbage();
    }
    CHECK(s.activeVoices() == 0);
}

}  // namespace

int main() {
    std::printf("parser\n");
    testParser();
    std::printf("errors\n");
    testErrors();
    std::printf("comparisons and operators\n");
    testComparisonsAndOperators();
    std::printf("ph input\n");
    testPhaseInput();
    std::printf("safety\n");
    testSafety();
    std::printf("math accuracy\n");
    testMathAccuracy();
    std::printf("fuzz\n");
    testFuzz();
    std::printf("engine\n");
    testEngine();
    std::printf("pitch sources and rates\n");
    testPitchSources();
    testControlRateInterpolation();
    std::printf("filter semitones\n");
    testFilterSemitones();
    std::printf("patch exchange\n");
    testPatchExchange();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
