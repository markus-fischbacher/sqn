// Tests for the interpreter prototype. No framework on purpose: one
// executable, a check macro, and a non-zero exit code on failure.

#include <algorithm>
#include <atomic>
#include <functional>
#include <iterator>
#include <memory>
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
#include "alias_measure.h"
#include "sqn/math.h"
#include "sqn/ops.h"
#include "sqn/oversample.h"
#include "sqn/patches.h"
#include "sqn/index.h"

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
// The nothrow forms too (std::stable_sort uses them): otherwise the sanitizer's own operator new is paired with our free().
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    if (gCountAllocations.load(std::memory_order_relaxed)) gAllocations.fetch_add(1, std::memory_order_relaxed);
    return std::malloc(n ? n : 1);
}
void* operator new[](std::size_t n, const std::nothrow_t& t) noexcept { return operator new(n, t); }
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
        for (int i = 0; i < kMaxBlock; ++i) inputs[static_cast<size_t>(id) * kMaxBlock + uz(i)] = v;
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
    CHECK(errorCode("") == "SQN-P007");
    CHECK(errorCode("1 +") == "SQN-P011");
    CHECK(errorCode("(1 + 2") == "SQN-P009");
    CHECK(errorCode("1 + 2)") == "SQN-P010");
    CHECK(errorCode("1,5 * t") == "SQN-P008");   // comma as decimal point
    CHECK(errorCode("1. * t") == "SQN-P004");
    CHECK(errorCode(".5 * t") == "SQN-P005");
    CHECK(errorCode("[t]") == "SQN-P003");
    CHECK(errorCode("{t}") == "SQN-P003");
    CHECK(errorCode("t $ 2") == "SQN-P001");
    CHECK(errorCode("foo") == "SQN-P014");
    CHECK(errorCode("foo(t)") == "SQN-P015");
    CHECK(errorCode("k65") == "SQN-P014");
    CHECK(errorCode("k0") == "SQN-P014");
    CHECK(errorCode("sin(t, t)") == "SQN-P016");
    CHECK(errorCode("clamp(t, 1)") == "SQN-P016");
    CHECK(errorCode("sin") == "SQN-P017");
    CHECK(errorCode("s1", 0) == "SQN-P021");     // slot 1 cannot read itself
    CHECK(errorCode("s3", 2) == "SQN-P021");     // slot 3 cannot read slot 3
    CHECK(errorCode("s2", 2) == "ok");       // slot 3 can read slot 2

    std::string deep;
    for (int i = 0; i < 40; ++i) deep += "(";
    deep += "t";
    for (int i = 0; i < 40; ++i) deep += ")";
    CHECK(errorCode(deep) == "SQN-P020");

    std::string longSum = "t";
    for (int i = 0; i < 200; ++i) longSum += " + t";
    CHECK(errorCode(longSum) == "SQN-P019");

    CHECK(errorCode(std::string(5000, '1')) == "SQN-P018");

    // Errors point at the right place.
    CompileResult r = compileFormula("sin(t) + barr");
    CHECK(!r.ok && r.errors[0].pos == 9 && r.errors[0].length == 4);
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
        CHECK(e.eval("pow(k1, 0.5)", EvalMode::Block, m) == 0.0f);   // 0^y = 0 for y > 0
        CHECK(e.eval("pow(k1, 0)", EvalMode::Block, m) == 1.0f);     // 0^0 = 1
        CHECK(e.eval("pow(k1, 2)", EvalMode::Block, m) == 0.0f);
        CHECK(e.eval("pow(k1, 0 - 1)", EvalMode::Block, m) == 1e9f); // 1 / 0 by the division rule
        CHECK(e.eval("k1 ^ (0 - 2.5)", EvalMode::Block, m) == 1e9f);
        CHECK(e.eval("pow(0, 0)", EvalMode::Block, m) == 1.0f);      // constant folding agrees
        CHECK(e.eval("pow(0, 0 - 1)", EvalMode::Block, m) == 1e9f);
        CHECK(e.eval("pow(0, 3)", EvalMode::Block, m) == 0.0f);
        // Tiny (not exactly 0) bases stay on the ordinary path and are finite.
        CHECK(std::isfinite(e.eval("pow(1e-30, 0 - 1)", EvalMode::Block, m)));
        CHECK(std::isfinite(e.eval("pow(1e-30, 0 - 5)", EvalMode::Block, m)));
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
        for (int i = 0; i < 256; ++i) finite = finite && std::isfinite(l[uz(i)]) && std::isfinite(r[uz(i)]) &&
                                               std::fabs(l[uz(i)]) <= 1.0f && std::fabs(r[uz(i)]) <= 1.0f;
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
    CHECK(math::exp(NAN) == 1.0f && math::exp2(NAN) == 1.0f);  // fuzz finding: NaN reached an int conversion (UB); NaN counts as 0 like in sin()
    CHECK(math::exp2(3.0f) == 8.0f);
}

