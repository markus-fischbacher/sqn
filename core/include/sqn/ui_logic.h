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

// Position of a diagnostic as a range of characters (not bytes) inside `text`, clamped to the text: [first, first + count).
// The formula field of the UI counts characters. count is at least 1 unless the text is empty; a position behind the end
// (e.g. "closing bracket missing") marks the last character.
struct CharRange { int first = 0, count = 0; };
CharRange diagnosticRange(const std::string& text, const Diagnostic& d);

// The help pages (docs/help/<lang>/errors/*.md) are shown in a plain viewer, so only the few Markdown forms they use are
// understood: headings, code blocks, paragraphs. `**`, backticks and `[text](link)` are reduced to their text, the HTML
// comment on top and the link line back to the index are dropped. Blank lines are kept as empty Body lines (no doubles).
struct HelpLine {
    enum class Kind { Heading, Body, Code };
    Kind kind = Kind::Body;
    int level = 0;  // Heading: 1 or 2 (more # count as 2)
    std::string text;
};
std::vector<HelpLine> parseHelpMarkdown(std::string_view md);

// Knobs that matter in the UI: read by a formula (after constant binding) as `k1`..`k64`, or bound to a constant. Ascending, 0-based.
std::vector<int> usedKnobs(const Document& d);

// Built-in presets (kick, bass, pad from the reference patches, plus Init). `id` is stable, the names are shown in the UI.
struct BuiltinPreset {
    const char* id;
    const char* nameDe;
    const char* nameEn;
    Document doc;
};
const std::vector<BuiltinPreset>& builtinPresets();

// "Sofort Ton": what a new instance loads. A sine with a little second harmonic and a short attack/release envelope.
// k1 level, k2 harmonic, k3 release speed. Peak about -12 dBFS at the default master gain (measured in the test).
Document initDocument();

}  // namespace sqn
