// Cost rule (SPEC "Rechenkosten und Stimmenzahl"): estimates what one voice of a compiled patch costs, from its
// instructions, and turns that into the highest number of voices that fits the compute budget.
//
// The estimate is a MODEL, not a measurement: the same patch gives the same number on every machine. The unit is
// "ns per voice and output sample on the reference machine (Apple M3 Pro, 48 kHz)". The weights below were measured on
// the real engine with `sqn_bench --cost` (calibration and check: core/README.md) and are multiplied by a safety
// factor, so the estimate is never lower than the measurement.
#pragma once

#include "effects.h"
#include "engine.h"
#include "program.h"

namespace sqn::cost {

// Budget (decided 2026-12-19): 32 voices at 48 kHz and 128 samples use at most 25 % of one core of the M3 Pro.
// Per output sample all voices together may take 25 % of 1/48000 s = 5208 ns. One voice may take all of it (then 1 voice
// is allowed); more than that is rejected.
inline constexpr double kReferenceRate = 48000.0;
inline constexpr double kBudgetFraction = 0.25;
inline constexpr double kBudget = kBudgetFraction * 1e9 / kReferenceRate;  // 5208.3 ns per output sample, all voices
inline constexpr int kReferencePeriod = 32;  // control period at 48 kHz (samples per control tick)

// Weight of one instruction. audio: ns per voice and sample in an audio-rate slot. control: ns per voice and control
// tick in a control-rate slot (divided by the control period in the estimate). Table next to the function list
// (formula.cpp kFunctions), same order of ops as program.h; a new Op makes the compiler warn here.
struct OpCost {
    double audio;
    double control;
};
OpCost opCost(Op op);

// Everything that is not an instruction (ns per voice and sample unless noted).
struct Model {
    double safety;                // factor on the whole estimate, so that estimate >= measurement (never below)
    double voice;                 // voice management, mixing into the bus, gate/amp/fade, per voice
    double audioSlot;             // per audio-rate slot (Osc: phase; Shaper: input gather), without instructions
    double controlSlot;           // per control-rate slot: tick gathering and the linear ramp per sample
    double filter;                // state-variable filter (Filter slot present), per sample
    double crossover;             // unison voice with width > 0: 120 Hz crossover and panning, per unison voice
    double noteIndex;             // Note-Index slot present: held step buffer, step lookup, freq per sample while the step changes (not calibrated separately, see cost.cpp)
    double oversample[4];         // per Shaper slot at factor 1, 2, 4, 8 (up/down halfband chains, held copies), per output sample
    double oversampleInput[4];    // per audio-rate slot that the oversampled Shaper reads (extra up chain), per output sample
    // Morph nodes and the XY pad (SPEC "Rechenkosten"; measured with sqn_bench --cost-nodes, see core/README.md). Per voice and
    // output sample, worst case: all inputs count in full, whatever the position (the cost never depends on it).
    double morphNode;             // crossfade node with 2 inputs: smoothing of the position, weights, mix
    double xyNode;                // the pad with 4 inputs
    double paramNode;             // extra of a parameter morph (the per-sample knob values); the formula itself is a unit of its own
    double xyPosition;            // smoothing of xy_x and xy_y, once per voice when some formula or the pad reads them
};
const Model& model();

struct Estimate {
    double perVoice = 0.0;  // model ns per voice and output sample, with the safety factor
    int maxVoices = 0;      // floor(kBudget / perVoice) clamped to 1..kProductPolyphony; 0 = rejected
    bool rejected = false;  // one voice alone is over the budget
    int worstSlot = -1;     // slot with the largest share (blamed in the rejection message)
};

// Deterministic: depends only on the compiled patch (instructions, rates, oversampling factors, unison, filter).
Estimate estimate(const Patch& p);

// maxVoices for a cost per voice (the conversion alone, for tests).
int voicesFor(double perVoice);
// Voice cap at the host's sample rate: the same cost needs sr/48000 times the compute time per second, so the cap is
// floor((budget * 48000 / sr - fixedNs) / cost), 1..32, `fixedNs` = what the effects cost (voice-independent). Never 0: validity (rejection) is defined at 48 kHz only and must not depend on the rate.
int voicesAtRate(double perVoice, double sampleRate, double fixedNs = 0.0);

// Model cost of the enabled effects in ns per output sample (reference machine, 48 kHz, safety factor included): independent of
// the voice count. It is taken off the budget before the voices are counted, so a heavy reverb costs voices.
struct EffectsModel {
    double chorus, delay, delayPingPong, reverb[3];  // reverb per quality: low, normal, high
};
const EffectsModel& effectsModel();
double effectsNs(const FxValues& v);

}  // namespace sqn::cost
