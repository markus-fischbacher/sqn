// "Neu wuerfeln" (docs/SPEC-wuerfel-v0.1.md sections 4, 5 and 7): builds the patch from the recipe of the type, keeping
// what is locked and the user's environment (key, scale, master, effects, polyphony, glide, limiter).
#include <algorithm>
#include <utility>

#include "dice_internal.h"
#include "sqn/scale.h"

namespace sqn::dice {

namespace {

const char* const kMacroNames[4][2] = {{"Helligkeit", "Brightness"}, {"L\xC3\xA4nge", "Length"}, {"H\xC3\xA4rte", "Hardness"}, {"Bewegung", "Movement"}};
const char* typeName(DiceType t) {
    switch (t) {
        case DiceType::Kick: return "Kick";
        case DiceType::Bass: return "Bass";
        case DiceType::Arp: return "Arp";
        case DiceType::Pad: return "Pad";
        case DiceType::Stab: return "Stab";
        case DiceType::Fx: return "FX";
    }
    return "";
}

float units(int n, int div) { return static_cast<float>(static_cast<double>(n) / static_cast<double>(div)); }

// The weighted choice of spec 2.2. A rare variant has the weight w * strength / 50.
int choose(const RolePool& p, const DiceRandom& rng, int strength) {
    auto weight = [&](const Variant& v) { return v.rare ? v.weight * strength / 50 : v.weight; };
    int sum = 0;
    for (const Variant& v : p.variants) sum += weight(v);
    const int r = static_cast<int>(rng.pick(p.drawId, static_cast<uint32_t>(sum)));
    int run = 0;
    for (size_t i = 0; i < p.variants.size(); ++i)
        if (r < (run += weight(p.variants[i]))) return static_cast<int>(i);
    return 0;
}

}  // namespace

ParamDoc knobParam(const KnobSpec& s, int n, Lang lang) {
    ParamDoc p;
    p.min = units(s.lo, s.div);
    p.max = units(s.hi, s.div);
    p.value = p.def = units(n, s.div);
    p.name = lang == Lang::De ? s.de : s.en;
    return p;
}

MacroBinding knobBinding(const KnobSpec& s, int knob, int n) {
    const int span = std::max(0, std::min({s.span, n - s.lo, s.hi - n}));
    MacroBinding b{knob, s.macro - 1, units(n - span, s.div), units(n + span, s.div)};
    if (s.inverted) std::swap(b.lo, b.hi);
    return b;
}

void buildNew(const Document& start, const DiceRequest& q, const DiceRandom& rng, DiceCandidate& out) {
    const Recipe rc = recipe(q.type, scale::info(static_cast<int>(start.setting(Setting::Scale))).count);
    const DiceLockSet locks = effectiveDiceLocks(start);
    int rhythm = rc.rhythms > 0 ? static_cast<int>(rng.pick(kRhythmDrawId, static_cast<uint32_t>(rc.rhythms))) : 0;

    // The row in role order: the locked slots of a role (in their old order) take the place of the recipe's slot.
    struct Item {
        int old = -1;                       // locked slot: its index in `start`
        const RolePool* pool = nullptr;     // else the recipe's role
        const Variant* variant = nullptr;
    };
    std::vector<Item> row;
    for (Role role : {Role::NoteIndex, Role::Gate, Role::Pitch, Role::Amp, Role::Osc, Role::Shaper, Role::Filter}) {
        bool locked = false;
        for (size_t i = 0; i < start.slots.size(); ++i)
            if (start.slots[i].role == role && locks.slot(start.slots[i].id)) {
                row.push_back({static_cast<int>(i)});
                locked = true;
            }
        if (locked) continue;
        for (const RolePool& p : rc.roles)
            if (p.role == role) {
                const Variant& v = p.variants[static_cast<size_t>(choose(p, rng, q.strength))];
                if (!v.formula.empty()) row.push_back({-1, &p, &v});
            }
    }
    if (row.size() > static_cast<size_t>(kNumSlots)) {
        out.error = diceError(ErrorId::DiceNoRoom);
        return;
    }

    // Knobs: the recipe's fixed places; a locked one is replaced by the next free knob from k18.
    std::vector<const KnobSpec*> specs;
    for (const Item& it : row)
        if (it.variant)
            for (const KnobSpec& s : it.variant->knobs) specs.push_back(&s);
    std::sort(specs.begin(), specs.end(), [](const KnobSpec* a, const KnobSpec* b) { return a->number < b->number; });
    std::array<int, kNumKnobs + 1> knobOf{};  // recipe number -> knob number (1-based)
    std::vector<std::pair<const KnobSpec*, int>> placed;
    // A locked arp slot keeps its rhythm and its accent knob (read by level and filter): the new slots share them, so that
    // note figure and gate, and level and filter accents, stay together.
    if (q.type == DiceType::Arp) {
        const std::vector<Recipe> all = allToneRecipes(q.type);
        for (const Item& it : row) {
            if (it.old < 0) continue;
            const SlotDoc& s = start.slots[static_cast<size_t>(it.old)];
            if (const std::optional<Match> m = match(all, s.role, s.formula)) {
                if (m->rhythm >= 0) rhythm = m->rhythm;
                if (const int k = m->knobs[1]; k != 0) knobOf[1] = k;
            }
        }
    }
    int spare = 18;
    for (const KnobSpec* s : specs) {
        if (knobOf[static_cast<size_t>(s->number)] != 0) continue;
        int k = s->number;
        if (locks.knobs[static_cast<size_t>(k - 1)]) {
            while (spare <= kNumKnobs && locks.knobs[static_cast<size_t>(spare - 1)]) ++spare;
            if (spare > kNumKnobs) {
                out.error = diceError(ErrorId::DiceNoRoom);
                return;
            }
            k = spare++;
        }
        knobOf[static_cast<size_t>(s->number)] = k;
        placed.emplace_back(s, k);
    }

    Document& d = out.doc;
    d = start;
    d.slots.clear();
    d.bindings.clear();
    d.macroBindings.clear();
    d.canvas.clear();
    d.version1Formulas.clear();

    // Locked slots keep their id; the new ones count 1, 2, 3 ... around them.
    std::vector<uint32_t> taken;
    for (const Item& it : row)
        if (it.old >= 0) taken.push_back(start.slots[static_cast<size_t>(it.old)].id);
    std::vector<int> moved(kNumSlots + 1);  // old 1-based position -> new, for the sN reads of locked formulas
    for (int i = 0; i <= kNumSlots; ++i) moved[static_cast<size_t>(i)] = i;
    for (size_t i = 0; i < row.size(); ++i)
        if (row[i].old >= 0) moved[static_cast<size_t>(row[i].old + 1)] = static_cast<int>(i) + 1;

    auto keptV1 = [&](uint32_t id, const std::string& before, const std::string& after) {
        for (const auto& [at, text] : start.version1Formulas) {
            // The record is the formula, then one line per called block copy that uses a new name (language2Formulas).
            if (at != id || text.compare(0, before.size(), before) != 0 || (text.size() > before.size() && text[before.size()] != '\n')) continue;
            d.version1Formulas.emplace_back(id, after + text.substr(before.size()));
        }
    };

    uint32_t next = 1, pitch = 0;
    for (const Item& it : row) {
        SlotDoc s;
        if (it.old >= 0) {
            s = start.slots[static_cast<size_t>(it.old)];
            s.formula = remapSlotReads(s.formula, moved);
            keptV1(s.id, start.slots[static_cast<size_t>(it.old)].formula, s.formula);
        } else {
            while (std::find(taken.begin(), taken.end(), next) != taken.end()) ++next;
            s.id = next++;
            s.role = it.pool->role;
            s.formula = expand(it.variant->formula, rhythm, knobOf);
            s.oversample = it.pool->oversample;
            if (s.role == Role::Osc) s.pitchSource = pitch;
        }
        if (s.role == Role::Pitch && pitch == 0) pitch = s.id;
        d.slots.push_back(std::move(s));
    }
    d.nextSlotId = 1;
    for (const SlotDoc& s : d.slots) d.nextSlotId = std::max(d.nextSlotId, s.id + 1);
    for (const ConstBinding& b : start.bindings)
        if (locks.slot(b.slot)) {
            d.bindings.push_back(b);
            d.nextConstId = std::max(d.nextConstId, b.id + 1);
        }
    for (const CanvasPos& p : start.canvas) {
        const bool keep = p.kind == CanvasKind::Slot    ? locks.slot(p.id)
                          : p.kind == CanvasKind::Morph ? p.id >= 1 && p.id <= kNumMorphs && locks.morphs[p.id - 1]
                          : p.kind == CanvasKind::Xy    ? locks.xy
                                                        : true;
        if (keep) d.canvas.push_back(p);
    }

    // Morph nodes and the pad point to slots that are gone: removed unless they are locked along (W5).
    for (size_t i = 0; i < d.morphs.size(); ++i) {
        MorphDoc& m = d.morphs[i];
        if (!locks.morphs[i]) {
            MorphDoc empty;
            empty.pos = m.pos;  // the position is a host parameter and exists either way
            m = empty;
        } else {
            const std::string before = m.control;
            m.control = remapSlotReads(m.control, moved);
            keptV1(0x100u + static_cast<uint32_t>(i + 1), before, m.control);
        }
    }
    if (!locks.xy) {
        d.xy.corners = false;
        d.xy.corner = {};
        d.xy.mix = MixKind::Auto;
    }

    // All knobs that are not locked are reset, then the recipe fills its places.
    for (int k = 0; k < kNumKnobs; ++k)
        if (!locks.knobs[static_cast<size_t>(k)]) d.knobs[static_cast<size_t>(k)] = ParamDoc{};
    for (const MacroBinding& b : start.macroBindings)
        if (b.knob >= 0 && b.knob < kNumKnobs && locks.knobs[static_cast<size_t>(b.knob)]) d.macroBindings.push_back(b);

    bool oscLocked = false, filterLocked = false;
    for (const Item& it : row)
        if (it.old >= 0) {
            oscLocked = oscLocked || start.slots[static_cast<size_t>(it.old)].role == Role::Osc;
            filterLocked = filterLocked || start.slots[static_cast<size_t>(it.old)].role == Role::Filter;
        }
    if (!filterLocked) d.resonanceMacro = {};  // the thrown resonance counts

    // M1..M4: named and centred, unless it drives an effect, the resonance of a locked Filter or a locked knob (or a locked
    // formula reads it).
    for (int m = 0; m < 4; ++m) {
        bool keep = locks.macrosRead[static_cast<size_t>(m)] || d.resonanceMacro.macro == m;
        for (const FxMacroBinding& b : d.fxMacroBindings) keep = keep || b.macro == m;
        for (const MacroBinding& b : d.macroBindings) keep = keep || b.macro == m;
        if (keep) continue;
        ParamDoc& p = d.macros[static_cast<size_t>(m)];
        p.value = p.def = 0.5f;
        p.name = kMacroNames[m][q.lang == Lang::De ? 0 : 1];
    }

    for (const auto& [s, k] : placed) {
        const int n = rng.value(static_cast<uint32_t>(k), s->lo, s->hi, q.strength);
        d.knobs[static_cast<size_t>(k - 1)] = knobParam(*s, n, q.lang);
        if (s->macro != 0) d.macroBindings.push_back(knobBinding(*s, k - 1, n));
    }
    std::sort(d.macroBindings.begin(), d.macroBindings.end(), [](const MacroBinding& a, const MacroBinding& b) { return a.knob < b.knob; });

    auto set = [&](Setting s, double v) { d.settings[static_cast<size_t>(s)] = v; };
    auto ranged = [&](uint32_t id, int lo, int hi) { return rng.value(id, lo, hi, q.strength); };
    if (!oscLocked) {  // W9: a locked Osc holds unison, detune and width
        const int unison = rc.unisonLo + static_cast<int>(rng.pick(200, static_cast<uint32_t>(rc.unisonHi - rc.unisonLo + 1)));
        set(Setting::Unison, unisonForPolyphony(unison, d.setting(Setting::Polyphony)));
        set(Setting::UnisonDetuneCents, ranged(201, rc.detuneLo, rc.detuneHi));
        set(Setting::UnisonWidth, ranged(202, rc.widthLo, rc.widthHi) / 100.0);
        set(Setting::StartPhase, 0);  // a new sound starts alike at every strike; only the user switches it
    }
    if (!filterLocked) {  // and a locked Filter its type and resonance
        set(Setting::FilterType, 0);
        set(Setting::FilterResonance, (rc.resonanceLo == rc.resonanceHi ? rc.resonanceLo : ranged(203, rc.resonanceLo, rc.resonanceHi)) / 100.0);
    }
    set(Setting::VoiceMode, rc.voiceMode);
    set(Setting::PatchGainDb, 0);  // the safety net levels the throw; the result must not depend on the patch before

    d.name = std::string(typeName(q.type)) + " " + formatDiceSeed(q.seed);
    d.meta = PatchMeta{};
    std::erase_if(d.locks.slots, [&](uint32_t id) { return !locks.slot(id); });  // stale ids must not hit a new slot
    stampDiceInfo(d, start.dice, q.type, q);
    out.ok = true;
}

}  // namespace sqn::dice
