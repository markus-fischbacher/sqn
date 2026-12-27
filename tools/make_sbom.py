#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Writes the bill of materials (SBOM, SPDX 2.3 JSON) of one SQN build. Standard library only.

It invents nothing: versions and licences are read from THIRD_PARTY_LICENSES.md and checked against what the build pins (JUCE tag,
font files, and with --juce JUCE's own inventory JUCE.spdx.json). Any disagreement stops with an error.

  make_sbom.py                                        check only, prints nothing but errors
  make_sbom.py --juce DIR --out FILE [--commit ID] [--binary FILE ...] [--package DIR] [--platform windows]

--binary   a shipped executable, listed with its hashes (inside --package: with its path there)
--package  the assembled package folder; every part's licence text must be in its licenses/ folder
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

REPO_URL = "https://github.com/markus-fischbacher/sqn"
JUCE_URL = "https://github.com/juce-framework/JUCE"

# Component name in THIRD_PARTY_LICENSES.md -> (name in JUCE.spdx.json or None, licence files in the package).
PARTS = {
    "VST3 SDK (Steinberg)": ("VST3 SDK", ["VST3-SDK.txt"]),
    "AudioUnitSDK (Apple; AU)": ("AudioUnitSDK", ["AudioUnitSDK.txt"]),
    "PreSonus plug-in extensions (headers)": ("pslextensions", ["PreSonus-extensions.txt"]),
    "zlib": ("zlib", ["zlib.txt"]),
    "HarfBuzz": ("HarfBuzz", ["HarfBuzz.txt"]),
    "SheenBidi": ("SheenBidi", ["SheenBidi.txt"]),
    "LunaSVG": ("LunaSVG", ["LunaSVG.txt"]),
    "PlutoVG": ("PlutoVG", ["PlutoVG.txt"]),
    "FreeType rasterizer and math files inside PlutoVG": (None, ["FreeType-FTL.txt"]),
    "stb_image, stb_image_write, stb_truetype inside PlutoVG": (None, ["stb.txt"]),
    "libpng": ("libpng", ["libpng.txt"]),
    "libjpeg (Independent JPEG Group)": ("jpeglib", ["libjpeg-IJG.txt"]),
    "libwebp": ("libwebp", ["libwebp.txt", "libwebp-PATENTS.txt"]),
    "FLAC": ("FLAC", ["FLAC.txt"]),
    "libogg": ("libogg", ["libogg.txt"]),
    "libvorbis": ("libvorbis", ["libvorbis.txt"]),
    "Opus": ("Opus", ["opus.txt", "opus-patents.txt"]),
    "opusfile": ("opusfile", ["opusfile.txt"]),
    "libopusenc": ("libopusenc", ["libopusenc.txt"]),
}
# Parts a platform's programs do not contain (AU exists only on the Mac).
NOT_ON = {"windows": {"AudioUnitSDK (Apple; AU)"}}
# The "Licence" column -> SPDX expression (a text in backticks, "SPDX `X`", wins).
LICENCES = {
    "MIT": "MIT",
    "Apache-2.0": "Apache-2.0",
    "Zlib": "Zlib",
    "IJG": "IJG",
    "BSD-3-Clause": "BSD-3-Clause",
    "BSD-3-Clause, patent grant": "BSD-3-Clause",
    "FreeType License (FTL)": "FTL",
    "MIT or public domain": "MIT OR Unlicense",
    "PNG Reference Library License 2": "libpng-2.0",
    "public domain (statement in each header)": "LicenseRef-Public-Domain",
}
# In JUCE's inventory, but not built into SQN (THIRD_PARTY_LICENSES.md says so). A part that a new JUCE adds is in neither list and
# stops the script, so somebody has to look at it.
NOT_BUILT = {
    "LV2", "lilv", "serd", "sord", "sratom", "AAX SDK", "ASIO SDK", "Oboe", "Box2D", "Box2D testbed", "CHOC", "QuickJS",
    "OpenGL registry headers", "Chromium cubic_bezier", "reaper-sdk", "Projucer icons", "Gradle wrapper",
    "examples", "extras", "build-system", "@juce-framework/webview",
}


class SbomError(Exception):
    pass


def need(condition, message):
    if not condition:
        raise SbomError(message)


def read(path):
    return Path(path).read_text(encoding="utf-8")


def find(pattern, text, what):
    m = re.search(pattern, text, re.M)
    need(m, f"not found: {what}")
    return m.group(1)


def table(markdown, first_column):
    """The rows of the markdown table whose first header cell is first_column."""
    rows, inside = [], False
    for line in markdown.splitlines():
        cells = [c.strip() for c in line.strip().strip("|").split("|")] if line.startswith("|") else None
        if cells and cells[0] == first_column:
            inside = True
        elif inside and cells:
            if not set(cells[0]) <= set("-: "):
                rows.append(cells)
        elif inside:
            break
    need(rows, f"THIRD_PARTY_LICENSES.md: no table starting with '{first_column}'")
    return rows


def font_version(path):
    """The version string of a TrueType font (name table, ID 5, Windows platform)."""
    data = Path(path).read_bytes()
    for i in range(struct.unpack_from(">H", data, 4)[0]):
        tag, _, offset, _ = struct.unpack_from(">4sIII", data, 12 + 16 * i)
        if tag != b"name":
            continue
        _, count, strings = struct.unpack_from(">HHH", data, offset)
        for j in range(count):
            platform, _, _, name_id, length, start = struct.unpack_from(">6H", data, offset + 6 + 12 * j)
            if platform == 3 and name_id == 5:
                raw = data[offset + strings + start:offset + strings + start + length]
                return find(r"Version\s+([0-9.]+)", raw.decode("utf-16-be"), f"version in {Path(path).name}")
    raise SbomError(f"no version in {Path(path).name}")


def norm_version(version):
    return re.sub(r"(\.0)+$", "", version)


def spdx_id(name):
    return "SPDXRef-" + re.sub(r"[^A-Za-z0-9.-]+", "-", name).strip("-")


def file_entry(path, name, licence):
    data = Path(path).read_bytes()
    return {
        "SPDXID": spdx_id("File-" + name),
        "fileName": "./" + name,
        "checksums": [{"algorithm": "SHA1", "checksumValue": hashlib.sha1(data).hexdigest()},
                      {"algorithm": "SHA256", "checksumValue": hashlib.sha256(data).hexdigest()}],
        "licenseConcluded": licence,
    }


def package(name, version, licence, location, **extra):
    entry = {"SPDXID": spdx_id(name), "name": name, "downloadLocation": location, "filesAnalyzed": False,
             "licenseConcluded": licence, "licenseDeclared": licence, "copyrightText": "NOASSERTION"}
    if version:
        entry["versionInfo"] = version
    entry.update(extra)
    return entry


def with_files(entry, files, licence):
    codes = sorted(f["checksums"][0]["checksumValue"] for f in files)
    entry.update(filesAnalyzed=True, hasFiles=[f["SPDXID"] for f in files], licenseInfoFromFiles=[licence],
                 packageVerificationCode={"packageVerificationCodeValue": hashlib.sha1("".join(codes).encode()).hexdigest()})


def build(root, juce=None, commit=None, binaries=(), package_dir=None, created=None, platform=None):
    """Returns the SPDX document as a dict; raises SbomError on any disagreement."""
    root = Path(root)
    notice = read(root / "THIRD_PARTY_LICENSES.md")
    cmake = read(root / "CMakeLists.txt")

    sqn_version = find(r"^set\(SQN_VERSION\s+([0-9.]+)\)", read(root / "cmake/SqnVersion.cmake"), "SQN_VERSION")
    juce_version = find(r"^\s*GIT_TAG\s+([0-9.]+)\s*$", cmake, "the JUCE tag in CMakeLists.txt")
    need(find(r"^## Shipped: JUCE ([0-9.]+)", notice, "the JUCE heading in THIRD_PARTY_LICENSES.md") == juce_version,
         f"THIRD_PARTY_LICENSES.md does not name the pinned JUCE {juce_version}")
    workflow = root / ".github/workflows/build.yml"
    for tag in re.findall(r"^\s*JUCE_TAG:\s*'([^']+)'", read(workflow), re.M):
        need(tag == juce_version, f"build.yml pins JUCE {tag}, CMakeLists.txt {juce_version}")

    rows = table(notice, "Component")
    need({r[0] for r in rows} == set(PARTS), "THIRD_PARTY_LICENSES.md and PARTS in tools/make_sbom.py name different components: "
         + ", ".join(sorted({r[0] for r in rows} ^ set(PARTS))))

    inventory = None
    juce_location = f"git+{JUCE_URL}.git@{juce_version}"
    if juce:
        juce = Path(juce)
        inventory = {p["name"]: p for p in json.loads(read(juce / "JUCE.spdx.json"))["packages"]}
        need(inventory["JUCE"]["versionInfo"] == juce_version, f"the JUCE sources are {inventory['JUCE']['versionInfo']}, not {juce_version}")
        mine = {p[0] for p in PARTS.values() if p[0]}
        unknown = [n for n in inventory if n != "JUCE" and not n.startswith("juce_") and n not in mine and n not in NOT_BUILT]
        need(not unknown, "JUCE carries parts nobody has looked at: " + ", ".join(unknown))
        # Only JUCE's own clone: git would otherwise walk up into the repository around it.
        if (juce / ".git").exists():
            juce_commit = git(juce, "rev-parse", "HEAD")
            if juce_commit:
                juce_location = f"git+{JUCE_URL}.git@{juce_commit}"

    commit = commit or git(root, "rev-parse", "--short", "HEAD") or "unknown"
    created = created or commit_time(root)
    agpl = "AGPL-3.0-only"
    sqn = package("Sine Qua Non", sqn_version, agpl, f"git+{REPO_URL}.git@{commit.removesuffix('-dirty')}",
                  sourceInfo=f"built from commit {commit}")
    juce_package = package("JUCE", juce_version, agpl, juce_location,
                           comment="Offered under AGPL-3.0-only or the commercial JUCE licence; SQN uses the AGPL.",
                           externalRefs=[{"referenceCategory": "PACKAGE-MANAGER", "referenceType": "purl",
                                          "referenceLocator": f"pkg:github/juce-framework/JUCE@{juce_version}"}])
    packages, files, relations, texts = [sqn, juce_package], [], [], []

    def relate(a, kind, b):
        relations.append({"spdxElementId": a, "relationshipType": kind, "relatedSpdxElement": b})

    relate("SPDXRef-DOCUMENT", "DESCRIBES", sqn["SPDXID"])
    relate(sqn["SPDXID"], "STATIC_LINK", juce_package["SPDXID"])

    for name, version, licence_text, _ in rows:
        if name in NOT_ON.get(platform, ()):
            continue
        juce_name, licence_files = PARTS[name]
        m = re.search(r"SPDX `([^`]+)`", licence_text)
        licence = m.group(1) if m else LICENCES.get(licence_text)
        need(licence, f"{name}: unknown licence text '{licence_text}', add it to LICENCES in tools/make_sbom.py")
        if inventory and juce_name:
            theirs = inventory.get(juce_name)
            need(theirs, f"{name}: not in JUCE.spdx.json any more")
            want = theirs.get("versionInfo", "NOASSERTION")
            have = "NOASSERTION" if version == "no version" else version
            need(norm_version(have) == norm_version(want), f"{name}: THIRD_PARTY_LICENSES.md says {version}, JUCE says {want}")
            need(theirs.get("licenseConcluded") == licence, f"{name}: licence {licence} here, {theirs.get('licenseConcluded')} in JUCE")
        location = (inventory or {}).get(juce_name, {}).get("downloadLocation", "NOASSERTION")
        shown = version if re.match(r"\d", version) else None
        part = package(name, shown, licence, location, sourceInfo=f"as bundled with JUCE {juce_version}",
                       comment="licence text: " + ", ".join("licenses/" + f for f in licence_files))
        packages.append(part)
        relate(juce_package["SPDXID"], "CONTAINS", part["SPDXID"])
        texts += licence_files

    fonts_dir = root / "src/plugin/fonts"
    listed = set()
    for name, _, version, copyright_line, source in table(notice, "Font"):
        key = name.replace(" ", "")
        ttfs = sorted(fonts_dir.glob(f"{key}-*.ttf"))
        need(ttfs, f"font {name}: no file in src/plugin/fonts")
        need((fonts_dir / "licenses" / f"OFL-{key}.txt").is_file(), f"font {name}: no licence text")
        texts.append(f"font-OFL-{key}.txt")
        entries = []
        for ttf in ttfs:
            need(font_version(ttf) == version, f"{ttf.name}: version {font_version(ttf)}, THIRD_PARTY_LICENSES.md says {version}")
            entries.append(file_entry(ttf, "fonts/" + ttf.name, "OFL-1.1"))
            listed.add(ttf.name)
        url = re.search(r"<([^>]+)>", source)
        font = package(name, version, "OFL-1.1", url.group(1) if url else "NOASSERTION",
                       comment=f"licence text: licenses/font-OFL-{key}.txt")
        font["copyrightText"] = copyright_line
        with_files(font, entries, "OFL-1.1")
        packages.append(font)
        files += entries
        relate(sqn["SPDXID"], "CONTAINS", font["SPDXID"])
    extra = {p.name for p in fonts_dir.glob("*.ttf")} - listed
    need(not extra, "fonts that THIRD_PARTY_LICENSES.md does not list: " + ", ".join(sorted(extra)))

    if binaries:
        entries = []
        for binary in binaries:
            path = Path(binary)
            name = path.resolve().relative_to(Path(package_dir).resolve()).as_posix() if package_dir else path.name
            entries.append(file_entry(path, name, agpl))
        with_files(sqn, entries, agpl)
        files += entries

    if package_dir:
        missing = [t for t in texts if not (Path(package_dir) / "licenses" / t).is_file()]
        need(not missing, "licence text missing in the package: " + ", ".join(missing))

    return {
        "spdxVersion": "SPDX-2.3",
        "dataLicense": "CC0-1.0",
        "SPDXID": "SPDXRef-DOCUMENT",
        "name": f"Sine Qua Non {sqn_version} ({commit})",
        "documentNamespace": f"{REPO_URL}/sbom/{sqn_version}-{commit}",
        "creationInfo": {"created": created, "creators": ["Tool: sqn-tools/make_sbom.py"]},
        "packages": packages,
        "files": files,
        "relationships": relations,
        "hasExtractedLicensingInfos": [{"licenseId": "LicenseRef-Public-Domain",
                                        "extractedText": "Public domain, as stated in each header; see licenses/PreSonus-extensions.txt."}],
    }


def git(folder, *args):
    try:
        return subprocess.run(["git", "-C", str(folder), *args], capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return ""


def commit_time(root):
    """The time of the commit (same build, same file), else now."""
    stamp = os.environ.get("SOURCE_DATE_EPOCH") or git(root, "log", "-1", "--format=%ct")
    when = datetime.datetime.fromtimestamp(int(stamp), datetime.timezone.utc) if stamp else datetime.datetime.now(datetime.timezone.utc)
    return when.strftime("%Y-%m-%dT%H:%M:%SZ")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--root", default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--juce")
    parser.add_argument("--commit")
    parser.add_argument("--binary", action="append", default=[])
    parser.add_argument("--package")
    parser.add_argument("--out")
    parser.add_argument("--platform", choices=["mac", "windows"])
    args = parser.parse_args(argv)
    try:
        document = build(args.root, args.juce, args.commit, args.binary, args.package, platform=args.platform)
    except (SbomError, OSError, ValueError, KeyError) as error:
        print(f"make_sbom: {error}", file=sys.stderr)
        return 1
    if args.out:
        Path(args.out).write_text(json.dumps(document, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
