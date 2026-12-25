#include "sqn/document.h"

#include "sqn/json.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace sqn {

namespace {

const SettingInfo kBaseSettings[kFirstEffectSetting] = {
    {"unison", 1, kMaxUnison, 1, true},
    {"unison_detune_cents", 0, 100, 0, false},
    {"unison_width", 0, 1, 0, false},
    {"filter_resonance", 0, 1, 0.2, false},
    {"polyphony", 1, kProductPolyphony, 16, true},
    {"voice_mode", 0, 2, 0, true},
    {"glide_time", 0, 10, 0, false},
    {"pitch_bend_range", 0, 24, 2, false},
    {"tuning_a4", 400, 480, 440, false},
    {"filter_type", 0, 2, 0, true},
    {"master_gain_db", -60, 12, -6.020599913279624, false},  // engine default 0.5 linear; below -60 dB is silence in practice
    {"limiter_ceiling_db", -24, 0, -1, false},  // provisional until the listening test
    {"patch_gain_db", -24, 24, 0, false},       // preset level normalization, multiplies with master before the limiter
    {"scale", 0, 9, 0, true},  // index into sqn::scale (scale.h); the upper bound must be count() - 1 (checked in the tests)
    {"scale_root", 0, 11, 0, true},
    {"limiter", 0, 1, 1, true},  // output limiter on/off, default on (SPEC 1.0.8)
    {"start_phase", 0, 1, 0, true},  // 0 same, 1 varying (PatchDef::varyingStartPhase)
};

static_assert(kSettingCount == kFirstEffectSetting + kFxCount, "the effect settings are the Fx controls, in order");

// The base table followed by the effects (their table is in effects.cpp, the single source for names, ranges and defaults).
const std::array<SettingInfo, kSettingCount>& settingTable() {
    static const std::array<SettingInfo, kSettingCount> t = [] {
        std::array<SettingInfo, kSettingCount> a{};
        for (int i = 0; i < kFirstEffectSetting; ++i) a[static_cast<size_t>(i)] = kBaseSettings[i];
        for (int i = 0; i < kFxCount; ++i) {
            const FxInfo& f = fxInfo(static_cast<Fx>(i));
            a[static_cast<size_t>(kFirstEffectSetting + i)] = {f.name, f.min, f.max, f.def, f.integer, f.logScale};
        }
        return a;
    }();
    return t;
}

bool isIdentStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::string num(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", v);
    return b;
}

Diagnostic err(ErrorId id, std::vector<std::string> args = {}) { return makeDiagnostic(id, 0, 1, std::move(args)); }

// Counts code points; false for invalid UTF-8 or control characters.
bool nameChars(const std::string& s, int& count, bool multiline = false) {
    count = 0;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (n == 0 || i + n > s.size() || ((c < 0x20 || c == 0x7f) && !(multiline && (c == '\n' || c == '\t')))) return false;
        for (size_t k = 1; k < n; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        // Overlong forms, surrogates and values above U+10FFFF are not valid UTF-8.
        if ((n == 2 && c < 0xC2) || (n == 3 && c == 0xE0 && static_cast<unsigned char>(s[i + 1]) < 0xA0) ||
            (n == 3 && c == 0xED && static_cast<unsigned char>(s[i + 1]) >= 0xA0) ||
            (n == 4 && ((c == 0xF0 && static_cast<unsigned char>(s[i + 1]) < 0x90) || c > 0xF4 ||
                        (c == 0xF4 && static_cast<unsigned char>(s[i + 1]) >= 0x90))))
            return false;
        i += n;
        ++count;
    }
    return true;
}

std::vector<Diagnostic> checkName(const std::string& s, int maxChars, bool multiline = false) {
    int n = 0;
    if (!nameChars(s, n, multiline)) return {err(ErrorId::CmdNameBadChars)};
    if (n > maxChars) return {err(ErrorId::CmdNameTooLong, {std::to_string(maxChars)})};
    return {};
}

std::vector<Diagnostic> checkParam(const ParamDoc& p, bool macro) {
    for (float v : {p.value, p.def, p.min, p.max})
        if (!std::isfinite(v)) return {err(ErrorId::CmdValueNotFinite)};
    if (macro && (p.min != 0.0f || p.max != 1.0f)) return {err(ErrorId::CmdMacroRangeFixed)};
    if (p.min < -kMaxKnobAbs || p.max > kMaxKnobAbs) return {err(ErrorId::CmdValueOutOfRange, {num(-kMaxKnobAbs), num(kMaxKnobAbs)})};
    if (!(p.min < p.max)) return {err(ErrorId::CmdBadRange, {num(p.min), num(p.max)})};
    for (float v : {p.value, p.def})
        if (v < p.min || v > p.max) return {err(ErrorId::CmdValueOutOfRange, {num(p.min), num(p.max)})};
    return checkName(p.name, kMaxKnobNameChars);
}

}  // namespace

