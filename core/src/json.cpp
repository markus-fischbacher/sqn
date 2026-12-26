#include "sqn/json.h"

#include <set>
#include <cstdio>
#include <clocale>
#include <cmath>
#include <cstdlib>

namespace sqn::json {

namespace {

// strtod/strtof read the decimal separator from the C locale; a host or plug-in may have set a German one. The text
// we feed them is validated JSON, so only the '.' needs to be swapped.
std::string localised(const std::string& s) {
    const char* dp = std::localeconv()->decimal_point;
    if (dp[0] == '.' && dp[1] == 0) return s;
    std::string out = s;
    const size_t at = out.find('.');
    if (at != std::string::npos) out.replace(at, 1, dp);
    return out;
}

constexpr bool isDigit(char c) { return c >= '0' && c <= '9'; }

class Reader {
public:
    Reader(std::string_view s, Diagnostic& err) : s_(s), err_(err) {}

    bool run(Value& out) {
        skipWs();
        if (!value(out, 1)) return false;
        skipWs();
        if (i_ != s_.size()) return fail(ErrorId::FNotJson);
        return true;
    }

private:
    std::string_view s_;
    Diagnostic& err_;
    size_t i_ = 0;
    int values_ = 0;

    bool fail(ErrorId id, std::vector<std::string> args = {}) {
        if (args.empty() && (id == ErrorId::FNotJson || id == ErrorId::FBadUtf8 || id == ErrorId::FNumberRange)) args = {std::to_string(i_)};
        err_ = makeDiagnostic(id, static_cast<int>(i_ < 0x7fffffff ? i_ : 0x7fffffff), 1, std::move(args));
        return false;
    }
    void skipWs() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
    }
    bool literal(std::string_view word) {
        if (s_.substr(i_, word.size()) != word) return fail(ErrorId::FNotJson);
        i_ += word.size();
        return true;
    }

    bool value(Value& v, int depth) {
        if (++values_ > kMaxValues) return fail(ErrorId::FTooManyValues, {std::to_string(kMaxValues)});
        if (i_ >= s_.size()) return fail(ErrorId::FNotJson);
        switch (s_[i_]) {
            case '{': return object(v, depth);
            case '[': return array(v, depth);
            case '"': v.type = Value::Type::String; return string(v.text);
            case 't': v.type = Value::Type::Bool; v.boolean = true; return literal("true");
            case 'f': v.type = Value::Type::Bool; v.boolean = false; return literal("false");
            case 'n': v.type = Value::Type::Null; return literal("null");
            default: return number(v);
        }
    }

    bool object(Value& v, int depth) {
        if (depth > kMaxDepth) return fail(ErrorId::FTooDeep, {std::to_string(kMaxDepth)});
        v.type = Value::Type::Object;
        ++i_;
        skipWs();
        if (i_ < s_.size() && s_[i_] == '}') return ++i_, true;
        std::set<std::string> seen;
        for (;;) {
            skipWs();
            if (i_ >= s_.size() || s_[i_] != '"') return fail(ErrorId::FNotJson);
            std::string key;
            if (!string(key)) return false;
            // A set, not a walk over the members: the keys of one object may be many thousands of an untrusted text.
            if (!seen.insert(key).second) return fail(ErrorId::FDuplicateKey, {key.substr(0, 40)});
            skipWs();
            if (i_ >= s_.size() || s_[i_] != ':') return fail(ErrorId::FNotJson);
            ++i_;
            skipWs();
            v.members.emplace_back(std::move(key), Value{});
            if (!value(v.members.back().second, depth + 1)) return false;
            skipWs();
            if (i_ >= s_.size()) return fail(ErrorId::FNotJson);
            if (s_[i_] == ',') { ++i_; continue; }
            if (s_[i_] == '}') return ++i_, true;
            return fail(ErrorId::FNotJson);
        }
    }

