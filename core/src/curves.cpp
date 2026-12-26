#include "sqn/curves.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <tuple>
#include <utility>

#include "sqn/engine.h"
#include "sqn/exec.h"
#include "sqn/random_ops.h"

namespace sqn::curves {
namespace {

constexpr size_t uz(int i) { return static_cast<size_t>(i); }
constexpr float kPi = 3.14159265358979f;
constexpr float kSampleRate = 48000.0f;

using Series = std::array<float, kPoints>;

float finiteOr0(float v) {
    if (!(v == v)) return 0.0f;
    return std::clamp(v, -1.0e6f, 1.0e6f);
}

// Smallest entry of `list` that is at least v (the last one if v is larger): axis ends jump in steps, so they do not flicker
// while a knob is dragged.
float niceUp(float v, std::initializer_list<float> list) {
    float last = 1.0f;
    for (float e : list) {
        last = e;
        if (v <= e) return e;
    }
    return last;
}

struct Override {
    int knob = -1;
    float value = 0.0f;
};

// The inputs of the example note over the axis of the role, and the evaluation of slot programs on them.
struct Runner {
    const std::vector<Program>& programs;
    std::vector<float> in;  // kNumInputs * kPoints
    std::array<Series, kNumSlots> out{};
    std::vector<float> scratch;
    Series xAxis{};  // the axis values the curve is drawn over
    double dt = 1.0 / 48000.0;
    int xSource = -1;  // Shaper: slot whose output is `x`
    std::array<uint32_t, kNumSlots> seedId{};

    float* at(int id) { return in.data() + uz(id) * kPoints; }

    Runner(const Document& d, const std::vector<Program>& progs, Role role, int slot, float hold, float axis) : programs(progs), in(uz(kNumInputs) * kPoints, 0.0f), scratch(uz(kMaxTemps) * kMaxBlock) {
        const bool audio = role == Role::Osc || role == Role::Shaper;
        for (int i = 0; i < kPoints; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(kPoints - 1);
            float beat, t, tOff = 0.0f, gate = 1.0f, ph = 0.0f;
            if (audio) {
                ph = u;
                t = u / kExampleHz;
                beat = static_cast<float>(static_cast<double>(t) * kBpm / 60.0);
                xAxis[uz(i)] = role == Role::Shaper ? -1.0f + 2.0f * u : u;
            } else {
                beat = u * axis;
                t = static_cast<float>(static_cast<double>(beat) * 60.0 / kBpm);
                gate = beat < hold ? 1.0f : 0.0f;
                tOff = beat < hold ? 0.0f : static_cast<float>(static_cast<double>(beat - hold) * 60.0 / kBpm);
                xAxis[uz(i)] = beat;
            }
            at(kInT)[i] = t;
            at(kInTOff)[i] = tOff;
            at(kInGate)[i] = gate;
            at(kInBeat)[i] = beat;
            at(kInBeatFrac)[i] = beat - std::floor(beat);
            at(kInBar)[i] = std::fmod(beat, 4.0f);
            at(kInPhase)[i] = ph;
            at(kInNote)[i] = kExampleNote;
            at(kInVel)[i] = 1.0f;
            at(kInFreq)[i] = kExampleHz;
            at(kInSampleRate)[i] = kSampleRate;
            for (int k = 0; k < kNumKnobs; ++k) at(kInKnob0 + k)[i] = effectiveKnob(d, k);
            for (int m = 0; m < kNumMacros; ++m) at(kInMacro0 + m)[i] = d.macros[uz(m)].value;
            at(kInXyX)[i] = d.xy.x.value;
            at(kInXyY)[i] = d.xy.y.value;
        }
        for (size_t i = 0; i < d.slots.size() && i < seedId.size(); ++i) seedId[i] = d.slots[i].id;
        dt = static_cast<double>(at(kInT)[1] - at(kInT)[0]);
        if (!(dt > 0.0)) dt = 1.0 / 48000.0;
        if (role == Role::Shaper) xSource = xSourceSlot(d.slots, slot);
    }

