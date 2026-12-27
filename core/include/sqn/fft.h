// SPDX-License-Identifier: AGPL-3.0-only
// The one FFT of the project: the dice safety net (dice_net.cpp) and the measurements of the MCP preview use it. Twiddles
// and window come from the project's own sine, so every machine gets the same bits.
#pragma once

#include <utility>
#include <vector>

#include "sqn/math.h"

namespace sqn {

// Radix-2 FFT in place, n a power of two. `window` is the Hann window of that length.
struct Fft {
    int n;
    std::vector<double> cs, sn, window;
    explicit Fft(int size) : n(size), cs(static_cast<size_t>(size / 2)), sn(static_cast<size_t>(size / 2)), window(static_cast<size_t>(size)) {
        for (int i = 0; i < n / 2; ++i) {
            const float a = math::kTau * static_cast<float>(i) / static_cast<float>(n);
            cs[static_cast<size_t>(i)] = static_cast<double>(math::cos(a));
            sn[static_cast<size_t>(i)] = static_cast<double>(math::sin(a));
        }
        for (int i = 0; i < n; ++i)
            window[static_cast<size_t>(i)] = 0.5 - 0.5 * static_cast<double>(math::cos(math::kTau * static_cast<float>(i) / static_cast<float>(n)));
    }
    void run(std::vector<double>& re, std::vector<double>& im) const {
        for (int i = 1, j = 0; i < n; ++i) {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j |= bit;
            if (i < j) std::swap(re[static_cast<size_t>(i)], re[static_cast<size_t>(j)]), std::swap(im[static_cast<size_t>(i)], im[static_cast<size_t>(j)]);
        }
        for (int len = 2; len <= n; len <<= 1)
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < len / 2; ++k) {
                    const size_t a = static_cast<size_t>(i + k), b = a + static_cast<size_t>(len / 2), t = static_cast<size_t>(k * (n / len));
                    const double wr = cs[t], wi = -sn[t];
                    const double xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - xr, im[b] = im[a] - xi;
                    re[a] += xr, im[a] += xi;
                }
    }
};

}  // namespace sqn
