// Bytecode program produced by the formula compiler.
//
// The program is a flat list of three-address instructions. Every operand
// is an index into one table that holds, in this order:
//   [inputs used by the formula] [constants] [temporaries]
// The executors turn that table into pointers to buffers (block mode) or
// into one scalar per operand (per-sample mode), so both modes run the
// exact same instructions.
#pragma once

#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace sqn {

// Hard limits. The checker enforces them, so the audio thread can size
// its scratch memory once and never allocate.
inline constexpr int kMaxBlock = 128;     // samples per internal chunk
inline constexpr int kMaxSourceLength = 4096;
inline constexpr int kMaxNodes = 256;     // syntax tree size per formula
inline constexpr int kMaxDepth = 32;      // nesting depth per formula
inline constexpr int kMaxTemps = 32;
inline constexpr int kMaxOperands = 255;  // operand indices fit in uint8_t
inline constexpr int kMaxAdaa = 8;        // ADAA instructions per slot (each keeps one value per voice)

inline constexpr int kNumKnobs = 64;
inline constexpr int kNumMacros = 8;
inline constexpr int kNumSlots = 8;

// Inputs a formula can read.
enum InputId : int {
    kInT = 0,      // seconds since note start
    kInTOff,       // seconds since note release (0 while held)
    kInGate,       // 1 while the key is held, else 0
    kInBeat,       // position in beats
    kInPhase,      // oscillator phase `ph` in turns, 0..1 (Osc slots only)
    kInNote,       // MIDI note number
    kInVel,        // velocity 0..1
    kInFreq,       // note frequency in Hz
    kInSampleRate, // sample rate in Hz
    kInBeatFrac,   // fractional part of beat, 0..1
    kInBar,        // position in the bar, 0..beats per bar
    kInKnob0,      // k1..k64
    kInMacro0 = kInKnob0 + kNumKnobs,  // m1..m8
    kInSlot0 = kInMacro0 + kNumMacros, // s1..s8
    kNumInputs = kInSlot0 + kNumSlots,
};

enum class Op : uint8_t {
    Copy, Neg, Add, Sub, Mul, Div, Pow, Mod, Lt, Le, Gt, Ge, Eq, Ne, Min, Max, Clamp, Select,
    Sin, Cos, Tanh, Exp, Log, Sqrt, Abs, Floor,
    // Stateless functions of the spec's function library (docs/SPEC-formelsprache-v1.0.md).
    Sign, Ceil, Round, Frac, Exp2, Log2, Sin1, Cos1, Tan, Arcsin, Arccos, Arctan,
    Tri, Saw, Sqr, Wrapdist, Smoothstep, Gauss, Mtof, Ftom, Db,
    // Stateful ADAA variants of Tanh and Clamp, only emitted in Shaper slots. The n-th ADAA
    // instruction in code order owns history value n (the previous argument, per voice).
    TanhAdaa, ClampAdaa,
};

// Per-voice history of the ADAA instructions of one slot (see Op::TanhAdaa).
struct AdaaState {
    float x[kMaxAdaa];   // previous argument, NaN = no history yet (note start)
    double f[kMaxAdaa];  // tanh: ln(cosh) of that argument, so every sample needs only one
    AdaaState() {
        for (int i = 0; i < kMaxAdaa; ++i) {
            x[i] = std::numeric_limits<float>::quiet_NaN();
            f[i] = 0.0;
        }
    }
};

struct Instr {
    Op op;
    uint8_t dst;  // operand index of a temporary
    uint8_t a, b, c;
};

struct Program {
    std::vector<Instr> code;
    std::vector<uint8_t> inputIds;  // operand i -> InputId, for i < inputIds.size()
    std::vector<float> constants;   // operand firstConst() + j
    std::vector<float> constBlocks; // each constant repeated kMaxBlock times
    int numTemps = 0;
    int numAdaa = 0;                // number of ADAA instructions
    uint8_t result = 0;             // operand that holds the formula value

    int firstConst() const { return static_cast<int>(inputIds.size()); }
    int firstTemp() const { return firstConst() + static_cast<int>(constants.size()); }
    int numOperands() const { return firstTemp() + numTemps; }
    bool reads(int inputId) const {
        for (uint8_t id : inputIds)
            if (id == inputId) return true;
        return false;
    }
};

// Inputs that change inside a block (the rest is constant while a voice plays).
inline bool isVarying(int id) {
    return id == kInT || id == kInTOff || id == kInGate || id == kInBeat || id == kInBeatFrac || id == kInBar || id == kInPhase || id >= kInSlot0;
}

const char* opName(Op op);
int opArity(Op op);  // number of operands the instruction reads (1 to 3)
std::string disassemble(const Program& p);

}  // namespace sqn
