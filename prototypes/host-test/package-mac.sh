#!/bin/bash
# Builds the unsigned probe installer, the zip and the checksums from a finished Release build.
# Usage: package-mac.sh <build-dir> <version> <out-dir>   (same script in CI and on the M3)
set -euo pipefail
[[ -n "${3:-}" ]] || { echo "usage: package-mac.sh <build-dir> <version> <out-dir>" >&2; exit 2; }
mkdir -p "$3"; build=$(cd "$1" && pwd); ver=$2; out=$(cd "$3" && pwd)
# Safety: $out is deleted below. Refuse anything that is, or contains, a place we must keep.
repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
for keep in / "$HOME" "$repo" "$build" "$PWD"; do
  [[ "$keep/" == "$out/"* ]] && { echo "refusing to delete '$out': it is or contains '$keep'" >&2; exit 2; }
done
art="$build/sqn_host_test_artefacts/Release"
vst3="$art/VST3/SQN Host Test.vst3"; au="$art/AU/SQN Host Test.component"
rm -rf "$out"; mkdir -p "$out/root/vst3" "$out/root/au" "$out/pkgs"

for b in "$vst3" "$au"; do
  codesign --verify --deep --strict --verbose=2 "$b"   # fails the script if the seal is broken
done

# One zip with both bundles side by side. ditto keeps the signatures (a plain zip would drop them).
mkdir -p "$out/zipsrc/SQN-Host-Test-$ver"; cp "$(dirname "$0")/INSTALL.md" "$out/zipsrc/SQN-Host-Test-$ver/"
ditto "$vst3" "$out/zipsrc/SQN-Host-Test-$ver/SQN Host Test.vst3"
ditto "$au" "$out/zipsrc/SQN-Host-Test-$ver/SQN Host Test.component"
(cd "$out/zipsrc" && ditto -c -k --keepParent "SQN-Host-Test-$ver" "$out/SQN-Host-Test-$ver.zip")

ditto "$vst3" "$out/root/vst3/SQN Host Test.vst3"; ditto "$au" "$out/root/au/SQN Host Test.component"
# Not relocatable: the installer must always write to the system folder, never "update" a copy found elsewhere.
mkpkg() { # <root> <location> <id> <pkg>
  pkgbuild --analyze --root "$1" "$out/pkgs/$3.plist" >/dev/null
  plutil -replace 0.BundleIsRelocatable -bool NO "$out/pkgs/$3.plist"
  pkgbuild --root "$1" --component-plist "$out/pkgs/$3.plist" --install-location "$2" \
    --identifier "com.klirrwerk.sqn.hosttest.$3" --version "$ver" "$4"
}
mkpkg "$out/root/vst3" /Library/Audio/Plug-Ins/VST3 vst3 "$out/pkgs/vst3.pkg"
mkpkg "$out/root/au" /Library/Audio/Plug-Ins/Components au "$out/pkgs/au.pkg"
productbuild --package "$out/pkgs/vst3.pkg" --package "$out/pkgs/au.pkg" "$out/SQN-Host-Test-$ver.pkg"

rm -rf "$out/root" "$out/pkgs" "$out/zipsrc"
(cd "$out" && shasum -a 256 "SQN-Host-Test-$ver.pkg" "SQN-Host-Test-$ver.zip" > SHA256SUMS.txt)
ls -l "$out"
