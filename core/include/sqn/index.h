// Index helper for the -Wsign-conversion rule.
//
// Why this exists: slots, voices, knobs and samples are counted with `int` (a negative value is a valid "none" marker and
// loop arithmetic stays simple), but std::vector, std::array and pointer offsets want an unsigned size. `uz(i)` is the one
// documented place where an index becomes unsigned. A negative index is a bug at the call site: it trips the assert in
// Debug builds (in Release the cast is free and the result is the same as the implicit conversion was).
#pragma once

#include <cassert>
#include <cstddef>

namespace sqn {

[[nodiscard]] constexpr std::size_t uz(int i) noexcept {
    assert(i >= 0);
    return static_cast<std::size_t>(i);
}

}  // namespace sqn
