// SPDX-License-Identifier: AGPL-3.0-only
// A draft is a patch the client wrote that is NOT the instance's patch (spec 5.2, 5.3): render_preview plays it and
// save_preset keeps it as a new preset. Here: reading it, checking and levelling it, and the guide that says how to write
// one. Everything runs on the server thread, on copies.
#include <cmath>

#include "sqn/dice_net.h"
#include "sqn/patch_file.h"
#include "sqn/phrases.h"
#include "sqn/reference_catalog.h"
#include "sqn/scale.h"
#include "sqn/tags.h"
#include "tools_internal.h"

namespace sqn::mcp {
namespace {

// A sound must be quiet this long after the last key is released: the pad rule of the dice net, for every category, since
// a draft is written on purpose and a long release is not an endless one.
constexpr double kDraftTailSeconds = 4.0;
constexpr double kFxPhraseSeconds = 6.0;  // the held key of the fx phrase (phrases.h)

// What a client may not set, or what is cleaned (spec 3.4, 3.5). Runs BEFORE the compile check, so that what is checked
// is what is played and saved.
void sanitise(Document& d) {
    for (const Setting s : kPersonsSettings) d.settings[static_cast<size_t>(s)] = settingInfo(s).def;
    d.source = nullptr;
    d.dice = {};
    d.locks = {};  // a client sets no dice lock (spec 5)
    d.canvas.clear();
    d.meta.author.clear();  // never from a client
    d.meta.licence.clear();
    cleanTexts(d);
}

std::string db(double v) { return std::isfinite(v) ? numberJson(v) : std::string("null"); }

// The phrase and the level rules of the category: the types of the dice.
DiceType phraseType(int category) {
    const std::string_view id = category < 0 ? std::string_view() : std::string_view(kTags[static_cast<size_t>(category)].id);
    if (id == "kick" || id == "percussion") return DiceType::Kick;
    if (id == "bass") return DiceType::Bass;
    if (id == "stab") return DiceType::Stab;
    if (id == "pad") return DiceType::Pad;
    if (id == "fx") return DiceType::Fx;
    return DiceType::Arp;  // lead, arp and no category: a held chord
}

}  // namespace

std::string retryMembers(int afterSeconds) {
    return afterSeconds < 0 ? std::string("\"retry\":false") : "\"retry\":true,\"retry_after_seconds\":" + std::to_string(afterSeconds);
}

std::optional<ToolResult> readDraft(const json::Value& draft, Document& out) {
    std::string bytes;
    if (draft.type == json::Value::Type::String)
        bytes = draft.text;
    else if (draft.type == json::Value::Type::Object)
        writeValue(bytes, draft);
    else
        return ToolResult::invalid("draft must be an object or a text");
    ParseResult parsed = parsePatch(bytes);
    if (!parsed.ok) {
        if (parsed.errors.empty()) return noServices();
        return diagnosticError(parsed.errors.front(), "Nothing was saved or played. get_reference preset_guide shows the format.");
    }
    sanitise(parsed.doc);
    if (const auto wrong = validateDocument(parsed.doc); !wrong.empty()) return diagnosticError(wrong.front(), "Nothing was saved or played.");
    // As load_patch: every formula and node compiles, and the cost rule holds.
    const Session session(parsed.doc);
    const CompileStatus& st = session.status();
    const std::string hint = "Nothing was saved or played: the draft does not compile or costs too much. Correct it and send it again.";
    if (!st.slots.empty()) return diagnosticError(st.slots.front().errors.front(), hint, st.slots.front().slot);
    if (!st.nodes.empty()) return diagnosticError(st.nodes.front().errors.front(), hint);
    if (!st.patch.empty()) return diagnosticError(st.patch.front(), hint);
    out = std::move(parsed.doc);
    return std::nullopt;
}

std::optional<ToolResult> readPreset(const std::filesystem::path& userDir, const std::string& id, Document& out) {
    const Listed found = findListed(userDir, id);
    if (!found.preset && !found.sound) return unknownPreset();
    Document d = found.preset ? found.preset->doc : *found.sound;
    // As a draft: master and limiter at their defaults, so both are heard alike.
    for (const Setting s : kPersonsSettings) d.settings[static_cast<size_t>(s)] = settingInfo(s).def;
    const Session session(d);
    const CompileStatus& st = session.status();
    const std::string hint = "Nothing was played: the preset does not compile or costs too much.";
    if (!st.slots.empty()) return diagnosticError(st.slots.front().errors.front(), hint, st.slots.front().slot);
    if (!st.nodes.empty()) return diagnosticError(st.nodes.front().errors.front(), hint);
    if (!st.patch.empty()) return diagnosticError(st.patch.front(), hint);
    out = std::move(d);
    return std::nullopt;
}

std::optional<ToolResult> levelDraft(Document& d, const std::function<bool()>& stop, double& lufs) {
    // The safety net of the dice, without its rules of taste (noise, a low bass, a fast start, how much of it is loud):
    // those judge random throws, not a sound that was written on purpose.
    DiceLimits limits;
    limits.gapSeconds = limits.gapSecondsPad = 3600.0;
    limits.gapPeakDb = -10000.0;
    limits.loudShare = limits.flatness = 2.0;
    limits.lowShare = 0.0;
    limits.tailSeconds = limits.tailSecondsPad = kDraftTailSeconds;
    limits.fxEndSeconds = kFxPhraseSeconds + kDraftTailSeconds;
    limits.effects = true;  // the level is that of the preset as it will sound
    const DiceMeasure m = diceProbe(d, phraseType(categoryOf(d.meta.tags)), stop, limits);
    lufs = m.finalLufs;
    if (m.reject == DiceReject::None) return std::nullopt;

    std::string reason, hint, measured;
    switch (m.reject) {
        case DiceReject::Cancelled:
            return toolError(ErrorId::McpRenderLimit, "Nothing was saved: the check did not finish in time. Make the draft cheaper.",
                             retryMembers(-1));
        case DiceReject::Silent:
            reason = "silent";
            hint = "Silent or nearly silent. Check the Amp and Osc formulas; a result that is no number plays as 0.";
            measured = "\"lufs\":" + db(m.lufs) + ",\"peak_db\":" + db(m.peakDb) + ",\"minimum_lufs\":" + numberJson(limits.silentLufs);
            break;
        case DiceReject::Tail:
            reason = "never_ends";
            hint = "The sound does not end after the key is released. Let the Amp formula fall with t_off, e.g. gate + (1 - gate) * exp(-t_off * 8). A long reverb or delay counts too: shorten reverb_decay_s or lower the feedback.";
            measured = "\"tail_db\":" + db(m.tailDb) + ",\"maximum_tail_db\":" + numberJson(limits.tailPeakDb) +
                       ",\"seconds_after_release\":" + numberJson(kDraftTailSeconds);
            break;
        case DiceReject::Level:
            reason = "level";
            hint = "It cannot reach the factory level without clipping or more than 24 dB of gain. Reduce the peaks, e.g. with tanh, or raise the signal.";
            measured = "\"lufs\":" + db(m.lufs) + ",\"peak_db\":" + db(m.peakDb) + ",\"reached_lufs\":" + db(m.finalLufs) +
                       ",\"target_lufs\":" + numberJson(limits.targetLufs) + ",\"allowed_below_target\":" + numberJson(limits.maxShortfallDb);
            break;
        default:
            reason = "invalid_audio";
            hint = "The sound has extreme peaks or invalid values. Keep every signal within -1 to 1.";
            measured = "\"peak_db\":" + db(m.peakDb) + ",\"maximum_peak_db\":" + numberJson(limits.outlierPeakDb);
            break;
    }
    return toolError(ErrorId::McpDraftRefused, hint + " Nothing was saved.",
                     "\"reason\":" + jsonString(reason) + ",\"measured\":{" + measured + "}");
}

// ---------------------------------------------------------------- the guide

namespace {

// A small, complete patch. The tests save and load it, so it cannot go stale.
constexpr const char* kExamplePatch = R"json({
"format":"sqn-patch","formatVersion":5,"languageVersion":2,
"meta":{"description":"A dark, round bass with a short filter snap.","tags":["bass","dark"]},
"settings":{"voice_mode":1,"filter_resonance":0.2},
"slots":[
{"id":1,"role":"amp","formula":"min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 12))"},
{"id":2,"role":"osc","formula":"0.6 * blsaw(ph) + 0.4 * sin(tau * ph)"},
{"id":3,"role":"shaper","formula":"tanh(k2 * x)"},
{"id":4,"role":"filter","formula":"k1 + 18 * exp(-t * 8)"}],
"knobs":{
"k1":{"value":14,"default":14,"min":0,"max":48,"name":"Cutoff"},
"k2":{"value":1.5,"default":1.5,"min":0.5,"max":6,"name":"Drive"}},
"macros":{"m1":{"value":0.3,"default":0.3,"name":"Bright"},"m2":{"value":0.2,"default":0.2,"name":"Grit"}},
"macroBindings":[
{"knob":"k1","macro":"m1","min":6,"max":36},
{"knob":"k2","macro":"m2","min":0.8,"max":4},
{"setting":"filter_resonance","macro":"m1","min":0.15,"max":0.45}]
})json";

