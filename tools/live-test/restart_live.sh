#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Quits Ableton Live without saving the open Set (test sets only) and starts it again,
# so Live reloads SQN_Test and the installed plugins. Needs Accessibility permission
# for the terminal to answer the save dialog.
set -eu
app="${SQN_LIVE_APP:-Ableton Live 12 Suite}"

here=$(cd "$(dirname "$0")" && pwd)
# A dialog left open (an interrupted run) blocks Live: cancel it first. A click on a button of Live cannot reach another app.
python3 "$here/mac_ui.py" close-dialogs >/dev/null || true
# Not while somebody works on this Mac: a starting Live can take the focus, and their typing would land in it.
python3 "$here/mac_ui.py" wait-free

if pgrep -x Live >/dev/null; then
    osascript -e 'tell application "Live" to quit' >/dev/null 2>&1 &
    i=0
    while pgrep -x Live >/dev/null; do
        python3 "$here/mac_ui.py" answer-quit-dialog >/dev/null 2>&1 || true
        i=$((i + 1))
        [ "$i" -lt 60 ] || { echo "Live did not quit within 60 s" >&2; exit 1; }
        sleep 1
    done
    echo "Live quit after ${i} s"
fi

# Live gets its own plug-in user folder (SQN_USER_DIR): the dev mailbox and the settings of the plug-in under test are then separate from the
# SQN standalone app or any other developer build that runs at the same time (they all poll <user dir>/dev/commands and would take
# commands meant for the plug-in in Live). dev_mailbox.py uses the same default.
dir="${SQN_LIVETEST_DIR:-$HOME/Library/Klirrwerk/SQN-livetest}"
mkdir -p "$dir"
open -g --env "SQN_USER_DIR=$dir" -a "$app" ${1:+"$1"}  # $1: a test Set to open (run.py --h2-reopen)
echo "Started $app; connect with: python3 tools/live-test/run.py --connect-wait 90"
