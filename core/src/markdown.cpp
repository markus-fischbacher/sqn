#include "sqn/markdown.h"

#include <cctype>

namespace sqn::md {
namespace {
bool startsWith(std::string_view s, std::string_view p) { return s.substr(0, p.size()) == p; }

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

int indentOf(std::string_view s) {
    int n = 0;
    for (char c : s) {
        if (c == ' ') ++n;
        else if (c == '\t') n += 4;
        else break;
    }
    return n;
}

void warn(std::vector<std::string>* w, int line, const std::string& what) {
    if (w) w->push_back("line " + std::to_string(line) + ": " + what);
}

// Bullet marker: returns the offset of the item text, or npos.
size_t bulletText(std::string_view l) {
    const size_t i = l.find_first_not_of(" \t");
    if (i == std::string_view::npos || i + 1 >= l.size()) return std::string_view::npos;
    if ((l[i] == '-' || l[i] == '*' || l[i] == '+') && l[i + 1] == ' ') return i + 2;
    return std::string_view::npos;
}

size_t numberedText(std::string_view l, int& number) {
    size_t i = l.find_first_not_of(" \t"), d = i;
    if (i == std::string_view::npos) return std::string_view::npos;
    number = 0;
    while (i < l.size() && std::isdigit(static_cast<unsigned char>(l[i])) && i - d < 6) number = number * 10 + (l[i++] - '0');
    if (i == d || i + 1 >= l.size() || l[i] != '.' || l[i + 1] != ' ') return std::string_view::npos;
    return i + 2;
}

bool isRule(std::string_view l) {
    l = trim(l);
    if (l.size() < 3 || (l[0] != '-' && l[0] != '*' && l[0] != '_')) return false;
    for (char c : l)
        if (c != l[0]) return false;
    return true;
}

// Splits "| a | b |" into cells; `\|` stays inside a cell.
std::vector<std::string> splitRow(std::string_view l) {
    l = trim(l);
    if (!l.empty() && l.front() == '|') l.remove_prefix(1);
    if (!l.empty() && l.back() == '|' && (l.size() < 2 || l[l.size() - 2] != '\\')) l.remove_suffix(1);
    std::vector<std::string> cells;
    std::string cur;
    for (size_t i = 0; i < l.size(); ++i) {
        if (l[i] == '\\' && i + 1 < l.size() && l[i + 1] == '|') { cur += '|'; ++i; }
        else if (l[i] == '|') { cells.push_back(std::string(trim(cur))); cur.clear(); }
        else cur += l[i];
    }
    cells.push_back(std::string(trim(cur)));
    return cells;
}

bool isSeparatorRow(std::string_view l) {
    l = trim(l);
    if (l.find('-') == std::string_view::npos) return false;
    for (char c : l)
        if (c != '|' && c != '-' && c != ':' && c != ' ') return false;
    return true;
}

bool isTableStart(std::string_view l) { return trim(l).size() > 1 && trim(l).front() == '|'; }
}  // namespace

bool isExternal(std::string_view t) {
    size_t i = 0;
    while (i < t.size() && (std::isalnum(static_cast<unsigned char>(t[i])) || t[i] == '+' || t[i] == '-' || t[i] == '.')) ++i;
    return i >= 2 && i < t.size() && t[i] == ':';
}

std::string resolveLink(std::string_view cur, std::string_view target) {
    if (const size_t h = target.find('#'); h != std::string_view::npos) target = target.substr(0, h);
    if (target.empty() || isExternal(target)) return {};
    while (startsWith(target, "./")) target.remove_prefix(2);
    const bool inReference = startsWith(cur, "reference/");
    if (startsWith(target, "../")) {  // from a reference page to the error pages (or back)
        target.remove_prefix(3);
        if (startsWith(target, "errors/")) target.remove_prefix(7);
        std::string t(target);
        return t == "index.md" ? "errors/index.md" : t;
    }
    std::string t(target);
    if (startsWith(t, "reference/") || startsWith(t, "errors/")) return t;
    for (const std::string_view folder : {"blocks/", "sounds/", "guide/"})  // library and guide pages: links stay in their folder
        if (startsWith(cur, folder)) return std::string(folder) + t;
    if (t == "index.md") return inReference ? "reference/index.md" : "errors/index.md";
    return inReference ? "reference/" + t : t;
}

namespace {
std::string escapeHtml(std::string_view s) {
    std::string r;
    for (const char c : s)
        switch (c) {
            case '&': r += "&amp;"; break;
            case '<': r += "&lt;"; break;
            case '>': r += "&gt;"; break;
            case '"': r += "&quot;"; break;
            case '\'': r += "&#39;"; break;
            default: r += c;
        }
    return r;
}

std::string inlineHtml(const Spans& spans, const std::function<std::string(const std::string&)>& href) {
    std::string r;
    for (const auto& s : spans) {
        std::string t = escapeHtml(s.text);
        if (s.code) t = "<code>" + t + "</code>";
        if (s.italic) t = "<em>" + t + "</em>";
        if (s.bold) t = "<strong>" + t + "</strong>";
        if (!s.link.empty()) {
            const std::string to = href(s.link);
            if (!to.empty()) t = "<a href=\"" + escapeHtml(to) + "\">" + t + "</a>";
        }
        r += t;
    }
    return r;
}
}  // namespace

std::string toHtml(const Document& d, const std::function<std::string(const std::string&)>& href) {
    std::string r;
    std::string list;  // the open list tag
    const auto endList = [&] {
        if (!list.empty()) r += "</" + list + ">\n";
        list.clear();
    };
    for (const auto& b : d.blocks) {
        const bool item = b.kind == Block::Kind::Bullet || b.kind == Block::Kind::Numbered;
        const std::string tag = b.kind == Block::Kind::Numbered ? "ol" : "ul";
        if (!item || tag != list) endList();
        switch (b.kind) {
            case Block::Kind::Heading: {
                const std::string h = "h" + std::to_string(b.level);
                r += "<" + h + ">" + inlineHtml(b.spans, href) + "</" + h + ">\n";
                break;
            }
            case Block::Kind::Paragraph: r += "<p>" + inlineHtml(b.spans, href) + "</p>\n"; break;
            case Block::Kind::Bullet:
            case Block::Kind::Numbered:
                if (list.empty()) {
                    list = tag;
                    r += "<" + tag + (tag == "ol" && b.number > 1 ? " start=\"" + std::to_string(b.number) + "\"" : "") + ">\n";
                }
                r += "<li>" + inlineHtml(b.spans, href) + "</li>\n";
                break;
            case Block::Kind::Code: {
                r += "<pre><code>";
                for (const auto& line : b.lines) r += escapeHtml(line) + "\n";
                r += "</code></pre>\n";
                break;
            }
            case Block::Kind::Table: {
                r += "<table>\n<tr>";
                for (const auto& cell : b.header) r += "<th>" + inlineHtml(cell, href) + "</th>";
                r += "</tr>\n";
                for (const auto& row : b.rows) {
                    r += "<tr>";
                    for (const auto& cell : row) r += "<td>" + inlineHtml(cell, href) + "</td>";
                    r += "</tr>\n";
                }
                r += "</table>\n";
                break;
            }
            case Block::Kind::Rule: r += "<hr>\n"; break;
        }
    }
    endList();
    return r;
}

std::string plainText(const Spans& s) {
    std::string r;
    for (const auto& x : s) r += x.text;
    return r;
}

Spans parseInline(std::string_view in, std::vector<std::string>* warnings) {
    Spans out;
    std::string cur;
    bool bold = false, italic = false;
    auto flush = [&] {
        if (cur.empty()) return;
        Span s;
        s.text = cur;
        s.bold = bold;
        s.italic = italic;
        out.push_back(std::move(s));
        cur.clear();
    };
    auto unclosed = [&](const char* what) { warn(warnings, 0, std::string("unclosed ") + what); };
    for (size_t i = 0; i < in.size(); ++i) {
        const char c = in[i];
        if (c == '\\' && i + 1 < in.size() && std::ispunct(static_cast<unsigned char>(in[i + 1]))) {
            cur += in[++i];
        } else if (c == '`') {
            size_t n = 1;
            while (i + n < in.size() && in[i + n] == '`') ++n;
            const std::string fence(n, '`');
            const size_t end = in.find(fence, i + n);
            if (end == std::string_view::npos) { cur += in.substr(i, n); i += n - 1; unclosed("code span"); continue; }
            flush();
            Span s;
            s.text = std::string(trim(in.substr(i + n, end - i - n)));
            s.code = true;
            s.bold = bold;
            s.italic = italic;
            out.push_back(std::move(s));
            i = end + n - 1;
        } else if (c == '*' && i + 1 < in.size() && in[i + 1] == '*') {
            if (!bold && in.find("**", i + 2) == std::string_view::npos) { cur += "**"; ++i; unclosed("bold"); continue; }
            flush();
            bold = !bold;
            ++i;
        } else if (c == '*') {
            const bool ok = italic || (i + 1 < in.size() && in[i + 1] != ' ' && in.find('*', i + 1) != std::string_view::npos);
            if (!ok) { cur += c; continue; }  // a lone star (e.g. "*.md") is just a star
            flush();
            italic = !italic;
        } else if (c == '!' && i + 1 < in.size() && in[i + 1] == '[') {
            warn(warnings, 0, "image shown as text");
            cur += c;
        } else if (c == '[') {
            const size_t close = in.find("](", i);
            const size_t end = close == std::string_view::npos ? close : in.find(')', close);
            if (end == std::string_view::npos) { cur += c; continue; }  // a lone [ is just text (e.g. "slots[0]")
            flush();
            Span s;
            s.text = std::string(in.substr(i + 1, close - i - 1));
            s.link = std::string(trim(in.substr(close + 2, end - close - 2)));
            s.bold = bold;
            s.italic = italic;
            if (s.link.empty()) s.link = "#";  // an empty target still reads as a link, to nowhere
            out.push_back(std::move(s));
            i = end;
        } else if (c == '<' && i + 1 < in.size() && (std::isalpha(static_cast<unsigned char>(in[i + 1])) || in[i + 1] == '/') && in.find('>', i) != std::string_view::npos) {
            warn(warnings, 0, "inline HTML shown as text");
            cur += c;
        } else {
            cur += c;
        }
    }
    if (bold || italic) unclosed("emphasis");
    flush();
    return out;
}

Document parse(std::string_view md) {
    Document doc;
    std::vector<std::string_view> lines;
    for (size_t pos = 0; pos <= md.size();) {
        size_t nl = md.find('\n', pos);
        if (nl == std::string_view::npos) nl = md.size();
        std::string_view l = md.substr(pos, nl - pos);
        if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
        lines.push_back(l);
        pos = nl + 1;
    }
    auto inl = [&](std::string_view t, size_t lineNo) {
        std::vector<std::string> w;
        Spans s = parseInline(t, &w);
        for (auto& m : w) doc.warnings.push_back("line " + std::to_string(lineNo) + m.substr(m.find(':')));
        return s;
    };

    size_t i = 0;
    while (i < lines.size()) {
        const std::string_view l = lines[i];
        const std::string_view t = trim(l);
        const size_t lineNo = i + 1;
        if (t.empty()) { ++i; continue; }

        if (startsWith(t, "<!--")) {  // comment, possibly over several lines
            while (i < lines.size() && lines[i].find("-->") == std::string_view::npos) ++i;
            if (i >= lines.size()) warn(&doc.warnings, static_cast<int>(lineNo), "unclosed comment");
            ++i;
            continue;
        }
        if (startsWith(t, "```") || startsWith(t, "~~~")) {
            Block b;
            b.kind = Block::Kind::Code;
            const std::string fence(t.substr(0, 3));
            ++i;
            bool closed = false;
            for (; i < lines.size(); ++i) {
                if (startsWith(trim(lines[i]), fence)) { closed = true; ++i; break; }
                b.lines.emplace_back(lines[i]);
            }
            if (!closed) warn(&doc.warnings, static_cast<int>(lineNo), "unclosed code block");
            doc.blocks.push_back(std::move(b));
            continue;
        }
        if (t[0] == '#') {
            size_t n = 0;
            while (n < t.size() && t[n] == '#') ++n;
            if (n <= 6 && (n == t.size() || t[n] == ' ')) {
                Block b;
                b.kind = Block::Kind::Heading;
                b.level = static_cast<int>(n);
                b.spans = inl(trim(t.substr(n)), lineNo);
                doc.blocks.push_back(std::move(b));
                ++i;
                continue;
            }
        }
        if (isRule(t) && bulletText(t) == std::string_view::npos) {
            Block b;
            b.kind = Block::Kind::Rule;
            doc.blocks.push_back(std::move(b));
            ++i;
            continue;
        }
        if (isTableStart(t) && i + 1 < lines.size() && isTableStart(lines[i + 1]) && isSeparatorRow(lines[i + 1])) {
            Block b;
            b.kind = Block::Kind::Table;
            for (const auto& c : splitRow(t)) b.header.push_back(inl(c, lineNo));
            i += 2;
            for (; i < lines.size() && isTableStart(lines[i]); ++i) {
                auto cells = splitRow(lines[i]);
                cells.resize(b.header.size());
                std::vector<Spans> row;
                for (const auto& c : cells) row.push_back(inl(c, i + 1));
                b.rows.push_back(std::move(row));
            }
            doc.blocks.push_back(std::move(b));
            continue;
        }
        int number = 0;
        size_t off = bulletText(l);
        const bool numbered = off == std::string_view::npos && (off = numberedText(l, number)) != std::string_view::npos;
        if (off != std::string_view::npos) {
            Block b;
            b.kind = numbered ? Block::Kind::Numbered : Block::Kind::Bullet;
            b.number = number;
            std::string text(trim(l.substr(off)));
            const int base = indentOf(l);
            ++i;
            // continuation lines: indented deeper, not a new item
            while (i < lines.size() && !trim(lines[i]).empty() && indentOf(lines[i]) > base && bulletText(lines[i]) == std::string_view::npos) {
                text += ' ';
                text += trim(lines[i]);
                ++i;
            }
            b.spans = inl(text, lineNo);
            doc.blocks.push_back(std::move(b));
            continue;
        }
        // paragraph (also the fallback for block quotes and raw HTML lines)
        if (t[0] == '>') warn(&doc.warnings, static_cast<int>(lineNo), "block quote shown as plain paragraph");
        else if (t[0] == '<' && t.size() > 1 && (std::isalpha(static_cast<unsigned char>(t[1])) || t[1] == '/')) warn(&doc.warnings, static_cast<int>(lineNo), "HTML shown as text");
        else if (isTableStart(t)) warn(&doc.warnings, static_cast<int>(lineNo), "table without separator line shown as text");
        std::string text(t[0] == '>' ? trim(t.substr(1)) : t);
        ++i;
        while (i < lines.size()) {
            const std::string_view n = trim(lines[i]);
            if (n.empty() || n[0] == '#' || startsWith(n, "```") || startsWith(n, "~~~") || startsWith(n, "<!--") || isRule(n) ||
                bulletText(lines[i]) != std::string_view::npos || (n[0] == '|' ) )
                break;
            int dummy = 0;
            if (numberedText(lines[i], dummy) != std::string_view::npos) break;
            text += ' ';
            text += n[0] == '>' ? trim(n.substr(1)) : n;
            ++i;
        }
        Block b;
        b.kind = Block::Kind::Paragraph;
        b.spans = inl(text, lineNo);
        doc.blocks.push_back(std::move(b));
    }
    return doc;
}

}  // namespace sqn::md
