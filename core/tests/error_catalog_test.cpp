// Checks the error catalogue (core/errors/errors.json -> error_catalog.h) against the real core:
// every entry's example produces exactly that ID with the documented placeholder values, IDs are unique,
// every ID has both help pages, and the 4096-character limit has its own ID.
#include <future>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "sqn/blocks.h"
#include "sqn/dice.h"
#include "sqn/cost.h"
#include "sqn/engine.h"
#include "sqn/formula.h"
#include "sqn/mcp/endpoint.h"
#include "sqn/patch_file.h"
#include "sqn/preset_files.h"
#include "sqn/session.h"
#include "sqn/theme.h"

namespace {
using namespace sqn;

int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++gChecks;                                                                  \
        if (!(cond)) {                                                              \
            ++gFailures;                                                            \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                           \
    } while (0)

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out;
    if (s.empty()) return out;
    size_t start = 0;
    for (;;) {
        const size_t bar = s.find('|', start);
        out.push_back(s.substr(start, bar == std::string::npos ? bar : bar - start));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return out;
}

Role roleFromName(const char* n) {
    const std::string s = n;
    if (s == "Osc") return Role::Osc;
    if (s == "Pitch") return Role::Pitch;
    if (s == "Amp") return Role::Amp;
    if (s == "Filter") return Role::Filter;
    if (s == "Shaper") return Role::Shaper;
    if (s == "Note-Index") return Role::NoteIndex;
    return Role::Gate;
}

std::string repeat(const std::string& unit, int n, const std::string& first = "") {
    std::string s = first;
    for (int i = 0; i < n; ++i) s += unit;
    return s;
}

// Examples of the command layer: the last command of each case must fail with exactly the catalogued ID.
std::vector<Diagnostic> runCommandGen(const std::string& key) {
    Document d;
    auto slot = [&](Role r, const char* f, SlotId pitch = 0) {
        SlotDoc s;
        s.id = d.nextSlotId++;
        s.role = r;
        s.formula = f;
        s.pitchSource = pitch;
        d.slots.push_back(s);
    };
    auto run = [&](const Command& c) { return applyCommand(d, c).errors; };
    slot(Role::Osc, "0.5 * sin1(ph) + 0.25");
    if (key == "slot_missing") return run(SetFormula{99, "1"});
    if (key == "index_out_of_range") return run(AddSlot{0, 5, {}});
    if (key == "slot_limit") {
        for (int i = 1; i < 8; ++i) slot(Role::Amp, "1");
        return run(AddSlot{});
    }
    if (key == "oversampling_3") {
        slot(Role::Shaper, "x");
        return run(SetSlotOption{2, SlotOption::Oversample, 3});
    }
    if (key == "option_wrong_role") return run(SetSlotOption{1, SlotOption::Oversample, 2});
    if (key == "bad_pitch_source") {
        d.slots[0].role = Role::Pitch;
        d.slots[0].formula = "0";
        slot(Role::Osc, "sin1(ph)", 1);
        return run(RemoveSlot{1});
    }
    if (key == "chain_forward_read") {
        slot(Role::Amp, "s1");
        return run(MoveSlot{1, 1});
    }
    if (key == "slot_referenced") {
        slot(Role::Amp, "s1");
        return run(RemoveSlot{1});
    }
    if (key == "name_too_long") return run(RenameParam{ParamKind::Knob, 0, std::string(15, 'a')});
    if (key == "name_bad_chars") return run(RenameParam{ParamKind::Knob, 0, "a\nb"});
    if (key == "value_nan") return run(SetParam{ParamKind::Knob, 0, NAN});
    if (key == "value_range") return run(SetParam{ParamKind::Macro, 0, 2.0f});
    if (key == "range_bad") return run(SetParamRange{ParamKind::Knob, 0, 5.0f, 5.0f});
    if (key == "range_macro") return run(SetParamRange{ParamKind::Macro, 0, 0.0f, 2.0f});
    if (key == "constant_lost") {
        run(BindConstant{0, 1, 0, 0});
        return boundConstantWarnings(d, SetFormula{1, "sin1(ph)"});
    }
    if (key == "param_index") return run(SetParam{ParamKind::Macro, 8, 0.5f});
    if (key == "formula_too_long") return run(SetFormula{1, std::string(20000, '1')});
    if (key == "constant_missing") return run(UnbindConstant{42});
    if (key == "constant_ordinal") return run(BindConstant{0, 1, 3, 0});
    if (key == "knob_bound") {
        run(BindConstant{0, 1, 0, 0});
        return run(BindConstant{0, 1, 1, 0});
    }
    if (key == "constant_bound") {
        run(BindConstant{0, 1, 0, 0});
        return run(BindConstant{0, 1, 0, 1});
    }
    if (key == "busy") {
        struct Reenter : Listener {
            Session* s = nullptr;
            std::vector<Diagnostic> errors;
            void documentChanged(const ChangeInfo&) override { errors = s->execute(SetParam{ParamKind::Knob, 1, 1.0f}).errors; }
        } l;
        Session s(d);
        l.s = &s;
        s.addListener(&l);
        s.execute(SetParam{ParamKind::Knob, 0, 1.0f});
        return l.errors;
    }
    if (key == "node_source_missing" || key == "node_source_order" || key == "slot_read_by_node") {
        slot(Role::Amp, "1");
        MorphDoc m;
        m.present = true;
        m.a = {false, 1};
        m.b = {false, key == "node_source_missing" ? 99u : 2u};
        if (key == "node_source_order") m.b = {true, 1};  // morph1 reads morph1
        if (key == "slot_read_by_node") run(SetMorph{0, m});
        return key == "slot_read_by_node" ? run(RemoveSlot{1}) : run(SetMorph{0, m});
    }
    if (key == "bad_document") {
        slot(Role::Amp, "1");
        d.slots[1].id = d.slots[0].id;
        Document dup = d;
        Document empty;
        return applyCommand(empty, makeSetPatch(dup)).errors;
    }
    if (key == "batch_too_large") return run(makeBatch(std::vector<Command>(1025, ResetParam{ParamKind::Knob, 0})));
    if (key == "block_no_knobs" || key == "block_version" || key == "too_many_blocks") {
        const BlockLibrary& lib = BlockLibrary::builtin();
        slot(Role::Amp, "1");
        const SlotId amp = d.slots.back().id;
        if (key == "block_no_knobs")
            for (ParamDoc& k : d.knobs) k.name = "used";
        if (key == "block_version") {  // the patch comes with a newer copy than this library has
            BlockCopy newer = lib.get("heartbeat")->copy();
            newer.version = 2;
            d.blocks = {newer};
            slot(Role::Amp, "heartbeat(1.25, 0.035)");  // another caller (two Amp slots: only the library looks at it)
            return lib.makeInsertCommand(d, amp, "heartbeat", Lang::En).errors;
        }
        if (key == "too_many_blocks") {
            for (int i = 0; i < 33; ++i) {
                BlockCopy c;
                c.id = "block" + std::string(1, static_cast<char>('a' + i / 26)) + std::string(1, static_cast<char>('a' + i % 26));
                c.formula = "1";
                d.blocks.push_back(c);
            }
            return validateDocument(d);
        }
        return lib.makeInsertCommand(d, amp, "heartbeat", Lang::En).errors;
    }
    std::printf("unknown command example '%s'\n", key.c_str());
    return {};
}

// Examples of the MCP server: a refused request (the log line names the ID) or a tool call that fails with it.
// The MCP examples that need a running tool: the call runs on a second thread while this one is the message thread.
std::vector<Diagnostic> runMcpTool(const std::string& key) {
    using namespace sqn::mcp;
    struct Host : InstanceHost {
        Session s;
        bool offline = false;
        Host() { s.load(initDocument()); }
        Session& session() override { return s; }
        std::string displayName() override { return ""; }
        bool renderingOffline() override { return offline; }
        bool confirmRequired() override { return false; }
    } host;
    Hub hub;
    ToolServices services;
    ToolRegistry tools;
    addAllTools(tools);
    const std::string id = hub.add(host);
    const auto call = [&](const char* tool, const std::string& arguments) {
        json::Value args;
        Diagnostic err;
        if (!json::parse(arguments, args, err)) return ToolResult{};
        ToolContext ctx{hub, [] { return false; }, &services, ""};
        auto running = std::async(std::launch::async, [&] { return tools.find(tool)->call(args, ctx); });
        while (running.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready) hub.service();
        return running.get();
    };
    const auto write = [&](const std::string& more, long long revision = -1) {
        if (revision < 0) revision = static_cast<long long>(host.s.contentRevision());
        return "{\"instance_id\":\"" + id + "\",\"revision\":" + std::to_string(revision) + more + "}";
    };
    const std::string instance = "{\"instance_id\":\"" + id + "\"";
    ToolResult r;
    if (key == "mcp_proposal_gone") r = call("get_proposal", instance + ",\"proposal_id\":\"none\"}");
    else if (key == "mcp_not_now") { host.offline = true; r = call("undo", write("")); }
    else if (key == "mcp_stale_revision") r = call("undo", write("", 0));
    else if (key == "mcp_unknown_preset") r = call("load_preset", write(",\"id\":\"factory:none\""));
    else if (key == "mcp_setting_locked") r = call("set_setting", write(",\"name\":\"limiter\",\"value\":0"));
    else if (key == "mcp_render_limit") r = call("render_preview", instance + ",\"hold_seconds\":30}");
    else if (key == "mcp_unknown_reference") r = call("get_reference", "{\"name\":\"nothing\"}");
    else if (key == "mcp_nothing_to_undo") r = call("undo", write(""));
    else if (key == "mcp_no_free_knob" || key == "mcp_no_knob_for_number") {
        SlotId osc = 0;
        for (const SlotDoc& slot : host.s.document().slots)
            if (slot.role == Role::Osc) osc = slot.id;
        std::string formula = "sin(tau * ph)^2.0";
        if (key == "mcp_no_free_knob") {
            formula = "0.5 * sin(tau * ph)";
            for (int k = 0; k < kNumKnobs; ++k) host.s.execute(RenameParam{ParamKind::Knob, k, "used"});
        }
        host.s.execute(makeFormulaEdit(host.s.document(), osc, formula));
        r = call("number_to_knob", write(",\"slot\":" + std::to_string(osc) + ",\"ordinal\":0"));
    }
    else if (key == "mcp_unknown_block") r = call("get_block", "{\"id\":\"none\"}");
    else if (key == "mcp_draft_refused")  // a draft that plays nothing; the folder is a temporary one and stays empty
        services.userDir = std::filesystem::temp_directory_path() / ("sqn-catalog-mcp-" + std::to_string(std::random_device{}())),
        r = call("save_preset", instance + ",\"name\":\"Nothing\",\"draft\":{\"format\":\"sqn-patch\",\"formatVersion\":5,\"languageVersion\":1,\"slots\":[{\"id\":1,\"role\":\"osc\",\"formula\":\"0\"}]}}");
    else if (key == "mcp_unknown_draft") r = call("render_preview", "{\"draft_id\":\"none\"}");
    else if (key == "mcp_audio_off") r = call("render_preview", instance + ",\"hold_seconds\":0.1,\"include_audio\":true}");
    else if (key == "mcp_limiter_kept") {
        Document d = initDocument();
        d.settings[static_cast<size_t>(Setting::Limiter)] = 0;
        std::string text;
        json::writeString(text, serializePatch(d));
        r = call("load_patch", write(",\"patch\":" + text));
    } else if (key == "mcp_block_version") {
        SlotId amp = 0;  // heartbeat is an Amp block
        for (const SlotDoc& slot : host.s.document().slots)
            if (slot.role == Role::Amp) amp = slot.id;
        const std::string insert = ",\"slot\":" + std::to_string(amp) + ",\"id\":\"heartbeat\"";
        r = call("insert_block", write(insert));
        SlotDoc other;  // another slot calls the block too: switching versions would change it
        other.role = Role::Gate;
        other.formula = "heartbeat(1.25, 0.035)";
        host.s.execute(AddSlot{0, -1, other});
        std::vector<BlockCopy> blocks = host.s.document().blocks;
        if (blocks.empty()) return {};
        blocks[0].version += 1;
        host.s.execute(SetBlocks{blocks});
        r = call("insert_block", write(insert));
    } else {
        std::printf("unknown mcp example '%s'\n", key.c_str());
        return {};
    }
    // A warning stands inside a good answer, an error names itself.
    for (const ErrorInfo& e : kErrorCatalog)
        if (std::string(e.name) == key && (r.errorId == e.code || r.structured.find(std::string("\"") + e.code + "\"") != std::string::npos))
            return {makeDiagnostic(e.id, 0, 1)};
    std::printf("  %s: %s\n", key.c_str(), r.structured.substr(0, 300).c_str());
    return {};
}

std::vector<Diagnostic> runMcpGen(const std::string& key) {
    using namespace sqn::mcp;
    Hub hub(std::chrono::milliseconds(1));  // nobody serves the message thread: the busy case
    ToolRegistry tools;
    addAllTools(tools);
    Endpoint endpoint(hub, tools, {});
    const std::string token(64, 'a');
    HttpRequest req;
    req.method = "POST";
    req.target = "/mcp";
    req.headers = {{"host", "127.0.0.1:47800"}, {"content-type", "application/json"}, {"authorization", "Bearer " + token}};
    req.hasContentLength = true;
    std::string code;
    if (key == "mcp_tool_off") {  // refused by the protocol layer, before the tool is reached
        ToolServices services;
        services.basicTools = true;
        EndpointOptions options;
        options.services = &services;
        Endpoint off(hub, tools, options);
        req.headers.insert(req.headers.end(), {{"mcp-protocol-version", kProtocolVersion}, {"mcp-method", "tools/call"}, {"mcp-name", "render_preview"}});
        req.body = std::string("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"render_preview\",\"_meta\":{") +
                   "\"io.modelcontextprotocol/protocolVersion\":\"" + kProtocolVersion + "\",\"io.modelcontextprotocol/clientCapabilities\":{}}}}";
        LogEntry log;
        (void)off.handle(req, [] { return false; }, log);
        code = log.error;
    } else if (key == "mcp_unknown_instance" || key == "mcp_plugin_busy") {
        ToolContext ctx{hub, [] { return false; }};
        if (key == "mcp_plugin_busy") {
            struct Host : InstanceHost {
                Session s;
                Session& session() override { return s; }
                std::string displayName() override { return ""; }
            } host;
            code = ToolResult::callFailed(hub.onInstance(hub.add(host), [](InstanceHost&) {})).errorId;
        } else {
            code = ToolResult::callFailed(hub.onInstance("no-such-id", [](InstanceHost&) {})).errorId;
        }
    } else if (key != "mcp_token" && key != "mcp_origin" && key != "mcp_too_large" && key != "mcp_too_many") {
        return runMcpTool(key);
    } else {
        LogEntry log;
        if (key == "mcp_token") req.headers.pop_back();
        else if (key == "mcp_origin") req.headers.emplace_back("origin", "http://example.com");
        else if (key == "mcp_too_large") {
            const std::string big = "POST /mcp HTTP/1.1\r\nContent-Length: 3145728\r\n\r\n";
            if (parseHead(big, req).status != 413) return {};
            return {makeDiagnostic(ErrorId::McpTooLarge, 0, 1)};
        } else if (key == "mcp_too_many") {
            for (int i = 0; i < 20; ++i) (void)endpoint.checkHead(req, 47800, token, log);
        }
        (void)endpoint.checkHead(req, 47800, token, log);
        code = log.error;
    }
    for (const ErrorInfo& e : kErrorCatalog)
        if (code == e.code) return {makeDiagnostic(e.id, 0, 1)};
    return {};
}

// Examples of the dice: a start patch and a request that must give exactly the catalogued ID.
std::vector<Diagnostic> runDiceGen(const std::string& key) {
    Document d = fromPatchDef(PatchDef{});
    d.slots = {{1, "", Role::Osc, "sin(tau * ph)"}};
    d.nextSlotId = 2;
    DiceRequest q;
    q.mode = DiceMode::Mutate;
    const std::atomic<uint64_t> job{0};
    if (key == "dice_bad_seed") return {parseDiceInput("7K3M").error};
    if (key == "dice_other_version") return {parseDiceInput("KICK9-050-7K3M-9QXD").note};
    if (key == "dice_all_rejected") d.slots[0].formula = "sin(", d.locks.slots = {1}, q.mode = DiceMode::New;
    else if (key == "dice_no_room") {
        q.mode = DiceMode::New;
        for (int k = 0; k < kNumKnobs; ++k) d.locks.knobs.push_back(k);
    } else if (key != "dice_nothing_to_mutate") {
        std::printf("unknown dice example '%s'\n", key.c_str());
        return {};
    }
    return {roll(d, q, job).error};
}

// Examples of the patch file format: the file text is built here, the loader must give exactly the catalogued ID.
// SQN-F015 is a warning, so its example reads the warnings.
// Examples of the theme loader: a file derived from Neon Cyber with exactly one fault.
std::vector<Diagnostic> runThemeGen(const std::string& key) {
    std::string t = serializeTheme(neonCyberTheme());
    auto swap = [&](const std::string& from, const std::string& to) {
        const size_t at = t.find(from);
        CHECK(at != std::string::npos);
        if (at != std::string::npos) t.replace(at, from.size(), to);
    };
    if (key == "theme_not_json") t = "{\"a\":1,}";
    else if (key == "theme_format_newer") swap("\"format\": 1", "\"format\": 2");
    else if (key == "theme_no_id") swap("  \"id\": \"neon-cyber\",\n", "");
    else if (key == "theme_bad_color") swap("\"bg\": \"#0A0A14\"", "\"bg\": \"red\"");
    else if (key == "theme_bad_font") swap("\"ui\": \"Space Grotesk\"", "\"ui\": \"Comic Sans\"");
    else if (key == "theme_unknown_field") swap("{\n", "{\n  \"colour\": 1,\n");
    else if (key == "theme_low_contrast") swap("\"comment\": \"#9C9CCB\"", "\"comment\": \"#3A3A70\"");
    return parseTheme(t, "example.json").diagnostics;
}

std::vector<Diagnostic> runFileGen(const std::string& key) {
    const std::string base =
        "{\"format\": \"sqn-patch\", \"formatVersion\": 1, \"languageVersion\": 1, \"slots\": [{\"id\": 1, \"role\": \"osc\", \"formula\": \"sin1(ph)\"}]}";
    auto with = [&](const std::string& a, const std::string& b) {
        std::string s = base;
        const size_t at = s.find(a);
        return at == std::string::npos ? s : s.replace(at, a.size(), b);
    };
    auto errors = [](const std::string& bytes) { return parsePatch(bytes).errors; };
    if (key == "file_too_large") return errors(std::string((1u << 20) + 1, ' '));
    if (key == "json_trailing_comma") return errors("{\"a\":1,}");
    if (key == "bad_utf8") return errors("{\"name\":\"\xff\"}");
    if (key == "too_deep") return errors(std::string(40, '['));
    if (key == "too_many_values") {
        std::string s = "[";
        for (int i = 0; i < 20001; ++i) s += "0,";
        return errors(s + "0]");
    }
    if (key == "duplicate_key") return errors("{\"format\": \"a\", \"format\": \"b\"}");
    if (key == "number_range") return errors("{\"a\":1e999}");
    if (key == "not_a_patch") return errors("{}");
    if (key == "version_zero") return errors(with("\"formatVersion\": 1", "\"formatVersion\": 0"));
    if (key == "version_newer") return errors(with("\"formatVersion\": 1", "\"formatVersion\": 6"));
    if (key == "language_newer") return errors(with("\"languageVersion\": 1", "\"languageVersion\": 3"));
    if (key == "missing_field") return errors(with("\"languageVersion\": 1, ", ""));
    if (key == "wrong_type") return errors(with("\"slots\"", "\"name\": 5, \"slots\""));
    if (key == "bad_value") return errors(with("\"osc\"", "\"banjo\""));
    if (key == "unknown_field") return parsePatch(with("\"slots\"", "\"colour\": 1, \"slots\"")).warnings;
    if (key == "migration_failed") {
        const std::vector<Migration> table = {{0, [](json::Value&) { return false; }}};
        return parsePatch(with("\"formatVersion\": 1", "\"formatVersion\": 0"), table).errors;
    }
    std::printf("unknown file example '%s'\n", key.c_str());
    return {};
}

// Examples of the block loader (SQN-B): a built-in block, broken in one place.
std::vector<Diagnostic> runBlockGen(const std::string& key) {
    const std::string good = builtinBlockFile("heartbeat");
    auto with = [&](const std::string& old, const std::string& neu) {
        std::string s = good;
        const size_t at = s.find(old);
        if (at == std::string::npos) std::printf("block example: '%s' not found\n", old.c_str());
        else s.replace(at, old.size(), neu);
        return parseBlock(s, "example.sqnblock").diagnostics;
    };
    if (key == "block_not_json") return with("\"sqn-block\",", "\"sqn-block\",,");
    if (key == "block_format") return with("\"formatVersion\": 1", "\"formatVersion\": 2");
    if (key == "block_no_formula") return with("\"formula\": \"gauss", "\"formulaX\": \"gauss");
    if (key == "block_id_reserved") return with("\"id\": \"heartbeat\"", "\"id\": \"sin\"");
    if (key == "block_bad_range") return with("\"min\": 0, \"max\": 4", "\"min\": 5, \"max\": 1");
    if (key == "block_bad_formula") return with("+ 0.7 * gauss", "+ k1 * gauss");
    if (key == "block_unknown_field") return with("\"category\"", "\"colour\": 1, \"category\"");
    if (key == "block_no_tooltip") return with("\"tooltip\": {\"de\"", "\"tooltip\": {\"da\"");
    std::printf("unknown block example '%s'\n", key.c_str());
    return {};
}

// Examples of the preset management: each one happens in a fresh temporary folder, with a trash that refuses.
std::vector<Diagnostic> runPresetGen(const std::string& key) {
    namespace fs = std::filesystem;
    struct NoTrash : Trash {
        bool moveToTrash(const fs::path&) override { return false; }
    } trash;
    const fs::path dir = fs::temp_directory_path() / ("sqn-catalog-" + std::to_string(std::random_device{}()));
    fs::create_directories(dir);
    auto write = [&dir](const char* file, const std::string& bytes) {
        fs::create_directories((dir / file).parent_path());
        std::ofstream(dir / file, std::ios::binary) << bytes;
    };
    PresetFolder folder(dir, trash);
    Document d = initDocument();
    d.name = "Mine";
    std::vector<Diagnostic> out;
    auto add = [&out](const std::optional<Diagnostic>& e) {
        if (e) out.push_back(*e);
    };
    if (key == "preset_folder") {
        write("Presets", "a file");
        add(scanPresets(dir)->folderProblem);
    } else if (key == "preset_write") {
        fs::create_directories(dir / "Presets" / "Bass.sqnpatch");  // a folder in the way of the file
        add(folder.save(d, "user:Bass.sqnpatch", 0, true).error);
    } else if (key == "preset_name") {
        d.name = "a/b";
        add(folder.saveAs(d).error);
    } else if (key == "preset_taken") {
        d.name = "Bass";
        add(folder.saveAs(d).error);
    } else if (key == "preset_trash") {
        folder.saveAs(d);
        add(folder.remove("user:Mine.sqnpatch"));
    } else if (key == "preset_changed") {
        const PresetWrite w = folder.saveAs(d);
        write("Presets/Mine.sqnpatch", "changed");
        add(folder.save(d, w.key, w.fileHash).error);
    } else if (key == "preset_import") {
        write("empty.sqnpatch", "");
        const PresetImport r = folder.importFiles({dir / "empty.sqnpatch"});
        if (!r.rejected.empty()) out.push_back(r.rejected[0].reason);
    } else if (key == "preset_many") {
        for (int i = 0; i <= static_cast<int>(kMaxUserPresets); ++i) write(("Presets/" + std::to_string(i) + ".sqnpatch").c_str(), "x");
        add(scanPresets(dir)->limitNote);
    } else if (key == "preset_favourites") {
        write("favourites.json", "x");
        add(scanPresets(dir)->favouritesProblem);
    } else {
        std::printf("unknown preset example '%s'\n", key.c_str());
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    return out;
}

// 36 different `pow` terms on a Shaper input: about 78 model ns each at 8x oversampling (cost rule examples).
std::string powSum(const char* in) {
    std::vector<std::string> t;
    for (int i = 1; i <= 36; ++i) t.push_back(std::string("pow(abs(") + in + ") + " + std::to_string(i * 13) + ".5, 1.3)");
    while (t.size() > 1) {  // a balanced sum: a left-nested one would be 36 levels deep
        std::vector<std::string> next;
        for (size_t i = 0; i + 1 < t.size(); i += 2) next.push_back("(" + t[i] + " + " + t[i + 1] + ")");
        if (t.size() % 2) next.push_back(t.back());
        t = std::move(next);
    }
    return t[0];
}

// Examples that are too long to put into the JSON file: returns the diagnostics of the first error.
std::vector<Diagnostic> runGen(const std::string& key) {
    auto formula = [](const std::string& f) { return compileFormula(f).errors; };
    auto nodes = [](PatchDef p) {
        std::vector<Diagnostic> d;
        for (auto& e : compilePatch(p).nodeErrors) d.push_back(e.diag);
        return d;
    };
    auto morph = [](PatchDef& p, int a, int b) {
        p.morphs[0].present = true;
        p.morphs[0].a = {false, a};
        p.morphs[0].b = {false, b};
    };
    if (key == "node_unit_mismatch") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Amp, "1", -1}, {Role::Osc, "morph1", -1}};
        morph(p, 0, 1);
        return nodes(p);
    }
    if (key == "morph_form_mismatch") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph) * k1", -1}, {Role::Osc, "saw(ph) * k1", -1}, {Role::Amp, "morph1", -1}};
        morph(p, 0, 1);
        p.morphs[0].method = NodeMethod::Params;
        return nodes(p);
    }
    if (key == "morph_control_invalid") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Osc, "saw(ph)", -1}, {Role::Amp, "morph1", -1}};
        morph(p, 0, 1);
        p.morphs[0].control = "ph";
        return nodes(p);
    }
    auto patch = [](PatchDef p) {
        std::vector<Diagnostic> d;
        for (auto& e : compilePatch(p).errors) d.push_back(e.diag);
        return d;
    };
    if (key == "source_4097_chars") return formula(std::string(4097, '1'));
    if (key == "sum_of_200_terms") return formula(repeat(" + t", 200, "t"));
    if (key == "nested_40_brackets") return formula(repeat("(", 40) + "t" + repeat(")", 40));
    if (key == "17_integ") return formula(repeat(" + integ(t)", 16, "integ(t)"));
    if (key == "patch_9_slots") {
        PatchDef p;
        for (int i = 0; i < 9; ++i) p.slots.push_back({i == 0 ? Role::Osc : Role::Pitch, "0", -1});
        return patch(p);
    }
    if (key == "patch_two_amp") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Amp, "1", -1}, {Role::Amp, "1", -1}};
        return patch(p);
    }
    if (key == "patch_no_osc") {
        PatchDef p;
        p.slots = {{Role::Amp, "1", -1}};
        return patch(p);
    }
    if (key == "patch_pitch_source_forward") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", 1}, {Role::Pitch, "0", -1}};
        return patch(p);
    }
    if (key == "patch_osc_oversampling") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1, 2, false}};
        return patch(p);
    }
    if (key == "patch_14_delays") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)" + repeat(" + 0.01 * delay(k1, 0.01)", 14), -1}};
        return patch(p);
    }
    if (key == "patch_too_expensive") {  // two Shaper slots at 8x: one voice is over the whole budget
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, powSum("s1"), -1, 8, true}, {Role::Shaper, powSum("s2"), -1, 8, true}};
        return patch(p);
    }
    if (key == "patch_limited") {  // one such Shaper: affordable, but only one voice, the Polyphony setting is 16
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Shaper, powSum("s1"), -1, 8, true}};
        Session s(fromPatchDef(p));
        return s.status().cost.limited ? std::vector<Diagnostic>{s.status().limitNote} : std::vector<Diagnostic>{};
    }
    if (key == "amp_no_release") {  // a warning of the session status, not an error: Amp `1` never falls
        PatchDef p;
        p.slots = {{Role::Amp, "1"}, {Role::Osc, "sin1(ph)", -1}};
        Session s(fromPatchDef(p));
        return s.status().ampNoRelease ? std::vector<Diagnostic>{s.status().ampNote} : std::vector<Diagnostic>{};
    }
    auto block = [](Role role, const char* formula, double maxHz) {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1}, {role, formula, -1}};
        p.blocks = {BlockLibrary::builtin().get("heartbeat")->copy()};
        if (maxHz > 0) p.blocks[0].id = "buzz", p.blocks[0].maxFrequencyHz = maxHz;
        return p;
    };
    if (key == "block_wrong_role") {
        PatchDef p = block(Role::Amp, "1", 0);
        p.slots = {{Role::Osc, "heartbeat(1.25, 0.035)", -1}};
        return patch(p);
    }
    if (key == "block_copy_invalid") {
        PatchDef p = block(Role::Amp, "heartbeat(1.25, 0.035)", 0);
        p.blocks[0].formula = "k1";
        return patch(p);
    }
    if (key == "block_raises_rate") {  // a warning, not an error
        std::vector<Diagnostic> d;
        for (auto& e : compilePatch(block(Role::Amp, "buzz(1, 0.1)", 2000)).warnings) d.push_back(e.diag);
        return d;
    }
    if (key.rfind("mcp_", 0) == 0) return runMcpGen(key);
    std::printf("unknown example generator '%s'\n", key.c_str());
    return {};
}

