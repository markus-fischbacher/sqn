// The two small displays of the status line (docs/SPEC-oberflaeche-v1.0.md section 15): how much of the block time SQN needs,
// and whether MIDI arrives. Written by one audio thread, read by the UI thread, through lock-free atomics only: no allocation,
// no lock, no string. JUCE-free, header only. Nothing here touches the audio.
#pragma once

#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstdint>

#include "sqn/engine.h"  // SQN_NONBLOCKING

namespace sqn {

// ---------------------------------------------------------------- CPU load

// Load = wall time of one block / duration of that block's audio. 1.0 = the whole time is used up.
class LoadMeter {
public:
    // std::chrono::steady_clock is monotonic and safe on the audio thread: on macOS libc++ reads CLOCK_MONOTONIC_RAW through
    // clock_gettime_nsec_np (the commpage, no system call), on Windows MSVC uses QueryPerformanceCounter (a user-mode read of
    // the processor's counter), on Linux it is the vDSO clock_gettime. None of them allocates or takes a lock.
    using Clock = std::chrono::steady_clock;

    static constexpr double kSmoothingSeconds = 0.5;
    static constexpr int kPeakBuckets = 6;
    static constexpr double kBucketSeconds = 0.5;  // the peak covers the last 2.5 to 3 s
    static constexpr int kWarmUpBlocks = 4;        // the first blocks after prepare run on cold caches: not counted
    static constexpr float kMaxLoad = 9.99f;

    struct Reading {
        float average = 0.0f, peak = 0.0f;
    };

    // Not while the audio thread runs (prepareToPlay).
    void reset() noexcept {
        average_ = 0.0f;
        bucket_.fill(0.0f);
        current_ = 0;
        inBucket_ = 0.0;
        warmUp_ = kWarmUpBlocks;
        publish({});
    }

    // Audio thread: one block took `elapsed` seconds and holds `block` seconds of audio.
    void add(double elapsed, double block) noexcept SQN_NONBLOCKING {
        if (!(block > 0.0) || !(elapsed >= 0.0)) return;
        blocks_.fetch_add(1, std::memory_order_relaxed);
        if (warmUp_ > 0) {
            --warmUp_;
            return;
        }
        const double ratio = elapsed / block;
        const float load = ratio < kMaxLoad ? static_cast<float>(ratio) : kMaxLoad;
        average_ += (load - average_) * static_cast<float>(block / (kSmoothingSeconds + block));
        inBucket_ += block;
        if (load > bucket_[static_cast<size_t>(current_)]) bucket_[static_cast<size_t>(current_)] = load;
        float peak = 0.0f;
        for (const float b : bucket_)
            if (b > peak) peak = b;
        publish({average_, peak});
        if (inBucket_ >= kBucketSeconds) {
            inBucket_ = 0.0;
            current_ = (current_ + 1) % kPeakBuckets;
            bucket_[static_cast<size_t>(current_)] = 0.0f;
        }
    }

    // Any thread. Both values belong to the same block.
    Reading read() const noexcept {
        const uint64_t v = value_.load(std::memory_order_relaxed);
        return {std::bit_cast<float>(static_cast<uint32_t>(v >> 32)), std::bit_cast<float>(static_cast<uint32_t>(v))};
    }
    // Any thread: counts the measured blocks, so a reader notices that no more come (the host stopped calling).
    uint32_t blocks() const noexcept { return blocks_.load(std::memory_order_relaxed); }

    // Times the scope it lives in (one processBlock). `counts` false (offline render): nothing is measured.
    class Scope {
    public:
        Scope(LoadMeter& meter, int samples, double sampleRate, bool counts) noexcept
            : meter_(counts && samples > 0 && sampleRate > 0.0 ? &meter : nullptr),
              block_(meter_ != nullptr ? samples / sampleRate : 0.0) {
            if (meter_ != nullptr) start_ = Clock::now();
        }
        ~Scope() {
            if (meter_ != nullptr) meter_->add(std::chrono::duration<double>(Clock::now() - start_).count(), block_);
        }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        LoadMeter* meter_;
        double block_;
        Clock::time_point start_{};
    };

private:
    void publish(Reading r) noexcept {
        value_.store(static_cast<uint64_t>(std::bit_cast<uint32_t>(r.average)) << 32 | std::bit_cast<uint32_t>(r.peak),
                     std::memory_order_relaxed);
    }

    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    std::atomic<uint64_t> value_{0};
    std::atomic<uint32_t> blocks_{0};
    // audio thread only
    float average_ = 0.0f;
    std::array<float, kPeakBuckets> bucket_{};
    int current_ = 0;
    double inBucket_ = 0.0;
    int warmUp_ = kWarmUpBlocks;
};

// ---------------------------------------------------------------- MIDI

// The last message a person can have caused: a note on, a controller, pitch bend or a program change. Not counted: note off
// (the key let go would hide which note it was), the channel mode messages CC 120 to 127 (hosts send them on stop), clock,
// active sensing and everything else.
class MidiActivity {
public:
    enum class Kind : uint8_t { None, Note, Controller, PitchBend, Program };
    struct Message {
        Kind kind = Kind::None;
        int channel = 0;  // 1 to 16
        int data1 = 0;    // note, controller or program number (0 to 127); pitch bend: the low 7 bits
        int data2 = 0;    // velocity or controller value; pitch bend: the high 7 bits
        uint32_t count = 0;  // grows with every message
    };

    // Audio thread: the raw bytes of one MIDI message.
    void see(const uint8_t* bytes, int size) noexcept SQN_NONBLOCKING {
        if (bytes == nullptr || size < 2) return;
        const int status = bytes[0] & 0xf0;
        const int d1 = bytes[1] & 0x7f;
        const int d2 = size > 2 ? bytes[2] & 0x7f : 0;
        const bool wanted = (status == 0x90 && d2 > 0) || (status == 0xb0 && d1 < 120) || status == 0xc0 || status == 0xe0;
        if (!wanted) return;
        ++count_;
        last_.store(static_cast<uint64_t>(count_) << 32 | static_cast<uint64_t>(bytes[0]) << 16 | static_cast<uint64_t>(d1) << 8 |
                        static_cast<uint64_t>(d2),
                    std::memory_order_relaxed);
    }

    // Any thread.
    Message last() const noexcept {
        const uint64_t v = last_.load(std::memory_order_relaxed);
        Message m;
        m.count = static_cast<uint32_t>(v >> 32);
        if (m.count == 0) return m;
        const int status = static_cast<int>((v >> 16) & 0xff);
        m.kind = (status & 0xf0) == 0x90   ? Kind::Note
                 : (status & 0xf0) == 0xb0 ? Kind::Controller
                 : (status & 0xf0) == 0xc0 ? Kind::Program
                                           : Kind::PitchBend;
        m.channel = (status & 0x0f) + 1;
        m.data1 = static_cast<int>((v >> 8) & 0xff);
        m.data2 = static_cast<int>(v & 0xff);
        return m;
    }

private:
    std::atomic<uint64_t> last_{0};
    uint32_t count_ = 0;  // audio thread only
};

}  // namespace sqn
