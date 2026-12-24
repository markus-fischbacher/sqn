// SPDX-License-Identifier: AGPL-3.0-only
// WAV file writer, 24 bit integer PCM (the app's recording). Plain C++, no JUCE. Not real-time safe (it writes files): the Recorder calls it
// from its own thread.
#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace sqn::app
{
class WavWriter
{
public:
    WavWriter() = default;
    ~WavWriter() { close(); }
    WavWriter(const WavWriter&) = delete;
    WavWriter& operator=(const WavWriter&) = delete;

    static constexpr int kBytesPerSample = 3;
    static constexpr uint64_t kMaxDataBytes = 0xFFFFFF00u - 64;  // the RIFF sizes are 32 bit: stop before they overflow (about 3.9 GB)

    // The 44 byte header of a PCM file with `dataBytes` of sound.
    static std::array<uint8_t, 44> makeHeader(int sampleRate, int channels, uint64_t dataBytes);
    // One sample, -1..+1 (clamped, NaN = 0), to a 24 bit integer: round to nearest, full scale = 8388607.
    static int32_t toInt24(float x);

    bool open(const std::string& utf8Path, int sampleRate, int channels);
    bool isOpen() const { return file_ != nullptr; }
    // `frames` interleaved frames. False when the disk refused or the file is full; nothing more is written then.
    bool write(const float* interleaved, int frames);
    // Fixes the sizes in the header and closes. Returns the frames written; failed() tells if not all of it reached the disk.
    uint64_t close();
    bool failed() const { return failed_; }  // until the next open()
    uint64_t framesWritten() const { return frames_; }

private:
    std::FILE* file_ = nullptr;
    int rate_ = 0, channels_ = 0;
    uint64_t frames_ = 0;
    bool failed_ = false;
    std::vector<uint8_t> buf_;
};
}
