// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/text.h"

#include <cstdint>

namespace sqn::mcp {

namespace {

// Bytes of the UTF-8 character at s[i] and its code point; 0 = not valid there.
size_t decode(std::string_view s, size_t i, uint32_t& cp) {
    const auto at = [&s](size_t k) { return static_cast<unsigned char>(s[k]); };
    const unsigned char c = at(i);
    size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    if (n == 0 || i + n > s.size() || !json::validUtf8(s.substr(i, n))) return 0;
    cp = n == 1 ? c : static_cast<uint32_t>(c & (0x7F >> n));
    for (size_t k = 1; k < n; ++k) cp = (cp << 6) | (at(i + k) & 0x3Fu);
    return n;
}

// Controls, zero width and joiners, line separators, direction overrides and isolates, byte order mark, variation
// selectors and tag characters: all of them can hide text from a person that a model still reads.
bool hidden(uint32_t cp) {
    return cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || cp == 0xAD || cp == 0x34F || cp == 0x61C || (cp >= 0x115F && cp <= 0x1160) ||
           (cp >= 0x17B4 && cp <= 0x17B5) || (cp >= 0x180B && cp <= 0x180F) || (cp >= 0x200B && cp <= 0x200F) ||
           (cp >= 0x2028 && cp <= 0x202E) || (cp >= 0x2060 && cp <= 0x206F) || cp == 0x3164 || (cp >= 0xFE00 && cp <= 0xFE0F) ||
           cp == 0xFEFF || cp == 0xFFA0 || (cp >= 0xFFF0 && cp <= 0xFFFB) || (cp >= 0x1BCA0 && cp <= 0x1BCA3) ||
           (cp >= 0x1D173 && cp <= 0x1D17A) || (cp >= 0xE0000 && cp <= 0xE0FFF);
}

int base64Digit(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : -1;
}

}  // namespace

std::string cleanText(std::string_view s, size_t maxBytes, bool keepNewlines) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = 0;
        const size_t n = decode(s, i, cp);
        if (n == 0) {
            ++i;
            continue;
        }
        if (!hidden(cp) || (keepNewlines && cp == '\n')) {
            if (out.size() + n > maxBytes) break;
            out.append(s.substr(i, n));
        }
        i += n;
    }
    return out;
}

std::string jsonString(std::string_view s) {
    std::string o;
    json::writeString(o, s);
    return o;
}

void writeValue(std::string& out, const json::Value& v) {
    using T = json::Value::Type;
    switch (v.type) {
        case T::Null: out += "null"; return;
        case T::Bool: out += v.boolean ? "true" : "false"; return;
        case T::Number: out += v.text; return;
        case T::String: json::writeString(out, v.text); return;
        case T::Array:
            out += '[';
            for (size_t i = 0; i < v.items.size(); ++i) {
                if (i) out += ',';
                writeValue(out, v.items[i]);
            }
            out += ']';
            return;
        case T::Object:
            out += '{';
            for (size_t i = 0; i < v.members.size(); ++i) {
                if (i) out += ',';
                json::writeString(out, v.members[i].first);
                out += ':';
                writeValue(out, v.members[i].second);
            }
            out += '}';
            return;
    }
}

bool decodeHeaderValue(std::string_view v, std::string& out) {
    constexpr std::string_view pre = "=?base64?", post = "?=";
    if (v.size() < pre.size() + post.size() || v.substr(0, pre.size()) != pre || v.substr(v.size() - post.size()) != post) {
        out = v;
        return true;
    }
    std::string_view b = v.substr(pre.size(), v.size() - pre.size() - post.size());
    if (b.size() % 4 != 0) return false;
    size_t pad = 0;
    while (pad < 2 && !b.empty() && b.back() == '=') b.remove_suffix(1), ++pad;
    out.clear();
    uint32_t acc = 0;
    int bits = 0;
    for (char c : b) {
        const int d = base64Digit(c);
        if (d < 0) return false;
        acc = ((acc << 6) | static_cast<uint32_t>(d)) & 0xFFFFFF;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((acc >> bits) & 0xFF));
        }
    }
    return true;
}

}  // namespace sqn::mcp
