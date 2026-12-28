// Curve display per role (package 7): sampling a compiled formula over the axis of its role, the handles that belong to knobs, and
// dragging a handle (the knob value that brings the place on the curve to the mouse).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "sqn/curves.h"
#include "sqn/ui_logic.h"

static int gFailures = 0, gChecks = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs(static_cast<double>(a) - static_cast<double>(b)) <= (tol))

namespace {
using namespace sqn;
using namespace sqn::curves;

Document makeDoc(const std::vector<std::pair<Role, std::string>>& slots) {
    Document d;
    for (const auto& s : slots) {
        SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back(sd);
    }
    return d;
}
void setKnob(Document& d, int k, float value, float lo, float hi) {
    d.knobs[static_cast<size_t>(k)].value = d.knobs[static_cast<size_t>(k)].def = value;
    d.knobs[static_cast<size_t>(k)].min = lo;
    d.knobs[static_cast<size_t>(k)].max = hi;
}
const Handle* handleFor(const Curve& c, int knob) {
    for (const Handle& h : c.handles)
        if (h.knob == knob) return &h;
    return nullptr;
}

void oscCurve() {
    Document d = makeDoc({{Role::Osc, "k1 * sin1(ph)"}});
    setKnob(d, 0, 0.5f, 0.0f, 1.0f);
    CurveSource src;
    CHECK(src.update(d));
    const Curve c = src.curve(d, 0);
    CHECK(c.valid && !c.fallback && c.role == Role::Osc);
    NEAR(c.x[0], 0.0f, 1e-6);
    NEAR(c.x[kPoints - 1], 1.0f, 1e-6);
    NEAR(c.xMin, 0.0f, 0);
    NEAR(c.xMax, 1.0f, 0);
    for (int i = 0; i < kPoints; ++i) NEAR(c.y[static_cast<size_t>(i)], 0.5 * std::sin(6.283185307179586 * c.x[static_cast<size_t>(i)]), 1e-4);
    const Handle* h = handleFor(c, 0);
    CHECK(h != nullptr);
    if (h) {
        CHECK(!h->locked);
        NEAR(std::fabs(h->y), 0.5f, 0.01);  // on a peak of the wave
        NEAR(h->value, 0.5f, 1e-6);
        // Dragging the handle up to level 0.9 sets the knob to 0.9 (it is the amplitude).
        const auto v = src.dragKnob(d, 0, 0, h->x, std::copysign(0.9f, h->y), c);
        CHECK(v.has_value());
        if (v) NEAR(*v, 0.9f, 0.01);
        const auto lo = src.dragKnob(d, 0, 0, h->x, std::copysign(0.0f, h->y), c);
        if (lo) NEAR(*lo, 0.0f, 0.01);
        const auto over = src.dragKnob(d, 0, 0, h->x, std::copysign(5.0f, h->y), c);  // beyond the range: stays inside it
        if (over) CHECK(*over <= 1.0f && *over >= 0.9f);
    }
    // A knob move needs no recompile; a formula change does.
    d.knobs[0].value = 0.8f;
    CHECK(!src.update(d));
    NEAR(src.curve(d, 0).y[32], 0.8 * std::sin(6.283185307179586 * 32.0 / 127.0), 1e-4);
    d.slots[0].formula = "sin1(ph)";
    CHECK(src.update(d));
    CHECK(src.curve(d, 0).handles.empty());  // no knob read: no handle
}

void timeRoles() {
    // Pitch: semitones over four beats, the axis ends jump in steps.
    Document d = makeDoc({{Role::Osc, "sin1(ph)"}, {Role::Pitch, "k1 * beat"}, {Role::Amp, "gate * k2"}, {Role::Gate, "beat_frac < 0.5"}, {Role::NoteIndex, "floor(beat)"}});
    setKnob(d, 0, 2.0f, 0.0f, 12.0f);
    setKnob(d, 1, 0.8f, 0.0f, 1.0f);
    CurveSource src;
    src.update(d);
    const Curve p = src.curve(d, 1);
    CHECK(p.valid && p.role == Role::Pitch);
    NEAR(p.xMin, 0, 0);
    NEAR(p.xMax, kBeats, 0);
    NEAR(p.x[kPoints - 1], kBeats, 1e-5);
    for (int i = 0; i < kPoints; ++i) NEAR(p.y[static_cast<size_t>(i)], 2.0 * p.x[static_cast<size_t>(i)], 1e-4);  // beat axis, semitones
    CHECK(p.yMax >= 8.0f && p.yMin <= -8.0f);
    CHECK(handleFor(p, 0) != nullptr);
    if (const Handle* h = handleFor(p, 0)) {
        NEAR(h->x, kBeats, 1e-5);  // the end of the ramp reacts most
        const auto v = src.dragKnob(d, 1, 0, 4.0f, 6.0f, p);
        CHECK(v.has_value());
        if (v) NEAR(*v, 1.5f, 0.05);  // y = k1 * 4 = 6
    }

    // Amp: the key is held for three beats, then released (gate = 0, t_off runs).
    const Curve a = src.curve(d, 2);
    CHECK(a.role == Role::Amp);
    NEAR(a.y[0], 0.8f, 1e-6);
    NEAR(a.y[kPoints - 1], 0.0f, 1e-6);
    CHECK(a.yMin < 0.0f && a.yMin > -0.5f && a.yMax >= 1.0f);  // zero sits just above the lower edge

    // Gate: pulses (Ein/Aus) of half a beat at beats 0, 1, 2, 3 and the start of the next one at beat 4 (the last point).
    const Curve g = src.curve(d, 3);
    int rises = 0;
    bool prev = false;
    for (float v : g.y) {
        CHECK(v == 0.0f || v == 1.0f);
        if (v > 0.5f && !prev) ++rises;
        prev = v > 0.5f;
    }
    CHECK(rises == 5);

    // Note-Index: steps, whole numbers.
    const Curve n = src.curve(d, 4);
    CHECK(n.role == Role::NoteIndex);
    for (float v : n.y) CHECK(v == std::round(v));
    NEAR(n.y[0], 0.0f, 0);
    NEAR(n.y[kPoints - 1], 4.0f, 0);
    CHECK(n.yMax >= 4.5f);
}

void holdTime() {
    // The note-off marker: the key is released at `hold` beats, the axis is hold + one beat of release room (longer when asked for).
    Document d = makeDoc({{Role::Osc, "sin1(ph)"}, {Role::Amp, "gate * 0.5 + (1 - gate) * exp(-t_off * 4)"}, {Role::Gate, "gate"}});
    CurveSource src;
    src.update(d);
    const Curve def = src.curve(d, 1);
    NEAR(def.holdBeats, kHeldBeats, 0);
    NEAR(def.xMax, kBeats, 0);
    const Curve c = src.curve(d, 1, 8.0f);
    NEAR(c.holdBeats, 8.0f, 0);
    NEAR(c.xMax, 9.0f, 0);
    NEAR(c.x[kPoints - 1], 9.0f, 1e-5);
    for (int i = 0; i < kPoints; ++i)
        if (c.x[static_cast<size_t>(i)] < 7.9f) NEAR(c.y[static_cast<size_t>(i)], 0.5f, 1e-6);  // held
    CHECK(c.y[kPoints - 1] < 0.5f * 0.5f);  // released in the last beat: falling
    const Curve g = src.curve(d, 2, 8.0f);
    CHECK(g.y[static_cast<size_t>(kPoints * 7 / 9 - 3)] == 1.0f && g.y[kPoints - 1] == 0.0f);
    // Clamped to the range, NaN gives the default.
    NEAR(src.curve(d, 1, 99.0f).holdBeats, kMaxHoldBeats, 0);
    NEAR(src.curve(d, 1, 0.0f).holdBeats, kMinHoldBeats, 0);
    NEAR(src.curve(d, 1, std::nanf("")).holdBeats, kHeldBeats, 0);
    // A longer axis than hold + release stays (the axis stands still while the marker is dragged); never shorter.
    NEAR(src.curve(d, 1, 3.0f, 10.0f).xMax, 10.0f, 0);
    NEAR(src.curve(d, 1, 9.0f, 5.0f).xMax, 10.0f, 0);
}

void shaperCurve() {
    Document d = makeDoc({{Role::Osc, "sin1(ph)"}, {Role::Shaper, "tanh(x * k1)"}});
    setKnob(d, 0, 2.0f, 0.1f, 20.0f);
    CurveSource src;
    src.update(d);
    const Curve c = src.curve(d, 1);
    CHECK(c.valid && c.role == Role::Shaper);
    NEAR(c.xMin, -1, 0);
    NEAR(c.xMax, 1, 0);
    NEAR(c.x[0], -1.0f, 1e-6);
    NEAR(c.x[kPoints - 1], 1.0f, 1e-6);
    for (int i = 0; i < kPoints; ++i) {
        NEAR(c.y[static_cast<size_t>(i)], std::tanh(2.0 * c.x[static_cast<size_t>(i)]), 2e-3);
        NEAR(c.y[static_cast<size_t>(i)], -c.y[static_cast<size_t>(kPoints - 1 - i)], 1e-5);  // odd function
    }
    const Handle* h = handleFor(c, 0);
    CHECK(h != nullptr);
    if (h) {
        // The handle sits at the bend of the curve; pulling it towards the middle makes the curve steeper (a larger knob value).
        const auto steeper = src.dragKnob(d, 1, 0, h->x * 0.5f, h->y, c);
        CHECK(steeper && *steeper > 3.0f);
        const auto softer = src.dragKnob(d, 1, 0, h->x * 1.5f, h->y, c);
        CHECK(softer && *softer < 1.6f);
    }
}

void filterCurve() {
    Document d = makeDoc({{Role::Osc, "sin1(ph)"}, {Role::Filter, "k1 * 12"}});
    setKnob(d, 0, 0.0f, -2.0f, 3.0f);
    d.settings[static_cast<size_t>(Setting::FilterType)] = 0;
    d.settings[static_cast<size_t>(Setting::FilterResonance)] = 0.2;
    CurveSource src;
    src.update(d);
    const Curve c = src.curve(d, 1);
    CHECK(c.valid && c.role == Role::Filter && c.logX);
    NEAR(c.x[0], kFilterMinHz, 1e-3);
    NEAR(c.x[kPoints - 1], kFilterMaxHz, 1.0);
    NEAR(c.y[0], 0.0f, 0.1);            // low-pass: unity in the pass band
    CHECK(c.y[kPoints - 1] < -40.0f);   // and nothing at the top
    CHECK(c.hasMarker);
    NEAR(c.markerX, 440.0f, 1e-3);
    NEAR(c.markerY, -20.0 * std::log10(1.6), 0.05);  // cutoff = tone: 1/k, k = 2 - 2 * 0.2
    CHECK(!c.hasGhost);
    // A cutoff that moves over time shows a second line.
    Document e = makeDoc({{Role::Osc, "sin1(ph)"}, {Role::Filter, "-beat * 12"}});
    CurveSource s2;
    s2.update(e);
    CHECK(s2.curve(e, 1).hasGhost);
    // The handle sits on the cutoff; dragging it right by an octave raises the knob by one (12 semitones).
    const Handle* h = handleFor(c, 0);
    CHECK(h != nullptr);
    if (h) {
        NEAR(h->x, 440.0f, 0.5);
        const auto v = src.dragKnob(d, 1, 0, 880.0f, h->y, c);
        CHECK(v.has_value());
        if (v) NEAR(*v, 1.0f, 0.03);
        // In small steps over the whole width: the value rises evenly, reaches both ends, and comes back the same way.
        auto drag = src.startDrag(d, 1, 0, c);
        CHECK(drag.has_value() && !drag->wild());
        if (drag)
            for (float gy : {0.0f, c.normY(h->y), 1.0f}) {
                float prev = drag->moveTo(0.0f, gy);
                NEAR(prev, -2.0f, 0);
                for (int i = 1; i <= 200; ++i) {
                    const float got = drag->moveTo(static_cast<float>(i) / 200.0f, gy);
                    CHECK(got >= prev - 1e-4f && got - prev < 0.12f);
                    prev = got;
                }
                NEAR(prev, 3.0f, 0);
                for (int i = 199; i >= 0; --i) {
                    const float got = drag->moveTo(static_cast<float>(i) / 200.0f, gy);
                    CHECK(got <= prev + 1e-4f && prev - got < 0.12f);
                    prev = got;
                }
            }
    }
    // Response of the three filter types at the cutoff and far away (engine.cpp: band-pass has gain 1 there).
    NEAR(filterResponseDb(FilterType::BandPass, 0.2f, 1000.0f, 1000.0f), 0.0f, 1e-3);
    CHECK(filterResponseDb(FilterType::BandPass, 0.2f, 1000.0f, 30.0f) < -20.0f);
    CHECK(filterResponseDb(FilterType::HighPass, 0.2f, 1000.0f, 20.0f) < -40.0f);
    NEAR(filterResponseDb(FilterType::HighPass, 0.2f, 1000.0f, 18000.0f), 0.0f, 1.0);
    CHECK(filterResponseDb(FilterType::LowPass, 0.95f, 1000.0f, 1000.0f) > 15.0f);  // resonance peak
    NEAR(filterCutoffHz(0.0f), 440.0f, 1e-3);
    NEAR(filterCutoffHz(12.0f), 880.0f, 1e-2);
    NEAR(filterCutoffHz(-200.0f), 20.0f, 0);  // clamped like the engine
}

void macroLock() {
    Document d = makeDoc({{Role::Osc, "k1 * sin1(ph)"}});
    setKnob(d, 0, 0.5f, 0.0f, 1.0f);
    d.macros[2].value = 0.25f;
    d.macroBindings.push_back({0, 2, 0.0f, 1.0f});
    CurveSource src;
    src.update(d);
    const Curve c = src.curve(d, 0);
    const Handle* h = handleFor(c, 0);
    CHECK(h != nullptr);
    if (h) {
        CHECK(h->locked && h->macro == 2);
        NEAR(h->value, 0.25f, 1e-6);  // the macro's result, not the knob's own value
        NEAR(std::fabs(h->y), 0.25f, 0.01);
    }
    CHECK(effectiveKnob(d, 0) == 0.25f);
    int m = -1;
    effectiveKnob(d, 0, &m);
    CHECK(m == 2);
    CHECK(effectiveKnob(d, 1) == d.knobs[1].value);
}

void errorsAndInvalid() {
    Document d = makeDoc({{Role::Osc, "sin1(ph)"}, {Role::Amp, "gate * 0.5"}});
    CurveSource src;
    src.update(d);
    const Curve good = src.curve(d, 1);
    CHECK(good.valid && !good.fallback);
    d.slots[1].formula = "gate * (";  // typo: the last good formula keeps showing
    CHECK(src.update(d));
    const Curve bad = src.curve(d, 1);
    CHECK(bad.valid && bad.fallback);
    NEAR(bad.y[0], 0.5f, 1e-6);
    // No oscillator at all: nothing compiles, no curve.
    Document none = makeDoc({{Role::Amp, "gate"}});
    CurveSource s2;
    s2.update(none);
    CHECK(!s2.curve(none, 0).valid);
    CHECK(!s2.curve(none, 5).valid);
    CHECK(!s2.curve(none, -1).valid);
    CHECK(!s2.dragKnob(none, 0, 0, 0, 0, Curve{}).has_value());
}

void lowerSlotsAndLimits() {
    // A slot that reads a lower slot sees that slot's curve values (here s1 is a ramp over the same axis).
    Document d = makeDoc({{Role::Osc, "ph"}, {Role::Shaper, "x + 0"}, {Role::Pitch, "s1 * 0 + beat"}});
    CurveSource src;
    src.update(d);
    const Curve p = src.curve(d, 2);
    CHECK(p.valid);
    NEAR(p.y[kPoints - 1], kBeats, 1e-4);
    // Stateful operators run (fresh state) and never produce NaN on the display.
    Document e = makeDoc({{Role::Osc, "sin1(ph)"}, {Role::Pitch, "integ(1.0) + delay(beat, 0.1)"}, {Role::Amp, "1 / (beat - beat)"}});
    CurveSource s2;
    s2.update(e);
    for (int s = 0; s < 3; ++s) {
        const Curve c = s2.curve(e, s);
        CHECK(c.valid);
        for (float v : c.y) CHECK(std::isfinite(v));
    }
    // Many knobs: at most kMaxHandles handles.
    std::string f = "0";
    for (int k = 1; k <= 12; ++k) f += " + k" + std::to_string(k) + " * sin1(ph * " + std::to_string(k) + ")";
    Document m = makeDoc({{Role::Osc, f}});
    for (int k = 0; k < 12; ++k) setKnob(m, k, 0.1f, 0.0f, 1.0f);
    CurveSource s3;
    s3.update(m);
    CHECK(static_cast<int>(s3.curve(m, 0).handles.size()) <= kMaxHandles);
    // Axis helpers: x log axis and y.
    Curve c;
    c.xMin = 20; c.xMax = 20000; c.logX = true; c.yMin = -36; c.yMax = 24;
    NEAR(c.normX(20), 0, 1e-6);
    NEAR(c.normX(20000), 1, 1e-6);
    NEAR(c.fromNormX(c.normX(440)), 440, 1e-2);
    NEAR(c.normY(-6), 0.5, 1e-6);
    NEAR(c.fromNormY(0.5f), -6, 1e-5);
}
// ---- dragging: the value follows the pointer without jumps, for every handle of Init and of every factory preset
// Distances are in plot units (0..1 along each axis). The handle's place is read from curve(), so it is what the user sees.
struct Spot {
    float x, y;
};
float apart(Spot a, Spot b) { return std::hypot(a.x - b.x, a.y - b.y); }

constexpr float kStep = 0.005f;    // one mouse event of a slow drag
constexpr float kCalm = 0.04f;     // the handle may move this far for one such step ...
constexpr float kSameValue = 0.02f;  // ... or further if the value changed by less than this part of the range (the place itself hops)

struct Dragged {
    Document d;
    CurveSource* src;
    int slot, knob;
    Curve axes;
    std::string name;
    float lo, hi, start;

