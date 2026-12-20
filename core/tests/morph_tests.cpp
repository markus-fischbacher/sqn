// Morph nodes and the XY pad (SPEC-formelsprache "Morph-Knoten und XY-Pad (1.1.0)", SPEC-patchformat 3a): parser and checker
// rules, crossfade weights, pad corners, smoothing, sleeping, phase alignment, NaN safety, block-size independence, the
// document commands with undo, and the patch file (format 1 stays byte-identical, format 2 round trip).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "sqn/commands.h"
#include "sqn/engine.h"
#include "sqn/formula.h"
#include "sqn/patch_file.h"
#include "sqn/session.h"
#include "sqn/index.h"

static int gFailures = 0, gChecks = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

namespace {
using namespace sqn;

constexpr double kSr = 48000.0;

std::unique_ptr<Patch> build(const PatchDef& def) {
    PatchCompileResult r = compilePatch(def);
    if (!r.patch) std::printf("compile failed: %s\n", r.errors.empty() ? "?" : r.errors[0].diag.message.c_str());
    return std::move(r.patch);
}

MorphDef morph(int a, int b, NodeMethod method = NodeMethod::Crossfade, MixKind mix = MixKind::Auto) {
    MorphDef m;
    m.present = true;
    m.a = {false, a};
    m.b = {false, b};
    m.method = method;
    m.mix = mix;
    return m;
}

// Two constant oscillators and a third slot that reads morph1. Constants keep the maths visible: the output is gain * (wA*a + wB*b).
PatchDef constMorph(float a, float b, MixKind mix, const char* last = "morph1") {
    PatchDef p;
    p.slots = {{Role::Osc, std::to_string(a), -1}, {Role::Osc, std::to_string(b), -1}, {Role::Osc, last, -1}};
    p.morphs[0] = morph(0, 1, NodeMethod::Crossfade, mix);
    return p;
}

struct Event {
    int at;
    int kind;  // 0 noteOn, 1 morph position, 2 pad x, 3 pad y, 4 knob
    int a;
    float b;
};

// Renders `total` samples (left channel). `maxBlock` splits the stream; events always sit on a block boundary, because the
// Synth takes live values over at the start of a process() call (SPEC: block-quantised like all host automation).
std::vector<float> render(const PatchDef& def, std::vector<Event> events, int total, int maxBlock, uint64_t* slept = nullptr, float morphStart = -1.0f) {
    Synth s;
    s.prepare(kSr);
    s.setPatch(build(def));
    s.setCostLimit(false);
    if (morphStart >= 0.0f) s.setMorph(0, morphStart);
    std::vector<float> l(static_cast<size_t>(total)), r(static_cast<size_t>(total));
    std::sort(events.begin(), events.end(), [](const Event& x, const Event& y) { return x.at < y.at; });
    size_t next = 0;
    int pos = 0;
    while (pos < total) {
        while (next < events.size() && events[next].at <= pos) {
            const Event& e = events[next++];
            if (e.kind == 0) s.noteOn(e.a, e.b);
            else if (e.kind == 1) s.setMorph(e.a, e.b);
            else if (e.kind == 2) s.setXy(0, e.b);
            else if (e.kind == 3) s.setXy(1, e.b);
            else s.setKnob(e.a, e.b);
        }
        int n = std::min(maxBlock, total - pos);
        if (next < events.size()) n = std::min(n, std::max(1, events[next].at - pos));
        s.process(l.data() + pos, r.data() + pos, n);
        pos += n;
    }
    if (slept) *slept = s.sleptSlotRuns();
    return l;
}

float steady(const std::vector<float>& v) { return v[v.size() - 1]; }
bool finite(const std::vector<float>& v) {
    for (float x : v)
        if (!(x - x == 0.0f)) return false;
    return true;
}
bool same(const std::vector<float>& a, const std::vector<float>& b) { return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0; }

std::vector<std::string> codes(const std::vector<Diagnostic>& d) {
    std::vector<std::string> out;
    for (const Diagnostic& x : d) out.push_back(x.code);
    return out;
}
std::vector<std::string> nodeCodes(const PatchDef& def) {
    std::vector<std::string> out;
    for (const NodeError& e : compilePatch(def).nodeErrors) out.push_back(e.diag.code);
    return out;
}

// ------------------------------------------------------------------ parser and checker

void testParser() {
    CompileOptions o;
    o.slotIndex = 2;
    o.allowPhase = true;
    o.morphLage = {1, -1, -1, -1};
    o.xyLage = 0;
    CHECK(compileFormula("morph1 * 0.5 + xy + xy_x + xy_y", o).ok);
    CHECK(codes(compileFormula("morph2", o).errors) == std::vector<std::string>{"SQN-P037"});  // that morph does not exist
    o.morphLage[1] = 2;
    CHECK(codes(compileFormula("morph2", o).errors) == std::vector<std::string>{"SQN-P037"});  // its inputs are not to the left
    o.morphLage[1] = 1;
    CHECK(compileFormula("morph2", o).ok);
    CHECK(codes(compileFormula("morph5", o).errors) == std::vector<std::string>{"SQN-P014"});  // unknown name
    o.xyLage = -1;
    CHECK(codes(compileFormula("xy", o).errors) == std::vector<std::string>{"SQN-P037"});
    CHECK(compileFormula("xy_x + xy_y", o).ok);  // the position is always readable
    // A Note-Index slot reads the pad position, but no node (like s1..s8).
    CompileOptions ni = o;
    ni.noteIndex = true;
    ni.slotIndex = 0;
    CHECK(compileFormula("floor(xy_x * 4.0)", ni).ok);
    CHECK(codes(compileFormula("morph1", ni).errors) == std::vector<std::string>{"SQN-P035"});
}

void testPatchChecks() {
    PatchDef p = constMorph(0.1f, 0.2f, MixKind::Auto);
    CHECK(compilePatch(p).patch && nodeCodes(p).empty());
    // Inputs of different units: P036. The patch still builds, the node gives 0.
    PatchDef mixed;
    mixed.slots = {{Role::Osc, "0.1", -1}, {Role::Amp, "1.0", -1}, {Role::Osc, "morph1", -1}};
    mixed.morphs[0] = morph(0, 1);
    CHECK(nodeCodes(mixed) == std::vector<std::string>{"SQN-P036"});
    CHECK(compilePatch(mixed).patch != nullptr);
    // A slot reads a morph whose inputs are not to its left (P037 comes from the formula, as slot error).
    PatchDef fwd = constMorph(0.1f, 0.2f, MixKind::Auto, "morph1");
    fwd.slots[1].formula = "morph1";
    CHECK(!compilePatch(fwd).errors.empty() && compilePatch(fwd).errors[0].diag.code == "SQN-P037");
    // Parameter morph with different programs: P038.
    PatchDef prm;
    prm.slots = {{Role::Osc, "sin1(ph) * k1", -1}, {Role::Osc, "saw(ph) * k1", -1}, {Role::Osc, "morph1", -1}};
    prm.morphs[0] = morph(0, 1, NodeMethod::Params);
    CHECK(nodeCodes(prm) == std::vector<std::string>{"SQN-P038"});
    // A control formula with an error: P039 wraps the inner code.
    PatchDef ctl = constMorph(0.1f, 0.2f, MixKind::Auto);
    ctl.morphs[0].control = "ph";
    const auto e = compilePatch(ctl).nodeErrors;
    CHECK(e.size() == 1 && e[0].diag.code == "SQN-P039" && e[0].diag.args.size() == 2 && e[0].diag.args[1] == "SQN-P025");
    // Gate and Note-Index slots cannot be inputs.
    PatchDef gate;
    gate.slots = {{Role::Osc, "0.1", -1}, {Role::Gate, "gate", -1}, {Role::Osc, "morph1", -1}};
    gate.morphs[0] = morph(0, 1);
    CHECK(nodeCodes(gate) == std::vector<std::string>{"SQN-P036"});
}

// ------------------------------------------------------------------ weights

void testWeights() {
    const float kA = 0.2f, kB = 0.1f;
    // Reference scale: the same patch with a plain constant, so gain, velocity and limiter cancel out.
    const float scale = steady(render(constMorph(kA, kB, MixKind::Auto, "1.0"), {{0, 0, 60, 0.8f}}, 4000, 128)) / 1.0f;
    auto level = [&](MixKind mix, float pos, float a, float b) {
        std::vector<Event> ev = {{0, 0, 60, 0.8f}};
        return steady(render(constMorph(a, b, mix), ev, 4000, 128, nullptr, pos)) / scale;
    };
    CHECK(std::fabs(level(MixKind::Linear, 0.0f, 1.0f, 0.5f) - 1.0f) < 1e-6f);
    CHECK(level(MixKind::Linear, 1.0f, 1.0f, 0.5f) == level(MixKind::Linear, 1.0f, 0.0f, 0.5f));
    CHECK(std::fabs(level(MixKind::Linear, 0.25f, 1.0f, 0.0f) - 0.75f) < 1e-6f);
    CHECK(std::fabs(level(MixKind::Linear, 0.25f, 0.0f, 1.0f) - 0.25f) < 1e-6f);
    // Equal power: the sum of the squared weights is 1 everywhere, the ends are exact.
    for (float p : {0.0f, 0.1f, 0.3f, 0.5f, 0.77f, 1.0f}) {
        const float a = level(MixKind::EqualPower, p, 1.0f, 0.0f), b = level(MixKind::EqualPower, p, 0.0f, 1.0f);
        CHECK(std::fabs(a * a + b * b - 1.0f) < 2e-6f);
        CHECK(std::fabs(a - std::cos(p * 1.57079632679f)) < 2e-6f);
    }
    // Auto: slots of the same form blend linearly, different forms equal-power.
    PatchDef same = constMorph(0.0f, 0.0f, MixKind::Auto);
    same.slots[0].formula = "sin1(ph) * k1";
    same.slots[1].formula = "sin1(ph) * k2";
    same.knobs[0] = 1.0f;
    same.knobs[1] = 0.0f;
    PatchDef diff = same;
    diff.slots[1].formula = "saw(ph) * k2";
    CompiledNode nSame = compilePatch(same).patch->morphs[0], nDiff = compilePatch(diff).patch->morphs[0];
    CHECK(!nSame.equalPower && nDiff.equalPower);
    // The weights themselves, for any position (exact ends).
    PatchDef w = constMorph(1.0f, 1.0f, MixKind::EqualPower);
    const float half = level(MixKind::EqualPower, 0.5f, 1.0f, 1.0f);
    CHECK(std::fabs(half - 2.0f * std::cos(0.78539816339f)) < 2e-6f);
    (void)w;
}

// ------------------------------------------------------------------ XY pad

void testPad() {
    PatchDef p;
    p.slots = {{Role::Osc, "0.1", -1}, {Role::Osc, "0.2", -1}, {Role::Osc, "0.4", -1}, {Role::Osc, "0.8", -1}, {Role::Osc, "xy", -1}};
    p.xy.corners = true;
    for (int i = 0; i < 4; ++i) p.xy.corner[uz(i)] = {false, i};
    p.xy.mix = MixKind::Linear;
    PatchDef ref = p;
    ref.slots[4].formula = "1.0";
    ref.xy.corners = false;
    const float scale = steady(render(ref, {{0, 0, 60, 0.8f}}, 4000, 128));
    auto at = [&](MixKind mix, float x, float y) {
        PatchDef q = p;
        q.xy.mix = mix;
        q.xy.x = x;
        q.xy.y = y;
        return steady(render(q, {{0, 0, 60, 0.8f}}, 4000, 128)) / scale;
    };
    // A top left, B top right, C bottom left, D bottom right; y = 1 is the top.
    for (MixKind mix : {MixKind::Linear, MixKind::EqualPower}) {
        CHECK(std::fabs(at(mix, 0.0f, 1.0f) - 0.1f) < 1e-6f);
        CHECK(std::fabs(at(mix, 1.0f, 1.0f) - 0.2f) < 1e-6f);
        CHECK(std::fabs(at(mix, 0.0f, 0.0f) - 0.4f) < 1e-6f);
        CHECK(std::fabs(at(mix, 1.0f, 0.0f) - 0.8f) < 1e-6f);
    }
    CHECK(std::fabs(at(MixKind::Linear, 0.5f, 0.5f) - 0.25f * 1.5f) < 1e-6f);
    CHECK(std::fabs(at(MixKind::EqualPower, 0.5f, 0.5f) - 0.5f * 1.5f) < 2e-6f);
    CHECK(std::fabs(at(MixKind::Linear, 0.25f, 1.0f) - (0.75f * 0.1f + 0.25f * 0.2f)) < 1e-6f);
    // Without corners the pad only provides the position.
    PatchDef pos;
    pos.slots = {{Role::Osc, "xy_x * 0.1 + xy_y * 0.01", -1}};
    pos.xy.x = 0.5f;
    pos.xy.y = 1.0f;
    PatchDef one = pos;
    one.slots[0].formula = "0.06";
    const std::vector<Event> ev = {{0, 0, 60, 0.8f}};
    CHECK(std::fabs(steady(render(pos, ev, 4000, 128)) - steady(render(one, ev, 4000, 128))) < 1e-6f);
}

// ------------------------------------------------------------------ smoothing, sleeping, block independence

PatchDef waveMorph(MixKind mix = MixKind::Auto) {
    PatchDef p;
    p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Osc, "saw(ph)", -1}, {Role::Osc, "morph1", -1}};
    p.morphs[0] = morph(0, 1, NodeMethod::Crossfade, mix);
    return p;
}

