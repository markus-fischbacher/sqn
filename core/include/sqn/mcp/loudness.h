// SPDX-License-Identifier: AGPL-3.0-only
// How much louder "Klang behalten" (Session::release) makes a sound: it is played with and without the guard, offline, in
// the same situations as the loudness check of a proposal. Takes up to a few seconds: not on the message thread.
#pragma once

#include <functional>
#include <optional>

#include "sqn/document.h"

namespace sqn::mcp {

// The largest rise in LU over all situations (0 = none). Nothing if the patch does not compile or `stop` ended it early.
std::optional<double> releaseRise(const Document& d, double masterDb, const std::function<bool()>& stop, double sampleRate = 48000.0);

}  // namespace sqn::mcp