    bool array(Value& v, int depth) {
        if (depth > kMaxDepth) return fail(ErrorId::FTooDeep, {std::to_string(kMaxDepth)});
        v.type = Value::Type::Array;
        ++i_;
        skipWs();
        if (i_ < s_.size() && s_[i_] == ']') return ++i_, true;
        for (;;) {
            skipWs();
            v.items.emplace_back();
            if (!value(v.items.back(), depth + 1)) return false;
            skipWs();
            if (i_ >= s_.size()) return fail(ErrorId::FNotJson);
            if (s_[i_] == ',') { ++i_; continue; }
            if (s_[i_] == ']') return ++i_, true;
            return fail(ErrorId::FNotJson);
        }
    }

    bool hex4(unsigned& out) {
        if (i_ + 4 > s_.size()) return fail(ErrorId::FNotJson);
        out = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = s_[i_ + static_cast<size_t>(k)];
            const int d = isDigit(c) ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
            if (d < 0) return fail(ErrorId::FNotJson);
            out = out * 16 + static_cast<unsigned>(d);
        }
        i_ += 4;
        return true;
    }
    static void put(std::string& o, unsigned cp) {
        if (cp < 0x80) o += static_cast<char>(cp);
        else if (cp < 0x800) { o += static_cast<char>(0xC0 | (cp >> 6)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { o += static_cast<char>(0xE0 | (cp >> 12)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
        else { o += static_cast<char>(0xF0 | (cp >> 18)); o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
    }

    // s_[i_] is the opening quote.
    bool string(std::string& out) {
        ++i_;
        for (;;) {
            if (i_ >= s_.size()) return fail(ErrorId::FNotJson);
            const unsigned char c = static_cast<unsigned char>(s_[i_]);
            if (c == '"') return ++i_, true;
            if (c < 0x20) return fail(ErrorId::FNotJson);  // raw control characters must be escaped
            if (c == '\\') {
                if (++i_ >= s_.size()) return fail(ErrorId::FNotJson);
                const char e = s_[i_++];
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        unsigned cp = 0;
                        if (!hex4(cp)) return false;
                        if (cp >= 0xD800 && cp <= 0xDBFF) {  // high surrogate: a low one must follow
                            unsigned lo = 0;
                            if (s_.substr(i_, 2) != "\\u") return fail(ErrorId::FNotJson);
                            i_ += 2;
                            if (!hex4(lo)) return false;
                            if (lo < 0xDC00 || lo > 0xDFFF) return fail(ErrorId::FNotJson);
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                            return fail(ErrorId::FNotJson);  // lone low surrogate
                        }
                        put(out, cp);
                        break;
                    }
                    default: --i_; return fail(ErrorId::FNotJson);
                }
                continue;
            }
            if (c < 0x80) {
                // The whole run of plain characters at once: one by one, a preset folder of long texts took seconds per scan.
                size_t end = i_ + 1;
                while (end < s_.size() && static_cast<unsigned char>(s_[end]) >= 0x20 && static_cast<unsigned char>(s_[end]) < 0x80 &&
                       s_[end] != '"' && s_[end] != '\\')
                    ++end;
                out.append(s_.substr(i_, end - i_));
                i_ = end;
                continue;
            }
            // One multi-byte character: validate it as a whole so the error points at its first byte.
            const size_t want = (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
            if (want == 0 || i_ + want > s_.size() || !validUtf8(s_.substr(i_, want))) return fail(ErrorId::FBadUtf8);
            out.append(s_.substr(i_, want));
            i_ += want;
        }
    }

    bool number(Value& v) {
        const size_t b = i_;
        if (i_ < s_.size() && s_[i_] == '-') ++i_;
        if (i_ >= s_.size() || !isDigit(s_[i_])) return fail(ErrorId::FNotJson);
        if (s_[i_] == '0') ++i_;
        else while (i_ < s_.size() && isDigit(s_[i_])) ++i_;
        if (i_ < s_.size() && s_[i_] == '.') {
            ++i_;
            if (i_ >= s_.size() || !isDigit(s_[i_])) return fail(ErrorId::FNotJson);
            while (i_ < s_.size() && isDigit(s_[i_])) ++i_;
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            if (i_ >= s_.size() || !isDigit(s_[i_])) return fail(ErrorId::FNotJson);
            while (i_ < s_.size() && isDigit(s_[i_])) ++i_;
        }
        v.type = Value::Type::Number;
        v.text.assign(s_.substr(b, i_ - b));
        const size_t end = i_;
        i_ = b;  // errors point at the start of the number
        if (v.text.size() > kMaxNumberChars || !std::isfinite(v.asDouble())) return fail(ErrorId::FNumberRange);
        i_ = end;
        return true;
    }
};

}  // namespace

const Value* Value::find(std::string_view key) const {
    for (const auto& m : members)
        if (m.first == key) return &m.second;
    return nullptr;
}

double parseNumber(const std::string& s) { return std::strtod(localised(s).c_str(), nullptr); }

double Value::asDouble() const { return parseNumber(text); }
float Value::asFloat() const { return std::strtof(localised(text).c_str(), nullptr); }
bool Value::isInteger() const {
    const double d = asDouble();
    return std::isfinite(d) && d == std::floor(d);
}

bool validUtf8(std::string_view s, size_t* badPos) {
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        auto at = [&](size_t k) { return static_cast<unsigned char>(s[i + k]); };
        const size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        bool ok = n != 0 && i + n <= s.size();
        for (size_t k = 1; ok && k < n; ++k) ok = (at(k) & 0xC0) == 0x80;
        // Overlong forms, surrogates and values above U+10FFFF.
        if (ok && ((n == 2 && c < 0xC2) || (n == 3 && c == 0xE0 && at(1) < 0xA0) || (n == 3 && c == 0xED && at(1) >= 0xA0) ||
                   (n == 4 && ((c == 0xF0 && at(1) < 0x90) || c > 0xF4 || (c == 0xF4 && at(1) >= 0x90)))))
            ok = false;
        if (!ok) {
            if (badPos) *badPos = i;
            return false;
        }
        i += n;
    }
    return true;
}

bool parse(std::string_view bytes, Value& out, Diagnostic& err) {
    out = Value{};
    return Reader(bytes, err).run(out);
}

void writeString(std::string& out, std::string_view s) {
    static const char* hex = "0123456789abcdef";
    out += '"';
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            if (c == '"') out += "\\\"";
            else if (c == '\\') out += "\\\\";
            else if (c == '\n') out += "\\n";
            else if (c == '\t') out += "\\t";
            else if (c == '\r') out += "\\r";
            else if (c < 0x20 || c == 0x7f) { out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; }
            else out += static_cast<char>(c);
            ++i;
            continue;
        }
        const size_t n = (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        if (n > 1 && i + n <= s.size() && validUtf8(s.substr(i, n))) {
            out.append(s.substr(i, n));
            i += n;
        } else {
            out += "\xEF\xBF\xBD";  // U+FFFD for each bad byte
            ++i;
        }
    }
    out += '"';
}

namespace {
// Shortest "%.Ng" text that reads back as the same value (std::to_chars for floats needs macOS 13.3, we target 11).
// snprintf and strtod use the same locale, so the check is consistent; the decimal point is then forced to '.'.
template <class T>
void writeShortest(std::string& out, T v) {
    char buf[48];
    const bool isFloat = sizeof(T) == 4;
    if (v == std::floor(v) && std::fabs(v) < 1e9) {  // 100 must not become "1e+02"
        std::snprintf(buf, sizeof buf, "%.0f", static_cast<double>(v));
    } else {
        for (int prec = 1; prec <= (isFloat ? 9 : 17); ++prec) {
            std::snprintf(buf, sizeof buf, "%.*g", prec, static_cast<double>(v));
            const T back = isFloat ? static_cast<T>(std::strtof(buf, nullptr)) : static_cast<T>(std::strtod(buf, nullptr));
            if (back == v) break;
        }
    }
    for (char* c = buf; *c; ++c)
        if (*c == ',') *c = '.';  // a comma locale; JSON always has a point
    out += buf;
}
}  // namespace

void writeDouble(std::string& out, double v) { writeShortest<double>(out, v); }
void writeFloat(std::string& out, float v) { writeShortest<float>(out, v); }

}  // namespace sqn::json