void testBlockIndependence() {
    PatchDef p = waveMorph();
    p.slots.push_back({Role::Osc, "xy * 0.5 + tri(ph)", -1});
    p.slots.push_back({Role::Amp, "1.0", -1});
    // The pad as well: corners 0 and 1 and the morph output as C, D (morph reads only to the left of its reader).
    p.slots[3].formula = "xy";
    p.xy.corners = true;
    p.xy.corner = {NodeRef{false, 0}, NodeRef{false, 1}, NodeRef{true, 0}, NodeRef{false, 0}};
    // Jumps on purpose: the position moves from one end to the other, so slots wake up and go to sleep in the middle of chunks.
    const std::vector<Event> ev = {{0, 0, 57, 0.9f}, {1500, 1, 0, 1.0f}, {1503, 2, 0, 0.9f}, {4000, 1, 0, 0.0f}, {6001, 1, 0, 0.5f},
                                   {7000, 3, 0, 0.1f}, {9000, 1, 0, 1.0f}, {9500, 2, 0, 0.0f}, {12000, 1, 0, 0.0f}};
    for (MixKind mix : {MixKind::Auto, MixKind::Linear, MixKind::EqualPower}) {
        p.morphs[0].mix = mix;
        const std::vector<float> a = render(p, ev, 16000, 4096);
        CHECK(finite(a));
        for (int blk : {1024, 128, 64, 37, 32, 7, 1})
            if (!same(a, render(p, ev, 16000, blk))) {
                std::printf("  block size %d differs (mix %d)\n", blk, static_cast<int>(mix));
                CHECK(false);
            }
    }
    // The 10 ms smoothing, per sample: after a jump to B the share of A falls by exp(-1/480) per sample, whatever the block size.
    PatchDef c = waveMorph(MixKind::Linear);
    c.slots[1].formula = "0.0";
    PatchDef alone = c;
    alone.morphs[0].present = false;
    alone.slots[2].formula = "s1";
    for (int blk : {128, 37}) {
        const std::vector<float> r = render(c, {{0, 0, 60, 0.8f}, {3000, 1, 0, 1.0f}}, 6000, blk);
        const std::vector<float> ref = render(alone, {{0, 0, 60, 0.8f}}, 6000, blk);
        double worst = 0.0;
        for (int i = 3000; i < 6000; ++i)
            if (std::fabs(ref[static_cast<size_t>(i)]) > 0.05f) worst = std::max(worst, std::fabs(static_cast<double>(r[static_cast<size_t>(i)] / ref[static_cast<size_t>(i)]) - std::exp(-(i - 3000 + 1) / 480.0)));
        // Not exact: the output stage has a DC filter, which treats a falling level differently from a steady one. A 20 ms
        // constant would be off by more than 0.1 here.
        CHECK(worst < 0.03);
    }
}

