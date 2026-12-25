// Shared by the deterministic fuzz run (sqn_fuzz_run, ctest) and the libFuzzer harness.
//
// Invariants checked for every input (the source text is untrusted: it will come from the MCP server):
//   - no crash, hang, UB or unbounded memory (the sanitizer builds watch this; a time limit watches hangs),
//   - a rejected formula gives exactly one well-formed Diagnostic whose ID is in the catalogue,
//   - an accepted formula runs in both executors with bit-identical results, with both math libraries,
//   - an accepted patch renders without NaN or infinity at the output, and the output does not depend on how
//     process() calls are split,
//   - a random sequence of host and MIDI events (note on/off in all three voice modes, mode switches, pitch bend, all
//     notes off, polyphony, glide, tuning, unison, knobs, macros, morph and XY positions, patch swaps, odd transport info,
//     block sizes 0..2000) gives finite output below the limiter ceiling, never more voices than the pool, and the same
//     bits when the same sequence is played twice (checkEvents).
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "sqn/blocks.h"
#include "sqn/engine.h"
#include "sqn/exec.h"
#include "sqn/formula.h"
#include "sqn/patch_file.h"
#include "sqn/session.h"

namespace sqn::fuzz {

// ---------------------------------------------------------------- random numbers (same sequence everywhere)

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {}
    uint64_t next() {  // splitmix64
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    uint32_t below(uint32_t n) { return n == 0 ? 0 : static_cast<uint32_t>(next() % n); }
    bool chance(uint32_t percent) { return below(100) < percent; }
    double unit() { return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0); }
    template <class T, size_t N>
    const T& pick(const T (&a)[N]) { return a[below(static_cast<uint32_t>(N))]; }
};

// ---------------------------------------------------------------- failure reporting

struct Report {
    int failures = 0;
    bool abortOnFailure = false;  // libFuzzer: stop at the first failure so it saves the input
};

inline std::string escape(const std::string& s) {
    std::string out;
    char buf[8];
    for (const char ch : s) {
        const auto c = static_cast<unsigned char>(ch);
        if (c >= 0x20 && c < 0x7f && c != '\\' && c != '"') out += static_cast<char>(c);
        else {
            std::snprintf(buf, sizeof buf, "\\x%02x", c);
            out += buf;
        }
        if (out.size() > 600) return out + "...";
    }
    return out;
}

inline void fail(Report& rep, const char* what, const std::string& input) {
    ++rep.failures;
    if (rep.failures <= 20) std::printf("FUZZ FAIL: %s\n  input (%zu bytes): \"%s\"\n", what, input.size(), escape(input).c_str());
    if (rep.abortOnFailure) {
        std::fflush(stdout);  // abort() does not flush: without this the CI log lacks the reason and the input
        std::abort();
    }
}

// ---------------------------------------------------------------- formula generator (structure aware)

struct GenOptions {
    int slotIndex = kNumSlots;  // slots s1..s{slotIndex} are readable
    bool errors = false;        // sprinkle deliberate mistakes (otherwise ph, x and slot reads follow the role rules)
    bool allowPh = true;        // ph only in Osc slots
    bool allowX = true;         // x only in Shaper slots
    int maxDepth = 8;
};

class Gen {
public:
    explicit Gen(Rng& rng) : r_(rng) {}

    std::string formula(const GenOptions& o) {
        o_ = o;
        return expr(0);
    }

private:
    Rng& r_;
    GenOptions o_;

    std::string number() {
        static const char* kNums[] = {"0",     "1",      "2",     "0.5",       "0.001",   "100",     "1000000", "0.0",       "12.75",   "3.14159",
                                      "1e-30", "1e30",   "2.5e-1", "1E+3",     "9999999999", "0.00000001", "3e38", "1e-45",   "0000.5", "007"};
        if (r_.chance(70)) return r_.pick(kNums);
        char buf[48];
        std::snprintf(buf, sizeof buf, "%.*f", static_cast<int>(r_.below(6)), (r_.unit() - 0.5) * std::pow(10.0, static_cast<double>(r_.below(8)) - 3.0));
        std::string s = buf;
        return s[0] == '-' ? s.substr(1) : s;
    }

    std::string input() {
        const uint32_t k = r_.below(100);
        if (k < 30) {
            static const char* kIn[] = {"t", "t_off", "gate", "beat", "beat_frac", "bar", "ph", "x", "note", "vel", "freq", "sr", "pi", "tau", "phi", "e", "xy_x", "xy_y"};
            const std::string n = r_.pick(kIn);
            if (!o_.errors && ((n == "ph" && !o_.allowPh) || (n == "x" && !o_.allowX))) return "t";
            return n;
        }
        if (k < 55) return "k" + std::to_string(1 + r_.below(64));
        if (k < 65) return "m" + std::to_string(1 + r_.below(8));
        if (o_.slotIndex > 0 && (k < 75 || !o_.errors)) return "s" + std::to_string(1 + r_.below(static_cast<uint32_t>(o_.slotIndex)));
        return o_.errors ? "s" + std::to_string(1 + r_.below(8)) : "t";
    }

    std::string atom() { return r_.chance(45) ? number() : input(); }

    std::string call(int depth) {
        const FunctionSig f = functionAt(static_cast<int>(r_.below(static_cast<uint32_t>(functionCount()))));
        int arity = f.arity;
        if (o_.errors && r_.chance(20)) arity = static_cast<int>(r_.below(5));
        std::string s = f.name;
        s += "(";
        for (int i = 0; i < arity; ++i) s += (i ? ", " : "") + expr(depth + 1);
        return s + ")";
    }

    std::string expr(int depth) {
        if (depth >= o_.maxDepth) return atom();
        const uint32_t k = r_.below(100);
        if (k < 22) return atom();
        if (k < 50) return call(depth);
        if (k < 62) {
            static const char* kOps[] = {"+", "-", "*", "/", "%", "^"};
            return expr(depth + 1) + " " + r_.pick(kOps) + " " + expr(depth + 1);
        }
        if (k < 70) {
            static const char* kCmp[] = {"<", "<=", ">", ">=", "==", "!="};
            const std::string c = expr(depth + 1) + " " + r_.pick(kCmp) + " " + expr(depth + 1);
            return o_.errors && r_.chance(20) ? c + " < " + expr(depth + 1) : "(" + c + ")";  // chained comparison is an error
        }
        if (k < 78) return "-" + expr(depth + 1);
        if (k < 92) return "(" + expr(depth + 1) + ")";
        // Operators with state, nested and combined (at most 16 per slot is the rule; exceeding it is an error case).
        static const char* kState[] = {"integ(", "smooth(", "hold(", "delay(", "randstep(", "lorenz(", "phasor(", "logistic(", "blsaw(", "bltri(", "blsqr("};
        const char* st = r_.pick(kState);
        std::string s = st;
        s += expr(depth + 1);
        const std::string name = st;
        if (name == "smooth(" || name == "hold(" || name == "delay(" || name == "logistic(" || name == "blsqr(") s += ", " + (r_.chance(60) ? number() : expr(depth + 1));
        return s + ")";
    }
};

