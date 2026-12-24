# SPDX-License-Identifier: AGPL-3.0-only
"""The per-row results (rowcover.py), the dev mailbox client and the helpers of live_checks.py, without Live."""
import json
import math
import os
import sys
import tempfile
import threading
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
import dev_mailbox  # noqa: E402
import live_checks  # noqa: E402
import make_racks  # noqa: E402
import rowcover  # noqa: E402
import run  # noqa: E402
from lt_client import LiveError  # noqa: E402


def read_rows(directory):
    with open(os.path.join(directory, "sqn_live_tests.jsonl"), encoding="utf-8") as f:
        return [json.loads(line) for line in f]


class RowCoverTests(unittest.TestCase):
    def test_scopes_are_written_in_the_cpp_format(self):
        with tempfile.TemporaryDirectory() as d:
            rowcover.start("sqn_live_tests", d)
            rowcover.SQN_COVERS("P2-7.9", "P2-3.7")
            rowcover.check(True, "a")
            rowcover.check(False, "b")
            rowcover.SQN_COVERS_END()
            rowcover.SQN_COVERS("P2-3.4")
            rowcover.check(True)
            rowcover.current().end()
            rows = read_rows(d)
        self.assertEqual(len(rows), 2)
        self.assertEqual(rows[0]["rows"], ["P2-7.9", "P2-3.7"])
        self.assertEqual((rows[0]["checks"], rows[0]["failures"], rows[0]["file"]), (2, 1, "test_fx.py"))
        self.assertEqual((rows[1]["checks"], rows[1]["failures"]), (1, 0))
        self.assertEqual(sorted(rows[0]), ["checks", "failures", "file", "line", "rows", "test"])  # exactly what AutoFill.cpp reads

    def test_an_aborted_scope_counts_as_not_run(self):
        with tempfile.TemporaryDirectory() as d:
            rowcover.start("sqn_live_tests", d)
            rowcover.SQN_COVERS("P2-3.4")
            rowcover.check(True)
            rowcover.SQN_COVERS_ABORT()
            rows = read_rows(d)
        self.assertEqual((rows[0]["checks"], rows[0]["failures"]), (0, 0))

    def test_a_new_run_starts_a_fresh_file(self):
        with tempfile.TemporaryDirectory() as d:
            for _ in range(2):
                rowcover.start("sqn_live_tests", d)
                rowcover.SQN_COVERS("P2-3.4")
                rowcover.check(True)
                rowcover.SQN_COVERS_END()
            self.assertEqual(len(read_rows(d)), 1)


class FakePlugin(threading.Thread):
    """Stands in for the plug-in's DevMailbox: claims command files, answers into results/."""
    def __init__(self, mailbox, answer):
        super().__init__(daemon=True)
        self.mb, self.answer, self.running = mailbox, answer, True

    def run(self):
        while self.running:
            for name in sorted(os.listdir(self.mb.commands)):
                if not name.endswith(".json"):
                    continue
                path = os.path.join(self.mb.commands, name)
                with open(path, encoding="utf-8") as f:
                    cmd = json.load(f)
                os.remove(path)
                tmp = os.path.join(self.mb.results, name[:-5] + ".tmp")
                with open(tmp, "w", encoding="utf-8") as f:
                    json.dump(self.answer(cmd), f)
                os.rename(tmp, os.path.join(self.mb.results, name))
            time.sleep(0.01)


class MailboxTests(unittest.TestCase):
    def test_round_trip_and_errors(self):
        with tempfile.TemporaryDirectory() as d:
            mb = dev_mailbox.Mailbox(d)
            mb.open()
            fake = FakePlugin(mb, lambda c: {"ok": True, "echo": c} if c["cmd"] != "bad" else {"ok": False, "error": "no"})
            fake.start()
            try:
                got = mb.call("rename", knob="k1", name="Cutoff")
                self.assertEqual(got["echo"], {"cmd": "rename", "knob": "k1", "name": "Cutoff"})
                with self.assertRaises(dev_mailbox.MailboxError) as e:
                    mb.call("bad")
                self.assertIn("no", str(e.exception))
            finally:
                fake.running = False
                fake.join()

    def test_no_answer_is_an_error_and_leaves_no_command_behind(self):
        with tempfile.TemporaryDirectory() as d:
            mb = dev_mailbox.Mailbox(d)
            mb.open()
            with self.assertRaises(dev_mailbox.MailboxError):
                mb.call("ping", timeout=0.3)
            self.assertEqual(os.listdir(mb.commands), [])


