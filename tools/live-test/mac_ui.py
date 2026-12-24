#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""The only way the live test drives Live's windows (macOS). Everything else goes through SQN_Test's socket.

It never presses keys and never copies or pastes: System Events sends keys to whatever application is in front, not to the
process a script names, so on a Mac somebody is using they land in that person's text field. All that is here are accessibility
actions on an element of the Live process (a menu item, a named button); they cannot reach another
application. Still, while a person works elsewhere, nothing is done: an action waits until Live is in front or the Mac has had no
input for a while, and then gives up (Busy).

SQN_UI_QUIET_S (default 120): seconds without input that count as "nobody is there". SQN_UI_WAIT_S (default 600): how long to wait.
Command line, for restart_live.sh: `mac_ui.py close-dialogs`,
`mac_ui.py wait-free` (exit 3 if somebody is at work), `mac_ui.py answer-quit-dialog`.
"""
import contextlib
import os
import re
import signal
import subprocess
import sys
import time

APP = "Live"
QUIET_S = float(os.environ.get("SQN_UI_QUIET_S", "120"))
WAIT_S = float(os.environ.get("SQN_UI_WAIT_S", "600"))
SAVE_ITEMS = ("Save Live Set", "Live-Set speichern")

CLICK_MENU = '''on run argv
tell application "System Events" to tell process "Live"
  repeat with bar in menu bar items of menu bar 1
    if name of bar is in {"File", "Datei"} then
      repeat with m in menu items of menu 1 of bar
        if name of m is in argv then
          click m
          return "ok"
        end if
      end repeat
    end if
  end repeat
end tell
error "no such menu item in Live"
end run'''

# Live's own dialogs (unnamed buttons, the label is the description) and the standard panels (named buttons).
CLICK_BUTTON = '''on run argv
tell application "System Events" to tell process "Live"
  repeat with w in windows
    set found to {}
    try
      set found to buttons of w
    end try
    try
      set found to found & (buttons of group 1 of w)
    end try
    try
      set found to found & (buttons of splitter group 1 of w)
    end try
    repeat with b in found
      set label to ""
      try
        set label to description of b
      end try
      set caption to ""
      try
        set caption to name of b
      end try
      if label is in argv or caption is in argv then
        click b
        return "ok"
      end if
    end repeat
  end repeat
end tell
return "none"
end run'''


# Cancel on every open dialog of Live (the save panel, Live's own questions); standard windows are left alone.
CANCEL_DIALOGS = '''tell application "System Events"
  if not (exists process "Live") then return "0"
  tell process "Live"
    set pressed to 0
    repeat 3 times
      repeat with w in windows
        if subrole of w is "AXDialog" then
          set found to {}
          try
            set found to buttons of w
          end try
          try
            set found to found & (buttons of group 1 of w)
          end try
          try
            set found to found & (buttons of splitter group 1 of w)
          end try
          repeat with b in found
            set label to ""
            try
              set label to description of b
            end try
            set caption to ""
            try
              set caption to name of b
            end try
            if label is in {"Cancel", "Abbrechen"} or caption is in {"Cancel", "Abbrechen"} then
              click b
              set pressed to pressed + 1
              exit repeat
            end if
          end repeat
        end if
      end repeat
      delay 0.5
    end repeat
    return pressed as text
  end tell
end tell'''


class Busy(Exception):
    """Somebody is at work in another application: nothing was done."""


def osascript(script, *args):
    return subprocess.run(["osascript", "-e", script] + list(args), check=True, capture_output=True, text=True, timeout=60).stdout.strip()


def frontmost():
    return osascript('tell application "System Events" to get name of first application process whose frontmost is true')


def idle_seconds():
    """Time since the last key, click or mouse move; 0 (somebody is there) if it cannot be read."""
    try:
        out = subprocess.run(["ioreg", "-c", "IOHIDSystem"], capture_output=True, text=True, timeout=20).stdout
        return int(re.search(r'"HIDIdleTime" = (\d+)', out).group(1)) / 1e9
    except (OSError, subprocess.SubprocessError, AttributeError):
        return 0.0


class MacUI(object):
    def __init__(self, run=osascript, front=frontmost, idle=idle_seconds, sleep=time.sleep, clock=time.monotonic, quiet=QUIET_S, wait=WAIT_S):
        self.run, self.front, self.idle, self.sleep, self.clock, self.quiet, self.wait = run, front, idle, sleep, clock, quiet, wait

    def free(self):
        try:
            return self.front() == APP or self.idle() >= self.quiet
        except (OSError, subprocess.SubprocessError):
            return False

    def require(self):
        end = self.clock() + self.wait
        while not self.free():
            if self.clock() >= end:
                raise Busy("another app is in front and somebody is using the Mac: nothing was sent")
            self.sleep(2.0)

    def _act(self, script, *args):
        self.require()  # directly before every action
        return self.run(script, *args)

    def save(self):
        self._act(CLICK_MENU, *SAVE_ITEMS)

    def close_dialogs(self):
        """No dialog stays open, whoever is at work: a click on Cancel reaches only Live, and an open dialog blocks Live."""
        return self.run(CANCEL_DIALOGS)

    @contextlib.contextmanager
    def no_dialog_left(self):
        """Around every step that can make Live ask something: its dialogs are cancelled afterwards, also after an error, a
        timeout (SIGTERM) or Ctrl-C."""
        def stop(*_):
            sys.exit(1)  # raises, so that the finally below runs
        before = signal.signal(signal.SIGTERM, stop)
        try:
            yield
        finally:
            signal.signal(signal.SIGTERM, before)
            try:
                self.close_dialogs()
            except (OSError, subprocess.SubprocessError) as exc:
                print("could not look for open dialogs in Live: %s" % exc, file=sys.stderr)


def main(argv):
    ui = MacUI()
    if argv == ["close-dialogs"]:
        ui.close_dialogs()
        return 0
    if argv == ["wait-free"]:
        # Before Live is quit or started: nobody is at work at all (Live in front does not count, a new Live may take the focus).
        ui.front = lambda: ""
        try:
            ui.require()
        except Busy:
            print("skipped: somebody is using the Mac", file=sys.stderr)
            return 3
        return 0
    if argv == ["answer-quit-dialog"]:
        # Quit without saving (test Sets only): "Don't Save", then delete the temporary recordings of the unsaved Set.
        osascript(CLICK_BUTTON, "Don’t Save", "Don't Save", "Nicht sichern", "Nicht speichern", "Delete", "Löschen")
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
