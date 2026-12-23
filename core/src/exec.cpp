#include "sqn/exec.h"

#include <cstring>

#include "sqn/ops.h"
#include "sqn/random_ops.h"
#include "sqn/waves.h"
#include "sqn/index.h"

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
    for (int k = 0; k < p.numTemps; ++k) src[ft + k] = ctx.scratch + k * kMaxBlock;

    int ai = 0;  // index of the next ADAA instruction
    int si = 0;  // index of the next stateful instruction
    const double dt = ctx.dt;
    const float a4 = ctx.a4;
    for (const Instr& in : p.code) {
        float* d = ctx.scratch + (in.dst - ft) * kMaxBlock;
        const float* a = src[in.a];
        const float* b = src[in.b];
        const float* c = src[in.c];
        switch (in.op) {
            case Op::Copy: for (int i = 0; i < n; ++i) d[i] = a[i]; break;
            case Op::Neg: for (int i = 0; i < n; ++i) d[i] = O::neg(a[i]); break;
            case Op::Add: for (int i = 0; i < n; ++i) d[i] = O::add(a[i], b[i]); break;
            case Op::Sub: for (int i = 0; i < n; ++i) d[i] = O::sub(a[i], b[i]); break;
            case Op::Mul: for (int i = 0; i < n; ++i) d[i] = O::mul(a[i], b[i]); break;
            case Op::Div: for (int i = 0; i < n; ++i) d[i] = O::div(a[i], b[i]); break;
            case Op::Pow: for (int i = 0; i < n; ++i) d[i] = O::pow(a[i], b[i]); break;
            case Op::Mod: for (int i = 0; i < n; ++i) d[i] = O::mod(a[i], b[i]); break;
            case Op::Lt: for (int i = 0; i < n; ++i) d[i] = O::lt(a[i], b[i]); break;
            case Op::Le: for (int i = 0; i < n; ++i) d[i] = O::le(a[i], b[i]); break;
            case Op::Gt: for (int i = 0; i < n; ++i) d[i] = O::gt(a[i], b[i]); break;
            case Op::Ge: for (int i = 0; i < n; ++i) d[i] = O::ge(a[i], b[i]); break;
            case Op::Eq: for (int i = 0; i < n; ++i) d[i] = O::eq(a[i], b[i]); break;
            case Op::Ne: for (int i = 0; i < n; ++i) d[i] = O::ne(a[i], b[i]); break;
            case Op::Min: for (int i = 0; i < n; ++i) d[i] = O::min(a[i], b[i]); break;
            case Op::Max: for (int i = 0; i < n; ++i) d[i] = O::max(a[i], b[i]); break;
            case Op::Clamp: for (int i = 0; i < n; ++i) d[i] = O::clamp(a[i], b[i], c[i]); break;
            case Op::Select: for (int i = 0; i < n; ++i) d[i] = O::select(a[i], b[i], c[i]); break;
            case Op::Sin: for (int i = 0; i < n; ++i) d[i] = O::sin(a[i]); break;
            case Op::Cos: for (int i = 0; i < n; ++i) d[i] = O::cos(a[i]); break;
            case Op::Tanh: for (int i = 0; i < n; ++i) d[i] = O::tanh(a[i]); break;
            case Op::Exp: for (int i = 0; i < n; ++i) d[i] = O::exp(a[i]); break;
            case Op::Log: for (int i = 0; i < n; ++i) d[i] = O::log(a[i]); break;
            case Op::Sqrt: for (int i = 0; i < n; ++i) d[i] = O::sqrt(a[i]); break;
            case Op::Abs: for (int i = 0; i < n; ++i) d[i] = O::abs(a[i]); break;
            case Op::Floor: for (int i = 0; i < n; ++i) d[i] = O::floor(a[i]); break;
            case Op::Sign: for (int i = 0; i < n; ++i) d[i] = O::sign(a[i]); break;
            case Op::Ceil: for (int i = 0; i < n; ++i) d[i] = O::ceil(a[i]); break;
            case Op::Round: for (int i = 0; i < n; ++i) d[i] = O::round(a[i]); break;
            case Op::Frac: for (int i = 0; i < n; ++i) d[i] = O::frac(a[i]); break;
            case Op::Exp2: for (int i = 0; i < n; ++i) d[i] = O::exp2(a[i]); break;
            case Op::Log2: for (int i = 0; i < n; ++i) d[i] = O::log2(a[i]); break;
            case Op::Sin1: for (int i = 0; i < n; ++i) d[i] = O::sin1(a[i]); break;
            case Op::Cos1: for (int i = 0; i < n; ++i) d[i] = O::cos1(a[i]); break;
            case Op::Tan: for (int i = 0; i < n; ++i) d[i] = O::tan(a[i]); break;
            case Op::Arcsin: for (int i = 0; i < n; ++i) d[i] = O::arcsin(a[i]); break;
            case Op::Arccos: for (int i = 0; i < n; ++i) d[i] = O::arccos(a[i]); break;
            case Op::Arctan: for (int i = 0; i < n; ++i) d[i] = O::arctan(a[i]); break;
            case Op::Tri: for (int i = 0; i < n; ++i) d[i] = O::tri(a[i]); break;
            case Op::Saw: for (int i = 0; i < n; ++i) d[i] = O::saw(a[i]); break;
            case Op::Mtof: for (int i = 0; i < n; ++i) d[i] = O::mtof(a[i], a4); break;
            case Op::Ftom: for (int i = 0; i < n; ++i) d[i] = O::ftom(a[i], a4); break;
            case Op::Db: for (int i = 0; i < n; ++i) d[i] = O::db(a[i]); break;
            case Op::Sqr: for (int i = 0; i < n; ++i) d[i] = O::sqr(a[i], b[i]); break;
            case Op::Wrapdist: for (int i = 0; i < n; ++i) d[i] = O::wrapdist(a[i], b[i]); break;
            case Op::Gauss: for (int i = 0; i < n; ++i) d[i] = O::gauss(a[i], b[i]); break;
            case Op::Smoothstep: for (int i = 0; i < n; ++i) d[i] = O::smoothstep(a[i], b[i], c[i]); break;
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
                // Two passes: all ln(cosh) values first, then the combination. Neither has a loop-carried
                // dependency (index 0 holds the history), so both vectorize. Same arithmetic per sample as
                // math::tanhAdaa.
                float xs[kMaxBlock + 1];
                double fs[kMaxBlock + 1];
                xs[0] = math::adaaLimit(adaa->x[ai]);
                fs[0] = adaa->f[ai];
                for (int i = 0; i < n; ++i) xs[i + 1] = math::adaaLimit(a[i]);  // read first: d may share a's buffer
                for (int i = 0; i < n; ++i) fs[i + 1] = math::logCoshD(xs[i + 1]);
                for (int i = 0; i < n; ++i) d[i] = math::tanhAdaaOut(xs[i + 1], xs[i], fs[i + 1], fs[i]);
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
    std::memcpy(out, src[p.result], sizeof(float) * static_cast<size_t>(n));
}

template <class M>
void runPerSample(const Program& p, const ExecContext& ctx, int n, float* out, AdaaState* adaa, OpState* ops) {
    using O = Ops<M>;
    float v[kMaxOperands + 1] = {};
    const float* in[kMaxOperands + 1];
    const int ni = p.firstConst();
    for (int i = 0; i < ni; ++i) in[i] = ctx.inputs[p.inputIds[uz(i)]];
    for (size_t j = 0; j < p.constants.size(); ++j) v[uz(ni) + j] = p.constants[j];
    const Instr* code = p.code.data();
    const size_t count = p.code.size();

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
        out[s] = v[p.result];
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
