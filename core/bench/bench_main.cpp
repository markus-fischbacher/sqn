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
#include <iostream>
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
#include "worst_case.h"
#include "sqn/cost.h"
#include "sqn/engine.h"
#include "sqn/patch_file.h"
#include "sqn/patches.h"
#include "sqn/session.h"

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
    int unison = 0;             // 0 = as in the patch, else 1..8 voices per note
    bool alias = false;
    int costMode = 0;  // --cost: bit 1 = ops, 2 = structure, 4 = check
    bool worstCase = false;
    bool functions = false;
    int blocks = 2000;
    int warmup = 200;
    int blockSize = 128;
    double sampleRate = 48000.0;
    double budget = 25.0;
    std::string csv;
    std::string files;    // --files: list of sound files to measure instead of the reference patches
    double seconds = 4.0;  // --seconds: audio measured per file and voice count (--files)
    int repeat = 2;        // --repeat: best of N runs (--files)
    int burst = 0;         // --burst: N note-ons inside one timed block (--files), median of --repeat runs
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
        "  --unison N                unison voices per note, 1..8 (default: as in the patch)\n"
        "  --adaa 0|1                ADAA in every Shaper slot (default: as in the patch)\n"
        "  --worst-case              patches at the per-slot limits (256 nodes, ...), 32 voices, block mode, own math\n"
        "  --cost                    cost rule: per-instruction weights, structure costs and estimate vs. measured (local, takes minutes)\n"
        "  --cost-ops, --cost-structure, --cost-check   one part of --cost; --cost-nodes: morph nodes and XY pad, --cost-effects: chorus, delay, reverb (not part of --cost)\n"
        "  --functions               cost of every function in ns per call (audio rate, block mode, own math)\n"
        "  --alias                   aliasing table (5 kHz and 1 kHz sine through tanh, k = 27) instead of CPU\n"
        "  --blocks N                measured blocks per run (default 2000)\n"
        "  --block-size N            samples per block, 1..2048 (default 128)\n"
        "  --sr HZ                   sample rate (default 48000)\n"
        "  --budget PERCENT          CPU budget for the voice estimate (default 25)\n"
        "  --csv FILE                also write all results as CSV\n"
        "  --quick                   fewer blocks and voice counts, for a first look\n"
        "  --files LIST              measure whole sounds (lines \"label<TAB>file.sqnpatch\") at --voices, block time in % of the block\n"
        "  --seconds S, --repeat N   for --files: audio per run (default 4) and best of N runs (default 2)\n"
        "  --burst N                 for --files: time one block with N note-ons (median of --repeat runs; that block and the worst of three)");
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
        } else if (a == "--unison") o.unison = std::clamp(std::atoi(value().c_str()), 1, sqn::kMaxUnison);
        else if (a == "--adaa") o.adaa = std::atoi(value().c_str()) != 0 ? 1 : 0;
        else if (a == "--alias") o.alias = true;
        else if (a == "--worst-case") o.worstCase = true;
        else if (a == "--cost") o.costMode = 7;
        else if (a == "--cost-ops") o.costMode = 1;
        else if (a == "--cost-structure") o.costMode = 2;
        else if (a == "--cost-check") o.costMode = 4;
        else if (a == "--cost-nodes") o.costMode = 8;
        else if (a == "--cost-effects") o.costMode = 16;
        else if (a == "--functions") o.functions = true;
        else if (a == "--blocks") o.blocks = std::max(10, std::atoi(value().c_str()));
        else if (a == "--block-size") o.blockSize = std::clamp(std::atoi(value().c_str()), 1, 2048);
        else if (a == "--sr") o.sampleRate = std::clamp(std::atof(value().c_str()), 8000.0, 384000.0);
        else if (a == "--budget") o.budget = std::clamp(std::atof(value().c_str()), 1.0, 100.0);
        else if (a == "--csv") o.csv = value();
        else if (a == "--files") o.files = value();
        else if (a == "--seconds") o.seconds = std::clamp(std::atof(value().c_str()), 0.01, 600.0);
        else if (a == "--repeat") o.repeat = std::clamp(std::atoi(value().c_str()), 1, 200);
        else if (a == "--burst") o.burst = std::clamp(std::atoi(value().c_str()), 1, 128);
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
    sqn::Synth synth{sqn::kMaxVoicePool};  // measures up to the engine limit, more than the product pool
    synth.prepare(o.sampleRate);
    auto compiled = sqn::compilePatch(def);
    if (!compiled.patch) {
        std::fprintf(stderr, "patch %s does not compile\n", def.name.c_str());
        std::exit(1);
    }
    const int unison = compiled.patch->unison;
    synth.setPatch(std::move(compiled.patch));
    synth.setCostLimit(false);  // measure at the requested voice count, whatever the patch costs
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

// ---------------------------------------------------------------- worst case at the limits

double bestLoad(const sqn::PatchDef& def, const Options& o, int voices = 32, int runs = 3) {
    // A short probe first: far over budget means a long run adds nothing, so keep those runs short.
    Options q = o;
    q.blocks = 15;
    q.warmup = 5;
    double best = runOne(def, 0, voices, sqn::EvalMode::Block, sqn::MathKind::Sqn, q).load;
    if (best > 100.0) {
        q.blocks = 40;
        q.warmup = 20;
        for (int i = 0; i < runs; ++i)
            best = std::min(best, runOne(def, 0, voices, sqn::EvalMode::Block, sqn::MathKind::Sqn, q).load);
        return best;
    }
    for (int i = 0; i < runs; ++i)
        best = std::min(best, runOne(def, 0, voices, sqn::EvalMode::Block, sqn::MathKind::Sqn, o).load);
    return best;
}

sqn::PatchDef makePatch(const std::string& name, const std::vector<sqn::SlotDef>& slots) {
    sqn::PatchDef p;
    p.name = name;
    p.slots = slots;
    p.skipCostRejection = true;  // the worst cases are meant to be over budget
    for (int i = 0; i < sqn::kNumKnobs; ++i) p.knobs[static_cast<size_t>(i)] = 0.3f + 0.07f * static_cast<float>(i % 11);
    return p;
}

// Model cost of one voice (ns per voice and output sample): the cost rule's estimate, for the "model ns" column.
double predictedNs(const sqn::PatchDef& def) { return sqn::cost::estimate(*sqn::compilePatch(def).patch).perVoice; }

struct Totals {
    int instr = 0, temps = 0, depth = 0, nodes = 0;
};

// slots: roles in slot order. Every formula is exactly 256 nodes (or deep: as deep as the limit allows).
sqn::PatchDef limitPatch(const std::string& name, const std::vector<sqn::Role>& roles, bool expensive, int os, bool adaa,
                         bool deep, Totals* tot = nullptr) {
    std::vector<sqn::SlotDef> slots;
    int pitchSlot = -1;
    for (size_t s = 0; s < roles.size(); ++s) {
        if (roles[s] == sqn::Role::Pitch && pitchSlot < 0) pitchSlot = static_cast<int>(s);
        const auto ops = expensive ? worst::kExpensive : worst::kCheap;
        std::string f;
        if (deep) {
            f = worst::deepFormula(ops, static_cast<int>(s), roles[s]);
        } else {
            worst::Gen g(ops, static_cast<int>(s), roles[s] == sqn::Role::Osc);
            f = g.build(sqn::kMaxNodes);
        }
        const auto r = worst::check(f, static_cast<int>(s), roles[s]);
        if (!r.ok) {
            std::fprintf(stderr, "worst-case formula does not compile (slot %zu): %s\n", s + 1,
                         r.errors.empty() ? "?" : r.errors[0].message.c_str());
            std::exit(1);
        }
        if (tot) {
            tot->instr += static_cast<int>(r.program.code.size());
            tot->temps = std::max(tot->temps, r.program.numTemps);
            tot->depth = std::max(tot->depth, r.depth);
            tot->nodes = std::max(tot->nodes, r.nodeCount);
        }
        sqn::SlotDef sd;
        sd.role = roles[s];
        sd.formula = f;
        if (roles[s] == sqn::Role::Osc) sd.pitchSource = pitchSlot;
        if (roles[s] == sqn::Role::Shaper) {
            sd.oversample = os;
            sd.adaa = adaa;
        }
        slots.push_back(sd);
    }
    return makePatch(name, slots);
}

