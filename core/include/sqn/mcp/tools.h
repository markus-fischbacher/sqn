// SPDX-License-Identifier: AGPL-3.0-only
// The tool registry (spec section 5). A tool is a name, an English description, a JSON Schema and a function.
//
// The function runs on a SERVER thread. To read or change a plug-in instance it goes through ctx.hub (hub.h), which
// runs a short piece of code on the message thread; long work (a render, the dice) stays on the server thread, works on
// copies and watches ctx.cancelled.
#pragma once

#include <atomic>
#include <chrono>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sqn/json.h"
#include "sqn/mcp/hub.h"
#include "sqn/mcp/proposals.h"

namespace sqn::mcp {

// What the tools of one server share.
// save_preset cannot fill the person's folder: this many per run of the program, and it leaves this much room below the
// limit of kMaxUserPresets files.
inline constexpr int kMcpSavesPerSession = 500;
inline constexpr size_t kMcpSaveHeadroom = 100;

// The drafts a client sent, so that it need not send them again (spec 5.2): checked patch texts in memory only, few and
// small, the one used longest ago is dropped. What another token sent is not there.
inline constexpr size_t kMaxDrafts = 16, kMaxDraftBytes = 128 * 1024;
class DraftStore {
public:
    // Its random id; the same text again gives the same id. "": too large to keep (or no random bytes).
    std::string keep(std::string patch, size_t tokenKey);
    std::optional<std::string> find(const std::string& id, size_t tokenKey);

private:
    struct Draft {
        std::string id, patch;
        size_t tokenKey;
    };
    std::mutex m_;
    std::deque<Draft> items_;  // the one used last is at the back
};

struct ToolServices {
    std::filesystem::path userDir;  // the presets folder is <userDir>/Presets
    std::mutex render, dice;        // one preview and one throw at a time
    std::mutex save;                // one preset save at a time, at most one per second
    std::chrono::steady_clock::time_point lastSave{};
    std::atomic<int> saves{0};      // files written by save_preset
    DraftStore drafts;
    std::atomic<bool> basicTools{false};  // "basic tools only": only the tools marked basic are listed and called
    ProposalStore proposals;        // message thread only; last, its background work uses the mutex above
};

struct ToolContext {
    Hub& hub;
    std::function<bool()> cancelled;  // true: the server is stopping, give up
    ToolServices* services = nullptr;
    std::string client;  // the client's self-description, cleaned
    size_t tokenKey = 0;  // token.h: with which token it came
};

struct ToolResult {
    std::string structured = "{}";          // a JSON value: structuredContent, and the same text in content
    std::vector<std::string> extraContent;  // more content items as JSON objects (audio, spec 5.2)
    bool isError = false;                   // a tool error: something the model can act on
    bool badArguments = false;              // a protocol error (-32602): the request does not fit the schema
    bool internalError = false;             // -32603
    std::string errorId;                    // for the activity log
    std::string note;                       // for the activity log: a saved preset, audio sent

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
    std::function<ToolResult(const json::Value& arguments, ToolContext& ctx)> call;  // arguments passed inputSchema
    std::string example;      // arguments of the description, checked by the tests
    json::Value schema;       // inputSchema, parsed (filled by add)
    bool basic = false;       // offered when "basic tools only" is on
    std::string basicDescription;  // then instead of description, if that names a tool that is not offered; "": the same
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

// All tools of spec section 5, with the texts of core/reference/mcp_tools.json.
void addAllTools(ToolRegistry& registry);

}  // namespace sqn::mcp
