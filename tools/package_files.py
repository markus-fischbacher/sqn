#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""What every distributed SQN package carries besides the programs, for the Mac and the Windows package. Standard library only.

  package_files.py assemble --platform P --juce DIR --commit ID --stage DIR --binary FILE ... [--note TEXT]
      writes LICENSE, THIRD_PARTY_LICENSES.md, CHANGELOG.md, README.txt, SOURCE.txt, licenses/ and SBOM.spdx.json into the stage
  package_files.py check    (same arguments)
      fails if one of these is missing or differs from what this commit and these programs give
  package_files.py windows --build DIR --out DIR [--note TEXT] [--require-clean]
      the whole Windows package from a finished Release build: ZIP, its SHA-256 and the bill of materials next to it
      (the Mac one is made by tools/package-mac.sh, which signs and zips with Mac tools)
"""
import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))  # "python -I" leaves the script's folder out
import make_sbom  # noqa: E402
from make_sbom import REPO_URL, JUCE_URL, SbomError, need  # noqa: E402

PRODUCT = "Sine Qua Non"
SBOM = "SBOM.spdx.json"
# FROZEN (cmake/SqnIds.cmake), written out again here on purpose: a changed id must not pass. This is how moduleinfo.json writes it on
# Windows: the same 16 bytes as 88E586DB48B54D1D94430BCE040AB9E8 on the Mac, with the first three groups in COM byte order.
VST3_CID_WINDOWS = "DB86E588B5481D4D94430BCE040AB9E8"

# Name in the package -> file below JUCE's modules/ (JUCE.md is JUCE's own licence, one level up).
_PNG = "juce_graphics/image_formats"
_PLUTO = "juce_graphics/drawables/lunasvg/plutovg"
_CODECS = "juce_audio_formats/codecs"
_FORMATS = "juce_audio_processors_headless/format_types"
JUCE_TEXTS = {
    "JUCE.md": "../LICENSE.md",
    "VST3-SDK.txt": f"{_FORMATS}/VST3_SDK/LICENSE.txt",
    "AudioUnitSDK.txt": "juce_audio_plugin_client/AU/AudioUnitSDK/LICENSE.txt",
    "zlib.txt": "juce_core/zip/zlib/LICENSE",
    "HarfBuzz.txt": "juce_graphics/fonts/harfbuzz/COPYING",
    "SheenBidi.txt": "juce_graphics/unicode/sheenbidi/LICENSE",
    "LunaSVG.txt": "juce_graphics/drawables/lunasvg/LICENSE",
    "PlutoVG.txt": f"{_PLUTO}/LICENSE",
    "FreeType-FTL.txt": f"{_PLUTO}/source/FTL.TXT",
    "libpng.txt": f"{_PNG}/pnglib/LICENSE",
    "libjpeg-IJG.txt": f"{_PNG}/jpglib/README",
    "libwebp.txt": f"{_PNG}/libwebp/COPYING",
    "libwebp-PATENTS.txt": f"{_PNG}/libwebp/PATENTS",
    "FLAC.txt": f"{_CODECS}/flac/Flac Licence.txt",
    "libogg.txt": f"{_CODECS}/ogg/COPYING",
    "libvorbis.txt": f"{_CODECS}/vorbis/COPYING",
    "opus.txt": f"{_CODECS}/opus/opus/COPYING",
    "opus-patents.txt": f"{_CODECS}/opus/opus/LICENSE_PLEASE_READ.txt",
    "opusfile.txt": f"{_CODECS}/opus/opusfile/COPYING",
    "libopusenc.txt": f"{_CODECS}/opus/libopusenc/COPYING",
}
# Two licences live inside source files: name -> (file below modules/, first line of the text or None, last line or None).
EXCERPTS = {
    "stb.txt": (f"{_PLUTO}/source/plutovg-stb-truetype.h", b"This software is available under 2 licenses", None),
    "PreSonus-extensions.txt": (f"{_FORMATS}/pslextensions/ipslcontextinfo.h", None, b"owner of the underlying technology"),
}


def excerpt(path, first, last):
    lines = path.read_bytes().splitlines(keepends=True)
    start = 0
    if first:
        start = next((i for i, line in enumerate(lines) if first in line), None)
        need(start is not None, f"licence text not found in {path.name}")
    end = len(lines)
    if last:
        end = next((i + 1 for i, line in enumerate(lines) if i > start and last in line), None)
        need(end is not None, f"end of the licence text not found in {path.name}")
    text = b"".join(lines[start:end])
    return text if text.endswith(b"\n") else text + b"\n"


def documents(root, platform, juce, commit, note=None):
    """{name in the package: content} of every text file; raises if a source is missing or empty."""
    root, modules = Path(root), Path(juce) / "modules"
    tag = re.search(r"^ *GIT_TAG ([0-9.]+)$", make_sbom.read(root / "CMakeLists.txt"), re.M)
    need(tag, "no JUCE tag in CMakeLists.txt")
    source = (f"Source code of this build (AGPL-3.0-only):\n{REPO_URL}  commit {commit}\n"
              f"JUCE: {JUCE_URL}  tag {tag.group(1)}\n")
    if note:
        source += note + "\n"
    files = {name: (root / name).read_bytes() for name in ("LICENSE", "THIRD_PARTY_LICENSES.md", "CHANGELOG.md")}
    files["README.txt"] = (root / "packaging" / platform / "README.txt").read_bytes()
    files["SOURCE.txt"] = source.encode("utf-8")

    skipped = {f for part in make_sbom.NOT_ON.get(platform, ()) for f in make_sbom.PARTS[part][1]}
    for name, where in JUCE_TEXTS.items():
        if name not in skipped:
            path = modules / where if where != "../LICENSE.md" else Path(juce) / "LICENSE.md"
            need(path.is_file(), f"licence text missing in the JUCE sources: {where}")
            files["licenses/" + name] = path.read_bytes()
    for name, (where, first, last) in EXCERPTS.items():
        files["licenses/" + name] = excerpt(modules / where, first, last)
    fonts = sorted((root / "src/plugin/fonts/licenses").glob("OFL-*.txt"))
    need(len(fonts) == 5, f"expected 5 font licences, found {len(fonts)}")
    for font in fonts:
        files["licenses/font-" + font.name] = font.read_bytes()

    empty = [name for name, data in files.items() if not data]
    need(not empty, "empty: " + ", ".join(empty))
    return files


def bill(root, platform, juce, commit, stage, binaries):
    need(binaries, "no program given")
    for binary in binaries:
        need(Path(binary).is_file(), f"program missing in the package: {binary}")
        # The build writes its commit into the programs: another commit here means a stale or foreign build.
        need(commit.removesuffix("-dirty").encode() in Path(binary).read_bytes(), f"not built from commit {commit}: {binary}")
    return make_sbom.build(root, juce, commit, binaries, stage, platform=platform)


def assemble(root, platform, juce, commit, stage, binaries, note=None):
    stage = Path(stage)
    for name, data in documents(root, platform, juce, commit, note).items():
        target = stage / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    document = bill(root, platform, juce, commit, stage, binaries)
    (stage / SBOM).write_bytes((json.dumps(document, indent=2, ensure_ascii=False) + "\n").encode("utf-8"))


def check(root, platform, juce, commit, stage, binaries, note=None):
    stage = Path(stage)
    for name, data in documents(root, platform, juce, commit, note).items():
        need((stage / name).is_file(), f"missing in the package: {name}")
        need((stage / name).read_bytes() == data, f"not the file of this build: {name}")
    need((stage / SBOM).is_file(), f"missing in the package: {SBOM}")
    need(json.loads((stage / SBOM).read_bytes()) == bill(root, platform, juce, commit, stage, binaries),
         f"{SBOM} does not match the package (a program changed, or it was made for another commit)")


def check_windows_programs(stage, binaries):
    for binary in binaries:
        data = Path(binary).read_bytes()
        pe = struct.unpack_from("<I", data, 0x3C)[0] if data[:2] == b"MZ" and len(data) >= 0x40 else 0
        need(pe and data[pe:pe + 6] == b"PE\0\0\x64\x86", f"not a 64-bit Windows program: {binary}")
        home = str(Path.home())
        need(all(h.encode() + s not in data for h, s in ((home, b"\\"), (home.replace("\\", "/"), b"/"))),
             f"a path of this computer's user is inside {binary}")
    info = stage / "VST3" / f"{PRODUCT}.vst3" / "Contents/Resources/moduleinfo.json"
    need(info.is_file() and f'"CID": "{VST3_CID_WINDOWS}"' in info.read_text(encoding="utf-8"), "VST3 class id changed or moduleinfo.json missing")
    scan = subprocess.run([sys.executable, "-I", str(Path(__file__).resolve().parent / "check_dev_tools_absent.py"),
                           "--expect-absent", str(stage / "VST3"), str(stage / "Standalone")], capture_output=True, text=True)
    need(scan.returncode == 0, scan.stderr.strip())


def windows(root, build, out, commit, note=None):
    """Makes the ZIP and checks what a tester really gets: the unpacked ZIP. Returns the ZIP's path."""
    build, out = Path(build), Path(out)
    cache = dict(re.findall(r"^(\w+):\w+=(.*?)\r?$", make_sbom.read(build / "CMakeCache.txt"), re.M))
    need(cache.get("SQN_DEV_TOOLS") == "OFF", "SQN_DEV_TOOLS is not OFF")
    version, juce = cache.get("CMAKE_PROJECT_VERSION"), cache.get("JUCE_SOURCE_DIR")
    need(version and juce and (Path(juce) / "modules").is_dir(), "no version or JUCE source folder in the CMake cache")
    name = f"SQN-{version}-{commit}-windows-x64"
    programs = [f"Standalone/{PRODUCT}.exe", f"VST3/{PRODUCT}.vst3/Contents/x86_64-win/{PRODUCT}.vst3"]
    artefacts = build / "src/plugin/sqn_plugin_artefacts/Release"
    for program in programs:
        need((artefacts / program).is_file(), f"not built: {program}")

    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        stage = Path(work) / "stage" / name
        for folder in ("Standalone", "VST3"):
            # without what only the linker needs
            shutil.copytree(artefacts / folder, stage / folder, ignore=shutil.ignore_patterns("*.lib", "*.exp", "*.pdb", "*.ilk"))
        assemble(root, "windows", juce, commit, stage, [stage / p for p in programs], note)

        archive = out / f"{name}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
            for path in sorted(stage.rglob("*")):
                if path.is_file():
                    z.write(path, f"{name}/{path.relative_to(stage).as_posix()}")
        unpacked = Path(work) / "unpacked"
        with zipfile.ZipFile(archive) as z:
            z.extractall(unpacked)
        got = unpacked / name
        check(root, "windows", juce, commit, got, [got / p for p in programs], note)
        check_windows_programs(got, [got / p for p in programs])

        shutil.copyfile(got / SBOM, out / f"{name}.spdx.json")
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        (out / f"{name}.zip.sha256").write_bytes(f"{digest}  {name}.zip\n".encode())  # the format of shasum -c
    return archive


