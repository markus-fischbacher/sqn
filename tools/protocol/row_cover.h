// SPDX-License-Identifier: AGPL-3.0-only
// Row coverage for the hand-test protocol (docs/TESTPROTOKOLL-phase*.md): an automatic test says which protocol row(s) the checks
// below a marker cover. Plain C++ (no JUCE), header only, used by test executables only, never by product code.
//
// In a test file:
//     #define SQN_ROWCOVER_NAME "effects_tests"              // name of the test (the result file is rows/<name>.jsonl)
//     #define SQN_ROWCOVER_COUNTERS gChecks, gFailures        // the file's own CHECK counters (checks run, checks failed)
//     #include "row_cover.h"
//     ...
//     SQN_COVERS ("P2-7.2", "P2-7.3");   // every CHECK from here to the next SQN_COVERS / SQN_COVERS_END belongs to these rows
//     CHECK (...);
//     SQN_COVERS_END ();
// Row ID = "P<phase>-<Nr>" as written in the protocol; a Nr that occurs twice gets a, b ... in file order ("P2-10.10a").
// Keep each SQN_COVERS on ONE line with plain string literals: tools/protocol/auto_fill scans the sources for exactly that
// (grep SQN_COVERS lists the whole mapping) and matches them with the results by file name and line.
//
// A marker closes the section before it; a scope with failures marks all its rows nok, a row is ok only if ALL its scopes ran
// (in every language variant of the test) and passed. Results go to $SQN_ROWS_DIR (default: SQN_ROWS_DIR compiled in by CMake,
// build/rows); one JSON line per scope: {"test","rows","file","line","checks","failures"}. SQN_LANG, if set, is appended to the
// test name ("sqn_ui_tests_de").
#pragma once
#ifdef _MSC_VER
#pragma warning(disable : 4996)  // getenv: test code only
#endif
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace sqn::rowcover
{
class Recorder
{
public:
    static Recorder& get() { static Recorder r; return r; }

    void begin (const char* file, int line, std::vector<std::string> rows, std::function<std::pair<long long, long long>()> counters)
    {
        end();
        file_ = baseName (file);
        line_ = line;
        rows_ = std::move (rows);
        counters_ = std::move (counters);
        auto c = counters_();
        startChecks_ = c.first;
        startFailures_ = c.second;
        open_ = true;
    }

    void end()
    {
        if (! open_)
            return;
        open_ = false;
        auto c = counters_();
        write (c.first - startChecks_, c.second - startFailures_);
    }

    void setName (std::string name) { name_ = std::move (name); }

    ~Recorder() { end(); }

private:
    static std::string baseName (const char* path)
    {
        std::string p (path);
        auto s = p.find_last_of ("/\\");
        return s == std::string::npos ? p : p.substr (s + 1);
    }

    static std::string escape (const std::string& s)
    {
        std::string o;
        for (char c : s)
            if (c == '"' || c == '\\') { o += '\\'; o += c; } else o += c;
        return o;
    }

    void write (long long checks, long long failures)
    {
        std::string dir;
        if (const char* env = std::getenv ("SQN_ROWS_DIR"))
            dir = env;
#ifdef SQN_ROWS_DIR
        else
            dir = SQN_ROWS_DIR;
#endif
        if (dir.empty() || name_.empty())
            return;
        std::string test = name_;
        if (const char* lang = std::getenv ("SQN_LANG"))
            if (*lang)
                test += std::string ("_") + lang;
        std::error_code ec;
        std::filesystem::create_directories (dir, ec);
        // A test run in parts (SQN_ROWS_PART) writes one file per part: the processes run at the same time.
        std::string fileName = test;
        if (const char* part = std::getenv ("SQN_ROWS_PART"))
            if (*part)
                fileName += std::string (".") + part;
        if (! started_)
            removeOtherRuns (dir, test, fileName != test);
        const auto path = (std::filesystem::path (dir) / (fileName + ".jsonl")).string();
        // The first write of a process starts a fresh file (a run is one file), later writes append.
        std::FILE* f = std::fopen (path.c_str(), started_ ? "ab" : "wb");
        started_ = true;
        if (f == nullptr)
            return;
        std::fprintf (f, "{\"test\":\"%s\",\"rows\":[", escape (test).c_str());
        for (size_t i = 0; i < rows_.size(); ++i)
            std::fprintf (f, "%s\"%s\"", i ? "," : "", escape (rows_[i]).c_str());
        std::fprintf (f, "],\"file\":\"%s\",\"line\":%d,\"checks\":%lld,\"failures\":%lld}\n", escape (file_).c_str(), line_, checks, failures);
        std::fclose (f);
    }

    // A run in parts and a run in one go never count together: the one that writes removes what the other left.
    static void removeOtherRuns (const std::string& dir, const std::string& test, bool inParts)
    {
        std::error_code ec;
        if (inParts)
        {
            std::filesystem::remove (std::filesystem::path (dir) / (test + ".jsonl"), ec);
            return;
        }
        std::vector<std::filesystem::path> old;
        for (std::filesystem::directory_iterator it (dir, ec), end; ! ec && it != end; it.increment (ec))
        {
            const auto n = it->path().filename().string();
            if (n.rfind (test + ".", 0) == 0 && n != test + ".jsonl")
                old.push_back (it->path());
        }
        for (const auto& p : old)
            std::filesystem::remove (p, ec);
    }

    std::string name_, file_;
    int line_ = 0;
    std::vector<std::string> rows_;
    std::function<std::pair<long long, long long>()> counters_;
    long long startChecks_ = 0, startFailures_ = 0;
    bool open_ = false, started_ = false;
};

inline void begin (const char* name, const char* file, int line, std::vector<std::string> rows, std::function<std::pair<long long, long long>()> counters)
{
    Recorder::get().setName (name);
    Recorder::get().begin (file, line, std::move (rows), std::move (counters));
}
inline void end() { Recorder::get().end(); }
}  // namespace sqn::rowcover

#define SQN_COVERS(...) ::sqn::rowcover::begin (SQN_ROWCOVER_NAME, __FILE__, __LINE__, { __VA_ARGS__ }, [] { return std::pair<long long, long long> (SQN_ROWCOVER_COUNTERS); })
#define SQN_COVERS_END() ::sqn::rowcover::end()