constexpr const char* kGuide =
    "Work on your own: write a draft, render_preview it with \"draft\", correct it, then save_preset with \"draft\". Do not ask the "
    "person after every step. render_preview with \"preset_id\" plays a saved preset again without sending it. First read two or three factory presets of the category (list_presets, get_preset). When all are done, finish with one short list of what you saved. A draft never touches the sound the "
    "person is playing.\n"
    "\n"
    "STRUCTURE. A draft is a .sqnpatch JSON object: format \"sqn-patch\", formatVersion 5, languageVersion 1 (2 if a formula uses "
    "a function of version 2), meta, settings, slots, knobs, macros, macroBindings. Missing values are defaults. "
    "Presets you read may carry an older formatVersion with other fields: learn the sound from them, write version 5.\n"
    "Slots: at most 8, in order s1..s8, each {id, role, formula, name?}. id is a unique number from 1. role in a file is one of "
    "osc, pitch, amp, filter, shaper, gate, note_index. What the number of a formula means per role: see roles below.\n"
    "Signal: the sound comes from the LAST osc or shaper slot. It then goes through the filter and is multiplied by the amp. A "
    "shaper reads x, the output of the nearest osc or shaper slot above it. A formula may read s1.. of slots above it only. An osc "
    "may take its pitch from a pitch slot with \"pitchSource\": <id of that slot>. At most one amp, filter, gate and note_index.\n"
    "Phase ph is in turns (0 to 1): sin(tau * ph) or sin1(ph). t is seconds since the key, t_off seconds since release, gate is 1 "
    "while held, vel and the macros are 0 to 1. Round brackets only, decimal point, powers as pow() or ^.\n"
    "For waves you hear, use blsaw(ph), blsqr(ph, width) and bltri(ph) (languageVersion 2): they do not alias, while 2 * ph - 1 "
    "or sqr() do on high notes.\n"
    "KNOBS k1 to k64: a formula reads them; give each a name (at most 14 characters), value, default and a musical range min..max.\n"
    "MACROS m1 to m8 (0 to 1): the few controls a player turns. A macro drives knobs through macroBindings "
    "{knob, macro, min, max}, an effect control or filter_resonance through {setting, macro, min, max}. At most one macro per knob or control.\n"
    "HELPERS. There are no variables: a pitch slot that no osc names in pitchSource is a free place for a value that later slots "
    "read as s1.. . Only shaper slots take \"oversample\".\n"
    "SEQUENCES. A note_index slot counts steps in settings scale (a number, see scales below) and scale_root (0 = C to 11 = B).\n"
    "EFFECTS are settings (chorus_*, delay_*, reverb_*), off by default. Block calls only work if the draft carries the copy under "
    "\"blocks\"; plain formulas are simpler.\n"
    "LEVEL. save_preset sets patch_gain_db itself to the factory level, so do not tune loudness. Keep signals within -1 to 1. Master "
    "volume and limiter of a draft are ignored, author and licence too.\n"
    "CATEGORY AND TAGS. Pass category to save_preset and add mood, genre or kind tags from the list below. Description in English. "
    "SQN marks every preset saved here as made by an AI (tag ai); do not pass that tag.\n"
    "A GOOD PRESET. It sounds musical over the range it is meant for (check a low and a high note). The amp makes it end: it falls "
    "with t_off. Two to four macros change something you can clearly hear over their whole travel. It is not costly: few oversampled "
    "shapers, little unison. Look up functions with get_reference.\n"
    "LISTENING WITHOUT EARS. render_preview returns \"sound\"; the orientation is measured on the factory presets (note 36 for "
    "basses and kicks, 48 otherwise), and it moves up with the note played.\n"
    "- brightness_hz, the centre of the spectrum: below 300 deep or sub bass, 300 to 700 dark or soft, 700 to 1500 medium, "
    "above 1500 bright, above 4000 hissy (claps, snares, hats).\n"
    "- energy_share, parts of the energy by frequency: a sub bass has most below_80hz, a pad most 80_to_300hz.\n"
    "- noise_share, 0 pure tone to 1 pure noise: tones below 0.1 (detuned pads up to 0.3), kicks 0.3 (the gliding pitch), snares 0.5, hats 0.6, claps 1.\n"
    "- attack_ms, how long the first note rises: until 3 dB below its loudest. A sound that creeps up slowly reads long even if "
    "it starts at once: look at the picture. Below 20 immediate, 200 to 600 swelling, above 900 a slow pad.\n"
    "- decay_ms, time until 20 dB down while the key is held, null if it holds: below 200 very short, 300 to 1000 plucked, "
    "above 1500 long.\n"
    "- level_at_release_db, against the loudest moment: 0 to -3 sustained, below -40 died away before the release.\n"
    "- release_ms, tail after the key: below 100 tight, above 500 long; still_sounding_at_end means longer than the render.\n"
    "- pitch_hz and pitch_cents_from_note, the fundamental: within 10 in tune, -1200 an octave below the note; null if there is "
    "no clear pitch (noise, detuned voices, a glide) or the notes differ.\n"
    "- stereo_width, 0 mono: up to 0.05 narrow, 0.05 to 0.3 wide, 0.5 unrelated channels. mono_loss_db, level lost in mono: "
    "above -1.5 is fine, below -3 a problem.\n"
    "PICTURE. With include_picture you also get level over time (light area: peak, dark line: average), the notes and a spectrogram: use it if you can see images.\n"
    "MACRO TEST. With macro_test true every macro is rendered at 0 and at 1: fix one with verdict no_audible_effect, and tame "
    "much_louder_at_1 or much_quieter_at_1. attack_change_ms and release_change_ms show what a macro for an envelope does (null: "
    "nothing to compare, e.g. still sounding at the end; then hold the note shorter).\n"
    "CLICKS. A jump in the amp is heard as a click. The usual cause is a repeating shape that ends at another value than it starts: "
    "frac(beat), ph or a step of select(). Example, ducking on the beat: smoothstep(0.05, 0.5, frac(beat)) falls from 1 to 0 at once "
    "on every beat; times (1 - smoothstep(0.95, 1, frac(beat))) it comes back softly. Let an attack last 2 ms or more, a release 5 ms.\n"
    "CHORDS AND SEQUENCES. notes is a list of {note, start_seconds, hold_seconds, velocity}; play a pad as a chord and a bass as "
    "a short line, with bpm if the formulas use beat.\n"
    "REFUSED. The error says the reason (silent, never_ends, level, invalid_audio, or a compile error) and what was measured: "
    "correct the draft and try again. Limits: one save per second and 500 per program run; a limit error says with retry and "
    "retry_after_seconds whether and when to try again. A taken name gives a free suggestion.\n"
    "CONFIRMATION. If the person has it on (default), save_preset answers {proposal_id, state: \"waiting\"}; at most 20 new "
    "sounds wait at once. Ask get_proposal and tell the person they have to accept. Only the person can switch it off.\n";

