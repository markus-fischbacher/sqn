// SPDX-License-Identifier: AGPL-3.0-only
#include <algorithm>
#include <chrono>
#include <cmath>

#include "tools_internal.h"
#include "sqn/mcp/changes.h"

namespace sqn::mcp {

std::string textArg(const json::Value& args, std::string_view key, std::string fallback) {
    const json::Value* v = args.find(key);
    return v != nullptr && v->type == json::Value::Type::String ? v->text : fallback;
}
std::optional<double> numberArg(const json::Value& args, std::string_view key) {
    const json::Value* v = args.find(key);
    if (v == nullptr || v->type != json::Value::Type::Number) return std::nullopt;
    return v->asDouble();
}
int64_t intArg(const json::Value& args, std::string_view key, int64_t fallback) {
    const auto v = numberArg(args, key);
    return v && *v >= -1e15 && *v <= 1e15 ? static_cast<int64_t>(*v) : fallback;
}
bool boolArg(const json::Value& args, std::string_view key) {
    const json::Value* v = args.find(key);
    return v != nullptr && v->type == json::Value::Type::Bool && v->boolean;
}
std::optional<int> poolIndex(std::string_view name, char prefix, int count) {
    if (name.size() < 2 || name.size() > 3 || name[0] != prefix || name[1] == '0') return std::nullopt;
    int n = 0;
    for (char c : name.substr(1)) {
        if (c < '0' || c > '9') return std::nullopt;
        n = n * 10 + (c - '0');
    }
    if (n < 1 || n > count) return std::nullopt;
    return n - 1;
}

std::string quoteClean(std::string_view s, size_t maxBytes, bool newlines) { return jsonString(cleanText(s, maxBytes, newlines)); }

std::string cleanedJson(const json::Value& v) {
    using Type = json::Value::Type;
    std::string o;
    if (v.type == Type::String) return quoteClean(v.text, kMaxFormulaBytes, true);
    if (v.type == Type::Array) {
        o = "[";
        for (size_t i = 0; i < v.items.size(); ++i) o += (i ? "," : "") + cleanedJson(v.items[i]);
        return o + "]";
    }
    if (v.type == Type::Object) {
        o = "{";
        for (size_t i = 0; i < v.members.size(); ++i)
            o += (i ? "," : "") + quoteClean(v.members[i].first) + ":" + cleanedJson(v.members[i].second);
        return o + "}";
    }
    writeValue(o, v);
    return o;
}

std::string numberJson(double v) {
    if (!(v > -1e300 && v < 1e300)) return "null";
    std::string o;
    json::writeDouble(o, v);
    return o;
}

// The message of a diagnostic can quote formula text or names: it stands under "untrusted".
std::string diagnosticJson(const Diagnostic& d, std::optional<uint32_t> slot) {
    std::string o = "{\"id\":" + jsonString(d.code) + ",\"message\":" + jsonString(errorInfo(d.id).titleEn) +
                    ",\"position\":" + std::to_string(d.pos) + ",\"length\":" + std::to_string(d.length);
    if (slot) o += ",\"slot_id\":" + std::to_string(*slot);
    return o + ",\"untrusted\":{\"message\":" + quoteClean(d.message, kMaxMessage) + "}}";
}

ToolResult toolError(ErrorId id, std::string_view hint, const std::string& extraMembers) {
    const Diagnostic d = makeDiagnostic(id, 0, 1);
    ToolResult r;
    r.isError = true;
    r.errorId = d.code;
    r.structured = "{\"id\":" + jsonString(d.code) + ",\"message\":" + jsonString(errorInfo(id).titleEn) + ",\"hint\":" + jsonString(hint);
    if (!extraMembers.empty()) r.structured += "," + extraMembers;
    r.structured += "}";
    return r;
}

ToolResult diagnosticError(const Diagnostic& d, std::string_view hint, std::optional<uint32_t> slot) {
    std::string body = diagnosticJson(d, slot);
    body.pop_back();
    ToolResult r;
    r.isError = true;
    r.errorId = d.code;
    r.structured = body + ",\"hint\":" + jsonString(hint) + "}";
    return r;
}

ToolResult noServices() {
    ToolResult r;
    r.internalError = true;
    return r;
}

void Warnings::add(ErrorId id, std::vector<std::string> args) { add(makeDiagnostic(id, 0, 1, std::move(args))); }
void Warnings::add(const Diagnostic& d) {
    items.push_back("{\"id\":" + jsonString(d.code) + ",\"message\":" + quoteClean(d.message, kMaxMessage) + "}");
}
void Warnings::add(const std::string& message) { items.push_back("{\"message\":" + jsonString(message) + "}"); }
std::string Warnings::json() const {
    std::string o = "[";
    for (size_t i = 0; i < items.size() && i < 4 * kMaxListed; ++i) o += (i ? "," : "") + items[i];
    return o + "]";
}

std::optional<ToolResult> writeGate(InstanceHost& host, int64_t revision) {
    if (host.renderingOffline()) return toolError(ErrorId::McpNotNow, "The project is being exported. Try again after the export.");
    if (host.session().inGesture()) return toolError(ErrorId::McpNotNow, "The person is changing a control right now. Try again.");
    const uint64_t current = host.session().contentRevision();
    if (static_cast<uint64_t>(revision) != current)
        return toolError(ErrorId::McpStaleRevision, "Read the patch again (get_patch) and base the change on the current revision.",
                         "\"revision\":" + std::to_string(current));
    return std::nullopt;
}

double gainCeiling(const Session& session) {
    return std::min(settingInfo(Setting::PatchGainDb).max, session.personPatchGain() + kMcpGainRiseDb);
}
bool gainTooHigh(const Session& session, double wanted) {
    return wanted > session.document().setting(Setting::PatchGainDb) + 1e-6 && wanted > gainCeiling(session) + 1e-6;
}

std::optional<ToolResult> confirmGate(InstanceHost& host) {
    if (host.confirmRequired() && !host.canConfirm())
        return toolError(ErrorId::McpNotNow,
                         "Confirmation mode is on and the SQN window of this instance was never opened, so nobody can confirm. Ask the "
                         "person to open it once. Only the person can switch the mode off.");
    return std::nullopt;
}

std::optional<ToolResult> tokenGate(const ToolContext& ctx) {
    if (ctx.services == nullptr || !ctx.services->proposals.tokenKey || ctx.services->proposals.tokenKey() == ctx.tokenKey) return std::nullopt;
    return toolError(ErrorId::McpToken, "The person renewed the access token. Nothing was changed. Ask them for the new one.");
}

ToolResult change(ToolContext& ctx, const json::Value& args, std::string_view tool, const Build& build) {
    if (ctx.services == nullptr) return noServices();
    const std::string instance = textArg(args, "instance_id");
    ToolResult out;
    // Of a change that happened or waits, for the loudness check: the person's last own sound and the patch as it is to be.
    std::shared_ptr<const Document> before, after;
    double master = 0.0;  // the person's volume
    double rate = 48000.0;
    std::string proposal;
    const CallStatus s = ctx.hub.onInstance(instance, [&](InstanceHost& host) {
        if (auto no = tokenGate(ctx)) {
            out = std::move(*no);
            return;
        }
        if (auto no = writeGate(host, intArg(args, "revision"))) {
            out = std::move(*no);
            return;
        }
        if (auto no = confirmGate(host)) {
            out = std::move(*no);
            return;
        }
        Plan plan;
        if (auto no = build(host, plan)) {
            out = std::move(*no);
            return;
        }
        // Only where the patch itself would differ; what is compared is the person's own last sound (spec 3.4).
        const bool measured = plan.after != nullptr && tool != "save_preset" && !(*plan.after == host.session().document());
        std::shared_ptr<const Document> own;
        if (measured) {
            own = std::make_shared<const Document>(host.session().personSound());
            master = host.session().document().setting(Setting::MasterGainDb);
            rate = host.session().sampleRate();
        }
        if (!host.confirmRequired() && plan.apply) {
            out = plan.apply(host);
            if (!out.isError && measured) before = own, after = plan.after;
            return;
        }
        Proposal p;
        p.tool = std::string(tool);
        p.client = ctx.client;
        p.tokenKey = ctx.tokenKey;
        p.revision = host.session().contentRevision();
        p.before = std::make_shared<const Document>(host.session().document());
        p.after = plan.after;
        if (measured) p.measure = Measure::Pending;
        // From the two patches, never from the arguments: what the summary does not name cannot slip through.
        if (p.after != nullptr)
            p.summary = "{" + plan.summaryExtra + (plan.summaryExtra.empty() ? "" : ",") + changeMembers(*p.before, *p.after) + "}";
        const uint64_t revision = p.revision;
        const std::string id = ctx.services->proposals.add(instance, host, std::move(p), [apply = plan.apply, later = plan.later](InstanceHost& h) {
            if (later)
                return ProposalStore::Apply{"", false, [later] {
                                                const ToolResult r = later();
                                                return ProposalStore::Apply{r.structured, r.isError, {}};
                                            }};
            const ToolResult r = apply(h);
            return ProposalStore::Apply{r.structured, r.isError, {}};
        });
        if (id.empty()) {
            out = toolError(ErrorId::McpNotNow, "Too many proposals are waiting. The person has to decide them first; they expire after 10 minutes.",
                            retryMembers(60));
            return;
        }
        out = ToolResult::ok("{\"proposal_id\":" + jsonString(id) + ",\"state\":\"waiting\",\"revision\":" + std::to_string(revision) +
                             waitingNote(ctx, tool == "save_preset" ? "list_presets" : "get_patch") + "}");
        out.note = "proposal";
        if (measured) before = own, after = plan.after;
        proposal = id;
    });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);
    if (before == nullptr || after == nullptr) return out;

