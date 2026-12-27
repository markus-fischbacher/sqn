// SPDX-License-Identifier: AGPL-3.0-only
// The protocol of the MCP server without sockets (spec sections 2 and 3, revision 2026-07-28): an HTTP request in,
// an HTTP response out. Stateless: no session, no initialize, one JSON object per request, never a stream.
#pragma once

#include <chrono>
#include <deque>
#include <mutex>
#include <optional>
#include <string>

#include "sqn/mcp/http.h"
#include "sqn/mcp/tools.h"

namespace sqn::mcp {

inline constexpr const char* kProtocolVersion = "2026-07-28";
// Older revisions, which begin with initialize (LM Studio, 27.12.2026). The newest first: it answers a request for any other.
inline constexpr const char* kLegacyVersions[] = {"2025-11-25", "2025-06-18"};
inline constexpr size_t kMaxResponseBytes = 2 * 1024 * 1024;  // audio answers stay under 1.5 MiB (spec 5.2)

// One line of the activity log (spec section 7). Never holds the token or a request body.
struct LogEntry {
    long long unixMs = 0;
    std::string client;  // clientInfo name, cleaned; a self-description, nothing depends on it
    std::string what;    // method or tool name
    std::string error;   // "SQN-M001", ... or ""
    std::string note;    // "saved preset …", "audio sent"
    int status = 0;      // HTTP status
    int count = 1;       // refused requests of one kind are one line; unixMs is the latest
    bool change = false; // a change that happened (or a proposal): kept apart from the harmless calls
};

// At most `limit` events in any window of one second.
class RateLimiter {
public:
    explicit RateLimiter(size_t limit) : limit_(limit) {}
    bool allow(std::chrono::steady_clock::time_point now);

private:
    const size_t limit_;
    std::mutex m_;
    std::deque<std::chrono::steady_clock::time_point> seen_;
};

struct EndpointOptions {
    std::string version = "0.0.0";  // of the product, for serverInfo
    size_t requestsPerSecond = 20;
    size_t changesPerSecond = 5;
    ToolServices* services = nullptr;  // for the tools; without it, tools that need it answer with an error
};

class Endpoint {
public:
    Endpoint(Hub& hub, const ToolRegistry& tools, EndpointOptions options);

    // The checks before any processing, in the order of spec 3.2: size (parseHead), Host, Origin, token. Then the
    // rate limit and what the body must be. A value is the answer (the body is then never read); nothing: go on.
    std::optional<HttpResponse> checkHead(const HttpRequest& req, int port, const std::string& token, LogEntry& log);

    // Only for a request that passed checkHead, with the body filled in. Never throws.
    HttpResponse handle(const HttpRequest& req, const std::function<bool()>& cancelled, LogEntry& log);

private:
    HttpResponse dispatch(const HttpRequest& req, const std::function<bool()>& cancelled, LogEntry& log);

    Hub& hub_;
    const ToolRegistry& tools_;
    const EndpointOptions options_;
    RateLimiter requests_, changes_;
};

}  // namespace sqn::mcp
