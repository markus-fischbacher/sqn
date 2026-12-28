// Non-visual logic of the simple UI (package 8), JUCE-free so that the core tests cover it on every platform:
// diagnostic texts in everyday words, error positions, the list of used knobs, built-in presets, the "Init" sound.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "document.h"
#include "formula.h"

namespace sqn {

enum class Lang : char { De = 'd', En = 'e' };

// Title and message of a diagnostic in the UI language (both from the error catalogue, the one text source).
std::string diagnosticTitle(const Diagnostic& d, Lang lang);
std::string diagnosticMessage(const Diagnostic& d, Lang lang);
// Name of the help page file inside docs/help/<lang>/errors/, e.g. "SQN-P014.md".
std::string helpPageFile(const Diagnostic& d);

// Tooltip for the word at byte offset `pos` of a formula (a function, input or constant of the reference), e.g.
// "clamp(x, lo, hi): Klemmt x auf den Bereich von lo bis hi." Empty when the word is not part of the language.
// Texts come from core/reference/functions.json (generated reference_catalog.h). The page name is `referencePageFile(word)`.
std::string referenceTooltip(std::string_view formula, size_t pos, Lang lang);
// Page of the reference for a word of the language, e.g. "reference/clamp.md" (k12 -> "reference/k.md"); empty if unknown.
std::string referencePageFile(std::string_view word);

// Position of a diagnostic as a range of characters (not bytes) inside `text`, clamped to the text: [first, first + count).
// The formula field of the UI counts characters. count is at least 1 unless the text is empty; a position behind the end
// (e.g. "closing bracket missing") marks the last character.
struct CharRange { int first = 0, count = 0; };
CharRange diagnosticRange(const std::string& text, const Diagnostic& d);

// Knobs that matter in the UI: read by a formula (after constant binding) as `k1`..`k64`, or bound to a constant. Ascending, 0-based.
std::vector<int> usedKnobs(const Document& d);
std::vector<int> usedKnobs(const Document& d, SlotId slot);  // of this slot alone

// Macros that change something (the simple view dims the others): read by a slot formula as `m1`..`m8`, driving a knob that
// is itself used, or driving an effect control. Ascending, 0-based.
std::vector<int> usedMacros(const Document& d);

// Whether moving the XY pad changes anything: a formula reads `xy_x` or `xy_y`, or reads `xy` while the four corners are set.
bool usesXyPad(const Document& d);

// Built-in presets: the factory files in presets/factory/*.sqnpatch, embedded at build time (Init first). `id` is the
// file name without extension and stays stable; the name shown in the UI is the patch name from the file (both
// languages for now). `file` is the embedded file text.
struct BuiltinPreset {
    const char* id;
    std::string nameDe, nameEn;
    Document doc;
    const char* file;
};
const std::vector<BuiltinPreset>& builtinPresets();

// Start templates (presets/templates/*.sqnpatch): what the choice for a new patch offers. The ten formula templates of the plan,
// then "empty" (a bare sine with a short envelope: the smallest patch that still sounds, never a silent patch). `id` is the file
// name without extension; the UI shows its own texts per id (both languages), the patch name in the file is English.
struct BuiltinTemplate {
    const char* id;
    Document doc;
};
const std::vector<BuiltinTemplate>& builtinTemplates();
const BuiltinTemplate* findTemplate(std::string_view id);

// "Sofort Ton": what a new instance loads, the Init factory preset (presets/factory/init.sqnpatch). A sine with a
// little second harmonic and a short attack/release envelope. k1 level, k2 harmonic, k3 release speed.
Document initDocument();

}  // namespace sqn
