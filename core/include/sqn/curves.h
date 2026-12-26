// Curve display per role (SPEC-oberflaeche section 5, package 7), JUCE-free so the core tests cover it.
//
// The editor shows one curve per slot. What it shows depends on the role (Osc: one period; Pitch, Amp, Gate, Note-Index: the
// first four beats with the key held for three of them; Shaper: the transfer curve over x; Filter: the response to an example tone).
// All of it is computed ON THE MESSAGE THREAD from the compiled formula with its own evaluator (the same bytecode and the same own
// math library as the audio thread, but separate buffers and state). The audio thread is never asked and never touched: a preview
// that only depends on the patch needs no data from the running voices, so no queue and no lock exist. (The live markers of the running
// voices come from a separate snapshot the audio thread writes, live.h; the dot's y is still read from this curve.)
//
// Handles: a pool knob that the slot reads and that moves the curve gets a handle. The handle sits where the curve reacts most to
// the knob. To drag it, startDrag() samples the path the handle's place takes over the knob range and Drag::moveTo() turns each
// pointer position into a knob value; the UI sends it as an ordinary SetParam command (one undo step per drag).
#pragma once

#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "document.h"

namespace sqn::curves {

inline constexpr int kPoints = 128;      // samples per curve (one evaluator block)
inline constexpr float kHeldBeats = 3.0f;  // the example note is held for this long (default), then released (shows the release of Amp)
inline constexpr float kReleaseBeats = 1.0f;  // room after the note-off on the time axis
inline constexpr float kBeats = kHeldBeats + kReleaseBeats;  // length of the time axis with the default hold, in beats
inline constexpr float kMinHoldBeats = 0.25f, kMaxHoldBeats = 16.0f;  // range of the draggable note-off marker (proposal, to be confirmed)
inline float axisBeats(float holdBeats) { return holdBeats + kReleaseBeats; }  // time axis = hold + release room
float clampHold(float beats);  // into kMinHoldBeats..kMaxHoldBeats (NaN = default)
inline constexpr double kBpm = 120.0;
inline constexpr float kExampleNote = 69.0f;  // A4: the example tone of the Filter curve and the `note` of every curve
inline constexpr float kExampleHz = 440.0f;
inline constexpr float kFilterMinHz = 20.0f, kFilterMaxHz = 20000.0f;
inline constexpr float kFilterMinDb = -36.0f, kFilterMaxDb = 24.0f;
inline constexpr int kMaxHandles = 8;

struct Handle {
    int knob = 0;           // 0-based pool knob (k1 = 0)
    float x = 0, y = 0;     // place on the curve, in axis units
    float value = 0;        // the knob's value (the macro's result while locked)
    float min = 0, max = 1;  // the knob's range
    bool locked = false;    // a macro drives the knob: the macro wins, the handle does not move it
    int macro = -1;         // 0-based macro when locked
};

struct Curve {
    bool valid = false;     // false: the slot does not exist or the patch cannot be compiled at all (nothing to show)
    bool fallback = false;  // the slot's formula has errors: the curve shows the last formula that worked
    sqn::Role role = sqn::Role::Osc;
    int slot = 0;
    float holdBeats = kHeldBeats;  // the example key is released here (time curves)
    float axisLen = kBeats;        // length of the time axis in beats: holdBeats + kReleaseBeats, or longer (kept fixed while the marker is dragged)
    // Axis ranges in axis units. The x axis of the Filter curve is logarithmic (Hz).
    float xMin = 0, xMax = 1, yMin = -1, yMax = 1;
    bool logX = false;
    std::array<float, kPoints> x{}, y{};
    // A second, dimmer line: Filter = the response one beat later; Gate = the formula value the engine multiplies with (clamped 0..1).
    bool hasGhost = false;
    std::array<float, kPoints> y2{};
    // Filter: the example tone as a vertical marker (Hz) and the gain the filter gives it (dB).
    bool hasMarker = false;
    float markerX = 0, markerY = 0;
    std::vector<Handle> handles;

