// SPDX-License-Identifier: AGPL-3.0-only
// The reading tools: list_instances, get_status, get_patch, validate_formula, get_proposal, get_reference.
#include <cstring>

#include "sqn/patch_file.h"
#include "sqn/reference_catalog.h"
#include "tools_internal.h"

namespace sqn::mcp {
namespace {

void writeDiagnostics(std::string& o, const std::vector<Diagnostic>& list) {
    o += '[';
    for (size_t i = 0; i < list.size() && i < kMaxListed; ++i) o += (i ? "," : "") + diagnosticJson(list[i]);
    o += ']';
}

ToolResult listInstances(const json::Value&, ToolContext& ctx) {
    std::string o = "{\"instances\":[";
    const CallStatus s = ctx.hub.onAll([&o](const std::vector<HostRef>& hosts) {
        for (size_t i = 0; i < hosts.size(); ++i) {
            if (i) o += ',';
            o += "{\"instance_id\":" + jsonString(hosts[i].id) + ",\"revision\":" + std::to_string(hosts[i].host->session().contentRevision()) +
                 ",\"untrusted\":{\"name\":" + quoteClean(hosts[i].host->displayName()) + "}}";
        }
    });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);
    return ToolResult::ok(o + "]}");
}

ToolResult getStatus(const json::Value& args, ToolContext& ctx) {
    const std::string id = textArg(args, "instance_id");
    std::string o;
    const CallStatus s = ctx.hub.onInstance(id, [&](InstanceHost& host) {
        const Session& session = host.session();
        const CompileStatus& st = session.status();
        o = "{\"instance_id\":" + jsonString(id) + ",\"revision\":" + std::to_string(session.contentRevision()) +
            ",\"published\":" + (st.published ? "true" : "false") + ",\"slots\":[";
        for (size_t i = 0; i < st.slots.size() && i < kMaxListed; ++i) {
            if (i) o += ',';
            o += "{\"slot_id\":" + std::to_string(st.slots[i].slot) +
                 ",\"using_last_good\":" + (st.slots[i].usingFallback ? "true" : "false") + ",\"errors\":";
            writeDiagnostics(o, st.slots[i].errors);
            o += '}';
        }
        o += "],\"patch_errors\":";
        writeDiagnostics(o, st.patch);
        o += ",\"cost\":{\"ns_per_voice_sample\":" + numberJson(st.cost.costPerVoice) + ",\"max_voices\":" + std::to_string(st.cost.maxVoices) +
             ",\"limited\":" + (st.cost.limited ? "true" : "false") +
             "},\"polyphony\":" + numberJson(session.document().setting(Setting::Polyphony)) + "}";
    });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);
    return ToolResult::ok(std::move(o));
}

ToolResult getPatch(const json::Value& args, ToolContext& ctx) {
    std::string bytes;
    uint64_t revision = 0;
    const CallStatus s = ctx.hub.onInstance(textArg(args, "instance_id"), [&](InstanceHost& host) {
        revision = host.session().contentRevision();
        if (args.find("if_revision") == nullptr || static_cast<uint64_t>(intArg(args, "if_revision")) != revision)
            bytes = serializePatch(host.session().document());
    });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);
    const std::string head = "{\"revision\":" + std::to_string(revision);
    if (bytes.empty()) return ToolResult::ok(head + ",\"unchanged\":true}");
    json::Value patch;
    Diagnostic err;
    if (!json::parse(bytes, patch, err)) return noServices();
    return ToolResult::ok(head + ",\"untrusted\":{\"patch\":" + cleanedJson(patch) + "}}");
}

ToolResult validateFormula(const json::Value& args, ToolContext& ctx) {
    ToolResult out;
    const CallStatus s = ctx.hub.onInstance(textArg(args, "instance_id"), [&](InstanceHost& host) {
        const Document& d = host.session().document();
        const SlotId slot = static_cast<SlotId>(intArg(args, "slot"));
        if (d.slotIndex(slot) < 0) {
            out = diagnosticError(makeDiagnostic(ErrorId::CmdSlotNotFound, 0, 1, {std::to_string(slot)}), "Use a slot id from get_patch.");
            return;
        }
        const Command cmd = makeFormulaEdit(d, slot, textArg(args, "text"));
        const DryRun run = dryRun(host, cmd);
        if (!run.result.ok) {
            out = run.result.errors.empty() ? noServices() : diagnosticError(run.result.errors.front(), "Nothing was changed.");
            return;
        }
        std::vector<std::pair<std::optional<uint32_t>, Diagnostic>> errors = run.fresh;
        if (!run.result.changed)  // the text that is there already: report what the slot has
            for (const SlotProblem& p : host.session().status().slots)
                if (p.slot == slot)
                    for (const Diagnostic& e : p.errors) errors.emplace_back(slot, e);
        std::string o = std::string("{\"valid\":") + (errors.empty() ? "true" : "false") + ",\"errors\":[";
        for (size_t i = 0; i < errors.size() && i < kMaxListed; ++i) o += (i ? "," : "") + diagnosticJson(errors[i].second, errors[i].first);
        Warnings w;
        for (const Diagnostic& diag : boundConstantWarnings(d, cmd)) w.add(diag);
        for (const SlotProblem& p : run.status.warnings)
            if (p.slot == slot)
                for (const Diagnostic& diag : p.errors) w.add(diag);
        out = ToolResult::ok(o + "],\"warnings\":" + w.json() + "}");
    });
    return s == CallStatus::Ok ? out : ToolResult::callFailed(s);
}

