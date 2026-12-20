#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# Removes the SQN_Test symlink (only a symlink, never a real folder) and the token file.
set -eu
dest="${SQN_TEST_REMOTE_SCRIPTS:-$HOME/Music/Ableton/User Library/Remote Scripts}"
link="$dest/SQN_Test"
if [ -L "$link" ]; then
    rm "$link"
    echo "Removed $link"
elif [ -e "$link" ]; then
    echo "$link is not a symlink; leaving it." >&2
    exit 1
else
    echo "Nothing to remove at $link"
fi
rm -f "$HOME/Library/Application Support/SQN_Test/token.json"
echo "In Live, set the Control Surface slot back to None (Settings > Link, Tempo & MIDI)."