    // Axis units <-> 0..1 along the axis (y grows upwards; the UI flips it).
    float normX(float v) const;
    float normY(float v) const { return yMax > yMin ? (v - yMin) / (yMax - yMin) : 0.0f; }
    float fromNormX(float n) const;
    float fromNormY(float n) const { return yMin + n * (yMax - yMin); }
};

// One drag of one handle. The path (the handle's place for every knob value) is sampled once at the start of the drag, so a mouse
// move costs only a little geometry. The value follows the pointer without jumps:
//  - a pointer outside the box the handle can reach counts as on the edge of that box;
//  - the path is smoothed (the handle's place has a little grid noise) and the pointer picks the nearest place on it, but only
//    among places the handle can reach: along the path, about as far as the pointer moved. A pointer that is right on the path
//    elsewhere takes the handle there;
//  - where the place hardly moves although the value runs (a release from 20 to 100), the path is stretched, so that the pointer
//    has room for every value. The handle then stays behind the pointer.
// Some handles have no usable path: the place the curve reacts most to hops between periods (the rate of an LFO). They move like a
// knob instead: up or right is more, the width of the plot is the whole range (wild()).
class Drag {
public:
    // The knob value for a pointer at (nx, ny), 0..1 along the axes of the curve the drag started on (y grows upwards).
    float moveTo(float nx, float ny);
    bool wild() const { return wild_; }
    // How much longer the pointer's way over the whole range is than the handle's own (1 = not stretched).
    float stretch() const { return stretch_; }
    // The box in which the pointer does something, same axes as moveTo(); it may reach beyond the plot. Not for wild().
    struct Box { float x0, y0, x1, y1; };
    Box pointerBox() const { return {x0_ - shiftX_, y0_ - shiftY_, x1_ - shiftX_, y1_ - shiftY_}; }

private:
    friend class CurveSource;
    struct Vertex { float x, y, s; };   // the smoothed path and the arc length up to here
    struct Sample { float s, v; };      // arc length -> knob value, s never falls
    struct Nearest { float s, dist; };
    Nearest nearest(float x, float y, float sLo, float sHi) const;
    float valueAt(float s) const;
    std::vector<Vertex> path_;
    std::vector<Sample> table_;
    float min_ = 0, max_ = 1;
    float x0_ = 0, x1_ = 1, y0_ = 0, y1_ = 1;  // the box the handle can reach
    float s_ = 0;                               // where the handle is on the path
    float lastX_ = 0, lastY_ = 0;               // the last pointer (inside the box; wild: the grab point)
    float rawX_ = 0, rawY_ = 0;                 // the last pointer, also outside the box
    float startValue_ = 0;
    float shiftX_ = 0, shiftY_ = 0;  // stretched path minus the handle's own place, at the start of the drag
    float stretch_ = 1;
    bool wild_ = false;
};

class CurveSource {
public:
    // Recompiles when something changed that the compiled formulas depend on (slots, roles, formulas with bound constants, morph
    // nodes). Knob moves, setting changes (filter type, resonance) and renames do not. Returns true if it recompiled.
    bool update(const Document& d);
    // The curve of slot `slot` (0-based) for the document `d` (knob values are read from `d`, so a knob drag needs no recompile).
    // `holdBeats`: where the example key is released (the draggable note-off marker); the axis grows with it.
    // `axisLen`: at least this long (0 = hold + release room), so the axis can stand still while the marker is dragged.
    Curve curve(const Document& d, int slot, float holdBeats = kHeldBeats, float axisLen = 0.0f) const;
    // A drag of the handle of knob `knob` (0-based) of slot `slot`, starting at the knob's present value. `axes` is the curve the
    // drag starts on: its axis ranges give the distances their meaning, so they stay still during the drag. nullopt when the slot or
    // knob does not exist.
    std::optional<Drag> startDrag(const Document& d, int slot, int knob, const Curve& axes) const;
    // A drag with one single move to (tx, ty) in axis units: the knob value (inside its range).
    std::optional<float> dragKnob(const Document& d, int slot, int knob, float tx, float ty, const Curve& axes) const;
    int compileCount() const { return compiles_; }

private:
    std::string key_;
    int compiles_ = 0;
    std::vector<Role> roles_;
    std::vector<Program> programs_;
    std::vector<bool> fallback_;
    bool ok_ = false;
    std::unordered_map<SlotId, std::string> lastGood_;
};

// Pure helpers (also used by the tests).
// The knob value the macro binding gives (lo + m * (hi - lo)), else the knob's own value.
float effectiveKnob(const Document& d, int knob, int* macroOut = nullptr);
// Magnitude in dB of the state-variable filter (Filter role, see engine.cpp) at `hz`, for a cutoff `cutoffHz`. type: sqn::FilterType.
float filterResponseDb(sqn::FilterType type, float resonance, float cutoffHz, float hz, float sampleRate = 48000.0f);
// Cutoff in Hz the engine uses for a Filter formula value in semitones relative to the note (clamped like the engine).
float filterCutoffHz(float semitones, float noteHz = kExampleHz, float sampleRate = 48000.0f);

}  // namespace sqn::curves
