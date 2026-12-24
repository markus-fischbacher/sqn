// The part of the dice ("Wuerfel", docs/SPEC-wuerfel-v0.1.md) that lives in the patch: where the last throw came from
// (file field `dice`) and what is locked (file field `locks`). Neither changes the sound (SPEC section 12).
#pragma once

#include <cstdint>
#include <vector>

namespace sqn {

// Raised with every change of a recipe, a number or a rule of the dice (same seed, other patch). A change that touches
// the recipe of one type only raises the version of that type (diceVersionOf), so that the seeds of the others stay.
inline constexpr int kDiceVersion = 1;
inline constexpr int kDiceArpVersion = 2;  // the arp of 24.12.2026 (rhythms, figures, accents)
inline constexpr uint64_t kDiceSeedMask = (1ull << 40) - 1;  // a seed has 40 bits: 8 characters (dice.h)

// The numbers are part of the generator: append only, never renumber. 6 was the melody type, dropped after listening
// before it was released; it stays unused.
enum class DiceType : uint8_t { Kick = 1, Bass = 2, Arp = 3, Pad = 4, Stab = 5, Fx = 7 };
inline constexpr DiceType kDiceTypes[] = {DiceType::Kick, DiceType::Bass, DiceType::Arp, DiceType::Pad, DiceType::Stab, DiceType::Fx};
inline constexpr int kDiceTypeCount = static_cast<int>(sizeof kDiceTypes / sizeof kDiceTypes[0]);
constexpr bool isDiceType(int number) {
    for (const DiceType t : kDiceTypes)
        if (static_cast<int>(t) == number) return true;
    return false;
}
// The word of a type in a patch file and as preset category.
constexpr const char* diceTypeKey(DiceType t) {
    switch (t) {
        case DiceType::Kick: return "kick";
        case DiceType::Bass: return "bass";
        case DiceType::Arp: return "arp";
        case DiceType::Pad: return "pad";
        case DiceType::Stab: return "stab";
        case DiceType::Fx: return "fx";
    }
    return "";
}
constexpr int diceVersionOf(DiceType t) { return t == DiceType::Arp ? kDiceArpVersion : kDiceVersion; }
enum class DiceMode : uint8_t { New = 0, Mutate = 1 };                   // "Neu wuerfeln" / "Mutieren"

struct DiceInfo {
    bool present = false;  // false: the patch was never diced, nothing is saved
    int version = kDiceVersion;
    DiceType type = DiceType::Kick;
    uint64_t seed = 0;
    DiceMode mode = DiceMode::New;
    int strengthNew = 50, strengthMutate = 30;  // 0 (similar) .. 100 (wild)
    bool operator==(const DiceInfo&) const = default;
};

// Explicit locks of the user. What is locked along with them is computed (dice.h effectiveDiceLocks).
struct DiceLocks {
    std::vector<uint32_t> slots;  // SlotIds, sorted, unique. May name a removed slot (undo); not saved then.
    std::vector<int> knobs;       // 0-based pool knobs, sorted, unique
    bool empty() const { return slots.empty() && knobs.empty(); }
    bool operator==(const DiceLocks&) const = default;
};

}  // namespace sqn
