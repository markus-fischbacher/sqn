#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Builds the Mac installer (.pkg) from the ZIP of tools/package-mac.sh: the same three bundles, for all users
# (/Library/Audio/Plug-Ins/VST3 and Components, /Applications), plus licence texts and uninstaller in
# /Library/Application Support/Klirrwerk/SQN. Builds with pkgbuild and productbuild only. Installs nothing, uploads nothing.
# The result lies next to the ZIP's name: <name>.pkg and <name>.pkg.sha256.
#
# Usage: tools/package-installer-mac.sh <zip> [out-dir]     (default out-dir: the folder of the ZIP)
#   SQN_SIGN_APPLICATION  "Developer ID Application: …" identity: the bundles are signed again with it (hardened runtime, timestamp).
#                         Unset: they keep the ad-hoc signature of the ZIP.
#   SQN_SIGN_INSTALLER    "Developer ID Installer: …" identity for the .pkg. Unset: the .pkg is unsigned.
# Notarizing (not done here) comes after this script: notarytool submit and stapler staple on the .pkg.
set -euo pipefail

repo=$(cd "$(dirname "$0")/.." && pwd)
src="$repo/packaging/mac/installer"
product="Sine Qua Non"
fail() { echo "package-installer-mac: $*" >&2; exit 1; }

[[ $# == 1 || $# == 2 ]] || fail "usage: tools/package-installer-mac.sh <zip> [out-dir]"
zip=$1
[[ -f "$zip" ]] || fail "no such file: $zip"
name=$(basename "$zip" .zip)
[[ "$name" == SQN-*-mac-arm64 ]] || fail "not a Mac package of tools/package-mac.sh: $zip"
out=${2:-$(dirname "$zip")}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ditto -x -k "$zip" "$work/unpacked"
got="$work/unpacked/$name"

plist() { /usr/libexec/PlistBuddy -c "Print :$2" "$1/Contents/Info.plist"; }
bundles=("$got/$product.vst3" "$got/$product.component" "$got/$product.app")
for b in "${bundles[@]}"; do
    [[ -d "$b" ]] || fail "missing in the ZIP: $b"
    codesign --verify --deep --strict "$b" || fail "broken signature: $b"
    if [[ -n "${SQN_SIGN_APPLICATION:-}" ]]; then
        codesign --force --options runtime --timestamp --sign "$SQN_SIGN_APPLICATION" "$b"
        codesign --verify --deep --strict "$b" || fail "broken signature after signing: $b"
    fi
done
version=$(plist "$got/$product.app" CFBundleShortVersionString)
[[ "$version" =~ ^[0-9]+(\.[0-9]+)*$ ]] || fail "no version in the app: '$version'"

# ---- one component package per part, so the installer can leave one out
mkdir "$work/parts"
component() {  # <part> <install folder> <bundle name>
    local root="$work/root-$1" list="$work/$1.plist"
    mkdir "$root"
    ditto --norsrc --noextattr --noqtn "$got/$3" "$root/$3"
    # Not relocatable: the installer must not "update" a copy it finds somewhere else (a build folder, a backup).
    # "upgrade" replaces the bundle whole, so no file of an older version stays. Not version checked: what you install is what you
    # get, also an older build (betas of one version number carry the same version).
    cat > "$list" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><array><dict>
    <key>RootRelativeBundlePath</key><string>$3</string>
    <key>BundleIsRelocatable</key><false/>
    <key>BundleIsVersionChecked</key><false/>
    <key>BundleHasStrictIdentifier</key><true/>
    <key>BundleOverwriteAction</key><string>upgrade</string>
</dict></array></plist>
PLIST
    pkgbuild --quiet --root "$root" --component-plist "$list" --ownership recommended \
        --identifier "com.klirrwerk.sqn.pkg.$1" --version "$version" --install-location "$2" "$work/parts/$1.pkg"
}
component vst3 /Library/Audio/Plug-Ins/VST3 "$product.vst3"
component au /Library/Audio/Plug-Ins/Components "$product.component"
component app /Applications "$product.app"

# Licence texts, source note and bill of materials as in the ZIP, and the uninstaller.
support="$work/root-support"
mkdir "$support" "$work/scripts"
for f in LICENSE THIRD_PARTY_LICENSES.md SOURCE.txt SBOM.spdx.json licenses; do
    ditto --norsrc --noextattr --noqtn "$got/$f" "$support/$f"
done
install -m 755 "$src/uninstall.command" "$support/Uninstall $product.command"
install -m 755 "$src/scripts/preinstall" "$work/scripts/preinstall"
pkgbuild --quiet --root "$support" --scripts "$work/scripts" --ownership recommended \
    --identifier com.klirrwerk.sqn.pkg.support --version "$version" \
    --install-location "/Library/Application Support/Klirrwerk/SQN" "$work/parts/support.pkg"

# ---- the installer with choices, texts, licence and the check for Intel and old macOS
ditto "$src/resources" "$work/resources"
cp "$repo/LICENSE" "$work/resources/LICENSE.txt"
sed "s/@VERSION@/$version/g" "$src/distribution.xml" > "$work/distribution.xml"
mkdir -p "$out"
pkg="$out/$name.pkg"
rm -f "$pkg" "$pkg.sha256"
sign=()
[[ -n "${SQN_SIGN_INSTALLER:-}" ]] && sign=(--sign "$SQN_SIGN_INSTALLER" --timestamp)
productbuild --quiet --distribution "$work/distribution.xml" --package-path "$work/parts" --resources "$work/resources" \
    ${sign[@]+"${sign[@]}"} "$pkg"

# ---- check what was built: nothing relocatable, the three bundles whole and signed
pkgutil --expand-full "$pkg" "$work/expanded"
for part in vst3 au app support; do
    info="$work/expanded/$part.pkg/PackageInfo"
    [[ -f "$info" ]] || fail "part missing: $part"
    ! grep -q '<relocate>' "$info" || { grep -A3 '<relocate>' "$info" >&2; fail "relocatable bundle in part $part"; }
done
for pair in "vst3/Payload/$product.vst3" "au/Payload/$product.component" "app/Payload/$product.app"; do
    b="$work/expanded/${pair%%/*}.pkg/${pair#*/}"
    codesign --verify --deep --strict "$b" || fail "broken signature in the package: $pair"
done

(cd "$out" && shasum -a 256 "$name.pkg" > "$name.pkg.sha256")
echo "installer: $pkg"
cat "$pkg.sha256"