// Random formulas: the compiler must never crash, and both executors must
// give bit-identical results for every valid formula.
void testFuzz() {
    std::mt19937 rng(1234);
    const char* atoms[] = {"t", "ph", "k1", "k2", "note", "vel", "1", "0", "2.5", "pi", "0.001", "s1", "beat_frac", "bar", "phi", "e"};
    const char* unary[] = {"sin", "cos", "tanh", "exp", "log", "sqrt", "abs", "floor", "-", "sign", "ceil", "round", "frac", "exp2", "log2", "sin1", "cos1", "tan", "arcsin", "arccos", "arctan", "tri", "saw", "mtof", "ftom", "db"};
    const char* binary[] = {"+", "-", "*", "/", "^", "%", "<", "<=", ">", ">=", "==", "!=", "pow", "min", "max", "mod", "sqr", "wrapdist", "gauss"};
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
        return std::string(rng() % 3 == 0 ? "smoothstep" : (rng() % 2 ? "clamp" : "select")) + "(" + gen(depth + 1) + ", " + gen(depth + 1) + ", " +
               gen(depth + 1) + ")";
    };

    Evaluator e;
    for (int i = 0; i < kMaxBlock; ++i) {
        e.inputs[static_cast<size_t>(kInT) * kMaxBlock + uz(i)] = static_cast<float>(i) * 0.013f - 0.3f;
        e.inputs[static_cast<size_t>(kInPhase) * kMaxBlock + uz(i)] = static_cast<float>(i) / kMaxBlock;
        e.inputs[static_cast<size_t>(kInSlot0) * kMaxBlock + uz(i)] = std::sin(static_cast<float>(i) * 0.1f) * 3.0f;
    }
    e.set(kInKnob0, 0.7f);
    e.set(kInKnob0 + 1, -1.3f);
    e.set(kInNote, 60.0f);
    e.set(kInVel, 0.8f);
    for (int i = 0; i < kMaxBlock; ++i) {
        e.inputs[static_cast<size_t>(kInBeatFrac) * kMaxBlock + uz(i)] = static_cast<float>(i) / kMaxBlock;
        e.inputs[static_cast<size_t>(kInBar) * kMaxBlock + uz(i)] = static_cast<float>(i) * 0.03f;
    }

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
    CHECK(errorCode("1 < 2 < 3") == "SQN-P024");
    CHECK(errorCode("1 == 1 != 0") == "SQN-P024");
    CHECK(errorCode("1 < 2 == 1 > 0") == "SQN-P024");
    CHECK(errorCode("1 < 2 + 3") == "ok");
    CHECK(errorCode("1 = 2") == "SQN-P002");
    CHECK(errorCode("!1") == "SQN-P002");
    CHECK(errorCode("1 <") == "SQN-P011");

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
    CHECK(errorCode("select(1, 2)") == "SQN-P016");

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
    CHECK(errorCode("phase") == "SQN-P014");  // old name, no alias
    CompileOptions notOsc;
    notOsc.allowPhase = false;
    CHECK(!compileFormula("ph", notOsc).ok && compileFormula("ph", notOsc).errors[0].code == "SQN-P025");
    CHECK(compileFormula("t + 1", notOsc).ok);

    // Only Osc slots may read ph, checked per role.
    for (Role role : {Role::Pitch, Role::Amp, Role::Filter, Role::Shaper, Role::Gate}) {
        PatchDef p;
        p.slots = {{Role::Osc, "sin(tau * ph)"}, {role, "ph"}};
        auto c = compilePatch(p);
        CHECK(!c.patch && !c.errors.empty() && c.errors[0].slot == 1 && c.errors[0].diag.code == "SQN-P025");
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
    CHECK(codeOf(bad) == "SQN-P030");
    bad.slots[2].pitchSource = 3;  // later slot
    CHECK(codeOf(bad) == "SQN-P030");
    bad.slots.push_back({Role::Osc, "sin(tau * ph)", 2});  // source is an Osc slot
    bad.slots[2].pitchSource = 0;
    CHECK(codeOf(bad) == "SQN-P030");
    bad.slots[3].pitchSource = 1;
    CHECK(codeOf(bad) == "ok");
    PatchDef after = p;  // Pitch slot behind the Osc slot, used as source
    after.slots = {{Role::Osc, "sin(tau * ph)", 1}, {Role::Pitch, "0"}};
    CHECK(codeOf(after) == "SQN-P030");
    PatchDef twoAmps = p;
    twoAmps.slots.push_back({Role::Amp, "1"});
    twoAmps.slots.push_back({Role::Amp, "1"});
    CHECK(codeOf(twoAmps) == "SQN-P028");  // other roles stay single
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


// ---- Oversampling and ADAA -----------------------------------------------

void testOversamplingFilters() {
    for (int log2 = 1; log2 <= kMaxOsLog2; ++log2) {
        const int f = 1 << log2;
        // Zero latency: the impulse response starts at sample 0 (causal, no pre-ringing), and the
        // round trip up -> down delays the impulse by only a few base samples.
        OsState u, d;
        std::vector<float> in(1000, 0.0f), up(uz(1000 * f)), out(1000);
        in[0] = 1.0f;
        osUp(u, log2, in.data(), 1000, up.data());
        osDown(d, log2, up.data(), 1000, out.data());
        CHECK(up[0] != 0.0f);
        int peak = 0;
        for (int i = 0; i < 1000; ++i)
            if (std::fabs(out[uz(i)]) > std::fabs(out[uz(peak)])) peak = i;
        CHECK(peak <= 6);
        CHECK(std::fabs(out[999]) < 1e-9f);  // stable: the response decays

        // Passband gain 1 (within 0.05 dB up to 19 kHz), DC gain 1.
        for (double hz : {1000.0, 10000.0, 19000.0}) {
            OsState u2, d2;
            std::vector<float> x(4000), y(uz(4000 * f)), z(4000);
            for (int i = 0; i < 4000; ++i) x[uz(i)] = static_cast<float>(std::sin(2.0 * 3.14159265358979 * hz / 48000.0 * i));
            osUp(u2, log2, x.data(), 4000, y.data());
            osDown(d2, log2, y.data(), 4000, z.data());
            double e = 0, e2 = 0;
            for (int i = 2000; i < 4000; ++i) {
                e += static_cast<double>(z[uz(i)]) * z[uz(i)];
                e2 += static_cast<double>(x[uz(i)]) * x[uz(i)];
            }
            CHECK(std::fabs(10.0 * std::log10(e / e2)) < 0.05);
        }
        OsState u3;
        std::vector<float> ones(500, 1.0f), upOnes(uz(500 * f));
        osUp(u3, log2, ones.data(), 500, upOnes.data());
        CHECK(std::fabs(upOnes[uz(500 * f - 1)] - 1.0f) < 1e-5f);

        // Finite and bounded for any input, also huge values and noise; recovers afterwards.
        OsState u4, d4;
        std::mt19937 rng(7);
        std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
        std::vector<float> wild(256), wildUp(uz(256 * f)), wildOut(256);
        bool finite = true;
        for (int round = 0; round < 200; ++round) {
            const float scale = round % 3 == 0 ? 3.0e38f : (round % 3 == 1 ? 1.0e30f : 1.0f);
            for (float& v : wild) v = dist(rng) * scale;
            osUp(u4, log2, wild.data(), 256, wildUp.data());
            osDown(d4, log2, wildUp.data(), 256, wildOut.data());
            for (float v : wildUp) finite = finite && std::isfinite(v);
            for (float v : wildOut) finite = finite && std::isfinite(v);
        }
        CHECK(finite);
        std::fill(wild.begin(), wild.end(), 0.0f);
        for (int round = 0; round < 20; ++round) {
            osUp(u4, log2, wild.data(), 256, wildUp.data());
            osDown(d4, log2, wildUp.data(), 256, wildOut.data());
        }
        CHECK(std::fabs(wildOut[255]) < 1e-6f);
    }
}

void testAdaa() {
    using namespace sqn::math;
    // ln(cosh) against the library function (double), also far out where cosh overflows.
    for (double x : {0.0, 1e-8, 0.3, 1.0, 5.0, 19.0, 39.9, 40.1, 300.0, 1e6}) CHECK(std::fabs(logCoshD(x) - std::log(std::cosh(x))) < 1e-9 || x > 300.0);
    CHECK(std::fabs(logCoshD(1000.0) - (1000.0 - 0.6931471805599453)) < 1e-12);
    CHECK(logCoshD(-3.0) == logCoshD(3.0));

    // The quotient equals the average of tanh over the step (numeric integration).
    for (float x1 : {-20.0f, -2.0f, -0.1f, 0.0f, 0.4f, 3.0f, 25.0f})
        for (float x : {-26.0f, -1.0f, 0.05f, 0.5f, 2.0f, 9.0f}) {
            if (std::fabs(static_cast<double>(x) - x1) < 1e-3) continue;
            double acc = 0.0;
            const int steps = 20000;
            for (int i = 0; i < steps; ++i) acc += std::tanh(x1 + (static_cast<double>(x) - x1) * (i + 0.5) / steps);
            double f1 = logCoshD(x1);
            CHECK(std::fabs(tanhAdaa(x, x1, f1) - acc / steps) < 2e-6);
            CHECK(f1 == logCoshD(x));  // the cache is updated
        }

    // Fallback at tiny steps (also exactly equal arguments): the plain function at the midpoint.
    double f = logCoshD(0.7f);
    CHECK(std::fabs(tanhAdaa(0.7f, 0.7f, f) - sqn::math::tanh(0.7f)) < 1e-7f);
    f = logCoshD(0.7f);
    CHECK(std::fabs(tanhAdaa(0.7f + 4e-6f, 0.7f, f) - std::tanh(0.7 + 2e-6)) < 2e-7);
    // Just above the threshold the quotient must agree with the fallback (no jump).
    f = logCoshD(1.3f);
    const float above = tanhAdaa(1.3f + 2e-5f, 1.3f, f);
    f = logCoshD(1.3f);
    const float below = tanhAdaa(1.3f + 5e-6f, 1.3f, f);
    CHECK(std::fabs(above - below) < 1e-5f);
    // No history (NaN): plain tanh(x). Never NaN or inf for wild input.
    double fn = 0.0;
    CHECK(tanhAdaa(0.5f, std::numeric_limits<float>::quiet_NaN(), fn) == sqn::math::tanh(0.5f));
    CHECK(fn == logCoshD(0.5f));
    bool finite = true;
    for (float x : {0.0f, 1e30f, -1e30f, 3e38f, -3e38f, 1e-30f, std::numeric_limits<float>::quiet_NaN(),
                    std::numeric_limits<float>::infinity()})
        for (float x1 : {0.0f, 1e30f, -3e38f, std::numeric_limits<float>::quiet_NaN(), -std::numeric_limits<float>::infinity()}) {
            double ff = 0.0;
            const float y = tanhAdaa(x, x1, ff);
            finite = finite && std::isfinite(y) && std::fabs(y) <= 1.0f;
            const float c = clampAdaa(x, x1, -1.0f, 1.0f);
            finite = finite && (std::isnan(c) || (c >= -1.0f && c <= 1.0f));
        }
    CHECK(finite);

    // clamp: average of the hard clip.
    for (float x1 : {-3.0f, -0.5f, 0.2f, 2.0f})
        for (float x : {-2.5f, -0.9f, 0.7f, 4.0f}) {
            double acc = 0.0;
            const int steps = 20000;
            for (int i = 0; i < steps; ++i) acc += std::clamp(x1 + (static_cast<double>(x) - x1) * (i + 0.5) / steps, -1.0, 1.0);
            CHECK(std::fabs(clampAdaa(x, x1, -1.0f, 1.0f) - acc / steps) < 1e-6);
        }
    CHECK(clampAdaa(3.0f, 2.0f, -1.0f, 1.0f) == 1.0f);   // fully inside the clipped region
    CHECK(clampAdaa(0.5f, 0.5f, -1.0f, 1.0f) == 0.5f);   // fallback
    CHECK(clampAdaa(0.5f, 0.0f, 1.0f, -1.0f) == -1.0f);  // lo > hi behaves like the plain clamp

    // The compiler emits ADAA only in Shaper slots and only for values that vary.
    CompileOptions shaper;
    shaper.adaa = true;
    CHECK(compileFormula("tanh(3 * s1) / tanh(k1)", shaper).program.numAdaa == 1);  // tanh(k1) is constant
    CHECK(compileFormula("clamp(s1, -0.5, 0.5) + tanh(s1 * 2)", shaper).program.numAdaa == 2);
    CHECK(compileFormula("tanh(3 * s1)").program.numAdaa == 0);
    CHECK(disassemble(compileFormula("tanh(s1)", shaper).program).find("tanh_adaa") != std::string::npos);
    std::string many = "tanh(s1)";
    for (int i = 2; i <= kMaxAdaa + 2; ++i) many += " + tanh(s1 * " + std::to_string(i) + ")";
    CHECK(compileFormula(many, shaper).program.numAdaa == kMaxAdaa);  // the rest stays plain
}

// Both executors, with ADAA history kept across calls and across different chunk splits.
void testAdaaExecutors() {
    CompileOptions shaper;
    shaper.adaa = true;
    const char* formulas[] = {"tanh(5 * s1) / tanh(5)", "clamp(3 * s1, -0.6, 0.8) + 0.5 * tanh(s1 * s1 * 4)"};
    for (const char* src : formulas) {
        CompileResult r = compileFormula(src, shaper);
        CHECK(r.ok && r.program.numAdaa > 0);
        std::vector<float> sig(512);
        for (int i = 0; i < 512; ++i) sig[uz(i)] = static_cast<float>(std::sin(0.05 * i * (1.0 + 0.01 * i)));
        auto run = [&](EvalMode mode, int chunk) {
            Evaluator e;
            AdaaState st;
            std::vector<float> out(512);
            for (int off = 0; off < 512; off += chunk) {
                for (int i = 0; i < chunk; ++i) e.inputs[static_cast<size_t>(kInSlot0) * kMaxBlock + uz(i)] = sig[uz(off + i)];
                execute(r.program, e.ctx(), chunk, out.data() + off, mode, MathKind::Sqn, &st);
            }
            return out;
        };
        const auto a = run(EvalMode::Block, 128), b = run(EvalMode::PerSample, 128), c = run(EvalMode::Block, 32),
                   d = run(EvalMode::PerSample, 1);
        CHECK(a == b);
        CHECK(a == c);
        CHECK(a == d);
        bool finite = true;
        for (float v : a) finite = finite && std::isfinite(v);
        CHECK(finite);
    }
}

// A value the formula writes twice is computed once (Program::merged). The bits must not differ from the program as
// written, which stays unchanged for the cost rule.
void testRepeatedValues() {
    CompileOptions shaper;
    shaper.adaa = true;
    struct Case { const char* src; bool adaa; size_t code, merged; };
    const Case cases[] = {
        {"sin(s1 * 3) + sin(s1 * 3)", false, 5, 3},
        {"(s1 ^ 3) * (s1 ^ 3) - s1 ^ 3", false, 8, 4},
        {"frac(t / k1) * sin((frac(t / k1) + 1) * s1) + gauss(frac(t / k1), 0.3)", false, 12, 8},
        {"tanh(2 * s1) + tanh(2 * s1) + abs(2 * s1)", true, 8, 6},        // each tanh keeps its own history
        {"noise() * s1 + noise() * s1", false, 5, 0},                      // two calls are two sources: nothing to merge
        {"sin(s1) + cos(s1)", false, 3, 0},
    };
    for (const Case& k : cases) {
        const CompileResult r = k.adaa ? compileFormula(k.src, shaper) : compileFormula(k.src);
        CHECK(r.ok && r.program.code.size() == k.code && r.program.merged.size() == k.merged);
        Program written = r.program;
        written.merged.clear();
        for (EvalMode mode : {EvalMode::Block, EvalMode::PerSample}) {
            auto run = [&](const Program& p) {
                Evaluator e;
                AdaaState adaa;
                std::array<OpState, kMaxStateful> ops{};
                e.set(kInKnob0, 0.7f);
                for (int i = 0; i < 128; ++i) {
                    e.inputs[static_cast<size_t>(kInSlot0) * kMaxBlock + uz(i)] = std::sin(0.11f * static_cast<float>(i)) * 1.3f;
                    e.inputs[static_cast<size_t>(kInT) * kMaxBlock + uz(i)] = 0.01f * static_cast<float>(i);
                }
                std::vector<float> out(128);
                execute(p, e.ctx(), 128, out.data(), mode, MathKind::Sqn, &adaa, ops.data());
                return out;
            };
            CHECK(run(r.program) == run(written));
        }
    }
}

// Block mode runs every element-wise instruction in SIMD, also when it writes into its operand's block; per-sample mode is
// scalar. Same bits for every operator and every kind of number (NaN payloads aside: the slot outputs zero them).
void testSimdAgainstScalar() {
    const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
    const float special[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, -0.5f, 2.5f, -2.5f, 0.49999997f, 8388609.0f, -8388609.0f,
                             1e-30f, -1e-30f, 1e-42f, 1e30f, -1e30f, 3e38f, -3e38f, inf, -inf, nan, 100.0f, -100.0f, 1e-9f};
    constexpr int n = static_cast<int>(std::size(special));
    Evaluator e;
    for (int i = 0; i < kMaxBlock; ++i) {
        e.inputs[uz(i)] = i < 96 ? special[i % n] : 0.0371f * static_cast<float>(i - 110);
        e.inputs[static_cast<size_t>(kMaxBlock) + uz(i)] = special[(i / n + i) % n];
        e.inputs[static_cast<size_t>(2 * kMaxBlock) + uz(i)] = special[(i / 7 + 3) % n];
    }
    int bad = 0;
    auto check = [&](Program p) {
        for (int length : {1, 3, 4, 7, 16, 31, 128}) {
            AdaaState a, b;
            std::vector<float> block(128, 0.0f), scalar(128, 0.0f);
            execute(p, e.ctx(), length, block.data(), EvalMode::Block, MathKind::Sqn, &a);
            execute(p, e.ctx(), length, scalar.data(), EvalMode::PerSample, MathKind::Sqn, &b);
            for (size_t i = 0; i < block.size(); ++i)
                bad += std::isnan(block[i]) ? !std::isnan(scalar[i]) : std::memcmp(&block[i], &scalar[i], sizeof(float)) != 0;
        }
    };
    for (int o = 0; o <= static_cast<int>(Op::ClampAdaa); ++o)
        for (bool inPlace : {false, true}) {
            Program p;
            p.inputIds = {0, 1, 2};
            p.numTemps = 2;
            p.numAdaa = static_cast<Op>(o) >= Op::TanhAdaa ? 1 : 0;
            p.code = {{Op::Copy, 3, 0, 0, 0}, {static_cast<Op>(o), static_cast<uint8_t>(inPlace ? 3 : 4), 3, 1, 2}};
            p.result = static_cast<uint8_t>(inPlace ? 3 : 4);
            check(p);
        }
    CHECK(bad == 0);
}

PatchDef shaperPatch(const std::string& shaper, int os, bool adaa, float drive = 1.0f) {
    PatchDef def;
    def.name = "os-test";
    def.slots = {{Role::Pitch, "0"}, {Role::Osc, "0.9 * sin(tau * ph) + 0.4 * (2 * ph - 1)", 0}, {Role::Shaper, shaper}};
    def.slots[2].oversample = os;
    def.slots[2].adaa = adaa;
    def.knobs[0] = drive;
    return def;
}

std::vector<float> renderOs(const PatchDef& def, EvalMode mode, int blockSize) {
    Synth s;
    s.prepare(48000.0);
    s.setPatch(compilePatch(def).patch);
    s.setEvalMode(mode);
    std::vector<float> out, l(static_cast<size_t>(blockSize)), r(static_cast<size_t>(blockSize));
    s.noteOn(52, 0.9f);
    s.noteOn(76, 0.8f);
    for (int b = 0; b < 12000 / blockSize; ++b) {
        s.process(l.data(), r.data(), blockSize);
        out.insert(out.end(), l.begin(), l.end());
    }
    return out;
}

void testOversampledSlot() {
    for (int os : {1, 2, 4, 8})
        for (bool adaa : {false, true}) {
            const PatchDef fixed = shaperPatch("tanh(k1 * s2 * 4) / tanh(k1) + clamp(s2, -0.3, 0.3)", os, adaa, 2.0f);
            const auto a = renderOs(fixed, EvalMode::Block, 128);
            CHECK(a == renderOs(fixed, EvalMode::PerSample, 128));  // executors bit-identical
            CHECK(a == renderOs(fixed, EvalMode::Block, 128));      // deterministic
            double energy = 0;
            bool finite = true;
            for (float x : a) {
                energy += static_cast<double>(x) * x;
                finite = finite && std::isfinite(x);
            }
            CHECK(finite && energy > 1.0);
        }

    // No allocation while rendering oversampled voices (including a patch swap path via setPatch before).
    {
        PatchDef def = shaperPatch("tanh(k1 * s2) + clamp(s2, -0.5, 0.5)", 8, true, 5.0f);
        Synth s;
        s.prepare(48000.0);
        s.setPatch(compilePatch(def).patch);
        std::vector<float> l(128), r(128);
        s.noteOn(48, 1.0f);
        gAllocations = 0;
        gCountAllocations = true;
        for (int i = 0; i < 100; ++i) {
            if (i == 50) s.noteOn(60, 1.0f);
            s.process(l.data(), r.data(), 128);
        }
        gCountAllocations = false;
        CHECK(gAllocations.load() == 0);
    }

    // Extreme drive stays finite and within the limiter.
    for (int os : {1, 4, 8}) {
        const auto out = renderOs(shaperPatch("tanh(k1 * s2) * 1e30", os, true, 1e30f), EvalMode::Block, 128);
        bool ok = true;
        for (float x : out) ok = ok && std::isfinite(x) && std::fabs(x) <= 1.0f;
        CHECK(ok);
    }

    // `sr` inside an oversampled slot is the rate after oversampling (spec decision 9): a gain of sr/48000 scales the output by the factor.
    double peak[4] = {};
    int idx = 0;
    for (int os : {1, 2, 4, 8}) {
        const auto out = renderOs(shaperPatch("0.05 * s2 * sr / 48000", os, true), EvalMode::Block, 128);
        for (size_t i = 6000; i < out.size(); ++i) peak[idx] = std::max(peak[idx], static_cast<double>(std::fabs(out[i])));
        ++idx;
    }
    CHECK(std::fabs(peak[1] / peak[0] - 2.0) < 0.05 && std::fabs(peak[2] / peak[0] - 4.0) < 0.1 &&
          std::fabs(peak[3] / peak[0] - 8.0) < 0.2);

    // Patch rules: oversampling is 1, 2, 4 or 8 and only for Shaper slots.
    CHECK(compilePatch(shaperPatch("s2", 3, true)).patch == nullptr);
    PatchDef osc = shaperPatch("s2", 1, true);
    osc.slots[1].oversample = 2;
    CHECK(compilePatch(osc).patch == nullptr);

    // Voice history resets at note start: the same note twice gives the same sound.
    Synth s;
    s.prepare(48000.0);
    s.setPatch(compilePatch(shaperPatch("tanh(8 * s2)", 4, true)).patch);
    std::vector<float> l(128), r(128), first, second;
    for (int round = 0; round < 2; ++round) {
        s.noteOn(60, 1.0f);
        std::vector<float>& dst = round == 0 ? first : second;
        for (int b = 0; b < 4; ++b) {
            s.process(l.data(), r.data(), 128);
            dst.insert(dst.end(), l.begin(), l.end());
        }
        s.allNotesOff();
        for (int b = 0; b < 400; ++b) s.process(l.data(), r.data(), 128);  // let it ring out (no Amp: 2 ms fade)
        s.setPatch(compilePatch(shaperPatch("tanh(8 * s2)", 4, true)).patch);  // fresh DC filter state as well
    }
    CHECK(first == second);
}


// The same note events at the same sample positions must give bit-identical output for any
// sequence of process() sizes (realtime vs. offline bounce, varying host buffers).
struct Ev { int pos; int note; float vel; };  // vel > 0: note on, vel == 0: note off

std::vector<float> renderEvents(const PatchDef& def, EvalMode mode, MathKind math, const std::vector<Ev>& events,
                                int total, const std::vector<int>& sizes) {
    Synth s;
    s.prepare(48000.0);
    s.setPatch(compilePatch(def).patch);
    s.setEvalMode(mode);
    s.setMath(math);
    s.setPolyphony(6);  // small, so that voice stealing happens
    std::vector<float> out, l(kMaxBlock * 8), r(kMaxBlock * 8);
    size_t next = 0, si = 0;
    int pos = 0;
    while (pos < total) {
        while (next < events.size() && events[next].pos == pos) {
            if (events[next].vel > 0.0f) s.noteOn(events[next].note, events[next].vel);
            else s.noteOff(events[next].note);
            ++next;
        }
        int n = std::min({sizes[si++ % sizes.size()], total - pos, static_cast<int>(l.size())});
        if (next < events.size()) n = std::min(n, events[next].pos - pos);
        s.process(l.data(), r.data(), n);
        for (int i = 0; i < n; ++i) {
            out.push_back(l[uz(i)]);
            out.push_back(r[uz(i)]);
        }
        pos += n;
    }
    return out;
}

// Fuzz finding: many voices of a huge signal summed to infinity in the mixer, and the DC filter then gave
// different output depending on where process() calls split the block.
bool bitEqual(const std::vector<float>& a, const std::vector<float>& b);

void testHugeSignalBlockSplit() {
    PatchDef def;
    def.slots = {{Role::Osc, "3.0e38", -1}};
    def.unison = 4;
    auto render = [&](int block) {
        Synth s;
        s.prepare(44100.0);
        s.setPatch(compilePatch(def).patch);
        s.noteOn(56, 1.0f);
        std::vector<float> out(3000), r(3000);
        for (int pos = 0; pos < 3000; pos += block) {
            if (pos == 1923) s.noteOn(60, 0.6f);
            s.process(out.data() + pos, r.data() + pos, std::min(block, 3000 - pos));
        }
        return out;
    };
    const std::vector<float> a = render(128), b = render(1), c = render(37);
    bool finite = true;
    for (float v : a) finite = finite && v - v == 0.0f;
    CHECK(finite && bitEqual(a, b) && bitEqual(a, c));
}

void testBlockSizeIndependence() {
    // Overlaps, releases, voice stealing (polyphony 6), repeated notes, long tail so voices end.
    std::vector<Ev> events;
    const int notes[] = {36, 43, 48, 55, 60, 64, 67, 72, 40, 52, 59, 71};
    for (int i = 0; i < 12; ++i) events.push_back({i * 1237 + (i % 3) * 5, notes[i], 0.5f + 0.04f * static_cast<float>(i)});
    for (int i = 0; i < 8; ++i) events.push_back({9000 + i * 2111, notes[i], 0.0f});
    events.push_back({30000, 40, 0.0f});
    events.push_back({30000, 52, 0.0f});
    events.push_back({30001, 59, 0.0f});
    events.push_back({31000, 36, 0.9f});
    events.push_back({31300, 36, 0.0f});
    std::stable_sort(events.begin(), events.end(), [](const Ev& a, const Ev& b) { return a.pos < b.pos; });
    const int total = 100000;

    std::vector<PatchDef> patches = referencePatches();
    patches.push_back(shaperPatch("tanh(k1 * s2 * 4) / tanh(k1) + clamp(s2, -0.3, 0.3)", 4, true, 2.0f));
    patches.push_back(shaperPatch("tanh(k1 * s2 * 4) / tanh(k1)", 1, true, 2.0f));
    // Pseudo-random sizes from an own generator.
    std::vector<int> random;
    uint32_t state = 12345;
    for (int i = 0; i < 400; ++i) {
        state = state * 1664525u + 1013904223u;
        random.push_back(1 + static_cast<int>((state >> 8) % 700));
    }
    const std::vector<std::vector<int>> configs = {{1}, {7}, {32}, {33}, {129}, {500}, {2048}, random};
    for (const PatchDef& def : patches)
        for (EvalMode mode : {EvalMode::Block, EvalMode::PerSample})
            for (MathKind math : {MathKind::Sqn, MathKind::Std}) {
                const auto base = renderEvents(def, mode, math, events, total, {128});
                if (mode == EvalMode::Block && math == MathKind::Sqn) {
                    double energy = 0;
                    for (float x : base) energy += static_cast<double>(x) * x;
                    CHECK(energy > 1.0);
                }
                if (mode == EvalMode::PerSample && math == MathKind::Sqn)  // executors equal
                    CHECK(base == renderEvents(def, EvalMode::Block, math, events, total, {128}));
                for (const auto& cfg : configs) {
                    const auto got = renderEvents(def, mode, math, events, total, cfg);
                    const bool same = got == base;
                    if (!same) {
                        size_t i = 0;
                        while (i < base.size() && got[i] == base[i]) ++i;
                        std::printf("  block-size dependence: patch %s, size %d, first difference at sample %zu\n", def.name.c_str(),
                                    cfg[0], i / 2);
                    }
                    CHECK(same);
                }
            }
}

void testAliasing() {
    // The measurement of the task: a 5 kHz sine through tanh(27 x)/tanh(27), strongest alias up to 20 kHz.
    const double off1 = alias::measure(5000.0, 27.0f, 1, false).upTo20k;
    const double on1 = alias::measure(5000.0, 27.0f, 1, true).upTo20k;
    const double off4 = alias::measure(5000.0, 27.0f, 4, false).upTo20k;
    const double on4 = alias::measure(5000.0, 27.0f, 4, true).upTo20k;
    const double on8 = alias::measure(5000.0, 27.0f, 8, true).upTo20k;
    CHECK(on1 < off1 - 5.0);   // ADAA alone helps
    CHECK(off4 < off1 - 15.0); // oversampling helps
    CHECK(on4 < off4 - 10.0);  // both together are best
    CHECK(on8 < -60.0);        // the PLAN target
    CHECK(alias::measure(1013.0, 27.0f, 4, true).upTo20k < -60.0);
}

// ---------------------------------------------------------------- function library (spec), inputs

// Evaluates "name(k1[, k2[, k3]])" with the knobs set to the given values, in all four executor/math
// combinations. Block and per-sample must agree bit for bit. Returns the block/own-math result.
float callFn(Evaluator& e, const char* name, int arity, float a, float b = 0.0f, float c = 0.0f) {
    e.set(kInKnob0, a);
    e.set(kInKnob0 + 1, b);
    e.set(kInKnob0 + 2, c);
    std::string src = std::string(name) + "(k1";
    if (arity > 1) src += ", k2";
    if (arity > 2) src += ", k3";
    src += ")";
    const float blk = e.eval(src, EvalMode::Block, MathKind::Sqn);
    const float per = e.eval(src, EvalMode::PerSample, MathKind::Sqn);
    CHECK(std::memcmp(&blk, &per, sizeof blk) == 0);
    const float blkStd = e.eval(src, EvalMode::Block, MathKind::Std);
    const float perStd = e.eval(src, EvalMode::PerSample, MathKind::Std);
    CHECK(std::memcmp(&blkStd, &perStd, sizeof blk) == 0);
    CHECK(std::isfinite(blk));
    return blk;
}

// The same call with literal arguments: constant folding (own math) must equal the runtime result bit for bit.
void checkFolding(Evaluator& e, const char* name, int arity, float a, float b = 0.0f, float c = 0.0f) {
    char buf[200];
    auto lit = [](float v, char* out) { std::snprintf(out, 40, "%s%.9g", std::signbit(v) ? "-" : "", std::fabs(v)); };
    char la[40], lb[40], lc[40];
    lit(a, la);
    lit(b, lb);
    lit(c, lc);
    if (arity == 1) std::snprintf(buf, sizeof buf, "%s(%s)", name, la);
    else if (arity == 2) std::snprintf(buf, sizeof buf, "%s(%s, %s)", name, la, lb);
    else std::snprintf(buf, sizeof buf, "%s(%s, %s, %s)", name, la, lb, lc);
    const float folded = e.eval(buf, EvalMode::Block, MathKind::Sqn);
    const float runtime = callFn(e, name, arity, a, b, c);
    CHECK(std::memcmp(&folded, &runtime, sizeof folded) == 0);
}

struct FnSpec {
    const char* name;
    int arity;
};
const FnSpec kNewFunctions[] = {
    {"sign", 1}, {"ceil", 1}, {"round", 1}, {"frac", 1}, {"exp2", 1}, {"log2", 1}, {"sin1", 1}, {"cos1", 1},
    {"tan", 1}, {"arcsin", 1}, {"arccos", 1}, {"arctan", 1}, {"tri", 1}, {"saw", 1}, {"sqr", 2},
    {"wrapdist", 2}, {"smoothstep", 3}, {"gauss", 2}, {"mtof", 1}, {"ftom", 1}, {"db", 1},
};

// Exactly kMaxBlock sweep values: typical, edges, tiny, huge.
std::vector<float> sweepValues() {
    std::vector<float> v = {0.0f, -0.0f, 0.25f, -0.25f, 0.5f, -0.5f, 0.75f, -0.75f, 1.0f, -1.0f, 1.5f, -1.5f, 2.0f,
                            -2.0f, 3.7f, -3.7f, 10.1f, -10.1f, 100.3f, -100.3f, 1e-10f, -1e-10f, 1e5f, -1e5f,
                            1e20f, -1e20f, 2.9e38f, -2.9e38f, 0.49999997f, 0.9999999f, 69.0f, 60.5f, 440.0f, 1e-30f,
                            1e-38f, 0.1f, 0.3333333f, 8388608.0f, 16777216.0f, -8388607.5f, 127.0f, -126.0f};
    uint32_t state = 777;
    while (static_cast<int>(v.size()) < kMaxBlock) {
        state = state * 1664525u + 1013904223u;
        v.push_back((static_cast<float>(state >> 8) / 8388608.0f - 1.0f) * 6.0f);
    }
    return v;
}

// Golden table: FNV-1a over the bit patterns of the block executor result with the own math. The values are
// platform independent by design: CI on macOS arm64 and Linux x86 must both match.
uint64_t sweepHash(const char* name, int arity) {
    const std::vector<float> v = sweepValues();
    Evaluator e;
    for (int i = 0; i < kMaxBlock; ++i) {
        e.inputs[static_cast<size_t>(kInKnob0) * kMaxBlock + uz(i)] = v[uz(i)];
        e.inputs[static_cast<size_t>(kInKnob0 + 1) * kMaxBlock + uz(i)] = v[uz((i * 7 + 3) % kMaxBlock)];
        e.inputs[static_cast<size_t>(kInKnob0 + 2) * kMaxBlock + uz(i)] = v[uz((i * 11 + 5) % kMaxBlock)];
    }
    std::string src = std::string(name) + "(k1";
    if (arity > 1) src += ", k2";
    if (arity > 2) src += ", k3";
    src += ")";
    CompileResult r = compileFormula(src);
    CHECK(r.ok);
    float blk[kMaxBlock], per[kMaxBlock];
    execute(r.program, e.ctx(), kMaxBlock, blk, EvalMode::Block, MathKind::Sqn);
    execute(r.program, e.ctx(), kMaxBlock, per, EvalMode::PerSample, MathKind::Sqn);
    CHECK(std::memcmp(blk, per, sizeof blk) == 0);
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < kMaxBlock; ++i) {
        CHECK(std::isfinite(blk[i]));
        uint32_t bits;
        std::memcpy(&bits, &blk[i], 4);
        for (int k = 0; k < 4; ++k) h = (h ^ ((bits >> (8 * k)) & 0xff)) * 1099511628211ull;
    }
    return h;
}

