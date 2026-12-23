// "Listen" in the library (SPEC-bausteine section 10, PLAN-phase3 decision 8): a second, small engine of its own that plays one
// note of a block's preview patch or of a whole sound on top of the output. The user's patch, undo history, host parameters and
// sounding notes are not touched in any way. JUCE-free.
//
// Threads: start, stop, collectGarbage and prepare belong to the control side (message thread; prepare also the thread that
// calls prepareToPlay, while no audio runs). mix and abort are the audio thread's and never allocate, free or lock. The hand-over
// is lock-free: the engine is built on the message thread at the first start and published through an atomic pointer, the patch
// goes through its own PatchExchange, the request is one atomic word. Unused, it costs one atomic load per block and no memory.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

#include "session.h"

namespace sqn {

class PreviewPlayer {
public:
    static constexpr int kVoicePool = 32;        // one note with at most 8 unison voices, plus fading ones
    static constexpr int kPolyphony = 8;
    static constexpr double kMaxTailSeconds = 4.0;  // after the note-off; then it is faded out whatever still sounds
    static constexpr double kFlushSeconds = 0.05;   // fade-out at a stop and at the end (voices 2 ms, effects 30 ms)
    static constexpr double kMaxMasterGainDb = -6.020599913279624;  // never louder than at the default master

    PreviewPlayer();
    ~PreviewPlayer();
    PreviewPlayer(const PreviewPlayer&) = delete;
    PreviewPlayer& operator=(const PreviewPlayer&) = delete;

    void prepare(double sampleRate);

    // Plays `note` of the patch `d`, held for `holdSeconds`, then the release. Replaces a running preview. `masterGainDb` is the
    // person's master: the preview follows it down, never above kMaxMasterGainDb. False if `d` does not compile.
    bool start(Document d, int note, double holdSeconds, double masterGainDb, double bpm = 120.0);
    void stop();           // any thread: fades out (about 50 ms) and ends
    bool playing() const;  // any thread: asked to play and the audio thread has not finished it yet
    void collectGarbage();  // message thread, now and then: patches the preview's audio side is done with
    bool allocated() const { return audio_.load(std::memory_order_acquire) != nullptr; }  // tests: the second engine exists

    // Audio thread: adds the preview to left and right (finite input). The sum stays inside the limiter ceiling unless the input
    // alone is already outside it; the input is never changed where the preview is silent.
    void mix(float* left, float* right, int n) noexcept SQN_NONBLOCKING;
    // Audio thread, instead of mix, while the host renders offline: a running preview ends at once and nothing is added.
    void abort() noexcept SQN_NONBLOCKING;

private:
    struct Engine {
        PatchExchange exchange;  // before the synth: the synth goes first
        Synth synth{kVoicePool};
        Session session{&exchange};
        ~Engine() { session.setSynth(nullptr); }
    };
    static constexpr uint32_t kStopNote = 255;
    static constexpr int kChunk = 512;
    void beginFlush(bool audible) noexcept;

    std::mutex control_;  // start against prepare; never taken by the audio thread
    std::unique_ptr<Engine> engine_;
    std::atomic<Engine*> audio_{nullptr};
    std::atomic<uint64_t> request_{0};  // serial << 8 | note (kStopNote = stop)
    std::atomic<uint32_t> serial_{0};
    std::atomic<uint32_t> finished_{0};  // serial of the last request the audio thread is done with
    std::atomic<double> holdSeconds_{0.0}, bpm_{120.0};
    std::atomic<float> ceiling_{0.891f};
    double sampleRate_ = 48000.0;

    // Audio thread only (and prepare, while it does not run).
    uint64_t seen_ = 0;
    bool pending_ = false, active_ = false, released_ = false, dirty_ = false, audible_ = true;
    int note_ = 60;
    int64_t t_ = 0, hold_ = 0, tail_ = -1, flush_ = 0;
    std::array<float, kChunk> l_{}, r_{};
};

}  // namespace sqn
