// A macro drives the filter resonance ({"setting": "filter_resonance"} in macroBindings, patch format 5): file, commands,
// sound (smoothing, held notes, extremes, block sizes, voice modes), dice, presets with A/B, curves.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <string>
#include <vector>

#include "sqn/commands.h"
#include "sqn/curves.h"
#include "sqn/dice.h"
#include "sqn/engine.h"
#include "sqn/patch_file.h"
#include "sqn/preset_session.h"
#include "sqn/session.h"
#include "sqn/ui_logic.h"

static int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

using namespace sqn;

namespace {

constexpr double kSr = 48000.0;
constexpr size_t kRes = static_cast<size_t>(Setting::FilterResonance);

std::string replace(std::string s, const std::string& from, const std::string& to) {
    const size_t at = s.find(from);
    if (at == std::string::npos) return s;
    return s.replace(at, from.size(), to);
}

// A saw into a low-pass two octaves above the note, held for as long as the gate is.
PatchDef saw(FilterType type = FilterType::LowPass) {
    PatchDef d;
    d.name = "saw";
    d.slots = {{Role::Amp, "0.4 * (gate + (1 - gate) * exp(-t_off * 40))"}, {Role::Osc, "blsaw(ph)", -1}, {Role::Filter, "24"}};
    d.filterType = type;
    d.filterResonance = 0.5f;
    return d;
}

Document sawDoc() {
    Document d = fromPatchDef(saw());
    for (size_t i = 0; i < d.slots.size(); ++i) d.slots[i].id = static_cast<SlotId>(i + 1);
    d.nextSlotId = 4;
    return d;
}

struct Render {
    std::vector<float> l, r;
    bool finite() const {
        return std::all_of(l.begin(), l.end(), [](float v) { return std::isfinite(v); }) && std::all_of(r.begin(), r.end(), [](float v) { return std::isfinite(v); });
    }
};

struct Ev {
    int at;
    MidiEvent::Type type;
    int note;
    float value;
};

// Renders `n` samples in blocks of `block`, cut at every event so that the events land where they say.
Render render(const PatchDef& def, std::vector<Ev> events, int n = 24000, int block = 128, VoiceMode mode = VoiceMode::Poly, float macro0 = 0.0f) {
    Synth s;
    s.prepare(kSr);
    s.setVoiceMode(mode);
    s.setMacro(0, macro0);
    const PatchCompileResult c = compilePatch(def);
    Render out;
    out.l.resize(static_cast<size_t>(n));
    out.r.resize(static_cast<size_t>(n));
    if (!c.patch) {
        CHECK(false);
        return out;
    }
    s.setPatch(compilePatch(def).patch);
    for (int pos = 0; pos < n;) {
        int len = std::min(block, n - pos);
        std::vector<MidiEvent> ev;
        for (const Ev& e : events) {
            if (e.at == pos) {
                MidiEvent m;
                m.type = e.type;
                m.note = e.note;
                m.value = e.value;
                ev.push_back(m);
            } else if (e.at > pos)
                len = std::min(len, e.at - pos);
        }
        s.process(out.l.data() + pos, out.r.data() + pos, len, nullptr, ev.data(), static_cast<int>(ev.size()));
        pos += len;
    }
    return out;
}

Ev on(int at, int note) { return {at, MidiEvent::Type::NoteOn, note, 0.9f}; }
Ev off(int at, int note) { return {at, MidiEvent::Type::NoteOff, note, 0.0f}; }
Ev macro(int at, float v) { return {at, MidiEvent::Type::Macro, 0, v}; }

float maxStep(const std::vector<float>& x, size_t from, size_t to) {
    float m = 0.0f;
    for (size_t i = from + 1; i < to; ++i) m = std::max(m, std::fabs(x[i] - x[i - 1]));
    return m;
}
float maxDiff(const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to) {
    float m = 0.0f;
    for (size_t i = from; i < to; ++i) m = std::max(m, std::fabs(a[i] - b[i]));
    return m;
}

void testFile() {
    Document d = sawDoc();
    const std::string plain = serializePatch(d);
    CHECK(plain.find("\"formatVersion\": 1") != std::string::npos);
    d.resonanceMacro = {2, 0.1f, 0.85f};
    const std::string bytes = serializePatch(d);
    CHECK(bytes.find("\"formatVersion\": 5") != std::string::npos);
    CHECK(bytes.find("{\"setting\": \"filter_resonance\", \"macro\": \"m3\", \"min\": 0.1, \"max\": 0.85}") != std::string::npos);
    CHECK(bytes.find("\"filter_resonance\": 0.5") != std::string::npos);  // the own value stays stored
    const ParseResult r = parsePatch(bytes);
    CHECK(r.ok && r.warnings.empty() && r.doc == d && serializePatch(r.doc) == bytes);

    // Knob and effect bindings beside it: all three are written and read back.
    Document all = d;
    all.macroBindings = {{0, 1, 0.2f, 0.8f}};
    all.fxMacroBindings = {{static_cast<int>(Fx::ReverbMix), 1, 0.0f, 1.0f}};
    const ParseResult a = parsePatch(serializePatch(all));
    CHECK(a.ok && a.warnings.empty() && a.doc == all && serializePatch(a.doc) == serializePatch(all));

    // The order of the entries means nothing: written backwards, the same document. Twice the same knob names the place.
    all.knobs[1] = all.knobs[0];
    all.macroBindings = {{0, 1, 0.2f, 0.8f}, {1, 2, 0.1f, 0.9f}};
    all.fxMacroBindings = {{static_cast<int>(Fx::DelayMix), 0, 0.0f, 1.0f}, {static_cast<int>(Fx::ReverbMix), 1, 0.0f, 1.0f}};
    Document backwards = all;
    std::reverse(backwards.macroBindings.begin(), backwards.macroBindings.end());
    std::reverse(backwards.fxMacroBindings.begin(), backwards.fxMacroBindings.end());
    CHECK(serializePatch(backwards) != serializePatch(all));
    const ParseResult b = parsePatch(serializePatch(backwards));
    CHECK(b.ok && b.doc == parsePatch(serializePatch(all)).doc && serializePatch(b.doc) == serializePatch(all));
    backwards.macroBindings[0].knob = 0;
    const ParseResult twice = parsePatch(serializePatch(backwards));
    CHECK(!twice.ok && twice.errors[0].code == "SQN-F014" && twice.errors[0].args.at(0) == "macroBindings[1].knob");

    d.resonanceMacro = {};
    CHECK(serializePatch(d) == plain);  // unbound: the file of before

    // An older format number must not carry the entry, a newer one is refused as a whole.
    for (const char* v : {"2", "3", "4"}) CHECK(!parsePatch(replace(bytes, "\"formatVersion\": 5", std::string("\"formatVersion\": ") + v)).ok);
    // Format 1 knows no macro bindings at all: the field is warned about and left out, as for every field of a later format.
    const ParseResult one = parsePatch(replace(bytes, "\"formatVersion\": 5", "\"formatVersion\": 1"));
    CHECK(one.ok && !one.warnings.empty() && one.doc.resonanceMacro.macro == -1);
    const ParseResult newer = parsePatch(replace(bytes, "\"formatVersion\": 5", "\"formatVersion\": 6"));
    CHECK(!newer.ok && newer.errors[0].code == "SQN-F010");
    CHECK(!parsePatch(replace(bytes, "\"max\": 0.85", "\"max\": 1.5")).ok);
    CHECK(!parsePatch(replace(bytes, "\"min\": 0.1", "\"min\": -0.1")).ok);
    CHECK(!parsePatch(replace(bytes, "\"min\": 0.1", "\"min\": NaN")).ok);
    CHECK(!parsePatch(replace(bytes, "\"max\": 0.85", "\"max\": 1e999")).ok);
    CHECK(!parsePatch(replace(bytes, "\"macro\": \"m3\"", "\"macro\": \"m9\"")).ok);
    CHECK(!parsePatch(replace(bytes, ", \"max\": 0.85", "")).ok);
    const std::string entry = "{\"setting\": \"filter_resonance\", \"macro\": \"m3\", \"min\": 0.1, \"max\": 0.85}";
    CHECK(!parsePatch(replace(bytes, entry, entry + ",\n    " + entry)).ok);  // twice

    Document bad = sawDoc();
    bad.resonanceMacro = {8, 0.0f, 1.0f};
    CHECK(!validateDocument(bad).empty());
    bad.resonanceMacro = {0, std::numeric_limits<float>::quiet_NaN(), 1.0f};
    CHECK(!validateDocument(bad).empty());
    bad.resonanceMacro = {0, 0.0f, 1.01f};
    CHECK(!validateDocument(bad).empty());
}

void testCommands() {
    Session s(sawDoc());
    const Document start = s.document();
    CHECK(s.execute(BindResonanceMacro{0, 0.2f, 0.9f}).ok && s.undoDepth() == 1);
    CHECK(s.execute(BindResonanceMacro{0, 0.2f, 0.9f}).changed == false && s.undoDepth() == 1);
    const Document bound = s.document();
    CHECK(s.execute(BindResonanceMacro{1, 0.3f, 0.7f}).ok && s.undoDepth() == 2);
    CHECK(s.undo().ok && s.document() == bound);
    CHECK(s.redo().ok && s.document().resonanceMacro == (MacroBind{1, 0.3f, 0.7f}));

    // A drag of the range is one step.
    s.beginGesture();
    for (int i = 0; i < 10; ++i) CHECK(s.execute(BindResonanceMacro{1, 0.3f + 0.01f * static_cast<float>(i), 0.7f}).ok);
    s.endGesture();
    CHECK(s.undoDepth() == 3);
    CHECK(s.undo().ok && s.document().resonanceMacro == (MacroBind{1, 0.3f, 0.7f}));

    // The own value can change while bound and counts again after unbinding.
    CHECK(s.execute(SetSetting{Setting::FilterResonance, 0.25}).ok);
    CHECK(effectiveSetting(s.document(), Setting::FilterResonance) == static_cast<double>(0.3f + 0.0f * (0.7f - 0.3f)));
    CHECK(s.execute(SetParam{ParamKind::Macro, 1, 1.0f}).ok);
    int m = -2;
    CHECK(effectiveSetting(s.document(), Setting::FilterResonance, &m) == static_cast<double>(0.7f) && m == 1);
    CHECK(s.execute(UnbindResonanceMacro{}).ok);
    CHECK(effectiveSetting(s.document(), Setting::FilterResonance, &m) == 0.25 && m == -1);
    CHECK(s.undo().ok && s.document().resonanceMacro.macro == 1);
    CHECK(s.redo().ok && s.document().resonanceMacro.macro == -1);
    while (s.canUndo()) CHECK(s.undo().ok);
    CHECK(s.document() == start);

    CHECK(s.execute(UnbindResonanceMacro{}).changed == false && s.undoDepth() == 0);
    CHECK(s.execute(BindResonanceMacro{-1, 0.0f, 1.0f}).errors[0].code == "SQN-C012");
    CHECK(s.execute(BindResonanceMacro{8, 0.0f, 1.0f}).errors[0].code == "SQN-C012");
    CHECK(s.execute(BindResonanceMacro{0, std::numeric_limits<float>::quiet_NaN(), 1.0f}).errors[0].code == "SQN-C010");
    CHECK(s.execute(BindResonanceMacro{0, 0.0f, std::numeric_limits<float>::infinity()}).errors[0].code == "SQN-C010");
    CHECK(s.execute(BindResonanceMacro{0, -0.1f, 1.0f}).errors[0].code == "SQN-C011");
    CHECK(s.execute(BindResonanceMacro{0, 0.0f, 1.1f}).errors[0].code == "SQN-C011");
    CHECK(s.document() == start);

    // The one pair of functions the UI uses.
    CHECK(takesMacro(Setting::FilterResonance) && takesMacro(Setting::ReverbMix) && !takesMacro(Setting::Unison));
    CHECK(s.execute(bindSettingMacro(Setting::FilterResonance, 2, 0.0f, 1.0f)).ok && settingMacro(s.document(), Setting::FilterResonance).macro == 2);
    CHECK(s.execute(bindSettingMacro(Setting::ReverbMix, 3, 0.0f, 1.0f)).ok && settingMacro(s.document(), Setting::ReverbMix).macro == 3);
    CHECK(!s.execute(bindSettingMacro(Setting::Unison, 0, 0.0f, 1.0f)).ok && !s.execute(unbindSettingMacro(Setting::Unison)).ok);
    CHECK(usedMacros(s.document()) == (std::vector<int>{2, 3}));
    CHECK(s.execute(unbindSettingMacro(Setting::FilterResonance)).ok && usedMacros(s.document()) == (std::vector<int>{3}));
}

void testSound() {
    const std::vector<Ev> note = {on(0, 45), off(20000, 45)};
    for (FilterType type : {FilterType::LowPass, FilterType::HighPass, FilterType::BandPass}) {
        // lo == hi is the fixed setting bit for bit, and the own value does not count.
        PatchDef fixed = saw(type), bound = saw(type);
        bound.filterResonance = 0.93f;
        bound.resonanceMacro = {0, 0.5f, 0.5f};
        CHECK(render(fixed, note).l == render(bound, note).l);
        bound.resonanceMacro = {0, 0.0f, 0.5f};
        CHECK(render(fixed, note).l == render(bound, note, 24000, 128, VoiceMode::Poly, 1.0f).l);
    }

    PatchDef bound = saw();
    bound.resonanceMacro = {0, 0.0f, 1.0f};

    // Extremes: the ends of the macro, values outside 0..1, NaN and infinity. Never NaN at the output; NaN counts as 0.
    const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
    const Render low = render(bound, note);
    for (float v : {0.0f, 1.0f, -3.0f, 7.0f, nan, inf, -inf}) {
        const Render a = render(bound, note, 24000, 128, VoiceMode::Poly, v);
        CHECK(a.finite() && maxDiff(a.l, std::vector<float>(a.l.size(), 0.0f), 0, a.l.size()) <= 1.0f);
        if (v != v) CHECK(a.l == low.l);
        CHECK(render(bound, {on(0, 45), macro(1000, v), off(20000, 45)}).finite());
    }
    PatchDef wild = bound;
    wild.resonanceMacro = {0, nan, inf};  // compilePatch drops it: the fixed value counts
    CHECK(render(wild, note).l == render(saw(), note).l);
    wild.resonanceMacro = {0, 1.0f, 0.0f};  // reversed ends are fine
    CHECK(render(wild, note, 24000, 128, VoiceMode::Poly, 0.0f).l == render(bound, note, 24000, 128, VoiceMode::Poly, 1.0f).l);

    // A held note follows the macro, without a step: 10 ms glide, then the sound of the new position.
    constexpr size_t kJump = 9600;
    const Render jump = render(bound, {on(0, 45), macro(static_cast<int>(kJump), 1.0f)});
    const Render stay = render(bound, {on(0, 45)});
    const Render high = render(bound, {on(0, 45)}, 24000, 128, VoiceMode::Poly, 1.0f);
    CHECK(maxDiff(jump.l, stay.l, 0, kJump) == 0.0f);
    CHECK(maxDiff(jump.l, stay.l, kJump, kJump + 4) < 1.0e-3f);  // starts where it was
    CHECK(maxDiff(jump.l, stay.l, kJump, kJump + 4800) > 0.02f);  // and moves
    CHECK(maxStep(jump.l, kJump - 1, kJump + 4800) <= 1.1f * std::max(maxStep(stay.l, 0, 24000), maxStep(high.l, 4800, 24000)));  // no click
    // Block sizes do not matter, with jumps in both directions.
    const std::vector<Ev> moves = {on(0, 45), macro(3001, 1.0f), macro(3500, 0.2f), macro(9000, 0.9f), off(20000, 45), on(21000, 52)};
    const Render ref = render(bound, moves);
    for (int block : {1, 37, 64, 512}) CHECK(render(bound, moves, 24000, block).l == ref.l);

    // Poly, mono and legato, with and without unison: the same whatever the blocks, finite.
    for (VoiceMode mode : {VoiceMode::Poly, VoiceMode::Mono, VoiceMode::Legato})
        for (int unison : {1, 8}) {
            PatchDef d = bound;
            d.unison = unison;
            d.unisonDetuneCents = 15.0f;
            d.unisonWidth = 0.8f;
            const std::vector<Ev> ev = {on(0, 45), macro(2000, 0.9f), on(4000, 52), macro(6000, 0.1f), off(8000, 52), macro(8000, 1.0f), off(16000, 45)};
            const Render a = render(d, ev, 24000, 128, mode), b = render(d, ev, 24000, 33, mode);
            CHECK(a.finite() && a.l == b.l && a.r == b.r);
        }

    // A morph node in front of the filter.
    PatchDef morph = bound;
    morph.slots = {{Role::Amp, "0.4 * gate"}, {Role::Osc, "blsaw(ph)", -1}, {Role::Osc, "blsqr(ph, 0.5)", -1}, {Role::Filter, "24"}};
    morph.morphs[0].present = true;
    morph.morphs[0].a = {false, 1};
    morph.morphs[0].b = {false, 2};
    morph.morphs[0].pos = 0.5f;
    const Render m = render(morph, moves);
    CHECK(m.finite() && m.l == render(morph, moves, 24000, 37).l && maxDiff(m.l, std::vector<float>(24000, 0.0f), 0, 24000) > 0.01f);
}

// Through the session: moving the macro needs no new patch and reaches a held note; binding publishes one.
void testLive() {
    PatchExchange ex;
    Synth synth;
    synth.prepare(kSr);
    synth.attachExchange(&ex);
    Session s(sawDoc(), &ex);
    s.setSynth(&synth);
    CHECK(s.execute(BindResonanceMacro{0, 0.0f, 1.0f}).ok);
    std::vector<float> l(9600), r(9600);
    MidiEvent note;
    note.type = MidiEvent::Type::NoteOn;
    note.note = 45;
    note.value = 0.9f;
    synth.process(l.data(), r.data(), 4800, nullptr, &note, 1);
    synth.process(l.data(), r.data(), 9600);
    const float before = maxStep(l, 0, l.size());
    CHECK(s.execute(SetParam{ParamKind::Macro, 0, 1.0f}).ok);
    CHECK(ex.takePending() == nullptr);  // values only, no recompile
    synth.process(l.data(), r.data(), 9600);
    synth.process(l.data(), r.data(), 9600);
    CHECK(std::fabs(maxStep(l, 0, l.size()) - before) > 0.001f);
}

Document bindable(DiceType type) {
    DiceRequest q;
    q.type = type;
    q.seed = 4711;
    q.strength = 100;
    Document start;
    start = diceCandidate(start, q, 0).doc;
    start.resonanceMacro = {4, 0.3f, 0.9f};
    start.macros[4].name = "Squeal";
    start.macros[4].value = start.macros[4].def = 0.75f;
    return start;
}

void testDice() {
    for (DiceType type : {DiceType::Kick, DiceType::Bass, DiceType::Arp, DiceType::Pad}) {
        Document start = bindable(type);
        const auto filter = std::find_if(start.slots.begin(), start.slots.end(), [](const SlotDoc& s) { return s.role == Role::Filter; });
        DiceRequest q;
        q.type = type;
        q.strength = 100;
        for (int k = 0; k < 20; ++k) {
            q.seed = static_cast<uint64_t>(100 + k);
            q.mode = DiceMode::New;
            const DiceCandidate c = diceCandidate(start, q, 0);
            CHECK(c.ok && c.doc.resonanceMacro.macro == -1);
            if (filter == start.slots.end()) continue;
            Document locked = start;
            locked.locks.slots = {filter->id};
            const DiceCandidate kept = diceCandidate(locked, q, 0);
            CHECK(kept.ok && kept.doc.resonanceMacro == start.resonanceMacro && kept.doc.settings[kRes] == start.settings[kRes]);
            CHECK(kept.doc.macros[4] == start.macros[4] && validateDocument(kept.doc).empty());
            // Bound to one of the dice's own macros: name and value stay too.
            locked.resonanceMacro.macro = 0;
            locked.macros[0].name = "Mine";
            locked.macros[0].value = 0.125f;
            const DiceCandidate own = diceCandidate(locked, q, 0);
            CHECK(own.ok && own.doc.macros[0].name == "Mine" && own.doc.macros[0].value == 0.125f);

            q.mode = DiceMode::Mutate;
            const DiceCandidate mutated = diceCandidate(start, q, 0);
            if (mutated.ok) CHECK(mutated.doc.resonanceMacro == start.resonanceMacro && mutated.doc.settings[kRes] == start.settings[kRes]);
        }
    }
}

void testPresets() {
    Session s(sawDoc());
    PresetSession p(s);
    Document preset = sawDoc();
    preset.name = "bound";
    preset.resonanceMacro = {0, 0.2f, 0.8f};
    CHECK(p.loadSound(preset).ok && !isModified(s.document()) && s.document().resonanceMacro == preset.resonanceMacro);

    CHECK(s.execute(BindResonanceMacro{0, 0.2f, 0.6f}).ok && isModified(s.document()));
    CHECK(p.backToOriginal().ok && !isModified(s.document()) && s.document().resonanceMacro == preset.resonanceMacro);
    CHECK(s.undo().ok && s.document().resonanceMacro.hi == 0.6f);

    // A/B: each place keeps its own binding; copying gives the other one the same.
    CHECK(p.selectAb(1).ok || p.ab() == 1);
    CHECK(s.execute(UnbindResonanceMacro{}).ok);
    CHECK(p.selectAb(0).ok && s.document().resonanceMacro.macro == 0);
    CHECK(p.selectAb(1).ok && s.document().resonanceMacro.macro == -1);
    CHECK(p.selectAb(0).ok);
    p.copyAbToOther();
    CHECK(p.selectAb(1).ok || p.ab() == 1);
    CHECK(s.document().resonanceMacro.macro == 0);

    // The project state.
    Session t;
    CHECK(t.loadFromBytes(s.save()).ok && t.document().resonanceMacro == s.document().resonanceMacro && t.save() == s.save());
}

// The filter curve shows what the macro makes of the resonance.
void testCurve() {
    Document d = sawDoc();
    d.resonanceMacro = {0, 0.0f, 0.95f};
    Document fixed = sawDoc();
    curves::CurveSource a, b;
    a.update(d);
    b.update(fixed);
    for (float m : {0.0f, 1.0f}) {
        d.macros[0].value = m;
        fixed.settings[kRes] = static_cast<double>(m * 0.95f);
        const curves::Curve x = a.curve(d, 2), y = b.curve(fixed, 2);
        CHECK(x.valid && x.y == y.y && x.markerY == y.markerY);
    }
}

}  // namespace

int main() {
    testFile();
    testCommands();
    testSound();
    testLive();
    testDice();
    testPresets();
    testCurve();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures ? 1 : 0;
}
