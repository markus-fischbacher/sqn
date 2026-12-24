#!/usr/bin/env python3
"""Generates everything that comes from the error catalogue core/errors/errors.json.

  core/include/sqn/error_catalog.h        enum + table the core and the tests use
  docs/help/de/errors/SQN-Pxxx.md, index.md   help pages (German, authoritative)
  docs/help/en/errors/SQN-Pxxx.md, index.md   help pages (English)

Usage:  gen_errors.py           write the files
        gen_errors.py --check   fail if a generated file is missing, stale or stray (used by ctest and CI)

Only the Python standard library is needed (Python 3.8 or newer).
"""
import json
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
# Parser/checker IDs (SQN-P) and command-layer IDs (SQN-C). Each file has its own prefix and numbering; the ErrorId
# enum value is id_offset + id, so the series never collide.
SRCS = [os.path.join(ROOT, "core", "errors", n) for n in ("errors.json", "errors_commands.json", "errors_files.json", "errors_themes.json", "errors_blocks.json", "errors_presets.json")]
HEADER = os.path.join(ROOT, "core", "include", "sqn", "error_catalog.h")
HELP = os.path.join(ROOT, "docs", "help")
MCP_HELP = os.path.join(ROOT, "core", "src", "mcp", "error_help.inc")
LANGS = ("de", "en")
SRCS.append(os.path.join(ROOT, "core", "errors", "errors_dice.json"))  # SQN-D
SRCS.append(os.path.join(ROOT, "core", "errors", "errors_mcp.json"))  # SQN-M
GEN_NOTE = "GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand."


def fail(msg):
    sys.exit("gen_errors: " + msg)


def placeholders(text):
    return set(re.findall(r"\{(\w+)\}", text))


def load():
    out = []
    for src in SRCS:
        with open(src, encoding="utf-8") as f:
            out += load_one(json.load(f))
    names = [e["name"] for e in out]
    if len(set(names)) != len(names):
        fail("duplicate name across catalogue files")
    return out


def load_one(cat):
    prefix, errs = cat["prefix"], cat["errors"]
    offset = cat.get("id_offset", 0)
    ids = [e["id"] for e in errs]
    if len(set(ids)) != len(ids):
        fail("duplicate id")
    retired = cat["retired"]
    if set(ids) & set(retired):
        fail("an id is both active and retired (ids are never reused)")
    # No gaps and no reuse: every number below next_free is either active or retired.
    if sorted(ids + retired) != list(range(1, cat["next_free"])):
        fail("ids + retired must be exactly 1..next_free-1 (deleted an entry without retiring its id, or next_free is stale)")
    names = [e["name"] for e in errs]
    if len(set(names)) != len(names):
        fail("duplicate name")
    for e in errs:
        e["_prefix"], e["_offset"] = prefix, offset
        tag = "%s%03d" % (prefix, e["id"])
        if not re.fullmatch(r"[a-z][a-z0-9_]*", e["name"]):
            fail(tag + ": name must be snake_case")
        for key in ("title", "message", "was", "wo", "tun"):
            for lang in LANGS:
                if not e[key].get(lang, "").strip():
                    fail("%s: %s.%s missing" % (tag, key, lang))
        for lang in LANGS:
            if not placeholders(e["message"][lang]) <= set(e["params"]):
                fail("%s: message.%s uses a placeholder that is not in params" % (tag, lang))
        if "Takt" in json.dumps(e["title"]) + json.dumps(e["message"]) + json.dumps(e["was"]) + json.dumps(e["wo"]) + json.dumps(e["tun"]):
            fail(tag + ': never say "Takt" (terminology table: "Rechenrate")')
        ex = e["example"]
        if len(ex["args"]) != len(e["params"]):
            fail(tag + ": example.args must have one entry per param")
        if any("|" in a for a in ex["args"]):
            fail(tag + ": '|' is not allowed in example args")
        if e.get("defensive"):
            if "formula" in ex or "gen" in ex:
                fail(tag + ": a defensive entry has no runnable example")
            for lang in LANGS:
                if not ex["text"].get(lang):
                    fail(tag + ": defensive example.text missing")
        else:
            if ("formula" in ex) == ("gen" in ex):
                fail(tag + ": example needs exactly one of formula or gen")
            if "gen" in ex:
                for lang in LANGS:
                    if not ex["text"].get(lang):
                        fail(tag + ": example.text missing")
    return errs