    Spot place(float v) {
        d.knobs[static_cast<size_t>(knob)].value = v;
        const Curve c = src->curve(d, slot, axes.holdBeats, axes.axisLen);
        d.knobs[static_cast<size_t>(knob)].value = start;
        const Handle* h = handleFor(c, knob);
        if (!h) return {-1.0f, -1.0f};  // the knob moves nothing at this value
        return {std::fmin(std::fmax(axes.normX(h->x), 0.0f), 1.0f), std::fmin(std::fmax(axes.normY(h->y), 0.0f), 1.0f)};
    }
    Drag drag() { return *src->startDrag(d, slot, knob, axes); }
};

struct DragStats {
    float worstStep = 0;      // largest handle move for one pointer step that also changed the value by more than kSameValue
    int jumps = 0;            // steps beyond kCalm
    int wild = 0, handles = 0;
    float worstOnPath = 0, worstBig = 0;
};

// Sweeps the pointer in small steps from a to b and back.
void sweep(Dragged& h, Spot a, Spot b, DragStats& st, std::string& worstWhere) {
    Drag drag = h.drag();
    const float range = h.hi - h.lo;
    const int n = std::max(1, static_cast<int>(std::ceil(apart(a, b) / kStep)));
    std::vector<float> there(static_cast<size_t>(n + 1));
    float prevV = drag.moveTo(a.x, a.y);
    Spot prev = h.place(prevV);
    there[0] = prevV;
    for (int i = 1; i <= 2 * n; ++i) {
        const int at = i <= n ? i : 2 * n - i;
        const float t = static_cast<float>(at) / static_cast<float>(n);
        const float v = drag.moveTo(a.x + t * (b.x - a.x), a.y + t * (b.y - a.y));
        CHECK(v >= h.lo && v <= h.hi);
        if (drag.wild()) {
            CHECK(std::fabs(v - prevV) <= 2.0f * kStep * range + 1e-4f * range);
        } else if (v != prevV) {
            const Spot p = h.place(v);
            if (p.x >= 0.0f && prev.x >= 0.0f) {
                const float moved = apart(p, prev);
                if (std::fabs(v - prevV) > kSameValue * range) {
                    if (moved > st.worstStep) {
                        st.worstStep = moved;
                        char buf[160];
                        std::snprintf(buf, sizeof buf, "%s: pointer %.3f %.3f value %g -> %g", h.name.c_str(), a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), prevV, v);
                        worstWhere = buf;
                    }
                    if (moved > kCalm) ++st.jumps;
                }
            }
            prev = p;
        }
        if (i <= n) there[static_cast<size_t>(at)] = v;
        else {
            const float other = there[static_cast<size_t>(at)];
            if (drag.wild()) NEAR(v, other, 1e-4f * range);  // like a knob: exactly the same on the way back
        }
        prevV = v;
    }
}

