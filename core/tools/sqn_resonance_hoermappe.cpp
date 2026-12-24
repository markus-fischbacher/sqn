// sqn_resonance_hoermappe: listening material and measurements for the draft "a macro drives the filter resonance"
// (docs/entwurf-macro-resonanz.md). Listening only.
//   sqn_resonance_hoermappe --presets presets --out build/hoermappe-resonanz
// Every clip is level-matched to -18 LUFS; the loudness before matching is printed and stored in list.json, so that
// "it only got louder" stays visible. Macros are moved by events every 512 samples, like host automation.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "render_lib.h"

namespace fs = std::filesystem;

namespace {

constexpr double kSr = 48000.0;
constexpr double kTarget = -18.0;

using Curve = std::function<float(double)>;  // macro position over time (seconds)

struct Sound {
    sqn::PatchDef def;
    render::Options opt;
    std::vector<sqn::Note> notes;
    double tail = 0.5;
    int macro = 0;
    Curve curve;  // empty: the macro stays where the patch has it
};

render::Audio render_(const Sound& s, int updateEvery = 512) {
    long long frames = 0;
    auto notes = sqn::toEvents(s.notes, kSr, &frames, s.tail);
    std::vector<sqn::TimedEvent> ev;
    if (s.curve)
        for (long long pos = 0; pos < frames; pos += updateEvery) {
            sqn::TimedEvent e;
            e.pos = pos;
            e.e.type = sqn::MidiEvent::Type::Macro;
            e.e.note = s.macro;
            e.e.value = s.curve(static_cast<double>(pos) / kSr);
            ev.push_back(e);
        }
    ev.insert(ev.end(), notes.begin(), notes.end());
    std::stable_sort(ev.begin(), ev.end(), [](const sqn::TimedEvent& a, const sqn::TimedEvent& b) { return a.pos < b.pos; });
    render::Options o = s.opt;
    o.settled = true;
    if (s.curve) o.macros[static_cast<size_t>(s.macro)] = s.curve(0.0);
    return render::renderEvents(s.def, ev, frames, o, [](sqn::Synth&) {});
}

// Largest second difference: a click or a step in a coefficient shows up as a kink.
double kink(const render::Audio& a) {
    double m = 0;
    for (const auto* x : {&a.l, &a.r})
        for (size_t i = 2; i < x->size(); ++i) m = std::max(m, std::fabs(static_cast<double>((*x)[i]) - 2.0 * (*x)[i - 1] + (*x)[i - 2]));
    return m;
}

// Largest change of the RMS level between two neighbouring windows (dB), skipping near-silence.
double levelStep(const render::Audio& a, double from, double to, size_t win = 4364) {
    double prev = 0, m = 0;
    for (size_t p = static_cast<size_t>(from * kSr); p + win <= std::min(a.l.size(), static_cast<size_t>(to * kSr)); p += win) {
        double q = 0;
        for (size_t i = p; i < p + win; ++i) q += static_cast<double>(a.l[i]) * a.l[i];
        const double db = 10.0 * std::log10(q / static_cast<double>(win) + 1e-20);
        if (prev != 0 && db > -60 && prev > -60) m = std::max(m, std::fabs(db - prev));
        prev = db;
    }
    return m;
}

void fft(std::vector<std::complex<double>>& x) {
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * render::kPi / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0);
            for (size_t k = 0; k < len / 2; ++k, w *= wl) {
                const auto u = x[i + k], v = x[i + k + len / 2] * w;
                x[i + k] = u + v;
                x[i + k + len / 2] = u - v;
            }
        }
    }
}

// Average third-octave band levels (dB) from 50 Hz to 16 kHz.
std::vector<double> bands(const render::Audio& a) {
    constexpr size_t n = 8192;
    std::vector<double> power(n / 2, 0.0);
    for (size_t p = 0; p + n <= a.l.size(); p += n / 2) {
        std::vector<std::complex<double>> x(n);
        for (size_t i = 0; i < n; ++i) x[i] = 0.5 * (a.l[p + i] + a.r[p + i]) * (0.5 - 0.5 * std::cos(2.0 * render::kPi * static_cast<double>(i) / n));
        fft(x);
        for (size_t i = 0; i < n / 2; ++i) power[i] += std::norm(x[i]);
    }
    std::vector<double> out;
    for (double f = 50.0; f < 16000.0; f *= std::pow(2.0, 1.0 / 3.0)) {
        double e = 1e-12;
        for (size_t i = static_cast<size_t>(f * n / kSr); i < static_cast<size_t>(f * std::pow(2.0, 1.0 / 3.0) * n / kSr) + 1 && i < n / 2; ++i) e += power[i];
        out.push_back(10.0 * std::log10(e));
    }
    return out;
}