// ---------------------------------------------------------------- byte-level mutations

inline std::string mutate(Rng& r, std::string s, const std::vector<std::string>& seeds) {
    static const char kInteresting[] = "()+-*/%^<>=!,. \t\n\r_0123456789tkmsx";
    const int rounds = 1 + static_cast<int>(r.below(4));
    for (int i = 0; i < rounds; ++i) {
        switch (r.below(11)) {
            case 0:  // flip a byte
                if (!s.empty()) s[r.below(static_cast<uint32_t>(s.size()))] = static_cast<char>(r.below(256));
                break;
            case 1:  // insert any byte (NUL, control, invalid UTF-8)
                s.insert(s.begin() + r.below(static_cast<uint32_t>(s.size() + 1)), static_cast<char>(r.below(256)));
                break;
            case 2:  // insert a syntax character
                s.insert(s.begin() + r.below(static_cast<uint32_t>(s.size() + 1)), kInteresting[r.below(sizeof kInteresting - 1)]);
                break;
            case 3:  // delete a range
                if (!s.empty()) {
                    const uint32_t a = r.below(static_cast<uint32_t>(s.size()));
                    s.erase(a, r.below(8) + 1);
                }
                break;
            case 4:  // duplicate a range
                if (!s.empty()) {
                    const uint32_t a = r.below(static_cast<uint32_t>(s.size()));
                    const std::string part = s.substr(a, r.below(16) + 1);
                    s.insert(r.below(static_cast<uint32_t>(s.size() + 1)), part);
                }
                break;
            case 5:  // truncate
                s.resize(r.below(static_cast<uint32_t>(s.size() + 1)));
                break;
            case 6:  // splice another seed
                if (!seeds.empty()) {
                    const std::string& o = seeds[r.below(static_cast<uint32_t>(seeds.size()))];
                    s = s.substr(0, r.below(static_cast<uint32_t>(s.size() + 1))) + o.substr(r.below(static_cast<uint32_t>(o.size() + 1)));
                }
                break;
            case 7: {  // repeat a chunk many times (deep nesting, long chains, limit boundaries)
                static const char* kChunks[] = {"(", ")", "-", "+t", "sin(", "^2", "integ(", "delay(t, ", "t+", "1,", "!", "k1*", "--", "(1+", "noise()+", "pink()*", "logistic(4, ", "lorenz(", "blsaw(", "blsqr(ph, "};
                const std::string chunk = r.pick(kChunks);
                const uint32_t n = r.chance(50) ? r.below(60) : 1 + r.below(700);
                std::string rep;
                for (uint32_t k = 0; k < n; ++k) rep += chunk;
                s.insert(r.below(static_cast<uint32_t>(s.size() + 1)), rep);
                break;
            }
            case 8: {  // invalid / overlong UTF-8 sequences (braces: MSVC rejects a jump past the initialisation)
                static const char* kUtf[] = {"\xC3\xA4", "\xC0\x80", "\xE2\x82", "\xF0\x9F\x98\x80", "\xFF\xFE", "\xED\xA0\x80", "\xC3", "\x80"};
                s.insert(r.below(static_cast<uint32_t>(s.size() + 1)), r.pick(kUtf));
                break;
            }
            case 9:  // NUL in the middle
                s.insert(r.below(static_cast<uint32_t>(s.size() + 1)), std::string(1 + r.below(3), '\0'));
                break;
            default:  // swap two bytes
                if (s.size() > 1) std::swap(s[r.below(static_cast<uint32_t>(s.size()))], s[r.below(static_cast<uint32_t>(s.size()))]);
                break;
        }
    }
    return s;
}

// ---------------------------------------------------------------- checks

struct Stats {
    uint64_t blocks = 0, blocksOk = 0, inserted = 0, compiled = 0, accepted = 0, rejected = 0, executed = 0, patches = 0, patchesOk = 0, rendered = 0, eventRuns = 0, files = 0, filesOk = 0, roundTrips = 0;
    double slowestMs = 0;
    std::string slowest;
};

inline bool catalogued(const std::string& code) {
    for (const ErrorInfo& e : kErrorCatalog)
        if (code == e.code) return true;
    return false;
}

inline void checkDiagnostic(Report& rep, const Diagnostic& d, const std::string& source, bool patchLevel = false) {
    const ErrorInfo& info = errorInfo(d.id);
    if (!catalogued(d.code) || d.code != info.code) fail(rep, "diagnostic code not in the catalogue", source);
    size_t params = *info.params ? 1 : 0;
    for (const char* c = info.params; *c; ++c) params += *c == '|';
    if (d.args.size() != params) fail(rep, "diagnostic args do not match the catalogue params", source);
    bool braceArg = false;  // an argument may itself be '{' (wrong bracket kind)
    for (const std::string& a : d.args) braceArg |= a.find('{') != std::string::npos;
    if (d.message.empty() || (!braceArg && d.message.find('{') != std::string::npos)) fail(rep, "diagnostic message not rendered", source);
    if (d.length < 1) fail(rep, "diagnostic length < 1", source);
    if (!patchLevel && (d.pos < 0 || d.pos > static_cast<int>(source.size()))) fail(rep, "diagnostic position outside the source", source);
    if (!patchLevel && d.pos + d.length > static_cast<int>(source.size()) + 1 && d.pos != 0) fail(rep, "diagnostic range outside the source", source);
}

// Random input buffers, finite but nasty: zeros, denormals, huge values, negative values.
struct RuntimeBuffers {
    std::vector<float> in = std::vector<float>(static_cast<size_t>(kNumInputs) * kMaxBlock);
    std::vector<float> scratch = std::vector<float>(static_cast<size_t>(kMaxTemps) * kMaxBlock);
    std::vector<float> outA = std::vector<float>(kMaxBlock), outB = std::vector<float>(kMaxBlock);

