#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# CI runner only: installs the .pkg of tools/package-installer-mac.sh on a fresh Mac, checks what arrived (signatures, auval,
# pluginval, app start), installs over it (no stale files), uninstalls and checks that nothing of SQN is left but the user's files.
# It installs with sudo and deletes installed files and user data, so it refuses to run anywhere else.
#
# Usage: PLUGINVAL_TAG=vX.Y.Z tools/installer_test_mac.sh <dist-dir>
set -euo pipefail
if [[ "${CI:-}" != true || "${GITHUB_ACTIONS:-}" != true ]]; then
    echo "installer_test_mac: only on a GitHub runner (it installs and uninstalls)" >&2
    exit 1
fi
: "${PLUGINVAL_TAG:?}"
repo=$(cd "$(dirname "$0")/.." && pwd)
fail() { echo "installer_test_mac: $*" >&2; exit 1; }
step() { echo; echo "== $*"; }

pkgs=("$1"/SQN-*-mac-arm64.pkg)
[[ ${#pkgs[@]} == 1 && -f "${pkgs[0]}" ]] || fail "need exactly one .pkg in $1"
pkg=${pkgs[0]}
work=$(mktemp -d)

vst3="/Library/Audio/Plug-Ins/VST3/Sine Qua Non.vst3"
au="/Library/Audio/Plug-Ins/Components/Sine Qua Non.component"
app="/Applications/Sine Qua Non.app"
support="/Library/Application Support/Klirrwerk/SQN"
uninstall="$support/Uninstall Sine Qua Non.command"
settings="$HOME/Library/Klirrwerk/SQN"
music="$HOME/Music/Sine Qua Non"
ids=(com.klirrwerk.sqn.pkg.vst3 com.klirrwerk.sqn.pkg.au com.klirrwerk.sqn.pkg.app com.klirrwerk.sqn.pkg.support)

nothing_installed() {
    local p id
    for p in "$vst3" "$au" "$app" "$support"; do [[ ! -e "$p" ]] || fail "still there: $p"; done
    for id in "${ids[@]}"; do ! pkgutil --pkg-info "$id" > /dev/null 2>&1 || fail "receipt still there: $id"; done
}
installed() {  # <bundle>: there, owned by root, signature unbroken
    [[ -d "$1" ]] || fail "not installed: $1"
    [[ "$(stat -f %Su "$1")" == root ]] || fail "not owned by root: $1"
    codesign --verify --deep --strict --verbose=2 "$1"
}

step "the runner is clean"
nothing_installed
[[ ! -e "$settings" && ! -e "$music" ]] || fail "user data there before the test"

step "install without the app (choice of components)"
cat > "$work/choices.xml" <<'XML'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><array><dict>
    <key>choiceIdentifier</key><string>app</string>
    <key>choiceAttribute</key><string>selected</string>
    <key>attributeSetting</key><integer>0</integer>
</dict></array></plist>
XML
sudo installer -pkg "$pkg" -applyChoiceChangesXML "$work/choices.xml" -target /
installed "$vst3"
installed "$au"
[[ ! -e "$app" ]] || fail "the app was installed although not chosen"

step "install everything"
sudo installer -pkg "$pkg" -target /
for b in "$vst3" "$au" "$app"; do installed "$b"; done
[[ -x "$uninstall" && -f "$support/LICENSE" && -f "$support/SOURCE.txt" && -d "$support/licenses" ]] || fail "licence texts or uninstaller missing"
for id in "${ids[@]}"; do pkgutil --pkg-info "$id"; done

step "install over it: no stale files, and a copy elsewhere is not touched"
for f in "$vst3/Contents/stale" "$au/Contents/stale" "$app/Contents/stale" "$support/licenses/stale.txt"; do sudo touch "$f"; done
mkdir "$work/copy"
sudo ditto "$app" "$work/copy/Sine Qua Non.app"
sudo touch "$work/copy/Sine Qua Non.app/Contents/marker"
sudo rm -rf "/Applications/Sine Qua Non.app"  # moved away, as far as the installer can tell
sudo installer -pkg "$pkg" -target /
for b in "$vst3" "$au" "$app"; do installed "$b"; done
for f in "$vst3/Contents/stale" "$au/Contents/stale" "$app/Contents/stale" "$support/licenses/stale.txt"; do
    [[ ! -e "$f" ]] || fail "stale file left: $f"
done
[[ -e "$work/copy/Sine Qua Non.app/Contents/marker" ]] || fail "the copy elsewhere was overwritten"

step "auval"
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aumu Sqn1 Klrw

step "pluginval (strictness 5, VST3 and AU)"
(cd "$work" &&
    curl -fsSL -o pluginval.zip "https://github.com/Tracktion/pluginval/releases/download/$PLUGINVAL_TAG/pluginval_macOS.zip" &&
    unzip -q pluginval.zip)
pv="$work/pluginval.app/Contents/MacOS/pluginval"
"$pv" --strictness-level 5 --validate "$vst3"
"$pv" --strictness-level 5 --validate "$au"

step "the installed app starts"
"$repo/tools/standalone_smoke.sh" "$app" 6

plant() {
    mkdir -p "$settings/Presets" "$music"
    echo keep > "$settings/Presets/mine.sqnpatch"
    echo keep > "$music/take.wav"
}

step "uninstall without an answer: everything of SQN goes, the user's files stay"
plant
"$uninstall" < /dev/null
nothing_installed
[[ -f "$settings/Presets/mine.sqnpatch" && -f "$music/take.wav" ]] || fail "user data deleted without a yes"

step "uninstall with yes: the user's files go too"
sudo installer -pkg "$pkg" -target /
printf 'yes\nja\n' | "$uninstall"
nothing_installed
[[ ! -e "$settings" && ! -e "$music" ]] || fail "user data still there after yes"
echo
echo "installer test: ok"
