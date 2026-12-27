#!/bin/bash
# Smoke test of the built standalone app: it starts, stays alive for a few seconds (with whatever audio and MIDI devices the machine has,
# on a CI runner usually none) and has no microphone entry in its Info.plist. Uses a throw-away settings folder.
# Usage: standalone_smoke.sh "<path to Sine Qua Non.app>" [seconds]
set -u
app="$1"
secs="${2:-6}"
plist="$app/Contents/Info.plist"
if /usr/libexec/PlistBuddy -c "Print :NSMicrophoneUsageDescription" "$plist" >/dev/null 2>&1; then
    echo "FAIL: Info.plist asks for the microphone (NSMicrophoneUsageDescription)"; exit 1
fi
icon=$(/usr/libexec/PlistBuddy -c "Print :CFBundleIconFile" "$plist" 2>/dev/null) || icon=""
if [ -z "$icon" ] || [ ! -s "$app/Contents/Resources/$icon" ]; then
    echo "FAIL: the app has no icon"; exit 1
fi
bin="$app/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$plist")"
dir="$(mktemp -d)"
SQN_USER_DIR="$dir" "$bin" >"$dir/out.log" 2>&1 &
pid=$!
sleep "$secs"
if ! kill -0 "$pid" 2>/dev/null; then
    echo "FAIL: the app is not running after $secs s"; cat "$dir/out.log"; exit 1
fi
kill "$pid"
wait "$pid" 2>/dev/null
echo "standalone smoke: ok (alive after $secs s, no microphone entry)"
rm -rf "$dir"
