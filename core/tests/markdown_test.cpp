// The help Markdown reader: each feature, malformed input (fallback to text, never a crash), all shipped pages.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "sqn/markdown.h"

using namespace sqn::md;

static int g_checks = 0, g_failures = 0;
#define CHECK(c) do { ++g_checks; if (!(c)) { ++g_failures; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static void testBlocks() {
    auto d = parse("<!-- GENERATED -->\n# Title `x`\n\nHello **bold** and *it*\nsecond line.\n\n## Sub\n\n- one\n- two\n  more\n* three\n\n1. a\n2. b\n\n```\nfoo  bar\n\n  baz\n```\n\n---\n\n| A | B |\n|---|:-:|\n| [x](x.md) | `c` |\n| only |\n");
    CHECK(d.warnings.empty());
    CHECK(d.blocks.size() == 11);
    CHECK(d.blocks[0].kind == Block::Kind::Heading && d.blocks[0].level == 1);
    CHECK(d.blocks[0].spans.size() == 2 && d.blocks[0].spans[1].code);
    CHECK(d.blocks[1].kind == Block::Kind::Paragraph);
    CHECK(plainText(d.blocks[1].spans) == "Hello bold and it second line.");
    CHECK(d.blocks[1].spans[1].bold && d.blocks[1].spans[3].italic);
    CHECK(d.blocks[2].kind == Block::Kind::Heading && d.blocks[2].level == 2);
    CHECK(d.blocks[3].kind == Block::Kind::Bullet && d.blocks[4].kind == Block::Kind::Bullet && d.blocks[5].kind == Block::Kind::Bullet);
    CHECK(plainText(d.blocks[4].spans) == "two more");
    CHECK(d.blocks[6].kind == Block::Kind::Numbered && d.blocks[6].number == 1 && d.blocks[7].number == 2);
    CHECK(d.blocks[8].kind == Block::Kind::Code && d.blocks[8].lines.size() == 3 && d.blocks[8].lines[2] == "  baz");
    CHECK(d.blocks[9].kind == Block::Kind::Rule);
    CHECK(d.blocks[10].kind == Block::Kind::Table && d.blocks[10].header.size() == 2 && d.blocks[10].rows.size() == 2);
    CHECK(d.blocks[10].rows[0][0][0].link == "x.md" && d.blocks[10].rows[0][1][0].code);
    CHECK(d.blocks[10].rows[1].size() == 2);  // short row padded
}

static void testInline() {
    auto s = parseInline("a `b*c` \\*x\\* [t](u.md) 2 * 3 *.md");
    CHECK(plainText(s) == "a b*c *x* t 2 * 3 *.md");
    bool link = false, code = false;
    for (auto& x : s) { link |= x.link == "u.md" && x.text == "t"; code |= x.code && x.text == "b*c"; }
    CHECK(link && code);
    CHECK(plainText(parseInline("snake_case t_off")) == "snake_case t_off");
}

static void testMalformed() {
    const char* bad[] = {"", "\n\n", "**open", "*open", "`open", "[x](unclosed", "[x]", "```\nunclosed", "<!-- open", "| a | b |\nno separator", "> quote", "<div>x</div>",
                         "![img](a.png)", "####### seven", "#nospace", "- ", "1.", "|", "||\n|-|\n", "\\", "[](", "***", "a\r\nb\r\n", "\xff\xfe"};
    for (const char* b : bad) {
        auto d = parse(b);
        (void) d;
        CHECK(true);
    }
    CHECK(!parse("**open").warnings.empty());
    CHECK(plainText(parse("**open").blocks[0].spans) == "**open");
    CHECK(!parse("```\nx").warnings.empty() && parse("```\nx").blocks[0].lines.size() == 1);
    CHECK(!parse("> q").warnings.empty() && plainText(parse("> q").blocks[0].spans) == "q");
    CHECK(!parse("<b>x").warnings.empty());
    CHECK(!parse("![i](a)").warnings.empty());
    CHECK(plainText(parse("[x](u").blocks[0].spans) == "[x](u");
    CHECK(!parse("| a |\nb").warnings.empty());
    CHECK(parse("").blocks.empty());
    CHECK(parse("#nospace").blocks[0].kind == Block::Kind::Paragraph);
    std::string deep(2000, '*');
    parse(deep);
    std::string brackets;
    for (int i = 0; i < 2000; ++i) brackets += "[a](";
    parse(brackets);
}

