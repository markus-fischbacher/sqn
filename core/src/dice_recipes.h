// The recipes of dice version 1 (docs/SPEC-wuerfel-v0.1.md sections 5 and 19) as data, and the recognition of a formula
// that is still literally one of them (section 6). Every number here is part of the dice version.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sqn/dice.h"

namespace sqn::dice {

struct KnobSpec {
    int number;       // recipe knob k<number>, 1-based
    const char* de;
    const char* en;
    int lo, hi, div;  // range in steps of 1/div
    int macro;        // 1..4, 0 = none
    int span;         // macro span in steps of 1/div
    bool inverted;    // "umgekehrt": lo and hi of the binding swapped
};

struct Variant {
    std::string formula;  // with {k<number>} and the rhythm numbers {A} {B} {D}; empty = "without a slot"
    int weight = 1;
    bool rare = false;    // weight * strength / 50
    std::vector<KnobSpec> knobs;
};

struct RolePool {
    Role role;
    uint32_t drawId;  // number of the choice (spec 2.1)
    std::vector<Variant> variants;
    int oversample = 0;
};

struct Recipe {
    DiceType type;
    std::vector<RolePool> roles;  // in slot order: Note-Index, Gate, Pitch, Amp, Osc, Shaper, Filter
    int voiceMode = 0;            // 0 Poly, 1 Mono
    int unisonLo = 1, unisonHi = 1;
    int detuneLo = 0, detuneHi = 0;     // cents
    int widthLo = 0, widthHi = 0;       // 1/100
    int resonanceLo = 20, resonanceHi = 20;  // 1/100
    int rhythms = 0;                         // number of rhythms a throw draws one of (arp), 0 = none
};

// `toneCount` is the number of tones of the patch's scale (arp note figures); other types ignore it.
Recipe recipe(DiceType type, int toneCount);
inline constexpr uint32_t kRhythmDrawId = 107;

// The formula text: {A} {B} {D} become the numbers of rhythm `rhythm`, {k<n>} becomes k<knobs[n]>.
std::string expand(const std::string& templ, int rhythm, const std::array<int, kNumKnobs + 1>& knobs);

// A slot formula that is literally a variant of the recipe (any knob numbers).
struct Match {
    const RolePool* pool = nullptr;
    int variant = 0;
    int rhythm = -1;  // -1 = the formula has none
    std::array<int, kNumKnobs + 1> knobs{};  // recipe number -> knob number in the formula (1-based), 0 = not there
};
// `recipes`: recipe(type, n) for every tone count, because the scale may have changed since the throw.
std::optional<Match> match(const std::vector<Recipe>& recipes, Role role, std::string_view formula);
std::vector<Recipe> allToneRecipes(DiceType type);

}  // namespace sqn::dice
