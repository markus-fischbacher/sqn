# SPDX-License-Identifier: AGPL-3.0-only
"""run.py's flow against a scripted stand-in for Live (catches typos and logic slips; says nothing about real Live)."""
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)
import run  # noqa: E402
from test_wav import sine, write_wav, RATE  # noqa: E402


class StubLive(object):
    def __init__(self, tmp, params=("m1", "k1", "Master")):
        self.tmp, self.names, self.values, self.pending, self.n = tmp, params, {}, {}, 0
        self.automated = False
        self.reads = 0

    def send(self, op, params=None, timeout=0):
        self.n += 1
        self.pending[self.n] = (op, params)
        return self.n

    def wait(self, req, timeout=0):
        op, params = self.pending.pop(req)
        return self.call(op, params)

    def call(self, op, params=None, timeout=0):
        params = params or {}
        if op == "browser.search":
            return {"items": [{"name": "Sine Qua Non", "path": ["plugins", "VST3", "Sine Qua Non"]},
                              {"name": "Sine Qua Non", "path": ["plugins", "Audio Units", "Sine Qua Non"]}]}
        if op == "device.params":
            return {"name": "Sine Qua Non", "class_name": "PluginDevice", "count": len(self.names),
                    "parameters": [{"index": i, "name": n} for i, n in enumerate(self.names)]}
        if op == "device.param":
            name = params["parameter"]
            if "value" in params:
                self.values[name] = params["value"]
            elif self.automated:  # a falling ramp while "playing"
                self.reads += 1
                return {"value": max(0.0, 1.0 - 0.1 * self.reads), "min": 0.0, "max": 1.0}
            return {"value": self.values.get(name, 0.6), "min": 0.0, "max": 1.0}
        if op == "clip.envelope":
            self.automated, self.reads = True, 0
            return {"mode": "events"}
        if op == "record.resample":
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


class RunTests(unittest.TestCase):
    def go(self, **kw):
        with tempfile.TemporaryDirectory() as tmp:
            rep = run.Report()
            r = run.Runner(StubLive(tmp, **kw), rep, tmp, "000000")
            r.run_format("VST3", "VST3", "1.1, 1.2", "1.3", "5")
            return rep.rows, r

    def test_happy_path_all_ok(self):
        rows, r = self.go()
        self.assertEqual([x for x in rows if x[2] != "ok"], [], rows)
        self.assertIn("5.6", [x[0] for x in rows])
        self.assertEqual(r.lom_findings[0][1], 3)

    def test_missing_params_are_manual_not_failed(self):
        rows, _ = self.go(params=("Device On",))
        self.assertEqual([x[0] for x in rows if x[2] == "manuell"], ["5.5", "5.2/5.4", "5.6"])
        self.assertEqual([x for x in rows if x[2] == "nok"], [])

    def test_report_markdown(self):
        rep = run.Report()
        rep.add("1.3", "x", "ok", "a|b")
        text = rep.markdown(["h"], [])
        self.assertIn("| 1.3 | x | ok | a/b |", text)
        self.assertIn("Bleibt manuell", text)


if __name__ == "__main__":
    unittest.main()
