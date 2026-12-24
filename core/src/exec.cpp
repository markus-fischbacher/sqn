#include "sqn/exec.h"

#include <cstring>

#include "sqn/ops.h"
#include "sqn/random_ops.h"
#include "sqn/waves.h"
#include "sqn/index.h"

// Every element-wise instruction reads and writes index i only, and its destination block is either exactly one of its
// operand blocks (a temporary reused in place, the normal case) or does not touch it: blocks start kMaxBlock apart and
// n <= kMaxBlock. So there is no dependency between iterations. Compilers cannot see that and guard their SIMD loop with
// an overlap check, which sends the in-place case to the scalar loop (sin: about 3.5 times slower on the M3 Pro).
// The pragma states the fact. SIMD and scalar do the same IEEE operations (no FMA, no fast-math), so the bits are equal.
#if defined(__clang__)
#define SQN_NO_LOOP_DEPENDENCY _Pragma("clang loop vectorize(assume_safety)")
// The pragma also asks for vectorization; with the std:: math (benchmark comparison only) pow and tan cannot be.
#pragma clang diagnostic ignored "-Wpass-failed"
#elif defined(__GNUC__)
#define SQN_NO_LOOP_DEPENDENCY _Pragma("GCC ivdep")
#elif defined(_MSC_VER)
#define SQN_NO_LOOP_DEPENDENCY __pragma(loop(ivdep))
#else
#define SQN_NO_LOOP_DEPENDENCY
#endif
#if defined(__clang__)
#define SQN_INTERLEAVE4 _Pragma("clang loop vectorize(assume_safety) interleave_count(4)")
#else
#define SQN_INTERLEAVE4 SQN_NO_LOOP_DEPENDENCY
#endif
#define SQN_EACH(expr) SQN_NO_LOOP_DEPENDENCY for (int i = 0; i < n; ++i) d[i] = expr
// For the polynomial functions: one result hangs on a long chain of operations, so four SIMD chains side by side are
// faster. Not for the simple operators, which get nothing from it.
#define SQN_EACH_CHAIN(expr) SQN_INTERLEAVE4 for (int i = 0; i < n; ++i) d[i] = expr

