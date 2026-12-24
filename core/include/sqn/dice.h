// The dice core (docs/SPEC-wuerfel-v0.1.md, package 6 of PLAN-phase3): seeded random numbers, "Neu wuerfeln" with the
// recipes of kick, bass, arp, pad, stab, melody and FX, "Mutieren", locks. Classic random with rules, no AI.
//
// Everything here is a pure function of its arguments (no Session, no global state), except diceNewSeed(). Spec section
// 2.2: no std:: distributions, no std:: math apart from floor, no iteration over unordered containers. The same version,
// seed, type, mode, strength, start patch and language give the same bytes on every system.
//
// Flow (spec section 3): the message thread copies the patch and calls roll() on the dice thread; the result is run as
// ONE SetPatch (diceCommand), so it is one undo step. The safety net (package 7) plugs in as the DiceJudge.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "commands.h"
#include "ui_logic.h"  // Lang

namespace sqn {

inline constexpr int kDiceAttempts = 8;  // candidates per throw (W3)

// ---------------------------------------------------------------- random numbers (spec 2.1, 2.2)

// SplitMix64. Every decision has a fixed number `id` and takes its value straight from key and id: there is no chain, so
// a lock changes nothing about the other values.
class DiceRandom {
public:
    static constexpr uint64_t kGamma = 0x9E3779B97F4A7C15ull;
    static uint64_t mix64(uint64_t z);
    DiceRandom(uint64_t seed, int diceVersion, DiceType type, DiceMode mode, int attempt);
    uint64_t key() const { return key_; }
    uint32_t draw(uint32_t id) const { return static_cast<uint32_t>(mix64(key_ + (static_cast<uint64_t>(id) + 1u) * kGamma) >> 32); }
    uint32_t pick(uint32_t id, uint32_t n) const { return static_cast<uint32_t>((static_cast<uint64_t>(draw(id)) * n) >> 32); }  // 0 .. n-1
    // An integer from the range lo..hi, pulled towards the middle by a low strength (spec 2.2).
    int value(uint32_t id, int lo, int hi, int strength) const;

private:
    uint64_t key_;
};

// ---------------------------------------------------------------- seed text (spec 2.4)

uint64_t diceNewSeed();  // std::random_device: the one place with true randomness
std::string formatDiceSeed(uint64_t seed);  // "7K3M-9QXD" (Crockford base32, no I L O U)
// Upper or lower case, hyphens and blanks ignored, I and L count as 1, O as 0. Exactly 8 characters, else nothing.
std::optional<uint64_t> parseDiceSeed(std::string_view text);

struct DiceSeedInput {
    bool ok = false;
    uint64_t seed = 0;
    std::optional<DiceType> type;  // from a full code: the UI takes over type and strength
    std::optional<int> strength;
    Diagnostic error;  // !ok: SQN-D004
    Diagnostic note;   // ok, but the code is from another dice version: SQN-D005, else empty (code.empty())
};
// A bare seed or a full code "BASS1-050-7K3M-9QXD" (type, dice version, strength, seed).
DiceSeedInput parseDiceInput(std::string_view text);
std::string formatDiceCode(DiceType type, int strength, uint64_t seed);

// ---------------------------------------------------------------- locks (spec 7)

// The explicit locks plus everything a locked slot needs to stay the same: the slots, morph nodes and the pad it reads
// (also over several steps, and its pitch source) and every knob those formulas read.
struct DiceLockSet {
    std::vector<uint32_t> slots;     // SlotIds in slot order, explicit and locked along
    std::vector<uint32_t> lockedBy;  // per entry of `slots`: the explicitly locked slot that causes it (itself if explicit)
    std::array<bool, kNumMorphs> morphs{};
    bool xy = false;
    std::array<bool, kNumKnobs> knobs{};
    std::array<bool, kNumMacros> macrosRead{};  // read directly by a locked formula
    bool slot(uint32_t id) const;
};
DiceLockSet effectiveDiceLocks(const Document& d);

// ---------------------------------------------------------------- a throw

struct DiceRequest {
    DiceType type = DiceType::Kick;  // the instrument chosen in the UI
    DiceMode mode = DiceMode::New;
    uint64_t seed = 0;
    int strength = 50;      // 0..100
    Lang lang = Lang::En;   // language of the knob names (W1)
    uint64_t job = 0;       // cancelled as soon as `newestJob` differs
};

// One candidate, before any check (spec: "Versuch" 0..7). `error` is SQN-D002 (no room beside the locks) or SQN-D003
// (nothing to mutate): no other attempt could help then.
struct DiceCandidate {
    bool ok = false;
    Document doc;
    Diagnostic error;
};
DiceCandidate diceCandidate(const Document& start, const DiceRequest& request, int attempt);

// Why a candidate is refused; the order is the order of the checks in spec 8.2.
enum class DiceReject : uint8_t { None, Document, Cost, Outlier, Silent, Gap, TooLoud, Noise, BassHigh, Tail, Level, Cancelled };
const char* diceRejectText(DiceReject r, Lang lang);

// Checks 1 and 2 of spec 8.2 (no audio): the document is valid and compiles without error, replacement or the "Amp
// never falls" warning, and enough voices fit the compute budget. roll() runs it before the judge.
DiceReject diceCheckDocument(const Document& candidate);

// The safety net (package 7) plugs in here: checks 3 to 10, render and measure. It gets a candidate that passed checks 1
// and 2, may set `patch_gain_db` in it, and should return Cancelled as soon as `cancelled()` is true (spec: every 4096
// samples). Without a judge every checked candidate is accepted.
using DiceJudge = std::function<DiceReject(Document& candidate, const DiceRequest& request, const std::function<bool()>& cancelled)>;

struct DiceResult {
    bool ok = false;
    bool cancelled = false;  // a newer job exists: ignore the result, there is no error
    Document doc;            // only if ok
    int attempts = 0;        // candidates built
    std::vector<DiceReject> rejected;  // one reason per refused attempt
    Diagnostic error;        // !ok && !cancelled: SQN-D001 (with the most frequent reason), D002 or D003
};
DiceResult roll(const Document& start, const DiceRequest& request, const std::atomic<uint64_t>& newestJob, const DiceJudge& judge = {});

// The result as the one command of a throw (one undo step). The caller puts it into a host gesture (spec 10).
inline Command diceCommand(const DiceResult& r) { return makeSetPatch(r.doc); }

}  // namespace sqn
