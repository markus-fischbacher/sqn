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

namespace waves { struct Tables; }  // waves.h

// Hard limits. The checker enforces them, so the audio thread can size
// its scratch memory once and never allocate.
inline constexpr int kMaxBlock = 128;     // samples per internal chunk
inline constexpr int kMaxSourceLength = 4096;
inline constexpr int kMaxNodes = 256;     // syntax tree size per formula
inline constexpr int kMaxDepth = 32;      // nesting depth per formula
inline constexpr int kMaxTemps = 32;
inline constexpr int kMaxOperands = 255;  // operand indices fit in uint8_t
inline constexpr int kMaxAdaa = 8;        // ADAA instructions per slot (each keeps one value per voice)
inline constexpr int kMaxStateful = 16;   // stateful operators per slot (SPEC "Grenzen")
inline constexpr double kIntegLimit = 10000.0;  // |integ| is limited to this (SPEC)
// delay(x, sek): longest delay 0.1 s in audio-rate slots (Osc, Shaper), 1 s in control-rate slots, at every sample rate.
// Ring memory is sized for the highest supported sample rate, so a patch is valid or invalid independent of the
// host's current rate (SPEC 1.0.2).
inline constexpr double kMaxDelayAudioSeconds = 0.1;
inline constexpr double kMaxDelayControlSeconds = 1.0;
inline constexpr double kMaxSampleRate = 192000.0;    // highest supported host rate; above it the delay is shortened, never unsafe
inline constexpr double kMaxControlRateHz = 1600.0;   // control rate is sr / period: <= 1600 Hz for sr >= 8 kHz
// Floats of delay rings per voice and patch, counted at kMaxSampleRate (1 MiB): e.g. 13 delays in Osc slots, 3 in a
// 4x Shaper, 1 in an 8x Shaper, or every control-rate delay (1602 floats each) of a patch.
inline constexpr int kMaxDelayFloatsPerVoice = 262144;
inline constexpr int kProductPolyphony = 32;      // voice limit of the product (unison counts)
// Voices that own delay memory: 32 sounding + up to 32 voices fading out (2 ms) after being stolen. If more fade
// at the same time, the oldest fading voice is cut at once (an extreme burst of notes within 2 ms).
inline constexpr int kStateVoices = 2 * kProductPolyphony;

inline constexpr int kNumKnobs = 64;
inline constexpr int kNumMacros = 8;
inline constexpr int kNumSlots = 8;
inline constexpr int kNumMorphs = 4;  // morph nodes morph1..morph4 (SPEC "Morph-Knoten und XY-Pad")

// Inputs a formula can read.
enum InputId : int {
    kInT = 0,      // seconds since note start
    kInTOff,       // seconds since note release (0 while held)
    kInGate,       // 1 while the key is held, else 0
    kInBeat,       // position in beats
    kInPhase,      // oscillator phase `ph` in turns, 0..1 (Osc slots only)
    kInNote,       // MIDI note number
    kInVel,        // velocity 0..1
    kInFreq,       // note frequency in Hz, including pitch bend and glide
    kInSampleRate, // sample rate in Hz
    kInBeatFrac,   // fractional part of beat, 0..1
    kInBar,        // position in the bar, 0..beats per bar
    kInModwheel,   // mod wheel (MIDI CC 1) 0..1, smoothed 10 ms, the same for all voices (SPEC 1.1.1)
    kInKnob0,      // k1..k64
    kInMacro0 = kInKnob0 + kNumKnobs,  // m1..m8
    kInSlot0 = kInMacro0 + kNumMacros, // s1..s8
    kInMorph0 = kInSlot0 + kNumSlots,  // morph1..morph4: outputs of the morph nodes
    kInXy = kInMorph0 + kNumMorphs,    // xy: output of the XY pad
    kInXyX,                            // xy_x, xy_y: position of the pad (0..1, smoothed per voice)
    kInXyY,
    kNumInputs,
};
inline constexpr int kNumNodeInputs = kNumInputs - kInMorph0;  // the five node outputs and xy_x, xy_y
inline bool isSlotInput(int id) { return id >= kInSlot0 && id < kInSlot0 + kNumSlots; }

