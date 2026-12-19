// Scalar meaning of every opcode, shared by both executors and by constant
// folding. Because block mode and per-sample mode call the very same
// functions in the very same order, they give bit-identical results.
//
// Safety rules (the language must never produce NaN or infinity on its own):
//   x / y      -> |y| < 1e-9 becomes +-1e-9 (sign of y, exactly 0 becomes +1e-9)
//   mod(x, y)  -> x - y * floor(x / y) with the same limited y
//   log(x)     -> x limited to at least 1e-30
//   sqrt(x<0)  -> 0
//   pow(x<0, y) with a non-whole y -> pow(|x|, y); a whole y keeps the sign
//   pow(0, y)  -> 0^0 = 1; 0^y = 0 for y > 0; 0^y for y < 0 is 1 / 0^|y| by the division rule
//                 (= 1 / 1e-9 = 1e9, finite). Decided by Maxx 2026-12-19. Only an exactly-0 base.
//   exp(x)     -> input limited to [-87, 88]
//   log2(x)    -> x limited to at least 1e-30 (like log)
//   arcsin, arccos -> argument clamped to [-1, 1]; tan = sin / cos with the division rule
//   round(x)   -> halves away from zero (round(0.5) = 1, round(-0.5) = -1)
//   mtof, db   -> exponent limited so the result is always finite; ftom -> f limited to at least 1e-30
// Comparisons give 1.0 or 0.0, select(c, a, b) gives a if c >= 0.5, else b.
// The engine also replaces any non-finite slot output by 0, as a last net.
#pragma once

#include <cmath>
#include <cstdint>

#include "math.h"
#include "program.h"

namespace sqn {

// Standard library math (platform dependent in the last bits).
struct StdMath {
    static float sin(float x) { return std::sin(x); }
    static float cos(float x) { return std::cos(x); }
    static float tanh(float x) { return std::tanh(x); }
    static float exp(float x) { return std::exp(x); }
    static float exp2(float x) { return std::exp2(x); }
    static float log(float x) { return std::log(x); }
    static float log2(float x) { return std::log2(x); }
};

// Own polynomial math (bit-identical on all platforms, vectorizable).
struct SqnMath {
    static float sin(float x) { return math::sin(x); }
    static float cos(float x) { return math::cos(x); }
    static float tanh(float x) { return math::tanh(x); }
    static float exp(float x) { return math::exp(x); }
    static float exp2(float x) { return math::exp2(x); }
    static float log(float x) { return math::log(x); }
    static float log2(float x) { return math::log2(x); }
};

template <class M>
struct Ops {
    static float neg(float a) { return -a; }
    static float add(float a, float b) { return a + b; }
    static float sub(float a, float b) { return a - b; }
    static float mul(float a, float b) { return a * b; }
    // The limited denominator for / and mod.
    static float safeDen(float b) { return std::fabs(b) < 1e-9f ? (b < 0.0f ? -1e-9f : 1e-9f) : b; }
    static float div(float a, float b) {
        const float q = a / safeDen(b);
        // x / 1e-9 can overflow for huge x: limit to a large finite value.
        return q > 3.0e38f ? 3.0e38f : (q < -3.0e38f ? -3.0e38f : q);
    }
    static float min(float a, float b) { return b < a ? b : a; }
    static float max(float a, float b) { return a < b ? b : a; }
    static float clamp(float x, float lo, float hi) { return min(max(x, lo), hi); }
    static float floor(float a) { return math::floor(a); }
    static float abs(float a) { return std::fabs(a); }
    static float sqrt(float a) { return std::sqrt(a < 0.0f ? 0.0f : a); }
    static float mod(float a, float b) {
        const float sb = safeDen(b);
        return a - sb * math::floor(div(a, sb));
    }
    static float lt(float a, float b) { return a < b ? 1.0f : 0.0f; }
    static float le(float a, float b) { return a <= b ? 1.0f : 0.0f; }
    static float gt(float a, float b) { return a > b ? 1.0f : 0.0f; }
    static float ge(float a, float b) { return a >= b ? 1.0f : 0.0f; }
    static float eq(float a, float b) { return a == b ? 1.0f : 0.0f; }
    static float ne(float a, float b) { return a != b ? 1.0f : 0.0f; }
    // Both branches are always computed; this only picks one.
    static float select(float c, float a, float b) { return c >= 0.5f ? a : b; }
    static float sin(float a) { return M::sin(a); }
    static float cos(float a) { return M::cos(a); }

