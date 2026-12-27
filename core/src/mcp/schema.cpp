// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/schema.h"

#include <cmath>

namespace sqn::mcp {
namespace {

using Type = json::Value::Type;

bool isType(const json::Value& v, const std::string& type) {
    if (type == "object") return v.type == Type::Object;
    if (type == "array") return v.type == Type::Array;
    if (type == "string") return v.type == Type::String;
    if (type == "boolean") return v.type == Type::Bool;
    if (type == "number") return v.type == Type::Number && std::isfinite(v.asDouble());
    if (type == "integer") return v.type == Type::Number && v.text.find_first_of(".eE") == std::string::npos && v.text.size() <= 18;
    return false;
}

std::string check(const json::Value& s, const json::Value& v, const std::string& where) {
    if (const json::Value* type = s.find("type"))
        if (!isType(v, type->text)) return where + " must be of type " + type->text;
    if (const json::Value* e = s.find("enum")) {
        bool found = false;
        for (const json::Value& item : e->items) found = found || (v.type == item.type && v.text == item.text);
        if (!found) {  // say which there are: a client cannot guess them
            std::string allowed;
            for (const json::Value& item : e->items) allowed += (allowed.empty() ? "" : ", ") + item.text;
            return where + " is not one of the allowed values: " + allowed;
        }
    }
    if (v.type == Type::Number) {
        if (const json::Value* m = s.find("minimum"); m && v.asDouble() < m->asDouble()) return where + " is below " + m->text;
        if (const json::Value* m = s.find("maximum"); m && v.asDouble() > m->asDouble()) return where + " is above " + m->text;
    }
    if (v.type == Type::String)
        if (const json::Value* m = s.find("maxLength"); m && static_cast<double>(v.text.size()) > m->asDouble())
            return where + " is longer than " + m->text + " bytes";
    if (v.type == Type::Array) {
        const double n = static_cast<double>(v.items.size());
        if (const json::Value* m = s.find("minItems"); m && n < m->asDouble()) return where + " needs at least " + m->text + " items";
        if (const json::Value* m = s.find("maxItems"); m && n > m->asDouble()) return where + " takes at most " + m->text + " items";
        if (const json::Value* items = s.find("items"))
            for (const json::Value& item : v.items)
                if (std::string e = check(*items, item, "an item of " + where); !e.empty()) return e;
    }
    if (v.type == Type::Object) {
        const json::Value* props = s.find("properties");
        const json::Value* more = s.find("additionalProperties");
        for (const json::Member& m : v.members) {
            const json::Value* p = props != nullptr ? props->find(m.first) : nullptr;
            if (p == nullptr) {
                if (more != nullptr && more->type == Type::Bool && !more->boolean) {
                    // The schema's names, not the client's: they say what to send instead.
                    std::string takes;
                    if (props != nullptr)
                        for (const json::Member& known : props->members) takes += (takes.empty() ? "" : ", ") + known.first;
                    return where + " has an unknown property" + (takes.empty() ? "" : " (allowed: " + takes + ")");
                }
            } else if (std::string e = check(*p, m.second, m.first); !e.empty()) {  // the name is the schema's own
                return e;
            }
        }
        if (const json::Value* required = s.find("required"))
            for (const json::Value& r : required->items)
                if (v.find(r.text) == nullptr) return where + " lacks the property " + r.text +
                               // The two a small model likes to ask the person for (tools/local-models).
                               (r.text == "instance_id" || r.text == "revision" ? " (get it from list_instances, do not ask the person)" : "");
    }
    return {};
}

}  // namespace

std::string checkSchema(const json::Value& schema, const json::Value& value) { return check(schema, value, "arguments"); }

}  // namespace sqn::mcp
