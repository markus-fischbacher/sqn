// SPDX-License-Identifier: AGPL-3.0-only
// The app's own tempo and transport (there is no DAW): tempo in BPM, start (the beat counter begins again at 0) and stop (the beat stands still
// until the next start: in the app there is no DAW, so the "stopped host -> internal counter" rule of CLAUDE.md does not apply). The message thread writes, the audio thread reads once per block, all without locks. Plain C++, no JUCE.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>

namespace sqn::app
{
class AppTransport
{
public:
    static constexpr double kMinBpm = 20.0, kMaxBpm = 300.0, kDefaultBpm = 120.0;

    // ---- message thread
    void setBpm(double bpm) { bpm_.store(std::clamp(bpm, kMinBpm, kMaxBpm), std::memory_order_relaxed); }
    double bpm() const { return bpm_.load(std::memory_order_relaxed); }
    void start()
    {
        running_.store(true, std::memory_order_relaxed);
        starts_.fetch_add(1, std::memory_order_release);
    }
    void stop() { running_.store(false, std::memory_order_relaxed); }
    bool running() const { return running_.load(std::memory_order_relaxed); }

    // ---- audio thread: what the engine is told for this block
    struct Block
    {
        double bpm = kDefaultBpm;
        bool playing = false;
        bool restart = false;  // a start since the last block: the engine's beat counter goes to 0 at the first sample
    };
    Block take() noexcept
    {
        Block b;
        b.bpm = bpm_.load(std::memory_order_relaxed);
        b.playing = running_.load(std::memory_order_relaxed);
        const uint32_t s = starts_.load(std::memory_order_acquire);
        b.restart = s != seenStarts_;
        seenStarts_ = s;
        return b;
    }

private:
    std::atomic<double> bpm_ { kDefaultBpm };
    std::atomic<bool> running_ { true };  // the app opens running, so arp presets sound alive at once
    std::atomic<uint32_t> starts_ { 0 };
    uint32_t seenStarts_ = 0;  // audio thread only
};
}
