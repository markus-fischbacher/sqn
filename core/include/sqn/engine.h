// Voice engine around the interpreter: role slots, control rate with interpolation, one phase per Osc slot,
// a TPT state-variable filter (low-, high-, bandpass), unison (detune, constant-power spread, mono below 120 Hz),
// voice stealing with a 2 ms fade, and the output stage (DC filter, master gain, soft limiter) at the end.
//
// Shaper slots can run oversampled (2x, 4x, 8x) with ADAA on tanh and clamp. If a slot sets no factor, the compiler
// picks one (see autoOversampleLog2).
//
// Voice modes Poly/Mono/Legato with glide, pitch bend, A4 tuning, host transport with an internal beat counter and
// sample-accurate MIDI events (package 4, step a); filter types, unison, output stage and the default oversampling
// factor (step b); Note-Index role and scale table (step c). Effects (chorus, delay, reverb) sit between the voice mix and the output stage (effects.h).
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "effects.h"
#include "exec.h"
#include "formula.h"
#include "live.h"
#include "no_sound.h"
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

// `x` of the Shaper at position `shaper` is the output of the nearest Osc or Shaper slot below it (SPEC-formelsprache "Variablen"),
// switched off or not: this is its position, -1 if there is none. Engine, preview curves and canvas all ask here.
template <class Slots>
int xSourceSlot(const Slots& slots, int shaper) {
    for (int j = shaper - 1; j >= 0; --j)
        if (const Role r = slots[static_cast<size_t>(j)].role; r == Role::Osc || r == Role::Shaper) return j;
    return -1;
}

const char* roleName(Role r);
// Only Osc and Shaper run every sample, the others (also Note-Index) at control rate (about 1.5 kHz).
// Audio-rate consumers see control-rate values linearly interpolated.
bool isAudioRate(Role r);

inline constexpr int kMaxPolyphony = 128;  // engine limit for measurements; the product range is 1 to 32
inline constexpr double kControlRateHz = 1500.0;
inline constexpr int kMaxUnison = 8;                 // unison voices per note (they count toward the polyphony)
// Voices the Synth allocates: 32 sounding plus up to 32 fading out. When all are taken, a new note cuts the oldest fading one, so
// a burst of note-ons cannot pile up more work than that.
inline constexpr int kVoicePool = kStateVoices;
inline constexpr int kMaxVoicePool = 2 * kMaxPolyphony + 16;  // the largest pool, for measurements up to the engine limit
inline constexpr double kPatchChangeFadeSeconds = 0.010;   // fade of the old voices when a whole patch changes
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
    bool holdBeat = false;        // the standalone app only: its own transport is stopped, so `beat` stands still (a plugin host never sets this)
    double beatsPerBar = 0.0;     // time signature numerator in quarter beats; 0 = unknown (keep the last/set value)
};

// A MIDI-like event at a sample position inside one process() call.
struct MidiEvent {
    // Controllers (SPEC 1.1.1), values are the raw MIDI numbers 0..127 (the core checks and clamps them):
    //   ModWheel = CC 1 (value/127 is `modwheel`), Sustain = CC 64 (>= 64 = pedal down), AllNotesOff = CC 123,
    //   AllSoundOff = CC 120, ResetControllers = CC 121.
    enum class Type : uint8_t { NoteOn, NoteOff, AllNotesOff, PitchBend, Knob, Macro, ModWheel, Sustain, AllSoundOff, ResetControllers };
    int offset = 0;  // sample position in the block; clamped to the block. Events must be sorted by offset.
    Type type = Type::NoteOn;
    int note = 0;      // NoteOn, NoteOff (0..127); Knob: 0..63 (k1..k64); Macro: 0..7 (m1..m8)
    float value = 0.0f;  // NoteOn: velocity 0..1 (0 counts as note off); PitchBend: -1..+1 of the bend range; Knob, Macro: the value; ModWheel, Sustain: raw 0..127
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
    // Bypass (mute): the slot keeps its formula but acts as its neutral value (SPEC-formelsprache "Slot aus (Bypass)"). Not run, not counted in the cost.
    bool bypass = false;
    // The fixed number of the slot in the patch (SlotDoc::id). It seeds noise and chaos, so moving a slot does not change
    // the sound. 0 = not given: the position (1-based) counts.
    uint32_t id = 0;
};