def tagof(e):
    return "%s%03d" % (e["_prefix"], e["id"])


def camel(name):
    return "".join(p.capitalize() for p in name.split("_"))


def cstr(s):
    return json.dumps(s, ensure_ascii=False)  # JSON string escapes are valid C++ for our text; UTF-8 passes through


def render_example_msg(e, lang):
    msg = e["message"][lang]
    for p, a in zip(e["params"], e["example"]["args"]):
        msg = msg.replace("{%s}" % p, a)
    return msg


def make_header(errs):
    out = ["#pragma once", "// " + GEN_NOTE, "#include <cstdint>", "", "namespace sqn {", ""]
    out.append("enum class ErrorId : uint16_t {")
    for e in errs:
        out.append("    %s = %d,  // %s" % (camel(e["name"]), e["_offset"] + e["id"], tagof(e)))
    out += ["};", ""]
    out += [
        "struct ErrorInfo {",
        "    ErrorId id;",
        "    const char* code;       // stable ID, e.g. \"SQN-P014\"",
        "    const char* name;",
        "    const char* params;     // placeholder names in the order of Diagnostic::args, separated by '|'",
        "    const char* titleDe;",
        "    const char* titleEn;",
        "    const char* messageDe;  // template with {param} placeholders",
        "    const char* messageEn;",
        "    const char* exampleFormula;  // nullptr when the example is built by the test (exampleGen) or defensive",
        "    const char* exampleGen;      // key of a test-built example, or nullptr",
        "    int exampleSlot;             // 1-based slot the example formula is compiled in (0 = any)",
        "    const char* exampleRole;     // role of that slot, or nullptr",
        "    const char* exampleArgs;     // expected Diagnostic::args, separated by '|'",
        "    bool defensive;              // safety net that cannot trigger with the current limits",
        "};",
        "",
        "inline constexpr ErrorInfo kErrorCatalog[] = {",
    ]
    for e in errs:
        ex = e["example"]
        out.append("    {ErrorId::%s, \"%s\", \"%s\", %s," % (camel(e["name"]), tagof(e), e["name"], cstr("|".join(e["params"]))))
        out.append("     %s, %s," % (cstr(e["title"]["de"]), cstr(e["title"]["en"])))
        out.append("     %s," % cstr(e["message"]["de"]))
        out.append("     %s," % cstr(e["message"]["en"]))
        out.append("     %s, %s, %d, %s, %s, %s}," % (
            cstr(ex["formula"]) if "formula" in ex else "nullptr",
            cstr(ex["gen"]) if "gen" in ex else "nullptr",
            ex.get("slot", 0),
            cstr(ex["role"]) if "role" in ex else "nullptr",
            cstr("|".join(ex["args"])),
            "true" if e.get("defensive") else "false"))
    out += ["};", "", "inline constexpr int kErrorCatalogSize = static_cast<int>(sizeof(kErrorCatalog) / sizeof(kErrorCatalog[0]));", "", "}  // namespace sqn", ""]
    return "\n".join(out)


LABELS = {
    "de": {"msg": "Meldung", "was": "Was ist passiert", "wo": "Wo", "tun": "Was tun", "ex": "Beispiel", "back": "Alle Fehler", "inf": "Fehler-ID", "ti": "Titel",
           "idx_title": "Fehlerkatalog: Parser, Prüfer, Befehle, Dateien, Themes, Bausteine, Würfel und Presets", "idx_intro": "Jede Meldung von Parser, Prüfer, Befehlsschicht, Patch-Datei, Theme-Lader, Baustein-Lader, Würfel und Preset-Verwaltung hat eine feste ID. Die ID ändert sich nie und wird nie wiederverwendet. Die Meldung zeigt dir, was passiert ist, wo und was du tun kannst.",
           "defensive": "Dieser Fehler ist eine interne Sicherung."},
    "en": {"msg": "Message", "was": "What happened", "wo": "Where", "tun": "What to do", "ex": "Example", "back": "All errors", "inf": "Error ID", "ti": "Title",
           "idx_title": "Error catalogue: parser, checker, commands, files, themes, blocks, dice and presets", "idx_intro": "Every message from the parser, checker, command layer and patch file, theme loader, block loader, dice and preset management has a fixed ID. The ID never changes and is never reused. The message tells you what happened, where, and what you can do.",
           "defensive": "This error is an internal safety net."},
}


