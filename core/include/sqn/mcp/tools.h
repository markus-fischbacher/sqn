// SPDX-License-Identifier: AGPL-3.0-only
// The tool registry (spec section 5). A tool is a name, an English description, a JSON Schema and a function.
//
// The function runs on a SERVER thread. To read or change a plug-in instance it goes through ctx.hub (hub.h), which
// runs a short piece of code on the message thread; long work (a render, the dice) stays on the server thread, works on
// copies and watches ctx.cancelled.
#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "sqn/json.h"
#include "sqn/mcp/hub.h"

namespace sqn::mcp {

struct ToolContext {
    Hub& hub;
    std::function<bool()> cancelled;  // true: the server is stopping, give up
};

struct ToolResult {
    std::string structured = "{}";          // a JSON value: structuredContent, and the same text in content
    std::vector<std::string> extraContent;  // more content items as JSON objects (audio, spec 5.2)
    bool isError = false;                   // a tool error: something the model can act on
    bool badArguments = false;              // a protocol error (-32602): the request does not fit the schema
    bool internalError = false;             // -32603
    std::string errorId;                    // for the activity log

    static ToolResult ok(std::string json);
    static ToolResult error(ErrorId id, std::string_view hint, std::vector<std::string> args = {});
    static ToolResult invalid(std::string message);
    // The answer for a hub call that did not end with Ok.
    static ToolResult callFailed(CallStatus s);
};

struct Tool {
    std::string name, title, description;
    std::string inputSchema;  // a JSON object (JSON Schema 2020-12, no external $ref)
    bool readOnly = false;    // readOnlyHint; every other tool counts against the change rate limit
    std::function<ToolResult(const json::Value& arguments, ToolContext& ctx)> call;
};

// Filled before the server starts, read-only afterwards.
class ToolRegistry {
public:
    bool add(Tool tool);  // false: bad or taken name, bad schema, no function
    const Tool* find(std::string_view name) const;
    const std::vector<Tool>& all() const { return tools_; }  // sorted by name, so the list is always the same

private:
    std::vector<Tool> tools_;
};

// list_instances and get_status. The other tools of the spec are the second part.
void addBasicTools(ToolRegistry& registry);

}  // namespace sqn::mcp
