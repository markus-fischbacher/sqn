// PROTOTYPE (draft/phase-quality): measurements and listening material for the two open decisions "start phase per
// note" and "quality levels Live/Standard/High". Not part of the product.
//
//   sqn_phase_quality cpu|sound|alias|switch|phase            (run from the repository root)
//   sqn_phase_quality listen <folder>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "alias_measure.h"
#include "level_target.h"
#include "render_lib.h"

namespace {

using Audio = render::Audio;

struct Loaded {
    std::string name;
    sqn::PatchDef def;
    render::Options o;
    sqn::Document doc;
};

Loaded load(const std::string& path) {
    Loaded l;
    l.name = std::filesystem::path(path).stem().string();
    const std::string err = render::loadPatchFile(path, l.def, &l.doc, &l.o);
    if (!err.empty()) std::fprintf(stderr, "%s\n", err.c_str()), std::exit(1);
    l.o.limiter = false;
    l.o.settled = true;
    l.o.mode = static_cast<sqn::VoiceMode>(static_cast<int>(l.doc.setting(sqn::Setting::VoiceMode)));
    return l;
}

enum Level { kLive, kLiveNoAdaa, kStd, kHigh, kCtl3k, kNumLevels };
const char* const kLevelName[] = {"Live(2x)", "Live-oADAA", "Standard", "Hoch(8x)", "Std+3kHz"};

sqn::PatchDef withLevel(sqn::PatchDef d, int level) {
    d.quality = level == kLive || level == kLiveNoAdaa ? sqn::Quality::Live : (level == kHigh ? sqn::Quality::High : sqn::Quality::Standard);
    if (level == kLiveNoAdaa)
        for (auto& s : d.slots) s.adaa = false;
    return d;
}

Audio render(const Loaded& p, const sqn::PatchDef& def, const std::vector<render::Note>& notes, double sr = 48000.0, int level = kStd) {
    render::Options o = p.o;
    o.sampleRate = sr;
    o.tailSeconds = 0.6;
    long long frames = 0;
    const auto ev = render::toEvents(notes, sr, &frames, o.tailSeconds);
    return render::renderEvents(def, ev, frames, o, [&](sqn::Synth& s) {
        if (level == kCtl3k) s.setControlRateForMeasurement(3000.0);
    });
}

Audio renderLevel(const Loaded& p, const std::vector<render::Note>& notes, int level) { return render(p, withLevel(p.def, level), notes, 48000.0, level); }

// Kaiser-windowed sinc decimation by `factor`.
std::vector<float> decimate(const std::vector<float>& x, int factor) {
    const int half = 48 * factor;
    const double fc = 0.47 / factor, beta = 10.0;
    auto i0 = [](double v) {
        double s = 1, t = 1;
        for (int k = 1; k < 40; ++k) t *= (v / (2 * k)) * (v / (2 * k)), s += t;
        return s;
    };
    std::vector<double> h(static_cast<size_t>(2 * half + 1));
    double sum = 0;
    for (int i = -half; i <= half; ++i) {
        const double s = i == 0 ? 2 * fc : std::sin(2 * render::kPi * fc * i) / (render::kPi * i);
        const double r = static_cast<double>(i) / half;
        sum += h[static_cast<size_t>(i + half)] = s * i0(beta * std::sqrt(1 - r * r)) / i0(beta);
    }
    std::vector<float> y(x.size() / static_cast<size_t>(factor));
    for (size_t n = 0; n < y.size(); ++n) {
        double acc = 0;
        for (int i = -half; i <= half; ++i) {
            const long long j = static_cast<long long>(n) * factor + i;
            if (j >= 0 && j < static_cast<long long>(x.size())) acc += h[static_cast<size_t>(i + half)] * x[static_cast<size_t>(j)];
        }
        y[n] = static_cast<float>(acc / sum);
    }
    return y;
}

// Difference of the magnitude spectra (20 Hz..16 kHz, 4096-point frames) relative to the reference, in dB. Phase and the
// sub-sample delay of the oversampling filters do not count. -200 = identical.
double spectralDiffDb(const Audio& x, const Audio& ref) {
    constexpr int kN = 4096, kHop = 1024;
    double err = 0, energy = 0;
    const size_t n = std::min(x.l.size(), ref.l.size());
    const int lo = static_cast<int>(20.0 * kN / 48000.0) + 1, hi = static_cast<int>(16000.0 * kN / 48000.0);
    for (int c = 0; c < 2; ++c) {
        const auto& a = c ? x.r : x.l;
        const auto& b = c ? ref.r : ref.l;
        for (size_t s = 0; s + kN <= n; s += kHop) {
            std::vector<std::complex<double>> fa(kN), fb(kN);
            for (int i = 0; i < kN; ++i) {
                const double w = 0.5 - 0.5 * std::cos(2 * render::kPi * i / kN);
                fa[static_cast<size_t>(i)] = w * a[s + static_cast<size_t>(i)];
                fb[static_cast<size_t>(i)] = w * b[s + static_cast<size_t>(i)];
            }
            alias::fft(fa);
            alias::fft(fb);
            for (int k = lo; k <= hi; ++k) {
                const double ma = std::abs(fa[static_cast<size_t>(k)]), mb = std::abs(fb[static_cast<size_t>(k)]);
                err += (ma - mb) * (ma - mb);
                energy += mb * mb;
            }
        }
    }
    return err > 0 && energy > 0 ? 10 * std::log10(err / energy) : -200.0;
}

std::vector<render::Note> phrase(const std::string& script) {
    std::vector<render::Note> n;
    std::string error;
    if (!render::parseScript(script, n, error)) std::fprintf(stderr, "%s\n", error.c_str()), std::exit(1);
    return n;
}
const char* const kMid = "0 C2 100 0.6; 0.7 G2 100 0.6; 1.4 C3 100 0.6; 2.1 E3 100 0.6; 2.8 C4 100 0.8";
const char* const kHigh4 = "0 C5 100 0.6; 0.7 G5 100 0.6; 1.4 C6 100 0.6; 2.1 E6 100 0.6; 2.8 C7 100 0.8";

const char* const kPatches[] = {
    "presets/factory/kick.sqnpatch",       "presets/factory/bass.sqnpatch",          "presets/factory/pad.sqnpatch",
    "presets/factory/arp.sqnpatch",        "presets/factory/init.sqnpatch",          "presets/draft/accent-acid.sqnpatch",
    "presets/draft/attractor-reese.sqnpatch", "presets/draft/burst-clap.sqnpatch",   "presets/draft/deep-current.sqnpatch",
    "presets/draft/dub-chord.sqnpatch",    "presets/draft/fold-kick.sqnpatch",       "presets/draft/vowel-line.sqnpatch",
    "presets/draft/binary-stairs.sqnpatch", "presets/draft/countdown-riser.sqnpatch", "presets/draft/golden-mist.sqnpatch",
    "presets/science-draft/cheby-lead.sqnpatch", "presets/science-draft/fm-bell.sqnpatch", "presets/templates/distortion.sqnpatch",
    "presets/test/heavy.sqnpatch"};

std::string factors(const sqn::PatchDef& d, int* maxVoices) {
    const auto r = sqn::compilePatch(d);
    std::string s;
    for (const auto& slot : r.patch->slots)
        if (slot.role == sqn::Role::Shaper) s += (s.empty() ? "" : "+") + std::to_string(1 << slot.osLog2);
    if (maxVoices) *maxVoices = r.patch->maxVoices;
    return s.empty() ? "-" : s;
}

// CPU of one voice as a share of one core at 48 kHz, blocks of 128. The levels are measured in turns, `kReps` rounds.
void cpu() {
    constexpr int kReps = 9, kBlocks = 375;  // 1 s
    std::printf("patch | level | factor | maxVoices | CPU %% per voice: median (min..max)\n");
    for (const char* path : kPatches) {
        const Loaded p = load(path);
        std::vector<double> t[kNumLevels];
        for (int rep = 0; rep < kReps; ++rep)
            for (int i = 0; i < kNumLevels; ++i) {
                const int lv = (rep & 1) ? kNumLevels - 1 - i : i;
                const sqn::PatchDef def = withLevel(p.def, lv);
                sqn::Synth s;
                s.setCostLimit(false);
                s.setPolyphony(32);
                if (lv == kCtl3k) s.setControlRateForMeasurement(3000.0);
                for (int m = 0; m < sqn::kNumMacros; ++m) s.setMacro(m, p.o.macros[static_cast<size_t>(m)]);
                s.prepare(48000.0);
                s.setPatch(sqn::compilePatch(def).patch);
                const int notes = std::max(1, std::min(8, 32 / std::max(1, def.unison)));
                for (int k = 0; k < notes; ++k) s.noteOn(36 + 5 * k, 0.8f);
                float l[128], r[128];
                s.process(l, r, 128);
                const int voices = s.activeVoices();
                const auto t0 = std::chrono::steady_clock::now();
                for (int b = 0; b < kBlocks; ++b) s.process(l, r, 128);
                const double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                t[lv].push_back(100.0 * sec / (kBlocks * 128 / 48000.0) / voices);
            }
        for (int lv = 0; lv < kNumLevels; ++lv) {
            std::sort(t[lv].begin(), t[lv].end());
            int mv = 0;
            const std::string f = factors(withLevel(p.def, lv), &mv);
            std::printf("%s | %s | %s | %d | %.3f (%.3f..%.3f)\n", p.name.c_str(), kLevelName[lv], f.c_str(), mv, t[lv][kReps / 2], t[lv].front(), t[lv].back());
        }
        std::fflush(stdout);
    }
}

// Sound difference, loudness and distance to a reference rendered at 192 kHz with 8x (and decimated).
void sound() {
    std::printf("patch | phrase | level | diff to Standard dB | LU to Standard | distance to 192k reference dB | true peak dB\n");
    for (const char* path : kPatches) {
        const Loaded p = load(path);
        for (const auto& [pn, script] : {std::pair<const char*, const char*>{"mid", kMid}, {"high", kHigh4}}) {
            const auto notes = phrase(script);
            const Audio big = render(p, withLevel(p.def, kHigh), notes, 192000.0, kHigh);
            Audio ref;
            ref.l = decimate(big.l, 4);
            ref.r = decimate(big.r, 4);
            const Audio std_ = renderLevel(p, notes, kStd);
            const double lufsStd = render::integratedLufs(std_);
            for (int lv = 0; lv < kNumLevels; ++lv) {
                const Audio a = renderLevel(p, notes, lv);
                const bool same = a.l == std_.l && a.r == std_.r;
                std::printf("%s | %s | %s | %s | %+.3f | %.1f | %.2f\n", p.name.c_str(), pn, kLevelName[lv],
                            same ? "identical" : std::to_string(spectralDiffDb(a, std_)).substr(0, 6).c_str(), render::integratedLufs(a) - lufsStd,
                            spectralDiffDb(a, ref), render::measure(a).truePeakDb);
            }
            std::fflush(stdout);
        }
    }
}

void aliasing() {
    std::printf("sine -> tanh(k): strongest false tone below 20 kHz, dB under the fundamental\n");
    std::printf("f0 | k | 2x no ADAA | Live 2x | Standard 4x | Hoch 8x | 1x\n");
    for (double f0 : {440.0, 1250.0, 2500.0, 5000.0, 9000.0})
        for (float k : {2.0f, 10.0f, 27.0f})
            std::printf("%.0f | %.0f | %.1f | %.1f | %.1f | %.1f | %.1f\n", f0, static_cast<double>(k), alias::measure(f0, k, 2, false).upTo20k,
                        alias::measure(f0, k, 2, true).upTo20k, alias::measure(f0, k, 4, true).upTo20k, alias::measure(f0, k, 8, true).upTo20k,
                        alias::measure(f0, k, 1, true).upTo20k);
}

// Level switch while a note sounds. (a) the way an edit reaches the engine: a new compiled patch through the exchange.
// (b) what an instant switch inside a running voice would do: the step between the two signals.
void switching() {
    for (const char* path : {"presets/factory/kick.sqnpatch", "presets/factory/bass.sqnpatch", "presets/draft/deep-current.sqnpatch",
                             "presets/templates/distortion.sqnpatch"}) {
        const Loaded p = load(path);
        auto run = [&](bool swap) {
            sqn::PatchExchange ex;
            sqn::Synth s;
            s.attachExchange(&ex);
            s.setVoiceMode(p.o.mode);
            s.prepare(48000.0);
            s.setLimiterEnabled(false);
            s.setPatch(sqn::compilePatch(withLevel(p.def, kStd)).patch);
            std::vector<float> l(48000), r(48000);
            s.noteOn(45, 0.9f);
            for (int pos = 0; pos < 48000; pos += 128) {
                if (swap && pos == 12800) ex.publish(sqn::compilePatch(withLevel(p.def, kHigh)).patch);
                s.process(l.data() + pos, r.data() + pos, std::min(128, 48000 - pos));
            }
            return l;
        };
        const bool same = run(false) == run(true);
        const auto notes = phrase("0 A2 100 1.5");
        const Audio a = renderLevel(p, notes, kStd), b = renderLevel(p, notes, kHigh);
        double peak = 0, step = 0, jump = 0;
        for (size_t i = 1; i < 48000; ++i) {
            peak = std::max(peak, std::fabs(static_cast<double>(a.l[i])));
            step = std::max(step, std::fabs(static_cast<double>(a.l[i]) - a.l[i - 1]));
            const double d = std::fabs(static_cast<double>(b.l[i]) - a.l[i - 1]);
            jump = std::max(jump, d);
        }
        std::printf("%s: edit path, held note %s | instant switch: worst step %.1f %% of peak, natural worst step %.1f %%\n", p.name.c_str(),
                    same ? "unchanged bit for bit (no click, level applies from the next note)" : "CHANGES", 100 * jump / peak, 100 * step / peak);
    }
}

// ---------------------------------------------------------------- question 1

sqn::PatchDef withStart(sqn::PatchDef d, sqn::PhaseStart s) {
    d.phaseStart = s;
    return d;
}

Loaded superSaw() {
    Loaded l = load("presets/factory/pad.sqnpatch");
    l.name = "supersaw";
    l.def = {};
    l.def.name = "supersaw";
    l.def.slots = {{sqn::Role::Amp, "min(t * 400, 1) * (gate + (1 - gate) * exp(-t_off * 25))"}, {sqn::Role::Osc, "0.4 * blsaw(ph)"}};
    l.def.unison = 7;
    l.def.unisonDetuneCents = 18.0f;
    l.def.unisonWidth = 0.7f;
    l.o = render::Options{};
    l.o.limiter = false;
    l.o.settled = true;
    return l;
}

// 32 equal notes: how much peak and level of the first 30 ms differ from hit to hit.
void phase() {
    const Loaded kick = load("presets/factory/kick.sqnpatch"), bass = load("presets/factory/bass.sqnpatch"),
                 pad = load("presets/factory/pad.sqnpatch"), lead = superSaw();
    std::printf("patch | mode | peak of the first 30 ms: min..max dB (spread) | RMS spread dB | peak of the first 1 ms: min..max dB\n");
    for (const Loaded* p : {&kick, &bass, &pad, &lead})
        for (const auto& [mn, mode] : {std::pair<const char*, sqn::PhaseStart>{"Fixed", sqn::PhaseStart::Fixed},
                                       {"PerKey", sqn::PhaseStart::PerKey}, {"PerSong", sqn::PhaseStart::PerSong}}) {
            std::vector<render::Note> notes;
            for (int i = 0; i < 32; ++i) notes.push_back({i * (p == &pad ? 5.0311 : 0.7311), 0.25, 36 + (p == &lead || p == &pad ? 24 : 0), 100.0});
            Loaded q = *p;
            const Audio a = render(q, withStart(p->def, mode), notes);
            double pmin = 1e9, pmax = 0, rmin = 1e9, rmax = 0, cmin = 1e9, cmax = 0;
            const int len = p == &pad ? 24000 : 1440;
            for (const auto& n : notes) {
                const size_t s = static_cast<size_t>(n.time * 48000.0 + 0.5);
                double pk = 0, sq = 0, first = 0;
                for (size_t i = s; i < s + static_cast<size_t>(len) && i < a.l.size(); ++i) {
                    pk = std::max({pk, std::fabs(static_cast<double>(a.l[i])), std::fabs(static_cast<double>(a.r[i]))});
                    if (i < s + 48) first = std::max(first, std::fabs(static_cast<double>(a.l[i])));
                    sq += static_cast<double>(a.l[i]) * a.l[i] + static_cast<double>(a.r[i]) * a.r[i];
                }
                cmin = std::min(cmin, first), cmax = std::max(cmax, first);
                pmin = std::min(pmin, pk), pmax = std::max(pmax, pk), rmin = std::min(rmin, sq), rmax = std::max(rmax, sq);
            }
            std::printf("%s | %s | %.1f..%.1f (%.1f) | %.1f | %.1f..%.1f\n", p->name.c_str(), mn, render::toDb(pmin), render::toDb(pmax),
                        render::toDb(pmax) - render::toDb(pmin), 10 * std::log10(rmax / rmin), render::toDb(cmin), render::toDb(cmax));
        }
}

// ---------------------------------------------------------------- listening material

struct Side {
    Audio a;
    std::string label;
};

int listen(const std::filesystem::path& dir) {
    std::filesystem::create_directories(dir);
    std::string json = "[\n";
    int failed = 0;
    auto pair = [&](const std::string& id, int question, const std::string& title, const std::string& hint, Side a, Side b) {
        const double diff = spectralDiffDb(b.a, a.a);
        const bool identical = a.a.l == b.a.l && a.a.r == b.a.r;
        const double lu = render::integratedLufs(b.a) - render::integratedLufs(a.a);
        for (const auto& [letter, side] : {std::pair<const char*, Side*>{"a", &a}, {"b", &b}}) {
            Audio& x = side->a;
            const float g = static_cast<float>(std::pow(10.0, (leveltarget::kTargetLufs - render::integratedLufs(x)) / 20.0));
            for (auto* ch : {&x.l, &x.r})
                for (float& s : *ch) s *= g;
            const render::Report r = render::measure(x);
            const std::string file = id + "_" + letter + ".wav";
            const double sec = static_cast<double>(x.l.size()) / 48000.0;
            if (r.nanCount || r.infCount || r.peakDb > -0.1 || std::fabs(r.lufs - leveltarget::kTargetLufs) > 0.1 || sec < 5 || sec > 8) ++failed;
            if (!render::writeWav24((dir / file).string(), x)) return false;
            char line[1200];
            std::snprintf(line, sizeof line,
                          "  {\"id\": \"%s-%s\", \"file\": \"%s\", \"question\": %d, \"title\": \"%s (%s)\", \"hint\": \"%s\", \"lufs\": %.2f, \"true_peak_dbtp\": %.2f, "
                          "\"seconds\": %.2f, \"pair_spectral_difference_db\": %s, \"pair_level_difference_lu\": %.3f},\n",
                          id.c_str(), letter, file.c_str(), question, title.c_str(), side->label.c_str(), hint.c_str(), r.lufs, r.truePeakDb, sec,
                          identical ? "\"identical\"" : std::to_string(diff).substr(0, 6).c_str(), lu);
            json += line;
            std::printf("%-22s %6.2f LUFS %6.2f dBTP %.1f s diff %s LU %+.3f\n", file.c_str(), r.lufs, r.truePeakDb, sec,
                        identical ? "identical" : std::to_string(diff).c_str(), lu);
        }
        return true;
    };

    const Loaded kick = load("presets/factory/kick.sqnpatch"), bass = load("presets/factory/bass.sqnpatch"),
                 pad = load("presets/factory/pad.sqnpatch"), lead = superSaw();
    const auto start = [&](const Loaded& p, const std::vector<render::Note>& n, sqn::PhaseStart s) {
        return Side{render(p, withStart(p.def, s), n), s == sqn::PhaseStart::Fixed ? "A: feste Startphase, wie heute" : (s == sqn::PhaseStart::PerKey ? "B: je Taste eigene Startphase" : "B: Startphase je Songposition")};
    };
    // Phrases of about 5 to 6 s (plus 0.6 s tail).
    std::vector<render::Note> kicks;
    for (int i = 0; i < 11; ++i) kicks.push_back({i * 0.4687, 0.2, 36, 100.0});
    const auto bassLine = phrase("0 A1 100 0.2; 0.25 A1 100 0.2; 0.5 A1 100 0.2; 0.75 C2 100 0.2; 1.0 A1 100 0.2; 1.5 A1 100 0.2; 1.75 A1 100 0.2;"
                                 "2.0 E2 100 0.45; 2.5 A1 100 0.2; 2.75 A1 100 0.2; 3.0 A1 100 0.2; 3.25 C2 100 0.2; 3.5 A1 100 0.2; 4.0 A1 100 0.2;"
                                 "4.25 A1 100 0.2; 4.5 G1 100 0.7");
    const auto chords = phrase("0 A3 90 1.5; 0 C4 90 1.5; 0 E4 90 1.5; 1.7 A3 90 1.5; 1.7 C4 90 1.5; 1.7 E4 90 1.5; 3.4 A3 90 1.7; 3.4 C4 90 1.7; 3.4 E4 90 1.7");
    const auto riff = phrase("0 A3 100 0.3; 0.4 A3 100 0.3; 0.8 A3 100 0.3; 1.2 C4 100 0.3; 1.6 A3 100 0.3; 2.0 A3 100 0.3; 2.4 E4 100 0.7;"
                             "3.2 A3 100 0.3; 3.6 A3 100 0.3; 4.0 A3 100 0.3; 4.4 G3 100 0.8");
    bool ok = pair("kick", 1, "Kick-Serie", "Klingt in B jeder Schlag anders (Klick und Wucht schwanken)?",
                   start(kick, kicks, sqn::PhaseStart::Fixed), start(kick, kicks, sqn::PhaseStart::PerSong));
    ok = ok && pair("bass", 1, "Bass-Linie", "Wird der Anschlag derselben Note in B unruhiger oder lebendiger?",
                    start(bass, bassLine, sqn::PhaseStart::Fixed), start(bass, bassLine, sqn::PhaseStart::PerSong));
    ok = ok && pair("pad", 1, "Pad-Akkorde", "Derselbe Akkord dreimal: wirkt er in B weniger wie eine Kopie?",
                    start(pad, chords, sqn::PhaseStart::Fixed), start(pad, chords, sqn::PhaseStart::PerSong));
    ok = ok && pair("lead-unison", 1, "Unison-Lead, 7 Stimmen", "Klingt in A jeder Anschlag gleich phasig und in B zufällig?",
                    start(lead, riff, sqn::PhaseStart::Fixed), start(lead, riff, sqn::PhaseStart::PerSong));
    ok = ok && pair("lead-perkey", 1, "Unison-Lead, je Taste", "Gleiche Taste klingt in B immer gleich, nur anders als in A: hörst Du einen Gewinn?",
                    start(lead, riff, sqn::PhaseStart::Fixed), start(lead, riff, sqn::PhaseStart::PerKey));

    const auto side = [&](const Loaded& p, const std::vector<render::Note>& n, int lv) {
        const char* label = lv == kLive ? "Live, 2-fach" : (lv == kStd ? "Standard, wie heute" : "Hoch, 8-fach");
        return Side{renderLevel(p, n, lv), label};
    };
    const auto high = phrase("0 C6 100 0.5; 0.6 E6 100 0.5; 1.2 G6 100 0.5; 1.8 B6 100 0.5; 2.4 C7 100 0.6; 3.1 E7 100 0.6; 3.8 G6 100 1.4");
    const auto dist = phrase("0 C4 100 0.7; 0.8 G4 100 0.7; 1.6 C5 100 0.7; 2.4 E5 100 0.7; 3.2 G5 100 0.7; 4.0 C6 100 1.1");
    const auto top = phrase("0 C6 100 0.7; 0.8 G6 100 0.7; 1.6 C7 100 0.7; 2.4 E7 100 0.7; 3.2 G7 100 0.7; 4.0 C8 100 1.1");
    const auto bell = phrase("0 C5 100 0.6; 0.7 E5 100 0.6; 1.4 G5 100 0.6; 2.1 C6 100 0.6; 2.8 E6 100 0.6; 3.5 G5 100 1.6");
    const Loaded distortion = load("presets/templates/distortion.sqnpatch"), deep = load("presets/draft/deep-current.sqnpatch"),
                 fm = load("presets/science-draft/fm-bell.sqnpatch");
    Loaded extreme = distortion;
    extreme.name = "extreme";
    extreme.def = {};
    extreme.def.slots = {{sqn::Role::Amp, "min(t * 300, 1) * (gate + (1 - gate) * exp(-t_off * 30))"}, {sqn::Role::Osc, "sin(tau * ph)"},
                         {sqn::Role::Shaper, "tanh(27 * s2) / tanh(27)"}};
    extreme.o = render::Options{};
    extreme.o.limiter = false;
    extreme.o.settled = true;
    ok = ok && pair("high", 2, "Hohe Töne mit Verzerrer", "Achte auf leise falsche Töne unter den hohen Noten.",
                    side(bass, high, kStd), side(bass, high, kHigh));
    ok = ok && pair("extreme", 2, "Extremfall: Sinus durch tanh(27)", "Gibt es in A ein Zwitschern oder Brummen, das in B fehlt?",
                    side(extreme, top, kStd), side(extreme, top, kHigh));
    ok = ok && pair("extreme-live", 2, "Extremfall: Live gegen Standard", "Wird es mit 2-fach (A) rauer als mit 4-fach (B)?",
                    side(extreme, top, kLive), side(extreme, top, kStd));
    ok = ok && pair("distortion", 2, "Verzerrer-Vorlage", "Unterschied in den Höhen zwischen 2-fach und 8-fach?",
                    side(distortion, dist, kLive), side(distortion, dist, kHigh));
    ok = ok && pair("fm-shaper", 2, "FM mit Verzerrer (Deep Current), hoch gespielt", "Klingen die hohen FM-Noten in A schmutziger als in B?",
                    side(deep, bell, kLive), side(deep, bell, kHigh));
    ok = ok && pair("fm-bell", 2, "FM-Glocke ohne Verzerrer (Kontrolle)", "Hier darfst Du nichts hören: beide Dateien sind bitgleich.",
                    side(fm, bell, kLive), side(fm, bell, kHigh));
    if (json.size() > 2) json.erase(json.size() - 2, 1);
    json += "]\n";
    std::FILE* f = std::fopen((dir / "list.json").string().c_str(), "wb");
    std::fputs(json.c_str(), f);
    std::fclose(f);
    std::printf("%d problem(s)\n", failed);
    return ok && !failed ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "cpu") cpu();
    else if (cmd == "sound") sound();
    else if (cmd == "alias") aliasing();
    else if (cmd == "switch") switching();
    else if (cmd == "phase") phase();
    else if (cmd == "listen" && argc > 2) return listen(argv[2]);
    else return std::fprintf(stderr, "usage: sqn_phase_quality cpu|sound|alias|switch|phase|listen <folder>\n"), 2;
    return 0;
}
