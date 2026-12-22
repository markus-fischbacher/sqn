// SPDX-License-Identifier: AGPL-3.0-only
// sqn_auto_fill: writes "auto ok/nok" into the Ergebnis column of the test protocols from the results of the automatic tests.
//   sqn_auto_fill --rows-dir build/product/rows --src <repo> [--date YYYY-MM-DD] [--dry-run] [--strict] protocol.md ...
// Exit code 0 normally; 1 on an error or (with --strict) if a source names a row that no protocol has; 2 on a usage error.
#include "AutoFill.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>

using namespace sqn::protocol;

int main (int argc, char** argv)
{
    std::string rowsDir, src, date;
    bool dryRun = false, strict = false;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--rows-dir" && i + 1 < argc) rowsDir = argv[++i];
        else if (a == "--src" && i + 1 < argc) src = argv[++i];
        else if (a == "--date" && i + 1 < argc) date = argv[++i];
        else if (a == "--dry-run") dryRun = true;
        else if (a == "--strict") strict = true;
        else if (! a.empty() && a[0] != '-') files.push_back (a);
        else { std::fprintf (stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    if (rowsDir.empty() || src.empty() || files.empty())
    {
        std::fprintf (stderr, "usage: %s --rows-dir DIR --src REPO [--date YYYY-MM-DD] [--dry-run] [--strict] PROTOCOL.md ...\n", argv[0]);
        return 2;
    }
    if (date.empty())
    {
        const std::time_t t = std::time (nullptr);
        std::tm local {};
#ifdef _WIN32
        localtime_s (&local, &t);
#else
        localtime_r (&t, &local);
#endif
        char buf[16];
        std::strftime (buf, sizeof buf, "%Y-%m-%d", &local);
        date = buf;
    }

    const auto occ = scanSources ({ src + "/core/tests", src + "/src", src + "/tools" });
    const auto results = readResults (rowsDir);
    const auto variants = defaultVariants();
    std::printf ("auto fill: %zu markers in the sources, %zu scopes in the results (%s)%s\n", occ.size(), results.size(), rowsDir.c_str(), dryRun ? ", dry run" : "");

    int rc = 0;
    Summary all;
    std::vector<std::string> known;
    for (auto& f : files)
    {
        std::string text;
        if (readFile (f, text))
        {
            const auto rows = parse (text);
            for (auto& id : rowIds (rows, prefixFromPath (f)))
                known.push_back (id);
        }
        const auto s = fillProtocol (f, occ, results, variants, date, dryRun);
        if (! s.error.empty())
        {
            std::fprintf (stderr, "%s: %s\n", f.c_str(), s.error.c_str());
            rc = 1;
        }
        std::printf ("\n%s (%d rows)\n", f.c_str(), s.total);
        std::printf ("  auto ok:               %d\n", s.autoOk);
        std::printf ("  auto nok:              %d\n", s.autoNok);
        std::printf ("  auto: nicht gelaufen:  %d\n", s.notRun);
        std::printf ("  left for the person:   %zu empty with no automatic test, %d already decided by the person (not touched)\n", s.forMaxx.size(), s.maxxDecided);
        for (auto& x : s.failures) std::printf ("  FAILED   %s\n", x.c_str());
        for (auto& x : s.disagreements) std::printf ("  DIFFERS  %s\n", x.c_str());
        for (auto& x : s.warnings) std::printf ("  WARNING  %s\n", x.c_str());
        if (! s.forMaxx.empty())
        {
            std::string list;
            for (auto& id : s.forMaxx) list += " " + id;
            std::printf ("  to do by hand:%s\n", list.c_str());
        }
        all.autoOk += s.autoOk; all.autoNok += s.autoNok; all.notRun += s.notRun; all.total += s.total;
        all.maxxDecided += s.maxxDecided; all.unmapped += s.unmapped;
    }
    const auto unknown = unknownRowIds (occ, known);
    for (auto& u : unknown)
        std::fprintf (stderr, "unknown row ID in the sources: %s\n", u.c_str());
    if (strict && ! unknown.empty())
        rc = 1;
    std::printf ("\nsummary: %d rows, auto ok %d, auto nok %d, nicht gelaufen %d, decided by the person %d, no automatic test %d\n",
                 all.total, all.autoOk, all.autoNok, all.notRun, all.maxxDecided, all.unmapped);
    return rc;
}
