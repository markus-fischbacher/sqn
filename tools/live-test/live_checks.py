# SPDX-License-Identifier: AGPL-3.0-only
"""Live checks per protocol row (docs/TESTPROTOKOLL-phase1.md, -phase2.md) that need the effects rack and the plug-in's dev mailbox.

Each check says which protocol rows it covers (SQN_COVERS, see rowcover.py) and writes its result into the same row files the C++ tests write,
so tools/protocol/auto_fill fills those rows too. A row is "auto ok" only if its check really ran and passed. What cannot be checked without
a person (the export dialog, the plug-in window) is not mapped and stays on the protocol list; docs/PLAN-testautomatik.md says which.

Needs: Live with SQN_Test, the plug-in built with SQN_DEV_TOOLS (the mailbox, src/plugin/DevMailbox.h), the rack "SQN Test FX VST3"
(make_racks.py builds it from the rack saved by hand). If one of them is missing, the checks are skipped ("übersprungen") and the rows
stay "nicht gelaufen"; they are never reported ok.
"""
# define SQN_ROWCOVER_NAME "sqn_live_tests"
import os
import shutil
import statistics
import time

import dev_mailbox
import make_racks
import wav_analysis as wa
from lt_client import LiveError
from rowcover import SQN_COVERS, SQN_COVERS_ABORT, SQN_COVERS_END, check, current

FX_RACK = "SQN Test FX VST3"
HERE = os.path.dirname(os.path.abspath(__file__))
PATCHES = os.path.join(HERE, "patches")
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
NOTE = 60  # C3 in Live's naming
SWITCHES = ("Chorus On", "Delay On", "Delay Sync", "Delay PingPong", "Reverb On")


def run_prefix():
    import run
    return run.PREFIX


class Sub(object):
    """The sub-checks of a report line that is not mapped to a protocol row (no SQN_COVERS): check() keeps the text of every one, so a nok names
    what failed. note() is the line's note with "; FEHLT: ..." appended when something failed."""

    def __init__(self):
        self.items = []

    def check(self, ok, what):
        self.items.append((bool(ok), what))
        return bool(ok)

    def ok(self):
        return all(o for o, _ in self.items)

    def note(self, text):
        bad = [w for o, w in self.items if not o]
        return text + ("; FEHLT: " + " | ".join(bad) if bad else "")


class Skip(Exception):
    """The check cannot run here (no rack, no mailbox, Live refuses something): reported as skipped, not as failed."""


def echo_onsets(mono, rate, window_ms=5.0, rel=0.1):
    """Start times (s) of the bursts in a take: windows whose peak is above `rel` of the take's peak, rising edges only."""
    w = max(1, int(rate * window_ms / 1000.0))
    peaks = [max(abs(x) for x in mono[i:i + w]) for i in range(0, len(mono) - w, w)]
    if not peaks:
        return []
    limit = max(peaks) * rel
    out, above = [], False
    for i, p in enumerate(peaks):
        if p >= limit and not above:
            out.append(i * w / float(rate))
        above = p >= limit
    return out


def spacing(onsets, merge_s=0.05):
    """Median gap between bursts (bursts closer than `merge_s` count as one)."""
    gaps = [b - a for a, b in zip(onsets, onsets[1:]) if b - a > merge_s]
    return statistics.median(gaps) if gaps else None