    // ---- Spec function library, stateless part.
    // sign(0) = 0 (SPEC 1.0.1).
    static float sign(float a) { return a > 0.0f ? 1.0f : (a < 0.0f ? -1.0f : 0.0f); }
    static float ceil(float a) { return -math::floor(-a); }
    // Halves go away from zero (spec). Computed as floor(|a|) plus a compare of the exact rest, because
    // floor(|a| + 0.5) is wrong for 0.49999997 in float.
    static float round(float a) {
        const float aa = std::fabs(a);
        const float f = math::floor(aa);
        const float r = (aa - f >= 0.5f) ? f + 1.0f : f;
        return a < 0.0f ? -r : r;
    }
    // frac(x) = x - floor(x), so always >= 0 like mod(x, 1) (frac(-0.25) = 0.75) (SPEC 1.0.1). For tiny negative x float rounds the result to exactly 1.0.
    static float frac(float a) { return a - math::floor(a); }
    static float exp2(float a) {
        a = (a == a) ? a : 0.0f;
        return M::exp2(a);  // input limited to [-126, 127] inside
    }
    static float log2(float a) {
        a = (a < 1e-30f) ? 1e-30f : a;
        return M::log2(a);
    }
    // sin1/cos1 take turns: one turn is one period.
    static float sin1(float a) { return M::sin(math::kTau * math::turnsToQuarter(a)); }
    static float cos1(float a) { return sin1(a + 0.25f); }
    static float tan(float a) { return div(M::sin(a), M::cos(a)); }
    static float arcsin(float a) { return math::asin(a); }
    static float arccos(float a) { return math::acos(a); }
    static float arctan(float a) { return math::atan(a); }
    // Shapes (SPEC 1.0.1): tri(0) = 0 rising to 1 at 0.25 (the phase of sin1 and (2/pi)*arcsin(sin1(x))).
    // saw(x) = 2*frac(x + 0.5) - 1: 0 at phase 0, rising to +1 just before 0.5, jump to -1, same phase as
    // sin1 and tri (no jump at note start). sqr gives +1 while frac(x) < width, else -1; width limited to [0, 1].
    // All three are naive (not band-limited), as specified.
    static float tri(float a) { return math::tri(a); }
    static float saw(float a) { return 2.0f * frac(a + 0.5f) - 1.0f; }
    static float sqr(float a, float width) { return frac(a) < clamp(width, 0.0f, 1.0f) ? 1.0f : -1.0f; }
    // (x - c) - round(x - c), from -0.5 to 0.5 (wrapped distance on a circle).
    static float wrapdist(float a, float c) {
        const float d = a - c;
        return d - round(d);
    }
    // smoothstep(a, b, x) for b <= a (SPEC 1.0.1): the division rule limits b - a, so
    // a == b is a hard step at a and b < a gives the falling curve.
    static float smoothstep(float a, float b, float x) {
        const float t = clamp(div(x - a, b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
    // gauss(d, width) (SPEC 1.0.1): exp(-0.5 * (d / width)^2), peak 1, width = standard deviation; width 0 follows the division rule.
    static float gauss(float d, float width) {
        const float q = div(d, width);
        return exp(-0.5f * q * q);
    }
    // A4 is a plugin setting (default 440 Hz, SPEC 1.0.1). Until the engine (package 4) sets it, it is fixed at
    // math::kDefaultA4; mtof and ftom both read only that one name.
    static float mtof(float n) {
        float e = (n - 69.0f) * (1.0f / 12.0f);
        e = e > 118.0f ? 118.0f : e;  // A4 * 2^118 is still below the float maximum
        return math::kDefaultA4 * exp2(e);
    }
    static float ftom(float f) {
        f = (f < 1e-30f) ? 1e-30f : f;
        return 69.0f + 12.0f * M::log2(f / math::kDefaultA4);
    }
    // dB to linear: 10^(x / 20).
    static float db(float x) { return exp2(x * 0.16609640474436813f); }
    static float tanh(float a) { return M::tanh(a); }
    static float exp(float a) {
        a = a < -87.0f ? -87.0f : a;
        a = a > 88.0f ? 88.0f : a;
        return M::exp(a);
    }
    static float log(float a) {
        a = (a < 1e-30f) ? 1e-30f : a;
        return M::log(a);
    }
    // pow(x, y) = 2^(y * log2|x|), with the sign rules of real powers.
    static float pow(float x, float y) {
        const float ax = std::fabs(x);
        const float l = M::log2(ax < 1.17549435e-38f ? 1.17549435e-38f : ax);
        float e = y * l;
        e = e > 127.0f ? 127.0f : e;
        e = e < -126.0f ? -126.0f : e;
        const float r = M::exp2(e);
        const bool whole = math::floor(y) == y;
        const float half = y * 0.5f;
        const bool oddWhole = whole && (math::floor(half) != half);
        const float neg = (whole && oddWhole) ? -r : r;  // non-whole: |x|
        // 0^0 = 1, 0^y = 0 for y > 0, y < 0 is 1 / 0^|y| = 1 / 0 under the division rule.
        if (x == 0.0f) return y == 0.0f ? 1.0f : (y > 0.0f ? 0.0f : div(1.0f, 0.0f));
        return x > 0.0f ? r : neg;
    }

    // ---- Operators with state (SPEC "Mit Zustand"). Each is one step: it reads the state, writes the next one.
    // The same functions run in both executors, in sample order, so the results are bit-identical.
    // `dt` is the time step of the slot in seconds (1 / audio rate, 1 / oversampled rate or the control tick period).
    static float finite(float a) { return (a - a == 0.0f) ? a : 0.0f; }

    // integ(x): sum of x * dt, limited to +-10 000, state in double (SPEC, decided 2026-12-19). Output is the sum
    // BEFORE this sample's x is added (left rectangle rule), so it is exactly 0 on the first sample of a note and
    // integ(1) = t. // spec: unclear (left or right rectangle rule): the SPEC only says "starts at 0".
    static float integ(OpState& s, float x, double dt) {
        const double out = s.v;
        double a = out + static_cast<double>(finite(x)) * dt;
        a = a > kIntegLimit ? kIntegLimit : (a < -kIntegLimit ? -kIntegLimit : a);
        s.v = a;
        return static_cast<float>(out);
    }

    // delay(x, sek): x from `sek` seconds ago, linear interpolation between samples. sek is limited to
    // [0, kMaxDelaySeconds] and to the ring size; before enough samples exist the output is 0. sek = 0 gives x itself.
    // No ring memory (execute() without state) = pass through. // spec: unclear (maximum length, 1 s chosen).
    static float delay(OpState& s, float x, float sek, double dt) {
        if (s.cap == 0 || !s.ring) return x;
        s.ring[s.w] = finite(x);
        s.w = s.w + 1 == s.cap ? 0 : s.w + 1;
        if (s.count < s.cap) ++s.count;
        double d = static_cast<double>(finite(sek)) / dt;
        const double maxD = static_cast<double>(s.cap) - 2.0;
        d = d < 0.0 ? 0.0 : d;
        d = d > kMaxDelaySeconds / dt ? kMaxDelaySeconds / dt : d;
        d = d > maxD ? maxD : d;
        const uint32_t k = static_cast<uint32_t>(d);
        const float fr = static_cast<float>(d - static_cast<double>(k));
        auto tap = [&](uint32_t age) { return age < s.count ? s.ring[(s.w + s.cap - 1 - age) % s.cap] : 0.0f; };
        return tap(k) * (1.0f - fr) + tap(k + 1) * fr;
    }

    // smooth(x, sek): one-pole low-pass, sek = time constant (63 % of a step after sek seconds), independent of the
    // rate: y += (x - y) * (1 - exp(-dt / sek)). sek <= 0 passes x through. The first sample of a note starts at x
    // (no glide up from 0). // spec: unclear (time constant meaning, start value).
    static float smooth(OpState& s, float x, float sek, double dt) {
        x = finite(x);
        if (!s.flag) {
            s.flag = true;
            s.v = x;
            return x;
        }
        sek = finite(sek);
        if (s.w == 0 || s.held != sek) {  // the coefficient only depends on sek (dt is fixed per slot): reuse it while sek stays
            float c = 1.0f;
            if (sek > 1e-9f) {
                const float a = static_cast<float>(dt / static_cast<double>(sek));
                // Series for small a: 1 - exp(-a) would lose all digits there.
                if (a < 1e-3f) c = a * (1.0f - a * (0.5f - a * (1.0f / 6.0f)));
                else if (a < 16.0f) c = 1.0f - exp(-a);
            }
            s.coef = c;
            s.held = sek;
            s.w = 1;
        }
        const float coef = s.coef;
        s.v += static_cast<double>(coef) * (static_cast<double>(x) - s.v);
        return static_cast<float>(s.v);
    }

    // hold(x, trig): sample and hold. x is taken when trig rises through 0.5 (like select) and kept until the next
    // rising edge. The held value is 0 until the first edge; trig already high on a note's first sample counts as an
    // edge. // spec: unclear (edge-triggered sample&hold chosen, not track&hold).
    static float hold(OpState& s, float x, float trig) {
        const bool hi = trig >= 0.5f;
        if (hi && !s.flag) s.held = finite(x);
        s.flag = hi;
        return s.held;
    }

    static float apply(Op op, float a, float b, float c) {
        switch (op) {
            case Op::Copy: return a;
            case Op::Neg: return neg(a);
            case Op::Add: return add(a, b);
            case Op::Sub: return sub(a, b);
            case Op::Mul: return mul(a, b);
            case Op::Div: return div(a, b);
            case Op::Pow: return pow(a, b);
            case Op::Mod: return mod(a, b);
            case Op::Lt: return lt(a, b);
            case Op::Le: return le(a, b);
            case Op::Gt: return gt(a, b);
            case Op::Ge: return ge(a, b);
            case Op::Eq: return eq(a, b);
            case Op::Ne: return ne(a, b);
            case Op::Min: return min(a, b);
            case Op::Max: return max(a, b);
            case Op::Clamp: return clamp(a, b, c);
            case Op::Select: return select(a, b, c);
            case Op::Sin: return sin(a);
            case Op::Cos: return cos(a);
            case Op::Tanh: return tanh(a);
            case Op::Exp: return exp(a);
            case Op::Log: return log(a);
            case Op::Sqrt: return sqrt(a);
            case Op::Abs: return abs(a);
            case Op::Floor: return floor(a);
            case Op::Sign: return sign(a);
            case Op::Ceil: return ceil(a);
            case Op::Round: return round(a);
            case Op::Frac: return frac(a);
            case Op::Exp2: return exp2(a);
            case Op::Log2: return log2(a);
            case Op::Sin1: return sin1(a);
            case Op::Cos1: return cos1(a);
            case Op::Tan: return tan(a);
            case Op::Arcsin: return arcsin(a);
            case Op::Arccos: return arccos(a);
            case Op::Arctan: return arctan(a);
            case Op::Tri: return tri(a);
            case Op::Saw: return saw(a);
            case Op::Sqr: return sqr(a, b);
            case Op::Wrapdist: return wrapdist(a, b);
            case Op::Smoothstep: return smoothstep(a, b, c);
            case Op::Gauss: return gauss(a, b);
            case Op::Mtof: return mtof(a);
            case Op::Ftom: return ftom(a);
            case Op::Db: return db(a);
            // The executors handle the ADAA ops (they need history); this is the stateless meaning.
            case Op::TanhAdaa: return tanh(a);
            case Op::ClampAdaa: return clamp(a, b, c);
            // The executors handle the stateful operators (they need the state).
            case Op::Integ: case Op::Delay: case Op::Smooth: case Op::Hold: return a;
        }
        return 0.0f;
    }
};

}  // namespace sqn