    // Runs slot j into dst. `shown`: this is the slot whose curve is wanted (Shaper: its x input becomes the axis ramp).
    void run(int j, float* dst, const Override& ov = {}, bool shown = false) {
        const Program& p = programs[uz(j)];
        ExecContext ctx;
        ctx.scratch = scratch.data();
        ctx.dt = dt;
        std::array<float, kPoints> knobTmp;
        for (uint8_t id : p.inputIds) {
            const float* src = at(id);
            if (id >= kInSlot0 && id < kInSlot0 + kNumSlots) src = out[uz(id - kInSlot0)].data();
            if (ov.knob >= 0 && id == kInKnob0 + ov.knob) {
                knobTmp.fill(ov.value);
                src = knobTmp.data();
            }
            if (shown && xSource >= 0 && id == kInSlot0 + xSource) src = xAxis.data();
            ctx.inputs[id] = src;
        }
        // Stateful operators and ADAA start fresh (no ring memory: a delay reads 0). The whole curve is one block.
        OpState ops[kMaxStateful];
        // The same seeds as the first hit of the example note in the synth (unison voice 0).
        for (size_t k = 0; k < p.stateful.size(); ++k)
            if (isRandom(p.stateful[k])) ops[k].seed = rnd::seedFor(rnd::seedBase(seedId[uz(j)], p.randomCall[k]), static_cast<int>(kExampleNote), 0);
        AdaaState adaa;
        execute(p, ctx, kPoints, dst, EvalMode::Block, MathKind::Sqn, &adaa, ops);
        for (int i = 0; i < kPoints; ++i) dst[i] = finiteOr0(dst[i]);
    }
};

// The line that is drawn, from the formula's values.
void shape(Role role, const Series& raw, Series& disp) {
    switch (role) {
        case Role::Gate: {  // pulses: threshold 0.5 with hysteresis (0.45 / 0.55)
            bool on = false;
            for (int i = 0; i < kPoints; ++i) {
                if (!on && raw[uz(i)] >= 0.55f) on = true;
                else if (on && raw[uz(i)] <= 0.45f) on = false;
                disp[uz(i)] = on ? 1.0f : 0.0f;
            }
            break;
        }
        case Role::NoteIndex:
            for (int i = 0; i < kPoints; ++i) disp[uz(i)] = std::round(std::clamp(raw[uz(i)], -1000.0f, 1000.0f));  // half away from zero, like the engine
            break;
        default: disp = raw; break;
    }
}

void setAxes(Curve& c, const Series& disp) {
    const float kBeats = c.axisLen;  // the time axis: the key is held for `holdBeats`, then the release room
    float lo = disp[0], hi = disp[0];
    for (float v : disp) {
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    switch (c.role) {
        case Role::Osc: c.xMin = 0; c.xMax = 1; c.yMin = -1.25f; c.yMax = 1.25f; break;
        case Role::Shaper: c.xMin = -1; c.xMax = 1; c.yMin = -1.25f; c.yMax = 1.25f; break;
        case Role::Pitch: {
            const float m = niceUp(std::max(std::fabs(lo), std::fabs(hi)), {2, 6, 12, 24, 48, 96, 144});
            c.xMin = 0; c.xMax = kBeats; c.yMin = -m; c.yMax = m;
            break;
        }
        case Role::Amp: {
            const float top = niceUp(std::max(hi, 1.0f), {1, 2, 5, 10, 100});
            c.xMin = 0; c.xMax = kBeats;
            c.yMax = top * 1.12f;
            c.yMin = lo < -0.001f ? -niceUp(-lo, {1, 2, 5, 10, 100}) * 1.12f : -0.12f * top;
            break;
        }
        case Role::Gate: c.xMin = 0; c.xMax = kBeats; c.yMin = -0.12f; c.yMax = 1.12f; break;
        case Role::NoteIndex: {
            const float a = std::min(0.0f, std::floor(lo));
            const float b = std::max(a + 4.0f, std::ceil(hi));
            c.xMin = 0; c.xMax = kBeats; c.yMin = a - 0.5f; c.yMax = b + 0.5f;
            break;
        }
        case Role::Filter:
            c.xMin = kFilterMinHz; c.xMax = kFilterMaxHz; c.yMin = kFilterMinDb; c.yMax = kFilterMaxDb; c.logX = true;
            break;
    }
}

// Knobs the slot's program reads, ascending.
std::vector<int> knobsRead(const Program& p) {
    std::vector<int> k;
    for (uint8_t id : p.inputIds)
        if (id >= kInKnob0 && id < kInKnob0 + kNumKnobs) k.push_back(id - kInKnob0);
    std::sort(k.begin(), k.end());
    return k;
}

float knobStep(const ParamDoc& p) { return 0.02f * (p.max - p.min); }

// Place of the handle in normalised axis units for a knob value, plus the sampled lines for the Filter.
struct FilterState {
    FilterType type = FilterType::LowPass;
    float resonance = 0.2f;
};

}  // namespace

float effectiveKnob(const Document& d, int knob, int* macroOut) {
    if (macroOut) *macroOut = -1;
    if (knob < 0 || knob >= kNumKnobs) return 0.0f;
    for (const MacroBinding& b : d.macroBindings)
        if (b.knob == knob) {
            if (macroOut) *macroOut = b.macro;
            const float m = d.macros[uz(b.macro)].value;
            return b.lo + m * (b.hi - b.lo);
        }
    return d.knobs[uz(knob)].value;
}

float filterCutoffHz(float semitones, float noteHz, float sampleRate) {
    const float st = std::clamp(semitones, -120.0f, 120.0f);
    const float f = noteHz * std::exp2(st / 12.0f);
    return std::clamp(f, 20.0f, 0.45f * sampleRate);
}

float filterResponseDb(FilterType type, float resonance, float cutoffHz, float hz, float sampleRate) {
    // The engine's TPT filter: damping k = 2 - 2 min(res, 0.98); with the warped frequency ratio w = tan(pi f / sr) / tan(pi fc / sr)
    // the low-pass is 1 / (1 - w^2 + j k w), the high-pass w^2 of it, the band-pass k w of it.
    const double k = 2.0 - 2.0 * std::min(0.98, static_cast<double>(std::clamp(resonance, 0.0f, 1.0f)));
    const double f = std::clamp(static_cast<double>(hz), 1.0, 0.499 * static_cast<double>(sampleRate));
    const double w = std::tan(static_cast<double>(kPi) * f / static_cast<double>(sampleRate)) / std::tan(static_cast<double>(kPi) * static_cast<double>(cutoffHz) / static_cast<double>(sampleRate));
    const double den = std::sqrt((1.0 - w * w) * (1.0 - w * w) + k * k * w * w);
    const double num = type == FilterType::LowPass ? 1.0 : (type == FilterType::HighPass ? w * w : k * w);
    return static_cast<float>(20.0 * std::log10(std::max(num / den, 1.0e-6)));
}

float clampHold(float beats) {
    if (!(beats == beats)) return kHeldBeats;
    return std::clamp(beats, kMinHoldBeats, kMaxHoldBeats);
}

float Curve::normX(float v) const {
    if (logX) return xMax > xMin && v > 0.0f ? std::log(v / xMin) / std::log(xMax / xMin) : 0.0f;
    return xMax > xMin ? (v - xMin) / (xMax - xMin) : 0.0f;
}
float Curve::fromNormX(float n) const { return logX ? xMin * std::pow(xMax / xMin, n) : xMin + n * (xMax - xMin); }

// ------------------------------------------------------------------------------------------------ compile

bool CurveSource::update(const Document& d) {
    PatchDef def = toPatchDef(d);
    def.skipCostRejection = true;
    for (SlotDef& s : def.slots) s.adaa = false;  // the transfer curve is the memoryless one (ADAA averages neighbouring samples)
    std::string key;
    for (size_t i = 0; i < def.slots.size(); ++i) {
        const SlotDef& s = def.slots[i];
        key += std::to_string(d.slots[i].id) + '|' + std::to_string(static_cast<int>(s.role)) + '|' + std::to_string(s.pitchSource) + '|' + std::to_string(s.oversample) + (s.adaa ? 'a' : '-') + '|' + s.formula + '\n';
    }
    for (const BlockCopy& b : def.blocks) {
        key += "B" + b.id + '|' + std::to_string(b.roles) + '|' + std::to_string(b.maxFrequencyHz) + '|' + b.formula + '|';
        for (const std::string& p : b.params) key += p + ',';
        key += '\n';
    }
    auto ref = [&](const NodeRef& r) { return std::to_string(r.morph) + ':' + std::to_string(r.index); };
    for (const MorphDef& m : def.morphs)
        key += std::string("M") + (m.present ? '1' : '0') + ref(m.a) + ref(m.b) + std::to_string(static_cast<int>(m.method)) + std::to_string(static_cast<int>(m.mix)) + '|' + m.control + '\n';
    key += std::string("X") + (def.xy.corners ? '1' : '0');
    for (const NodeRef& r : def.xy.corner) key += ref(r);
    key += std::to_string(static_cast<int>(def.xy.mix));
    key += 'L' + std::to_string(def.languageVersion);
    if (key == key_) return false;
    key_ = key;
    ++compiles_;

    // The same fallback as Session::compileAndPublish: a slot with errors keeps its last good formula ("0" if there never was one).
    const size_t n = def.slots.size();
    std::vector<char> bad(n, 0);
    PatchCompileResult res = compilePatch(def);
    auto mark = [&](const std::vector<SlotError>& errs) {
        for (const SlotError& e : errs)
            if (e.slot >= 0 && e.slot < static_cast<int>(n)) bad[uz(e.slot)] = 1;
    };
    if (!res.patch) mark(res.errors);
    for (size_t i = 0; i < n; ++i)
        if (!bad[i]) lastGood_[d.slots[i].id] = def.slots[i].formula;
    auto anyBad = [&] { return std::any_of(bad.begin(), bad.end(), [](char b) { return b != 0; }); };
    for (int round = 0; round < 2 && !res.patch && anyBad(); ++round) {
        for (size_t i = 0; i < n; ++i)
            if (bad[i]) {
                const auto g = lastGood_.find(d.slots[i].id);
                def.slots[i].formula = round == 0 && g != lastGood_.end() ? g->second : "0";
            }
        res = compilePatch(def);
        if (!res.patch) mark(res.errors);
    }
    ok_ = res.patch != nullptr;
    roles_.clear();
    programs_.clear();
    fallback_.assign(bad.begin(), bad.end());
    if (ok_)
        for (const CompiledSlot& s : res.patch->slots) {
            roles_.push_back(s.role);
            programs_.push_back(s.program);
        }
    return true;
}

// ------------------------------------------------------------------------------------------------ curves

// The place on the curve a knob moves most, found between the samples (parabola through the sensitivity peak, then a linear
// look-up of x and y). Picking only the best sample index would make the handle hop from sample to sample (about 1.7 px
// each) and the knob follow it in jerks while it is dragged.
struct Peak { float x, y; };
Peak sensitivePeak(const Series& xs, const Series& da, const Series& db, const Series& shown) {
    int at = 0;
    float sens = 0.0f;
    Series s{};
    for (int i = 0; i < kPoints; ++i) {
        s[uz(i)] = std::fabs(db[uz(i)] - da[uz(i)]);
        if (s[uz(i)] > sens * 1.000001f) { sens = s[uz(i)]; at = i; }
    }
    float f = static_cast<float>(at);
    if (at > 0 && at < kPoints - 1) {
        const float a = s[uz(at - 1)], b = s[uz(at)], c = s[uz(at + 1)];
        const float den = a - 2.0f * b + c;
        if (den < -1.0e-12f) f += std::clamp(0.5f * (a - c) / den, -0.5f, 0.5f);
    }
    const int i0 = std::clamp(static_cast<int>(std::floor(f)), 0, kPoints - 2);
    const float t = f - static_cast<float>(i0);
    return {xs[uz(i0)] + t * (xs[uz(i0 + 1)] - xs[uz(i0)]), shown[uz(i0)] + t * (shown[uz(i0 + 1)] - shown[uz(i0)])};
}

Curve CurveSource::curve(const Document& d, int slot, float holdBeats, float axisLen) const {
    Curve c;
    c.slot = slot;
    c.holdBeats = clampHold(holdBeats);
    c.axisLen = std::max(axisLen, axisBeats(c.holdBeats));
    if (!ok_ || slot < 0 || slot >= static_cast<int>(programs_.size()) || programs_.size() != d.slots.size() || d.slots[uz(slot)].role != roles_[uz(slot)])
        return c;
    const Role role = roles_[uz(slot)];
    c.role = role;
    c.valid = true;
    c.fallback = uz(slot) < fallback_.size() && fallback_[uz(slot)];

    Runner r(d, programs_, role, slot, c.holdBeats, c.axisLen);
    for (int j = 0; j < slot; ++j) r.run(j, r.out[uz(j)].data());
    Series raw{}, disp{};
    r.run(slot, raw.data(), {}, true);
    c.x = r.xAxis;
    FilterState fs;
    fs.type = static_cast<FilterType>(static_cast<int>(d.setting(Setting::FilterType)));
    fs.resonance = static_cast<float>(effectiveSetting(d, Setting::FilterResonance));
    const std::vector<int> used = knobsRead(programs_[uz(slot)]);

    if (role == Role::Filter) {
        const int kGhost = static_cast<int>(std::lround(static_cast<double>(kPoints - 1) / c.axisLen));  // one beat later
        setAxes(c, raw);
        const float fc0 = filterCutoffHz(raw[0]), fc1 = filterCutoffHz(raw[uz(kGhost)]);
        for (int i = 0; i < kPoints; ++i) {
            const float u = static_cast<float>(i) / static_cast<float>(kPoints - 1);
            c.x[uz(i)] = kFilterMinHz * std::pow(kFilterMaxHz / kFilterMinHz, u);
            c.y[uz(i)] = filterResponseDb(fs.type, fs.resonance, fc0, c.x[uz(i)]);
            c.y2[uz(i)] = filterResponseDb(fs.type, fs.resonance, fc1, c.x[uz(i)]);
        }
        c.hasGhost = std::fabs(std::log2(fc1 / fc0)) * 12.0f > 0.25f;
        c.hasMarker = true;
        c.markerX = kExampleHz;
        c.markerY = filterResponseDb(fs.type, fs.resonance, fc0, kExampleHz);
        // One handle: the knob that moves the cutoff most (they all sit on the cutoff, several would lie on top of each other).
        int best = -1;
        float bestSens = 1.0e-3f;
        for (int k : used) {
            const ParamDoc& pd = d.knobs[uz(k)];
            if (!(pd.max > pd.min)) continue;
            const float v = effectiveKnob(d, k), e = knobStep(pd);
            Series a{}, b{};
            r.run(slot, a.data(), {k, v - e}, true);
            r.run(slot, b.data(), {k, v + e}, true);
            const float sens = std::fabs(b[0] - a[0]);
            if (sens > bestSens) { bestSens = sens; best = k; }
        }
        if (best >= 0) {
            Handle h;
            h.knob = best;
            int m = -1;
            h.value = effectiveKnob(d, best, &m);
            h.macro = m;
            h.locked = m >= 0;
            h.min = d.knobs[uz(best)].min;
            h.max = d.knobs[uz(best)].max;
            h.x = fc0;
            h.y = filterResponseDb(fs.type, fs.resonance, fc0, fc0);
            c.handles.push_back(h);
        }
        return c;
    }

    shape(role, raw, disp);
    c.y = disp;
    setAxes(c, disp);
    if (role == Role::Gate) {
        for (int i = 0; i < kPoints; ++i) c.y2[uz(i)] = std::clamp(raw[uz(i)], 0.0f, 1.0f);  // what the engine multiplies with
        c.hasGhost = false;
        for (int i = 0; i < kPoints; ++i)
            if (std::fabs(c.y2[uz(i)] - disp[uz(i)]) > 0.02f) { c.hasGhost = true; break; }
    }
    const float span = c.yMax - c.yMin;
    for (int k : used) {
        if (static_cast<int>(c.handles.size()) >= kMaxHandles) break;
        const ParamDoc& pd = d.knobs[uz(k)];
        if (!(pd.max > pd.min)) continue;
        int m = -1;
        const float v = effectiveKnob(d, k, &m), e = knobStep(pd);
        Series a{}, b{}, da{}, db{};
        r.run(slot, a.data(), {k, v - e}, true);
        r.run(slot, b.data(), {k, v + e}, true);
        shape(role, a, da);
        shape(role, b, db);
        float sens = 0.0f;
        for (int i = 0; i < kPoints; ++i) sens = std::max(sens, std::fabs(db[uz(i)] - da[uz(i)]));
        if (sens < 1.0e-3f * span) continue;  // the knob does not move this curve (visibly)
        const Peak pk = sensitivePeak(c.x, da, db, disp);
        Handle h;
        h.knob = k;
        h.value = v;
        h.macro = m;
        h.locked = m >= 0;
        h.min = pd.min;
        h.max = pd.max;
        h.x = pk.x;
        h.y = pk.y;
        c.handles.push_back(h);
    }
    return c;
}

// ------------------------------------------------------------------------------------------------ dragging

namespace {

// All distances are in plot units (0..1 along each axis).
constexpr int kFirstSteps = 64;          // samples over the knob range, then halved where the place moves further than kStepLen
constexpr float kStepLen = 0.01f;
constexpr int kMaxDepth = 5;
constexpr float kSmoothX = 0.035f;       // smoothing: neighbours this close in x ...
constexpr float kSmoothY = 0.1f;         // ... and y (a larger step belongs to the path)
constexpr float kNoiseY = 0.045f;        // smoothing moves a place at most this far (about half the grid noise, peak to peak)
constexpr float kFlatX = 0.004f;         // narrower than this: a vertical piece
constexpr float kSkeletonTol = 0.012f;   // the smoothed path is reduced to straight pieces that stay this close to it
constexpr float kReachFactor = 1.5f;     // how far the handle may travel along the path for one pointer move ...
constexpr float kReachMargin = 0.02f;    // ... plus this
constexpr float kQuick = 0.05f;          // a pointer move this long is a quick one (some 15 points)
constexpr float kOnPath = 0.012f;        // the pointer is right on the path ...
constexpr float kOffPath = 0.04f;        // ... and the reachable places are further than this: go there
constexpr float kEndSnap = 0.003f;       // this close to an end of the path is the end of the knob range
constexpr float kPushSnap = 0.02f;       // the same for a pointer pushed past the edge of the box on which that end lies
constexpr float kBeyond = 0.25f;         // the path is followed this far outside the plot
constexpr float kLeastWay = 0.3f;        // the pointer's way for the whole knob range is at least this long, everywhere in proportion
constexpr float kWildLength = 4.0f;      // a longer path only comes from a place that hops back and forth

struct Point {
    float v, x, y;
};

float len(float dx, float dy) { return std::sqrt(dx * dx + dy * dy); }

// Distance of p from the segment a-b and the position (0..1) of the closest point on it.
std::pair<float, float> toSegment(float px, float py, float ax, float ay, float bx, float by) {
    const float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    const float t = l2 > 1.0e-12f ? std::clamp(((px - ax) * dx + (py - ay) * dy) / l2, 0.0f, 1.0f) : 0.0f;
    return {len(px - (ax + t * dx), py - (ay + t * dy)), t};
}

// The grid noise sits in y (the curve's value between two of its samples): y is replaced by the straight line fitted through the
// neighbours that are close in x, evaluated at the sample's x. A straight line stays as it is, the ends included, and a vertical
// piece is left alone.
std::vector<Point> smoothed(const std::vector<Point>& in) {
    const int n = static_cast<int>(in.size());
    std::vector<Point> out = in;
    for (int i = 0; i < n; ++i) {
        const Point& c = in[uz(i)];
        auto near = [&](int j) { return std::fabs(in[uz(j)].x - c.x) <= kSmoothX && std::fabs(in[uz(j)].y - c.y) <= kSmoothY; };
        int first = i, last = i;
        while (first > 0 && near(first - 1)) --first;
        while (last + 1 < n && near(last + 1)) ++last;
        float mx = 0.0f, my = 0.0f, lo = c.x, hi = c.x;
        for (int j = first; j <= last; ++j) {
            mx += in[uz(j)].x;
            my += in[uz(j)].y;
            lo = std::min(lo, in[uz(j)].x);
            hi = std::max(hi, in[uz(j)].x);
        }
        if (hi - lo < kFlatX) continue;
        mx /= static_cast<float>(last - first + 1);
        my /= static_cast<float>(last - first + 1);
        float sxx = 0.0f, sxy = 0.0f;
        for (int j = first; j <= last; ++j) {
            sxx += (in[uz(j)].x - mx) * (in[uz(j)].x - mx);
            sxy += (in[uz(j)].x - mx) * (in[uz(j)].y - my);
        }
        out[uz(i)].y = std::clamp(my + (sxx > 0.0f ? sxy / sxx : 0.0f) * (c.x - mx), c.y - kNoiseY, c.y + kNoiseY);
    }
    return out;
}

// Makes `s` never fall, keeping it as close to the given values as possible (pool adjacent violators).
void neverFalling(std::vector<float>& s) {
    std::vector<std::pair<float, int>> block;  // mean, length
    for (float v : s) {
        std::pair<float, int> b{v, 1};
        while (!block.empty() && block.back().first >= b.first) {
            const auto a = block.back();
            block.pop_back();
            b = {(a.first * static_cast<float>(a.second) + b.first * static_cast<float>(b.second)) / static_cast<float>(a.second + b.second), a.second + b.second};
        }
        block.push_back(b);
    }
    size_t at = 0;
    for (const auto& b : block)
        for (int i = 0; i < b.second; ++i) s[at++] = b.first;
}

// Douglas-Peucker: the indices of the points that are needed to stay within kSkeletonTol.
std::vector<int> skeleton(const std::vector<Point>& p) {
    std::vector<int> keep{0, static_cast<int>(p.size()) - 1};
    std::vector<std::pair<int, int>> todo{{0, static_cast<int>(p.size()) - 1}};
    while (!todo.empty()) {
        const auto [a, b] = todo.back();
        todo.pop_back();
        float worst = kSkeletonTol;
        int at = -1;
        for (int i = a + 1; i < b; ++i) {
            const float d = toSegment(p[uz(i)].x, p[uz(i)].y, p[uz(a)].x, p[uz(a)].y, p[uz(b)].x, p[uz(b)].y).first;
            if (d > worst) { worst = d; at = i; }
        }
        if (at < 0) continue;
        keep.push_back(at);
        todo.push_back({a, at});
        todo.push_back({at, b});
    }
    std::sort(keep.begin(), keep.end());
    return keep;
}

}  // namespace

Drag::Nearest Drag::nearest(float x, float y, float sLo, float sHi) const {
    Nearest best{s_, 1.0e30f};
    for (size_t i = 0; i + 1 < path_.size(); ++i) {
        const Vertex &a = path_[i], &b = path_[i + 1];
        if (b.s < sLo || a.s > sHi) continue;
        const float l = b.s - a.s;
        // The part of the piece inside [sLo, sHi].
        const float t0 = l > 0.0f ? std::clamp((sLo - a.s) / l, 0.0f, 1.0f) : 0.0f, t1 = l > 0.0f ? std::clamp((sHi - a.s) / l, 0.0f, 1.0f) : 0.0f;
        const float ax = a.x + t0 * (b.x - a.x), ay = a.y + t0 * (b.y - a.y), bx = a.x + t1 * (b.x - a.x), by = a.y + t1 * (b.y - a.y);
        const auto [d, t] = toSegment(x, y, ax, ay, bx, by);
        const float s = a.s + (t0 + t * (t1 - t0)) * l;
        // Of two places equally near, the one closer to where the handle is.
        if (d < best.dist - 1.0e-5f || (d < best.dist + 1.0e-5f && std::fabs(s - s_) < std::fabs(best.s - s_))) best = {s, d};
    }
    return best;
}

float Drag::valueAt(float s) const {
    const float total = path_.empty() ? 0.0f : path_.back().s;
    if (table_.empty()) return startValue_;
    if (s <= kEndSnap && total > 2.0f * kEndSnap) return min_;
    if (s >= total - kEndSnap && total > 2.0f * kEndSnap) return max_;
    const auto hi = std::lower_bound(table_.begin(), table_.end(), s, [](const Sample& a, float b) { return a.s < b; });
    if (hi == table_.begin()) return hi->v;
    if (hi == table_.end()) return table_.back().v;
    const auto lo = hi - 1;
    const float l = hi->s - lo->s;
    return std::clamp(l > 0.0f ? lo->v + (s - lo->s) / l * (hi->v - lo->v) : hi->v, min_, max_);
}

float Drag::moveTo(float nx, float ny) {
    if (wild_) return std::clamp(startValue_ + ((nx - lastX_) + (ny - lastY_)) * (max_ - min_), min_, max_);
    nx += shiftX_;
    ny += shiftY_;
    const float x = std::clamp(nx, x0_, x1_), y = std::clamp(ny, y0_, y1_);
    const float moved = len(x - lastX_, y - lastY_);
    if (moved < 1.0e-6f && nx == x && ny == y) { rawX_ = nx; rawY_ = ny; return valueAt(s_); }
    lastX_ = x;
    lastY_ = y;
    const float reach = kReachFactor * moved + kReachMargin;
    Nearest n = nearest(x, y, s_ - reach, s_ + reach);
    if (n.dist > kOffPath) {
        const Nearest anywhere = nearest(x, y, 0.0f, path_.empty() ? 0.0f : path_.back().s);
        if (anywhere.dist <= kOnPath) n = anywhere;
    }
    const float before = s_;
    s_ = n.s;
    // Past the edge of the box on which the path ends: that is the end, however the last piece of the path is slanted.
    for (const Vertex* end : {&path_.front(), &path_.back()})
    {
        const bool wide = x1_ - x0_ > kPushSnap, high = y1_ - y0_ > kPushSnap;  // a straight path has no edge across it
        const bool pushed = (wide && ((nx < x0_ && end->x <= x0_ + kFlatX) || (nx > x1_ && end->x >= x1_ - kFlatX))) ||
                            (high && ((ny < y0_ && end->y <= y0_ + kFlatX) || (ny > y1_ && end->y >= y1_ - kFlatX)));
        if (pushed && std::fabs(s_ - end->s) <= kPushSnap) s_ = end->s;
    }
    // Where the path bends, the nearest place can leap: the handle runs there, never faster than the pointer allows, and catches up
    // with the next moves. A quick move goes there at once.
    const float way = std::max(moved, len(nx - rawX_, ny - rawY_)), most = way > kQuick ? 1.0e30f : kReachFactor * way;
    rawX_ = nx;
    rawY_ = ny;
    s_ = std::clamp(s_, before - most, before + most);
    return valueAt(s_);
}

std::optional<Drag> CurveSource::startDrag(const Document& d, int slot, int knob, const Curve& axes) const {
    if (!ok_ || slot < 0 || slot >= static_cast<int>(programs_.size()) || programs_.size() != d.slots.size() || knob < 0 || knob >= kNumKnobs) return std::nullopt;
    const Role role = roles_[uz(slot)];
    const ParamDoc& pd = d.knobs[uz(knob)];
    if (!(pd.max > pd.min)) return std::nullopt;
    Runner r(d, programs_, role, slot, axes.holdBeats, axes.axisLen);
    for (int j = 0; j < slot; ++j) r.run(j, r.out[uz(j)].data());
    FilterState fs;
    fs.type = static_cast<FilterType>(static_cast<int>(d.setting(Setting::FilterType)));
    fs.resonance = static_cast<float>(effectiveSetting(d, Setting::FilterResonance));
    const float e = knobStep(pd), span = axes.yMax - axes.yMin;

    // Where the handle sits for knob value v (the same rule as curve()), inside the plot. false: the knob moves nothing there.
    auto place = [&](float v, float& x, float& y) {
        Series raw{};
        if (role == Role::Filter) {
            r.run(slot, raw.data(), {knob, v}, true);
            const float fc = filterCutoffHz(raw[0]);
            x = axes.normX(fc);
            y = axes.normY(filterResponseDb(fs.type, fs.resonance, fc, fc));
        } else {
            Series a{}, b{}, da{}, db{}, dm{};
            r.run(slot, a.data(), {knob, v - e}, true);
            r.run(slot, raw.data(), {knob, v}, true);
            r.run(slot, b.data(), {knob, v + e}, true);
            shape(role, a, da);
            shape(role, b, db);
            shape(role, raw, dm);
            float sens = 0.0f;
            for (int i = 0; i < kPoints; ++i) sens = std::max(sens, std::fabs(db[uz(i)] - da[uz(i)]));
            if (sens < 1.0e-3f * span) return false;
            const Peak pk = sensitivePeak(axes.x, da, db, dm);
            x = axes.normX(pk.x);
            y = axes.normY(pk.y);
        }
        // A place outside the plot is drawn on its edge; the path goes on out there (a little, not to -inf dB), so a pointer on the
        // edge gives the value that just reaches it, not the far end of the knob.
        x = std::clamp(x, -kBeyond, 1.0f + kBeyond);
        y = std::clamp(y, -kBeyond, 1.0f + kBeyond);
        return true;
    };

    Drag drag;
    drag.min_ = pd.min;
    drag.max_ = pd.max;
    drag.startValue_ = std::clamp(effectiveKnob(d, knob), pd.min, pd.max);

    // The path: where the knob moves nothing, the handle stays at the place before (or after) that stretch.
    std::vector<Point> raw;
    std::vector<float> missed;  // values before the first place
    auto add = [&](float v, bool has, float x, float y) {
        if (!has && raw.empty()) { missed.push_back(v); return; }
        if (!has) { x = raw.back().x; y = raw.back().y; }
        for (float m : missed) raw.push_back({m, x, y});
        missed.clear();
        raw.push_back({v, x, y});
    };
    struct Eval { float v, x, y; bool has; };
    auto eval = [&](float v) {
        Eval q{v, 0.0f, 0.0f, false};
        q.has = place(v, q.x, q.y);
        return q;
    };
    std::function<void(const Eval&, const Eval&, int)> refine = [&](const Eval& a, const Eval& b, int depth) {
        if (depth < kMaxDepth && a.has && b.has && len(b.x - a.x, b.y - a.y) > kStepLen) {
            const Eval m = eval(0.5f * (a.v + b.v));
            refine(a, m, depth + 1);
            refine(m, b, depth + 1);
            return;
        }
        add(b.v, b.has, b.x, b.y);
    };
    Eval prev = eval(pd.min);
    add(prev.v, prev.has, prev.x, prev.y);
    for (int j = 1; j <= kFirstSteps; ++j) {
        const Eval next = eval(j == kFirstSteps ? pd.max : pd.min + (pd.max - pd.min) * static_cast<float>(j) / static_cast<float>(kFirstSteps));
        refine(prev, next, 0);
        prev = next;
    }
    if (raw.size() < 2) return std::nullopt;

    const std::vector<Point> sm = smoothed(raw);
    const std::vector<int> keep = skeleton(sm);
    drag.path_.push_back({sm.front().x, sm.front().y, 0.0f});
    drag.x0_ = drag.x1_ = sm.front().x;
    drag.y0_ = drag.y1_ = sm.front().y;
    std::vector<float> along{0.0f};  // the arc length of every sample on the skeleton
    for (size_t k = 1; k < keep.size(); ++k) {
        const Point &a = sm[uz(keep[k - 1])], &b = sm[uz(keep[k])];
        const float s0 = drag.path_.back().s, l = len(b.x - a.x, b.y - a.y);
        for (int i = keep[k - 1] + 1; i <= keep[k]; ++i) along.push_back(s0 + l * (i == keep[k] ? 1.0f : toSegment(sm[uz(i)].x, sm[uz(i)].y, a.x, a.y, b.x, b.y).second));
        drag.path_.push_back({b.x, b.y, s0 + l});
    }
    neverFalling(along);
    drag.wild_ = drag.path_.back().s > kWildLength;

    // The handle's own place at the start; the path is moved so that it lies exactly there: grabbing changes nothing.
    const auto at = [&](float s) {
        size_t k = 1;
        while (k + 1 < drag.path_.size() && drag.path_[k].s < s) ++k;
        const Drag::Vertex &a = drag.path_[k - 1], &b = drag.path_[k];
        const float t = b.s > a.s ? std::clamp((s - a.s) / (b.s - a.s), 0.0f, 1.0f) : 0.0f;
        return std::pair{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y)};
    };
    const auto startOn = [&](const std::vector<float>& s) {
        size_t i = 1;
        while (i + 1 < sm.size() && sm[i].v < drag.startValue_) ++i;
        const float dv = sm[i].v - sm[i - 1].v;
        return s[i - 1] + (dv > 0.0f ? std::clamp((drag.startValue_ - sm[i - 1].v) / dv, 0.0f, 1.0f) : 0.0f) * (s[i] - s[i - 1]);
    };
    float px = 0.0f, py = 0.0f;
    if (!place(drag.startValue_, px, py)) std::tie(px, py) = at(startOn(along));

