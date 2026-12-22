# SPDX-License-Identifier: AGPL-3.0-only
"""Row coverage for the hand-test protocol, the Python twin of tools/protocol/row_cover.h: a Live check says which protocol row(s) the
checks below a marker cover. tools/protocol/auto_fill reads the markers in the sources and these results and fills the "Ergebnis" column.

In a source file of this folder (the examples start with ">>> " so that the scanner does not take them for markers):
    >>> # define SQN_ROWCOVER_NAME "sqn_live_tests"      (a comment; the scanner reads it like the C++ define)
    >>> from rowcover import SQN_COVERS, SQN_COVERS_END, check
    >>> SQN_COVERS ("P2-7.9", "P2-11.7")     # every check() from here to the next marker belongs to these rows
    >>> check (cond, "what")
    >>> SQN_COVERS_END ()
Keep each marker on ONE line, at the start of the line, with plain string literals: the scanner (AutoFill.cpp, scanSources) matches the line
number the marker is on with the line this module writes. A scope with no check() counts as "not run" (a skipped Live step), never as ok.

Results go to $SQN_ROWS_DIR (default <repo>/build/product/rows, where cycle.sh's protocol step reads them), file <name>.jsonl, one JSON line
per scope: {"test","rows","file","line","checks","failures"}. A run starts a fresh file. Stdlib only.
"""
import json
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))


class Recorder(object):
    def __init__(self, name, rows_dir):
        self.name, self.dir = name, rows_dir
        self.rows, self.file, self.line = None, "", 0
        self.checks = self.failures = 0
        self.failed = []  # (file, line, what) of every failed check, for the report
        self.started = False

    def begin(self, rows, file, line):
        self.end()
        self.rows, self.file, self.line = list(rows), os.path.basename(file), line
        self.checks = self.failures = 0

    def check(self, ok, what=""):
        if self.rows is None:
            return bool(ok)
        self.checks += 1
        if not ok:
            self.failures += 1
            self.failed.append((self.file, self.line, what))
        return bool(ok)

    def abort(self):
        """The check stopped half way (an error, a skip): the scope counts as not run, whatever it had counted."""
        self.checks = self.failures = 0
        self.end()

    def end(self):
        if self.rows is None:
            return
        rows, self.rows = self.rows, None
        if not self.dir:
            return
        os.makedirs(self.dir, exist_ok=True)
        path = os.path.join(self.dir, self.name + ".jsonl")
        with open(path, "a" if self.started else "w", encoding="utf-8") as f:
            f.write(json.dumps({"test": self.name, "rows": rows, "file": self.file, "line": self.line,
                                "checks": self.checks, "failures": self.failures}, ensure_ascii=False, separators=(",", ":")) + "\n")
        self.started = True


_rec = Recorder("sqn_live_tests", None)


def start(name="sqn_live_tests", rows_dir=None):
    """Begins a run (a fresh result file at the first scope). rows_dir None: record nothing on disk (checks still count)."""
    global _rec
    _rec.end()
    _rec = Recorder(name, rows_dir)
    return _rec


def default_rows_dir():
    return os.environ.get("SQN_ROWS_DIR") or os.path.join(ROOT, "build", "product", "rows")


def SQN_COVERS(*rows):  # noqa: N802 (the name is the marker the scanner looks for)
    frame = sys._getframe(1)
    _rec.begin(rows, frame.f_code.co_filename, frame.f_lineno)


def SQN_COVERS_END():  # noqa: N802
    _rec.end()


def SQN_COVERS_ABORT():  # noqa: N802
    _rec.abort()


def check(ok, what=""):
    return _rec.check(ok, what)


def current():
    return _rec