// Morph nodes and the XY pad belong to the patch, not to a slot (SPEC "Morph-Knoten und XY-Pad (1.1.0)"). A node reads
// slot outputs (or other morph nodes) and gives one output that a later formula reads as morph1..morph4 or xy.
enum class NodeMethod : uint8_t { Crossfade, Params };      // Params: one formula (slot A's) with knob values faded from A to B
enum class MixKind : uint8_t { Auto, Linear, EqualPower };  // Auto: linear for slots of the same form, else equal power
struct NodeRef {
    bool morph = false;  // false: a slot, `index` is its 0-based position; true: morph node `index` (0..3)
    int index = -1;      // -1 = not set
};
struct MorphDef {
    bool present = false;
    NodeRef a, b;
    NodeMethod method = NodeMethod::Crossfade;
    MixKind mix = MixKind::Auto;
    std::string control;  // control formula ("" = none): replaces the host parameter as the source of the position
    float pos = 0.0f;     // position compiled in, used as long as the host parameter was never set (like PatchDef::knobs)
};
// A knob driven by a macro (SPEC-oberflaeche section 3, "Macro per Rechtsklick binden"): while bound, the knob reads
// lo + macro * (hi - lo) and its own value (host parameter, automation) is ignored. macro < 0 = not bound.
struct MacroBind {
    int macro = -1;  // 0..7
    float lo = 0.0f, hi = 1.0f;
    bool operator==(const MacroBind&) const = default;
};
struct XyDef {
    bool corners = false;  // the four inputs A (top left), B (top right), C (bottom left), D (bottom right) are set, or none
    std::array<NodeRef, 4> corner{};
    MixKind mix = MixKind::Auto;
    float x = 0.5f, y = 0.5f;
};

struct PatchDef {
    std::string name;
    int languageVersion = kLanguageVersion;  // 1: the names of version 2 are unknown (an old patch with such a typo)
    std::vector<SlotDef> slots;  // s1 is the first entry
    std::array<MorphDef, kNumMorphs> morphs{};
    XyDef xy;
    std::vector<BlockCopy> blocks;  // the block copies of the patch: what a block call in a slot formula computes
    std::array<float, kNumKnobs> knobs{};
    std::array<MacroBind, kNumKnobs> macroBinds{};
    int unison = 1;
    float unisonDetuneCents = 0.0f;  // total spread, from -x to +x
    float unisonWidth = 0.0f;        // 0 = mono, 1 = full stereo spread
    float filterResonance = 0.2f;    // 0..1
    // A macro that drives the resonance: lo + m * (hi - lo), smoothed (10 ms). While bound, filterResonance does not count.
    MacroBind resonanceMacro;
    FilterType filterType = FilterType::LowPass;
    // "Beginn der Schwingung: wechselnd": every struck note adds its own offset (in turns) to the start phase of all
    // Osc slots of a voice, see Synth::startPhaseOffset. Off (default): every strike of a note starts alike.
    bool varyingStartPhase = false;
    // Note-Index role (scale.h): table index and key root (pitch class 0..11, 0 = C). Chromatic by default.
    int scale = 0;
    int scaleRoot = 0;
    // Measurements only (sqn_bench): do not reject a patch whose single voice is over the cost budget (SQN-P033).
    bool skipCostRejection = false;
};

struct CompiledSlot {
    Role role = Role::Osc;
    uint32_t seedId = 0;  // slot id of the patch (control formula of a morph node: 0x100 + node number 1..4)
    bool audioRate = true;
    int pitchSource = -1;  // Osc slots: Pitch slot index or -1
    int osLog2 = 0;        // oversampling factor 2^osLog2 (Shaper slots), after the automatic choice
    int xSource = -1;      // Shaper slots: the slot whose output is `x` (nearest audio-rate slot below), -1 = none
    bool osAuto = false;   // the factor was chosen by the compiler, not set in the slot
    Program program;
};

// Units: the things that own a formula program and per-voice state. The slots (0..7), then per morph node its parameter
// morph (kNumSlots + 2 * node) and its control formula (kNumSlots + 2 * node + 1).
inline constexpr int kNumUnits = kNumSlots + 2 * kNumMorphs;
static_assert(kLiveSlots == kNumSlots, "the live snapshot carries one value per slot");
inline constexpr int paramUnitIndex(int node) { return kNumSlots + 2 * node; }
inline constexpr int controlUnitIndex(int node) { return kNumSlots + 2 * node + 1; }
// Sources an oversampled Shaper reads through its own up-sampling filter: the 8 slots, 4 morph outputs and the pad.
inline constexpr int kOsSources = kNumSlots + kNumMorphs + 1;

// How a slot takes part when only nodes read it (set by the compiler, see SPEC "Enden: nur ein Eingang wird gerechnet").
enum class SlotMode : uint8_t {
    Normal,     // always runs
    Sleepable,  // read only by crossfade nodes or the pad: runs only while one of them gives it a weight above 0
    ParamOnly,  // read only by parameter morphs: the node runs the formula, the slot itself never does
};

