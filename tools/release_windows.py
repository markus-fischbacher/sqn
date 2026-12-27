#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds the Windows preview for a release: Release without developer tools, the package of tools/package_files.py, and the debug
symbols (PDB) as a ZIP of their own. Runs on Windows with Visual Studio. Installs and uploads nothing.

  release_windows.py [--build DIR] [--out DIR] [--jobs N]
"""
import argparse
import hashlib
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # "python -I" leaves the script's folder out
import package_files  # noqa: E402

ROOT = package_files.ROOT
PRODUCT = package_files.PRODUCT
# The same optimisation as a plain Release build, plus PDBs. /PDBALTPATH: only the file name of the PDB goes into the program, not the
# folder of the build computer. /OPT: /DEBUG would otherwise switch the linker's size optimisations off.
COMPILE = "/O2 /Ob2 /DNDEBUG /Zi"
LINK = "/DEBUG /OPT:REF /OPT:ICF /INCREMENTAL:NO /PDBALTPATH:%_PDB%"
PROGRAMS = (f"Standalone/{PRODUCT}.exe", f"VST3/{PRODUCT}.vst3/Contents/x86_64-win/{PRODUCT}.vst3")


def configure_command(build):
    command = ["cmake", "-S", str(ROOT), "-B", str(build), "-A", "x64", "-DSQN_DEV_TOOLS=OFF"]
    command += [f"-DCMAKE_{lang}_FLAGS_RELEASE={COMPILE}" for lang in ("C", "CXX")]
    command += [f"-DCMAKE_{kind}_LINKER_FLAGS_RELEASE={LINK}" for kind in ("EXE", "SHARED", "MODULE")]
    return command


def symbols(build, archive_path):
    """Zips the PDB of each shipped program (it lies next to the program) and writes the ZIP's SHA-256."""
    artefacts = Path(build) / "src/plugin/sqn_plugin_artefacts/Release"
    pdbs = [(artefacts / program).with_suffix(".pdb") for program in PROGRAMS]
    for pdb in pdbs:
        package_files.need(pdb.is_file(), f"no debug symbols: {pdb}")
    with zipfile.ZipFile(archive_path, "w", zipfile.ZIP_DEFLATED) as z:
        for pdb, program in zip(pdbs, PROGRAMS):
            z.write(pdb, f"{program.split('/')[0]}/{pdb.name}")
    digest = hashlib.sha256(Path(archive_path).read_bytes()).hexdigest()
    Path(f"{archive_path}.sha256").write_bytes(f"{digest}  {Path(archive_path).name}\n".encode())


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", default=ROOT / "build/release")
    parser.add_argument("--out", default=ROOT / "dist")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args(argv)
    try:
        subprocess.run(configure_command(args.build), check=True)
        subprocess.run(["cmake", "--build", str(args.build), "--config", "Release", "--parallel", str(args.jobs),
                        "--target", "sqn_plugin_VST3", "sqn_plugin_Standalone", "--", "-verbosity:minimal"], check=True)
        commit = package_files.commit_of(ROOT)
        package_files.need(not commit.endswith("-dirty"), "uncommitted changes in the source tree")
        archive = package_files.windows(ROOT, args.build, args.out, commit)
        symbols(args.build, archive.with_name(archive.stem + "-symbols.zip"))
    except (package_files.SbomError, OSError, subprocess.CalledProcessError) as error:
        print(f"release_windows: {error}", file=sys.stderr)
        return 1
    print(f"package: {archive}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