bool fileExists(const std::string& path) { return std::ifstream(path).good(); }

}  // namespace

int main() {
    std::set<std::string> codes, names;
    for (const ErrorInfo& info : kErrorCatalog) {
        const std::string code = info.code;
        CHECK((code.rfind("SQN-P", 0) == 0 || code.rfind("SQN-C", 0) == 0 || code.rfind("SQN-F", 0) == 0 || code.rfind("SQN-T", 0) == 0 || code.rfind("SQN-B", 0) == 0 ||
               code.rfind("SQN-R", 0) == 0 || code.rfind("SQN-D", 0) == 0 || code.rfind("SQN-M", 0) == 0) && code.size() == 8);
        CHECK(codes.insert(code).second);  // no duplicate IDs
        CHECK(names.insert(info.name).second);
        CHECK(&errorInfo(info.id) == &info);
        // Both languages render without leftover placeholders.
        const std::vector<std::string> exArgs = split(info.exampleArgs);
        CHECK(exArgs.size() == split(info.params).size());
        for (char lang : {'e', 'd'}) {
            const std::string m = renderMessage(info.id, exArgs, lang);
            CHECK(!m.empty() && m.find('{') == std::string::npos);
        }
        CHECK(*info.titleDe && *info.titleEn);
        // Both help pages exist.
        for (const char* lang : {"de", "en"})
            CHECK(fileExists(std::string(SQN_REPO_ROOT) + "/docs/help/" + lang + "/errors/" + code + ".md"));

        if (info.defensive) continue;  // cannot trigger with today's limits (see the catalogue entry)
        // The example must produce exactly this ID and the documented placeholder values.
        std::vector<Diagnostic> errs;
        if (info.exampleFormula) {
            CompileOptions opt;
            if (info.exampleSlot > 0) opt.slotIndex = info.exampleSlot - 1;
            if (info.exampleRole) {
                const Role r = roleFromName(info.exampleRole);
                opt.allowPhase = r == Role::Osc;
                opt.allowX = r == Role::Shaper;
                opt.noteIndex = r == Role::NoteIndex;
                opt.audioRate = isAudioRate(r);
            }
            errs = compileFormula(info.exampleFormula, opt).errors;
        } else {
            const std::string key = info.exampleGen ? info.exampleGen : "";
            errs = code.rfind("SQN-D", 0) == 0 ? runDiceGen(key) : code.rfind("SQN-C", 0) == 0 ? runCommandGen(key) : code.rfind("SQN-F", 0) == 0 ? runFileGen(key) : code.rfind("SQN-T", 0) == 0 ? runThemeGen(key) : code.rfind("SQN-B", 0) == 0 ? runBlockGen(key) : code.rfind("SQN-R", 0) == 0 ? runPresetGen(key) : runGen(key);
        }
        CHECK(errs.size() == 1);
        if (errs.size() == 1) {
            if (errs[0].code != code || errs[0].args != exArgs)
                std::printf("  %s: example gave %s\n", info.code, errs[0].code.c_str());
            CHECK(errs[0].code == code);
            CHECK(errs[0].id == info.id);
            CHECK(errs[0].args == exArgs);
            CHECK(errs[0].message == renderMessage(info.id, exArgs, 'e'));
        }
    }
    CHECK(codes.size() == static_cast<size_t>(kErrorCatalogSize));

    // The 4096-character limit has its own ID and is checked before anything is parsed.
    CHECK(compileFormula(std::string(4096, ' ') + "1").errors[0].id == ErrorId::SourceTooLong);
    CHECK(compileFormula(std::string(4096, '1')).errors[0].id != ErrorId::SourceTooLong);  // exactly the limit is allowed
    CHECK(compileFormula(std::string(5000, '\0')).errors[0].id == ErrorId::SourceTooLong);

    // Unknown characters (NUL, control, UTF-8 bytes) are shown as hex, printable ones as themselves.
    CHECK(compileFormula(std::string("t\0", 2)).errors[0].args[0] == "0x00");
    CHECK(compileFormula("t \xC3\xA4").errors[0].args[0] == "0xC3");
    CHECK(compileFormula("t $").errors[0].args[0] == "$");

    std::printf("%d checks, %d failures, %d catalogue entries\n", gChecks, gFailures, kErrorCatalogSize);
    return gFailures == 0 ? 0 : 1;
}