const SettingInfo& settingInfo(Setting s) { return settingTable()[static_cast<size_t>(s)]; }

ParamDoc rangeFor(float v) {
    ParamDoc r;
    const float a = std::fabs(v);
    float hi = 1.0f;
    while (hi < a && hi < kMaxKnobAbs) hi *= 10.0f;
    r.max = hi;
    r.min = v < 0.0f ? -hi : 0.0f;
    return r;
}

float mapFromNorm(float min, float max, float norm) {
    if (!(norm == norm)) norm = 0.0f;
    norm = std::clamp(norm, 0.0f, 1.0f);
    return std::clamp(min + norm * (max - min), min, max);  // rounding must not leave the range
}
float mapToNorm(float min, float max, float value) {
    if (!(value == value) || !(max > min)) return 0.0f;
    return std::clamp((value - min) / (max - min), 0.0f, 1.0f);
}
float paramFromNorm(const ParamDoc& p, float norm) { return mapFromNorm(p.min, p.max, norm); }
float paramToNorm(const ParamDoc& p, float value) { return mapToNorm(p.min, p.max, value); }

Document::Document() {
    for (int i = 0; i < kSettingCount; ++i) settings[static_cast<size_t>(i)] = settingTable()[static_cast<size_t>(i)].def;
}

int Document::slotIndex(SlotId id) const {
    for (size_t i = 0; i < slots.size(); ++i)
        if (slots[i].id == id) return static_cast<int>(i);
    return -1;
}

bool sameSource(const std::shared_ptr<const PatchSource>& a, const std::shared_ptr<const PatchSource>& b) {
    if (a == b) return true;
    if (!a || !b) return false;
    const bool originals = a->original == b->original || (a->original && b->original && *a->original == *b->original);
    return originals && a->key == b->key && a->fileHash == b->fileHash && a->program == b->program && a->ab == b->ab && a->byName == b->byName;
}

bool Document::operator==(const Document& o) const {
    return name == o.name && meta == o.meta && slots == o.slots && knobs == o.knobs && macros == o.macros && blocks == o.blocks && morphs == o.morphs && xy == o.xy &&
           settings == o.settings && bindings == o.bindings && macroBindings == o.macroBindings && fxMacroBindings == o.fxMacroBindings && resonanceMacro == o.resonanceMacro && canvas == o.canvas &&
           version1Formulas == o.version1Formulas && dice == o.dice && locks == o.locks;
}

const CanvasPos* Document::canvasPos(CanvasKind kind, uint32_t id) const {
    for (const CanvasPos& p : canvas)
        if (p.kind == kind && p.id == id) return &p;
    return nullptr;
}
void Document::setCanvasPos(CanvasKind kind, uint32_t id, float x, float y) {
    for (CanvasPos& p : canvas)
        if (p.kind == kind && p.id == id) {
            p.x = x, p.y = y;
            return;
        }
    canvas.push_back({kind, id, x, y});
    std::sort(canvas.begin(), canvas.end(), [](const CanvasPos& a, const CanvasPos& b) { return a.kind != b.kind ? a.kind < b.kind : a.id < b.id; });
}
void Document::clearCanvasPos(CanvasKind kind, uint32_t id) {
    canvas.erase(std::remove_if(canvas.begin(), canvas.end(), [&](const CanvasPos& p) { return p.kind == kind && p.id == id; }), canvas.end());
}

std::vector<std::string> calledNames(std::string_view t) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < t.size()) {
        if (isIdentStart(t[i])) {
            const size_t b = i;
            while (i < t.size() && (isIdentStart(t[i]) || isDigit(t[i]))) ++i;
            size_t j = i;
            while (j < t.size() && (t[j] == ' ' || t[j] == '\t' || t[j] == '\n' || t[j] == '\r')) ++j;
            if (j < t.size() && t[j] == '(') {
                std::string name(t.substr(b, i - b));
                if (std::find(out.begin(), out.end(), name) == out.end()) out.push_back(std::move(name));
            }
        } else if (isDigit(t[i])) {  // a number with its exponent: "1e5(" calls nothing
            while (i < t.size() && (isDigit(t[i]) || t[i] == '.')) ++i;
            if (i + 1 < t.size() && (t[i] == 'e' || t[i] == 'E') && (isDigit(t[i + 1]) || t[i + 1] == '+' || t[i + 1] == '-')) {
                i += 2;
                while (i < t.size() && isDigit(t[i])) ++i;
            }
        } else {
            ++i;
        }
    }
    return out;
}

