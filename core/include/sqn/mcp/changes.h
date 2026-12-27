// SPDX-License-Identifier: AGPL-3.0-only
// What differs between two patches, for a proposal (spec section 7): computed from the patches themselves, never from the
// client's arguments, so a person cannot accept something the summary does not name. Loudness first, then removed, added
// and changed. Long texts and long lists are cut and say so.
#pragma once

#include <string>

namespace sqn {
struct Document;
}

namespace sqn::mcp {

inline constexpr size_t kSummaryText = 160;      // bytes of one value before it is cut
inline constexpr size_t kSummaryBytes = 12000;   // of the lists; what does not fit is counted in "omitted"

// Members of a JSON object, without the braces: "loudness", "removed", "added", "changed", "omitted". Never empty.
std::string changeMembers(const Document& before, const Document& after);

}  // namespace sqn::mcp
