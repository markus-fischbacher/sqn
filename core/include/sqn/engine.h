// Voice engine around the interpreter: role slots, control rate with interpolation, one phase per Osc slot,
// a TPT state-variable filter (low-, high-, bandpass), unison (detune, constant-power spread, mono below 120 Hz),
// voice stealing with a 2 ms fade, and the output stage (DC filter, master gain, soft limiter) at the end.
//
// Shaper slots can run oversampled (2x, 4x, 8x) with ADAA on tanh and clamp. If a slot sets no factor, the compiler
// picks one (see autoOversampleLog2).
//
// Voice modes Poly/Mono/Legato with glide, pitch bend, A4 tuning, host transport with an internal beat counter and
// sample-accurate MIDI events (package 4, step a); filter types, unison, output stage and the default oversampling
// factor (step b); Note-Index role and scale table (step c). Not here yet: effects.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "exec.h"
#include "formula.h"
#include "oversample.h"
#include "program.h"

// Real-time contract of Synth::process(): clang's function-effect analysis and RealtimeSanitizer (clang >= 20) check it.
#if defined(__clang__) && defined(__has_cpp_attribute)
#if __has_cpp_attribute(clang::nonblocking)
#define SQN_NONBLOCKING [[clang::nonblocking]]
#endif
#endif
#ifndef SQN_NONBLOCKING
#define SQN_NONBLOCKING
#endif

