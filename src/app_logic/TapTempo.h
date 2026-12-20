// SPDX-License-Identifier: AGPL-3.0-only
// Tap tempo: the average of the last taps. A pause of more than two seconds starts a new series. Plain C++, no JUCE.
#pragma once
#include <algorithm>
#include <deque>

namespace sqn::app
{
class TapTempo
{
public:
    static constexpr double kMaxGapSeconds = 2.0;
    static constexpr int kMaxIntervals = 4;  // the last five taps count
    static constexpr double kMinBpm = 20.0, kMaxBpm = 300.0;

    // A tap at `nowSeconds` (any steady clock). Returns the tempo in BPM, or 0 while there is only one tap.
    double tap(double nowSeconds)
    {
        if (!taps_.empty() && (nowSeconds - taps_.back() > kMaxGapSeconds || nowSeconds <= taps_.back()))
            taps_.clear();
        taps_.push_back(nowSeconds);
        while (taps_.size() > static_cast<size_t>(kMaxIntervals) + 1)
            taps_.pop_front();
        if (taps_.size() < 2)
            return 0.0;
        const double avg = (taps_.back() - taps_.front()) / static_cast<double>(taps_.size() - 1);
        return std::clamp(60.0 / avg, kMinBpm, kMaxBpm);
    }
    void reset() { taps_.clear(); }

private:
    std::deque<double> taps_;
};
}
