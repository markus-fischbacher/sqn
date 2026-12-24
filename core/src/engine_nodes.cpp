// Morph nodes, the XY pad and the lazy order in which a voice runs its slots (SPEC "Morph-Knoten und XY-Pad (1.1.0)").
//
// Everything here is per voice and per chunk (at most kMaxBlock samples) and works on preallocated blocks: no allocation, no
// lock. Rules that keep the sound independent of how process() is split into chunks:
//   - positions are smoothed per sample (one-pole, 10 ms), never per chunk;
//   - a slot may skip a chunk only if all weights of all samples of it are exactly 0, and then it has nothing that a skipped
//     sample could have changed (no state, see SlotMode::Sleepable); a woken Osc slot takes its partner's phase AT the sample
//     where its weight first becomes > 0, not at the start of the chunk.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "sqn/engine.h"
#include "sqn/math.h"
#include "sqn/index.h"

namespace sqn {

namespace {

constexpr float kEndSnap = 1e-4f;  // a position this close to an end counts as the end (the other input then has weight 0)

// Inputs of a node can be huge (a slot may deliver up to the float limit): clamp, and NaN becomes 0, so that infinity times a
// weight of 0 can never make NaN.
inline float clampIn(float x) {
    x = x > 1e30f ? 1e30f : x;
    x = x < -1e30f ? -1e30f : x;
    return x == x ? x : 0.0f;
}
// Replaces NaN and infinity by 0 (the same safety net as after every slot in engine.cpp).
inline bool sanitize(float* x, int n) {
    bool bad = false;
    for (int i = 0; i < n; ++i) {
        const float v = x[i];
        const bool ok = v - v == 0.0f;  // false for NaN and +-inf
        bad |= !ok;
        x[i] = ok ? v : 0.0f;
    }
    return bad;
}
inline float snapEnd(float p) { return p < kEndSnap ? 0.0f : (p > 1.0f - kEndSnap ? 1.0f : p); }

// Crossfade weights for the position p (already snapped): exact at both ends, so the other input has weight exactly 0.
inline void crossWeights(float p, bool equalPower, float& a, float& b) {
    if (p <= 0.0f) {
        a = 1.0f, b = 0.0f;
    } else if (p >= 1.0f) {
        a = 0.0f, b = 1.0f;
    } else if (equalPower) {
        // gA = cos(p * pi/2), gB = sin(p * pi/2): the sum of squares is 1 everywhere (own math library, bit-identical on all systems)
        const float angle = p * math::kHalfPi;
        a = math::cos(angle);
        b = math::sin(angle);
        a = a < 0.0f ? 0.0f : a;
        b = b < 0.0f ? 0.0f : b;
    } else {
        a = 1.0f - p;
        b = p;
    }
}

}  // namespace

float Synth::liveKnob(const Patch& p, int index) const {
    const MacroBind& mb = p.macroBinds[static_cast<size_t>(index)];
    if (mb.macro >= 0) {  // driven by a macro: its own value does not count
        const float m = macros_[static_cast<size_t>(mb.macro)];
        const float v = mb.lo + (m == m ? m : 0.0f) * (mb.hi - mb.lo);
        return std::isfinite(v) ? v : mb.lo;
    }
    const float live = knobs_[static_cast<size_t>(index)];
    return live == live ? live : p.knobs[static_cast<size_t>(index)];
}

// Start of a chunk of one voice: forget what ran, and smooth xy_x and xy_y (the pad position every formula can read).
void Synth::nodesBegin(Voice& v, int n) {
    slotState_.fill(0);
    nodeDone_.fill(false);
    nodePrepared_.fill(false);
    const Patch& p = *v.patch;
    if (!p.usesXyPos) return;
    float* bx = buf(nodeBufs_, kInXyX - kInMorph0);
    float* by = buf(nodeBufs_, kInXyY - kInMorph0);
    const double tx = xy_[0] == xy_[0] ? xy_[0] : p.xyPos0[0];
    const double ty = xy_[1] == xy_[1] ? xy_[1] : p.xyPos0[1];
    if (!v.xyInit) {  // a note starts at the target, it does not sweep through the pad
        v.xyX = tx;
        v.xyY = ty;
        v.xyInit = true;
    }
    double sx = v.xyX, sy = v.xyY;
    for (int i = 0; i < n; ++i) {
        sx += (tx - sx) * posCoef_;
        sy += (ty - sy) * posCoef_;
        bx[i] = static_cast<float>(sx);
        by[i] = static_cast<float>(sy);
    }
    v.xyX = sx;
    v.xyY = sy;
}

// End of the chunk: remember the last weights (the next chunk needs them to see who wakes up at its first sample).
void Synth::finishNodes(Voice& v, int n) {
    if (n <= 0) return;
    const Patch& p = *v.patch;
    for (int node = 0; node <= kNumMorphs; ++node) {
        const CompiledNode& nd = node < kNumMorphs ? p.morphs[static_cast<size_t>(node)] : p.xy;
        if (!nodePrepared_[static_cast<size_t>(node)] || nd.method == NodeMethod::Params) continue;
        for (int j = 0; j < nd.numIn; ++j) v.lastW[static_cast<size_t>(node * 4 + j)] = buf(nodeW_, node * 4 + j)[n - 1];
    }
}

// Position and weights of a node for this chunk. For a morph node the target is the control formula (held between its ticks) or
// the host parameter; the position follows it with the 10 ms one-pole, per sample, starting at the target.
void Synth::prepareNode(Voice& v, int node, int n) {
    if (nodePrepared_[static_cast<size_t>(node)]) return;
    nodePrepared_[static_cast<size_t>(node)] = true;
    const Patch& p = *v.patch;
    if (node == kNumMorphs) {
        const CompiledNode& nd = p.xy;
        if (!nd.present || nd.failed || nd.numIn == 0) return;
        const float* bx = buf(nodeBufs_, kInXyX - kInMorph0);
        const float* by = buf(nodeBufs_, kInXyY - kInMorph0);
        float* w[4] = {buf(nodeW_, node * 4), buf(nodeW_, node * 4 + 1), buf(nodeW_, node * 4 + 2), buf(nodeW_, node * 4 + 3)};
        int first[4] = {-1, -1, -1, -1};
        for (int i = 0; i < n; ++i) {
            const float x = snapEnd(bx[i]), y = snapEnd(by[i]);
            float cx, sx, cy, sy;  // x: left weight, right weight; y: bottom weight, top weight
            if (nd.equalPower) {
                crossWeights(x, true, cx, sx);
                crossWeights(y, true, cy, sy);
            } else {
                cx = 1.0f - x, sx = x, cy = 1.0f - y, sy = y;
                if (x <= 0.0f) cx = 1.0f, sx = 0.0f;
                if (x >= 1.0f) cx = 0.0f, sx = 1.0f;
                if (y <= 0.0f) cy = 1.0f, sy = 0.0f;
                if (y >= 1.0f) cy = 0.0f, sy = 1.0f;
            }
            // A top left, B top right, C bottom left, D bottom right (reading order)
            const float wa = cx * sy, wb = sx * sy, wc = cx * cy, wd = sx * cy;
            w[0][i] = wa, w[1][i] = wb, w[2][i] = wc, w[3][i] = wd;
            if (first[0] < 0 && wa != 0.0f) first[0] = i;
            if (first[1] < 0 && wb != 0.0f) first[1] = i;
            if (first[2] < 0 && wc != 0.0f) first[2] = i;
            if (first[3] < 0 && wd != 0.0f) first[3] = i;
        }
        for (int j = 0; j < 4; ++j) nodeFirst_[node][j] = first[j];
        return;
    }
    const CompiledNode& nd = p.morphs[static_cast<size_t>(node)];
    if (!nd.present || nd.failed) return;
    float* tgt = nodeTarget_.data();
    if (nd.hasControl) {
        const int u = controlUnitIndex(node);
        if (nd.controlNeedsSlots) ensureInputs(v, nd.controlUnit.program, n);
        if (numTicks_ > 0) evalTicks(v, u, numTicks_, tickPos_);
        const float* vals = buf(tickVals_, u);
        float held = v.mCtl[static_cast<size_t>(node)];
        int k = 0;
        for (int i = 0; i < n; ++i) {
            if (k < numTicks_ && tickPos_[k] == i) {
                const float r = vals[k++];
                if (r == r) held = r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);  // NaN keeps the last valid value, infinity is clamped
            }
            tgt[i] = held;
        }
        v.mCtl[static_cast<size_t>(node)] = held;
    } else {
        const float live = morphs_[static_cast<size_t>(node)];
        std::fill(tgt, tgt + n, live == live ? live : nd.pos0);
    }
    float* pos = buf(nodePos_, node);
    if (!v.mInit[static_cast<size_t>(node)]) {
        v.mPos[static_cast<size_t>(node)] = tgt[0];
        v.mInit[static_cast<size_t>(node)] = true;
    }
    double s = v.mPos[static_cast<size_t>(node)];
    for (int i = 0; i < n; ++i) {
        s += (static_cast<double>(tgt[i]) - s) * posCoef_;
        pos[i] = snapEnd(static_cast<float>(s));
    }
    v.mPos[static_cast<size_t>(node)] = s;
    if (nd.method == NodeMethod::Params) return;  // the weights are the knob values, built when the node runs
    float* wa = buf(nodeW_, node * 4);
    float* wb = buf(nodeW_, node * 4 + 1);
    int fa = -1, fb = -1;
    for (int i = 0; i < n; ++i) {
        if (i > 0 && pos[i] == pos[i - 1]) {
            wa[i] = wa[i - 1];
            wb[i] = wb[i - 1];
        } else {
            crossWeights(pos[i], nd.equalPower, wa[i], wb[i]);
        }
        if (fa < 0 && wa[i] != 0.0f) fa = i;
        if (fb < 0 && wb[i] != 0.0f) fb = i;
    }
    nodeFirst_[node][0] = fa;
    nodeFirst_[node][1] = fb;
}

