#include "dice_recipes.h"

#include <iterator>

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

// The rhythms of the arp, one bar of sixteenths each: {A} {B} {D} in its formulas. With s the sixteenth of the bar,
// floor((A s + B) / D) is the number of steps that have sounded before s, and s sounds when that number goes up. There
// are no loops or states in the language, so the rhythm has to be one that such a formula can count.
struct ArpRhythm {
    int a, b, d;
};
constexpr ArpRhythm kArpRhythms[] = {
    {1, 0, 1},  // sixteenths  xxxx xxxx xxxx xxxx
    {3, 1, 4},  // gallop      x.xx x.xx x.xx x.xx
    {3, 0, 4},  // off-beats   .xxx .xxx .xxx .xxx
    {3, 5, 8},  // 3-3-2       x..x ..x. x..x ..x.
    {1, 2, 3},  // dotted      x..x ..x. .x.. x..x
};

// The arp (spec 5.3): sixteenths, two bars of 4/4, locked to the song. The gate picks the sounding steps, the note index
// counts the steps that have sounded in this bar, so the figure stays whole in every rhythm and starts on the played key.
Recipe arp(int toneCount) {
    Recipe r{DiceType::Arp, {}};
    r.resonanceLo = 20, r.resonanceHi = 60;
    r.rhythms = static_cast<int>(std::size(kArpRhythms));

    const std::string step = "mod(floor(beat * 4), 16)";  // the sixteenth of the bar
    const std::string count = "floor(({A} * " + step + " + {B}) / {D})";
    const std::string gate = "floor(({A} * (" + step + " + 1) + {B}) / {D}) - " + count;

    // Chord tones 0..3 = root, third, fifth, octave as steps of the scale, chosen by its number of tones (the dice never
    // changes the scale). Chromatic: root, fifth, octave, fifth above: no third, so that a held chord never gets a major
    // and a minor third at once.
    auto tone = [&](const std::string& i) {
        if (toneCount == 12) return "7 * (" + i + ") - 2 * floor((" + i + ") / 2)";  // 0 7 12 19
        if (toneCount == 7) return "floor((" + i + ") * 7 / 3)";                       // 0 2 4 7
        if (toneCount == 5) return "round((" + i + ") * 5 / 3)";                       // 0 2 3 5
        return i;                                                                       // 0 1 2 3
    };
    // Figures over the chord tones, all starting on the root: up, up and down, octave jumps, 1-5-8-5, pedal on top.
    const std::string figures[] = {
        "mod(" + count + ", 4)",
        "3 - abs(mod(" + count + ", 6) - 3)",
        "select(mod(" + count + ", 2) < 0.5, mod(" + count + ", 4), 3)",
        "select(mod(" + count + ", 4) < 0.5, 0, 3 - abs(mod(" + count + ", 4) - 2))",
        "select(mod(" + count + ", 2) < 0.5, floor(mod(" + count + ", 6) / 2), 3)",
    };
    // The arc over two bars: the last {k8} beats of the second bar are an octave higher.
    const std::string lift = " + " + std::to_string(toneCount) + " * (mod(floor(beat * 4), 32) > 31.5 - 4 * min(round({k8}), 3))";
    // The two choices by a knob are in tenths around their thresholds: a narrow range of whole numbers would be pulled to
    // its middle below full strength (spec 2.2) and give the same choice every time.
    const KnobSpec arc{8, "Bogen", "Arc", 5, 35, 10, 0, 0, false};
    RolePool notes{Role::NoteIndex, 108, {}};
    for (const std::string& figure : figures) notes.variants.push_back({tone(figure) + lift, 1, false, {arc}});
    r.roles.push_back(std::move(notes));
    r.roles.push_back({Role::Gate, 101, {{gate, 1, false, {}}}});

    // Accents repeat with the bar (knob k1, read by level and filter): on the beats, 3-3-2, or on the off-beats.
    const std::string accent = "select({k1} < 1.5, mod(" + step + ", 4) < 0.5, select({k1} < 2.5, mod(mod(" + step + ", 8), 3) < 0.5, abs(mod(" + step + ", 4) - 2) < 0.5))";
    const KnobSpec pattern{1, "Akzent-Muster", "Accent pattern", 0, 40, 10, 0, 0, false};
    r.roles.push_back({Role::Amp, 103, {
        {"0.5 * min(frac(beat * 4) * 200, 1) * clamp(({k2} - frac(beat * 4)) * 30, 0, 1) * exp(-frac(beat * 4) * {k3}) * (1 - {k9} * (1 - " + accent + ")) * " + rel("30"), 1, false,
         {pattern, {2, "Notenl\xC3\xA4nge", "Note length", 50, 90, 100, 2, 20, false}, {3, "Abfall", "Decay", 15, 40, 10, 0, 0, false},
          {9, "Akzent", "Accent", 25, 60, 100, 3, 15, false}}},
    }});
    r.roles.push_back({Role::Osc, 104, {
        {"0.6 * blsaw(ph) + 0.25 * sin(tau * ph)", 3, false, {}},
        {"0.4 * (blsaw(ph) + blsaw(phasor(freq * 1.007) + 0.5))", 3, false, {}},
        {"0.5 * blsqr(ph, {k4})", 2, false, {{4, "Pulsbreite", "Width", 20, 50, 100, 0, 0, false}}},
        {"0.45 * blsaw(ph) + 0.3 * blsqr(phasor(freq * 2.0), 0.5)", 2, false, {}},
        {"0.5 * (sin(tau * ph) + 0.5 * sin(2 * tau * ph) + 0.33 * sin(3 * tau * ph))", 1, true, {}},
    }});
    r.roles.push_back({Role::Shaper, 105, {
        {"tanh({k11} * x) / tanh({k11})", 3, false, {{11, "Drive", "Drive", 10, 30, 10, 3, 10, false}}},
        {"", 1, false, {}},
    }, 2});
    r.roles.push_back({Role::Filter, 106, {
        {"{k5} + {k6} * exp(-frac(beat * 4) * {k7}) + {k10} * " + accent, 1, false,
         {pattern, {5, "Grundfilter", "Base cutoff", 8, 24, 1, 1, 8, false}, {6, "Filterhub", "Env depth", 24, 48, 1, 0, 0, false},
          {7, "Filterzeit", "Env time", 50, 140, 10, 0, 0, false}, {10, "Akzent-Filter", "Accent cutoff", 6, 18, 1, 4, 6, false}}},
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

// The two types of SPEC-wuerfel section 19. Recipe numbers are the places of the knobs, as above.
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

// The number of a rhythm placeholder ({A}, {B}, {D}) of rhythm `rhythm`; all of them are one digit.
char rhythmDigit(char name, int rhythm) {
    const ArpRhythm& r = kArpRhythms[static_cast<size_t>(rhythm)];
    return static_cast<char>('0' + (name == 'A' ? r.a : name == 'B' ? r.b : r.d));
}

// Matches `text` against the template with the rhythm filled in; {k..} takes any pool knob, the same one each time.
bool matchText(std::string_view templ, int rhythm, std::string_view text, std::array<int, kNumKnobs + 1>& knobs) {
    knobs.fill(0);
    size_t i = 0, j = 0;
    while (i < templ.size()) {
        if (templ[i] != '{') {
            if (j >= text.size() || text[j] != templ[i]) return false;
            ++i, ++j;
        } else if (templ[i + 1] != 'k') {
            if (j >= text.size() || text[j] != rhythmDigit(templ[i + 1], rhythm)) return false;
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
        case DiceType::Fx: return fx();
    }
    return kick();
}

std::string expand(const std::string& t, int rhythm, const std::array<int, kNumKnobs + 1>& knobs) {
    std::string out;
    out.reserve(t.size());
    for (size_t i = 0; i < t.size();) {
        if (t[i] != '{') {
            out += t[i++];
        } else if (t[i + 1] != 'k') {
            out += rhythmDigit(t[i + 1], rhythm);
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
    if (type != DiceType::Arp) return {recipe(type, 12)};
    return {recipe(type, 12), recipe(type, 7), recipe(type, 5), recipe(type, 3)};
}

std::optional<Match> match(const std::vector<Recipe>& recipes, Role role, std::string_view formula) {
    for (const Recipe& r : recipes)
        for (const RolePool& p : r.roles) {
            if (p.role != role) continue;
            for (size_t v = 0; v < p.variants.size(); ++v) {
                const std::string& t = p.variants[v].formula;
                if (t.empty()) continue;
                const bool grid = t.find("{A}") != std::string::npos;
                for (int rhythm = 0; rhythm < (grid ? r.rhythms : 1); ++rhythm) {
                    Match m;
                    if (matchText(t, rhythm, formula, m.knobs)) {
                        m.pool = &p;
                        m.variant = static_cast<int>(v);
                        m.rhythm = grid ? rhythm : -1;
                        return m;
                    }
                }
            }
        }
    return std::nullopt;
}

}  // namespace sqn::dice
