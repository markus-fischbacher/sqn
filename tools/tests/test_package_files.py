# SPDX-License-Identifier: AGPL-3.0-only
"""The package script: the Windows package from a made-up build, and what must stop it. No compiler, no real JUCE needed."""
import hashlib
import json
import struct
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import make_sbom  # noqa: E402
import package_files  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
COMMIT = "abc1234"
EXE = "Standalone/Sine Qua Non.exe"
VST3 = "VST3/Sine Qua Non.vst3/Contents/x86_64-win/Sine Qua Non.vst3"


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data if isinstance(data, bytes) else data.encode())


def program(commit=COMMIT):
    """The smallest thing that passes for a 64-bit Windows program."""
    return b"MZ" + bytes(58) + struct.pack("<I", 0x40) + b"PE\0\0\x64\x86" + commit.encode()


def fake_juce(folder):
    """The licence files and an inventory that agrees with THIRD_PARTY_LICENSES.md."""
    for name, where in package_files.JUCE_TEXTS.items():
        write(folder / "LICENSE.md" if where == "../LICENSE.md" else folder / "modules" / where, f"text of {name}\n")
    for name, (where, first, last) in package_files.EXCERPTS.items():
        write(folder / "modules" / where, b"code\n" + (first or b"start") + b"\ntext\n" + (last or b"end") + b"\n")
    listed = {p["name"]: p for p in make_sbom.build(ROOT, commit=COMMIT)["packages"]}
    packages = [{"name": "JUCE", "versionInfo": listed["JUCE"]["versionInfo"]}]
    for name, (juce_name, _) in make_sbom.PARTS.items():
        if juce_name:
            packages.append({"name": juce_name, "versionInfo": listed[name].get("versionInfo", "NOASSERTION"),
                             "licenseConcluded": listed[name]["licenseConcluded"]})
    # versions that are no number ("from FreeType 2", "0.12-59-g6dfd29e") are not all in our document
    rows = {r[0]: r[1] for r in make_sbom.table(make_sbom.read(ROOT / "THIRD_PARTY_LICENSES.md"), "Component")}
    for name, (juce_name, _) in make_sbom.PARTS.items():
        for p in packages:
            if juce_name and p["name"] == juce_name:
                p["versionInfo"] = "NOASSERTION" if rows[name] == "no version" else rows[name]
    write(folder / "JUCE.spdx.json", json.dumps({"packages": packages}))


class PackageTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        self.juce, self.build, self.out = self.folder / "juce", self.folder / "build", self.folder / "out"
        fake_juce(self.juce)
        write(self.build / "CMakeCache.txt",
              f"SQN_DEV_TOOLS:BOOL=OFF\nCMAKE_PROJECT_VERSION:STATIC=0.0.1\nJUCE_SOURCE_DIR:STATIC={self.juce.as_posix()}\n")
        self.artefacts = self.build / "src/plugin/sqn_plugin_artefacts/Release"
        write(self.artefacts / EXE, program())
        write(self.artefacts / VST3, program())
        write(self.artefacts / "VST3/Sine Qua Non.lib", "for the linker only")
        write(self.artefacts / "VST3/Sine Qua Non.vst3/Contents/Resources/moduleinfo.json", f'{{"CID": "{package_files.VST3_CID_WINDOWS}"}}')

    def package(self, note=None):
        return package_files.windows(ROOT, self.build, self.out, COMMIT, note)

    def unpacked(self):
        archive = self.package()
        with zipfile.ZipFile(archive) as z:
            z.extractall(self.folder / "got")
        return self.folder / "got" / archive.stem

    def check(self, stage, commit=COMMIT):
        package_files.check(ROOT, "windows", self.juce, commit, stage, [stage / EXE, stage / VST3])

    def test_the_package_is_complete(self):
        archive = self.package("a note")
        self.assertEqual(archive.name, "SQN-0.0.1-abc1234-windows-x64.zip")
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        self.assertEqual(Path(f"{archive}.sha256").read_text(), f"{digest}  {archive.name}\n")
        with zipfile.ZipFile(archive) as z:
            names = {n.removeprefix(archive.stem + "/") for n in z.namelist()}
            source = z.read(archive.stem + "/SOURCE.txt").decode()
        for name in ["LICENSE", "THIRD_PARTY_LICENSES.md", "CHANGELOG.md", "README.txt", "SOURCE.txt", "SBOM.spdx.json", EXE, VST3,
                     "licenses/JUCE.md", "licenses/VST3-SDK.txt", "licenses/stb.txt", "licenses/font-OFL-ShareTechMono.txt"]:
            self.assertIn(name, names)
        self.assertNotIn("licenses/AudioUnitSDK.txt", names)  # no AU on Windows
        self.assertNotIn("VST3/Sine Qua Non.lib", names)
        self.assertIn("https://github.com/markus-fischbacher/sqn  commit abc1234\n", source)
        self.assertTrue(source.endswith("a note\n"))
        document = json.loads((self.out / f"{archive.stem}.spdx.json").read_text(encoding="utf-8"))
        self.assertNotIn("AudioUnitSDK (Apple; AU)", [p["name"] for p in document["packages"]])

    def test_missing_licence_stops(self):
        (self.juce / "modules" / package_files.JUCE_TEXTS["FLAC.txt"]).unlink()
        with self.assertRaisesRegex(make_sbom.SbomError, "licence text missing"):
            self.package()

    def test_licence_removed_from_the_package(self):
        stage = self.unpacked()
        (stage / "licenses/zlib.txt").unlink()
        with self.assertRaisesRegex(make_sbom.SbomError, "missing in the package: licenses/zlib.txt"):
            self.check(stage)

    def test_build_of_another_commit_stops(self):
        write(self.artefacts / VST3, program("fff0000"))
        with self.assertRaisesRegex(make_sbom.SbomError, "not built from commit abc1234"):
            self.package()

    def test_wrong_commit_in_the_package(self):
        stage = self.unpacked()
        write(stage / EXE, program("abc1234 fff0000"))
        write(stage / VST3, program("abc1234 fff0000"))
        with self.assertRaisesRegex(make_sbom.SbomError, "SOURCE.txt"):
            self.check(stage, "fff0000")

    def test_modified_files(self):
        stage = self.unpacked()
        self.check(stage)
        for name, message in [("LICENSE", "not the file of this build: LICENSE"), (EXE, "does not match the package")]:
            original = (stage / name).read_bytes()
            write(stage / name, original + b"x")
            with self.subTest(name), self.assertRaisesRegex(make_sbom.SbomError, message):
                self.check(stage)
            write(stage / name, original)

    def test_wrong_programs_stop(self):
        cases = [(EXE, b"not a program " + COMMIT.encode(), "not a 64-bit Windows program"),
                 (VST3, program() + b"SQN-DEV-TOOLS-MARKER", "developer test window"),
                 ("VST3/Sine Qua Non.vst3/Contents/Resources/moduleinfo.json", b"{}", "class id")]
        for name, data, message in cases:
            original = (self.artefacts / name).read_bytes()
            write(self.artefacts / name, data)
            with self.subTest(name), self.assertRaisesRegex(make_sbom.SbomError, message):
                self.package()
            write(self.artefacts / name, original)


if __name__ == "__main__":
    unittest.main()
