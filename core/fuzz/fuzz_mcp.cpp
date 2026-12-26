// Fuzzing the HTTP and JSON-RPC parsers of the MCP server (SPEC-mcp 3.6): the bytes of a connection are untrusted.
// Checked: no crash or undefined behaviour (sanitizers), every answer is a known status, a body is valid JSON.
// Input format (libFuzzer and crash files): byte 0 config, the rest is the payload.
//   bit 0 = 0: the payload is the whole request as it arrives on the socket.
//   bit 0 = 1: the payload is the body of a request that passed the checks; bits 1-3 pick the Mcp-Method header.
//   bit 5 = 1: the payload is one byte that picks a tool, then the text of its arguments. An instance is there
//              (confirmation mode off), "@ID@" and "@REV@" in the text become its id and revision. Checked besides:
//              the limiter stays as it was. Long work is cancelled at once, and no file can be written.
// With SQN_FUZZ_MAIN: a deterministic seeded run for ctest (sqn_mcp_fuzz_run [--seed N] [--scale PERCENT]).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <string>

#include "sqn/mcp/endpoint.h"
#include "sqn/mcp/text.h"
#include "sqn/patches.h"

using namespace sqn;
using namespace sqn::mcp;

namespace {

constexpr int kPort = 47800;
const std::string kToken(64, 'a');
const char* const kMethods[] = {"server/discover", "tools/list", "tools/call", "initialize",
                                "resources/read", "subscriptions/listen", "", "tools/call"};

void require(bool ok, const char* what) {
    if (ok) return;
    std::printf("mcp fuzz: %s\n", what);
    std::abort();
}

void checkResponse(const HttpResponse& r) {
    const int known[] = {200, 202, 400, 401, 403, 404, 405, 411, 413, 415, 429, 500, 505};
    bool found = false;
    for (int s : known) found = found || s == r.status;
    require(found, "unknown status");
    if (r.body.empty()) return;
    json::Value v;
    Diagnostic err;
    // Ids and echoed text must never break the answer. (Too deep or too many values cannot happen: we write it.)
    require(json::parse(r.body, v, err), "answer is not JSON");
}

// One instance and the way to it, for the fuzzing of tool arguments.
struct Instance : InstanceHost {
    Session s;
    Hub hub;
    ToolServices services;
    std::string id;
    Instance() {
        s.load(initDocument());
        services.userDir = "/dev/null/sqn-mcp-fuzz";
        id = hub.add(*this);
    }
    Session& session() override { return s; }
    std::string displayName() override { return "fuzz"; }
    bool confirmRequired() override { return false; }
};

void replace(std::string& in, const std::string& what, const std::string& with) {
    for (size_t at = in.find(what); at != std::string::npos; at = in.find(what, at + with.size())) in.replace(at, what.size(), with);
}

void oneTool(const ToolRegistry& tools, std::string payload) {
    static Instance instance;
    if (payload.empty()) return;
    const Tool& tool = tools.all()[static_cast<unsigned char>(payload[0]) % tools.all().size()];
    payload.erase(0, 1);
    replace(payload, "@ID@", instance.id);
    replace(payload, "@REV@", std::to_string(instance.s.contentRevision()));
    EndpointOptions o;
    o.requestsPerSecond = o.changesPerSecond = 1u << 30;
    o.services = &instance.services;
    Endpoint endpoint(instance.hub, tools, o);
    HttpRequest req;
    req.method = "POST";
    req.target = "/mcp";
    req.headers = {{"mcp-protocol-version", kProtocolVersion}, {"mcp-method", "tools/call"}, {"mcp-name", tool.name}};
    req.body = R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":")" + tool.name + R"(","arguments":)" + payload +
               R"(,"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}})";
    const double limiter = instance.s.document().setting(Setting::Limiter);
    auto f = std::async(std::launch::async, [&] {
        LogEntry log;
        return endpoint.handle(req, [] { return true; }, log);
    });
    while (f.wait_for(std::chrono::microseconds(50)) != std::future_status::ready) instance.hub.service();
    checkResponse(f.get());
    require(instance.s.document().setting(Setting::Limiter) == limiter, "a tool changed the limiter");
}

void one(const uint8_t* data, size_t size) {
    if (size < 1) return;
    static Hub hub(std::chrono::milliseconds(0));  // no message thread: calls to instances time out at once
    static ToolRegistry tools = [] {
        ToolRegistry t;
        addAllTools(t);
        return t;
    }();
    EndpointOptions o;
    o.requestsPerSecond = o.changesPerSecond = 1u << 30;
    if ((data[0] & 32) != 0) {
        oneTool(tools, std::string(reinterpret_cast<const char*>(data) + 1, size - 1));
        return;
    }
    Endpoint endpoint(hub, tools, o);
    const std::string payload(reinterpret_cast<const char*>(data) + 1, size - 1);
    LogEntry log;
    HttpRequest req;
    if ((data[0] & 1) == 0) {
        const HeadResult h = parseHead(payload, req);
        if (h.state == ParseState::NeedMore) return;
        if (h.state == ParseState::Bad) {
            checkResponse({h.status, {}, {}});
            return;
        }
        require(h.headBytes <= payload.size() && req.contentLength <= kMaxBodyBytes, "head result out of range");
        if (auto refused = endpoint.checkHead(req, kPort, kToken, log)) {
            checkResponse(*refused);
            return;
        }
        req.body = payload.substr(h.headBytes, req.contentLength);
    } else {
        req.method = "POST";
        req.target = "/mcp";
        req.body = payload;
        const std::string method = kMethods[(data[0] >> 1) & 7];
        req.headers = {{"mcp-protocol-version", kProtocolVersion}, {"mcp-method", method},
                       {"mcp-name", (data[0] & 16) ? "=?base64?Z2V0X3N0YXR1cw==?=" : "list_instances"}};
        if ((data[0] & 64) != 0)  // the older revisions; the end of the payload doubles as the session id
            req.headers = {{"mcp-protocol-version", kLegacyVersions[data[0] >> 7]},
                           {"mcp-session-id", "sqn-" + payload.substr(payload.size() - std::min<size_t>(payload.size(), 40))}};
    }
    checkResponse(endpoint.handle(req, [] { return true; }, log));
    std::string decoded;
    (void)decodeHeaderValue(payload, decoded);
    (void)cleanText(payload, 64);
}

}  // namespace

