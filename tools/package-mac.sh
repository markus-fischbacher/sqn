#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Builds the Mac beta package locally: Release without developer tools, VST3 + AU + app (arm64, ad-hoc signed), licence texts and
# install note, change list and bill of materials, as a ZIP with its SHA-256 and the bill of materials next to it.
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
mkdir -p "$stage/licenses"
art="$build/src/plugin/sqn_plugin_artefacts/Release"
ditto "$art/VST3/$product.vst3" "$stage/$product.vst3"
ditto "$art/AU/$product.component" "$stage/$product.component"
ditto "$art/Standalone/$product.app" "$stage/$product.app"
cp "$repo/LICENSE" "$repo/THIRD_PARTY_LICENSES.md" "$repo/CHANGELOG.md" "$repo/packaging/mac/README.txt" "$stage/"
printf 'Source code of this build (AGPL-3.0-only):\nhttps://github.com/markus-fischbacher/sqn  commit %s\nJUCE: https://github.com/juce-framework/JUCE  tag %s\n' "$commit" \
    "$(sed -n 's/^ *GIT_TAG \([0-9.]*\)$/\1/p' "$repo/CMakeLists.txt")" > "$stage/SOURCE.txt"

# Licence texts from the sources this build used. A missing file stops the script; keep in step with THIRD_PARTY_LICENSES.md.
lic="$stage/licenses"
m="$juce/modules"
png="$m/juce_graphics/image_formats"
pluto="$m/juce_graphics/drawables/lunasvg/plutovg"
codecs="$m/juce_audio_formats/codecs"
formats="$m/juce_audio_processors_headless/format_types"
licences=()
text() { cp "$1" "$lic/$2"; licences+=("$2"); }  # <source file> <name in the package>
text "$juce/LICENSE.md" JUCE.md
text "$formats/VST3_SDK/LICENSE.txt" VST3-SDK.txt
text "$m/juce_audio_plugin_client/AU/AudioUnitSDK/LICENSE.txt" AudioUnitSDK.txt
text "$m/juce_core/zip/zlib/LICENSE" zlib.txt
text "$m/juce_graphics/fonts/harfbuzz/COPYING" HarfBuzz.txt
text "$m/juce_graphics/unicode/sheenbidi/LICENSE" SheenBidi.txt
text "$m/juce_graphics/drawables/lunasvg/LICENSE" LunaSVG.txt
text "$pluto/LICENSE" PlutoVG.txt
text "$pluto/source/FTL.TXT" FreeType-FTL.txt
text "$png/pnglib/LICENSE" libpng.txt
text "$png/jpglib/README" libjpeg-IJG.txt
text "$png/libwebp/COPYING" libwebp.txt
text "$png/libwebp/PATENTS" libwebp-PATENTS.txt
text "$codecs/flac/Flac Licence.txt" FLAC.txt
text "$codecs/ogg/COPYING" libogg.txt
text "$codecs/vorbis/COPYING" libvorbis.txt
text "$codecs/opus/opus/COPYING" opus.txt
text "$codecs/opus/opus/LICENSE_PLEASE_READ.txt" opus-patents.txt
text "$codecs/opus/opusfile/COPYING" opusfile.txt
text "$codecs/opus/libopusenc/COPYING" libopusenc.txt
for f in "$repo"/src/plugin/fonts/licenses/OFL-*.txt; do text "$f" "font-$(basename "$f")"; done
# Two licences live inside source files.
sed -n '/This software is available under 2 licenses/,$p' "$pluto/source/plutovg-stb-truetype.h" > "$lic/stb.txt"
sed -n '1,/owner of the underlying technology/p' "$formats/pslextensions/ipslcontextinfo.h" > "$lic/PreSonus-extensions.txt"
licences+=(stb.txt PreSonus-extensions.txt)

# Bill of materials (SPDX): the three programs with their hashes, every part with version and licence. Fails on any disagreement with
# THIRD_PARTY_LICENSES.md, the pins or JUCE's inventory, or a licence text that is missing. A copy lies next to the ZIP.
binaries=()
for b in "$stage/$product.vst3" "$stage/$product.component" "$stage/$product.app"; do
    binaries+=(--binary "$b/Contents/MacOS/$product")
done
python3 -I "$repo/tools/make_sbom.py" --juce "$juce" --package "$stage" --commit "$commit" "${binaries[@]}" --out "$stage/SBOM.spdx.json"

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

for f in LICENSE THIRD_PARTY_LICENSES.md CHANGELOG.md README.txt SOURCE.txt SBOM.spdx.json; do [[ -s "$got/$f" ]] || fail "missing in the package: $f"; done
[[ $(ls "$repo"/src/plugin/fonts/licenses/OFL-*.txt | wc -l) -eq 5 ]] || fail "expected 5 font licences"
for f in "${licences[@]}"; do [[ -s "$got/licenses/$f" ]] || fail "licence text missing in the package: $f"; done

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
echo "package: $zip"
cat "$zip.sha256"
