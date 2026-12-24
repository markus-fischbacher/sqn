# SPDX-License-Identifier: AGPL-3.0-only
"""mac_ui.py with a faked frontmost application: while somebody works elsewhere nothing is sent, and no tool sends keys."""
import os
import sys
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
        for action in (lambda u: u.save(), lambda u: u.save_as("x"), lambda u: u.cancel_dialog()):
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

        def switch(seconds):  # somebody clicks elsewhere between the menu and the name field
            mac.front, mac.now = "Claude", mac.now + seconds
        ui = mac.ui()
        ui.sleep = switch
        with self.assertRaises(mac_ui.Busy):
            ui.save_as("name")
        self.assertEqual(mac.sent, [mac_ui.SAVE_AS_ITEMS])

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
