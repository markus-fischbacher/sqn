// Offline rendering and measuring, shared by the command line tool `sqn_render` and the measurement tests.
// JUCE-free, uses the same engine sources as the plugin. Header only.
//
// Note script (text): one note per line, `time note velocity length`, separated by blanks, `;` also ends a line,
// `#` starts a comment. time and length in seconds, note as MIDI number or name (C3 = 48, middle C is C4 = 60,
// `#` is written `s`: Cs3), velocity 1..127 (decimals allowed). Built-in script "ref" is the fixed sequence of the benchmark hashes.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "sqn/blocks.h"
#include "sqn/document.h"
#include "sqn/engine.h"
#include "sqn/exec.h"
#include "sqn/patch_file.h"

namespace render {

constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- note script

struct Note {
    double time = 0, length = 1;
    int note = 60;
    double velocity = 100;  // 1..127 (decimals allowed)
};

inline bool parseNoteName(const std::string& s, int& out) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end != s.c_str() && *end == 0) return out = static_cast<int>(v), v >= 0 && v <= 127;
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7};  // A B C D E F G
    if (s.size() < 2 || s[0] < 'A' || s[0] > 'G') return false;
    size_t i = 1;
    int semis = base[s[0] - 'A'];
    if (s[i] == 's') ++semis, ++i;
    else if (s[i] == 'b') --semis, ++i;
    if (i >= s.size()) return false;
    const int oct = std::atoi(s.c_str() + i);
    out = (oct + 1) * 12 + semis;
    return out >= 0 && out <= 127;
}

// The fixed sequence of the benchmark hashes (core README): 2 s at 48 kHz, blocks of 128.
inline const char* refScript() { return "0 C2 114.3 1.0666666667; 0.1333333333 G2 76.2 1.2"; }

// Returns false and sets `error` on a bad line. A name "ref" selects the built-in script.
inline bool parseScript(const std::string& textIn, std::vector<Note>& notes, std::string& error) {
    const std::string text = textIn == "ref" ? refScript() : textIn;
    std::string norm = text;
    std::replace(norm.begin(), norm.end(), ';', '\n');
    std::istringstream in(norm);
    std::string line;
    int lineNo = 0;
    notes.clear();
    while (std::getline(in, line)) {
        ++lineNo;
        line = line.substr(0, line.find('#'));
        std::istringstream ls(line);
        std::string t, n, v, l, extra;
        if (!(ls >> t)) continue;
        if (!(ls >> n >> v >> l) || (ls >> extra)) return error = "line " + std::to_string(lineNo) + ": expected: time note velocity length", false;
        Note x;
        x.time = std::atof(t.c_str());
        x.length = std::atof(l.c_str());
        x.velocity = std::atof(v.c_str());
        if (!parseNoteName(n, x.note)) return error = "line " + std::to_string(lineNo) + ": bad note '" + n + "'", false;
        if (!(x.time >= 0) || !(x.length > 0) || !(x.velocity >= 1 && x.velocity <= 127))
            return error = "line " + std::to_string(lineNo) + ": time >= 0, length > 0, velocity 1..127", false;
        notes.push_back(x);
    }
    if (notes.empty()) return error = "empty note script", false;
    return true;
}

// ---------------------------------------------------------------- rendering

struct Options {
    double sampleRate = 48000.0;
    int blockSize = 128;          // fixed block size, used if randomSeed == 0
    uint32_t randomSeed = 0;      // != 0: block sizes random in 1..maxRandomBlock (events then fall at any offset)
    int maxRandomBlock = 1024;
    double tailSeconds = 1.0;     // rendered after the last note-off
    sqn::MathKind math = sqn::MathKind::Sqn;
    sqn::EvalMode eval = sqn::EvalMode::Block;
    int polyphony = 0;            // 0 = engine default
    sqn::VoiceMode mode = sqn::VoiceMode::Poly;
    float masterGainDb = std::numeric_limits<float>::quiet_NaN();  // NaN = engine default; presets set it (loadPatchFile)
    float patchGainDb = 0.0f;  // preset level normalization (setting patch_gain_db)
    std::array<float, sqn::kNumMacros> macros{};  // positions of the macros; a bound knob reads them, not its own value
};

// Options of the reference renders (core/tests/renders): the benchmark setup, 2 s at 48 kHz in blocks of 128, so the
// hash equals the benchmark's hash.
inline Options refOptions() {
    Options o;
    o.tailSeconds = 0.6666666667;
    return o;
}

