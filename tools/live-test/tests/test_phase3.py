# SPDX-License-Identifier: AGPL-3.0-only
"""live_phase3.py against a scripted stand-in for Live and the dev mailbox. Catches typos and logic slips, and shows that the checks
do fail when the plug-in misbehaves; it says nothing about real Live."""
import gzip
import json
import math
import os
import sys
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, ".."))
sys.path.insert(0, HERE)
import dev_mailbox  # noqa: E402
import live_phase3 as p3  # noqa: E402
import make_racks  # noqa: E402
import rowcover  # noqa: E402
import run  # noqa: E402
from test_wav import RATE, write_wav  # noqa: E402

NAMES = ["Device On", "Master", "Helligkeit", "K1"] + [n for _, n in make_racks.effect_host_ids()] + \
        ["Slot %d On" % i for i in range(1, 9)] + ["Program"]
FACTORY = {1: "Kick", 2: "Bass", 3: "Arp", 4: "Pad"}


class Instance(object):
    count = 0

    def __init__(self, copy_of=None):
        Instance.count += 1
        self.id = "i%d" % Instance.count
        self.sound = dict(copy_of.sound) if copy_of else {"name": "Init", "k1": "K1", "m1": 0.3, "program": 0, "dice": ""}
        self.values = dict(copy_of.values) if copy_of else dict((n, 0.5) for n in NAMES)
        self.history, self.redo = [], []

    def names(self):
        return [self.sound["k1"] if n == "K1" else n for n in NAMES]

    def sha(self):
        return json.dumps(self.sound, sort_keys=True)

    def change(self, **kw):
        self.history.append(dict(self.sound))
        self.redo = []
        self.sound.update(kw)


