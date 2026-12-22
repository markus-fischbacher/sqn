// sqn_fx_hoermappe: the listening folder for the built-in effects ("Effekt-Hörmappe", docs/PLAN-testautomatik.md package 2).
//   sqn_fx_hoermappe --presets presets/factory --out build/hoermappe-effekte
// Renders the effect defaults (chorus, delay, reverb with the values a user gets when switching an effect on) on factory presets and a
// few listening examples (reverb quality low/normal/high, all three together) into 24-bit WAV files, each "dry, pause, with effect", and
// writes index.md for the person who listens. Maxx judges the sound once (hand-test rows 7.1, 7.4, 7.12); the measurements below make
// the judged state a regression check from then on:
//   - level jump when an effect is switched on (integrated loudness of the same notes, and the short-term level around a switch-on
//     during a held chord), at most kMaxLevelJumpDb;
//   - no clicks: the largest sample step around the switch-on stays in the range of the dry signal's own steps;
//   - the tails are there (reverb rings on after the note, delay echoes follow) and they end within the length the plug-in reports;
//   - no NaN, no infinity, peak under the limiter ceiling, not silent.
// A failed measurement exits with 1 (ctest sqn_fx_hoermappe). Uses the real engine through render_lib.h, like sqn_render.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#include "level_target.h"
#include "render_lib.h"

#define SQN_ROWCOVER_NAME "sqn_fx_hoermappe"
#define SQN_ROWCOVER_COUNTERS g_checks, g_failures
#include "row_cover.h"

namespace fs = std::filesystem;
using sqn::Fx;
using sqn::FxValues;

