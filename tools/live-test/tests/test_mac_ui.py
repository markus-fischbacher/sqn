# SPDX-License-Identifier: AGPL-3.0-only
"""mac_ui.py with a faked frontmost application: while somebody works elsewhere nothing is sent, and no tool sends keys."""
import os
import signal
import sys
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")
sys.path.insert(0, ROOT)
import mac_ui  # noqa: E402


class Mac(object):
    def __init__(self, front="Claude", idle=1.0):
        self.front, self.idle, self.now, self.sent = front, idle, 0.0, []

    def ui(self, **kw):
        def run(script, *args):
            self.sent.append(args)
            return "ok"

        def sleep(s):
            self.now += s
        return mac_ui.MacUI(run=run, front=lambda: self.front, idle=lambda: self.idle, sleep=sleep, clock=lambda: self.now,
                            quiet=120, wait=10, **kw)


class MacUITests(unittest.TestCase):
    def test_nothing_is_sent_while_another_app_is_in_front_and_somebody_is_there(self):
        for action in (lambda u: u.save(),):
            mac = Mac()
            with self.assertRaises(mac_ui.Busy):
                action(mac.ui())
            self.assertEqual(mac.sent, [])
            self.assertGreaterEqual(mac.now, 10)  # it waited first

    def test_live_in_front_or_nobody_there(self):
        for mac in (Mac(front="Live"), Mac(idle=300.0)):
            mac.ui().save()
            self.assertEqual(len(mac.sent), 1)

    def test_every_action_is_checked_anew(self):
        mac = Mac(front="Live")
        ui = mac.ui()
        ui.save()
        mac.front = "Claude"
        with self.assertRaises(mac_ui.Busy):
            ui.save()
        self.assertEqual(mac.sent, [mac_ui.SAVE_ITEMS])

    def test_dialogs_are_cancelled_after_an_error_and_a_kill(self):
        for failure in (ValueError, SystemExit, KeyboardInterrupt):
            mac = Mac()
            with self.assertRaises(failure):
                with mac.ui().no_dialog_left():
                    raise failure()
            self.assertEqual(mac.sent, [()])  # CANCEL_DIALOGS, which takes no argument

    @unittest.skipIf(os.name == "nt", "on Windows os.kill ends the process at once; this tool is macOS only")
    def test_sigterm_inside_the_step_still_cancels(self):
        mac = Mac()
        with self.assertRaises(SystemExit):
            with mac.ui().no_dialog_left():
                os.kill(os.getpid(), signal.SIGTERM)
                time.sleep(1)
        self.assertEqual(mac.sent, [()])

    def test_an_unreadable_frontmost_app_counts_as_busy(self):
        def broken():
            raise OSError("no System Events")
        ui = Mac().ui()
        ui.front = broken
        self.assertFalse(ui.free())

    def test_no_tool_sends_keys_or_uses_the_clipboard(self):
        banned = ("keystroke", "key code", "key down", "pbcopy", "the clipboard", "cliclick", "CGEvent")
        for name in os.listdir(ROOT):
            if name.endswith((".py", ".sh")):
                with open(os.path.join(ROOT, name), encoding="utf-8") as f:
                    text = f.read()
                self.assertEqual([w for w in banned if w in text], [], name)


if __name__ == "__main__":
    unittest.main()
