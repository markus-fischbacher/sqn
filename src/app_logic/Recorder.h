// SPDX-License-Identifier: AGPL-3.0-only
// Records the stereo output to a 24 bit WAV file. The audio thread only copies samples into a ring buffer (push: no lock, no allocation,
// no file access); a writer thread of its own empties the ring into the file. Plain C++, no JUCE.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "WavWriter.h"

namespace sqn::app
{
class Recorder
{
public:
    // The ring holds this many frames (about 5.5 s at 48 kHz): the writer thread wakes every few milliseconds, so it never gets near full
    // unless the disk stalls for seconds.
    static constexpr uint32_t kRingFrames = 1u << 18;

    Recorder();
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    // ---- message thread
    // Opens the file and starts. False when the file cannot be created (or a recording runs already).
    bool start(const std::string& utf8Path, int sampleRate);
    // Writes the rest, fixes the header, closes. Returns the frames in the file. Safe to call when nothing runs.
    uint64_t stop();
    bool isRecording() const { return active_.load(std::memory_order_acquire); }
    uint64_t framesWritten() const { return written_.load(std::memory_order_relaxed); }
    uint64_t droppedFrames() const { return dropped_.load(std::memory_order_relaxed); }
    bool failed() const { return failed_.load(std::memory_order_relaxed); }  // the disk refused: the recording stopped by itself
    int sampleRate() const { return rate_; }
    const std::string& path() const { return path_; }
    // Any thread, no waiting: the audio thread stops the recording this way (the file is finished by stop() or the destructor).
    void requestStop() noexcept { active_.store(false, std::memory_order_release); }

    // ---- audio thread
    void push(const float* left, const float* right, int frames) noexcept;

private:
    void writerLoop();

    std::vector<float> ring_;  // interleaved L R, kRingFrames frames
    std::atomic<uint64_t> head_ { 0 }, tail_ { 0 };  // frames written by the audio thread / read by the writer thread
    std::atomic<bool> active_ { false };    // push() copies
    std::atomic<bool> running_ { false };   // the writer thread runs
    std::atomic<uint64_t> written_ { 0 }, dropped_ { 0 };
    std::atomic<bool> failed_ { false };
    std::thread thread_;
    WavWriter wav_;
    std::string path_;
    int rate_ = 0;
};
}
