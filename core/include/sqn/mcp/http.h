// SPDX-License-Identifier: AGPL-3.0-only
// The small HTTP/1.1 subset of the MCP server (docs/SPEC-mcp-v0.1.md sections 2 and 3). Own code, no sockets, no JUCE:
// bytes in, a request or a status code out, so it can be tested and fuzzed. Strict on purpose: anything unusual is
// refused instead of interpreted (no chunked bodies, no folded headers, no bare CR or LF, one request per connection).
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sqn::mcp {

inline constexpr size_t kMaxHeaderBytes = 16 * 1024;     // request line and headers, with the empty line
inline constexpr size_t kMaxBodyBytes = 2 * 1024 * 1024; // spec 3.3
inline constexpr size_t kMaxHeaderCount = 64;

struct HttpRequest {
    std::string method, target;
    std::vector<std::pair<std::string, std::string>> headers;  // names in lower case, values trimmed
    size_t contentLength = 0;
    bool hasContentLength = false;
    std::string body;

    int count(std::string_view lowerName) const;
    const std::string* header(std::string_view lowerName) const;  // the first one, or nullptr
};

struct HttpResponse {
    int status = 200;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;  // JSON; empty: no Content-Type
};

enum class ParseState { NeedMore, Ready, Bad };
struct HeadResult {
    ParseState state = ParseState::NeedMore;
    int status = 0;        // Bad: the HTTP status to answer with
    size_t headBytes = 0;  // Ready: where the body starts in the buffer
};

// Parses request line and headers from the start of `buf`. Sizes are checked here (header bytes, declared body length).
HeadResult parseHead(std::string_view buf, HttpRequest& out);

// The bytes of a response. Always "Connection: close".
std::string serialize(const HttpResponse& r);

}  // namespace sqn::mcp