void worstCase(const Options& o) {
    using sqn::Role;
    const double budgetUs = 1e6 * o.blockSize / o.sampleRate;
    std::printf("Worst case at the per-slot limits: every formula has exactly %d nodes, all leaves vary.\n", sqn::kMaxNodes);
    std::printf("32 voices, block mode, own math, %d samples at %.0f Hz; best of 3 runs (cases over 100 %%: 3 short runs); budget %.0f %% of one core.\n\n",
                o.blockSize, o.sampleRate, o.budget);

    const std::vector<Role> real = {Role::Pitch, Role::Pitch, Role::Osc, Role::Shaper, Role::Amp, Role::Filter, Role::Gate, Role::Pitch};
    std::vector<Role> allShaper(8, Role::Shaper);
    allShaper[0] = Role::Osc;
    const std::vector<Role> allOsc(8, Role::Osc);

    struct Case {
        std::string label;
        std::vector<Role> roles;
        bool expensive;
        int os;
        bool deep;
    };
    const std::vector<Case> cases = {
        {"realistic mix (2 audio, 6 control slots), cheap, Shaper 4x+ADAA", real, false, 4, false},
        {"realistic mix, cheap, Shaper 8x+ADAA", real, false, 8, false},
        {"realistic mix, expensive, Shaper 4x+ADAA", real, true, 4, false},
        {"realistic mix, expensive, Shaper 8x+ADAA", real, true, 8, false},
        {"realistic mix, expensive, deepest nesting, Shaper 4x+ADAA", real, true, 4, true},
        {"8 Osc slots (all audio rate, no oversampling), cheap", allOsc, false, 1, false},
        {"8 Osc slots, expensive", allOsc, true, 1, false},
        {"1 Osc + 7 Shaper (all audio rate), cheap, 4x+ADAA", allShaper, false, 4, false},
        {"1 Osc + 7 Shaper, expensive, 4x+ADAA", allShaper, true, 4, false},
        {"1 Osc + 7 Shaper, expensive, 8x+ADAA", allShaper, true, 8, false},
    };
    std::printf("%-62s %6s %5s %5s %6s %9s %8s %8s\n", "case", "instr", "temps", "depth", "load %", "x budget", "ns/v-smp", "model ns");
    for (const Case& c : cases) {
        Totals t;
        const auto def = limitPatch(c.label, c.roles, c.expensive, c.os, true, c.deep, &t);
        const double load = bestLoad(def, o);
        std::printf("%-62s %6d %5d %5d %6.1f %8.1fx %8.1f %8.1f\n", c.label.c_str(), t.instr, t.temps, t.depth, load, load / o.budget,
                    load / 100.0 * budgetUs * 1000.0 / (32.0 * o.blockSize), predictedNs(def));
        std::fflush(stdout);
    }

    // Cost per bytecode instruction. Unary ops: a tree of adds whose leaves are wrapped in the op; the cost of the
    // adds is taken from the add measurement. Baseline = a trivial formula in the same patch shape.
    std::fflush(stdout);
    std::printf("\nCost per bytecode instruction, 32 voices, own math. Audio rate = Osc slot, per sample;\n");
    std::printf("control rate = Pitch slot, per control tick (a tick is every %d samples).\n", 32);
    std::printf("%-8s %6s %14s %14s\n", "op", "instr", "audio ns/samp", "ctrl ns/tick");
    const double evalsAudio = o.blockSize, evalsCtrl = static_cast<double>(o.blockSize) / 32.0;
    auto unitNs = [&](const std::string& f, bool audio) {  // ns per voice and formula evaluation, baseline removed
        auto patch = audio ? makePatch("op", {{Role::Osc, f}})
                           : makePatch("op", {{Role::Pitch, f}, {Role::Osc, "ph", 0}});
        const double base = bestLoad(audio ? makePatch("b", {{Role::Osc, "ph"}}) : makePatch("b", {{Role::Pitch, "t"}, {Role::Osc, "ph", 0}}), o);
        const double us = (bestLoad(patch, o) - base) / 100.0 * budgetUs;
        return us * 1000.0 / (32.0 * (audio ? evalsAudio : evalsCtrl));
    };
    struct PerOp {
        const char* name;
        int arity;
        bool infix;
    };
    const PerOp perOps[] = {{"+", 2, true},   {"-", 2, true},  {"*", 2, true},    {"min", 2, false},  {"max", 2, false},
                            {"<", 2, true},   {"/", 2, true},  {"mod", 2, false}, {"pow", 2, false},  {"abs", 1, false},
                            {"floor", 1, false}, {"sqrt", 1, false}, {"sin", 1, false}, {"cos", 1, false},
                            {"tanh", 1, false}, {"exp", 1, false}, {"log", 1, false}, {"clamp", 3, false}, {"select", 3, false}};
    double addA = 0, addC = 0;
    for (const PerOp& op : perOps) {
        double ns[2] = {0, 0};
        int instr = 0;
        for (int audio = 1; audio >= 0; --audio) {
            const Role role = audio ? Role::Osc : Role::Pitch;
            worst::Gen g({{"+", 2, true}}, 0, audio != 0);
            int n;
            double subtract = 0;
            int count;
            if (op.arity == 1) {
                g.wrap = op.name;
                n = 127;  // 64 wrapped leaves + 63 adds
                count = 64;
                subtract = 63 * (audio ? addA : addC);
            } else {
                g.ops = {{op.name, op.arity, op.infix}};
                n = op.arity == 2 ? 255 : 121;  // complete trees, so every node has full arity
                count = 0;
            }
            const std::string f = g.build(n);
            const auto r = worst::check(f, 0, role);
            if (!r.ok) {
                std::fprintf(stderr, "per-op formula for %s does not compile\n", op.name);
                std::exit(1);
            }
            if (op.arity != 1) count = static_cast<int>(r.program.code.size());
            instr = static_cast<int>(r.program.code.size());
            const double unit = unitNs(f, audio != 0);
            ns[audio ? 0 : 1] = (unit - subtract) / count;
            if (std::string(op.name) == "+") (audio ? addA : addC) = ns[audio ? 0 : 1];
        }
        std::printf("%-8s %6d %14.2f %14.1f\n", op.name, instr, ns[0], ns[1]);
        std::fflush(stdout);
    }
    std::printf("\nEngine baseline: 1 Osc 'ph' only: %.2f %%; with Pitch/Amp/Filter/Gate slots: %.2f %% (ns/voice-sample: x %.1f)\n",
                bestLoad(makePatch("b1", {{Role::Osc, "ph"}}), o),
                bestLoad(makePatch("b2", {{Role::Pitch, "t"}, {Role::Amp, "exp(-t)"}, {Role::Osc, "ph", 0}, {Role::Filter, "12"}, {Role::Gate, "gate"}}), o),
                budgetUs * 1000.0 / (100.0 * 32.0 * o.blockSize));
    std::printf("\nShaper oversampling overhead (no formula cost): 1 Osc + 1 Shaper 'tanh(s1)', 32 voices, load in %% of one core:\n");
    for (int os : {1, 2, 4, 8}) {
        auto def = makePatch("os", {{Role::Osc, "ph"}, {Role::Shaper, os == 1 ? "s1" : "tanh(s1)", -1, os, true}});
        std::printf("  %dx + ADAA: %5.2f %%\n", os, bestLoad(def, o));
    }
}

