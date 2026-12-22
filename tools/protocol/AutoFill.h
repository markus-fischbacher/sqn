// SPDX-License-Identifier: AGPL-3.0-only
// Writes the results of the automatic tests into the test protocol (docs/TESTPROTOKOLL-phase*.md). Plain C++ (no JUCE), on top of
// ProtocolFile, so the parsing rules are the same as in the dev test window.
//
// Rules (decision 2 of docs/PLAN-testautomatik.md):
//  - only the cell "Ergebnis" of a row that is empty or already holds an "auto ..." value is written; a value of a person
//    (ok, nok, anything else) is never touched, and neither is the "Notiz" cell;
//  - "auto ok (DATE, test)" only if ALL scopes mapped to the row (SQN_COVERS in the test sources, see row_cover.h) ran in this run
//    and passed; one failed scope = "auto nok (DATE, test, file:line)"; a scope that did not run (test skipped, aborted, no
//    result file) = "auto: nicht gelaufen (test)", never ok.
#pragma once
#include "ProtocolFile.h"
#include <map>
#include <string>
#include <vector>

namespace sqn::protocol
{
// One SQN_COVERS marker found in a test source.
struct Occurrence
{
    std::string test;         // SQN_ROWCOVER_NAME of the file
    std::string file;         // base name
    int line = 0;
    std::vector<std::string> rows;
};

// One scope as a test wrote it (one line of rows/<test>.jsonl).
struct ScopeResult
{
    std::string test;         // with the language suffix, e.g. "sqn_ui_tests_de"
    std::string file;
    int line = 0;
    long long checks = 0, failures = 0;
    std::vector<std::string> rows;
};

enum class Verdict { Unmapped, Ok, Nok, NotRun };

struct RowVerdict
{
    Verdict verdict = Verdict::Unmapped;
    std::string tests;   // "effects_tests" or "sqn_ui_tests+sqn_host_tests"
    std::string detail;  // Nok: "file:line" of the first failed scope; NotRun: which test/scope did not run
};

// Row IDs of a parsed protocol, parallel to the rows: "P2-4.6"; a Nr that occurs twice gets a, b, ... ("P2-10.10a").
// prefix: "P1", "P2" (from the file name: TESTPROTOKOLL-phase2.md -> "P2").
std::vector<std::string> rowIds (const std::vector<Row>& rows, const std::string& prefix);
std::string prefixFromPath (const std::string& path);

// Scans *.cpp and *.py (the Live checks, tools/live-test/rowcover.py) below the roots for SQN_ROWCOVER_NAME and SQN_COVERS ("id", ...) lines.
// In a .py file the name is a comment: # define SQN_ROWCOVER_NAME "sqn_live_tests".
std::vector<Occurrence> scanSources (const std::vector<std::string>& roots);
// Reads every *.jsonl in the folder (a missing folder = no results).
std::vector<ScopeResult> readResults (const std::string& dir);

// Test executables that run in several variants; every variant must have run (name -> suffixes). Default: sqn_ui_tests -> de, en.
using Variants = std::map<std::string, std::vector<std::string>>;
Variants defaultVariants();

RowVerdict judge (const std::string& rowId, const std::vector<Occurrence>& occurrences, const std::vector<ScopeResult>& results,
                  const Variants& variants);

struct Summary
{
    int autoOk = 0, autoNok = 0, notRun = 0;  // cells written (or that would be)
    int maxxDecided = 0;                      // mapped row with a value of a person: untouched
    int unmapped = 0;                         // no automatic test: left for the person (cell empty or auto from before)
    int unchanged = 0;                        // the cell already had exactly this value
    int total = 0;                            // editable rows
    // Informational: a person's value that disagrees with the automatic result (ok vs auto nok, nok vs auto ok).
    std::vector<std::string> disagreements;   // "P2-3.4: Maxx nok, auto ok (...)"
    std::vector<std::string> failures;        // "P2-4.6: file:line"
    std::vector<std::string> forMaxx;         // IDs of the rows that stay with the person (unmapped and empty)
    std::vector<std::string> warnings;
    std::string error;
    bool written = false;
};

// Fills one protocol. date = "YYYY-MM-DD". dryRun: compute and report, write nothing.
Summary fillProtocol (const std::string& path, const std::vector<Occurrence>& occurrences, const std::vector<ScopeResult>& results,
                      const Variants& variants, const std::string& date, bool dryRun);

// Rows of the sources whose ID does not exist in any of the protocols (a typo would silently cover nothing).
std::vector<std::string> unknownRowIds (const std::vector<Occurrence>& occurrences, const std::vector<std::string>& knownIds);
}  // namespace sqn::protocol
