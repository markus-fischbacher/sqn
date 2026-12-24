#include "dice_recipes.h"

namespace sqn::dice {

namespace {

// REL(k) of the spec: the release after the key is let go.
std::string rel(const char* k) { return std::string("(gate + (1 - gate) * exp(-t_off * ") + k + "))"; }

Recipe kick() {
    Recipe r{DiceType::Kick, {}};
    const KnobSpec k1{1, "Drop-Tiefe", "Drop depth", 18, 48, 1, 4, 10, false};
    r.roles.push_back({Role::Pitch, 102, {
        {"{k1} * exp(-(t * {k2})^2)", 3, false, {k1, {2, "Drop-Tempo", "Drop speed", 15, 45, 1, 0, 0, false}}},
        {"{k1} * exp(-t * {k2})", 2, false, {k1, {2, "Drop-Tempo", "Drop speed", 20, 60, 1, 0, 0, false}}},
    }});
    r.roles.push_back({Role::Amp, 103, {
        {"exp(-max(t - {k3}, 0) * {k4}) * " + rel("60"), 1, false,
         {{3, "Haltezeit", "Hold", 0, 80, 1000, 0, 0, false}, {4, "Abfall", "Decay", 50, 140, 10, 2, 40, true}}},
    }});
    r.roles.push_back({Role::Osc, 104, {
        {"sin(tau * ph)", 3, false, {}},
        {"sin(tau * ph + {k5} * exp(-t * 40) * sin(2 * tau * ph))", 2, false, {{5, "Klick", "Click", 2, 20, 10, 1, 10, false}}},
        {"0.85 * sin(tau * ph) + 0.15 * tri(ph)", 1, false, {}},
    }});
    r.roles.push_back({Role::Shaper, 105, {
        {"tanh({k6} * x) / tanh({k6})", 3, false, {{6, "Drive", "Drive", 10, 80, 10, 3, 30, false}}},
        {"clamp({k6} * x, -1, 1)", 1, true, {{6, "Drive", "Drive", 10, 30, 10, 3, 30, false}}},
        {"", 1, true, {}},
    }, 2});
    return r;
}

Recipe bass() {
    Recipe r{DiceType::Bass, {}};
    r.voiceMode = 1;
    r.resonanceLo = 10, r.resonanceHi = 55;
    r.roles.push_back({Role::Pitch, 102, {
        {"", 2, false, {}},
        {"{k1} * sin(tau * {k2} * t) * min(t, 1)", 1, false,
         {{1, "Vibrato", "Vibrato", 30, 150, 1000, 0, 0, false}, {2, "Vib-Tempo", "Vib rate", 40, 60, 10, 0, 0, false}}},
        {"{k3} * exp(-t * {k4})", 1, false,
         {{3, "Anschub", "Push", 3, 12, 1, 0, 0, false}, {4, "Anschub-Zeit", "Push time", 30, 60, 1, 0, 0, false}}},
    }});
    const KnobSpec release{6, "Loslassen", "Release", 15, 40, 1, 2, 10, true};
    r.roles.push_back({Role::Amp, 103, {
        {"min(t * {k5}, 1) * " + rel("{k6}"), 1, false, {{5, "Anstieg", "Attack", 100, 500, 1, 0, 0, false}, release}},
        {"min(t * 500, 1) * ({k7} + (1 - {k7}) * exp(-t * {k8})) * " + rel("{k6}"), 1, false,
         {release, {7, "Sockel", "Floor", 20, 70, 100, 0, 0, false}, {8, "Abfall", "Decay", 30, 120, 10, 2, 40, true}}},
    }});
    const std::vector<KnobSpec> fm = {{11, "FM-St\xC3\xA4rke", "FM amount", 3, 25, 10, 4, 8, false}, {12, "FM-Abfall", "FM decay", 10, 80, 10, 0, 0, false}};
    r.roles.push_back({Role::Osc, 104, {
        {"{k9} * saw(ph) + (1 - {k9}) * sin(tau * ph)", 3, false, {{9, "S\xC3\xA4geanteil", "Saw mix", 30, 80, 100, 0, 0, false}}},
        {"0.6 * sqr(ph, {k10}) + 0.4 * sin(tau * ph)", 2, false, {{10, "Pulsbreite", "Width", 25, 50, 100, 0, 0, false}}},
        {"sin(tau * ph + {k11} * exp(-t * {k12}) * sin(tau * ph * 1.0))", 1, false, fm},
        {"sin(tau * ph + {k11} * exp(-t * {k12}) * sin(tau * ph * 2.0))", 1, false, fm},
        {"0.55 * sin(tau * ph) + 0.3 * sin(2 * tau * ph) + 0.15 * sin(3 * tau * ph)", 1, false, {}},
    }});
    r.roles.push_back({Role::Shaper, 105, {{"tanh({k13} * x)", 1, false, {{13, "Drive", "Drive", 10, 40, 10, 3, 10, false}}}}, 2});
    r.roles.push_back({Role::Filter, 106, {
        {"{k14} + {k15} * vel + {k16} * exp(-t * {k17})", 1, false,
         {{14, "Grundfilter", "Base cutoff", 6, 24, 1, 1, 9, false}, {15, "Anschlag", "Velocity", 0, 18, 1, 0, 0, false},
          {16, "Filterhub", "Env depth", 6, 42, 1, 0, 0, false}, {17, "Filterzeit", "Env time", 30, 120, 10, 0, 0, false}}},
    }});
    return r;
}

Recipe arp(int toneCount) {
    Recipe r{DiceType::Arp, {}};
    r.resonanceLo = 10, r.resonanceHi = 50;
    // Note pattern: four steps A B C D, chosen by the number of tones of the scale (the dice never changes the scale).
    const std::array<const char*, 4> tones = toneCount == 12  ? std::array<const char*, 4>{"0", "3", "7", "12"}
                                             : toneCount == 7 ? std::array<const char*, 4>{"0", "2", "4", "7"}
                                             : toneCount == 5 ? std::array<const char*, 4>{"0", "2", "3", "5"}
                                                              : std::array<const char*, 4>{"0", "1", "2", "3"};
    // Orders, one weight each: up ABCD, down DCBA, up-down ABCDCB, skip ACBD.
    const std::vector<std::vector<int>> orders = {{0, 1, 2, 3}, {3, 2, 1, 0}, {0, 1, 2, 3, 2, 1}, {0, 2, 1, 3}};
    RolePool notes{Role::NoteIndex, 108, {}};
    for (const std::vector<int>& o : orders) {
        const std::string n = std::to_string(o.size());
        const std::string i = "mod(floor(beat * {R}), " + n + ")";
        std::string f;
        for (size_t s = 0; s + 1 < o.size(); ++s) f += "select(" + i + " < " + std::to_string(s + 1) + ", " + tones[static_cast<size_t>(o[s])] + ", ";
        f += tones[static_cast<size_t>(o.back())];
        f.append(o.size() - 1, ')');
        notes.variants.push_back({std::move(f), 1, false, {}});
    }
    r.roles.push_back(std::move(notes));
    r.roles.push_back({Role::Gate, 101, {
        {"floor(mod(floor(beat * {R}), 16) * {k1} / 16) - floor((mod(floor(beat * {R}), 16) - 1) * {k1} / 16)", 1, false,
         {{1, "Dichte", "Density", 5, 16, 1, 4, 3, false}}},
    }});
    r.roles.push_back({Role::Amp, 103, {
        {"min(frac(beat * {R}) * 200, 1) * clamp(({k2} - frac(beat * {R})) * 30, 0, 1) * exp(-frac(beat * {R}) * {k3}) * " + rel("30"), 1, false,
         {{2, "Notenl\xC3\xA4nge", "Note length", 45, 95, 100, 2, 20, false}, {3, "Abfall", "Decay", 10, 60, 10, 0, 0, false}}},
    }});
    r.roles.push_back({Role::Osc, 104, {
        {"0.45 * (sin(tau * ph) + 0.5 * sin(2 * tau * ph) + 0.33 * sin(3 * tau * ph) + 0.25 * sin(4 * tau * ph))", 2, false, {}},
        {"0.6 * sqr(ph, {k4})", 1, false, {{4, "Pulsbreite", "Width", 20, 50, 100, 0, 0, false}}},
        {"0.9 * tri(ph) + 0.1 * sin(3 * tau * ph)", 2, false, {}},
        {"0.6 * saw(ph) + 0.3 * sin(tau * ph)", 1, false, {}},
    }});
    r.roles.push_back({Role::Filter, 106, {
        {"{k5} + {k6} * exp(-frac(beat * {R}) * {k7})", 1, false,
         {{5, "Grundfilter", "Base cutoff", 6, 24, 1, 0, 0, false}, {6, "Filterhub", "Env depth", 12, 48, 1, 1, 12, false},
          {7, "Filterzeit", "Env time", 40, 160, 10, 0, 0, false}}},
    }});
    return r;
}

Recipe pad() {
    Recipe r{DiceType::Pad, {}};
    r.unisonLo = 2, r.unisonHi = 4;
    r.detuneLo = 6, r.detuneHi = 20;
    r.widthLo = 50, r.widthHi = 100;
    r.resonanceLo = 5, r.resonanceHi = 35;
    r.roles.push_back({Role::Pitch, 102, {
        {"{k1} * sin(tau * {k2} * t)", 1, false, {{1, "Vibrato", "Vibrato", 0, 80, 1000, 0, 0, false}, {2, "Vib-Tempo", "Vib rate", 2, 50, 10, 0, 0, false}}},
    }});
    r.roles.push_back({Role::Amp, 103, {
        {"0.35 * clamp(t * {k3}, 0, 1) * " + rel("{k4}"), 1, false,
         {{3, "Anstieg", "Attack", 5, 30, 10, 0, 0, false}, {4, "Loslassen", "Release", 15, 40, 10, 2, 10, true}}},
    }});
    r.roles.push_back({Role::Osc, 104, {
        {"0.5 * sin(tau * ph) + 0.3 * sin(2 * tau * ph) + 0.2 * saw(ph)", 3, false, {}},
        {"0.7 * tri(ph) + 0.3 * sin(2 * tau * ph)", 2, false, {}},
        {"0.5 * sqr(ph, 0.5 + {k5} * sin(tau * {k6} * t)) + 0.3 * sin(tau * ph)", 2, false,
         {{5, "Schweb-Tiefe", "PWM depth", 5, 35, 100, 0, 0, false}, {6, "Schweb-Tempo", "PWM rate", 1, 10, 10, 0, 0, false}}},
        {"sin(tau * ph + {k7} * (0.5 + 0.5 * sin(tau * {k8} * t)) * sin(2 * tau * ph))", 1, true,
         {{7, "Glanz", "Shine", 2, 15, 10, 0, 0, false}, {8, "Glanz-Tempo", "Shine rate", 5, 50, 100, 0, 0, false}}},
    }});
    r.roles.push_back({Role::Filter, 106, {
        {"{k9} + {k10} * sin(tau * {k11} * t)", 1, false,
         {{9, "Grundfilter", "Base cutoff", 30, 54, 1, 1, 10, false}, {10, "Filterwelle", "Sweep", 0, 18, 1, 4, 9, false},
          {11, "Wellentempo", "Sweep rate", 5, 60, 100, 0, 0, false}}},
    }});
    return r;
}

// The three types of SPEC-wuerfel section 19. Recipe numbers are the places of the knobs, as above.
Recipe stab() {
    Recipe r{DiceType::Stab, {}};
    r.unisonLo = 2, r.unisonHi = 4;
    r.detuneLo = 10, r.detuneHi = 30;
    r.widthLo = 50, r.widthHi = 100;
    r.resonanceLo = 10, r.resonanceHi = 60;
    r.roles.push_back({Role::Pitch, 102, {
        {"", 2, false, {}},
        {"{k1} * exp(-t * {k2})", 1, false, {{1, "Anschub", "Push", 3, 12, 1, 0, 0, false}, {2, "Anschub-Zeit", "Push time", 40, 90, 1, 0, 0, false}}},
    }});
    const KnobSpec release{4, "Loslassen", "Release", 20, 50, 1, 0, 0, false};
    r.roles.push_back({Role::Amp, 103, {
        {"0.4 * min(t * 500, 1) * exp(-t * {k3}) * " + rel("{k4}"), 3, false, {{3, "Abfall", "Decay", 40, 110, 10, 2, 20, true}, release}},
        {"0.35 * min(t * 500, 1) * clamp(({k5} - t) * 40, 0, 1) * " + rel("{k4}"), 2, false, {release, {5, "Dauer", "Duration", 10, 35, 100, 2, 8, false}}},
    }});
    r.roles.push_back({Role::Osc, 104, {
        {"{k6} * saw(ph) + (1 - {k6}) * saw(ph * 2)", 3, false, {{6, "Oktav-Anteil", "Octave blend", 40, 90, 100, 0, 0, false}}},
        {"0.6 * sqr(ph, {k7}) + 0.4 * saw(ph)", 2, false, {{7, "Pulsbreite", "Width", 20, 50, 100, 0, 0, false}}},
        {"0.4 * (sin(tau * ph) + 0.7 * sin(2 * tau * ph) + 0.5 * sin(4 * tau * ph) + 0.3 * sin(8 * tau * ph))", 2, false, {}},
        {"sin(tau * ph + {k8} * exp(-t * {k9}) * sin(tau * ph * 2.0))", 2, false,
         {{8, "FM-St\xC3\xA4rke", "FM amount", 10, 40, 10, 0, 0, false}, {9, "FM-Abfall", "FM decay", 30, 120, 10, 0, 0, false}}},
        {"0.7 * saw(ph)", 1, false, {}},
    }});
    r.roles.push_back({Role::Shaper, 105, {
        {"tanh({k10} * x) / tanh({k10})", 3, false, {{10, "Drive", "Drive", 10, 40, 10, 3, 10, false}}},
        {"", 1, false, {}},
    }, 2});
    r.roles.push_back({Role::Filter, 106, {
        {"{k11} + {k12} * vel + {k13} * exp(-t * {k14})", 1, false,
         {{11, "Grundfilter", "Base cutoff", 18, 40, 1, 1, 10, false}, {12, "Anschlag", "Velocity", 0, 18, 1, 0, 0, false},
          {13, "Filterhub", "Env depth", 12, 48, 1, 4, 12, false}, {14, "Filterzeit", "Env time", 50, 200, 10, 0, 0, false}}},
    }});
    return r;
}

Recipe melody(int toneCount) {
    Recipe r{DiceType::Melody, {}};
    r.voiceMode = 1;
    r.unisonLo = 1, r.unisonHi = 2;
    r.detuneLo = 5, r.detuneHi = 15;
    r.widthLo = 30, r.widthHi = 80;
    r.resonanceLo = 10, r.resonanceHi = 45;
    r.rasters = {1, 2};  // quarters or eighths
    // Eight steps: the played note (0), then five tones A..E (recipe knobs 1..5, steps of the scale) in a shape that
    // repeats some of them, so that it sounds like a phrase and not like dice.
    constexpr int kShapes[4][8] = {{0, 1, 2, 3, 0, 1, 4, 5}, {0, 1, 0, 2, 0, 1, 3, 4}, {0, 1, 2, 3, 4, 3, 2, 1}, {0, 0, 1, 2, 3, 3, 4, 5}};
    static constexpr const char* kDe[] = {"Ton A", "Ton B", "Ton C", "Ton D", "Ton E"};
    static constexpr const char* kEn[] = {"Note A", "Note B", "Note C", "Note D", "Note E"};
    RolePool notes{Role::NoteIndex, 108, {}};
    for (const auto& shape : kShapes) {
        std::string f;
        std::array<bool, 6> used{};
        auto tone = [](int t) { return t == 0 ? std::string("0") : "{k" + std::to_string(t) + "}"; };
        for (int s = 0; s < 7; ++s) f += "select(mod(floor(beat * {R}), 8) < " + std::to_string(s + 1) + ", " + tone(shape[s]) + ", ";
        f += tone(shape[7]);
        f.append(7, ')');
        for (const int t : shape) used[static_cast<size_t>(t)] = true;
        // In the chromatic scale a step is a semitone: the tones are spread to 0, 2, 5, 7, 10, 12 (no wrong notes).
        if (toneCount == 12) f = "round(round(" + f + ") * 2.4)";
        Variant v{std::move(f), 1, false, {}};
        for (int t = 1; t <= 5; ++t)
            if (used[static_cast<size_t>(t)]) v.knobs.push_back({t, kDe[t - 1], kEn[t - 1], -1, 5, 1, 0, 0, false});
        notes.variants.push_back(std::move(v));
    }
    r.roles.push_back(std::move(notes));
    r.roles.push_back({Role::Gate, 101, {
        {"floor(mod(floor(beat * {R}), 8) * {k6} / 8) - floor((mod(floor(beat * {R}), 8) - 1) * {k6} / 8)", 1, false,
         {{6, "Dichte", "Density", 4, 8, 1, 4, 2, false}}},
    }});
    r.roles.push_back({Role::Pitch, 102, {
        {"", 1, false, {}},
        {"{k7} * sin(tau * {k8} * t) * min(t, 1)", 2, false,
         {{7, "Vibrato", "Vibrato", 50, 150, 1000, 0, 0, false}, {8, "Vib-Tempo", "Vib rate", 45, 65, 10, 0, 0, false}}},
    }});
    const KnobSpec length{9, "Notenl\xC3\xA4nge", "Note length", 60, 95, 100, 2, 15, false};
    r.roles.push_back({Role::Amp, 103, {
        {"min(frac(beat * {R}) * 100, 1) * clamp(({k9} - frac(beat * {R})) * 20, 0, 1) * " + rel("30"), 2, false, {length}},
        {"min(frac(beat * {R}) * 100, 1) * clamp(({k9} - frac(beat * {R})) * 20, 0, 1) * exp(-frac(beat * {R}) * {k10}) * " + rel("30"), 1, false,
         {length, {10, "Abfall", "Decay", 10, 40, 10, 0, 0, false}}},
    }});
    r.roles.push_back({Role::Osc, 104, {
        {"{k11} * saw(ph) + (1 - {k11}) * sin(tau * ph)", 2, false, {{11, "S\xC3\xA4geanteil", "Saw mix", 40, 90, 100, 0, 0, false}}},
        {"0.6 * sqr(ph, 0.5 + {k12} * sin(tau * 0.7 * t))", 2, false, {{12, "Schweb-Tiefe", "PWM depth", 10, 35, 100, 0, 0, false}}},
        {"sin(tau * ph + {k13} * sin(tau * ph * 2.0))", 1, false, {{13, "FM-St\xC3\xA4rke", "FM amount", 5, 25, 10, 0, 0, false}}},
        {"0.7 * tri(ph) + 0.3 * sin(2 * tau * ph)", 2, false, {}},
    }});
    r.roles.push_back({Role::Shaper, 105, {
        {"tanh({k14} * x)", 1, false, {{14, "Drive", "Drive", 10, 30, 10, 3, 10, false}}},
        {"", 1, false, {}},
    }, 2});
    r.roles.push_back({Role::Filter, 106, {
        {"{k15} + {k16} * exp(-frac(beat * {R}) * {k17})", 1, false,
         {{15, "Grundfilter", "Base cutoff", 18, 42, 1, 1, 10, false}, {16, "Filterhub", "Env depth", 6, 36, 1, 0, 0, false},
          {17, "Filterzeit", "Env time", 30, 120, 10, 0, 0, false}}},
    }});
    return r;
}

// Every amp ends at {k3} seconds (at most 4), held key or not: an effect sound is over when it is over.
Recipe fx() {
    Recipe r{DiceType::Fx, {}};
    r.unisonLo = 1, r.unisonHi = 3;
    r.detuneLo = 5, r.detuneHi = 30;
    r.widthLo = 30, r.widthHi = 100;
    r.resonanceLo = 10, r.resonanceHi = 70;
    const KnobSpec range{1, "Hub", "Range", 12, 48, 1, 4, 12, false};
    const KnobSpec length{3, "Dauer", "Duration", 10, 40, 10, 2, 10, false};
    r.roles.push_back({Role::Pitch, 102, {
        {"{k1} * clamp(t / {k3}, 0, 1)^2", 1, false, {range, length}},
        {"{k1} * (1 - clamp(t / {k3}, 0, 1))^2", 1, false, {range, length}},
        {"{k1} * exp(-t * {k2})", 1, false, {range, {2, "Tempo", "Speed", 40, 200, 10, 0, 0, false}}},
        {"{k1} * sin(tau * {k4} * t)", 1, false, {range, {4, "Wackeltempo", "Wobble rate", 10, 120, 10, 0, 0, false}}},
        {"{k1} * floor(clamp(t / {k3}, 0, 1) * {k5}) / {k5}", 1, false, {range, length, {5, "Stufen", "Steps", 4, 16, 1, 0, 0, false}}},
    }});
    r.roles.push_back({Role::Amp, 103, {
        {"0.6 * min(t * 200, 1) * (0.15 + 0.85 * clamp(t / {k3}, 0, 1)) * clamp(({k3} - t) * 8, 0, 1) * " + rel("12"), 2, false, {length}},
        {"0.6 * min(t * 500, 1) * exp(-t * 3 / {k3}) * clamp(({k3} - t) * 4, 0, 1) * " + rel("12"), 2, false, {length}},
        {"0.6 * min(t * 200, 1) * (0.55 + 0.45 * sin(tau * {k6} * t)) * clamp(({k3} - t) * 4, 0, 1) * " + rel("12"), 1, false,
         {length, {6, "Puls-Tempo", "Pulse rate", 20, 160, 10, 0, 0, false}}},
    }});
    r.roles.push_back({Role::Osc, 104, {
        {"0.7 * sin(tau * ph) + 0.3 * sin(3 * tau * ph)", 1, false, {}},
        {"0.6 * saw(ph) + 0.3 * saw(ph * 2)", 2, false, {}},
        {"0.6 * sqr(ph, {k7})", 1, false, {{7, "Pulsbreite", "Width", 20, 50, 100, 0, 0, false}}},
        {"sin(tau * ph + {k8} * sin(tau * {k9} * t))", 2, false,
         {{8, "FM-St\xC3\xA4rke", "FM amount", 10, 60, 10, 0, 0, false}, {9, "FM-Tempo", "FM rate", 30, 600, 1, 0, 0, false}}},
        {"sin(tau * ph) * sin(tau * {k10} * t)", 1, false, {{10, "Ring-Tempo", "Ring rate", 30, 400, 1, 0, 0, false}}},
    }});
    const KnobSpec drive{11, "Drive", "Drive", 10, 40, 10, 3, 10, false};
    r.roles.push_back({Role::Shaper, 105, {
        {"tanh({k11} * x) / tanh({k11})", 2, false, {drive}},
        {"sin({k11} * x)", 1, false, {drive}},
        {"", 1, false, {}},
    }, 2});
    const KnobSpec base{12, "Grundfilter", "Base cutoff", 18, 42, 1, 1, 10, false};
    const KnobSpec sweep{13, "Filterhub", "Env depth", 24, 60, 1, 0, 0, false};
    r.roles.push_back({Role::Filter, 106, {
        {"{k12} + {k13} * clamp(t / {k3}, 0, 1)", 2, false, {base, sweep, length}},
        {"{k12} + {k13} * (1 - clamp(t / {k3}, 0, 1))", 2, false, {base, sweep, length}},
        {"{k12} + {k13} * (0.5 + 0.5 * sin(tau * {k14} * t))", 1, false, {base, sweep, {14, "Wellentempo", "Sweep rate", 5, 80, 10, 0, 0, false}}},
    }});
    return r;
}

bool digit(char c) { return c >= '0' && c <= '9'; }

// Matches `text` against the template with the raster filled in; a placeholder takes any pool knob, the same one each time.
bool matchText(std::string_view templ, int raster, std::string_view text, std::array<int, kNumKnobs + 1>& knobs) {
    knobs.fill(0);
    size_t i = 0, j = 0;
    while (i < templ.size()) {
        if (templ[i] != '{') {
            if (j >= text.size() || text[j] != templ[i]) return false;
            ++i, ++j;
        } else if (templ[i + 1] == 'R') {
            if (j >= text.size() || text[j] != static_cast<char>('0' + raster)) return false;
            i += 3, ++j;
        } else {
            int number = 0;
            for (i += 2; templ[i] != '}'; ++i) number = number * 10 + (templ[i] - '0');
            ++i;
            if (j + 1 >= text.size() || text[j] != 'k' || !digit(text[j + 1]) || text[j + 1] == '0') return false;
            int k = 0;
            for (++j; j < text.size() && digit(text[j]) && k <= kNumKnobs; ++j) k = k * 10 + (text[j] - '0');
            if (k > kNumKnobs) return false;
            int& slot = knobs[static_cast<size_t>(number)];
            if (slot != 0 && slot != k) return false;
            slot = k;
        }
    }
    return j == text.size();
}

}  // namespace

Recipe recipe(DiceType type, int toneCount) {
    switch (type) {
        case DiceType::Kick: return kick();
        case DiceType::Bass: return bass();
        case DiceType::Arp: return arp(toneCount);
        case DiceType::Pad: return pad();
        case DiceType::Stab: return stab();
        case DiceType::Melody: return melody(toneCount);
        case DiceType::Fx: return fx();
    }
    return kick();
}

std::string expand(const std::string& t, int raster, const std::array<int, kNumKnobs + 1>& knobs) {
    std::string out;
    out.reserve(t.size());
    for (size_t i = 0; i < t.size();) {
        if (t[i] != '{') {
            out += t[i++];
        } else if (t[i + 1] == 'R') {
            out += std::to_string(raster);
            i += 3;
        } else {
            int number = 0;
            for (i += 2; t[i] != '}'; ++i) number = number * 10 + (t[i] - '0');
            ++i;
            out += "k" + std::to_string(knobs[static_cast<size_t>(number)]);
        }
    }
    return out;
}

std::vector<Recipe> allToneRecipes(DiceType type) {
    if (type != DiceType::Arp && type != DiceType::Melody) return {recipe(type, 12)};
    return {recipe(type, 12), recipe(type, 7), recipe(type, 5), recipe(type, 3)};
}

std::optional<Match> match(const std::vector<Recipe>& recipes, Role role, std::string_view formula) {
    for (const Recipe& r : recipes)
        for (const RolePool& p : r.roles) {
            if (p.role != role) continue;
            for (size_t v = 0; v < p.variants.size(); ++v) {
                const std::string& t = p.variants[v].formula;
                if (t.empty()) continue;
                const bool grid = t.find("{R}") != std::string::npos;
                for (int raster : r.rasters) {
                    Match m;
                    if (matchText(t, raster, formula, m.knobs)) {
                        m.pool = &p;
                        m.variant = static_cast<int>(v);
                        m.raster = grid ? raster : 0;
                        return m;
                    }
                    if (!grid) break;
                }
            }
        }
    return std::nullopt;
}

}  // namespace sqn::dice