// Cost of one call of every function at audio rate: a block of 128 samples through the block executor with the
// own math, best of 7 runs, minus the same formula with a plain copy (`s1`). Inputs are varying ramps.
void functionCosts(const Options& o) {
    struct F { const char* name; int arity; };
    const F fns[] = {{"s1 + s2", 2}, {"s1 * s2", 2}, {"abs", 1}, {"min", 2}, {"floor", 1}, {"sqrt", 1}, {"sin", 1},
                     {"cos", 1}, {"tanh", 1}, {"exp", 1}, {"log", 1}, {"pow", 2}, {"mod", 2}, {"s1 / s2", 2},
                     {"sign", 1}, {"ceil", 1}, {"round", 1}, {"frac", 1}, {"exp2", 1}, {"log2", 1}, {"sin1", 1},
                     {"cos1", 1}, {"tan", 1}, {"arcsin", 1}, {"arccos", 1}, {"arctan", 1}, {"tri", 1}, {"saw", 1},
                     {"sqr", 2}, {"wrapdist", 2}, {"smoothstep", 3}, {"gauss", 2}, {"mtof", 1}, {"ftom", 1}, {"db", 1}};
    std::vector<float> in(static_cast<size_t>(sqn::kNumInputs) * sqn::kMaxBlock, 0.0f);
    std::vector<float> scratch(static_cast<size_t>(sqn::kMaxTemps) * sqn::kMaxBlock, 0.0f);
    for (int i = 0; i < sqn::kMaxBlock; ++i) {
        const float u = static_cast<float>(i) / sqn::kMaxBlock;
        in[static_cast<size_t>(sqn::kInSlot0) * sqn::kMaxBlock + static_cast<size_t>(i)] = 0.05f + 1.9f * u;                 // s1 in 0.05..1.95
        in[static_cast<size_t>(sqn::kInSlot0 + 1) * sqn::kMaxBlock + static_cast<size_t>(i)] = 0.4f + 0.7f * (1.0f - u);       // s2 in 0.4..1.1
        in[static_cast<size_t>(sqn::kInSlot0 + 2) * sqn::kMaxBlock + static_cast<size_t>(i)] = 2.0f + u;                       // s3
    }
    sqn::ExecContext ctx;
    for (int id = 0; id < sqn::kNumInputs; ++id) ctx.inputs[id] = in.data() + static_cast<size_t>(id) * sqn::kMaxBlock;
    ctx.scratch = scratch.data();

    std::vector<float> ring(65536, 0.0f);
    auto measure = [&](const std::string& src, int n = sqn::kMaxBlock) {
        const auto r = sqn::compileFormula(src);
        if (!r.ok) {
            std::fprintf(stderr, "cannot compile %s: %s\n", src.c_str(), r.errors[0].message.c_str());
            std::exit(1);
        }
        float out[sqn::kMaxBlock];
        double best = 1e30;
        float sink = 0;
        sqn::OpState ops[sqn::kMaxStateful];
        ops[0].cap = static_cast<uint32_t>(ring.size());  // only the first operator is a delay in these formulas
        ops[0].ring = ring.data();
        ops[0].maxSec = 0.1f;
        for (int run = 0; run < 7; ++run) {
            const int iters = 20000;
            const auto t0 = std::chrono::steady_clock::now();
            for (int k = 0; k < iters; ++k) {
                sqn::execute(r.program, ctx, n, out, sqn::EvalMode::Block, sqn::MathKind::Sqn, nullptr, ops);
                sink += out[k & 127];
            }
            const auto t1 = std::chrono::steady_clock::now();
            best = std::min(best, std::chrono::duration<double, std::nano>(t1 - t0).count() / (static_cast<double>(iters) * n));
        }
        if (sink == 12345.678f) std::printf(" ");  // keeps the loop alive
        return best;
    };
    const double base = measure("s1");
    std::printf("Cost per call at audio rate, block mode, own math (ns per sample, copy baseline %.3f ns subtracted):\n", base);
    std::printf("%-12s %8s\n", "function", "ns/call");
    for (const F& f : fns) {
        std::string src = f.name;
        if (!std::strchr(f.name, ' ')) {
            src += "(s1";
            if (f.arity > 1) src += ", s2";
            if (f.arity > 2) src += ", s3";
            src += ")";
        }
        std::printf("%-12s %8.3f\n", f.name, std::max(0.0, measure(src) - base));
    }

    // Operators with state: audio rate = 128 samples per call, control rate = 4 ticks per call (one chunk of
    // 128 samples at a 32-sample period), so the control column includes the dispatch cost of a short call.
    // The baseline is subtracted at the same n. The state advances in sample order: no SIMD across samples.
    std::printf("\nOperators with state (ns per call; delay: 1 ms):\n%-14s %10s %10s\n", "operator", "audio", "control");
    const double baseCtrl = measure("s1", 4);
    for (const char* f : {"integ(s1)", "delay(s1, 0.001)", "smooth(s1, 0.01)", "hold(s1, s2 - 0.6)"})
        std::printf("%-14s %10.3f %10.3f\n", f, std::max(0.0, measure(f) - base), std::max(0.0, measure(f, 4) - baseCtrl));

    // Worst case: 16 operators with state in every slot, 32 voices (SPEC "Grenzen"). The memory rule allows 1 MiB of
    // delay rings per voice, so only a few delays fit at audio rate: slots get 0 to 2 delays (all slots 4 in control rate).
    using sqn::Role;
    const double budgetUs = 1e6 * o.blockSize / o.sampleRate;
    auto stateful16 = [&](int slot, bool audioRate, int delays) {
        const std::string leaf = slot == 0 ? "t" : "s" + std::to_string(slot);
        std::string f;
        auto add = [&](const std::string& op) { f += (f.empty() ? "" : " + ") + op; };
        for (int i = 0; i < delays; ++i) add("delay(" + leaf + ", 0.00" + std::to_string(3 + i) + ")");
        const char* kinds[] = {"integ(%s)", "smooth(%s, 0.01)", "hold(%s, gate)"};
        for (int i = 0; 16 - delays - i > 0; ++i) {
            char buf[64];
            std::snprintf(buf, sizeof buf, kinds[i % 3], leaf.c_str());
            add(buf);
        }
        (void)audioRate;
        return "0.01 * (" + f + ")";
    };
    struct Case { const char* label; std::vector<Role> roles; int os; std::vector<int> delays; };
    const std::vector<Case> cases = {
        {"realistic mix (Osc + Shaper 4x, 6 control slots), 16 per slot", {Role::Pitch, Role::Pitch, Role::Osc, Role::Shaper, Role::Amp, Role::Filter, Role::Gate, Role::Pitch}, 4, {3, 3, 2, 2, 3, 3, 3, 3}},
        {"8 Osc slots (all audio rate), 16 per slot", std::vector<Role>(8, Role::Osc), 1, {1, 1, 1, 1, 1, 0, 0, 0}},
        {"1 Osc + 7 Shaper 2x (all audio rate), 16 per slot", {Role::Osc, Role::Shaper, Role::Shaper, Role::Shaper, Role::Shaper, Role::Shaper, Role::Shaper, Role::Shaper}, 2, {1, 1, 1, 0, 0, 0, 0, 0}},
    };
    std::printf("\nWorst case, 16 stateful operators in every slot, 32 voices, block mode, own math, %d samples at %.0f Hz (budget %.0f %% of one core):\n",
                o.blockSize, o.sampleRate, o.budget);
    std::printf("%-62s %8s %10s\n", "case", "load %", "x budget");
    for (const Case& c : cases) {
        std::vector<sqn::SlotDef> slots;
        for (size_t i = 0; i < c.roles.size(); ++i) {
            sqn::SlotDef sd;
            sd.role = c.roles[i];
            sd.formula = stateful16(static_cast<int>(i), sqn::isAudioRate(c.roles[i]), c.delays[i]);
            if (sd.role == Role::Shaper) sd.oversample = c.os;
            slots.push_back(sd);
        }
        const auto def = makePatch(c.label, slots);
        const auto compiled = sqn::compilePatch(def);
        if (!compiled.patch) {
            std::printf("%-62s  does not compile: %s\n", c.label, compiled.errors[0].diag.message.c_str());
            continue;
        }
        const double load = bestLoad(def, o);
        std::printf("%-62s %8.1f %9.2fx   (delay memory %.1f KiB per voice)\n", c.label, load, load / o.budget,
                    compiled.patch->delayStride * 4.0 / 1024.0);
        std::fflush(stdout);
    }
    (void)budgetUs;
}

// ---------------------------------------------------------------- cost rule: calibration and check (--cost)

// Median over `runs` runs of the time of one process() call, in ns per sounding voice and output sample (32 voices,
// unison voices count, cost limit off). Heavy patches get fewer blocks per run (each run takes about 25 ms or one block).
double measureNs(const sqn::PatchDef& def, int voices = 32, int runs = 9) {
    sqn::Synth synth{sqn::kMaxVoicePool};
    synth.prepare(48000.0);
    auto compiled = sqn::compilePatch(def);
    if (!compiled.patch) {
        std::fprintf(stderr, "patch %s does not compile: %s\n", def.name.c_str(), compiled.errors.empty() ? "?" : compiled.errors[0].diag.message.c_str());
        std::exit(1);
    }
    const int unison = compiled.patch->unison;
    synth.setPatch(std::move(compiled.patch));
    synth.setCostLimit(false);
    synth.setPolyphony(voices);
    const int notes = std::max(1, (voices + unison - 1) / unison);
    for (int i = 0; i < notes; ++i) synth.noteOn(36 + (i * 7) % 48, 0.8f);
    std::vector<float> l(128), r(128);
    auto blockNs = [&] {
        const auto t0 = std::chrono::steady_clock::now();
        synth.process(l.data(), r.data(), 128);
        return std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
    };
    for (int b = 0; b < 10; ++b) blockNs();
    double probe = 1e30;
    for (int b = 0; b < 3; ++b) probe = std::min(probe, blockNs());
    const int blocks = std::clamp(static_cast<int>(25e6 / probe), 1, 400);
    std::vector<double> t;
    for (int run = 0; run < runs; ++run) {
        double sum = 0;
        for (int b = 0; b < blocks; ++b) sum += blockNs();
        t.push_back(sum / blocks);
    }
    std::sort(t.begin(), t.end());
    return t[t.size() / 2] / (std::max(1, synth.activeVoices()) * 128.0);
}

