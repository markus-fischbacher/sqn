// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/tools.h"

#include <algorithm>

#include "sqn/effects.h"
#include "sqn/mcp/schema.h"
#include "sqn/mcp/text.h"
#include "sqn/tags.h"
#include "tools_internal.h"

namespace sqn::mcp {

ToolResult ToolResult::ok(std::string json) {
    ToolResult r;
    r.structured = std::move(json);
    return r;
}

ToolResult ToolResult::error(ErrorId id, std::string_view hint, std::vector<std::string> args) {
    const Diagnostic d = makeDiagnostic(id, 0, 1, std::move(args));
    ToolResult r;
    r.isError = true;
    r.errorId = d.code;
    r.structured = "{\"id\":" + jsonString(d.code) + ",\"message\":" + jsonString(d.message) + ",\"hint\":" + jsonString(hint) + "}";
    return r;
}

ToolResult ToolResult::invalid(std::string message) {
    ToolResult r;
    r.badArguments = true;
    r.structured = std::move(message);
    return r;
}

ToolResult ToolResult::callFailed(CallStatus s) {
    if (s == CallStatus::UnknownInstance)
        return error(ErrorId::McpUnknownInstance, "Call list_instances now and repeat the call with its instance_id; do not ask the person.");
    if (s == CallStatus::Timeout)
        return error(ErrorId::McpPluginBusy, "Nothing was changed. The host may show a dialog; try again later.");
    ToolResult r;
    r.internalError = true;
    return r;
}

bool ToolRegistry::add(Tool tool) {
    if (tool.name.empty() || tool.name.size() > 64 || !tool.call || find(tool.name) != nullptr) return false;
    for (char c : tool.name)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    Diagnostic err;
    if (!json::parse(tool.inputSchema, tool.schema, err) || tool.schema.type != json::Value::Type::Object) return false;
    const auto at = std::lower_bound(tools_.begin(), tools_.end(), tool.name,
                                     [](const Tool& t, const std::string& n) { return t.name < n; });
    tools_.insert(at, std::move(tool));
    return true;
}

const Tool* ToolRegistry::find(std::string_view name) const {
    for (const auto& t : tools_)
        if (t.name == name) return &t;
    return nullptr;
}

namespace {

#include "tool_texts.inc"

std::string replaceAll(std::string s, std::string_view what, const std::string& with) {
    for (size_t at = s.find(what); at != std::string::npos; at = s.find(what, at + with.size())) s.replace(at, what.size(), with);
    return s;
}

std::string number(double v) {
    std::string o;
    json::writeDouble(o, v);
    return o;
}

// The names and ranges of set_setting and set_effect come from the product's own tables (spec section 8).
void settingTables(std::string& names, std::string& help, bool effects) {
    names = "[";
    for (int i = 0; i < kSettingCount; ++i) {
        const Setting s = static_cast<Setting>(i);
        if (isEffectSetting(s) != effects) continue;
        const SettingInfo& info = settingInfo(s);
        if (names.size() > 1) names += ',', help += ", ";
        names += jsonString(info.name);
        help += std::string(info.name) + " " + number(info.min) + " to " + number(info.max);
    }
    if (!effects) names += ",\"patch_name\"";
    names += "]";
}

// The tags a client may give: the product's list without the marks SQN sets itself.
std::string tagNames() {
    std::string o;
    for (const TagInfo& t : kTags)
        if (t.group != TagGroup::Mark) o += (o.empty() ? "[" : ",") + jsonString(t.id);
    return o + "]";
}

}  // namespace

const char* instructions(bool basic) { return basic ? kBasicInstructions : kInstructions; }

std::string waitingNote(const ToolContext& ctx, const char* shows) {
    if (ctx.services == nullptr || !ctx.services->basicTools) return {};
    return ",\"note\":" + jsonString(std::string("The person accepts or rejects this in the SQN window, and you cannot ask for the "
                                                "outcome: tell them, and wait for their answer before the next change. ") +
                                    shows + " then shows whether it was accepted.");
}

void addAllTools(ToolRegistry& registry) {
    std::string settings, settingsHelp, effects, effectsHelp;
    settingTables(settings, settingsHelp, false);
    settingTables(effects, effectsHelp, true);
    std::vector<std::pair<std::string_view, ToolFunction>> functions;
    addReadFunctions(functions);
    addPatchFunctions(functions);
    addLibraryFunctions(functions);
    addRenderFunctions(functions);
    for (const ToolText& t : kToolTexts) {
        Tool tool;
        tool.name = t.name;
        tool.title = t.title;
        tool.readOnly = t.readOnly;
        tool.description = replaceAll(replaceAll(t.description, "@SETTINGS_HELP@", settingsHelp), "@EFFECTS_HELP@", effectsHelp);
        tool.inputSchema = replaceAll(replaceAll(replaceAll(t.inputSchema, "\"@SETTINGS@\"", settings), "\"@EFFECTS@\"", effects), "\"@TAGS@\"", tagNames());
        tool.example = t.example;
        tool.basic = t.basic;
        tool.basicDescription = t.basicDescription;
        for (const auto& [name, function] : functions)
            if (name == tool.name) tool.call = function;
        registry.add(std::move(tool));  // (a text without a function is not offered; the tests count them)
    }
}

}  // namespace sqn::mcp
