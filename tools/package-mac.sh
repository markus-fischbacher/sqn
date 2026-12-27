#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Builds the Mac beta package locally: Release without developer tools, VST3 + AU + app (arm64, ad-hoc signed), licence texts and
# install note, change list and bill of materials, as a ZIP with its SHA-256 and the bill of materials next to it.
# The shipped programs carry no symbols; the debug symbols (dSYM) of exactly this build are a ZIP of their own (…-symbols.zip),
# keep it: without it a crash report of this version cannot be read.
# Installs nothing, uploads nothing, creates no tag.
#
# Usage: tools/package-mac.sh [out-dir]          (default: <repo>/dist)
#   SQN_BUILD_DIR  build folder of its own (default <repo>/build/package)
#   SQN_JOBS       parallel build jobs (default 3)
#   SQN_JUCE_DIR   an already fetched JUCE source folder (default: CMake downloads it)
set -euo pipefail

repo=$(cd "$(dirname "$0")/.." && pwd)
build=${SQN_BUILD_DIR:-$repo/build/package}
out=${1:-$repo/dist}
product="Sine Qua Non"
fail() { echo "package-mac: $*" >&2; exit 1; }

# ---- build
args=(-DCMAKE_BUILD_TYPE=Release -DSQN_DEV_TOOLS=OFF)
[[ -n "${SQN_JUCE_DIR:-}" ]] && args+=("-DFETCHCONTENT_SOURCE_DIR_JUCE=$SQN_JUCE_DIR")
# The same optimisation as a plain Release build, plus line tables for the symbol files (function names and lines, enough to read a crash report). The maps keep the folders of this
# computer out of them.
flags="-O3 -DNDEBUG -gline-tables-only -fdebug-prefix-map=$repo=sqn"
[[ -n "${SQN_JUCE_DIR:-}" ]] && flags+=" -fdebug-prefix-map=$SQN_JUCE_DIR=juce"
for lang in C CXX OBJC OBJCXX; do args+=("-DCMAKE_${lang}_FLAGS_RELEASE=$flags"); done
cmake -S "$repo" -B "$build" -G Ninja "${args[@]}"
cmake --build "$build" -j "${SQN_JOBS:-3}" --target sqn_plugin_VST3 sqn_plugin_AU sqn_plugin_Standalone
cache() { sed -n "s/^$1:[A-Z]*=//p" "$build/CMakeCache.txt"; }
[[ "$(cache SQN_DEV_TOOLS)" == OFF ]] || fail "SQN_DEV_TOOLS is not OFF"
version=$(cache CMAKE_PROJECT_VERSION)
juce=$(cache JUCE_SOURCE_DIR)
[[ -n "$version" && -d "$juce/modules" ]] || fail "no version or JUCE source folder in the CMake cache"
commit=$(git -C "$repo" rev-parse --short HEAD)
if [[ -n "$(git -C "$repo" status --porcelain --untracked-files=no)" ]]; then
    commit+="-dirty"
    echo "package-mac: WARNING: uncommitted changes, do not give this package to anyone" >&2
fi
name="SQN-$version-$commit-mac-arm64"

# ---- assemble (the signatures are inside the bundles, ditto copies them whole)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
stage="$work/$name"
mkdir -p "$stage"
art="$build/src/plugin/sqn_plugin_artefacts/Release"
ditto "$art/VST3/$product.vst3" "$stage/$product.vst3"
ditto "$art/AU/$product.component" "$stage/$product.component"
ditto "$art/Standalone/$product.app" "$stage/$product.app"

# Symbols out: first into dSYM files (dsymutil reads the object files of the build folder), then strip, then sign again, because
# stripping breaks the signature. -S -x keeps the exported functions, which the hosts load.
symbols="$work/$name-symbols"
mkdir -p "$symbols"
uuid() { dwarfdump --uuid "$1" | awk '{ print $2 }'; }
for b in "$product.vst3" "$product.component" "$product.app"; do
    bin="$stage/$b/Contents/MacOS/$product"
    dsymutil "$bin" -o "$symbols/$b.dSYM"
    strip -S -x "$bin"
    codesign --force --sign - --timestamp=none "$stage/$b"
    [[ -n "$(uuid "$bin")" && "$(uuid "$bin")" == "$(uuid "$symbols/$b.dSYM")" ]] || fail "symbols do not belong to the program: $b"
    [[ "$(dwarfdump --debug-info "$symbols/$b.dSYM" | grep -c -m1 DW_TAG_subprogram)" == 1 ]] || fail "no debug information: $b.dSYM"
    [[ "$(nm -ap "$bin" | grep -c ' OSO ')" == 0 ]] || fail "debug map left in the program: $b"