static void testLinks() {
    CHECK(isExternal("https://x.org") && isExternal("mailto:a@b") && !isExternal("a.md") && !isExternal("reference/a.md") && !isExternal("C:"));
    CHECK(resolveLink("reference/clamp.md", "min.md") == "reference/min.md");
    CHECK(resolveLink("reference/clamp.md", "index.md") == "reference/index.md");
    CHECK(resolveLink("SQN-P014.md", "index.md") == "errors/index.md");
    CHECK(resolveLink("blocks/index.md", "pump.md") == "blocks/pump.md");
    CHECK(resolveLink("sounds/fm-bell.md", "index.md") == "sounds/index.md");
    CHECK(resolveLink("errors/index.md", "SQN-P014.md") == "SQN-P014.md");
    CHECK(resolveLink("SQN-P014.md", "../reference/clamp.md").empty() == false);
    CHECK(resolveLink("SQN-P014.md", "https://x.org").empty());
    CHECK(resolveLink("SQN-P014.md", "#top").empty());
    CHECK(resolveLink("reference/a.md", "b.md#sec") == "reference/b.md");
    CHECK(resolveLink("guide/signalfluss.md", "../reference/index.md") == "reference/index.md");
    CHECK(resolveLink("reference/index.md", "../guide/signalfluss.md") == "guide/signalfluss.md");
    CHECK(resolveLink("guide/erste-schritte.md", "macros.md") == "guide/macros.md");
}

static void testHtml() {
    const Document d = parse("# A <b>\n\ntext **bold** [in](x.md) [out](https://x.org)\n\n- one\n- two\n\n1. first\n\n```\na < b\n```\n\n| h |\n|---|\n| c |\n");
    const std::string h = toHtml(d, [](const std::string& t) { return isExternal(t) ? std::string() : "#" + t; });
    CHECK(h.find("<h1>A &lt;b&gt;</h1>") != std::string::npos);
    CHECK(h.find("<strong>bold</strong> <a href=\"#x.md\">in</a> out</p>") != std::string::npos);
    CHECK(h.find("<ul>\n<li>one</li>\n<li>two</li>\n</ul>\n<ol>\n<li>first</li>\n</ol>") != std::string::npos);
    CHECK(h.find("<pre><code>a &lt; b\n</code></pre>") != std::string::npos);
    CHECK(h.find("<th>h</th>") != std::string::npos && h.find("<td>c</td>") != std::string::npos);
    CHECK(h.find("x.org") == std::string::npos);  // external links stay text
}

static void testShippedPages() {
    namespace fs = std::filesystem;
    int pages = 0, withWarnings = 0;
    for (const auto& e : fs::recursive_directory_iterator(std::string(SQN_REPO_ROOT) + "/docs/help")) {
        if (e.path().extension() != ".md") continue;
        std::ifstream f(e.path(), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        const auto d = parse(ss.str());
        ++pages;
        if (!d.warnings.empty() || d.blocks.empty()) {
            ++withWarnings;
            std::printf("  %s: %s\n", e.path().string().c_str(), d.warnings.empty() ? "empty" : d.warnings[0].c_str());
        }
        for (const auto& b : d.blocks)
            for (const auto& s : b.spans)
                if (!s.link.empty() && !isExternal(s.link)) CHECK(!resolveLink("reference/x.md", s.link).empty());
    }
    CHECK(pages > 100);
    CHECK(withWarnings == 0);
}

int main() {
    testBlocks();
    testInline();
    testMalformed();
    testLinks();
    testHtml();
    testShippedPages();
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