class HelperTests(unittest.TestCase):
    def test_echo_spacing(self):
        rate = 48000
        sig = [0.0] * (rate * 2)
        for t in (0.1, 0.35, 0.60, 0.85):
            i = int(t * rate)
            for k in range(int(0.02 * rate)):
                sig[i + k] = 0.5 * math.sin(2 * math.pi * 440 * k / rate)
        self.assertAlmostEqual(live_checks.spacing(live_checks.echo_onsets(sig, rate)), 0.25, delta=0.01)
        self.assertIsNone(live_checks.spacing([0.1]))

    def test_follows_ignores_the_wrap_of_the_looping_clip(self):
        f = live_checks.FxChecks.follows
        self.assertTrue(f([0.06, 0.18, 0.31, 0.44, 0.56, 0.69, 0.81, 0.94, 0.03, 0.03]))
        self.assertTrue(f([0.94, 0.8, 0.6, 0.4, 0.2, 0.06, 0.9, 0.9], rising=False))
        self.assertFalse(f([0.3] * 6))
        self.assertFalse(f([0.1, 0.2, 0.3]))

    def test_rack_parameter_ids_match_the_ones_in_the_saved_rack(self):
        self.assertEqual([make_racks.vst3_id(x) for x in ("m1", "k1", "xy_x", "xy_y", "master", "morph1")],
                         [3428, 3366, 3694266, 3694267, 1066216034, 1079111721])

    def test_the_rack_gets_every_effect_and_slot_switch_once(self):
        extra = make_racks.extra_params(live_checks.ROOT)
        self.assertEqual(len(extra), 19 + 8)
        self.assertEqual(make_racks.vst3_id(make_racks.PROGRAM), 0x70727374)  # JUCE's 'prst', not a hash
        self.assertEqual((extra[0], extra[18], extra[-1]),
                         (("fx_chorus_on", "Chorus On"), ("fx_reverb_qual", "Reverb Quality"), ("slot8_on", "Slot 8 On")))
        xml = '<ParameterSettings>\n\t\t\t\t\t\t\t<PluginParameterSettings Id="0"><ParameterId Value="3428" />\n\t\t\t\t\t\t</ParameterSettings>'
        new = make_racks.build(xml, extra)
        self.assertEqual(new.count("<PluginParameterSettings "), 1 + 27)
        self.assertEqual(make_racks.build(new, extra), new)


class StubLive(object):
    """Enough of Live for FxChecks.setup() to fail the ways it can."""
    def __init__(self, rack=True, params=("Reverb Mix",)):
        self.rack, self.params = rack, params

    def call(self, op, params=None, timeout=0):
        if op == "browser.search":
            return {"items": [{"name": "SQN Test FX VST3.adg", "path": ["user_library", "x"]}] if self.rack else []}
        if op == "device.params":
            return {"count": len(self.params), "parameters": [{"name": n} for n in self.params]}
        return {}


class SkipTests(unittest.TestCase):
    def go(self, **kw):
        rep = run.Report()
        runner = run.Runner(StubLive(**kw), rep, tempfile.gettempdir(), "000000")
        with tempfile.TemporaryDirectory() as d:
            live_checks.FxChecks(runner, dev_mailbox.Mailbox(d)).run_all()
        return rep.rows

    def test_missing_rack_skips_every_row_and_fails_none(self):
        rows = self.go(rack=False)
        self.assertEqual({r[2] for r in rows}, {"übersprungen"})
        self.assertIn("make_racks.py", rows[0][3])

    def test_rack_without_effect_parameters_is_skipped(self):
        self.assertEqual({r[2] for r in self.go(rack=True, params=("Device On", "K1"))}, {"übersprungen"})

    def test_a_step_that_stops_half_way_leaves_its_rows_not_run(self):
        with tempfile.TemporaryDirectory() as d:
            rowcover.start("sqn_live_tests", d)
            rep = run.Report()
            fx = live_checks.FxChecks(run.Runner(StubLive(), rep, d, "0"), dev_mailbox.Mailbox(d))

            def half():
                rowcover.SQN_COVERS("P2-3.4")
                rowcover.check(True)
                raise LiveError({"code": "X", "message": "boom"})
            fx.step("P2-3.4", "t", half)
            rows = read_rows(d)
        self.assertEqual((rows[0]["checks"], rows[0]["failures"]), (0, 0))
        self.assertEqual(rep.rows[0][2], "übersprungen")


if __name__ == "__main__":
    unittest.main()
