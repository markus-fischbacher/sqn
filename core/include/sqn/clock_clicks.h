// SPDX-License-Identifier: AGPL-3.0-only
// The step clock that clicks: a Pitch slot that jumps and is read by an Osc or Shaper formula. The engine draws a straight
// line from one control tick to the next, so at the jump the formula runs through everything in between, within 0.67 ms.
#pragma once

#include <functional>
#include <vector>

#include "document.h"

namespace sqn {

// The numbers (1-based) of the slots whose steps click. Empty: none, or `stop` said so. Not for the audio thread: it
// compiles and plays copies of the patch in engines of its own.
std::vector<int> clockClickSlots(const Document& d, const std::function<bool()>& stop);

}  // namespace sqn
