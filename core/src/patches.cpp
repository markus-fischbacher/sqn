#include "sqn/patches.h"

namespace sqn {

PatchDef kickPatch() {
    PatchDef p;
    p.name = "kick";
    p.slots = {
        {Role::Pitch, "k2 * exp(-(t * k3)^2)"},                          // s1: Gaussian drop in semitones
        {Role::Amp, "exp(-t * k4) * (gate + (1 - gate) * exp(-t_off * 60))"},  // s2
        {Role::Osc, "sin(tau * ph)", 0},                                // s3, pitch source s1
        // s4: mild drive (k1 = 3), the drop starts high, so 2x oversampling plus ADAA keeps aliasing far below -60 dB
        {Role::Shaper, "tanh(k1 * s3) / tanh(k1)", -1, 2},
    };
    p.knobs[0] = 3.0f;   // k1 drive
    p.knobs[1] = 36.0f;  // k2 drop depth in semitones
    p.knobs[2] = 25.0f;  // k3 drop speed
    p.knobs[3] = 7.0f;   // k4 decay
    return p;
}

PatchDef bassPatch() {
    PatchDef p;
    p.name = "bass";
    p.slots = {
        {Role::Pitch, "0.08 * sin(tau * 5 * t) * min(t, 1)"},                       // s1: delayed vibrato
        {Role::Amp, "min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 20))"},   // s2
        {Role::Osc, "0.7 * (2 * ph - 1) + 0.3 * sin(tau * ph)", 0},                  // s3: saw plus sine, pitch source s1
        // s4: soft drive (k1 = 1.5); 2x plus ADAA keeps the shaper's own aliasing at the measurement floor (more drive or high notes: 4x)
        {Role::Shaper, "tanh(k1 * s3)", -1, 2},
        // s5: cutoff in semitones above the note: 12 base + velocity + a sweep that decays from k2 down to 0
        {Role::Filter, "12 + k4 * vel + k2 * exp(-t * k3)"},
    };
    p.knobs[0] = 1.5f;     // k1 drive
    p.knobs[1] = 36.0f;    // k2 envelope amount in semitones
    p.knobs[2] = 6.0f;     // k3 envelope speed
    p.knobs[3] = 12.0f;    // k4 velocity to cutoff in semitones
    p.filterResonance = 0.35f;
    return p;
}

PatchDef padPatch() {
    PatchDef p;
    p.name = "pad";
    p.slots = {
        {Role::Pitch, "0.03 * sin(tau * 0.3 * t)"},                                         // s1: slow drift
        {Role::Amp, "clamp(t * 0.8, 0, 1) * (gate + (1 - gate) * exp(-t_off * 3))"},       // s2
        {Role::Osc, "0.5 * sin(tau * ph) + 0.3 * sin(2 * tau * ph) + 0.2 * (2 * ph - 1)", 0},  // s3, pitch source s1
        // s4: cutoff in semitones above the note: slow sine sweep around k1 with depth k2 (keytracked)
        {Role::Filter, "k1 + k2 * sin(tau * k3 * t)"},
    };
    p.knobs[0] = 44.0f;    // k1 cutoff center in semitones above the note
    p.knobs[1] = 14.0f;    // k2 sweep depth in semitones
    p.knobs[2] = 0.2f;     // k3 sweep rate
    p.unison = 4;
    p.unisonDetuneCents = 14.0f;
    p.unisonWidth = 0.8f;
    p.filterResonance = 0.15f;
    return p;
}

std::vector<PatchDef> referencePatches() { return {kickPatch(), bassPatch(), padPatch()}; }

const PatchDef* findPatch(const std::vector<PatchDef>& patches, const std::string& name) {
    for (const auto& p : patches)
        if (p.name == name) return &p;
    return nullptr;
}

}  // namespace sqn