// Largest and mean band difference of two clips of the same level, over the bands that carry sound (within 40 dB of the top).
std::pair<double, double> spectrumDiff(const render::Audio& a, const render::Audio& b) {
    const auto x = bands(a), y = bands(b);
    double top = -1e9;
    for (size_t i = 0; i < x.size(); ++i) top = std::max({top, x[i], y[i]});
    double m = 0, sum = 0;
    int n = 0;
    for (size_t i = 0; i < x.size(); ++i)
        if (std::max(x[i], y[i]) > top - 40.0) m = std::max(m, std::fabs(x[i] - y[i])), sum += std::fabs(x[i] - y[i]), ++n;
    return {m, n ? sum / n : 0.0};
}

// Amplitude (dB) of one frequency over a Hann window.
double toneDb(const render::Audio& a, double hz, double from, double len) {
    const size_t p = static_cast<size_t>(from * kSr), n = static_cast<size_t>(len * kSr);
    std::complex<double> s = 0;
    for (size_t i = 0; i < n; ++i)
        s += static_cast<double>(a.l[p + i]) * (0.5 - 0.5 * std::cos(2.0 * render::kPi * static_cast<double>(i) / static_cast<double>(n))) *
             std::polar(1.0, -2.0 * render::kPi * hz * static_cast<double>(i) / kSr);
    return render::toDb(4.0 * std::abs(s) / static_cast<double>(n));
}

struct Entry {
    std::string id, file, title, listen;
    double lufs, tp, rawLufs, rawTp;
};
std::vector<Entry> entries;
std::map<std::string, render::Audio> clips;
bool failed = false;

void emit(const fs::path& out, const std::string& id, const std::string& title, const std::string& listen, render::Audio a) {
    const render::Report raw = render::measure(a);
    if (raw.nanCount || raw.infCount || !std::isfinite(raw.lufs)) {
        std::fprintf(stderr, "%s: NaN/inf or silent\n", id.c_str());
        failed = true;
        return;
    }
    const float g = static_cast<float>(std::pow(10.0, (kTarget - raw.lufs) / 20.0));
    for (auto* x : {&a.l, &a.r})
        for (float& v : *x) v *= g;
    const render::Report r = render::measure(a);
    const std::string file = id + ".wav";
    if (!render::writeWav24((out / file).string(), a)) failed = true;
    entries.push_back({id, file, title, listen, r.lufs, r.truePeakDb, raw.lufs, raw.truePeakDb});
    std::printf("%-20s %5.1f s  raw %6.1f LUFS %6.1f dBTP   matched %6.1f LUFS %6.1f dBTP\n", id.c_str(), static_cast<double>(a.l.size()) / kSr, raw.lufs,
                raw.truePeakDb, r.lufs, r.truePeakDb);
    clips[id] = std::move(a);
}

Sound load(const std::string& path) {
    Sound s;
    const std::string err = render::loadPatchFile(path, s.def, nullptr, &s.opt);
    if (!err.empty()) {
        std::fprintf(stderr, "%s\n", err.c_str());
        std::exit(1);
    }
    s.opt.bpm = 132;
    return s;
}

std::vector<sqn::Note> script(const std::string& text) {
    std::vector<sqn::Note> n;
    std::string err;
    if (!sqn::parseScript(text, n, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        std::exit(1);
    }
    return n;
}

// 0 -> 1 -> 0, resting a moment at both ends.
Curve upDown(double len) {
    return [len](double t) {
        const double x = t / len;
        return static_cast<float>(std::clamp(x < 0.5 ? (x - 0.1) / 0.35 : (0.9 - x) / 0.35, 0.0, 1.0));
    };
}

sqn::PatchDef tonePatch(const char* cutoff, const char* amp = "min(t * 200.0, 1.0) * (gate + (1.0 - gate) * exp(-t_off * 40.0))", const char* osc = "blsaw(ph)") {
    sqn::PatchDef d;
    d.name = "tone";
    d.slots.resize(3);
    d.slots[0].role = sqn::Role::Amp, d.slots[0].formula = amp;
    d.slots[1].role = sqn::Role::Osc, d.slots[1].formula = osc;
    d.slots[2].role = sqn::Role::Filter, d.slots[2].formula = cutoff;
    for (size_t i = 0; i < d.slots.size(); ++i) d.slots[i].id = static_cast<uint32_t>(i + 1);
    return d;
}

std::string jsonEscape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        o += c;
    }
    return o;
}

}  // namespace

