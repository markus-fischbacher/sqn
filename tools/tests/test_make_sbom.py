# SPDX-License-Identifier: AGPL-3.0-only
"""The bill of materials matches THIRD_PARTY_LICENSES.md and the pinned versions. With SQN_JUCE_DIR also JUCE's own inventory."""
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import make_sbom  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
JUCE = os.environ.get("SQN_JUCE_DIR") or None
COPIED = ["THIRD_PARTY_LICENSES.md", "CMakeLists.txt", "cmake/SqnVersion.cmake", ".github/workflows/build.yml", "src/plugin/fonts"]


class SbomTest(unittest.TestCase):
    def test_every_listed_part_is_in_the_document(self):
        document = make_sbom.build(ROOT, JUCE, commit="abc1234")
        packages = {p["name"]: p for p in document["packages"]}
        notice = make_sbom.read(ROOT / "THIRD_PARTY_LICENSES.md")
        names = [r[0] for r in make_sbom.table(notice, "Component")] + [r[0] for r in make_sbom.table(notice, "Font")]
        self.assertEqual(set(packages), set(names) | {"Sine Qua Non", "JUCE"})
        self.assertEqual(packages["JUCE"]["versionInfo"], "9.0.7")
        self.assertEqual(packages["VST3 SDK (Steinberg)"]["versionInfo"], "3.8.0")
        self.assertEqual(packages["VST3 SDK (Steinberg)"]["licenseConcluded"], "MIT")
        ids = [p["SPDXID"] for p in document["packages"]] + [f["SPDXID"] for f in document["files"]]
        self.assertEqual(len(ids), len(set(ids)))
        for relation in document["relationships"]:
            self.assertIn(relation["relatedSpdxElement"], ids)
        self.assertEqual(len(document["files"]), len(list((ROOT / "src/plugin/fonts").glob("*.ttf"))))

    def test_same_input_same_document(self):
        # A fixed time: without git there is no commit time to take.
        once, again = (make_sbom.build(ROOT, JUCE, commit="abc1234", created="2000-01-01T00:00:00Z") for _ in range(2))
        self.assertEqual(once, again)

    def test_binaries_and_licence_texts_of_a_package(self):
        with tempfile.TemporaryDirectory() as folder:
            binary = Path(folder) / "SQN.app/Contents/MacOS/SQN"
            binary.parent.mkdir(parents=True)
            binary.write_bytes(b"not really a program")
            with self.assertRaisesRegex(make_sbom.SbomError, "licence text missing"):
                make_sbom.build(ROOT, commit="abc1234", binaries=[binary], package_dir=folder)
            licences = Path(folder) / "licenses"
            licences.mkdir()
            names = [f for _, files in make_sbom.PARTS.values() for f in files]
            names += ["font-" + f.name for f in (ROOT / "src/plugin/fonts/licenses").glob("OFL-*.txt")]
            for name in names:
                (licences / name).write_text("text")
            document = make_sbom.build(ROOT, commit="abc1234", binaries=[binary], package_dir=folder)
            self.assertIn("./SQN.app/Contents/MacOS/SQN", [f["fileName"] for f in document["files"]])

    def changed(self, file, old, new):
        """The document of a copy of the repository files with one text replaced."""
        with tempfile.TemporaryDirectory() as folder:
            for name in COPIED:
                target = Path(folder) / name
                target.parent.mkdir(parents=True, exist_ok=True)
                if (ROOT / name).is_dir():
                    shutil.copytree(ROOT / name, target)
                else:
                    shutil.copy(ROOT / name, target)
            text = make_sbom.read(Path(folder) / file)
            self.assertIn(old, text)
            (Path(folder) / file).write_text(text.replace(old, new, 1), encoding="utf-8")
            return make_sbom.build(folder, JUCE, commit="abc1234")

    def test_drift_is_an_error(self):
        cases = [
            ("CMakeLists.txt", "GIT_TAG 9.0.7", "GIT_TAG 9.0.8"),
            (".github/workflows/build.yml", "JUCE_TAG: '9.0.7'", "JUCE_TAG: '9.0.6'"),
            ("THIRD_PARTY_LICENSES.md", "| zlib |", "| zlib-ng |"),
            ("THIRD_PARTY_LICENSES.md", "| Zlib |", "| some new licence |"),
            ("THIRD_PARTY_LICENSES.md", "| 2.305 |", "| 2.304 |"),
        ]
        if JUCE:
            cases.append(("THIRD_PARTY_LICENSES.md", "| 1.6.58 |", "| 1.6.57 |"))
        for file, old, new in cases:
            with self.subTest(new=new), self.assertRaises(make_sbom.SbomError):
                self.changed(file, old, new)


if __name__ == "__main__":
    unittest.main()