    void fill(Rng& r) {
        static const float kV[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e-38f, 1e-45f, -1e-40f, 1e30f, -1e30f, 3.0e38f, -3.0e38f, 60.0f, 0.001f, 440.0f, 48000.0f, 127.0f};
        for (int id = 0; id < kNumInputs; ++id) {
            float* p = in.data() + static_cast<size_t>(id) * kMaxBlock;
            const uint32_t mode = r.below(4);
            const float base = r.pick(kV);
            for (int i = 0; i < kMaxBlock; ++i) {
                if (mode == 0) p[i] = base;
                else if (mode == 1) p[i] = base + static_cast<float>(i) * 0.013f;
                else if (mode == 2) p[i] = static_cast<float>((r.unit() - 0.5) * 20.0);
                else p[i] = r.pick(kV);
            }
        }
    }
    ExecContext ctx(double dt) {
        ExecContext c;
        for (int id = 0; id < kNumInputs; ++id) c.inputs[id] = in.data() + static_cast<size_t>(id) * kMaxBlock;
        c.scratch = scratch.data();
        c.dt = dt;
        return c;
    }
};

inline void runProgram(Report& rep, Stats& st, Rng& r, RuntimeBuffers& buf, const Program& prog, const std::string& source) {
    buf.fill(r);
    static const double kDt[] = {1.0 / 44100, 1.0 / 48000, 1.0 / 192000, 1.0 / 32, 1.0 / 1500};
    const double dt = r.pick(kDt);
    const int n = r.chance(50) ? kMaxBlock : 1 + static_cast<int>(r.below(kMaxBlock));
    for (MathKind m : {MathKind::Std, MathKind::Sqn}) {
        // Fresh state for both runs, so stateful operators start identically.
        std::vector<OpState> opsA(kMaxStateful), opsB(kMaxStateful);
        AdaaState adaaA, adaaB;
        execute(prog, buf.ctx(dt), n, buf.outA.data(), EvalMode::Block, m, &adaaA, opsA.data());
        execute(prog, buf.ctx(dt), n, buf.outB.data(), EvalMode::PerSample, m, &adaaB, opsB.data());
        if (std::memcmp(buf.outA.data(), buf.outB.data(), static_cast<size_t>(n) * sizeof(float)) != 0)
            fail(rep, "executors differ (block vs per-sample)", source);
    }
    ++st.executed;
}

