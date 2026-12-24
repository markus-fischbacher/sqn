// SPDX-License-Identifier: AGPL-3.0-only
#include "WavWriter.h"

#include <cmath>

namespace sqn::app
{
namespace
{
void put32(uint8_t* p, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        p[i] = static_cast<uint8_t>(v >> (8 * i));
}
void put16(uint8_t* p, uint16_t v)
{
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
}
}

std::array<uint8_t, 44> WavWriter::makeHeader(int sampleRate, int channels, uint64_t dataBytes)
{
    std::array<uint8_t, 44> h {};
    const uint32_t data = static_cast<uint32_t>(dataBytes > 0xFFFFFFFFull - 36 ? 0xFFFFFFFFull - 36 : dataBytes);
    const auto blockAlign = static_cast<uint16_t>(channels * kBytesPerSample);
    auto tag = [&h](int at, const char* t) { for (int i = 0; i < 4; ++i) h[static_cast<size_t>(at + i)] = static_cast<uint8_t>(t[i]); };
    tag(0, "RIFF");
    put32(&h[4], 36 + data);
    tag(8, "WAVE");
    tag(12, "fmt ");
    put32(&h[16], 16);
    put16(&h[20], 1);  // PCM
    put16(&h[22], static_cast<uint16_t>(channels));
    put32(&h[24], static_cast<uint32_t>(sampleRate));
    put32(&h[28], static_cast<uint32_t>(sampleRate) * blockAlign);
    put16(&h[32], blockAlign);
    put16(&h[34], 24);
    tag(36, "data");
    put32(&h[40], data);
    return h;
}

int32_t WavWriter::toInt24(float x)
{
    if (!(x == x))
        return 0;
    if (x > 1.0f)
        x = 1.0f;
    if (x < -1.0f)
        x = -1.0f;
    return static_cast<int32_t>(std::lrintf(x * 8388607.0f));
}

bool WavWriter::open(const std::string& utf8Path, int sampleRate, int channels)
{
    close();
    if (sampleRate <= 0 || channels <= 0 || channels > 8)
        return false;
    file_ = std::fopen(utf8Path.c_str(), "wb");
    if (file_ == nullptr)
        return false;
    rate_ = sampleRate;
    channels_ = channels;
    frames_ = 0;
    failed_ = false;
    const auto h = makeHeader(rate_, channels_, 0);
    if (std::fwrite(h.data(), 1, h.size(), file_) != h.size())
    {
        std::fclose(file_);
        file_ = nullptr;
        return false;
    }
    return true;
}

bool WavWriter::write(const float* interleaved, int frames)
{
    if (file_ == nullptr || failed_ || frames <= 0)
        return file_ != nullptr && !failed_;
    const uint64_t bytes = static_cast<uint64_t>(frames) * static_cast<uint64_t>(channels_) * kBytesPerSample;
    if ((frames_ * static_cast<uint64_t>(channels_) * kBytesPerSample) + bytes > kMaxDataBytes)
    {
        failed_ = true;
        return false;
    }
    buf_.resize(static_cast<size_t>(bytes));
    uint8_t* p = buf_.data();
    const size_t n = static_cast<size_t>(frames) * static_cast<size_t>(channels_);
    for (size_t i = 0; i < n; ++i)
    {
        const int32_t v = toInt24(interleaved[i]);
        *p++ = static_cast<uint8_t>(v);
        *p++ = static_cast<uint8_t>(v >> 8);
        *p++ = static_cast<uint8_t>(v >> 16);
    }
    if (std::fwrite(buf_.data(), 1, buf_.size(), file_) != buf_.size())
    {
        failed_ = true;
        return false;
    }
    frames_ += static_cast<uint64_t>(frames);
    return true;
}

uint64_t WavWriter::close()
{
    if (file_ == nullptr)
        return frames_;
    const auto h = makeHeader(rate_, channels_, frames_ * static_cast<uint64_t>(channels_) * kBytesPerSample);
    bool ok = std::fflush(file_) == 0;  // the last bytes leave the buffer here: a full disk shows only now
    if (std::fseek(file_, 0, SEEK_SET) == 0)
        ok = std::fwrite(h.data(), 1, h.size(), file_) == h.size() && ok;
    ok = std::fclose(file_) == 0 && ok;
    failed_ = failed_ || !ok;
    file_ = nullptr;
    return frames_;
}
}