// A morph node (index 0..3) or the XY pad, compiled.
struct CompiledNode {
    bool present = false;
    bool failed = false;        // an error (SQN-P036..P038): the node outputs 0
    bool audioRate = true;      // rate group of the inputs (Osc/Shaper); the others are control rate
    NodeMethod method = NodeMethod::Crossfade;
    bool equalPower = false;    // the mix after resolving Auto
    int numIn = 0;              // 2 for a morph node, 4 or 0 for the pad (0 = position only)
    NodeRef in[4];
    int lage = -1;              // highest slot index among the inputs and the control formula
    bool hasControl = false;    // controlUnit is valid
    bool controlNeedsSlots = false;  // the control formula reads slots or morph nodes: it runs after its inputs
    float pos0 = 0.0f;
    CompiledSlot paramUnit;     // method Params: slot A's program, run by the node
    CompiledSlot controlUnit;   // control formula (control rate)
    std::vector<std::pair<uint8_t, uint8_t>> pairs;  // Params: knob index in A, knob index in B (they differ at the same place)
};

struct Patch {
    std::string name;
    std::vector<CompiledSlot> slots;
    std::array<CompiledNode, kNumMorphs> morphs{};
    CompiledNode xy;
    std::array<SlotMode, kNumSlots> slotMode{};
    std::array<uint32_t, kNumSlots> sleepReaders{};  // Sleepable slots: bit (node * 4 + input) for every crossfade/pad input that reads the slot (node 4 = pad)
    std::array<bool, kNumSlots> phaseAlways{};       // Osc slot read by a parameter morph that uses `ph`: its phase runs even if the slot does not
    std::array<float, 2> xyPos0{0.5f, 0.5f};         // pad position compiled in (used until the host parameters were set)
    bool usesXyPos = false;                          // some program reads xy_x/xy_y, or the pad has inputs: the voices smooth the position
    // The program of unit u (slot, parameter morph, control formula), null if it does not exist.
    const CompiledSlot* unit(int u) const {
        if (u < kNumSlots) return u < static_cast<int>(slots.size()) ? &slots[static_cast<size_t>(u)] : nullptr;
        const CompiledNode& n = morphs[static_cast<size_t>((u - kNumSlots) / 2)];
        if (!n.present || n.failed) return nullptr;
        return ((u - kNumSlots) & 1) ? (n.hasControl ? &n.controlUnit : nullptr) : (n.method == NodeMethod::Params ? &n.paramUnit : nullptr);
    }
    std::array<float, kNumKnobs> knobs{};
    std::array<MacroBind, kNumKnobs> macroBinds{};
    int unison = 1;
    float unisonDetuneCents = 0.0f;
    float unisonWidth = 0.0f;
    float filterResonance = 0.2f;
    MacroBind resonanceMacro;  // macro < 0: not bound, filterResonance counts
    FilterType filterType = FilterType::LowPass;
    bool varyingStartPhase = false;
    int scale = 0, scaleRoot = 0;
    uint32_t bypassMask = 0;  // bit s: slot s is bypassed (SlotDef::bypass). The Synth fades to this mask; the cost rule skips these slots.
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
    std::array<std::array<uint32_t, kMaxStateful>, kNumUnits> delayCap{}, delayOffset{};
    // The random operators (noise, chaos): where their state sits and the note-independent part of their seed.
    struct RandomOp {
        uint8_t unit = 0, index = 0;
        uint64_t seedBase = 0;
    };
    std::vector<RandomOp> randomOps;
    uint32_t delayStride = 0;  // floats per voice, 0 = patch has no delay
    std::vector<float> delayMem;
    // Set by PatchExchange::publish, not by the compiler: counts the whole-patch changes published so far. The Synth compares
    // it with the last one it saw, so a whole change is not lost when a later formula edit replaces the patch before pickup.
    uint32_t wholeSerial = 0;
};

struct SlotError {
    int slot = -1;  // -1: the patch as a whole
    Diagnostic diag;
};

// An error of a node, which does not stop the patch: the node outputs 0 (or keeps its last position for SQN-P039).
struct NodeError {
    int node = 0;  // 0..3 = morph1..morph4, 4 = the XY pad
    Diagnostic diag;
};

struct PatchCompileResult {
    std::unique_ptr<Patch> patch;  // null if there were errors
    std::vector<SlotError> errors;
    std::vector<NodeError> nodeErrors;  // only for nodes; the patch is still built
    std::vector<SlotError> warnings;    // yellow: SQN-P044 (a block raised the compute rate of a slot)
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
    // UI thread. wholePatch: the patch as a whole was replaced (preset, template, file, state load, initialise, dice, and
    // undo or redo of those), not edited. Sounding voices then fade out and held keys restart (Synth). A patch that was not
    // picked up yet is replaced and deleted.
    void publish(std::unique_ptr<Patch> p, bool wholePatch = false);
    void collectGarbage();
    // Audio thread.
    Patch* takePending() { return pending_.exchange(nullptr, std::memory_order_acq_rel); }
    // False if the UI thread has not collected for a while: the Synth keeps the patch and tries again later.
    bool retire(Patch* p) {
        for (auto& slot : retired_) {
            Patch* expected = nullptr;
            if (slot.compare_exchange_strong(expected, p, std::memory_order_acq_rel)) return true;
        }
        return false;
    }

private:
    static constexpr size_t kRetireSlots = 64;
    std::atomic<Patch*> pending_{nullptr};
    std::array<std::atomic<Patch*>, kRetireSlots> retired_{};
    uint32_t wholeSerial_ = 0;  // UI thread only
};