sqn::PatchDef costPatch(const std::string& name, std::vector<sqn::SlotDef> slots) { return makePatch(name, std::move(slots)); }

// One instruction type, alone: ns per instruction, audio rate (Osc slot, per output sample) and control rate (Pitch
// slot, per tick of 32 samples). The baseline patch without the formula is subtracted.
struct OpProbe {
    std::string name;
    int arity;
    bool infix;
};

void costOps() {
    using sqn::Role;
    std::vector<OpProbe> ops = {{"+", 2, true}, {"-", 2, true}, {"*", 2, true}, {"/", 2, true}, {"<", 2, true}};
    for (int i = 0; i < sqn::functionCount(); ++i) {
        const auto f = sqn::functionAt(i);
        const std::string n = f.name;  // operators with state have probes of their own below
        if (n == "integ" || n == "delay" || n == "smooth" || n == "hold" || n == "noise" || n == "pink" || n == "randstep" || n == "logistic" || n == "lorenz" || n == "phasor" || n == "blsaw" || n == "blsqr" || n == "bltri") continue;
        ops.push_back({f.name, f.arity, false});
    }
    const double baseA = measureNs(costPatch("b", {{Role::Osc, "ph"}}));
    const double baseC = measureNs(costPatch("b", {{Role::Pitch, "t"}, {Role::Osc, "ph", 0}}));
    double addA = 0, addC = 0;
    std::printf("Per instruction on the real engine (32 voices, own math, block mode). audio: ns per voice and sample (Osc slot);\n");
    std::printf("control: ns per voice and tick (Pitch slot, tick every 32 samples). Table in core/src/cost.cpp.\n");
    std::printf("The compiler merges identical sub-expressions, so the instructions of every probe are counted in the compiled program\n");
    std::printf("and everything that is not the probed instruction is subtracted at the price of an add.\n");
    std::printf("%-12s %6s %10s %10s %10s %10s\n", "instruction", "count", "audio", "table", "control", "table");
    for (const OpProbe& op : ops) {
        // The opcode this probe compiles to.
        sqn::Op code = sqn::Op::Add;
        {
            const std::string src = op.infix ? "s1 " + op.name + " s2" : op.name + "(s1" + (op.arity > 1 ? ", s2" : "") + (op.arity > 2 ? ", s3" : "") + ")";
            sqn::CompileOptions opt;
            opt.slotIndex = 3;
            const auto r = sqn::compileFormula(src, opt);
            if (r.ok && !r.program.code.empty()) code = r.program.code.back().op;
        }
        double ns[2] = {0, 0};
        int shownCount = 0;
        for (int audio = 1; audio >= 0; --audio) {
            worst::Gen g({{"+", 2, true}}, 0, audio != 0);
            std::string f;
            if (op.arity == 1) {  // 48 terms op(leaf * c) with distinct c, so nothing merges; a balanced sum (depth limit)
                std::vector<std::string> terms;
                for (int i = 0; i < 48; ++i) {
                    const std::string c = std::to_string(1.0 + 0.37 * i);
                    terms.push_back(op.name + "(" + g.leaf() + " * " + c.substr(0, c.find('.') + 3) + ")");
                }
                while (terms.size() > 1) {
                    std::vector<std::string> next;
                    for (size_t i = 0; i + 1 < terms.size(); i += 2) next.push_back("(" + terms[i] + " + " + terms[i + 1] + ")");
                    if (terms.size() % 2) next.push_back(terms.back());
                    terms = std::move(next);
                }
                f = terms[0];
            } else {
                g.ops = {{op.name.c_str(), op.arity, op.infix}};
                f = g.build(op.arity == 2 ? 255 : 121);
            }
            const auto r = worst::check(f, 0, audio ? Role::Osc : Role::Pitch);
            if (!r.ok) {
                std::fprintf(stderr, "probe for %s does not compile: %s\n", op.name.c_str(), r.errors.empty() ? "?" : r.errors[0].message.c_str());
                std::exit(1);
            }
            int count = 0;
            for (const auto& in : r.program.code) count += in.op == code;
            const int other = static_cast<int>(r.program.code.size()) - count;
            auto patch = audio ? costPatch("op", {{Role::Osc, f}}) : costPatch("op", {{Role::Pitch, f}, {Role::Osc, "ph", 0}});
            const double perSample = measureNs(patch) - (audio ? baseA : baseC);
            const double perEval = audio ? perSample : perSample * 32.0;  // control: per tick
            ns[audio ? 0 : 1] = (perEval - other * (audio ? addA : addC)) / count;
            if (op.name == "+") (audio ? addA : addC) = perEval / static_cast<double>(r.program.code.size());
            shownCount = count;
        }
        const sqn::cost::OpCost t = sqn::cost::opCost(code);
        std::printf("%-12s %6d %10.2f %10.2f %10.1f %10.1f\n", op.name.c_str(), shownCount, ns[0], t.audio, ns[1], t.control);
        std::fflush(stdout);
    }

    // ADAA variants (Shaper slot, 1x): 8 per slot, compared with the plain function.
    std::printf("\nADAA (Shaper 1x, 8 per slot, minus the same slot without ADAA, plus the table value of the plain op):\n");
    for (const char* fn : {"tanh", "clamp"}) {
        std::string f;
        for (int i = 0; i < 8; ++i) f += std::string(i ? " + " : "") + (std::string(fn) == "tanh" ? "tanh(s1 * " + std::to_string(1 + i) + ")" : "clamp(s1 * " + std::to_string(1 + i) + ", -0.5, 0.5)");
        auto mk = [&](bool adaa) { return costPatch("adaa", {{Role::Osc, "ph"}, {Role::Shaper, f, -1, 1, adaa}}); };
        const double on = measureNs(mk(true)), off = measureNs(mk(false));
        const double empty = measureNs(costPatch("e", {{Role::Osc, "ph"}, {Role::Shaper, "s1 + 0.1", -1, 1, true}}));
        const sqn::Op plain = std::string(fn) == "tanh" ? sqn::Op::Tanh : sqn::Op::Clamp;
        const auto r = worst::check(f, 1, Role::Shaper);
        const int other = static_cast<int>(r.program.code.size()) - 8;
        std::printf("  %-6s per instruction, ADAA on %.2f, off %.2f (table: plain %.2f, ADAA %.2f)\n", fn, (on - empty - (other - 1) * addA) / 8.0,
                    (off - empty - (other - 1) * addA) / 8.0, sqn::cost::opCost(plain).audio,
                    sqn::cost::opCost(std::string(fn) == "tanh" ? sqn::Op::TanhAdaa : sqn::Op::ClampAdaa).audio);
    }

    // Operators with state: 16 per slot (delay: 8 at audio rate, memory); everything else in the slot is subtracted at the price of an add.
    std::printf("\nOperators with state (per instruction; table in brackets):\n");
    struct St { const char* name; const char* pat; int audioCount; sqn::Op op; };
    for (const St& st : {St{"integ", "integ(t * %s)", 16, sqn::Op::Integ}, St{"delay", "delay(t * %s, 0.003)", 8, sqn::Op::Delay},
                         St{"smooth", "smooth(t * %s, 0.01)", 16, sqn::Op::Smooth}, St{"hold", "hold(t * %s, gate)", 16, sqn::Op::Hold}}) {
        double ns[2];
        for (int audio = 1; audio >= 0; --audio) {
            const int cnt = audio ? st.audioCount : 16;
            std::string f = "0.01 * (";
            for (int i = 0; i < cnt; ++i) {
                char buf[96];
                std::snprintf(buf, sizeof buf, st.pat, std::to_string(1 + i).c_str());
                f += std::string(i ? " + " : "") + buf;
            }
            f += ")";
            const auto r = worst::check(f, 0, audio ? Role::Osc : Role::Pitch);
            int count = 0;
            for (const auto& in : r.program.code) count += in.op == st.op;
            const int other = static_cast<int>(r.program.code.size()) - count;
            auto patch = audio ? costPatch("st", {{Role::Osc, f}}) : costPatch("st", {{Role::Pitch, f}, {Role::Osc, "ph", 0}});
            const double per = measureNs(patch) - (audio ? baseA : baseC);
            ns[audio ? 0 : 1] = ((audio ? per : per * 32.0) - other * (audio ? addA : addC)) / count;
        }
        const auto t = sqn::cost::opCost(st.op);
        std::printf("  %-8s audio %6.2f (%5.2f)   control %6.1f (%5.1f)\n", st.name, ns[0], t.audio, ns[1], t.control);
        std::fflush(stdout);
    }

    // Noise, chaos and the phase counter at their worst arguments (the estimate never depends on knobs): 16 per slot.
    struct Rn { const char* name; const char* audio; const char* control; sqn::Op op; };
    for (const Rn& st : {Rn{"noise", "noise()", nullptr, sqn::Op::Noise}, Rn{"pink", "pink()", nullptr, sqn::Op::Pink},
                         Rn{"randstep", "randstep(48000)", "randstep(1000)", sqn::Op::Randstep},
                         Rn{"logistic", "logistic(3.9, 48000)", "logistic(3.9, 1000)", sqn::Op::Logistic},
                         Rn{"lorenz", "lorenz(2000)", "lorenz(100)", sqn::Op::Lorenz},
                         Rn{"phasor", "phasor(t * %s)", "phasor(t * %s)", sqn::Op::Phasor},
                         // Band-limited waves: a steady pitch (large tables) and a phase that jumps every sample.
                         Rn{"blsaw", "blsaw(t * %s)", nullptr, sqn::Op::BlSaw},
                         Rn{"blsqr", "blsqr(t * %s, 0.3)", nullptr, sqn::Op::BlSqr},
                         Rn{"bltri", "bltri(t * %s)", nullptr, sqn::Op::BlTri},
                         Rn{"blsaw jmp", "blsaw(t * %s * 7.3)", nullptr, sqn::Op::BlSaw},
                         Rn{"blsqr jmp", "blsqr(t * %s * 7.3, 0.3)", nullptr, sqn::Op::BlSqr},
                         Rn{"bltri jmp", "bltri(t * %s * 7.3)", nullptr, sqn::Op::BlTri}}) {
        double ns[2] = {0, 0};
        for (int audio = 1; audio >= 0; --audio) {
            const char* pat = audio ? st.audio : st.control;
            if (!pat) continue;
            std::string f = "0.01 * (";
            for (int i = 0; i < 16; ++i) {
                char buf[96];
                std::snprintf(buf, sizeof buf, std::strchr(pat, '%') ? pat : "%s", std::strchr(pat, '%') ? std::to_string(1000 + i).c_str() : pat);
                f += std::string(i ? " + " : "") + buf;
            }
            f += ")";
            const auto r = worst::check(f, 0, audio ? Role::Osc : Role::Pitch);
            sqn::CompileOptions opt;
            opt.audioRate = audio != 0;
            const auto prog = sqn::compileFormula(f, opt);
            int count = 0;
            for (const auto& in : prog.program.code) count += in.op == st.op;
            const int other = static_cast<int>(r.program.code.size()) - count;
            auto patch = audio ? costPatch("rn", {{Role::Osc, f}}) : costPatch("rn", {{Role::Pitch, f}, {Role::Osc, "ph", 0}});
            const double per = measureNs(patch) - (audio ? baseA : baseC);
            ns[audio ? 0 : 1] = ((audio ? per : per * 32.0) - other * (audio ? addA : addC)) / count;
        }
        const auto t = sqn::cost::opCost(st.op);
        std::printf("  %-8s audio %6.2f (%5.2f)   control %6.1f (%5.1f)\n", st.name, ns[0], t.audio, ns[1], t.control);
        std::fflush(stdout);
    }
}