inline void checkFormula(Report& rep, Stats& st, Rng& r, RuntimeBuffers& buf, const std::string& source, const CompileOptions& opt, bool execute_ = true) {
    const auto t0 = std::chrono::steady_clock::now();
    const CompileResult res = compileFormula(source, opt);
    ++st.compiled;
    if (res.ok) {
        ++st.accepted;
        if (!res.errors.empty()) fail(rep, "ok result with errors", source);
        if (res.program.numTemps > kMaxTemps || res.program.numOperands() > kMaxOperands) fail(rep, "program exceeds operand limits", source);
        if (res.program.code.empty()) fail(rep, "empty program", source);
        if (execute_) runProgram(rep, st, r, buf, res.program, source);
    } else {
        ++st.rejected;
        if (res.errors.size() != 1) fail(rep, "rejected formula without exactly one diagnostic", source);
        for (const Diagnostic& d : res.errors) checkDiagnostic(rep, d, source);
        if (!res.program.code.empty()) fail(rep, "rejected formula left a program", source);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (ms > st.slowestMs) {
        st.slowestMs = ms;
        st.slowest = source.substr(0, 80);
    }
    if (ms > 2000.0) fail(rep, "formula took more than 2 s (hang?)", source);
}

// ---------------------------------------------------------------- patches and rendering

inline Role randomRole(Rng& r) { return static_cast<Role>(r.below(6)); }  // Role has 6 members used by the engine

inline std::string describe(const PatchDef& p) {
    std::string s = "patch";
    for (const SlotDef& d : p.slots) s += " | role " + std::to_string(static_cast<int>(d.role)) + " src " + std::to_string(d.pitchSource) + " os " + std::to_string(d.oversample) + ": " + d.formula;
    for (size_t i = 0; i < p.morphs.size(); ++i) {
        const MorphDef& m = p.morphs[i];
        if (m.present)
            s += " | morph" + std::to_string(i + 1) + " " + (m.a.morph ? "m" : "s") + std::to_string(m.a.index) + "," + (m.b.morph ? "m" : "s") + std::to_string(m.b.index) + (m.method == NodeMethod::Params ? " params" : " cross") +
                 " mix " + std::to_string(static_cast<int>(m.mix)) + " ctl '" + m.control + "'";
    }
    if (p.xy.corners) s += " | xy corners " + std::to_string(p.xy.corner[0].index) + "," + std::to_string(p.xy.corner[1].index) + "," + std::to_string(p.xy.corner[2].index) + "," + std::to_string(p.xy.corner[3].index);
    return s;
}

struct NoteEvent {
    int at;  // sample position
    int kind;  // 0 noteOn, 1 noteOff, 2 allNotesOff, 3 macro, 4 morph position, 5 pad position
    int a;
    float b;
};

// Plays `events` and renders `total` samples; `blockSeed` decides how the samples are split into process() calls
// (events always fall on a call boundary). Returns the left and right channel.
inline void render(Synth& s, const std::vector<NoteEvent>& events, int total, uint64_t blockSeed, std::vector<float>& left, std::vector<float>& right) {
    Rng br(blockSeed);
    left.assign(static_cast<size_t>(total), 0.0f);
    right.assign(static_cast<size_t>(total), 0.0f);
    size_t next = 0;
    int pos = 0;
    while (pos < total) {
        while (next < events.size() && events[next].at <= pos) {
            const NoteEvent& e = events[next++];
            if (e.kind == 0) s.noteOn(e.a, e.b);
            else if (e.kind == 1) s.noteOff(e.a);
            else if (e.kind == 2) s.allNotesOff();
            else if (e.kind == 3) s.setMacro(e.a, e.b);
            else if (e.kind == 4) s.setMorph(e.a, e.b);
            else s.setXy(e.a, e.b);
        }
        int n = blockSeed == 0 ? 128 : 1 + static_cast<int>(br.below(blockSeed % 2 ? 700 : 96));
        n = std::min(n, total - pos);
        if (next < events.size()) n = std::min(n, std::max(1, events[next].at - pos));
        s.process(left.data() + pos, right.data() + pos, n);
        pos += n;
    }
}

inline bool allFinite(const std::vector<float>& v) {
    for (float x : v)
        if (!(x - x == 0.0f)) return false;
    return true;
}

// Compiles `def`; if it is accepted, plays random notes and checks the output.
inline void checkPatch(Report& rep, Stats& st, Rng& r, const PatchDef& def, bool checkSplit) {
    ++st.patches;
    const PatchCompileResult res = compilePatch(def);
    if (!res.patch) {
        if (res.errors.empty()) fail(rep, "patch rejected without errors", describe(def));
        for (const SlotError& e : res.errors) checkDiagnostic(rep, e.diag, describe(def), true);
        return;
    }
    if (!res.errors.empty()) fail(rep, "patch accepted with errors", describe(def));
    ++st.patchesOk;

    static const double kRates[] = {44100.0, 48000.0, 96000.0};
    const double rate = r.pick(kRates);
    std::vector<NoteEvent> events;
    const int total = 2048 + static_cast<int>(r.below(6000));
    const int numEvents = 1 + static_cast<int>(r.below(12));
    for (int i = 0; i < numEvents; ++i) {
        NoteEvent e;
        e.at = static_cast<int>(r.below(static_cast<uint32_t>(total)));
        const uint32_t k = r.below(10);
        e.kind = k < 5 ? 0 : (k < 8 ? 1 : (k < 9 ? 2 : 3));
        if (e.kind == 3 && r.chance(60)) e.kind = 4 + static_cast<int>(r.below(2));  // morph or pad position
        e.a = e.kind >= 3 ? static_cast<int>(r.below(12)) - 2 : static_cast<int>(r.below(150)) - 10;  // out-of-range notes and macro indices on purpose
        static const float kF[] = {0.0f, 1.0f, 0.5f, -1.0f, 2.0f, 1e30f, -1e30f, 100.0f, 0.001f};
        e.b = e.kind == 0 ? static_cast<float>(r.unit() * 1.5 - 0.25) : r.pick(kF);
        events.push_back(e);
    }
    std::sort(events.begin(), events.end(), [](const NoteEvent& a, const NoteEvent& b) { return a.at < b.at; });
    events.insert(events.begin(), NoteEvent{0, 0, 40 + static_cast<int>(r.below(40)), 1.0f});  // always at least one note

    const int poly = 1 + static_cast<int>(r.below(36));  // above 32 on purpose: must be clamped
    const double beatsPerBar = r.chance(20) ? -3.0 : 4.0;
    static const float kGainDb[] = {-6.0206f, 0.0f, 12.0f, -90.0f, 100.0f};
    static const float kCeilDb[] = {-1.0f, -6.0f, 0.0f, -24.0f, -100.0f};
    const float gainDb = r.chance(50) ? kGainDb[r.below(5)] : -6.0206f, ceilDb = r.chance(50) ? kCeilDb[r.below(5)] : -1.0f;
    const bool setUnison = r.chance(30);
    const int unisonVoices = static_cast<int>(r.below(12)) - 1;
    const float unisonDetune = static_cast<float>(r.unit() * 120.0 - 10.0), unisonWidth = static_cast<float>(r.unit() * 1.4 - 0.2);
    auto make = [&]() {
        auto s = std::make_unique<Synth>();
        s->prepare(rate);
        s->setPolyphony(poly);
        s->setMasterGainDb(gainDb);
        s->setLimiterCeilingDb(ceilDb);
        if (setUnison) s->setUnison(unisonVoices, unisonDetune, unisonWidth);
        s->setBeatsPerBar(beatsPerBar);
        s->setPatch(compilePatch(def).patch);
        return s;
    };
    auto s1 = make();
    std::vector<float> l1, r1;
    render(*s1, events, total, 0, l1, r1);
    ++st.rendered;
    if (!allFinite(l1) || !allFinite(r1)) fail(rep, "NaN or infinity at the output", describe(def));
    {   // the limiter ceiling (setting clamped to -24..0 dBFS) is never exceeded
        const float ceiling = std::pow(10.0f, std::clamp(ceilDb, -24.0f, 0.0f) / 20.0f) * 1.0002f;
        for (size_t i = 0; i < l1.size(); ++i)
            if (std::fabs(l1[i]) > ceiling || std::fabs(r1[i]) > ceiling) {
                fail(rep, "output above the limiter ceiling", describe(def));
                break;
            }
    }
    if (checkSplit) {
        // The same notes with a different split into process() calls must give the same bits.
        auto s2 = make();
        std::vector<float> l2, r2;
        const uint64_t splitSeed = r.next() | 1;
        render(*s2, events, total, splitSeed, l2, r2);
        if (l1 != l2 || r1 != r2) {
            size_t i = 0;
            while (i < l1.size() && l1[i] == l2[i] && r1[i] == r2[i]) ++i;
            std::printf("  split seed %llu\n", static_cast<unsigned long long>(splitSeed));
            std::printf("  split mismatch at sample %zu of %d: %g vs %g, rate %g, poly %d, beatsPerBar %g, unison %d\n", i, total, i < l1.size() ? l1[i] : 0.0f, i < l2.size() ? l2[i] : 0.0f, rate, poly, beatsPerBar, def.unison);
            for (const NoteEvent& e : events) std::printf("    event at %d kind %d a %d b %g\n", e.at, e.kind, e.a, e.b);
            fail(rep, "output depends on the block split", describe(def));
        }
    }
}

// A random patch: 0 to 9 slots, random roles, formulas from the generator, odd settings.
inline PatchDef randomPatch(Rng& r, Gen& gen, bool errors) {
    PatchDef p;
    int n = 1 + static_cast<int>(r.below(8));
    if (errors && r.chance(8)) n = r.chance(50) ? 0 : 9;
    bool anyOsc = false;
    for (int s = 0; s < n; ++s) {
        SlotDef d;
        d.role = (s == 0 || r.chance(35)) ? Role::Osc : randomRole(r);
        if (errors && r.chance(5)) d.role = static_cast<Role>(r.below(8));  // out-of-range role values must not crash
        anyOsc |= d.role == Role::Osc;
        if (d.role == Role::Osc && s > 0 && r.chance(60)) d.pitchSource = static_cast<int>(r.below(static_cast<uint32_t>(s)));
        if (errors && r.chance(5)) d.pitchSource = static_cast<int>(r.below(12)) - 2;
        static const int kOs[] = {0, 0, 1, 2, 4, 8};  // 0 = automatic
        if (d.role == Role::Shaper) d.oversample = kOs[r.below(6)];
        if (errors && r.chance(6)) d.oversample = static_cast<int>(r.below(10));
        d.adaa = r.chance(50);
        GenOptions o;
        o.slotIndex = s;
        o.allowPh = d.role == Role::Osc;
        o.allowX = d.role == Role::Shaper;
        o.errors = errors && r.chance(15);
        o.maxDepth = 2 + static_cast<int>(r.below(6));
        d.formula = gen.formula(o);
        p.slots.push_back(std::move(d));
    }
    if (!anyOsc && !p.slots.empty() && !errors) p.slots[0].role = Role::Osc;

    // Morph nodes and the pad (half of the patches): inputs from slots of one unit (Osc and Shaper, or one role), then a last
    // Osc slot reads them. With `errors` the inputs may be anything.
    if (r.chance(50) && !p.slots.empty()) {
        auto group = [](Role role) { return role == Role::Osc || role == Role::Shaper ? 0 : 1 + static_cast<int>(role); };
        std::vector<int> byGroup[12];  // roles can be out of range with `errors`
        for (size_t i = 0; i < p.slots.size(); ++i)
            if (static_cast<int>(p.slots[i].role) < 6 && p.slots[i].role != Role::Gate && p.slots[i].role != Role::NoteIndex) byGroup[group(p.slots[i].role)].push_back(static_cast<int>(i));
        std::vector<int> pool;
        for (auto& g : byGroup)
            if (g.size() >= 2 && (pool.empty() || r.chance(50))) pool = g;
        const int numSlots = static_cast<int>(p.slots.size());
        auto pick = [&]() { return errors && r.chance(10) ? static_cast<int>(r.below(12)) - 2 : (pool.empty() ? 0 : pool[r.below(static_cast<uint32_t>(pool.size()))]); };
        if (!pool.empty() || errors) {
            static const MixKind kMix[] = {MixKind::Auto, MixKind::Linear, MixKind::EqualPower};
            for (int m = 0; m < kNumMorphs; ++m) {
                if (m > 0 && !r.chance(40)) break;
                MorphDef& d = p.morphs[static_cast<size_t>(m)];
                d.present = true;
                d.a = {errors && r.chance(5) ? r.chance(50) : false, pick()};
                d.b = {false, pick()};
                if (m > 0 && r.chance(30)) d.b = {true, static_cast<int>(r.below(static_cast<uint32_t>(m)))};  // reads a lower morph
                d.method = r.chance(25) ? NodeMethod::Params : NodeMethod::Crossfade;
                d.mix = kMix[r.below(3)];
                d.pos = static_cast<float>(r.unit() * 1.4 - 0.2);
                if (r.chance(30)) {
                    GenOptions o;
                    o.slotIndex = numSlots;
                    o.allowPh = false;
                    o.errors = errors && r.chance(20);
                    o.maxDepth = 2 + static_cast<int>(r.below(4));
                    d.control = gen.formula(o);
                }
            }
            if (r.chance(50)) {
                p.xy.corners = true;
                for (NodeRef& c : p.xy.corner) c = {false, pick()};
                p.xy.mix = kMix[r.below(3)];
            }
            p.xy.x = static_cast<float>(r.unit() * 1.4 - 0.2);
            p.xy.y = static_cast<float>(r.unit() * 1.4 - 0.2);
            if (numSlots < kNumSlots) {  // a reader to the right of everything
                std::string f;
                for (int m = 0; m < kNumMorphs; ++m)
                    if (p.morphs[static_cast<size_t>(m)].present && r.chance(60)) f += (f.empty() ? "" : " + ") + std::string("morph") + std::to_string(m + 1);
                if (p.xy.corners && r.chance(60)) f += (f.empty() ? "" : " + ") + std::string("xy");
                if (f.empty()) f = "0.0";
                p.slots.push_back({Role::Osc, f, -1});
            }
        }
    }
    static const float kK[] = {0.0f, 1.0f, -1.0f, 0.5f, 100.0f, 1e-30f, 1e30f, -1e30f, 36.0f, 0.001f};
    for (float& k : p.knobs) k = r.chance(30) ? r.pick(kK) : static_cast<float>(r.unit() * 4.0 - 2.0);
    p.unison = errors ? static_cast<int>(r.below(20)) - 2 : 1 + static_cast<int>(r.below(16));  // above 8 must be clamped
    p.filterType = static_cast<FilterType>(r.below(3));
    p.unisonDetuneCents = static_cast<float>(r.unit() * 120.0 - 10.0);
    p.unisonWidth = static_cast<float>(r.unit() * 1.4 - 0.2);
    p.filterResonance = static_cast<float>(r.unit() * 1.6 - 0.3);
    return p;
}

// A random valid document with every feature of the file format (names, meta, knobs, macros, settings, bindings).
// Empty slots if randomPatch gave something the command rules reject (e.g. a pitch source that is not a Pitch slot).
inline Document randomDocument(Rng& r, Gen& gen) {
    Document d = fromPatchDef(randomPatch(r, gen, false));
    static const char* const kText[] = {"", "Drive", "a\"b", "back\\slash", ("Gr\xC3\xB6\xC3\x9F" "e"), "\xF0\x9F\x98\x80", "a/b", "{x}"};
    static const float kV[] = {0.0f, -0.0f, 1.0f, 0.1f, 1e-40f, 123456.7f, -999999.9f, 3.14159265f, 1e-7f, 65504.0f};
    d.name = r.pick(kText);
    d.meta.author = r.pick(kText);
    d.meta.licence = r.pick(kText);
    d.meta.description = r.chance(50) ? std::string(r.pick(kText)) + "\n\t" + r.pick(kText) : "";
    for (uint32_t i = r.below(4); i > 0; --i) d.meta.tags.push_back(r.pick(kText));
    for (SlotDoc& sd : d.slots) {
        if (r.chance(30)) sd.name = r.pick(kText);
        const int src = d.slotIndex(sd.pitchSource);
        if (src < 0 || d.slots[static_cast<size_t>(src)].role != Role::Pitch) sd.pitchSource = 0;
    }
    for (ParamDoc& k : d.knobs) {
        k.min = -kMaxKnobAbs;
        k.max = kMaxKnobAbs;
        k.value = std::clamp(k.value, -kMaxKnobAbs, kMaxKnobAbs);
        k.def = r.chance(50) ? k.value : r.pick(kV);
        if (r.chance(20)) k.name = r.pick(kText);
    }
    for (ParamDoc& m : d.macros) {
        m.value = static_cast<float>(r.unit());
        m.def = r.chance(50) ? m.value : static_cast<float>(r.unit());
        if (r.chance(20)) m.name = r.pick(kText);
    }
    for (int i = 0; i < kSettingCount; ++i) {
        const SettingInfo& si = settingInfo(static_cast<Setting>(i));
        double v = si.min + r.unit() * (si.max - si.min);
        if (si.integer) v = std::floor(v + 0.5);
        d.settings[static_cast<size_t>(i)] = std::clamp(v, si.min, si.max);
    }
    if (r.chance(40))
        d.dice = {true, 1 + static_cast<int>(r.below(3)), static_cast<DiceType>(1 + r.below(kDiceTypeCount)), r.next() & kDiceSeedMask, r.chance(50) ? DiceMode::New : DiceMode::Mutate,
                  static_cast<int>(r.below(101)), static_cast<int>(r.below(101))};
    for (const SlotDoc& sd : d.slots)
        if (r.chance(15)) d.locks.slots.push_back(sd.id);
    std::sort(d.locks.slots.begin(), d.locks.slots.end());
    for (int k = 0; k < kNumKnobs; ++k)
        if (r.chance(4)) d.locks.knobs.push_back(k);
    int knob = 0;
    for (const SlotDoc& sd : d.slots) {
        const auto scan = scanFormula(sd.formula);
        if (!scan.literals.empty() && r.chance(40) && knob < kNumKnobs)
            d.bindings.push_back({d.nextConstId++, sd.id, static_cast<int>(r.below(static_cast<uint32_t>(scan.literals.size()))), knob++});
    }
    return d;
}

// Patch file bytes (untrusted): must never crash or hang, must give exactly one catalogued error or a valid document,
// and a valid document must survive save -> load -> save unchanged and load into a session.
inline void checkPatchFile(Report& rep, Stats& st, Rng& r, const std::string& bytes, bool render) {
    ++st.files;
    const ParseResult p = parsePatch(bytes);
    if (p.ok != p.errors.empty()) fail(rep, "patch file: ok and errors disagree", bytes);
    for (const Diagnostic& w : p.warnings)
        if (w.id != ErrorId::FUnknownField) fail(rep, "patch file: warning that is not SQN-F015", bytes);
    for (const Diagnostic& w : p.warnings) checkDiagnostic(rep, w, bytes, true);
    if (!p.ok) {
        if (p.errors.size() != 1) fail(rep, "patch file rejected without exactly one error", bytes);
        for (const Diagnostic& e : p.errors) checkDiagnostic(rep, e, bytes, true);
        return;
    }
    ++st.filesOk;
    if (!validateDocument(p.doc).empty()) fail(rep, "patch file accepted but the document is invalid", bytes);
    const std::string again = serializePatch(p.doc);
    const ParseResult q = parsePatch(again);
    if (!q.ok || !(q.doc == p.doc) || !q.warnings.empty()) fail(rep, "patch file: save -> load changed the document", bytes);
    else if (serializePatch(q.doc) != again) fail(rep, "patch file: save -> load -> save is not byte-identical", bytes);
    PatchExchange ex;
    Session s(&ex);
    if (!s.load(p.doc).ok) fail(rep, "patch file: Session::load rejected an accepted document", bytes);
    if (render && s.status().published) {
        std::unique_ptr<Patch> pt(ex.takePending());
        if (!pt) fail(rep, "patch file: published without a pending patch", bytes);
        checkPatch(rep, st, r, toPatchDef(p.doc), false);
    }
}

// Block file bytes (untrusted) and the insertion of what loads: never a crash or hang, only catalogued messages, exactly
// one reason when a file is not offered; an offered block inserts into an empty slot of each of its roles (or says why
// not), and the patch with its copy survives save -> load.
inline void checkBlockFile(Report& rep, Stats& st, Rng& r, const std::string& bytes, bool render) {
    ++st.blocks;
    const BlockParse p = parseBlock(bytes, "fuzz.sqnblock");
    size_t reasons = 0;
    for (const Diagnostic& d : p.diagnostics) {
        checkDiagnostic(rep, d, bytes, true);
        if (d.id != ErrorId::BUnknownField) ++reasons;
    }
    if (reasons != (p.offered ? 0u : 1u)) fail(rep, "block file: not offered without exactly one reason", bytes);
    if (!p.offered) return;
    ++st.blocksOk;
    const BlockLibrary lib({{"fuzz.sqnblock", bytes, true, false}});
    if (!lib.get(p.def.id)) fail(rep, "block file: offered but not in the library", bytes);
    for (int i = 0; i < kBlockRoleCount; ++i) {
        if (!(p.def.roles & (1u << i))) continue;
        Document d;
        SlotDoc s;
        s.id = d.nextSlotId++;
        s.role = static_cast<Role>(i);
        s.formula = "0";
        d.slots.push_back(s);
        if (s.role != Role::Osc) {
            s.id = d.nextSlotId++;
            s.role = Role::Osc;
            s.formula = "sin1(ph)";
            d.slots.push_back(s);
        }
        const SlotId target = d.slots[0].id;
        const BlockInsert ins = lib.makeInsertCommand(d, target, p.def.id, r.chance(50) ? Lang::De : Lang::En);
        if (ins.ok != ins.errors.empty()) fail(rep, "insert: ok and errors disagree", bytes);
        for (const Diagnostic& e : ins.errors) checkDiagnostic(rep, e, bytes, true);
        if (!ins.ok) continue;
        ++st.inserted;
        const Document before = d;
        const CommandResult res = applyCommand(d, ins.command);
        if (!res.ok) fail(rep, "insert: the command does not apply", bytes);
        const ParseResult back = parsePatch(serializePatch(d));
        if (!back.ok || serializePatch(back.doc) != serializePatch(d)) fail(rep, "insert: the patch does not survive save -> load", bytes);
        Document undone = d;
        if (!applyCommand(undone, res.inverse, false).ok || !(undone == before)) fail(rep, "insert: undo does not restore the patch", bytes);
        if (render) checkPatch(rep, st, r, toPatchDef(d), false);
    }
}

// ---------------------------------------------------------------- voice modes and events

// One call of process(): settings that are changed before it, the host info, the events and the block size.
struct EventStep {
    int n = 0;
    bool useHost = false;
    HostInfo host;
    std::vector<MidiEvent> events;       // sorted by offset
    std::vector<std::function<void(Synth&)>> before;  // setters and immediate events (message-thread style calls)
    int swapTo = -1;                     // index into the patch pool, -1 = keep
};

inline std::vector<EventStep> randomEventScript(Rng& r, int numPatches) {
    static const float kBend[] = {-2.0f, -1.0f, -0.5f, 0.0f, 0.5f, 1.0f, 2.0f, NAN, INFINITY, -INFINITY};
    static const float kVel[] = {0.0f, 0.01f, 0.5f, 1.0f, 1.5f, -0.25f, NAN, INFINITY};
    static const float kVal[] = {0.0f, 1.0f, 0.5f, -1.0f, 2.0f, 1e30f, -1e30f, 100.0f, 0.001f, NAN, INFINITY};
    static const float kGlide[] = {-1.0f, 0.0f, 0.01f, 0.5f, 10.0f, 100.0f, NAN, INFINITY};
    static const float kRange[] = {-5.0f, 0.0f, 2.0f, 12.0f, 24.0f, 100.0f, NAN, INFINITY};
    static const float kTune[] = {0.0f, 400.0f, 440.0f, 480.0f, 1e9f, NAN, -440.0f};
    static const double kBpm[] = {120.0, 0.0, -10.0, 20.0, 999.0, 1e9, NAN, INFINITY};
    static const double kBeat[] = {0.0, 3.5, -5.0, 1e6, 1e12, NAN, INFINITY};
    static const double kSig[] = {0.0, 4.0, 3.0, -1.0, 7.0, 100.0, NAN};
    auto note = [&] { return static_cast<int>(r.below(150)) - 10; };  // out of range on purpose

    std::vector<EventStep> script(1 + r.below(40));
    for (EventStep& st : script) {
        st.n = r.chance(5) ? 0 : (r.chance(50) ? 1 + static_cast<int>(r.below(130)) : 1 + static_cast<int>(r.below(2000)));
        if (r.chance(40)) {
            st.useHost = true;
            st.host.tempoKnown = r.chance(80);
            st.host.bpm = r.chance(70) ? 100.0 + r.unit() * 60.0 : r.pick(kBpm);
            st.host.positionKnown = r.chance(70);
            st.host.beatPosition = r.chance(70) ? r.unit() * 64.0 : r.pick(kBeat);
            st.host.playing = r.chance(60);
            st.host.beatsPerBar = r.pick(kSig);
        }
        const int numEvents = r.chance(30) ? 0 : static_cast<int>(r.below(10));
        for (int i = 0; i < numEvents; ++i) {
            MidiEvent e;
            e.offset = static_cast<int>(r.below(static_cast<uint32_t>(std::max(st.n, 1) + 4))) - 2;  // clamped by the engine
            const uint32_t k = r.below(27);
            static const float kCc[] = {0.0f, 1.0f, 63.0f, 63.6f, 64.0f, 127.0f, 128.0f, 1000.0f, -5.0f, 1e30f, -1e30f, NAN, INFINITY};
            if (k >= 20) {  // CC 1, 64, 120, 121, 123 (SPEC 1.1.1): raw values, out of range on purpose
                static const MidiEvent::Type kTypes[] = {MidiEvent::Type::ModWheel, MidiEvent::Type::ModWheel, MidiEvent::Type::Sustain, MidiEvent::Type::Sustain,
                                                         MidiEvent::Type::Sustain, MidiEvent::Type::AllSoundOff, MidiEvent::Type::ResetControllers};
                e = MidiEvent{e.offset, kTypes[k - 20], 0, r.pick(kCc)};
                st.events.push_back(e);
                continue;
            }
            if (k < 8) e = MidiEvent{e.offset, MidiEvent::Type::NoteOn, note(), r.chance(80) ? static_cast<float>(r.unit()) : r.pick(kVel)};
            else if (k < 14) e = MidiEvent{e.offset, MidiEvent::Type::NoteOff, note(), 0.0f};
            else if (k < 15) e = MidiEvent{e.offset, MidiEvent::Type::AllNotesOff, 0, 0.0f};
            else if (k < 17) e = MidiEvent{e.offset, MidiEvent::Type::PitchBend, 0, r.chance(70) ? static_cast<float>(r.unit() * 2.0 - 1.0) : r.pick(kBend)};
            else if (k < 19) e = MidiEvent{e.offset, MidiEvent::Type::Knob, static_cast<int>(r.below(70)) - 3, r.pick(kVal)};
            else e = MidiEvent{e.offset, MidiEvent::Type::Macro, static_cast<int>(r.below(12)) - 2, r.pick(kVal)};
            st.events.push_back(e);
        }
        std::stable_sort(st.events.begin(), st.events.end(), [](const MidiEvent& a, const MidiEvent& b) { return a.offset < b.offset; });

        const int numOps = r.chance(40) ? 0 : 1 + static_cast<int>(r.below(4));
        for (int i = 0; i < numOps; ++i) {
            switch (r.below(24)) {
                case 0: case 1: {
                    const VoiceMode m = static_cast<VoiceMode>(r.below(3));
                    st.before.push_back([m](Synth& s) { s.setVoiceMode(m); });
                    break;
                }
                case 2: { const int v = static_cast<int>(r.below(45)) - 4; st.before.push_back([v](Synth& s) { s.setPolyphony(v); }); break; }
                case 3: { const float g = r.pick(kGlide); st.before.push_back([g](Synth& s) { s.setGlideTime(g); }); break; }
                case 4: { const float g = r.pick(kRange); st.before.push_back([g](Synth& s) { s.setPitchBendRange(g); }); break; }
                case 5: { const float g = r.pick(kTune); st.before.push_back([g](Synth& s) { s.setTuning(g); }); break; }
                case 6: {
                    const int v = static_cast<int>(r.below(12)) - 1;
                    const float d = static_cast<float>(r.unit() * 120.0 - 10.0), w = static_cast<float>(r.unit() * 1.4 - 0.2);
                    st.before.push_back([v, d, w](Synth& s) { s.setUnison(v, d, w); });
                    break;
                }
                case 7: st.before.push_back([](Synth& s) { s.useUnisonFromPatch(); }); break;
                case 8: { const int n = note(); const float v = r.pick(kVel); st.before.push_back([n, v](Synth& s) { s.noteOn(n, v); }); break; }
                case 9: { const int n = note(); st.before.push_back([n](Synth& s) { s.noteOff(n); }); break; }
                case 10: st.before.push_back([](Synth& s) { s.allNotesOff(); }); break;
                case 11: { const float v = r.pick(kBend); st.before.push_back([v](Synth& s) { s.pitchBend(v); }); break; }
                case 12: { const int n = static_cast<int>(r.below(70)) - 3; const float v = r.pick(kVal); st.before.push_back([n, v](Synth& s) { s.setKnob(n, v); }); break; }
                case 13: { const int n = static_cast<int>(r.below(12)) - 2; const float v = r.pick(kVal); st.before.push_back([n, v](Synth& s) { s.setMacro(n, v); }); break; }
                case 14: {
                    const int n = static_cast<int>(r.below(6)) - 1;
                    const float v = r.pick(kVal);
                    const bool xy = r.chance(40);
                    st.before.push_back([n, v, xy](Synth& s) { if (xy) s.setXy(n, v); else s.setMorph(n, v); });
                    break;
                }
                case 15: { const int v = static_cast<int>(r.below(140)) - 6; st.before.push_back([v](Synth& s) { s.modWheel(v); }); break; }
                case 16: { const int v = static_cast<int>(r.below(140)) - 6; st.before.push_back([v](Synth& s) { s.sustainPedal(v); }); break; }
                case 17: st.before.push_back([](Synth& s) { s.allSoundOff(); }); break;
                case 18: st.before.push_back([](Synth& s) { s.resetControllers(); }); break;
                case 20: case 21: case 22: {  // effects (package 11): any control, valid, out of range or NaN; mostly switched on
                    const int fx = static_cast<int>(r.below(kFxCount + 2)) - 1;  // -1 and kFxCount are out of range on purpose
                    const FxInfo* fi = fx >= 0 && fx < kFxCount ? &fxInfo(static_cast<Fx>(fx)) : nullptr;
                    const float v = r.chance(25) ? r.pick(kVal) : (fi ? static_cast<float>(fi->min + r.unit() * (fi->max - fi->min)) : 1.0f);
                    st.before.push_back([fx, v](Synth& s) { s.setEffect(static_cast<Fx>(fx), v); });
                    break;
                }
                case 23: st.before.push_back([](Synth& s) { for (Fx f : {Fx::ChorusOn, Fx::DelayOn, Fx::ReverbOn}) s.setEffect(f, 1.0f); }); break;
                default: if (numPatches > 0) st.swapTo = static_cast<int>(r.below(static_cast<uint32_t>(numPatches))); break;
            }
        }
    }
    return script;
}

// Plays the script and returns left and right (all blocks one after the other). Fails on a voice count above the pool.
inline void playEventScript(Report& rep, const std::vector<EventStep>& script, const std::vector<PatchDef>& patches, double rate, const std::string& what,
                            std::vector<float>& left, std::vector<float>& right) {
    auto synth = std::make_unique<Synth>();
    synth->prepare(rate);
    synth->setPatch(compilePatch(patches[0]).patch);
    left.clear();
    right.clear();
    std::vector<float> l, r;
    for (const EventStep& st : script) {
        for (const auto& op : st.before) op(*synth);
        if (st.swapTo >= 0) synth->setPatch(compilePatch(patches[static_cast<size_t>(st.swapTo)]).patch);
        l.assign(static_cast<size_t>(st.n), 0.0f);
        r.assign(static_cast<size_t>(st.n), 0.0f);
        synth->process(l.data(), r.data(), st.n, st.useHost ? &st.host : nullptr, st.events.data(), static_cast<int>(st.events.size()));
        if (synth->activeVoices() > synth->voicePoolSize()) fail(rep, "more active voices than the pool holds", what);
        for (int i = 0; i < synth->voicePoolSize(); ++i) {
            const VoiceInfo vi = synth->voiceInfo(i);
            // A voice the pedal holds keeps gate = 1, and with the pedal up no voice is held by it (SPEC 1.1.1).
            if (vi.sustained && (!vi.gate || !synth->pedalDown())) fail(rep, "events: pedal state and voice state disagree", what);
        }
        if (!(synth->modWheelValue() >= 0.0f && synth->modWheelValue() <= 1.0f)) fail(rep, "events: mod wheel outside 0..1", what);
        left.insert(left.end(), l.begin(), l.end());
        right.insert(right.end(), r.begin(), r.end());
    }
}

// Drives one engine with random events (see the header). `defs` are compiled patches; the first one is played, the others
// are swapped in at random. Rejected patches are skipped.
inline void checkEvents(Report& rep, Stats& st, Rng& r, const std::vector<PatchDef>& defs) {
    std::vector<PatchDef> ok;
    for (const PatchDef& d : defs)
        if (compilePatch(d).patch) ok.push_back(d);
    if (ok.empty()) return;
    ++st.eventRuns;
    static const double kRates[] = {44100.0, 48000.0, 96000.0};
    const double rate = r.pick(kRates);
    const std::vector<EventStep> script = randomEventScript(r, static_cast<int>(ok.size()));
    const std::string what = describe(ok[0]);
    std::vector<float> l1, r1, l2, r2;
    playEventScript(rep, script, ok, rate, what, l1, r1);
    if (!allFinite(l1) || !allFinite(r1)) fail(rep, "events: NaN or infinity at the output", what);
    // The limiter is on (default): the ceiling is never exceeded, whatever the voices do.
    for (size_t i = 0; i < l1.size(); ++i)
        if (std::fabs(l1[i]) > 1.0f || std::fabs(r1[i]) > 1.0f) {
            fail(rep, "events: output above 0 dBFS", what);
            break;
        }
    playEventScript(rep, script, ok, rate, what, l2, r2);
    if (l1 != l2 || r1 != r2) fail(rep, "events: the same event sequence gives different output", what);
}

}  // namespace sqn::fuzz
