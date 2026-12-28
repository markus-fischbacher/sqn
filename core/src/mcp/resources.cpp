// SPDX-License-Identifier: AGPL-3.0-only
#include "resources.h"

#include "sqn/reference_catalog.h"
#include "tools_internal.h"

namespace sqn::mcp {
namespace {

struct ErrorHelp {
    const char *id, *title, *what, *remedy;
};
constexpr ErrorHelp kErrorHelp[] = {
#include "error_help.inc"
};

std::string content(std::string_view uri, const std::string& json) {
    return "{\"uri\":" + jsonString(uri) + ",\"mimeType\":\"application/json\",\"text\":" + jsonString(json) + "}";
}
std::string entry(const char* uri, const char* name, const char* description, const char* key = "uri") {
    return std::string("{\"") + key + "\":" + jsonString(uri) + ",\"name\":" + jsonString(name) + ",\"description\":" + jsonString(description) +
           ",\"mimeType\":\"application/json\"}";
}

}  // namespace

std::string resourceList() {
    return "\"resources\":[" + entry("sqn://reference", "reference", "All functions, inputs and constants of the formula language.") + "," +
           entry("sqn://roles", "roles", "What the number of a slot formula means in each role.") + "," +
           entry("sqn://preset-guide", "preset guide", "How to write and save new presets, with an example patch.") + "]";
}

std::string resourceTemplateList() {
    return "\"resourceTemplates\":[" +
           entry("sqn://reference/{name}", "reference entry", "Signature, roles, unit, range and example of one name.", "uriTemplate") + "," +
           entry("sqn://errors/{id}", "error", "Meaning and remedy of an error ID, for example SQN-P014.", "uriTemplate") + "]";
}

std::optional<std::string> readResource(std::string_view uri, bool basic) {
    if (uri == "sqn://preset-guide") return content(uri, presetGuideJson(basic));
    if (uri == "sqn://roles") {
        std::string o = "{\"roles\":[";
        bool first = true;
        for (const RoleOutputInfo& r : kRoleOutputs) {
            o += std::string(first ? "" : ",") + "{\"role\":" + jsonString(r.role) + ",\"unit\":" + jsonString(r.unitEn) +
                 ",\"range\":" + jsonString(r.rangeEn) + ",\"text\":" + jsonString(r.textEn) + "}";
            first = false;
        }
        return content(uri, o + "]}");
    }
    if (uri == "sqn://reference") {
        std::string o = "{\"entries\":[";
        for (int i = 0; i < kReferenceCatalogSize; ++i)
            o += (i ? "," : "") + std::string("{\"name\":") + jsonString(kReferenceCatalog[i].name) + ",\"signature\":" +
                 jsonString(kReferenceCatalog[i].sigEn) + ",\"short\":" + jsonString(kReferenceCatalog[i].shortEn) + "}";
        return content(uri, o + "]}");
    }
    constexpr std::string_view kEntry = "sqn://reference/", kError = "sqn://errors/";
    if (uri.substr(0, kEntry.size()) == kEntry) {
        const std::string_view name = uri.substr(kEntry.size());
        for (const ReferenceInfo& r : kReferenceCatalog)
            if (name == r.name)
                return content(uri, "{\"name\":" + jsonString(r.name) + ",\"signature\":" + jsonString(r.sigEn) + ",\"roles\":" + jsonString(r.roles) +
                                        ",\"unit\":" + jsonString(r.unitEn) + ",\"range\":" + jsonString(r.rangeEn) + ",\"what\":" +
                                        jsonString(r.whatEn) + ",\"example\":" + jsonString(r.exampleFormula) + "}");
    }
    if (uri.substr(0, kError.size()) == kError) {
        const std::string_view id = uri.substr(kError.size());
        for (const ErrorHelp& e : kErrorHelp)
            if (id == e.id)
                return content(uri, "{\"id\":" + jsonString(e.id) + ",\"title\":" + jsonString(e.title) + ",\"meaning\":" +
                                        jsonString(e.what) + ",\"remedy\":" + jsonString(e.remedy) + "}");
    }
    return std::nullopt;
}

}  // namespace sqn::mcp
