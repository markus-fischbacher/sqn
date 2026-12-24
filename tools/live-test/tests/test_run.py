# SPDX-License-Identifier: AGPL-3.0-only
"""run.py's flow against a scripted stand-in for Live (catches typos and logic slips; says nothing about real Live)."""
import json
import os
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)
import run  # noqa: E402
from test_wav import sine, write_wav, RATE  # noqa: E402


class StubLive(object):
    def __init__(self, tmp, params=("m1", "k1", "Master"), rack=False, bare_params=None, refuse_envelope=False):
        self.rack, self.bare_params, self.refuse_envelope = rack, bare_params, refuse_envelope
        self.loaded, self.calls = [], []
        self.tmp, self.names, self.values, self.pending, self.n = tmp, params, {}, {}, 0
        self.automated = False
        self.reads = 0
        self.takes = []  # the parameter values at each recording

    def send(self, op, params=None, timeout=0):
        self.n += 1
        self.pending[self.n] = (op, params)
        return self.n

    def wait(self, req, timeout=0):
        op, params = self.pending.pop(req)
        return self.call(op, params)

    def call(self, op, params=None, timeout=0):
        params = params or {}
        self.calls.append((op, params))
        if op == "browser.search" and params.get("category") == "user_library":
            assert params["under"] == run.RACK_UNDER
            return {"items": [{"name": "SQN Test VST3.adg", "path": ["user_library"] + run.RACK_UNDER + ["SQN Test VST3.adg"]}]
                    if self.rack and "vst3" in params["query"].lower() else []}
        if op == "browser.load":
            self.loaded.append(params["path"])
        if op in ("device.params", "device.param", "clip.envelope"):
            in_rack = "chain" in params
            assert in_rack == (self.rack and self.loaded[-1][0] == "user_library"), params
            if in_rack:
                assert (params["device"], params["chain"], params["inner"]) == (0, 0, 0)
        if op == "browser.search":
            return {"items": [{"name": "Sine Qua Non", "path": ["plugins", "VST3", "Sine Qua Non"]},
                              {"name": "Sine Qua Non", "path": ["plugins", "Audio Units", "Sine Qua Non"]}]}
        if op == "device.params":
            names = self.names if "chain" in params or self.bare_params is None else self.bare_params
            return {"name": "Sine Qua Non", "class_name": "PluginDevice", "count": len(names),
                    "parameters": [{"index": i, "name": n} for i, n in enumerate(names)]}
        if op == "device.param":
            name = params["parameter"]
            if "value" in params:
                self.values[name] = params["value"]
            elif self.automated:  # a falling ramp while "playing"
                self.reads += 1
                return {"value": max(0.0, 1.0 - 0.1 * self.reads), "min": 0.0, "max": 1.0}
            return {"value": self.values.get(name, 0.6), "min": 0.0, "max": 1.0}
        if op == "clip.envelope":
            if self.refuse_envelope:
                raise run.LiveError({"code": "LIVE_ERROR", "message": "no envelope"})
            self.automated, self.reads = True, 0
            return {"mode": "events"}
        if op == "record.resample":
            self.takes.append(dict(self.values))
            amp = 0.05 + 0.5 * self.values.get("k1", 0.6)  # louder with k1
            data = sine(RATE * 2, amp)
            if self.automated:
                data = [v * (1 - i / len(data)) for i, v in enumerate(data)]
            path = os.path.join(self.tmp, "rec%d.wav" % self.n)
            write_wav(path, [data, data], "f32")
            return {"file_path": path, "length": 8}
        if op == "tracks.list":
            return {"tracks": []}
        return {}


