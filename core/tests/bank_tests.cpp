// The preset bank (docs/PLAN-phase3.md, package 10): automatic checks, level normalization and listening material for a
// folder of bank presets: presets/factory (the bank, embedded in the plug-in) or presets/draft (candidates, not embedded and
// not in the DAW program list).
//
// The folder holds the .sqnpatch files and bank.json: per preset the phrase it is levelled and heard with (note script of
// sqn/phrases.h, at `bpm`), the macro of the sweep, German texts for the listening page and how to measure aliasing.
// presets/factory also holds the five first factory presets; they are not in bank.json (level and references: sqn_levels,
// sqn_measure_tests).
//
// Unlike sqn_levels, the renders here apply every engine setting of the patch (voice mode, glide, effects), as the
// plug-in does: a bank preset is heard with its delay and reverb, so it is levelled with them.
//
//   sqn_bank_tests [--dir DIR] [--only ID]     checks (ctest sqn_bank_<id>, sqn_draft_<id>); DIR: presets/factory
//   sqn_bank_tests --builtin-clicks            clicks of the five first factory presets (ctest sqn_factory_clicks)
//   sqn_bank_tests [--dir DIR] --folder        only that folder and bank.json agree (ctest sqn_bank_folder, sqn_draft_folder)
//   sqn_bank_tests [--dir DIR] --apply         writes patch_gain_db (-18 LUFS on the phrase) into the files
//   sqn_bank_tests [--dir DIR] --approve DIR   writes the reference renders bank-<id>.json
//   sqn_bank_tests [--dir DIR] --listen OUT    writes the WAV files and list.json
#include <algorithm>
#include <cctype>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "alias_measure.h"
#include "level_target.h"
#include "render_lib.h"
#include "sqn/json.h"
#include "sqn/param_names.h"
#include "sqn/preset_library.h"
#include "sqn/sounds.h"
#include "sqn/tags.h"
#include "sqn/ui_logic.h"