namespace sqn {

enum class Role : uint8_t { Osc, Pitch, Amp, Filter, Shaper, Gate, NoteIndex };

const char* roleName(Role r);
// Only Osc and Shaper run every sample, the others (also Note-Index) at control rate (about 1.5 kHz).
// Audio-rate consumers see control-rate values linearly interpolated.
bool isAudioRate(Role r);

inline constexpr int kMaxPolyphony = 128;  // engine limit for measurements; the product range is 1 to 32
inline constexpr double kControlRateHz = 1500.0;
inline constexpr int kMaxUnison = 8;                 // unison voices per note (they count toward the polyphony)
inline constexpr double kUnisonMonoBelowHz = 120.0;  // below this frequency the unison voices stay in the middle

// Response of the Filter role (state-variable filter). Bandpass has gain 1 at the cutoff.
enum class FilterType : uint8_t { LowPass, HighPass, BandPass };

// How notes map to voices (see Synth). Unison voices of one note always count as one logical voice.
//   Poly:   every note gets its own voice(s); the oldest yield at the voice limit (2 ms fade).
//   Mono:   one logical voice, last-note priority with a note stack. A new note while others are held retriggers
//           (the old voice fades in 2 ms, the new one starts with t = 0). Releasing the sounding note while others
//           are held retriggers the most recent held one. No glide.
//   Legato: like Mono, but a new note (or the return to a held note) while a key is held starts no new note:
//           `t` keeps running, `gate` stays 1, `t_off` stays 0, stateful operators keep their state, `note`
//           changes to the new key, `vel` keeps the value of the note that started the voice and `freq` glides to the new pitch in the glide time (constant time, linear in
//           semitones). The first note after silence has no glide.
enum class VoiceMode : uint8_t { Poly, Mono, Legato };

// What the host tells the engine once per process() call (all values for the first sample of the call).
struct HostInfo {
    bool tempoKnown = false;
    double bpm = 120.0;           // only read if tempoKnown
    bool positionKnown = false;
    double beatPosition = 0.0;    // position in beats (quarter notes) of the first sample; only read if positionKnown
    bool playing = false;         // transport running. The host's "recording" flag is never used.
    double beatsPerBar = 0.0;     // time signature numerator in quarter beats; 0 = unknown (keep the last/set value)
};

// A MIDI-like event at a sample position inside one process() call.
struct MidiEvent {
    enum class Type : uint8_t { NoteOn, NoteOff, AllNotesOff, PitchBend, Knob, Macro };
    int offset = 0;  // sample position in the block; clamped to the block. Events must be sorted by offset.
    Type type = Type::NoteOn;
    int note = 0;      // NoteOn, NoteOff (0..127); Knob: 0..63 (k1..k64); Macro: 0..7 (m1..m8)
    float value = 0.0f;  // NoteOn: velocity 0..1 (0 counts as note off); PitchBend: -1..+1 of the bend range; Knob, Macro: the value
};

struct SlotDef {
    Role role = Role::Osc;
    std::string formula;
    // Osc slots only: index of the Pitch slot that drives this oscillator's
    // phase (must be a lower slot number), -1 = none (plain note).
    int pitchSource = -1;
    // Shaper slots only: oversampling factor 0 (automatic, the default), 1 (off), 2, 4 or 8, and ADAA on tanh/clamp.
    // Automatic: the compiler picks 1, 2 or 4 from the formula (autoOversampleLog2). An explicit factor always wins.
    // `sr` inside the slot is the rate after oversampling.
    int oversample = 0;
    bool adaa = true;
};

struct PatchDef {
    std::string name;
    std::vector<SlotDef> slots;  // s1 is the first entry
    std::array<float, kNumKnobs> knobs{};
    int unison = 1;
    float unisonDetuneCents = 0.0f;  // total spread, from -x to +x
    float unisonWidth = 0.0f;        // 0 = mono, 1 = full stereo spread
    float filterResonance = 0.2f;    // 0..1
    FilterType filterType = FilterType::LowPass;
    // Note-Index role (scale.h): table index and key root (pitch class 0..11, 0 = C). Chromatic by default.
    int scale = 0;
    int scaleRoot = 0;
    // Measurements only (sqn_bench): do not reject a patch whose single voice is over the cost budget (SQN-P033).
    bool skipCostRejection = false;
};

struct CompiledSlot {
    Role role = Role::Osc;
    bool audioRate = true;
    int pitchSource = -1;  // Osc slots: Pitch slot index or -1
    int osLog2 = 0;        // oversampling factor 2^osLog2 (Shaper slots), after the automatic choice
    bool osAuto = false;   // the factor was chosen by the compiler, not set in the slot
    Program program;
};

struct Patch {
    std::string name;
    std::vector<CompiledSlot> slots;
    std::array<float, kNumKnobs> knobs{};
    int unison = 1;
    float unisonDetuneCents = 0.0f;
    float unisonWidth = 0.0f;
    float filterResonance = 0.2f;
    FilterType filterType = FilterType::LowPass;
    int scale = 0, scaleRoot = 0;
    int ampSlot = -1, filterSlot = -1, gateSlot = -1, signalSlot = -1, noteSlot = -1;
    std::vector<uint8_t> uniformInputs;  // note, vel, freq, sr, knobs, macros read by any slot
    int instructionCount = 0;
    // Cost rule (cost.h): model cost of one voice and the highest voice count that fits the compute budget (1..32). The Synth
    // plays at most min(polyphony, maxVoices) voices.
    double costPerVoice = 0.0;
    int maxVoices = kProductPolyphony;
    // Delay memory for all voices, allocated here on the compiling (UI) thread so the audio thread never allocates:
    // voice i, slot s, stateful operator k use delayCap[s][k] floats at delayMem[i * delayStride + delayOffset[s][k]].
    // Only the first kStateVoices (64) voices of the pool have memory; a patch with delays never uses the others and limits the polyphony to kProductPolyphony.
    std::array<std::array<uint32_t, kMaxStateful>, kNumSlots> delayCap{}, delayOffset{};
    uint32_t delayStride = 0;  // floats per voice, 0 = patch has no delay
    std::vector<float> delayMem;
};

struct SlotError {
    int slot = -1;  // -1: the patch as a whole
    Diagnostic diag;
};

struct PatchCompileResult {
    std::unique_ptr<Patch> patch;  // null if there were errors
    std::vector<SlotError> errors;
};

PatchCompileResult compilePatch(const PatchDef& def);

// The oversampling factor (as log2: 0, 1 or 2) the compiler picks for a Shaper slot that sets none. Deterministic, from
// the compiled formula only (rule and reasons: SPEC 1.0.5). `slotRoles` gives the role of every slot below the formula.
int autoOversampleLog2(const Program& program, const std::vector<Role>& slotRoles);

// Lock-free hand-over of compiled patches from the UI thread to the audio
// thread. The audio thread never allocates or frees: patches it no longer
// needs go back through retire() and the UI thread deletes them.
class PatchExchange {
public:
    ~PatchExchange();
    // UI thread.
    void publish(std::unique_ptr<Patch> p);
    void collectGarbage();
    // Audio thread.
    Patch* takePending() { return pending_.exchange(nullptr, std::memory_order_acq_rel); }
    bool retire(Patch* p) {
        Patch* expected = nullptr;
        return retired_.compare_exchange_strong(expected, p, std::memory_order_acq_rel);
    }

private:
    std::atomic<Patch*> pending_{nullptr};
    std::atomic<Patch*> retired_{nullptr};
};

// Read-only view of one entry of the voice pool (for tests and a voice display).
struct VoiceInfo {
    bool active = false, gate = false, fading = false, mono = false;
    int note = 0;
    float velocity = 0.0f;
    float semis = 0.0f;  // pitch in semitones before pitch bend (glides in Legato)
    uint64_t tSamples = 0, tOffSamples = 0;
};

class Synth {
public:
    Synth();
    ~Synth();
    Synth(const Synth&) = delete;
    Synth& operator=(const Synth&) = delete;