#ifndef SQN_FUZZ_MAIN
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size <= kMaxHeaderBytes + 4096) one(data, size);
    return 0;
}
#else
namespace {

struct Rng {
    uint64_t s;
    uint32_t next(uint32_t n) {  // xorshift, the same inputs on every machine
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return static_cast<uint32_t>(s % n);
    }
};

std::string body(const std::string& method, const std::string& params) {
    return R"({"jsonrpc":"2.0","id":1,"method":")" + method + R"(","params":{)" + params +
           R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}})";
}

std::string mutate(std::string s, Rng& r) {
    static const char* const kPieces[] = {"\r\n", "\r", "\n", " ", ":", "{", "}", "[", "]", "\"", "\\", ",", "-1", "1e999",
                                          "null", "Content-Length: 5\r\n", "Transfer-Encoding: chunked\r\n", "=?base64?",
                                          "?=", "\xF3\xA0\x80\x81", "\xff", "Origin: x\r\n", "999999999999999999"};
    for (uint32_t k = r.next(6) + 1; k > 0; --k) {
        const uint32_t at = s.empty() ? 0 : r.next(static_cast<uint32_t>(s.size()));
        switch (r.next(5)) {
            case 0: s.insert(at, kPieces[r.next(static_cast<uint32_t>(std::size(kPieces)))]); break;
            case 1: if (!s.empty()) s.erase(at, r.next(8) + 1); break;
            case 2: if (!s.empty()) s[at] = static_cast<char>(r.next(256)); break;
            case 3: s.insert(at, s.substr(at, r.next(64))); break;
            default: s.resize(at); break;
        }
    }
    return s;
}

}  // namespace

int main(int argc, char** argv) {
    uint64_t seed = 1;
    long scale = 100;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (std::strcmp(argv[i], "--seed") == 0) seed = std::strtoull(argv[i + 1], nullptr, 10);
        if (std::strcmp(argv[i], "--scale") == 0) scale = std::strtol(argv[i + 1], nullptr, 10);
    }
    Rng r{seed * 0x9E3779B97F4A7C15ull + 1};
    const std::string bodies[] = {body("server/discover", ""), body("tools/list", ""),
                                  body("tools/call", R"("name":"list_instances","arguments":{},)"),
                                  body("tools/call", R"("name":"get_status","arguments":{"instance_id":"x"},)"),
                                  body("initialize", R"("protocolVersion":"2025-11-25",)")};
    long runs = 0;
    const auto feed = [&runs](uint8_t cfg, const std::string& payload) {
        std::string in(1, static_cast<char>(cfg));
        in += payload;
        one(reinterpret_cast<const uint8_t*>(in.data()), in.size());
        ++runs;
    };
    // Limits: deep and huge inputs.
    feed(1, std::string(100000, '['));
    feed(1, "{\"a\":" + std::string(100000, '1') + "}");
    feed(0, "POST /mcp HTTP/1.1\r\n" + std::string(20000, 'a'));
    feed(0, "");
    for (long i = 0; i < 20000 * scale / 100; ++i) {
        const uint32_t which = r.next(5);
        const uint8_t method = static_cast<uint8_t>(which == 0 ? 0 : which == 1 ? 1 : which == 4 ? 3 : 2);
        const uint8_t cfg = static_cast<uint8_t>(1 | (method << 1) | (which == 3 ? 16 : 0));
        feed(cfg, mutate(bodies[which], r));
        std::string plain = bodies[which];  // as the older revisions send it: without the version in _meta
        replace(plain, R"("io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{})", "");
        feed(static_cast<uint8_t>(cfg | 64 | (i % 2 != 0 ? 128 : 0)), mutate(plain, r));
        std::string head = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:47800\r\nAuthorization: Bearer " + kToken +
                           "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(bodies[which].size()) +
                           "\r\nMCP-Protocol-Version: 2026-07-28\r\nMcp-Method: " + kMethods[method] +
                           "\r\nMcp-Name: " + (which == 3 ? "get_status" : "list_instances") + "\r\n\r\n";
        feed(0, mutate(head + bodies[which], r));
        std::string garbage(r.next(200), '\0');
        for (char& c : garbage) c = static_cast<char>(r.next(256));
        feed(static_cast<uint8_t>(r.next(32)), garbage);
    }
    // The arguments of every tool: its own example, then damaged copies of it.
    ToolRegistry registry;
    addAllTools(registry);
    for (size_t t = 0; t < registry.all().size(); ++t) {
        std::string example = registry.all()[t].example;
        replace(example, "0123456789abcdef0123456789abcdef", "@ID@");
        replace(example, "\"revision\": 3", "\"revision\": @REV@");
        replace(example, "\"revision\":3", "\"revision\":@REV@");
        const std::string tool(1, static_cast<char>(t));
        feed(32, tool + example);
        for (long i = 0; i < 200 * scale / 100; ++i) feed(32, tool + mutate(example, r));
    }
    std::printf("mcp fuzz: %ld inputs, seed %llu, no violation\n", runs, static_cast<unsigned long long>(seed));
    return 0;
}
#endif
