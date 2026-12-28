// SPDX-License-Identifier: AGPL-3.0-only
// What the tool files share. Everything that takes an InstanceHost runs on the message thread, inside a job of the hub.
#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sqn/mcp/text.h"
#include "sqn/mcp/tools.h"
#include "sqn/preset_files.h"

namespace sqn::mcp {

struct ToolText {
    const char *name, *title;
    bool readOnly;
    const char *description, *inputSchema, *example;
    bool basic;
    const char* basicDescription;
};

using ToolFunction = std::function<ToolResult(const json::Value&, ToolContext&)>;
using Functions = std::vector<std::pair<std::string_view, ToolFunction>>;

void addReadFunctions(Functions&);
void addPatchFunctions(Functions&);
void addLibraryFunctions(Functions&);
void addRenderFunctions(Functions&);
const char* instructions(bool basic);
// ,"note":... for an answer "waiting" while get_proposal is not offered; "" otherwise. `shows`: the tool that tells.
std::string waitingNote(const ToolContext& ctx, const char* shows);

inline constexpr size_t kMaxName = 128, kMaxMessage = 512, kMaxListed = 32;

// ---- drafts (tools_draft.cpp): a patch of the client's that never becomes the instance's (spec 5.2, 5.3)
// Parses, cleans and compiles it like load_patch does; nothing: `out` holds it.
std::optional<ToolResult> readDraft(const json::Value& draft, Document& out);
// The `draft` of a call, or the kept `draft_id` with its `changes`: exactly one of the two is in `args`. Checked like
// readDraft; `draftId` is the id it is kept under now ("" if it is too large to keep).
std::optional<ToolResult> readSentDraft(const json::Value& args, ToolContext& ctx, Document& out, std::string& draftId);
// A saved preset as render_preview plays it: cleared of what belongs to the person and checked like a draft.
std::optional<ToolResult> readPreset(const std::filesystem::path& userDir, const std::string& id, Document& out);
// The safety net and the factory level (patch_gain_db is set); nothing: passed, `lufs` is the level reached.
std::optional<ToolResult> levelDraft(Document& d, const std::function<bool()>& stop, double& lufs);
// The members that tell an unattended client whether to try again; negative: not by itself.
// Cleans every text of a patch a client wrote (spec 3.5): load_patch and drafts.
void cleanTexts(Document& d);

std::string retryMembers(int afterSeconds);
inline constexpr const char* kPresetGuideName = "preset_guide";
std::string presetGuideJson(bool basic);

// ---- clicks (tools_render.cpp)
// Jumps of the loudness, which are heard as clicks (spec 5.2): {"count":n,"seconds":[...],"strength":s}. "null" for an
// arpeggio (tag arp), which strikes again on purpose, or if it could not be played.
std::string clicksJson(const Document& d, double bpm, const std::function<bool()>& stop);
// ---- the step clock that clicks (sqn/clock_clicks.h; this is in tools_render.cpp)
// ,"clock_clicks":{"slots":[n],"hint":"..."} for an answer (spec 5.2), or "" (nothing found, or stopped).
std::string clockClicksMember(const Document& d, const std::function<bool()>& stop);

// ---- presets (tools_library.cpp)
// One id of list_presets: a preset of the library, or a template or whole sound. Empty: no such id.
struct Listed {
    std::optional<PresetEntry> preset;
    std::optional<Document> sound;
    std::string name;  // as list_presets gives it
};
// The id is only compared with the list; it is never made into a path. `cancelled`: true ends the reading.
Listed findListed(const std::filesystem::path& userDir, const std::string& id, const std::function<bool()>& cancelled = {});
ToolResult unknownPreset();

// ---- arguments (they passed the schema, so types and required members are known to be right)
std::string textArg(const json::Value& args, std::string_view key, std::string fallback = {});
std::optional<double> numberArg(const json::Value& args, std::string_view key);
int64_t intArg(const json::Value& args, std::string_view key, int64_t fallback = 0);
bool boolArg(const json::Value& args, std::string_view key);
std::optional<int> poolIndex(std::string_view name, char prefix, int count);  // "k12" -> 11

// ---- JSON
std::string quoteClean(std::string_view s, size_t maxBytes = kMaxName, bool newlines = false);  // cleaned, then quoted
std::string cleanedJson(const json::Value& v);  // every string (and member name) cleaned
std::string numberJson(double v);
std::string diagnosticJson(const Diagnostic& d, std::optional<uint32_t> slot = {});

// ---- errors
ToolResult toolError(ErrorId id, std::string_view hint, const std::string& extraMembers = {});
ToolResult diagnosticError(const Diagnostic& d, std::string_view hint, std::optional<uint32_t> slot = {});
ToolResult noServices();

// ---- changing (spec sections 4, 5 and 7)
struct Warnings {
    std::vector<std::string> items;  // JSON objects
    void add(ErrorId id, std::vector<std::string> args = {});
    void add(const Diagnostic& d);
    void add(const std::string& message);
    std::string json() const;
};

// A change that passed its checks. `apply` runs at once, or later when the person accepts the proposal.
struct Plan {
    std::function<ToolResult(InstanceHost&)> apply;
    std::function<ToolResult()> later;  // instead of apply: needs no instance and runs off the message thread
    std::shared_ptr<const Document> after;  // the patch as it would be; without it nothing can be accepted
    std::string summaryExtra;               // JSON members in front of the computed changes ("loads":...)
};
// Looks at the instance and either fills the plan or returns why not.
using Build = std::function<std::optional<ToolResult>(InstanceHost&, Plan&)>;

// The one way every change goes: not during a bounce or a gesture (M009), only on the revision named (M006), and in
// confirmation mode only as a proposal (refused while nothing can confirm it).
ToolResult change(ToolContext& ctx, const json::Value& args, std::string_view tool, const Build& build);
std::optional<ToolResult> writeGate(InstanceHost& host, int64_t revision);
std::optional<ToolResult> confirmGate(InstanceHost& host);
// The token was renewed while the call waited or computed: the old one counts no more (spec 3.1). Message thread.
std::optional<ToolResult> tokenGate(const ToolContext& ctx);

// patch_gain_db may always go down (or stay), and up only to kMcpGainRiseDb above the person's level.
bool gainTooHigh(const Session& session, double wanted);
double gainCeiling(const Session& session);

// How much louder `after` is than `before` at the loudest of a few test situations (low, middle and high note, a hard
// chord, a long note, all knobs down and up), in dB; both with `masterDb`. 0 if it is nowhere louder; nothing if the
// patch does not compile or `stop` ended it before the notes and the chord were through. On the calling thread.
std::optional<double> loudnessRise(const Document& before, const Document& after, double masterDb, const std::function<bool()>& stop, double sampleRate = 48000.0);
inline constexpr double kClearlyLouderDb = 3.0;

// The answer of a change: {revision, changed, problems, warnings, extra}.
std::string changeResult(InstanceHost& host, bool changed, const Warnings& warnings, const std::string& extra = {});

// A dry run on a copy (spec O12). `fresh`: the compile errors the command would add, or leave on a slot it writes.
struct DryRun {
    CommandResult result;
    Document after;
    CompileStatus status;
    std::vector<std::pair<std::optional<uint32_t>, Diagnostic>> fresh;
};
DryRun dryRun(InstanceHost& host, const Command& cmd);
// Dry run, refusal of a broken result, then the plan that executes `cmd` as a step "from MCP".
std::optional<ToolResult> planCommand(InstanceHost& host, Plan& plan, Command cmd, Warnings warnings = {}, std::string extra = {});

// Marks the history while an MCP change runs.
struct McpStep {
    explicit McpStep(Session& s) : session(s) { session.setMcpMark(true); }
    ~McpStep() { session.setMcpMark(false); }
    Session& session;
};

// A whole patch (load_patch, load_preset, roll_dice) keeps the person's limiter settings (O10); adds M014 if it differed.
void keepLimiter(const Document& current, Document& next, Warnings& warnings);

}  // namespace sqn::mcp
