#!/usr/bin/env python3
"""Embeds the MCP tool texts core/reference/mcp_tools.json into core/src/mcp/tool_texts.inc.

Usage:  gen_mcp_tools.py           write the file
        gen_mcp_tools.py --check   fail if it is missing or stale (used by ctest and CI)

Checks that every tool has a title, description, schema and example, that every named error ID exists and that no schema
refers to anything outside itself. That every example passes its schema is checked by sqn_mcp_tools_tests.
"""
import glob
import json
import os
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SRC = os.path.join(ROOT, "core", "reference", "mcp_tools.json")
OUT = os.path.join(ROOT, "core", "src", "mcp", "tool_texts.inc")


def fail(msg):
    sys.exit("gen_mcp_tools: " + msg)


def error_ids():
    ids = set()
    for path in glob.glob(os.path.join(ROOT, "core", "errors", "*.json")):
        with open(path, encoding="utf-8") as f:
            cat = json.load(f)
        for e in cat["errors"]:
            ids.add("%s%03d" % (cat["prefix"].replace("SQN-", ""), e["id"]))
    return ids


def cstr(s):
    # Adjacent literals keep every piece below the compiler's limit for one string literal (MSVC C2026).
    pieces = [s[i:i + 2000] for i in range(0, len(s), 2000)] or [""]
    return " ".join(json.dumps(p, ensure_ascii=True) for p in pieces)


def build():
    with open(SRC, encoding="utf-8") as f:
        doc = json.load(f)
    known = error_ids()
    out = ["// GENERATED from core/reference/mcp_tools.json by core/tools/gen_mcp_tools.py. Do not edit by hand.",
           "inline constexpr const char* kInstructions = %s;" % cstr(doc["instructions"]),
           "inline constexpr const char* kBasicInstructions = %s;" % cstr(doc["basicInstructions"]),
           "inline constexpr ToolText kToolTexts[] = {"]
    names = set()
    for t in doc["tools"]:
        n = t["name"]
        if n in names:
            fail(n + ": twice")
        names.add(n)
        for key in ("title", "description", "inputSchema", "example"):
            if key not in t or t[key] in ("", None):
                fail("%s: %s missing" % (n, key))
        for i in t["errors"]:
            if i not in known:
                fail("%s: unknown error ID %s" % (n, i))
        schema = json.dumps(t["inputSchema"], separators=(",", ":"), ensure_ascii=True)
        if "$ref" in schema:
            fail(n + ": no $ref")
        # The description goes out as it is: a small local model reads all of them before its first answer. The error IDs
        # come with every refusal anyway, and Gemma copied the made-up instance_id of an example into a call.
        desc = t["description"]
        example = json.dumps(t["example"], separators=(",", ":"), ensure_ascii=True)
        # "basic": offered with "basic tools only"; basicDescription replaces a description that names a tool left out.
        out.append("    {%s, %s, %s,\n     %s,\n     %s,\n     %s,\n     %s, %s}," % (
            cstr(n), cstr(t["title"]), "true" if t["readOnly"] else "false", cstr(desc), cstr(schema), cstr(example),
            "true" if t.get("basic") else "false", cstr(t.get("basicDescription", ""))))
    out += ["};", ""]
    return "\n".join(out)


def main():
    text = build()
    if "--check" in sys.argv:
        try:
            with open(OUT, encoding="utf-8", newline="") as f:
                if f.read() == text:
                    return
        except FileNotFoundError:
            pass
        fail("tool_texts.inc is not up to date, run core/tools/gen_mcp_tools.py")
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


if __name__ == "__main__":
    main()