int main(int argc, char** argv) {
    fs::path presets = "presets", out = "build/hoermappe-resonanz";
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--presets") presets = argv[i + 1];
        else if (a == "--out") out = argv[i + 1];
    }
    fs::create_directories(out);

    // 1. Acid line: the draft preset as it is, and with macro 5 moving the resonance.
    {
        Sound s = load((presets / "draft" / "accent-acid.sqnpatch").string());
        s.notes = script([&] {  // the phrase of the bank entry (presets/draft/bank.json)
            std::ifstream f(presets / "draft" / "bank.json");
            std::string t((std::istreambuf_iterator<char>(f)), {});
            const size_t at = t.find("\"accent-acid\""), p = t.find("\"phrase\": \"", at) + 11;
            return t.substr(p, t.find('"', p) - p);
        }());
        s.tail = 0.6;
        emit(out, "acid-ohne", "Säure-Linie, Resonanz fest (0,86)", "Das ist der Vergleich: So klingt der Entwurf-Preset heute.", render_(s));
        s.def.resonanceMacro = {4, 0.4f, 0.98f};
        s.macro = 4;
        s.curve = upDown(7.8);
        emit(out, "acid-mit", "Säure-Linie, Macro dreht die Resonanz (0,4 bis 0,98)",
             "Wird aus dem dumpfen Anfang ein Quietschen und wieder zurück, und knackt dabei nichts?", render_(s));
    }
    // 2. One macro moves cutoff and resonance together; "nur Cutoff" is the preset as it is.
    struct Pair {
        const char *id, *file, *name, *notes, *listen;
        float lo, hi;
    };
    const std::vector<Pair> pairs = {
        {"bass", "factory/bass.sqnpatch", "Bass", "0 A1 110 0.4; 0.5 A1 90 0.4; 1 C2 100 0.4; 1.5 A1 90 0.4; 2 E2 110 0.4; 2.5 A1 80 0.4; 3 G1 100 0.4; 3.5 A1 90 0.4; "
         "4 A1 110 0.4; 4.5 A1 90 0.4; 5 C2 100 0.4; 5.5 A1 90 0.4; 6 E2 110 0.4; 6.5 D2 90 0.4; 7 A1 110 0.9", "Kommt mit der Resonanz mehr Charakter dazu, oder verliert der Bass unten Druck?", 0.1f, 0.85f},
        {"pad", "factory/pad.sqnpatch", "Pad", "0 A2 90 7.5; 0 E3 90 7.5; 0 C4 90 7.5", "Entsteht beim Aufdrehen ein singender Ton in der Fläche, und ist er angenehm oder pfeift er?", 0.05f, 0.8f},
    };
    for (const Pair& p : pairs) {
        Sound s = load((presets / p.file).string());
        s.notes = script(p.notes);
        s.tail = 0.6;
        s.macro = 0;  // m1 already drives the cutoff knob of the factory preset
        s.curve = upDown(8.0);
        emit(out, std::string(p.id) + "-nur-cutoff", std::string(p.name) + ": Macro dreht nur den Cutoff", "Vergleich: nur die Helligkeit ändert sich.", render_(s));
        s.def.resonanceMacro = {0, p.lo, p.hi};
        emit(out, std::string(p.id) + "-cutoff-resonanz", std::string(p.name) + ": ein Macro dreht Cutoff und Resonanz", p.listen, render_(s));
    }
    {
        Sound s;
        s.def = tonePatch("8.0 + k1 + 30.0 * exp(-t * 14.0)", "min(t * 500.0, 1.0) * exp(-t * 6.0) * (gate + (1.0 - gate) * exp(-t_off * 40.0))",
                          "0.6 * blsaw(ph) + 0.4 * blsqr(ph, 0.5)");
        s.def.macroBinds[0] = {0, 0.0f, 36.0f};
        s.opt.masterGainDb = -12;
        s.notes = script("0 A2 110 0.2; 0.33 C3 90 0.2; 0.66 E3 100 0.2; 0.99 A3 90 0.2; 1.32 G3 100 0.2; 1.65 E3 90 0.2; 1.98 C3 100 0.2; 2.31 E3 90 0.2; "
                         "2.64 F2 110 0.2; 2.97 A2 90 0.2; 3.3 C3 100 0.2; 3.63 F3 90 0.2; 3.96 E3 100 0.2; 4.29 C3 90 0.2; 4.62 A2 100 0.2; 4.95 C3 90 0.2; "
                         "5.28 G2 110 0.2; 5.61 B2 90 0.2; 5.94 D3 100 0.2; 6.27 G3 90 0.2; 6.6 F3 100 0.2; 6.93 D3 90 0.2; 7.26 A2 110 0.6");
        s.tail = 0.5;
        s.curve = upDown(8.0);
        emit(out, "pluck-nur-cutoff", "Zupfton: Macro dreht nur den Cutoff", "Vergleich: nur die Helligkeit ändert sich.", render_(s));
        s.def.resonanceMacro = {0, 0.1f, 0.9f};
        emit(out, "pluck-cutoff-resonanz", "Zupfton: ein Macro dreht Cutoff und Resonanz", "Bekommt der Anschlag einen Tropfen-Klang, und bleiben alle Töne ähnlich laut?",
             render_(s));
    }
    // 3. Slow sweep on a held note: A2 (110 Hz), cutoff fixed at 880 Hz (36 semitones above), resonance 0..1 by macro 1.
    Sound sweep;
    sweep.def = tonePatch("36.0");
    sweep.def.resonanceMacro = {0, 0.0f, 1.0f};
    sweep.opt.masterGainDb = -20;  // head room: the peak at the cutoff grows by about 28 dB
    sweep.notes = script("0 A2 100 9.5");
    sweep.tail = 0.3;
    sweep.curve = [](double t) { return static_cast<float>(std::clamp((t - 0.5) / 8.5, 0.0, 1.0)); };
    emit(out, "sweep", "Langsame Fahrt: Resonanz 0 bis 1 auf gehaltenem Ton", "Steigt der Ton bei 880 Hz gleichmäßig heraus, ohne Treppenstufen, Knistern oder Pfeifen zuletzt?",
         render_(sweep));
    // 4. Extremes.
    {
        Sound s = sweep;
        s.curve = [](double t) { return static_cast<int>(t) % 2 ? 1.0f : 0.0f; };
        s.notes = script("0 A2 100 7.5");
        emit(out, "extrem-spruenge", "Extrem: Resonanz springt jede Sekunde 0 und 1", "Hörst Du beim Umspringen einen Knacks oder nur den Klangwechsel?", render_(s));
        Sound c = sweep;
        c.def = tonePatch("-36.0 + 100.0 * min(t / 7.0, 1.0)");
        c.def.resonanceMacro = {0, 0.0f, 1.0f};
        c.curve = [](double) { return 1.0f; };
        c.notes = script("0 A2 100 7.5");
        emit(out, "extrem-maximum", "Extrem: Resonanz 1, Cutoff fährt von unten ganz nach oben", "Springen die einzelnen Obertöne sauber nacheinander heraus, ohne Zerren oder Aufschaukeln?",
             render_(c));
        Sound z = c;
        z.curve = [](double) { return 0.0f; };
        emit(out, "extrem-minimum", "Extrem: Resonanz 0, gleiche Cutoff-Fahrt", "Vergleich: Ohne Resonanz öffnet sich der Ton nur weich.", render_(z));
    }

    // ---- measurements
    std::printf("\nPairs after level matching (third-octave bands):\n");
    for (const auto& [a, b] : std::vector<std::pair<std::string, std::string>>{{"acid-ohne", "acid-mit"},
                                                                              {"bass-nur-cutoff", "bass-cutoff-resonanz"},
                                                                              {"pad-nur-cutoff", "pad-cutoff-resonanz"},
                                                                              {"pluck-nur-cutoff", "pluck-cutoff-resonanz"}}) {
        const auto d = spectrumDiff(clips[a], clips[b]);
        double ra = 0, rb = 0;
        for (const Entry& e : entries) ra = e.id == a ? e.rawLufs : ra, rb = e.id == b ? e.rawLufs : rb;
        std::printf("  %-22s raw loudness %+5.1f LU, band difference max %5.1f dB, mean %4.1f dB\n", b.c_str(), rb - ra, d.first, d.second);
    }
    std::printf("\nStatic resonance, held A2, cutoff 880 Hz (raw, before matching):\n  res    LUFS    dBTP   880 Hz vs 110 Hz\n");
    double worstStatic = 0;
    for (const float r : {0.0f, 0.2f, 0.4f, 0.6f, 0.8f, 0.9f, 0.95f, 1.0f}) {
        Sound s = sweep;
        s.curve = [r](double) { return r; };
        s.notes = script("0 A2 100 2.0");
        const auto a = render_(s);
        const auto m = render::measure(a);
        worstStatic = std::max(worstStatic, kink(a));
        std::printf("  %4.2f %6.1f %7.1f %8.1f dB\n", static_cast<double>(r), m.lufs, m.truePeakDb, toneDb(a, 880, 0.5, 1.0) - toneDb(a, 110, 0.5, 1.0));
    }
    const auto moving = render_(sweep);
    Sound jumps = sweep;
    jumps.curve = [](double t) { return static_cast<int>(t) % 2 ? 1.0f : 0.0f; };
    jumps.notes = script("0 A2 100 7.5");
    const auto jumped = render_(jumps);
    std::printf("\nClicks: largest kink static %.5f, slow sweep %.5f (x%.2f), hard jumps %.5f (x%.2f)\n", worstStatic, kink(moving), kink(moving) / worstStatic, kink(jumped),
                kink(jumped) / worstStatic);
    std::printf("Level: largest step between 91 ms windows in the sweep %.2f dB\n", levelStep(moving, 0.5, 9.4));
    const auto fine = render_(sweep, 16);
    double diff = 0, sig = 0;
    for (size_t i = 0; i < std::min(fine.l.size(), moving.l.size()); ++i) diff += std::pow(static_cast<double>(fine.l[i]) - moving.l[i], 2), sig += std::pow(static_cast<double>(fine.l[i]), 2);
    std::printf("Steps: sweep updated every 512 samples vs every 16 samples differs by %.1f dB\n", 10.0 * std::log10(diff / sig));

    // ---- list and page
    std::ofstream j(out / "list.json");
    j << "[\n";
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& e = entries[i];
        j << "  {\"id\": \"" << e.id << "\", \"file\": \"" << e.file << "\", \"title\": \"" << jsonEscape(e.title) << "\", \"listen\": \"" << jsonEscape(e.listen)
          << "\", \"lufs\": " << render::num(e.lufs) << ", \"true_peak_dbtp\": " << render::num(e.tp) << ", \"raw_lufs\": " << render::num(e.rawLufs) << "}"
          << (i + 1 < entries.size() ? ",\n" : "\n");
    }
    j << "]\n";
    std::ofstream h(out / "index.html");
    h << "<!doctype html><html lang=\"de\"><meta charset=\"utf-8\"><title>SQN Hörmappe: Macro auf Resonanz (Entwurf)</title>"
         "<style>body{font:16px/1.5 system-ui;max-width:46rem;margin:2rem auto;padding:0 1rem}section{border-top:1px solid #ccc;padding:.6rem 0}audio{width:100%}</style>"
         "<h1>Macro auf Resonanz (Entwurf, nicht freigegeben)</h1><p>Alle Stücke sind auf -18 LUFS angeglichen. Hör die Paare direkt hintereinander.</p>\n";
    for (const Entry& e : entries)
        h << "<section data-id=\"" << e.id << "\"><b>" << e.title << "</b><br>" << e.listen << "<audio controls preload=\"none\" src=\"" << e.file
          << "\"></audio><select><option value=\"\">– Urteil –</option><option>gut</option><option>geht so</option><option>schlecht</option></select> <input size=\"40\" placeholder=\"Notiz\"></section>\n";
    h << "<p><button id=\"copy\">Ergebnis kopieren</button></p><textarea id=\"res\" rows=\"12\" style=\"width:100%\"></textarea>"
         "<script>document.getElementById('copy').onclick=()=>{const t=[...document.querySelectorAll('section')].map(s=>s.dataset.id+': '+(s.querySelector('select').value||'-')+' '+s.querySelector('input').value).join('\\n');"
         "const r=document.getElementById('res');r.value=t;r.select();navigator.clipboard&&navigator.clipboard.writeText(t).catch(()=>{});document.execCommand('copy')};</script></html>\n";
    return failed || !j || !h ? 1 : 0;
}
