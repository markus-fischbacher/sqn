#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Accepts gallery pictures as reference images (docs/PLAN-testautomatik.md, section 10). Only a person runs this, after judging the
pictures on <build>/gallery/index.html: the cycle (tools/live-test/cycle.sh) and ctest never do.

  accept.py --from-markdown FILE   the "Ergebnis kopieren" text of the page: takes every line "- passt: <lang>/<id>@<hash>"
  accept.py all-new                every picture that has no reference yet (first judgement given for all of them)
  accept.py all                    every picture that is new or changed
  accept.py <lang>/<id> ...        single pictures
  accept.py --prune                deletes references that no picture uses any more (a view that was removed or renamed)
  --build DIR                      the build folder (default build/product); the pictures are in DIR/gallery
  --dry-run                        say what would happen

A picture whose content changed after it was judged (its hash differs from the "@<hash>" in the Markdown) is refused: judge it again.
Copies <build>/gallery/<lang>/new/<id>.png to tests/golden/macos-arm64/<lang>/<id>.png (pixel data repacked with zlib 9, still identical pixels).
Standard library only.
"""
import argparse
import json
import os
import re
import struct
import sys
import zlib

root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
GOLDEN = os.path.join(root, "tests", "golden", "macos-arm64")


def copy_png(src, dst):
    """Copies a PNG, repacking its pixel data with zlib level 9 (lossless, a little smaller than JUCE's writer); the original if that is not smaller."""
    with open(src, "rb") as f:
        data = f.read()
    try:
        pos, chunks, idat = 8, [], b""
        while pos < len(data):
            (n,) = struct.unpack(">I", data[pos:pos + 4])
            kind, body = data[pos + 4:pos + 8], data[pos + 8:pos + 8 + n]
            pos += 12 + n
            if kind == b"IDAT":
                if not idat:
                    chunks.append((b"IDAT", None))
                idat += body
            else:
                chunks.append((kind, body))
        raw = zlib.decompress(idat)
        packed = zlib.compress(raw, 9)
        if zlib.decompress(packed) != raw or len(packed) >= len(idat):
            raise ValueError("not smaller")
        out = data[:8]
        for kind, body in chunks:
            body = packed if body is None else body
            out += struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
        data = out
    except Exception:  # anything unexpected: keep the file as the gallery wrote it
        pass
    with open(dst, "wb") as f:
        f.write(data)


def load_results(gallery):
    """{ "de/id": {"hash":..., "status":...} } from the result files of all languages."""
    out = {}
    for lang in sorted(os.listdir(gallery)) if os.path.isdir(gallery) else []:
        f = os.path.join(gallery, lang, "result.json")
        if not os.path.isfile(f):
            continue
        with open(f, encoding="utf-8") as fh:
            data = json.load(fh)
        for g in data.get("groups", []):
            for it in g.get("items", []):
                out[lang + "/" + it["id"]] = {"hash": it["hash"], "status": it["status"], "lang": lang, "id": it["id"]}
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*")
    ap.add_argument("--from-markdown")
    ap.add_argument("--build", default=os.path.join(root, "build", "product"))
    ap.add_argument("--prune", action="store_true")
    ap.add_argument("--dry-run", action="store_true")
    a = ap.parse_args()
    gallery = os.path.join(a.build, "gallery")
    results = load_results(gallery)
    if not results:
        print("no gallery results in %s (run: cmake --build %s --target gallery)" % (gallery, a.build), file=sys.stderr)
        return 1

    if a.prune:
        n = 0
        for lang in sorted(os.listdir(GOLDEN)) if os.path.isdir(GOLDEN) else []:
            for f in sorted(os.listdir(os.path.join(GOLDEN, lang))):
                if f.endswith(".png") and (lang + "/" + f[:-4]) not in results:
                    print(("would delete " if a.dry_run else "delete ") + lang + "/" + f)
                    n += 1
                    if not a.dry_run:
                        os.remove(os.path.join(GOLDEN, lang, f))
        print("%d orphaned reference(s)" % n)
        return 0

    todo = []  # (name, wanted hash or None)
    if a.from_markdown:
        with open(a.from_markdown, encoding="utf-8") as fh:
            for line in fh:
                m = re.match(r"^\s*-\s*passt:\s*([a-z]+/[A-Za-z0-9._-]+)@([0-9a-f]+)", line)
                if m:
                    todo.append((m.group(1), m.group(2)))
    for n in a.names:
        if n == "all-new":
            todo += [(k, None) for k, v in results.items() if v["status"] == "new"]
        elif n == "all":
            todo += [(k, None) for k, v in results.items() if v["status"] in ("new", "changed")]
        else:
            todo.append((n, None))
    if not todo:
        print("nothing to accept (give --from-markdown FILE, all-new, all or names)", file=sys.stderr)
        return 1

    done = refused = 0
    for name, want in todo:
        r = results.get(name)
        if r is None:
            print("unknown picture: " + name, file=sys.stderr)
            refused += 1
            continue
        if want is not None and want != r["hash"]:
            print("refused (the picture changed after you judged it, judge it again): " + name, file=sys.stderr)
            refused += 1
            continue
        if r["status"] == "same":
            continue
        src = os.path.join(gallery, r["lang"], "new", r["id"] + ".png")
        dst = os.path.join(GOLDEN, r["lang"], r["id"] + ".png")
        if not os.path.isfile(src):
            print("missing file: " + src, file=sys.stderr)
            refused += 1
            continue
        print(("would accept " if a.dry_run else "accept ") + name)
        if not a.dry_run:
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            copy_png(src, dst)
        done += 1
    print("%d accepted%s, %d refused" % (done, " (dry run)" if a.dry_run else "", refused))
    if done and not a.dry_run:
        print("Next: git add tests/golden, commit; run the gallery again, then the rows it covers turn auto ok.")
    return 1 if refused else 0


if __name__ == "__main__":
    sys.exit(main())
