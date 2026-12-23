// Whole sounds of the library (SPEC-bausteine F2, SPEC-presetverwaltung section 2): patches from presets/templates (the start
// templates and the sounds embedded only for the library; presets/templates/draft is never embedded) with their
// name, one-sentence tooltip and category from the companion file presets/templates/sounds.json (V2). The patch format does
// not change. Loading one replaces the patch like a template. JUCE-free.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "blocks.h"

namespace sqn {

inline constexpr int kMaxSoundTooltipChars = 80;
inline constexpr int kSoundPreviewNote = 36;          // C2: the low held note of the templates' level phrase
inline constexpr double kSoundPreviewSeconds = 2.0;   // held; the release follows
inline constexpr double kBlockPreviewSeconds = 1.5;   // as the reference renders of the blocks (SPEC-bausteine section 10)

struct Sound {
    std::string id;  // file name of the template without the ending
    BlockText name, tooltip;
    BlockCategory category = BlockCategory::Template;
    int previewNote = kSoundPreviewNote;              // optional "note" (MIDI) and "seconds" in sounds.json
    double previewSeconds = kSoundPreviewSeconds;
    uint8_t roles = 0;  // 1 << Role, read from the slots of the patch
    Document doc;
};

// The entries of `json` that are complete and whose patch is embedded (in file order); `skipped` (may be null) gets the ids
// (or "#n") of the others. Never throws.
std::vector<Sound> parseSounds(std::string_view json, std::vector<std::string>* skipped = nullptr);
// The built-in whole sounds: every start template except "empty" and the library's own. A test keeps the companion file complete.
const std::vector<Sound>& builtinSounds();
std::vector<std::string> embeddedSoundIds();  // every embedded patch that needs an entry
const Sound* findSound(std::string_view id);

}  // namespace sqn