class World(object):
    """Live (the client) and the mailbox of the plug-ins in it. `faults`: what the fake plug-in does wrong."""

    def __init__(self, tmp, faults=(), presets=True):
        self.tmp, self.faults, self.presets = tmp, set(faults), presets
        self.tracks = {}  # name -> Instance or None
        self.pending, self.n, self.clip = {}, 0, {}
        self.automating = self.previewed = self.switched = False
        self.automation_reads = 0
        self.dev = os.path.join(tmp, "dev")
        self.saved = None

    # ---- the client
    def send(self, op, params=None, timeout=0):
        self.n += 1
        self.pending[self.n] = (op, params)
        self.previewed = self.switched = False
        return self.n

    def wait(self, req, timeout=0):
        return self.call(*self.pending.pop(req))

    def connect(self, wait=0.0):
        return {}

    def instance(self, params):
        return self.tracks[params["track"]]

    def call(self, op, params=None, timeout=0):
        params = params or {}
        if op == "browser.search":
            return {"items": [{"name": params["query"] + ".adg", "path": ["user_library", params["query"]]}]}
        if op == "track.create":
            self.tracks[params["name"]] = None
        elif op == "track.delete":
            del self.tracks[params["track"]]
        elif op == "tracks.list":
            return {"tracks": [{"name": n, "managed": True} for n in self.tracks]}
        elif op == "browser.load":
            self.tracks[params["track"]] = Instance()
        elif op == "track.duplicate":
            copy = Instance(self.instance(params))
            if "overwrites" in self.faults:  # the host sends its stored program again
                copy.sound.update(name=FACTORY.get(copy.sound["program"], "Init"), k1="K1", m1=0.3)
            self.tracks[params["name"]] = copy
        elif op == "device.delete_and_undo":
            self.tracks[params["track"]] = Instance(self.instance(params))
        elif op == "device.params":
            i = self.instance(params)
            data = {"name": "Sine Qua Non", "class_name": "PluginDevice", "count": len(NAMES),
                    "parameters": [{"index": n, "name": name, "value": i.values[NAMES[n]], "min": 0.0, "max": 1.0}
                                   for n, name in enumerate(i.names())]}
            if self.presets:
                data["presets"] = ["Current sound", "Kick", "Bass", "Arp", "Pad"]
            return data
        elif op == "device.preset":
            self.instance(params).change(name=FACTORY[params["index"]], program=params["index"])
        elif op == "device.param":
            i = self.instance(params)
            names = i.names()
            key = NAMES[names.index(params["parameter"])]
            if "value" in params:
                i.values[key] = params["value"]
                if key == "Program":
                    program = int(round(params["value"] * 127))
                    i.change(name=FACTORY[program], program=program, k1="K1", m1=0.3)
            return {"value": i.values[key], "min": 0.0, "max": 1.0}
        elif op == "clip.create":
            self.clip = params
        elif op == "clip.envelope":
            self.automating, self.automation_reads = True, 0
        elif op == "record.resample":
            return self.record(params["beats"])
        return {}

    def record(self, beats):
        total = int(beats * 0.5 * RATE)
        notes = self.clip.get("notes") or []
        data = [0.0] * total
        if notes:
            start = int(notes[0]["start_time"] * 0.5 * RATE)
            end = min(total, start + int(notes[0]["duration"] * 0.5 * RATE))
            for i in range(start, end):
                hz = 200.0 if not (self.switched and i > total // 2) else 400.0
                data[i] = 0.3 * min(1.0, (i - start) / 200.0) * math.sin(2 * math.pi * hz * i / RATE)
            if "gap" in self.faults and self.switched:
                data[total // 2:total // 2 + RATE // 2] = [0.0] * (RATE // 2)
        elif self.previewed:
            data[RATE:RATE + RATE // 2] = [0.3 * math.sin(2 * math.pi * 200 * i / RATE) for i in range(RATE // 2)]
        self.automating = False
        path = os.path.join(self.tmp, "take%d.wav" % self.n)
        write_wav(path, [data, data], "f32")
        self.n += 1
        return {"file_path": path, "length": beats}

    # ---- the mailbox
    def open(self):
        os.makedirs(self.dev, exist_ok=True)

    def find(self, args):
        for i in [x for x in self.tracks.values() if x]:
            if args.get("to") not in (None, i.id) or i.id in args.get("not", []):
                continue
            where = args.get("where")
            if where and abs(i.values["Master"] - where["norm"]) > 1e-4:
                continue
            return i
        raise dev_mailbox.MailboxError("no answer")

    def mail(self, cmd, timeout=10.0, **args):
        i = self.find(args)
        if cmd == "ping":
            return {"ok": True, "instance": i.id}
        if cmd == "state":
            name = i.sound["name"]
            if self.automating:
                self.automation_reads += 1
                name = "Kick" if self.automation_reads < 8 else "Bass" if self.automation_reads < 14 else "Pad"
            return {"patch_name": name, "patch_sha": i.sha(), "preset_key": i.sound.get("key", ""), "rolling": False,
                    "load": {"blocks": 10, "over": 0, "non_finite": 0, "max": 0.2}}
        if cmd == "set_param":
            i.change(m1=args["norm"])
        elif cmd in ("save_as", "load_preset"):
            i.change(name=args["name"], program=0, key="user:" + args["name"])
        elif cmd == "initialise":
            i.change(name="Init", program=0, key="")
        elif cmd == "rename":
            i.change(k1=args["name"] or "K1")
        elif cmd == "preset":
            i.change(name=FACTORY[args["program"]], program=args["program"], k1="K1", m1=0.3)
        elif cmd == "sound":
            self.switched = True
            i.change(name="Live test hold " + args["path"][-len("a.sqnpatch")].upper(), program=0)
        elif cmd == "throw":
            self.switched = True
            i.change(name="Throw", dice=args["seed"] + args["type"], k1="Vibrato")
        elif cmd == "undo":
            if "undo" not in self.faults:
                i.redo.append(dict(i.sound))
                i.sound = i.history.pop()
        elif cmd == "redo":
            if i.redo:
                i.sound = i.redo.pop()
        elif cmd == "preview":
            self.previewed = True
        return {"ok": True}


class Mailbox(object):
    def __init__(self, world):
        self.world, self.dev = world, world.dev

    def open(self):
        self.world.open()

    def call(self, cmd, timeout=10.0, **args):
        return self.world.mail(cmd, timeout, **args)


def checks(tmp, only=None, formats=("VST3", "AU"), locked=False, **kw):
    world = World(tmp, **kw)
    rep = run.Report()
    runner = run.Runner(world, rep, tmp, "000000")
    x = p3.Phase3Checks(runner, Mailbox(world), formats, only)
    x.locked = lambda: locked  # not the state of the Mac the tests run on
    return world, rep, x


def results(rep):
    return dict((r[0], r[2]) for r in rep.rows)


@mock.patch("time.sleep", lambda s: None)
class Phase3Tests(unittest.TestCase):
    def run_checks(self, **kw):
        with tempfile.TemporaryDirectory() as d:
            rowcover.start("sqn_live_tests", d)
            world, rep, x = checks(d, **kw)
            x.run_all()
            rowcover.current().end()
            path = os.path.join(d, "sqn_live_tests.jsonl")
            rows = []
            if os.path.isfile(path):
                with open(path, encoding="utf-8") as f:
                    rows = [json.loads(line) for line in f]
            self.assertEqual(world.tracks, {})  # everything it made is gone
        return results(rep), rows, rep

    def test_a_well_behaved_plugin_passes_every_row(self):
        got, rows, rep = self.run_checks()
        self.assertEqual(got, dict(("P3-2.%d" % n, "ok") for n in (1, 2, 3, 5, 6, 7, 8, 9, 10)), rep.rows)
        self.assertEqual(sum(x["failures"] for x in rows), 0)
        self.assertEqual(sorted(r for x in rows for r in x["rows"]), sorted(got))

    def test_a_program_sent_again_is_a_failure(self):
        got, rows, _ = self.run_checks(faults=["overwrites"], only=["H2"])
        self.assertEqual(got, {"P3-2.3": "nok"})
        self.assertGreater(rows[0]["failures"], 0)

    def test_a_gap_after_the_switch_is_a_failure(self):
        got, _, _ = self.run_checks(faults=["gap"], only=["P3-K1"])
        self.assertEqual(got["P3-2.6"], "nok")

    def test_a_locked_screen_skips_the_timed_switches(self):
        got, rows, _ = self.run_checks(locked=True)
        self.assertNotIn("nok", got.values())
        self.assertFalse({"P3-2.6", "P3-2.7"} & {r for x in rows for r in x["rows"]})
        self.assertEqual(got["P3-2.8"], "ok")

    def test_an_undo_that_does_nothing_is_a_failure(self):
        got, _, _ = self.run_checks(faults=["undo"], only=["Undo"])
        self.assertEqual(got, {"P3-2.9": "nok"})

    def test_without_a_preset_list_h1_is_not_run(self):
        got, rows, _ = self.run_checks(presets=False, only=["H1"])
        self.assertEqual(got, {"P3-H1": "übersprungen"})
        self.assertEqual(rows, [])

    def reopen(self, d, save_ok=True, locked=False, forget=False):
        world, rep, x = checks(d)
        template = os.path.join(d, "Default.als")
        with gzip.open(template, "wb") as f:
            f.write(b"<Ableton/>")
        opened = []

        def restart(als):
            opened.append(als)
            if len(opened) == 1:
                world.tracks = {}
            else:  # a new process: new instances from the saved state
                world.tracks = dict((n, Instance(i) if i else None) for n, i in world.tracks.items())
                if forget:
                    for i in world.tracks.values():
                        if i:
                            i.sound.update(name="Bass", m1=0.3, k1="K1")
        rowcover.start("sqn_live_tests", d)
        p3.Reopen(x, d, restart=restart, save=lambda als, text: save_ok, locked=lambda: locked, template=template, wait=0).run()
        rowcover.current().end()
        return results(rep), opened, world

    def test_reopen(self):
        with tempfile.TemporaryDirectory() as d:
            got, opened, _ = self.reopen(d)
            self.assertEqual(got, {"P3-2.4": "ok", "P3-H3b": "ok"})
            self.assertEqual(len(opened), 2)
            self.assertEqual(opened[0], opened[1])  # a copy of the template, saved and opened again
            self.assertTrue(opened[0].startswith(os.path.join(d, "h2 Project")))

    def test_reopen_fails_when_the_sound_is_lost(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(self.reopen(d, forget=True)[0]["P3-2.4"], "nok")

    def test_reopen_is_not_run_when_it_cannot_save(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(self.reopen(d, save_ok=False)[0], {"P3-2.4": "übersprungen"})
            got, opened, _ = self.reopen(d, locked=True)
            self.assertEqual(got, {"P3-2.4": "übersprungen"})
            self.assertEqual(opened, [])


if __name__ == "__main__":
    unittest.main()