void testSleepAndWake() {
    // Position at an end: the slot at the other end sleeps, and the sound is the plain slot (exact weights 0 and 1).
    PatchDef m = waveMorph(MixKind::EqualPower);
    PatchDef direct = waveMorph();
    direct.morphs[0].present = false;
    direct.slots[2].formula = "s1";
    uint64_t sleptM = 0, sleptD = 0;
    const std::vector<Event> ev = {{0, 0, 60, 0.8f}};
    const std::vector<float> a = render(m, ev, 6000, 128, &sleptM, 0.0f), b = render(direct, ev, 6000, 128, &sleptD);
    CHECK(same(a, b) && sleptM > 0 && sleptD == 0);
    direct.slots[2].formula = "s2";
    const std::vector<float> a1 = render(m, ev, 6000, 128, &sleptM, 1.0f), b1 = render(direct, ev, 6000, 128, &sleptD);
    CHECK(same(a1, b1) && sleptM > 0);
    // Middle position: nothing sleeps.
    render(m, ev, 6000, 128, &sleptM, 0.5f);
    CHECK(sleptM == 0);
    // A slot with state never sleeps (its filter state must not depend on the position).
    PatchDef st = waveMorph();
    st.slots[1].formula = "lpf1(saw(ph), 0.01)";
    st.slots[1].formula = "integ(saw(ph)) * 0.001";
    render(st, ev, 6000, 128, &sleptM, 0.0f);
    CHECK(sleptM == 0);
    // Phase alignment: the slot that wakes up continues from the partner's phase. Moving to B and back must not
    // jump when both read `ph`: with the same waveform in both slots the morph output is the waveform itself, whatever happens.
    PatchDef al = waveMorph();
    al.slots[1].formula = "sin1(ph)";
    PatchDef alRef = al;
    alRef.morphs[0].present = false;
    alRef.slots[2].formula = "s1";
    const std::vector<Event> mv = {{0, 0, 60, 0.8f}, {1000, 1, 0, 1.0f}, {2000, 1, 0, 0.0f}, {3000, 1, 0, 0.3f}};
    const std::vector<float> x = render(al, mv, 9000, 128, nullptr, 0.0f), y = render(alRef, mv, 9000, 128);
    float maxDiff = 0.0f;
    for (size_t i = 0; i < x.size(); ++i) maxDiff = std::max(maxDiff, std::fabs(x[i] - y[i]));
    if (!(maxDiff < 1e-4f)) {
        size_t at = 0;
        for (size_t i = 0; i < x.size(); ++i) if (std::fabs(x[i] - y[i]) == maxDiff) at = i;
        size_t first = 0;
        while (std::fabs(x[first] - y[first]) < 1e-4f) ++first;
        std::printf("  maxDiff %g at %zu, first difference at %zu (x %g y %g)\n", static_cast<double>(maxDiff), at, first, static_cast<double>(x[first]), static_cast<double>(y[first]));
    }
    CHECK(maxDiff < 1e-4f);
}