// Read-only view of one entry of the voice pool (for tests and a voice display).
struct VoiceInfo {
    bool active = false, gate = false, fading = false, mono = false;
    bool sustained = false;  // key is up, the sustain pedal holds the voice (gate stays 1)
    int note = 0;
    float velocity = 0.0f;
    float semis = 0.0f;  // pitch in semitones before pitch bend (glides in Legato)
    uint64_t tSamples = 0, tOffSamples = 0;
};

class Synth {
public:
    // voicePool: how many voices are allocated (sounding ones plus those fading out). The default fits the engine limit; a small
    // engine (the library's preview, preview.h) passes less and so needs far less memory.
    Synth() : Synth(kVoicePool) {}
    explicit Synth(int voicePool);
    ~Synth();
    Synth(const Synth&) = delete;
    Synth& operator=(const Synth&) = delete;

    // Not real-time safe: allocates all memory the audio thread will use.
    void prepare(double sampleRate);
    // Not real-time safe: replaces the patch at once and stops all voices.
    void setPatch(std::unique_ptr<Patch> patch);
    // Real-time path: the newest patch published to this exchange is picked up at the start of process().
    // Edited patch (formula typing): running voices keep their old patch until they end, new notes use the new one. A newer
    // version never waits for an old note.
    // Whole patch (publish(p, true)): sounding and releasing voices fade out in 10 ms with the sound they had (old knob,
    // macro, morph, pad and bypass values), and keys that are held (or held by the pedal) restart at once with the new patch
    // under its voice mode and voice count (SPEC-presetverwaltung 9.1). Effect tails ring on.
    // Set the new settings and values before publishing a whole patch: they are read after the patch was taken.
    void attachExchange(PatchExchange* exchange) {
        exchange_ = exchange;
        seenWholeSerial_ = 0;
    }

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
    // Guard for changes the person has not released (SPEC-mcp 3.4): the limiter is on whatever setLimiterEnabled said, and the
    // ceiling is min(setLimiterCeilingDb, master gain + kGuardOverMasterDb). It follows the master, may lie far below the
    // -24 dB of the person's setting, and moves smoothly: down within a few milliseconds, up more slowly. Off (default): the
    // output is bit for bit what it was without the guard.
    static constexpr float kGuardOverMasterDb = 5.0f;
    // setGuard(false) is "Klang behalten": only what the kept sound itself plays may get louder. A voice stays if it was
    // struck after the last change of the sound (patch, knob, macro, morph, pad, effect or setting); every other voice
    // fades (held keys are struck anew), and the effects lose their tails (wet part only). Only then the ceiling rises.
    // endGuard() is every other way the guard ends (undo, a load, ...): what sounds was made under it. Call it after the
    // new patch and values are published. The next process() then fades the voices out and clears the effects under the
    // guard, strikes held keys anew, and only when the old sound is silent the ceiling rises. Both: any thread, never block.
    void setGuard(bool on) { guardSet_.store(on, std::memory_order_release); }
    void endGuard() {
        cutReq_.fetch_add(1, std::memory_order_release);  // first: who sees the guard off also sees the request
        guardSet_.store(false, std::memory_order_release);
    }
    // Effects (effects.h): the fixed chain Chorus, Delay, Hall between the voice mix and the output stage. Same rules as the
    // other settings (atomics, taken over at the start of process()). Values are clamped to their range, NaN is ignored.
    void setEffect(Fx which, float value);
    // A macro (0-based, -1 = none) that drives the effect control: it then reads fxMacroValue(which, lo, hi, macro value) and the value of
    // setEffect (host automation, the patch's own value) does not count (SPEC-effekte section 9). Atomics, the same rules as setEffect.
    void setEffectMacro(Fx which, int macro, float lo, float hi);
    // Call after the effect settings of a whole patch were set (a preset change, not a user move of one control): an effect the new
    // patch turns off then rings out its tail instead of fading out (spec effects, section 5). Any thread.
    bool fxActiveForTest() const { return fx_.active(); }  // tests: does the effects chain still run?
    // Panic (any thread, atomic counter, never blocks): taken over at the start of the next process(). All voices fade out in 2 ms (like
    // CC 120), the pedal goes up, and the effect tails fade out in about 30 ms and are cleared. Unlike CC 120, which keeps the tails.
    void requestPanic() { panicReq_.fetch_add(1, std::memory_order_release); }
    // What a host asks for between two runs (any thread, atomic counter, never blocks): taken over at the start of the next
    // process(), before its events. All voices, held keys, the pedal and the effect tails are gone at once, without a fade,
    // so that a note in the same call sounds as on a fresh instance. Pitch bend and mod wheel stay where they are.
    void requestReset() { resetReq_.fetch_add(1, std::memory_order_release); }
    void markEffectsPatchSwap() { fxSwapGen_.fetch_add(1, std::memory_order_release); }
    // Tail the effects add after the input stops (seconds until -80 dB, at most 10), from the settings in force. Safe from any thread.
    double effectsTailSeconds() const;
    // Model cost of the enabled effects in ns per output sample (cost.h), it lowers the voice cap. Safe from any thread.
    double effectsCostNs() const;
    // The cost limit of the patch (Patch::maxVoices) lowers the polyphony. On by default; measurements switch it off to
    // run patches at any voice count. Safe from any thread, taken over at the start of process().
    void setCostLimit(bool on) { costLimitSet_.store(on, std::memory_order_relaxed); }
    // The voice limit in force: min(polyphony, cost limit of the current patch). Message thread reads are racy, use for display.
    int effectivePolyphony() const { return effectivePoly(); }
    // Slot bypass (mask: bit s = slot s off). Without a call, the Synth follows the bypassMask of the newest patch it picked up. The
    // Session sets it with every publish: then a held note, which keeps the old patch alive, still hears a toggle (a fade of
    // about 8 ms per slot, SPEC-formelsprache "Slot aus (Bypass)"). Safe from any thread, taken over at the start of process().
    void setSlotBypass(uint32_t mask) {
        bypassMaskSet_.store(mask, std::memory_order_relaxed);
        bypassValid_.store(true, std::memory_order_release);
    }
    // One slot (host automation of "Slot n on": off = bypassed). Needs a mask set before (the Session does it); lock-free.
    void setSlotBypassBit(int slot, bool off) {
        if (slot < 0 || slot >= kNumSlots) return;
        if (off) bypassMaskSet_.fetch_or(1u << slot, std::memory_order_relaxed);
        else bypassMaskSet_.fetch_and(~(1u << slot), std::memory_order_relaxed);
    }
    void setEvalMode(EvalMode m) { mode_ = m; }
    void setMath(MathKind m) { math_ = m; }
    // Live values of k1..k64 and m1..m8 (the fast path, no recompile). Safe from any thread (atomics); the audio thread
    // takes them over at the start of every process() call, like the settings. A Knob/Macro MidiEvent is the sample-accurate
    // way (same thread as process()). A knob that was never set reads the value compiled into the patch.
    void setKnob(int index, float value);  // non-finite values are ignored
    void setMacro(int index, float value);
    // Live positions of the morph nodes (0..3, value 0..1) and of the XY pad (axis 0 = x, 1 = y, value 0..1). The same thread
    // rules as setKnob. A position that was never set reads the value compiled into the patch. Non-finite values are
    // ignored, the rest is clamped to 0..1. A control formula of a morph node replaces its parameter.
    void setMorph(int index, float value);
    void setXy(int axis, float value);
    // How often a sleeping slot was skipped (slot and chunk of one voice), for tests; message thread reads are racy.
    uint64_t sleptSlotRuns() const { return sleptRuns_; }
    // Beats per bar for the `bar` input (4 = 4/4). Message thread or before rendering, like setMacro.
    void setBeatsPerBar(double beats) { beatsPerBar_ = beats >= 1.0 && beats <= 64.0 ? beats : 4.0; }