    // Stretched: every piece keeps its direction, or nearly, but is long enough for the values on it.
    if (!drag.wild_) {
        const float before = drag.path_.back().s, perValue = kLeastWay / std::max(pd.max - pd.min, 1.0e-9f);
        std::vector<float> longer{0.0f};
        for (size_t i = 1; i < along.size(); ++i) longer.push_back(longer.back() + std::max(along[i] - along[i - 1], perValue * (sm[i].v - sm[i - 1].v)));
        float dx = 1.0f, dy = 0.0f;  // of the last piece with a direction; a handle that never moves is dragged to the right
        std::vector<Drag::Vertex> path{drag.path_.front()};
        for (size_t k = 1; k < keep.size(); ++k) {
            const Drag::Vertex &a = drag.path_[k - 1], &b = drag.path_[k];
            const float l = b.s - a.s, s = longer[uz(keep[k])], step = s - path.back().s;
            if (l > 1.0e-6f) { dx = (b.x - a.x) / l; dy = (b.y - a.y) / l; }
            // A piece that is mostly added runs level or upright, whichever is closer, so that a straight drag reaches its end.
            const bool level = std::fabs(dx) >= std::fabs(dy), added = step > 1.5f * l;
            const float ux = !added ? dx : level ? std::copysign(1.0f, dx) : 0.0f, uy = !added ? dy : level ? 0.0f : std::copysign(1.0f, dy);
            path.push_back({path.back().x + step * ux, path.back().y + step * uy, s});
        }
        drag.path_ = std::move(path);
        along = std::move(longer);
        drag.stretch_ = drag.path_.back().s / std::max(before, 1.0e-6f);
        const auto now = at(startOn(along));
        drag.shiftX_ = now.first - px;
        drag.shiftY_ = now.second - py;
    }
    for (const Drag::Vertex& p : drag.path_) {
        drag.x0_ = std::min(drag.x0_, p.x);
        drag.x1_ = std::max(drag.x1_, p.x);
        drag.y0_ = std::min(drag.y0_, p.y);
        drag.y1_ = std::max(drag.y1_, p.y);
    }
    for (size_t i = 0; i < sm.size(); ++i) drag.table_.push_back({along[i], sm[i].v});

    // The handle starts where its present value is.
    drag.s_ = startOn(along);
    drag.rawX_ = px + drag.shiftX_;
    drag.rawY_ = py + drag.shiftY_;
    drag.lastX_ = drag.wild_ ? px : std::clamp(px + drag.shiftX_, drag.x0_, drag.x1_);
    drag.lastY_ = drag.wild_ ? py : std::clamp(py + drag.shiftY_, drag.y0_, drag.y1_);
    return drag;
}

std::optional<float> CurveSource::dragKnob(const Document& d, int slot, int knob, float tx, float ty, const Curve& axes) const {
    auto drag = startDrag(d, slot, knob, axes);
    if (!drag) return std::nullopt;
    return drag->moveTo(axes.normX(tx), axes.normY(ty));
}

}  // namespace sqn::curves
