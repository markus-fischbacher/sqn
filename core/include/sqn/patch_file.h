// Patch file format v1 (`.sqnpatch`, also the plugin state): serializer and strict loader.
// Spec (authoritative, German): docs/SPEC-patchformat-v1.0.md. Command layer context: core/docs/commands.md.
//
// The loader treats its input as untrusted (user files, MCP, host state): hard size/depth limits, no exceptions,
// every value validated (SQN-F for the format, SQN-C for document rules via validateDocument). It never touches a
// Session; Session::loadFromBytes() (session.h) is the usual entry point and compiles the formulas synchronously.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "document.h"
#include "json.h"

namespace sqn {

inline constexpr int kPatchFormatVersion = 5;  // newest "formatVersion" this build reads; it writes the smallest that says the patch: 1, 2 (morph nodes, XY pad, macro bindings), 3 (an effect setting is not at its default), 4 (a formula calls a block) or 5 (a macro drives the filter resonance, or the start of the oscillation varies)
inline constexpr int kPatchLanguageVersion = kLanguageVersion;  // newest "languageVersion" (formula language) this build reads; it writes 1 unless a new name is used
// Why 1 MiB: the largest legal patch is 8 formulas of 16 KiB plus 72 parameters and meta text, about 200 KiB even
// with every character escaped; 1 MiB leaves 5x headroom and still bounds memory and time for hostile input.
inline constexpr size_t kMaxPatchFileBytes = 1u << 20;
inline constexpr const char* kPatchFileExtension = ".sqnpatch";

// Deterministic: the same document always gives the same bytes (fixed key order, 2-space indent, "\n" line ends,
// trailing newline, UTF-8 without BOM, shortest round-trip numbers). Invalid UTF-8 in text is written as U+FFFD.
std::string serializePatch(const Document& doc);

// One step of the upgrade chain: turns a file of format version `from` into version `from + 1` by editing the parsed
// JSON tree. Returns false if the content does not fit the old format (SQN-F016). 1 -> 2 only raises the number; the table is
// the hook (see SPEC-patchformat "Versionen und Migration"). Tests pass their own table.
struct Migration {
    int from;
    bool (*run)(json::Value& root);
};
const std::vector<Migration>& builtinMigrations();

struct ParseResult {
    bool ok = false;                      // errors is empty
    Document doc;                         // valid, ready for Session::load, only if ok
    std::vector<Diagnostic> errors;       // SQN-F or SQN-C; at most one (the first problem)
    std::vector<Diagnostic> warnings;     // SQN-F015 (unknown fields, ignored)
};

// `bytes` may start with a UTF-8 byte order mark (ignored). Formulas with errors are fine here (they are document
// content); compile errors show up in Session::status() after loading.
ParseResult parsePatch(std::string_view bytes, const std::vector<Migration>& migrations = builtinMigrations());

}  // namespace sqn
