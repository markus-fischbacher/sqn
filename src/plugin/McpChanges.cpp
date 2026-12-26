// SPDX-License-Identifier: AGPL-3.0-only
#include "McpChanges.h"

#include <algorithm>
#include <cmath>

#include "Ui.h"
#include "sqn/blocks.h"
#include "sqn/effects.h"
#include "sqn/number_knob.h"
#include "sqn/param_names.h"
#include "sqn/scale.h"
#include "sqn/tags.h"

namespace ui
{
namespace
{
bool invisible (juce::juce_wchar c)
{
    // also what looks like a blank but is a letter or a symbol (Hangul filler, Braille blank), and variation selectors
    return c < 0x20 || (c >= 0x7f && c <= 0x9f) || c == 0xad || c == 0x061c || c == 0x115f || c == 0x1160 || c == 0x17b4 || c == 0x17b5
           || c == 0x180e || c == 0x2800 || c == 0x3164 || c == 0xffa0 || (c >= 0xfe00 && c <= 0xfe0f) || (c >= 0x200b && c <= 0x200f)
           || (c >= 0x2028 && c <= 0x202e) || (c >= 0x2060 && c <= 0x206f) || c == 0xfeff || (c >= 0xfff9 && c <= 0xfffb)
           || (c >= 0xe0000 && c <= 0xe007f);
}

// Runs of blanks, tabs and line breaks become one blank: padding cannot push anything out of sight.
juce::String oneBlank (const juce::String& in)
{
    juce::String out;
    bool blank = false;
    for (auto p = in.getCharPointer(); ! p.isEmpty();)
    {
        const auto c = p.getAndAdvance();
        const bool now = c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0xa0 || (c >= 0x2000 && c <= 0x200a) || c == 0x202f || c == 0x205f || c == 0x3000;
        if (! (now && blank))
            out += now ? juce::String (" ") : juce::String::charToString (c);
        blank = now;
    }
    return out;
}
juce::String text (const std::string& s) { return visibleText (oneBlank (juce::String::fromUTF8 (s.c_str()))); }
juce::String quoted (const std::string& s) { return s.empty() ? tr (Text::mcp_none) : "\"" + text (s) + "\""; }

// Up to four decimals, no trailing zeros, always a decimal point (CLAUDE.md: numbers look the same in both languages).
juce::String number (double v)
{
    if (std::abs (v - std::round (v)) < 1.0e-9)
        return juce::String (static_cast<juce::int64> (std::llround (v)));
    auto s = juce::String (v, 4);
    return s.trimCharactersAtEnd ("0");
}

juce::String onOff (bool on) { return tr (on ? Text::common_on : Text::common_off); }

juce::String settingLabel (sqn::Setting s)
{
    using S = sqn::Setting;
    const auto fx = [] (Text group, Text control) { return tr (group) + " " + tr (control); };
    switch (s)
    {
        case S::Unison: return tr (Text::setting_unison_voices);
        case S::UnisonDetuneCents: return tr (Text::setting_unison_detune);
        case S::UnisonWidth: return tr (Text::setting_unison_width);
        case S::FilterResonance: return tr (Text::setting_resonance);
        case S::Polyphony: return tr (Text::setting_voices);
        case S::VoiceMode: return tr (Text::setting_voice_mode);
        case S::GlideTime: return tr (Text::setting_glide);
        case S::PitchBendRange: return tr (Text::setting_bend_range);
        case S::TuningA4: return tr (Text::setting_tuning);
        case S::FilterType: return tr (Text::setting_filter_type);
        case S::MasterGainDb: return "Master (dB)";
        case S::LimiterCeilingDb: return tr (Text::mcp_limiter_ceiling);
        case S::PatchGainDb: return tr (Text::mcp_patch_gain);
        case S::Scale: return tr (Text::setting_scale);
        case S::ScaleRoot: return tr (Text::setting_scale_root);
        case S::Limiter: return tr (Text::setting_limiter);
        case S::StartPhase: return tr (Text::setting_start_phase);
        case S::ChorusOn: return tr (Text::fx_chorus);
        case S::ChorusMix: return fx (Text::fx_chorus, Text::fx_mix);
        case S::ChorusRate: return fx (Text::fx_chorus, Text::fx_chorus_rate);
        case S::ChorusDepth: return fx (Text::fx_chorus, Text::fx_chorus_depth);
        case S::DelayOn: return tr (Text::fx_delay);
        case S::DelayMix: return fx (Text::fx_delay, Text::fx_mix);
        case S::DelaySync: return fx (Text::fx_delay, Text::fx_delay_sync);
        case S::DelayTimeMs: return fx (Text::fx_delay, Text::fx_delay_time);
        case S::DelayNote: return fx (Text::fx_delay, Text::fx_delay_note);
        case S::DelayFeedback: return fx (Text::fx_delay, Text::fx_delay_feedback);
        case S::DelayPingPong: return fx (Text::fx_delay, Text::fx_delay_pingpong);
        case S::DelayLowCut: return fx (Text::fx_delay, Text::fx_delay_lowcut);
        case S::DelayHighCut: return fx (Text::fx_delay, Text::fx_delay_highcut);
        case S::ReverbOn: return tr (Text::fx_reverb);
        case S::ReverbMix: return fx (Text::fx_reverb, Text::fx_mix);
        case S::ReverbDecay: return fx (Text::fx_reverb, Text::fx_reverb_decay);
        case S::ReverbDamping: return fx (Text::fx_reverb, Text::fx_reverb_damping);
        case S::ReverbPredelay: return fx (Text::fx_reverb, Text::fx_reverb_predelay);
        case S::ReverbQuality: return fx (Text::fx_reverb, Text::fx_reverb_quality);
        case S::Count: break;
    }
    return {};
}

juce::String settingValue (sqn::Setting s, double v)
{
    using S = sqn::Setting;
    const int i = juce::roundToInt (v);
    if (s == S::Limiter || s == S::ChorusOn || s == S::DelayOn || s == S::ReverbOn || s == S::DelayPingPong)
        return onOff (i != 0);
    if (s == S::StartPhase)
        return tr (i == 0 ? Text::setting_start_same : Text::setting_start_varying);
    if (s == S::VoiceMode)
        return i == 0 ? tr (Text::setting_poly) : i == 1 ? juce::String ("Mono") : juce::String ("Legato");
    if (s == S::FilterType)
        return tr (i == 0 ? Text::setting_lowpass : i == 1 ? Text::setting_highpass : Text::setting_bandpass);
    if (s == S::Scale)
        return juce::String::fromUTF8 (lang() == sqn::Lang::De ? sqn::scale::info (i).nameDe : sqn::scale::info (i).nameEn);
    if (s == S::ScaleRoot)
    {
        const juce::StringArray roots { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return roots[juce::jlimit (0, 11, i)];
    }
    if (s == S::DelaySync)
        return tr (i == 0 ? Text::fx_sync_free : Text::fx_sync_tempo);
    if (s == S::DelayNote)
        return sqn::delayNoteName (i);
    if (s == S::ReverbQuality)
        return tr (i == 0 ? Text::fx_quality_low : i == 1 ? Text::fx_quality_normal : Text::fx_quality_high);
    return number (v);
}

struct Out
{
    juce::StringArray lines;
    void change (const juce::String& what, const juce::String& from, const juce::String& to)
    {
        lines.add (tr (Text::mcp_change_value, { { "what", what }, { "old", from }, { "new", to } }));
    }
    void formula (const juce::String& what, const std::string& from, const std::string& to)
    {
        lines.add (tr (Text::mcp_change_formula, { { "what", what }, { "old", text (from) }, { "new", text (to) } }));
    }
};

// A knob's or macro's name in a title reads as the window shows it (a shipped German name in English); a change of the name
// itself shows the stored words.
juce::String shownName (const std::string& stored, bool macro)
{
    return text (sqn::shownParamName (stored, lang(), macro));
}

juce::String macroTitle (const sqn::Document& d, size_t macro)
{
    const auto& m = d.macros[macro];
    return "M" + juce::String (static_cast<int> (macro) + 1) + (m.name.empty() ? juce::String() : " " + shownName (m.name, true));
}

juce::String slotTitle (const sqn::Document& d, size_t index)
{
    const auto& s = d.slots[index];
    auto t = "Slot " + juce::String (static_cast<int> (index) + 1) + " (" + juce::String (sqn::roleName (s.role));
    if (! s.name.empty())
        t += ", " + text (s.name);
    return t + ")";
}

juce::String knobTitle (const sqn::Document& d, int knob)
{
    const auto& k = d.knobs[static_cast<size_t> (knob)];
    return "K" + juce::String (knob + 1) + (k.name.empty() ? juce::String() : " " + shownName (k.name, false));
}

void params (Out& out, const juce::String& title, const sqn::ParamDoc& a, const sqn::ParamDoc& b)
{
    if (a.name != b.name)
        out.change (title + ", " + tr (Text::mcp_name), quoted (a.name), quoted (b.name));
    if (! juce::exactlyEqual (a.value, b.value))
        out.change (title, number (a.value), number (b.value));
    if (! juce::exactlyEqual (a.def, b.def))
        out.change (title + ", " + tr (Text::mcp_default), number (a.def), number (b.def));
    if (! juce::exactlyEqual (a.min, b.min) || ! juce::exactlyEqual (a.max, b.max))
        out.change (title + ", " + tr (Text::mcp_range), number (a.min) + " ... " + number (a.max), number (b.min) + " ... " + number (b.max));
}

juce::String input (const sqn::NodeInputDoc& in, const sqn::Document& d)
{
    if (in.ref == 0)
        return tr (Text::mcp_none);
    if (in.morph)
        return "Morph " + juce::String (static_cast<int> (in.ref));
    const int i = d.slotIndex (in.ref);
    return i >= 0 ? slotTitle (d, static_cast<size_t> (i)) : "Slot ?";
}

void slots (Out& out, const sqn::Document& a, const sqn::Document& b)
{
    for (size_t i = 0; i < a.slots.size(); ++i)
        if (b.slotIndex (a.slots[i].id) < 0)
            out.lines.add (tr (Text::mcp_slot_removed, { { "what", slotTitle (a, i) }, { "formula", text (a.slots[i].formula) } }));
    // The order of the slots that stay, whatever else is added or removed.
    std::vector<sqn::SlotId> was0, now0;
    for (const auto& s : a.slots)
        if (b.slotIndex (s.id) >= 0)
            was0.push_back (s.id);
    for (const auto& s : b.slots)
        if (a.slotIndex (s.id) >= 0)
            now0.push_back (s.id);
    const bool reordered = was0 != now0;
    for (size_t j = 0; j < b.slots.size(); ++j)
    {
        const auto& now = b.slots[j];
        const int i = a.slotIndex (now.id);
        if (i < 0)
        {
            out.lines.add (tr (Text::mcp_slot_added, { { "what", slotTitle (b, j) }, { "formula", text (now.formula) } }));
            continue;
        }
        const auto& was = a.slots[static_cast<size_t> (i)];
        const auto title = slotTitle (b, j);
        if (static_cast<size_t> (i) != j && (reordered || a.slots.size() == b.slots.size()))
            out.change (title + ", " + tr (Text::mcp_position), juce::String (i + 1), juce::String (static_cast<int> (j) + 1));
        if (was.role != now.role)
            out.change (title + ", " + tr (Text::mcp_role), sqn::roleName (was.role), sqn::roleName (now.role));
        if (was.name != now.name)
            out.change (title + ", " + tr (Text::mcp_name), quoted (was.name), quoted (now.name));
        if (was.formula != now.formula)
            out.formula (title, was.formula, now.formula);
        if (was.bypass != now.bypass)
            out.change (title, onOff (! was.bypass), onOff (! now.bypass));
        if (was.oversample != now.oversample)
            out.change (title + ", Oversampling", juce::String (was.oversample), juce::String (now.oversample));
        if (was.adaa != now.adaa)
            out.change (title + ", ADAA", onOff (was.adaa), onOff (now.adaa));
        if (was.pitchSource != now.pitchSource)
            out.change (title + ", " + tr (Text::mcp_pitch_source), input ({ false, was.pitchSource }, a), input ({ false, now.pitchSource }, b));
    }
}

void bindings (Out& out, const sqn::Document& a, const sqn::Document& b)
{
    const auto line = [] (const sqn::Document& d, const sqn::MacroBinding& m)
    { return knobTitle (d, m.knob) + " -> M" + juce::String (m.macro + 1) + " (" + number (m.lo) + " ... " + number (m.hi) + ")"; };
    for (const auto& m : a.macroBindings)
        if (std::find (b.macroBindings.begin(), b.macroBindings.end(), m) == b.macroBindings.end())
            out.lines.add (tr (Text::mcp_binding_removed, { { "what", line (a, m) } }));
    for (const auto& m : b.macroBindings)
        if (std::find (a.macroBindings.begin(), a.macroBindings.end(), m) == a.macroBindings.end())
            out.lines.add (tr (Text::mcp_binding_added, { { "what", line (b, m) } }));
    const auto fx = [] (const sqn::FxMacroBinding& m)
    { return settingLabel (sqn::settingOf (static_cast<sqn::Fx> (m.fx))) + " -> M" + juce::String (m.macro + 1) + " (" + number (m.lo) + " ... " + number (m.hi) + ")"; };
    for (const auto& m : a.fxMacroBindings)
        if (std::find (b.fxMacroBindings.begin(), b.fxMacroBindings.end(), m) == b.fxMacroBindings.end())
            out.lines.add (tr (Text::mcp_binding_removed, { { "what", fx (m) } }));
    for (const auto& m : b.fxMacroBindings)
        if (std::find (a.fxMacroBindings.begin(), a.fxMacroBindings.end(), m) == a.fxMacroBindings.end())
            out.lines.add (tr (Text::mcp_binding_added, { { "what", fx (m) } }));
    if (! (a.resonanceMacro == b.resonanceMacro))
    {
        const auto resonance = [] (const sqn::MacroBind& m)
        { return tr (Text::setting_resonance) + " -> M" + juce::String (m.macro + 1) + " (" + number (m.lo) + " ... " + number (m.hi) + ")"; };
        if (a.resonanceMacro.macro >= 0)
            out.lines.add (tr (Text::mcp_binding_removed, { { "what", resonance (a.resonanceMacro) } }));
        if (b.resonanceMacro.macro >= 0)
            out.lines.add (tr (Text::mcp_binding_added, { { "what", resonance (b.resonanceMacro) } }));
    }
    const auto constant = [] (const sqn::Document& d, const sqn::ConstBinding& c)
    {
        const int i = d.slotIndex (c.slot);
        return (i >= 0 ? slotTitle (d, static_cast<size_t> (i)) : juce::String ("Slot ?")) + ", " + tr (Text::mcp_number_no, { { "n", juce::String (c.ordinal + 1) } })
               + " -> " + knobTitle (d, c.knob);
    };
    for (const auto& c : a.bindings)
        if (std::find (b.bindings.begin(), b.bindings.end(), c) == b.bindings.end())
            out.lines.add (tr (Text::mcp_binding_removed, { { "what", constant (a, c) } }));
    for (const auto& c : b.bindings)
        if (std::find (a.bindings.begin(), a.bindings.end(), c) == a.bindings.end())
            out.lines.add (tr (Text::mcp_binding_added, { { "what", constant (b, c) } }));
}

// A block copy is code that formulas run. One that is not the shipped block of its name (a client's, one of the person's
// files) is shown like a formula: the slot line alone would only say its name.
void blocks (Out& out, const sqn::Document& a, const sqn::Document& b)
{
    for (const auto& now : b.blocks)
    {
        const auto was = std::find_if (a.blocks.begin(), a.blocks.end(), [&now] (const sqn::BlockCopy& c) { return c.id == now.id; });
        if (was != a.blocks.end() && *was == now)
            continue;
        if (const auto* shipped = sqn::BlockLibrary::builtin().get (now.id); shipped != nullptr && shipped->copy() == now)
            continue;
        juce::StringArray params;
        for (const auto& p : now.params)
            params.add (text (p));
        const auto title = text (now.id) + "(" + params.joinIntoString (", ") + ")";
        if (was != a.blocks.end())
            out.formula (title, was->formula, now.formula);
        else
            out.change (title, tr (Text::mcp_none), quoted (now.formula));
    }
}

void morphs (Out& out, const sqn::Document& a, const sqn::Document& b)
{
    for (size_t n = 0; n < b.morphs.size(); ++n)
    {
        const auto& was = a.morphs[n];
        const auto& now = b.morphs[n];
        const auto title = "Morph " + juce::String (static_cast<int> (n) + 1);
        if (was.present != now.present)
            out.change (title, onOff (was.present), onOff (now.present));
        if (was.a != now.a)
            out.change (title + " A", input (was.a, a), input (now.a, b));
        if (was.b != now.b)
            out.change (title + " B", input (was.b, a), input (now.b, b));
        if (was.method != now.method || was.mix != now.mix)
            out.lines.add (tr (Text::mcp_mix_changed, { { "what", title } }));
        if (was.control != now.control)
            out.formula (title, was.control, now.control);
        params (out, title + ", " + tr (Text::mcp_position), was.pos, now.pos);
    }
    for (size_t c = 0; c < 4; ++c)
        if (a.xy.corner[c] != b.xy.corner[c])
            out.change ("XY " + juce::String::charToString (static_cast<juce::juce_wchar> ('A' + c)), input (a.xy.corner[c], a), input (b.xy.corner[c], b));
    if (a.xy.mix != b.xy.mix)
        out.lines.add (tr (Text::mcp_mix_changed, { { "what", "XY" } }));
    if (a.xy.corners != b.xy.corners)
        out.change ("XY", onOff (a.xy.corners), onOff (b.xy.corners));
    params (out, "XY X", a.xy.x, b.xy.x);
    params (out, "XY Y", a.xy.y, b.xy.y);
}
}  // namespace

juce::String visibleText (const juce::String& in, bool lines)
{
    juce::String out;
    for (auto p = in.getCharPointer(); ! p.isEmpty();)
    {
        const auto c = p.getAndAdvance();
        if (lines && c == '\n')
            out += "\n";
        else if (invisible (c))
            out += "<U+" + juce::String::toHexString (static_cast<int> (c)).toUpperCase().paddedLeft ('0', 4) + ">";
        else
            out += juce::String::charToString (c);
    }
    return out;
}

juce::String describeChanges (const sqn::Document& a, const sqn::Document& b)
{
    Out out;
    const auto setting = [&] (sqn::Setting s)
    {
        if (! juce::exactlyEqual (a.setting (s), b.setting (s)))
            out.change (settingLabel (s), settingValue (s, a.setting (s)), settingValue (s, b.setting (s)));
    };
    const auto loud = [] (sqn::Setting s)
    { return s == sqn::Setting::MasterGainDb || s == sqn::Setting::PatchGainDb || s == sqn::Setting::Limiter || s == sqn::Setting::LimiterCeilingDb; };
    for (int i = 0; i < sqn::kSettingCount; ++i)  // loudness first: it must not scroll out of sight
        if (loud (static_cast<sqn::Setting> (i)))
            setting (static_cast<sqn::Setting> (i));
    if (a.name != b.name)
        out.change (tr (Text::mcp_patch_name), quoted (a.name), quoted (b.name));
    slots (out, a, b);
    for (int k = 0; k < static_cast<int> (b.knobs.size()); ++k)
        params (out, knobTitle (a, k), a.knobs[static_cast<size_t> (k)], b.knobs[static_cast<size_t> (k)]);
    // A knob a formula reads from now on is named in full: one with the default settings differs in nothing else.
    const auto readBefore = sqn::formulaKnobs (a), readAfter = sqn::formulaKnobs (b);
    for (size_t k = 0; k < b.knobs.size(); ++k)
        if (! readBefore[k] && readAfter[k])
            out.lines.add (tr (Text::mcp_knob_in_formula, { { "what", "K" + juce::String (static_cast<int> (k) + 1) }, { "value", number (b.knobs[k].value) },
                                                            { "range", number (b.knobs[k].min) + " ... " + number (b.knobs[k].max) },
                                                            { "name", quoted (b.knobs[k].name) } }));
    for (size_t m = 0; m < b.macros.size(); ++m)
        params (out, macroTitle (a, m), a.macros[m], b.macros[m]);
    bindings (out, a, b);
    for (int i = 0; i < sqn::kSettingCount; ++i)
        if (! loud (static_cast<sqn::Setting> (i)))
            setting (static_cast<sqn::Setting> (i));
    morphs (out, a, b);
    if (a.meta.author != b.meta.author)
        out.change (tr (Text::mcp_author), quoted (a.meta.author), quoted (b.meta.author));
    if (a.meta.description != b.meta.description)
        out.change (tr (Text::mcp_description), quoted (a.meta.description), quoted (b.meta.description));
    if (a.meta.licence != b.meta.licence)
        out.change (tr (Text::mcp_licence), quoted (a.meta.licence), quoted (b.meta.licence));
    if (a.meta.tags != b.meta.tags)
    {
        const auto join = [] (const std::vector<std::string>& tags)
        {
            std::string s;
            for (const auto& t : tags)
                s += (s.empty() ? "" : ", ") + t;
            return s;
        };
        out.change (tr (Text::mcp_tags), quoted (join (a.meta.tags)), quoted (join (b.meta.tags)));
    }
    if (! (a.blocks == b.blocks))
    {
        out.lines.add (tr (Text::mcp_blocks_changed));
        blocks (out, a, b);
    }
    // Parts without a sound: the canvas, the dice, what an old file is read with.
    if (a.canvas != b.canvas || ! (a.dice == b.dice) || ! (a.locks == b.locks) || a.version1Formulas != b.version1Formulas
        || (out.lines.isEmpty() && ! (a == b)))
        out.lines.add (tr (Text::mcp_other_changed));
    return out.lines.joinIntoString ("\n");
}

juce::String describeSave (const sqn::Document& d)
{
    juce::StringArray lines;
    lines.add (tr (Text::mcp_save_name, { { "name", quoted (d.name) } }));
    juce::StringArray tags;
    for (const auto& t : d.meta.tags)
        tags.add (text (t));
    if (! tags.isEmpty())
        lines.add (tr (Text::mcp_save_tags, { { "tags", tags.joinIntoString (", ") } }));
    if (! d.meta.description.empty())
    {
        // Every line of the client's text is marked as such: it cannot pass for one of SQN's own.
        juce::String quote;
        for (const auto& line : juce::StringArray::fromLines (juce::String::fromUTF8 (d.meta.description.c_str())))
            if (line.trim().isNotEmpty())
                quote << "\n  | " << visibleText (oneBlank (line));
        lines.add (tr (Text::mcp_save_description, { { "text", quote } }));
    }
    return lines.joinIntoString ("\n");
}

juce::String describeNewPreset (const sqn::Document& d)
{
    juce::StringArray lines;
    lines.add (tr (Text::mcp_new_sound));
    const int category = sqn::categoryOf (d.meta.tags);
    const auto saved = juce::StringArray::fromLines (describeSave (d));
    lines.add (saved[0]);  // the name
    lines.add (tr (Text::mcp_new_category,
                   { { "category", category < 0 ? tr (Text::mcp_none)
                                                : juce::String::fromUTF8 (lang() == sqn::Lang::De ? sqn::kTags[static_cast<size_t> (category)].de
                                                                                                  : sqn::kTags[static_cast<size_t> (category)].en) } }));
    for (int i = 1; i < saved.size(); ++i)  // tags and description
        lines.add (saved[i]);
    for (size_t i = 0; i < d.slots.size(); ++i)
        lines.add (slotTitle (d, i) + (d.slots[i].bypass ? " [" + tr (Text::common_off) + "]" : juce::String()) + ": " + text (d.slots[i].formula));
    for (size_t n = 0; n < d.morphs.size(); ++n)
        if (! d.morphs[n].control.empty())
            lines.add ("Morph " + juce::String (static_cast<int> (n) + 1) + ": " + text (d.morphs[n].control));
    // Everything else that is not at its default: knobs, macros and what they drive, settings, effects.
    sqn::Document plain;
    plain.name = d.name;
    plain.meta = d.meta;
    plain.slots = d.slots;
    for (auto& s : plain.slots)  // listed above by role and formula only: what else a slot carries counts as a change
        s.pitchSource = 0, s.oversample = 0, s.adaa = true;
    plain.version1Formulas = d.version1Formulas;
    if (const auto rest = describeChanges (plain, d); rest.isNotEmpty())
    {
        lines.add (tr (Text::mcp_new_rest));
        lines.add (rest);
    }
    return lines.joinIntoString ("\n");
}
}
