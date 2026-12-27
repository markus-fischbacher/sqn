// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/http.h"

namespace sqn::mcp {

namespace {

bool isTokenChar(char c) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return true;
    return std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos;
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

HeadResult bad(int status) { return {ParseState::Bad, status, 0}; }

const char* reason(int status) {
    switch (status) {
        case 100: return "Continue";
        case 200: return "OK";
        case 202: return "Accepted";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 411: return "Length Required";
        case 413: return "Content Too Large";
        case 415: return "Unsupported Media Type";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 505: return "HTTP Version Not Supported";
        default: return "Error";
    }
}

bool parseRequestLine(std::string_view line, HttpRequest& out, int& status) {
    status = 400;
    const size_t a = line.find(' ');
    if (a == std::string_view::npos || a == 0) return false;
    const size_t b = line.find(' ', a + 1);
    if (b == std::string_view::npos || b == a + 1) return false;
    const std::string_view method = line.substr(0, a), target = line.substr(a + 1, b - a - 1), version = line.substr(b + 1);
    for (char c : method)
        if (!isTokenChar(c)) return false;
    if (target[0] != '/' && target != "*") return false;
    for (char c : target)
        if (c < 0x21 || c > 0x7e) return false;
    if (version != "HTTP/1.1") {
        if (version.substr(0, 5) == "HTTP/") status = 505;
        return false;
    }
    out.method = method;
    out.target = target;
    return true;
}

}  // namespace

int HttpRequest::count(std::string_view lowerName) const {
    int n = 0;
    for (const auto& h : headers)
        if (h.first == lowerName) ++n;
    return n;
}

const std::string* HttpRequest::header(std::string_view lowerName) const {
    for (const auto& h : headers)
        if (h.first == lowerName) return &h.second;
    return nullptr;
}

HeadResult parseHead(std::string_view buf, HttpRequest& out) {
    const size_t end = buf.substr(0, kMaxHeaderBytes).find("\r\n\r\n");
    if (end == std::string_view::npos) return buf.size() >= kMaxHeaderBytes ? bad(413) : HeadResult{};
    out = HttpRequest{};
    std::string_view head = buf.substr(0, end + 2);  // every line ends with CRLF
    bool first = true;
    while (!head.empty()) {
        const size_t eol = head.find("\r\n");
        const std::string_view line = head.substr(0, eol);
        head.remove_prefix(eol + 2);
        for (char c : line) {  // no control characters except tab: also catches bare CR, bare LF and NUL
            const auto u = static_cast<unsigned char>(c);
            if ((u < 0x20 && c != '\t') || u == 0x7f) return bad(400);
        }
        if (first) {
            int status = 400;
            if (!parseRequestLine(line, out, status)) return bad(status);
            first = false;
            continue;
        }
        const size_t colon = line.find(':');
        if (colon == std::string_view::npos || colon == 0) return bad(400);
        std::string name;
        name.reserve(colon);
        for (char c : line.substr(0, colon)) {
            if (!isTokenChar(c)) return bad(400);  // also: folded lines and space before the colon
            name.push_back(lower(c));
        }
        std::string_view value = line.substr(colon + 1);
        while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
        while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.remove_suffix(1);
        if (out.headers.size() >= kMaxHeaderCount) return bad(413);
        out.headers.emplace_back(std::move(name), std::string(value));
    }
    if (first) return bad(400);
    // Message framing: only one Content-Length, never Transfer-Encoding (no request smuggling, no unbounded body).
    if (out.count("transfer-encoding") != 0 || out.count("content-length") > 1) return bad(400);
    if (const std::string* cl = out.header("content-length")) {
        if (cl->empty()) return bad(400);
        size_t n = 0;
        for (char c : *cl) {
            if (c < '0' || c > '9') return bad(400);
            n = n * 10 + static_cast<size_t>(c - '0');
            if (n > kMaxBodyBytes) return bad(413);
        }
        out.contentLength = n;
        out.hasContentLength = true;
    }
    return {ParseState::Ready, 0, end + 4};
}

std::string serialize(const HttpResponse& r) {
    std::string o = "HTTP/1.1 " + std::to_string(r.status) + " " + reason(r.status) + "\r\n";
    for (const auto& h : r.headers) o += h.first + ": " + h.second + "\r\n";
    if (!r.body.empty()) o += "Content-Type: application/json\r\n";
    o += "Content-Length: " + std::to_string(r.body.size()) + "\r\nConnection: close\r\n\r\n";
    o += r.body;
    return o;
}

}  // namespace sqn::mcp
