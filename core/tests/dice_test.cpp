// The dice core (docs/SPEC-wuerfel-v0.1.md, package 6): generator values, seed text, determinism with golden sums,
// every throw valid, locks, strength, recipe guarantees, mutate, undo, patch fields, the judge interface.
//   sqn_dice_tests              run the tests
//   sqn_dice_tests --golden     print the golden sums (only after raising kDiceVersion)
#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "render_lib.h"
#include "sqn/blocks.h"
#include "sqn/dice.h"
#include "sqn/engine.h"
#include "sqn/patch_file.h"
#include "sqn/scale.h"
#include "sqn/session.h"

using namespace sqn;

#define SQN_ROWCOVER_NAME "sqn_dice_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

namespace {

int gChecks = 0, gFailures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        ++gChecks;                                                            \
        if (!(c)) {                                                           \
            if (++gFailures <= 40) std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
        }                                                                     \
    } while (0)

const std::atomic<uint64_t> kJob{0};

uint64_t fnv(const std::string& s, uint64_t h = 1469598103934665603ull) {
    for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

Document startDoc() {
    Document d;
    d.slots = {{1, "", Role::Osc, "sin(tau * ph)"}};
    d.nextSlotId = 2;
    return d;
}

std::string factoryBytes(const std::string& name) {
    std::ifstream f(std::string(SQN_REPO_ROOT) + "/presets/factory/" + name + ".sqnpatch", std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

DiceRequest request(DiceType t, uint64_t seed, int strength = 50, DiceMode mode = DiceMode::New) {
    DiceRequest q;
    q.type = t;
    q.seed = seed;
    q.strength = strength;
    q.mode = mode;
    q.lang = Lang::De;
    return q;
}

Document thrown(const Document& start, const DiceRequest& q) {
    const DiceResult r = roll(start, q, kJob);
    CHECK(r.ok);
    if (!r.ok) std::printf("  %s\n", r.error.message.c_str());
    return r.ok ? r.doc : start;
}

int knobsUsed(const Document& d) {
    int n = 0;
    for (const ParamDoc& k : d.knobs) n += !(k == ParamDoc{});
    return n;
}

const SlotDoc* slotOf(const Document& d, Role role) {
    for (const SlotDoc& s : d.slots)
        if (s.role == role) return &s;
    return nullptr;
}

// ---------------------------------------------------------------- generator and seed

void generator() {
    const DiceRandom r(1, 1, DiceType::Kick, DiceMode::New, 0);
    CHECK(r.key() == 0x0CAD5EFEC44BEC1Dull);  // spec 2.1
    CHECK(r.draw(0) == 3883202188u);
    CHECK(r.draw(1) == 1578393388u);
    CHECK(r.draw(2) == 2489949393u);
    CHECK(r.pick(0, 3) == 2u);
    // Strength pulls a range towards the middle: 0 keeps 40 % of the half width, 100 all of it.
    int lo0 = 1000, hi0 = -1000, lo1 = 1000, hi1 = -1000;
    for (uint32_t id = 0; id < 4000; ++id) {
        const int a = r.value(id, 0, 100, 0), b = r.value(id, 0, 100, 100);
        lo0 = std::min(lo0, a), hi0 = std::max(hi0, a), lo1 = std::min(lo1, b), hi1 = std::max(hi1, b);
    }
    CHECK(lo0 == 30 && hi0 == 70 && lo1 == 0 && hi1 == 100);
    CHECK(r.value(7, 5, 5, 100) == 5);

    CHECK(formatDiceSeed(0) == "0000-0000");
    CHECK(formatDiceSeed(kDiceSeedMask) == "ZZZZ-ZZZZ");
    for (uint64_t s = 1; s < kDiceSeedMask; s = s * 7 + 3) CHECK(parseDiceSeed(formatDiceSeed(s)) == s);
    CHECK(parseDiceSeed("7k3m 9qxd") == parseDiceSeed("7K3M-9QXD"));
    CHECK(parseDiceSeed("iIlL-oO00") == parseDiceSeed("1111-0000"));
    for (const char* bad : {"", "7K3M", "7K3M-9QXDA", "7K3M-9QXU", "7K3M-9QX!", "\xC3\xA4\xC3\xA4\xC3\xA4\xC3\xA4"}) {
        CHECK(!parseDiceSeed(bad));
        const DiceSeedInput in = parseDiceInput(bad);
        CHECK(!in.ok && in.error.code == "SQN-D004");
    }
    const uint64_t seed = *parseDiceSeed("7K3M-9QXD");
    CHECK(formatDiceCode(DiceType::Bass, 50, seed) == "BASS1-050-7K3M-9QXD");
    for (DiceType t : kDiceTypes)
        for (int s : {0, 7, 100}) {
            const DiceSeedInput in = parseDiceInput(formatDiceCode(t, s, seed));
            CHECK(in.ok && in.seed == seed && in.type == t && in.strength == s && in.note.code.empty());
        }
    const DiceSeedInput old = parseDiceInput("arp1-030-7K3M-9QXD");  // a code of the first arp: read, with the hint
    CHECK(old.ok && old.type == DiceType::Arp && old.strength == 30 && old.note.code == "SQN-D005");
    for (const char* bad : {"BASS1-101-7K3M-9QXD", "BASS-050-7K3M-9QXD", "BASSX-050-7K3M-9QXD", "FXX1-050-7K3M-9QXD", "STAB1-101-7K3M-9QXD", "PADS1-050-7K3M-9QXD", "KICK1-050-7K3M"})
        CHECK(!parseDiceInput(bad).ok);
    CHECK(formatDiceCode(DiceType::Stab, 50, seed) == "STAB1-050-7K3M-9QXD");
    CHECK(formatDiceCode(DiceType::Arp, 50, seed) == "ARP2-050-7K3M-9QXD");  // the arp has its own version
    CHECK(!parseDiceInput("LEAD1-050-7K3M-9QXD").ok);                         // the dropped melody type
    CHECK(formatDiceCode(DiceType::Fx, 50, seed) == "FX1-050-7K3M-9QXD");
    CHECK(parseDiceInput("BASS7K3M").ok);  // eight characters are always a bare seed
    for (int i = 0; i < 100; ++i) CHECK(diceNewSeed() <= kDiceSeedMask);
}

// ---------------------------------------------------------------- determinism and golden sums

// A hand-built patch for the golden sums of "Mutieren" without type: no factory file, so an edit of a preset changes nothing.
Document handDoc() {
    Document d;
    d.slots = {{1, "", Role::Amp, "exp(-t * k2) * (gate + (1 - gate) * exp(-t_off * 40))"}, {2, "", Role::Osc, "sin(tau * ph) + k1 * sin(2 * tau * ph)"}};
    d.nextSlotId = 3;
    d.knobs[0] = {0.3f, 0.3f, "A", 0.0f, 1.0f};
    d.knobs[1] = {3.0f, 3.0f, "B", 0.0f, 100.0f};
    return d;
}

// One sum per type and mode over a handful of seeds and strengths (the patch bytes). A change means: same seed, other
// patch -> raise kDiceVersion (spec 16). A new patch setting that every file writes also changes them.
uint64_t goldenSum(DiceType type, int mode /* 0 new, 1 mutate the throw, 2 mutate by hand */) {
    uint64_t h = 1469598103934665603ull;
    for (uint64_t seed : {1ull, 2ull, 12345ull, 0xABCDEF0123ull}) {
        for (int strength : {0, 30, 50, 100}) {
            Document d = thrown(startDoc(), request(type, seed, strength));
            if (mode == 1) d = thrown(d, request(type, seed + 1, strength, DiceMode::Mutate));
            if (mode == 2) d = thrown(handDoc(), request(type, seed, strength, DiceMode::Mutate));
            h = fnv(serializePatch(d), h);
        }
    }
    return h;
}

struct Golden {
    uint64_t made, mutated, hand;
};
const Golden kGolden[kDiceTypeCount] = {
#include "dice_golden.inc"
};

void determinism(bool print) {
    if (print) {
        for (DiceType t : kDiceTypes)
            std::printf("    {0x%016" PRIx64 "ull, 0x%016" PRIx64 "ull, 0x%016" PRIx64 "ull},\n", goldenSum(t, 0), goldenSum(t, 1), goldenSum(t, 2));
        return;
    }
    CHECK(kDiceVersion == 1);  // raised: print the sums again (--golden)
    for (int i = 0; i < kDiceTypeCount; ++i) {
        CHECK(goldenSum(kDiceTypes[i], 0) == kGolden[i].made);
        CHECK(goldenSum(kDiceTypes[i], 1) == kGolden[i].mutated);
        CHECK(goldenSum(kDiceTypes[i], 2) == kGolden[i].hand);
    }
    for (DiceType t : kDiceTypes) {
        const DiceRequest q = request(t, 987654321, 70);
        const std::string a = serializePatch(thrown(startDoc(), q));
        CHECK(a == serializePatch(thrown(startDoc(), q)));
        const ParseResult back = parsePatch(a);
        CHECK(back.ok && back.warnings.empty() && serializePatch(back.doc) == a);
        CHECK(back.ok && back.doc.dice == thrown(startDoc(), q).dice);
        // Mutating the loaded patch gives the same bytes as mutating the original.
        const DiceRequest m = request(t, 5, 80, DiceMode::Mutate);
        CHECK(serializePatch(thrown(back.doc, m)) == serializePatch(thrown(thrown(startDoc(), q), m)));
        // Without locks a new throw does not depend on the sound before (environment equal).
        ParseResult kick = parsePatch(factoryBytes("kick"));
        CHECK(kick.ok);
        Document other = kick.doc;
        other.settings = startDoc().settings;
        other.macros = {};
        CHECK(serializePatch(thrown(other, q)) == a);
        // The other language gives the same sound with other names.
        DiceRequest en = q;
        en.lang = Lang::En;
        Document x = thrown(startDoc(), q), y = thrown(startDoc(), en);
        CHECK(x.slots == y.slots && x.macroBindings == y.macroBindings && x.settings == y.settings);
        for (size_t k = 0; k < x.knobs.size(); ++k) CHECK(x.knobs[k].value == y.knobs[k].value);
    }
}

// ---------------------------------------------------------------- every throw is valid

void manyThrows() {
    Document env = startDoc();
    auto set = [&](Setting s, double v) { env.settings[static_cast<size_t>(s)] = v; };
    set(Setting::Scale, 2), set(Setting::ScaleRoot, 9), set(Setting::MasterGainDb, -12), set(Setting::LimiterCeilingDb, -3), set(Setting::Limiter, 0);
    set(Setting::Polyphony, 12), set(Setting::GlideTime, 0.2), set(Setting::PitchBendRange, 12), set(Setting::TuningA4, 432), set(Setting::ReverbOn, 1),
    set(Setting::ReverbMix, 0.4), set(Setting::DelayOn, 1);
    const Setting untouched[] = {Setting::Scale,     Setting::ScaleRoot,      Setting::MasterGainDb, Setting::LimiterCeilingDb, Setting::Limiter,
                                 Setting::Polyphony, Setting::GlideTime,      Setting::PitchBendRange, Setting::TuningA4,
                                 Setting::ReverbOn,  Setting::ReverbMix,      Setting::DelayOn};
    for (DiceType type : kDiceTypes) {
        int bad = 0, attempts = 0, maxKnobs = 0, mutateBad = 0;
        for (uint64_t i = 0; i < 1500; ++i) {
            const Document& start = i % 2 ? env : startDoc();
            const DiceResult r = roll(start, request(type, i * 7919 + 11, static_cast<int>(i % 101)), kJob);
            attempts += r.attempts;
            if (!r.ok) {
                ++bad;
                continue;
            }
            const Document& d = r.doc;
            CHECK(validateDocument(d).empty());
            CHECK(diceCheckDocument(d) == DiceReject::None);
            maxKnobs = std::max(maxKnobs, knobsUsed(d));
            CHECK(d.slots.size() >= 2 && d.slots.size() <= 6);
            for (const Setting s : untouched) CHECK(d.setting(s) == start.setting(s));
            for (const MacroBinding& b : d.macroBindings) {  // at 0.5 the macro gives the drawn value, its ends stay in range
                const ParamDoc& k = d.knobs[static_cast<size_t>(b.knob)];
                CHECK(b.lo >= k.min && b.lo <= k.max && b.hi >= k.min && b.hi <= k.max);
                CHECK(std::fabs(b.lo + 0.5f * (b.hi - b.lo) - k.value) < 1e-5f);
            }
            if (i % 5 == 0) {
                const DiceResult m = roll(d, request(type, i, static_cast<int>(i % 101), DiceMode::Mutate), kJob);
                if (!m.ok) {
                    ++mutateBad;
                    continue;
                }
                CHECK(validateDocument(m.doc).empty());
                CHECK(m.doc.slots.size() == d.slots.size());
                CHECK(knobsUsed(m.doc) <= 17);
                for (const Setting s : untouched) CHECK(m.doc.setting(s) == start.setting(s));
                const std::string bytes = serializePatch(m.doc);
                const ParseResult back = parsePatch(bytes);
                CHECK(back.ok && serializePatch(back.doc) == bytes);
            }
        }
        CHECK(bad == 0 && mutateBad == 0);
        static const int kMostKnobs[] = {6, 14, 11, 11, 14, 0, 14};  // by type number, the recipe's places: the dice never uses more
        CHECK(maxKnobs <= kMostKnobs[static_cast<int>(type) - 1]);
        std::printf("  type %d: 1500 throws, %d attempts, %d refused throws, %d refused mutations, up to %d knobs\n", static_cast<int>(type), attempts, bad, mutateBad, maxKnobs);
    }
}

// ---------------------------------------------------------------- recipes

// Every variant of every role appears within a few hundred seeds; each sounds with all knobs at both ends.
void renderExtremes(const Document& d, const char* what) {
    for (int end = 0; end < 2; ++end) {
        Document x = d;
        x.macroBindings.clear();
        for (ParamDoc& k : x.knobs)
            if (!(k == ParamDoc{})) k.value = end ? k.max : k.min;
        Synth synth;
        synth.prepare(48000.0);
        applyEngineSettings(x, synth);
        synth.setLimiterEnabled(false);
        applyParams(x, synth);
        const PatchCompileResult res = compilePatch(toPatchDef(x));
        CHECK(res.patch != nullptr);
        if (!res.patch) return;
        synth.setPatch(compilePatch(toPatchDef(x)).patch);
        std::vector<float> l(72000), r(72000);
        synth.noteOn(36, 0.8f);
        synth.process(l.data(), r.data(), static_cast<int>(l.size()));
        float peak = 0;
        bool finite = true;
        for (size_t i = 0; i < l.size(); ++i) {
            finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
            peak = std::max(peak, std::fabs(l[i]));
        }
        CHECK(finite);
        if (!(peak > 0.01f && peak < 16.0f)) std::printf("  %s end %d: peak %g\n", what, end, static_cast<double>(peak));
        CHECK(peak > 0.01f && peak < 16.0f);
    }
}

void recipes() {
    for (DiceType type : kDiceTypes) {
        std::map<std::string, Document> variants;  // role + formula with the knob numbers
        for (uint64_t seed = 0; seed < 600; ++seed) {
            const Document d = thrown(startDoc(), request(type, seed, 100));
            for (const SlotDoc& s : d.slots) variants.emplace(std::to_string(static_cast<int>(s.role)) + " " + s.formula, d);

            CHECK(d.setting(Setting::VoiceMode) == (type == DiceType::Bass ? 1 : 0));
            CHECK(d.setting(Setting::FilterType) == 0);
            CHECK(d.setting(Setting::PatchGainDb) == 0);
            CHECK(d.meta.empty());
            CHECK(d.macros[0].name == "Helligkeit" && d.macros[3].name == "Bewegung");
            for (int m = 0; m < 4; ++m) CHECK(d.macros[static_cast<size_t>(m)].value == 0.5f);
            const SlotDoc* osc = slotOf(d, Role::Osc);
            const SlotDoc* amp = slotOf(d, Role::Amp);
            const SlotDoc* pitch = slotOf(d, Role::Pitch);
            CHECK(osc && amp);
            CHECK(amp && amp->formula.find("t_off") != std::string::npos);  // dies away after the release
            const float k1 = d.knobs[0].value;
            if (type == DiceType::Kick) {  // always a pitch drop and a decay
                CHECK(d.name.rfind("Kick ", 0) == 0);
                CHECK(pitch && osc && osc->pitchSource == pitch->id && pitch->formula.rfind("k1 * exp(-", 0) == 0);
                CHECK(k1 >= 18 && k1 <= 48 && d.knobs[1].value >= 15);
                CHECK(amp && amp->formula.rfind("exp(-max(t - k3, 0) * k4)", 0) == 0 && d.knobs[3].value >= 5);
                CHECK(d.setting(Setting::Unison) == 1 && d.setting(Setting::FilterResonance) == 0.2);
                if (const SlotDoc* sh = slotOf(d, Role::Shaper)) CHECK(sh->oversample == 2);
            } else if (type == DiceType::Bass) {  // nothing moves the fundamental up, one voice
                CHECK(d.setting(Setting::Unison) == 1);
                if (pitch) CHECK(pitch->formula.rfind("k1 * sin", 0) == 0 ? k1 <= 0.15f : d.knobs[2].value <= 12 && d.knobs[3].value >= 30);
                CHECK(slotOf(d, Role::Filter) && d.knobs[13].value <= 24);
                const double q = d.setting(Setting::FilterResonance);
                CHECK(q >= 0.10 && q <= 0.55);
            } else if (type == DiceType::Arp) {
                CHECK(slotOf(d, Role::Gate) && slotOf(d, Role::NoteIndex) && slotOf(d, Role::Filter));
                CHECK(d.slots.front().role == Role::NoteIndex);
                CHECK(k1 >= 0.0f && k1 <= 4.0f && d.knobs[1].value >= 0.5f && d.knobs[2].value >= 1.5f);  // accents, note length, decay
                CHECK(d.setting(Setting::Unison) == 1);
            } else if (type == DiceType::Stab) {
                const double u = d.setting(Setting::Unison), c = d.setting(Setting::UnisonDetuneCents);
                CHECK(u >= 2 && u <= 4 && c >= 10 && c <= 30 && !slotOf(d, Role::NoteIndex));  // chords come from the keys
                if (pitch) CHECK(pitch->formula.rfind("k1 * exp(-t * k2)", 0) == 0 && k1 <= 12 && d.knobs[1].value >= 40);
            } else if (type == DiceType::Fx) {
                CHECK(pitch && osc && osc->pitchSource == pitch->id);
                CHECK(d.knobs[2].value >= 1 && d.knobs[2].value <= 4);  // the length: every amp ends there
                CHECK(amp && amp->formula.find("(k3 - t)") != std::string::npos);
            } else {
                const double u = d.setting(Setting::Unison), w = d.setting(Setting::UnisonWidth), c = d.setting(Setting::UnisonDetuneCents);
                CHECK(u >= 2 && u <= 4 && w >= 0.5 && w <= 1 && c >= 6 && c <= 20);
                CHECK(amp && amp->formula.rfind("0.35 * clamp(t * k3, 0, 1)", 0) == 0 && d.knobs[2].value >= 0.5f);
            }
        }
        // Kick: 2 pitch, 1 amp, 3 osc, 2 shapers. Bass: 2 + 2 + 5 + 1 + 1. Arp: (5 figures + gate) x 5 rhythms, amp, 5 osc, shaper, filter.
        // Pad: 1+1+4+1. Stab: 1+2+5+1+1. FX: 5 pitch, 3 amps, 5 osc, 2 shapers, 3 filters.
        static const size_t kCount[] = {8, 11, 38, 7, 10, 0, 18};  // by type number; the arp: figures and gate in 5 rhythms
        std::printf("  type %d: %zu variants\n", static_cast<int>(type), variants.size());
        CHECK(variants.size() == kCount[static_cast<int>(type) - 1]);
        for (const auto& [what, d] : variants) renderExtremes(d, what.c_str());
    }
    // Strength 0 never picks a rare variant and stays in the inner 40 % of a range.
    for (uint64_t seed = 0; seed < 800; ++seed) {
        const Document k = thrown(startDoc(), request(DiceType::Kick, seed, 0));
        CHECK(slotOf(k, Role::Shaper) && slotOf(k, Role::Shaper)->formula == "tanh(k6 * x) / tanh(k6)");
        CHECK(k.knobs[0].value >= 27 && k.knobs[0].value <= 39);
        const Document p = thrown(startDoc(), request(DiceType::Pad, seed, 0));
        CHECK(slotOf(p, Role::Osc)->formula.find("sin(2 * tau * ph))") == std::string::npos || slotOf(p, Role::Osc)->formula.find("k7") == std::string::npos);
    }
    // The arp's accent pattern and arc length come up in all three, also at strength 0.
    for (const int strength : {0, 50, 100}) {
        std::set<int> patterns, arcs;
        for (uint64_t seed = 0; seed < 200; ++seed) {
            const Document d = thrown(startDoc(), request(DiceType::Arp, seed, strength));
            const float p = d.knobs[0].value;
            patterns.insert(p < 1.5f ? 1 : p < 2.5f ? 2 : 3);
            arcs.insert(std::min(3, static_cast<int>(std::lround(d.knobs[7].value))));
        }
        CHECK((patterns == std::set<int>{1, 2, 3}) && (arcs == std::set<int>{1, 2, 3}));
    }
    // The arp's chord tones and its octave follow the number of tones of the scale, which the dice never changes.
    const std::pair<int, std::pair<const char*, const char*>> patterns[] = {
        {0, {"7 * (", " + 12 * ("}}, {1, {" * 7 / 3)", " + 7 * ("}}, {6, {" * 5 / 3)", " + 5 * ("}}, {8, {"mod(", " + 3 * ("}}};
    for (const auto& [index, marks] : patterns) {
        Document start = startDoc();
        start.settings[static_cast<size_t>(Setting::Scale)] = index;
        for (uint64_t seed = 0; seed < 40; ++seed) {
            const std::string f = slotOf(thrown(start, request(DiceType::Arp, seed)), Role::NoteIndex)->formula;
            CHECK(f.find(marks.first) != std::string::npos && f.find(marks.second) != std::string::npos);
        }
    }
    // Unison is cut to polyphony / 4.
    for (int poly : {1, 4, 9, 12}) {
        Document start = startDoc();
        start.settings[static_cast<size_t>(Setting::Polyphony)] = poly;
        for (uint64_t seed = 0; seed < 60; ++seed) CHECK(thrown(start, request(DiceType::Pad, seed)).setting(Setting::Unison) <= std::max(1, poly / 4));
    }
}

// ---------------------------------------------------------------- the arp keeps its figure, an effect ends

// The notes of two bars, measured: the throw with a plain sine instead of its tone and an open amp, without filter and
// shaper, one held key of the scale. Entry i = the MIDI note of sixteenth i, 0 = silent.
std::array<int, 32> arpRow(Document d, int played) {
    std::erase_if(d.slots, [](const SlotDoc& s) { return s.role == Role::Shaper || s.role == Role::Filter; });
    for (SlotDoc& s : d.slots) {
        if (s.role == Role::Osc) s.formula = "sin(tau * ph)";
        if (s.role == Role::Amp) s.formula = "gate";
    }
    d.macroBindings.clear();
    Synth synth;
    synth.prepare(48000.0);
    applyEngineSettings(d, synth);
    applyParams(d, synth);
    synth.setPatch(compilePatch(toPatchDef(d)).patch);
    constexpr int kStep = 6000;  // a sixteenth at 120 BPM
    std::vector<float> l(kStep * 32), r(l.size());
    synth.noteOn(played, 0.8f);
    synth.process(l.data(), r.data(), static_cast<int>(l.size()));
    std::array<int, 32> row{};
    for (int i = 0; i < 32; ++i) {
        double first = -1, last = -1;
        int cycles = 0;
        float peak = 0;
        for (int n = i * kStep + kStep / 8; n < i * kStep + kStep * 7 / 8; ++n) {
            const size_t at = static_cast<size_t>(n);
            peak = std::max(peak, std::fabs(l[at]));
            if (!(l[at - 1] < 0 && l[at] >= 0)) continue;
            const double cross = n - 1 + static_cast<double>(-l[at - 1]) / static_cast<double>(l[at] - l[at - 1]);
            if (first < 0) first = cross;
            else last = cross, ++cycles;
        }
        if (peak < 0.05f) continue;  // a closed step only holds the fade of the gate
        CHECK(cycles > 2);
        if (cycles <= 2) continue;
        const double midi = 69.0 + 12.0 * std::log2(48000.0 * cycles / (last - first) / 440.0);
        row[static_cast<size_t>(i)] = static_cast<int>(std::lround(midi));
        CHECK(std::fabs(midi - row[static_cast<size_t>(i)]) < 0.2);
    }
    return row;
}

// The rhythm of a throw, from its gate formula.
int rhythmOf(const Document& d) {
    static const std::array<const char*, 5> kMarks = {"+ 1) + 0) / 1)", "+ 1) + 1) / 4)", "+ 1) + 0) / 4)", "+ 5) / 8)", "+ 2) / 3)"};
    const std::string& f = slotOf(d, Role::Gate)->formula;
    for (size_t i = 0; i < kMarks.size(); ++i)
        if (f.find(kMarks[i]) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// 200 throws per scale of spec 5.3, every second one mutated: the gate's rhythm, every note in the key, the played key at
// the start of each bar, the figure whole (it repeats every 4 or 6 sounding steps), and in the second bar only the end an
// octave higher.
void arpKeepsItsFigure() {
    const std::array<const char*, 5> rhythms = {"xxxxxxxxxxxxxxxx", "x.xxx.xxx.xxx.xx", ".xxx.xxx.xxx.xxx", "x..x..x.x..x..x.", "x..x..x..x..x..x"};
    int heard = 0;
    std::set<std::string> lines;
    std::array<int, 5> used{};
    for (int scaleIndex = 0; scaleIndex < scale::count(); ++scaleIndex) {
        const scale::Info& sc = scale::info(scaleIndex);
        for (uint64_t seed = 0; seed < 200; ++seed) {
            const int root = static_cast<int>(seed % 12);
            Document start = startDoc();
            start.settings[static_cast<size_t>(Setting::Scale)] = scaleIndex;
            start.settings[static_cast<size_t>(Setting::ScaleRoot)] = root;
            Document d = thrown(start, request(DiceType::Arp, seed, 100));
            const int rhythm = rhythmOf(d);
            if (seed % 2) d = thrown(d, request(DiceType::Arp, seed, 100, DiceMode::Mutate));
            CHECK(rhythm >= 0 && rhythmOf(d) == rhythm);  // mutating keeps the rhythm
            if (rhythm < 0) continue;
            ++used[static_cast<size_t>(rhythm)];
            const int played = 48 + (root + sc.tones[static_cast<int>(seed / 12) % sc.count]) % 12;
            const std::array<int, 32> row = arpRow(d, played);
            std::vector<int> bar[2];
            std::string line = std::to_string(scaleIndex) + ":";
            for (int i = 0; i < 32; ++i) {
                const int note = row[static_cast<size_t>(i)];
                CHECK((note != 0) == (rhythms[static_cast<size_t>(rhythm)][i % 16] == 'x'));
                line += std::to_string(note ? note - played : -99) + " ";
                if (note == 0) continue;
                ++heard;
                const int pc = ((note - root) % 12 + 12) % 12;
                CHECK(std::find(sc.tones, sc.tones + sc.count, pc) != sc.tones + sc.count);
                bar[i / 16].push_back(note);
            }
            lines.insert(line);
            CHECK(!bar[0].empty() && bar[0].size() == bar[1].size());
            if (bar[0].empty() || bar[0].size() != bar[1].size()) continue;
            CHECK(bar[0].front() == played && bar[1].front() == played);
            bool four = true, six = true;
            for (size_t i = 0; i < bar[0].size(); ++i) {
                if (i >= 4) four = four && bar[0][i] == bar[0][i - 4];
                if (i >= 6) six = six && bar[0][i] == bar[0][i - 6];
                const int up = bar[1][i] - bar[0][i];
                CHECK(up == 0 || up == 12);
            }
            CHECK(four || six);
            CHECK(bar[1].back() == bar[0].back() + 12);  // the arc
        }
    }
    for (const int n : used) CHECK(n > scale::count() * 20);
    std::printf("  arp: %d notes in key, %zu different lines of %d\n", heard, lines.size(), scale::count() * 200);
    CHECK(lines.size() > static_cast<size_t>(scale::count() * 25));  // figure x rhythm x arc
}

// A locked arp slot keeps its rhythm or accent knob, and the new slots use the same.
void arpSharedKnobs() {
    for (uint64_t seed = 0; seed < 60; ++seed) {
        for (const Role role : {Role::NoteIndex, Role::Gate, Role::Amp, Role::Filter}) {
            Document d = thrown(startDoc(), request(DiceType::Arp, seed, 100));
            d.locks.slots = {slotOf(d, role)->id};
            const Document n = thrown(d, request(DiceType::Arp, seed + 1000, 100));
            if (role == Role::NoteIndex || role == Role::Gate) CHECK(rhythmOf(n) == rhythmOf(d));
            const std::string& gate = slotOf(n, Role::Gate)->formula;
            CHECK(slotOf(n, Role::NoteIndex)->formula.find(gate.substr(gate.find(" - floor(") + 3)) != std::string::npos);  // it counts this gate
            auto reads = [&](Role r) { return slotOf(n, r)->formula.find("select(k1 < 1.5") != std::string::npos; };
            CHECK(reads(Role::Amp) && reads(Role::Filter));
        }
    }
}

// Every effect is silent from 4.5 s on although the key is still held, also with all knobs at either end.
void effectsEnd() {
    for (uint64_t seed = 0; seed < 150; ++seed) {
        Document d = thrown(startDoc(), request(DiceType::Fx, seed, 100));
        for (int end = 0; end < 2; ++end) {
            Document x = d;
            x.macroBindings.clear();
            for (ParamDoc& k : x.knobs)
                if (!(k == ParamDoc{})) k.value = end ? k.max : k.min;
            Synth synth;
            synth.prepare(48000.0);
            applyEngineSettings(x, synth);
            synth.setLimiterEnabled(false);
            applyParams(x, synth);
            synth.setPatch(compilePatch(toPatchDef(x)).patch);
            std::vector<float> l(288000), r(288000);  // 6 s
            synth.noteOn(48, 1.0f);
            synth.process(l.data(), r.data(), static_cast<int>(l.size()));
            float late = 0;
            for (size_t i = 216000; i < l.size(); ++i) late = std::max({late, std::fabs(l[i]), std::fabs(r[i])});
            CHECK(late < 0.001f);
        }
    }
}

// ---------------------------------------------------------------- locks

struct LockView {
    SlotDoc slot;
    std::vector<std::pair<int, ParamDoc>> knobs;
    std::vector<MacroBinding> bindings;
};

void locks() {
    DiceRandom r(99, 1, DiceType::Pad, DiceMode::New, 0);
    uint32_t id = 0;
    int thrownWithLocks = 0, refused = 0, mutated = 0;
    for (int i = 0; i < 3000; ++i) {
        const DiceType from = kDiceTypes[r.pick(id++, kDiceTypeCount)], to = kDiceTypes[r.pick(id++, kDiceTypeCount)];
        Document start = thrown(startDoc(), request(from, static_cast<uint64_t>(i)));
        for (const SlotDoc& s : start.slots)
            if (r.pick(id++, 4) == 0) start.locks.slots.push_back(s.id);
        for (int k = 0; k < 20; ++k)
            if (r.pick(id++, 10) == 0) start.locks.knobs.push_back(k);
        std::sort(start.locks.slots.begin(), start.locks.slots.end());
        const DiceLockSet eff = effectiveDiceLocks(start);
        const DiceMode mode = r.pick(id++, 2) ? DiceMode::New : DiceMode::Mutate;
        const DiceResult res = roll(start, request(mode == DiceMode::New ? to : from, static_cast<uint64_t>(i) + 100000, static_cast<int>(r.pick(id++, 101)), mode), kJob);
        if (!res.ok) {  // the only allowed refusals: nothing to mutate
            ++refused;
            if (res.error.code != "SQN-D003") std::printf("  locks case %d: %s\n", i, res.error.message.c_str());
            CHECK(res.error.code == "SQN-D003");
            continue;
        }
        ++(mode == DiceMode::New ? thrownWithLocks : mutated);
        const Document& d = res.doc;
        CHECK(validateDocument(d).empty());
        CHECK(d.locks == start.locks);
        for (uint32_t sid : eff.slots) {
            const int was = start.slotIndex(sid), is = d.slotIndex(sid);
            CHECK(is >= 0);
            if (is < 0) continue;
            CHECK(d.slots[static_cast<size_t>(is)] == start.slots[static_cast<size_t>(was)]);  // these recipes use no sN across slots
        }
        for (int k = 0; k < kNumKnobs; ++k) {
            if (!eff.knobs[static_cast<size_t>(k)]) continue;
            CHECK(d.knobs[static_cast<size_t>(k)] == start.knobs[static_cast<size_t>(k)]);
            auto binding = [&](const Document& x) {
                for (const MacroBinding& b : x.macroBindings)
                    if (b.knob == k) return std::make_pair(true, b);
                return std::make_pair(false, MacroBinding{});
            };
            CHECK(binding(d) == binding(start));
            if (binding(start).first) {
                const size_t m = static_cast<size_t>(binding(start).second.macro);
                CHECK(d.macros[m] == start.macros[m]);
            }
        }
        if (mode == DiceMode::New) {  // a locked Osc keeps unison, a locked Filter type and resonance
            for (uint32_t sid : eff.slots) {
                const Role role = start.slots[static_cast<size_t>(start.slotIndex(sid))].role;
                if (role == Role::Osc) CHECK(d.setting(Setting::Unison) == start.setting(Setting::Unison) && d.setting(Setting::UnisonWidth) == start.setting(Setting::UnisonWidth));
                if (role == Role::Filter) CHECK(d.setting(Setting::FilterResonance) == start.setting(Setting::FilterResonance));
            }
        }
        const std::string bytes = serializePatch(d);
        const ParseResult back = parsePatch(bytes);
        CHECK(back.ok && back.doc.locks == d.locks && serializePatch(back.doc) == bytes);
    }
    std::printf("  locks: %d new and %d mutations with locks, %d with nothing to mutate\n", thrownWithLocks, mutated, refused);

    // Locked along: what a locked slot reads, over several steps, through a morph node and its control formula.
    Document d;
    d.slots = {{1, "", Role::Pitch, "k5 * sin(t)"}, {2, "", Role::Amp, "exp(-t * k6) * gate"}, {3, "", Role::Osc, "sin(tau * ph) * k7", 1},
               {4, "", Role::Osc, "sin(tau * ph)"}, {5, "", Role::Osc, "morph1 * k8 + m3"}};
    d.nextSlotId = 6;
    d.morphs[0].present = true;
    d.morphs[0].a = {false, 3};
    d.morphs[0].b = {false, 4};
    d.morphs[0].control = "s2 * k9";
    d.macros[2] = {0.9f, 0.9f, "Mein", 0.0f, 1.0f};
    d.setCanvasPos(CanvasKind::Morph, 1, 5, 5);
    d.locks.slots = {5};
    const DiceLockSet eff = effectiveDiceLocks(d);
    CHECK((eff.slots == std::vector<uint32_t>{1, 2, 3, 4, 5}) && eff.morphs[0] && !eff.morphs[1] && !eff.xy);
    CHECK((eff.lockedBy == std::vector<uint32_t>{5, 5, 5, 5, 5}));
    for (int k = 4; k <= 8; ++k) CHECK(eff.knobs[static_cast<size_t>(k)]);
    CHECK(!eff.knobs[9] && eff.macrosRead[2]);
    const DiceCandidate c = diceCandidate(d, request(DiceType::Kick, 3), 0);
    CHECK(c.ok);
    CHECK(c.doc.morphs[0].present && c.doc.macros[2] == d.macros[2] && c.doc.canvasPos(CanvasKind::Morph, 1));

    // A locked slot that moves keeps reading the same slot: its sN and the node's control formula are rewritten.
    Document mv;
    mv.slots = {{1, "", Role::Osc, "sin(tau * ph)"}, {2, "", Role::Filter, "24 + 12 * s1"}};
    mv.nextSlotId = 3;
    mv.locks.slots = {2};
    mv.setCanvasPos(CanvasKind::Slot, 2, 7, 8);
    const Document moved = thrown(mv, request(DiceType::Kick, 2));
    const int osc = moved.slotIndex(1), filter = moved.slotIndex(2);
    CHECK(osc >= 0 && filter > osc && moved.slots.back().id == 2);
    CHECK(moved.slots[static_cast<size_t>(filter)].formula == "24 + 12 * s" + std::to_string(osc + 1));
    CHECK(moved.canvasPos(CanvasKind::Slot, 2) && moved.canvas.size() == 1);
    // Grouping by role can put a read behind its reader (a locked Amp that reads an Osc): the throw is refused, nothing changes.
    Document back;
    back.slots = {{1, "", Role::Osc, "sin(tau * ph)"}, {2, "", Role::Amp, "abs(s1) * gate"}};
    back.nextSlotId = 3;
    back.locks.slots = {2};
    CHECK(roll(back, request(DiceType::Kick, 2), kJob).error.code == "SQN-D001");

    // A locked knob that the recipe needs: the next free one from k18, the old one untouched.
    Document k = thrown(startDoc(), request(DiceType::Kick, 4));
    k.locks.knobs = {0, 1, 17};
    const Document n = thrown(k, request(DiceType::Kick, 5));
    CHECK(n.knobs[0] == k.knobs[0] && n.knobs[1] == k.knobs[1] && n.knobs[17] == ParamDoc{});
    CHECK(slotOf(n, Role::Pitch)->formula.find("k19") != std::string::npos && slotOf(n, Role::Pitch)->formula.find("k20") != std::string::npos);
    CHECK(!(n.knobs[18] == ParamDoc{}) && n.knobs[18].name == "Drop-Tiefe");
    // The macro of the locked knob keeps value and name; a new recipe knob of the same macro is bound to it.
    k.macros[3] = {0.8f, 0.8f, "Wackeln", 0.0f, 1.0f};
    const Document kept = thrown(k, request(DiceType::Kick, 5));
    CHECK(kept.macros[3] == k.macros[3]);
    CHECK(std::any_of(kept.macroBindings.begin(), kept.macroBindings.end(), [](const MacroBinding& b) { return b.knob == 18 && b.macro == 3; }));

    // No room: more than 8 slots, or no free knob. Nothing changes.
    Document full = startDoc();
    full.slots.clear();
    for (uint32_t i = 1; i <= 8; ++i) full.slots.push_back({i, "", Role::Osc, "sin(tau * ph)"});
    for (uint32_t i = 1; i <= 8; ++i) full.locks.slots.push_back(i);
    full.nextSlotId = 9;
    const DiceResult noRoom = roll(full, request(DiceType::Kick, 1), kJob);
    CHECK(!noRoom.ok && noRoom.error.code == "SQN-D002");

    // Stale lock ids (a removed slot) do not hit a new slot and are not saved.
    Document stale = startDoc();
    stale.locks.slots = {2, 40};
    CHECK(serializePatch(stale).find("\"locks\"") == std::string::npos);
    const Document after = thrown(stale, request(DiceType::Kick, 1));
    CHECK(after.locks.slots.empty());
}

// ---------------------------------------------------------------- mutate

int changedKnobs(const Document& a, const Document& b) {
    int n = 0;
    for (int k = 0; k < kNumKnobs; ++k) {
        bool bound = false;
        for (const MacroBinding& x : a.macroBindings)
            if (x.knob == k)
                for (const MacroBinding& y : b.macroBindings)
                    if (y.knob == k) bound = true, n += x.lo != y.lo || x.hi != y.hi;
        if (!bound) n += a.knobs[static_cast<size_t>(k)].value != b.knobs[static_cast<size_t>(k)].value;
    }
    return n;
}

int changedFormulas(const Document& a, const Document& b) {
    int n = 0;
    for (size_t i = 0; i < a.slots.size() && i < b.slots.size(); ++i) n += a.slots[i].formula != b.slots[i].formula;
    return n;
}

void mutation() {
    for (DiceType type : kDiceTypes) {
        int swaps40 = 0, swaps75 = 0, unison = 0, resonance = 0;
        for (uint64_t seed = 0; seed < 300; ++seed) {
            const Document d = thrown(startDoc(), request(type, seed));
            for (int strength : {0, 39, 40, 74, 75, 100}) {
                const Document m = thrown(d, request(type, seed + 1, strength, DiceMode::Mutate));
                CHECK(m.name == d.name && m.macros == d.macros && m.meta == d.meta);
                CHECK(m.slots.size() == d.slots.size());
                for (size_t i = 0; i < m.slots.size(); ++i)
                    CHECK(m.slots[i].role == d.slots[i].role && m.slots[i].id == d.slots[i].id && m.slots[i].pitchSource == d.slots[i].pitchSource);
                CHECK(m.setting(Setting::VoiceMode) == d.setting(Setting::VoiceMode) && m.setting(Setting::PatchGainDb) == d.setting(Setting::PatchGainDb));
                CHECK(m.dice.mode == DiceMode::Mutate && m.dice.strengthMutate == strength && m.dice.strengthNew == d.dice.strengthNew && m.dice.type == type);
                const int f = changedFormulas(d, m);
                CHECK(f <= (strength >= 75 ? 2 : strength >= 40 ? 1 : 0));
                if (strength == 40) swaps40 += f;
                if (strength == 100) swaps75 += f;
                if (strength < 75) CHECK(m.setting(Setting::Unison) == d.setting(Setting::Unison) && m.setting(Setting::FilterResonance) == d.setting(Setting::FilterResonance));
                CHECK(std::fabs(m.setting(Setting::Unison) - d.setting(Setting::Unison)) <= 1);
                unison += m.setting(Setting::Unison) != d.setting(Setting::Unison);
                resonance += m.setting(Setting::FilterResonance) != d.setting(Setting::FilterResonance);
                if (strength == 0) {  // one knob, by at most 5 % of the recipe range
                    CHECK(changedKnobs(d, m) <= 1);
                    for (size_t k = 0; k < m.knobs.size(); ++k)
                        CHECK(std::fabs(m.knobs[k].value - d.knobs[k].value) <= 0.05f * (d.knobs[k].max - d.knobs[k].min) + 1e-4f);
                }
                for (const ParamDoc& k : m.knobs) CHECK(k.value >= k.min && k.value <= k.max);
                // Recognised formulas stay recognised: a chain of mutations keeps working.
                CHECK(diceCheckDocument(m) == DiceReject::None);
            }
        }
        CHECK(swaps40 > 0 && swaps75 >= swaps40);
        CHECK((unison > 0) == (type == DiceType::Pad || type == DiceType::Stab || type == DiceType::Fx));
        CHECK((resonance > 0) == (type != DiceType::Kick));
    }
    // A chain of 400 mutations stays valid and keeps every knob it uses named and in range.
    for (DiceType type : kDiceTypes) {
        Document d = thrown(startDoc(), request(type, 5));
        for (uint64_t i = 0; i < 100; ++i) {
            d = thrown(d, request(type, i, static_cast<int>(i % 101), DiceMode::Mutate));
            CHECK(knobsUsed(d) <= 17);
            for (const SlotDoc& s : d.slots)
                for (int k = 1; k <= 17; ++k)
                    if (s.formula.find("k" + std::to_string(k) + " ") != std::string::npos) CHECK(!d.knobs[static_cast<size_t>(k - 1)].name.empty());
        }
    }
    // Hand-built: a knob with a wide range moves only near its value (3 in 0..100 must not jump to 50).
    for (uint64_t seed = 0; seed < 200; ++seed) {
        const Document d = handDoc();
        const Document m = thrown(d, request(DiceType::Kick, seed, 100, DiceMode::Mutate));
        CHECK(std::fabs(m.knobs[1].value - 3.0f) <= 3.0f + 2.0f + 1e-3f);  // |v| * 100 % + 2 % of the range
        CHECK(std::fabs(m.knobs[0].value - 0.3f) <= 0.3f + 0.02f + 1e-4f);
        CHECK(m.slots == d.slots && m.settings == d.settings);
        CHECK(changedKnobs(d, m) >= 1);
    }
    // A knob on a macro: lo and hi move together, its own value does not.
    Document b = handDoc();
    b.macroBindings = {{1, 0, 2.0f, 4.0f}};
    b.locks.knobs = {0};
    const Document mb = thrown(b, request(DiceType::Kick, 8, 100, DiceMode::Mutate));
    CHECK(mb.knobs[0] == b.knobs[0] && mb.knobs[1] == b.knobs[1]);
    CHECK(mb.macroBindings[0].lo != 2.0f && std::fabs((mb.macroBindings[0].hi - mb.macroBindings[0].lo) - 2.0f) < 1e-4f);
    // Nothing to change.
    Document n = handDoc();
    n.locks.knobs = {0, 1};
    CHECK(roll(n, request(DiceType::Kick, 1, 100, DiceMode::Mutate), kJob).error.code == "SQN-D003");
    n = startDoc();
    CHECK(roll(n, request(DiceType::Kick, 1, 100, DiceMode::Mutate), kJob).error.code == "SQN-D003");
    // The factory presets can be mutated at every strength.
    for (const char* name : {"kick", "bass", "arp", "pad"}) {
        const ParseResult p = parsePatch(factoryBytes(name));
        CHECK(p.ok);
        for (uint64_t seed = 0; seed < 50; ++seed) {
            const Document m = thrown(p.doc, request(DiceType::Bass, seed, static_cast<int>(seed * 2), DiceMode::Mutate));
            CHECK(m.slots == p.doc.slots && m.meta == p.doc.meta && m.name == p.doc.name);
        }
    }
}

// ---------------------------------------------------------------- session: one undo step, commands

void session() {
    PatchExchange ex;
    ParseResult p = parsePatch(factoryBytes("pad"));
    CHECK(p.ok);
    Session s(p.doc, &ex);
    const std::string before = serializePatch(s.document());
    const DiceResult r = roll(s.document(), request(DiceType::Arp, 77), kJob);
    CHECK(r.ok && s.execute(diceCommand(r)).ok);
    CHECK(s.status().ok());
    const Document rolled = s.document();
    CHECK(s.undo().ok && serializePatch(s.document()) == before);
    CHECK(!s.undo().ok);  // exactly one step
    CHECK(s.redo().ok && s.document() == rolled);

    struct Last : Listener {
        ChangeInfo info{};
        void documentChanged(const ChangeInfo& i) override { info = i; }
    } last;
    s.addListener(&last);
    DiceLocks locks;
    locks.slots = {3, 1, 3};
    locks.knobs = {9, 2};
    CHECK(s.execute(SetDiceLocks{locks}).ok);
    CHECK((s.document().locks.slots == std::vector<uint32_t>{1, 3}) && (s.document().locks.knobs == std::vector<int>{2, 9}));
    CHECK(last.info.mask == ChangeDice);  // nothing recompiles
    CHECK(!s.execute(SetDiceLocks{DiceLocks{{}, {64}}}).ok && !s.execute(SetDiceLocks{DiceLocks{{0}, {}}}).ok);
    DiceInfo info = s.document().dice;
    info.strengthNew = 80;
    CHECK(s.execute(SetDiceInfo{info}).ok && s.document().dice.strengthNew == 80 && last.info.mask == ChangeDice);
    info.strengthNew = 101;
    CHECK(!s.execute(SetDiceInfo{info}).ok && s.document().dice.strengthNew == 80);
    CHECK(s.undo().ok && s.undo().ok && s.document() == rolled);
    s.removeListener(&last);
}

// ---------------------------------------------------------------- patch file fields

void patchFields() {
    for (const char* name : {"init", "kick", "bass", "arp", "pad"}) {  // old files keep their bytes
        const std::string bytes = factoryBytes(name);
        const ParseResult p = parsePatch(bytes);
        CHECK(p.ok && serializePatch(p.doc) == bytes);
        CHECK(!p.doc.dice.present && p.doc.locks.empty());
    }
    Document d = handDoc();
    d.dice = {true, 1, DiceType::Bass, *parseDiceSeed("7K3M-9QXD"), DiceMode::Mutate, 50, 30};
    d.locks = {{2}, {2, 13}};
    const std::string bytes = serializePatch(d);
    CHECK(bytes.find("\"formatVersion\": 1,") != std::string::npos);  // no new format version
    CHECK(bytes.find("  \"dice\": {\"version\": 1, \"type\": \"bass\", \"seed\": \"7K3M9QXD\", \"mode\": \"mutate\", \"strengthNew\": 50, \"strengthMutate\": 30},\n"
                     "  \"locks\": {\"slots\": [2], \"knobs\": [\"k3\", \"k14\"]},\n") != std::string::npos);
    const ParseResult back = parsePatch(bytes);
    CHECK(back.ok && back.warnings.empty() && back.doc.dice == d.dice && back.doc.locks == d.locks);

    auto with = [&](const std::string& field) {
        return "{\"format\": \"sqn-patch\", \"formatVersion\": 1, \"languageVersion\": 1, \"slots\": [{\"id\": 1, \"role\": \"osc\", \"formula\": \"sin1(ph)\"}], " + field + "}";
    };
    auto code = [&](const std::string& field) {
        const ParseResult p = parsePatch(with(field));
        return p.ok ? std::string("ok") : p.errors[0].code;
    };
    const std::string dice = "\"version\": 1, \"type\": \"kick\", \"seed\": \"00000001\", \"mode\": \"new\"";
    CHECK(code("\"dice\": {" + dice + "}") == "ok");
    CHECK(code("\"dice\": {\"version\": 99, \"type\": \"kick\", \"seed\": \"00000001\", \"mode\": \"new\"}") == "ok");
    CHECK(code("\"dice\": []") == "SQN-F013" && code("\"locks\": 1") == "SQN-F013");
    CHECK(code("\"dice\": {}") == "SQN-F012");
    for (const char* bad : {"\"version\": 0, \"type\": \"kick\", \"seed\": \"00000001\", \"mode\": \"new\"",
                            "\"version\": 1, \"type\": \"snare\", \"seed\": \"00000001\", \"mode\": \"new\"",
                            "\"version\": 1, \"type\": \"kick\", \"seed\": \"1\", \"mode\": \"new\"",
                            "\"version\": 1, \"type\": \"kick\", \"seed\": \"00000001\", \"mode\": \"x\""})
        CHECK(code(std::string("\"dice\": {") + bad + "}") == "SQN-F014");
    CHECK(code("\"dice\": {" + dice + ", \"strengthNew\": 101}") == "SQN-F014");
    CHECK(code("\"dice\": {" + dice + ", \"strengthMutate\": 1.5}") == "SQN-F014");
    CHECK(code("\"locks\": {}") == "ok" && code("\"locks\": {\"slots\": [1], \"knobs\": [\"k64\"]}") == "ok");
    for (const char* bad : {"{\"slots\": [2]}", "{\"slots\": [0]}", "{\"slots\": [1, 1]}", "{\"slots\": [1e12]}", "{\"knobs\": [\"k65\"]}", "{\"knobs\": [\"m1\"]}",
                            "{\"knobs\": [\"k01\"]}", "{\"knobs\": [\"k1\", \"k1\"]}", "{\"slots\": [1,2,3,4,5,6,7,8,9]}"})
        CHECK(code(std::string("\"locks\": ") + bad) == "SQN-F014");
    CHECK(code("\"locks\": {\"knobs\": [1]}") == "SQN-F013");
    const ParseResult unknown = parsePatch(with("\"dice\": {" + dice + ", \"x\": 1}, \"locks\": {\"y\": []}"));
    CHECK(unknown.ok && unknown.warnings.size() == 2 && unknown.warnings[0].code == "SQN-F015");
}

// ---------------------------------------------------------------- attempts, judge, cancel

void attempts() {
    const Document start = startDoc();
    const DiceRequest q = request(DiceType::Kick, 1);
    // Candidates differ per attempt, and attempt 0 is the result without a judge.
    CHECK(serializePatch(diceCandidate(start, q, 0).doc) == serializePatch(thrown(start, q)));
    CHECK(!(diceCandidate(start, q, 0).doc == diceCandidate(start, q, 1).doc));
    int calls = 0;
    DiceResult r = roll(start, q, kJob, [&](Document& c, const DiceRequest&, const std::function<bool()>&) {
        c.settings[static_cast<size_t>(Setting::PatchGainDb)] = -3;
        return ++calls < 3 ? DiceReject::Silent : DiceReject::None;
    });
    CHECK(r.ok && r.attempts == 3 && calls == 3 && r.rejected.size() == 2 && r.doc.setting(Setting::PatchGainDb) == -3);
    calls = 0;
    r = roll(start, q, kJob, [&](Document&, const DiceRequest&, const std::function<bool()>&) { return ++calls % 3 ? DiceReject::Silent : DiceReject::TooLoud; });
    CHECK(!r.ok && !r.cancelled && r.attempts == kDiceAttempts && r.rejected.size() == 8 && r.error.code == "SQN-D001");
    CHECK(r.error.args.size() == 1 && r.error.args[0] == "still");
    // "Does not die away" names a locked Amp, and only a locked one.
    const auto rings = [](Document&, const DiceRequest&, const std::function<bool()>&) { return DiceReject::Tail; };
    CHECK(roll(start, q, kJob, rings).error.args[0] == "klingt nicht aus");
    Document held = thrown(start, q);
    const SlotDoc* amp = slotOf(held, Role::Amp);
    CHECK(amp != nullptr);
    if (amp) {
        const std::string n = std::to_string(held.slotIndex(amp->id) + 1);
        held.locks.slots = {amp->id};
        CHECK(roll(held, q, kJob, rings).error.args[0] == "klingt nicht aus, wohl wegen des gesperrten Amp in Slot " + n);
        DiceRequest en = q;
        en.lang = Lang::En;
        CHECK(roll(held, en, kJob, rings).error.args[0] == "does not die away, probably because of the locked Amp in slot " + n);
    }
    // A newer job: the result is dropped, with no error.
    std::atomic<uint64_t> newest{7};
    DiceRequest j = q;
    j.job = 7;
    CHECK(roll(start, j, newest).ok);
    r = roll(start, j, newest, [&](Document&, const DiceRequest&, const std::function<bool()>& cancelled) {
        CHECK(!cancelled());
        newest = 8;
        CHECK(cancelled());
        return DiceReject::Cancelled;
    });
    CHECK(!r.ok && r.cancelled && r.attempts == 1 && r.error.code.empty());
    r = roll(start, j, newest);
    CHECK(r.cancelled && r.attempts == 0);
    // Cost: one such Shaper leaves one voice (four notes are needed), two are over the budget altogether.
    auto powSum = [](const std::string& in) {
        std::vector<std::string> t;
        for (int i = 1; i <= 36; ++i) t.push_back("pow(abs(" + in + ") + " + std::to_string(i * 13) + ".5, 1.3)");
        while (t.size() > 1) {  // balanced: a left-nested sum would be too deep
            std::vector<std::string> next;
            for (size_t i = 0; i + 1 < t.size(); i += 2) next.push_back("(" + t[i] + " + " + t[i + 1] + ")");
            if (t.size() % 2) next.push_back(t.back());
            t = std::move(next);
        }
        return t.front();
    };
    Document dear = startDoc();
    dear.slots.push_back({2, "", Role::Shaper, powSum("s1"), 0, 8});
    dear.nextSlotId = 3;
    CHECK(diceCheckDocument(dear) == DiceReject::Cost);
    dear.slots.push_back({3, "", Role::Shaper, powSum("s2"), 0, 8});
    dear.nextSlotId = 4;
    CHECK(diceCheckDocument(dear) == DiceReject::Cost);
    Document silentAmp = startDoc();
    silentAmp.slots.push_back({2, "", Role::Amp, "1"});
    CHECK(diceCheckDocument(silentAmp) == DiceReject::Document);
}

}  // namespace

// ---------------------------------------------------------------- block calls (patch format 4)

BlockCopy blockCopy(const char* id) { return BlockLibrary::builtin().get(id)->copy(); }

uint64_t soundOf(const Document& d) {
    return render::fnv1a(render::renderNotes(toPatchDef(d), {{0.0, 0.3, 36, 100.0}}, render::blockOptions()));
}

// A hand-made patch with one slot per role; Amp and Shaper call blocks.
Document blockDoc() {
    Document d;
    d.slots = {{1, "", Role::NoteIndex, "note"},     {2, "", Role::Gate, "1"},
               {3, "", Role::Pitch, "k1"},           {4, "", Role::Amp, "heartbeat(k5, k6) * gate * m3"},
               {5, "", Role::Osc, "sin(tau * ph)"},  {6, "", Role::Shaper, "softclip(x, k7) + 0 * s1"},
               {7, "", Role::Filter, "400 + k8"}};
    d.slots[4].pitchSource = 3;
    d.nextSlotId = 8;
    d.knobs[0] = {90.0f, 90.0f, "", 0.0f, 2000.0f};
    d.knobs[4] = {1.25f, 1.25f, "", 0.5f, 4.0f};
    d.knobs[5] = {0.035f, 0.035f, "", 0.01f, 0.2f};
    d.knobs[6] = {2.0f, 2.0f, "", 0.1f, 10.0f};
    d.knobs[7] = {800.0f, 800.0f, "", 0.0f, 5000.0f};
    d.blocks = {blockCopy("heartbeat"), blockCopy("softclip")};
    return d;
}

void blockCalls() {
    const auto reloads = [](const Document& d) {
        const ParseResult r = parsePatch(serializePatch(d));
        return r.ok && r.doc == d;
    };
    const Document start = blockDoc();
    CHECK(validateDocument(start).empty() && reloads(start));

    // Lock reads: arguments count (knobs, macros, slots); block and argument names do not.
    {
        Document d = start;
        d.slots[3].formula = "heartbeat(k5, s3) * m3";
        d.locks.slots = {4};
        const DiceLockSet l = effectiveDiceLocks(d);
        for (size_t k = 0; k < l.knobs.size(); ++k) CHECK(l.knobs[k] == (k == 4 || k == 0));  // k1 through s3
        for (size_t m = 0; m < l.macrosRead.size(); ++m) CHECK(l.macrosRead[m] == (m == 2));
        CHECK(l.slot(4) && l.slot(3) && !l.slot(1) && !l.slot(2) && !l.slot(5) && !l.slot(6) && !l.slot(7));
    }

    // Everything locked: the throw and the mutation keep formulas, copies, knobs and the sound.
    {
        Document all = start;
        all.locks.slots = {1, 2, 3, 4, 5, 6, 7};
        const uint64_t sound = soundOf(all);
        for (DiceMode mode : {DiceMode::New, DiceMode::Mutate}) {
            const DiceResult r = roll(all, request(DiceType::Kick, 11, 100, mode), kJob);
            if (mode == DiceMode::Mutate) {  // nothing left to mutate
                CHECK(!r.ok && r.error.id == ErrorId::DiceNothingToMutate);
                continue;
            }
            CHECK(r.ok && r.doc.slots == all.slots && r.doc.blocks == all.blocks && r.doc.knobs == all.knobs);
            CHECK(soundOf(r.doc) == sound && reloads(r.doc));
        }
    }

    // One locked slot with a call: its copy and knobs stay, the copy of the slot that goes is dropped.
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        Document d = start;
        d.locks.slots = {4};
        const Document after = thrown(d, request(DiceType::Kick, seed));
        const SlotDoc* amp = slotOf(after, Role::Amp);
        CHECK(amp && amp->formula == d.slots[3].formula && after.knobs[4] == d.knobs[4] && after.knobs[5] == d.knobs[5]);
        CHECK(after.blocks.size() == 1 && after.blocks[0] == blockCopy("heartbeat") && reloads(after));
        const Document moved = thrown(after, request(DiceType::Kick, seed + 100, 100, DiceMode::Mutate));
        const SlotDoc* amp2 = slotOf(moved, Role::Amp);
        CHECK(amp2 && amp2->formula == d.slots[3].formula && moved.blocks == after.blocks && moved.knobs[4] == d.knobs[4] && moved.knobs[5] == d.knobs[5]);
        CHECK(reloads(moved));
    }

    // Mutating a hand-made patch: values of block arguments move inside their ranges, formulas and copies stay.
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        const Document after = thrown(start, request(DiceType::Kick, seed, 100, DiceMode::Mutate));
        CHECK(after.slots == start.slots && after.blocks == start.blocks && after.knobs != start.knobs && reloads(after));
        for (const ParamDoc& k : after.knobs) CHECK(k.value >= k.min && k.value <= k.max);
    }
    // A copy that nothing calls (left over in memory after an edit) does not survive a mutation.
    {
        Document d = start;
        d.slots[5].formula = "x * k7";
        CHECK(thrown(d, request(DiceType::Kick, 3, 100, DiceMode::Mutate)).blocks == std::vector<BlockCopy>{blockCopy("heartbeat")});
    }

    // A version-1 record of a locked formula (with the block text) stays with it, also when it moves.
    {
        Document d = start;
        d.blocks = {{"oldblock", 1, {}, "noise()", 0.0, kBlockRolesAll}};
        d.slots[3].formula = "oldblock() * gate";
        d.slots[5].formula = "x";
        d.locks.slots = {4};
        d.version1Formulas = language2Formulas(d);
        CHECK(d.version1Formulas.size() == 1);
        const DiceCandidate c = diceCandidate(d, request(DiceType::Kick, 2), 0);
        CHECK(c.ok && c.doc.version1Formulas == d.version1Formulas);
    }
}

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "--golden") == 0) {
        determinism(true);
        return 0;
    }
    generator();
    SQN_COVERS ("P3-1.2");
    determinism(false);
    SQN_COVERS_END ();
    manyThrows();
    recipes();
    arpKeepsItsFigure();
    arpSharedKnobs();
    effectsEnd();
    locks();
    mutation();
    session();
    patchFields();
    attempts();
    blockCalls();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