ToolResult getProposal(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    ToolResult out;
    const std::string instance = textArg(args, "instance_id");
    const CallStatus s = ctx.hub.onInstance(instance, [&](InstanceHost&) {
        const auto p = ctx.services->proposals.get(instance, textArg(args, "proposal_id"));
        if (!p) {
            out = toolError(ErrorId::McpProposalGone, "There is no such proposal. Propose the change again.");
        } else if (p->state == ProposalState::Waiting) {
            out = ToolResult::ok("{\"state\":\"waiting\",\"revision\":" + std::to_string(p->revision) + "}");
        } else if (p->state == ProposalState::Accepted) {
            out = ToolResult::ok("{\"state\":\"accepted\",\"result\":" + (p->result.empty() ? std::string("{}") : p->result) + "}");
        } else {
            const bool no = p->state == ProposalState::Rejected;
            out = toolError(ErrorId::McpProposalGone,
                            no ? "The person rejected it. Do not send the same change again unless they ask for it."
                            : p->revoked  ? "The person renewed the access token since. Propose it again only if it is still wanted."
                            : p->newSound ? "Nobody decided in time. Send save_preset with the draft again if it is still wanted."
                                          : "Read the patch again and propose the change once more.",
                            std::string("\"state\":\"") + (no ? "rejected" : "expired") + "\"");
        }
    });
    return s == CallStatus::Ok ? out : ToolResult::callFailed(s);
}

std::string rolesJson(const char* roles) {
    std::string o = "[", all = roles;
    if (all == "all") return "\"all\"";
    for (size_t at = 0; at <= all.size();) {
        const size_t end = std::min(all.find('|', at), all.size());
        o += (o.size() > 1 ? "," : "") + jsonString(all.substr(at, end - at));
        at = end + 1;
    }
    return o + "]";
}

ToolResult getReference(const json::Value& args, ToolContext& ctx) {
    if (args.find("name") == nullptr) {
        std::string o = "{\"entries\":[{\"name\":" + jsonString(kPresetGuideName) +
                        ",\"signature\":\"preset_guide\",\"kind\":\"guide\",\"short\":\"How to write and save new presets, with an example.\"},";
        for (int i = 0; i < kReferenceCatalogSize; ++i) {
            const ReferenceInfo& r = kReferenceCatalog[i];
            o += (i ? "," : "") + std::string("{\"name\":") + jsonString(r.name) + ",\"signature\":" + jsonString(r.sigEn) +
                 ",\"kind\":" + jsonString(r.kind) + ",\"short\":" + jsonString(r.shortEn) + "}";
        }
        return ToolResult::ok(o + "]}");
    }
    const std::string name = textArg(args, "name");
    if (name == kPresetGuideName) return ToolResult::ok(presetGuideJson(ctx.services != nullptr && ctx.services->basicTools));
    const ReferenceInfo* r = findReference(name.c_str());
    if (r == nullptr || std::strlen(name.c_str()) != name.size())
        return toolError(ErrorId::McpUnknownReference, "Call get_reference without a name for the list.");
    return ToolResult::ok("{\"name\":" + jsonString(r->name) + ",\"signature\":" + jsonString(r->sigEn) + ",\"kind\":" + jsonString(r->kind) +
                          ",\"roles\":" + rolesJson(r->roles) + ",\"unit\":" + jsonString(r->unitEn) + ",\"range\":" + jsonString(r->rangeEn) +
                          ",\"short\":" + jsonString(r->shortEn) + ",\"what\":" + jsonString(r->whatEn) +
                          ",\"example\":{\"formula\":" + jsonString(r->exampleFormula) + ",\"role\":" + jsonString(r->exampleRole) +
                          ",\"slot\":" + std::to_string(r->exampleSlot) + "}}");
}

}  // namespace

void addReadFunctions(Functions& f) {
    f.emplace_back("list_instances", listInstances);
    f.emplace_back("get_status", getStatus);
    f.emplace_back("get_patch", getPatch);
    f.emplace_back("validate_formula", validateFormula);
    f.emplace_back("get_proposal", getProposal);
    f.emplace_back("get_reference", getReference);
}

}  // namespace sqn::mcp