    // Immediate events, taking effect at the start of the next process() call (same thread as process()).
    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff();                           // CC 123: release everything, pedal up
    void allSoundOff();                           // CC 120: fade everything out (2 ms), pedal up
    void resetControllers();                      // CC 121: pedal up, mod wheel 0, pitch bend 0, held keys stay
    void modWheel(int value);                     // CC 1, 0..127
    void sustainPedal(int value);                 // CC 64, >= 64 = down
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
    // Live markers of the curve display: written at the end of every process() call (live.h), read by the UI timer. Any thread.
    const LiveSnapshot& live() const { return live_; }
    // How far the signal got since the last call (no_sound.h): written at the end of every process() call. Any thread, never blocks.
    SoundReport takeSoundReport() noexcept {
        return {heardFlags_.exchange(0, std::memory_order_relaxed), heardOsc_.exchange(0, std::memory_order_relaxed),
                heardBad_.exchange(0, std::memory_order_relaxed), heardSamples_.exchange(0, std::memory_order_relaxed)};
    }
    float modWheelValue() const { return modCur_; }          // smoothed mod wheel as of the last rendered sample
    bool pedalDown() const { return pedal_; }
    float pitchBendSemitones() const { return bendCur_; }  // smoothed bend as of the last rendered sample
    const Patch* currentPatch() const { return current_; }
    double sampleRate() const { return sampleRate_; }

private:
    struct Voice {
        bool active = false;
        bool fading = false;
        bool gate = false;
        bool sustained = false;  // key up, pedal down: still gate = 1 for every formula (SPEC 1.1.1)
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
        float liveLevel = 1.0f;  // Amp output at the last sample rendered (clamped 0..1), for the live markers only
        std::array<float, kLiveSlots> liveSlot{};  // output of every slot at the last sample rendered, for the live recording only (live.h)
        std::array<double, kNumSlots> phase{};  // one per Osc slot, in turns
        double phase0 = 0.0;  // start phase of this voice (unison index), also where a woken Osc slot starts without a partner
        uint64_t age = 0;
        int noteIdx = 0;      // Note-Index: the held integer value of the last control tick
        int ticksIn = 0;  // samples until the next control tick
        std::array<float, kNumUnits> ctrlCur{}, ctrlStep{}, ctrlTarget{};
        double ic1 = 0.0, ic2 = 0.0;  // filter state
        // Macro-driven resonance, smoothed per sample like the morph positions; starts at its target.
        double resonance = 0.0;
        bool resonanceInit = false;
        // Per Shaper slot: history of the ADAA instructions (NaN = none yet) and the oversampling
        // filters (up: one per audio-rate input slot, down: one for the output).
        std::array<AdaaState, kNumUnits> adaa{};
        // Per slot: state of the stateful operators (integ, delay, smooth, hold). Reset with the voice at every note.
        std::array<std::array<OpState, kMaxStateful>, kNumUnits> ops{};
        std::array<std::array<OsState, kOsSources>, kNumUnits> osUp{};
        std::array<OsState, kNumUnits> osDown{};
        // Morph nodes and the XY pad (SPEC 1.1.0): positions are smoothed per voice and sample (10 ms), starting at the target.
        std::array<bool, kNumMorphs> mInit{};    // the smoothing of this position has started (at its target)
        bool xyInit = false;
        std::array<double, kNumMorphs> mPos{};   // smoothed morph positions
        double xyX = 0.5, xyY = 0.5;             // smoothed pad position
        std::array<float, kNumMorphs> mCtl{};    // last valid value of each control formula (0 at note start)
        std::array<float, (kNumMorphs + 1) * 4> lastW{};  // weight of every node input at the last sample of the previous chunk
        int fadeLeft = 0;  // samples left of the fade-out (exactly fadeTotal in all)
        int fadeTotal = 1;  // 2 ms after a steal, 10 ms after a whole-patch change
        // A voice of a replaced whole patch plays its fade with the values it had before the change (held*), not the new ones.
        bool frozen = false;
        bool stale = false;  // fading because "Klang behalten" did not keep its patch
        uint32_t heldBypass = 0;
        std::array<float, kNumKnobs> heldKnobs{};
        std::array<float, kNumMacros> heldMacros{};
        std::array<float, kNumMorphs> heldMorphs{};
        std::array<float, 2> heldXy{};
    };

