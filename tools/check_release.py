#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""May this commit become a release, and what does the release text say? Standard library only.

  check_release.py --tag vX.Y.Z[-beta.N] --commit SHA [--main-ref REF] [--notes FILE]
      the check of a tag run. Fails closed: whatever cannot be verified counts as wrong.
  check_release.py --dry-run --commit SHA [--main-ref REF] [--notes FILE]
      runs the same checks for v<version of cmake/SqnVersion.cmake>, reports them as warnings and succeeds

The rules (docs/PLAN-phase5.md, package 6): the tag is the version of cmake/SqnVersion.cmake, with "-beta.N" for a beta; the tag points
at the commit that is built; the commit is on main; CHANGELOG.md has a section "## X.Y.Z" or "## X.Y.Z-beta.N" with text.
"""
import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NUMBER = r"(?:0|[1-9][0-9]*)"
TAG = re.compile(rf"v(({NUMBER}\.{NUMBER}\.{NUMBER})(?:-beta\.[1-9][0-9]*)?)")
TITLE = "Sine Qua Non (formula synthesizer)"


class ReleaseError(Exception):
    pass


def parse_tag(tag):
    """(release name, version) of a release tag: "v0.3.0-beta.1" -> ("0.3.0-beta.1", "0.3.0")."""
    m = TAG.fullmatch(tag)
    if not m:
        raise ReleaseError(f"not a release tag (vX.Y.Z or vX.Y.Z-beta.N): {tag!r}")
    return m.group(1), m.group(2)


def source_version(root):
    text = (Path(root) / "cmake/SqnVersion.cmake").read_text(encoding="utf-8")
    found = re.findall(rf"^set\(SQN_VERSION\s+({NUMBER}\.{NUMBER}\.{NUMBER})\)", text, re.M)
    if len(found) != 1:
        raise ReleaseError("cmake/SqnVersion.cmake does not set SQN_VERSION exactly once")
    return found[0]


def section(changelog, heading):
    """The text below "## <heading>" (a date may follow, after " - " or in brackets) up to the next "## ", or None."""
    start = re.compile(rf"## {re.escape(heading)}(?: +[-–(].*)? *")
    lines = changelog.splitlines()
    for i, line in enumerate(lines):
        if start.fullmatch(line):
            body = []
            for following in lines[i + 1:]:
                if following.startswith("## "):
                    break
                body.append(following)
            return "\n".join(body).strip()
    return None


def has_text(body):
    return body is not None and any(line.strip() and not line.startswith("#") for line in body.splitlines())


def git(root, *args):
    return subprocess.run(["git", "-C", str(root), *args], capture_output=True, text=True)


def problems(root, tag, commit, main_ref, tag_exists=True):
    """Everything that speaks against releasing; empty means yes."""
    found = []
    try:
        name, version = parse_tag(tag)
    except ReleaseError as error:
        return [str(error)]
    if version != source_version(root):
        found.append(f"tag {tag} but cmake/SqnVersion.cmake says {source_version(root)}")

    full = git(root, "rev-parse", "--verify", "--quiet", f"{commit}^{{commit}}").stdout.strip()
    if not full:
        return found + [f"no such commit: {commit!r}"]
    if git(root, "rev-parse", "HEAD").stdout.strip() != full:
        found.append("the checked out commit is not the one to release")
    if tag_exists and git(root, "rev-parse", "--verify", "--quiet", f"refs/tags/{tag}^{{commit}}").stdout.strip() != full:
        found.append(f"tag {tag} does not point at commit {full}")
    ancestor = git(root, "merge-base", "--is-ancestor", full, main_ref).returncode
    if ancestor != 0:  # 1 = not on main, anything else = could not tell
        found.append(f"commit {full} is not on {main_ref}" if ancestor == 1 else f"cannot compare with {main_ref}")

    changelog = Path(root) / "CHANGELOG.md"
    if not changelog.is_file() or not has_text(section(changelog.read_text(encoding="utf-8"), name)):
        found.append(f"CHANGELOG.md has no section '## {name}' with text")
    return found


def notes(root, tag, dry_run=False):
    name, _ = parse_tag(tag)
    changelog = (Path(root) / "CHANGELOG.md").read_text(encoding="utf-8")
    body = section(changelog, name)
    if not has_text(body):
        if not dry_run:
            raise ReleaseError(f"CHANGELOG.md has no section '## {name}' with text")
        body = section(changelog, "Unreleased") or "(no entry yet)"
    head = f"DRY RUN, not a release.\n\n" if dry_run else ""
    return (f"{head}{TITLE} {name}\n\n{body}\n\n## Install\n\n"
            "Read `README.txt` inside the ZIP first. The Mac build (Apple Silicon only) is ad-hoc signed and not notarized, so macOS "
            "blocks it until you allow it. The Windows build is an unsigned preview, SmartScreen warns about it.\n\n"
            "Check a download with the `.sha256` file next to it. The `-symbols.zip` files are only needed to read crash reports.\n")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    what = parser.add_mutually_exclusive_group(required=True)
    what.add_argument("--tag")
    what.add_argument("--dry-run", action="store_true")
    parser.add_argument("--commit", required=True)
    parser.add_argument("--main-ref", default="origin/main")
    parser.add_argument("--notes")
    parser.add_argument("--root", default=ROOT)
    args = parser.parse_args(argv)
    try:
        tag = args.tag if args.tag is not None else "v" + source_version(args.root)
        found = problems(args.root, tag, args.commit, args.main_ref, tag_exists=not args.dry_run)
        for problem in found:
            print(f"::warning::a tag run would stop here: {problem}" if args.dry_run else f"::error::{problem}")
        if found and not args.dry_run:
            return 1
        if args.notes:
            Path(args.notes).parent.mkdir(parents=True, exist_ok=True)
            Path(args.notes).write_text(notes(args.root, tag, args.dry_run), encoding="utf-8")
        print(f"check_release: {tag} " + ("(dry run, nothing will be released)" if args.dry_run else "may be released"))
    except (ReleaseError, OSError, ValueError) as error:
        print(f"::error::check_release: {error}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