const struct { const char* name; uint64_t hash; } kGolden[] = {
     {"sign", 0xcad1744c589fded3ull},
    {"ceil", 0xf0a6834eee27de62ull},
    {"round", 0xe90026215892974eull},
    {"frac", 0xc66d223d905855e6ull},
    {"exp2", 0x6be4b261e343ed9cull},
    {"log2", 0xdfcda89877aa59d7ull},
    {"sin1", 0xf2b643095e3e9a65ull},
    {"cos1", 0xae71bc42387c2633ull},
    {"tan", 0x87d1607a809e80c0ull},
    {"arcsin", 0xf0b0344b9622914dull},
    {"arccos", 0x35fc5e542f17541aull},
    {"arctan", 0x277d0dee1a2b7923ull},
    {"tri", 0x98f216a5e5220a18ull},
    {"saw", 0x1c6a34ecb1036d67ull},
    {"sqr", 0x8e60dd83bf436383ull},
    {"wrapdist", 0x8b94762d171b4bb9ull},
    {"smoothstep", 0x9cad96865d18404full},
    {"gauss", 0x73e0ce908ee7e687ull},
    {"mtof", 0x67ef76378ca842f4ull},
    {"ftom", 0x1712a73311fe37caull},
    {"db", 0x70bb935ce8ead4b8ull},
};