std::vector<const BlockCopy*> usedBlocks(const Document& d) {
    std::vector<const BlockCopy*> out;
    if (d.blocks.empty()) return out;
    std::vector<std::string> called;
    for (const SlotDoc& s : d.slots)
        for (std::string& n : calledNames(s.formula)) called.push_back(std::move(n));
    for (const BlockCopy& b : d.blocks)
        if (std::find(called.begin(), called.end(), b.id) != called.end()) out.push_back(&b);
    return out;
}

bool usesNodes(const Document& d) {
    for (const MorphDoc& m : d.morphs)
        if (m.present) return true;
    return !(d.xy == XyDoc{});
}

FormulaScan scanFormula(std::string_view t) {
    FormulaScan out;
    size_t i = 0;
    while (i < t.size()) {
        const char c = t[i];
        if (isIdentStart(c)) {
            const size_t b = i;
            while (i < t.size() && (isIdentStart(t[i]) || isDigit(t[i]))) ++i;
            // `s1`..`s8`: a read of a slot output.
            if (i - b == 2 && t[b] == 's' && t[b + 1] >= '1' && t[b + 1] <= '8') out.slotReads.push_back({static_cast<int>(b), t[b + 1] - '0'});
        } else if (isDigit(c) || (c == '.' && i + 1 < t.size() && isDigit(t[i + 1]))) {
            const size_t b = i;
            const bool leadingDot = c == '.';
            while (i < t.size() && isDigit(t[i])) ++i;
            if (i < t.size() && t[i] == '.') {
                ++i;
                while (i < t.size() && isDigit(t[i])) ++i;
            }
            if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) {
                size_t j = i + 1;
                if (j < t.size() && (t[j] == '+' || t[j] == '-')) ++j;
                if (j < t.size() && isDigit(t[j])) {
                    while (j < t.size() && isDigit(t[j])) ++j;
                    i = j;
                }
            }
            if (!leadingDot) out.literals.push_back({static_cast<int>(b), static_cast<int>(i - b)});  // ".5" is a syntax error, not a constant
        } else {
            ++i;
        }
    }
    return out;
}

void applyEngineSettings(const Document& d, Synth& s) {
    s.setPolyphony(static_cast<int>(d.setting(Setting::Polyphony)));
    s.setVoiceMode(static_cast<VoiceMode>(static_cast<int>(d.setting(Setting::VoiceMode))));
    s.setGlideTime(static_cast<float>(d.setting(Setting::GlideTime)));
    s.setPitchBendRange(static_cast<float>(d.setting(Setting::PitchBendRange)));
    s.setTuning(static_cast<float>(d.setting(Setting::TuningA4)));
    s.setMasterGainDb(static_cast<float>(d.setting(Setting::MasterGainDb)));
    s.setLimiterCeilingDb(static_cast<float>(d.setting(Setting::LimiterCeilingDb)));
    s.setPatchGainDb(static_cast<float>(d.setting(Setting::PatchGainDb)));
    s.setLimiterEnabled(d.setting(Setting::Limiter) >= 0.5);
    for (int i = 0; i < kFxCount; ++i) {
        s.setEffect(static_cast<Fx>(i), static_cast<float>(d.setting(settingOf(static_cast<Fx>(i)))));
        s.setEffectMacro(static_cast<Fx>(i), -1, 0.0f, 1.0f);
    }
    for (const FxMacroBinding& b : d.fxMacroBindings) s.setEffectMacro(static_cast<Fx>(b.fx), b.macro, b.lo, b.hi);
}

MacroBind settingMacro(const Document& d, Setting s) {
    if (s == Setting::FilterResonance) return d.resonanceMacro;
    if (isEffectSetting(s))
        for (const FxMacroBinding& b : d.fxMacroBindings)
            if (b.fx == static_cast<int>(effectOf(s))) return {b.macro, b.lo, b.hi};
    return {};
}

double effectiveSetting(const Document& d, Setting s, int* macroOut) {
    const MacroBind b = settingMacro(d, s);
    if (macroOut) *macroOut = b.macro;
    if (b.macro < 0) return d.setting(s);
    const float m = d.macros[static_cast<size_t>(b.macro)].value;
    if (isEffectSetting(s)) return fxMacroValue(effectOf(s), b.lo, b.hi, m);
    return static_cast<double>(b.lo + m * (b.hi - b.lo));  // in float, like the engine
}