// The reference render of a block (SPEC-bausteine section 10): its preview patch with the knobs at their defaults, one
// note, 2 s at 48 kHz (1.5 s held, 0.5 s release).
inline const char* kBlockScriptName = "preview";
inline Note blockNote(const sqn::BlockDef& b) { return {0.0, 1.5, b.previewNote, 100.0}; }
inline Options blockOptions() {
    Options o;
    o.tailSeconds = 0.5;
    return o;
}

struct Audio {
    std::vector<float> l, r;
    double sampleRate = 48000.0;
};

// An event at an absolute sample position.
struct TimedEvent {
    long long pos;
    sqn::MidiEvent e;
};

inline std::vector<TimedEvent> toEvents(const std::vector<Note>& notes, double sr, long long* totalFrames, double tail) {
    std::vector<TimedEvent> ev;
    long long end = 0;
    for (const Note& n : notes) {
        const long long on = std::llround(n.time * sr), off = std::llround((n.time + n.length) * sr);
        sqn::MidiEvent a;
        a.type = sqn::MidiEvent::Type::NoteOn;
        a.note = n.note;
        a.value = static_cast<float>(n.velocity / 127.0);
        ev.push_back({on, a});
        sqn::MidiEvent b;
        b.type = sqn::MidiEvent::Type::NoteOff;
        b.note = n.note;
        ev.push_back({std::max(off, on + 1), b});
        end = std::max(end, off);
    }
    std::stable_sort(ev.begin(), ev.end(), [](const TimedEvent& x, const TimedEvent& y) { return x.pos < y.pos; });
    *totalFrames = end + std::llround(tail * sr);
    return ev;
}

// Renders a patch through the same `Synth::process` call the plugin uses. `configure` may set more synth options
// (unison, tuning, ...) after prepare(), before the first note.
template <class Configure>
Audio renderEvents(const sqn::PatchDef& def, const std::vector<TimedEvent>& ev, long long frames, const Options& o,
                   Configure configure) {
    sqn::Synth synth;
    synth.prepare(o.sampleRate);
    synth.setMath(o.math);
    synth.setEvalMode(o.eval);
    synth.setVoiceMode(o.mode);
    if (o.polyphony > 0) synth.setPolyphony(o.polyphony);
    if (std::isfinite(o.masterGainDb)) synth.setMasterGainDb(o.masterGainDb);
    synth.setPatchGainDb(o.patchGainDb);
    for (int i = 0; i < sqn::kNumMacros; ++i) synth.setMacro(i, o.macros[static_cast<size_t>(i)]);
    configure(synth);
    synth.setPatch(sqn::compilePatch(def).patch);

    Audio a;
    a.sampleRate = o.sampleRate;
    a.l.resize(static_cast<size_t>(frames));
    a.r.resize(static_cast<size_t>(frames));
    std::mt19937 rng(o.randomSeed);
    size_t next = 0;
    std::vector<sqn::MidiEvent> blockEv;
    for (long long pos = 0; pos < frames;) {
        int n = o.blockSize;
        if (o.randomSeed != 0) n = 1 + static_cast<int>(rng() % static_cast<uint32_t>(o.maxRandomBlock));
        n = static_cast<int>(std::min<long long>(n, frames - pos));
        blockEv.clear();
        while (next < ev.size() && ev[next].pos < pos + n) {
            sqn::MidiEvent e = ev[next].e;
            e.offset = static_cast<int>(std::max(0ll, ev[next].pos - pos));
            blockEv.push_back(e);
            ++next;
        }
        synth.process(a.l.data() + pos, a.r.data() + pos, n, nullptr, blockEv.data(), static_cast<int>(blockEv.size()));
        pos += n;
    }
    return a;
}

inline Audio renderNotes(const sqn::PatchDef& def, const std::vector<Note>& notes, const Options& o) {
    long long frames = 0;
    const auto ev = toEvents(notes, o.sampleRate, &frames, o.tailSeconds);
    return renderEvents(def, ev, frames, o, [](sqn::Synth&) {});
}

// ---------------------------------------------------------------- measuring