namespace {

int g_checks = 0, g_failures = 0;
double g_echoStep = 0;  // largest step of a delay's first echo (held tone) in units of the steps before (reported, and judged like the others)
#define CHECKM(cond, ...)                                                       \
    do {                                                                        \
        ++g_checks;                                                             \
        if (!(cond)) {                                                          \
            ++g_failures;                                                       \
            std::fprintf(stderr, "FAIL %s:%d  %s   ", __FILE__, __LINE__, #cond); \
            std::fprintf(stderr, __VA_ARGS__);                                  \
            std::fprintf(stderr, "\n");                                         \
        }                                                                       \
    } while (0)

// Limits of the regression checks (the measured values of the judged state are in index.md; the limits leave room for a rounding
// change of the effects, not for a change you would hear).
constexpr double kMaxLevelJumpDb = 1.0;      // integrated loudness with the effect at its defaults against without, same notes
constexpr double kMaxSwitchJumpDb = 1.0;     // short-term level 100..300 ms after switching on against 200 ms before, relative to the dry signal's own change
constexpr double kMaxClickRatio = 2.0;       // largest sample step after switching on, against before (plus kClickSlack)
constexpr double kClickSlack = 0.01;
constexpr double kCeilingLin = 0.891;        // -1 dBFS, the limiter's hard promise
constexpr double kSr = 48000.0;

struct Source {
    std::string key;
    sqn::PatchDef def;
    render::Options opt;
    std::string script;
    double tail = 1.0;
};

FxValues withOn(FxValues v, bool chorus, bool delay, bool reverb) {
    v[static_cast<size_t>(Fx::ChorusOn)] = chorus ? 1.0f : 0.0f;
    v[static_cast<size_t>(Fx::DelayOn)] = delay ? 1.0f : 0.0f;
    v[static_cast<size_t>(Fx::ReverbOn)] = reverb ? 1.0f : 0.0f;
    return v;
}

void setAll(sqn::Synth& s, const FxValues& v) {
    for (int i = 0; i < sqn::kFxCount; ++i) s.setEffect(static_cast<Fx>(i), v[static_cast<size_t>(i)]);
}

render::Audio renderWith(const Source& src, const FxValues& v, const std::string& script, double tail) {
    std::vector<render::Note> notes;
    std::string err;
    if (!render::parseScript(script, notes, err)) std::fprintf(stderr, "script error: %s\n", err.c_str()), std::exit(2);
    render::Options o = src.opt;
    o.tailSeconds = tail;
    long long frames = 0;
    const auto ev = render::toEvents(notes, o.sampleRate, &frames, tail);
    return render::renderEvents(src.def, ev, frames, o, [&](sqn::Synth& s) { setAll(s, v); });
}

// The same, but the effects are switched from `before` to `after` at `atSec` (a held chord, so the switch is the only change).
render::Audio renderSwitch(const Source& src, const FxValues& before, const FxValues& after, double atSec, const std::string& script, double tail) {
    std::vector<render::Note> notes;
    std::string err;
    if (!render::parseScript(script, notes, err)) std::fprintf(stderr, "script error: %s\n", err.c_str()), std::exit(2);
    render::Options o = src.opt;
    o.tailSeconds = tail;
    long long frames = 0;
    const auto ev = render::toEvents(notes, o.sampleRate, &frames, tail);
    sqn::Synth synth;
    synth.prepare(o.sampleRate);
    if (std::isfinite(o.masterGainDb)) synth.setMasterGainDb(o.masterGainDb);
    synth.setPatchGainDb(o.patchGainDb);
    setAll(synth, before);
    synth.setPatch(sqn::compilePatch(src.def).patch);
    render::Audio a;
    a.sampleRate = o.sampleRate;
    a.l.resize(static_cast<size_t>(frames));
    a.r.resize(static_cast<size_t>(frames));
    const long long at = std::llround(atSec * o.sampleRate);
    size_t next = 0;
    std::vector<sqn::MidiEvent> blockEv;
    bool switched = false;
    for (long long pos = 0; pos < frames;) {
        long long n = std::min<long long>(128, frames - pos);
        if (!switched && pos + n > at) n = std::max<long long>(1, at - pos);  // the switch falls on a block boundary
        if (!switched && pos >= at) setAll(synth, after), switched = true;
        blockEv.clear();
        while (next < ev.size() && ev[next].pos < pos + n) {
            sqn::MidiEvent e = ev[next].e;
            e.offset = static_cast<int>(std::max(0ll, ev[next].pos - pos));
            blockEv.push_back(e);
            ++next;
        }
        synth.process(a.l.data() + pos, a.r.data() + pos, static_cast<int>(n), nullptr, blockEv.data(), static_cast<int>(blockEv.size()));
        pos += n;
    }
    return a;
}

double rmsDb(const render::Audio& a, double fromSec, double toSec) {
    const size_t f = static_cast<size_t>(std::llround(fromSec * a.sampleRate)), t = std::min(a.l.size(), static_cast<size_t>(std::llround(toSec * a.sampleRate)));
    double s = 0;
    for (size_t i = f; i < t; ++i) s += static_cast<double>(a.l[i]) * a.l[i] + static_cast<double>(a.r[i]) * a.r[i];
    return render::toDb(std::sqrt(s / (2.0 * static_cast<double>(std::max<size_t>(1, t > f ? t - f : 1)))));
}

double maxStep(const render::Audio& a, double fromSec, double toSec) {
    const size_t f = std::max<size_t>(1, static_cast<size_t>(std::llround(fromSec * a.sampleRate))), t = std::min(a.l.size(), static_cast<size_t>(std::llround(toSec * a.sampleRate)));
    double m = 0;
    for (size_t i = f; i < t; ++i) m = std::max({m, static_cast<double>(std::fabs(a.l[i] - a.l[i - 1])), static_cast<double>(std::fabs(a.r[i] - a.r[i - 1]))});
    return m;
}

render::Audio padTo(const render::Audio& a, size_t frames) {
    render::Audio o = a;
    o.l.resize(frames, 0.0f);
    o.r.resize(frames, 0.0f);
    return o;
}

render::Audio concat(const render::Audio& x, const render::Audio& y, double gapSeconds) {
    render::Audio out = x;
    const size_t gap = static_cast<size_t>(std::llround(gapSeconds * x.sampleRate));
    out.l.insert(out.l.end(), gap, 0.0f);
    out.r.insert(out.r.end(), gap, 0.0f);
    out.l.insert(out.l.end(), y.l.begin(), y.l.end());
    out.r.insert(out.r.end(), y.r.begin(), y.r.end());
    return out;
}

struct Clip {
    std::string file, title, listen, measured;
};
std::vector<Clip> g_clips;
std::string g_outDir;

std::string f1(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", v);
    return b;
}

// Writes the file and does the checks every file gets (finite, under the ceiling, not silent, long enough).
void addClip(const std::string& id, const std::string& title, const std::string& listen, const render::Audio& a, const std::string& measured) {
    const render::Report r = render::measure(a);
    CHECKM(r.nanCount == 0 && r.infCount == 0, "%s: NaN or inf", id.c_str());
    CHECKM(std::pow(10.0, r.peakDb / 20.0) <= kCeilingLin + 1e-4, "%s: peak %.2f dBFS over the ceiling", id.c_str(), r.peakDb);
    CHECKM(r.peakDb > -60.0, "%s: silent (peak %.1f dBFS)", id.c_str(), r.peakDb);
    CHECKM(r.frames >= static_cast<long long>(5 * kSr), "%s: shorter than 5 s", id.c_str());
    if (!g_outDir.empty() && !render::writeWav24(g_outDir + "/" + id + ".wav", a)) {
        std::fprintf(stderr, "cannot write %s\n", id.c_str());
        std::exit(1);
    }
    std::printf("%-34s %5.1f s  peak %6.1f dBFS  %6.1f LUFS  %s\n", (id + ".wav").c_str(), static_cast<double>(r.frames) / a.sampleRate, r.peakDb, r.lufs, measured.c_str());
    g_clips.push_back({id + ".wav", title, listen, measured});
}

}  // namespace

std::string jsonStr(const std::string& s) {
    std::string o = "\"";
    for (const unsigned char ch : s) {
        if (ch == '"' || ch == '\\') o += std::string("\\") + static_cast<char>(ch);
        else if (ch == '\n') o += "\\n";
        else if (ch < 0x20 || ch == '<') {
            char b[8];
            std::snprintf(b, sizeof b, "\\u%04x", ch);
            o += b;
        } else o += static_cast<char>(ch);
    }
    return o + "\"";
}

// index.html: the page template with its /*DATA*/null marker replaced by the clips, the level table and the check list.
bool writeHtml(const std::string& outDir, const std::vector<std::array<std::string, 5>>& levels, const std::string& checks) {
    std::ostringstream js;
    js << "{\"clips\": {";
    for (size_t i = 0; i < g_clips.size(); ++i) {
        const Clip& c = g_clips[i];
        const std::string id = c.file.substr(0, c.file.size() - 4);  // without ".wav"
        js << (i ? ",\n" : "\n") << jsonStr(id) << ": {\"file\": " << jsonStr(c.file) << ", \"title\": " << jsonStr(c.title) << ", \"what\": " << jsonStr(c.listen)
           << ", \"meas\": " << jsonStr(c.measured) << "}";
    }
    js << "},\n\"levels\": [";
    for (size_t i = 0; i < levels.size(); ++i) {
        js << (i ? ",\n" : "\n") << "[";
        for (size_t k = 0; k < 5; ++k) js << (k ? ", " : "") << jsonStr(levels[i][k]);
        js << "]";
    }
    js << "],\n\"checks\": " << jsonStr(checks) << "}";
    std::ifstream tf(SQN_FX_HOERMAPPE_TEMPLATE, std::ios::binary);
    std::ostringstream tb;
    tb << tf.rdbuf();
    std::string page = tb.str();
    const std::string marker = "/*DATA*/null";
    const size_t at = page.find(marker);
    if (!tf || at == std::string::npos) return std::fprintf(stderr, "cannot read the page template %s\n", SQN_FX_HOERMAPPE_TEMPLATE), false;
    page.replace(at, marker.size(), js.str());
    std::ofstream hf(outDir + "/index.html", std::ios::binary);
    hf << page;
    return static_cast<bool>(hf);
}

int main(int argc, char** argv) {
    std::string presetsDir = "presets/factory", outDir = "build/hoermappe-effekte";
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : (std::fputs("missing value\n", stderr), std::exit(2), std::string()); };
        if (a == "--presets") presetsDir = next();
        else if (a == "--out") outDir = next();
        else if (a == "--no-wav") outDir.clear();
        else return std::fputs("usage: sqn_fx_hoermappe [--presets DIR] [--out DIR | --no-wav]\n", stderr), 2;
    }
    g_outDir = outDir;
    if (!outDir.empty()) {
        std::error_code ec;
        fs::create_directories(outDir, ec);
        if (ec) return std::fprintf(stderr, "cannot create %s\n", outDir.c_str()), 1;
        for (const auto& e : fs::directory_iterator(outDir))  // only what an earlier run wrote
            if (e.path().extension() == ".wav" || e.path().filename() == "index.md" || e.path().filename() == "index.html") fs::remove(e.path(), ec);
    }

    // ---- the sources: factory presets with their typical phrases (the level rule's phrases, 120 bpm)
    std::vector<Source> sources;
    for (const char* key : {"init", "kick", "bass", "arp", "pad"}) {
        Source s;
        s.key = key;
        s.opt = render::refOptions();
        const std::string e = render::loadPatchFile(presetsDir + "/" + key + ".sqnpatch", s.def, nullptr, &s.opt);
        if (!e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), 1;
        const leveltarget::Phrase* ph = leveltarget::findPhrase(key);
        s.script = ph->script;
        s.tail = ph->tail;
        sources.push_back(std::move(s));
    }
    auto src = [&](const char* key) -> const Source& {
        for (const Source& s : sources)
            if (s.key == key) return s;
        std::exit(2);
    };
    const FxValues defaults = sqn::fxDefaults();

    struct Case {
        const char* id;
        const char* effect;
        FxValues on;
        const char* source;
        const char* listen;
    };
    const std::vector<Case> cases = {
        {"chorus-pad", "Chorus", withOn(defaults, true, false, false), "pad", "Zuerst ohne, dann mit Chorus (Standardwerte: Mix 30 %, 0,6 Hz, Tiefe 50 %). Der Akkord wird breiter, kein Rauschen, keine Tonhöhen-Sprünge."},
        {"chorus-bass", "Chorus", withOn(defaults, true, false, false), "bass", "Der Bass bleibt mittig (unter etwa 120 Hz keine Breite), Kopfhörer."},
        {"delay-init", "Delay", withOn(defaults, false, true, false), "init", "Delay mit Standardwerten (synchron 1/8, Mix 25 %, Rückkopplung 35 %). Die Echos sitzen im Takt (120 bpm)."},
        {"delay-arp", "Delay", withOn(defaults, false, true, false), "arp", "Dasselbe auf dem Arp."},
        {"reverb-pad", "Hall", withOn(defaults, false, false, true), "pad", "Hall mit Standardwerten (Mix 20 %, 2 s, Dämpfung 50 %, Qualität Normal). Klingt aus, nicht metallisch, nicht schwebend."},
        {"reverb-kick", "Hall", withOn(defaults, false, false, true), "kick", "Der Hall auf kurzen Tönen: der Schwanz ist gut zu hören."},
    };

    std::string table;  // the measured level jumps, for index.md
    std::vector<std::array<std::string, 5>> levelRows;  // the same rows for index.html
    for (const Case& c : cases) {
        const Source& s = src(c.source);
        // The dry and the wet render of the preset's own phrase, level measured over the same length (the tail of the wet one is longer).
        const double tail = std::max(s.tail, 3.0);
        const render::Audio dry = renderWith(s, defaults, s.script, tail), wet = renderWith(s, c.on, s.script, tail);
        const size_t frames = std::max(dry.l.size(), wet.l.size());
        const double dryLufs = render::integratedLufs(padTo(dry, frames)), wetLufs = render::integratedLufs(padTo(wet, frames));
        const double jump = wetLufs - dryLufs;
        char m[160];
        std::snprintf(m, sizeof m, "Pegel mit Effekt %+.2f LU", jump);
        SQN_COVERS("P2-7.12");
        CHECKM(std::fabs(jump) <= kMaxLevelJumpDb, "%s: %s at its defaults changes the loudness by %+.2f LU (limit %.1f)", c.id, c.effect, jump, kMaxLevelJumpDb);
        SQN_COVERS_END();
        table += std::string("| ") + c.effect + " | " + s.key + " | " + f1(dryLufs) + " | " + f1(wetLufs) + " | " + (jump >= 0 ? "+" : "") + f1(jump) + " |\n";
        levelRows.push_back({c.effect, s.key, f1(dryLufs), f1(wetLufs), (jump >= 0 ? "+" : "") + f1(jump)});
        addClip(c.id, std::string(c.effect) + " auf " + s.key + ": erst ohne, dann mit Effekt", c.listen, concat(dry, wet, 0.6), m);
    }

    // ---- switching on during a held chord: level and clicks (the 50 ms fade-in of the effect)
    {
        const Source& s = src("init");
        const std::string held = "0 C3 100 5; 0 E3 100 5; 0 G3 100 5";
        const double at = 1.5;
        const render::Audio dry = renderWith(s, defaults, held, 1.0);
        struct One {
            const char* name;
            FxValues v;
        };
        const std::vector<One> ones = {{"Chorus", withOn(defaults, true, false, false)}, {"Delay", withOn(defaults, false, true, false)}, {"Hall", withOn(defaults, false, false, true)},
                                       {"alle drei", withOn(defaults, true, true, true)}};
        const double dryChange = rmsDb(dry, at + 0.1, at + 0.3) - rmsDb(dry, at - 0.2, at);
        for (const One& o : ones) {
            const render::Audio a = renderSwitch(s, defaults, o.v, at, held, 1.0);
            const double change = rmsDb(a, at + 0.1, at + 0.3) - rmsDb(a, at - 0.2, at) - dryChange;
            // The first 200 ms are the 50 ms fade-in and what follows. A delay's first echo only arrives after 250 ms (1/8 at 120 bpm); the delay
            // line is fed through the fade-in, so the echo of a held tone fades in as well and its step is judged like the others.
            const double before = maxStep(a, at - 0.5, at), after = maxStep(a, at, at + 0.2), echoStep = maxStep(a, at + 0.2, at + 0.5);
            std::printf("  switch on %-10s level change %+.2f dB (dry %+.2f dB), largest step before %.4f, after %.4f, when the first echo starts %.4f\n", o.name, change, dryChange, before, after, echoStep);
            SQN_COVERS("P2-7.12");
            CHECKM(std::fabs(change) <= kMaxSwitchJumpDb, "%s: the level jumps by %+.2f dB when it is switched on (limit %.1f)", o.name, change, kMaxSwitchJumpDb);
            SQN_COVERS_END();
            CHECKM(after <= kMaxClickRatio * before + kClickSlack, "%s: click when switched on: largest step %.4f after, %.4f before", o.name, after, before);
            if (o.v[static_cast<size_t>(Fx::DelayOn)] > 0.5f) {
                g_echoStep = std::max(g_echoStep, echoStep / std::max(before, 1e-6));
                CHECKM(echoStep <= kMaxClickRatio * before + kClickSlack, "%s: click at the first echo: largest step %.4f, before %.4f", o.name, echoStep, before);
            }
            const render::Report r = render::measure(a);
            CHECKM(r.nanCount == 0 && r.infCount == 0, "%s: NaN or inf", o.name);
        }
    }

    // ---- tails: the reverb rings on after a short note and ends within the reported length; the delay echoes follow
    {
        const Source& s = src("init");
        const std::string shortNote = "0 C3 100 0.2; 0 G3 100 0.2";
        const double off = 0.2;
        {
            const FxValues rv = withOn(defaults, false, false, true);
            const render::Audio dry = renderWith(s, defaults, shortNote, 12.0), wet = renderWith(s, rv, shortNote, 12.0);
            sqn::Synth probe;
            probe.prepare(kSr);
            setAll(probe, rv);
            const double reported = std::min(probe.effectsTailSeconds(), sqn::kMaxTailSeconds);
            const double ringing = rmsDb(wet, off + 0.3, off + 0.8), dryRing = rmsDb(dry, off + 0.3, off + 0.8);
            const double ended = rmsDb(wet, off + reported + 0.5, off + reported + 1.5);
            std::printf("  reverb tail: 0.3..0.8 s after the note %.1f dBFS (dry %.1f), after the reported %.2f s: %.1f dBFS\n", ringing, dryRing, reported, ended);
            CHECKM(ringing > -70.0 && ringing > dryRing + 20.0, "reverb: no tail after the note (%.1f dBFS, dry %.1f)", ringing, dryRing);
            CHECKM(ended < -80.0, "reverb: still %.1f dBFS after the reported tail of %.2f s", ended, reported);
            CHECKM(reported > 1.0, "reverb: reported tail %.2f s is too short for 2 s decay", reported);
            addClip("reverb-notenende", "Hall: zwei kurze Töne, danach nur der Schwanz", "Der Schwanz klingt gleichmäßig aus (kein Klingeln, kein Schweben).", concat(dry, wet, 0.6), "Schwanz " + f1(reported) + " s gemeldet");
        }
        {
            const FxValues dv = withOn(defaults, false, true, false);
            const render::Audio dry = renderWith(s, defaults, shortNote, 4.0), wet = renderWith(s, dv, shortNote, 4.0);
            // The wet part alone: what the delay adds to the dry signal (equal-power mix, m = 0.25). Sync 1/8 at 120 bpm = 0.25 s: next to nothing
            // before 0.25 s (the delay has no direct signal; what is left comes from the output stage), the first echo then.
            const double m = defaults[static_cast<size_t>(Fx::DelayMix)] * 1.5707963267948966;
            render::Audio add = wet;
            for (size_t i = 0; i < add.l.size(); ++i) add.l[i] -= dry.l[i] * static_cast<float>(std::cos(m)), add.r[i] -= dry.r[i] * static_cast<float>(std::cos(m));
            const double before = rmsDb(add, 0.0, 0.24), echo = rmsDb(add, 0.25, 0.45);
            std::printf("  delay, the added part: before the first echo %.1f dBFS, first echo (0.25..0.45 s) %.1f dBFS\n", before, echo);
            CHECKM(echo > -45.0 && echo > before + 15.0, "delay: no echo at 0.25 s (before %.1f dBFS, echo %.1f dBFS)", before, echo);
        }
    }

    // ---- listening examples: reverb quality low / normal / high on short notes, all three effects together
    {
        const Source& s = src("init");
        const std::string pluck = "0 C3 100 0.15; 0 G3 100 0.15; 2.5 E3 100 0.15; 2.5 B3 100 0.15; 5 C3 100 0.15; 5 G3 100 0.15";
        const char* names[] = {"niedrig", "normal", "hoch"};
        for (int q = 0; q < 3; ++q) {
            FxValues v = withOn(defaults, false, false, true);
            v[static_cast<size_t>(Fx::ReverbQuality)] = static_cast<float>(q);
            const render::Audio a = renderWith(s, v, pluck, 4.0);
            const render::Report r = render::measure(a);
            const double ringing = rmsDb(a, 0.5, 1.0);
            CHECKM(ringing > -70.0, "reverb quality %s: no tail (%.1f dBFS)", names[q], ringing);
            addClip(std::string("reverb-qualitaet-") + names[q], std::string("Hall, Qualität ") + names[q] + ": drei kurze Akkorde, je 2,5 s Abstand",
                    q == 0 ? "Niedrig: weniger dicht, darf etwas körniger klingen." : q == 1 ? "Normal: der Standard." : "Hoch: dichter, glatter Schwanz.",
                    a, "Spitze " + f1(r.peakDb) + " dBFS");
        }
        const render::Audio dry = renderWith(s, defaults, s.script, 3.0), all = renderWith(s, withOn(defaults, true, true, true), s.script, 3.0);
        const size_t frames = std::max(dry.l.size(), all.l.size());
        const double jump = render::integratedLufs(padTo(all, frames)) - render::integratedLufs(padTo(dry, frames));
        SQN_COVERS("P2-7.12");
        CHECKM(std::fabs(jump) <= kMaxLevelJumpDb, "all three at their defaults change the loudness by %+.2f LU", jump);
        SQN_COVERS_END();
        levelRows.push_back({"alle drei", "init", f1(render::integratedLufs(padTo(dry, frames))), f1(render::integratedLufs(padTo(all, frames))), (jump >= 0 ? "+" : "") + f1(jump)});
        table += std::string("| alle drei | init | ") + f1(render::integratedLufs(padTo(dry, frames))) + " | " + f1(render::integratedLufs(padTo(all, frames))) + " | " + (jump >= 0 ? "+" : "") + f1(jump) + " |\n";
        addClip("alle-drei-init", "Chorus, Delay und Hall zusammen auf Init: erst ohne, dann mit", "Alle drei mit Standardwerten; der Pegel passt zum trockenen Klang.", concat(dry, all, 0.6), "Pegel mit Effekten " + std::string(jump >= 0 ? "+" : "") + f1(jump) + " LU");
    }

    // ---- index.md
    if (!outDir.empty()) {
        std::ostringstream ck;
        ck << "- Einschalten während ein Akkord klingt: Pegeländerung höchstens " << f1(kMaxSwitchJumpDb) << " dB gegenüber dem trockenen Signal, kein Knacken (größter Sprung zwischen zwei Samples nicht mehr als doppelt so groß wie vorher).\n"
             << "- Delay bei gehaltenem Ton einschalten: auch das erste Echo nach 1/8 blendet weich ein (größter Sprung dort " << f1(g_echoStep) << "-mal so groß wie die Schritte davor, erlaubt höchstens doppelt so groß).\n"
             << "- Hall: der Schwanz ist nach dem Notenende da und ist innerhalb der gemeldeten Länge unter −80 dBFS. Delay: das erste Echo kommt nach 1/8 bei 120 bpm.\n"
             << "- Jede Datei: kein NaN, keine Unendlichkeit, Spitze unter −1 dBFS (Limiter), nicht still.\n\n"
             << "Nicht messbar und deshalb nur zum Hören: ob der Hall metallisch oder schwebend klingt (Zeile 7.4) und ob die Standardwerte schön sind.\n";
        const std::string checks = ck.str();
        std::ostringstream md;
        md << "# Effekt-Hörmappe\n\n"
           << "Erzeugt von `sqn_fx_hoermappe` (ctest `sqn_fx_hoermappe`, Ziel `hoermappe_effekte`). Alle Klänge kommen aus der echten Engine, Effekte mit den\n"
           << "Standardwerten, die man beim Einschalten bekommt. Jede Datei: erst ohne Effekt, 0,6 s Pause, dann mit Effekt.\n\n"
           << "**Wozu:** Du beurteilst den Klang einmal (Protokollzeilen 7.1 Chorus, 7.4 Hall, 7.12 Pegel). Danach sind die Messungen unten die\n"
           << "Regression: der Lauf schlägt an, wenn sich der Pegel beim Einschalten, ein Knacken oder ein Schwanz ändern. Hören musst Du nur wieder,\n"
           << "wenn Du den Klang absichtlich änderst.\n\n"
           << "| Datei | Was | Worauf achten | Messung |\n| --- | --- | --- | --- |\n";
        for (const Clip& c : g_clips) md << "| `" << c.file << "` | " << c.title << " | " << c.listen << " | " << c.measured << " |\n";
        md << "\n## Pegel beim Einschalten (Standardwerte)\n\nLautheit (LUFS, BS.1770) über dieselben Noten, trocken gegen mit Effekt. Grenze: höchstens "
           << f1(kMaxLevelJumpDb) << " LU.\n\n| Effekt | Preset | trocken | mit Effekt | Unterschied (LU) |\n| --- | --- | --- | --- | --- |\n"
           << table
           << "\n## Was der Lauf noch prüft\n\n" << checks;
        std::ofstream f(outDir + "/index.md", std::ios::binary);
        f << md.str();
        if (!writeHtml(outDir, levelRows, checks.substr(0, checks.find_last_not_of(" \n") + 1))) return std::fprintf(stderr, "cannot write index.html\n"), 1;
    }
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
