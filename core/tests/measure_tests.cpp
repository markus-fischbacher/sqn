// Measurement tests (package 10): level, DC, NaN/inf, clicks, sample-rate independence, realtime == offline,
// block sizes 1..4096, aliasing sweep, reference renders. All deterministic. Numbers are printed so a failing run shows them.
// Same style as the other tests: no framework, a check macro, non-zero exit code on failure.
//
// Re-approve the reference renders on purpose: cmake --build build --target approve_renders (see docs/messwerte-phase1.md).

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "alias_measure.h"
#include "render_lib.h"
#include "sqn/preset_library.h"
#include "sqn/patches.h"
#include "sqn/scale.h"
#include "sqn/ui_logic.h"

#define SQN_ROWCOVER_NAME "sqn_measure_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

static int gFailures = 0;
static int gChecks = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

using namespace render;

namespace {

// Thresholds (reasons in docs/messwerte-phase1.md).
constexpr double kCeiling = 0.891;           // default limiter ceiling (-1 dBFS): the hard sample peak limit
constexpr double kDcLimit = 1e-4;            // mean of the render, -80 dBFS: far below anything audible (16 bit noise: -96 dBFS)
constexpr double kClickFactor = 1.5;         // a click is a step bigger than 1.5 x what the notes do on their own
constexpr double kClickFloor = 0.002;        // ... and bigger than -54 dBFS
constexpr double kLevelTolDb = 0.5;          // sample rate independence: integrated loudness
constexpr double kCentroidTol = 0.05;        // sample rate independence: spectral centroid, relative

std::vector<Note> notesOf(const char* script) {
    std::vector<Note> n;
    std::string e;
    if (!parseScript(script, n, e)) std::printf("script error: %s\n", e.c_str());
    return n;
}

// Spectral centroid in Hz of the left channel (one Hann-windowed FFT over the whole render, zero padded).
double centroid(const Audio& a) {
    size_t n = 1;
    while (n < a.l.size()) n <<= 1;
    std::vector<std::complex<double>> x(n);
    const size_t len = a.l.size();
    for (size_t i = 0; i < len; ++i) x[i] = a.l[i] * (0.5 - 0.5 * std::cos(2 * kPi * static_cast<double>(i) / static_cast<double>(len)));
    alias::fft(x);
    double num = 0, den = 0;
    for (size_t b = 1; b < n / 2; ++b) {
        const double p = std::norm(x[b]), f = static_cast<double>(b) * a.sampleRate / static_cast<double>(n);
        num += p * f, den += p;
    }
    return den > 0 ? num / den : 0;
}

// Largest |second difference| of the left channel in [a, b): a step of size s gives s here, a sine of amplitude A and
// frequency f gives at most A (2 pi f / sr)^2, below 1 kHz at most 0.017 for a full-scale signal. Second difference, because
// it is a high-pass (12 dB per octave) with no filter state, so the result does not depend on where the render starts.
double stepPeak(const std::vector<float>& x, long long a, long long b) {
    double m = 0;
    for (long long i = std::max(2ll, a); i < b && i < static_cast<long long>(x.size()); ++i)
        m = std::max(m, std::fabs(static_cast<double>(x[static_cast<size_t>(i)]) - 2.0 * x[static_cast<size_t>(i) - 1] + x[static_cast<size_t>(i) - 2]));
    return m;
}

// ---------------------------------------------------------------- tool pieces

void testToolPieces() {
    // Script parser.
    std::vector<Note> n;
    std::string e;
    CHECK(parseScript("0 C3 100 2; 1.5 Cs4 64.5 0.25 # comment\n2 60 1 1", n, e) && n.size() == 3);
    CHECK(n[0].note == 48 && n[1].note == 61 && n[2].note == 60 && n[1].velocity == 64.5);
    CHECK(!parseScript("0 H3 100 1", n, e) && !parseScript("0 C3 0 1", n, e) && !parseScript("0 C3 100", n, e) && !parseScript("", n, e));
    CHECK(parseScript("ref", n, e) && n.size() == 2 && n[0].note == 36 && n[1].note == 43);

    // Loudness: EBU Tech 3341 test: stereo 997 Hz sine at -23 dBFS peak reads -23.0 LUFS (+-0.1).
    Audio a;
    a.sampleRate = 48000.0;
    a.l.resize(48000 * 5);
    for (size_t i = 0; i < a.l.size(); ++i) a.l[i] = static_cast<float>(std::pow(10.0, -23.0 / 20.0) * std::sin(2 * kPi * 997.0 * static_cast<double>(i) / 48000.0));
    a.r = a.l;
    const double lufs = integratedLufs(a);
    std::printf("  997 Hz sine, -23 dBFS peak, stereo: %.3f LUFS\n", lufs);
    CHECK(std::fabs(lufs - -23.0) < 0.1);
    // The gate: the same sine, quiet after 2 s: the quiet blocks (10 LU under the rest) are dropped.
    Audio quiet = a;
    for (size_t i = 48000 * 2; i < quiet.l.size(); ++i) quiet.l[i] *= 0.01f, quiet.r[i] *= 0.01f;
    std::printf("  same, last 3 s 40 dB down: %.3f LUFS\n", integratedLufs(quiet));
    CHECK(integratedLufs(quiet) > -23.6 && integratedLufs(quiet) < -23.0);  // ungated it would be -27: the quiet blocks are dropped, the blocks across the step count
    // Same at 44.1 and 96 kHz (K-weighting derived for each rate).
    for (double sr : {44100.0, 96000.0}) {
        Audio b;
        b.sampleRate = sr;
        b.l.resize(static_cast<size_t>(sr) * 5);
        for (size_t i = 0; i < b.l.size(); ++i) b.l[i] = static_cast<float>(std::pow(10.0, -23.0 / 20.0) * std::sin(2 * kPi * 997.0 * static_cast<double>(i) / sr));
        b.r = b.l;
        CHECK(std::fabs(integratedLufs(b) - -23.0) < 0.1);
    }
    // True peak: a sine at a quarter of the sample rate with a 45 degree phase has samples of +-0.707 but peaks at 1.0.
    std::vector<float> q(4096);
    for (size_t i = 0; i < q.size(); ++i) q[i] = static_cast<float>(std::sin(kPi / 2 * static_cast<double>(i) + kPi / 4));
    double sp = 0;
    for (float v : q) sp = std::max(sp, static_cast<double>(std::fabs(v)));
    std::printf("  fs/4 sine: sample peak %.3f dB, true peak %.3f dB\n", toDb(sp), toDb(truePeak(q)));
    CHECK(std::fabs(toDb(sp) - -3.01) < 0.01 && std::fabs(toDb(truePeak(q))) < 0.15);  // Tech 3341 allows +0.2 / -0.4 dB

    // WAV: size and header of the 32-bit float file.
    Audio w;
    w.sampleRate = 44100.0;
    w.l = {0.5f, -0.5f, 1.0f};
    w.r = {0.0f, 0.25f, -1.0f};
    CHECK(writeWav("sqn_measure_test.wav", w));
    std::ifstream f("sqn_measure_test.wav", std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();
    std::remove("sqn_measure_test.wav");
    CHECK(bytes.size() == 12 + 26 + 12 + 8 + 24);
    CHECK(bytes.compare(0, 4, "RIFF") == 0 && bytes.compare(8, 8, "WAVEfmt ") == 0 && bytes[20] == 3 && bytes[22] == 2 && bytes[34] == 32);
    float last;
    std::memcpy(&last, bytes.data() + bytes.size() - 4, 4);
    CHECK(last == -1.0f);

    // Script "ref" with the reference options gives the benchmark hash.
    const auto all = sqn::referencePatches();
    CHECK(measure(renderNotes(all[0], notesOf("ref"), refOptions())).hash == 0x9e7f9d79ff714aefull);
}

// ---------------------------------------------------------------- level, DC, NaN/inf

void testLevelDc() {
    std::printf("level / DC (ref script, 48 kHz):\n");
    for (const auto& def : sqn::referencePatches()) {
        const Report r = measure(renderNotes(def, notesOf("ref"), refOptions()));
        std::printf("  %-5s peak %.2f dBFS  true peak %.2f  LUFS %.2f  DC %.2e / %.2e\n", def.name.c_str(), r.peakDb, r.truePeakDb, r.lufs, r.dcLeft, r.dcRight);
        CHECK(r.nanCount == 0 && r.infCount == 0);
        CHECK(std::pow(10.0, r.peakDb / 20.0) <= kCeiling + 1e-6);
        CHECK(r.truePeakDb < 0.0);
        CHECK(std::fabs(r.dcLeft) < kDcLimit && std::fabs(r.dcRight) < kDcLimit);
        CHECK(r.lufs > -40.0 && r.lufs < 0.0);  // not silent, not absurdly loud

        // Stress: a loud chord of 12 notes at full velocity, master gain +12 dB. The ceiling is a hard guarantee.
        std::vector<Note> chord;
        for (int i = 0; i < 12; ++i) chord.push_back({0.0, 1.5, 36 + i * 3, 127});
        Options o = refOptions();
        long long frames = 0;
        const auto ev = toEvents(chord, o.sampleRate, &frames, 0.5);
        const Audio loud = renderEvents(def, ev, frames, o, [](sqn::Synth& s) { s.setMasterGainDb(12.0f); });
        const Report lr = measure(loud);
        std::printf("  %-5s stress (12 notes, +12 dB): peak %.3f dBFS, NaN %lld, inf %lld\n", def.name.c_str(), lr.peakDb, lr.nanCount, lr.infCount);
        CHECK(lr.nanCount == 0 && lr.infCount == 0);
        CHECK(std::pow(10.0, lr.peakDb / 20.0) <= kCeiling + 1e-6);
    }
}

// ---------------------------------------------------------------- clicks

struct Scenario {
    const char* name;
    const char* script;
    sqn::VoiceMode mode;
    bool steal;       // polyphony = unison count of the patch, so the second note takes the voices of the first
    bool noteOffOnly; // the event is the note-off of the single note
};

// Click test: renders the scenario, the notes alone (without the event: the first note alone, the second note alone,
// at the same times) and compares the biggest step in a window around the event. What the notes do on their own
// (attack, pitch drop) is the allowance; anything above 1.5 x that, and above -54 dBFS, is a click.
double clickRatio(const sqn::PatchDef& def, const Scenario& sc, double* stepOut, double* allowedOut, Options o = refOptions()) {
    const std::vector<Note> notes = notesOf(sc.script);
    o.mode = sc.mode;
    o.tailSeconds = 0.3;
    o.polyphony = sc.steal ? std::max(1, def.unison) : 0;
    const long long evPos = std::llround((sc.noteOffOnly ? notes[0].time + notes[0].length : notes[1].time) * o.sampleRate);
    const long long w0 = evPos - 48, w1 = evPos + 240;  // -1 ms .. +5 ms

    const Audio full = renderNotes(def, notes, o);
    Options solo = o;
    solo.polyphony = 0;
    solo.mode = sqn::VoiceMode::Poly;
    double allowed = 0;
    if (sc.noteOffOnly) {
        std::vector<Note> longer = notes;
        longer[0].length += 1.0;  // the same note, no note-off in the window
        allowed = stepPeak(renderNotes(def, longer, solo).l, w0, w1);
    } else {
        allowed = std::max(stepPeak(renderNotes(def, {notes[0]}, solo).l, w0, w1), stepPeak(renderNotes(def, {notes[1]}, solo).l, w0, w1));
    }
    const double step = stepPeak(full.l, w0, w1);
    *stepOut = step;
    *allowedOut = kClickFactor * allowed + kClickFloor;
    return step / *allowedOut;
}

void testClicks() {
    std::printf("clicks (largest step in -1..+5 ms around the event vs. allowance):\n");
    const Scenario scs[] = {
        {"poly retrigger", "0 C2 100 1.5; 0.5 C2 100 1.0", sqn::VoiceMode::Poly, false, false},
        {"voice steal", "0 C2 100 1.5; 0.5 G2 100 1.0", sqn::VoiceMode::Poly, true, false},
        {"mono retrigger", "0 C2 100 1.5; 0.5 G2 100 1.0", sqn::VoiceMode::Mono, false, false},
        {"legato", "0 C2 100 1.5; 0.5 G2 100 1.0", sqn::VoiceMode::Legato, false, false},
        {"note-off", "0 C2 100 0.5", sqn::VoiceMode::Poly, false, true},
        {"note-off high", "0 C5 100 0.5", sqn::VoiceMode::Poly, false, true},
    };
    // Init and the first factory presets, no exemptions. The presets of the bank have their click check in sqn_bank_tests
    // (on their own phrase; a step measure says nothing about noise).
    const std::set<std::string> bank = render::bankIds(SQN_PRESETS_DIR);
    for (const auto& preset : sqn::builtinPresets()) {
        if (bank.count(preset.id)) continue;
        const sqn::PatchDef def = sqn::toPatchDef(preset.doc);
        for (const Scenario& sc : scs) {
            double step = 0, allowed = 0;
            const double ratio = clickRatio(def, sc, &step, &allowed);
            std::printf("  %-5s %-15s step %.5f  allowed %.5f  ratio %.2f\n", def.name.c_str(), sc.name, step, allowed, ratio);
            CHECK(ratio <= 1.0);
        }
    }

    // The detector does find a click: a 0.02 step (-34 dBFS) in a quiet 100 Hz sine.
    std::vector<float> x(4800);
    for (size_t i = 0; i < x.size(); ++i) x[i] = static_cast<float>(0.2 * std::sin(2 * kPi * 100.0 * static_cast<double>(i) / 48000.0) + (i >= 2400 ? 0.02 : 0.0));
    CHECK(stepPeak(x, 2300, 2500) > 0.019 && stepPeak(x, 100, 2300) < 0.001);
}

// ---------------------------------------------------------------- sample rate independence

void testSampleRates() {
    std::printf("sample rate independence (44.1 / 96 kHz vs 48 kHz):\n");
    for (const auto& def : sqn::referencePatches()) {
        Report ref;
        double refC = 0;
        {
            const Audio a = renderNotes(def, notesOf("ref"), refOptions());
            ref = measure(a);
            refC = centroid(a);
        }
        for (double sr : {44100.0, 96000.0}) {
            Options o = refOptions();
            o.sampleRate = sr;
            const Audio a = renderNotes(def, notesOf("ref"), o);
            const Report r = measure(a);
            const double c = centroid(a);
            std::printf("  %-5s %6.0f Hz: LUFS %+.2f dB, centroid %.1f Hz vs %.1f Hz (%.1f %%), NaN %lld\n", def.name.c_str(), sr, r.lufs - ref.lufs, c, refC,
                        100.0 * (c / refC - 1.0), r.nanCount);
            CHECK(r.nanCount == 0 && r.infCount == 0);
            CHECK(std::fabs(r.lufs - ref.lufs) < kLevelTolDb);
            CHECK(std::fabs(c / refC - 1.0) < kCentroidTol);
        }
    }
}

// ---------------------------------------------------------------- realtime == offline, block sizes

void testBlocks() {
    std::printf("block sizes and random splits (bit-identical to blocks of 128):\n");
    const int sizes[] = {1, 2, 3, 7, 32, 64, 100, 127, 129, 256, 500, 1000, 1024, 2048, 4096};
    // A busier script than "ref": overlapping notes, retrigger, a note-off in the middle of a block.
    const char* script = "0 C2 110 1.0; 0.13 G2 80 0.9; 0.4 C2 90 0.5; 0.77 E3 60 0.6";
    for (const auto& def : sqn::referencePatches()) {
        Options o = refOptions();
        o.tailSeconds = 0.3;
        const uint64_t base = fnv1a(renderNotes(def, notesOf(script), o));
        int bad = 0;
        for (int bs : sizes) {
            o.blockSize = bs;
            if (fnv1a(renderNotes(def, notesOf(script), o)) != base) ++bad, std::printf("  %s: block size %d differs\n", def.name.c_str(), bs);
        }
        o.blockSize = 128;
        for (uint32_t seed : {1u, 2u, 3u, 12345u}) {
            o.randomSeed = seed;
            o.maxRandomBlock = seed == 3 ? 4096 : 300;
            if (fnv1a(renderNotes(def, notesOf(script), o)) != base) ++bad, std::printf("  %s: random split %u differs\n", def.name.c_str(), seed);
        }
        std::printf("  %-5s %zu fixed sizes + 4 random splits: %s\n", def.name.c_str(), sizeof sizes / sizeof sizes[0], bad ? "DIFFER" : "identical");
        CHECK(bad == 0);
    }
}

// ---------------------------------------------------------------- aliasing sweep

void testAliasing() {
    // Sine sweep in third-octave steps through the Shaper tanh(27 x) / tanh(27) (Phase 0 setup, 48 kHz), ADAA on. Steps that
    // divide the sample rate (1, 2, 4, 8, 16 kHz) are left out: there the aliases land on harmonics and the method reads its own floor.
    // Values measured on 2026-12-20 (Apple clang, arm64), in dB, strongest alias up to 20 kHz relative to the fundamental.
    // Regression test: a bin may be at most 1 dB worse than the recorded value. The 60 dB goal is NOT a pass/fail criterion yet.
    struct Known { double f; double os4, os8; };
    const Known known[] = {
        {315.0, -92.35, -92.35}, {630.0, -104.93, -104.19}, {793.7, -102.50, -99.33}, {1259.9, -95.82, -92.14}, {1587.4, -91.50, -88.15}, {2519.8, -73.73, -79.23}, {3174.8, -66.96, -75.38}, {5039.7, -57.91, -82.83}, {6349.6, -56.25, -70.31}, {10079.4, -48.10, -67.93}, {12699.2, -60.64, -60.81},
    };
    constexpr double kMargin = 1.0;
    std::printf("aliasing sweep, tanh k = 27, ADAA on (dB, lower is better; goal -60 dB not decided yet):\n  %9s %9s %9s\n", "f0 Hz", "4x", "8x");
    double worst4 = -200, worst8 = -200;
    for (const Known& k : known) {
        const double a4 = alias::measure(k.f, 27.0f, 4, true).upTo20k, a8 = alias::measure(k.f, 27.0f, 8, true).upTo20k;
        std::printf("  %9.1f %9.2f %9.2f   %s %s\n", k.f, a4, a8, a4 > -60 ? "4x above -60" : "", a8 > -60 ? "8x above -60" : "");
        worst4 = std::max(worst4, a4), worst8 = std::max(worst8, a8);
        CHECK(a4 <= k.os4 + kMargin);
        CHECK(a8 <= k.os8 + kMargin);
    }
    std::printf("  worst over the sweep: 4x %.2f dB, 8x %.2f dB (60 dB goal: 4x %s, 8x %s)\n", worst4, worst8, worst4 <= -60 ? "met" : "missed", worst8 <= -60 ? "met" : "missed");
}

// ---------------------------------------------------------------- factory presets (preset checklist, PLAN "Produzenten-Review")

#ifdef SQN_PRESETS_DIR
struct Factory {
    std::string id;  // file name without extension
    sqn::PatchDef def;
    Options opt;     // reference options plus the file's master gain
};

std::vector<Factory> loadFactory() {
    std::vector<std::string> files;
    const std::set<std::string> bank = render::bankIds(SQN_PRESETS_DIR);  // covered by sqn_bank_tests
    for (const auto& e : std::filesystem::directory_iterator(SQN_PRESETS_DIR))
        if (e.path().extension() == sqn::kPatchFileExtension && !bank.count(e.path().stem().string())) files.push_back(e.path().string());
    std::sort(files.begin(), files.end());
    std::vector<Factory> out;
    for (const std::string& f : files) {
        Factory x;
        x.id = std::filesystem::path(f).stem().string();
        x.opt = refOptions();
        const std::string err = loadPatchFile(f, x.def, nullptr, &x.opt);
        if (!err.empty()) std::printf("FAIL: %s\n", err.c_str());
        CHECK(err.empty());
        out.push_back(std::move(x));
    }
    CHECK(out.size() >= 5);
    return out;
}

// Second-order low-pass (RBJ cookbook, Butterworth), run twice = 4th order, 24 dB per octave.
std::vector<double> lowpass150(const std::vector<float>& x, double sr) {
    const double w = 2 * kPi * 150.0 / sr, c = std::cos(w), al = std::sin(w) / (2 * std::sqrt(0.5));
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

void testFactoryPresets() {
    std::printf("factory presets (checklist; level targets are provisional, see docs/messwerte-phase1.md):\n");
    const Scenario scs[] = {
        {"poly retrigger", "0 C2 100 1.5; 0.5 C2 100 1.0", sqn::VoiceMode::Poly, false, false},
        {"voice steal", "0 C2 100 1.5; 0.5 G2 100 1.0", sqn::VoiceMode::Poly, true, false},
        {"note-off", "0 C2 100 0.5", sqn::VoiceMode::Poly, false, true},
    };
    for (const Factory& fp : loadFactory()) {
        std::printf(" %s:\n", fp.id.c_str());
        // Test note (C3, velocity 100, 2 s): finite, under the ceiling, no DC.
        Options o = fp.opt;
        o.tailSeconds = 0.5;
        const Report t = measure(renderNotes(fp.def, notesOf("0 C3 100 2"), o));
        std::printf("  test note: peak %.2f dBFS, LUFS %.1f, DC %.1e / %.1e\n", t.peakDb, t.lufs, t.dcLeft, t.dcRight);
        CHECK(t.nanCount == 0 && t.infCount == 0 && std::pow(10.0, t.peakDb / 20.0) <= kCeiling + 1e-6);
        CHECK(std::fabs(t.dcLeft) < kDcLimit && std::fabs(t.dcRight) < kDcLimit);
        CHECK(t.lufs > -40.0);  // not silent

        // Mono compatibility below 150 Hz: a chord of low notes, both channels low-passed. The mono sum may lose at most 1 dB
        // against the average power of the two channels (PLAN: "Kompatibilitaetstest").
        const Audio low = renderNotes(fp.def, notesOf("0 C1 100 1.5; 0 G1 100 1.5; 0 C2 100 1.5; 0 E2 100 1.5"), o);
        const auto l = lowpass150(low.l, low.sampleRate), r = lowpass150(low.r, low.sampleRate);
        double el = 0, er = 0, em = 0, elr = 0;
        for (size_t i = 4800; i < l.size(); ++i) el += l[i] * l[i], er += r[i] * r[i], em += 0.25 * (l[i] + r[i]) * (l[i] + r[i]), elr += l[i] * r[i];
        const double lossDb = 10.0 * std::log10(std::max(1e-30, em / ((el + er) / 2)));
        const double corr = elr / std::sqrt(std::max(1e-30, el * er));
        std::printf("  mono below 150 Hz: sum %.2f dB vs channel power, correlation %.3f\n", lossDb, corr);
        CHECK(el + er > 1e-9 && lossDb > -1.0);

        // Retrigger and note-off clicks (same detector as above). Known: unison with stereo width steals with a step (docs).
        for (const Scenario& sc : scs) {
            double step = 0, allowed = 0;
            const double ratio = clickRatio(fp.def, sc, &step, &allowed, fp.opt);
            // Known: (pad) the unison crossover tail, see docs; (init) the 2 ms linear fade of a loud, sustained low sine ends in a
            // slope kink of -46 dBFS (second difference), no jump. Both are bounded "not worse than today", scaled by the master gain
            // (incl. patch gain) relative to the default -6.02 dB (the earlier measurements ran at the default).
            const bool stealCase = std::string(sc.name) == "voice steal";
            const double limit = fp.id == "pad" ? 0.03 : 0.005;
            const bool known = stealCase && (fp.id == "pad" || fp.id == "init");
            const double scale = std::pow(10.0, (static_cast<double>(fp.opt.masterGainDb) + fp.opt.patchGainDb + 6.0206) / 20.0);
            std::printf("  %-15s step %.5f  allowed %.5f  ratio %.2f%s\n", sc.name, step, allowed, ratio,
                        known && ratio > 1.0 ? (fp.id == "pad" ? "  KNOWN ISSUE (unison crossover tail)" : "  KNOWN (fade kink)") : "");
            CHECK(known ? step / scale < limit : ratio <= 1.0);
        }

        // Note range C-1 (0) to C8 (108), velocity 1 and 127: finite and under the ceiling.
        double worst = -200;
        long long bad = 0;
        for (int note = 0; note <= 108; note += 12)
            for (double vel : {1.0, 127.0}) {
                Options on = fp.opt;
                on.tailSeconds = 0.2;
                const Report rr = measure(renderNotes(fp.def, {Note{0.0, 0.4, note, vel}}, on));
                bad += rr.nanCount + rr.infCount + (std::pow(10.0, rr.peakDb / 20.0) > kCeiling + 1e-6 ? 1 : 0);
                worst = std::max(worst, rr.peakDb);
            }
        std::printf("  range C-1..C8: worst peak %.2f dBFS, bad renders %lld\n", worst, bad);
        CHECK(bad == 0);

        // 44.1 and 96 kHz sound the same as 48 kHz (loudness and spectral centroid, same limits as above).
        const Audio base = renderNotes(fp.def, notesOf("ref"), fp.opt);
        const Report br = measure(base);
        const double bc = centroid(base);
        for (double sr : {44100.0, 96000.0}) {
            Options os = fp.opt;
            os.sampleRate = sr;
            const Audio a = renderNotes(fp.def, notesOf("ref"), os);
            const Report rr = measure(a);
            const double c = centroid(a);
            std::printf("  %6.0f Hz: LUFS %+.2f dB, centroid %+.1f %%\n", sr, rr.lufs - br.lufs, 100.0 * (c / bc - 1.0));
            CHECK(rr.nanCount == 0 && std::fabs(rr.lufs - br.lufs) < kLevelTolDb && std::fabs(c / bc - 1.0) < kCentroidTol);
        }
    }
}
#endif

// ---------------------------------------------------------------- reference renders

#ifdef SQN_RENDERS_DIR
void checkReference(const std::string& name, const sqn::PatchDef& def, const Options& o) {
    {
        const Report r = measure(renderNotes(def, notesOf("ref"), o));
        const std::string path = std::string(SQN_RENDERS_DIR) + "/" + name + ".json";
        std::ifstream f(path);
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string stored = ss.str();
        CHECK(!stored.empty());
        std::string hash;
        char now[32];
        std::snprintf(now, sizeof now, "%016llx", static_cast<unsigned long long>(r.hash));
        const bool ok = jsonValue(stored, "hash", hash) && hash == now;
        std::printf("  %-5s hash %s, stored %s%s\n", name.c_str(), now, hash.c_str(), ok ? "" : "  MISMATCH (re-approve on purpose: target approve_renders)");
        CHECK(ok);
        // The numbers in the file (dB values) must still match: they are what the protocol quotes. Tolerance 0.02 dB because
        // the analysis (not the sound) uses double precision library math (log10, sin) that may differ in the last digits.
        const struct { const char* key; double value; } nums[] = {{"peak_dbfs", r.peakDb}, {"true_peak_dbfs", r.truePeakDb}, {"lufs_integrated", r.lufs}};
        for (const auto& n : nums) {
            std::string s;
            CHECK(jsonValue(stored, n.key, s) && std::fabs(std::atof(s.c_str()) - n.value) < 0.02);
        }
    }
}

void testReferences() {
    std::printf("reference renders (%s):\n", SQN_RENDERS_DIR);
    for (const auto& def : sqn::referencePatches()) checkReference(def.name, def, refOptions());
#ifdef SQN_PRESETS_DIR
    for (const Factory& f : loadFactory()) checkReference("factory-" + f.id, f.def, f.opt);
    // The DAW programs 1 to 4 are older than the bank: a project that stored the number still gets the same sound.
    const char* const first[] = {"kick", "bass", "arp", "pad"};
    for (int program = 1; program <= 4; ++program) {
        const sqn::PresetEntry* e = sqn::programPreset(program);
        CHECK(e != nullptr);
        if (e == nullptr) continue;
        Options o = refOptions();
        o.masterGainDb = static_cast<float>(e->doc.setting(sqn::Setting::MasterGainDb));
        o.patchGainDb = static_cast<float>(e->doc.setting(sqn::Setting::PatchGainDb));
        o.limiter = e->doc.setting(sqn::Setting::Limiter) >= 0.5;
        for (size_t i = 0; i < o.macros.size(); ++i) o.macros[i] = e->doc.macros[i].value;
        checkReference(std::string("factory-") + first[program - 1], sqn::toPatchDef(e->doc), o);
    }
#endif
}


// Hand test P1 8.1-8.4, 8.7: the factory Arp, hold a note: "Muster in C-Moll; wechselt hörbar mit Skala und Grundton; Akkord: jede Note
// spielt dasselbe Muster, Tonhöhen verschoben". The pattern is 7 of 16 steps (Euclid gate), the Note-Index steps up and down the scale in
// degrees 0 2 4 6 7 6 4 2, one 16th (125 ms at 120 bpm) per step. Every sounding step is measured for its pitch (harmonic sum of the
// spectrum) and has to be the note the scale table says; for a chord every note does it on its own, and the chord is the sum.
int steadyStep(int i) {  // the Note-Index degree of 16th step i, as in presets/factory/arp.sqnpatch
    const int d = 2 * (4 - std::abs(i % 8 - 4));
    return d > 7 ? 7 : d;
}
bool gateOn(int i) { return ((i % 16 + 1) * 7) / 16 - ((i % 16) * 7) / 16 == 1; }

// Pitch of x[from, from + n) in semitones (MIDI, whole), the best of 36..84 by the sum of the spectrum at 1..4 times the pitch.
int pitchOf(const std::vector<float>& x, size_t from, size_t n, double sr) {
    size_t len = 1;
    while (len < n * 4) len <<= 1;
    std::vector<std::complex<double>> c(len);
    for (size_t i = 0; i < n; ++i) c[i] = x[from + i] * (0.5 - 0.5 * std::cos(2 * kPi * static_cast<double>(i) / static_cast<double>(n)));
    alias::fft(c);
    auto mag = [&](double hz) {
        const double bin = hz * static_cast<double>(len) / sr;
        const size_t b = static_cast<size_t>(bin + 0.5);
        double m = 0;
        for (size_t k = b > 1 ? b - 1 : 0; k <= b + 1 && k < len / 2; ++k) m = std::max(m, std::abs(c[k]));
        return m;
    };
    int best = 0;
    double bestScore = -1;
    for (int note = 36; note <= 84; ++note) {
        const double f = 440.0 * std::pow(2.0, (note - 69) / 12.0);
        double score = 0;
        for (int h = 1; h <= 4; ++h) score += mag(f * h);
        if (score > bestScore) bestScore = score, best = note;
    }
    return best;
}

void testArpPattern() {
    sqn::PatchDef def;
    Options o = refOptions();
    const std::string err = loadPatchFile(std::string(SQN_PRESETS_DIR) + "/arp.sqnpatch", def, nullptr, &o);
    CHECK(err.empty());
    if (!err.empty()) return;
    const int steps = 16;  // one bar
    struct Case {
        const char* name;
        int scale, root;
    };
    // the preset's own scale (C natural minor), then major, major from D, minor pentatonic
    const Case cases[] = {{"C minor (preset)", def.scale, def.scaleRoot}, {"C major", 1, 0}, {"D major", 1, 2}, {"C pentatonic minor", 7, 0}};
    std::vector<std::vector<int>> sequence;  // per case: the pitch of every step, -1 = silent step
    for (const Case& cs : cases) {
        def.scale = cs.scale;
        def.scaleRoot = cs.root;
        std::vector<int> seq;
        for (const int note : {48, 51, 55}) {  // C3, Eb3, G3, each on its own (they are the notes of the chord)
            Options oo = o;
            oo.tailSeconds = 0.2;
            const Audio a = renderNotes(def, notesOf(note == 48 ? "0 C3 100 4" : note == 51 ? "0 Ds3 100 4" : "0 G3 100 4"), oo);
            int wrong = 0, played = 0, silentWrong = 0;
            for (int i = 0; i < steps; ++i) {
                const size_t start = static_cast<size_t>(std::llround((i * 0.125 + 0.02) * a.sampleRate)), len = static_cast<size_t>(0.06 * a.sampleRate);
                double rmsStep = 0;
                for (size_t k = 0; k < len; ++k) rmsStep += static_cast<double>(a.l[start + k]) * a.l[start + k];
                rmsStep = std::sqrt(rmsStep / static_cast<double>(len));
                const bool sounding = rmsStep > 1e-3;
                if (gateOn(i) != sounding) ++silentWrong;
                if (!sounding) continue;
                ++played;
                const int want = note + sqn::scale::stepOffset(cs.scale, cs.root, note, steadyStep(i));
                const int got = pitchOf(a.l, start, len, a.sampleRate);
                if (got != want) ++wrong;
                seq.push_back(got);
            }
            std::printf("  arp %-20s note %d: %d of 16 steps sound, %d with the wrong pitch, %d with the wrong gate\n", cs.name, note, played, wrong, silentWrong);
            CHECK(played == 7 && wrong == 0 && silentWrong == 0);
        }
        sequence.push_back(seq);
    }
    // The scale and the root change what is played, for the same held note (C minor, C major, D major, pentatonic: four different patterns).
    for (size_t a = 0; a < sequence.size(); ++a)
        for (size_t b = a + 1; b < sequence.size(); ++b) {
            if (sequence[a] == sequence[b]) std::printf("  arp: %s and %s play the same pitches\n", cases[a].name, cases[b].name);
            CHECK(sequence[a] != sequence[b]);
        }
    // "Muster in C-Moll": every pitch of the preset's own pattern is a note of C natural minor (C D Eb F G Ab Bb).
    CHECK(sequence[0].size() == 21);
    for (int p : sequence[0]) CHECK(p % 12 == 0 || p % 12 == 2 || p % 12 == 3 || p % 12 == 5 || p % 12 == 7 || p % 12 == 8 || p % 12 == 10);
    // A chord: C3 Eb3 G3 held together is the sum of the three single notes (each voice plays its own pattern, at the same time; quiet
    // enough that the limiter does not bend the sum).
    {
        def.scale = cases[0].scale;
        def.scaleRoot = cases[0].root;
        Options oo = o;
        oo.tailSeconds = 0.2;
        oo.masterGainDb = -30.0f;  // quiet: the output stage's limiter and soft knee stay out of the sum
        oo.patchGainDb = 0.0f;
        const Audio chord = renderNotes(def, notesOf("0 C3 100 4; 0 Ds3 100 4; 0 G3 100 4"), oo);
        const Audio n1 = renderNotes(def, notesOf("0 C3 100 4"), oo), n2 = renderNotes(def, notesOf("0 Ds3 100 4"), oo), n3 = renderNotes(def, notesOf("0 G3 100 4"), oo);
        double worst = 0, peak = 0;
        for (size_t i = 0; i < chord.l.size(); ++i) {
            worst = std::max(worst, std::fabs(static_cast<double>(chord.l[i]) - (static_cast<double>(n1.l[i]) + n2.l[i] + n3.l[i])));
            peak = std::max(peak, static_cast<double>(std::fabs(chord.l[i])));
        }
        std::printf("  arp chord against the sum of its notes: largest difference %.2e (peak %.3f)\n", worst, peak);
        CHECK(peak > 0.01 && worst < 1e-5 * peak + 1e-7);
    }
}

#endif

}  // namespace

int main() {
    testToolPieces();
    testLevelDc();
    testClicks();
#ifdef SQN_PRESETS_DIR
    testFactoryPresets();
    SQN_COVERS ("P1-8.1–8.4, 8.7");
    testArpPattern();
    SQN_COVERS_END ();
#endif
    testSampleRates();
    testBlocks();
    testAliasing();
#ifdef SQN_RENDERS_DIR
    testReferences();
#endif
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures ? 1 : 0;
}
