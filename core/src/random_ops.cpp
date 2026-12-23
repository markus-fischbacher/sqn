#include "sqn/random_ops.h"

namespace sqn::rnd {
namespace {

std::array<Lorenz, kLorenzStarts> makeLorenzStarts() {
    std::array<Lorenz, kLorenzStarts> points{};
    Lorenz s{1.0, 1.0, 1.0};
    int done = 0;
    for (int j = 0; j < kLorenzStarts; ++j) {
        for (; done < 1000 + 500 * j; ++done) s = lorenzStep(s);
        points[static_cast<size_t>(j)] = s;
    }
    return points;
}

}  // namespace

const std::array<Lorenz, kLorenzStarts> kLorenzStart = makeLorenzStarts();

}  // namespace sqn::rnd
