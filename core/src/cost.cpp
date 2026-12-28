#include "sqn/cost.h"

#include <algorithm>
#include <cmath>

namespace sqn::cost {

// Measured on the real engine (32 voices, block mode, own math, Apple M3 Pro, `sqn_bench --cost-ops`), see core/README.md.
// Each value is the cost of one executed instruction with everything else in the probe formula subtracted. Cheap
// instructions cost the same dispatch (about 0.2 ns audio), so they share one line. A function that works on many
// samples at once is much cheaper per sample than the single-value cost in `sqn_bench --functions` suggests.
//
// Recalibrated on 2026-12-28 (decision E12): the SIMD work of 2026-12-24 made the branch-free math functions several
// times faster than the table said. Their audio weights (the functions from floor to cos1 below, mod included) are now
// about 0.6 of the old values, still at least twice the cost measured on the M3 Pro. Everything else is unchanged: pow,
// tan, the ADAA and stateful operators, noise, chaos, waves, the control weights and the Model below have little or no
// room, so a change there needs a new measurement first (docs/messwerte-phase5.md, section 1a).
OpCost opCost(Op op) {
    switch (op) {
        case Op::Copy: case Op::Neg: case Op::Add: case Op::Sub: case Op::Mul: case Op::Min: case Op::Max:
        case Op::Lt: case Op::Le: case Op::Gt: case Op::Ge: case Op::Eq: case Op::Ne: case Op::Clamp: case Op::Select:
            return {0.20, 0.9};
        case Op::Abs: return {0.35, 0.9};
        case Op::Sign: return {0.45, 1.1};
        case Op::Sqrt: return {0.5, 1.4};
        case Op::Div: return {0.8, 1.4};
        case Op::Floor: return {0.5, 1.4};
        case Op::Frac: return {0.6, 1.4};
        case Op::Ceil: return {0.7, 1.6};
        case Op::Round: return {0.9, 1.7};
        case Op::Mod: return {1.0, 3.0};
        case Op::Tri: return {1.0, 1.6};
        case Op::Saw: return {0.7, 1.2};
        case Op::Sqr: case Op::Wrapdist: return {1.0, 1.9};
        case Op::Smoothstep: return {1.0, 1.7};
        case Op::Log: return {1.6, 2.8};
        case Op::Log2: return {1.7, 3.2};
        case Op::Exp2: return {1.9, 3.6};
        case Op::Exp: return {2.2, 4.4};
        case Op::Db: return {2.0, 4.0};
        case Op::Ftom: return {2.1, 4.3};
        case Op::Arctan: return {2.2, 4.1};
        case Op::Sin: return {2.2, 4.4};
        case Op::Gauss: return {2.2, 6.2};
        case Op::Cos: return {2.3, 4.0};
        case Op::Mtof: return {2.3, 4.6};
        case Op::Arccos: return {2.9, 5.7};
        case Op::Arcsin: return {3.3, 6.0};
        case Op::Tanh: return {3.2, 5.8};
        case Op::Sin1: return {4.0, 6.6};
        case Op::Cos1: return {4.3, 7.2};
        case Op::Tan: return {8.3, 9.0};
        case Op::Pow: return {9.5, 12.0};
        case Op::TanhAdaa: return {7.5, 5.8};   // only emitted in Shaper slots (audio rate); the control value is for completeness
        case Op::ClampAdaa: return {3.8, 1.0};
        // Operators with state: the probes (one op type, 16 in a slot) give 1.5 / 2.0 / 4.7 / 0.3 ns, but in a whole patch
        // the per-voice state and the delay rings (up to 1 MiB per voice) fall out of the cache; the table has +50 %.
        case Op::Integ: return {2.3, 1.5};
        case Op::Delay: return {3.2, 3.2};
        case Op::Smooth: return {7.0, 3.5};
        case Op::Hold: return {0.5, 1.5};
        // Language version 2 at the worst arguments (randstep and logistic 48 000 / 1000 steps per second, lorenz 2000 /
        // 100 Hz), 16 per slot in the engine, plus 50 %. The weight never depends on a knob. noise() and pink() only run
        // at audio rate (SQN-P041). Measurements: core/README.md.
        case Op::Noise: return {1.2, 1.2};
        case Op::Pink: return {7.7, 7.7};
        case Op::Randstep: return {1.9, 3.2};
        case Op::Logistic: return {4.4, 3.5};
        case Op::Lorenz: return {48.0, 66.0};
        case Op::Phasor: return {4.6, 2.0};
        // Band-limited waves (two tables each, blsqr four reads; steady and jumping phase cost about the same), measured
        // 6.1 / 9.1 / 6.1 ns plus 50 %. Audio rate only (SQN-P041), the control value is never used.
        case Op::BlSaw: return {9.1, 9.1};
        case Op::BlSqr: return {13.7, 13.7};
        case Op::BlTri: return {9.1, 9.1};
    }
    return {12.0, 14.0};  // an unknown instruction counts as expensive, never as free
}

const Model& model() {
    static constexpr Model m = {1.15, 5.0, 2.2, 0.6, 9.0, 7.5, 1.0, {0.0, 3.0, 7.5, 27.5}, {0.0, 3.5, 5.8, 8.0}, 5.6, 23.1, 2.7, 2.7};
    return m;
}

int voicesFor(double perVoice) {
    if (!(perVoice > 0.0)) return kProductPolyphony;
    if (perVoice > kBudget) return 0;
    return static_cast<int>(std::clamp(std::floor(kBudget / perVoice), 1.0, static_cast<double>(kProductPolyphony)));  // clamp before the cast: a tiny cost gives a huge quotient
}

int voicesAtRate(double perVoice, double sampleRate, double fixedNs) {
    if (!(sampleRate > 0.0) || !(perVoice > 0.0)) return kProductPolyphony;
    const double room = kBudget * kReferenceRate / sampleRate - (fixedNs > 0.0 ? fixedNs : 0.0);
    return static_cast<int>(std::clamp(std::floor(room / perVoice), 1.0, static_cast<double>(kProductPolyphony)));
}

// Measured with `sqn_bench --cost-effects` (core/README.md), already with the safety factor.
const EffectsModel& effectsModel() {
    static constexpr EffectsModel m = {32.0, 11.0, 11.0, {21.0, 57.0, 140.0}};
    return m;
}

double effectsNs(const FxValues& v) {
    const EffectsModel& m = effectsModel();
    auto on = [&](Fx f) { return v[static_cast<size_t>(f)] >= 0.5f; };
    double ns = 0.0;
    if (on(Fx::ChorusOn)) ns += m.chorus;
    if (on(Fx::DelayOn)) ns += on(Fx::DelayPingPong) ? m.delayPingPong : m.delay;
    if (on(Fx::ReverbOn)) ns += m.reverb[std::clamp(static_cast<int>(std::lround(v[static_cast<size_t>(Fx::ReverbQuality)])), 0, kReverbQualities - 1)];
    return ns;
}

Estimate estimate(const Patch& p) {
    const Model& m = model();
    Estimate e;
    double sum = m.voice;
    double worst = -1.0;
    // One program run as an audio-rate or control-rate unit (a slot or a unit of a node).
    auto unitCost = [&](const CompiledSlot& cs) {
        double slot = 0.0;
        if (cs.audioRate) {
            double instr = 0.0;
            for (const Instr& in : cs.program.code) instr += opCost(in.op).audio;
            const double factor = static_cast<double>(1 << cs.osLog2);  // the Shaper runs this many times per output sample
            slot = m.audioSlot + instr * factor;
            if (cs.role == Role::Shaper && cs.osLog2 > 0) {
                int audioInputs = 0;
                for (uint8_t id : cs.program.inputIds)
                    if (isSlotInput(id) && static_cast<size_t>(id - kInSlot0) < p.slots.size() && p.slots[static_cast<size_t>(id - kInSlot0)].audioRate) ++audioInputs;
                slot += m.oversample[cs.osLog2] + m.oversampleInput[cs.osLog2] * audioInputs;
            }
        } else {
            double instr = 0.0;
            for (const Instr& in : cs.program.code) instr += opCost(in.op).control;
            slot = m.controlSlot + instr / kReferencePeriod;
        }
        return slot;
    };
    for (int s = 0; s < static_cast<int>(p.slots.size()); ++s) {
        // A slot that only a parameter morph reads never runs; the node runs the formula (counted with the node below).
        if (p.slotMode[static_cast<size_t>(s)] == SlotMode::ParamOnly) continue;
        if ((p.bypassMask >> s) & 1u) continue;  // a bypassed slot is not run
        const double slot = unitCost(p.slots[static_cast<size_t>(s)]);
        sum += slot;
        if (slot > worst) {
            worst = slot;
            e.worstSlot = s;
        }
    }
    // Nodes, in the worst case: a crossfade counts both inputs (they sit in the slots above, even if one sleeps at the ends),
    // the pad all four. A parameter morph runs slot A's formula once more (B only if something else reads it, and then it is in
    // the slot sum already). A control formula costs like a control-rate slot.
    bool anyNode = false;
    for (const CompiledNode& n : p.morphs) {
        if (!n.present || n.failed) continue;
        anyNode = true;
        sum += m.morphNode;
        if (n.method == NodeMethod::Params) sum += m.paramNode + unitCost(n.paramUnit);
        if (n.hasControl) sum += unitCost(n.controlUnit);
    }
    if (p.xy.present && !p.xy.failed) {
        anyNode = true;
        sum += p.xy.numIn > 0 ? m.xyNode : 0.0;
    }
    (void)anyNode;
    if (p.usesXyPos) sum += m.xyPosition;
    if (p.filterSlot >= 0 && !((p.bypassMask >> p.filterSlot) & 1u)) sum += m.filter;
    if (p.noteSlot >= 0 && !((p.bypassMask >> p.noteSlot) & 1u)) sum += m.noteIndex;
    if (p.unison > 1 && p.unisonWidth > 0.0f) sum += m.crossover;
    e.perVoice = sum * m.safety;
    e.maxVoices = voicesFor(e.perVoice);
    e.rejected = e.maxVoices == 0;
    return e;
}

}  // namespace sqn::cost
