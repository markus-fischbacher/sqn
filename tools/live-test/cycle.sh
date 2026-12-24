#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# One local cycle: configure, build, test, install both plugins, check them with codesign
# and auval, restart Ableton Live and run the automatic Live test (run.py).
# Stops at the first failing step; on failure the full output of that step is printed.
# Options: --no-build (install the existing build only), --no-live (no Live restart, no Live run),
# --no-protocol (do not write the results of the automatic tests into docs/TESTPROTOKOLL-phase*.md, see tools/protocol/auto_fill.cpp),
# --gallery (render the picture gallery again, print what is new or changed against the accepted reference pictures and open
# build/product/gallery/index.html when there is something to judge; it never accepts a picture, see tools/gallery/accept.py).
# run.py also writes its per-row results (tools/live-test/rowcover.py) into build/product/rows, so the protocol step fills the rows the Live checks cover.
# The protocol step is on by default; it only runs after a build with a test run (the results are fresh), and it writes
# "auto ok/nok" only into empty cells or cells that already hold an "auto ..." value, never over a person's entry.
# --reopen: also the H2 check with a saved Set (run.py --h2-reopen: restarts Live twice); --phase3: only the phase 3 Live checks.
# The local build has the developer test window (SQN_DEV_TOOLS=ON, gear menu "Testfenster öffnen"); CI and releases never set it.
# Live is quit without saving (test Sets only, see restart_live.sh).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../.."

no_build=0
no_live=0
no_protocol=0
gallery=0
run_args=""
for arg in "$@"; do
    case "$arg" in
        --no-build) no_build=1 ;;
        --no-live) no_live=1 ;;
        --no-protocol) no_protocol=1 ;;
        --gallery) gallery=1 ;;
        --reopen) run_args="$run_args --h2-reopen" ;;
        --phase3) run_args="$run_args --phase3-only" ;;
        *) echo "usage: $0 [--no-build] [--no-live] [--no-protocol] [--gallery] [--reopen] [--phase3]" >&2; exit 2 ;;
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
    rm -rf build/product/rows  # the row results of the automatic tests (tools/protocol/row_cover.h): only this run's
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
    # The rack with the effect controls and slot switches for the effect checks of run.py (built from the rack saved by hand); needs no Live.
    printf '%s ... ' "effects rack"
    if python3 tools/live-test/make_racks.py >"$logdir/make-racks.log" 2>&1; then echo "ok"; else echo "not built (effect checks will be skipped)"; fi
    # Keep the display awake for the run: a locked or dark screen hides Live's dialogs from the accessibility API.
    caffeinate -d -i -w $$ &
    step "restart Live" live-restart tools/live-test/restart_live.sh
    step "Live test" live-test python3 tools/live-test/run.py --connect-wait 120 $run_args
    # run.py ends with "Report: <path> (N nok, M übersprungen)"
    nok=$(sed -n 's/.*(\([0-9][0-9]*\) nok, .*$/\1/p' "$logdir/live-test.log" | tail -n 1)
    skipped=$(sed -n 's/.*nok, \([0-9][0-9]*\) .*bersprungen).*$/\1/p' "$logdir/live-test.log" | tail -n 1)
    [ -n "$nok" ] || die "Live test: no 'nok' count in run.py output"
    if [ "$nok" -ne 0 ]; then
        cat "$logdir/live-test.log"
        die "Live test: $nok nok"
    fi
fi

# The picture gallery (optional, --gallery): a view for the person, never a gate. ctest already ran it on this Mac (and wrote its protocol rows);
# this step renders it again (also with --no-build), prints the summary and opens the page when pictures are new or changed. Pictures only become
# references through tools/gallery/accept.py after Maxx judged them; nothing here accepts anything. A failure to render is reported, not fatal.
if [ "$gallery" -eq 1 ]; then
    printf '%s ... ' "gallery"
    rm -rf build/product/rows/sqn_gallery_*.jsonl
    if cmake --build build/product --target gallery >"$logdir/gallery.log" 2>&1; then
        echo "ok"
    else
        echo "FAILED (not fatal)"
    fi
    grep -E '^gallery: [0-9]+ pictures|^gallery: .* differs|not reproducible|NOT deterministic' "$logdir/gallery.log" | sed 's/^/  /'
    echo "  page: $PWD/build/product/gallery/index.html"
    if grep -E -q '^gallery: [0-9]+ pictures .*: [0-9]+ same, ([1-9][0-9]* changed|[0-9]+ changed, [1-9][0-9]* new)' "$logdir/gallery.log"; then
        open build/product/gallery/index.html 2>/dev/null || true
    fi
fi

# Results of the automatic tests into the test protocols (only after a test run of this cycle). Never fails the cycle: a failed
# check is reported in the protocol ("auto nok") and by ctest above.
if [ "$no_protocol" -eq 0 ] && [ "$no_build" -eq 0 ]; then
    printf '%s ... ' "protocol entries"
    if build/product/sqn_auto_fill --rows-dir build/product/rows --src . docs/TESTPROTOKOLL-phase1.md docs/TESTPROTOKOLL-phase2.md docs/TESTPROTOKOLL-phase3.md >"$logdir/protocol.log" 2>&1; then
        echo "ok"
    else
        echo "FAILED (not fatal)"
    fi
    cat "$logdir/protocol.log"
fi

if [ "$no_build" -eq 1 ]; then build_part="build skipped"; else build_part="$tests tests"; fi
if [ "$no_live" -eq 1 ]; then live_part="Live skipped${live_skip_reason:-}"; else live_part="Live $nok nok, ${skipped:-0} skipped"; fi
echo "cycle ok: $build_part, auval ok, $live_part"
exit 0
