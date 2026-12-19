// Formula compiler: text -> checked syntax tree -> bytecode.
//
// This is a prototype subset of the SQN formula language, aligned with the
// spec v1.0 (docs/SPEC-formelsprache-v1.0.md). The spec is authoritative.
//
//   numbers     1, 0.5, 2.5e-3   (decimal point, never a comma)
//   operators   ^ (right assoc.), unary - and +, * / %, + -, and one
//               comparison < <= > >= == != (lowest precedence, not chainable,
//               result 1.0 or 0.0); round brackets only
//   inputs      t t_off gate beat beat_frac bar ph x note vel freq sr k1..k64 m1..m8 s1..s8
//               (ph only in Osc slots, x only in Shaper slots)
//   constants   pi tau phi e
//   functions   1 argument: sin cos tan tanh exp exp2 log log2 sqrt abs sign floor ceil round frac sin1 cos1
//               arcsin arccos arctan tri saw mtof ftom db
//               2 arguments: pow min max mod sqr wrapdist gauss
//               3 arguments: clamp select smoothstep
//               with state (at most 16 per slot, E113): integ(x) delay(x, sek) smooth(x, sek) hold(x, trig)
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "program.h"

namespace sqn {

// Error codes follow the planned error catalog idea: a stable ID per kind.
struct Diagnostic {
    int pos = 0;      // byte offset in the formula text
    int length = 1;
    std::string code; // e.g. "E103"
    std::string message;
};

struct CompileOptions {
    // 0-based index of the slot this formula belongs to. The formula may
    // only read slots below it (forward-only chaining): s1..s{slotIndex}.
    int slotIndex = kNumSlots;
    // `ph` is only allowed in Osc slots.
    bool allowPhase = true;
    // `x` is only allowed in Shaper slots. xSource is the slot whose output `x` reads (the nearest Osc or
    // Shaper slot below the Shaper, -1 = none, then `x` is 0).
    bool allowX = true;
    int xSource = -1;
    // Emit ADAA variants of tanh and clamp (Shaper slots).
    bool adaa = false;
};

struct CompileResult {
    bool ok = false;
    Program program;
    std::vector<Diagnostic> errors;
    int nodeCount = 0;
    int depth = 0;
};

CompileResult compileFormula(std::string_view source, const CompileOptions& options = {});

}  // namespace sqn
