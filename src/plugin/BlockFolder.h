// The user's Blocks folder (SPEC-bausteine section 5), next to the Themes folder: here only the files, the format and all
// checks live in core (sqn/blocks.h). Message thread only, never the audio thread.
#pragma once
#include <juce_core/juce_core.h>

#include <memory>

#include "sqn/blocks.h"

namespace ui
{
juce::File blocksFolder();
// The built-in blocks plus the files of the folder. `createFolder`: makes the folder with a short README when it is not there
// (the only write); otherwise a missing folder just means no user blocks.
std::shared_ptr<const sqn::BlockLibrary> loadBlockLibrary (bool createFolder);
}