std::string remapSlotReads(const std::string& text, const std::vector<int>& map) {
    std::string out = text;
    for (const auto& r : scanFormula(text).slotReads)
        if (r.n >= 1 && r.n < static_cast<int>(map.size())) out[static_cast<size_t>(r.pos) + 1] = static_cast<char>('0' + map[static_cast<size_t>(r.n)]);
    return out;
}

bool usesEffects(const Document& d) {
    if (!d.fxMacroBindings.empty()) return true;
    for (int i = kFirstEffectSetting; i < kSettingCount; ++i)
        if (d.settings[static_cast<size_t>(i)] != settingTable()[static_cast<size_t>(i)].def) return true;
    return false;
}

std::string effectiveFormula(const Document& d, const SlotDoc& s) {
    std::vector<const ConstBinding*> mine;
    for (const ConstBinding& b : d.bindings)
        if (b.slot == s.id) mine.push_back(&b);
    if (mine.empty()) return s.formula;
    std::sort(mine.begin(), mine.end(), [](auto* a, auto* b) { return a->ordinal < b->ordinal; });
    const FormulaScan scan = scanFormula(s.formula);
    std::string out;
    size_t from = 0;
    for (const ConstBinding* b : mine) {
        if (b->ordinal < 0 || b->ordinal >= static_cast<int>(scan.literals.size())) continue;  // dangling
        const auto sp = scan.literals[static_cast<size_t>(b->ordinal)];
        out.append(s.formula, from, static_cast<size_t>(sp.pos) - from);
        out += "k" + std::to_string(b->knob + 1);
        from = static_cast<size_t>(sp.pos + sp.len);
    }
    out.append(s.formula, from, std::string::npos);
    return out;
}

std::vector<std::pair<uint32_t, std::string>> language2Formulas(const Document& d) {
    std::vector<std::pair<uint32_t, std::string>> out;
    for (const SlotDoc& s : d.slots) {
        bool uses = usesLanguage2(s.formula);
        std::string text = s.formula;
        // A called block copy counts like the formula itself (SPEC v2 section 9). Its text belongs to the record: another
        // copy under the same call is another formula.
        if (!d.blocks.empty())
            for (const std::string& name : calledNames(s.formula))
                for (const BlockCopy& b : d.blocks)
                    if (b.id == name && usesLanguage2(b.formula)) uses = true, text += "\n" + b.formula;
        if (uses) out.emplace_back(s.id, std::move(text));
    }
    for (size_t i = 0; i < d.morphs.size(); ++i)
        if (d.morphs[i].present && usesLanguage2(d.morphs[i].control)) out.emplace_back(0x100u + static_cast<uint32_t>(i + 1), d.morphs[i].control);
    return out;
}

int languageVersionFor(const Document& d) {
    if (d.version1Formulas.empty()) return kLanguageVersion;
    for (const auto& f : language2Formulas(d))
        if (std::find(d.version1Formulas.begin(), d.version1Formulas.end(), f) == d.version1Formulas.end()) return kLanguageVersion;
    return 1;
}

bool usesLanguage2(const Document& d) { return languageVersionFor(d) > 1 && !language2Formulas(d).empty(); }

PatchDef toPatchDef(const Document& d) {
    PatchDef p;
    p.name = d.name;
    p.languageVersion = languageVersionFor(d);
    for (const SlotDoc& s : d.slots) {
        SlotDef sd;
        sd.role = s.role;
        sd.formula = effectiveFormula(d, s);
        sd.pitchSource = s.pitchSource == 0 ? -1 : d.slotIndex(s.pitchSource);
        sd.oversample = s.oversample;
        sd.adaa = s.adaa;
        sd.bypass = s.bypass;
        sd.id = s.id;
        p.slots.push_back(std::move(sd));
    }
    p.blocks = d.blocks;
    for (size_t i = 0; i < p.knobs.size(); ++i) p.knobs[i] = d.knobs[i].value;
    for (const MacroBinding& b : d.macroBindings)
        if (b.knob >= 0 && b.knob < kNumKnobs) p.macroBinds[static_cast<size_t>(b.knob)] = {b.macro, b.lo, b.hi};
    auto ref = [&](const NodeInputDoc& in) {
        NodeRef r;
        r.morph = in.morph;
        r.index = in.morph ? static_cast<int>(in.ref) - 1 : d.slotIndex(in.ref);
        return r;
    };
    for (size_t i = 0; i < d.morphs.size(); ++i) {
        const MorphDoc& m = d.morphs[i];
        MorphDef& o = p.morphs[i];
        o.present = m.present;
        o.a = ref(m.a);
        o.b = ref(m.b);
        o.method = m.method;
        o.mix = m.mix;
        o.control = m.control;
        o.pos = m.pos.value;
    }
    p.xy.corners = d.xy.corners;
    for (size_t i = 0; i < 4; ++i) p.xy.corner[i] = ref(d.xy.corner[i]);
    p.xy.mix = d.xy.mix;
    p.xy.x = d.xy.x.value;
    p.xy.y = d.xy.y.value;
    p.unison = static_cast<int>(d.setting(Setting::Unison));
    p.unisonDetuneCents = static_cast<float>(d.setting(Setting::UnisonDetuneCents));
    p.unisonWidth = static_cast<float>(d.setting(Setting::UnisonWidth));
    p.filterResonance = static_cast<float>(d.setting(Setting::FilterResonance));
    p.filterType = static_cast<FilterType>(static_cast<int>(d.setting(Setting::FilterType)));
    p.varyingStartPhase = d.setting(Setting::StartPhase) >= 0.5;
    p.resonanceMacro = d.resonanceMacro;
    p.scale = static_cast<int>(d.setting(Setting::Scale));
    p.scaleRoot = static_cast<int>(d.setting(Setting::ScaleRoot));
    return p;
}