def commit_of(root):
    commit = make_sbom.git(root, "rev-parse", "--short", "HEAD")
    need(commit, "no git commit")
    return commit + ("-dirty" if make_sbom.git(root, "status", "--porcelain", "--untracked-files=no") else "")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    modes = parser.add_subparsers(dest="mode", required=True)
    for mode in ("assemble", "check"):
        p = modes.add_parser(mode)
        p.add_argument("--platform", required=True, choices=["mac", "windows"])
        for option in ("--juce", "--commit", "--stage"):
            p.add_argument(option, required=True)
        p.add_argument("--binary", action="append", default=[])
        p.add_argument("--note")
    p = modes.add_parser("windows")
    p.add_argument("--build", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--note")
    p.add_argument("--require-clean", action="store_true")
    args = parser.parse_args(argv)
    try:
        if args.mode == "windows":
            commit = commit_of(ROOT)
            if commit.endswith("-dirty"):
                need(not args.require_clean, "uncommitted changes in the source tree")
                print("package_files: WARNING: uncommitted changes, do not give this package to anyone", file=sys.stderr)
            archive = windows(ROOT, args.build, args.out, commit, args.note)
            with zipfile.ZipFile(archive) as z:
                print("\n".join(z.namelist()))
            print(f"package: {archive}")
            print(Path(f"{archive}.sha256").read_text(), end="")
        else:
            run = assemble if args.mode == "assemble" else check
            run(ROOT, args.platform, args.juce, args.commit, args.stage, args.binary, args.note)
    except (SbomError, OSError, ValueError, KeyError, struct.error, zipfile.BadZipFile) as error:
        print(f"package_files: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
