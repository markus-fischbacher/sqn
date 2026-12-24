// SPDX-License-Identifier: AGPL-3.0-only
#include "Recorder.h"

#include <algorithm>
#include <chrono>

namespace sqn::app
{
Recorder::Recorder() : ring_(static_cast<size_t>(kRingFrames) * 2) {}

Recorder::~Recorder() { stop(); }

bool Recorder::start(const std::string& utf8Path, int sampleRate)
{
    if (thread_.joinable() || active_.load())
        return false;
    if (!wav_.open(utf8Path, sampleRate, 2))
        return false;
    path_ = utf8Path;
    rate_ = sampleRate;
    tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release);  // forget what an old recording left behind
    written_ = 0;
    dropped_ = 0;
    failed_ = false;
    running_.store(true, std::memory_order_release);
    thread_ = std::thread([this] { writerLoop(); });
    active_.store(true, std::memory_order_release);
    return true;
}

uint64_t Recorder::stop()
{
    active_.store(false, std::memory_order_release);
    if (!thread_.joinable())
        return written_.load();
    running_.store(false, std::memory_order_release);
    thread_.join();  // the thread empties the ring and closes the file before it ends
    return written_.load();
}

void Recorder::push(const float* left, const float* right, int frames) noexcept
{
    if (!active_.load(std::memory_order_acquire) || frames <= 0)
        return;
    const uint64_t head = head_.load(std::memory_order_relaxed);
    const uint64_t tail = tail_.load(std::memory_order_acquire);
    if (head - tail + static_cast<uint64_t>(frames) > kRingFrames)
    {
        dropped_.fetch_add(static_cast<uint64_t>(frames), std::memory_order_relaxed);  // the disk is too slow: this block is lost
        return;
    }
    float* ring = ring_.data();
    for (int i = 0; i < frames; ++i)
    {
        const size_t slot = static_cast<size_t>((head + static_cast<uint64_t>(i)) & (kRingFrames - 1)) * 2;
        ring[slot] = left[i];
        ring[slot + 1] = right[i];
    }
    head_.store(head + static_cast<uint64_t>(frames), std::memory_order_release);
}

void Recorder::writerLoop()
{
    std::vector<float> chunk(4096 * 2);
    for (;;)
    {
        const bool more = running_.load(std::memory_order_acquire);
        const uint64_t head = head_.load(std::memory_order_acquire);
        uint64_t tail = tail_.load(std::memory_order_relaxed);
        if (head == tail)
        {
            if (!more)
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            continue;
        }
        while (tail < head)
        {
            const uint64_t n = std::min<uint64_t>(head - tail, 4096);
            for (uint64_t i = 0; i < n; ++i)
            {
                const size_t slot = static_cast<size_t>((tail + i) & (kRingFrames - 1)) * 2;
                chunk[static_cast<size_t>(i) * 2] = ring_[slot];
                chunk[static_cast<size_t>(i) * 2 + 1] = ring_[slot + 1];
            }
            tail += n;
            tail_.store(tail, std::memory_order_release);
            if (!failed_.load(std::memory_order_relaxed))
            {
                if (wav_.write(chunk.data(), static_cast<int>(n)))
                    written_.fetch_add(n, std::memory_order_relaxed);
                else
                {
                    failed_.store(true, std::memory_order_relaxed);
                    active_.store(false, std::memory_order_release);  // nothing is lost silently: the UI sees `failed`
                }
            }
        }
    }
    wav_.close();
    if (wav_.failed())
        failed_.store(true, std::memory_order_relaxed);
}
}