// Makes sure everything a program reads has been computed in this chunk: slots and node outputs.
void Synth::ensureInputs(Voice& v, const Program& prog, int n) {
    for (uint8_t id : prog.inputIds) {
        if (isSlotInput(id)) ensureSlot(v, id - kInSlot0, n);
        else if (id >= kInMorph0 && id <= kInXy) runNode(v, id - kInMorph0, n);
    }
}

// Computes the output of a morph node or the pad into its block (zeros for a node with an error).
void Synth::runNode(Voice& v, int node, int n) {
    if (nodeDone_[static_cast<size_t>(node)]) return;
    nodeDone_[static_cast<size_t>(node)] = true;
    const Patch& p = *v.patch;
    const CompiledNode& nd = node < kNumMorphs ? p.morphs[static_cast<size_t>(node)] : p.xy;
    float* out = buf(nodeBufs_, node);
    if (!nd.present || nd.failed || nd.numIn == 0) {
        std::fill(out, out + n, 0.0f);
        return;
    }
    prepareNode(v, node, n);
    if (nd.method == NodeMethod::Params) {
        // One formula, slot A's, with every knob that differs from B's at the same place set to wertA + (wertB - wertA) * p.
        const int a = nd.in[0].index;
        ensureSlot(v, a, n);  // slot A's phase, if its formula reads `ph`
        ensureInputs(v, nd.paramUnit.program, n);
        const float* pos = buf(nodePos_, node);
        overrideCount_ = 0;
        for (const auto& [ka, kb] : nd.pairs) {
            const float va = liveKnob(p, ka), vb = liveKnob(p, kb);
            float* blk = buf(knobMorph_, ka);
            for (int i = 0; i < n; ++i) blk[i] = pos[i] >= 1.0f ? vb : va + (vb - va) * pos[i];  // exactly A at 0 and B at 1
            overrideKnob_[overrideCount_++] = ka;
        }
        audioCtx_.inputs[kInPhase] = buf(phaseBufs_, a);
        runUnit(v, paramUnitIndex(node), nd.paramUnit, n, out);
        overrideCount_ = 0;
        return;
    }
    const float* in[4];
    for (int j = 0; j < nd.numIn; ++j) {
        const NodeRef& r = nd.in[j];
        if (r.morph) {
            runNode(v, r.index, n);
            in[j] = buf(nodeBufs_, r.index);
        } else {
            ensureSlot(v, r.index, n);
            in[j] = buf(slotOut_, r.index);
        }
    }
    const float* w[4];
    for (int j = 0; j < nd.numIn; ++j) w[j] = buf(nodeW_, node * 4 + j);
    if (nd.numIn == 2) {
        for (int i = 0; i < n; ++i) out[i] = w[0][i] * clampIn(in[0][i]) + w[1][i] * clampIn(in[1][i]);
    } else {
        for (int i = 0; i < n; ++i) out[i] = ((w[0][i] * clampIn(in[0][i]) + w[1][i] * clampIn(in[1][i])) + w[2][i] * clampIn(in[2][i])) + w[3][i] * clampIn(in[3][i]);
    }
}

