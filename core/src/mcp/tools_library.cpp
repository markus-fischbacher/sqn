// SPDX-License-Identifier: AGPL-3.0-only
// Blocks, dice and presets: list_blocks, get_block, insert_block, roll_dice, list_presets, get_preset, load_preset, save_preset.
// The same functions as the buttons of the UI; files are only read and written through the preset library.
#include <algorithm>
#include <atomic>

#include "sqn/dice.h"
#include "sqn/dice_net.h"
#include "sqn/patch_file.h"
#include "sqn/preset_files.h"
#include "sqn/sounds.h"
#include "sqn/tags.h"
#include "tools_internal.h"

namespace sqn::mcp {
// The id is only compared with the list; it is never made into a path.
Listed findListed(const std::filesystem::path& userDir, const std::string& id, const std::function<bool()>& cancelled) {
    Listed found;
    // Only the file the id names is read; for what comes with the product, none.
    const auto list = scanPresets(userDir, [&](const std::string& file) {  // held: the entries live as long as it does
        const std::string key = kUserKeyPrefix + file;
        return !(cancelled && cancelled()) && (key == id || cleanText(key, 512) == id);
    });
    for (const PresetEntry& e : list->entries)
        if (!found.preset && (e.key == id || cleanText(e.key, 512) == id)) found.preset = e;
    if (found.preset) found.name = found.preset->name;
    if (id.rfind("template:", 0) == 0) {
        if (const BuiltinTemplate* t = findTemplate(std::string_view(id).substr(9))) found.sound = t->doc, found.name = t->doc.name;
    } else if (id.rfind("sound:", 0) == 0) {
        if (const Sound* s = findSound(std::string_view(id).substr(6))) found.sound = s->doc, found.name = s->name.en;
    }
    return found;
}

ToolResult unknownPreset() { return toolError(ErrorId::McpUnknownPreset, "Call list_presets and use one of the ids from there."); }

namespace {

constexpr auto kDiceDeadline = std::chrono::seconds(30);
constexpr auto kClickDeadline = std::chrono::seconds(5);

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
    // A folder full of large files takes seconds: a server that is stopping does not wait for the rest of them.
    const auto list = scanPresets(ctx.services->userDir, [&ctx](const std::string&) { return !ctx.cancelled(); });
    std::string factory, user, templates, sounds;
    // A large library would fill the context of a small model with one answer, so the person's own come in pages.
    const int64_t limit = intArg(args, "limit", 50), offset = intArg(args, "offset");
    int64_t users = 0;
    const std::string text = foldName(textArg(args, "text"), true);
    const auto fits = [&](int cat, std::string_view name, const std::vector<std::string>& tags) {
        const auto has = [&text](std::string_view s) { return foldName(s, true).find(text) != std::string::npos; };
        return (category < 0 || cat == category) && (text.empty() || has(name) || std::any_of(tags.begin(), tags.end(), has));
    };
    // Descriptions only for what comes with the product (the person's own could make the list very long, get_preset has them) and only
    // in a narrowed list: all of them at once are over 25 KB.
    const bool narrowed = category >= 0 || !text.empty();
    const auto entry = [narrowed](std::string& to, const std::string& key, const std::string& name, int cat, const std::vector<std::string>& tags,
                          const std::string* description) {
        to += std::string(to.empty() ? "" : ",") + "{\"id\":" + quoteClean(key, 512) + ",\"name\":" + quoteClean(name) +
              ",\"category\":" + categoryJson(cat) + ",\"tags\":" + tagsJson(tags);
        if (narrowed && description != nullptr && !description->empty()) to += ",\"description\":" + quoteClean(*description, 4 * kMaxDescriptionChars, true);
        to += "}";
    };
    for (const PresetEntry& e : list->entries) {
        if (!fits(e.category, e.name, e.doc.meta.tags)) continue;
        if (!e.factory && (users++ < offset || users - offset > limit)) continue;
        entry(e.factory ? factory : user, e.key, e.name, e.category, e.doc.meta.tags, e.factory ? &e.doc.meta.description : nullptr);
    }
    for (const BuiltinTemplate& t : builtinTemplates()) {
        const int c = categoryOf(t.doc.meta.tags);
        if (fits(c, t.doc.name, t.doc.meta.tags)) entry(templates, std::string("template:") + t.id, t.doc.name, c, t.doc.meta.tags, &t.doc.meta.description);
    }
    for (const Sound& sound : builtinSounds()) {
        const int c = categoryOf(sound.doc.meta.tags);
        if (findTemplate(sound.id) == nullptr && fits(c, sound.name.en, sound.doc.meta.tags))
            entry(sounds, "sound:" + sound.id, sound.name.en, c, sound.doc.meta.tags, &sound.doc.meta.description);
    }
    std::string o = "{\"factory\":[" + factory + "],\"templates\":[" + templates + "],\"sounds\":[" + sounds + "],\"untrusted\":{\"user\":[" +
                    user + "]},\"user_total\":" + std::to_string(users) +
                    (limit > 0 && offset < users && limit < users - offset ? ",\"next_offset\":" + std::to_string(offset + limit) : "") + ",\"unreadable_files\":" + std::to_string(list->unreadable.size());
    Warnings w;
    if (list->folderProblem) w.add(*list->folderProblem);
    if (list->limitNote) w.add(*list->limitNote);
    return ToolResult::ok(o + ",\"warnings\":" + w.json() + "}");
}

ToolResult getPreset(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    const std::string id = textArg(args, "id");
    const Listed found = findListed(ctx.services->userDir, id, ctx.cancelled);
    if (!found.preset && !found.sound) return unknownPreset();
    const Document& d = found.preset ? found.preset->doc : *found.sound;
    json::Value patch;
    Diagnostic err;
    if (!json::parse(serializePatch(d), patch, err)) return noServices();
    const std::string idMember = "\"id\":" + quoteClean(id, 512), category = "\"category\":" + categoryJson(categoryOf(d.meta.tags));
    const std::string rest = "\"name\":" + quoteClean(found.name) + ",\"tags\":" + tagsJson(d.meta.tags) +
                             ",\"patch\":" + cleanedJson(patch);
    // What the person's own file says is a foreign text, as in list_presets and get_patch.
    if (found.preset && !found.preset->factory) return ToolResult::ok("{" + category + ",\"untrusted\":{" + idMember + "," + rest + "}}");
    return ToolResult::ok("{" + idMember + "," + category + "," + rest + "}");
}

ToolResult loadPreset(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    const std::string id = textArg(args, "id");
    const Listed found = findListed(ctx.services->userDir, id, ctx.cancelled);  // read here, never on the message thread
    const std::optional<PresetEntry>& preset = found.preset;
    const std::optional<Document>& sound = found.sound;
    if (!preset && !sound) return unknownPreset();

    return change(ctx, args, "load_preset", [&](InstanceHost& host, Plan& plan) -> std::optional<ToolResult> {
        Warnings warnings;
        Document next = preset ? preset->doc : *sound;
        keepLimiter(host.session().document(), next, warnings);
        next.locks = host.session().document().locks;  // the person's dice locks stay, as in load_patch (owner, 26.12.2026)
        const DryRun d = dryRun(host, switchPatchCommand(host.session().document(), next));
        if (!d.result.ok) return d.result.errors.empty() ? noServices() : diagnosticError(d.result.errors.front(), "Nothing was changed.");
        plan.after = std::make_shared<const Document>(d.after);
        plan.summaryExtra = "\"loads\":{\"id\":" + quoteClean(id, 512) + ",\"name\":" + quoteClean(next.name) + "}";
        plan.apply = [preset, loads = next, warnings](InstanceHost& h) {
            Document next = loads;
            next.locks = h.session().document().locks;  // as they are now: a proposal may have waited
            std::optional<PresetEntry> entry = preset;
            if (entry) entry->doc = next;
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

// The ids a client may give, for a refusal.
std::string tagList() {
    std::string o;
    for (const TagInfo& t : kTags)
        if (t.group != TagGroup::Mark) o += (o.empty() ? "" : ", ") + std::string(t.id);
    return o;
}

size_t characters(std::string_view utf8) {
    return static_cast<size_t>(std::count_if(utf8.begin(), utf8.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

// Why save_preset refuses for now, or nothing.
std::optional<ToolResult> noRoom(const ToolServices& services, const PresetList& list) {
    if (services.saves >= kMcpSavesPerSession)
        return toolError(ErrorId::McpTooMany, "At most " + std::to_string(kMcpSavesPerSession) + " saves per run. Ask the person to restart the program.",
                         retryMembers(-1));
    if (static_cast<size_t>(list.userFiles) + kMcpSaveHeadroom >= static_cast<size_t>(kMaxUserPresets))
        return toolError(ErrorId::McpTooMany, "The preset folder is nearly full. The person has to tidy it first.", retryMembers(-1));
    return std::nullopt;
}

// The files counted and nothing read: the folder's content takes seconds to read when it is full.
std::shared_ptr<const PresetList> countPresets(const std::filesystem::path& userDir) {
    return scanPresets(userDir, [](const std::string&) { return false; });
}

// `extra`: more members of a good answer. `stopping` (a write on a server thread): the last instance closes and waits for
// this thread, so the folder is not read to the end. What the person accepted is written anyway (spec 13.7): no `stopping`.
ToolResult writePreset(ToolServices& services, const std::filesystem::path& userDir, const Document& d, const std::string& extra = {},
                       const std::function<bool()>& stopping = {}) {
    const auto list = countPresets(userDir);  // saveAs reads the folder itself
    if (auto no = noRoom(services, *list)) return std::move(*no);
    if (list->userFiles >= kMaxUserPresets)
        return diagnosticError(makeDiagnostic(ErrorId::RTooManyFiles, 0, 1, {std::to_string(kMaxUserPresets)}),
                               "Nothing was saved. Do not retry: the person has to tidy the folder.");
    if (serializePatch(d).size() > kMaxPatchFileBytes) return toolError(ErrorId::McpTooLarge, "Nothing was saved: the file would be too large.");
    NoTrash trash;
    PresetFolder folder(userDir, trash);
    bool stopped = false;
    const PresetWrite written = folder.saveAs(d, {}, [&stopping, &stopped] { return stopped = stopping && stopping(); });
    if (stopped) return ToolResult::callFailed(CallStatus::UnknownInstance);
    if (!written.ok) {
        ToolResult r = diagnosticError(written.error.value_or(Diagnostic{}), "Nothing was saved.");
        if (!written.suggestion.empty()) {
            r.structured.pop_back();
            r.structured += ",\"suggestion\":{\"untrusted\":{\"name\":" + quoteClean(written.suggestion) + "}}}";
        }
        return r;
    }
    ++services.saves;
    ToolResult r = ToolResult::ok("{\"saved\":{\"name\":" + quoteClean(written.document.name) + "}" + (extra.empty() ? "" : ",") + extra + "}");
    r.note = "saved preset " + cleanText(written.document.name, kMaxName);
    return r;
}

constexpr const char* kOnePerSecond = "At most one save per second.";

// The person reads exactly what would be written: everything the summary names comes from the checked document.
std::string draftSummary(const Document& d, double lufs) {
    std::string slots, blocks;
    for (const SlotDoc& s : d.slots)
        slots += std::string(slots.empty() ? "" : ",") + "{\"slot\":" + std::to_string(s.id) + ",\"role\":" + jsonString(roleName(s.role)) +
                 ",\"name\":" + quoteClean(s.name) + ",\"bypass\":" + (s.bypass ? "true" : "false") +
                 ",\"formula\":" + quoteClean(s.formula, kMaxFormulaBytes, true) + "}";
    for (const BlockCopy* b : usedBlocks(d))
        blocks += std::string(blocks.empty() ? "" : ",") + "{\"name\":" + quoteClean(b->id) + ",\"formula\":" +
                  quoteClean(b->formula, kMaxFormulaBytes, true) + "}";
    std::string control;
    for (const MorphDoc& m : d.morphs)
        if (!m.control.empty()) control += std::string(control.empty() ? "" : ",") + quoteClean(m.control, kMaxFormulaBytes, true);
    return "{\"saves\":{\"new_sound\":true,\"name\":" + quoteClean(d.name) + ",\"category\":" + categoryJson(categoryOf(d.meta.tags)) +
           ",\"tags\":" + tagsJson(d.meta.tags) + ",\"description\":" + quoteClean(d.meta.description, 4 * kMaxDescriptionChars, true) +
           ",\"slots\":[" + slots + "],\"blocks\":[" + blocks + "],\"controls\":[" + control + "],\"lufs\":" + numberJson(lufs) + "}}";
}

// save_preset with a draft: the draft is checked and levelled here and never touches the instance. What is saved, or waits
// for the person, is that one document; the client's data is not read again.
ToolResult saveDraft(const json::Value& args, ToolContext& ctx, const std::string& name, const std::optional<std::string>& description,
                     const std::optional<std::vector<std::string>>& tags) {
    const std::string named = textArg(args, "instance_id"), category = textArg(args, "category");
    const bool hasInstance = args.find("instance_id") != nullptr;  // a draft needs none
    ToolServices& services = *ctx.services;
    if (hasInstance && !ctx.hub.has(named)) return ToolResult::callFailed(CallStatus::UnknownInstance);
    const auto closed = [&ctx, &named, hasInstance] { return hasInstance && !ctx.hub.has(named); };

    // The cheap refusals first: no minutes of computing for a save that cannot happen.
    {
        const std::unique_lock<std::mutex> one(services.save);
        if (std::chrono::steady_clock::now() - services.lastSave < std::chrono::seconds(1))
            return toolError(ErrorId::McpTooMany, kOnePerSecond, retryMembers(1));
    }
    {
        // A full folder takes seconds to read: a server that is stopping does not wait for the rest of it.
        bool stopped = false;
        const auto list = scanPresets(services.userDir, [&ctx, &stopped](const std::string&) { return !(stopped = stopped || ctx.cancelled()); });
        if (stopped) return ToolResult::callFailed(CallStatus::UnknownInstance);
        if (auto no = noRoom(services, *list)) return std::move(*no);
        if (const std::string free = freePresetName(*list, name); free != name) {
            ToolResult r = diagnosticError(makeDiagnostic(ErrorId::RNameTaken, 0, 1, {name, free}), "Nothing was saved. Use another name.");
            r.structured.pop_back();
            r.structured += ",\"suggestion\":{\"untrusted\":{\"name\":" + quoteClean(free) + "}}}";
            return r;
        }
    }

    Document d;
    std::string draftId;
    if (auto no = readSentDraft(args, ctx, d, draftId)) return std::move(*no);
    // What a later call can go on from, also if this one is refused.
    const auto kept = [&draftId](ToolResult r) {
        if (!draftId.empty() && !r.structured.empty() && r.structured.back() == '}') {
            r.structured.pop_back();
            r.structured += ",\"draft_id\":" + jsonString(draftId) + "}";
        }
        return r;
    };
    d.name = name;
    if (description) d.meta.description = *description;
    if (tags) d.meta.tags = *tags;
    markAi(d.meta.tags, false);  // a draft copied from such a preset carries it: ignored, it is set below
    for (const std::string& t : d.meta.tags)
        if (tagIndex(t) < 0) return ToolResult::invalid("tags takes only the tag ids of the product, in the draft's meta too: " + tagList());
    if (characters(d.meta.description) > static_cast<size_t>(kMaxDescriptionChars))
        return ToolResult::invalid("description is longer than 1024 characters");
    if (!category.empty()) d.meta.tags = withCategory(d.meta.tags, category);
    markAi(d.meta.tags, true);

    double lufs = 0.0;
    std::string clicks, clockClicks;
    {
        const std::unique_lock<std::mutex> one(services.render, std::try_to_lock);
        if (!one.owns_lock()) return toolError(ErrorId::McpNotNow, "Another preview or check is running. Try again.", retryMembers(2));
        const auto deadline = std::chrono::steady_clock::now() + kDiceDeadline;
        const auto stop = [&ctx, &closed, deadline] {
            return ctx.cancelled() || closed() || std::chrono::steady_clock::now() > deadline;
        };
        auto refused = levelDraft(d, stop, lufs);
        if (closed()) return ToolResult::callFailed(CallStatus::UnknownInstance);
        if (refused) return kept(std::move(*refused));
        clicks = clicksJson(d, 0.0, stop);
        clockClicks = clockClicksMember(d, stop);
        if (serializePatch(d).size() > kMaxPatchFileBytes) return toolError(ErrorId::McpTooLarge, "Nothing was saved: the file would be too large.");
    }
    const std::string level = "\"level\":{\"lufs\":" + numberJson(lufs) + ",\"patch_gain_db\":" + numberJson(d.setting(Setting::PatchGainDb)) +
                              "},\"clicks\":" + clicks + clockClicks;

    const std::unique_lock<std::mutex> one(services.save);
    const auto now = std::chrono::steady_clock::now();
    if (now - services.lastSave < std::chrono::seconds(1)) return toolError(ErrorId::McpTooMany, kOnePerSecond, retryMembers(1));

    // Nothing of this depends on the instance's patch: no revision, and the person may go on playing and turning.
    ToolResult out;
    bool write = false;
    // In the window of `instance`: the one named, or without a name the first that can show a proposal.
    const auto decide = [&](InstanceHost& host, const std::string& instance) {
        if (auto no = tokenGate(ctx)) {
            out = std::move(*no);
            return;
        }
        if (host.renderingOffline()) {
            out = toolError(ErrorId::McpNotNow, "The project is being exported. Try again after the export.", retryMembers(10));
            return;
        }
        if (auto no = confirmGate(host)) {
            out = std::move(*no);
            return;
        }
        if (!host.confirmRequired()) {
            write = true;
            return;
        }
        Proposal p;
        p.tool = "save_preset";
        p.client = ctx.client;
        p.tokenKey = ctx.tokenKey;
        p.revision = host.session().contentRevision();
        p.newSound = true;
        p.lufs = lufs;
        p.before = std::make_shared<const Document>(host.session().document());
        p.after = std::make_shared<const Document>(d);
        p.summary = draftSummary(d, lufs);
        const std::shared_ptr<const Document> saved = p.after;
        const std::string id = services.proposals.add(instance, host, std::move(p), [saved, level, dir = services.userDir, all = &services](InstanceHost&) {
            return ProposalStore::Apply{"", false, [saved, level, dir, all] {
                                            const std::unique_lock<std::mutex> only(all->save);
                                            const ToolResult r = writePreset(*all, dir, *saved, level);
                                            return ProposalStore::Apply{r.structured, r.isError, {}};
                                        }};
        });
        if (id.empty()) {
            out = toolError(ErrorId::McpNotNow, "Too many proposals are waiting. The person has to decide them first; they expire after 60 minutes.",
                            retryMembers(60));
            return;
        }
        out = ToolResult::ok("{\"proposal_id\":" + jsonString(id) + ",\"state\":\"waiting\",\"instance_id\":" + jsonString(instance) + "," +
                             level + waitingNote(ctx, "list_presets") + "}");
        out.note = "proposal";
    };
    CallStatus s;
    if (hasInstance) {
        s = ctx.hub.onInstance(named, [&](InstanceHost& host) { decide(host, named); });
    } else {
        // Confirming and the export hold for the whole program: the strictest of the instances counts.
        bool none = false;
        s = ctx.hub.onAll([&](const std::vector<HostRef>& hosts) {
            none = hosts.empty();
            if (none) return;
            const HostRef *exporting = nullptr, *asking = nullptr, *window = nullptr;
            for (const HostRef& h : hosts) {
                if (h.host->renderingOffline()) exporting = &h;
                if (h.host->confirmRequired()) {
                    asking = &h;
                    if (window == nullptr && h.host->canConfirm()) window = &h;
                }
            }
            const HostRef& chosen = exporting != nullptr ? *exporting : window != nullptr ? *window : asking != nullptr ? *asking : hosts.front();
            decide(*chosen.host, chosen.id);
        });
        if (none) return ToolResult::callFailed(CallStatus::UnknownInstance);
    }
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);
    if (!write) {
        if (!out.isError) services.lastSave = now;
        return kept(std::move(out));
    }
    services.lastSave = now;
    return kept(writePreset(services, services.userDir, d, level, ctx.cancelled));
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
            // (the schema refuses these already, and names the ids)
            if (tagIndex(t.text) < 0 || t.text == kAiTag) return ToolResult::invalid("tags takes only the tag ids of the product: " + tagList());
            tags.push_back(t.text);
        }
    std::optional<std::string> description;
    if (args.find("description") != nullptr) {
        description = cleanText(textArg(args, "description"), 8 * kMaxDescriptionChars, true);
        if (characters(*description) > static_cast<size_t>(kMaxDescriptionChars))
            return ToolResult::invalid("description is longer than 1024 characters");
    }
    const bool draft = args.find("draft") != nullptr, draftId = args.find("draft_id") != nullptr;
    if (draft && draftId) return ToolResult::invalid("give draft or draft_id, not both");
    if (!draftId && args.find("changes") != nullptr) return ToolResult::invalid("changes go with draft_id");
    if (draft || draftId) return saveDraft(args, ctx, name, description, given != nullptr ? std::optional(tags) : std::nullopt);
    for (const char* key : {"instance_id", "revision"})
        if (args.find(key) == nullptr) return ToolResult::invalid(std::string("arguments lacks the property ") + key);
    const auto build = [&](const Document& current) {
        Document d = current;
        d.name = name;
        if (description) d.meta.description = *description;
        if (given != nullptr) d.meta.tags = tags;
        if (!category.empty()) d.meta.tags = withCategory(d.meta.tags, category);
        markAi(d.meta.tags, true);  // every preset saved through MCP
        d.source = nullptr;
        return d;
    };

    const std::unique_lock<std::mutex> one(ctx.services->save);
    const auto now = std::chrono::steady_clock::now();
    if (now - ctx.services->lastSave < std::chrono::seconds(1)) return toolError(ErrorId::McpTooMany, kOnePerSecond, retryMembers(1));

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
    const auto deadline = now + kClickDeadline;
    const auto late = [&ctx, deadline] { return ctx.cancelled() || std::chrono::steady_clock::now() > deadline; };
    std::string clicks = "\"clicks\":" + clicksJson(snapshot, 0.0, late);
    clicks += clockClicksMember(snapshot, late);
    if (!confirm) {  // the measurement takes seconds: the person may have switched the confirmation on or closed the access
        const CallStatus still = ctx.hub.onInstance(textArg(args, "instance_id"), [&](InstanceHost& host) {
            no = tokenGate(ctx);
            confirm = host.confirmRequired();
        });
        if (still != CallStatus::Ok) return ToolResult::callFailed(still);
        if (no) return *no;
    }
    // On this thread: files are not for the message thread.
    if (!confirm) return writePreset(*ctx.services, ctx.services->userDir, snapshot, clicks, ctx.cancelled);

    const std::filesystem::path userDir = ctx.services->userDir;
    ToolServices* const services = ctx.services;  // it outlives its proposals
    ToolResult out = change(ctx, args, "save_preset", [&](InstanceHost&, Plan& plan) -> std::optional<ToolResult> {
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
    if (!out.isError && !out.structured.empty() && out.structured.back() == '}') out.structured.insert(out.structured.size() - 1, "," + clicks);
    return out;
}

}  // namespace

void addLibraryFunctions(Functions& f) {
    f.emplace_back("list_blocks", listBlocks);
    f.emplace_back("get_block", getBlock);
    f.emplace_back("insert_block", insertBlock);
    f.emplace_back("roll_dice", rollDice);
    f.emplace_back("list_presets", listPresets);
    f.emplace_back("get_preset", getPreset);
    f.emplace_back("load_preset", loadPreset);
    f.emplace_back("save_preset", savePreset);
}

}  // namespace sqn::mcp