    // Gain is bounded, but a formula, a knob or an effect can make a sound louder too: both are played briefly, here on
    // the server thread, and a clear rise is said to the person and to the client.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(8);
    const auto stop = [&ctx, deadline] { return ctx.cancelled() || std::chrono::steady_clock::now() > deadline; };
    const std::optional<double> rise = loudnessRise(*before, *after, master, stop, rate);
    const bool louder = rise && *rise >= kClearlyLouderDb;
    ctx.hub.onInstance(instance, [&](InstanceHost& host) {
        if (!proposal.empty())
            ctx.services->proposals.setMeasured(proposal, louder ? rise : rise ? std::optional<double>(0.0) : std::nullopt);
        else if (louder)
            ctx.services->proposals.setNotice(instance, host, *rise);
    });
    if (!out.structured.empty() && out.structured.back() == '}' && (louder || !rise)) {
        out.structured.pop_back();
        out.structured += louder ? ",\"louder_db\":" + numberJson(std::round(*rise * 10.0) / 10.0) + "}" : std::string(",\"loudness_unknown\":true}");
    }
    if (louder && proposal.empty()) out.note = "louder " + numberJson(std::round(*rise * 10.0) / 10.0);
    return out;
}

std::string changeResult(InstanceHost& host, bool changed, const Warnings& warnings, const std::string& extra) {
    const CompileStatus& st = host.session().status();
    std::string o = "{\"revision\":" + std::to_string(host.session().contentRevision()) + ",\"changed\":" + (changed ? "true" : "false") +
                    ",\"problems\":[";
    size_t n = 0;
    const auto put = [&](const Diagnostic& d, std::optional<uint32_t> slot) {
        if (n < kMaxListed) o += (n++ ? "," : "") + diagnosticJson(d, slot);
    };
    for (const SlotProblem& p : st.slots)
        for (const Diagnostic& d : p.errors) put(d, p.slot);
    for (const NodeProblem& p : st.nodes)
        for (const Diagnostic& d : p.errors) put(d, {});
    for (const Diagnostic& d : st.patch) put(d, {});
    o += "],\"warnings\":" + warnings.json();
    if (!extra.empty()) o += "," + extra;
    return o + "}";
}