class FxChecks(object):
    def __init__(self, runner, mailbox, only=None):
        self.only = only
        self.r, self.c, self.mb, self.rep = runner, runner.c, mailbox, runner.rep
        self.midi = self.rec = None
        self.saved_addr = runner.addr

    # ---- helpers
    def setup(self):
        r, c = self.r, self.c
        path = r.find_rack_named(FX_RACK)
        if not path:
            raise Skip("Rack '%s' fehlt in der User Library: python3 tools/live-test/make_racks.py" % FX_RACK)
        self.midi, self.rec = r.new_track("midi", "FX_MIDI"), r.new_track("audio", "FX_REC")
        c.call("browser.load", {"track": self.midi, "path": path}, timeout=60)
        r.addr = {"device": 0, "chain": 0, "inner": 0}
        dev = c.call("device.params", r.dp(self.midi))
        self.names = [p["name"] for p in dev["parameters"]]
        if "Reverb Mix" not in self.names:
            raise Skip("Das Plugin im Rack zeigt die Effekt-Regler nicht (%d Parameter): make_racks.py erneut ausführen" % dev["count"])
        try:
            self.mb.open()
            self.mb.call("ping", timeout=8)
        except dev_mailbox.MailboxError:
            raise Skip("Das Dev-Postfach antwortet nicht: das Plugin in Live ist kein Entwickler-Build (cycle.sh baut mit SQN_DEV_TOOLS=ON)")
        self.patch("init")
        c.call("song.set", {"tempo": 120.0, "quantization": 0, "play": False})

    def teardown(self):
        self.r.addr = self.saved_addr
        try:
            self.mb.call("clear_ignored", timeout=3)
        except dev_mailbox.MailboxError:
            pass

    def patch(self, name):
        """Loads a patch into the plug-in through the mailbox. 'init' = presets/factory/init.sqnpatch, others from tools/live-test/patches."""
        src = os.path.join(ROOT, "presets", "factory", "init.sqnpatch") if name == "init" else os.path.join(PATCHES, "livetest_%s.sqnpatch" % name)
        dst_dir = os.path.join(self.mb.dev, "patches")
        os.makedirs(dst_dir, exist_ok=True)
        dst = os.path.join(dst_dir, os.path.basename(src))
        shutil.copyfile(src, dst)
        res = self.mb.call("load_patch", path=dst)
        if not res.get("session_ok", True):
            raise Skip("Patch '%s' lädt, aber mit Formelfehler" % name)
        self.mb.call("clear_ignored")

    def p(self, name, value=None):
        """Reads (or sets) a plug-in parameter by Live's name; value is Live's own 0..1."""
        args = dict(parameter=name)
        if value is not None:
            args["value"] = value
        return self.c.call("device.param", self.r.dp(self.midi, **args))

    def host(self, hid, norm):
        """Sets a host parameter by ID through the mailbox (for the ones the rack does not show, e.g. k3)."""
        self.mb.call("set_param", id=hid, norm=norm)

    def play(self, notes, length, envelopes=(), watch=(), tag="x", beats=None, during=None):
        """Records `beats` of the master while a clip with `notes` and the automation `envelopes` [(name, points)] plays.
        Returns (stats, wav path, {name: values polled while recording}, rms quarters in dBFS)."""
        c, r = self.c, self.r
        beats = beats or length
        c.call("clip.create", {"track": self.midi, "slot": 0, "length": length, "loop": True, "notes": notes})
        for name, points in envelopes:
            try:
                c.call("clip.envelope", dict(r.dp(self.midi, parameter=name), slot=0, points=points))
            except LiveError as exc:
                raise Skip("Live legt keine Hüllkurve für '%s' an: %s" % (name, exc))

        # Poll for the whole take (at 120 BPM, the tempo every watched check runs at), not for a fixed 3 s: the recording starts a little after
        # this call, so a short window can miss the end of the automation (the "Slot 2 On" check did, now and then).
        polls = max(10, int(beats * 0.5 / 0.3) + 2)

        def poll():
            seen = dict((n, []) for n in watch)
            for _ in range(polls):
                time.sleep(0.3)
                for n in watch:
                    seen[n].append(c.call("device.param", r.dp(self.midi, parameter=n))["value"])
                if during:
                    during(_)
            return seen
        stats, wav, seen = r._record(self.midi, self.rec, "fx_" + tag, beats, during=poll if (watch or during) else None)
        c.call("clip.delete", {"track": self.midi, "slot": 0})
        rate, _, data = wa.read_wav(wav)
        q = len(data[0]) // 4
        quarters = [wa.analyze([ch[i * q:(i + 1) * q] for ch in data])["rms_dbfs"] for i in range(4)]
        self.rate, self.data = rate, data
        return stats, wav, seen or {}, quarters

    def note(self, start=0.5, duration=7.0, pitch=NOTE, velocity=100):
        return [{"pitch": pitch, "start_time": start, "duration": duration, "velocity": velocity}]

    @staticmethod
    def follows(values, rising=True):
        """The polled values run along the automation: several distinct steps in one direction over a good part of the range. The clip
        loops after the take, so values after the wrap (a jump back by more than 0.3) are not looked at."""
        run = [values[0]]
        for v in values[1:]:
            if (v - run[-1]) * (1 if rising else -1) < -0.3:
                break
            run.append(v)
        distinct = len(set(round(v, 3) for v in run))
        span = (run[-1] - run[0]) if rising else (run[0] - run[-1])
        return distinct >= 4 and span > 0.4

    def step(self, nr, title, fn):
        """Runs one check; a Skip or a Live/mailbox error means the check did not run (no result for its rows)."""
        try:
            fn()
        except (Skip, LiveError, dev_mailbox.MailboxError, OSError) as exc:
            SQN_COVERS_ABORT()  # half done is not run: the rows must not turn ok from the checks that happened to pass
            self.rep.add(nr, title, "übersprungen", str(exc))
        else:
            SQN_COVERS_END()

    def result(self, nr, title, ok_list, note):
        """One report line for a check: ok if every check of the scope passed; the failed ones are named in the note."""
        rec = current()
        bad = [what for (_, line, what) in rec.failed if line == rec.line]
        self.rep.add(nr, title, "ok" if all(ok_list) else "nok", note + ("; FEHLT: " + " | ".join(bad) if bad else ""))

    # ---- the checks
    def run_all(self):
        try:
            self.setup()
        except (Skip, LiveError) as exc:
            for nr in ("P2-3.4", "P2-3.7", "P2-7.9", "P2-7.11", "P2-11.7 (Teil)", "P1-5.7"):
                self.rep.add(nr, "Live-Prüfung mit Effekt-Rack", "übersprungen", str(exc))
            return
        try:
            for nr, title, fn in (("P2-3.7", "Morph-Regler und XY-Pad automatisieren", self.check_morph_xy),
                                  ("P2-3.4", "Automation eines gebundenen Reglers wird ignoriert und gemeldet", self.check_bound_automation),
                                  ("P2-7.9", "Effekt-Regler: Namen, Schalter, Automation", self.check_effect_params),
                                  ("P2-11.7 (Teil)", "Slot-Schalter automatisieren", self.check_slot_switch),
                                  ("P2-7.11", "Delay folgt dem Live-Tempo", self.check_delay_tempo),
                                  ("P2-7.8 (Teil)", "Schwanz: gemeldet und in der Wiedergabe bis zum Ende", self.check_tail),
                                  ("P2-7.10 (Teil)", "Zustand mit Effekten durch Lives Speichern/Laden des Plugin-Zustands", self.check_state_copy),
                                  ("P1-5.7", "Regler umbenennen, Name in Lives Liste", self.check_rename)):
                if not self.only or any(o in nr for o in self.only):
                    self.step(nr, title, fn)
        finally:
            self.teardown()

    def check_morph_xy(self):
        self.patch("morph")
        SQN_COVERS("P2-3.7")
        self.p("Morph1", 0.0)
        s, wav, seen, q = self.play(self.note(), 8, [("Morph1", [[0, 0], [8, 1]])], ["Morph1"], "morph")
        ok = [check(self.follows(seen["Morph1"]), "Morph1 folgt der Automation"),
              check(q[3] - q[0] > 3.0, "Morph1 ändert den Klang (Viertel 1 → 4: %.1f dB)" % (q[3] - q[0])),
              check(not wa.problems(s), "Morph1: " + "; ".join(wa.problems(s)))]
        notes = ["Morph1: Parameter %.2f→%.2f, Pegel %.1f→%.1f dBFS, Knack-Verhältnis %.1f" % (
            seen["Morph1"][0], seen["Morph1"][-1], q[0], q[3], s["click_ratio"])]
        self.patch("xy")
        for axis, other in (("XY X", "XY Y"), ("XY Y", "XY X")):
            self.p(other, 1.0)
            self.p(axis, 0.0)
            s, wav, seen, q = self.play(self.note(), 8, [(axis, [[0, 0], [8, 1]])], [axis], "xy_" + axis[-1].lower())
            ok += [check(self.follows(seen[axis]), "%s folgt der Automation" % axis),
                   check(q[3] - q[0] > 6.0, "%s ändert den Klang (Viertel 1 → 4: %.1f dB)" % (axis, q[3] - q[0])),
                   check(not wa.problems(s), "%s: %s" % (axis, "; ".join(wa.problems(s))))]
            notes.append("%s: Pegel %.1f→%.1f dBFS, Knack-Verhältnis %.1f" % (axis, q[0], q[3], s["click_ratio"]))
        self.patch("init")
        self.result("P2-3.7", "Morph1, XY X, XY Y automatisieren: Parameter folgt, Klang ändert sich, kein Knacken", ok, "; ".join(notes))

    def check_bound_automation(self):
        self.patch("init")
        SQN_COVERS("P2-3.4")
        self.mb.call("bind", knob="k1", macro="m1")
        self.host("m1", 0.5)  # by ID: Live shows the macro under its patch name
        self.mb.call("clear_ignored")
        s, wav, seen, q = self.play(self.note(), 8, [("K1", [[0, 1], [8, 0]])], ["K1"], "bound_k1")
        ev = [e for e in self.mb.call("state")["ignored"] if not e["effect"]]
        gaps = [b["ms"] - a["ms"] for a, b in zip(ev, ev[1:])]
        halves = s["rms_halves_db"]
        ok = [check(abs(halves[0] - halves[1]) < 1.0, "der gebundene K1 ändert den Pegel nicht (Hälften %.1f / %.1f dBFS)" % tuple(halves)),
              check(s["peak_dbfs"] > wa.SILENT_DBFS, "es klingt (Makro M1 = 0.5)"),
              check(len(ev) >= 1 and all(e["index"] == 0 and e["macro"] == 1 for e in ev), "Meldung für K1/M1 kommt an (%d)" % len(ev)),
              check(len(ev) <= 3, "höchstens eine Meldung je 2 s (%d in der Aufnahme)" % len(ev)),
              check(all(g >= 1900.0 for g in gaps), "Abstand der Meldungen ≥ 2 s (%s ms)" % ", ".join("%.0f" % g for g in gaps))]
        # the same for a bound effect control
        self.mb.call("unbind", knob="k1")
        self.mb.call("bind_fx", id="fx_reverb_mix", macro="m2")
        self.p("Reverb On", 1.0)
        self.mb.call("clear_ignored")
        s2, wav2, seen2, q2 = self.play(self.note(), 8, [("Reverb Mix", [[0, 1], [8, 0]])], ["Reverb Mix"], "bound_fx")
        fx = [e for e in self.mb.call("state")["ignored"] if e["effect"]]
        ok += [check(len(fx) >= 1 and all(e["macro"] == 2 for e in fx), "Meldung für den gebundenen Effekt-Regler (%d)" % len(fx))]
        self.patch("init")
        self.result("P2-3.4", "gebundener K1 und gebundener Reverb Mix: Automation ruht, Meldung höchstens alle 2 s", ok,
                    "K1: %d Meldungen, Pegel %.1f/%.1f dBFS; Reverb Mix: %d Meldungen" % (len(ev), halves[0], halves[1], len(fx)))

    def check_effect_params(self):
        self.patch("init")
        names = [name for _, name in make_racks.effect_host_ids(ROOT)]
        SQN_COVERS("P2-7.9")
        ok = [check(all(n in self.names for n in names), "alle 19 Effekt-Regler in Lives Liste (fehlt: %s)" % ", ".join(n for n in names if n not in self.names))]
        shown = []
        for n in SWITCHES:
            texts = []
            for v in (0.0, 1.0):
                texts.append(self.p(n, v).get("display"))
            want = ["Free", "Tempo"] if n == "Delay Sync" else ["Off", "On"]  # Delay Sync is a choice between free time and tempo
            ok.append(check(texts == want, "%s: Anzeige %s (%s)" % (n, "/".join(want), "/".join(map(str, texts)))))
            shown.append("%s %s" % (n, "/".join(map(str, texts))))
        self.p("Delay Sync", 1.0)
        self.p("Reverb On", 1.0)
        self.p("Delay On", 0.0)
        self.p("Reverb Decay", 0.6)
        self.p("Reverb Mix", 0.0)
        self.p("Delay Feedback", 0.0)
        s, wav, seen, q = self.play(self.note(0.5, 0.5), 8, [("Reverb Mix", [[0, 0], [8, 1]]), ("Delay Feedback", [[0, 0], [8, 1]])],
                                    ["Reverb Mix", "Delay Feedback"], "effect_params")
        ok += [check(self.follows(seen["Reverb Mix"]), "Reverb Mix folgt der Automation"),
               check(self.follows(seen["Delay Feedback"]), "Delay Feedback folgt der Automation"),
               check(q[3] > -70.0, "der Hall ist am Ende noch zu hören (Mix steigt, Viertel 4: %.1f dBFS)" % q[3]),
               check(not wa.problems(s), "Automation ohne Knacken: " + "; ".join(wa.problems(s)))]
        self.p("Reverb On", 0.0)
        self.patch("init")
        self.result("P2-7.9", "19 Effekt-Namen, Schalter Aus/An, Reverb Mix und Delay Feedback automatisiert", ok,
                    "Schalter: %s; Reverb Mix %.2f→%.2f; Pegel im letzten Viertel %.1f dBFS; Knack-Verhältnis %.1f" % (
                        ", ".join(shown), seen["Reverb Mix"][0], seen["Reverb Mix"][-1], q[3], s["click_ratio"]))

    def check_slot_switch(self):
        self.patch("init")
        # Not mapped to row 11.7: its second half (a switch moved in the plug-in window is recorded as automation) cannot be tested, see below.
        sub = Sub()
        sub.check(all(("Slot %d On" % i) in self.names for i in range(1, 9)), "Slot 1 On … Slot 8 On in Lives Liste")
        texts = [self.p("Slot 1 On", v).get("display") for v in (0.0, 1.0)]
        sub.check(texts == ["Off", "On"], "Slot 1 On: Anzeige Aus/An (%s)" % "/".join(map(str, texts)))
        self.p("Slot 1 On", 1.0)
        # slot 2 is the oscillator of Init: off = silence; the switch at beat 4 must fade, not cut
        self.p("Slot 2 On", 1.0)
        pts = [[0, 1], [3.99, 1], [4, 0], [8, 0]]
        s, wav, seen, q = self.play(self.note(0.5, 7.0), 8, [("Slot 2 On", pts), ("Slot 1 On", [[0, 1], [8, 1]])], ["Slot 2 On"], "slot_switch")
        # the switch was on when the take began and off later (the take and the polling start a moment apart, so look for the order, not for fixed positions)
        seq = seen["Slot 2 On"]
        first_on = next((i for i, v in enumerate(seq) if v > 0.5), None)
        went_off = first_on is not None and any(v < 0.5 for v in seq[first_on:])
        sub.check(went_off, "Slot 2 On folgt der Automation: erst An, dann Aus (gelesen: %s)" % ", ".join("%.1f" % v for v in seq))
        sub.check(q[0] > -40.0 and q[3] < q[0] - 30.0, "Klang an, dann aus (Viertel %.1f … %.1f dBFS)" % (q[0], q[3]))
        sub.check(s["click_ratio"] < wa.CLICK_RATIO_LIMIT, "Überblendung statt Knacken (Knack-Verhältnis %.1f)" % s["click_ratio"])
        self.p("Slot 2 On", 1.0)
        self.rep.add("P2-11.7 (Teil)", "Slot-Schalter: in Lives Liste, automatisiert, schaltet mit Überblendung (Aufnehmen einer Bedienung im Plugin-Fenster bleibt von Hand: "
                     "Live schreibt Bewegungen, die das Plugin selbst meldet, nicht in eine Session-Hüllkurve)", "ok" if sub.ok() else "nok",
                    sub.note("Pegel Viertel 1…4: %s dBFS; Knack-Verhältnis %.1f" % (", ".join("%.1f" % x for x in q), s["click_ratio"])))

    def echo_spacing(self, tempo, tag):
        c = self.c
        c.call("song.set", {"tempo": float(tempo)})
        time.sleep(0.5)  # the plug-in reads the host tempo per block; let a few blocks pass
        s, wav, seen, q = self.play(self.note(0.5, 0.1, velocity=127), 8, [], [], tag, beats=8)
        mono = [sum(f) / len(self.data) for f in zip(*self.data)]
        return spacing(echo_onsets(mono, self.rate)), s

    def check_delay_tempo(self):
        self.patch("init")
        c = self.c
        SQN_COVERS("P2-7.11")
        try:
            self.mb.call("unbind", knob="k3")  # Init's macro M2 drives k3; the check sets the knob itself
            self.host("k3", 1.0)  # fast release: short clean bursts
            self.p("Delay On", 1.0)
            self.p("Delay Sync", 1.0)
            self.p("Delay Note", 5.0 / 12.0)  # 1/8
            self.p("Delay Mix", 0.5)
            self.p("Delay Feedback", 0.6 / 0.95)
            fast, s1 = self.echo_spacing(120, "delay_120")
            slow, s2 = self.echo_spacing(60, "delay_60")
            ok = [check(fast is not None and abs(fast - 0.25) < 0.015, "120 BPM: Echos im Abstand 1/8 = 0,25 s (gemessen %s)" % fast),
                  check(slow is not None and abs(slow - 0.5) < 0.015, "60 BPM: Abstand 0,5 s (gemessen %s)" % slow)]
            # tempo change while it plays: a sustained note, the delay time follows without a click
            c.call("song.set", {"tempo": 120.0})
            held = self.note(0.5, 7.0)
            s3, wav3, _, q3 = self.play(held, 8, [], [], "delay_change", beats=8,
                                        during=lambda i: c.call("song.set", {"tempo": 60.0}) if i == 3 else None)
            ok.append(check(not wa.problems(s3), "Tempowechsel mitten im Echo: " + "; ".join(wa.problems(s3))))
            self.result("P2-7.11", "Delay 1/8 bei 120 und 60 BPM, Tempowechsel bei laufender Wiedergabe", ok,
                        "Abstand %.3f s bei 120, %.3f s bei 60 BPM; Knack-Verhältnis beim Wechsel %.1f" % (fast or -1, slow or -1, s3["click_ratio"]))
        finally:
            c.call("song.set", {"tempo": 120.0})
            self.host("k3", 12.0 / 100.0)
            self.patch("init")

    def check_tail(self):
        """Row 7.8 without the export dialog: the tail the plug-in reports to the host, and that it is really audible in Live's playback."""
        self.patch("init")
        self.p("Reverb On", 1.0)
        self.p("Reverb Mix", 0.5)
        self.p("Reverb Decay", 0.4)
        self.p("Delay On", 1.0)
        self.p("Delay Mix", 0.5)
        self.p("Delay Feedback", 0.9 / 0.95)
        # The tail comes from the values the audio thread took over (SqnProcessor::processBlock); Live may not have run a block since the
        # values were set. So wait until the plug-in reports a tail (a block has passed), instead of reading once.
        tail, end = 0.0, time.monotonic() + 8.0
        while True:
            tail = self.mb.call("state")["tail_seconds"]
            if tail > 3.0 or time.monotonic() >= end:
                break
            time.sleep(0.2)
        s, wav, seen, q = self.play(self.note(0.5, 0.25), 16, [], [], "tail", beats=16)
        sub = Sub()
        sub.check(tail > 3.0, "gemeldete Schwanzlänge über 3 s (%.1f s)" % tail)
        sub.check(tail < 120.0, "gemeldete Schwanzlänge unter 120 s (%.1f s)" % tail)
        sub.check(q[3] > -70.0, "Pegel im letzten Viertel über -70 dBFS (%.1f)" % q[3])
        self.rep.add("P2-7.8 (Teil)", "Schwanz mit Hall und Rückkopplung 0,9: gemeldete Länge und Wiedergabe bis zum Ende (Export-Dialog bleibt von Hand)",
                     "ok" if sub.ok() else "nok",
                     sub.note("gemeldete Schwanzlänge %.1f s; Pegel letztes Viertel (6 s bis 8 s) %.1f dBFS" % (tail, q[3])))
        self.p("Reverb On", 0.0)
        self.p("Delay On", 0.0)
        self.patch("init")

    def check_state_copy(self):
        """Row 7.10 without a Set file: Live copies a track by saving the plug-in's state and loading it into a new instance (the same
        calls as saving and reopening a Set). Effects, switches and a renamed knob must come out the same."""
        c, r = self.c, self.r
        self.patch("init")
        for name, v in (("Reverb On", 1.0), ("Reverb Mix", 0.7), ("Chorus On", 1.0), ("Chorus Depth", 0.8), ("Delay Note", 8.0 / 12.0),
                        ("Delay Feedback", 0.5), ("Slot 1 On", 0.0)):
            self.p(name, v)
        self.mb.call("rename", knob="k1", name="Tone")
        time.sleep(0.8)
        copy = "%sFX_COPY_%s" % (run_prefix(), self.r.run_id)
        c.call("track.duplicate", {"track": self.midi, "name": copy})
        self.r.created.append(copy)
        time.sleep(1.0)
        a = c.call("device.params", r.dp(self.midi))["parameters"]
        b = c.call("device.params", r.dp(copy))["parameters"]
        same_names = [p["name"] for p in a] == [p["name"] for p in b]
        diff = [p["name"] for p, q in zip(a, b) if abs(p["value"] - q["value"]) > 1e-4]
        sub = Sub()
        sub.check(same_names and "Tone" in [p["name"] for p in b], "Parameternamen der Kopie gleich, 'Tone' vorhanden")
        sub.check(not diff, "Werte der Kopie gleich (abweichend: %s)" % ", ".join(diff))
        sub.check(abs(next(p["value"] for p in b if p["name"] == "Reverb Mix") - 0.7) < 1e-3, "Reverb Mix der Kopie = 0.7")
        self.rep.add("P2-7.10 (Teil)", "Plugin-Zustand mit Effekten, Schaltern und umbenanntem Regler durch Lives Spur-Kopie (Set speichern, Live neu starten, "
                     "Phase-1-Projekt laden bleiben von Hand)", "ok" if sub.ok() else "nok",
                     sub.note("%d Parameter verglichen; Namen gleich: %s; abweichende Werte: %s" % (len(a), same_names, ", ".join(diff) or "keine")))
        c.call("track.delete", {"track": copy})
        self.r.created.remove(copy)
        self.patch("init")

    def check_rename(self):
        self.patch("init")
        SQN_COVERS("P1-5.7")
        c, r = self.c, self.r
        env = [("K1", [[0, 1], [8, 0]])]
        c.call("clip.create", {"track": self.midi, "slot": 0, "length": 8, "loop": True, "notes": self.note()})
        c.call("clip.envelope", dict(r.dp(self.midi, parameter="K1"), slot=0, points=env[0][1]))
        self.mb.call("rename", knob="k1", name="Cutoff")
        time.sleep(0.6)
        listed = [p["name"] for p in c.call("device.params", r.dp(self.midi))["parameters"]]
        ok = [check("Cutoff" in listed and "K1" not in listed, "Lives Parameterliste zeigt 'Cutoff' statt 'K1'"),
              check(self.mb.call("host_param", id="k1")["name"] == "Cutoff", "das Plugin nennt den Regler 'Cutoff'")]
        info = c.call("clip.envelope_info", dict(r.dp(self.midi, parameter="Cutoff"), slot=0, times=[0.0, 4.0, 7.9]))
        ok.append(check(info["exists"] and info["values"][0] > info["values"][1] > info["values"][2], "die aufgenommene Automation bleibt nach dem Umbenennen"))
        c.call("clip.delete", {"track": self.midi, "slot": 0})
        # the automation keeps running: record it with the new name
        s, wav, seen, q = self.play(self.note(), 8, [("Cutoff", [[0, 1], [8, 0]])], ["Cutoff"], "renamed")
        ok.append(check(self.follows(seen["Cutoff"], rising=False) and s["rms_halves_db"][0] - s["rms_halves_db"][1] > 3.0,
                        "die Automation läuft unter dem neuen Namen weiter (Pegel fällt %.1f dB)" % (s["rms_halves_db"][0] - s["rms_halves_db"][1])))
        self.mb.call("rename", knob="k1", name="")
        time.sleep(0.6)
        listed = [p["name"] for p in c.call("device.params", r.dp(self.midi))["parameters"]]
        ok.append(check("K1" in listed and "Cutoff" not in listed, "leerer Name: zurück auf 'K1' in Lives Liste"))
        self.result("P1-5.7", "Regler 'Cutoff' nennen, Automation läuft weiter, leerer Name geht zurück", ok, "Live-Liste vorher/nachher geprüft")
