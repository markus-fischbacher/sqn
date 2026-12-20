#!/usr/bin/env python3
"""Generates the UI string table from src/plugin/texts.json.

  src/plugin/Texts.h   enum class ui::Text (one id per text) and the table with both languages

texts.json: { "area.name": { "de": "...", "en": "..." } }. Whole sentences, placeholders as {name}; both languages must use
the same placeholders. The id in code is the key with dots turned into underscores: "slot.up" -> ui::Text::slot_up.

Usage:  gen_texts.py           write Texts.h
        gen_texts.py --check   fail if Texts.h is stale, a text lacks a language, placeholders differ between the
                               languages, a Text:: id in the code does not exist or a table entry is never used (ctest and CI)

Only the Python standard library is needed.
"""
import glob
import json
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
SRC = os.path.join(ROOT, "src", "plugin", "texts.json")
OUT = os.path.join(ROOT, "src", "plugin", "Texts.h")
KEY = re.compile(r"^[a-z0-9_]+(\.[a-z0-9_]+)+$")


def fail(msg):
    sys.exit("gen_texts: " + msg)


def cxx(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def load():
    with open(SRC, encoding="utf-8") as f:
        data = json.load(f)
    problems = []
    seen = {}
    for key, t in data.items():
        if not KEY.match(key):
            problems.append("bad key '%s' (lower case, digits, underscores, at least one dot)" % key)
            continue
        ident = key.replace(".", "_")
        if ident in seen:
            problems.append("keys '%s' and '%s' give the same C++ name" % (key, seen[ident]))
        seen[ident] = key
        if set(t.keys()) != {"de", "en"}:
            problems.append("'%s' needs exactly the languages de and en" % key)
            continue
        for lang in ("de", "en"):
            if not isinstance(t[lang], str) or not t[lang].strip():
                problems.append("'%s' has no %s text" % (key, lang))
        if set(re.findall(r"\{(\w+)\}", t["de"])) != set(re.findall(r"\{(\w+)\}", t["en"])):
            problems.append("'%s': the placeholders of de and en differ" % key)
    return data, problems


def render(data):
    keys = sorted(data)
    out = ["// GENERATED from src/plugin/texts.json by tools/gen_texts.py. Do not edit by hand.\n",
           "// One id per UI text; both languages live in the table. Placeholders are {name}, filled by ui::tr (Text, { { \"name\", value } }).\n",
           "#pragma once\n\nnamespace ui\n{\nenum class Text : int\n{\n"]
    out += ["    %s,\n" % k.replace(".", "_") for k in keys]
    out.append("};\n\nstruct TextEntry\n{\n    const char* key;\n    const char* de;\n    const char* en;\n};\n\n")
    out.append("inline constexpr TextEntry kTexts[] = {\n")
    out += ["    { %s, %s, %s },\n" % (cxx(k), cxx(data[k]["de"]), cxx(data[k]["en"])) for k in keys]
    out.append("};\ninline constexpr int kTextCount = static_cast<int> (sizeof (kTexts) / sizeof (kTexts[0]));\n}  // namespace ui\n")
    return "".join(out)


def used_ids():
    ids = {}
    for path in glob.glob(os.path.join(ROOT, "src", "plugin", "*.cpp")) + glob.glob(os.path.join(ROOT, "src", "plugin", "*.h")):
        name = os.path.basename(path)
        if name == "Texts.h":
            continue
        with open(path, encoding="utf-8") as f:
            for m in re.finditer(r"\bText::(\w+)", f.read()):
                ids.setdefault(m.group(1), set()).add(name)
    return ids


def main():
    check = "--check" in sys.argv[1:]
    data, problems = load()
    if problems:
        fail("\n  ".join(problems))
    text = render(data)
    if check:
        have = {k.replace(".", "_") for k in data}
        ids = used_ids()
        missing = sorted(set(ids) - have)
        unused = sorted(have - set(ids))
        if missing:
            fail("Text ids used in the code but missing in texts.json: " + ", ".join(missing))
        if unused:
            fail("texts.json entries never used in the code: " + ", ".join(unused))
        old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if old != text:
            fail("src/plugin/Texts.h is stale: run tools/gen_texts.py")
        print("gen_texts: ok (%d texts)" % len(data))
        return
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    print("gen_texts: wrote %s (%d texts)" % (OUT, len(data)))


main()