void costStructure() {
    using sqn::Role;
    const auto m = sqn::cost::model();
    std::printf("Everything that is not an instruction (ns per voice and output sample; model value in brackets):\n");
    const double osc = measureNs(costPatch("osc", {{Role::Osc, "ph"}}));
    std::printf("  one Osc slot 'ph' (voice + audio slot + 1 copy): %.2f   (voice %.1f + audioSlot %.1f + copy %.1f)\n", osc, m.voice, m.audioSlot, sqn::cost::opCost(sqn::Op::Copy).audio);
    const double osc2 = measureNs(costPatch("osc2", {{Role::Osc, "ph"}, {Role::Osc, "ph"}}));
    std::printf("  second Osc slot: +%.2f   (audioSlot %.1f)\n", osc2 - osc, m.audioSlot);
    auto ctrl = [&](const char* label, Role r, const char* f) {
        const double v = measureNs(costPatch("c", {{Role::Osc, "ph"}, {r, f}})) - osc;
        std::printf("  + %-8s slot '%s': +%.2f   (controlSlot %.1f + 1 instr/32)\n", label, f, v, m.controlSlot);
    };
    ctrl("Gate", Role::Gate, "1");
    ctrl("Amp", Role::Amp, "1");
    ctrl("Filter", Role::Filter, "12");
    ctrl("Pitch", Role::Pitch, "1");
    const double filter = measureNs(costPatch("f", {{Role::Osc, "ph"}, {Role::Filter, "12"}}));
    const double pitch = measureNs(costPatch("f", {{Role::Osc, "ph"}, {Role::Pitch, "12"}}));
    std::printf("  filter itself (Filter slot minus Pitch slot): %.2f   (model %.1f)\n", filter - pitch, m.filter);
    for (int w = 0; w < 2; ++w) {
        auto p = costPatch("u", {{Role::Osc, "ph"}});
        p.unison = 4;
        p.unisonDetuneCents = 14.0f;
        p.unisonWidth = w ? 0.8f : 0.0f;
        std::printf("  unison 4, width %.1f: %.2f%s\n", static_cast<double>(p.unisonWidth), measureNs(p), w ? "" : "");
    }
    {
        auto a = costPatch("u", {{Role::Osc, "ph"}});
        a.unison = 4;
        a.unisonDetuneCents = 14.0f;
        auto b = a;
        b.unisonWidth = 0.8f;
        std::printf("  crossover per unison voice: +%.2f   (model %.1f)\n", measureNs(b) - measureNs(a), m.crossover);
    }
    std::printf("  Shaper 's1 + 0.1' behind one Osc, ADAA on (overhead = measured - Osc - Osc slot - factor * 1 add):\n");
    for (int os : {1, 2, 4, 8}) {
        const double v = measureNs(costPatch("s", {{Role::Osc, "ph"}, {Role::Shaper, "s1 + 0.1", -1, os, true}}));
        const double v2 = measureNs(costPatch("s", {{Role::Osc, "ph"}, {Role::Osc, "ph"}, {Role::Shaper, "s1 + s2", -1, os, true}}));
        const double add = sqn::cost::opCost(sqn::Op::Add).audio * os;
        std::printf("    %dx: slot total %.2f -> overhead %.2f (model %.1f);  reading 2 audio slots: second input +%.2f (model %.1f)\n", os, v - osc,
                    v - osc - m.audioSlot - add, os == 1 ? 0.0 : m.oversample[os == 2 ? 1 : (os == 4 ? 2 : 3)], v2 - osc2 - (v - osc) + m.audioSlot * 0 + 0.0,
                    os == 1 ? 0.0 : m.oversampleInput[os == 2 ? 1 : (os == 4 ? 2 : 3)]);
    }
}

// Morph nodes and the XY pad (Phase 2, package 2): the surcharge of a node over the same patch with a plain slot read, with the
// position in the middle so that no input sleeps (the worst case; the cost never depends on the position).
void costNodes() {
    using sqn::Role;
    const auto m = sqn::cost::model();
    auto morph = [](int a, int b, sqn::NodeMethod method) {
        sqn::MorphDef d;
        d.present = true;
        d.a = {false, a};
        d.b = {false, b};
        d.method = method;
        d.pos = 0.5f;
        return d;
    };
    std::printf("Morph nodes and XY pad (ns per voice and output sample; model value in brackets):\n");
    {
        auto ref = costPatch("ref", {{Role::Osc, "sin1(ph)"}, {Role::Osc, "tri(ph)"}, {Role::Osc, "s1"}});
        auto node = ref;
        node.slots[2].formula = "morph1";
        node.morphs[0] = morph(0, 1, sqn::NodeMethod::Crossfade);
        node.morphs[0].mix = sqn::MixKind::EqualPower;
        const double a = measureNs(ref), b = measureNs(node);
        std::printf("  crossfade node, 2 audio inputs, equal power: +%.2f   (morphNode %.1f)\n", b - a, m.morphNode);
        node.morphs[0].mix = sqn::MixKind::Linear;
        std::printf("  crossfade node, linear:                      +%.2f\n", measureNs(node) - a);
    }
    {
        auto ref = costPatch("ref", {{Role::Osc, "sin1(ph)"}, {Role::Osc, "tri(ph)"}, {Role::Osc, "saw(ph)"}, {Role::Osc, "sin1(ph * 2.0)"}, {Role::Osc, "s1"}});
        auto node = ref;
        node.slots[4].formula = "xy";
        node.xy.corners = true;
        for (int i = 0; i < 4; ++i) node.xy.corner[static_cast<size_t>(i)] = {false, i};
        node.xy.mix = sqn::MixKind::EqualPower;
        const double a = measureNs(ref), b = measureNs(node);
        std::printf("  XY pad, 4 audio inputs, equal power (with the position smoothing): +%.2f   (xyNode %.1f + xyPosition %.1f)\n", b - a, m.xyNode, m.xyPosition);
        node.slots[4].formula = "s1 + 0.0 * xy_x";
        node.xy.corners = false;
        const double c = measureNs(node);
        std::printf("  position only (xy_x read by a slot):   +%.2f   (xyPosition %.1f)\n", c - a, m.xyPosition);
    }
    {
        auto ref = costPatch("ref", {{Role::Osc, "sin1(ph) * k1"}, {Role::Osc, "s1"}});
        auto node = costPatch("node", {{Role::Osc, "sin1(ph) * k1"}, {Role::Osc, "sin1(ph) * k2"}, {Role::Osc, "morph1"}});
        node.morphs[0] = morph(0, 1, sqn::NodeMethod::Params);
        node.knobs[0] = 0.2f;
        node.knobs[1] = 0.6f;
        ref.knobs = node.knobs;
        const double a = measureNs(ref), b = measureNs(node);
        std::printf("  parameter morph, 1 differing knob (A and B never run; the node runs A's formula): +%.2f   (paramNode %.1f)\n", b - a, m.paramNode);
    }
}

