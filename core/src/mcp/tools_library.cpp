// SPDX-License-Identifier: AGPL-3.0-only
// Blocks, dice and presets: list_blocks, get_block, insert_block, roll_dice, list_presets, load_preset, save_preset.
// The same functions as the buttons of the UI; files are only read and written through the preset library.
#include <algorithm>
#include <atomic>

#include "sqn/dice.h"
#include "sqn/dice_net.h"
#include "sqn/preset_files.h"
#include "sqn/sounds.h"
#include "sqn/tags.h"
#include "tools_internal.h"

namespace sqn::mcp {
namespace {

constexpr auto kDiceDeadline = std::chrono::seconds(30);

const char* categoryName(BlockCategory c) {
    constexpr const char* kNames[] = {"template", "chaos", "physics", "sequence", "rhythm", "fractal"};
    return kNames[static_cast<size_t>(c)];
}
std::string rolesList(uint8_t roles) {
    std::string o = "[";
    for (int i = 0; i < kBlockRoleCount; ++i)
        if (roles & (1u << i)) o += (o.size() > 1 ? "," : "") + jsonString(roleName(static_cast<Role>(i)));
    return o + "]";
}
std::string blockText(const BlockText& t) { return "{\"en\":" + quoteClean(t.en, 512) + ",\"de\":" + quoteClean(t.de, 512) + "}"; }
// Texts of the person's own block files are foreign texts.
std::string marked(bool builtin, const std::string& members) {
    return builtin ? members : "\"untrusted\":{" + members + "}";
}

// The library of the first instance: all read the same folder.
ToolResult withLibrary(ToolContext& ctx, const std::function<ToolResult(const BlockLibrary&)>& fn) {
    ToolResult out;
    const CallStatus s = ctx.hub.onAll([&](const std::vector<HostRef>& hosts) {
        out = fn(hosts.empty() ? BlockLibrary::builtin() : hosts.front().host->blockLibrary());
    });
    return s == CallStatus::Ok ? out : ToolResult::callFailed(s);
}

ToolResult listBlocks(const json::Value& args, ToolContext& ctx) {
    return withLibrary(ctx, [&](const BlockLibrary& lib) {
        const std::string role = textArg(args, "role"), category = textArg(args, "category");
        BlockFilter filter;
        for (int i = 0; i < kBlockRoleCount; ++i)
            if (role == roleName(static_cast<Role>(i))) filter.role = static_cast<Role>(i);
        std::string o = "{\"blocks\":[";
        bool first = true;
        for (const BlockSummary& b : lib.list(filter)) {
            if (!category.empty() && category != categoryName(b.category)) continue;
            o += std::string(first ? "" : ",") + "{\"id\":" + quoteClean(b.id) + ",\"version\":" + std::to_string(b.version) +
                 ",\"category\":" + jsonString(categoryName(b.category)) + ",\"roles\":" + rolesList(b.roles) +
                 ",\"builtin\":" + (b.builtin ? "true" : "false") + "," +
                 marked(b.builtin, "\"name\":" + blockText(b.name) + ",\"tooltip\":" + blockText(b.tooltip)) + "}";
            first = false;
        }
        o += "],\"load_errors\":[";
        for (size_t i = 0; i < lib.diagnostics().size() && i < kMaxListed; ++i) o += (i ? "," : "") + diagnosticJson(lib.diagnostics()[i]);
        return ToolResult::ok(o + "]}");
    });
}

ToolResult unknownBlock() { return toolError(ErrorId::McpUnknownBlock, "Call list_blocks and use one of the ids from there."); }

ToolResult getBlock(const json::Value& args, ToolContext& ctx) {
    return withLibrary(ctx, [&](const BlockLibrary& lib) {
        const BlockDef* b = lib.get(textArg(args, "id"));
        if (b == nullptr) return unknownBlock();
        std::string m = "\"name\":" + blockText(b->name) + ",\"tooltip\":" + blockText(b->tooltip) + ",\"formula\":" + quoteClean(b->formula, kMaxFormulaBytes, true) +
                        ",\"parameters\":[";
        for (size_t i = 0; i < b->params.size(); ++i) {
            const BlockParam& p = b->params[i];
            m += std::string(i ? "," : "") + "{\"id\":" + quoteClean(p.id) + ",\"knob\":" + (p.knob ? "true" : "false");
            if (p.knob)
                m += ",\"name\":" + blockText(p.name) + ",\"tooltip\":" + blockText(p.tooltip) + ",\"min\":" + numberJson(p.min) +
                     ",\"max\":" + numberJson(p.max) + ",\"default\":" + numberJson(p.def);
            else
                m += ",\"signal\":" + quoteClean(p.signal);
            m += "}";
        }
        m += "],\"insert\":{";
        bool first = true;
        for (int i = 0; i < kBlockRoleCount; ++i)
            if (!b->insert[static_cast<size_t>(i)].empty()) {
                m += std::string(first ? "" : ",") + jsonString(roleName(static_cast<Role>(i))) + ":" + quoteClean(b->insert[static_cast<size_t>(i)], 4096, true);
                first = false;
            }
        m += "},\"preview_note\":" + std::to_string(b->previewNote) + ",\"preview\":[";
        for (size_t i = 0; i < b->preview.size(); ++i)
            m += std::string(i ? "," : "") + "{\"role\":" + jsonString(roleName(b->preview[i].role)) +
                 ",\"formula\":" + quoteClean(b->preview[i].formula, 4096, true) + ",\"pitch_source\":" + std::to_string(b->preview[i].pitchSource) + "}";
        m += "],\"author\":" + quoteClean(b->author) + ",\"licence\":" + quoteClean(b->licence);
        return ToolResult::ok("{\"id\":" + quoteClean(b->id) + ",\"version\":" + std::to_string(b->version) +
                              ",\"language_version\":" + std::to_string(b->languageVersion) + ",\"category\":" + jsonString(categoryName(b->category)) +
                              ",\"roles\":" + rolesList(b->roles) + ",\"max_frequency_hz\":" + numberJson(b->maxFrequencyHz) +
                              ",\"strong_nonlinearity\":" + (b->strongNonlinearity ? "true" : "false") + "," + marked(b->builtin, m) + "}");
    });
}

ToolResult insertBlock(const json::Value& args, ToolContext& ctx) {
    return change(ctx, args, "insert_block", [&](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        const BlockLibrary& lib = host.blockLibrary();
        const std::string id = textArg(args, "id");
        if (lib.get(id) == nullptr) return unknownBlock();
        const BlockInsert insert = lib.makeInsertCommand(host.session().document(), static_cast<SlotId>(intArg(args, "slot")), id,
                                                         host.language(), boolArg(args, "update_versions"));
        if (!insert.ok) {
            if (insert.errors.empty()) return noServices();
            if (insert.errors.front().id == ErrorId::CmdBlockVersion)
                return toolError(ErrorId::McpBlockVersion, "Ask the person whether every call should change; then set update_versions.");
            return diagnosticError(insert.errors.front(), "Nothing was changed.");
        }
        return planCommand(host, plan, insert.command);
    });
}

ToolResult rollDice(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    const std::string type = textArg(args, "type");
    DiceRequest request;
    request.type = DiceType::Kick;  // the schema admits only the keys of kDiceTypes
    for (const DiceType t : kDiceTypes)
        if (type == diceTypeKey(t)) request.type = t;
    request.mode = textArg(args, "mode") == "mutate" ? DiceMode::Mutate : DiceMode::New;
    request.strength = static_cast<int>(intArg(args, "strength", request.mode == DiceMode::New ? 50 : 30));
    if (const std::string seed = textArg(args, "seed"); !seed.empty()) {
        const DiceSeedInput in = parseDiceInput(seed);
        if (!in.ok) return diagnosticError(in.error, "Leave seed out for a new one.");
        request.seed = in.seed;
        if (in.type) request.type = *in.type;
        if (in.strength) request.strength = *in.strength;
    } else {
        request.seed = diceNewSeed();
    }

    const std::unique_lock<std::mutex> one(ctx.services->dice, std::try_to_lock);
    if (!one.owns_lock()) return toolError(ErrorId::McpNotNow, "Another throw is running. Try again.");
    const ToolResult busy = toolError(ErrorId::McpNotNow, "The person is rolling the dice themselves. Try again.");

    // 1: the patch to start from, on the message thread. 2: the throw here, on a copy. 3: the result as a change.
    Document start;
    std::optional<ToolResult> no;
    const CallStatus s = ctx.hub.onInstance(textArg(args, "instance_id"), [&](InstanceHost& host) {
        no = writeGate(host, intArg(args, "revision"));
        if (!no) no = confirmGate(host);
        if (!no && host.diceBusy()) no = busy;
        start = host.session().document();
        request.lang = host.language();
    });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);
    if (no) return *no;

