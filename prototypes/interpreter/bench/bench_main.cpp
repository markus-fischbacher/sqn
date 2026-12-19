// SQN interpreter benchmark: how many voices fit into how much CPU?
//
// For every reference patch, evaluation mode (per-sample or block) and math
// library (std or own), the benchmark holds N voices and renders blocks of
// 128 samples at 48 kHz. It reports the time per block as a percentage of
// the real-time budget of one core (128 / 48000 s = 2.67 ms).
//   100 % = one core is completely busy with this synth alone.
//
// Run it on the real target machines (M3 Pro, Windows notebook) with the
// power supply connected and other programs closed.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#if defined(__APPLE__)
#include <sys/sysctl.h>
#elif defined(_WIN32)
#include <intrin.h>
#endif

#include "alias_measure.h"
#include "sqn/engine.h"
#include "sqn/patches.h"

#ifndef SQN_COMPILER_ID
#define SQN_COMPILER_ID "unknown"
#endif
#ifndef SQN_BUILD_FLAGS
#define SQN_BUILD_FLAGS ""
#endif

namespace {

struct Options {
    std::vector<std::string> patches = {"kick", "bass", "pad"};
    std::vector<int> voices = {1, 4, 8, 16, 32, 64};
    std::vector<sqn::EvalMode> modes = {sqn::EvalMode::PerSample, sqn::EvalMode::Block};
    std::vector<sqn::MathKind> maths = {sqn::MathKind::Std, sqn::MathKind::Sqn};
    std::vector<int> os = {0};  // oversampling of every Shaper slot: 0 = as in the patch, else 1, 2, 4, 8
    int adaa = -1;              // -1 = as in the patch, 0 = off, 1 = on
    bool alias = false;
    int blocks = 2000;
    int warmup = 200;
    int blockSize = 128;
    double sampleRate = 48000.0;
    double budget = 25.0;
    std::string csv;
};

struct Result {
    std::string patch;
    sqn::EvalMode mode;
    sqn::MathKind math;
    int os = 0;
    int voices = 0;
    int active = 0;
    double meanUs = 0, medianUs = 0, p99Us = 0, maxUs = 0;
    double load = 0;  // percent of one core
    double checksum = 0;
};

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, ','))
        if (!item.empty()) out.push_back(item);
    return out;
}

void usage() {
    std::puts(
        "usage: sqn_bench [options]\n"
        "  --patch kick,bass,pad     patches to measure (default: all)\n"
        "  --voices 1,4,8,16,32,64   voice counts (unison voices count)\n"
        "  --mode block,per-sample   evaluation modes (default: both)\n"
        "  --math sqn,std            math libraries (default: both)\n"
        "  --os 0,1,2,4,8            oversampling of every Shaper slot (0 = as in the patch)\n"
        "  --adaa 0|1                ADAA in every Shaper slot (default: as in the patch)\n"
        "  --alias                   aliasing table (5 kHz and 1 kHz sine through tanh, k = 27) instead of CPU\n"
        "  --blocks N                measured blocks per run (default 2000)\n"
        "  --block-size N            samples per block, 1..2048 (default 128)\n"
        "  --sr HZ                   sample rate (default 48000)\n"
        "  --budget PERCENT          CPU budget for the voice estimate (default 25)\n"
        "  --csv FILE                also write all results as CSV\n"
        "  --quick                   fewer blocks and voice counts, for a first look");
}

