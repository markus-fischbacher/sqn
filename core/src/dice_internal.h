// Shared between the files of the dice core (dice.cpp, dice_new.cpp, dice_mutate.cpp).
#pragma once

#include <string>
#include <string_view>

#include "dice_recipes.h"
#include "sqn/dice.h"

namespace sqn::dice {

// What a formula reads that a lock cares about (names as the parser sees them).
struct Reads {
    std::array<bool, kNumSlots> slots{};
    std::array<bool, kNumMorphs> morphs{};
    bool xy = false;
    std::array<bool, kNumKnobs> knobs{};
    std::array<bool, kNumMacros> macros{};
};
void addReads(std::string_view formula, Reads& out);

// "k<n>" in the patch language of the UI: the name of a recipe knob (cut to the name limit, the recipes stay below it).
ParamDoc knobParam(const KnobSpec& spec, int units, Lang lang);
MacroBinding knobBinding(const KnobSpec& spec, int knob, int units);  // span cut so that value +- span stays in range

void buildNew(const Document& start, const DiceRequest& request, const DiceRandom& rng, DiceCandidate& out);
void mutate(const Document& start, const DiceRequest& request, const DiceRandom& rng, DiceCandidate& out);

// Writes `dice` (type, seed, mode, the strength of this mode) into a finished candidate.
void stampDiceInfo(Document& d, const DiceInfo& before, DiceType type, const DiceRequest& request);
// Unison is cut until unison * 4 <= polyphony (at least 1), so that a chord of four notes stays playable.
double unisonForPolyphony(int unison, double polyphony);

inline Diagnostic diceError(ErrorId id, std::vector<std::string> args = {}) { return makeDiagnostic(id, 0, 1, std::move(args)); }

}  // namespace sqn::dice
