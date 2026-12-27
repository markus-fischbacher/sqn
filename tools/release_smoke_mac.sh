#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Release runner only: does the shipped (stripped, re-signed) Mac package still start and load? Unpacks the ZIP of
# tools/package-mac.sh, starts the app, installs the plug-ins for the runner's user and runs auval, and loads the VST3 as a library.
# It writes into ~/Library/Audio/Plug-Ins, so it refuses to run outside GitHub Actions.
#
# Usage: tools/release_smoke_mac.sh <dist-dir>
set -euo pipefail
[[ "${GITHUB_ACTIONS:-}" == true ]] || { echo "release_smoke_mac: only on a GitHub runner (it installs plug-ins)" >&2; exit 1; }
repo=$(cd "$(dirname "$0")/.." && pwd)
zips=()
for zip in "$1"/SQN-*-mac-arm64.zip; do zips+=("$zip"); done
[[ ${#zips[@]} == 1 && -f "${zips[0]}" ]] || { echo "release_smoke_mac: need exactly one package in $1" >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ditto -x -k "${zips[0]}" "$work"
got=("$work"/SQN-*-mac-arm64)
product="Sine Qua Non"

"$repo/tools/standalone_smoke.sh" "${got[0]}/$product.app" 6

python3 -I -c 'import ctypes, sys; lib = ctypes.CDLL(sys.argv[1]); lib.GetPluginFactory; lib.bundleEntry; print("VST3 loads")' \
    "${got[0]}/$product.vst3/Contents/MacOS/$product"

mkdir -p ~/Library/Audio/Plug-Ins/Components
ditto "${got[0]}/$product.component" ~/Library/Audio/Plug-Ins/Components/"$product.component"
killall -9 AudioComponentRegistrar 2>/dev/null || true
auval -v aumu Sqn1 Klrw