void testNanSafety() {
    // NaN and infinity in an input must not reach the output, also not through a weight of 0 (inf * 0).
    PatchDef p = waveMorph();
    p.slots[1].formula = "pow(0.0 - 1.0, 0.5) * 1e30 * 1e30";
    const std::vector<Event> ev = {{0, 0, 60, 0.8f}, {2000, 1, 0, 1.0f}, {4000, 1, 0, 0.0f}};
    for (float start : {0.0f, 1.0f, 0.5f}) CHECK(finite(render(p, ev, 8000, 100, nullptr, start)));
    p.morphs[0].control = "1.0 / (sin1(t) - sin1(t))";  // NaN or infinity as a position
    CHECK(finite(render(p, ev, 8000, 100)));
    p.morphs[0].control = "tan(t * 1000.0) * 1e30";
    CHECK(finite(render(p, ev, 8000, 100)));
    // Host parameter values that are not finite are ignored.
    Synth s;
    s.prepare(kSr);
    s.setPatch(build(waveMorph()));
    s.setMorph(0, NAN);
    s.setMorph(0, INFINITY);
    s.setXy(0, NAN);
    s.setMorph(7, 0.5f);  // out of range: ignored, no crash
    s.noteOn(60, 0.8f);
    std::vector<float> l(256), r(256);
    s.process(l.data(), r.data(), 256);
    CHECK(finite(l));
}

