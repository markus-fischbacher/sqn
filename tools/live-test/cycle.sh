#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# One local cycle: configure, build, test, install both plugins, check them with codesign
# and auval, restart Ableton Live and run the automatic Live test (run.py).
# Stops at the first failing step; on failure the full output of that step is printed.
# Options: --no-build (install the existing build only), --no-live (no Live restart, no Live run).
# The local build has the developer test window (SQN_DEV_TOOLS=ON, gear menu "Testfenster öffnen"); CI and releases never set it.
# Live is quit without saving (test Sets only, see restart_live.sh).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../.."

no_build=0
no_live=0
for arg in "$@"; do
    case "$arg" in
        --no-build) no_build=1 ;;
        --no-live) no_live=1 ;;
        *) echo "usage: $0 [--no-build] [--no-live]" >&2; exit 2 ;;
    esac
done

logdir=build/live-test
mkdir -p "$logdir"
out=build/product/src/plugin/sqn_plugin_artefacts/Release
vst3="Sine Qua Non.vst3"
au="Sine Qua Non.component"
vst3_dir="$HOME/Library/Audio/Plug-Ins/VST3"
au_dir="$HOME/Library/Audio/Plug-Ins/Components"
tests=""
nok=""

# die MESSAGE: stop the cycle at the step that failed.
die() {
    echo "cycle failed: $1" >&2
    exit 1
}

# step LABEL LOGNAME COMMAND...: run COMMAND with its output in $logdir/LOGNAME.log.
# On failure, print the whole log and stop.
step() {
    label=$1
    log="$logdir/$2.log"
    shift 2
    printf '%s ... ' "$label"
    if "$@" >"$log" 2>&1; then
        echo "ok"
    else
        echo "FAILED"
        cat "$log"
        die "$label"
    fi
}

if [ "$no_build" -eq 0 ]; then
    step "configure" configure cmake -S . -B build/product -G Ninja -DCMAKE_BUILD_TYPE=Release -DSQN_DEV_TOOLS=ON
    step "build" build cmake --build build/product
    echo "  $(tail -n 1 "$logdir/build.log")"
    step "tests" ctest ctest --test-dir build/product --output-on-failure
    echo "  $(grep 'tests passed' "$logdir/ctest.log" | tail -n 1)"
    tests=$(sed -n 's/.*tests passed.* out of \([0-9][0-9]*\).*/\1/p' "$logdir/ctest.log" | tail -n 1)
    [ -n "$tests" ] || die "no ctest summary line found"
fi

step "remove old plugins" remove rm -rf "$vst3_dir/$vst3" "$au_dir/$au"
step "create plugin folders" mkdirs mkdir -p "$vst3_dir" "$au_dir"
step "copy VST3" copy-vst3 cp -R "$out/VST3/$vst3" "$vst3_dir/"
step "copy AU" copy-au cp -R "$out/AU/$au" "$au_dir/"
step "codesign VST3" codesign-vst3 codesign --verify --deep --strict "$vst3_dir/$vst3"
step "codesign AU" codesign-au codesign --verify --deep --strict "$au_dir/$au"
printf '%s ... ' "reset AU registrar"
killall -9 AudioComponentRegistrar 2>/dev/null || true
echo "ok"
step "auval" auval auval -v aumu Sqn1 Klrw
if ! grep -q "AU VALIDATION SUCCEEDED" "$logdir/auval.log"; then
    cat "$logdir/auval.log"
    die "auval: no 'AU VALIDATION SUCCEEDED'"
fi

# A locked screen hides Live's quit dialogs from the accessibility API, so Live would hang mid-quit.
if [ "$no_live" -eq 0 ] && ioreg -n Root -d1 -a | grep -A1 CGSSessionScreenIsLocked | grep -q '<true/>'; then
    echo "screen is locked: skipping the Live restart and Live test"
    no_live=1; live_skip_reason=" (screen locked)"
fi
if [ "$no_live" -eq 0 ]; then
    step "restart Live" live-restart tools/live-test/restart_live.sh
    step "Live test" live-test python3 tools/live-test/run.py --connect-wait 120
    # run.py ends with "Report: <path> (N nok)"
    nok=$(sed -n 's/.*(\([0-9][0-9]*\) nok)$/\1/p' "$logdir/live-test.log" | tail -n 1)
    [ -n "$nok" ] || die "Live test: no 'nok' count in run.py output"
    if [ "$nok" -ne 0 ]; then
        cat "$logdir/live-test.log"
        die "Live test: $nok nok"
    fi
fi

if [ "$no_build" -eq 1 ]; then build_part="build skipped"; else build_part="$tests tests"; fi
if [ "$no_live" -eq 1 ]; then live_part="Live skipped${live_skip_reason:-}"; else live_part="Live $nok nok"; fi
echo "cycle ok: $build_part, auval ok, $live_part"
exit 0