// Handles whose place itself hops (two peaks of almost the same sensitivity take turns, or the handle vanishes at some values):
// the value still follows the pointer, the handle cannot.
const std::set<std::string> kPlaceHops = {"Kick s1 k3",     "Fold Kick s4 k5",       "Tin Lid s4 k6",       "Vowel Line s3 k4",        "Accent Acid s2 k1",
                                          "Stiff Wire s2 k1", "Amber Tine s1 k1",    "Amber Tine s2 k3",    "Amber Tine s4 k5",        "Cellar Weather s2 k1",
                                          "Cellar Weather s4 k3", "Slow Quilt s1 k1", "Last Bounce s2 k1",
                                          "Countdown Riser s1 k1",
                                          "Grim Swirl s3 k2",  // its folded path is also stretched, the handle can stay 0.39 behind
                                          // presets from program 35 on (28.12.2026)
                                          "Dark Terrain s2 k1", "Dovetail Joint s3 k1", "Phantom Keel s4 k4", "Conch Shore s2 k1",
                                          "Inverted Chimes s3 k3", "Coal Window s1 k3", "Coal Window s2 k1", "Counterweight s1 k2",
                                          "Still Point s2 k3", "Swaying Reeds s1 k2", "Tidal Press s2 k3", "Higher Wins s4 k2",
                                          "Break Talker s6 k2", "Bell Rope s2 k2", "Bent Horizon s2 k3", "Serrated Silk s1 k2",
                                          "Serrated Silk s2 k4", "Slatted Sunlight s3 k2"};

