// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/endpoint.h"

#include "sqn/mcp/schema.h"
#include "sqn/mcp/text.h"
#include "resources.h"
#include "tools_internal.h"
#include "sqn/mcp/token.h"

namespace sqn::mcp {

namespace {

constexpr int kParseError = -32700, kInvalidRequest = -32600, kMethodNotFound = -32601, kInvalidParams = -32602,
              kInternalError = -32603, kHeaderMismatch = -32020, kUnsupportedVersion = -32022;
constexpr size_t kMaxIdChars = 256, kMaxShownName = 64;

HttpResponse bare(int status) { return {status, {}, {}}; }

HttpResponse rpcError(int status, const std::string& id, int code, std::string_view message, const std::string& data = {}) {
    std::string o = "{\"jsonrpc\":\"2.0\",";
    if (!id.empty()) o += "\"id\":" + id + ",";
    o += "\"error\":{\"code\":" + std::to_string(code) + ",\"message\":" + jsonString(message);
    if (!data.empty()) o += ",\"data\":" + data;
    return {status, {}, o + "}}"};
}

const json::Value* string(const json::Value* v) { return v != nullptr && v->type == json::Value::Type::String ? v : nullptr; }
const json::Value* object(const json::Value* v) { return v != nullptr && v->type == json::Value::Type::Object ? v : nullptr; }

bool isJsonType(const std::string& contentType) {
    std::string t;
    for (char c : contentType) {
        if (c == ';') break;
        if (c != ' ' && c != '\t') t.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    }
    return t == "application/json";
}

}  // namespace

bool RateLimiter::allow(std::chrono::steady_clock::time_point now) {
    const std::lock_guard<std::mutex> l(m_);
    while (!seen_.empty() && now - seen_.front() >= std::chrono::seconds(1)) seen_.pop_front();
    if (seen_.size() >= limit_) return false;
    seen_.push_back(now);
    return true;
}

Endpoint::Endpoint(Hub& hub, const ToolRegistry& tools, EndpointOptions options)
    : hub_(hub), tools_(tools), options_(std::move(options)), requests_(options_.requestsPerSecond),
      changes_(options_.changesPerSecond) {}

std::optional<HttpResponse> Endpoint::checkHead(const HttpRequest& req, int port, const std::string& token, LogEntry& log) {
    const auto refuse = [&log](int status, ErrorId id) {
        log.error = errorInfo(id).code;
        return bare(status);
    };
    const std::string* host = req.header("host");
    const std::string p = std::to_string(port);
    // Not "localhost": it may mean [::1], where SQN does not listen and another program can (owner, 24.12.2026).
    if (req.count("host") != 1 || *host != "127.0.0.1:" + p)
        return refuse(403, ErrorId::McpOriginOrHost);
    // Our clients are no web pages: we know no valid origin, so a browser (DNS rebinding, a local page) is always out.
    if (req.count("origin") != 0) return refuse(403, ErrorId::McpOriginOrHost);

    const std::string* auth = req.header("authorization");
    bool granted = false;
    if (req.count("authorization") == 1 && auth->size() > 7 && (auth->compare(0, 7, "Bearer ") == 0))
        granted = sameToken(std::string_view(*auth).substr(7), token);
    if (!granted) {
        HttpResponse r = refuse(401, ErrorId::McpToken);
        r.headers.emplace_back("WWW-Authenticate", "Bearer");
        return r;
    }

    // Only now, so that a stranger cannot use up the budget of the real client.
    if (!requests_.allow(std::chrono::steady_clock::now())) {
        HttpResponse r = refuse(429, ErrorId::McpTooMany);
        r.headers.emplace_back("Retry-After", "1");
        return r;
    }
    if (req.method != "POST") {  // GET, DELETE and OPTIONS (no CORS)
        HttpResponse r = bare(405);
        r.headers.emplace_back("Allow", "POST");
        return r;
    }
    if (req.target != "/mcp") return bare(404);
    if (req.count("content-type") != 1 || !isJsonType(*req.header("content-type"))) return bare(415);
    if (!req.hasContentLength) return bare(411);
    return std::nullopt;
}

HttpResponse Endpoint::handle(const HttpRequest& req, const std::function<bool()>& cancelled, LogEntry& log) {
    try {
        HttpResponse r = dispatch(req, cancelled, log);
        if (r.body.size() <= kMaxResponseBytes) return r;
    } catch (...) {
    }
    return rpcError(500, {}, kInternalError, "Internal error");
}

HttpResponse Endpoint::dispatch(const HttpRequest& req, const std::function<bool()>& cancelled, LogEntry& log) {
    json::Value msg;
    Diagnostic parseError;
    if (!json::parse(req.body, msg, parseError)) return rpcError(400, {}, kParseError, "Parse error");
    if (msg.type != json::Value::Type::Object) return rpcError(400, {}, kInvalidRequest, "Invalid request");
    const json::Value *version = string(msg.find("jsonrpc")), *method = string(msg.find("method")), *idv = msg.find("id");
    if (version == nullptr || version->text != "2.0" || method == nullptr)
        return rpcError(400, {}, kInvalidRequest, "Invalid request");
    log.what = cleanText(method->text, kMaxShownName);
    if (idv == nullptr) return bare(202);  // a notification: this revision defines none for us, nothing to do

    std::string id;
    if (idv->type == json::Value::Type::String && idv->text.size() <= kMaxIdChars)
        id = jsonString(idv->text);
    else if (idv->type == json::Value::Type::Number && idv->text.find_first_of(".eE") == std::string::npos)
        id = idv->text;
    else
        return rpcError(400, {}, kInvalidRequest, "Invalid request id");

    const json::Value* params = object(msg.find("params"));
    const auto unsupported = [&id](const std::string& requested) {
        return rpcError(400, id, kUnsupportedVersion, "Unsupported protocol version",
                        std::string("{\"supported\":[\"") + kProtocolVersion + "\"],\"requested\":" +
                            jsonString(cleanText(requested, kMaxShownName)) + "}");
    };
    if (method->text == "initialize") {  // a client of an older revision: say which one we speak
        const json::Value* v = params != nullptr ? string(params->find("protocolVersion")) : nullptr;
        return unsupported(v != nullptr ? v->text : "");
    }

    const json::Value* meta = params != nullptr ? object(params->find("_meta")) : nullptr;
    const json::Value* metaVersion = meta != nullptr ? string(meta->find("io.modelcontextprotocol/protocolVersion")) : nullptr;
    if (metaVersion == nullptr || object(meta->find("io.modelcontextprotocol/clientCapabilities")) == nullptr)
        return rpcError(400, id, kInvalidParams, "Missing _meta: protocolVersion and clientCapabilities are required");
    if (const json::Value* info = object(meta->find("io.modelcontextprotocol/clientInfo")))
        if (const json::Value* name = string(info->find("name"))) log.client = cleanText(name->text, kMaxShownName);

    const auto mismatch = [&id](std::string_view header) {
        return rpcError(400, id, kHeaderMismatch, "Header mismatch: " + std::string(header) + " is missing or differs from the body");
    };
    const auto one = [&req](std::string_view name) { return req.count(name) == 1 ? req.header(name) : nullptr; };
    const std::string* h = one("mcp-protocol-version");
    if (h == nullptr || *h != metaVersion->text) return mismatch("MCP-Protocol-Version");
    if (metaVersion->text != kProtocolVersion) return unsupported(metaVersion->text);
    h = one("mcp-method");
    if (h == nullptr || *h != method->text) return mismatch("Mcp-Method");

    const auto result = [&](std::string body) {
        std::string o = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{\"resultType\":\"complete\"," + body +
                        ",\"_meta\":{\"io.modelcontextprotocol/serverInfo\":{\"name\":\"Sine Qua Non\",\"version\":" +
                        jsonString(options_.version) + "}}}}";
        return HttpResponse{200, {}, std::move(o)};
    };
    // The lists can change with an update of the plug-in while the client runs: ttlMs 0.
    constexpr const char* kCache = "\"ttlMs\":0,\"cacheScope\":\"private\"";

    if (method->text == "server/discover")
        return result(std::string("\"supportedVersions\":[\"") + kProtocolVersion + "\"],\"capabilities\":{\"tools\":{},\"resources\":{}}," +
                      "\"instructions\":" + jsonString(instructions()) + "," + kCache);

    if (method->text == "tools/list") {
        std::string o = "\"tools\":[";
        for (size_t i = 0; i < tools_.all().size(); ++i) {
            const Tool& t = tools_.all()[i];
            if (i) o += ',';
            o += "{\"name\":" + jsonString(t.name) + ",\"title\":" + jsonString(t.title) + ",\"description\":" + jsonString(t.description) +
                 ",\"inputSchema\":" + t.inputSchema;
            if (t.readOnly) o += ",\"annotations\":{\"readOnlyHint\":true}";
            o += '}';
        }
        return result(o + "]," + kCache);
    }

    if (method->text == "resources/list") return result(resourceList() + "," + kCache);
    if (method->text == "resources/templates/list") return result(resourceTemplateList() + "," + kCache);
    if (method->text == "resources/read") {
        const json::Value* uri = string(params->find("uri"));
        if (uri == nullptr) return rpcError(200, id, kInvalidParams, "params.uri is required");
        h = one("mcp-name");
        std::string decoded;
        if (h == nullptr || !decodeHeaderValue(*h, decoded) || decoded != uri->text) return mismatch("Mcp-Name");
        log.what = cleanText(uri->text, kMaxShownName);
        const std::optional<std::string> contents = readResource(uri->text);
        if (!contents) return rpcError(200, id, kInvalidParams, "Unknown resource");
        return result("\"contents\":[" + *contents + "]," + kCache);
    }

    // Also subscriptions/listen: we offer no change notifications (spec 2.1, O2).
    if (method->text != "tools/call") return rpcError(404, id, kMethodNotFound, "Method not found");

    const json::Value* name = string(params->find("name"));
    if (name == nullptr) return rpcError(200, id, kInvalidParams, "params.name is required");
    h = one("mcp-name");
    std::string decoded;
    if (h == nullptr || !decodeHeaderValue(*h, decoded) || decoded != name->text) return mismatch("Mcp-Name");
    const Tool* tool = tools_.find(name->text);
    log.what = cleanText(name->text, kMaxShownName);
    if (tool == nullptr) return rpcError(200, id, kInvalidParams, "Unknown tool: " + log.what);
    static const json::Value noArguments = [] {
        json::Value v;
        v.type = json::Value::Type::Object;
        return v;
    }();
    const json::Value* args = params->find("arguments");
    if (args != nullptr && args->type != json::Value::Type::Object)
        return rpcError(200, id, kInvalidParams, "params.arguments must be an object");
    if (!tool->readOnly && !changes_.allow(std::chrono::steady_clock::now())) {
        log.error = errorInfo(ErrorId::McpTooMany).code;
        HttpResponse r = bare(429);
        r.headers.emplace_back("Retry-After", "1");
        return r;
    }

    const json::Value& arguments = args != nullptr ? *args : noArguments;
    if (const std::string wrong = checkSchema(tool->schema, arguments); !wrong.empty()) return rpcError(200, id, kInvalidParams, wrong);
    const std::string* auth = req.header("authorization");  // checked in checkHead
    ToolContext ctx{hub_, cancelled, options_.services, log.client, auth != nullptr && auth->size() > 7 ? tokenKey(std::string_view(*auth).substr(7)) : 0};
    const ToolResult r = tool->call(arguments, ctx);
    log.error = r.errorId;
    log.note = r.note;
    log.change = !tool->readOnly && !r.isError && !r.badArguments && !r.internalError;
    if (r.badArguments) return rpcError(200, id, kInvalidParams, r.structured);
    if (r.internalError) return rpcError(200, id, kInternalError, "Internal error");
    std::string o = "\"content\":[{\"type\":\"text\",\"text\":" + jsonString(r.structured) + "}";
    for (const auto& item : r.extraContent) o += "," + item;
    o += "],\"structuredContent\":" + r.structured + ",\"isError\":" + (r.isError ? "true" : "false");
    return result(std::move(o));
}

}  // namespace sqn::mcp
