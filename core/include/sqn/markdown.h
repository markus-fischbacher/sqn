// Small Markdown reader for the help pages shipped in the plugin (docs/help). JUCE-free; the UI only draws the result.
// Supported: headings (#..######), paragraphs, bullet lists (- * +), numbered lists (1.), fenced code blocks (```), tables
// (| a | b | with a |---| line), horizontal rule (---), **bold**, *italic*, `code`, [text](target), backslash escapes, and
// HTML comments (dropped). Anything else is kept as plain text and reported in `warnings` (never an error, never a crash):
// block quotes, raw HTML lines, images, an unclosed ``` / ** / ` a table without separator line.
#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace sqn::md {

struct Span {
    std::string text;
    bool bold = false, italic = false, code = false;
    std::string link;  // non-empty: a link with this target (see isExternal)
};
using Spans = std::vector<Span>;

struct Block {
    enum class Kind { Heading, Paragraph, Bullet, Numbered, Code, Table, Rule };
    Kind kind = Kind::Paragraph;
    int level = 0;                    // Heading: 1..6
    int number = 0;                   // Numbered: the number as written
    Spans spans;                      // Heading, Paragraph, Bullet, Numbered
    std::vector<std::string> lines;   // Code: the lines, verbatim
    std::vector<Spans> header;        // Table: header cells
    std::vector<std::vector<Spans>> rows;  // Table: body rows (each as many cells as the header)
};

struct Document {
    std::vector<Block> blocks;
    std::vector<std::string> warnings;  // one entry per fallback, "line N: ..."
};

Document parse(std::string_view markdown);
Spans parseInline(std::string_view text, std::vector<std::string>* warnings = nullptr);

// A link target with a scheme ("https://...", "mailto:...") leaves the plugin: shown as text only, never opened.
bool isExternal(std::string_view target);
// Page name of an internal link, relative to the page it is on. Pages are named "SQN-P014.md" (errors) and
// "reference/clamp.md"; the two index pages are "errors/index.md" and "reference/index.md". Fragments (#x) are cut.
std::string resolveLink(std::string_view currentPage, std::string_view target);
// The document as HTML (a fragment, everything escaped). `href` gives the address for a link target; empty = plain text.
std::string toHtml(const Document& d, const std::function<std::string(const std::string& target)>& href);
// All text of the spans joined (for titles, tests).
std::string plainText(const Spans& s);

}  // namespace sqn::md
