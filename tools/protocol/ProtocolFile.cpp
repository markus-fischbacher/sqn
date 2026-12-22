// SPDX-License-Identifier: AGPL-3.0-only
#include "ProtocolFile.h"

#include <cstdio>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace sqn::protocol
{
namespace
{
struct Cell
{
    size_t begin = 0, end = 0;  // byte range of the raw cell content between two pipes (padding included)
};

struct Line
{
    size_t begin = 0, end = 0;  // without the line break
};

std::vector<Line> splitLines (const std::string& t)
{
    std::vector<Line> out;
    size_t pos = 0;
    while (pos <= t.size())
    {
        size_t nl = t.find ('\n', pos);
        size_t e = nl == std::string::npos ? t.size() : nl;
        size_t realEnd = e;
        if (realEnd > pos && t[realEnd - 1] == '\r')
            --realEnd;
        out.push_back ({ pos, realEnd });
        if (nl == std::string::npos)
            break;
        pos = nl + 1;
    }
    return out;
}

std::string trim (const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t'))
        ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t'))
        --b;
    return s.substr (a, b - a);
}

std::string unescapePipes (const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '\\' && i + 1 < s.size() && s[i + 1] == '|')
            continue;
        o += s[i];
    }
    return o;
}

// Cells of a table line: the ranges between unescaped pipes; the leading and trailing pipe are not cells.
bool splitCells (const std::string& t, Line l, std::vector<Cell>& cells)
{
    cells.clear();
    size_t i = l.begin;
    while (i < l.end && (t[i] == ' ' || t[i] == '\t'))
        ++i;
    if (i >= l.end || t[i] != '|')
        return false;
    size_t start = i + 1;
    for (size_t k = start; k < l.end; ++k)
    {
        if (t[k] == '\\' && k + 1 < l.end)
        {
            ++k;
            continue;
        }
        if (t[k] == '|')
        {
            cells.push_back ({ start, k });
            start = k + 1;
        }
    }
    // text after the last pipe (a line without closing pipe) is a cell too
    if (start < l.end && trim (t.substr (start, l.end - start)).size() > 0)
        cells.push_back ({ start, l.end });
    return true;
}

bool isSeparator (const std::string& t, const std::vector<Cell>& cells)
{
    if (cells.empty())
        return false;
    for (auto c : cells)
    {
        const auto s = trim (t.substr (c.begin, c.end - c.begin));
        if (s.empty())
            return false;
        for (char ch : s)
            if (ch != '-' && ch != ':')
                return false;
    }
    return true;
}

struct ParsedRow
{
    Row row;
    std::vector<Cell> cells;
    int ergIdx = -1, notizIdx = -1;
};

std::vector<ParsedRow> parseInternal (const std::string& t)
{
    std::vector<ParsedRow> out;
    const auto lines = splitLines (t);
    std::string section;
    std::vector<Cell> cells;
    for (size_t li = 0; li < lines.size(); ++li)
    {
        const auto ln = lines[li];
        const auto text = t.substr (ln.begin, ln.end - ln.begin);
        if (!text.empty() && text[0] == '#')
        {
            size_t k = 0;
            while (k < text.size() && text[k] == '#')
                ++k;
            section = trim (text.substr (k));
            continue;
        }
        if (!splitCells (t, ln, cells) || li + 1 >= lines.size())
            continue;
        std::vector<Cell> sep;
        if (!splitCells (t, lines[li + 1], sep) || !isSeparator (t, sep))
            continue;
        // header row: find the columns by name
        int nrIdx = -1, stepIdx = -1, expIdx = -1, ergIdx = -1, notizIdx = -1;
        for (size_t c = 0; c < cells.size(); ++c)
        {
            const auto h = trim (t.substr (cells[c].begin, cells[c].end - cells[c].begin));
            if (h == "Nr" || h == "Nr.")  // phase 2 section 10 writes "Nr."
                nrIdx = int (c);
            else if (h == "Schritt")
                stepIdx = int (c);
            else if (h == "Erwartet")
                expIdx = int (c);
            else if (h == "Ergebnis")
                ergIdx = int (c);
            else if (h == "Notiz")
                notizIdx = int (c);
        }
        const bool isTest = ergIdx >= 0 && notizIdx >= 0;
        size_t r = li + 2;
        for (; r < lines.size(); ++r)
        {
            std::vector<Cell> rc;
            if (!splitCells (t, lines[r], rc))
                break;
            if (!isTest)
                continue;
            ParsedRow pr;
            auto get = [&] (int idx) -> std::string {
                if (idx < 0 || idx >= int (rc.size()))
                    return {};
                return unescapePipes (trim (t.substr (rc[idx].begin, rc[idx].end - rc[idx].begin)));
            };
            pr.row.section = section;
            pr.row.nr = get (nrIdx);
            pr.row.step = get (stepIdx);
            pr.row.expected = get (expIdx);
            pr.row.result = get (ergIdx);
            pr.row.note = get (notizIdx);
            pr.row.editable = ergIdx < int (rc.size()) && notizIdx < int (rc.size());
            pr.row.line = int (r);
            pr.cells = rc;
            pr.ergIdx = ergIdx;
            pr.notizIdx = notizIdx;
            out.push_back (std::move (pr));
        }
        li = r - 1;
    }
    return out;
}

