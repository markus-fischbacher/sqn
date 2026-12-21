// Curve display per role (package 7): sampling a compiled formula over the axis of its role, the handles that belong to knobs, and
// dragging a handle (the knob value that brings the place on the curve to the mouse).
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "sqn/curves.h"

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
    std::printf("curves tests: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