DryRun dryRun(InstanceHost& host, const Command& cmd) {
    const Document& before = host.session().document();
    Session copy(before);
    copy.setBlockLibrary(&host.blockLibrary());
    const CompileStatus old = copy.status();
    DryRun d;
    d.result = copy.execute(cmd);
    d.after = copy.document();
    d.status = copy.status();
    if (!d.result.ok || !d.result.changed) return d;

    for (const SlotProblem& p : d.status.slots) {
        const int now = d.after.slotIndex(p.slot), was = before.slotIndex(p.slot);
        const bool written = was < 0 || (now >= 0 && (before.slots[static_cast<size_t>(was)].formula != d.after.slots[static_cast<size_t>(now)].formula ||
                                                      before.slots[static_cast<size_t>(was)].role != d.after.slots[static_cast<size_t>(now)].role));
        for (const Diagnostic& e : p.errors) {
            bool known = false;
            for (const SlotProblem& q : old.slots)
                for (const Diagnostic& f : q.errors) known = known || (q.slot == p.slot && f.code == e.code);
            if (written || !known) d.fresh.emplace_back(p.slot, e);
        }
    }
    for (const Diagnostic& e : d.status.patch)
        if (std::none_of(old.patch.begin(), old.patch.end(), [&e](const Diagnostic& f) { return f.code == e.code; })) d.fresh.emplace_back(std::nullopt, e);
    for (const NodeProblem& p : d.status.nodes)
        for (const Diagnostic& e : p.errors) {
            bool known = false;
            for (const NodeProblem& q : old.nodes)
                for (const Diagnostic& f : q.errors) known = known || (q.node == p.node && f.code == e.code);
            if (!known) d.fresh.emplace_back(std::nullopt, e);
        }
    return d;
}