namespace {
using namespace sqn;
namespace fs = std::filesystem;
using json::Value;

int gChecks = 0, gFailures = 0;
#define CHECK_AT(cond, what)                                                                                     \
    do {                                                                                                         \
        ++gChecks;                                                                                               \
        if (!(cond)) {                                                                                           \
            ++gFailures;                                                                                         \
            std::printf("FAIL %s:%d  %s  [%s]\n", __FILE__, __LINE__, #cond, std::string(what).c_str());         \
        }                                                                                                        \
    } while (0)

std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Aliasing measurement: a held note of a steady variant of the preset (no unison, no effects, the given formulas and knob
// values), see bank.json "alias". For what a whole role override cannot express (several oscillator slots): `replace` swaps
// text in every formula (a detune factor for its exact ratio) and `freeze` puts a constant for a name ("beat", "t"), so that
// no modulation smears the partials while the waveshaping stays as it is. `ratios` = the pitches the oscillator plays relative to the note (a chord stab).
struct Alias {
    std::vector<int> notes;
    std::vector<std::pair<std::string, std::string>> formulas;  // role name, formula
    std::vector<std::pair<int, float>> knobs;                   // index, value
    std::vector<std::pair<std::string, std::string>> replace;   // text, replacement
    std::vector<std::pair<std::string, std::string>> freeze;    // name, value
    std::vector<double> ratios{1.0};
};

struct Entry {
    std::string id, phrase, sweep, macro, title, listen, idea;
    double bpm = 120, tail = 1, lufs = kPresetLufs;
    Alias alias;
    Document doc;
    std::string file;
};

std::string text(const Value& o, const char* key) {
    const Value* v = o.find(key);
    return v ? v->text : std::string();
}
double number(const Value& o, const char* key, double fallback) {
    const Value* v = o.find(key);
    return v && v->type == Value::Type::Number ? v->asDouble() : fallback;
}

bool loadBank(const fs::path& dir, std::vector<Entry>& out) {
    Value root;
    Diagnostic err;
    const std::string bytes = readFile(dir / "bank.json");
    if (!json::parse(bytes, root, err) || !root.find("presets")) return std::fprintf(stderr, "cannot read bank.json in %s\n", dir.string().c_str()), false;
    for (const Value& v : root.find("presets")->items) {
        Entry e;
        e.id = text(v, "id");
        e.phrase = text(v, "phrase");
        e.sweep = text(v, "sweep");
        e.macro = text(v, "macro");
        e.title = text(v, "title");
        e.listen = text(v, "listen");
        e.idea = text(v, "idea");
        e.bpm = number(v, "bpm", 120);
        e.tail = number(v, "tail", 1);
        e.lufs = number(v, "lufs", kPresetLufs);
        if (const Value* a = v.find("alias")) {
            for (const Value& n : a->find("notes")->items) e.alias.notes.push_back(static_cast<int>(n.asDouble()));
            if (const Value* f = a->find("formulas"))
                for (const json::Member& m : f->members) e.alias.formulas.push_back({m.first, m.second.text});
            if (const Value* k = a->find("knobs"))
                for (const json::Member& m : k->members) e.alias.knobs.push_back({std::atoi(m.first.c_str() + 1) - 1, m.second.asFloat()});
            if (const Value* p = a->find("replace"))
                for (const Value& pair : p->items) e.alias.replace.push_back({pair.items.at(0).text, pair.items.at(1).text});
            if (const Value* f = a->find("freeze"))
                for (const json::Member& m : f->members) e.alias.freeze.push_back({m.first, m.second.text});
            if (const Value* r = a->find("ratios")) {
                e.alias.ratios.clear();
                for (const Value& n : r->items) e.alias.ratios.push_back(n.asDouble());
            }
        }
        e.file = (dir / (e.id + kPatchFileExtension)).string();
        const ParseResult r = parsePatch(readFile(e.file));
        CHECK_AT(r.ok && r.warnings.empty(), e.file);
        if (!r.ok) continue;
        e.doc = r.doc;
        out.push_back(std::move(e));
    }
    return true;  // presets/draft is empty between two rounds of candidates
}

struct Play {
    double sampleRate = 48000;
    bool limiter = true;
    double bpm = 120;
    std::vector<TimedEvent> extra;  // e.g. a macro sweep
};

render::Audio playNotes(const Document& d, const std::vector<render::Note>& notes, double tail, const Play& p) {
    long long frames = 0;
    auto ev = render::toEvents(notes, p.sampleRate, &frames, tail);
    ev.insert(ev.end(), p.extra.begin(), p.extra.end());
    std::stable_sort(ev.begin(), ev.end(), [](const TimedEvent& a, const TimedEvent& b) { return a.pos < b.pos; });
    render::Options o;
    o.sampleRate = p.sampleRate;
    o.bpm = p.bpm;
    o.settled = true;
    for (size_t i = 0; i < o.macros.size(); ++i) o.macros[i] = d.macros[i].value;
    return render::renderEvents(toPatchDef(d), ev, frames, o, [&](Synth& s) {
        applyEngineSettings(d, s);
        s.setLimiterEnabled(p.limiter);
    });
}

std::vector<render::Note> notesOf(const std::string& script) {
    std::vector<render::Note> n;
    std::string error;
    if (!render::parseScript(script, n, error)) std::fprintf(stderr, "script: %s\n", error.c_str()), std::exit(2);
    return n;
}

render::Audio playPhrase(const Entry& e, const Document& d, bool limiter = true, double sampleRate = 48000) {
    Play p;
    p.bpm = e.bpm;
    p.limiter = limiter;
    p.sampleRate = sampleRate;
    return playNotes(d, notesOf(e.phrase), e.tail, p);
}

double peakOf(const render::Audio& a, size_t from) {
    double p = 0;
    for (size_t i = from; i < a.l.size(); ++i) p = std::max<double>(p, std::max(std::fabs(a.l[i]), std::fabs(a.r[i])));
    return p;
}

// ---------------------------------------------------------------- level

void level(Entry& e) {
    const SettingInfo& pi = settingInfo(Setting::PatchGainDb);
    double& gain = e.doc.settings[static_cast<size_t>(Setting::PatchGainDb)];
    render::Report r;
    for (int it = 0; it < 8; ++it) {
        r = render::measure(playPhrase(e, e.doc));
        const double step = std::min(e.lufs - r.lufs, leveltarget::kMaxPeakDb - r.peakDb);
        if (std::fabs(step) < 0.02) break;
        gain = std::clamp(gain + step, pi.min, pi.max);
    }
    gain = std::round(gain * 1000.0) / 1000.0;
    r = render::measure(playPhrase(e, e.doc));
    std::printf("%-16s patch %+7.2f dB  LUFS %6.2f  peak %6.2f\n", e.id.c_str(), gain, r.lufs, r.peakDb);
    std::ofstream(e.file, std::ios::binary) << serializePatch(e.doc);
}

// ---------------------------------------------------------------- checks

size_t codePoints(const std::string& s) {
    size_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

void checkText(const Entry& e) {
    const Document& d = e.doc;
    CHECK_AT(serializePatch(d) == readFile(e.file), e.id + " changes on save");
    CHECK_AT(d.meta.author == "Klirrwerk" && !d.meta.description.empty(), e.id);
    int categories = 0;
    for (const std::string& t : d.meta.tags) {
        const int i = tagIndex(t);
        CHECK_AT(i >= 0, e.id + " unknown tag " + t);
        categories += i >= 0 && i < kCategoryCount;
    }
    CHECK_AT(categories == 1, e.id);
    CHECK_AT(!d.name.empty(), e.id);
    for (const char c : d.name) CHECK_AT(c == ' ' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'), e.id + " name");
    // No other sound of the plug-in has the name: factory presets, start templates, whole sounds of the library (both words).
    for (const BuiltinPreset& b : builtinPresets()) CHECK_AT(b.id == e.id || foldName(b.doc.name) != foldName(d.name), e.id + " name of " + b.id);
    for (const BuiltinTemplate& t : builtinTemplates()) CHECK_AT(foldName(t.doc.name) != foldName(d.name), e.id + " name of template " + t.id);
    for (const Sound& s : builtinSounds())
        CHECK_AT(foldName(s.name.de) != foldName(d.name) && foldName(s.name.en) != foldName(d.name), e.id + " name of sound " + s.id);
    for (const ParamDoc& k : d.knobs)
        if (!(k == ParamDoc{})) CHECK_AT(!k.name.empty() && codePoints(k.name) <= 14 && k.min < k.max, e.id + " knob " + k.name);
    int macros = 0;
    for (size_t m = 0; m < d.macros.size(); ++m) {
        if (d.macros[m].name.empty()) continue;
        // A shipped macro name has an English word (SPEC-presetverwaltung section 3a).
        CHECK_AT(findParamName(d.macros[m].name) != nullptr, e.id + " macro " + d.macros[m].name);
        bool bound = false;
        for (const MacroBinding& b : d.macroBindings) bound |= b.macro == static_cast<int>(m);
        for (const FxMacroBinding& b : d.fxMacroBindings) bound |= b.macro == static_cast<int>(m);
        bound |= d.resonanceMacro.macro == static_cast<int>(m);
        CHECK_AT(bound, e.id + " unbound macro " + d.macros[m].name);
        ++macros;
    }
    CHECK_AT(macros >= 3, e.id);
    CHECK_AT(!e.title.empty() && !e.listen.empty() && !e.idea.empty(), e.id + " texts");
    const PatchCompileResult c = compilePatch(toPatchDef(d));
    CHECK_AT(c.patch && c.errors.empty() && c.nodeErrors.empty() && c.warnings.empty(), e.id);
    for (const SlotError& se : c.errors) std::printf("  slot %d: %s\n", se.slot + 1, se.diag.message.c_str());
    for (const auto& w : c.warnings) std::printf("  warning %s\n", w.diag.message.c_str());
    const bool mono = d.setting(Setting::VoiceMode) != 0;
    if (c.patch) {
        std::printf("  voices %d%s\n", c.patch->maxVoices, mono ? " (mono)" : "");
        CHECK_AT(mono || c.patch->maxVoices >= 16, e.id + " voices " + std::to_string(c.patch->maxVoices));
    }
}

// Second-order Butterworth low-pass at 150 Hz, run twice (24 dB per octave).
std::vector<double> lowpass150(const std::vector<float>& x, double sr) {
    const double w = 2 * render::kPi * 150.0 / sr, c = std::cos(w), al = std::sin(w) / (2 * std::sqrt(0.5));
    const double b0 = (1 - c) / 2, b1 = 1 - c, b2 = b0, a0 = 1 + al, a1 = -2 * c, a2 = 1 - al;
    std::vector<double> y(x.begin(), x.end());
    for (int pass = 0; pass < 2; ++pass) {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        for (double& v : y) {
            const double in = v, out = (b0 * in + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
            x2 = x1, x1 = in, y2 = y1, y1 = out, v = out;
        }
    }
    return y;
}

// Mono sum against the average power of the two channels, below 150 Hz.
double monoLossDb(const render::Audio& a) {
    const auto l = lowpass150(a.l, a.sampleRate), r = lowpass150(a.r, a.sampleRate);
    double power = 0, mono = 0;
    for (size_t i = 0; i < l.size(); ++i) power += 0.5 * (l[i] * l[i] + r[i] * r[i]), mono += 0.25 * (l[i] + r[i]) * (l[i] + r[i]);
    return power > 1e-9 ? 10.0 * std::log10(mono / power) : 0.0;
}

double stepPeak(const std::vector<float>& x, long long a, long long b) {
    double m = 0;
    for (long long i = std::max(2ll, a); i < b && i < static_cast<long long>(x.size()); ++i)
        m = std::max(m, std::fabs(static_cast<double>(x[static_cast<size_t>(i)]) - 2.0 * x[static_cast<size_t>(i) - 1] + x[static_cast<size_t>(i) - 2]));
    return m;
}

// Note start: the first samples are near silence. Note end and retrigger: no step (second difference) much bigger than
// what the notes do on their own; not meaningful for noise, so those presets are only checked at the start.
void checkClicks(const Entry& e, int note) {
    Play p;
    p.bpm = e.bpm;
    const render::Audio one = playNotes(e.doc, {{0.01, 0.5, note, 127}}, 0.3, p);
    double start = 0;
    for (size_t i = 0; i < 480 + 4; ++i) start = std::max<double>(start, std::fabs(one.l[i]));
    CHECK_AT(start < 0.02, e.id + " start " + std::to_string(start));

    bool noise = false;
    for (const SlotDoc& s : e.doc.slots) noise |= s.formula.find("noise(") != std::string::npos;
    if (noise) return;
    const long long off = std::llround(0.51 * p.sampleRate);
    const render::Audio held = playNotes(e.doc, {{0.01, 1.5, note, 127}}, 0.3, p);
    const double offStep = stepPeak(one.l, off - 48, off + 240), offAllowed = 1.5 * stepPeak(held.l, off - 48, off + 240) + 0.002;
    const render::Audio two = playNotes(e.doc, {{0.01, 1.5, note, 127}, {0.51, 0.5, note + 7, 127}}, 0.3, p);
    const render::Audio second = playNotes(e.doc, {{0.51, 0.5, note + 7, 127}}, 1.3, p);
    const double reStep = stepPeak(two.l, off - 48, off + 240);
    const double reAllowed = 1.5 * std::max(stepPeak(held.l, off - 48, off + 240), stepPeak(second.l, off - 48, off + 240)) + 0.002;
    std::printf("  clicks: start %.4f, note-off %.2f, retrigger %.2f (step / allowed)\n", start, offStep / offAllowed, reStep / reAllowed);
    CHECK_AT(offStep <= offAllowed, e.id + " note-off click");
    CHECK_AT(reStep <= reAllowed, e.id + " retrigger click");
}

void checkTail(const Entry& e, const Document& d, const std::string& what) {
    Play p;
    p.bpm = e.bpm;
    const render::Audio a = playNotes(d, {{0, 1.0, notesOf(e.phrase)[0].note, 127}}, 16.0, p);
    const double tail = peakOf(a, a.l.size() - 9600);
    CHECK_AT(tail < 0.001, what + " tail " + std::to_string(tail));
}

// Macros at both ends, all at once and in random mixes: finite, no DC, audible, not much louder or quieter than the
// preset level, and the tail still ends.
void checkExtremes(const Entry& e) {
    std::vector<size_t> used;
    for (size_t m = 0; m < e.doc.macros.size(); ++m)
        if (!e.doc.macros[m].name.empty()) used.push_back(m);
    std::vector<std::vector<float>> sets;
    std::vector<float> base;
    for (const size_t m : used) base.push_back(e.doc.macros[m].value);
    for (size_t i = 0; i < used.size(); ++i)
        for (const float x : {0.0f, 1.0f}) sets.push_back(base), sets.back()[i] = x;
    sets.push_back(std::vector<float>(used.size(), 0.0f));
    sets.push_back(std::vector<float>(used.size(), 1.0f));
    std::mt19937 rng(20261224);
    for (int n = 0; n < 6; ++n) {
        std::vector<float> v;
        for (size_t i = 0; i < used.size(); ++i) v.push_back(rng() % 2 ? 1.0f : 0.0f);
        sets.push_back(v);
    }
    double lo = 0, hi = -100, top = -100, dc = 0, mono = 0;
    for (const std::vector<float>& v : sets) {
        Document d = e.doc;
        std::string label = e.id + " macros";
        for (size_t i = 0; i < used.size(); ++i) d.macros[used[i]].value = v[i], label += " " + std::to_string(v[i]).substr(0, 3);
        const render::Audio a = playPhrase(e, d);
        const render::Report r = render::measure(a), raw = render::measure(playPhrase(e, d, false));
        CHECK_AT(r.nanCount == 0 && r.infCount == 0 && raw.nanCount == 0 && raw.infCount == 0, label);
        CHECK_AT(r.truePeakDb < 0.0 && raw.peakDb < 6.0, label + " peak " + std::to_string(raw.peakDb));
        // Accent Acid: its macro "Quietschen" reaches resonance 0.98, the range Maxx heard and accepted (24.12.2026). Together
        // with the other macros at their ends that is 6.3 LU above the preset level, so this one preset has 6.5 instead of 6.
        const double headroom = e.id == "accent-acid" ? 6.5 : 6.0;
        CHECK_AT(r.lufs > e.lufs - 7.0 && r.lufs < e.lufs + headroom, label + " LUFS " + std::to_string(r.lufs));
        CHECK_AT(std::fabs(r.dcLeft) < 0.005 && std::fabs(r.dcRight) < 0.005, label + " DC");
        const double loss = monoLossDb(a);
        CHECK_AT(loss > -1.0, label + " mono " + std::to_string(loss));
        lo = std::min(lo, r.lufs - e.lufs), hi = std::max(hi, r.lufs - e.lufs), top = std::max(top, raw.peakDb);
        dc = std::max({dc, std::fabs(r.dcLeft), std::fabs(r.dcRight)}), mono = std::min(mono, loss);
    }
    for (const float x : {0.0f, 1.0f}) {
        Document d = e.doc;
        for (const size_t m : used) d.macros[m].value = x;
        checkTail(e, d, e.id + (x > 0 ? " all macros 1" : " all macros 0"));
    }
    std::printf("  extremes: %zu settings, LUFS %+.1f .. %+.1f against the preset level, peak without limiter %.1f dBFS, DC %.1e, mono %.2f dB\n",
                sets.size(), lo, hi, top, dc, mono);
}

// The role names bank.json uses (as in the patch file).
const char* roleKey(Role r) {
    static const char* const names[] = {"osc", "pitch", "amp", "filter", "shaper", "gate", "note_index"};
    return names[static_cast<size_t>(r)];
}

// `text` with every `from` replaced; `wholeName`: only where `from` is not part of a longer name. False: nothing was found.
bool replaceAll(std::string& text, const std::string& from, const std::string& to, bool wholeName) {
    const auto inName = [&](size_t i) {
        return i < text.size() && (std::isalnum(static_cast<unsigned char>(text[i])) || text[i] == '_');
    };
    bool found = false;
    for (size_t at = text.find(from); at != std::string::npos;) {
        if (wholeName && ((at > 0 && inName(at - 1)) || inName(at + from.size()))) {
            at = text.find(from, at + 1);
            continue;
        }
        text.replace(at, from.size(), to);
        found = true;
        at = text.find(from, at + to.size());
    }
    return found;
}

// Strongest bin that is no harmonic of the played pitches, up to 20 kHz, against the strongest harmonic bin, in dB.
double aliasDb(const Entry& e, int note) {
    Document d = e.doc;
    auto set = [&](Setting s, double v) { d.settings[static_cast<size_t>(s)] = v; };
    set(Setting::Unison, 1), set(Setting::ChorusOn, 0), set(Setting::DelayOn, 0), set(Setting::ReverbOn, 0), set(Setting::Scale, 0);
    d.fxMacroBindings.clear();
    for (const auto& [role, formula] : e.alias.formulas)
        for (SlotDoc& s : d.slots)
            if (role == roleKey(s.role)) s.formula = formula;
    // An entry that matches nothing is a typo: the measurement would not be what bank.json says.
    for (const auto& [from, to] : e.alias.replace) {
        bool found = false;
        for (SlotDoc& s : d.slots) found |= replaceAll(s.formula, from, to, false);
        CHECK_AT(found, e.id + " alias replace " + from);
    }
    for (const auto& [name, value] : e.alias.freeze) {
        bool found = false;
        for (SlotDoc& s : d.slots) found |= replaceAll(s.formula, name, "(" + value + ")", true);
        CHECK_AT(found, e.id + " alias freeze " + name);
    }
    const PatchCompileResult steady = compilePatch(toPatchDef(d));
    CHECK_AT(steady.patch && steady.errors.empty(), e.id + " alias variant does not compile");
    for (const auto& [index, value] : e.alias.knobs) {
        d.knobs[static_cast<size_t>(index)].value = value;
        std::erase_if(d.macroBindings, [&, i = index](const MacroBinding& b) { return b.knob == i; });
    }
    Play p;
    p.limiter = false;
    p.bpm = e.bpm;
    constexpr int kN = 32768;
    const render::Audio a = playNotes(d, {{0, 2.0, note, 100}}, 0.1, p);
    std::vector<std::complex<double>> x(kN);
    for (int i = 0; i < kN; ++i) {
        const double w = 2 * render::kPi * i / kN;
        x[static_cast<size_t>(i)] = a.l[static_cast<size_t>(48000 + i)] * (0.35875 - 0.48829 * std::cos(w) + 0.14128 * std::cos(2 * w) - 0.01168 * std::cos(3 * w));
    }
    alias::fft(x);
    const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0);
    double wanted = 1e-30, bad = 1e-30;
    for (int b = 16; b <= static_cast<int>(20000.0 / 48000.0 * kN); ++b) {
        bool harmonic = false;
        for (const double r : e.alias.ratios) {
            const double fb = f0 * r * kN / 48000.0, h = std::round(b / fb);
            harmonic |= h >= 1 && std::fabs(b - h * fb) <= 9.0;
        }
        (harmonic ? wanted : bad) = std::max(harmonic ? wanted : bad, std::norm(x[static_cast<size_t>(b)]));
    }
    return 10.0 * std::log10(bad / wanted);
}

void check(const Entry& e, const fs::path& renders, const std::string& approveDir) {
    std::printf("%s (%s)\n", e.id.c_str(), e.doc.name.c_str());
    checkText(e);
    const render::Audio a = playPhrase(e, e.doc);
    const render::Report r = render::measure(a);
    if (!approveDir.empty()) {
        std::ofstream(approveDir + "/bank-" + e.id + ".json") << render::toJson(r, e.id, "bank.json phrase", render::Options{});
        return;
    }
    const render::Report raw = render::measure(playPhrase(e, e.doc, false));
    std::printf("  level: LUFS %.2f, peak %.2f, true peak %.2f, without limiter LUFS %.2f peak %.2f, DC %.1e\n", r.lufs, r.peakDb,
                r.truePeakDb, raw.lufs, raw.peakDb, std::max(std::fabs(r.dcLeft), std::fabs(r.dcRight)));
    CHECK_AT(r.nanCount == 0 && r.infCount == 0, e.id);
    CHECK_AT(std::fabs(r.lufs - e.lufs) < 0.3, e.id + " LUFS " + std::to_string(r.lufs));
    CHECK_AT(r.peakDb <= leveltarget::kMaxPeakDb + 0.05, e.id + " peak");
    CHECK_AT(raw.lufs - r.lufs < 0.5, e.id + " the limiter works permanently");
    CHECK_AT(std::fabs(r.dcLeft) < 0.002 && std::fabs(r.dcRight) < 0.002, e.id + " DC");
    CHECK_AT(monoLossDb(a) > -1.0, e.id + " mono");

    std::string hash;
    char now[32];
    std::snprintf(now, sizeof now, "%016llx", static_cast<unsigned long long>(r.hash));
    CHECK_AT(render::jsonValue(readFile(renders / ("bank-" + e.id + ".json")), "hash", hash) && hash == now, e.id + " reference, now " + now);

    const double at44 = render::measure(playPhrase(e, e.doc, true, 44100)).lufs, at96 = render::measure(playPhrase(e, e.doc, true, 96000)).lufs;
    Play p;
    p.bpm = e.bpm;
    auto velocity = [&](double v) {
        auto notes = notesOf(e.phrase);
        for (render::Note& n : notes) n.velocity = v;
        return render::measure(playNotes(e.doc, notes, e.tail, p)).lufs;
    };
    const double vel = velocity(127) - velocity(40);
    std::printf("  44.1 kHz %+.2f dB, 96 kHz %+.2f dB, velocity 40 to 127 %+.1f dB, mono below 150 Hz %.2f dB\n", at44 - r.lufs, at96 - r.lufs,
                vel, monoLossDb(a));
    CHECK_AT(std::fabs(at44 - r.lufs) < 1.0 && std::fabs(at96 - r.lufs) < 1.0, e.id + " sample rate");
    CHECK_AT(vel > 1.0, e.id + " velocity");

    checkClicks(e, notesOf(e.phrase)[0].note);
    for (const int note : e.alias.notes) {
        const double db = aliasDb(e, note);
        std::printf("  aliasing note %d: %.1f dB\n", note, db);
        CHECK_AT(db < -50.0, e.id + " aliasing note " + std::to_string(note) + " " + std::to_string(db));
    }
    checkExtremes(e);
}

// The five first factory presets are not in bank.json (level and references: sqn_levels, sqn_measure_tests). The same click
// checks as for the bank, so that no hand test has to listen for a click at note end or on a repeated note.
void checkBuiltinClicks() {
    int checked = 0;
    static const std::set<std::string> first{"init", "kick", "bass", "arp", "pad"};  // the others are in bank.json
    for (const BuiltinPreset& b : builtinPresets()) {
        if (!first.count(b.id)) continue;
        Entry e;
        e.id = b.id;
        e.doc = b.doc;
        std::printf("%s\n", e.id.c_str());
        checkClicks(e, e.id == "kick" || e.id == "bass" ? 36 : 60);
        ++checked;
    }
    CHECK_AT(checked == 5, "five built-in presets");
}

// ---------------------------------------------------------------- listening material

void listen(const std::vector<Entry>& bank, const fs::path& out) {
    fs::create_directories(out);
    std::string j = "[\n";
    for (const Entry& e : bank) {
        std::string names;
        for (const ParamDoc& m : e.doc.macros)
            if (!m.name.empty()) names += std::string(names.empty() ? "" : ", ") + "\"" + m.name + "\"";
        const int m = std::atoi(e.macro.c_str() + 1) - 1;
        for (const bool sweep : {false, true}) {
            render::Audio a;
            std::string title = e.title, hear = e.listen;
            if (!sweep) {
                a = playPhrase(e, e.doc);
            } else {
                // The macro stands at 0 for the first second, then rises to 1 and stays there for the last one.
                Play p;
                p.bpm = e.bpm;
                const auto notes = notesOf(e.sweep);
                double end = 0;
                for (const render::Note& n : notes) end = std::max(end, n.time + n.length);
                for (long long pos = 0; pos < std::llround(end * p.sampleRate); pos += 480) {
                    MidiEvent ev;
                    ev.type = MidiEvent::Type::Macro;
                    ev.note = m;
                    ev.value = static_cast<float>(std::clamp((static_cast<double>(pos) / p.sampleRate - 1.0) / (end - 2.0), 0.0, 1.0));
                    p.extra.push_back({pos, ev});
                }
                Document d = e.doc;
                d.macros[static_cast<size_t>(m)].value = 0.0f;
                a = playNotes(d, notes, e.tail, p);
                title += ": Macro " + e.doc.macros[static_cast<size_t>(m)].name;
                hear = "Das Macro " + e.doc.macros[static_cast<size_t>(m)].name + " läuft von ganz links nach ganz rechts. Bleibt es an jeder Stelle musikalisch?";
            }
            // Every listening file has the same loudness (a sweep changes it by design): one gain for the whole file.
            const double gain = std::pow(10.0, std::min(kPresetLufs - render::measure(a).lufs, -1.0 - render::measure(a).truePeakDb) / 20.0);
            for (auto* channel : {&a.l, &a.r})
                for (float& v : *channel) v = static_cast<float>(v * gain);
            const render::Report r = render::measure(a);
            const std::string file = e.id + (sweep ? "-macro.wav" : "-phrase.wav");
            if (!render::writeWav24((out / file).string(), a)) std::fprintf(stderr, "cannot write %s\n", file.c_str()), std::exit(1);
            std::printf("%-28s %5.2f s  LUFS %6.2f  true peak %6.2f\n", file.c_str(), static_cast<double>(r.frames) / a.sampleRate, r.lufs, r.truePeakDb);
            std::string quoted[3];
            json::writeString(quoted[0], title);
            json::writeString(quoted[1], hear);
            json::writeString(quoted[2], e.idea);
            j += std::string(j.size() > 2 ? ",\n" : "") + "  {\"id\": \"" + e.id + "\", \"file\": \"" + file + "\", \"kind\": \"" +
                 (sweep ? "macro" : "phrase") + "\", \"title\": " + quoted[0] + ", \"listen\": " + quoted[1] + ", \"lufs\": " + render::num(r.lufs) +
                 ", \"true_peak_dbfs\": " + render::num(r.truePeakDb) + ", \"idea\": " + quoted[2] + ", \"macros\": [" + names + "]}";
        }
    }
    std::ofstream(out / "list.json", std::ios::binary) << j << "\n]\n";
}

}  // namespace

int main(int argc, char** argv) {
    const fs::path root = SQN_REPO_ROOT;
    fs::path dir = root / "presets" / "factory", listenDir;
    std::string only, approveDir;
    bool apply = false, folderOnly = false, builtinClicks = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : (std::fputs("missing value\n", stderr), std::exit(2), std::string()); };
        if (a == "--dir") dir = next();
        else if (a == "--only") only = next();
        else if (a == "--apply") apply = true;
        else if (a == "--folder") folderOnly = true;
        else if (a == "--builtin-clicks") builtinClicks = true;
        else if (a == "--approve") approveDir = next();
        else if (a == "--listen") listenDir = next();
        else return std::fputs("usage: sqn_bank_tests [--dir DIR] [--only ID] [--folder | --apply | --approve DIR | --listen OUT]\n", stderr), 2;
    }
    if (builtinClicks) {
        checkBuiltinClicks();
        std::printf("%d checks, %d failures\n", gChecks, gFailures);
        return gFailures == 0 ? 0 : 1;
    }
    std::vector<Entry> bank;
    if (!loadBank(dir, bank)) return 1;

    // bank.json and the folder name the same presets, and names are unique. In the factory folder: every entry is built in
    // and has its program number, and the only other files are the five first factory presets.
    const bool factory = fs::equivalent(dir, root / "presets" / "factory");
    const std::set<std::string> first = factory ? std::set<std::string>{"init", "kick", "bass", "arp", "pad"} : std::set<std::string>{};
    std::set<std::string> ids, names;
    for (const Entry& e : bank) {
        CHECK_AT(ids.insert(e.id).second && names.insert(foldName(e.doc.name)).second, e.id);
        const auto built = std::find_if(builtinPresets().begin(), builtinPresets().end(), [&](const BuiltinPreset& b) { return b.id == e.id; });
        if (factory)
            CHECK_AT(built != builtinPresets().end() && built->doc == e.doc && programOfPreset(kFactoryKeyPrefix + e.id) > 0, e.id + " not built in");
        else
            CHECK_AT(built == builtinPresets().end(), e.id + " is built in");
    }
    if (factory) CHECK_AT(builtinPresets().size() == ids.size() + first.size(), "built-in presets and bank.json differ");
    for (const auto& f : fs::directory_iterator(dir)) {
        const std::string stem = f.path().stem().string();
        if (f.path().extension() == kPatchFileExtension) CHECK_AT(ids.count(stem) + first.count(stem) == 1, f.path().string() + " not in bank.json");
    }
    if (folderOnly) bank.clear();
    if (!only.empty()) {
        std::erase_if(bank, [&](const Entry& e) { return e.id != only; });
        CHECK_AT(!bank.empty(), only + " not in bank.json");
    }

    if (apply)
        for (Entry& e : bank) level(e);
    else if (!listenDir.empty())
        listen(bank, listenDir);
    else
        for (const Entry& e : bank) check(e, root / "core" / "tests" / "renders", approveDir);
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
