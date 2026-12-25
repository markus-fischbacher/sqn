// "Mutieren" (docs/SPEC-wuerfel-v0.1.md section 6): moves some knobs of the current patch, swaps recipe variants from
// strength 40 and nudges unison and resonance from strength 75. Slot count, roles, order, macro values and morphs stay.
// Only + - * / on doubles (bit-identical on arm64 and x86).
#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "dice_internal.h"

namespace sqn::dice {

namespace {

struct SlotMatches {
    std::vector<std::optional<Match>> of;  // per slot index
};

// The recipe range of a knob, if every unlocked formula that reads it is still literally a recipe variant and they agree.
struct KnobInfo {
    bool candidate = false;  // not locked and read by an unlocked formula
    bool known = false;      // recipe range applies
    double span = 0;
};

const KnobSpec* specAt(const Match& m, int knob) {  // knob 1-based
    for (const KnobSpec& s : m.pool->variants[static_cast<size_t>(m.variant)].knobs)
        if (m.knobs[static_cast<size_t>(s.number)] == knob) return &s;
    return nullptr;
}

float clampTo(double v, double lo, double hi) { return static_cast<float>(std::min(std::max(v, lo), hi)); }

// Every knob that a formula of `d` reads (slots and morph controls). `skipSlot`: a slot index to leave out.
std::array<bool, kNumKnobs> readKnobs(const Document& d, int skipSlot = -1) {
    Reads r;
    for (size_t i = 0; i < d.slots.size(); ++i)
        if (static_cast<int>(i) != skipSlot) addReads(effectiveFormula(d, d.slots[i]), r);
    for (const MorphDoc& m : d.morphs)
        if (m.present) addReads(m.control, r);
    return r.knobs;
}

bool hasBinding(const Document& d, SlotId slot) {
    return std::any_of(d.bindings.begin(), d.bindings.end(), [&](const ConstBinding& b) { return b.slot == slot; });
}

// Variants other than the current one that have a slot (the slot count stays).
std::vector<int> others(const Match& m) {
    std::vector<int> out;
    for (size_t i = 0; i < m.pool->variants.size(); ++i)
        if (static_cast<int>(i) != m.variant && !m.pool->variants[i].formula.empty()) out.push_back(static_cast<int>(i));
    return out;
}

// Replaces the formula of slot `at` by variant `v` of its role. Shared knobs keep their value (clamped into the new
// range), missing ones are drawn as for a new throw, knobs that nothing reads any more become empty. False: no free knob.
bool swapVariant(Document& d, int at, const Match& m, int v, const DiceLockSet& locks, const DiceRequest& q, const DiceRandom& rng) {
    const Variant& next = m.pool->variants[static_cast<size_t>(v)];
    const std::array<bool, kNumKnobs> elsewhere = readKnobs(d, at);
    std::array<bool, kNumKnobs> before{};
    {
        Reads r;
        addReads(d.slots[static_cast<size_t>(at)].formula, r);
        before = r.knobs;
    }
    std::array<int, kNumKnobs + 1> knobOf{};
    std::array<bool, kNumKnobs> used{};
    std::vector<std::pair<const KnobSpec*, int>> fresh;
    for (const KnobSpec& s : next.knobs) {
        int k = m.knobs[static_cast<size_t>(s.number)];  // the old variant used this recipe knob: keep its place
        if (k == 0) {
            auto free = [&](int n) {
                const size_t i = static_cast<size_t>(n - 1);
                return !locks.knobs[i] && !elsewhere[i] && !used[i] &&
                       std::none_of(d.bindings.begin(), d.bindings.end(), [&](const ConstBinding& b) { return b.knob == n - 1; });
            };
            k = s.number;
            if (!free(k)) {
                k = 18;
                while (k <= kNumKnobs && !free(k)) ++k;
                if (k > kNumKnobs) return false;
            }
            fresh.emplace_back(&s, k);
        }
        knobOf[static_cast<size_t>(s.number)] = k;
        used[static_cast<size_t>(k - 1)] = true;
    }
    d.slots[static_cast<size_t>(at)].formula = expand(next.formula, std::max(m.rhythm, 0), knobOf);  // the rhythm stays

    auto unbind = [&](int knob) { std::erase_if(d.macroBindings, [&](const MacroBinding& b) { return b.knob == knob; }); };
    for (int k = 0; k < kNumKnobs; ++k) {
        const size_t i = static_cast<size_t>(k);
        if (before[i] && !used[i] && !elsewhere[i] && !locks.knobs[i]) {
            d.knobs[i] = ParamDoc{};
            unbind(k);
        }
    }
    for (const KnobSpec& s : next.knobs) {
        const int k = knobOf[static_cast<size_t>(s.number)];
        const size_t i = static_cast<size_t>(k - 1);
        if (locks.knobs[i] || std::any_of(fresh.begin(), fresh.end(), [&](auto& f) { return f.second == k; })) continue;
        ParamDoc& p = d.knobs[i];  // shared knob: the range of the new variant (e.g. soft and hard drive differ)
        p.min = static_cast<float>(static_cast<double>(s.lo) / s.div);
        p.max = static_cast<float>(static_cast<double>(s.hi) / s.div);
        p.value = std::clamp(p.value, p.min, p.max);
        p.def = std::clamp(p.def, p.min, p.max);
        for (MacroBinding& b : d.macroBindings)
            if (b.knob == k - 1) b.lo = std::clamp(b.lo, p.min, p.max), b.hi = std::clamp(b.hi, p.min, p.max);
    }
    for (const auto& [s, k] : fresh) {
        const int n = rng.value(static_cast<uint32_t>(k), s->lo, s->hi, q.strength);
        d.knobs[static_cast<size_t>(k - 1)] = knobParam(*s, n, q.lang);
        unbind(k - 1);
        if (s->macro != 0) d.macroBindings.push_back(knobBinding(*s, k - 1, n));
    }
    std::sort(d.macroBindings.begin(), d.macroBindings.end(), [](const MacroBinding& a, const MacroBinding& b) { return a.knob < b.knob; });
    return true;
}

}  // namespace

void mutate(const Document& start, const DiceRequest& q, const DiceRandom& rng, DiceCandidate& out) {
    const int strength = q.strength;
    const DiceType type = start.dice.present ? start.dice.type : q.type;
    const DiceLockSet locks = effectiveDiceLocks(start);
    Document& d = out.doc;
    d = start;

    // Recognise recipe formulas: only of the type noted in the patch.
    std::vector<Recipe> recipes;
    if (start.dice.present) recipes = allToneRecipes(type);
    std::vector<std::optional<Match>> matches(start.slots.size());
    for (size_t i = 0; i < start.slots.size(); ++i)
        if (start.dice.present) matches[i] = match(recipes, start.slots[i].role, start.slots[i].formula);

    // Knobs that an unlocked formula reads, with their recipe range if all those formulas are recipe variants.
    std::array<KnobInfo, kNumKnobs> info{};
    std::array<bool, kNumKnobs> handmade{};
    auto reader = [&](const std::string& formula, const Match* m) {
        Reads r;
        addReads(formula, r);
        for (int k = 0; k < kNumKnobs; ++k) {
            const size_t i = static_cast<size_t>(k);
            if (!r.knobs[i] || locks.knobs[i]) continue;
            info[i].candidate = true;
            const KnobSpec* s = m ? specAt(*m, k + 1) : nullptr;
            const double span = s ? static_cast<double>(s->hi - s->lo) / s->div : 0.0;
            if (!s || (info[i].known && info[i].span != span)) handmade[i] = true;
            else info[i].known = true, info[i].span = span;
        }
    };
    for (size_t i = 0; i < start.slots.size(); ++i)
        if (!locks.slot(start.slots[i].id)) reader(effectiveFormula(start, start.slots[i]), matches[i] ? &*matches[i] : nullptr);
    for (size_t i = 0; i < start.morphs.size(); ++i)
        if (start.morphs[i].present && !locks.morphs[i]) reader(start.morphs[i].control, nullptr);

    std::vector<std::pair<uint32_t, int>> order;  // (draw, knob 1-based)
    for (int k = 0; k < kNumKnobs; ++k)
        if (info[static_cast<size_t>(k)].candidate) order.emplace_back(rng.draw(static_cast<uint32_t>(1000 + k + 1)), k + 1);
    std::sort(order.begin(), order.end());
    const int count = static_cast<int>(order.size());
    const int changes = count == 0 ? 0 : 1 + strength * (count - 1) / 100;

    for (int c = 0; c < changes; ++c) {
        const int k = order[static_cast<size_t>(c)].second;
        const size_t i = static_cast<size_t>(k - 1);
        ParamDoc& p = d.knobs[i];
        const auto bound = std::find_if(d.macroBindings.begin(), d.macroBindings.end(), [&](const MacroBinding& b) { return b.knob == k - 1; });
        const bool isBound = bound != d.macroBindings.end();
        const double range = static_cast<double>(p.max) - static_cast<double>(p.min);
        const double share = (5.0 + 45.0 * strength / 100.0) / 100.0;
        double step;
        if (info[i].known && !handmade[i]) {
            step = info[i].span * share;
        } else {  // hand-built: wide ranges, so also limited by the size of the value
            double now = p.value;
            if (isBound) now = static_cast<double>(bound->lo) + static_cast<double>(d.macros[static_cast<size_t>(bound->macro)].value) * (static_cast<double>(bound->hi) - static_cast<double>(bound->lo));
            step = std::min(range * share, (now < 0 ? -now : now) * (10.0 + 90.0 * strength / 100.0) / 100.0 + 0.02 * range);
        }
        const double delta = (static_cast<int>(rng.pick(static_cast<uint32_t>(2000 + k), 2001)) - 1000) / 1000.0 * step;
        if (isBound) {  // the knob's own value does not count: move both ends of the macro
            auto moved = [&](float v) {
                return clampTo(static_cast<double>(v) + delta, std::min<double>(v, p.min), std::max<double>(v, p.max));
            };
            bound->lo = moved(bound->lo);
            bound->hi = moved(bound->hi);
        } else {
            p.value = clampTo(static_cast<double>(p.value) + delta, p.min, p.max);
        }
    }

    // Variant swaps: below 40 none, 40..74 one role, from 75 two.
    std::vector<int> swappable;
    for (size_t i = 0; i < start.slots.size(); ++i)
        if (matches[i] && !locks.slot(start.slots[i].id) && !hasBinding(start, start.slots[i].id) && !others(*matches[i]).empty())
            swappable.push_back(static_cast<int>(i));
    const int swaps = std::min<int>(strength >= 75 ? 2 : strength >= 40 ? 1 : 0, static_cast<int>(swappable.size()));
    for (int n = 0; n < swaps; ++n) {
        const size_t chosen = rng.pick(static_cast<uint32_t>(3000 + n), static_cast<uint32_t>(swappable.size()));
        const int at = swappable[chosen];
        swappable.erase(swappable.begin() + static_cast<std::ptrdiff_t>(chosen));
        const Match& m = *matches[static_cast<size_t>(at)];
        const std::vector<int> to = others(m);
        auto weight = [&](int v) {
            const Variant& x = m.pool->variants[static_cast<size_t>(v)];
            return x.rare ? x.weight * strength / 50 : x.weight;
        };
        int sum = 0;
        for (int v : to) sum += weight(v);
        if (sum == 0) continue;
        const int r = static_cast<int>(rng.pick(static_cast<uint32_t>(3010 + static_cast<int>(m.pool->role)), static_cast<uint32_t>(sum)));
        int run = 0, pick = to.front();
        for (int v : to)
            if (r < (run += weight(v))) {
                pick = v;
                break;
            }
        if (!swapVariant(d, at, m, pick, locks, q, rng)) {
            out.error = diceError(ErrorId::DiceNoRoom);
            return;
        }
    }

    // Unison and resonance, from strength 75: at most a quarter of the recipe range, unison at most one voice.
    bool tweakable = false;
    if (strength >= 75 && start.dice.present) {
        const Recipe& rc = recipes.front();
        bool oscLocked = false, filterLocked = false;
        for (const SlotDoc& s : start.slots)
            if (locks.slot(s.id)) {
                oscLocked = oscLocked || s.role == Role::Osc;
                filterLocked = filterLocked || s.role == Role::Filter;
            }
        auto value = [&](Setting s) -> double& { return d.settings[static_cast<size_t>(s)]; };
        if (!oscLocked && rc.unisonHi > rc.unisonLo) {
            tweakable = true;
            const int now = static_cast<int>(value(Setting::Unison));
            const int want = std::clamp(now + static_cast<int>(rng.pick(200, 3)) - 1, std::min(now, rc.unisonLo), std::max(now, rc.unisonHi));
            if (want != now) value(Setting::Unison) = std::min<double>(unisonForPolyphony(want, value(Setting::Polyphony)), std::max(now, want));
        }
        if (!filterLocked && d.resonanceMacro.macro < 0 && rc.resonanceHi > rc.resonanceLo) {  // (a bound resonance is left alone)
            tweakable = true;
            const double lo = rc.resonanceLo / 100.0, hi = rc.resonanceHi / 100.0;
            double& res = value(Setting::FilterResonance);
            const double delta = (static_cast<int>(rng.pick(203, 2001)) - 1000) / 1000.0 * ((hi - lo) / 4.0);
            res = std::min(std::max(res + delta, std::min(res, lo)), std::max(res, hi));
        }
    }

    bool swapPossible = false;
    for (size_t i = 0; i < start.slots.size(); ++i)
        swapPossible = swapPossible || (strength >= 40 && matches[i] && !locks.slot(start.slots[i].id) && !hasBinding(start, start.slots[i].id) && !others(*matches[i]).empty());
    if (count == 0 && !swapPossible && !tweakable) {
        out.error = diceError(ErrorId::DiceNothingToMutate);
        return;
    }
    stampDiceInfo(d, start.dice, type, q);
    out.ok = true;
}

}  // namespace sqn::dice