// The settings are doubles, the engine's values are floats. Going through the shortest float text keeps 0.35f as 0.35
// (not 0.3499999940395355) in files; the cast back to float is the same float.
static double decimalOf(float f) {
    json::Value v;
    v.type = json::Value::Type::Number;
    json::writeFloat(v.text, f);
    return v.asDouble();
}

Document fromPatchDef(const PatchDef& p) {
    Document d;
    d.name = p.name;
    d.blocks = p.blocks;
    std::sort(d.blocks.begin(), d.blocks.end(), [](const BlockCopy& a, const BlockCopy& b) { return a.id < b.id; });
    for (size_t i = 0; i < p.slots.size(); ++i) {
        SlotDoc s;
        s.id = d.nextSlotId++;
        s.role = p.slots[i].role;
        s.formula = p.slots[i].formula;
        s.oversample = p.slots[i].oversample;
        s.adaa = p.slots[i].adaa;
        s.bypass = p.slots[i].bypass;
        d.slots.push_back(std::move(s));
    }
    for (size_t i = 0; i < p.slots.size(); ++i) {
        const int src = p.slots[i].pitchSource;
        if (src >= 0 && src < static_cast<int>(p.slots.size())) d.slots[i].pitchSource = d.slots[static_cast<size_t>(src)].id;
    }
    for (size_t i = 0; i < p.knobs.size(); ++i) {
        const ParamDoc r = rangeFor(p.knobs[i]);
        d.knobs[i].value = d.knobs[i].def = p.knobs[i];
        d.knobs[i].min = r.min;
        d.knobs[i].max = r.max;
    }
    auto doc = [&](const NodeRef& r) {
        NodeInputDoc in;
        in.morph = r.morph;
        in.ref = r.morph ? static_cast<uint32_t>(r.index + 1) : (r.index >= 0 && r.index < static_cast<int>(d.slots.size()) ? d.slots[static_cast<size_t>(r.index)].id : 0);
        return in;
    };
    for (size_t i = 0; i < p.morphs.size(); ++i) {
        const MorphDef& m = p.morphs[i];
        MorphDoc& o = d.morphs[i];
        o.pos.value = o.pos.def = m.pos;
        if (!m.present) continue;  // an absent node has no inputs, no method and no control formula (validateDocument)
        o.present = true;
        o.a = doc(m.a);
        o.b = doc(m.b);
        o.method = m.method;
        o.mix = m.method == NodeMethod::Params ? MixKind::Auto : m.mix;  // a parameter morph has no mix; the file does not store it
        o.control = m.control;
    }
    d.xy.corners = p.xy.corners;
    if (p.xy.corners)
        for (size_t i = 0; i < 4; ++i) d.xy.corner[i] = doc(p.xy.corner[i]);
    d.xy.mix = p.xy.mix;
    d.xy.x.value = d.xy.x.def = p.xy.x;
    d.xy.y.value = d.xy.y.def = p.xy.y;
    d.settings[static_cast<size_t>(Setting::Unison)] = p.unison;
    d.settings[static_cast<size_t>(Setting::UnisonDetuneCents)] = decimalOf(p.unisonDetuneCents);
    d.settings[static_cast<size_t>(Setting::UnisonWidth)] = decimalOf(p.unisonWidth);
    d.settings[static_cast<size_t>(Setting::FilterResonance)] = decimalOf(p.filterResonance);
    d.settings[static_cast<size_t>(Setting::FilterType)] = static_cast<double>(p.filterType);
    d.settings[static_cast<size_t>(Setting::StartPhase)] = p.varyingStartPhase ? 1.0 : 0.0;
    d.resonanceMacro = p.resonanceMacro;
    d.settings[static_cast<size_t>(Setting::Scale)] = p.scale;
    d.settings[static_cast<size_t>(Setting::ScaleRoot)] = p.scaleRoot;
    return d;
}