bool parseArgs(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--patch") o.patches = split(value());
        else if (a == "--voices") {
            o.voices.clear();
            for (auto& v : split(value())) o.voices.push_back(std::clamp(std::atoi(v.c_str()), 1, sqn::kMaxPolyphony));
        } else if (a == "--mode") {
            o.modes.clear();
            for (auto& m : split(value())) {
                if (m == "block") o.modes.push_back(sqn::EvalMode::Block);
                else if (m == "per-sample") o.modes.push_back(sqn::EvalMode::PerSample);
                else { std::fprintf(stderr, "unknown mode %s\n", m.c_str()); return false; }
            }
        } else if (a == "--math") {
            o.maths.clear();
            for (auto& m : split(value())) {
                if (m == "sqn") o.maths.push_back(sqn::MathKind::Sqn);
                else if (m == "std") o.maths.push_back(sqn::MathKind::Std);
                else { std::fprintf(stderr, "unknown math %s\n", m.c_str()); return false; }
            }
        } else if (a == "--os") {
            o.os.clear();
            for (auto& v : split(value())) o.os.push_back(std::atoi(v.c_str()));
        } else if (a == "--adaa") o.adaa = std::atoi(value().c_str()) != 0 ? 1 : 0;
        else if (a == "--alias") o.alias = true;
        else if (a == "--blocks") o.blocks = std::max(10, std::atoi(value().c_str()));
        else if (a == "--block-size") o.blockSize = std::clamp(std::atoi(value().c_str()), 1, 2048);
        else if (a == "--sr") o.sampleRate = std::clamp(std::atof(value().c_str()), 8000.0, 384000.0);
        else if (a == "--budget") o.budget = std::clamp(std::atof(value().c_str()), 1.0, 100.0);
        else if (a == "--csv") o.csv = value();
        else if (a == "--quick") { o.blocks = 300; o.warmup = 50; o.voices = {1, 16, 32}; }
        else if (a == "--help" || a == "-h") { usage(); std::exit(0); }
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); usage(); return false; }
    }
    return true;
}

std::string cpuName() {
#if defined(__APPLE__)
    char buf[256] = {};
    size_t len = sizeof buf;
    if (sysctlbyname("machdep.cpu.brand_string", buf, &len, nullptr, 0) == 0) return buf;
#elif defined(_WIN32) && (defined(_M_X64) || defined(_M_IX86))
    int regs[4];
    char brand[49] = {};
    __cpuid(regs, 0x80000000);
    if (static_cast<unsigned>(regs[0]) >= 0x80000004u) {
        for (int i = 0; i < 3; ++i) {
            __cpuid(regs, 0x80000002 + i);
            std::memcpy(brand + 16 * i, regs, 16);
        }
        return brand;
    }
#else
    std::ifstream f("/proc/cpuinfo");
    std::string line;
    while (std::getline(f, line))
        if (line.rfind("model name", 0) == 0 || line.rfind("Model", 0) == 0) {
            const auto p = line.find(':');
            if (p != std::string::npos) return line.substr(p + 2);
        }
#endif
    return "unknown CPU";
}

const char* archName() {
#if defined(__aarch64__) || defined(_M_ARM64)
    return "arm64";
#elif defined(__x86_64__) || defined(_M_X64)
#if defined(__AVX2__)
    return "x86-64 (AVX2 enabled)";
#elif defined(__SSE4_2__)
    return "x86-64 (SSE4.2 enabled)";
#else
    return "x86-64 (SSE2 baseline)";
#endif
#else
    return "other";
#endif
}

Result runOne(const sqn::PatchDef& def, int os, int voices, sqn::EvalMode mode, sqn::MathKind math, const Options& o) {
    sqn::Synth synth;
    synth.prepare(o.sampleRate);
    auto compiled = sqn::compilePatch(def);
    if (!compiled.patch) {
        std::fprintf(stderr, "patch %s does not compile\n", def.name.c_str());
        std::exit(1);
    }
    const int unison = compiled.patch->unison;
    synth.setPatch(std::move(compiled.patch));
    synth.setPolyphony(voices);
    synth.setEvalMode(mode);
    synth.setMath(math);

    const int notes = std::max(1, (voices + unison - 1) / unison);
    for (int i = 0; i < notes; ++i) synth.noteOn(36 + (i * 7) % 48, 0.8f);

    std::vector<float> left(static_cast<size_t>(o.blockSize)), right(static_cast<size_t>(o.blockSize));
    std::vector<double> times(static_cast<size_t>(o.blocks));
    for (int b = 0; b < o.warmup; ++b) synth.process(left.data(), right.data(), o.blockSize);

    double checksum = 0.0;
    for (int b = 0; b < o.blocks; ++b) {
        const auto t0 = std::chrono::steady_clock::now();
        synth.process(left.data(), right.data(), o.blockSize);
        const auto t1 = std::chrono::steady_clock::now();
        times[static_cast<size_t>(b)] = std::chrono::duration<double, std::micro>(t1 - t0).count();
        checksum += std::fabs(left[0]) + std::fabs(right[static_cast<size_t>(o.blockSize - 1)]);
    }

    Result r;
    r.patch = def.name;
    r.os = os;
    r.mode = mode;
    r.math = math;
    r.voices = voices;
    r.active = synth.activeVoices();
    double sum = 0;
    for (double t : times) sum += t;
    r.meanUs = sum / static_cast<double>(times.size());
    std::sort(times.begin(), times.end());
    r.medianUs = times[times.size() / 2];
    r.p99Us = times[std::min(times.size() - 1, static_cast<size_t>(static_cast<double>(times.size()) * 0.99))];
    r.maxUs = times.back();
    const double budgetUs = 1e6 * o.blockSize / o.sampleRate;
    r.load = 100.0 * r.meanUs / budgetUs;
    r.checksum = checksum;
    return r;
}