// Runs slot `s` in this chunk if something needs it, after everything it reads.
void Synth::ensureSlot(Voice& v, int s, int n) {
    if (slotState_[static_cast<size_t>(s)] != 0) return;
    slotState_[static_cast<size_t>(s)] = 1;
    const Patch& p = *v.patch;
    const CompiledSlot& cs = p.slots[static_cast<size_t>(s)];
    if (cs.role == Role::NoteIndex) {  // done before all others
        slotState_[static_cast<size_t>(s)] = 2;
        return;
    }
    if (bypassFull_[static_cast<size_t>(s)] && p.slotMode[static_cast<size_t>(s)] != SlotMode::ParamOnly) {
        fillNeutral(v, s, n);  // bypassed: not run, it reads its neutral value
        slotState_[static_cast<size_t>(s)] = 2;
        return;
    }
    const int pitchSrc = cs.role == Role::Osc ? cs.pitchSource : -1;  // only an Osc slot has a pitch source (the field is ignored otherwise)
    if (pitchSrc >= 0) ensureSlot(v, pitchSrc, n);
    const float* pitch = pitchSrc >= 0 ? buf(slotOut_, pitchSrc) : nullptr;
    switch (p.slotMode[static_cast<size_t>(s)]) {
        case SlotMode::ParamOnly:
            // Only a parameter morph reads it: the node runs the formula. The phase of an Osc slot A still has to run.
            if (p.phaseAlways[static_cast<size_t>(s)]) computePhase(v, s, n, pitch);
            break;
        case SlotMode::Normal:
            ensureInputs(v, cs.program, n);
            runSlot(v, s, n);
            break;
        case SlotMode::Sleepable: {
            ensureInputs(v, cs.program, n);
            int rn[(kNumMorphs + 1) * 4], rj[(kNumMorphs + 1) * 4], count = 0, first = -1;
            for (uint32_t m = p.sleepReaders[static_cast<size_t>(s)]; m; m &= m - 1) {
                int bit = 0;
                while (!((m >> bit) & 1u)) ++bit;
                const int node = bit / 4, j = bit % 4;
                prepareNode(v, node, n);
                rn[count] = node, rj[count] = j, ++count;
                const int f = nodeFirst_[node][j];
                if (f >= 0 && (first < 0 || f < first)) first = f;
            }
            if (first < 0) {  // every weight of every sample is 0: nothing to hear, nothing to keep
                ++sleptRuns_;
                break;
            }
            if (cs.program.reads(kInPhase)) {
                // Wake-up (SPEC "Phasenabgleich"): at the sample where the weight turns from 0 to above 0 the slot takes the phase of
                // its partner, the input of the same node with the largest weight that was running before. Per sample, so it does
                // not depend on where the chunk starts.
                bool woke[kMaxBlock];
                bool any = false, prevAwake = false;
                for (int r = 0; r < count; ++r) prevAwake = prevAwake || v.lastW[static_cast<size_t>(rn[r] * 4 + rj[r])] != 0.0f;
                for (int i = 0; i < n; ++i) {
                    bool awake = false;
                    for (int r = 0; r < count; ++r) awake = awake || buf(nodeW_, rn[r] * 4 + rj[r])[i] != 0.0f;
                    woke[i] = awake && !prevAwake;
                    any = any || woke[i];
                    prevAwake = awake;
                }
                double wake[kMaxBlock];
                if (any) {
                    // Only a slot that wakes needs the phase of the others: a slot that is awake never asks, so two slots that
                    // read each other's phase cannot wait for each other. (A partner that is itself still running further up
                    // the call chain counts as not available.)
                    for (int r = 0; r < count; ++r) {
                        const CompiledNode& nd = rn[r] < kNumMorphs ? p.morphs[static_cast<size_t>(rn[r])] : p.xy;
                        for (int j2 = 0; j2 < nd.numIn; ++j2)
                            if (j2 != rj[r] && !nd.in[j2].morph && nd.in[j2].index != s && p.slots[static_cast<size_t>(nd.in[j2].index)].program.reads(kInPhase))
                                ensureSlot(v, nd.in[j2].index, n);
                    }
                    for (int i = 0; i < n; ++i) {
                        wake[i] = -1.0;
                        if (!woke[i]) continue;
                        double best = v.phase0;  // no partner running: start like a note start
                        float bestW = 0.0f;
                        for (int r = 0; r < count; ++r) {
                            const CompiledNode& nd = rn[r] < kNumMorphs ? p.morphs[static_cast<size_t>(rn[r])] : p.xy;
                            for (int j2 = 0; j2 < nd.numIn; ++j2) {
                                if (j2 == rj[r] || nd.in[j2].morph || nd.in[j2].index == s) continue;
                                const int s2 = nd.in[j2].index;
                                if (slotState_[static_cast<size_t>(s2)] != 2 || !p.slots[static_cast<size_t>(s2)].program.reads(kInPhase)) continue;
                                const float* w2 = buf(nodeW_, rn[r] * 4 + j2);
                                const float wNow = w2[i], wBefore = i > 0 ? w2[i - 1] : v.lastW[static_cast<size_t>(rn[r] * 4 + j2)];
                                if (wNow > bestW && wBefore > 0.0f) bestW = wNow, best = buf(phaseBufs_, s2)[i];  // running before and now
                            }
                        }
                        wake[i] = best;
                    }
                }
                audioCtx_.inputs[kInPhase] = buf(phaseBufs_, s);
                computePhase(v, s, n, pitch, any ? wake : nullptr);
            }
            audioCtx_.inputs[kInPhase] = buf(phaseBufs_, s);
            runUnit(v, s, cs, n, buf(slotOut_, s));
            break;
        }
    }
    slotState_[static_cast<size_t>(s)] = 2;
    if (!bypassNone_[static_cast<size_t>(s)] && p.slotMode[static_cast<size_t>(s)] != SlotMode::ParamOnly) blendNeutral(v, s, n);  // fading in or out of bypass
}