// Effects (package 11): ns per output sample of every effect at 48 kHz on a steady stereo input (no idle), lowest of five runs
// of 4 s at block size 128, next to the model value (cost.cpp effectsModel(), which has the safety factor 1.15 on top).
void costEffects() {
    using sqn::Fx;
    auto values = [](std::initializer_list<std::pair<Fx, double>> set) {
        sqn::FxValues v = sqn::fxDefaults();
        for (const auto& p : set) v[static_cast<size_t>(p.first)] = static_cast<float>(p.second);
        return v;
    };
    struct Case {
        const char* name;
        sqn::FxValues v;
        double model;
    };
    const auto m = sqn::cost::effectsModel();
    const std::vector<Case> cases = {
        {"chorus", values({{Fx::ChorusOn, 1}}), m.chorus},
        {"delay (stereo)", values({{Fx::DelayOn, 1}}), m.delay},
        {"delay (ping-pong)", values({{Fx::DelayOn, 1}, {Fx::DelayPingPong, 1}}), m.delayPingPong},
        {"reverb, quality low (4 lines)", values({{Fx::ReverbOn, 1}, {Fx::ReverbQuality, 0}}), m.reverb[0]},
        {"reverb, quality normal (8 lines)", values({{Fx::ReverbOn, 1}, {Fx::ReverbQuality, 1}}), m.reverb[1]},
        {"reverb, quality high (16 lines)", values({{Fx::ReverbOn, 1}, {Fx::ReverbQuality, 2}}), m.reverb[2]},
        {"all three (reverb normal)", values({{Fx::ChorusOn, 1}, {Fx::DelayOn, 1}, {Fx::ReverbOn, 1}}), m.chorus + m.delay + m.reverb[1]},
    };
    const int total = 48000 * 4, block = 128;
    std::vector<float> noiseL(static_cast<size_t>(total)), noiseR(noiseL.size()), l(noiseL.size()), r(noiseL.size());
    uint32_t x = 12345;
    for (size_t i = 0; i < noiseL.size(); ++i) {
        x = x * 1664525u + 1013904223u;
        noiseL[i] = static_cast<float>(static_cast<int32_t>(x)) * (0.1f / 2147483648.0f);
        x = x * 1664525u + 1013904223u;
        noiseR[i] = static_cast<float>(static_cast<int32_t>(x)) * (0.1f / 2147483648.0f);
    }
    std::printf("Effects (ns per output sample at 48 kHz, stereo; model value with safety factor in brackets):\n");
    for (const Case& c : cases) {
        double best = 1e30;
        for (int run = 0; run < 5; ++run) {
            sqn::EffectsChain chain;
            chain.prepare(48000.0);
            chain.setBpm(120.0);
            chain.setValues(c.v);
            l = noiseL;
            r = noiseR;
            const auto t0 = std::chrono::steady_clock::now();
            for (int at = 0; at < total; at += block) chain.process(l.data() + at, r.data() + at, block);
            const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / total;
            best = std::min(best, ns);
        }
        std::printf("  %-34s %7.1f   (model %.0f, %.2f x)\n", c.name, best, c.model, c.model / best);
    }
}

// The 16 stateful operators per slot cases of --functions (delays limited by memory).
sqn::PatchDef stateful16Patch(const std::string& label, const std::vector<sqn::Role>& roles, int os, const std::vector<int>& delays) {
    std::vector<sqn::SlotDef> slots;
    for (size_t i = 0; i < roles.size(); ++i) {
        const std::string leaf = i == 0 ? "t" : "s" + std::to_string(i);
        std::string f;
        auto add = [&](const std::string& op) { f += (f.empty() ? "" : " + ") + op; };
        for (int d = 0; d < delays[i]; ++d) add("delay(" + leaf + ", 0.00" + std::to_string(3 + d) + ")");
        const char* kinds[] = {"integ(%s)", "smooth(%s, 0.01)", "hold(%s, gate)"};
        for (int k = 0; 16 - delays[i] - k > 0; ++k) {
            char buf[64];
            std::snprintf(buf, sizeof buf, kinds[k % 3], leaf.c_str());
            add(buf);
        }
        sqn::SlotDef sd;
        sd.role = roles[i];
        sd.formula = "0.01 * (" + f + ")";
        if (roles[i] == sqn::Role::Shaper) sd.oversample = os;
        slots.push_back(sd);
    }
    return makePatch(label, slots);
}

