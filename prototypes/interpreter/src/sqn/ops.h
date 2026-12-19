// Scalar meaning of every opcode, shared by both executors and by constant
// folding. Because block mode and per-sample mode call the very same
// functions in the very same order, they give bit-identical results.
//
// Safety rules (the language must never produce NaN or infinity on its own):
//   x / 0      -> 0
//   mod(x, 0)  -> 0
//   log(x<=0)  -> log(smallest normal float), about -87.3
//   sqrt(x<0)  -> 0
//   pow(x<0, y) with a non-whole y -> 0
//   exp(x)     -> input limited to [-87, 88]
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
    static float div(float a, float b) {
        const float safeB = (b == 0.0f) ? 1.0f : b;
        return (b == 0.0f) ? 0.0f : a / safeB;
    }
    static float min(float a, float b) { return b < a ? b : a; }
    static float max(float a, float b) { return a < b ? b : a; }
    static float clamp(float x, float lo, float hi) { return min(max(x, lo), hi); }
    static float floor(float a) { return math::floor(a); }
    static float abs(float a) { return std::fabs(a); }
    static float sqrt(float a) { return std::sqrt(a < 0.0f ? 0.0f : a); }
    static float mod(float a, float b) {
        const float q = div(a, b);
        return (b == 0.0f) ? 0.0f : a - b * math::floor(q);
    }
    static float sin(float a) { return M::sin(a); }
    static float cos(float a) { return M::cos(a); }
    static float tanh(float a) { return M::tanh(a); }
    static float exp(float a) {
        a = a < -87.0f ? -87.0f : a;
        a = a > 88.0f ? 88.0f : a;
        return M::exp(a);
    }
    static float log(float a) {
        a = (a < 1.17549435e-38f) ? 1.17549435e-38f : a;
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
        const float neg = whole ? (oddWhole ? -r : r) : 0.0f;
        // 0^y is 0, also for y <= 0 (instead of 1 or infinity): the safe choice.
        return x > 0.0f ? r : (x == 0.0f ? 0.0f : neg);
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
            case Op::Min: return min(a, b);
            case Op::Max: return max(a, b);
            case Op::Clamp: return clamp(a, b, c);
            case Op::Sin: return sin(a);
            case Op::Cos: return cos(a);
            case Op::Tanh: return tanh(a);
            case Op::Exp: return exp(a);
            case Op::Log: return log(a);
            case Op::Sqrt: return sqrt(a);
            case Op::Abs: return abs(a);
            case Op::Floor: return floor(a);
        }
        return 0.0f;
    }
};

}  // namespace sqn