std::string cleanForCell (const std::string& s)
{
    std::string o;
    for (char ch : trim (s))
    {
        if (ch == '\n' || ch == '\r')
        {
            if (!o.empty() && o.back() != ' ')
                o += ' ';
        }
        else if (ch == '|')
            o += "\\|";
        else
            o += ch;
    }
    return trim (o);
}

// New raw cell: one space of padding on the left, the value, then padding up to the old width (never shorter than needed).
std::string newRawCell (const std::string& oldRaw, const std::string& value)
{
    std::string raw = " " + value;
    // count UTF-8 characters so umlauts do not count twice
    auto chars = [] (const std::string& s) {
        size_t n = 0;
        for (unsigned char c : s)
            if ((c & 0xC0) != 0x80)
                ++n;
        return n;
    };
    const size_t want = chars (oldRaw);
    size_t have = chars (raw) + 1;
    if (have < want)
        raw.append (want - have, ' ');
    raw += ' ';
    return raw;
}
}  // namespace

std::vector<Row> parse (const std::string& text)
{
    std::vector<Row> rows;
    for (auto& p : parseInternal (text))
        rows.push_back (p.row);
    return rows;
}

std::string applyEdits (const std::string& text, const std::vector<Edit>& edits, std::vector<std::string>* missing)
{
    const auto rows = parseInternal (text);
    struct Rep
    {
        size_t begin, end;
        std::string with;
    };
    std::vector<Rep> reps;
    for (const auto& e : edits)
    {
        const ParsedRow* hit = nullptr;
        for (const auto& r : rows)
            if (r.row.nr == e.nr && r.row.step == e.step && r.row.editable)
            {
                hit = &r;
                break;
            }
        if (hit == nullptr)
        {
            if (missing != nullptr)
                missing->push_back (e.nr);
            continue;
        }
        if (cleanForCell (e.result) != hit->row.result)
        {
            const auto c = hit->cells[hit->ergIdx];
            reps.push_back ({ c.begin, c.end, newRawCell (text.substr (c.begin, c.end - c.begin), cleanForCell (e.result)) });
        }
        if (cleanForCell (e.note) != hit->row.note)
        {
            const auto c = hit->cells[hit->notizIdx];
            reps.push_back ({ c.begin, c.end, newRawCell (text.substr (c.begin, c.end - c.begin), cleanForCell (e.note)) });
        }
    }
    // apply from the back so earlier offsets stay valid
    std::sort (reps.begin(), reps.end(), [] (const Rep& a, const Rep& b) { return a.begin > b.begin; });
    std::string out = text;
    for (const auto& r : reps)
        out.replace (r.begin, r.end - r.begin, r.with);
    return out;
}

bool readFile (const std::string& path, std::string& out)
{
    std::ifstream f (std::filesystem::path (path), std::ios::binary);
    if (!f)
        return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool writeFileAtomic (const std::string& path, const std::string& content, std::string* error)
{
    namespace fs = std::filesystem;
    const fs::path target = fs::path (path);
    const fs::path tmp = target.parent_path() / (target.filename().string() + ".tmp-sqn");
    {
        std::ofstream f (tmp, std::ios::binary | std::ios::trunc);
        if (!f)
        {
            if (error != nullptr)
                *error = "cannot create " + tmp.string();
            return false;
        }
        f.write (content.data(), std::streamsize (content.size()));
        f.flush();
        if (!f)
        {
            if (error != nullptr)
                *error = "cannot write " + tmp.string();
            std::error_code ec;
            fs::remove (tmp, ec);
            return false;
        }
    }
    std::error_code ec;
    fs::rename (tmp, target, ec);
    if (ec)
    {
        if (error != nullptr)
            *error = "rename failed: " + ec.message();
        fs::remove (tmp, ec);
        return false;
    }
    return true;
}

SaveReport save (const std::string& path, const std::string& loadedText, const std::vector<Edit>& edits)
{
    SaveReport rep;
    std::string disk;
    if (!readFile (path, disk))
    {
        rep.error = "cannot read " + path;
        return rep;
    }
    std::vector<Edit> use;
    if (disk == loadedText)
        use = edits;
    else
    {
        rep.mergedWithDisk = true;
        const auto rows = parse (disk);
        for (const auto& e : edits)
        {
            const Row* hit = nullptr;
            for (const auto& r : rows)
                if (r.nr == e.nr && r.step == e.step)
                {
                    hit = &r;
                    break;
                }
            if (hit == nullptr)
            {
                rep.missing.push_back (e.nr);
                continue;
            }
            const bool sameAsBase = hit->result == e.baseResult && hit->note == e.baseNote;
            const bool alreadyMine = hit->result == cleanForCell (e.result) && hit->note == cleanForCell (e.note);
            if (!sameAsBase && !alreadyMine)
            {
                rep.conflicts.push_back (e.nr);
                continue;
            }
            use.push_back (e);
        }
    }
    const auto updated = applyEdits (disk, use, &rep.missing);
    if (updated == disk)
        return rep;
    rep.written = writeFileAtomic (path, updated, &rep.error);
    return rep;
}
}  // namespace sqn::protocol