// Renders a fixed note sequence with the own math and hashes the output bits.
// The same hash on Mac and Windows means bit-identical sound.
uint64_t renderHash(const sqn::PatchDef& def) {
    sqn::Synth synth;
    synth.prepare(48000.0);
    synth.setPatch(sqn::compilePatch(def).patch);
    synth.setMath(sqn::MathKind::Sqn);
    std::vector<float> l(128), r(128);
    uint64_t h = 1469598103934665603ull;  // FNV-1a
    for (int b = 0; b < 750; ++b) {       // 2 seconds
        if (b == 0) synth.noteOn(36, 0.9f);
        if (b == 50) synth.noteOn(43, 0.6f);
        if (b == 400) synth.noteOff(36);
        if (b == 500) synth.noteOff(43);
        synth.process(l.data(), r.data(), 128);
        for (int i = 0; i < 128; ++i) {
            uint32_t bits[2];
            std::memcpy(&bits[0], &l[static_cast<size_t>(i)], 4);
            std::memcpy(&bits[1], &r[static_cast<size_t>(i)], 4);
            for (uint32_t w : bits)
                for (int k = 0; k < 4; ++k) {
                    h ^= (w >> (8 * k)) & 0xffu;
                    h *= 1099511628211ull;
                }
        }
    }
    return h;
}

bool hasShaper(const sqn::PatchDef& def) {
    for (const auto& s : def.slots)
        if (s.role == sqn::Role::Shaper) return true;
    return false;
}