std::optional<ToolResult> planCommand(InstanceHost& host, Plan& plan, Command cmd, Warnings warnings, std::string extra) {
    const DryRun d = dryRun(host, cmd);
    if (d.result.ok && gainTooHigh(host.session(), d.after.setting(Setting::PatchGainDb)))
        return toolError(ErrorId::McpSettingLocked,
                         "patch_gain_db may rise at most " + numberJson(kMcpGainRiseDb) + " dB above the person's level, here up to " +
                             numberJson(std::round(gainCeiling(host.session()) * 10.0) / 10.0) + " dB. Use a lower value or ask the person.");
    if (!d.result.ok) {
        if (d.result.errors.empty()) return noServices();
        return diagnosticError(d.result.errors.front(), "Nothing was changed.");
    }
    if (!d.fresh.empty())
        return diagnosticError(d.fresh.front().second, "Nothing was changed: the result would not compile.", d.fresh.front().first);
    for (const Diagnostic& w : boundConstantWarnings(host.session().document(), cmd)) warnings.add(w);
    plan.after = std::make_shared<const Document>(d.after);
    plan.apply = [cmd = std::move(cmd), warnings, extra](InstanceHost& h) {
        std::vector<uint32_t> known;
        for (const SlotDoc& s : h.session().document().slots) known.push_back(s.id);
        CommandResult r;
        {
            const McpStep step(h.session());
            r = h.execute(cmd);
        }
        if (!r.ok) return r.errors.empty() ? noServices() : diagnosticError(r.errors.front(), "Nothing was changed.");
        std::string added;
        for (const SlotDoc& s : h.session().document().slots)
            if (std::find(known.begin(), known.end(), s.id) == known.end()) added += (added.empty() ? "" : ",") + std::to_string(s.id);
        std::string more = extra;
        if (!added.empty()) more += (more.empty() ? "" : ",") + std::string("\"added_slots\":[") + added + "]";
        return ToolResult::ok(changeResult(h, r.changed, warnings, more));
    };
    return std::nullopt;
}

void keepLimiter(const Document& current, Document& next, Warnings& warnings) {
    next.settings[static_cast<size_t>(Setting::MasterGainDb)] = current.settings[static_cast<size_t>(Setting::MasterGainDb)];
    bool differed = false;
    for (const Setting s : {Setting::Limiter, Setting::LimiterCeilingDb}) {
        const size_t i = static_cast<size_t>(s);
        differed = differed || next.settings[i] != current.settings[i];
        next.settings[i] = current.settings[i];
    }
    if (differed) warnings.add(ErrorId::McpLimiterKept);
}

}  // namespace sqn::mcp
