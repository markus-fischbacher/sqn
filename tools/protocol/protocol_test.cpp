// SPDX-License-Identifier: AGPL-3.0-only
// Round-trip tests of the test protocol reader/writer (plain C++, no JUCE).
#include <cstdio>
#include <filesystem>
#include <string>

#include "ProtocolFile.h"

using namespace sqn::protocol;

static int checks = 0, failures = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf ("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static const char* kDoc =
    "# Protokoll\n\nText vor der Tabelle mit | Pipe.\n\n"
    "## Kurz vorweg\n\n| Alte Nr. | Prüfung |\n| --- | --- |\n| 1.1 | automatisch |\n\n"
    "## 1. Themes\n\n"
    "| Nr  | Schritt                         | Erwartet           | Ergebnis | Notiz     |\n"
    "| --- | ------------------------------- | ------------------ | -------- | --------- |\n"
    "| 1.1 | Größe ändern, `a \\| b` prüfen   | Überlappung weg    |          |           |\n"
    "| 1.2 | Zweiter Schritt                 | wie erwartet       | ok       | war gut   |\n"
    "| 1.3 | Sehr langer Schritt mit vielen Wörtern, deutlich breiter als die Spalte | Erwartet | | |\n"
    "\n### Zweiter Teil\n\n"
    "|Nr|Schritt|Erwartet|Ergebnis|Notiz|\n|-|-|-|-|-|\n|2.1|ohne Padding|x||\n\n"
    "Schluss mit Umlauten äöü.\n\n"
    "| Nr.   | Schritt | Erwartet | Ergebnis | Notiz |\n| ----- | ------- | -------- | -------- | ----- |\n| 10.1  | Punkt   | x        |          |       |\n";

static std::string tmpFile (const char* name, const std::string& content)
{
    const auto p = std::filesystem::temp_directory_path() / name;
    std::string err;
    writeFileAtomic (p.string(), content, &err);
    return p.string();
}

int main()
{
    const std::string doc = kDoc;
    const auto rows = parse (doc);
    CHECK (rows.size() == 5);  // 4 plus the table whose header says "Nr."
    CHECK (rows[4].nr == "10.1" && rows[4].editable);  // the "Alte Nr." table is no test table
    CHECK (rows[0].nr == "1.1" && rows[0].section == "1. Themes");
    CHECK (rows[0].step == "Größe ändern, `a | b` prüfen");
    CHECK (rows[1].result == "ok" && rows[1].note == "war gut");
    CHECK (rows[3].nr == "2.1" && rows[3].section == "Zweiter Teil");
    CHECK (rows[3].editable == false);  // 4 cells only? header has 5 columns, row 4 cells -> Notiz missing

    // no change: byte-identical
    std::vector<Edit> same;
    for (auto& r : rows)
        same.push_back ({ r.nr, r.step, r.result, r.note, r.result, r.note });
    CHECK (applyEdits (doc, same) == doc);

    // change two cells of row 1.1
    Edit e { rows[0].nr, rows[0].step, "", "", "ok", "Größe: schön | gut\nzweite Zeile" };
    const auto out = applyEdits (doc, { e });
    CHECK (out != doc);
    const auto rows2 = parse (out);
    CHECK (rows2.size() == 5 && rows2[0].result == "ok" && rows2[0].note == "Größe: schön \\| gut zweite Zeile" == false);
    CHECK (rows2[0].note == "Größe: schön | gut zweite Zeile");
    // everything else identical: compare line by line, only line of row 1.1 differs
    size_t diffLines = 0, a = 0, b = 0;
    while (a < doc.size() && b < out.size())
    {
        const auto ea = doc.find ('\n', a), eb = out.find ('\n', b);
        if (doc.substr (a, ea - a) != out.substr (b, eb - b))
            ++diffLines;
        a = ea + 1;
        b = eb + 1;
    }
    CHECK (diffLines == 1 && a == doc.size() && b == out.size());
    // the other cells of the changed row are untouched
    const auto lineStart = out.find ("| 1.1 | Größe ändern, `a \\| b` prüfen   | Überlappung weg    |");
    CHECK (lineStart != std::string::npos);

    // wide row: the cell grows, nothing else changes
    Edit w { rows[2].nr, rows[2].step, "", "", "nok", std::string (80, 'x') };
    const auto out2 = applyEdits (doc, { w });
    CHECK (parse (out2)[2].note == std::string (80, 'x') && parse (out2)[2].result == "nok");
    CHECK (parse (out2)[1].note == "war gut");

    // CRLF files keep their line breaks
    std::string crlf;
    for (char c : doc)
    {
        if (c == '\n')
            crlf += '\r';
        crlf += c;
    }
    const auto crlfOut = applyEdits (crlf, { e });
    CHECK (crlfOut.find ("\r\n") != std::string::npos && parse (crlfOut)[0].result == "ok");
    CHECK (applyEdits (crlf, same) == crlf);

    // save: unchanged disk
    const auto path = tmpFile ("sqn-protocol-test.md", doc);
    auto rep = save (path, doc, { e });
    CHECK (rep.written && !rep.mergedWithDisk && rep.conflicts.empty() && rep.error.empty());
    std::string disk;
    readFile (path, disk);
    CHECK (disk == out);
    CHECK (!std::filesystem::exists (path + ".tmp-sqn"));

    // concurrent change: Maxx edits row 1.2 on disk while the window has edits for 1.1 and 1.2
    writeFileAtomic (path, doc, nullptr);
    std::string changed = doc;
    changed.replace (changed.find ("war gut"), 7, "geaendert");
    changed = "Neue Zeile oben\n" + changed;
    writeFileAtomic (path, changed, nullptr);
    Edit e12 { rows[1].nr, rows[1].step, "ok", "war gut", "nok", "Fenster" };
    rep = save (path, doc, { e, e12 });
    CHECK (rep.mergedWithDisk && rep.written);
    CHECK (rep.conflicts.size() == 1 && rep.conflicts[0] == "1.2");
    readFile (path, disk);
    CHECK (disk.rfind ("Neue Zeile oben\n", 0) == 0);          // the other change survived
    CHECK (parse (disk)[1].note == "geaendert");                // the conflicting row was not overwritten
    CHECK (parse (disk)[0].result == "ok");                     // the non-conflicting edit was merged

    // a row that vanished
    writeFileAtomic (path, "# leer\n", nullptr);
    rep = save (path, doc, { e });
    CHECK (!rep.written && rep.missing.size() == 1);

    // unreadable file
    rep = save (path + ".gibtsnicht", doc, { e });
    CHECK (!rep.error.empty());

    std::filesystem::remove (path);
    std::printf ("protocol tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
