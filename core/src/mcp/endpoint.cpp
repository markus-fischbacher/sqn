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

const char* legacyVersion(std::string_view requested) {
    for (const char* v : kLegacyVersions)
        if (requested == v) return v;
    return nullptr;
}

// The older revisions name the client only in initialize. The server keeps no sessions, so the session id itself carries the name
// (a label for the person, never a right: the token is checked with every request).
constexpr std::string_view kSessionPrefix = "sqn-";

std::string sessionId(std::string_view client) {
    std::string o(kSessionPrefix);
    for (const char c : client)
        for (const int shift : {4, 0}) o += "0123456789abcdef"[(static_cast<unsigned char>(c) >> shift) & 15];
    return o;
}

std::string clientOfSession(std::string_view id) {
    if (id.substr(0, kSessionPrefix.size()) != kSessionPrefix) return {};
    id.remove_prefix(kSessionPrefix.size());
    std::string o;
    for (size_t i = 0; i + 1 < id.size(); i += 2) {
        int byte = 0;
        for (const char c : id.substr(i, 2)) {
            const size_t digit = std::string_view("0123456789abcdef").find(c);
            if (digit == std::string_view::npos) return {};
            byte = byte * 16 + static_cast<int>(digit);
        }
        o += static_cast<char>(byte);
    }
    return cleanText(o, kMaxShownName);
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
    else if (idv->type == json::Value::Type::Number && idv->text.size() <= kMaxIdChars && idv->text.find_first_of(".eE") == std::string::npos)
        id = idv->text;
    else
        return rpcError(400, {}, kInvalidRequest, "Invalid request id");

    // Read once, so that one answer is of one kind.
    const bool basic = options_.services != nullptr && options_.services->basicTools;
    const json::Value* params = object(msg.find("params"));
    const auto unsupported = [&id](const std::string& requested) {
        return rpcError(400, id, kUnsupportedVersion, "Unsupported protocol version",
                        std::string("{\"supported\":[\"") + kProtocolVersion + "\"],\"requested\":" +
                            jsonString(cleanText(requested, kMaxShownName)) + "}");
    };
    const auto one = [&req](std::string_view name) { return req.count(name) == 1 ? req.header(name) : nullptr; };
    if (method->text == "initialize") {  // a client of an older revision; it decides whether our answer suits it
        const json::Value* v = params != nullptr ? string(params->find("protocolVersion")) : nullptr;
        if (v == nullptr) return rpcError(400, id, kInvalidParams, "params.protocolVersion is required");
        if (const json::Value* info = object(params->find("clientInfo")))
            if (const json::Value* name = string(info->find("name"))) log.client = cleanText(name->text, kMaxShownName);
        const char* speak = legacyVersion(v->text);
        HttpResponse r{200, {}, "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{\"protocolVersion\":" +
                                    jsonString(speak != nullptr ? speak : kLegacyVersions[0]) +
                                    ",\"capabilities\":{\"tools\":{},\"resources\":{}},\"serverInfo\":{\"name\":\"Sine Qua Non\",\"version\":" +
                                    jsonString(options_.version) + "},\"instructions\":" + jsonString(instructions(basic)) + "}}"};
        r.headers.emplace_back("Mcp-Session-Id", sessionId(log.client));
        return r;
    }

    const json::Value* meta = params != nullptr ? object(params->find("_meta")) : nullptr;
    const json::Value* metaVersion = meta != nullptr ? string(meta->find("io.modelcontextprotocol/protocolVersion")) : nullptr;
    const std::string* h = one("mcp-protocol-version");
    const bool legacy = metaVersion == nullptr && h != nullptr && legacyVersion(*h) != nullptr;
    if (legacy) {
        if (const std::string* session = one("mcp-session-id")) log.client = clientOfSession(*session);
        if (method->text == "ping") return {200, {}, "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{}}"};
        if (params == nullptr) {
            static const json::Value none = [] {
                json::Value v;
                v.type = json::Value::Type::Object;
                return v;
            }();
            params = &none;
        }
    } else if (metaVersion == nullptr || object(meta->find("io.modelcontextprotocol/clientCapabilities")) == nullptr)
        return rpcError(400, id, kInvalidParams, "Missing _meta: protocolVersion and clientCapabilities are required");
    if (const json::Value* info = legacy ? nullptr : object(meta->find("io.modelcontextprotocol/clientInfo")))
        if (const json::Value* name = string(info->find("name"))) log.client = cleanText(name->text, kMaxShownName);

    const auto mismatch = [&id](std::string_view header) {
        return rpcError(400, id, kHeaderMismatch, "Header mismatch: " + std::string(header) + " is missing or differs from the body");
    };
    if (!legacy) {
        if (h == nullptr || *h != metaVersion->text) return mismatch("MCP-Protocol-Version");
        if (metaVersion->text != kProtocolVersion) return unsupported(metaVersion->text);
        h = one("mcp-method");
        if (h == nullptr || *h != method->text) return mismatch("Mcp-Method");
    }
    const auto named = [&](const json::Value& v) {  // Mcp-Name repeats the name or uri; the older revisions have no such header
        std::string decoded;
        const std::string* n = one("mcp-name");
        return legacy || (n != nullptr && decodeHeaderValue(*n, decoded) && decoded == v.text);
    };

    const auto result = [&](std::string body) {
        if (legacy) return HttpResponse{200, {}, "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{" + body + "}}"};
        std::string o = "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":{\"resultType\":\"complete\"," + body +
                        ",\"_meta\":{\"io.modelcontextprotocol/serverInfo\":{\"name\":\"Sine Qua Non\",\"version\":" +
                        jsonString(options_.version) + "}}}}";
        return HttpResponse{200, {}, std::move(o)};
    };
    // The lists can change with an update of the plug-in while the client runs: ttlMs 0.
    const std::string kCache = legacy ? "" : ",\"ttlMs\":0,\"cacheScope\":\"private\"";

    if (method->text == "server/discover" && !legacy)
        return result(std::string("\"supportedVersions\":[\"") + kProtocolVersion + "\"],\"capabilities\":{\"tools\":{},\"resources\":{}}," +
                      "\"instructions\":" + jsonString(instructions(basic)) + kCache);

    if (method->text == "tools/list") {
        std::string o = "\"tools\":[";
        bool first = true;
        for (const Tool& t : tools_.all()) {
            if (basic && !t.basic) continue;
            if (!first) o += ',';
            first = false;
            const std::string& description = basic && !t.basicDescription.empty() ? t.basicDescription : t.description;
            o += "{\"name\":" + jsonString(t.name) + ",\"title\":" + jsonString(t.title) + ",\"description\":" + jsonString(description) +
                 ",\"inputSchema\":" + t.inputSchema;
            if (t.readOnly) o += ",\"annotations\":{\"readOnlyHint\":true}";
            o += '}';
        }
        return result(o + "]" + kCache);
    }

    if (method->text == "resources/list") return result(resourceList() + kCache);
    if (method->text == "resources/templates/list") return result(resourceTemplateList() + kCache);
    if (method->text == "resources/read") {
        const json::Value* uri = string(params->find("uri"));
        if (uri == nullptr) return rpcError(200, id, kInvalidParams, "params.uri is required");
        if (!named(*uri)) return mismatch("Mcp-Name");
        log.what = cleanText(uri->text, kMaxShownName);
        const std::optional<std::string> contents = readResource(uri->text, basic);
        if (!contents) return rpcError(200, id, kInvalidParams, "Unknown resource");
        return result("\"contents\":[" + *contents + "]" + kCache);
    }

    // In the older revisions a 404 means that the session is over, so there it is 200. Also subscriptions/listen: we offer no change notifications (spec 2.1, O2).
    if (method->text != "tools/call") return rpcError(legacy ? 200 : 404, id, kMethodNotFound, "Method not found");

    const json::Value* name = string(params->find("name"));
    if (name == nullptr) return rpcError(200, id, kInvalidParams, "params.name is required");
    if (!named(*name)) return mismatch("Mcp-Name");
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
    const auto content = [](const ToolResult& t) {
        std::string o = "\"content\":[{\"type\":\"text\",\"text\":" + jsonString(t.structured) + "}";
        for (const auto& item : t.extraContent) o += "," + item;
        o += "],\"structuredContent\":" + t.structured + ",\"isError\":" + (t.isError ? "true" : "false");
        return o;
    };
    if (basic && !tool->basic) {  // hidden from the list, but a client may still hold the old one
        const ToolResult no = toolError(
            ErrorId::McpToolOff,
            std::string("The person switched on \"Basic tools only\" (German: \"Nur Grundwerkzeuge\") on the AI access page of SQN. "
                        "Use only the tools of tools/list, or ask them to switch it off.") +
                (tool->name == "get_proposal" ? " Whether a waiting change was accepted shows in get_patch or list_presets." : ""));
        log.error = no.errorId;
        return result(content(no));
    }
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
    HttpResponse answer = result(content(r));
    // A long page of list_presets with long names and tags does not fit (the largest patch does). Only reading tools: a
    // change has happened and must not be reported as refused.
    if (answer.body.size() > kMaxResponseBytes && tool->readOnly) {
        const ToolResult no = toolError(ErrorId::McpTooLarge,
                                        "Your request was fine, but the answer would be larger than 2 MiB. Ask for less: a smaller "
                                        "limit or a text filter for list_presets. Do not repeat the same call.");
        log.error = no.errorId;
        return result(content(no));
    }
    return answer;
}

}  // namespace sqn::mcp
