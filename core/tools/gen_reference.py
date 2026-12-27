#!/usr/bin/env python3
"""Generates everything that comes from the function metadata core/reference/functions.json.

  core/include/sqn/reference_catalog.h          table the core, the UI (tooltips) and the tests use
  docs/help/de/reference/<name>.md, index.md    reference pages (German, authoritative)
  docs/help/en/reference/<name>.md, index.md    reference pages (English)
  docs/help/{de,en}/reference/roles.md          what the value of a slot formula means per role (from "role_outputs")

Usage:  gen_reference.py           write the files
        gen_reference.py --check   fail if a generated file is missing, stale or stray (used by ctest and CI)

Also checks the terminology table of docs/SPEC-formelsprache-v1.0.md: no "Takt" for compute rate (the word is only
allowed in the entry `bar`, the musical bar), no forbidden synonyms, and the key term of an entry must appear.
Only the Python standard library is needed (Python 3.8 or newer).
"""
import json
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
SRC = os.path.join(ROOT, "core", "reference", "functions.json")
HEADER = os.path.join(ROOT, "core", "include", "sqn", "reference_catalog.h")
HELP = os.path.join(ROOT, "docs", "help")
LANGS = ("de", "en")
KINDS = ("function", "stateful", "input", "constant")
ROLES = ("Osc", "Pitch", "Amp", "Filter", "Shaper", "Gate", "NoteIndex")
GEN_NOTE = "GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand."
# Terminology table (SPEC): synonyms that must not appear in German texts.
FORBIDDEN_DE = ("Takt", "Pool-Regler", "Variable", "Winkel", "Knoten", "Kabel")
# Entry name -> a word that its German text must contain (the term of the table).
REQUIRED_DE = {"ph": "Umdrehung", "sin1": "Umdrehung", "cos1": "Umdrehung", "tri": "Umdrehung", "mtof": "Notennummer",
               "note": "Notennummer", "k": "Regler", "m": "Macro", "s": "Slot", "integ": "Stimme", "bar": "Takt",
               "beat": "Beat"}


def fail(msg):
    sys.exit("gen_reference: " + msg)


def load_roles(cat):
    ro = cat["role_outputs"]
    if list(ro.keys()) != list(ROLES):
        fail("role_outputs must list exactly the roles, in the order of ROLES")
    for role, r in ro.items():
        for key in ("unit", "range", "text"):
            for lang in LANGS:
                if not r[key].get(lang, "").strip():
                    fail("role_outputs.%s.%s.%s missing" % (role, key, lang))
        for w in FORBIDDEN_DE:
            if w in " ".join(r[k]["de"] for k in ("unit", "range", "text")):
                fail('role_outputs.%s: German text uses "%s" (terminology table)' % (role, w))
    return ro


def load():
    with open(SRC, encoding="utf-8") as f:
        cat = json.load(f)
    groups, entries = cat["groups"], cat["entries"]
    load_roles(cat)
    names = [e["name"] for e in entries]
    if len(set(names)) != len(names):
        fail("duplicate name")
    for g in groups.values():
        for lang in LANGS:
            if not g.get(lang):
                fail("group text missing")
    for e in entries:
        n = e["name"]
        if not re.fullmatch(r"[a-z][a-z0-9_]*", n):
            fail(n + ": name must be lower case with digits and underscore")
        if e["kind"] not in KINDS:
            fail(n + ": unknown kind")
        if e["group"] not in groups:
            fail(n + ": unknown group")
        if (e["kind"] in ("function", "stateful")) != ("arity" in e):
            fail(n + ": arity belongs to functions and stateful operators only")
        r = e["roles"]
        if r != "all" and (not r or any(x not in ROLES for x in r)):
            fail(n + ": roles must be 'all' or a list of role names")
        ex = e["example"]
        if ex["role"] not in ROLES or not ex["formula"] or ex["slot"] < 1 or ex["slot"] > 8:
            fail(n + ": example needs formula, role and slot 1..8")
        if r != "all" and ex["role"] not in r:
            fail(n + ": the example must use an allowed role")
        for key in ("unit", "range", "short", "what"):
            for lang in LANGS:
                if not e[key].get(lang, "").strip():
                    fail("%s: %s.%s missing" % (n, key, lang))
        for rel in e["related"]:
            if rel not in names:
                fail("%s: related '%s' is not an entry" % (n, rel))
        de = " ".join(e[k]["de"] for k in ("unit", "range", "short", "what"))
        for w in FORBIDDEN_DE:
            if w in de and not (w == "Takt" and n == "bar"):
                fail('%s: German text uses "%s" (terminology table)' % (n, w))
        if n in REQUIRED_DE and REQUIRED_DE[n] not in de:
            fail('%s: German text must use the term "%s" (terminology table)' % (n, REQUIRED_DE[n]))
    return groups, entries, cat["role_outputs"]


