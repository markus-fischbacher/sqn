#!/usr/bin/env python3
"""CI check for docs/SPEC-oberflaeche-v1.0.md section 1: no component has colours or fonts of its own.

Scans the UI sources in src/plugin (not the tests) for colour literals, named JUCE colours and font construction. Colours come
from ui::col::*() (Ui.h), fonts from ui::uiFont()/ui::mono()/ui::labelFont() (Ui.cpp). A line that has a real reason gets the
comment `// theme-exempt: <reason>`.

Usage: check_no_hardcoded_colours.py [repo root]
"""
import os
import re
import sys

root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
ui_dir = os.path.join(root, "src", "plugin")
SKIP = {"ui_tests.cpp", "host_test.cpp"}  # tests may name colours; the fonts file builds the fonts
FONT_OK = {"Ui.cpp"}
COLOUR = [
    (re.compile(r"\bColours::\w+"), "named JUCE colour"),
    (re.compile(r"\bColour\s*[({]\s*0x", re.I), "colour literal"),
    (re.compile(r"\b0x[0-9a-f]{2}[0-9a-f]{6}\b", re.I), "ARGB literal"),
    (re.compile(r"\bColour::from(RGB|RGBA|HSV|Float|ARGB)\b"), "colour built from numbers"),
    (re.compile(r"\bColour\s+\w+\s*[({]\s*\d"), "colour built from numbers"),
]
FONT = [
    (re.compile(r"\bFontOptions\b"), "font built outside Ui.cpp"),
    (re.compile(r"\bgetDefault(Monospaced|Sans|Serif)\w*FontName\b"), "system font name"),
    (re.compile(r"\bjuce::Font\s*\("), "font built outside Ui.cpp"),
]
bad = []
for name in sorted(os.listdir(ui_dir)):
    if not name.endswith((".cpp", ".h")) or name in SKIP:
        continue
    with open(os.path.join(ui_dir, name), encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            code = line.split("//")[0] if "theme-exempt" not in line else ""
            if not code:
                continue
            rules = COLOUR + ([] if name in FONT_OK else FONT)
            for rx, what in rules:
                if rx.search(code):
                    bad.append("%s:%d: %s: %s" % (name, n, what, line.strip()))
if bad:
    print("Hard-coded colours or fonts in the UI (use the theme, see Ui.h):")
    print("\n".join(bad))
    sys.exit(1)
print("no hard-coded colours or fonts in src/plugin")
