// The part of the dice ("Wuerfel", docs/SPEC-wuerfel-v0.1.md) that lives in the patch: where the last throw came from
// (file field `dice`) and what is locked (file field `locks`). Neither changes the sound (SPEC section 12).
#pragma once

#include <cstdint>
#include <vector>

namespace sqn {

// Raised with every change of a recipe, a number or a rule of the dice (same seed, other patch).
inline constexpr int kDiceVersion = 1;
inline constexpr uint64_t kDiceSeedMask = (1ull << 40) - 1;  // a seed has 40 bits: 8 characters (dice.h)

// The numbers are part of the generator: append only, never renumber.
enum class DiceType : uint8_t { Kick = 1, Bass = 2, Arp = 3, Pad = 4, Stab = 5, Melody = 6, Fx = 7 };
inline constexpr int kDiceTypeCount = 7;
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