inline uint64_t fnv1a(const Audio& a) {  // same hash as `sqn_bench` (interleaved L R, float bits, FNV-1a 64)
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < a.l.size(); ++i) {
        uint32_t bits[2];
        std::memcpy(&bits[0], &a.l[i], 4);
        std::memcpy(&bits[1], &a.r[i], 4);
        for (uint32_t w : bits)
            for (int k = 0; k < 4; ++k) {
                h ^= (w >> (8 * k)) & 0xffu;
                h *= 1099511628211ull;
            }
    }
    return h;
}

inline double toDb(double x) { return x > 0 ? 20.0 * std::log10(x) : -std::numeric_limits<double>::infinity(); }

// Largest |sample| of 4x oversampled signal (a 48-tap windowed sinc per phase, Blackman window). Same idea as
// ITU-R BS.1770-4 Annex 2 (true peak: oversample 4x, take the peak); the standard's own 48-tap filter is not copied,
// the estimate is within a few hundredths of a dB for music-like signals.
inline double truePeak(const std::vector<float>& x) {
    constexpr int kHalf = 24;
    double w[3][2 * kHalf];
    for (int p = 1; p <= 3; ++p)
        for (int m = -kHalf + 1; m <= kHalf; ++m) {
            const double u = m - p / 4.0;  // distance of the new sample from input sample n+m
            const double s = std::sin(kPi * u) / (kPi * u);
            const double win = 0.42 + 0.5 * std::cos(kPi * u / kHalf) + 0.08 * std::cos(2 * kPi * u / kHalf);
            w[p - 1][m + kHalf - 1] = s * win;
        }
    const long long n = static_cast<long long>(x.size());
    double peak = 0;
    for (long long i = 0; i < n; ++i) {
        peak = std::max(peak, static_cast<double>(std::fabs(x[static_cast<size_t>(i)])));
        for (int p = 0; p < 3; ++p) {
            double acc = 0;
            for (int m = -kHalf + 1; m <= kHalf; ++m) {
                const long long j = i + m;
                if (j >= 0 && j < n) acc += x[static_cast<size_t>(j)] * w[p][m + kHalf - 1];
            }
            peak = std::max(peak, std::fabs(acc));
        }
    }
    return peak;
}

struct Biquad {
    double b0, b1, b2, a1, a2;
};

// K-weighting of ITU-R BS.1770-4 (Annex 1, figures 3 and 4): stage 1 high shelf (+4 dB above ~1.7 kHz, head model),
// stage 2 high-pass "RLB" at 38 Hz. The standard prints coefficients for 48 kHz only; these formulas give the same values
// at 48 kHz and are the usual way to derive them for other rates (as in libebur128).
inline void kWeighting(double fs, Biquad& shelf, Biquad& rlb) {
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan(kPi * f0 / fs), Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelf = {(Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0};
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan(kPi * f0 / fs);
        const double a0 = 1.0 + K / Q + K * K;
        rlb = {1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0};
    }
}

inline void runBiquad(const Biquad& c, std::vector<double>& x) {  // transposed direct form II
    double z1 = 0, z2 = 0;
    for (double& v : x) {
        const double y = c.b0 * v + z1;
        z1 = c.b1 * v - c.a1 * y + z2;
        z2 = c.b2 * v - c.a2 * y;
        v = y;
    }
}

// Integrated loudness in LUFS, ITU-R BS.1770-4 section 2 (algorithm) with the gating of BS.1770-4 Annex 1:
// K-weighting, mean square per 400 ms block with 75 % overlap, channel gains 1 (stereo L, R), absolute gate -70 LUFS,
// relative gate 10 LU below the mean of the blocks above the absolute gate. Returns -inf if nothing passes
// (signal shorter than 400 ms, or silent).
inline double integratedLufs(const Audio& a) {
    const size_t n = a.l.size();
    const size_t blockLen = static_cast<size_t>(std::llround(0.4 * a.sampleRate)), step = static_cast<size_t>(std::llround(0.1 * a.sampleRate));
    if (n < blockLen) return -std::numeric_limits<double>::infinity();
    Biquad shelf, rlb;
    kWeighting(a.sampleRate, shelf, rlb);
    std::vector<std::vector<double>> sq(2);
    for (int c = 0; c < 2; ++c) {
        const auto& src = c == 0 ? a.l : a.r;
        std::vector<double> y(src.begin(), src.end());
        runBiquad(shelf, y);
        runBiquad(rlb, y);
        std::vector<double> cum(n + 1, 0.0);
        for (size_t i = 0; i < n; ++i) cum[i + 1] = cum[i] + y[i] * y[i];
        sq[static_cast<size_t>(c)] = std::move(cum);
    }
    std::vector<double> z;  // mean square sum over channels per block
    for (size_t s = 0; s + blockLen <= n; s += step)
        z.push_back((sq[0][s + blockLen] - sq[0][s] + sq[1][s + blockLen] - sq[1][s]) / static_cast<double>(blockLen));
    auto lufs = [](double m) { return -0.691 + 10.0 * std::log10(m); };
    double sum = 0;
    size_t cnt = 0;
    for (double v : z)
        if (v > 0 && lufs(v) > -70.0) sum += v, ++cnt;
    if (!cnt) return -std::numeric_limits<double>::infinity();
    const double gate = lufs(sum / static_cast<double>(cnt)) - 10.0;
    sum = 0, cnt = 0;
    for (double v : z)
        if (v > 0 && lufs(v) > gate) sum += v, ++cnt;
    return cnt ? lufs(sum / static_cast<double>(cnt)) : -std::numeric_limits<double>::infinity();
}