void costCheck(const Options& o) {
    using sqn::Role;
    (void)o;
    struct Case {
        sqn::PatchDef def;
        std::string group;
    };
    std::vector<Case> cases;
    const std::vector<Role> real = {Role::Pitch, Role::Pitch, Role::Osc, Role::Shaper, Role::Amp, Role::Filter, Role::Gate, Role::Pitch};
    std::vector<Role> allShaper(8, Role::Shaper);
    allShaper[0] = Role::Osc;
    const std::vector<Role> allOsc(8, Role::Osc);
    struct W { const char* label; std::vector<Role> roles; bool expensive; int os; bool deep; };
    for (const W& w : {W{"worst: realistic mix, cheap, Shaper 4x", real, false, 4, false}, W{"worst: realistic mix, cheap, Shaper 8x", real, false, 8, false},
                       W{"worst: realistic mix, expensive, Shaper 4x", real, true, 4, false}, W{"worst: realistic mix, expensive, Shaper 8x", real, true, 8, false},
                       W{"worst: realistic mix, expensive, deepest, 4x", real, true, 4, true}, W{"worst: 8 Osc slots, cheap", allOsc, false, 1, false},
                       W{"worst: 8 Osc slots, expensive", allOsc, true, 1, false}, W{"worst: 1 Osc + 7 Shaper, cheap, 4x", allShaper, false, 4, false},
                       W{"worst: 1 Osc + 7 Shaper, expensive, 4x", allShaper, true, 4, false}, W{"worst: 1 Osc + 7 Shaper, expensive, 8x", allShaper, true, 8, false}})
        cases.push_back({limitPatch(w.label, w.roles, w.expensive, w.os, true, w.deep), "worst"});
    cases.push_back({stateful16Patch("worst: 16 stateful/slot, realistic mix, 4x", real, 4, {3, 3, 2, 2, 3, 3, 3, 3}), "worst"});
    cases.push_back({stateful16Patch("worst: 16 stateful/slot, 8 Osc slots", allOsc, 1, {1, 1, 1, 1, 1, 0, 0, 0}), "worst"});
    cases.push_back({stateful16Patch("worst: 16 stateful/slot, 1 Osc + 7 Shaper 2x", allShaper, 2, {1, 1, 1, 0, 0, 0, 0, 0}), "worst"});
    for (const auto& ref : sqn::referencePatches()) {
        sqn::PatchDef d = ref;
        d.skipCostRejection = true;
        cases.push_back({d, "reference"});
    }
    {
        auto pad8 = sqn::padPatch();
        pad8.name = "pad, unison 8";
        pad8.unison = 8;
        pad8.skipCostRejection = true;
        cases.push_back({pad8, "reference"});
        auto bass8 = sqn::bassPatch();
        bass8.name = "bass, Shaper 8x";
        bass8.slots[3].oversample = 8;
        bass8.skipCostRejection = true;
        cases.push_back({bass8, "reference"});
    }
    // Typical user patches between "reference" and "worst case".
    {
        sqn::PatchDef fm = makePatch("fm: 2 Osc (FM), 4x Shaper, filter, unison 4", {
            {Role::Pitch, "0.05 * sin(tau * 5 * t)"}, {Role::Amp, "exp(-t * 3)"},
            {Role::Osc, "sin(tau * ph)", 0}, {Role::Osc, "sin(tau * (ph + 2.0 * s3))", 0},
            {Role::Shaper, "tanh(k1 * s4) + 0.2 * sin(tau * 2 * s3)", -1, 4, true}, {Role::Filter, "k2 + 12 * exp(-t * 4)"}});
        fm.unison = 4; fm.unisonDetuneCents = 12.0f; fm.unisonWidth = 0.7f;
        cases.push_back({fm, "user"});
        sqn::PatchDef pw = makePatch("pow-heavy: 6 pow in Osc, 2x Shaper with 3 pow", {
            {Role::Osc, "pow(abs(sin(tau * ph)), 0.5 + k1) + pow(ph, 2.0) + pow(ph + 0.5, 3.0) + pow(1.0 - ph, k2) + pow(ph, 1.5) + pow(abs(sin(tau * ph)), 2.5)"},
            {Role::Shaper, "tanh(pow(abs(s1) + 0.1, 0.7) * k3 + pow(abs(s1), 1.3) + pow(abs(s1) + 0.2, 0.9))", -1, 2, true}});
        cases.push_back({pw, "user"});
        sqn::PatchDef st = makePatch("stateful: smooth + integ + delay in Osc/Shaper 2x", {
            {Role::Osc, "sin1(ph) + 0.3 * smooth(sin1(ph * 2), 0.002) + 0.1 * delay(sin1(ph), 0.004) + 0.01 * integ(sin1(ph))"},
            {Role::Shaper, "tanh(2 * s1 + smooth(s1, 0.001))", -1, 2, true}, {Role::Filter, "30 + 10 * smooth(gate, 0.05)"}, {Role::Amp, "hold(1, gate)"}});
        cases.push_back({st, "user"});
        sqn::PatchDef eight = makePatch("8x oversampled drive", {{Role::Osc, "sin1(ph) + 0.5 * sin1(ph * 3)"}, {Role::Shaper, "tanh(20 * s1)", -1, 8, true}, {Role::Amp, "1"}});
        cases.push_back({eight, "user"});
        for (const int calls : {1, 2}) {  // the most expensive operator of language version 2
            std::vector<sqn::SlotDef> sl = {{Role::Osc, "lorenz(2000)"}};
            if (calls == 2) sl.push_back({Role::Shaper, "0.5 * s1 + 0.5 * lorenz(1700)", -1, 1, false});
            cases.push_back({makePatch("lorenz: " + std::to_string(calls) + " call(s) at audio rate", sl)});
        }
        cases.push_back({makePatch("band-limited waves: 6 calls", {
            {Role::Osc, "0.2 * blsaw(ph) + 0.2 * blsqr(ph, 0.3) + 0.2 * bltri(ph) + 0.2 * blsaw(frac(2 * ph))"},
            {Role::Shaper, "0.5 * s1 + 0.2 * blsqr(phasor(110), 0.2) + 0.2 * blsaw(phasor(55))", -1, 1, false}})});
        cases.push_back({makePatch("band-limited waves in a 4x shaper", {
            {Role::Osc, "blsaw(ph)"}, {Role::Shaper, "0.5 * s1 + 0.3 * blsqr(phasor(220), 0.3) + 0.2 * blsaw(phasor(331))", -1, 4, false}})});
        cases.push_back({makePatch("noise, pink, randstep, logistic, phasor", {
            {Role::Osc, "0.3 * noise() + pink() + 0.2 * randstep(9000) + 0.1 * logistic(3.9, 7000) + 0.1 * sin1(phasor(freq * 1.41))"},
            {Role::Amp, "clamp(0.5 + lorenz(3) + randstep(8), 0, 1)"}, {Role::Filter, "12 * logistic(3.8, 6) + 12 * lorenz(1)"}})});
    }

    std::printf("Cost rule check: estimate (model ns per voice and sample, with safety factor %.2f) against the real engine,\n", sqn::cost::model().safety);
    std::printf("32 voices, own math, block mode, cost limit off; measured = lowest of 5 medians of 9 runs (idle reference core; the highest is shown). ratio = estimate / measured (must be >= 1).\n");
    std::printf("max voices: from the estimate. load@max: measured load in %% of one core at that many voices (budget %.0f %%).\n\n", sqn::cost::kBudgetFraction * 100.0);
    std::printf("%-50s %9s %9s %9s %6s %5s %9s\n", "case", "estimate", "measured", "(highest)", "ratio", "max", "load@max");
    double minRatio = 1e9;
    for (const Case& c : cases) {
        const auto comp = sqn::compilePatch(c.def);
        if (!comp.patch) {
            std::fprintf(stderr, "case %s does not compile: slot %d: %s\n", c.def.name.c_str(), comp.errors[0].slot + 1, comp.errors[0].diag.message.c_str());
            std::exit(1);
        }
        const auto est = sqn::cost::estimate(*comp.patch);
        // The machine is shared with other work (a DAW, builds): five separate measurements (each a median of 9 runs). The
        // lowest counts, because the budget is defined for an otherwise idle reference core and interference only adds time
        // (same rule as "best of 3" in --worst-case); the highest is shown to see the spread.
        double ns = 1e30, nsHigh = 0;
        for (int rep = 0; rep < 5; ++rep) {
            const double v = measureNs(c.def);
            ns = std::min(ns, v);
            nsHigh = std::max(nsHigh, v);
        }
        const int maxV = std::max(1, est.maxVoices);
        double atMax = maxV == 32 ? ns : 1e30;
        for (int rep = 0; rep < 5 && maxV != 32; ++rep) atMax = std::min(atMax, measureNs(c.def, maxV, 7));
        const double load = 100.0 * atMax * maxV / (1e9 / 48000.0);
        minRatio = std::min(minRatio, est.perVoice / ns);
        std::printf("%-50s %9.1f %9.1f %9.1f %6.2f %5s %8.1f%%%s\n", c.def.name.c_str(), est.perVoice, ns, nsHigh, est.perVoice / ns,
                    est.rejected ? "rej." : std::to_string(est.maxVoices).c_str(), load, est.perVoice < ns ? "   UNDER-PREDICTED" : "");
        std::fflush(stdout);
    }
    std::printf("\nlowest ratio %.2f\n", minRatio);
}

// ---- --files: whole sounds (.sqnpatch: effects, unison, polyphony, cost limit, limiter) as the product plays them

struct FileRun {
    int cap = 0, polyphony = 0, unison = 1, active = 0, over = 0, nonFinite = 0;
    double costNs = 0, fxNs = 0, mean = 0, p99 = 0, max = 0, peakDb = -999, ceilingDb = -1;  // load in % of the block length
};

