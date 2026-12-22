// SPDX-License-Identifier: AGPL-3.0-only
// Tests of the auto entry into the test protocol (plain C++, no JUCE).
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "AutoFill.h"

using namespace sqn::protocol;
namespace fs = std::filesystem;

static int checks = 0, failures = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static const char* kDoc =
    "# Protokoll\n\n## 1. Themes\n\n"
    "| Nr   | Schritt | Erwartet | Ergebnis | Notiz   |\n"
    "| ---- | ------- | -------- | -------- | ------- |\n"
    "| 1.1  | eins    | x        |          |         |\n"
    "| 1.2  | zwei    | x        | ok       | meins   |\n"
    "| 1.3  | drei    | x        | auto ok (2026-01-01, alt) |   |\n"
    "| 1.4  | vier    | x        |          |         |\n"
    "| 1.5  | fuenf   | x        |          |         |\n"
    "| 1.6  | sechs   | x        | nok      | kaputt  |\n"
    "| 1.7  | sieben  | x        |          |         |\n"
    "| 2.1  | a       | x        |          |         |\n"
    "| 2.1  | b       | x        |          |         |\n";

static std::string slurp (const std::string& p)
{
    std::string t;
    readFile (p, t);
    return t;
}

int main()
{
    const auto dir = fs::temp_directory_path() / "sqn_auto_fill_test";
    fs::remove_all (dir);
    fs::create_directories (dir / "src");
    fs::create_directories (dir / "rows");

    // a test source with markers (also one in a comment and one with two rows)
    {
        std::ofstream f (dir / "src" / "x_tests.cpp");
        f << "#define SQN_ROWCOVER_NAME \"x_tests\"\n"
             "void t() {\n"
             "    SQN_COVERS (\"P9-1.1\", \"P9-1.2\");\n"
             "    SQN_COVERS (\"P9-1.3\");\n"
             "    SQN_COVERS (\"P9-1.4\");\n"
             "    // SQN_COVERS (\"P9-1.5\");\n"
             "    SQN_COVERS (\"P9-1.6\");\n"
             "    SQN_COVERS (\"P9-2.1a\");\n"
             "    SQN_COVERS (\"P9-2.1b\");\n"
             "}\n";
        std::ofstream g (dir / "src" / "ui_tests.cpp");
        g << "#define SQN_ROWCOVER_NAME \"sqn_ui_tests\"\n"
             "void t() {\n"
             "    SQN_COVERS (\"P9-1.7\");\n"
             "}\n";
    }
    const auto occ = scanSources ({ (dir / "src").string() });
    CHECK (occ.size() == 7);
    CHECK (occ.size() > 0 && occ[0].rows.size() + occ[1].rows.size() >= 3);

    // the Live checks (Python, tools/live-test): the name is a comment, the marker is a call at the start of a line; examples after ">>>" and
    // markers of a file without a name do not count
    {
        fs::create_directories (dir / "py");
        std::ofstream f (dir / "py" / "live_x.py");
        f << "# define SQN_ROWCOVER_NAME \"sqn_live_tests\"\n"
             "def run():\n"
             "    SQN_COVERS (\"P9-3.1\", \"P9-3.2\")\n"
             "    >>> SQN_COVERS (\"P9-3.3\")\n"
             "    SQN_COVERS_END ()\n";
        std::ofstream g (dir / "py" / "other.py");
        g << "def run():\n    SQN_COVERS (\"P9-3.4\")\n";
        f.close();
        g.close();
        const auto py = scanSources ({ (dir / "py").string() });
        CHECK (py.size() == 1 && py[0].test == "sqn_live_tests" && py[0].file == "live_x.py" && py[0].line == 3 && py[0].rows.size() == 2);
        std::ofstream r (dir / "py" / "sqn_live_tests.jsonl");
        r << "{\"test\":\"sqn_live_tests\",\"rows\":[\"P9-3.1\",\"P9-3.2\"],\"file\":\"live_x.py\",\"line\":3,\"checks\":0,\"failures\":0}\n";
        r.close();
        const auto pyResults = readResults ((dir / "py").string());
        CHECK (judge ("P9-3.1", py, pyResults, defaultVariants()).verdict == Verdict::NotRun);  // a scope that ran no check is "nicht gelaufen"
        CHECK (judge ("P9-3.1", py, {}, defaultVariants()).verdict == Verdict::NotRun);         // no result file at all (Live skipped)
    }

    // the picture gallery (tools/gallery/gallery.cpp): both languages must have run; a group with a picture that has no accepted reference
    // yet writes no check ("first judgement pending" = not run), a changed picture is a failure
    {
        fs::create_directories (dir / "gal");
        std::ofstream f (dir / "gal" / "gallery.cpp");
        f << "#define SQN_ROWCOVER_NAME \"sqn_gallery\"\nvoid t() {\n    SQN_COVERS (\"P9-4.1\");\n}\n";
        f.close();
        const auto gal = scanSources ({ (dir / "gal").string() });
        CHECK (gal.size() == 1 && gal[0].test == "sqn_gallery");
        auto line = [] (const char* lang, int checks, int failures)
        {
            return std::string ("{\"test\":\"sqn_gallery_") + lang + "\",\"rows\":[\"P9-4.1\"],\"file\":\"gallery.cpp\",\"line\":3,\"checks\":" + std::to_string (checks) + ",\"failures\":" + std::to_string (failures) + "}\n";
        };
        auto verdictFor = [&] (const std::string& de, const std::string& en)
        {
            fs::create_directories (dir / "galrows");
            std::ofstream (dir / "galrows" / "sqn_gallery_de.jsonl") << de;
            std::ofstream (dir / "galrows" / "sqn_gallery_en.jsonl") << en;
            return judge ("P9-4.1", gal, readResults ((dir / "galrows").string()), defaultVariants()).verdict;
        };
        CHECK (verdictFor (line ("de", 3, 0), line ("en", 1, 0)) == Verdict::Ok);
        CHECK (verdictFor (line ("de", 3, 0), line ("en", 0, 0)) == Verdict::NotRun);  // a picture of the English run has no accepted reference yet
        CHECK (verdictFor (line ("de", 0, 0), line ("en", 1, 0)) == Verdict::NotRun);
        CHECK (verdictFor (line ("de", 3, 1), line ("en", 1, 0)) == Verdict::Nok);     // a picture deviates from its reference
        CHECK (verdictFor (line ("de", 3, 0), "") == Verdict::NotRun);                 // the English run did not happen
    }

    // results: 1.1/1.2 pass, 1.3 passes, 1.4 fails, 1.6 passes, 2.1a passes, 2.1b did not run; ui only in "de"
    {
        std::ofstream f (dir / "rows" / "x_tests.jsonl");
        f << "{\"test\":\"x_tests\",\"rows\":[\"P9-1.1\",\"P9-1.2\"],\"file\":\"x_tests.cpp\",\"line\":3,\"checks\":5,\"failures\":0}\n"
             "{\"test\":\"x_tests\",\"rows\":[\"P9-1.3\"],\"file\":\"x_tests.cpp\",\"line\":4,\"checks\":2,\"failures\":0}\n"
             "{\"test\":\"x_tests\",\"rows\":[\"P9-1.4\"],\"file\":\"x_tests.cpp\",\"line\":5,\"checks\":4,\"failures\":1}\n"
             "{\"test\":\"x_tests\",\"rows\":[\"P9-1.6\"],\"file\":\"x_tests.cpp\",\"line\":7,\"checks\":4,\"failures\":0}\n"
             "{\"test\":\"x_tests\",\"rows\":[\"P9-2.1a\"],\"file\":\"x_tests.cpp\",\"line\":8,\"checks\":1,\"failures\":0}\n";
        std::ofstream g (dir / "rows" / "sqn_ui_tests_de.jsonl");
        g << "{\"test\":\"sqn_ui_tests_de\",\"rows\":[\"P9-1.7\"],\"file\":\"ui_tests.cpp\",\"line\":3,\"checks\":9,\"failures\":0}\n";
    }
    const auto results = readResults ((dir / "rows").string());
    CHECK (results.size() == 6);

    CHECK (judge ("P9-1.1", occ, results, defaultVariants()).verdict == Verdict::Ok);
    CHECK (judge ("P9-1.4", occ, results, defaultVariants()).verdict == Verdict::Nok);
    CHECK (judge ("P9-1.4", occ, results, defaultVariants()).detail == "x_tests.cpp:5");
    CHECK (judge ("P9-2.1b", occ, results, defaultVariants()).verdict == Verdict::NotRun);
    CHECK (judge ("P9-1.5", occ, results, defaultVariants()).verdict == Verdict::Unmapped);  // the commented marker does not count
    CHECK (judge ("P9-1.7", occ, results, defaultVariants()).verdict == Verdict::NotRun);    // the "en" variant did not run
    CHECK (judge ("P9-1.7", occ, results, {}).verdict == Verdict::NotRun);                   // no variants: "sqn_ui_tests" itself has no file

    const auto proto = (dir / "TESTPROTOKOLL-phase9.md").string();
    CHECK (prefixFromPath (proto) == "P9");
    std::string err;
    writeFileAtomic (proto, kDoc, &err);
    const std::string before = slurp (proto);

    const auto dry = fillProtocol (proto, occ, results, defaultVariants(), "2026-12-21", true);
    CHECK (dry.error.empty() && ! dry.written);
    CHECK (slurp (proto) == before);

    const auto s = fillProtocol (proto, occ, results, defaultVariants(), "2026-12-21", false);
    CHECK (s.error.empty() && s.written);
    CHECK (s.total == 9);
    CHECK (s.autoOk == 3);       // 1.1, 1.3 (replaced), 2.1a
    CHECK (s.autoNok == 1);      // 1.4
    CHECK (s.notRun == 2);       // 1.7 and 2.1b
    CHECK (s.maxxDecided == 2);  // 1.2 ok and 1.6 nok: not touched
    CHECK (s.failures.size() == 1);
    CHECK (s.forMaxx.size() == 1 && s.forMaxx[0] == "P9-1.5");

    const auto rows = parse (slurp (proto));
    CHECK (rows.size() == 9);
    CHECK (rows[0].result == "auto ok (2026-12-21, x_tests)");
    CHECK (rows[1].result == "ok" && rows[1].note == "meins");  // the person's value stays
    CHECK (rows[2].result == "auto ok (2026-12-21, x_tests)");  // an older auto value is replaced
    CHECK (rows[3].result == "auto nok (2026-12-21, x_tests, x_tests.cpp:5)");
    CHECK (rows[4].result.empty());
    CHECK (rows[5].result == "nok" && rows[5].note == "kaputt");
    CHECK (rows[6].result == "auto: nicht gelaufen (sqn_ui_tests)");
    CHECK (rows[7].result == "auto ok (2026-12-21, x_tests)");
    CHECK (rows[8].result == "auto: nicht gelaufen (x_tests)");
    CHECK (rows[0].note.empty());

    // a second run with the same results changes nothing
    const std::string once = slurp (proto);
    const auto again = fillProtocol (proto, occ, results, defaultVariants(), "2026-12-21", false);
    CHECK (again.unchanged == 6 && ! again.written);
    CHECK (slurp (proto) == once);

    // a person's nok next to an automatic ok is reported, not overwritten
    CHECK (s.disagreements.size() == 1);  // 1.6: the person says nok, the automatic test says ok
    const auto ids = rowIds (rows, "P9");
    CHECK (ids[7] == "P9-2.1a" && ids[8] == "P9-2.1b" && ids[0] == "P9-1.1");
    CHECK (unknownRowIds (occ, ids).empty());
    CHECK (unknownRowIds (occ, { "P9-1.1" }).size() > 1);

    fs::remove_all (dir);
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
