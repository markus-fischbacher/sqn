// Live markers (SPEC-oberflaeche section 5, "Live-Marker"): what the curve display needs to know about the sounding voices.
//
// The audio thread writes a few values per voice once per process() call (time since note on, time since note off, level, gate,
// note, a start counter) for at most kLiveMaxVoices voices, newest first, plus the beat position. The UI reads them on a timer.
//
// Fixed memory, no lock, no allocation, no waiting (a "seqlock"): there is exactly one writer. It makes the counter odd, writes the
// words, makes the counter even again. A reader copies the words and checks that the counter was even and did not change; if it
// did, it tries again a few times and then gives up for this tick (the UI just shows the last picture). The reader never blocks
// the writer. All words are atomics (relaxed), so there is no data race even while the reader is torn.
//
// Live recording (EKG, SPEC-oberflaeche "Live-Aufzeichnung"): per published voice the audio thread also writes the current output of
// every slot (kLiveSlots floats) and, for voices that ended, an "ended" event (voice id and time since note on), the last
// kLiveMaxEnded of them newest first. The UI draws the real value of a slot over time from successive snapshots.
// Value source: the LAST SAMPLE of the slot's output in the process() call (not the mean: the mean would lag by half a block, and the
// last sample is what the sound has at the moment the snapshot is taken). A slot that sleeps (not evaluated in this call) keeps its
// last value. Raw formula values: Amp is not clamped here (the UI shows what the formula says, like the preview).
//
// Why a copy of plain numbers and not a pointer into the voices: the UI must never touch memory the audio thread changes.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <type_traits>

#if defined(__clang__) && defined(__has_cpp_attribute)
#if __has_cpp_attribute(clang::nonblocking)
#define SQN_LIVE_NONBLOCKING [[clang::nonblocking]]
#endif
#endif
#ifndef SQN_LIVE_NONBLOCKING
#define SQN_LIVE_NONBLOCKING
#endif

namespace sqn {

inline constexpr int kLiveMaxVoices = 4;
inline constexpr int kLiveSlots = 8;     // = kNumSlots (engine.h checks it)
inline constexpr int kLiveMaxEnded = 8;

struct LiveVoice {
    uint32_t id = 0;     // start counter of the voice (grows with every note): the same voice keeps its id
    int32_t note = 0;    // MIDI note
    uint32_t gate = 0;   // 1 = key held (or pedal), 0 = released
    float t = 0.0f;      // seconds since note on
    float tOff = 0.0f;   // seconds since note off (0 while the gate is 1)
    float level = 0.0f;  // Amp slot output of the voice at the end of the call, clamped 0..1 (1 when the patch has no Amp slot)
    std::array<float, kLiveSlots> slot{};  // output of every slot at the end of the call (last sample); 0 for slots the patch does not have
};

struct LiveEnd {
    uint32_t id = 0;   // LiveVoice::id of the voice that ended (0 = empty entry; voice ids start at 1)
    float t = 0.0f;    // seconds since note on at which it ended
};

struct LiveState {
    double beat = 0.0;    // position in beats of the end of the call
    uint32_t count = 0;   // voices in `voice`, newest first
    uint32_t serial = 0;  // grows with every publish (the UI sees that something was written)
    std::array<LiveVoice, kLiveMaxVoices> voice{};
    uint32_t endedTotal = 0;  // voices that ended since the start (grows)
    std::array<LiveEnd, kLiveMaxEnded> ended{};  // the last ones, newest first (min(endedTotal, kLiveMaxEnded) entries are filled)
};
static_assert(std::is_trivially_copyable_v<LiveState>);
static_assert(sizeof(LiveState) % 4 == 0);

class LiveSnapshot {
public:
    // Audio thread (the only writer). Never blocks, never allocates.
    void publish(const LiveState& s) noexcept SQN_LIVE_NONBLOCKING {
        const uint32_t q = seq_.load(std::memory_order_relaxed);
        seq_.store(q + 1, std::memory_order_relaxed);  // odd: writing
        std::atomic_thread_fence(std::memory_order_release);
        uint32_t w[kWords];
        std::memcpy(w, &s, sizeof(LiveState));
        for (size_t i = 0; i < kWords; ++i) words_[i].store(w[i], std::memory_order_relaxed);
        seq_.store(q + 2, std::memory_order_release);  // even: done
    }

    // Any other thread. False if it was torn four times in a row (a writer that is busy all the time): `out` is unchanged then.
    bool read(LiveState& out) const noexcept {
        for (int attempt = 0; attempt < 4; ++attempt) {
            const uint32_t a = seq_.load(std::memory_order_acquire);
            if (a & 1u) continue;
            uint32_t w[kWords];
            for (size_t i = 0; i < kWords; ++i) w[i] = words_[i].load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq_.load(std::memory_order_relaxed) != a) continue;
            std::memcpy(&out, w, sizeof(LiveState));
            return true;
        }
        return false;
    }

private:
    static constexpr size_t kWords = sizeof(LiveState) / 4;
    std::atomic<uint32_t> seq_{0};
    std::array<std::atomic<uint32_t>, kWords> words_{};
};

}  // namespace sqn