namespace sqn {
namespace {

template <class M>
void runBlock(const Program& p, const ExecContext& ctx, int n, float* out, AdaaState* adaa, OpState* ops) {
    using O = Ops<M>;
    const float* src[kMaxOperands + 1];
    const int ni = p.firstConst();
    const int nc = static_cast<int>(p.constants.size());
    const int ft = p.firstTemp();
    for (int i = 0; i < ni; ++i) src[i] = ctx.inputs[p.inputIds[uz(i)]];
    for (int j = 0; j < nc; ++j) src[ni + j] = p.constBlocks.data() + j * kMaxBlock;
    const int temps = p.numTemps > p.mergedTemps ? p.numTemps : p.mergedTemps;
    for (int k = 0; k < temps; ++k) src[ft + k] = ctx.scratch + k * kMaxBlock;

    int ai = 0;  // index of the next ADAA instruction
    int si = 0;  // index of the next stateful instruction
    const double dt = ctx.dt;
    const float a4 = ctx.a4;
    for (const Instr& in : p.merged.empty() ? p.code : p.merged) {
        float* d = ctx.scratch + (in.dst - ft) * kMaxBlock;
        const float* a = src[in.a];
        const float* b = src[in.b];
        const float* c = src[in.c];
        switch (in.op) {
            case Op::Copy: SQN_EACH(a[i]); break;
            case Op::Neg: SQN_EACH(O::neg(a[i])); break;
            case Op::Add: SQN_EACH(O::add(a[i], b[i])); break;
            case Op::Sub: SQN_EACH(O::sub(a[i], b[i])); break;
            case Op::Mul: SQN_EACH(O::mul(a[i], b[i])); break;
            case Op::Div: SQN_EACH(O::div(a[i], b[i])); break;
            case Op::Pow: SQN_EACH(O::pow(a[i], b[i])); break;
            case Op::Mod: SQN_EACH(O::mod(a[i], b[i])); break;
            case Op::Lt: SQN_EACH(O::lt(a[i], b[i])); break;
            case Op::Le: SQN_EACH(O::le(a[i], b[i])); break;
            case Op::Gt: SQN_EACH(O::gt(a[i], b[i])); break;
            case Op::Ge: SQN_EACH(O::ge(a[i], b[i])); break;
            case Op::Eq: SQN_EACH(O::eq(a[i], b[i])); break;
            case Op::Ne: SQN_EACH(O::ne(a[i], b[i])); break;
            case Op::Min: SQN_EACH(O::min(a[i], b[i])); break;
            case Op::Max: SQN_EACH(O::max(a[i], b[i])); break;
            case Op::Clamp: SQN_EACH(O::clamp(a[i], b[i], c[i])); break;
            case Op::Select: SQN_EACH(O::select(a[i], b[i], c[i])); break;
            case Op::Sin: SQN_EACH_CHAIN(O::sin(a[i])); break;
            case Op::Cos: SQN_EACH_CHAIN(O::cos(a[i])); break;
            case Op::Tanh: SQN_EACH_CHAIN(O::tanh(a[i])); break;
            case Op::Exp: SQN_EACH_CHAIN(O::exp(a[i])); break;
            case Op::Log: SQN_EACH_CHAIN(O::log(a[i])); break;
            case Op::Sqrt: SQN_EACH(O::sqrt(a[i])); break;
            case Op::Abs: SQN_EACH(O::abs(a[i])); break;
            case Op::Floor: SQN_EACH(O::floor(a[i])); break;
            case Op::Sign: SQN_EACH(O::sign(a[i])); break;
            case Op::Ceil: SQN_EACH(O::ceil(a[i])); break;
            case Op::Round: SQN_EACH(O::round(a[i])); break;
            case Op::Frac: SQN_EACH(O::frac(a[i])); break;
            case Op::Exp2: SQN_EACH_CHAIN(O::exp2(a[i])); break;
            case Op::Log2: SQN_EACH_CHAIN(O::log2(a[i])); break;
            case Op::Sin1: SQN_EACH_CHAIN(O::sin1(a[i])); break;
            case Op::Cos1: SQN_EACH_CHAIN(O::cos1(a[i])); break;
            case Op::Tan: SQN_EACH(O::tan(a[i])); break;
            case Op::Arcsin: SQN_EACH_CHAIN(O::arcsin(a[i])); break;
            case Op::Arccos: SQN_EACH_CHAIN(O::arccos(a[i])); break;
            case Op::Arctan: SQN_EACH_CHAIN(O::arctan(a[i])); break;
            case Op::Tri: SQN_EACH(O::tri(a[i])); break;
            case Op::Saw: SQN_EACH(O::saw(a[i])); break;
            case Op::Mtof: SQN_EACH_CHAIN(O::mtof(a[i], a4)); break;
            case Op::Ftom: SQN_EACH_CHAIN(O::ftom(a[i], a4)); break;
            case Op::Db: SQN_EACH_CHAIN(O::db(a[i])); break;
            case Op::Sqr: SQN_EACH(O::sqr(a[i], b[i])); break;
            case Op::Wrapdist: SQN_EACH(O::wrapdist(a[i], b[i])); break;
            case Op::Gauss: SQN_EACH_CHAIN(O::gauss(a[i], b[i])); break;
            case Op::Smoothstep: SQN_EACH(O::smoothstep(a[i], b[i], c[i])); break;
            // State advances in sample order inside the loop (d may share a's buffer: read before write).
            case Op::Integ: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = O::integ(st, a[i], dt); break; }
            case Op::Delay: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = O::delay(st, a[i], b[i], dt); break; }
            case Op::Smooth: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = O::smooth(st, a[i], b[i], dt); break; }
            case Op::Hold: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = O::hold(st, a[i], b[i]); break; }
            case Op::Noise: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = rnd::noise(st, dt); break; }
            case Op::Pink: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = rnd::pink(st, dt); break; }
            case Op::Randstep: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = rnd::randstep(st, a[i], dt, p.slow); break; }
            case Op::Logistic: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = rnd::logistic(st, a[i], b[i], dt, p.slow); break; }
            case Op::Lorenz: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = rnd::lorenz(st, a[i], dt, p.slow); break; }
            case Op::Phasor: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = rnd::phasor(st, a[i], dt); break; }
            case Op::BlSaw: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = waves::blsaw(*p.waves, st, a[i], b[i], dt); break; }
            case Op::BlSqr: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = waves::blsqr(*p.waves, st, a[i], b[i], c[i], dt); break; }
            case Op::BlTri: { OpState& st = ops[si++]; for (int i = 0; i < n; ++i) d[i] = waves::bltri(*p.waves, st, a[i], b[i], dt); break; }
            case Op::TanhAdaa: {
                // Three passes over the block (index 0 holds the history), none with a loop-carried dependency. Same
                // arithmetic per sample as math::tanhAdaa.
                float xs[kMaxBlock + 1];
                double fs[kMaxBlock + 1];
                xs[0] = math::adaaLimit(adaa->x[ai]);
                fs[0] = adaa->f[ai];
                for (int i = 0; i < n; ++i) xs[i + 1] = math::adaaLimit(a[i]);  // read first: d may share a's buffer
                // ln(cosh) is one long chain of double operations: four SIMD chains side by side hide its latency.
                SQN_INTERLEAVE4 for (int i = 0; i < n; ++i) fs[i + 1] = math::logCoshD(xs[i + 1]);
                // The quotient for every sample, then the rare tiny steps (and the first sample of a note, x1 = NaN)
                // again with the midpoint rule of tanhAdaaOut: its branch would keep the whole loop scalar.
                int tiny = 0;
                SQN_NO_LOOP_DEPENDENCY for (int i = 0; i < n; ++i) {
                    const double dx = static_cast<double>(xs[i + 1]) - static_cast<double>(xs[i]);
                    const double y = (fs[i + 1] - fs[i]) / dx;
                    d[i] = static_cast<float>(y > 1.0 ? 1.0 : (y < -1.0 ? -1.0 : y));
                    tiny |= !(dx >= math::kAdaaEps || dx <= -math::kAdaaEps);
                }
                if (tiny)
                    for (int i = 0; i < n; ++i) {
                        const double dx = static_cast<double>(xs[i + 1]) - static_cast<double>(xs[i]);
                        if (!(dx >= math::kAdaaEps || dx <= -math::kAdaaEps)) d[i] = math::tanhAdaaOut(xs[i + 1], xs[i], fs[i + 1], fs[i]);
                    }
                adaa->x[ai] = xs[n];
                adaa->f[ai++] = fs[n];
                break;
            }
            case Op::ClampAdaa: {
                float prev = adaa->x[ai];
                for (int i = 0; i < n; ++i) {
                    const float x = a[i];
                    d[i] = math::clampAdaa(x, prev, b[i], c[i]);
                    prev = x;
                }
                adaa->x[ai++] = prev;
                break;
            }
        }
    }
    std::memcpy(out, src[p.merged.empty() ? p.result : p.mergedResult], sizeof(float) * static_cast<size_t>(n));
}