void testParamMorph() {
    PatchDef p;
    p.slots = {{Role::Osc, "sin1(ph) * k1", -1}, {Role::Osc, "sin1(ph) * k2", -1}, {Role::Osc, "morph1", -1}};
    p.morphs[0] = morph(0, 1, NodeMethod::Params);
    p.knobs[0] = 0.2f;
    p.knobs[1] = 0.6f;
    PatchDef ref = p;
    ref.morphs[0].present = false;
    const std::vector<Event> ev = {{0, 0, 60, 0.8f}};
    // The ends are exact: slot A's own sound at 0, slot B's at 1.
    ref.slots[2].formula = "s1";
    CHECK(same(render(p, ev, 5000, 128, nullptr, 0.0f), render(ref, ev, 5000, 128)));
    ref.slots[2].formula = "s2";
    CHECK(same(render(p, ev, 5000, 128, nullptr, 1.0f), render(ref, ev, 5000, 128)));
    // In between the knob is tuned: 0.2 + (0.6 - 0.2) * 0.5 = 0.4.
    ref.slots[2].formula = "sin1(ph) * 0.4";
    const std::vector<float> a = render(p, ev, 5000, 128, nullptr, 0.5f), b = render(ref, ev, 5000, 128);
    float d = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) d = std::max(d, std::fabs(a[i] - b[i]));
    CHECK(d < 1e-5f);
    // Moving knobs and position together, in different chunk sizes: the same samples.
    const std::vector<Event> mv = {{0, 0, 60, 0.8f}, {700, 1, 0, 1.0f}, {1900, 4, 1, 0.9f}, {2500, 1, 0, 0.2f}};
    const std::vector<float> m1 = render(p, mv, 8000, 4096, nullptr, 0.0f);
    CHECK(finite(m1));
    for (int blk : {128, 37, 1}) CHECK(same(m1, render(p, mv, 8000, blk, nullptr, 0.0f)));
}