void testFunctionLibrary() {
    Evaluator e;
    auto f1 = [&](const char* n, float a) { return callFn(e, n, 1, a); };
    auto f2 = [&](const char* n, float a, float b) { return callFn(e, n, 2, a, b); };
    auto f3 = [&](const char* n, float a, float b, float c) { return callFn(e, n, 3, a, b, c); };

    // sign, ceil, round, frac
    CHECK(f1("sign", 3.0f) == 1.0f && f1("sign", -0.1f) == -1.0f && f1("sign", 0.0f) == 0.0f && f1("sign", -0.0f) == 0.0f);
    CHECK(f1("ceil", 1.2f) == 2.0f && f1("ceil", -1.2f) == -1.0f && f1("ceil", 3.0f) == 3.0f && f1("ceil", 1e30f) == 1e30f);
    CHECK(f1("round", 0.5f) == 1.0f && f1("round", -0.5f) == -1.0f);        // halves go away from zero
    CHECK(f1("round", 1.5f) == 2.0f && f1("round", 2.5f) == 3.0f && f1("round", -2.5f) == -3.0f);
    CHECK(f1("round", 0.49999997f) == 0.0f && f1("round", 0.4f) == 0.0f && f1("round", -0.6f) == -1.0f);
    CHECK(f1("round", 8388608.0f) == 8388608.0f && f1("round", 3e38f) == 3e38f && f1("round", 0.0f) == 0.0f);
    CHECK(near(f1("frac", 1.25f), 0.25f) && near(f1("frac", -0.25f), 0.75f) && f1("frac", 5.0f) == 0.0f);
    CHECK(f1("frac", 1e20f) == 0.0f);
    CHECK(f1("frac", -1e-10f) <= 1.0f && f1("frac", -1e-10f) >= 0.0f);

    // exp2, log2: same safety rules as exp and log
    CHECK(near(f1("exp2", 3.0f), 8.0f, 1e-5f) && near(f1("exp2", -1.0f), 0.5f) && near(f1("exp2", 0.0f), 1.0f));
    CHECK(std::isfinite(f1("exp2", 1000.0f)) && f1("exp2", -1000.0f) >= 0.0f && std::isfinite(f1("exp2", 3e38f)));
    CHECK(near(f1("log2", 8.0f), 3.0f, 1e-5f) && near(f1("log2", 1.0f), 0.0f));
    CHECK(near(f1("log2", 0.0f), -99.6578f, 1e-2f) && near(f1("log2", -5.0f), -99.6578f, 1e-2f));  // floor 1e-30
    CHECK(std::isfinite(f1("log2", 1e-38f)) && std::isfinite(f1("log2", 3e38f)));

    // sin1, cos1: one turn is one period
    CHECK(f1("sin1", 0.0f) == 0.0f && f1("sin1", 0.5f) == 0.0f && f1("sin1", 1.0f) == 0.0f && f1("sin1", -0.5f) == 0.0f);
    CHECK(near(f1("sin1", 0.25f), 1.0f, 1e-6f) && near(f1("sin1", 0.75f), -1.0f, 1e-6f) && near(f1("sin1", -0.25f), -1.0f, 1e-6f));
    CHECK(near(f1("cos1", 0.0f), 1.0f, 1e-6f) && f1("cos1", 0.25f) == 0.0f && near(f1("cos1", 0.5f), -1.0f, 1e-6f));
    CHECK(near(f1("sin1", 1000.125f), static_cast<float>(std::sin(6.28318530718 * 0.125)), 1e-6f));
    CHECK(f1("sin1", 1e20f) == 0.0f && std::isfinite(f1("cos1", 3e38f)) && std::isfinite(f1("sin1", -3e38f)));

    // tan, arcsin, arccos, arctan
    CHECK(near(f1("tan", 0.0f), 0.0f) && near(f1("tan", 0.7853982f), 1.0f, 1e-5f) && near(f1("tan", -0.7853982f), -1.0f, 1e-5f));
    CHECK(std::isfinite(f1("tan", 1.5707964f)) && std::isfinite(f1("tan", 1e5f)));  // cos near 0: division rule
    CHECK(near(f1("arcsin", 0.5f), 0.5235988f, 1e-6f) && near(f1("arcsin", -1.0f), -1.5707964f, 1e-6f) && f1("arcsin", 0.0f) == 0.0f);
    CHECK(near(f1("arcsin", 1.0000001f), 1.5707964f, 1e-6f) && near(f1("arcsin", 2.0f), 1.5707964f, 1e-6f));  // clamped, no NaN
    CHECK(near(f1("arcsin", -1e30f), -1.5707964f, 1e-6f));
    CHECK(near(f1("arccos", 0.5f), 1.0471976f, 1e-6f) && near(f1("arccos", 1.0f), 0.0f, 1e-6f) && near(f1("arccos", -1.0f), 3.1415927f, 1e-6f));
    CHECK(near(f1("arccos", 0.0f), 1.5707964f, 1e-6f) && near(f1("arccos", 7.0f), 0.0f, 1e-6f) && near(f1("arccos", -7.0f), 3.1415927f, 1e-6f));
    CHECK(near(f1("arctan", 1.0f), 0.7853982f, 1e-6f) && near(f1("arctan", -1.0f), -0.7853982f, 1e-6f) && f1("arctan", 0.0f) == 0.0f);
    CHECK(near(f1("arctan", 1e30f), 1.5707964f, 1e-6f) && near(f1("arctan", -3e38f), -1.5707964f, 1e-6f) && near(f1("arctan", 0.3f), 0.2914568f, 1e-6f));

    // tri, saw, sqr (naive shapes, input in turns)
    CHECK(f1("tri", 0.0f) == 0.0f && f1("tri", 0.25f) == 1.0f && f1("tri", 0.5f) == 0.0f && f1("tri", 0.75f) == -1.0f);
    CHECK(f1("tri", 1.0f) == 0.0f && f1("tri", -0.25f) == -1.0f && near(f1("tri", 0.125f), 0.5f) && near(f1("tri", 7.125f), 0.5f));
    CHECK(f1("tri", 1e20f) >= -1.0f && f1("tri", 1e20f) <= 1.0f);
    CHECK(f1("saw", 0.0f) == 0.0f && f1("saw", 0.25f) == 0.5f && f1("saw", 0.5f) == -1.0f && near(f1("saw", 0.75f), -0.5f) && near(f1("saw", 1.25f), 0.5f));
    CHECK(near(f1("saw", -0.25f), -0.5f) && f1("saw", 3.0f) == 0.0f && std::fabs(f1("saw", 1e20f)) <= 1.0f && near(f1("saw", 0.49999f), 1.0f, 1e-3f));
    CHECK(f2("sqr", 0.0f, 0.5f) == 1.0f && f2("sqr", 0.25f, 0.5f) == 1.0f && f2("sqr", 0.5f, 0.5f) == -1.0f && f2("sqr", 0.75f, 0.5f) == -1.0f);
    CHECK(f2("sqr", 0.2f, 0.1f) == -1.0f && f2("sqr", 0.05f, 0.1f) == 1.0f && f2("sqr", 1.25f, 0.5f) == 1.0f && f2("sqr", -0.25f, 0.5f) == -1.0f);
    CHECK(f2("sqr", 0.3f, 0.0f) == -1.0f && f2("sqr", 0.3f, 1.0f) == 1.0f);       // width limited to [0, 1]
    CHECK(f2("sqr", 0.3f, -4.0f) == -1.0f && f2("sqr", 0.99f, 9.0f) == 1.0f);

    // wrapdist: wrapped distance from -0.5 to 0.5
    CHECK(near(f2("wrapdist", 0.9f, 0.1f), -0.2f) && near(f2("wrapdist", 0.1f, 0.9f), 0.2f) && f2("wrapdist", 0.3f, 0.3f) == 0.0f);
    CHECK(f2("wrapdist", 0.5f, 0.0f) == -0.5f && f2("wrapdist", -0.5f, 0.0f) == 0.5f && near(f2("wrapdist", 5.3f, 0.2f), 0.1f, 1e-5f));
    CHECK(near(f2("wrapdist", 3.0f, 3.25f), -0.25f));

    // smoothstep, gauss
    CHECK(f3("smoothstep", 0.0f, 1.0f, 0.5f) == 0.5f && f3("smoothstep", 0.0f, 1.0f, -3.0f) == 0.0f && f3("smoothstep", 0.0f, 1.0f, 3.0f) == 1.0f);
    CHECK(near(f3("smoothstep", 2.0f, 4.0f, 2.5f), 0.15625f) && near(f3("smoothstep", 4.0f, 2.0f, 2.5f), 0.84375f));
    CHECK(f3("smoothstep", 1.0f, 1.0f, 0.9f) == 0.0f && f3("smoothstep", 1.0f, 1.0f, 1.1f) == 1.0f && f3("smoothstep", 1.0f, 1.0f, 1.0f) == 0.0f);
    CHECK(std::isfinite(f3("smoothstep", -3e38f, 3e38f, 1e30f)));
    CHECK(f2("gauss", 0.0f, 1.0f) == 1.0f && near(f2("gauss", 1.0f, 1.0f), 0.6065307f, 1e-6f) && near(f2("gauss", 2.0f, 2.0f), 0.6065307f, 1e-6f));
    CHECK(f2("gauss", 0.0f, 0.0f) == 1.0f && f2("gauss", 1.0f, 0.0f) < 1e-30f && f2("gauss", -1.0f, 1.0f) == f2("gauss", 1.0f, 1.0f));
    CHECK(f2("gauss", 1e30f, 1.0f) >= 0.0f && std::isfinite(f2("gauss", 3e38f, 1e-30f)));

    // mtof, ftom, db
    CHECK(near(f1("mtof", 69.0f), 440.0f, 1e-3f) && near(f1("mtof", 57.0f), 220.0f, 1e-3f) && near(f1("mtof", 60.0f), 261.62558f, 1e-2f));
    CHECK(near(f1("mtof", 0.0f), 8.175799f, 1e-4f) && near(f1("mtof", 127.0f), 12543.854f, 1.0f) && near(f1("mtof", 69.5f), 452.89298f, 1e-2f));
    CHECK(std::isfinite(f1("mtof", 1e30f)) && std::isfinite(f1("mtof", -1e30f)) && f1("mtof", -1e30f) >= 0.0f && std::isfinite(f1("mtof", 3e38f)));
    CHECK(near(f1("ftom", 440.0f), 69.0f, 1e-4f) && near(f1("ftom", 880.0f), 81.0f, 1e-4f) && near(f1("ftom", 261.62558f), 60.0f, 1e-3f));
    CHECK(std::isfinite(f1("ftom", 0.0f)) && std::isfinite(f1("ftom", -5.0f)) && std::isfinite(f1("ftom", 1e-38f)) && std::isfinite(f1("ftom", 3e38f)));
    CHECK(near(f1("db", 0.0f), 1.0f, 1e-6f) && near(f1("db", -6.0206f), 0.5f, 1e-5f) && near(f1("db", 20.0f), 10.0f, 1e-4f) && near(f1("db", -20.0f), 0.1f, 1e-6f));
    CHECK(std::isfinite(f1("db", 1e30f)) && std::isfinite(f1("db", -1e30f)) && f1("db", -1e30f) >= 0.0f && std::isfinite(f1("db", 3e38f)));

    // Constant folding equals the runtime result bit for bit, for the sweep (and the golden hashes are stable).
    const std::vector<float> v = sweepValues();
    for (const FnSpec& fn : kNewFunctions)
        for (int i = 0; i < kMaxBlock; i += 3)
            checkFolding(e, fn.name, fn.arity, v[uz(i)], v[uz((i * 7 + 3) % kMaxBlock)], v[uz((i * 11 + 5) % kMaxBlock)]);

    // Accuracy against double precision.
    double maxAtan = 0, maxAsin = 0, maxAcos = 0, maxSin1 = 0, maxCos1 = 0, maxTri = 0;
    for (int i = -100000; i <= 100000; ++i) {
        const float a = static_cast<float>(i) * 0.0001f;  // -10..10
        maxAtan = std::max(maxAtan, std::fabs(math::atan(a * 3.0f) - std::atan(static_cast<double>(a * 3.0f))));
        const float u = static_cast<float>(i) * 0.00001f;  // -1..1
        maxAsin = std::max(maxAsin, std::fabs(math::asin(u) - std::asin(static_cast<double>(u))));
        maxAcos = std::max(maxAcos, std::fabs(math::acos(u) - std::acos(static_cast<double>(u))));
        const float t = static_cast<float>(i) * 0.0001f;
        maxSin1 = std::max(maxSin1, std::fabs(Ops<SqnMath>::sin1(t) - std::sin(6.283185307179586 * static_cast<double>(t))));
        maxCos1 = std::max(maxCos1, std::fabs(Ops<SqnMath>::cos1(t) - std::cos(6.283185307179586 * static_cast<double>(t))));
        maxTri = std::max(maxTri, std::fabs(math::tri(t) - 2.0 / 3.14159265358979323846 * std::asin(std::sin(6.283185307179586 * static_cast<double>(t)))));
    }
    std::printf("  own math max error: atan %.2e, asin %.2e, acos %.2e, sin1 %.2e, cos1 %.2e, tri vs asin(sin) %.2e\n", maxAtan,
                maxAsin, maxAcos, maxSin1, maxCos1, maxTri);
    CHECK(maxAtan < 1e-6 && maxAsin < 1e-6 && maxAcos < 1e-6 && maxSin1 < 5e-6 && maxCos1 < 5e-6);
    CHECK(maxTri < 1e-5);  // PLAN: tri follows arcsin(sin) (float input error of the test sweep included)

    // Golden values: bit-exact hashes.
    for (const auto& g : kGolden) {
        int arity = 1;
        for (const FnSpec& fn : kNewFunctions)
            if (std::string(fn.name) == g.name) arity = fn.arity;
        const uint64_t h = sweepHash(g.name, arity);
        if (h != g.hash) std::printf("  golden mismatch %s: %016llx\n", g.name, static_cast<unsigned long long>(h));
        CHECK(h == g.hash);
    }
    CHECK(std::size(kGolden) == std::size(kNewFunctions));
    for (const FnSpec& fn : kNewFunctions) CHECK(compileFormula(std::string(fn.name) + "()").errors[0].code == "SQN-P016");  // arity
    CHECK(errorCode("sin1(1, 2)") == "SQN-P016" && errorCode("sqr(1)") == "SQN-P016" && errorCode("smoothstep(1, 2)") == "SQN-P016");
    CHECK(errorCode("ramp(0.5)") == "SQN-P015");  // removed from the language (SPEC 1.0.1)
    CHECK(errorCode("sign") == "SQN-P017" && errorCode("mtof") == "SQN-P017");  // function names need brackets

    // Constants phi and e.
    CHECK(near(e.eval("phi"), 1.6180340f, 1e-7f) && near(e.eval("e"), 2.7182817f, 1e-7f) && near(e.eval("exp(1) - e"), 0.0f, 1e-5f));
    CHECK(near(e.eval("phi * phi - phi - 1"), 0.0f, 1e-6f));
}