struct Report {
    double peakDb = 0, truePeakDb = 0, lufs = 0, dcLeft = 0, dcRight = 0, rms = 0;
    long long frames = 0, nanCount = 0, infCount = 0;
    uint64_t hash = 0;
};

inline Report measure(const Audio& a) {
    Report r;
    r.frames = static_cast<long long>(a.l.size());
    double peak = 0, sl = 0, sr = 0, sq = 0;
    for (size_t i = 0; i < a.l.size(); ++i)
        for (int c = 0; c < 2; ++c) {
            const float v = c == 0 ? a.l[i] : a.r[i];
            if (std::isnan(v)) ++r.nanCount;
            else if (std::isinf(v)) ++r.infCount;
            else {
                peak = std::max(peak, static_cast<double>(std::fabs(v)));
                (c == 0 ? sl : sr) += v;
                sq += static_cast<double>(v) * v;
            }
        }
    const double n = std::max<double>(1.0, static_cast<double>(r.frames));
    r.dcLeft = sl / n, r.dcRight = sr / n;
    r.rms = std::sqrt(sq / (2 * n));
    r.peakDb = toDb(peak);
    r.truePeakDb = toDb(std::max(truePeak(a.l), truePeak(a.r)));
    r.lufs = integratedLufs(a);
    r.hash = fnv1a(a);
    return r;
}

inline std::string num(double v) {  // JSON has no -inf: null
    if (!std::isfinite(v)) return "null";
    char b[40];
    std::snprintf(b, sizeof b, "%.4f", v);
    return b;
}

// JSON report; keys are fixed (the reference files in core/tests/renders/ use them, see `jsonNumber`).
inline std::string toJson(const Report& r, const std::string& patch, const std::string& script, const Options& o) {
    char hash[32];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(r.hash));
    std::ostringstream s;
    s << "{\n  \"patch\": \"" << patch << "\",\n  \"script\": \"" << script << "\",\n"
      << "  \"sample_rate\": " << o.sampleRate << ",\n"
      << "  \"block_size\": " << (o.randomSeed ? 0 : o.blockSize) << ",\n  \"frames\": " << r.frames << ",\n"
      << "  \"peak_dbfs\": " << num(r.peakDb) << ",\n  \"true_peak_dbfs\": " << num(r.truePeakDb) << ",\n"
      << "  \"lufs_integrated\": " << num(r.lufs) << ",\n  \"rms_dbfs\": " << num(toDb(r.rms)) << ",\n"
      << "  \"dc_left\": " << num(r.dcLeft * 1e6) << ",\n  \"dc_right\": " << num(r.dcRight * 1e6) << ",\n"
      << "  \"dc_unit\": \"1e-6 of full scale\",\n"
      << "  \"nan_count\": " << r.nanCount << ",\n  \"inf_count\": " << r.infCount << ",\n"
      << "  \"hash\": \"" << hash << "\"\n}\n";
    return s.str();
}

// Reads `"key": number` or `"key": "string"` out of a report written by toJson (a flat file, no nesting).
inline bool jsonValue(const std::string& text, const std::string& key, std::string& out) {
    const size_t k = text.find("\"" + key + "\":");
    if (k == std::string::npos) return false;
    size_t i = k + key.size() + 3;
    while (i < text.size() && text[i] == ' ') ++i;
    const bool quoted = i < text.size() && text[i] == '"';
    if (quoted) ++i;
    size_t e = i;
    while (e < text.size() && text[e] != (quoted ? '"' : ',') && text[e] != '\n') ++e;
    out = text.substr(i, e - i);
    return true;
}

