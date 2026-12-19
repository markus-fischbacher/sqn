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
    CHECK(near(e.eval("sin(tau * phase)"), 1.0f));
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
        CHECK(e.eval("1 / 0", EvalMode::Block, m) == 0.0f);
        CHECK(e.eval("mod(3, 0)", EvalMode::Block, m) == 0.0f);
        CHECK(std::isfinite(e.eval("log(0)", EvalMode::Block, m)));
        CHECK(std::isfinite(e.eval("log(0 - 1)", EvalMode::Block, m)));
        CHECK(e.eval("sqrt(0 - 4)", EvalMode::Block, m) == 0.0f);
        CHECK(std::isfinite(e.eval("exp(1000)", EvalMode::Block, m)));
        e.set(kInKnob0, -2.0f);
        CHECK(e.eval("pow(k1, 0.5)", EvalMode::Block, m) == 0.0f);
        CHECK(near(e.eval("pow(k1, 3)", EvalMode::Block, m), -8.0f, 1e-4f));
        CHECK(near(e.eval("pow(k1, 2)", EvalMode::Block, m), 4.0f, 1e-4f));
    }

    // A patch full of dangerous formulas must still produce finite output.
    PatchDef p;
    p.name = "danger";
    p.slots = {{Role::Pitch, "1 / (t - t)"},
               {Role::Amp, "exp(1000) * log(0)"},
               {Role::Osc, "tan_missing_is_not_used + 0"}};
    CHECK(!compilePatch(p).patch);  // unknown name is rejected
    p.slots[2].formula = "pow(0 - phase, 0.5) + 1 / phase + log(phase)";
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
    const char* atoms[] = {"t", "phase", "k1", "k2", "note", "vel", "1", "0", "2.5", "pi", "0.001", "s1"};
    const char* unary[] = {"sin", "cos", "tanh", "exp", "log", "sqrt", "abs", "floor", "-"};
    const char* binary[] = {"+", "-", "*", "/", "^", "pow", "min", "max", "mod"};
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
        return "clamp(" + gen(depth + 1) + ", " + gen(depth + 1) + ", " + gen(depth + 1) + ")";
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
    const char charset[] = "tk12345678.9+-*/^(),[]{} sincoexplgqrabmdfh_$e";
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
    std::swap(bad.slots[0], bad.slots[2]);  // Osc before Pitch, Osc reads nothing illegal
    bad.slots[3].formula = "tanh(k1 * s1)";
    CHECK(compilePatch(bad).patch == nullptr);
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
    std::printf("safety\n");
    testSafety();
    std::printf("math accuracy\n");
    testMathAccuracy();
    std::printf("fuzz\n");
    testFuzz();
    std::printf("engine\n");
    testEngine();
    std::printf("patch exchange\n");
    testPatchExchange();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