def cstr(s):
    return json.dumps(s, ensure_ascii=False)


def display(e):
    return e.get("display", e["name"])


def sig(e, lang):
    return e.get("sig_en", e["sig"]) if lang == "en" else e["sig"]


def make_header(groups, entries, role_outputs):
    out = ["#pragma once", "// " + GEN_NOTE, "#include <cstring>", "", "namespace sqn {", "",
           "struct ReferenceInfo {",
           "    const char* name;      // page name and language name; k, m, s stand for k1-k64, m1-m8, s1-s8",
           "    const char* display;   // what the user sees, e.g. \"k1–k64\"",
           "    const char* kind;      // function | stateful | input | constant",
           "    const char* sig;       // e.g. \"clamp(x, lo, hi)\", with the German argument names",
           "    const char* sigEn;     // the same with English argument names",
           "    int arity;             // -1 for inputs and constants",
           "    const char* roles;     // \"all\" or role names separated by '|'",
           "    const char* shortDe;   // one sentence, for tooltips",
           "    const char* shortEn;",
           "    const char* exampleFormula;",
           "    const char* exampleRole;",
           "    int exampleSlot;       // 1-based slot the example compiles in",
           "    const char* group;     // key of kReferenceGroups",
           "    const char* unitDe;    // unit of the value, may be empty",
           "    const char* unitEn;",
           "    const char* rangeEn;   // value range",
           "    const char* whatEn;    // what for, a few sentences",
           "};", "",
           "// What the value of a slot formula means in a role (the legend of the slot in the UI, reference/roles.md).",
           "struct RoleOutputInfo {",
           "    const char* role;      // Osc | Pitch | Amp | Filter | Shaper | Gate | NoteIndex (the names of sqn::Role)",
           "    const char* unitDe;",
           "    const char* unitEn;",
           "    const char* rangeDe;",
           "    const char* rangeEn;",
           "    const char* textDe;    // a few sentences",
           "    const char* textEn;",
           "};", "",
           "struct ReferenceGroup {",
           "    const char* key;",
           "    const char* nameDe;",
           "    const char* nameEn;",
           "};", "",
           "// In the order of functions.json (the order of the Functions panel).",
           "inline constexpr ReferenceGroup kReferenceGroups[] = {"]
    for key, g in groups.items():
        out.append("    {%s, %s, %s}," % (cstr(key), cstr(g["de"]), cstr(g["en"])))
    out += ["};", "",
            "inline constexpr int kReferenceGroupCount = static_cast<int>(sizeof(kReferenceGroups) / sizeof(kReferenceGroups[0]));", "",
            "inline constexpr ReferenceInfo kReferenceCatalog[] = {"]
    for e in entries:
        roles = "all" if e["roles"] == "all" else "|".join(e["roles"])
        ex = e["example"]
        out.append("    {%s, %s, %s, %s, %s, %d, %s," % (cstr(e["name"]), cstr(display(e)), cstr(e["kind"]), cstr(e["sig"]), cstr(sig(e, "en")),
                                                     e.get("arity", -1), cstr(roles)))
        out.append("     %s," % cstr(e["short"]["de"]))
        out.append("     %s," % cstr(e["short"]["en"]))
        unit = e.get("unit", {})
        out.append("     %s, %s, %d," % (cstr(ex["formula"]), cstr(ex["role"]), ex["slot"]))
        out.append("     %s, %s, %s," % (cstr(e["group"]), cstr(unit.get("de", "")), cstr(unit.get("en", ""))))
        out.append("     %s," % cstr(e["range"]["en"]))
        out.append("     %s}," % cstr(e["what"]["en"]))
    out += ["};", "", "inline constexpr RoleOutputInfo kRoleOutputs[] = {"]
    for role, r in role_outputs.items():
        out.append("    {%s," % cstr(role))
        out.append("     %s, %s," % (cstr(r["unit"]["de"]), cstr(r["unit"]["en"])))
        out.append("     %s, %s," % (cstr(r["range"]["de"]), cstr(r["range"]["en"])))
        out.append("     %s," % cstr(r["text"]["de"]))
        out.append("     %s}," % cstr(r["text"]["en"]))
    out += ["};", "",
            "inline const RoleOutputInfo* findRoleOutput(const char* role) {",
            "    for (const RoleOutputInfo& r : kRoleOutputs)",
            "        if (std::strcmp(r.role, role) == 0) return &r;",
            "    return nullptr;",
            "}", "",
            "inline constexpr int kReferenceCatalogSize = static_cast<int>(sizeof(kReferenceCatalog) / sizeof(kReferenceCatalog[0]));", "",
            "// Entry for a name as typed in a formula (k12 -> k, m3 -> m, s2 -> s, morph2 -> morph), or nullptr.",
            "inline const ReferenceInfo* findReference(const char* word) {",
            "    char key[2] = {0, 0};",
            "    const char* name = word;",
            "    if (std::strlen(word) == 6 && std::strncmp(word, \"morph\", 5) == 0 && word[5] >= '1' && word[5] <= '4') name = \"morph\";",
            "    else if ((word[0] == 'k' || word[0] == 'm' || word[0] == 's') && word[1] >= '1' && word[1] <= '9') {",
            "        const char* p = word + 1;",
            "        while (*p >= '0' && *p <= '9') ++p;",
            "        if (*p == 0) { key[0] = word[0]; name = key; }",
            "    }",
            "    for (const ReferenceInfo& r : kReferenceCatalog)",
            "        if (std::strcmp(r.name, name) == 0) return &r;",
            "    return nullptr;",
            "}", "", "}  // namespace sqn", ""]
    return "\n".join(out)


