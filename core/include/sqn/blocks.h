// Blocks (`.sqnblock`): named formulas with metadata, called like functions. Spec (authoritative, German):
// docs/SPEC-bausteine-v0.1.md. JUCE-free. Errors SQN-B001..B008 (core/errors/errors_blocks.json) while loading, SQN-P and
// SQN-C while using.
//
// A block file is data, never code, and untrusted: hard size limits, every value checked, every formula compiled before
// the block is offered. What a patch computes is never the file but the copy inside the patch (block_copy.h).
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "commands.h"
#include "ui_logic.h"

namespace sqn {

inline constexpr int kBlockFormatVersion = 1;
inline constexpr size_t kMaxBlockFileBytes = 64 * 1024;
inline constexpr int kMaxBlockFiles = 256;  // user files, the rest is skipped
inline constexpr int kMaxBlockNameChars = 32;
inline constexpr int kMaxBlockTooltipChars = 120;
inline constexpr const char* kBlockFileExtension = ".sqnblock";

enum class BlockCategory : uint8_t { Template, Chaos, Physics, Sequence, Rhythm, Fractal };

struct BlockText {
    std::string de, en;
    const std::string& in(Lang lang) const { return lang == Lang::De ? de : en; }
};

struct BlockParam {
    std::string id;
    bool knob = true;                       // false: a signal argument, without a knob
    BlockText name, tooltip;                // knob only
    float min = 0.0f, max = 1.0f, def = 0.0f;  // knob only
    std::string signal;                     // signal only: what is put in without an own input, e.g. "x"
};

struct BlockPreviewSlot {
    Role role = Role::Osc;
    std::string formula;    // `{call}` stands for the inserted formula
    int pitchSource = 0;    // 1-based slot number, 0 = none
};

// A whole checked definition.
struct BlockDef {
    std::string id;
    int version = 1;
    int languageVersion = 1;
    BlockText name, tooltip;
    BlockCategory category = BlockCategory::Template;
    uint8_t roles = 0;  // 1 << Role
    std::vector<BlockParam> params;
    std::string formula;
    double maxFrequencyHz = 0.0;
    bool strongNonlinearity = false;
    std::array<std::string, kBlockRoleCount> insert;  // per role, "" = the bare call
    int previewNote = 60;
    std::vector<BlockPreviewSlot> preview;
    std::string author, licence;
    bool builtin = false;

    BlockCopy copy() const;  // what goes into a patch
};

struct BlockParse {
    bool offered = false;
    BlockDef def;
    std::vector<Diagnostic> diagnostics;  // SQN-B001..B008, B007 only is a warning
};
// `file` is the file name for the messages. Never throws.
BlockParse parseBlock(std::string_view bytes, const std::string& file);

// The formula that inserting into a slot of `role` writes: the `insert` text of the role (or the bare call) with `{id}`
// replaced. `knobs`: the pool knob (0-based) of every knob argument, in order.
std::string blockInsertText(const BlockDef& b, Role role, const std::vector<int>& knobs);

// The small patch of `preview` with the knobs at their defaults (k1, k2, ...): what "listen" and the reference render play.
Document blockPreview(const BlockDef& b);

// "heartbeat(rate, width)": the call with the argument names.
std::string blockSignature(const BlockDef& b);
// "heartbeat(1.25, 0.035)": the call with the default values (a signal argument with its signal). What completion inserts:
// it compiles as it stands, and the numbers stay plain numbers like any typed constant.
std::string blockDefaultCall(const BlockDef& b);

struct BlockSource {
    std::string file;   // file name inside the Blocks folder
    std::string bytes;  // empty if unreadable or too large
    bool readable = true;
    bool tooLarge = false;
};
struct BlockFilter {
    std::optional<Role> role;
    std::optional<BlockCategory> category;
};
struct BlockSummary {
    std::string id;
    int version = 1;
    BlockText name, tooltip;
    BlockCategory category = BlockCategory::Template;
    uint8_t roles = 0;
    bool builtin = false;
};
struct BlockInsert {
    bool ok = false;
    Command command;                 // one Batch: knobs, copy, formula; only if ok
    std::vector<Diagnostic> errors;  // otherwise; nothing to execute
};

// Shared by UI, dice, presets and MCP (SPEC section 11). Immutable after construction.
class BlockLibrary {
public:
    // The built-in blocks plus the user files (any order; only `*.sqnblock` not starting with `_` or `.`; sorted by name,
    // the built-in wins over a user block with the same id, then the first file).
    explicit BlockLibrary(std::vector<BlockSource> userFiles = {});
    static const BlockLibrary& builtin();

    std::vector<BlockSummary> list(const BlockFilter& filter = {}) const;  // built-in first, then user files
    const BlockDef* get(std::string_view id) const;                       // nullptr if unknown
    const std::vector<BlockDef>& blocks() const { return blocks_; }       // in list() order
    // SPEC section 6. `knobNames`: the language of the knob names. `updateVersions`: the answer "yes" to "switch every call
    // in the patch to this version" (without it that case is SQN-C029).
    BlockInsert makeInsertCommand(const Document& document, SlotId slot, std::string_view id, Lang knobNames,
                                  bool updateVersions = false) const;
    const std::vector<Diagnostic>& diagnostics() const { return diagnostics_; }

    // The definition of a block that the slot calls whose version here is newer than the copy in the patch (SPEC section 7),
    // or nullptr. The first such call of the formula.
    const BlockDef* newerVersion(const Document& document, SlotId slot) const;
    // "Aktualisieren": replaces the copy of `id` with the library's definition, for every call in the patch. One command;
    // formulas and knobs stay. Nothing to execute (errors) if a slot would get an error it did not have.
    BlockInsert makeUpdateCommand(const Document& document, std::string_view id) const;

private:
    std::vector<BlockDef> blocks_;
    std::vector<Diagnostic> diagnostics_;
};

// What a command that writes formulas has to add so that typed block calls work: `after` (the document after the command)
// with a copy for every block that a new or edited slot formula calls. A copy the patch already had is kept, never
// replaced by the library's. Empty: nothing to add. The result is a SetBlocks command, or an SQN-C030 error.
struct BlockCompletion {
    std::optional<Command> command;
    std::vector<Diagnostic> errors;
};
BlockCompletion completeBlockCopies(const Document& before, const Document& after, const BlockLibrary& library);

// Text of a built-in block file ("heartbeat", ...), nullptr if unknown; and all their ids in menu order.
const char* builtinBlockFile(std::string_view id);
std::vector<std::string> builtinBlockIds();

}  // namespace sqn