// How far the value runs for one small pointer step, everywhere the pointer does something: across the box and along its edges.
struct ValueSteps {
    int steps = 0, large = 0;  // large: more than 5 % of the range
    std::set<std::string> where;
    int stretched = 0;
};
void valueSteps(Dragged& h, ValueSteps& all) {
    const auto b = h.drag().pointerBox();
    if (h.drag().stretch() > 1.02f) ++all.stretched;
    const float mx = 0.5f * (b.x0 + b.x1), my = 0.5f * (b.y0 + b.y1);
    const std::pair<Spot, Spot> lines[] = {{{b.x0, b.y0}, {b.x1, b.y0}}, {{b.x0, b.y1}, {b.x1, b.y1}}, {{b.x0, b.y0}, {b.x0, b.y1}}, {{b.x1, b.y0}, {b.x1, b.y1}},
                                           {{b.x0, b.y0}, {b.x1, b.y1}}, {{b.x0, b.y1}, {b.x1, b.y0}}, {{b.x0, my}, {b.x1, my}}, {{mx, b.y0}, {mx, b.y1}}};
    for (const auto& [from, to] : lines) {
        Drag drag = h.drag();
        const int n = std::max(1, static_cast<int>(std::ceil(apart(from, to) / kStep)));
        float prev = drag.moveTo(from.x, from.y);
        for (int i = 1; i <= 2 * n; ++i) {
            const float t = static_cast<float>(i <= n ? i : 2 * n - i) / static_cast<float>(n);
            const float v = drag.moveTo(from.x + t * (to.x - from.x), from.y + t * (to.y - from.y));
            ++all.steps;
            if (std::fabs(v - prev) > 0.05f * (h.hi - h.lo)) { ++all.large; all.where.insert(h.name); }
            prev = v;
        }
    }
}