// ---------------------------------------------------------------- patch files

// Reads a .sqnpatch. Fills the engine description and the document; `o` (if given) gets the file's master and patch gain and
// macro positions, so the
// render sounds like the plugin. Returns an error text, empty if ok.
inline std::string loadPatchFile(const std::string& path, sqn::PatchDef& def, sqn::Document* docOut = nullptr, Options* o = nullptr) {
    std::ifstream pf(path, std::ios::binary);
    std::ostringstream bytes;
    bytes << pf.rdbuf();
    if (!pf) return "cannot read " + path;
    const sqn::ParseResult pr = sqn::parsePatch(bytes.str());
    if (!pr.ok) return path + ": " + (pr.errors.empty() ? "invalid patch" : pr.errors[0].code);
    def = sqn::toPatchDef(pr.doc);
    if (o) {
        o->masterGainDb = static_cast<float>(pr.doc.setting(sqn::Setting::MasterGainDb));
        o->patchGainDb = static_cast<float>(pr.doc.setting(sqn::Setting::PatchGainDb));
        for (size_t i = 0; i < o->macros.size(); ++i) o->macros[i] = pr.doc.macros[i].value;
    }
    if (docOut) *docOut = pr.doc;
    return "";
}

// ---------------------------------------------------------------- WAV (32-bit float, stereo)

inline bool writeWav(const std::string& path, const Audio& a) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) std::fputc(static_cast<int>((v >> (8 * i)) & 0xff), f); };
    auto u16 = [&](uint16_t v) { for (int i = 0; i < 2; ++i) std::fputc(static_cast<int>((v >> (8 * i)) & 0xff), f); };
    const uint32_t frames = static_cast<uint32_t>(a.l.size()), dataBytes = frames * 8;
    std::fwrite("RIFF", 1, 4, f);
    u32(4 + 8 + 18 + 8 + 4 + 8 + dataBytes);
    std::fwrite("WAVEfmt ", 1, 8, f);
    u32(18);
    u16(3);  // WAVE_FORMAT_IEEE_FLOAT
    u16(2);
    u32(static_cast<uint32_t>(a.sampleRate));
    u32(static_cast<uint32_t>(a.sampleRate) * 8);
    u16(8);
    u16(32);
    u16(0);  // cbSize
    std::fwrite("fact", 1, 4, f);
    u32(4);
    u32(frames);
    std::fwrite("data", 1, 4, f);
    u32(dataBytes);
    for (size_t i = 0; i < a.l.size(); ++i) {
        uint32_t b[2];
        std::memcpy(&b[0], &a.l[i], 4);
        std::memcpy(&b[1], &a.r[i], 4);
        u32(b[0]);
        u32(b[1]);
    }
    return std::fclose(f) == 0;
}

// 24-bit PCM stereo (for listening files). The caller keeps the signal below full scale; values are rounded, not dithered.
inline bool writeWav24(const std::string& path, const Audio& a) {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) std::fputc(static_cast<int>((v >> (8 * i)) & 0xff), f); };
    auto u16 = [&](uint16_t v) { for (int i = 0; i < 2; ++i) std::fputc(static_cast<int>((v >> (8 * i)) & 0xff), f); };
    const uint32_t frames = static_cast<uint32_t>(a.l.size()), dataBytes = frames * 6;
    std::fwrite("RIFF", 1, 4, f);
    u32(4 + 8 + 16 + 8 + dataBytes);
    std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16);
    u16(1);  // PCM
    u16(2);
    u32(static_cast<uint32_t>(a.sampleRate));
    u32(static_cast<uint32_t>(a.sampleRate) * 6);
    u16(6);
    u16(24);
    std::fwrite("data", 1, 4, f);
    u32(dataBytes);
    for (size_t i = 0; i < a.l.size(); ++i)
        for (const float v : {a.l[i], a.r[i]}) {
            const int32_t q = static_cast<int32_t>(std::lround(std::clamp(static_cast<double>(v), -1.0, 1.0) * 8388607.0));
            for (int k = 0; k < 3; ++k) std::fputc((q >> (8 * k)) & 0xff, f);
        }
    return std::fclose(f) == 0;
}

}  // namespace render
