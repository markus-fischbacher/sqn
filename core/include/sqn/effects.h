// Built-in effects (PLAN "Eigene Effekte", SPEC-effekte-v1.0): a fixed chain after the voice mix, in front of the output stage:
// Chorus, Delay, Hall (reverb). Every effect has Dry/Wet and On/Off; off costs no CPU.
//
// Rules this code keeps (and why):
//  - Everything runs per sample with state, never per block. So the output is bit-identical for any split of process() into
//    blocks (1, 7, 64, 4096 samples): the same rule as for the voices. Parameters are read once per chunk (the engine takes
//    settings over at the start of a process() call); inside a chunk they are smoothed per sample.
//  - Modulation (chorus, reverb) starts from fixed phases whenever an effect (re)starts, no random numbers. Offline render and
//    realtime give the same samples on the same system.
//  - Off is a 50 ms fade, not a cut; during the fade the effect still runs. After that it costs nothing until it is switched
//    on again. An effect that is on but gets silent input for longer than its tail goes idle (no work) until sound returns.
//  - All memory is allocated in prepare(). process() never allocates, locks or blocks. NaN or infinity never leaves an effect:
//    a non-finite value is replaced by 0 and the effect restarts (state cleared) at the end of the chunk.
//  - Math functions come from math.h (bit-identical on every system).
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace sqn {

// The fixed, named controls of the effects. Order = order of the patch settings (document.h: Setting::ChorusOn ...) and
// of the host parameters (host_params.h, appended after the morph positions). Only ever append.
enum class Fx : uint8_t {
    ChorusOn, ChorusMix, ChorusRate, ChorusDepth,
    DelayOn, DelayMix, DelaySync, DelayTimeMs, DelayNote, DelayFeedback, DelayPingPong, DelayLowCut, DelayHighCut,
    ReverbOn, ReverbMix, ReverbDecay, ReverbDamping, ReverbPredelay, ReverbQuality,
    Count
};
inline constexpr int kFxCount = static_cast<int>(Fx::Count);

struct FxInfo {
    const char* name;  // stable key (patch file `settings`, MCP)
    const char* hostId;    // host parameter ID (frozen once released)
    const char* hostName;  // default host name, at most 14 characters
    double min, max, def;
    bool integer;
    bool logScale = false;  // frequencies: the host's normalised 0..1 and the UI knobs map logarithmically onto min..max (the plain value stays Hz)
};
const FxInfo& fxInfo(Fx f);

// Mapping of a normalised 0..1 position onto [min, max]: linear, or logarithmic (geometric: min * (max/min)^n, needs 0 < min < max, otherwise
// it falls back to linear). Out of range input is clamped, NaN reads 0. Pure arithmetic with the project's math functions (the same on every
// system), safe on the audio thread. Used by the host parameters (host_params.h) and by the UI knobs.
double fxFromNorm(const FxInfo& fi, double norm);
double fxToNorm(const FxInfo& fi, double value);
// What a macro makes of an effect control: lo + m * (hi - lo) (m = 0..1, clamped), but geometric for a log control (lo * (hi/lo)^m, both ends
// within 0 < lo, hi; otherwise linear), clamped to the control's range and rounded for switches and choices. Used by the engine and the UI.
double fxMacroValue(Fx f, double lo, double hi, double m);

inline constexpr double kMaxDelayFeedback = 0.95;  // setting range; the engine clamps again (feedback is always below 1)
inline constexpr double kMaxDelaySeconds = 4.0;    // longest delay line (a longer time is clamped)
inline constexpr double kMaxTailSeconds = 10.0;    // cap of the tail reported to the host
inline constexpr int kDelayNoteCount = 13;
// Length of every delay note value in quarter beats (index = setting `delay_note`): 1/32, 1/16T, 1/16, 1/8T, 1/16., 1/8, 1/4T,
// 1/8., 1/4, 1/2T, 1/4., 1/2, 1/1. Ascending.
double delayNoteBeats(int index);
const char* delayNoteName(int index);
inline constexpr int kReverbQualities = 3;  // 0 low (4 delay lines), 1 normal (8), 2 high (16)

using FxValues = std::array<float, kFxCount>;
FxValues fxDefaults();

// Tail in seconds until the effects have faded below -80 dB after the input stopped (all enabled effects in series, capped at
// kMaxTailSeconds). Pure arithmetic, safe on any thread. `bpm` is only used by a tempo-synced delay.
double effectsTailSeconds(const FxValues& v, double bpm);

class EffectsChain {
public:
    EffectsChain();
    ~EffectsChain();
    EffectsChain(const EffectsChain&) = delete;
    EffectsChain& operator=(const EffectsChain&) = delete;

    // Not real-time safe: allocates all memory, clears all state.
    void prepare(double sampleRate);
    // Real-time safe. Values outside the ranges are clamped, NaN keeps the default.
    // patchSwap: the values are those of a new preset. An effect that goes from on to off then stops taking input and rings out
    // (tail, then idle) instead of fading out in 50 ms; its settings stay frozen while it rings out.
    void setValues(const FxValues& v, bool patchSwap = false);
    void setBpm(double bpm);
    // In place on the voice mix. Real-time safe. Does nothing at all (not a single sample touched) while every effect is off.
    void process(float* l, float* r, int n) noexcept;
    // Real-time safe. Panic: forgets all tails at once (buffers and states cleared). The on/off state and the settings stay; an effect that
    // is on starts over (with its short fade-in) at the next process(). The caller fades the output out before.
    void clear();
    // Real-time safe. Fades what the effects add (the wet part, the dry signal stays) to nothing over `samples`, then forgets all
    // tails; the effects go on with the input they get from then on. Does nothing while no effect runs.
    void flush(int samples);
    bool flushing() const;
    // True while some effect still runs (on, fading out, or idle but on).
    bool active() const;

private:
    struct Impl;
    Impl* impl_;
};

}  // namespace sqn