    // Keys that are down, or up with the pedal holding them, in every voice mode. order 0 = not held, else the press order.
    struct Key { uint64_t order = 0; float velocity = 0.0f; bool sustained = false; };

    struct HeldNote { int note; float velocity; bool sustained = false; };  // sustained: key up, held by the pedal

    void applySettings();
    int effectivePoly() const;
    void updateTransport(const HostInfo* host);
    void handleEvent(const MidiEvent& e);
    void handleNoteOn(int note, float velocity);
    void handleNoteOff(int note);
    void handleAllNotesOff();
    void handleAllSoundOff();
    void handleResetControllers();
    void startNote(int note, float velocity, bool mono);
    void glideTo(Voice& v, int note);
    double startPhaseOffset(int note, int unison) const;
    void releaseVoice(Voice& v);
    void pedalUp();
    void monoSwitchToTop();
    void computeMod(int n);
    void stealOldest(int keep);
    void computeBend(int n);
    void computeFreq(Voice& v, int n, const float* step);
    void evalTicks(Voice& v, int unit, int numTicks, const int* tickPos);
    const float* runNoteIndex(Voice& v, int n, const int* tickPos, int numTicks);
    void publishLive() noexcept;
    void publishHeard(int n) noexcept;
    void markIfAudible(uint32_t flag, const float* x, int n) noexcept;
    void noteEnded(const Voice&, uint64_t tEndSamples) noexcept;
    void renderChunk(float* left, float* right, int n);
    void renderVoice(Voice& v, int n);
    void runOversampled(Voice& v, int unit, int n, float* out);
    // Slot bypass (see bypassTarget_): per-chunk fade weights and the neutral value of a bypassed slot.
    void bypassChunk(int n);
    void fillNeutral(Voice& v, int s, int n);
    void blendNeutral(Voice& v, int s, int n);
    void computePhase(Voice& v, int slot, int n, const float* pitch, const double* wake = nullptr);
    // Morph nodes (engine_nodes.cpp): per chunk and voice. All lazy: a unit runs when something reads it.
    void nodesBegin(Voice& v, int n);
    void finishNodes(Voice& v, int n);
    void prepareNode(Voice& v, int node, int n);
    void runNode(Voice& v, int node, int n);
    void ensureSlot(Voice& v, int slot, int n);
    void ensureInputs(Voice& v, const Program& prog, int n);
    void runSlot(Voice& v, int slot, int n);
    void runUnit(Voice& v, int unit, const CompiledSlot& cs, int n, float* out);
    float liveKnob(const Patch& p, int index) const;
    void startFade(Voice& v);
    void startFade(Voice& v, int length);
    Patch* takeNewPatch();
    void fadeOutForPatchChange();
    void adoptPatch(Patch* next, bool whole);
    void restartHeldKeys();
    void retireUnusedPatches();
    void clearKeys() { keys_.fill(Key{}); }
    void renderFrozenVoice(Voice& v, int n);
    bool patchInUse(const Patch* p) const;
    void freeVoice(Voice& v);
    float* buf(std::vector<float>& storage, int index) { return storage.data() + index * kMaxBlock; }