enum class Op : uint8_t {
    Copy, Neg, Add, Sub, Mul, Div, Pow, Mod, Lt, Le, Gt, Ge, Eq, Ne, Min, Max, Clamp, Select,
    Sin, Cos, Tanh, Exp, Log, Sqrt, Abs, Floor,
    // Stateless functions of the spec's function library (docs/SPEC-formelsprache-v1.0.md).
    Sign, Ceil, Round, Frac, Exp2, Log2, Sin1, Cos1, Tan, Arcsin, Arccos, Arctan,
    Tri, Saw, Sqr, Wrapdist, Smoothstep, Gauss, Mtof, Ftom, Db,
    // Stateful ADAA variants of Tanh and Clamp, only emitted in Shaper slots. The n-th ADAA
    // instruction in code order owns history value n (the previous argument, per voice).
    TanhAdaa, ClampAdaa,
    // Operators with state per voice (SPEC "Mit Zustand"). The n-th one in code order owns OpState n.
    Integ, Delay, Smooth, Hold,
    // Language version 2 (SPEC-formelsprache-v2.0), also with state per voice (random_ops.h).
    Noise, Pink, Randstep, Logistic, Lorenz, Phasor,
    // Band-limited waves (waves.h), state = the last phase. Their last operand is the input `freq` (first sample).
    BlSaw, BlSqr, BlTri,
};

inline bool isStateful(Op op) { return op >= Op::Integ; }  // the operators with state are the last block of Op
// Operators that start from a seed (note, unison voice, slot and call number): their calls are numbered in the formula.
inline bool isRandom(Op op) { return op >= Op::Noise && op <= Op::Lorenz; }
inline bool isBandLimited(Op op) { return op >= Op::BlSaw && op <= Op::BlTri; }

// State of one stateful operator for one voice. A new note starts with a default-constructed one
// (integ = 0, smooth/hold not started, delay ring empty).
struct OpState {
    double v = 0.0;        // integ: sum, smooth: output, bl waves: frequency used last
    float held = 0.0f;     // hold: held value, smooth: sek of the cached coefficient, bl waves: no holding next sample
    float coef = 0.0f;     // smooth: cached coefficient (w != 0 = valid)
    bool flag = false;     // smooth: started, hold: trigger was high
    uint32_t w = 0;        // delay: next write position
    uint32_t count = 0;    // delay: samples written so far (capped at cap); older reads give 0
    uint32_t cap = 0;      // delay: ring size, 0 = no memory
    float maxSec = 0.0f;   // delay: longest delay in seconds (0.1 audio rate, 1 control rate)
    float* ring = nullptr; // delay: preallocated by the patch, see Patch::delayMem
    // Operators of language version 2 (random_ops.h): the seed is set when the voice starts, the rest begins at 0.
    uint64_t seed = 0;
    uint64_t n = 0;        // noise, pink: samples so far; randstep: index of the value; lorenz: index of the start point
    double b[7] = {};      // pink: filter b0..b6; randstep, logistic, lorenz: b[1] = phase of the next step; phasor, bl waves: b[0]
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
    std::vector<Op> stateful;       // the stateful instructions in code order (OpState index = position)
    std::vector<uint8_t> randomCall;  // parallel to `stateful`: number of the random call, counted from left to right in the text
    // What the executors run if the formula writes a value more than once: `code` with every repeated computation done
    // once, over the same operands, inputs, constants and states. Empty otherwise. `code` stays the program of the formula
    // as written: the cost rule, the oversampling choice and the morph nodes read it, so none of them changes.
    std::vector<Instr> merged;
    uint8_t mergedResult = 0;       // operand that holds the value after `merged`
    int mergedTemps = 0;            // temporaries `merged` uses: values that live longer can need more than `code`
    bool slow = false;              // compiled for control rate: lower limits of randstep, logistic and lorenz
    uint8_t result = 0;             // operand that holds the formula value
    const waves::Tables* waves = nullptr;  // set by the compiler if the program has band-limited waves

    int firstConst() const { return static_cast<int>(inputIds.size()); }
    int firstTemp() const { return firstConst() + static_cast<int>(constants.size()); }
    int numOperands() const { return firstTemp() + numTemps; }
    bool reads(int inputId) const {
        for (uint8_t id : inputIds)
            if (id == inputId) return true;
        return false;
    }
};

// Inputs that change inside a block (the rest is constant while a voice plays). `freq` changes with pitch bend and glide.
inline bool isVarying(int id) {
    return id == kInFreq || id == kInT || id == kInTOff || id == kInGate || id == kInBeat || id == kInBeatFrac || id == kInBar || id == kInModwheel || id == kInPhase || id >= kInSlot0;  // slots, node outputs and xy_x/xy_y
}

const char* opName(Op op);
int opArity(Op op);  // number of operands the instruction reads (1 to 3)
std::string disassemble(const Program& p);

}  // namespace sqn