done

# LICENSE, licence texts, install note, change list, SOURCE.txt and the bill of materials (SPDX), the same for every platform:
# tools/package_files.py. It stops on a missing part. A copy of the bill of materials lies next to the ZIP.
programs() {  # <folder of the package>: sets "binaries" to the arguments for the three programs
    binaries=()
    for b in "$1/$product.vst3" "$1/$product.component" "$1/$product.app"; do binaries+=(--binary "$b/Contents/MacOS/$product"); done
}
files() { python3 -I "$repo/tools/package_files.py" "$1" --platform mac --juce "$juce" --commit "$commit" --stage "$2" "${binaries[@]}"; }
programs "$stage"
files assemble "$stage"

# ---- zip, then check what a tester really gets: the unpacked ZIP
mkdir -p "$out"
zip="$out/$name.zip"
rm -f "$zip" "$zip.sha256"
# Without extended attributes: ditto would add "._" files for them, and an unzip tool that keeps those as files breaks the signatures.
ditto -c -k --norsrc --noextattr --noqtn --keepParent "$stage" "$zip"
[[ "$(unzip -Z1 "$zip")" != */._* ]] || fail "the ZIP holds AppleDouble (._) files"
mkdir "$work/unpacked"
ditto -x -k "$zip" "$work/unpacked"
got="$work/unpacked/$name"

programs "$got"
files check "$got"  # every file is there and is the one of this build, the bill of materials matches the unpacked programs

plist() { /usr/libexec/PlistBuddy -c "Print :$2" "$1/Contents/Info.plist"; }
for b in "$got/$product.vst3" "$got/$product.component" "$got/$product.app"; do
    bin="$b/Contents/MacOS/$(plist "$b" CFBundleExecutable)"
    codesign --verify --deep --strict "$b" || fail "broken signature: $b"
    # not through a pipe into grep -q: it stops reading early, codesign then dies of SIGPIPE and pipefail reports a failure
    [[ "$(codesign -dv "$b" 2>&1)" == *$'\nSignature=adhoc\n'* ]] || fail "not ad-hoc signed: $b"
    [[ "$(lipo -archs "$bin")" == arm64 ]] || fail "not arm64 only: $b"
    [[ "$(vtool -show-build "$bin" | awk '$1 == "minos" { print $2 }')" == 11.0 ]] || fail "minimum macOS is not 11.0: $b"
    # FROZEN ids (cmake/SqnIds.cmake), written out again here on purpose: a changed id must not pass.
    [[ "$(plist "$b" CFBundleIdentifier)" == com.klirrwerk.sqn ]] || fail "bundle id changed: $b"
    ! grep -r -a -q -F "$HOME/" "$b" || fail "a path of this computer's user is inside $b"
done
au="$got/$product.component"
[[ "$(plist "$au" AudioComponents:0:type) $(plist "$au" AudioComponents:0:manufacturer) $(plist "$au" AudioComponents:0:subtype)" == "aumu Klrw Sqn1" ]] || fail "AU codes changed"
grep -q '"CID": "88E586DB48B54D1D94430BCE040AB9E8"' "$got/$product.vst3/Contents/Resources/moduleinfo.json" || fail "VST3 class id changed"
! plist "$got/$product.app" NSMicrophoneUsageDescription > /dev/null 2>&1 || fail "the app asks for the microphone"
python3 -I "$repo/tools/check_dev_tools_absent.py" --expect-absent "$got/$product.vst3" "$got/$product.component" "$got/$product.app"

cp "$got/SBOM.spdx.json" "$out/$name.spdx.json"
(cd "$out" && shasum -a 256 "$name.zip" > "$name.zip.sha256")
rm -f "$out/$name-symbols.zip"
ditto -c -k --norsrc --noextattr --noqtn --keepParent "$symbols" "$out/$name-symbols.zip"
(cd "$out" && shasum -a 256 "$name-symbols.zip" > "$name-symbols.zip.sha256")
echo "package: $zip"
echo "symbols: $out/$name-symbols.zip"
cat "$zip.sha256"
