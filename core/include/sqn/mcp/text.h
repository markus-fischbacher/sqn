// SPDX-License-Identifier: AGPL-3.0-only
// Text helpers of the MCP server: untrusted text is shortened and cleaned before it leaves the plug-in (spec 3.5),
// JSON values are written back, header values are decoded.
#pragma once

#include <string>
#include <string_view>

#include "sqn/json.h"

namespace sqn::mcp {

// Valid UTF-8 without control characters and without invisible or direction-changing characters, at most `maxBytes`
// (cut at a character border). `keepNewlines` keeps "\n".
std::string cleanText(std::string_view s, size_t maxBytes, bool keepNewlines = false);

std::string jsonString(std::string_view s);                  // a JSON string
void writeValue(std::string& out, const json::Value& v);  // numbers as they were written

// The header form "=?base64?...?=" of the Streamable HTTP transport. A value without the markers comes back as it is.
// False: the markers are there but the content is not valid base64.
bool decodeHeaderValue(std::string_view v, std::string& out);

}  // namespace sqn::mcp