    // Not real-time safe: allocates all memory the audio thread will use.
    void prepare(double sampleRate);
    // Not real-time safe: replaces the patch at once and stops all voices.
    void setPatch(std::unique_ptr<Patch> patch);
    // Real-time path: patches published to this exchange are picked up at
    // the start of process(). Running voices keep their old patch until
    // they end, new notes use the new one (no hard switch, no click).
    void attachExchange(PatchExchange* exchange) { exchange_ = exchange; }

    // Settings. Safe to call from another thread at any time (atomics, no allocation); the audio thread takes them
    // over once at the start of every process() call, so a setting never changes in the middle of a call.
    void setPolyphony(int voices);                // 1..kMaxPolyphony (product range 1..32). Lowering fades out the oldest voices.
    void setVoiceMode(VoiceMode m) { voiceModeSet_.store(m, std::memory_order_relaxed); }
    void setGlideTime(float seconds);             // Legato glide, 0..10 s, 0 = off
    void setPitchBendRange(float semitones);      // 0..24, default 2
    void setTuning(float a4Hz);                   // A4 in Hz, 400..480, default 440: `freq`, `mtof`, `ftom`
    // Unison of new notes, replacing the values stored in the patch (until useUnisonFromPatch()). Voices 1..kMaxUnison,
    // detune 0..100 cents (total spread, -x to +x), width 0 (mono) to 1 (full stereo). Notes already playing keep theirs.
    void setUnison(int voices, float detuneCents, float width);
    void useUnisonFromPatch() { unisonOverrideSet_.store(false, std::memory_order_relaxed); }
    // Output stage. Master gain in dB (-90 or lower = silence, max +12, default -6.02 = 0.5), smoothed over about 10 ms.
    // Limiter ceiling in dBFS (-24..0, default 0.891 = -1 dBFS, the plan's value: final level targets follow the listening test).
    void setMasterGainDb(float db);
    void setPatchGainDb(float db);  // preset level, -24..+24 dB, multiplies with the master gain (same smoothing, before the limiter)
    void setLimiterCeilingDb(float db);
    // Limiter on/off (default on). Off: the limiter stage is bypassed, DC filter, master gain and the NaN/inf guard stay, the output may
    // exceed 0 dBFS. Switching crossfades over about 10 ms (per-sample ramp), so it does not click.
    void setLimiterEnabled(bool on);
    // The cost limit of the patch (Patch::maxVoices) lowers the polyphony. On by default; measurements switch it off to
    // run patches at any voice count. Safe from any thread, taken over at the start of process().
    void setCostLimit(bool on) { costLimitSet_.store(on, std::memory_order_relaxed); }
    // The voice limit in force: min(polyphony, cost limit of the current patch). Message thread reads are racy, use for display.
    int effectivePolyphony() const { return effectivePoly(); }
    void setEvalMode(EvalMode m) { mode_ = m; }
    void setMath(MathKind m) { math_ = m; }
    // Live values of k1..k64 and m1..m8 (the fast path, no recompile). Safe from any thread (atomics); the audio thread
    // takes them over at the start of every process() call, like the settings. A Knob/Macro MidiEvent is the sample-accurate
    // way (same thread as process()). A knob that was never set reads the value compiled into the patch.
    void setKnob(int index, float value);  // non-finite values are ignored
    void setMacro(int index, float value);
    // Beats per bar for the `bar` input (4 = 4/4). Message thread or before rendering, like setMacro.
    void setBeatsPerBar(double beats) { beatsPerBar_ = beats >= 1.0 && beats <= 64.0 ? beats : 4.0; }

    // Immediate events, taking effect at the start of the next process() call (same thread as process()).
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff();
    void pitchBend(float value);                  // -1..+1 of the bend range, smoothed (about 5 ms)

    // Adds nothing, overwrites: writes n samples to left and right.
    void process(float* left, float* right, int n) noexcept SQN_NONBLOCKING;
    // With host transport (may be null) and sample-accurate events (sorted by offset). Real-time safe.
    void process(float* left, float* right, int n, const HostInfo* host, const MidiEvent* events, int numEvents) noexcept SQN_NONBLOCKING;