void testTimeInputsAndX() {
    // beat_frac and bar are allowed in every role; x only in Shaper slots.
    for (Role role : {Role::Osc, Role::Pitch, Role::Amp, Role::Filter, Role::Shaper, Role::Gate}) {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1}, {role, role == Role::Osc ? "beat_frac + bar" : "beat_frac + bar", -1}};
        CHECK(compilePatch(p).patch != nullptr);
    }
    for (Role role : {Role::Osc, Role::Pitch, Role::Amp, Role::Filter, Role::Gate}) {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)"}, {role, "x"}};
        auto c = compilePatch(p);
        CHECK(!c.patch && !c.errors.empty() && c.errors[0].slot == 1 && c.errors[0].diag.code == "SQN-P025");
    }
    CompileOptions noX;
    noX.allowX = false;
    CHECK(compileFormula("x", noX).errors[0].code == "SQN-P025");

    // x is the signal that enters the Shaper (nearest Osc or Shaper slot below): a Shaper with `x` is a pass-through.
    for (int os : {1, 2, 4}) {
        PatchDef a, b;
        a.slots = {{Role::Pitch, "0"}, {Role::Osc, "sin1(ph)", 0}, {Role::Pitch, "0"}, {Role::Shaper, "x", -1, os}};
        b.slots = {{Role::Pitch, "0"}, {Role::Osc, "sin1(ph)", 0}, {Role::Pitch, "0"}, {Role::Shaper, "s2", -1, os}};
        auto ca = compilePatch(a), cb = compilePatch(b);
        CHECK(ca.patch && cb.patch);
        auto render = [](std::unique_ptr<Patch> patch) {
            Synth s;
            s.prepare(48000.0);
            s.setPatch(std::move(patch));
            s.noteOn(60, 1.0f);
            std::vector<float> l(500), r(500);
            s.process(l.data(), r.data(), 500);
            return l;
        };
        const auto oa = render(std::move(ca.patch)), ob = render(std::move(cb.patch));
        CHECK(oa == ob);
        double energy = 0;
        for (float v : oa) energy += static_cast<double>(v) * v;
        CHECK(energy > 1.0);
    }
    // Two shapers in a row: the second reads the first one.
    {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)"}, {Role::Shaper, "x * 0.5"}, {Role::Shaper, "x + 0.25"}};
        auto c = compilePatch(p);
        CHECK(c.patch && c.patch->slots[2].program.reads(kInSlot0 + 1) && !c.patch->slots[2].program.reads(kInSlot0));
    }
    // No audio slot below: x is 0.
    {
        PatchDef p;
        p.slots = {{Role::Pitch, "0"}, {Role::Shaper, "x + 0.5"}, {Role::Osc, "sin1(ph)"}};
        CHECK(compilePatch(p).patch != nullptr);
    }

    // beat_frac and bar from the internal beat counter (120 BPM): ranges and agreement with `beat`.
    // The formula is 0 where everything is right, so any violation is audible as a click.
    for (double perBar : {4.0, 3.0, 7.0}) {
        for (EvalMode mode : {EvalMode::Block, EvalMode::PerSample}) {
            const std::string len = std::to_string(perBar);
            PatchDef bad, good;
            bad.slots = {{Role::Osc, "1 - (beat_frac >= 0) * (beat_frac < 1) * (bar >= 0) * (bar < " + len + ")"}};
            good.slots = {{Role::Osc, "(beat_frac >= 0) * (beat_frac < 1) * (bar >= 0) * (bar < " + len + ")"}};
            PatchDef diff;
            diff.slots = {{Role::Osc, "abs(beat_frac - frac(beat)) + abs(bar - mod(beat, " + len + "))"}};
            double energy[3] = {};
            int idx = 0;
            for (const PatchDef* def : {&bad, &good, &diff}) {
                Synth s;
                s.prepare(48000.0);
                s.setBeatsPerBar(perBar);
                s.setEvalMode(mode);
                auto c = compilePatch(*def);
                CHECK(c.patch != nullptr);
                if (!c.patch) break;
                s.setPatch(std::move(c.patch));
                s.noteOn(60, 1.0f);
                std::vector<float> l(256), r(256);
                for (int blk = 0; blk < 800; ++blk) {  // 4.3 s: 8.5 beats, wraps the bar in 3/4 twice
                    s.process(l.data(), r.data(), 256);
                    for (float v : l) energy[idx] = std::max(energy[idx], static_cast<double>(std::fabs(v)));
                }
                ++idx;
            }
            CHECK(energy[0] == 0.0);   // always in range
            CHECK(energy[1] > 0.1);    // the control formula is audible
            CHECK(energy[2] < 1e-4);   // beat_frac = frac(beat), bar = mod(beat, beats per bar)
        }
    }
}

