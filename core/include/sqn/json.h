// A small strict JSON reader and the number/string writers for the patch file format (patch_file.h).
//
// Own code instead of a library: the input is untrusted (files, MCP), so we want hard limits (size, depth, value
// count), duplicate keys as an error, UTF-8 checked, and error positions that go straight into the error catalogue
// (SQN-F). About 300 lines, fuzzed with the rest of the core. Strict RFC 8259 JSON: no comments, no trailing commas,
// no NaN/Infinity, no leading zeros, "\u" escapes with valid surrogate pairs only.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "formula.h"

namespace sqn::json {

inline constexpr int kMaxDepth = 16;          // a patch is 4 levels deep; unknown extra fields may add some
inline constexpr int kMaxValues = 20000;      // a full patch has well under 2000 values (see SPEC-patchformat)
inline constexpr size_t kMaxNumberChars = 40; // longest legal text of one number (a float needs 17 characters at most)

struct Member;
struct Value {
    enum class Type : unsigned char { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    std::string text;  // String: the decoded text. Number: the number as written (converted on demand, so floats stay exact)
    std::vector<Value> items;                           // Array
    std::vector<Member> members;  // Object, in file order, keys unique

    const Value* find(std::string_view key) const;  // nullptr if absent or not an object
    double asDouble() const;  // Number only; finite (the parser rejects anything else)
    float asFloat() const;    // Number only; correctly rounded from the text, not from the double (may be +-inf if > FLT_MAX)
    bool isInteger() const;   // Number with an integral value
};

struct Member {
    std::string first;  // key
    Value second;       // value
    Member(std::string k, Value v) : first(std::move(k)), second(std::move(v)) {}
};

// Parses `bytes` (no BOM handling here) into `out`. On failure returns false and sets `err` (SQN-F002, F003, F004,
// F005, F006 or F007; pos = byte offset). Never throws, never recurses deeper than kMaxDepth.
bool parse(std::string_view bytes, Value& out, Diagnostic& err);

// Writers: append to `out`. Numbers use the shortest text that reads back bit-identically, independent of the locale.
void writeString(std::string& out, std::string_view s);  // invalid UTF-8 becomes U+FFFD, never an invalid file
void writeDouble(std::string& out, double v);             // v must be finite
void writeFloat(std::string& out, float v);               // v must be finite

// The value of a number text with a decimal point, whatever locale the host has set (strtod alone would stop at the point).
double parseNumber(const std::string& s);

// True if `s` is valid UTF-8 (no overlongs, no surrogates, nothing above U+10FFFF).
bool validUtf8(std::string_view s, size_t* badPos = nullptr);

}  // namespace sqn::json