void testControlFormula() {
    // The control formula replaces the host parameter and is clamped to 0..1: t grows without limit, so the morph ends at B (silence).
    PatchDef p = waveMorph(MixKind::Linear);
    p.slots[1].formula = "0.0";
    p.morphs[0].control = "t * 100.0";
    const std::vector<float> r = render(p, {{0, 0, 60, 0.8f}}, 9000, 128, nullptr, 0.0f);  // host value 0 is ignored
    float early = 0.0f, late = 0.0f;
    for (int i = 0; i < 100; ++i) early = std::max(early, std::fabs(r[static_cast<size_t>(i)]));
    for (int i = 8000; i < 9000; ++i) late = std::max(late, std::fabs(r[static_cast<size_t>(i)]));
    CHECK(finite(r) && early > 0.01f && late < 1e-3f);
    for (int blk : {64, 37, 1}) CHECK(same(r, render(p, {{0, 0, 60, 0.8f}}, 9000, blk, nullptr, 0.0f)));
}

// ------------------------------------------------------------------ document, commands, undo, file

Document twoOsc() {
    PatchDef p = constMorph(0.1f, 0.2f, MixKind::Auto);
    p.morphs[0].present = false;
    return fromPatchDef(p);
}

void testCommands() {
    Session s(twoOsc());
    const Document before = s.document();
    MorphDoc m;
    m.present = true;
    m.a = {false, s.document().slots[0].id};
    m.b = {false, s.document().slots[1].id};
    CHECK(s.execute(SetMorph{0, m}).ok && s.document().morphs[0].present && s.status().ok());
    {
        const CommandResult u = s.undo();
        if (!u.ok) std::printf("  undo failed: %s\n", u.errors.empty() ? "(nothing to undo)" : u.errors[0].code.c_str());
    }
    CHECK(!s.document().morphs[0].present);
    CHECK(s.document().xy == before.xy && s.document().slots == before.slots && s.document().knobs == before.knobs && s.document().macros == before.macros);
    CHECK(s.document().morphs == before.morphs && s.document().settings == before.settings && s.document().bindings == before.bindings && s.document().name == before.name && s.document().meta == before.meta);
    CHECK(s.redo().ok && s.document().morphs[0].present);
    // Positions: SetParam with the new kinds, fixed range 0..1 (SQN-C023 for a range change), undo.
    CHECK(s.execute(SetParam{ParamKind::Morph, 0, 0.75f}).ok && s.document().morphs[0].pos.value == 0.75f);
    CHECK(s.undo().ok && s.document().morphs[0].pos.value == 0.0f);
    CHECK(!s.execute(SetParam{ParamKind::Morph, 0, 1.5f}).ok);
    CHECK(!s.execute(SetParam{ParamKind::Morph, 4, 0.5f}).ok);
    CHECK(codes(s.execute(SetParamRange{ParamKind::Morph, 0, 0.0f, 2.0f}).errors) == std::vector<std::string>{"SQN-C023"});
    CHECK(s.execute(SetParam{ParamKind::XyX, 0, 0.25f}).ok && s.document().xy.x.value == 0.25f);
    CHECK(s.execute(RenameParam{ParamKind::XyY, 0, "Cutoff"}).ok && s.document().xy.y.name == "Cutoff");
    CHECK(s.undo().ok && s.undo().ok);
    // Host moves are not recorded.
    const size_t depth = s.undoDepth();
    CHECK(s.executeFromHost(SetParam{ParamKind::Morph, 0, 0.5f}).ok && s.undoDepth() == depth);
    // Errors: missing source (C025), reads itself or a higher morph (C026), a slot a node reads cannot be removed (C027).
    MorphDoc bad = m;
    bad.b = {false, 99};
    CHECK(codes(s.execute(SetMorph{0, bad}).errors) == std::vector<std::string>{"SQN-C025"});
    bad.b = {true, 1};
    CHECK(codes(s.execute(SetMorph{0, bad}).errors) == std::vector<std::string>{"SQN-C026"});
    bad.b = {true, 2};
    CHECK(codes(s.execute(SetMorph{0, bad}).errors) == std::vector<std::string>{"SQN-C025"});  // morph2 does not exist
    CHECK(codes(s.execute(RemoveSlot{m.a.ref}).errors) == std::vector<std::string>{"SQN-C027"});
    // A pad: all four corners or none. Corners and the position can be set.
    XyDoc xy;
    xy.corners = true;
    for (int i = 0; i < 4; ++i) xy.corner[static_cast<size_t>(i)] = {false, s.document().slots[static_cast<size_t>(i % 2)].id};
    CHECK(s.execute(SetXy{xy}).ok && s.document().xy.corners);
    CHECK(s.undo().ok && !s.document().xy.corners);
    // The status carries node problems, the patch still plays.
    MorphDoc ctl = m;
    ctl.control = "ph";
    CHECK(s.execute(SetMorph{0, ctl}).ok && !s.status().ok() && s.status().published && s.status().nodes.size() == 1);
    CHECK(s.status().nodes[0].errors[0].code == "SQN-P039");
    ctl.control = "t * 0.5";
    CHECK(s.execute(SetMorph{0, ctl}).ok && s.status().nodes.empty());
    ctl.control = "ph";  // keeps the last good control formula
    CHECK(s.execute(SetMorph{0, ctl}).ok && s.status().nodes.size() == 1 && s.status().nodes[0].usingFallback);
}

