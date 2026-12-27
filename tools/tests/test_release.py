# SPDX-License-Identifier: AGPL-3.0-only
"""Tests of tools/check_release.py and tools/release_draft.py (no network, no gh)."""
import contextlib
import hashlib
import io
import os
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import check_release  # noqa: E402
import release_draft  # noqa: E402
import release_windows  # noqa: E402

CHANGELOG = "# Changelog\n\n## Unreleased\n\nSoon.\n\n## 1.2.3-beta.1 - 2027-01-01\n\n### New\n\n- A thing.\n\n## 1.2.3-beta.2\n\n### New\n"


class CheckRelease(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.root = Path(self.folder.name)
        (self.root / "cmake").mkdir()
        (self.root / "cmake/SqnVersion.cmake").write_text("# comment\nset(SQN_VERSION 1.2.3)\n", encoding="utf-8")
        (self.root / "CHANGELOG.md").write_text(CHANGELOG, encoding="utf-8")
        self.git("init", "-q", "-b", "main")
        self.commit = self.make_commit()

    def git(self, *args):
        env = dict(os.environ, GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1", GIT_AUTHOR_NAME="t",
                   GIT_AUTHOR_EMAIL="t@example.invalid", GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@example.invalid")
        return subprocess.run(["git", "-C", str(self.root), *args], check=True, capture_output=True, text=True, env=env).stdout.strip()

    def make_commit(self):
        self.git("add", "-A")
        self.git("commit", "-q", "--allow-empty", "-m", "c")
        return self.git("rev-parse", "HEAD")

    def problems(self, tag, commit=None, main="main"):
        return check_release.problems(self.root, tag, commit or self.commit, main)

    def run_main(self, *args):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            code = check_release.main(["--root", str(self.root), "--main-ref", "main", *args])
        return code, out.getvalue()

    def test_good_tag_lightweight_and_annotated(self):
        self.git("tag", "v1.2.3-beta.1")
        self.assertEqual(self.problems("v1.2.3-beta.1"), [])
        self.git("tag", "-d", "v1.2.3-beta.1")
        self.git("tag", "-a", "-m", "x", "v1.2.3-beta.1")
        self.assertEqual(self.problems("v1.2.3-beta.1"), [])

    def test_tag_forms(self):
        for tag in ("1.2.3", "v1.2", "v01.2.3", "v1.2.3-beta", "v1.2.3-beta.0", "v1.2.3-preview.4", "v1.2.3-rc.1", "v1.2.3\n",
                    "probe-v1.2.3", "v1.2.3; echo", ""):
            with self.subTest(tag=tag), self.assertRaises(check_release.ReleaseError):
                check_release.parse_tag(tag)
        self.assertEqual(check_release.parse_tag("v0.3.0"), ("0.3.0", "0.3.0"))

    def test_wrong_version(self):
        self.git("tag", "v1.2.4")
        self.assertIn("SqnVersion.cmake", self.problems("v1.2.4")[0])

    def test_tag_missing_or_elsewhere(self):
        self.assertIn("does not point", "".join(self.problems("v1.2.3-beta.1")))
        self.git("tag", "v1.2.3-beta.1")
        self.commit = self.make_commit()
        self.assertIn("does not point", "".join(self.problems("v1.2.3-beta.1")))

    def test_commit_not_on_main_or_unknown(self):
        self.git("checkout", "-q", "-b", "side")
        side = self.make_commit()
        self.git("tag", "v1.2.3-beta.1")
        self.assertIn("is not on main", "".join(self.problems("v1.2.3-beta.1", side)))
        self.assertIn("cannot compare", "".join(self.problems("v1.2.3-beta.1", side, "origin/main")))
        self.assertIn("no such commit", "".join(self.problems("v1.2.3-beta.1", "0" * 40)))

    def test_changelog_entry_needs_heading_and_text(self):
        for tag in ("v1.2.3", "v1.2.3-beta.2", "v1.2.3-beta.3"):  # none, only a sub-heading, none
            self.git("tag", tag)
            with self.subTest(tag=tag):
                self.assertIn("CHANGELOG", "".join(self.problems(tag)))

    def test_main_fails_closed_and_dry_run_only_warns(self):
        code, out = self.run_main("--tag", "v1.2.3", "--commit", self.commit, "--notes", str(self.root / "n.md"))
        self.assertEqual(code, 1)
        self.assertIn("::error::", out)
        self.assertFalse((self.root / "n.md").exists())
        code, out = self.run_main("--dry-run", "--commit", self.commit, "--notes", str(self.root / "n.md"))
        self.assertEqual(code, 0, out)
        self.assertIn("::warning::", out)
        self.assertTrue((self.root / "n.md").read_text(encoding="utf-8").startswith("DRY RUN"))
        (self.root / "cmake/SqnVersion.cmake").write_text("nothing\n", encoding="utf-8")
        self.assertEqual(self.run_main("--dry-run", "--commit", self.commit)[0], 1)

    def test_notes_are_the_changelog_section(self):
        text = check_release.notes(self.root, "v1.2.3-beta.1")
        self.assertIn("- A thing.", text)
        self.assertNotIn("Soon.", text)
        self.assertIn("formula synthesizer", text)


class Draft(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)
        self.dir = Path(self.folder.name) / "dist"
        self.dir.mkdir()
        self.notes = Path(self.folder.name) / "notes.md"
        self.notes.write_text("n", encoding="utf-8")
        for platform in release_draft.PLATFORMS:
            for ending in ("", "-symbols"):
                name = f"SQN-1.2.3-abc1234-{platform}{ending}.zip"
                (self.dir / name).write_bytes(name.encode())
                (self.dir / f"{name}.sha256").write_bytes(f"{hashlib.sha256(name.encode()).hexdigest()}  {name}\n".encode())
            (self.dir / f"SQN-1.2.3-abc1234-{platform}.spdx.json").write_bytes(b"{}")
        pkg = "SQN-1.2.3-abc1234-mac-arm64.pkg"
        (self.dir / pkg).write_bytes(pkg.encode())
        (self.dir / f"{pkg}.sha256").write_bytes(f"{hashlib.sha256(pkg.encode()).hexdigest()}  {pkg}\n".encode())

    def command(self, tag="v1.2.3-beta.1"):
        return release_draft.command(tag, self.dir, self.notes, "o/r")

    def test_always_a_draft_prerelease(self):
        for tag in ("v1.2.3-beta.1", "v1.2.3"):
            command = self.command(tag)
            self.assertIn("--draft", command)
            self.assertIn("--prerelease", command)
            self.assertIn("--verify-tag", command)
            self.assertEqual(sum(str(self.dir) in c for c in command), 12)

    def test_stops_on_missing_extra_damaged_or_other_version(self):
        with self.assertRaises(check_release.ReleaseError):
            self.command("v1.2.4")
        (self.dir / "extra.txt").write_bytes(b"x")
        with self.assertRaises(check_release.ReleaseError):
            self.command()
        (self.dir / "extra.txt").unlink()
        pkg = self.dir / "SQN-1.2.3-abc1234-mac-arm64.pkg"
        good = pkg.read_bytes()
        pkg.unlink()
        with self.assertRaises(check_release.ReleaseError):
            self.command()
        pkg.write_bytes(b"other")
        with self.assertRaises(check_release.ReleaseError):
            self.command()
        pkg.write_bytes(good)
        self.command()
        (self.dir / "SQN-1.2.3-abc1234-mac-arm64.zip").write_bytes(b"other")
        with self.assertRaises(check_release.ReleaseError):
            self.command()
        (self.dir / "SQN-1.2.3-abc1234-mac-arm64.zip").unlink()
        with self.assertRaises(check_release.ReleaseError):
            self.command()

class WindowsSymbols(unittest.TestCase):
    def test_zips_both_pdbs_and_stops_if_one_is_missing(self):
        with tempfile.TemporaryDirectory() as folder:
            artefacts = Path(folder) / "src/plugin/sqn_plugin_artefacts/Release"
            archive = Path(folder) / "s.zip"
            for name in release_windows.PDBS:
                with self.assertRaises(release_windows.package_files.SbomError):
                    release_windows.symbols(folder, archive)
                (artefacts / name).parent.mkdir(parents=True, exist_ok=True)
                (artefacts / name).write_bytes(b"pdb")
            release_windows.symbols(folder, archive)
            with zipfile.ZipFile(archive) as z:
                self.assertEqual(sorted(z.namelist()), sorted(release_windows.PDBS))


if __name__ == "__main__":
    unittest.main()