void testFunctionPatchBlockInvariance() {
    PatchDef p;
    p.name = "functions";
    p.slots = {{Role::Pitch, "round(3 * tri(beat_frac)) + 0.1 * sin1(bar * 0.25)"},
               {Role::Amp, "smoothstep(0, 0.01, t) * db(-3 * frac(bar)) * (gate + (1 - gate) * exp2(-t_off * 20))"},
               {Role::Osc, "0.6 * saw(ph) + 0.3 * sqr(ph, 0.3 + 0.2 * beat_frac) + 0.1 * cos1(ph * 2)", 0},
               {Role::Shaper, "tanh(2 * x) + 0.1 * tri(x * 3) + 0.05 * arcsin(x * 0.9) + 0.05 * arctan(x)", -1, 2, true},
               {Role::Filter, "30 + 12 * gauss(wrapdist(beat_frac, 0.5), 0.2) + ftom(mtof(note)) - note"},
               {Role::Gate, "sign(1 - wrapdist(beat_frac, 0) * wrapdist(beat_frac, 0))"}};
    auto c = compilePatch(p);
    CHECK(c.patch != nullptr);
    if (!c.patch) {
        for (auto& er : c.errors) std::printf("  slot %d: %s\n", er.slot, er.diag.message.c_str());
        return;
    }
    std::vector<Ev> events = {{0, 48, 0.8f}, {0, 55, 0.6f}, {4000, 60, 0.9f}, {9000, 48, 0.0f}, {9500, 55, 0.0f}, {20000, 60, 0.0f}};
    const int total = 40000;
    const std::vector<int> sizes[] = {{1}, {32}, {129}, {500}, {2048}};
    for (EvalMode mode : {EvalMode::Block, EvalMode::PerSample}) {
        const auto base = renderEvents(p, mode, MathKind::Sqn, events, total, {128});
        double energy = 0;
        for (float v : base) energy += static_cast<double>(v) * v;
        CHECK(energy > 0.1);
        for (const auto& cfg : sizes) CHECK(renderEvents(p, mode, MathKind::Sqn, events, total, cfg) == base);
    }
    CHECK(renderEvents(p, EvalMode::Block, MathKind::Sqn, events, total, {128}) ==
          renderEvents(p, EvalMode::PerSample, MathKind::Sqn, events, total, {128}));
    // No allocation while rendering with the new functions.
    Synth s;
    s.prepare(48000.0);
    s.setPatch(compilePatch(p).patch);
    s.noteOn(60, 1.0f);
    std::vector<float> l(128), r(128);
    s.process(l.data(), r.data(), 128);
    gAllocations = 0;
    gCountAllocations = true;
    for (int i = 0; i < 100; ++i) s.process(l.data(), r.data(), 128);
    gCountAllocations = false;
    CHECK(gAllocations == 0);
}

// ---------------------------------------------------------------- operators with state (integ, delay, smooth, hold)

// Runs a formula over `total` samples in chunks, with persistent operator state and delay rings.
// `in(i)` fills k1..k3 for sample i. dt is the slot's time step.
struct StatefulRun {
    std::vector<float> out;
    std::vector<OpState> ops = std::vector<OpState>(kMaxStateful);
    std::vector<std::vector<float>> rings;
};

StatefulRun runStateful(const std::string& src, EvalMode mode, int total, int chunk,
                        const std::function<void(int, float*)>& in, double dt = 1.0 / 48000.0, uint32_t ringCap = 2048, float maxSec = 0.1f) {
    StatefulRun run;
    CompileResult r = compileFormula(src);
    CHECK(r.ok);
    if (!r.ok) return run;
    run.rings.assign(kMaxStateful, std::vector<float>(ringCap, 0.0f));
    for (size_t k = 0; k < r.program.stateful.size(); ++k)
        if (r.program.stateful[k] == Op::Delay) {
            run.ops[k].cap = ringCap;
            run.ops[k].maxSec = maxSec;
            run.ops[k].ring = run.rings[k].data();
        }
    Evaluator e;
    float blk[kMaxBlock];
    for (int pos = 0; pos < total; pos += chunk) {
        const int n = std::min(chunk, total - pos);
        for (int i = 0; i < n; ++i) {
            float k[3] = {0, 0, 0};
            if (in) in(pos + i, k);
            for (int j = 0; j < 3; ++j) e.inputs[static_cast<size_t>(kInKnob0 + j) * kMaxBlock + uz(i)] = k[j];
        }
        ExecContext c = e.ctx();
        c.dt = dt;
        execute(r.program, c, n, blk, mode, MathKind::Sqn, nullptr, run.ops.data());
        run.out.insert(run.out.end(), blk, blk + n);
    }
    return run;
}

