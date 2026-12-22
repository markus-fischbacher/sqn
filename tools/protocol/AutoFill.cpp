// SPDX-License-Identifier: AGPL-3.0-only
#include "AutoFill.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace sqn::protocol
{
namespace
{
std::string jsonString (const std::string& line, const std::string& key)
{
    const std::string k = "\"" + key + "\":\"";
    auto p = line.find (k);
    if (p == std::string::npos)
        return {};
    p += k.size();
    std::string out;
    for (; p < line.size() && line[p] != '"'; ++p)
    {
        if (line[p] == '\\' && p + 1 < line.size())
            ++p;
        out += line[p];
    }
    return out;
}

long long jsonInt (const std::string& line, const std::string& key)
{
    const std::string k = "\"" + key + "\":";
    auto p = line.find (k);
    if (p == std::string::npos)
        return 0;
    return std::atoll (line.c_str() + p + k.size());
}

std::vector<std::string> jsonStringArray (const std::string& line, const std::string& key)
{
    std::vector<std::string> out;
    const std::string k = "\"" + key + "\":[";
    auto p = line.find (k);
    if (p == std::string::npos)
        return out;
    p += k.size();
    const auto e = line.find (']', p);
    while (p < e)
    {
        auto a = line.find ('"', p);
        if (a == std::string::npos || a >= e)
            break;
        std::string s;
        size_t q = a + 1;
        for (; q < line.size() && line[q] != '"'; ++q)
        {
            if (line[q] == '\\' && q + 1 < line.size())
                ++q;
            s += line[q];
        }
        out.push_back (s);
        p = q + 1;
    }
    return out;
}

bool isAuto (const std::string& cell) { return cell.rfind ("auto", 0) == 0; }

std::string joinTests (const std::vector<std::string>& names)
{
    std::string s;
    for (auto& n : names)
        s += (s.empty() ? "" : "+") + n;
    return s;
}
}  // namespace

std::string prefixFromPath (const std::string& path)
{
    const auto name = fs::path (path).filename().string();
    const auto p = name.find ("phase");
    if (p == std::string::npos)
        return "P";
    size_t q = p + 5;
    std::string digits;
    while (q < name.size() && std::isdigit (static_cast<unsigned char> (name[q])))
        digits += name[q++];
    return "P" + digits;
}

std::vector<std::string> rowIds (const std::vector<Row>& rows, const std::string& prefix)
{
    std::map<std::string, int> count;
    for (auto& r : rows)
        if (r.editable)
            ++count[r.nr];
    std::map<std::string, int> seen;
    std::vector<std::string> ids;
    for (auto& r : rows)
    {
        std::string id = prefix + "-" + r.nr;
        if (r.editable && count[r.nr] > 1)
            id += static_cast<char> ('a' + seen[r.nr]++);
        ids.push_back (id);
    }
    return ids;
}

std::vector<Occurrence> scanSources (const std::vector<std::string>& roots)
{
    std::vector<Occurrence> out;
    static const std::regex nameRe (R"re(^\s*#\s*define\s+SQN_ROWCOVER_NAME\s+"([^"]+)")re");
    static const std::regex coversRe (R"re(^\s*SQN_COVERS\s*\(\s*((?:"[^"]*"\s*,?\s*)+)\))re");
    static const std::regex strRe (R"re("([^"]*)")re");
    for (auto& root : roots)
    {
        std::error_code ec;
        if (! fs::exists (root, ec))
            continue;
        for (fs::recursive_directory_iterator it (root, fs::directory_options::skip_permission_denied, ec), end; it != end; it.increment (ec))
        {
            if (ec)
                break;
            const auto& p = it->path();
            if (it->is_directory() && (p.filename() == "build" || p.filename() == ".git" || p.filename().string().rfind ("build", 0) == 0))
            {
                it.disable_recursion_pending();
                continue;
            }
            if (! it->is_regular_file() || (p.extension() != ".cpp" && p.extension() != ".py"))
                continue;
            std::ifstream f (p);
            std::string line, name;
            std::vector<Occurrence> here;
            int n = 0;
            while (std::getline (f, line))
            {
                ++n;
                std::smatch m;
                if (name.empty() && std::regex_search (line, m, nameRe))
                    name = m[1];
                else if (std::regex_search (line, m, coversRe))
                {
                    Occurrence o;
                    o.file = p.filename().string();
                    o.line = n;
                    const std::string list = m[1];
                    for (auto i = std::sregex_iterator (list.begin(), list.end(), strRe); i != std::sregex_iterator(); ++i)
                        o.rows.push_back ((*i)[1]);
                    here.push_back (o);
                }
            }
            for (auto& o : here)
            {
                o.test = name;
                if (! name.empty())
                    out.push_back (o);
            }
        }
    }
    return out;
}

std::vector<ScopeResult> readResults (const std::string& dir)
{
    std::vector<ScopeResult> out;
    std::error_code ec;
    if (! fs::is_directory (dir, ec))
        return out;
    for (auto& e : fs::directory_iterator (dir, ec))
    {
        if (e.path().extension() != ".jsonl")
            continue;
        std::ifstream f (e.path());
        std::string line;
        while (std::getline (f, line))
        {
            if (line.empty())
                continue;
            ScopeResult r;
            r.test = jsonString (line, "test");
            r.file = jsonString (line, "file");
            r.line = static_cast<int> (jsonInt (line, "line"));
            r.checks = jsonInt (line, "checks");
            r.failures = jsonInt (line, "failures");
            r.rows = jsonStringArray (line, "rows");
            out.push_back (std::move (r));
        }
    }
    return out;
}

Variants defaultVariants() { return { { "sqn_ui_tests", { "de", "en" } }, { "sqn_gallery", { "de", "en" } } }; }

RowVerdict judge (const std::string& rowId, const std::vector<Occurrence>& occurrences, const std::vector<ScopeResult>& results,
                  const Variants& variants)
{
    RowVerdict v;
    std::vector<std::string> names;
    bool anyNok = false, anyNotRun = false;
    for (auto& o : occurrences)
    {
        if (std::find (o.rows.begin(), o.rows.end(), rowId) == o.rows.end())
            continue;
        if (std::find (names.begin(), names.end(), o.test) == names.end())
            names.push_back (o.test);
        std::vector<std::string> required;
        if (auto it = variants.find (o.test); it != variants.end())
            for (auto& s : it->second)
                required.push_back (o.test + "_" + s);
        else
            required.push_back (o.test);
        for (auto& test : required)
        {
            long long checks = 0, failures = 0;
            bool seen = false;
            for (auto& r : results)
                if (r.test == test && r.file == o.file && r.line == o.line)
                {
                    seen = true;
                    checks += r.checks;
                    failures += r.failures;
                }
            const std::string where = o.file + ":" + std::to_string (o.line);
            if (seen && failures > 0)
            {
                if (! anyNok)
                    v.detail = where;
                anyNok = true;
            }
            else if (! seen || checks == 0)
            {
                if (! anyNotRun)
                    v.detail = test + " " + where + (seen ? " (no checks)" : "");
                anyNotRun = true;
            }
        }
    }
    if (names.empty())
        return v;
    v.tests = joinTests (names);
    v.verdict = anyNok ? Verdict::Nok : anyNotRun ? Verdict::NotRun : Verdict::Ok;
    if (v.verdict == Verdict::Nok)
    {
        // report the failure place, not a not-run place found later
        for (auto& o : occurrences)
            if (std::find (o.rows.begin(), o.rows.end(), rowId) != o.rows.end())
                for (auto& r : results)
                    if (r.file == o.file && r.line == o.line && r.failures > 0)
                    {
                        v.detail = o.file + ":" + std::to_string (o.line);
                        return v;
                    }
    }
    if (v.verdict == Verdict::Ok)
        v.detail.clear();
    return v;
}

Summary fillProtocol (const std::string& path, const std::vector<Occurrence>& occurrences, const std::vector<ScopeResult>& results,
                      const Variants& variants, const std::string& date, bool dryRun)
{
    Summary s;
    std::string text;
    if (! readFile (path, text))
    {
        s.error = "cannot read " + path;
        return s;
    }
    const auto rows = parse (text);
    const auto ids = rowIds (rows, prefixFromPath (path));
    std::vector<Edit> edits;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto& r = rows[i];
        if (! r.editable)
            continue;
        ++s.total;
        const auto v = judge (ids[i], occurrences, results, variants);
        const bool person = ! r.result.empty() && ! isAuto (r.result);
        if (v.verdict == Verdict::Unmapped)
        {
            ++s.unmapped;
            if (r.result.empty())
                s.forMaxx.push_back (ids[i]);
            continue;
        }
        std::string value;
        switch (v.verdict)
        {
            case Verdict::Ok: value = "auto ok (" + date + ", " + v.tests + ")"; break;
            case Verdict::Nok: value = "auto nok (" + date + ", " + v.tests + ", " + v.detail + ")"; break;
            default: value = "auto: nicht gelaufen (" + v.tests + ")"; break;
        }
        if (v.verdict == Verdict::Nok)
            s.failures.push_back (ids[i] + ": " + v.detail);
        if (person)
        {
            ++s.maxxDecided;
            const bool isOk = r.result.rfind ("ok", 0) == 0, isNok = r.result.rfind ("nok", 0) == 0;
            if ((isOk && v.verdict == Verdict::Nok) || (isNok && v.verdict == Verdict::Ok))
                s.disagreements.push_back (ids[i] + ": person says '" + r.result + "', automatic says '" + value + "'");
            continue;
        }
        if (v.verdict == Verdict::Ok) ++s.autoOk;
        else if (v.verdict == Verdict::Nok) ++s.autoNok;
        else ++s.notRun;
        if (r.result == value)
        {
            ++s.unchanged;
            continue;
        }
        Edit e;
        e.nr = r.nr;
        e.step = r.step;
        e.baseResult = r.result;
        e.baseNote = r.note;
        e.result = value;
        e.note = r.note;
        edits.push_back (e);
    }
    if (! edits.empty() && ! dryRun)
    {
        const auto rep = save (path, text, edits);
        s.written = rep.written;
        s.error = rep.error;
        for (auto& c : rep.conflicts)
            s.warnings.push_back ("row " + c + " changed on disk meanwhile, not written");
        for (auto& m : rep.missing)
            s.warnings.push_back ("row " + m + " not found");
    }
    return s;
}

std::vector<std::string> unknownRowIds (const std::vector<Occurrence>& occurrences, const std::vector<std::string>& knownIds)
{
    std::set<std::string> known (knownIds.begin(), knownIds.end());
    std::vector<std::string> out;
    for (auto& o : occurrences)
        for (auto& r : o.rows)
            if (! known.count (r))
                out.push_back (o.file + ":" + std::to_string (o.line) + " " + r);
    return out;
}
}  // namespace sqn::protocol
