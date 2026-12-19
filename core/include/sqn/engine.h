// Minimal voice engine around the interpreter, enough to measure realistic
// voices: role slots, control rate with interpolation, one phase per Osc slot,
// a TPT state-variable filter, unison, voice stealing with a 2 ms fade,
// DC filter and a soft limiter at the end.
//
// Shaper slots can run oversampled (2x, 4x, 8x) with ADAA on tanh and clamp.
//
// Not in the prototype: Mono/Legato, pitch bend,
// Note-Index role, effects, host tempo.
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

namespace sqn {

enum class Role : uint8_t { Osc, Pitch, Amp, Filter, Shaper, Gate };

const char* roleName(Role r);
// Only Osc and Shaper run every sample, the others at control rate (about 1.5 kHz).
// Audio-rate consumers see control-rate values linearly interpolated.
bool isAudioRate(Role r);

inline constexpr int kMaxPolyphony = 128;  // engine limit for measurements; the product range is 1 to 32
inline constexpr double kControlRateHz = 1500.0;

struct SlotDef {
    Role role = Role::Osc;
    std::string formula;
    // Osc slots only: index of the Pitch slot that drives this oscillator's
    // phase (must be a lower slot number), -1 = none (plain note).
    int pitchSource = -1;
    // Shaper slots only: oversampling factor 1 (off), 2, 4 or 8, and ADAA on tanh/clamp.
    // `sr` inside the slot is the rate after oversampling.
    int oversample = 1;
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
    // Sample rate the patch is compiled for. Only sizes the delay memory (the delay length is limited to what fits).
    double sampleRate = 48000.0;
};

struct CompiledSlot {
    Role role = Role::Osc;
    bool audioRate = true;
    int pitchSource = -1;  // Osc slots: Pitch slot index or -1
    int osLog2 = 0;        // oversampling factor 2^osLog2 (Shaper slots)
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
    int ampSlot = -1, filterSlot = -1, gateSlot = -1, signalSlot = -1;
    std::vector<uint8_t> uniformInputs;  // note, vel, freq, sr, knobs, macros read by any slot
    int instructionCount = 0;
    // Delay memory for all voices, allocated here on the compiling (UI) thread so the audio thread never allocates:
    // voice i, slot s, stateful operator k use delayCap[s][k] floats at delayMem[i * delayStride + delayOffset[s][k]].
    // Only the first kStateVoices voices of the pool have memory; a patch with delays never uses the others.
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

    void setPolyphony(int voices);
    void setEvalMode(EvalMode m) { mode_ = m; }
    void setMath(MathKind m) { math_ = m; }
    void setMacro(int index, float value);
    // Beats per bar for the `bar` input (4 = 4/4). Message thread or before rendering, like setMacro.
    void setBeatsPerBar(double beats) { beatsPerBar_ = beats >= 1.0 && beats <= 64.0 ? beats : 4.0; }

    void noteOn(int note, float velocity);
    void noteOff(int note);
    void allNotesOff();

    // Adds nothing, overwrites: writes n samples to left and right.
    void process(float* left, float* right, int n);

    int activeVoices() const;  // sounding voices including fading ones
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
        float noteFreq = 0.0f;
        float detuneRatio = 1.0f;
        float panL = 1.0f, panR = 1.0f;
        float level = 1.0f;
        // Time as integer sample counts (t = tSamples / sr), so it does not depend on how process() is split.
        uint64_t tSamples = 0, tOffSamples = 0;
        int quiet = 0;  // consecutive samples with Amp below the silence threshold
        std::array<double, kNumSlots> phase{};  // one per Osc slot, in turns
        uint64_t age = 0;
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
        float fade = 1.0f, fadeStep = 0.0f;
    };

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
    int polyphony_ = 16;
    EvalMode mode_ = EvalMode::Block;
    MathKind math_ = MathKind::Sqn;
    std::array<float, kNumMacros> macros_{};

    Patch* current_ = nullptr;
    Patch* previous_ = nullptr;  // still used by voices that started before a swap
    Patch* incoming_ = nullptr;  // waiting until previous_ is free
    PatchExchange* exchange_ = nullptr;

    std::vector<Voice> voices_;
    uint64_t ageCounter_ = 0;
    uint64_t rng_ = 0x853c49e6748fea9bull;
    uint64_t beatSamples_ = 0;
    double bpm_ = 120.0;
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
    ExecContext audioCtx_;          // input pointers for audio-rate slots
    ExecContext ctrlCtx_;           // input pointers for control-rate slots
    ExecContext osCtx_;             // input pointers for oversampled slots
};

}  // namespace sqn