    double sampleRate_ = 48000.0;
    int controlPeriod_ = 32;
    int fadeLen_ = 96;  // 2 ms in samples
    int swapFadeLen_ = 480;  // 10 ms in samples
    int quietSamples_ = 32;  // silence that ends a released voice, in samples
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
    std::atomic<bool> limiterSet_{true}, guardSet_{false};
    std::array<std::atomic<float>, kFxCount> fxSet_;
    std::array<std::atomic<int>, kFxCount> fxMacroSet_;  // written after lo and hi (release): a reader that sees the macro sees its range
    std::array<std::atomic<float>, kFxCount> fxLoSet_, fxHiSet_;
    FxValues effectiveFx(const std::array<float, kNumMacros>& macros) const;  // fxSet_ with the macro bindings applied
    std::atomic<double> bpmSet_{120.0};  // the last tempo (message and audio thread: for the tail length)
    FxValues fxCur_ = fxDefaults();
    std::atomic<uint32_t> fxSwapGen_{0};
    uint32_t fxSwapSeen_ = 0;
    std::atomic<uint32_t> panicReq_{0};
    uint32_t panicSeen_ = 0;
    std::atomic<uint32_t> resetReq_{0};
    uint32_t resetSeen_ = 0;
    int panicLeft_ = 0, panicTotal_ = 1;  // samples left of the panic fade of the effects output (0 = none)
    double fxCostNs_ = 0.0;
    EffectsChain fx_;
    bool unisonOverride_ = false;
    int unisonVoices_ = 1;
    float unisonDetune_ = 0.0f, unisonWidth_ = 0.0f;
    float ceiling_ = 0.891f;
    bool guard_ = false, guardMoving_ = false;  // moving: the ceiling comes from ceilBuf_ (guard on, or on its way out)
    float guardTarget_ = 0.891f, guardCur_ = 0.891f, guardDown_ = 0.01f, guardUp_ = 0.001f;
    float guardTarget() const;
    // The way out through endGuard(): until the old sound is gone the guard stays.
    std::atomic<uint32_t> cutReq_{0};
    uint32_t cutSeen_ = 0;
    bool guardWant_ = false;  // guardSet_ as read around the take-over of the patch
    bool cutting_ = false, holding_ = false, prevGuardWant_ = false;
    int holdSettle_ = 0;
    int hot_ = 0;  // samples left since something last pushed against the guard's ceiling
    // Voices up to this age (ageCounter_) were struck before the last change of the sound; the values it was made with.
    uint64_t changeAge_ = 0;
    std::array<float, kNumKnobs> lastKnobs_{};
    std::array<float, kNumMacros> lastMacros_{};
    std::array<float, kNumMorphs> lastMorphs_{};
    std::array<float, 2> lastXy_{};
    FxValues lastFx_{};
    uint32_t lastBypass_ = 0;
    std::array<float, 10> lastSettings_{};
    uint64_t cutAge_ = 0;  // voices up to this age are of the old sound
    int cutSettle_ = 0;    // samples the DC filter gets to run empty once nothing old sounds
    void beginCut();
    void cutEffects();
    void takeGuard(float ceilingBefore);
    // "Klang behalten" (see setGuard): what is not of the kept patch goes first, until then holding_ keeps the guard.
    void keepWhatPlays();
    void noteSoundChanges(bool newPatch);
    double limTarget_ = 1.0, limMix_ = 1.0, limStep_ = 0.002;  // limiter share 0..1: ramp state, per-sample step
    double gainCur_ = 0.5, gainTarget_ = 0.5, gainCoef_ = 0.002;
    // Pitch bend: target (-1..1) and the smoothed value in semitones, one value per sample of the current chunk.
    float bendNorm_ = 0.0f, bendCur_ = 0.0f, bendCoef_ = 0.01f;
    bool bendConst_ = true;
    // Mod wheel (CC 1): target 0..1 and the smoothed value (one-pole, 10 ms, per sample). Sustain pedal state (global).
    float modTarget_ = 0.0f, modCur_ = 0.0f, modCoef_ = 0.01f;
    bool pedal_ = false;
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
    // Morph positions and the pad: like the knobs, a NaN means "never set, the patch value counts".
    std::array<std::atomic<float>, kNumMorphs> morphSet_;
    std::array<std::atomic<float>, 2> xySet_;
    std::array<float, kNumMorphs> morphs_{};
    std::array<float, 2> xy_{};
    double posCoef_ = 0.002;  // smoothing coefficient 1 - exp(-1 / (0.010 * sr)), per output sample

