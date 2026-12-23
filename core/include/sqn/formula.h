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
//               modwheel (mod wheel, MIDI CC 1, SPEC 1.1.1)
//               morph1..morph4 xy xy_x xy_y   (morph nodes and XY pad, SPEC 1.1.0)
//               (ph only in Osc slots, x only in Shaper slots)
//   constants   pi tau phi e
//   functions   1 argument: sin cos tan tanh exp exp2 log log2 sqrt abs sign floor ceil round frac sin1 cos1
//               arcsin arccos arctan tri saw mtof ftom db
//               2 arguments: pow min max mod sqr wrapdist gauss
//               3 arguments: clamp select smoothstep
//               with state (at most 16 per slot, SQN-P026): integ(x) delay(x, sek) smooth(x, sek) hold(x, trig)
#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "block_copy.h"
#include "error_catalog.h"
#include "program.h"

namespace sqn {

// The newest formula language ("languageVersion" of a patch).
inline constexpr int kLanguageVersion = 2;
// Names that language version 2 takes (functions, and blocks must not use them). The band-limited waves are reserved
// but not built yet.
inline constexpr const char* kLanguage2Names[] = {"noise", "pink", "randstep", "logistic", "lorenz", "phasor", "blsaw", "blsqr", "bltri"};
// True if the text calls a function that only language version 2 knows. Works on any text, also with errors.
bool usesLanguage2(std::string_view source);

// One error of the parser, checker or patch checker. Language-neutral: ID + position + placeholder values.
// The catalogue (core/errors/errors.json, generated error_catalog.h) holds the texts in German and English.
struct Diagnostic {
    int pos = 0;      // byte offset in the formula text
    int length = 1;
    ErrorId id{};
    std::string code; // stable ID, e.g. "SQN-P014"
    std::vector<std::string> args; // placeholder values in the order of the catalogue entry's params
    std::string message; // English text rendered from the catalogue (for logs and MCP, never shown as UI text)
};

// Builds a Diagnostic from the catalogue. `lang` of renderMessage: 'e' = English, 'd' = German.
Diagnostic makeDiagnostic(ErrorId id, int pos, int length, std::vector<std::string> args = {});
const ErrorInfo& errorInfo(ErrorId id);
std::string renderMessage(ErrorId id, const std::vector<std::string>& args, char lang = 'e');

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
    // Note-Index slots run before all other slots (they set the pitch), so they cannot read `freq`, `s1`..`s8`, `ph` or `x`
    // (SQN-P035).
    bool noteIndex = false;
    // Language version of the patch (SPEC-formelsprache-v2.0 section 9). In version 1 the names of version 2 are unknown.
    int languageVersion = kLanguageVersion;
    // False for control-rate slots and control formulas of morph nodes: noise() and pink() are not allowed there, and
    // randstep, logistic and lorenz have lower limits.
    bool audioRate = true;
    // Emit ADAA variants of tanh and clamp (Shaper slots).
    bool adaa = false;
    // Morph nodes and the XY pad (SPEC "Morph-Knoten und XY-Pad"). The "lage" of a node is the highest slot index among
    // its inputs (and its control formula); a slot may read the node only if the lage is below its own index (SQN-P037),
    // so there is no loop. -1 = the node does not exist: reading it is SQN-P037 as well. `xy_x` and `xy_y` are always readable.
    std::array<int, kNumMorphs> morphLage = {-1, -1, -1, -1};
    int xyLage = -1;
    // Block calls (SPEC-bausteine): the copies this formula may call, null = none. `roleBit` is the role of the formula
    // (1 << Role, block_copy.h), checked against the roles of a called block; 0 = not checked.
    const std::vector<BlockCopy>* blocks = nullptr;
    uint8_t roleBit = 0;
};

struct CompileResult {
    bool ok = false;
    Program program;
    std::vector<Diagnostic> errors;
    int nodeCount = 0;
    int depth = 0;
    // The highest maxFrequencyHz of the called blocks (0 = no call) and the block that declares it.
    double blockMaxHz = 0.0;
    std::string fastestBlock;
};

// True if the language already uses `name` (function, input, constant, k1.., m1.., s1.., morph1.., xy): no block or block
// argument may be called like that.
bool isLanguageName(std::string_view name);
// The rule for block ids and argument names: lower-case letters, digits and `_`, starts with a letter, 2 to 24 characters,
// not a name of the language.
bool isBlockName(std::string_view name);

// The function library as the parser knows it (name and number of arguments), for the reference, tests and fuzzing.
struct FunctionSig {
    const char* name;
    int arity;
};
int functionCount();
FunctionSig functionAt(int index);

CompileResult compileFormula(std::string_view source, const CompileOptions& options = {});

}  // namespace sqn
