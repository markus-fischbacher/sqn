#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Creates the DRAFT pre-release of a tag from the built files. Never publishes: a person does that. Standard library only.

  release_draft.py --tag TAG --dir DIR --notes FILE [--repo OWNER/NAME]

DIR holds exactly the files of both platforms; a missing, unknown or damaged file stops it. Needs `gh` and GH_TOKEN.
"""
import argparse
import hashlib
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # "python -I" leaves the script's folder out
from check_release import TITLE, ReleaseError, parse_tag  # noqa: E402

PLATFORMS = ("mac-arm64", "windows-x64")
ENDINGS = (".zip", ".zip.sha256", ".spdx.json", "-symbols.zip", "-symbols.zip.sha256")
INSTALLER = ("mac-arm64.pkg", "mac-arm64.pkg.sha256")


def files(folder, version):
    """The files to upload, checked: complete for both platforms, one commit, nothing else, the checksums match."""
    present = sorted(p.name for p in Path(folder).iterdir())
    commits = {m.group(1) for n in present for m in [re.match(rf"SQN-{re.escape(version)}-([0-9a-f]+)-", n)] if m}
    if len(commits) != 1:
        raise ReleaseError(f"expected files of exactly one commit and version {version}, found: {present}")
    commit = commits.pop()
    parts = [platform + ending for platform in PLATFORMS for ending in ENDINGS] + list(INSTALLER)
    want = sorted(f"SQN-{version}-{commit}-{part}" for part in parts)
    if present != want:
        raise ReleaseError(f"not the files of a release, missing {sorted(set(want) - set(present))}, "
                           f"unexpected {sorted(set(present) - set(want))}")
    for name in present:
        if name.endswith(".sha256"):
            target = name.removesuffix(".sha256")
            digest = hashlib.sha256((Path(folder) / target).read_bytes()).hexdigest()
            if (Path(folder) / name).read_text(encoding="utf-8").split() != [digest, target]:
                raise ReleaseError(f"checksum does not match: {target}")
    return [str(Path(folder) / name) for name in present]


def command(tag, folder, notes, repo=None):
    name, version = parse_tag(tag)
    if not Path(notes).is_file():
        raise ReleaseError(f"no release notes: {notes}")
    create = ["gh", "release", "create", tag, "--draft", "--prerelease", "--verify-tag",
              "--title", f"{TITLE} {name}", "--notes-file", str(notes)]
    if repo:
        create += ["--repo", repo]
    return create + files(folder, version)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for option in ("--tag", "--dir", "--notes"):
        parser.add_argument(option, required=True)
    parser.add_argument("--repo")
    args = parser.parse_args(argv)
    try:
        return subprocess.run(command(args.tag, args.dir, args.notes, args.repo)).returncode
    except (ReleaseError, OSError) as error:
        print(f"::error::release_draft: {error}")
        return 1


if __name__ == "__main__":
    sys.exit(main())
