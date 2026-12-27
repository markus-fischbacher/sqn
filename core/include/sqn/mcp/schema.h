// SPDX-License-Identifier: AGPL-3.0-only
// The small part of JSON Schema that the tool schemas use. Every call is checked against the tool's inputSchema before
// the tool sees it: type, properties, required, additionalProperties, items, minItems, maxItems, minimum, maximum,
// maxLength (bytes), enum (strings). An empty schema takes anything.
#pragma once

#include <string>

#include "sqn/json.h"

namespace sqn::mcp {

// "" if `value` fits; else one English sentence. It names only the schema's own names, never the client's text.
std::string checkSchema(const json::Value& schema, const json::Value& value);

}  // namespace sqn::mcp
