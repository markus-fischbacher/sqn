// Preset categories and tags (docs/SPEC-presetverwaltung-v0.1.md section 3): the one list for UI, dice and MCP. A file stores
// the id in meta.tags, the UI shows the word of its language. Ids are never renamed or reused; unknown tags are kept.
#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "document.h"

namespace sqn {

// Mark: set by SQN itself, never chosen as an ordinary tag (spec section 3b).
enum class TagGroup : unsigned char { Category, Genre, Mood, Kind, Mark };
struct TagInfo {
    const char* id;
    const char* de;
    const char* en;
    TagGroup group;
};
// The categories come first; their order is also the precedence and the sort order of the browser.
inline constexpr int kCategoryCount = 8;
inline constexpr std::array<TagInfo, 23> kTags{{
    {"kick", "Kick", "Kick", TagGroup::Category},
    {"percussion", "Percussion", "Percussion", TagGroup::Category},
    {"bass", "Bass", "Bass", TagGroup::Category},
    {"lead", "Melodie", "Lead", TagGroup::Category},
    {"arp", "Arpeggio", "Arp", TagGroup::Category},
    {"stab", "Stab", "Stab", TagGroup::Category},
    {"pad", "Fläche", "Pad", TagGroup::Category},
    {"fx", "Effekt-Klang", "FX", TagGroup::Category},
    {"techno", "Techno", "Techno", TagGroup::Genre},
    {"house", "House", "House", TagGroup::Genre},
    {"trance", "Trance", "Trance", TagGroup::Genre},
    {"dnb", "Drum & Bass", "Drum & Bass", TagGroup::Genre},
    {"dubstep", "Dubstep", "Dubstep", TagGroup::Genre},
    {"ambient", "Ambient", "Ambient", TagGroup::Genre},
    {"dark", "dunkel", "dark", TagGroup::Mood},
    {"bright", "hell", "bright", TagGroup::Mood},
    {"soft", "weich", "soft", TagGroup::Mood},
    {"hard", "hart", "hard", TagGroup::Mood},
    {"warm", "warm", "warm", TagGroup::Mood},
    {"sequence", "Sequenz", "sequence", TagGroup::Kind},
    {"pluck", "gezupft", "pluck", TagGroup::Kind},
    {"sustained", "gehalten", "sustained", TagGroup::Kind},
    {"ai", "von KI", "by AI", TagGroup::Mark},
}};
// The mark of a preset that was saved through MCP.
inline constexpr const char* kAiTag = "ai";

// Index into kTags, -1 for an unknown tag.
inline int tagIndex(std::string_view id) {
    for (size_t i = 0; i < kTags.size(); ++i)
        if (id == kTags[i].id) return static_cast<int>(i);
    return -1;
}
// The category of a tag list: the first in precedence order (index into kTags, < kCategoryCount), -1 = uncategorised.
inline int categoryOf(const std::vector<std::string>& tags) {
    int best = -1;
    for (const std::string& t : tags) {
        const int i = tagIndex(t);
        if (i >= 0 && i < kCategoryCount && (best < 0 || i < best)) best = i;
    }
    return best;
}
// The tags with exactly one category: `category` first (if it is a category id, else none), then all other tags as they were.
inline std::vector<std::string> withCategory(const std::vector<std::string>& tags, std::string_view category) {
    std::vector<std::string> out;
    const int c = tagIndex(category);
    if (c >= 0 && c < kCategoryCount) out.emplace_back(category);
    for (const std::string& t : tags) {
        const int i = tagIndex(t);
        if (i < 0 || i >= kCategoryCount) out.push_back(t);
    }
    return out;
}

inline bool hasAiTag(const std::vector<std::string>& tags) {
    for (const std::string& t : tags)
        if (t == kAiTag) return true;
    return false;
}
// Sets or removes the mark. A full list gives up its last tag that is no category: the mark always fits.
inline void markAi(std::vector<std::string>& tags, bool on) {
    for (size_t i = tags.size(); i-- > 0;)
        if (tags[i] == kAiTag) tags.erase(tags.begin() + static_cast<std::ptrdiff_t>(i));
    if (!on) return;
    for (size_t i = tags.size(); tags.size() >= static_cast<size_t>(kMaxTags) && i-- > 0;) {
        const int t = tagIndex(tags[i]);
        if (t < 0 || t >= kCategoryCount) tags.erase(tags.begin() + static_cast<std::ptrdiff_t>(i));
    }
    if (tags.size() >= static_cast<size_t>(kMaxTags)) tags.pop_back();  // nothing but categories, repeated
    tags.emplace_back(kAiTag);
}

}  // namespace sqn
