// Worst-case patches at the per-slot limits (256 nodes, depth 32, 32 temporaries), see `sqn_bench --worst-case`.
// Formulas are built so that they hit exactly 256 syntax-tree nodes and read only varying inputs
// (nothing is constant-folded away). All numbers: block mode, own math, 32 voices, 128 samples at 48 kHz.
#pragma once

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "sqn/engine.h"

namespace worst {

struct OpSpec {
    const char* name;
    int arity;
    bool infix;
};

inline const std::vector<OpSpec> kCheap = {{"+", 2, true},  {"*", 2, true},    {"abs", 1, false}, {"-", 2, true},
                                           {"min", 2, false}, {"clamp", 3, false}, {"max", 2, false}, {"<", 2, true},
                                           {"select", 3, false}};
inline const std::vector<OpSpec> kExpensive = {{"sin", 1, false}, {"pow", 2, false}, {"exp", 1, false}, {"+", 2, true},
                                               {"log", 1, false}, {"/", 2, true},    {"tanh", 1, false}, {"*", 2, true},
                                               {"cos", 1, false}, {"sqrt", 1, false}, {"-", 2, true}};

// Builds formula text with an exact node count.
struct Gen {
    std::vector<OpSpec> ops;
    std::vector<std::string> leaves;
    size_t opIdx = 0, leafIdx = 0;
    std::string wrap;  // if set: unary op applied to every leaf (per-op measurements)

    Gen(std::vector<OpSpec> o, int slot, bool osc) : ops(std::move(o)) {
        for (int s = 1; s <= slot; ++s) leaves.push_back("s" + std::to_string(s));
        for (const char* l : {"t", "gate", "k1", "beat", "vel", "note", "k2", "k3", "k4", "m1", "k5", "k6"}) leaves.push_back(l);
        if (osc) leaves.insert(leaves.begin() + static_cast<std::ptrdiff_t>(std::min<size_t>(leaves.size(), 2)), "ph");
    }
    std::string leaf() {
        std::string l = leaves[leafIdx++ % leaves.size()];
        if (!wrap.empty()) l = wrap + "(" + l + ")";
        return l;
    }
    // n nodes in total (leaf = 1, unary = 1 + child, binary = 1 + both, ternary = 1 + three).
    std::string build(int n) {
        if (n <= 1) return leaf();
        for (;;) {
            const OpSpec& op = ops[opIdx++ % ops.size()];
            if (op.arity > 1 && n < 1 + op.arity) continue;
            if (op.arity == 1) return std::string(op.name) + "(" + build(n - 1) + ")";
            if (op.arity == 2) {
                const int a = (n - 1) / 2;
                const std::string l = build(a), r = build(n - 1 - a);
                return op.infix ? "(" + l + " " + op.name + " " + r + ")" : std::string(op.name) + "(" + l + ", " + r + ")";
            }
            const int a = (n - 1) / 3, b = (n - 1 - a) / 2;
            const std::string x = build(a), y = build(b), z = build(n - 1 - a - b);
            return std::string(op.name) + "(" + x + ", " + y + ", " + z + ")";
        }
    }
};

inline sqn::CompileResult check(const std::string& f, int slot, sqn::Role role) {
    sqn::CompileOptions o;
    o.slotIndex = slot;
    o.allowPhase = role == sqn::Role::Osc;
    o.audioRate = sqn::isAudioRate(role);
    o.adaa = role == sqn::Role::Shaper;
    return sqn::compileFormula(f, o);
}

// Exactly kMaxNodes nodes, spending part of them on a chain of unary calls so that the nesting depth is as large
// as the limit allows. Returns the formula; `depth` is what the compiler reports.
inline std::string deepFormula(std::vector<OpSpec> ops, int slot, sqn::Role role) {
    for (int d = 40; d >= 0; --d) {
        Gen g(ops, slot, role == sqn::Role::Osc);
        std::string f = g.build(sqn::kMaxNodes - d);
        const char* chain[] = {"sin", "exp", "tanh", "abs"};
        for (int i = 0; i < d; ++i) f = std::string(chain[i % 4]) + "(" + f + ")";
        const auto r = check(f, slot, role);
        if (r.ok) return f;
    }
    return "";
}

}  // namespace worst