void dragEveryHandle() {
    DragStats all;
    ValueSteps values;
    std::string worstWhere;
    for (const BuiltinPreset& preset : builtinPresets()) {
        Document d = preset.doc;
        d.macroBindings.clear();  // a bound handle is locked
        CurveSource src;
        src.update(d);
        for (int slot = 0; slot < static_cast<int>(d.slots.size()); ++slot) {
            const Curve axes = src.curve(d, slot);
            for (const Handle& handle : axes.handles) {
                const ParamDoc& pd = d.knobs[static_cast<size_t>(handle.knob)];
                Dragged h{d, &src, slot, handle.knob, axes, preset.nameEn + " s" + std::to_string(slot + 1) + " k" + std::to_string(handle.knob + 1), pd.min, pd.max, pd.value};
                DragStats st;
                std::string where;
                ++all.handles;
                const bool wild = h.drag().wild();
                all.wild += wild ? 1 : 0;
                // bottom, top, left and right edge, through the middle both ways
                const Spot lines[][2] = {{{1, 0}, {0, 0}}, {{1, 1}, {0, 1}}, {{0, 0}, {0, 1}}, {{1, 0}, {1, 1}}, {{1, 0.5f}, {0, 0.5f}}, {{0.5f, 0}, {0.5f, 1}}};
                for (const auto& l : lines) sweep(h, l[0], l[1], st, where);
                if (!wild) {
                    // Along the path: the handle is under the pointer. Where the path itself hops, there is nothing to follow.
                    constexpr int kN = 400;
                    Drag drag = h.drag();
                    Spot prev = h.place(pd.min);
                    if (prev.x >= 0.0f) drag.moveTo(prev.x, prev.y);
                    for (int pass = 0; pass < 2; ++pass)
                        for (int i = 0; i <= kN; ++i) {
                            const float v = pd.min + (pd.max - pd.min) * static_cast<float>(pass == 0 ? i : kN - i) / kN;
                            const Spot p = h.place(v);
                            if (p.x < 0.0f) continue;
                            const float got = drag.moveTo(p.x, p.y);
                            const Spot q = h.place(got);
                            if (q.x >= 0.0f && apart(p, prev) < kCalm) st.worstOnPath = std::max(st.worstOnPath, apart(p, q));
                            prev = p;
                        }
                    // One big move (up to 0.3 of the plot) onto the path.
                    for (int from = 0; from <= 4; ++from)
                        for (int to = 0; to <= 4; ++to) {
                            const float vf = pd.min + (pd.max - pd.min) * 0.25f * static_cast<float>(from), vt = pd.min + (pd.max - pd.min) * 0.25f * static_cast<float>(to);
                            const Spot a = h.place(vf), b = h.place(vt);
                            if (a.x < 0.0f || b.x < 0.0f || apart(a, b) > 0.3f) continue;
                            h.start = vf;
                            h.d.knobs[static_cast<size_t>(handle.knob)].value = vf;
                            Drag one = h.drag();
                            const Spot q = h.place(one.moveTo(b.x, b.y));
                            if (q.x >= 0.0f) st.worstBig = std::max(st.worstBig, apart(q, b));
                            h.start = pd.value;
                            h.d.knobs[static_cast<size_t>(handle.knob)].value = pd.value;
                        }
                }
                // A stretched handle stays behind the pointer, by no more than the way that was added (0.3 at most).
                const float behind = h.drag().stretch() > 1.02f ? 0.3f : 0.0f;
                if (!wild) valueSteps(h, values);
                {   // grabbing the handle and not moving changes nothing
                    Drag still = h.drag();
                    const Spot p = h.place(h.start);
                    if (p.x > 0.0f && p.x < 1.0f && p.y > 0.0f && p.y < 1.0f) NEAR(still.moveTo(p.x, p.y), h.start, 0.01f * (h.hi - h.lo));
                }
                if (!kPlaceHops.count(h.name) && !(st.worstStep < 0.1f && st.worstOnPath < 0.08f + behind && st.worstBig < 0.08f + behind)) {
                    std::printf("  %s: step %.3f, on path %.3f, big move %.3f (%s)\n", h.name.c_str(), st.worstStep, st.worstOnPath, st.worstBig, where.c_str());
                    CHECK(false);
                }
                if (st.worstStep > all.worstStep) worstWhere = where;
                all.worstStep = std::max(all.worstStep, st.worstStep);
                all.jumps += st.jumps;
                all.worstOnPath = std::max(all.worstOnPath, st.worstOnPath);
                all.worstBig = std::max(all.worstBig, st.worstBig);
            }
        }
    }
    CHECK(values.steps > 0 && values.large == 0);  // no value ever jumps under a slow pointer
    std::printf("value: %d steps, %d over 5 %% of the range, %d handles stretched:", values.steps, values.large, values.stretched);
    for (const auto& n : values.where) std::printf(" [%s]", n.c_str());
    std::printf("\n");
    std::printf("drag: %d handles (%d move like a knob), %d steps over %.2f, worst step %.3f (%s), on path %.3f, big move %.3f\n", all.handles, all.wild, all.jumps,
                static_cast<double>(kCalm), static_cast<double>(all.worstStep), worstWhere.c_str(), static_cast<double>(all.worstOnPath), static_cast<double>(all.worstBig));
    CHECK(all.handles > 100);
}