std::string example() {
    json::Value v;
    Diagnostic err;
    std::string o;
    if (json::parse(kExamplePatch, v, err)) writeValue(o, v);
    return o.empty() ? "null" : o;
}

}  // namespace

std::string presetGuideJson() {
    std::string o = "{\"name\":" + jsonString(kPresetGuideName) + ",\"guide\":" + jsonString(kGuide) + ",\"roles\":[";
    bool first = true;
    for (const RoleOutputInfo& r : kRoleOutputs) {
        std::string key;
        for (const char c : std::string_view(r.role)) {  // as in a file: note_index
            const bool upper = c >= 'A' && c <= 'Z';
            if (upper && !key.empty() && key.back() != '_') key += '_';
            key += c == '-' ? '_' : static_cast<char>(upper ? c - 'A' + 'a' : c);
        }
        o += std::string(first ? "" : ",") + "{\"role\":" + jsonString(key) + ",\"unit\":" + jsonString(r.unitEn) +
             ",\"range\":" + jsonString(r.rangeEn) + ",\"text\":" + jsonString(r.textEn) + "}";
        first = false;
    }
    std::string scales;
    for (int i = 0; i < scale::count(); ++i)
        scales += std::string(i ? "," : "") + "{\"number\":" + std::to_string(i) + ",\"name\":" + jsonString(scale::info(i).key) + "}";
    std::string categories, tags, settings;
    for (size_t i = 0; i < kTags.size(); ++i) {
        if (kTags[i].group == TagGroup::Mark) continue;
        std::string& to = static_cast<int>(i) < kCategoryCount ? categories : tags;
        to += std::string(to.empty() ? "" : ",") + jsonString(kTags[i].id);
    }
    for (int i = 0; i < kSettingCount; ++i) {
        const Setting s = static_cast<Setting>(i);
        bool persons = s == Setting::PatchGainDb;
        for (const Setting p : kPersonsSettings) persons = persons || p == s;
        if (persons) continue;
        const SettingInfo& info = settingInfo(s);
        settings += std::string(settings.empty() ? "" : ",") + "{\"name\":" + jsonString(info.name) + ",\"min\":" + numberJson(info.min) +
                    ",\"max\":" + numberJson(info.max) + ",\"default\":" + numberJson(info.def) + "}";
    }
    return o + "],\"categories\":[" + categories + "],\"tags\":[" + tags + "],\"settings\":[" + settings +
           "],\"limits\":{\"slots\":8,\"knobs\":" + std::to_string(kNumKnobs) + ",\"macros\":" + std::to_string(kNumMacros) +
           ",\"knob_name_chars\":" + std::to_string(kMaxKnobNameChars) + ",\"slot_name_chars\":" + std::to_string(kMaxSlotNameChars) +
           ",\"preset_level_lufs\":" + numberJson(kPresetLufs) + ",\"saves_per_run\":" + std::to_string(kMcpSavesPerSession) +
           "},\"scales\":[" + scales + "],\"example\":" + example() + "}";
}

}  // namespace sqn::mcp
