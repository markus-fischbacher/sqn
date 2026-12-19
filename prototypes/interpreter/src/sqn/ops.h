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
            // The executors handle the ADAA ops (they need history); this is the stateless meaning.
            case Op::TanhAdaa: return tanh(a);
            case Op::ClampAdaa: return clamp(a, b, c);
        }
        return 0.0f;
    }
};

}  // namespace sqn