LABELS = {
    "de": {"sig": "Schreibweise", "group": "Gruppe", "roles": "Rollen", "all": "alle Rollen", "unit": "Einheit", "range": "Wertebereich",
           "what": "Wozu", "ex": "Beispiel", "exrole": "in einem %s-Slot", "see": "Siehe auch", "back": "Alle Einträge",
           "kind": {"function": "Funktion", "stateful": "Operator mit Zustand", "input": "Eingang", "constant": "Konstante"},
           "idx_title": "Referenz der Formelsprache", "idx_intro": "Alle Funktionen, Operatoren mit Zustand, Eingänge und Konstanten, die Du in einer Formel schreiben kannst. Jede Seite sagt, wozu der Eintrag gut ist, in welchen Rollen er gilt und zeigt eine Beispielformel.",
           "guide": "Neu hier? [Erste Schritte](../guide/erste-schritte.md). Den Weg des Klangs von der Taste bis zum Ausgang erklärt die Seite [Signalfluss](../guide/signalfluss.md). Wörter erklärt das [Glossar](../guide/glossar.md), die Bedienung die Seite [Tasten und Maus](../guide/bedienung.md).",
           "name": "Name", "desc": "Kurz"},
    "en": {"sig": "Syntax", "group": "Group", "roles": "Roles", "all": "all roles", "unit": "Unit", "range": "Value range",
           "what": "What for", "ex": "Example", "exrole": "in an %s slot", "see": "See also", "back": "All entries",
           "kind": {"function": "Function", "stateful": "Stateful operator", "input": "Input", "constant": "Constant"},
           "idx_title": "Formula language reference", "idx_intro": "All functions, stateful operators, inputs and constants you can write in a formula. Each page says what the entry is for, in which roles it works and shows an example formula.",
           "guide": "New here? [First steps](../guide/first-steps.md). The page [Signal flow](../guide/signal-flow.md) explains the path of the sound from the key to the output. The [Glossary](../guide/glossary.md) explains words, the page [Keys and mouse](../guide/controls.md) the handling.",
           "name": "Name", "desc": "In short"},
}


