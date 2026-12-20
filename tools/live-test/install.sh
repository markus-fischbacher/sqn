#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Symlinks SQN_Test into Live's User Library Remote Scripts folder. Safe to run again.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
dest="${SQN_TEST_REMOTE_SCRIPTS:-$HOME/Music/Ableton/User Library/Remote Scripts}"
mkdir -p "$dest"
link="$dest/SQN_Test"
if [ -L "$link" ]; then
    rm "$link"
elif [ -e "$link" ]; then
    echo "$link exists and is not a symlink; not touching it." >&2
    exit 1
fi
ln -s "$here/SQN_Test" "$link"
echo "Linked $link -> $here/SQN_Test"
echo
echo "One manual step, then restart Live if it was running:"
echo "  Live > Settings > Link, Tempo & MIDI > Control Surface: choose SQN_Test (Input/Output: None)."
echo "Check:  python3 \"$here/run.py\" --dry-run"