// Aliasing of tanh(k*x)/tanh(k) for a sine, per oversampling factor, ADAA off and on.
void aliasTable() {
    std::printf("Aliasing: sine through tanh(k*x)/tanh(k) at 48 kHz, strongest alias vs. fundamental in dB (lower is better).\n");
    std::printf("Each cell: alias up to 20 kHz (full band in brackets), ADAA off | on.\n");
    std::printf("%6s %4s |%28s |%28s |%28s |%28s\n", "f0 Hz", "k", "OS 1", "OS 2", "OS 4", "OS 8");
    for (double f0 : {5000.0, 1013.0})
        for (float k : {27.0f, 10.0f, 3.0f}) {
            std::printf("%6.0f %4.0f |", f0, static_cast<double>(k));
            for (int os : {1, 2, 4, 8}) {
                const auto off = alias::measure(f0, k, os, false), on = alias::measure(f0, k, os, true);
                char cell[64];
                std::snprintf(cell, sizeof cell, "%6.1f (%5.1f) |%6.1f (%5.1f)", off.upTo20k, off.fullBand, on.upTo20k, on.fullBand);
                std::printf(" %s |", cell);
            }
            std::printf("\n");
        }
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parseArgs(argc, argv, o)) return 2;
    if (o.alias) {
        aliasTable();
        return 0;
    }

    const auto all = sqn::referencePatches();
    const double budgetUs = 1e6 * o.blockSize / o.sampleRate;
    std::printf("Sine Qua Non (formula synthesizer) - interpreter benchmark\n");
    std::printf("CPU:      %s, %u threads\n", cpuName().c_str(), std::thread::hardware_concurrency());
    std::printf("Build:    %s, %s, %s\n", archName(), SQN_COMPILER_ID, SQN_BUILD_FLAGS);
    std::printf("Setup:    %d samples at %.0f Hz = %.1f us budget per block, %d blocks measured\n", o.blockSize,
                o.sampleRate, budgetUs, o.blocks);
    std::printf("Values:   mean load in %% of one core (p99 in brackets). Unison voices count.\n\n");

    std::vector<Result> results;
    for (const auto& name : o.patches)
    for (int osv : o.os) {
        const sqn::PatchDef* ref = sqn::findPatch(all, name);
        if (!ref) {
            std::fprintf(stderr, "unknown patch %s\n", name.c_str());
            return 2;
        }
        if (osv != o.os.front() && !hasShaper(*ref)) continue;  // nothing to vary
        sqn::PatchDef variant = *ref;
        for (auto& s : variant.slots)
            if (s.role == sqn::Role::Shaper) {
                if (osv > 0) s.oversample = osv;
                if (o.adaa >= 0) s.adaa = o.adaa != 0;
            }
        const sqn::PatchDef* def = &variant;
        auto info = sqn::compilePatch(*def);
        std::string label;
        for (const auto& s : variant.slots)
            if (s.role == sqn::Role::Shaper) label += " [shaper: oversampling " + std::to_string(s.oversample) + "x, ADAA " + (s.adaa ? "on" : "off") + "]";
        std::printf("Patch %s: %zu slots, %d instructions, unison %d%s\n", def->name.c_str(), info.patch->slots.size(),
                    info.patch->instructionCount, info.patch->unison, label.c_str());

        std::printf("%7s", "voices");
        for (auto mode : o.modes)
            for (auto math : o.maths) {
                char head[64];
                std::snprintf(head, sizeof head, "%s/%s", sqn::toString(mode), sqn::toString(math));
                std::printf(" | %22s", head);
            }
        std::printf("\n");

        std::vector<Result> rows;
        for (int v : o.voices) {
            std::printf("%7d", v);
            for (auto mode : o.modes)
                for (auto math : o.maths) {
                    Result r = runOne(*def, osv, v, mode, math, o);
                    char cell[64];
                    std::snprintf(cell, sizeof cell, "%6.1f %% (%6.1f %%)", r.load, 100.0 * r.p99Us / budgetUs);
                    std::printf(" | %22s", cell);
                    std::fflush(stdout);
                    if (r.active != v)
                        std::fprintf(stderr, "\nnote: %d voices requested, %d active\n", v, r.active);
                    rows.push_back(r);
                    results.push_back(r);
                }
            std::printf("\n");
        }

        // Estimate: per-voice cost from the largest voice count.
        const int vmax = *std::max_element(o.voices.begin(), o.voices.end());
        std::printf("%7s", "est.");
        for (auto mode : o.modes)
            for (auto math : o.maths) {
                for (const Result& r : rows)
                    if (r.voices == vmax && r.mode == mode && r.math == math) {
                        const double perVoice = r.load / r.voices;
                        char cell[64];
                        std::snprintf(cell, sizeof cell, "%5.0f voices @ %.0f %%", o.budget / perVoice, o.budget);
                        std::printf(" | %22s", cell);
                    }
            }
        std::printf("\n\n");
    }

    // Same output in both modes proves the block interpreter computes the same thing.
    bool identical = true;
    for (const Result& a : results)
        for (const Result& b : results)
            if (a.patch == b.patch && a.os == b.os && a.voices == b.voices && a.math == b.math && a.mode != b.mode &&
                a.checksum != b.checksum)
                identical = false;
    std::printf("Output of per-sample and block mode %s.\n",
                identical ? "is bit-identical" : "DIFFERS (this is a bug)");

    std::printf("Render hashes with own math (compare between Mac and Windows, equal = bit-identical sound):\n");
    for (const auto& name : o.patches)
        if (const sqn::PatchDef* def = sqn::findPatch(all, name))
            std::printf("  %-5s %016llx\n", name.c_str(), static_cast<unsigned long long>(renderHash(*def)));

    if (!o.csv.empty()) {
        std::ofstream f(o.csv);
        f << "cpu,arch,compiler,patch,mode,math,voices,active_voices,block_size,sample_rate,mean_us,median_us,p99_us,"
             "max_us,load_percent\n";
        for (const Result& r : results) {
            f << '"' << cpuName() << "\"," << archName() << ",\"" << SQN_COMPILER_ID << "\"," << r.patch << ','
              << sqn::toString(r.mode) << ',' << sqn::toString(r.math) << ',' << r.voices << ',' << r.active << ','
              << o.blockSize << ',' << o.sampleRate << ',' << r.meanUs << ',' << r.medianUs << ',' << r.p99Us << ','
              << r.maxUs << ',' << r.load << '\n';
        }
        std::printf("CSV written to %s\n", o.csv.c_str());
    }
    return identical ? 0 : 1;
}