    // Position in beats of the next sample to render (host position while playing, else the internal counter).
    double beatPosition() const { return beatOrigin_ + beatStep_ * static_cast<double>(beatCount_); }

    int activeVoices() const;  // sounding voices including fading ones
    int voicePoolSize() const { return static_cast<int>(voices_.size()); }
    VoiceInfo voiceInfo(int index) const;
    float pitchBendSemitones() const { return bendCur_; }  // smoothed bend as of the last rendered sample
    const Patch* currentPatch() const { return current_; }
    double sampleRate() const { return sampleRate_; }

private:
    struct Voice {
        bool active = false;
        bool fading = false;
        bool gate = false;
        bool ctrlStarted = false;
        const Patch* patch = nullptr;
        int note = 0;
        float velocity = 0.0f;
        bool mono = false;       // started in Mono or Legato mode
        float semis = 0.0f;      // pitch in semitones (MIDI note number, gliding in Legato); freq = A4 * 2^((semis + bend - 69) / 12)
        float semisTarget = 0.0f, glideStep = 0.0f;
        int glideLeft = 0;       // samples until the glide reaches semisTarget
        float detuneRatio = 1.0f;
        float panL = 1.0f, panR = 1.0f;
        float level = 1.0f;
        float lowGain = 0.0f;    // unison voice, width > 0: gain of the part below 120 Hz (the same in both channels)
        bool split = false;      // unison voice with stereo spread: crossover at 120 Hz, the low part stays in the middle
        std::array<double, 6> xo{};  // crossover state: 3 state-variable stages (2 values each)
        // Time as integer sample counts (t = tSamples / sr), so it does not depend on how process() is split.
        uint64_t tSamples = 0, tOffSamples = 0;
        int quiet = 0;  // consecutive samples with Amp below the silence threshold
        std::array<double, kNumSlots> phase{};  // one per Osc slot, in turns
        uint64_t age = 0;
        int noteIdx = 0;      // Note-Index: the held integer value of the last control tick
        int ticksIn = 0;  // samples until the next control tick
        std::array<float, kNumSlots> ctrlCur{}, ctrlStep{}, ctrlTarget{};
        double ic1 = 0.0, ic2 = 0.0;  // filter state
        // Per Shaper slot: history of the ADAA instructions (NaN = none yet) and the oversampling
        // filters (up: one per audio-rate input slot, down: one for the output).
        std::array<AdaaState, kNumSlots> adaa{};
        // Per slot: state of the stateful operators (integ, delay, smooth, hold). Reset with the voice at every note.
        std::array<std::array<OpState, kMaxStateful>, kNumSlots> ops{};
        std::array<std::array<OsState, kNumSlots>, kNumSlots> osUp{};
        std::array<OsState, kNumSlots> osDown{};
        int fadeLeft = 0;  // samples left of the 2 ms fade after a steal (exactly fadeLen_ in total)
    };

    struct HeldNote { int note; float velocity; };

    void applySettings();
    int effectivePoly() const;
    void updateTransport(const HostInfo* host);
    void handleEvent(const MidiEvent& e);
    void handleNoteOn(int note, float velocity);
    void handleNoteOff(int note);
    void handleAllNotesOff();
    void startNote(int note, float velocity, bool mono);
    void glideTo(Voice& v, int note);
    void releaseVoice(Voice& v);
    void stealOldest(int keep);
    void computeBend(int n);
    void computeFreq(Voice& v, int n, const float* step);
    void evalTicks(Voice& v, int slot, int numTicks, const int* tickPos);
    const float* runNoteIndex(Voice& v, int n, const int* tickPos, int numTicks);
    void renderChunk(float* left, float* right, int n);
    void renderVoice(Voice& v, int n);
    void runOversampled(Voice& v, int slot, int n);
    void computePhase(Voice& v, int slot, int n, const float* pitch);
    void startFade(Voice& v);
    void pickUpPatches();
    bool patchInUse(const Patch* p) const;
    void freeVoice(Voice& v);
    float* buf(std::vector<float>& storage, int index) { return storage.data() + index * kMaxBlock; }