bool bitEqual(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

const struct { const char* name; const char* formula; uint64_t hash; } kStatefulGolden[] = {
    {"integ", "integ(k1)", 0x97a4a4759ce59db6ull},
    {"delay", "delay(k1, abs(k2) * 0.0001)", 0x36a8a254d9a74b44ull},
    {"smooth", "smooth(k1, abs(k2) * 0.0001)", 0x4048f3615170f4ddull},
    {"hold", "hold(k1, k2)", 0xaf27beb34f0fbe1eull},
};

uint64_t statefulHash(const char* formula) {
    const std::vector<float> v = sweepValues();
    auto in = [&](int i, float* k) {
        k[0] = v[uz(i % kMaxBlock)];
        k[1] = v[uz((i * 7 + 3) % kMaxBlock)];
    };
    const auto blk = runStateful(formula, EvalMode::Block, 512, 128, in);
    const auto per = runStateful(formula, EvalMode::PerSample, 512, 128, in);
    const auto one = runStateful(formula, EvalMode::Block, 512, 1, in);
    const auto odd = runStateful(formula, EvalMode::Block, 512, 37, in);
    CHECK(bitEqual(blk.out, per.out));  // both executors
    CHECK(bitEqual(blk.out, one.out) && bitEqual(blk.out, odd.out));  // chunk size independence
    uint64_t h = 1469598103934665603ull;
    for (float x : blk.out) {
        CHECK(std::isfinite(x));
        uint32_t bits;
        std::memcpy(&bits, &x, 4);
        for (int k = 0; k < 4; ++k) h = (h ^ ((bits >> (8 * k)) & 0xff)) * 1099511628211ull;
    }
    return h;
}

// Peak of the left channel in [t0, t1] seconds.
float peakIn(const std::vector<float>& l, double sr, double t0, double t1) {
    float m = 0;
    for (size_t i = static_cast<size_t>(t0 * sr); i < static_cast<size_t>(t1 * sr) && i < l.size(); ++i) m = std::max(m, std::fabs(l[i]));
    return m;
}

void testStatefulOperators() {
    const double dt = 1.0 / 48000.0;
    auto ones = [](int, float* k) { k[0] = 1.0f; };

    // ---- integ: sum of x * dt, 0 on the first sample, so integ(1) = t.
    {
        const auto r = runStateful("integ(1.0)", EvalMode::Block, 1000, 128, nullptr);
        CHECK(r.out[0] == 0.0f);
        bool ok = true;
        for (int i = 0; i < 1000; ++i) ok = ok && std::fabs(r.out[uz(i)] - static_cast<float>(i * dt)) < 1e-7f;
        CHECK(ok);
        const auto k2 = runStateful("integ(k1)", EvalMode::PerSample, 500, 7, [](int, float* k) { k[0] = 2.0f; });
        CHECK(near(k2.out[480], static_cast<float>(480 * 2 * dt), 1e-7f));
        const auto neg = runStateful("integ(-k1)", EvalMode::Block, 100, 100, ones);
        CHECK(near(neg.out[99], static_cast<float>(-99 * dt), 1e-7f));
    }
    // Clamp at +-10 000, in the state (the output stays there with DC input; reversing works at once).
    {
        const auto up = runStateful("integ(k1)", EvalMode::Block, 6, 128, [](int, float* k) { k[0] = 1e5f; }, 1.0);
        CHECK(up.out[0] == 0.0f && up.out[1] == 10000.0f && up.out[5] == 10000.0f);
        const auto down = runStateful("integ(k1)", EvalMode::Block, 6, 128, [](int, float* k) { k[0] = -1e5f; }, 1.0);
        CHECK(down.out[1] == -10000.0f && down.out[5] == -10000.0f);
        // 60 s of DC 1000 at 48 kHz saturates at exactly 10 000 and comes back down without a "wound-up" delay.
        const int n = 48000 * 60;
        const auto sat = runStateful("integ(k1)", EvalMode::Block, n, 128,
                                     [&](int i, float* k) { k[0] = i < n - 48000 ? 1000.0f : -1000.0f; });
        CHECK(sat.out[n / 2] == 10000.0f);
        CHECK(sat.out[n - 1] < 9100.0f && sat.out[n - 1] > 8900.0f);  // one second down at 1000/s from 10 000
        const auto huge = runStateful("integ(k1)", EvalMode::Block, 10, 10, [](int, float* k) { k[0] = 3e38f; }, 1.0);
        CHECK(huge.out[9] == 10000.0f);
    }
    // Precision: 10 minutes of a tiny DC at 48 kHz against the exact double result (state is double).
    {
        const int n = 48000 * 600;
        Evaluator e;
        CompileResult r = compileFormula("integ(k1)");
        OpState st[kMaxStateful];
        const float dc = 0.0000013f;
        e.set(kInKnob0, dc);
        float blk[kMaxBlock] = {};
        ExecContext c = e.ctx();
        c.dt = dt;
        for (int pos = 0; pos < n; pos += kMaxBlock) execute(r.program, c, std::min(kMaxBlock, n - pos), blk, EvalMode::Block, MathKind::Sqn, nullptr, st);
        const double exact = static_cast<double>(dc) * dt * static_cast<double>(n - 1);  // value before the last sample
        std::printf("  integ 10 min: %.12g, exact %.12g, rel. error %.2e\n", static_cast<double>(blk[(n - 1) % kMaxBlock]), exact,
                    std::fabs(blk[(n - 1) % kMaxBlock] - exact) / exact);
        CHECK(std::fabs(blk[(n - 1) % kMaxBlock] - exact) / exact < 1e-6);  // limited by the float output only
        CHECK(std::fabs(st[0].v - exact - static_cast<double>(dc) * dt) / exact < 1e-9);  // the double state itself
    }

    // ---- delay: x from sek seconds ago, linear interpolation, 0 before enough samples exist.
    {
        auto ramp = [](int i, float* k) { k[0] = static_cast<float>(i); };
        auto d10 = runStateful("delay(k1, 10 * 0.00002083333333)", EvalMode::Block, 100, 128, ramp);  // 10 samples
        CHECK(d10.out[9] == 0.0f && near(d10.out[10], 0.0f, 1e-3f) && near(d10.out[50], 40.0f, 1e-3f) && near(d10.out[99], 89.0f, 1e-3f));
        auto d25 = runStateful("delay(k1, k2)", EvalMode::PerSample, 100, 13, [](int i, float* k) { k[0] = static_cast<float>(i); k[1] = 2.5f * 0.000020833333f; });
        CHECK(near(d25.out[50], 47.5f, 1e-3f));  // fractional delay interpolates
        auto d0 = runStateful("delay(k1, k2)", EvalMode::Block, 50, 50, [](int i, float* k) { k[0] = static_cast<float>(i) + 1; k[1] = 0.0f; });
        CHECK(d0.out[7] == 8.0f);  // sek = 0: x itself
        auto dneg = runStateful("delay(k1, k2)", EvalMode::Block, 50, 50, [](int i, float* k) { k[0] = static_cast<float>(i) + 1; k[1] = -3.0f; });
        CHECK(dneg.out[7] == 8.0f);  // negative = 0
        // Longer than the maximum (here the ring: 2048 samples, 2046 usable): limited, never a crash or NaN.
        auto dbig = runStateful("delay(k1, k2)", EvalMode::Block, 4000, 128, [](int i, float* k) { k[0] = static_cast<float>(i); k[1] = 1e30f; });
        CHECK(near(dbig.out[3000], 3000.0f - 2046.0f, 1e-2f) && dbig.out[1000] == 0.0f);
        auto dhuge = runStateful("delay(k1, k2)", EvalMode::Block, 10, 10, [](int i, float* k) { k[0] = static_cast<float>(i); k[1] = 3e38f; });
        CHECK(dhuge.out[9] == 0.0f);
        // Same meaning in seconds at every rate: 5 ms = 240 / 480 / 960 samples at 48 / 96 / 192 kHz.
        for (double sr : {44100.0, 48000.0, 96000.0, 192000.0}) {
            auto d = runStateful("delay(k1, 0.005)", EvalMode::Block, 3000, 128, ramp, 1.0 / sr, 30000);
            CHECK(near(d.out[2500], static_cast<float>(2500.0 - 0.005 * sr), 2e-2f));
            // The maximum is 0.1 s at audio rate and 1 s at control rate, whatever the rate (ring is large enough).
            auto m = runStateful("delay(k1, 5.0)", EvalMode::Block, 20000, 128, ramp, 1.0 / sr, 30000, 0.1f);
            CHECK(near(m.out[19999], static_cast<float>(19999.0 - 0.1 * sr), 2e-2f * static_cast<float>(sr / 48000.0)));
        }
        auto ctrl = runStateful("delay(k1, 5.0)", EvalMode::Block, 4000, 128, ramp, 32.0 / 48000.0, 2048, 1.0f);
        CHECK(near(ctrl.out[3999], 3999.0f - 1500.0f, 1e-2f));  // 1 s at 1500 ticks per second
    }

    // ---- smooth: one-pole, sek = time constant.
    {
        auto step = [](int i, float* k) { k[0] = i == 0 ? 0.0f : 1.0f; };
        const auto s = runStateful("smooth(k1, 0.01)", EvalMode::Block, 600, 128, step);
        CHECK(s.out[0] == 0.0f);
        CHECK(near(s.out[480], 1.0f - std::exp(-1.0f) + 0.0f, 3e-3f));  // after one time constant: 63 %
        CHECK(near(s.out[599], 1.0f - std::exp(-599.0f / 480.0f), 3e-3f));
        const auto s96 = runStateful("smooth(k1, 0.01)", EvalMode::Block, 1200, 128, step, 1.0 / 96000.0);
        CHECK(near(s96.out[960], s.out[480], 3e-3f));  // rate independent
        const auto first = runStateful("smooth(k1, 0.01)", EvalMode::Block, 10, 10, ones);
        CHECK(first.out[0] == 1.0f && first.out[9] == 1.0f);  // starts at the first input, no glide up from 0
        const auto pass = runStateful("smooth(k1, k2)", EvalMode::Block, 20, 20, [](int i, float* k) { k[0] = static_cast<float>(i); k[1] = 0.0f; });
        CHECK(pass.out[7] == 7.0f && pass.out[19] == 19.0f);  // sek 0 = pass through
        const auto slow = runStateful("smooth(k1, 1e30)", EvalMode::Block, 200, 128, step);
        CHECK(slow.out[199] >= 0.0f && slow.out[199] < 1e-6f && std::isfinite(slow.out[199]));  // tiny coefficient does not vanish into 0 * x
        const auto slowish = runStateful("smooth(k1, 100)", EvalMode::Block, 48000, 128, step);
        CHECK(near(slowish.out[47999], 1.0f - std::exp(-0.01f), 1e-4f));
        const auto neg = runStateful("smooth(k1, -5)", EvalMode::Block, 10, 10, step);
        CHECK(neg.out[5] == 1.0f);
    }

    // ---- hold: sample on the rising edge of trig (through 0.5).
    {
        auto f = [](int i, float* k) {
            k[0] = static_cast<float>(i) + 1;
            k[1] = (i >= 5 && i < 10) || (i >= 20 && i < 22) || i == 30 ? 1.0f : 0.0f;
        };
        const auto h = runStateful("hold(k1, k2)", EvalMode::Block, 40, 128, f);
        CHECK(h.out[0] == 0.0f && h.out[4] == 0.0f);
        CHECK(h.out[5] == 6.0f && h.out[9] == 6.0f && h.out[15] == 6.0f);  // held while trig stays high or falls
        CHECK(h.out[20] == 21.0f && h.out[25] == 21.0f && h.out[30] == 31.0f && h.out[39] == 31.0f);
        const auto first = runStateful("hold(k1, k2)", EvalMode::Block, 5, 5, [](int i, float* k) { k[0] = static_cast<float>(i) + 7; k[1] = 1.0f; });
        CHECK(first.out[0] == 7.0f && first.out[4] == 7.0f);  // high on the first sample counts as an edge
        const auto thr = runStateful("hold(k1, k2)", EvalMode::Block, 4, 4, [](int i, float* k) { k[0] = static_cast<float>(i) + 1; k[1] = i == 2 ? 0.49f : (i == 3 ? 0.5f : 0.0f); });
        CHECK(thr.out[2] == 0.0f && thr.out[3] == 4.0f);
    }

    // ---- both executors, any chunk size, golden hashes (bit-identical on every platform).
    for (const auto& g : kStatefulGolden) {
        const uint64_t h = statefulHash(g.formula);
        if (h != g.hash) std::printf("  golden stateful %s: 0x%016llxull\n", g.name, static_cast<unsigned long long>(h));
        CHECK(h == g.hash);
    }

    // ---- never constant-folded; both select branches advance.
    for (const char* f : {"integ(2.0)", "delay(1.0, 0.5)", "smooth(1.0, 0.5)", "hold(1.0, 1.0)", "integ(1.0) + 1.0 * 0.0"}) {
        const CompileResult r = compileFormula(f);
        CHECK(r.ok && r.program.stateful.size() == 1 && !r.program.code.empty());
    }
    CHECK(compileFormula("smooth(integ(1.0), 0.1) + hold(t, gate)").program.stateful.size() == 3);
    {
        // select(c, 0, integ(1)): c = 1 for the first half, then 0. After the switch integ shows the time since the
        // note start although it was not selected before: its state advanced in the unused branch.
        auto sw = [](int i, float* k) { k[0] = i < 100 ? 1.0f : 0.0f; };
        const auto r = runStateful("select(k1, 5.0, integ(1.0))", EvalMode::Block, 200, 128, sw);
        const auto per = runStateful("select(k1, 5.0, integ(1.0))", EvalMode::PerSample, 200, 33, sw);
        CHECK(r.out[50] == 5.0f && near(r.out[100], static_cast<float>(100 * dt), 1e-7f) && near(r.out[150], static_cast<float>(150 * dt), 1e-7f));
        CHECK(bitEqual(r.out, per.out));
    }

    // ---- limit of 16 per slot (SQN-P026) and delay memory per patch (SQN-P032).
    {
        std::string f16 = "integ(k1)", f17;
        for (int i = 1; i < 16; ++i) f16 += " + integ(k1 + " + std::to_string(i) + ".0)";
        f17 = f16 + " + hold(k1, k2)";
        CHECK(errorCode(f16) == "ok" && errorCode(f17) == "SQN-P026");
        CHECK(errorCode("smooth(integ(k1), 0.1)") == "ok");
        std::string nested = "k1";
        for (int i = 0; i < 17; ++i) nested = "smooth(" + nested + ", 0.01)";
        CHECK(errorCode(nested) == "SQN-P026");
        CHECK(errorCode("integ()") == "SQN-P016" && errorCode("delay(k1)") == "SQN-P016" && errorCode("hold(k1, k2, k3)") == "SQN-P016" && errorCode("smooth") == "SQN-P017");

        // Delay memory is counted at the highest supported sample rate (192 kHz), so it never depends on the host rate:
        // 0.1 s = 19202 floats per Osc delay (13 fit in 262144), 76802 per 4x Shaper delay (3 fit), 153602 per 8x (1 fits).
        auto delays = [](int n, int os, int ctrlSlots = 0) {
            std::string f = "sin1(ph)", g = "x";
            for (int i = 0; i < n; ++i) (os == 0 ? f : g) += " + 0.01 * delay(" + std::string(os == 0 ? "k1" : "x") + ", 0.01)";
            PatchDef p;
            p.slots = {{Role::Osc, f, -1}};
            if (os) p.slots.push_back({Role::Shaper, g, -1, os, false});
            for (int i = 0; i < ctrlSlots; ++i) p.slots.push_back({Role::Amp, "0.5 + 0.01 * delay(k1, 1.0)", -1});
            return compilePatch(p);
        };
        CHECK(delays(13, 0).patch != nullptr && delays(14, 0).errors[0].diag.code == "SQN-P032");
        CHECK(delays(3, 4).patch != nullptr && delays(4, 4).errors[0].diag.code == "SQN-P032");
        CHECK(delays(1, 8).patch != nullptr && delays(2, 8).errors[0].diag.code == "SQN-P032");
        CHECK(delays(1, 2).patch != nullptr && delays(6, 2).patch != nullptr && delays(7, 2).patch == nullptr);  // 38402 per 2x delay
        PatchDef cp;  // 8 control-rate slots x 16 delays of 1 s (1602 floats each) fit
        for (int s = 0; s < 8; ++s) {
            std::string f = "0.5";
            for (int i = 0; i < 16; ++i) f += " + 0.01 * delay(k1, 1.0)";
            cp.slots.push_back({s == 0 ? Role::Osc : Role::Pitch, s == 0 ? "sin1(ph)" : f, -1});
        }
        CHECK(compilePatch(cp).patch != nullptr);
        const auto p13 = delays(13, 0);
        std::printf("  delay memory: 13 audio-rate delays = %u floats per voice = %.2f MiB per voice, %.1f MiB for %d voices\n",
                    p13.patch->delayStride, p13.patch->delayStride * 4.0 / 1048576.0,
                    p13.patch->delayStride * 4.0 * kStateVoices / 1048576.0, kStateVoices);
    }
}

// An envelope built from integ in a control-rate, an audio-rate and an oversampled slot must have the same size
// at every sample rate: the time step of each rate is right.
void testStatefulRates() {
    for (double sr : {44100.0, 48000.0, 96000.0, 192000.0}) {
        for (int variant = 0; variant < 4; ++variant) {
            PatchDef p;
            if (variant == 0) p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Amp, "clamp(integ(2.0), 0, 1)", -1}};
            else if (variant == 1) p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, "x * clamp(integ(2.0), 0, 1)", -1, 1, false}};
            else if (variant == 2) p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, "x * clamp(integ(2.0), 0, 1)", -1, 4, false}};
            else p.slots = {{Role::Osc, "sin1(ph) * clamp(integ(2.0), 0, 1)", -1}};
            Synth s;
            s.prepare(sr);
            s.setPatch(compilePatch(p).patch);
            s.noteOn(69, 1.0f);
            std::vector<float> l(static_cast<size_t>(sr * 0.5)), r(l.size());
            for (size_t off = 0; off < l.size(); off += 100) s.process(l.data() + off, r.data() + off, static_cast<int>(std::min<size_t>(100, l.size() - off)));
            const float a = peakIn(l, sr, 0.19, 0.21), b = peakIn(l, sr, 0.39, 0.41);
            const float ratio = b / a;  // integ(2): 0.4 -> 0.8
            if (std::fabs(ratio - 2.0f) > 0.08f) std::printf("  rates: sr %.0f variant %d ratio %.3f\n", sr, variant, ratio);
            CHECK(a > 0.05f && std::fabs(ratio - 2.0f) < 0.08f);
        }
    }
}