template <class M>
void runPerSample(const Program& p, const ExecContext& ctx, int n, float* out, AdaaState* adaa, OpState* ops) {
    using O = Ops<M>;
    float v[kMaxOperands + 1] = {};
    const float* in[kMaxOperands + 1];
    const int ni = p.firstConst();
    for (int i = 0; i < ni; ++i) in[i] = ctx.inputs[p.inputIds[uz(i)]];
    for (size_t j = 0; j < p.constants.size(); ++j) v[uz(ni) + j] = p.constants[j];
    const std::vector<Instr>& run = p.merged.empty() ? p.code : p.merged;
    const Instr* code = run.data();
    const size_t count = run.size();
    const uint8_t result = p.merged.empty() ? p.result : p.mergedResult;

    for (int s = 0; s < n; ++s) {
        for (int i = 0; i < ni; ++i) v[i] = in[i][s];
        int ai = 0, si = 0;
        for (size_t k = 0; k < count; ++k) {
            const Instr& ins = code[k];
            if (isStateful(ins.op)) {
                OpState& st = ops[si++];
                const float x = v[ins.a], y = v[ins.b];
                v[ins.dst] = isBandLimited(ins.op) ? waves::step(ins.op, *p.waves, st, x, y, v[ins.c], ctx.dt)
                             : ins.op >= Op::Noise ? rnd::step(ins.op, st, x, y, ctx.dt, p.slow)
                             : ins.op == Op::Integ ? O::integ(st, x, ctx.dt)
                             : ins.op == Op::Delay ? O::delay(st, x, y, ctx.dt)
                             : ins.op == Op::Smooth ? O::smooth(st, x, y, ctx.dt)
                                                    : O::hold(st, x, y);
            } else if (ins.op == Op::TanhAdaa || ins.op == Op::ClampAdaa) {
                const float x = v[ins.a];
                v[ins.dst] = ins.op == Op::TanhAdaa ? math::tanhAdaa(x, adaa->x[ai], adaa->f[ai])
                                                    : math::clampAdaa(x, adaa->x[ai], v[ins.b], v[ins.c]);
                adaa->x[ai++] = x;
            } else {
                v[ins.dst] = O::apply(ins.op, v[ins.a], v[ins.b], v[ins.c], ctx.a4);
            }
        }
        out[s] = v[result];
    }
}

}  // namespace

void execute(const Program& p, const ExecContext& ctx, int n, float* out, EvalMode mode, MathKind math,
             AdaaState* adaa, OpState* ops) {
    AdaaState noHistory;
    if (!adaa) adaa = &noHistory;
    OpState noState[kMaxStateful];
    if (!ops) ops = noState;
    if (mode == EvalMode::Block) {
        if (math == MathKind::Sqn)
            runBlock<SqnMath>(p, ctx, n, out, adaa, ops);
        else
            runBlock<StdMath>(p, ctx, n, out, adaa, ops);
    } else {
        if (math == MathKind::Sqn)
            runPerSample<SqnMath>(p, ctx, n, out, adaa, ops);
        else
            runPerSample<StdMath>(p, ctx, n, out, adaa, ops);
    }
}

const char* toString(EvalMode m) { return m == EvalMode::Block ? "block" : "per-sample"; }
const char* toString(MathKind m) { return m == MathKind::Sqn ? "sqn-math" : "std-math"; }

}  // namespace sqn
