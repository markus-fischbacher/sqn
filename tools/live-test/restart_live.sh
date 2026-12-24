#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Quits Ableton Live without saving the open Set (test sets only) and starts it again,
# so Live reloads SQN_Test and the installed plugins. Needs Accessibility permission
# for the terminal to answer the save dialog.
set -eu
app="${SQN_LIVE_APP:-Ableton Live 12 Suite}"

if pgrep -x Live >/dev/null; then
    osascript -e 'tell application "Live" to quit' >/dev/null 2>&1 &
    i=0
    while pgrep -x Live >/dev/null; do
        # Save dialog: "Don't Save"; temp-recordings dialog: "Delete" (English or German UI).
        osascript >/dev/null 2>&1 <<'EOF' || true
tell application "System Events" to tell process "Live"
    -- Live's own dialog: unnamed buttons, the label is in the description (with a typographic apostrophe).
    repeat with w in (windows whose subrole is "AXDialog")
        repeat with b in buttons of group 1 of w
            if description of b is in {"Don’t Save", "Don't Save", "Nicht sichern", "Nicht speichern"} then click b
            -- then: delete the temporary recordings of the unsaved test Set (rightmost button)
            if description of b is in {"Delete", "Löschen"} then click b
        end repeat
    end repeat
end tell
EOF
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
open --env "SQN_USER_DIR=$dir" -a "$app" ${1:+"$1"}  # $1: a test Set to open (run.py --h2-reopen)
echo "Started $app; connect with: python3 tools/live-test/run.py --connect-wait 90"