void applyParams(const Document& d, Synth& synth) {
    for (int i = 0; i < kNumKnobs; ++i) synth.setKnob(i, d.knobs[static_cast<size_t>(i)].value);
    for (int i = 0; i < kNumMacros; ++i) synth.setMacro(i, d.macros[static_cast<size_t>(i)].value);
    for (int i = 0; i < kNumMorphs; ++i) synth.setMorph(i, d.morphs[static_cast<size_t>(i)].pos.value);
    synth.setXy(0, d.xy.x.value);
    synth.setXy(1, d.xy.y.value);
}

std::vector<Diagnostic> validateDocument(const Document& d) {
    if (d.slots.size() > static_cast<size_t>(kNumSlots)) return {err(ErrorId::CmdSlotLimit, {std::to_string(kNumSlots)})};
    if (auto e = checkName(d.name, kMaxPatchNameChars); !e.empty()) return e;
    if (auto e = checkName(d.meta.author, kMaxAuthorChars); !e.empty()) return e;
    if (auto e = checkName(d.meta.licence, kMaxLicenceChars); !e.empty()) return e;
    if (auto e = checkName(d.meta.description, kMaxDescriptionChars, true); !e.empty()) return e;
    if (d.meta.tags.size() > static_cast<size_t>(kMaxTags)) return {err(ErrorId::CmdBadDocument)};
    for (const std::string& t : d.meta.tags)
        if (auto e = checkName(t, kMaxTagChars); !e.empty()) return e;
    std::unordered_set<SlotId> ids;
    for (size_t i = 0; i < d.slots.size(); ++i) {
        const SlotDoc& s = d.slots[i];
        if (s.id == 0 || !ids.insert(s.id).second) return {err(ErrorId::CmdBadDocument)};
        if (auto e = checkName(s.name, kMaxSlotNameChars); !e.empty()) return e;
        if (s.formula.size() > kMaxFormulaBytes) return {err(ErrorId::CmdFormulaTooLong, {std::to_string(kMaxFormulaBytes)})};
        if (!(s.oversample == 0 || s.oversample == 1 || s.oversample == 2 || s.oversample == 4 || s.oversample == 8))
            return {err(ErrorId::CmdBadOversamplingValue, {std::to_string(s.oversample)})};
        if (s.oversample > 1 && s.role != Role::Shaper)
            return {err(ErrorId::CmdOptionNotForRole, {"oversampling", roleName(s.role)})};
        if (s.pitchSource != 0) {
            if (s.role != Role::Osc) return {err(ErrorId::CmdOptionNotForRole, {"pitch source", roleName(s.role)})};
            const int j = d.slotIndex(s.pitchSource);
            if (j < 0 || j >= static_cast<int>(i) || d.slots[static_cast<size_t>(j)].role != Role::Pitch)
                return {err(ErrorId::CmdBadPitchSource, {std::to_string(s.id)})};
        }
    }
    // Block copies: only the shape and the sizes. Whether a copy is usable is the compiler's job (SQN-P043), like a formula.
    if (d.blocks.size() > static_cast<size_t>(kMaxBlocksPerPatch)) return {err(ErrorId::CmdTooManyBlocks, {std::to_string(kMaxBlocksPerPatch)})};
    for (size_t i = 0; i < d.blocks.size(); ++i) {
        const BlockCopy& b = d.blocks[i];
        auto idChars = [](const std::string& s) {
            return s.size() >= static_cast<size_t>(kMinBlockIdChars) && s.size() <= static_cast<size_t>(kMaxBlockIdChars) && s[0] >= 'a' && s[0] <= 'z' &&
                   std::all_of(s.begin(), s.end(), [](char ch) { return (ch >= 'a' && ch <= 'z') || isDigit(ch) || ch == '_'; });
        };
        if (!idChars(b.id) || (i > 0 && !(d.blocks[i - 1].id < b.id)) || b.version < 1 || b.version > kMaxBlockVersion ||
            b.params.size() > static_cast<size_t>(kMaxBlockParams) || !std::all_of(b.params.begin(), b.params.end(), idChars) ||
            !(b.maxFrequencyHz >= 0.0 && b.maxFrequencyHz <= kMaxBlockFrequencyHz) || b.roles == 0 || (b.roles & ~kBlockRolesAll) != 0)
            return {err(ErrorId::CmdBadDocument)};
        if (b.formula.size() > static_cast<size_t>(kMaxSourceLength)) return {err(ErrorId::CmdFormulaTooLong, {std::to_string(kMaxSourceLength)})};
    }
    for (const ParamDoc& p : d.knobs)
        if (auto e = checkParam(p, false); !e.empty()) return e;
    for (const ParamDoc& p : d.macros)
        if (auto e = checkParam(p, true); !e.empty()) return e;
    // Morph nodes and the pad (SQN-C025/C026): every input points to a slot or morph node that exists, a morph node only reads
    // slots and morph nodes with a lower number, and no node reads the pad.
    auto nodeName = [](int i) { return "morph" + std::to_string(i + 1); };
    auto checkInput = [&](const NodeInputDoc& in, int self /* -1: the pad */, const std::string& name) -> std::vector<Diagnostic> {
        if (in.ref == 0) return {err(ErrorId::CmdNodeSourceMissing, {name})};
        if (!in.morph) return d.slotIndex(in.ref) < 0 ? std::vector<Diagnostic>{err(ErrorId::CmdNodeSourceMissing, {name})} : std::vector<Diagnostic>{};
        if (in.ref > static_cast<uint32_t>(kNumMorphs) || !d.morphs[in.ref - 1].present) return {err(ErrorId::CmdNodeSourceMissing, {name})};
        if (self >= 0 && static_cast<int>(in.ref) - 1 >= self) return {err(ErrorId::CmdNodeSourceOrder, {name})};
        return {};
    };
    for (int i = 0; i < kNumMorphs; ++i) {
        const MorphDoc& m = d.morphs[static_cast<size_t>(i)];
        if (auto e = checkParam(m.pos, true); !e.empty()) return e;
        if (m.control.size() > kMaxFormulaBytes) return {err(ErrorId::CmdFormulaTooLong, {std::to_string(kMaxFormulaBytes)})};
        if (!(m.method == NodeMethod::Crossfade || m.method == NodeMethod::Params) || static_cast<int>(m.mix) > static_cast<int>(MixKind::EqualPower))
            return {err(ErrorId::CmdBadDocument)};
        if (!m.present) {
            if (m.a != NodeInputDoc{} || m.b != NodeInputDoc{} || !m.control.empty()) return {err(ErrorId::CmdBadDocument)};
            continue;
        }
        for (const NodeInputDoc* in : {&m.a, &m.b})
            if (auto e = checkInput(*in, i, nodeName(i)); !e.empty()) return e;
    }
    if (auto e = checkParam(d.xy.x, true); !e.empty()) return e;
    if (auto e = checkParam(d.xy.y, true); !e.empty()) return e;
    if (static_cast<int>(d.xy.mix) > static_cast<int>(MixKind::EqualPower)) return {err(ErrorId::CmdBadDocument)};
    for (const NodeInputDoc& in : d.xy.corner) {
        if (!d.xy.corners) {
            if (in != NodeInputDoc{}) return {err(ErrorId::CmdBadDocument)};
            continue;
        }
        if (auto e = checkInput(in, -1, "xy"); !e.empty()) return e;
    }
    for (int i = 0; i < kSettingCount; ++i) {
        const double v = d.settings[static_cast<size_t>(i)];
        const SettingInfo& si = settingTable()[static_cast<size_t>(i)];
        if (!std::isfinite(v)) return {err(ErrorId::CmdValueNotFinite)};
        if (v < si.min || v > si.max) return {err(ErrorId::CmdValueOutOfRange, {num(si.min), num(si.max)})};
    }
    // Dice fields (SPEC-wuerfel 12). Locks may name removed slots (undo), like canvas positions.
    if (d.dice.present && (d.dice.version < 1 || d.dice.seed > kDiceSeedMask || d.dice.strengthNew < 0 || d.dice.strengthNew > 100 || d.dice.strengthMutate < 0 ||
                           d.dice.strengthMutate > 100 || static_cast<int>(d.dice.type) < 1 || static_cast<int>(d.dice.type) > 4 || static_cast<int>(d.dice.mode) > 1))
        return {err(ErrorId::CmdBadDocument)};
    if (d.locks.slots.size() > 64 || d.locks.knobs.size() > static_cast<size_t>(kNumKnobs)) return {err(ErrorId::CmdBadDocument)};
    for (size_t i = 0; i < d.locks.slots.size(); ++i)
        if (d.locks.slots[i] == 0 || (i > 0 && d.locks.slots[i] <= d.locks.slots[i - 1])) return {err(ErrorId::CmdBadDocument)};
    for (size_t i = 0; i < d.locks.knobs.size(); ++i)
        if (d.locks.knobs[i] < 0 || d.locks.knobs[i] >= kNumKnobs || (i > 0 && d.locks.knobs[i] <= d.locks.knobs[i - 1])) return {err(ErrorId::CmdBadDocument)};
    {
        int last = -1;
        for (const MacroBinding& b : d.macroBindings) {
            if (b.knob < 0 || b.knob >= kNumKnobs) return {err(ErrorId::CmdParamIndex, {std::to_string(b.knob + 1)})};
            if (b.macro < 0 || b.macro >= kNumMacros) return {err(ErrorId::CmdParamIndex, {std::to_string(b.macro + 1)})};
            if (b.knob <= last) return {err(ErrorId::CmdBadDocument)};  // sorted, one per knob
            last = b.knob;
            for (float v : {b.lo, b.hi})
                if (!std::isfinite(v)) return {err(ErrorId::CmdValueNotFinite)};
                else if (v < -kMaxKnobAbs || v > kMaxKnobAbs) return {err(ErrorId::CmdValueOutOfRange, {num(-kMaxKnobAbs), num(kMaxKnobAbs)})};
        }
    }
    {
        int last = -1;
        for (const FxMacroBinding& b : d.fxMacroBindings) {
            if (b.fx < 0 || b.fx >= kFxCount) return {err(ErrorId::CmdParamIndex, {std::to_string(b.fx + 1)})};
            if (b.macro < 0 || b.macro >= kNumMacros) return {err(ErrorId::CmdParamIndex, {std::to_string(b.macro + 1)})};
            if (b.fx <= last) return {err(ErrorId::CmdBadDocument)};  // sorted, one per control
            last = b.fx;
            const FxInfo& fi = fxInfo(static_cast<Fx>(b.fx));
            for (float v : {b.lo, b.hi})
                if (!std::isfinite(v)) return {err(ErrorId::CmdValueNotFinite)};
                else if (v < fi.min || v > fi.max) return {err(ErrorId::CmdValueOutOfRange, {num(fi.min), num(fi.max)})};
        }
    }
    if (const MacroBind& r = d.resonanceMacro; r.macro >= 0) {
        if (r.macro >= kNumMacros) return {err(ErrorId::CmdParamIndex, {std::to_string(r.macro + 1)})};
        for (float v : {r.lo, r.hi})
            if (!std::isfinite(v)) return {err(ErrorId::CmdValueNotFinite)};
            else if (v < 0.0f || v > 1.0f) return {err(ErrorId::CmdValueOutOfRange, {num(0), num(1)})};
    }
    {
        // Canvas positions: finite and within the canvas, a valid number for the kind, sorted by (kind, id), one per node.
        const CanvasPos* prev = nullptr;
        for (const CanvasPos& p : d.canvas) {
            for (float v : {p.x, p.y})
                if (!std::isfinite(v)) return {err(ErrorId::CmdValueNotFinite)};
                else if (std::fabs(v) > kMaxCanvasCoord) return {err(ErrorId::CmdValueOutOfRange, {num(-kMaxCanvasCoord), num(kMaxCanvasCoord)})};
            const uint32_t maxId = p.kind == CanvasKind::Slot ? 1000000000u : p.kind == CanvasKind::Morph ? kNumMorphs : p.kind == CanvasKind::Macro ? kNumMacros : 1u;
            if (p.id < 1 || p.id > maxId || static_cast<int>(p.kind) > static_cast<int>(CanvasKind::Output)) return {err(ErrorId::CmdBadDocument)};
            if (prev && !(prev->kind < p.kind || (prev->kind == p.kind && prev->id < p.id))) return {err(ErrorId::CmdBadDocument)};
            prev = &p;
        }
    }
    std::unordered_set<ConstId> bindIds;
    std::unordered_set<int> knobs;
    std::unordered_set<uint64_t> literals;
    for (const ConstBinding& b : d.bindings) {
        if (b.id == 0 || !bindIds.insert(b.id).second || d.slotIndex(b.slot) < 0 || b.ordinal < 0) return {err(ErrorId::CmdBadDocument)};
        if (b.knob < 0 || b.knob >= kNumKnobs) return {err(ErrorId::CmdParamIndex, {std::to_string(b.knob + 1)})};
        if (!knobs.insert(b.knob).second) return {err(ErrorId::CmdKnobAlreadyBound, {std::to_string(b.knob + 1)})};
        if (!literals.insert((static_cast<uint64_t>(b.slot) << 32) | static_cast<uint32_t>(b.ordinal)).second)
            return {err(ErrorId::CmdConstantAlreadyBound, {std::to_string(b.ordinal)})};
    }
    return {};
}

}  // namespace sqn