// The reported bug: Init, release handle k3 of the Amp curve, mouse at the very bottom of the plot.
void initReleaseAlongBottom() {
    Document d = initDocument();
    d.macroBindings.clear();
    CurveSource src;
    src.update(d);
    const Curve axes = src.curve(d, 0);
    const Handle* handle = handleFor(axes, 2);
    CHECK(handle != nullptr);
    if (!handle) return;
    for (float gy : {0.0f, 0.37f, 0.8f}) {
        Drag drag = *src.startDrag(d, 0, 2, axes);
        float prev = drag.moveTo(1.0f, gy);
        const float first = prev;
        std::vector<float> there;
        for (int i = 199; i >= 0; --i) {
            const float v = drag.moveTo(static_cast<float>(i) / 200.0f, gy);
            CHECK(v >= prev - 1e-3f);                    // further left: never less
            CHECK(v - prev < 3.0f);                      // and no jump, up to the end of the range
            there.push_back(prev);
            prev = v;
        }
        if (gy < 0.5f) NEAR(prev, 100.0f, 0.0);  // past the end of the path (higher up, the pointer stays beside the upper branch)
        if (gy < 0.5f) CHECK(first > 1.0f && first < 4.0f);
        for (int i = 1; i <= 200; ++i) {
            const float v = drag.moveTo(static_cast<float>(i) / 200.0f, gy);
            d.knobs[2].value = v;
            const Handle back = *handleFor(src.curve(d, 0), 2);
            d.knobs[2].value = there[static_cast<size_t>(200 - i)];
            const Handle out = *handleFor(src.curve(d, 0), 2);
            d.knobs[2].value = initDocument().knobs[2].value;
            CHECK(std::hypot(axes.normX(back.x) - axes.normX(out.x), axes.normY(back.y) - axes.normY(out.y)) < 0.1f);  // nearly the same way back (at a bend the handle may still be catching up)
        }
    }
    // Both ends of the knob, with the pointer on their places.
    Drag drag = *src.startDrag(d, 0, 2, axes);
    float v = 0;
    for (int i = 0; i <= 200; ++i) v = drag.moveTo(1.0f, 0.4f + 0.6f * static_cast<float>(i) / 200.0f);
    NEAR(v, 0.0f, 0.0);
}
}  // namespace

int main() {
    oscCurve();
    timeRoles();
    holdTime();
    shaperCurve();
    filterCurve();
    macroLock();
    errorsAndInvalid();
    lowerSlotsAndLimits();
    initReleaseAlongBottom();
    dragEveryHandle();
    std::printf("curves tests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
