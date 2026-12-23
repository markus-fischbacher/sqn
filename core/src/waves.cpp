#include "sqn/waves.h"

#include <vector>

#include "sqn/math.h"

namespace sqn::waves {

// Sums of the series with 4096 sine values, so a table costs only lookups, products and sums:
//   saw: (2 / pi)   * sum n = 1..N   (-1)^(n+1)     * s(n) * sin(2 pi n ph) / n
//   tri: (8 / pi^2) * sum odd n <= N (-1)^((n-1)/2) * s(n) * sin(2 pi n ph) / n^2
// Order (binding for the bits): c = (sign * s(n)) / n (or / (n * n)), sum += c * sine in rising n, then factor * sum.
void build(Tables& t, DampingRule rule) {
    std::vector<double> sine(kSize), saw(kSize), tri(kSize);
    for (int k = 0; k < kSize; ++k) sine[static_cast<size_t>(k)] = math::sinTurnD(static_cast<double>(k) / kSize);
    for (int step = 0; step < kSteps; ++step) {
        const int N = kHarmonics[static_cast<size_t>(step)];
        const int n0 = rule(N);
        saw.assign(kSize, 0.0);
        tri.assign(kSize, 0.0);
        for (int n = 1; n <= N; ++n) {
            double s = 1.0;
            if (n > n0) {
                const double turns = static_cast<double>(n - n0) / static_cast<double>(2 * (N + 1 - n0));  // a / (2 pi)
                s = math::sinTurnD(turns) / (math::kTauD * turns);
            }
            const double c = ((n & 1) ? s : -s) / static_cast<double>(n);
            for (int k = 0; k < kSize; ++k) saw[static_cast<size_t>(k)] += c * sine[static_cast<size_t>((n * k) & (kSize - 1))];
            if (n & 1) {
                const double c3 = (((n - 1) / 2) & 1 ? -s : s) / static_cast<double>(n * n);
                for (int k = 0; k < kSize; ++k) tri[static_cast<size_t>(k)] += c3 * sine[static_cast<size_t>((n * k) & (kSize - 1))];
            }
        }
        for (int k = 0; k < kSize; ++k) {
            t.saw[step][k] = static_cast<float>((2.0 / math::kPiD) * saw[static_cast<size_t>(k)]);
            t.tri[step][k] = static_cast<float>((8.0 / (math::kPiD * math::kPiD)) * tri[static_cast<size_t>(k)]);
        }
    }
    int i = 0;
    for (int n = 0; n <= kMaxHarmonics; ++n) {
        while (i + 1 < kSteps && kHarmonics[static_cast<size_t>(i) + 1] <= n) ++i;
        t.step[n] = static_cast<uint8_t>(i);
    }
}

const Tables& tables() {
    static const Tables* const shared = [] {
        Tables* t = new Tables;  // lives as long as the process
        build(*t, dampedAbove);
        return t;
    }();
    return *shared;
}

}  // namespace sqn::waves