// A new note starts every integrator at 0, also when it steals a voice (polyphony 1); the stolen voice keeps its own state.
void testStatefulVoices() {
    // sin1(integ(freq)) is the same as sin1(freq * t) when the state starts at 0 with the note.
    PatchDef withState, reference;
    withState.slots = {{Role::Osc, "0.4 * sin1(integ(freq)) + 0.0 * ph", -1}};
    reference.slots = {{Role::Osc, "0.4 * sin1(freq * t) + 0.0 * ph", -1}};
    const std::vector<Ev> events = {{0, 57, 0.8f}, {3000, 64, 0.8f}, {7100, 57, 0.0f}, {7300, 60, 0.7f}, {12000, 60, 0.0f}, {12000, 64, 0.0f}};
    for (int poly : {1, 8}) {
        auto render = [&](const PatchDef& def) {
            Synth s;
            s.prepare(48000.0);
            s.setPatch(compilePatch(def).patch);
            s.setPolyphony(poly);
            std::vector<float> out, l(128), r(128);
            size_t next = 0;
            for (int pos = 0; pos < 16000;) {
                while (next < events.size() && events[next].pos == pos) {
                    if (events[next].vel > 0) s.noteOn(events[next].note, events[next].vel);
                    else s.noteOff(events[next].note);
                    ++next;
                }
                int n = std::min(128, 16000 - pos);
                if (next < events.size()) n = std::min(n, events[next].pos - pos);
                s.process(l.data(), r.data(), n);
                out.insert(out.end(), l.begin(), l.begin() + n);
                pos += n;
            }
            return out;
        };
        const auto a = render(withState), b = render(reference);
        double maxDiff = 0, energy = 0;
        for (size_t i = 0; i < a.size(); ++i) {
            maxDiff = std::max(maxDiff, static_cast<double>(std::fabs(a[i] - b[i])));
            energy += static_cast<double>(a[i]) * a[i];
        }
        std::printf("  stateful voices (polyphony %d): max difference to freq*t %.2e\n", poly, maxDiff);
        CHECK(energy > 10.0 && maxDiff < 3e-3);
    }
}

// delay(x, 0.01) is 10 ms at every host rate, in an Osc slot and in a 4x oversampled Shaper slot, and the same patch
// compiles once for all rates.
void testStatefulDelayTime() {
    PatchDef osc, shaper, ref, refShaper;
    osc.slots = {{Role::Osc, "0.5 * delay(sin1(ph), 0.01)", -1}};
    shaper.slots = {{Role::Osc, "0.5 * sin1(ph)", -1}, {Role::Shaper, "delay(x, 0.01)", -1, 4, false}};
    ref.slots = {{Role::Osc, "0.5 * sin1(ph - 4.4)", -1}};  // note 69 = 440 Hz: 10 ms = 4.4 turns
    // The oversampling filters have their own small phase delay, so the Shaper is compared with a Shaper that has no delay.
    refShaper.slots = {{Role::Osc, "0.5 * sin1(ph - 4.4)", -1}, {Role::Shaper, "x", -1, 4, false}};
    for (const PatchDef* def : {&osc, &shaper}) {
        std::shared_ptr<Patch> shared(compilePatch(*def).patch.release());
        CHECK(shared != nullptr);
        for (double sr : {44100.0, 48000.0, 96000.0, 192000.0}) {
            auto render = [&](const PatchDef& d) {
                Synth s;
                s.prepare(sr);
                s.setPatch(compilePatch(d).patch);
                s.noteOn(69, 1.0f);
                std::vector<float> l(static_cast<size_t>(sr * 0.06)), r(l.size());
                for (size_t off = 0; off < l.size(); off += 100) s.process(l.data() + off, r.data() + off, static_cast<int>(std::min<size_t>(100, l.size() - off)));
                return l;
            };
            const auto a = render(*def), b = render(def == &osc ? ref : refShaper);
            double maxDiff = 0;
            for (size_t i = static_cast<size_t>(0.03 * sr); i < a.size(); ++i) maxDiff = std::max(maxDiff, static_cast<double>(std::fabs(a[i] - b[i])));
            if (maxDiff > 6e-3) std::printf("  delay time: %s sr %.0f diff %.2e\n", def == &osc ? "osc" : "shaper", sr, maxDiff);
            CHECK(maxDiff < 6e-3 && peakIn(a, sr, 0.04, 0.06) > 0.05f);
        }
    }
}

void testStatefulPatchInvariance() {
    PatchDef p;
    p.name = "stateful";
    p.slots = {{Role::Pitch, "hold(round(3 * sin1(2 * beat)), sin1(8 * beat)) + 0.3 * smooth(sin1(integ(3.0)), 0.02)"},
               {Role::Amp, "smooth(gate, 0.01 + 0.01 * vel) * exp(-0.3 * integ(1.0))"},
               {Role::Osc, "0.5 * sin1(ph + 0.2 * delay(sin1(ph), 0.003 + 0.001 * sin1(t)))", 0},
               {Role::Shaper, "tanh(2 * x + 0.3 * delay(x, 0.0005) + 0.1 * smooth(x, 0.0002) + 0.01 * integ(x))", -1, 4, true},
               {Role::Filter, "20 + 10 * smooth(sin1(t * 3), 0.1) + 0.5 * delay(sin1(t * 5), 0.01)"},
               {Role::Gate, "1 - 0.1 * hold(vel, gate)"}};
    auto c = compilePatch(p);
    CHECK(c.patch != nullptr);
    if (!c.patch) {
        for (auto& er : c.errors) std::printf("  slot %d: %s\n", er.slot, er.diag.message.c_str());
        return;
    }
    std::vector<Ev> events = {{0, 48, 0.8f}, {0, 55, 0.6f}, {4000, 60, 0.9f}, {9000, 48, 0.0f}, {9500, 55, 0.0f}, {12000, 62, 0.7f},
                              {12100, 65, 0.7f}, {12200, 67, 0.7f}, {12300, 70, 0.7f}, {12400, 72, 0.7f}, {12500, 74, 0.7f},
                              {13000, 76, 0.7f}, {20000, 60, 0.0f}};
    const int total = 40000;
    for (EvalMode mode : {EvalMode::Block, EvalMode::PerSample}) {
        const auto base = renderEvents(p, mode, MathKind::Sqn, events, total, {128});
        double energy = 0;
        for (float v : base) energy += static_cast<double>(v) * v;
        CHECK(energy > 0.1);
        for (const auto& cfg : std::vector<std::vector<int>>{{1}, {32}, {129}, {500}, {2048}, {7, 300, 1, 64}})
            CHECK(renderEvents(p, mode, MathKind::Sqn, events, total, cfg) == base);  // incl. steals at polyphony 6
    }
    CHECK(renderEvents(p, EvalMode::Block, MathKind::Sqn, events, total, {128}) ==
          renderEvents(p, EvalMode::PerSample, MathKind::Sqn, events, total, {128}));

    // No allocation while rendering, including note starts and steals (polyphony 4).
    Synth s;
    s.prepare(48000.0);
    s.setPatch(compilePatch(p).patch);
    s.setPolyphony(4);
    std::vector<float> l(128), r(128);
    s.noteOn(60, 1.0f);
    s.process(l.data(), r.data(), 128);
    gAllocations = 0;
    gCountAllocations = true;
    for (int i = 0; i < 100; ++i) {
        if (i % 10 == 0) s.noteOn(50 + i % 30, 0.8f);
        if (i % 25 == 24) s.allNotesOff();
        s.process(l.data(), r.data(), 128);
    }
    gCountAllocations = false;
    CHECK(gAllocations == 0);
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
    std::printf("function library, time inputs, x\n");
    testFunctionLibrary();
    testTimeInputsAndX();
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
    std::printf("oversampling filters, ADAA\n");
    testOversamplingFilters();
    testAdaa();
    testAdaaExecutors();
    testRepeatedValues();
    testSimdAgainstScalar();
    testOversampledSlot();
    testAliasing();
    std::printf("block-size independence\n");
    testBlockSizeIndependence();
    testHugeSignalBlockSplit();
    testFunctionPatchBlockInvariance();
    std::printf("operators with state\n");
    testStatefulOperators();
    testStatefulRates();
    testStatefulVoices();
    testStatefulDelayTime();
    testStatefulPatchInvariance();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