// `voices` voices held (or what the voice limit of the sound allows) for o.seconds, from the note-on. False: not loadable.
bool runFile(const sqn::Document& source, int voices, const Options& o, FileRun& r) {
    sqn::Document d = source;
    d.settings[static_cast<size_t>(sqn::Setting::Polyphony)] = voices;
    sqn::PatchExchange exchange;
    sqn::Synth synth;
    sqn::Session session{&exchange};
    session.setSampleRate(o.sampleRate);
    synth.prepare(o.sampleRate);
    synth.attachExchange(&exchange);
    session.setSynth(&synth);
    session.load(d);
    if (!session.status().published) return false;
    const auto& cost = session.status().cost;
    r.cap = cost.maxVoices;
    r.costNs = cost.costPerVoice;
    sqn::FxValues fx{};
    for (int i = 0; i < sqn::kFxCount; ++i)
        fx[static_cast<size_t>(i)] = static_cast<float>(sqn::effectiveSetting(d, sqn::settingOf(static_cast<sqn::Fx>(i))));
    r.fxNs = sqn::cost::effectsNs(fx);
    r.polyphony = static_cast<int>(source.setting(sqn::Setting::Polyphony));
    r.unison = static_cast<int>(sqn::effectiveSetting(d, sqn::Setting::Unison));
    r.ceilingDb = d.setting(sqn::Setting::Limiter) >= 0.5 ? d.setting(sqn::Setting::LimiterCeilingDb) : 999.0;

    std::vector<float> left(static_cast<size_t>(o.blockSize)), right(static_cast<size_t>(o.blockSize));
    synth.process(left.data(), right.data(), o.blockSize);  // picks the patch up
    const bool mono = d.setting(sqn::Setting::VoiceMode) >= 0.5;
    const int wanted = mono ? 1 : std::max(1, std::min(voices, r.cap));
    const int notes = std::max(1, wanted / std::max(1, r.unison));
    for (int i = 0; i < notes; ++i) synth.noteOn(36 + (i * 7) % 48, 0.8f);

    const int blocks = std::max(10, static_cast<int>(o.seconds * o.sampleRate / o.blockSize));
    const double budgetUs = 1e6 * o.blockSize / o.sampleRate;
    std::vector<double> times(static_cast<size_t>(blocks));
    double peak = 0;
    for (int b = 0; b < blocks; ++b) {
        const auto t0 = std::chrono::steady_clock::now();
        synth.process(left.data(), right.data(), o.blockSize);
        const auto t1 = std::chrono::steady_clock::now();
        times[static_cast<size_t>(b)] = std::chrono::duration<double, std::micro>(t1 - t0).count() / budgetUs * 100.0;
        for (int i = 0; i < o.blockSize; ++i) {
            const float a = left[static_cast<size_t>(i)], c = right[static_cast<size_t>(i)];
            if (!std::isfinite(a) || !std::isfinite(c)) ++r.nonFinite;
            else peak = std::max(peak, static_cast<double>(std::max(std::fabs(a), std::fabs(c))));
        }
        if (b == std::min(blocks - 1, 8)) r.active = synth.activeVoices();
    }
    for (double t : times) r.mean += t / blocks, r.over += t > 100.0 ? 1 : 0;
    std::sort(times.begin(), times.end());
    r.p99 = times[static_cast<size_t>(0.99 * (blocks - 1))];
    r.max = times.back();
    r.peakDb = peak > 0 ? 20.0 * std::log10(peak) : -999.0;
    return true;
}

// --burst: o.burst note-ons at sample 0 of one block, timed together with their start. r.mean = that block, r.max = the slower
// of it and the two blocks after it (the 2 ms fades of yielded voices end there), r.active = voices after the first block.
bool runBurst(const sqn::Document& source, int voices, const Options& o, FileRun& r) {
    sqn::Document d = source;
    d.settings[static_cast<size_t>(sqn::Setting::Polyphony)] = voices;
    sqn::PatchExchange exchange;
    sqn::Synth synth;
    sqn::Session session{&exchange};
    session.setSampleRate(o.sampleRate);
    synth.prepare(o.sampleRate);
    synth.attachExchange(&exchange);
    session.setSynth(&synth);
    session.load(d);
    if (!session.status().published) return false;
    std::vector<float> left(static_cast<size_t>(o.blockSize)), right(static_cast<size_t>(o.blockSize));
    synth.process(left.data(), right.data(), o.blockSize);  // picks the patch up
    std::vector<sqn::MidiEvent> ev(static_cast<size_t>(o.burst));
    for (int i = 0; i < o.burst; ++i) {
        auto& e = ev[static_cast<size_t>(i)];
        e.type = sqn::MidiEvent::Type::NoteOn;
        e.note = 36 + (i * 7) % 48;
        e.value = 0.8f;
    }
    const double budgetUs = 1e6 * o.blockSize / o.sampleRate;
    for (int b = 0; b < 3; ++b) {
        const auto t0 = std::chrono::steady_clock::now();
        synth.process(left.data(), right.data(), o.blockSize, nullptr, ev.data(), b == 0 ? o.burst : 0);
        const auto t1 = std::chrono::steady_clock::now();
        const double load = std::chrono::duration<double, std::micro>(t1 - t0).count() / budgetUs * 100.0;
        if (b == 0) r.mean = load, r.active = synth.activeVoices();
        r.max = std::max(r.max, load);
    }
    return true;
}

// List file: one "label<TAB>path" per line. Output: CSV (stdout, or --csv).
int measureFiles(const Options& o) {
    std::ifstream list(o.files);
    if (!list) { std::fprintf(stderr, "cannot read %s\n", o.files.c_str()); return 2; }
    std::ofstream csv;
    if (!o.csv.empty()) csv.open(o.csv);
    std::ostream& out = o.csv.empty() ? std::cout : csv;
    out << "label,sample_rate,block,voices,cap,polyphony,unison,active,cost_ns,fx_ns,predicted_percent,mean_percent,p99_percent,"
           "max_percent,blocks_over_100,non_finite,peak_db,ceiling_db\n";
    int failed = 0;
    for (std::string line; std::getline(list, line);) {
        const size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        const std::string label = line.substr(0, tab), path = line.substr(tab + 1);
        std::ifstream f(path, std::ios::binary);
        std::stringstream bytes;
        bytes << f.rdbuf();
        const sqn::ParseResult parsed = sqn::parsePatch(bytes.str());
        if (!f || !parsed.ok) { std::fprintf(stderr, "%s: not loaded\n", label.c_str()); ++failed; continue; }
        for (int v : o.voices) {
            if (o.burst > 0) {
                std::vector<double> first, worst;
                int active = 0;
                for (int i = 0; i < o.repeat; ++i) {
                    FileRun r;
                    if (!runBurst(parsed.doc, v, o, r)) break;
                    first.push_back(r.mean);
                    worst.push_back(r.max);
                    active = r.active;
                }
                if (first.empty()) { std::fprintf(stderr, "%s: patch not published\n", label.c_str()); ++failed; break; }
                std::sort(first.begin(), first.end());
                std::sort(worst.begin(), worst.end());
                out << "burst," << label << ',' << o.sampleRate << ',' << o.blockSize << ',' << o.burst << ',' << v << ',' << active << ','
                    << first[first.size() / 2] << ',' << worst[worst.size() / 2] << '\n';
                continue;
            }
            FileRun best;
            bool ok = true;
            for (int i = 0; i < o.repeat && ok; ++i) {  // best of N: a preempted block is the machine, not the sound
                FileRun r;
                ok = runFile(parsed.doc, v, o, r);
                if (!ok) break;
                if (i == 0) best = r;
                else {
                    best.mean = std::min(best.mean, r.mean);
                    best.p99 = std::min(best.p99, r.p99);
                    best.max = std::min(best.max, r.max);
                    best.over = std::min(best.over, r.over);
                }
            }
            if (!ok) { std::fprintf(stderr, "%s: patch not published\n", label.c_str()); ++failed; break; }
            const double predicted = (best.costNs * best.active + best.fxNs) * o.sampleRate / 1e7;
            out << label << ',' << o.sampleRate << ',' << o.blockSize << ',' << v << ',' << best.cap << ',' << best.polyphony << ','
                << best.unison << ',' << best.active << ',' << best.costNs << ',' << best.fxNs << ',' << predicted << ',' << best.mean
                << ',' << best.p99 << ',' << best.max << ',' << best.over << ',' << best.nonFinite << ',' << best.peakDb << ','
                << best.ceilingDb << '\n';
            out.flush();
        }
    }
    return failed == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parseArgs(argc, argv, o)) return 2;
    if (!o.files.empty()) return measureFiles(o);
    if (o.alias) {
        aliasTable();
        return 0;
    }
    if (o.costMode) {
        if (o.costMode & 1) costOps();
        if (o.costMode & 2) { std::printf("\n"); costStructure(); }
        if (o.costMode & 4) { std::printf("\n"); costCheck(o); }
        if (o.costMode & 8) costNodes();
        if (o.costMode & 16) costEffects();
        return 0;
    }
    if (o.functions) {
        functionCosts(o);
        return 0;
    }
    if (o.worstCase) {
        worstCase(o);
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
        if (o.unison > 0) {
            variant.unison = o.unison;
            if (o.unison > 1 && variant.unisonWidth == 0.0f) variant.unisonWidth = 0.8f, variant.unisonDetuneCents = 14.0f;
        }
        for (auto& s : variant.slots)
            if (s.role == sqn::Role::Shaper) {
                if (osv > 0) s.oversample = osv;
                if (o.adaa >= 0) s.adaa = o.adaa != 0;
            }
        const sqn::PatchDef* def = &variant;
        auto info = sqn::compilePatch(*def);
        std::string label;
        for (const auto& s : variant.slots)
            if (s.role == sqn::Role::Shaper) label += " [shaper: oversampling " + std::to_string(1 << info.patch->slots[static_cast<size_t>(&s - variant.slots.data())].osLog2) + "x" + (s.oversample == 0 ? " (automatic)" : "") + ", ADAA " + (s.adaa ? "on" : "off") + "]";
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