    double sampleRate_ = 48000.0;
    int controlPeriod_ = 32;
    int fadeLen_ = 96;  // 2 ms in samples
    int polyphony_ = 16;
    VoiceMode voiceMode_ = VoiceMode::Poly;
    float glideSeconds_ = 0.0f, bendRange_ = 2.0f, a4_ = 440.0f;
    // Settings written by other threads, taken over by applySettings().
    std::atomic<int> polyphonySet_{16};
    std::atomic<bool> costLimitSet_{true};
    bool costLimit_ = true;
    std::atomic<VoiceMode> voiceModeSet_{VoiceMode::Poly};
    std::atomic<float> glideSet_{0.0f}, bendRangeSet_{2.0f}, a4Set_{440.0f};
    std::atomic<bool> unisonOverrideSet_{false};
    std::atomic<int> unisonVoicesSet_{1};
    std::atomic<float> unisonDetuneSet_{0.0f}, unisonWidthSet_{0.0f};
    std::atomic<float> masterGainSet_{0.5f}, patchGainSet_{1.0f}, ceilingSet_{0.891f};
    std::atomic<bool> limiterSet_{true};
    bool unisonOverride_ = false;
    int unisonVoices_ = 1;
    float unisonDetune_ = 0.0f, unisonWidth_ = 0.0f;
    float ceiling_ = 0.891f;
    double limTarget_ = 1.0, limMix_ = 1.0, limStep_ = 0.002;  // limiter share 0..1: ramp state, per-sample step
    double gainCur_ = 0.5, gainTarget_ = 0.5, gainCoef_ = 0.002;
    // Pitch bend: target (-1..1) and the smoothed value in semitones, one value per sample of the current chunk.
    float bendNorm_ = 0.0f, bendCur_ = 0.0f, bendCoef_ = 0.01f;
    bool bendConst_ = true;
    std::array<float, kMaxBlock> bendBuf_{};
    // Mono/Legato note stack, last pressed at the back. Every MIDI note is in it at most once.
    std::array<HeldNote, 128> held_{};
    int numHeld_ = 0;
    EvalMode mode_ = EvalMode::Block;
    MathKind math_ = MathKind::Sqn;
    // Knob/macro values: written by other threads (…Set_), copied by applySettings() into the plain arrays the voices
    // read. A knob that is NaN there has never been set and reads the patch value.
    std::array<std::atomic<float>, kNumKnobs> knobSet_;
    std::array<std::atomic<float>, kNumMacros> macroSet_;
    std::array<float, kNumKnobs> knobs_;
    std::array<float, kNumMacros> macros_{};

    Patch* current_ = nullptr;
    Patch* previous_ = nullptr;  // still used by voices that started before a swap
    Patch* incoming_ = nullptr;  // waiting until previous_ is free
    PatchExchange* exchange_ = nullptr;

    std::vector<Voice> voices_;
    uint64_t ageCounter_ = 0;
    // Beat counter: position = beatOrigin_ + beatStep_ * beatCount_ (re-based at a tempo change or a host snap).
    double beatOrigin_ = 0.0, beatStep_ = 120.0 / 60.0 / 48000.0;
    uint64_t beatCount_ = 0;
    double bpm_ = 120.0;  // last known tempo
    double beatsPerBar_ = 4.0;
    double dcX_[2] = {0, 0}, dcY_[2] = {0, 0};

    // Scratch memory, allocated in prepare().
    std::vector<float> inputBufs_;  // kNumInputs blocks (audio-rate view)
    std::vector<float> ctrlBufs_;   // kNumInputs blocks (control-rate gathered view)
    std::vector<float> slotOut_;    // kNumSlots blocks (control-rate slots: interpolated per sample)
    std::vector<float> tickVals_;   // kNumSlots blocks (control-rate slots: values at the control ticks)
    std::vector<float> temps_;      // kMaxTemps blocks
    std::vector<float> work_;       // 4 blocks: voice signal, filter g, misc
    std::vector<float> osBufs_;     // kNumInputs blocks (oversampled view of the varying inputs and sr)
    std::vector<float> osOut_;      // 1 block: oversampled slot output
    std::vector<float> mixL_, mixR_;
    std::vector<double> coef_;      // 3 blocks: filter coefficients
    std::array<float, kMaxBlock> limBuf_{};  // limiter share per sample of the chunk
    std::array<double, kMaxBlock> gainBuf_{};  // master gain per sample of the chunk
    double xoA1_ = 0, xoA2_ = 0, xoA3_ = 0;    // crossover coefficients (120 Hz, Butterworth, two stages = Linkwitz-Riley 4th order)
    ExecContext audioCtx_;          // input pointers for audio-rate slots
    ExecContext ctrlCtx_;           // input pointers for control-rate slots
    ExecContext osCtx_;             // input pointers for oversampled slots
};

}  // namespace sqn
