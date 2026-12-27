// SPDX-License-Identifier: AGPL-3.0-only
// The access token (spec 3.1): 256 random bits from the operating system, one per installation, in a file only the user
// can read. It is never written anywhere else: no log, no URL, no patch, no project. The server reads the file for
// every request, so "renew" counts at once in every process.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace sqn::mcp {

bool osRandom(void* out, size_t bytes);       // false: the system gave none (nothing is guessed then)
std::string randomHex(size_t bytes);          // "" if the system gave no random bytes

std::filesystem::path tokenFile(const std::filesystem::path& userDir);  // <userDir>/mcp/token
std::string readToken(const std::filesystem::path& userDir);            // "" = no usable token (every request is refused)
std::string ensureToken(const std::filesystem::path& userDir);          // reads it, makes one if there is none
bool renewToken(const std::filesystem::path& userDir);                  // a new one; the old one stops counting

size_t tokenKey(std::string_view token);  // tells one token from another without keeping it
bool sameToken(std::string_view a, std::string_view b);  // time does not depend on the content

}  // namespace sqn::mcp
