// "Turn number into a knob": one number of a slot formula becomes the next free pool knob, without changing the sound.
// JUCE-free, message thread. The UI only asks planNumberKnob() and runs the command it returns (one undo step).
//
// The promise is bit-identical sound, and it is checked, not assumed. Why it is not automatic: the compiler works out
// calculations on fixed numbers once, when it reads the formula (`x^2` becomes `x * x`, `2 * pi` becomes one number), and picks
// the oversampling of a Shaper by the largest number. A knob is read while the sound runs, so some of that changes.
#pragma once

#include <bitset>
#include <optional>
#include <string>
#include <string_view>

#include "commands.h"
#include "document.h"

namespace sqn {

enum class NumberKnobIssue : uint8_t {
    None,
    NoNumber,       // there is no number at that place
    AlreadyKnob,    // the number already has a knob (`knob` says which)
    FormulaError,   // the formula has an error
    NoFreeKnob,     // all 64 knobs are read, bound, locked or were changed by hand
    TooLarge,       // beyond what a knob can hold exactly
    Calculation,    // SQN computes this place differently for a fixed number (exponents 0 to 4, and what follows from them)
    MorphShape,     // a morph node needs both formulas to have the same shape
    TooExpensive,   // the patch would play fewer voices, or no longer fit at all
};

struct NumberKnobPlan {
    NumberKnobIssue issue = NumberKnobIssue::NoNumber;
    int knob = -1;  // 0-based: the new knob (None) or the one the number has (AlreadyKnob)
    float value = 0.0f;
    std::string number;   // the number as typed
    std::string formula;  // the new formula text
    bool pinnedOversampling = false;  // the Shaper keeps the factor it picked until now
    std::optional<Command> command;   // set when issue is None
};

// The number (index from 0, left to right, as scanFormula counts them) at byte `pos` of the text, also directly behind it; -1 = none.
int numberAt(std::string_view formula, size_t pos);

NumberKnobPlan planNumberKnob(const Document& d, SlotId slot, int number);

// The pool knobs a formula (of a slot or a morph control) reads.
std::bitset<kNumKnobs> formulaKnobs(const Document& d);

// The pool knobs nothing reads, nothing drives, nobody locked and nobody has changed (value, name, range).
std::vector<int> freeKnobs(const Document& d);

}  // namespace sqn