// Neutral value of a bypassed slot (SPEC-formelsprache "Slot aus (Bypass)"): Osc 0, Pitch 0 semitones, Amp 1, Filter 0 semitones
// (the filter stage itself is crossfaded in renderVoice), Gate 1 (open), Note-Index 0 (plain note). A Shaper passes `x` (below).
static float neutralConstant(Role r) { return r == Role::Amp || r == Role::Gate ? 1.0f : 0.0f; }

// The slot is bypassed for the whole chunk: its output is the neutral value, nothing is evaluated. A control-rate slot also gives
// its tick values (read by other control-rate slots) and keeps its ramp at the neutral value, so that switching on starts from it.
void Synth::fillNeutral(Voice& v, int s, int n) {
    const CompiledSlot& cs = v.patch->slots[static_cast<size_t>(s)];
    float* out = buf(slotOut_, s);
    if (cs.role == Role::Shaper && cs.xSource >= 0) {
        ensureSlot(v, cs.xSource, n);
        std::memcpy(out, buf(slotOut_, cs.xSource), sizeof(float) * static_cast<size_t>(n));
        return;
    }
    const float c = neutralConstant(cs.role);
    std::fill(out, out + n, c);
    if (!cs.audioRate) {
        float* vals = buf(tickVals_, s);
        std::fill(vals, vals + numTicks_, c);
        v.ctrlCur[static_cast<size_t>(s)] = v.ctrlTarget[static_cast<size_t>(s)] = c;
        v.ctrlStep[static_cast<size_t>(s)] = 0.0f;
        if (numTicks_ > 0) firstTick_ = false;  // the slot counts as run (same as a formula that gives the neutral value)
    }
}

