// SPDX-License-Identifier: AGPL-3.0-only
// Reads and writes the test protocol (docs/TESTPROTOKOLL-phase*.md): the Markdown tables with the columns
// "Nr | Schritt | Erwartet | Ergebnis | Notiz". Plain C++ (no JUCE), used by the dev-tools test window and by its tests.
//
// Rules: every byte of the file outside the two cells Ergebnis and Notiz of a changed row stays as it is (also column
// widths, line endings, text around the tables). Writing is atomic (temp file in the same folder, then rename). If the file
// changed on disk since it was loaded, the edits are merged into the new content; a row that somebody else changed in the
// meantime is not overwritten but reported as a conflict.
#pragma once
#include <string>
#include <vector>

namespace sqn::protocol
{
struct Row
{
    std::string section;  // the last Markdown heading above the table, without the leading #
    std::string nr, step, expected, result, note;  // trimmed cell contents (a "\|" in a cell reads as "|")
    bool editable = false;  // the row has the Ergebnis and Notiz cells
    int line = 0;           // 0-based line in the file
};

// One change of a row. base* is what the person saw when loading; it is how a change by somebody else is detected.
struct Edit
{
    std::string nr, step;  // identifies the row (Nr plus Schritt; the first matching row in file order)
    std::string baseResult, baseNote;
    std::string result, note;
};

struct SaveReport
{
    bool written = false;           // a file was written (false if nothing changed)
    bool mergedWithDisk = false;    // the file had changed on disk, the edits were merged into the new content
    std::vector<std::string> conflicts;  // "Nr" of rows that were changed on disk and differ from the base: not written
    std::vector<std::string> missing;    // "Nr" of rows that no longer exist on disk
    std::string error;              // empty if all went well
};

// Parses all test tables of a text (tables whose header has the columns Ergebnis and Notiz).
std::vector<Row> parse (const std::string& text);

// Applies edits to the text and returns the new text. Rows that cannot be found or are not editable are listed in `missing`.
// An unchanged cell is left byte for byte. A "|" in the note is written as "\|", a line break as a space.
std::string applyEdits (const std::string& text, const std::vector<Edit>& edits, std::vector<std::string>* missing = nullptr);

bool readFile (const std::string& path, std::string& out);
bool writeFileAtomic (const std::string& path, const std::string& content, std::string* error = nullptr);

// `loadedText` is the content the edits were made on. Merges, writes atomically and reports.
SaveReport save (const std::string& path, const std::string& loadedText, const std::vector<Edit>& edits);
}  // namespace sqn::protocol