def make_page(e, groups, byname, lang):
    L = LABELS[lang]
    roles = L["all"] if e["roles"] == "all" else ", ".join(e["roles"])
    ex = e["example"]
    out = ["<!-- " + GEN_NOTE + " -->", "# %s: %s" % (display(e), L["kind"][e["kind"]]), "", e["short"][lang], "",
           "- **%s:** `%s`" % (L["sig"], sig(e, lang)),
           "- **%s:** %s" % (L["group"], groups[e["group"]][lang]),
           "- **%s:** %s" % (L["roles"], roles),
           "- **%s:** %s" % (L["unit"], e["unit"][lang]),
           "- **%s:** %s" % (L["range"], e["range"][lang]), "",
           "## " + L["what"], "", e["what"][lang], "",
           "## %s (%s)" % (L["ex"], L["exrole"] % ex["role"]), "", "```", ex["formula"], "```", ""]
    if e["related"]:
        out += ["## " + L["see"], ""]
        out += ["- [%s](%s.md)" % (display(byname[r]), r) for r in e["related"]]
        out.append("")
    out += ["[%s](index.md)" % L["back"], ""]
    return "\n".join(out)


ROLE_NAMES = {"de": {"NoteIndex": "Note-Index"}, "en": {"NoteIndex": "Note index"}}
ROLES_TEXT = {
    "de": {"title": "Was der Wert einer Slot-Formel bedeutet", "intro": "Jeder Slot hat eine Rolle. Die Rolle legt fest, was die Zahl bedeutet, die die Formel liefert. Dieselben Texte zeigt die Legende am Slot.", "unit": "Einheit", "range": "Wertebereich"},
    "en": {"title": "What the value of a slot formula means", "intro": "Every slot has a role. The role decides what the number the formula returns means. The legend at the slot shows the same texts.", "unit": "Unit", "range": "Value range"},
}


def make_roles_page(roles, lang):
    T = ROLES_TEXT[lang]
    out = ["<!-- " + GEN_NOTE + " -->", "# " + T["title"], "", T["intro"], ""]
    for role, r in roles.items():
        out += ["## " + ROLE_NAMES[lang].get(role, role), "", "- **%s:** %s" % (T["unit"], r["unit"][lang]), "- **%s:** %s" % (T["range"], r["range"][lang]), "",
                r["text"][lang], ""]
    out += ["[%s](index.md)" % LABELS[lang]["back"], ""]
    return "\n".join(out)


def make_index(entries, groups, lang):
    L = LABELS[lang]
    out = ["<!-- " + GEN_NOTE + " -->", "# " + L["idx_title"], "", L["idx_intro"], "", "[%s](roles.md)" % ROLES_TEXT[lang]["title"], ""]
    for gid, g in groups.items():
        rows = [e for e in entries if e["group"] == gid]
        if not rows:
            continue
        out += ["## " + g[lang], "", "| %s | %s |" % (L["name"], L["desc"]), "|---|---|"]
        out += ["| [%s](%s.md) | %s |" % (display(e), e["name"], e["short"][lang]) for e in rows]
        out.append("")
    out += [L["guide"], ""]
    return "\n".join(out)


def build():
    groups, entries, roles = load()
    byname = {e["name"]: e for e in entries}
    files = {HEADER: make_header(groups, entries, roles)}
    for lang in LANGS:
        d = os.path.join(HELP, lang, "reference")
        files[os.path.join(d, "index.md")] = make_index(entries, groups, lang)
        files[os.path.join(d, "roles.md")] = make_roles_page(roles, lang)
        for e in entries:
            files[os.path.join(d, e["name"] + ".md")] = make_page(e, groups, byname, lang)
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
            d = os.path.join(HELP, lang, "reference")
            if os.path.isdir(d):
                for n in os.listdir(d):
                    if os.path.join(d, n) not in files:
                        bad.append("stray: " + os.path.relpath(os.path.join(d, n), ROOT))
        if bad:
            fail("generated files are not up to date, run core/tools/gen_reference.py:\n  " + "\n  ".join(sorted(bad)))
        print("reference up to date (%d files)" % len(files))
        return
    for lang in LANGS:
        d = os.path.join(HELP, lang, "reference")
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