// The slot has run while its weight w moves between 0 and 1 (or was skipped by Sleepable): output = out + w * (neutral - out).
void Synth::blendNeutral(Voice& v, int s, int n) {
    const CompiledSlot& cs = v.patch->slots[static_cast<size_t>(s)];
    float* out = buf(slotOut_, s);
    const float* w = buf(bypassBufs_, s);
    if (cs.role == Role::Shaper) {
        if (cs.xSource < 0) {
            for (int i = 0; i < n; ++i) out[i] -= w[i] * out[i];
        } else {
            ensureSlot(v, cs.xSource, n);
            const float* x = buf(slotOut_, cs.xSource);
            for (int i = 0; i < n; ++i) out[i] += w[i] * (x[i] - out[i]);
        }
        return;
    }
    const float c = neutralConstant(cs.role);
    for (int i = 0; i < n; ++i) out[i] += w[i] * (c - out[i]);
    if (!cs.audioRate) {
        float* vals = buf(tickVals_, s);
        for (int k = 0; k < numTicks_; ++k) vals[k] += w[tickPos_[k]] * (c - vals[k]);
    }
}

// A slot that runs: its phase (Osc), then its program.
void Synth::runSlot(Voice& v, int s, int n) {
    const CompiledSlot& slot = v.patch->slots[static_cast<size_t>(s)];
    audioCtx_.inputs[kInPhase] = buf(phaseBufs_, s);
    if (slot.audioRate && slot.program.reads(kInPhase)) computePhase(v, s, n, slot.pitchSource >= 0 ? buf(slotOut_, slot.pitchSource) : nullptr);
    runUnit(v, s, slot, n, buf(slotOut_, s));
}