    // Slot bypass: the mask of the newest patch is the target, a per-slot weight 0 (running) .. 1 (bypassed) fades to it in
    // about 8 ms, one value per sample (so the result does not depend on how process() is split). The weights are global, so
    // voices that still play an older patch fade too. bypassFull_ = weight 1 for the whole chunk (the slot is skipped).
    static constexpr double kBypassFadeSeconds = 0.008;
    uint32_t bypassTarget_ = 0;
    std::atomic<uint32_t> bypassMaskSet_{0};
    std::atomic<bool> bypassValid_{false};  // false: not set (use the patch's mask)
    std::array<double, kNumSlots> bypassCur_{};
    double bypassStep_ = 1.0 / (kBypassFadeSeconds * 48000.0);
    std::array<bool, kNumSlots> bypassFull_{}, bypassNone_{};
    std::vector<float> bypassBufs_;  // kNumSlots blocks: the weight of each slot per sample of the chunk
    Patch* current_ = nullptr;
    // Replaced patches that voices still play (or that could not be retired yet). Every one in use has at least one voice,
    // so the list is large enough for any history of edits and a new version never has to wait.
    std::array<Patch*, kMaxVoicePool + 1> old_{};
    int numOld_ = 0;
    PatchExchange* exchange_ = nullptr;
    // "Kein Ton?" (no_sound.h): gathered in the audio thread during a process() call, then handed over in the atomics.
    uint32_t callFlags_ = 0, callOsc_ = 0, callBad_ = 0;
    std::atomic<uint32_t> heardFlags_{0}, heardOsc_{0}, heardBad_{0};
    std::atomic<uint64_t> heardSamples_{0};
    uint32_t seenWholeSerial_ = 0;
    std::array<Key, 128> keys_{};
    uint64_t keyCounter_ = 0;

    std::vector<Voice> voices_;
    int poolSize_ = kVoicePool;
    uint64_t ageCounter_ = 0;
    LiveSnapshot live_;
    uint32_t liveSerial_ = 0;
    std::array<LiveEnd, kLiveMaxEnded> endedRing_{};  // voices that ended (for the live recording): ring, written by the audio thread
    uint32_t endedCount_ = 0;
    // Beat counter: position = beatOrigin_ + beatStep_ * beatCount_ (re-based at a tempo change or a host snap).
    double beatOrigin_ = 0.0, beatStep_ = 120.0 / 60.0 / 48000.0;
    uint64_t beatCount_ = 0;
    bool beatHeld_ = false;  // HostInfo::holdBeat of the last call
    uint64_t heldStrikes_ = 0;  // notes struck while the beat stood still, since prepare() (varying start phase)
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
    // Morph nodes: output blocks (morph1..4, xy, xy_x, xy_y), weights of the 5 nodes with 4 inputs each, a block per slot phase
    // (the slots' `ph`), smoothed positions, and bookkeeping of what already ran in this chunk.
    std::vector<float> nodeBufs_, nodeW_, phaseBufs_, nodePos_, nodeTarget_, knobMorph_;
    std::array<uint8_t, kNumSlots> slotState_{};  // per chunk and voice: 0 not started, 1 running, 2 done
    std::array<bool, kNumMorphs + 1> nodeDone_{}, nodePrepared_{};
    int nodeFirst_[kNumMorphs + 1][4]{};  // per node input: first sample with a weight above 0 in this chunk, -1 = none
    int tickPos_[kMaxBlock]{};            // control ticks of the voice's current chunk
    int numTicks_ = 0;
    bool firstTick_ = true;               // no control slot has had its first tick yet in this voice (see renderVoice)
    uint64_t sleptRuns_ = 0;
    // Knob values that a parameter morph overrides while its unit runs: knob index -> block of knobMorph_ (null = no override).
    int overrideCount_ = 0;
    int overrideKnob_[kNumKnobs]{};
    std::vector<double> coef_;      // 4 blocks: filter coefficients, and the damping while a macro moves the resonance
    std::array<float, kMaxBlock> limBuf_{}, ceilBuf_{};  // limiter share per sample of the chunk
    std::array<double, kMaxBlock> gainBuf_{};  // master gain per sample of the chunk
    double xoA1_ = 0, xoA2_ = 0, xoA3_ = 0;    // crossover coefficients (120 Hz, Butterworth, two stages = Linkwitz-Riley 4th order)
    ExecContext audioCtx_;          // input pointers for audio-rate slots
    ExecContext ctrlCtx_;           // input pointers for control-rate slots
    ExecContext osCtx_;             // input pointers for oversampled slots
};

}  // namespace sqn