    const auto deadline = std::chrono::steady_clock::now() + kDiceDeadline;
    const auto stop = [&ctx, deadline] { return ctx.cancelled() || std::chrono::steady_clock::now() > deadline; };
    const DiceJudge net = diceSafetyNet();
    const DiceJudge judge = [&net, &stop](Document& c, const DiceRequest& r, const std::function<bool()>& cancelled) {
        return net(c, r, [&] { return cancelled() || stop(); });
    };
    const std::atomic<uint64_t> newest{1};
    request.job = 1;
    const DiceResult thrown = roll(start, request, newest, judge);
    if (ctx.cancelled()) return ToolResult::callFailed(CallStatus::UnknownInstance);  // the last instance is closing
    if (thrown.cancelled || stop()) return toolError(ErrorId::McpNotNow, "The throw took too long or was stopped. Try again.");
    if (!thrown.ok) return diagnosticError(thrown.error, "Nothing was changed.");

    return change(ctx, args, "roll_dice", [&](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        if (host.diceBusy()) return busy;
        Warnings warnings;
        Document next = thrown.doc;
        keepLimiter(host.session().document(), next, warnings);
        const std::string extra = "\"seed\":" + jsonString(formatDiceCode(request.type, request.strength, request.seed)) +
                                  ",\"attempts\":" + std::to_string(thrown.attempts);
        const DryRun d = dryRun(host, switchPatchCommand(host.session().document(), next));
        if (!d.result.ok) return d.result.errors.empty() ? noServices() : diagnosticError(d.result.errors.front(), "Nothing was changed.");
        plan.after = std::make_shared<const Document>(d.after);
        plan.summaryExtra = extra + ",\"mode\":" + quoteClean(textArg(args, "mode"));
        plan.apply = [next, warnings, extra](InstanceHost& h) {
            CommandResult r;
            {
                const McpStep step(h.session());
                r = h.loadSound(next);
            }
            if (!r.ok) return r.errors.empty() ? noServices() : diagnosticError(r.errors.front(), "Nothing was changed.");
            return ToolResult::ok(changeResult(h, r.changed, warnings, extra));
        };
        return std::nullopt;
    });
}

// ---------------------------------------------------------------- presets

std::string tagsJson(const std::vector<std::string>& tags) {
    std::string o = "[";
    for (size_t i = 0; i < tags.size() && i < static_cast<size_t>(kMaxTags); ++i) o += (i ? "," : "") + quoteClean(tags[i], kMaxTagChars);
    return o + "]";
}
std::string categoryJson(int category) { return category < 0 ? "null" : jsonString(kTags[static_cast<size_t>(category)].id); }

ToolResult listPresets(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    const std::string wanted = textArg(args, "category");
    const int category = wanted.empty() ? -1 : tagIndex(wanted);
    const auto list = scanPresets(ctx.services->userDir);
    std::string factory, user, templates, sounds;
    const auto entry = [](std::string& to, const std::string& key, const std::string& name, int cat, const std::vector<std::string>& tags) {
        to += std::string(to.empty() ? "" : ",") + "{\"id\":" + quoteClean(key, 512) + ",\"name\":" + quoteClean(name) +
              ",\"category\":" + categoryJson(cat) + ",\"tags\":" + tagsJson(tags) + "}";
    };
    for (const PresetEntry& e : list->entries)
        if (category < 0 || e.category == category) entry(e.factory ? factory : user, e.key, e.name, e.category, e.doc.meta.tags);
    for (const BuiltinTemplate& t : builtinTemplates()) {
        const int c = categoryOf(t.doc.meta.tags);
        if (category < 0 || c == category) entry(templates, std::string("template:") + t.id, t.doc.name, c, t.doc.meta.tags);
    }
    for (const Sound& sound : builtinSounds()) {
        const int c = categoryOf(sound.doc.meta.tags);
        if (findTemplate(sound.id) == nullptr && (category < 0 || c == category))
            entry(sounds, "sound:" + sound.id, sound.name.en, c, sound.doc.meta.tags);
    }
    std::string o = "{\"factory\":[" + factory + "],\"templates\":[" + templates + "],\"sounds\":[" + sounds + "],\"untrusted\":{\"user\":[" +
                    user + "]},\"unreadable_files\":" + std::to_string(list->unreadable.size());
    Warnings w;
    if (list->folderProblem) w.add(*list->folderProblem);
    if (list->limitNote) w.add(*list->limitNote);
    return ToolResult::ok(o + ",\"warnings\":" + w.json() + "}");
}

ToolResult loadPreset(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    const std::string id = textArg(args, "id");
    const auto list = scanPresets(ctx.services->userDir);  // read here, never on the message thread
    std::optional<PresetEntry> preset;
    std::optional<Document> sound;
    // The id is only compared with the list; it is never made into a path.
    for (const PresetEntry& e : list->entries)
        if (!preset && (e.key == id || cleanText(e.key, 512) == id)) preset = e;
    if (id.rfind("template:", 0) == 0) {
        if (const BuiltinTemplate* t = findTemplate(std::string_view(id).substr(9))) sound = t->doc;
    } else if (id.rfind("sound:", 0) == 0) {
        if (const Sound* s = findSound(std::string_view(id).substr(6))) sound = s->doc;
    }
    if (!preset && !sound) return toolError(ErrorId::McpUnknownPreset, "Call list_presets and use one of the ids from there.");

    return change(ctx, args, "load_preset", [&](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        Warnings warnings;
        Document next = preset ? preset->doc : *sound;
        keepLimiter(host.session().document(), next, warnings);
        const DryRun d = dryRun(host, switchPatchCommand(host.session().document(), next));
        if (!d.result.ok) return d.result.errors.empty() ? noServices() : diagnosticError(d.result.errors.front(), "Nothing was changed.");
        plan.after = std::make_shared<const Document>(d.after);
        plan.summaryExtra = "\"loads\":{\"id\":" + quoteClean(id, 512) + ",\"name\":" + quoteClean(next.name) + "}";
        std::optional<PresetEntry> entry = preset;
        if (entry) entry->doc = next;
        plan.apply = [entry, next, warnings](InstanceHost& h) {
            CommandResult r;
            {
                const McpStep step(h.session());
                r = entry ? h.loadPreset(*entry) : h.loadSound(next);
            }
            if (!r.ok) return r.errors.empty() ? noServices() : diagnosticError(r.errors.front(), "Nothing was changed.");
            return ToolResult::ok(changeResult(h, r.changed, warnings));
        };
        return std::nullopt;
    });
}

// MCP never removes or replaces a file, so no trash is needed: this one takes nothing.
struct NoTrash : Trash {
    bool moveToTrash(const std::filesystem::path&) override { return false; }
};

size_t characters(std::string_view utf8) {
    return static_cast<size_t>(std::count_if(utf8.begin(), utf8.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

// Why save_preset refuses for now, or nothing.
std::optional<ToolResult> noRoom(const ToolServices& services, const PresetList& list) {
    if (services.saves >= kMcpSavesPerSession)
        return toolError(ErrorId::McpTooMany, "At most " + std::to_string(kMcpSavesPerSession) + " saves per run. Ask the person to restart the program.");
    if (static_cast<size_t>(list.userFiles) + kMcpSaveHeadroom >= static_cast<size_t>(kMaxUserPresets))
        return toolError(ErrorId::McpTooMany, "The preset folder is nearly full. The person has to tidy it first.");
    return std::nullopt;
}

ToolResult writePreset(ToolServices& services, const std::filesystem::path& userDir, const Document& d) {
    const auto list = scanPresets(userDir);
    if (auto no = noRoom(services, *list)) return std::move(*no);
    if (list->userFiles >= kMaxUserPresets)
        return diagnosticError(makeDiagnostic(ErrorId::RTooManyFiles, 0, 1, {std::to_string(kMaxUserPresets)}), "Nothing was saved.");
    if (serializePatch(d).size() > kMaxPatchFileBytes) return toolError(ErrorId::McpTooLarge, "Nothing was saved: the file would be too large.");
    NoTrash trash;
    PresetFolder folder(userDir, trash);
    const PresetWrite written = folder.saveAs(d);
    if (!written.ok) {
        ToolResult r = diagnosticError(written.error.value_or(Diagnostic{}), "Nothing was saved.");
        if (!written.suggestion.empty()) {
            r.structured.pop_back();
            r.structured += ",\"suggestion\":{\"untrusted\":{\"name\":" + quoteClean(written.suggestion) + "}}}";
        }
        return r;
    }
    ++services.saves;
    ToolResult r = ToolResult::ok("{\"saved\":{\"name\":" + quoteClean(written.document.name) + "}}");
    r.note = "saved preset " + cleanText(written.document.name, kMaxName);
    return r;
}

ToolResult savePreset(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    const std::string name = textArg(args, "name"), category = textArg(args, "category");
    // The name is never silently changed: what cannot be a file name, or would need cleaning, is refused.
    if (!validPresetName(name) || cleanText(name, 4 * kMaxPatchNameChars + 1) != name)
        return diagnosticError(makeDiagnostic(ErrorId::RNameInvalid, 0, 1, {cleanText(name, kMaxName)}), "Nothing was saved.");
    std::vector<std::string> tags;
    const json::Value* given = args.find("tags");
    if (given != nullptr)
        for (const json::Value& t : given->items) {
            if (tagIndex(t.text) < 0) return ToolResult::invalid("tags takes only the tag ids of the product");
            tags.push_back(t.text);
        }
    std::optional<std::string> description;
    if (args.find("description") != nullptr) {
        description = cleanText(textArg(args, "description"), 8 * kMaxDescriptionChars, true);
        if (characters(*description) > static_cast<size_t>(kMaxDescriptionChars))
            return ToolResult::invalid("description is longer than 1024 characters");
    }
    const auto build = [&](const Document& current) {
        Document d = current;
        d.name = name;
        if (description) d.meta.description = *description;
        if (given != nullptr) d.meta.tags = tags;
        if (!category.empty()) d.meta.tags = withCategory(d.meta.tags, category);
        d.source = nullptr;
        return d;
    };

    const std::unique_lock<std::mutex> one(ctx.services->save);
    const auto now = std::chrono::steady_clock::now();
    if (now - ctx.services->lastSave < std::chrono::seconds(1)) return toolError(ErrorId::McpTooMany, "At most one save per second.");

    Document snapshot;
    bool confirm = true;
    std::optional<ToolResult> no;
    const CallStatus s = ctx.hub.onInstance(textArg(args, "instance_id"), [&](InstanceHost& host) {
        no = writeGate(host, intArg(args, "revision"));
        if (!no) no = confirmGate(host);
        confirm = host.confirmRequired();
        snapshot = build(host.session().document());
    });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);
    if (no) return *no;
    ctx.services->lastSave = now;  // a refused call does not use up the second
    if (!confirm) return writePreset(*ctx.services, ctx.services->userDir, snapshot);  // on this thread: files are not for the message thread

    const std::filesystem::path userDir = ctx.services->userDir;
    ToolServices* const services = ctx.services;  // it outlives its proposals
    return change(ctx, args, "save_preset", [&](InstanceHost&, Plan& plan) -> std::optional<ToolResult> {
        // The person accepts exactly this file; the name is checked again when it is written.
        plan.later = [userDir, snapshot, services] {
            const std::unique_lock<std::mutex> one(services->save);  // one save at a time, with those of the server threads
            return writePreset(*services, userDir, snapshot);
        };
        plan.after = std::make_shared<const Document>(snapshot);
        plan.summaryExtra = "\"saves\":{\"name\":" + quoteClean(snapshot.name) + ",\"tags\":" + tagsJson(snapshot.meta.tags) +
                            ",\"description\":" + quoteClean(snapshot.meta.description, 4 * kMaxDescriptionChars, true) + "}";
        return std::nullopt;
    });
}

}  // namespace

void addLibraryFunctions(Functions& f) {
    f.emplace_back("list_blocks", listBlocks);
    f.emplace_back("get_block", getBlock);
    f.emplace_back("insert_block", insertBlock);
    f.emplace_back("roll_dice", rollDice);
    f.emplace_back("list_presets", listPresets);
    f.emplace_back("load_preset", loadPreset);
    f.emplace_back("save_preset", savePreset);
}

}  // namespace sqn::mcp