// Runs one program of unit `u` (a slot, or the parameter morph or control formula of a node) for n samples into `out`: audio
// rate every sample (oversampled for a Shaper), control rate at the ticks with a linear ramp between them.
void Synth::runUnit(Voice& v, int u, const CompiledSlot& cs, int n, float* out) {
    if (cs.audioRate) {
        if (cs.osLog2 > 0) {
            runOversampled(v, u, n, out);
            return;
        }
        const float* saved[kNumKnobs];
        for (int o = 0; o < overrideCount_; ++o) {
            const int id = kInKnob0 + overrideKnob_[o];
            saved[o] = audioCtx_.inputs[id];
            audioCtx_.inputs[id] = buf(knobMorph_, overrideKnob_[o]);
        }
        execute(cs.program, audioCtx_, n, out, mode_, math_, &v.adaa[uz(u)], v.ops[uz(u)].data());
        for (int o = 0; o < overrideCount_; ++o) audioCtx_.inputs[kInKnob0 + overrideKnob_[o]] = saved[o];
        if (sanitize(out, n) && u < kNumSlots) callBad_ |= 1u << u;
        return;
    }
    // Control rate: evaluate only at the ticks, then ramp linearly between them (one control period of delay, no audible steps).
    const float invPeriod = 1.0f / static_cast<float>(controlPeriod_);
    float* ctrlVals = buf(tickVals_, u);
    if (numTicks_ > 0) evalTicks(v, u, numTicks_, tickPos_);
    float cur = v.ctrlCur[uz(u)], step = v.ctrlStep[uz(u)], target = v.ctrlTarget[uz(u)];
    int k = 0;
    for (int i = 0; i < n; ++i) {
        if (k < numTicks_ && tickPos_[k] == i) {
            const float nv = ctrlVals[k++];
            if (firstTick_) {
                cur = nv;
                step = 0.0f;
            } else {
                cur = target;
                step = (nv - cur) * invPeriod;
            }
            firstTick_ = false;
            target = nv;
        }
        out[i] = cur;
        cur += step;
    }
    v.ctrlCur[uz(u)] = cur;
    v.ctrlStep[uz(u)] = step;
    v.ctrlTarget[uz(u)] = target;
}

}  // namespace sqn
