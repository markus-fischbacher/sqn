// SPDX-License-Identifier: AGPL-3.0-only
// What a proposal of the AI would change, in the words of the UI (SPEC-mcp section 7): old and new value, formula before
// and after. Everything a client wrote is made visible as plain text.
#pragma once

#include <juce_core/juce_core.h>

#include "sqn/document.h"

namespace ui
{
// Control, direction and invisible characters become "<U+202E>"; a line break stays only with `lines`.
juce::String visibleText (const juce::String& text, bool lines = false);

// One block per change, separated by line breaks. Empty: nothing differs.
juce::String describeChanges (const sqn::Document& before, const sqn::Document& after);
// A preset as it would be written: name, category, tags, description.
juce::String describeSave (const sqn::Document& file);
// A preset the AI wrote itself (save_preset with a draft): says that it is not the playing sound, and shows all of it.
juce::String describeNewPreset (const sqn::Document& file);
}