void testFile() {
    // Without nodes: format 1, as before.
    const Document plain = twoOsc();
    const std::string v1 = serializePatch(plain);
    CHECK(v1.find("\"formatVersion\": 1") != std::string::npos && v1.find("morphs") == std::string::npos && v1.find("\"xy\"") == std::string::npos);
    ParseResult r1 = parsePatch(v1);
    CHECK(r1.ok && r1.warnings.empty() && serializePatch(r1.doc) == v1);
    // A morph makes it format 2, and the file reads back to the same document and the same bytes.
    PatchDef def = constMorph(0.1f, 0.2f, MixKind::EqualPower);
    def.morphs[0].control = "t * 0.5";
    def.morphs[1] = morph(1, 2, NodeMethod::Params);
    Document d = fromPatchDef(def);
    d.morphs[0].pos.value = 0.25f;
    d.morphs[0].pos.name = "Heart";
    d.xy.x.value = 0.3f;
    d.xy.corners = true;
    for (size_t i = 0; i < 4; ++i) d.xy.corner[i] = {false, d.slots[i % 3].id};
    d.xy.mix = MixKind::Linear;
    const std::string v2 = serializePatch(d);
    CHECK(v2.find("\"formatVersion\": 2") != std::string::npos);
    ParseResult r2 = parsePatch(v2);
    CHECK(r2.ok && r2.warnings.empty() && r2.doc == d && serializePatch(r2.doc) == v2);
    // A pad that is not the default is format 2 too; the default pad is not written.
    Document pad = plain;
    pad.xy.y.value = 0.9f;
    const std::string vp = serializePatch(pad);
    CHECK(vp.find("\"formatVersion\": 2") != std::string::npos && parsePatch(vp).ok);
    CHECK(parsePatch(vp).doc.xy == pad.xy);
    // Format 1 files do not know the fields: warnings, nothing loaded. (An old program would do the same.)
    std::string fake = v2;
    fake.replace(fake.find("\"formatVersion\": 2"), 18, "\"formatVersion\": 1");
    ParseResult rf = parsePatch(fake);
    CHECK(rf.ok && rf.warnings.size() == 2 && !rf.doc.morphs[0].present && rf.doc.xy == XyDoc{});
    // Strict values.
    auto bad = [&](const std::string& from, const std::string& to) {
        std::string t = v2;
        const size_t at = t.find(from);
        if (at == std::string::npos) return std::string("(no match for ") + from + ")";
        t.replace(at, from.size(), to);
        const ParseResult r = parsePatch(t);
        return r.errors.empty() ? std::string() : r.errors[0].code;
    };
    CHECK(bad("\"morph1\": {", "\"morph5\": {") == "SQN-F014");
    CHECK(bad("\"morph1\": {", "\"morp1\": {") == "SQN-F014");
    CHECK(bad("\"a\": {\"slot\": 1}, \"b\"", "\"a\": {\"slot\": 99}, \"b\"") == "SQN-C025");
    CHECK(bad("\"a\": {\"slot\": 1}, \"b\"", "\"b\": {\"slot\": 1}, \"b\"") == "SQN-F006");
    CHECK(bad("\"a\": {\"slot\": 1}, \"b\"", "\"a\": {\"slot\": 1, \"morph\": 1}, \"b\"") == "SQN-F014");
    CHECK(bad("\"a\": {\"slot\": 1}, \"b\"", "\"a\": {\"morph\": 1}, \"b\"") == "SQN-C026");
    CHECK(bad("\"method\": \"params\"", "\"method\": \"warp\"") == "SQN-F014");
    CHECK(bad("\"mix\": \"linear\"}", "\"mix\": \"hard\"}") == "SQN-F014");
    CHECK(bad("\"d\": {\"slot\": 1}, ", "") == "SQN-F014");  // three corners
    // Archive of the first nodes: kept for good, see patch-archive/v2.
}

}  // namespace

int main() {
    testParser();
    testPatchChecks();
    testWeights();
    testPad();
    testBlockIndependence();
    testSleepAndWake();
    testNanSafety();
    testParamMorph();
    testControlFormula();
    testCommands();
    testFile();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
