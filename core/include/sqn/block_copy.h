// The part of a block that travels with a patch (SPEC-bausteine section 7) and that the compiler needs to put a block call
// into a formula (section 4). Untrusted input: the compiler checks every copy it uses (formula.cpp), the patch loader only
// bounds sizes. The library side (files, metadata, insertion) is in blocks.h.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace sqn {

// Role bits in the order of sqn::Role (engine.h). `kBlockRoleControl` stands for the control formula of a morph node, which
// no block offers.
inline constexpr uint8_t kBlockRolesAll = 0x7f;
inline constexpr uint8_t kBlockRoleControl = 0x80;
inline constexpr int kBlockRoleCount = 7;

inline constexpr int kMaxBlockParams = 8;
inline constexpr int kMinBlockIdChars = 2;
inline constexpr int kMaxBlockIdChars = 24;
inline constexpr int kMaxBlocksPerPatch = 32;
inline constexpr int kMaxBlockVersion = 1000000000;
inline constexpr double kMaxBlockFrequencyHz = 1e6;

struct BlockCopy {
    std::string id;
    int version = 1;
    std::vector<std::string> params;  // argument names, in the order of the call
    std::string formula;
    double maxFrequencyHz = 0.0;
    uint8_t roles = kBlockRolesAll;  // roles in which the call is valid
    bool operator==(const BlockCopy&) const = default;
};

}  // namespace sqn