@mock.patch("time.sleep", lambda s: None)  # run.py waits for a real Live while a take plays; the stub needs no time (as in test_phase3)
class RunTests(unittest.TestCase):
    def go(self, values=(), **kw):
        with tempfile.TemporaryDirectory() as tmp:
            rep = run.Report()
            live = StubLive(tmp, **kw)
            live.values.update(values)
            r = run.Runner(live, rep, tmp, "000000")
            r.run_format("VST3", "VST3", "1.1, 1.2", "1.3", "5")
            self.live = live
            return rep.rows, r

    def test_rack_is_used_and_addressed(self):
        rows, r = self.go(rack=True)
        self.assertEqual([x for x in rows if x[2] != "ok"], [], rows)
        self.assertEqual(self.live.loaded[0][0], "user_library")
        self.assertIn("Rack", r.lom_note["VST3"])
        self.assertTrue(any(op == "clip.envelope" and "chain" in p for op, p in self.live.calls))

    def test_missing_rack_falls_back_to_bare_plugin(self):
        rows, r = self.go(rack=False)
        self.assertEqual(self.live.loaded[0][0], "plugins")
        self.assertIn("nicht in der User Library", r.lom_note["VST3"])
        self.assertEqual([x for x in rows if x[2] == "nok"], [])

    def test_unconfigured_rack_falls_back(self):
        rows, r = self.go(rack=True, params=("Device On",), bare_params=("m1", "k1", "Master"))
        self.assertEqual([p[0] for p in self.live.loaded], ["user_library", "plugins"])
        self.assertIn("nur 1 Parameter", r.lom_note["VST3"])
        self.assertEqual([x for x in rows if x[2] != "ok"], [], rows)

    def test_envelope_refused_is_manual(self):
        rows, _ = self.go(rack=True, refuse_envelope=True)
        self.assertEqual([x[0] for x in rows if x[2] == "manuell"], ["5.6"])
        self.assertEqual([x for x in rows if x[2] == "nok"], [])

    def test_happy_path_all_ok(self):
        rows, r = self.go()
        self.assertEqual([x for x in rows if x[2] != "ok"], [], rows)
        self.assertIn("5.6", [x[0] for x in rows])
        self.assertEqual(r.lom_findings[0][1], 3)

    def test_missing_params_are_manual_not_failed(self):
        rows, _ = self.go(params=("Device On",))
        self.assertEqual([x[0] for x in rows if x[2] == "manuell"], ["5.5", "5.2/5.4", "5.6"])
        self.assertEqual([x for x in rows if x[2] == "nok"], [])

    def test_level_checks_use_the_default_levels_and_restore(self):
        # A rack saved with Master far down (the peak limit of 2.8 could never fail like that).
        rows, _ = self.go(rack=True, values={"Master": 0.22, "k1": 0.9})
        for take in self.live.takes[:2]:  # Init note, chord
            self.assertAlmostEqual(take["Master"], run.LEVEL_DEFAULTS["master"])
            self.assertAlmostEqual(take["k1"], run.LEVEL_DEFAULTS["k1"])
        self.assertAlmostEqual(self.live.values["Master"], 0.22)
        self.assertAlmostEqual(self.live.values["k1"], 0.9)
        self.assertIn("vorher", next(x[3] for x in rows if x[0] == "2.8"))

    def test_rack_without_master_cannot_pass_the_peak_limit(self):
        rows, _ = self.go(rack=True, params=("m1", "k1"))
        self.assertEqual(next(x[2] for x in rows if x[0] == "2.8"), "manuell")

    def test_level_defaults_are_the_init_patch(self):
        path = os.path.join(run.ROOT, "presets", "factory", "init.sqnpatch")
        with open(path, encoding="utf-8") as fh:
            init = json.load(fh)
        self.assertAlmostEqual(run.LEVEL_DEFAULTS["master"], (init["settings"]["master_gain_db"] + 60.0) / 72.0)
        self.assertEqual(run.LEVEL_DEFAULTS["k1"], init["knobs"]["k1"]["default"])

    def test_report_markdown(self):
        rep = run.Report()
        rep.add("1.3", "x", "ok", "a|b")
        text = rep.markdown(["h"], [])
        self.assertIn("| 1.3 | x | ok | a/b |", text)
        self.assertIn("Bleibt manuell", text)


if __name__ == "__main__":
    unittest.main()
