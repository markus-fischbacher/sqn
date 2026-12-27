// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/token.h"

#include <cstdio>
#include <system_error>

#if defined(_WIN32)
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace sqn::mcp {

namespace fs = std::filesystem;

namespace {

constexpr size_t kTokenChars = 64;

bool isHex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }

// Creates `path` with owner-only rights from the first moment on; fails if it exists.
bool writeNew(const fs::path& path, const std::string& bytes) {
#if defined(_WIN32)
    // shortcut: Windows keeps the rights of the user's profile folder; own ACL when Windows is tested again.
    FILE* f = _wfopen(path.c_str(), L"wbx");
    if (f == nullptr) return false;
    const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    return std::fclose(f) == 0 && ok;
#else
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    const bool ok = ::write(fd, bytes.data(), bytes.size()) == static_cast<ssize_t>(bytes.size());
    return ::close(fd) == 0 && ok;
#endif
}

// A fresh token in a temporary file next to the real one; "" on failure.
fs::path makeTemp(const fs::path& file) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
#if !defined(_WIN32)
    ::chmod(file.parent_path().c_str(), 0700);
#endif
    const std::string token = randomHex(kTokenChars / 2), suffix = randomHex(8);
    if (token.empty() || suffix.empty()) return {};
    fs::path temp = file;
    temp += "." + suffix + ".tmp";
    if (!writeNew(temp, token + "\n")) return {};
    return temp;
}

}  // namespace

bool osRandom(void* out, size_t bytes) {
#if defined(_WIN32)
    return BCryptGenRandom(nullptr, static_cast<PUCHAR>(out), static_cast<ULONG>(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
#else
    FILE* f = std::fopen("/dev/urandom", "rb");
    if (f == nullptr) return false;
    const bool ok = std::fread(out, 1, bytes, f) == bytes;
    std::fclose(f);
    return ok;
#endif
}

std::string randomHex(size_t bytes) {
    std::string raw(bytes, '\0');
    if (bytes == 0 || !osRandom(raw.data(), bytes)) return {};
    std::string out;
    out.reserve(bytes * 2);
    for (char c : raw) {
        const auto u = static_cast<unsigned char>(c);
        out.push_back("0123456789abcdef"[u >> 4]);
        out.push_back("0123456789abcdef"[u & 15]);
    }
    return out;
}

fs::path tokenFile(const fs::path& userDir) { return userDir / "mcp" / "token"; }

std::string readToken(const fs::path& userDir) {
    const fs::path file = tokenFile(userDir);
    std::error_code ec;
    if (fs::symlink_status(file, ec).type() != fs::file_type::regular) return {};
#if !defined(_WIN32)
    struct stat st {};
    if (::stat(file.c_str(), &st) != 0) return {};
    // Others could read or write it: closing the file would keep what they may already know or have planted.
    if ((st.st_mode & 077) != 0 && (!renewToken(userDir) || ::stat(file.c_str(), &st) != 0 || (st.st_mode & 077) != 0))
        return {};
#endif
#if defined(_WIN32)
    FILE* f = _wfopen(file.c_str(), L"rb");
#else
    FILE* f = std::fopen(file.c_str(), "rb");
#endif
    if (f == nullptr) return {};
    char buf[kTokenChars + 3];
    const size_t n = std::fread(buf, 1, sizeof buf, f);
    std::fclose(f);
    std::string t(buf, n);
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
    if (t.size() != kTokenChars) return {};
    for (char c : t)
        if (!isHex(c)) return {};
    return t;
}

std::string ensureToken(const fs::path& userDir) {
#if !defined(_WIN32)
    ::chmod(tokenFile(userDir).parent_path().c_str(), 0700);  // at every start, not only when the token is made
#endif
    std::string t = readToken(userDir);
    if (!t.empty()) return t;
    const fs::path file = tokenFile(userDir), temp = makeTemp(file);
    if (temp.empty()) return {};
    std::error_code ec;
    // A hard link never replaces a file: if another process made the token just now, theirs counts.
    fs::create_hard_link(temp, file, ec);
    if (ec && readToken(userDir).empty()) {  // a damaged file, or a file system without hard links
        ec.clear();
        fs::rename(temp, file, ec);
    }
    fs::remove(temp, ec);
    return readToken(userDir);
}

bool renewToken(const fs::path& userDir) {
    const fs::path file = tokenFile(userDir), temp = makeTemp(file);
    if (temp.empty()) return false;
    std::error_code ec;
    fs::rename(temp, file, ec);
    if (!ec) return true;
    fs::remove(temp, ec);
    return false;
}

size_t tokenKey(std::string_view token) { return std::hash<std::string_view>{}(token); }

bool sameToken(std::string_view a, std::string_view b) {
    if (a.size() != b.size() || a.empty()) return false;  // the length is no secret
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

}  // namespace sqn::mcp
