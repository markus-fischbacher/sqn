// SPDX-License-Identifier: AGPL-3.0-only
// The resources (spec section 6): the reference of the formula language, the meaning of a role's value and the error
// catalogue. The URIs are fixed names, not paths: nothing is read from a disk.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace sqn::mcp {

std::string resourceList();          // the member "resources":[...]
std::string resourceTemplateList();  // the member "resourceTemplates":[...]
// One content object {uri, mimeType, text}; nothing: unknown URI.
std::optional<std::string> readResource(std::string_view uri, bool basic);

}  // namespace sqn::mcp