def make_page(e, lang):
    L = LABELS[lang]
    tag = tagof(e)
    ex = e["example"]
    out = ["<!-- " + GEN_NOTE + " -->", "# %s: %s" % (tag, e["title"][lang]), ""]
    shown = e["message"][lang] if e.get("defensive") else render_example_msg(e, lang)
    out += ["**%s:** %s" % (L["msg"], shown), "", "## " + L["was"], "", e["was"][lang], "", "## " + L["wo"], "", e["wo"][lang], "", "## " + L["tun"], "", e["tun"][lang], "", "## " + L["ex"], ""]
    if "formula" in ex:
        out += ["```", ex["formula"] if ex["formula"] else "(" + ("leer" if lang == "de" else "empty") + ")", "```"]
    else:
        out += [ex["text"][lang]]
    out += ["", "[%s](index.md)" % L["back"], ""]
    return "\n".join(out)


def make_index(errs, lang):
    L = LABELS[lang]
    out = ["<!-- " + GEN_NOTE + " -->", "# " + L["idx_title"], "", L["idx_intro"], "", "| %s | %s |" % (L["inf"], L["ti"]), "|---|---|"]
    for e in errs:
        tag = tagof(e)
        out.append("| [%s](%s.md) | %s |" % (tag, tag, e["title"][lang]))
    out.append("")
    return "\n".join(out)


def make_mcp_help(errs):
    """What an ID means and what to do, in English, for the MCP resource sqn://errors/{id}."""
    out = ["// " + GEN_NOTE]
    for e in errs:
        out.append("{%s, %s, %s, %s}," % (cstr(tagof(e)), cstr(e["title"]["en"]), cstr(e["was"]["en"]), cstr(e["tun"]["en"])))
    out.append("")
    return "\n".join(out)


def build():
    errs = load()
    files = {HEADER: make_header(errs), MCP_HELP: make_mcp_help(errs)}
    for lang in LANGS:
        d = os.path.join(HELP, lang, "errors")
        files[os.path.join(d, "index.md")] = make_index(errs, lang)
        for e in errs:
            files[os.path.join(d, tagof(e) + ".md")] = make_page(e, lang)
    return files


def main():
    files = build()
    if "--check" in sys.argv:
        bad = []
        for path, text in files.items():
            try:
                with open(path, encoding="utf-8", newline="") as f:
                    if f.read() != text:
                        bad.append("stale: " + os.path.relpath(path, ROOT))
            except FileNotFoundError:
                bad.append("missing: " + os.path.relpath(path, ROOT))
        for lang in LANGS:
            d = os.path.join(HELP, lang, "errors")
            if os.path.isdir(d):
                for n in os.listdir(d):
                    if os.path.join(d, n) not in files:
                        bad.append("stray: " + os.path.relpath(os.path.join(d, n), ROOT))
        if bad:
            fail("generated files are not up to date, run core/tools/gen_errors.py:\n  " + "\n  ".join(sorted(bad)))
        print("error catalogue up to date (%d entries)" % len(files))
        return
    for lang in LANGS:  # drop pages of removed entries (their IDs are then in 'retired')
        d = os.path.join(HELP, lang, "errors")
        if os.path.isdir(d):
            for n in os.listdir(d):
                if os.path.join(d, n) not in files:
                    os.remove(os.path.join(d, n))
    for path, text in files.items():
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(text)
    print("wrote %d files" % len(files))


if __name__ == "__main__":
    main()
