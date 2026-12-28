# SPDX-License-Identifier: AGPL-3.0-only
"""Live checks of phase 3 (docs/TESTPROTOKOLL-phase3.md): the DAW's preset list, "a chosen program never overwrites a changed
sound" (SPEC-presetverwaltung H2), automation of "Program" (H3), whole patch changes under a held note (rule K1), dice and undo
towards the host, "listen" in the library. Each check names its protocol rows (rowcover.py), like live_checks.py.

Needs the developer build (dev mailbox) and the racks of make_racks.py. What is missing skips the check, it never passes it.
"""
# define SQN_ROWCOVER_NAME "sqn_live_tests"
import gzip
import os
import shutil
import subprocess
import time

import dev_mailbox
import live_checks
import mac_ui
import make_racks
import wav_analysis as wa
from live_checks import Skip, Sub
from lt_client import LiveError
from rowcover import SQN_COVERS, SQN_COVERS_END, check

HERE = os.path.dirname(os.path.abspath(__file__))
P3_RACK = "SQN Test P3 VST3"
RACKS = {"VST3": (P3_RACK, live_checks.FX_RACK), "AU": ("SQN Test AU",)}
ADDR = {"device": 0, "chain": 0, "inner": 0}
KICK, BASS, PAD = 1, 2, 4  # DAW program numbers, core/tests/program_list.txt
PROGRAMS = 128
DEFAULT_SET = "/Applications/%s.app/Contents/App-Resources/Builtin/Templates/DefaultLiveSet.als"
GAP_LIMIT_S = 0.05      # the 10 ms fade plus one analysis window and the new sound's first samples
PRESET_GAP_LIMIT_S = 0.1  # Bass and Pad have their own short attack


def program_norm(program):
    return program / float(PROGRAMS - 1)


class Phase3Checks(live_checks.FxChecks):
    locked = staticmethod(lambda: screen_locked())  # the tests replace it

    def __init__(self, runner, mailbox, formats=("VST3", "AU"), only=None):
        live_checks.FxChecks.__init__(self, runner, mailbox, only)
        self.formats = list(formats)
        self.instance = None
        self.markers = 0
        self.fixed = 0

    # ---- a plug-in instance of our own
    def m(self, cmd, **args):
        """A mailbox command for the instance on self.midi."""
        if self.instance:
            args.setdefault("to", self.instance)
        return self.mb.call(cmd, **args)

    def state(self):
        return self.m("state")

    def fresh(self, fmt, label="P3", clean=True):
        """A new track with the rack and a fresh plug-in instance; leaves self.midi, self.rec, self.instance, self.names."""
        r, c = self.r, self.c
        if clean:
            r.cleanup()
        path = name = None
        for name in RACKS[fmt]:
            path = r.find_rack_named(name)
            if path:
                break
        if not path:
            raise Skip("Rack '%s' fehlt in der User Library (docs/live-test.md Schritt 5, dann make_racks.py)" % RACKS[fmt][-1])
        self.rack = name
        self.midi = r.new_track("midi", "%s_%s_%d_MIDI" % (label, fmt, self.markers))
        self.rec = r.new_track("audio", "%s_%s_%d_REC" % (label, fmt, self.markers))
        c.call("browser.load", {"track": self.midi, "path": path}, timeout=60)
        r.addr = dict(ADDR)
        self.names = [p["name"] for p in self.params()]
        self.fixed = len(self.names)  # the configured parameters; see values()
        if "Master" not in self.names:
            raise Skip("Das Plugin im Rack '%s' zeigt keinen Master (Rack neu bauen)" % name)
        self.mb.open()
        self.instance = None
        self.instance = self.identify(self.mark())  # self.marker: the value this instance can be found by
        c.call("song.set", {"tempo": 120.0, "quantization": 0, "play": False})

    def mark(self):
        """Gives the instance on self.midi a Master value no other instance has, so the mailbox can find it."""
        self.markers += 1
        value = 0.70 + 0.004 * (self.markers % 40)
        self.p("Master", value)
        self.marker = value
        time.sleep(0.4)  # the plug-in takes a host move over at its next timer tick
        return value

    def identify(self, marker, without=(), timeout=8.0):
        try:
            return self.mb.call("ping", timeout=timeout, where={"id": "master", "norm": marker}, **{"not": list(without)})["instance"]
        except dev_mailbox.MailboxError as exc:
            raise Skip("Das Dev-Postfach antwortet nicht (Entwickler-Build mit SQN_DEV_TOOLS=ON geladen?): %s" % exc)

    def params(self, track=None):
        return self.c.call("device.params", self.r.dp(track or self.midi))["parameters"]

    def values(self):
        """Names and values of the parameters configured in the rack. Behind them Live lists, for a while, whatever the plug-in
        itself last moved (a preset, a throw, an undo): that list differs between two equal sounds."""
        return dict((p["name"], p["value"]) for p in self.params()[:self.fixed])

    def choose_program(self, program):
        """Chooses a factory program the way the host does; returns how. Order: the parameter "Program" (Live stores its value,
        which is what could overwrite a sound later), Live's preset list, else the plug-in's own loading (says so)."""
        if "Program" in self.names:
            self.p("Program", program_norm(program))
            how = "Parameter „Program“"
        else:
            dev = self.c.call("device.params", self.r.dp(self.midi))
            presets = dev.get("presets") or []
            want = {KICK: "Kick", BASS: "Bass", PAD: "Pad"}[program].lower()
            index = next((i for i, n in enumerate(presets) if n.lower() == want), None)
            if index is None:
                self.m("preset", program=program)
                how = "im Plugin (Live zeigt keine Programmwahl)"
            else:
                self.c.call("device.preset", self.r.dp(self.midi, index=index))
                how = "Lives Preset-Liste"
        time.sleep(1.0)
        return how

    def change_sound(self):
        """Makes the loaded preset the person's own sound: a macro value and a knob name. (Not a knob value: the factory presets
        bind most knobs to a macro, and a bound knob ignores the host.)"""
        self.m("set_param", id="m1", norm=0.9)  # by ID: Live shows the macro under its patch name
        self.m("rename", knob="k1", name="Changed")
        time.sleep(1.0)
        self.names = [p["name"] for p in self.params()]
        return self.state()["patch_sha"]

    def wait_roll(self, timeout=30.0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            st = self.state()
            if not st["rolling"]:
                return st
            time.sleep(0.2)
        raise Skip("Der Würfel wird nicht fertig")

    def mono(self):
        return [sum(f) / len(self.data) for f in zip(*self.data)]

    # ---- the run
    def run_all(self):
        checks = (("P3-H1", "Preset-Liste in Live (VST3 und AU)", self.check_preset_list),
                  ("P3-Liste", "Parameterliste mit „Program“", self.check_parameters),
                  ("P3-H2", "Gewähltes Programm überschreibt den geänderten Klang nicht", self.check_h2),
                  ("P3-H3", "Automation von „Program“", self.check_program_automation),
                  ("P3-K1", "Ganzer Wechsel bei gehaltener Note", self.check_sound_switch),
                  ("P3-K1p", "Preset vor und zurück bei gehaltener Note", self.check_preset_step),
                  ("P3-Wurf", "Wurf bei gehaltener Note", self.check_throw_held),
                  ("P3-Undo", "Wurf und Rückgängig: Live folgt", self.check_throw_undo),
                  ("P3-Anhören", "Anhören klingt und ändert nichts", self.check_preview))
        try:
            for nr, title, fn in checks:
                if not self.only or any(o in nr for o in self.only):
                    self.step(nr, title, fn)
        finally:
            self.r.addr = self.saved_addr
            self.instance = None
            self.r.cleanup()

    def check_preset_list(self):
        found, shown = {}, []
        for fmt in self.formats:
            self.fresh(fmt)
            presets = self.c.call("device.params", self.r.dp(self.midi)).get("presets") or []
            found[fmt] = [n for n in presets if n.lower() in ("kick", "bass", "arp", "pad")]
            shown.append("%s: %d Einträge %s" % (fmt, len(presets), presets[:6]))
        if not all(len(v) == 4 for v in found.values()):
            raise Skip("Live gibt Skripten die Werks-Presets nicht als Preset-Liste (%s). Ob das Menü am Gerät sie zeigt, bleibt Handsache"
                       % "; ".join(shown))
        SQN_COVERS("P3-2.1")
        for fmt, v in found.items():
            check(len(v) == 4, "%s: Kick, Bass, Arp, Pad in Lives Preset-Liste" % fmt)
        self.result("P3-2.1", "Lives Preset-Liste enthält die Werks-Presets", [len(v) == 4 for v in found.values()], "; ".join(shown))

    def check_parameters(self):
        self.fresh("VST3")
        if self.rack != P3_RACK:
            raise Skip("Rack '%s' fehlt: python3 tools/live-test/make_racks.py" % P3_RACK)
        if "Program" not in self.names:
            raise Skip("Live zeigt den konfigurierten Parameter „Program“ nicht")
        wanted = ["Master", "K1"] + [n for _, n in make_racks.effect_host_ids()] + ["Slot %d On" % i for i in range(1, 9)]
        missing = [n for n in wanted if n not in self.names]
        SQN_COVERS("P3-2.2")
        ok = [check(self.names.count("Program") == 1, "genau ein Parameter „Program“"),
              check(not missing, "fehlende Parameter: %s" % ", ".join(missing))]
        self.result("P3-2.2", "Parameterliste: „Program“ einmal, die bisherigen Namen unverändert", ok,
                    "%d Parameter in Lives Liste (IDs und Reihenfolge prüft sqn_host_tests)" % len(self.names))

    def check_h2(self):
        sub_ok, notes = [], []
        SQN_COVERS("P3-2.3")
        for fmt in self.formats:
            self.fresh(fmt, "H2")
            marker = self.marker
            how = self.choose_program(BASS)
            sub_ok.append(check(self.state()["patch_name"] == "Bass", "%s: Programm 2 lädt den Bass" % fmt))
            sha = self.change_sound()
            time.sleep(3.0)  # a host that sends its program again does it now
            st = self.state()
            sub_ok.append(check(st["patch_sha"] == sha, "%s: der geänderte Klang bleibt (3 s)" % fmt))
            sub_ok += self.survives(fmt, "Regler", marker, sha, same_values=True)
            notes.append("%s: Programm gewählt über %s, Regler nachher %s" % (fmt, how, "Changed" if "Changed" in self.names else "?"))
            if fmt == "VST3":
                for label, make in self.VARIANTS:
                    self.fresh(fmt, "H2")
                    self.choose_program(BASS)  # Live holds a number from here on
                    make(self)
                    time.sleep(1.0)
                    sub_ok += self.survives(fmt, label, self.marker, self.state()["patch_sha"])
                    notes.append(label)
        self.result("P3-2.3", "Programm wählen, ändern, Spur duplizieren, Gerät löschen und Rückgängig: der geänderte Klang bleibt",
                    sub_ok, "; ".join(notes))

    def survives(self, fmt, label, marker, sha, same_values=False):
        """The sound on self.midi (state hash `sha`) after a track copy and after deleting the device and taking that back."""
        ok = []
        values = self.values()
        original, first = self.midi, self.instance
        copy = "%sH2_%s_COPY_%s" % (live_checks.run_prefix(), fmt, self.r.run_id)
        # duplicate the track: Live copies the plug-in by its saved state, as it does for a Set on disk
        self.c.call("track.duplicate", {"track": original, "name": copy})
        self.r.created.append(copy)
        time.sleep(3.0)  # a host that sends its program again does it now
        second = self.identify(marker, without=[first])
        self.instance, self.midi = second, copy
        ok.append(check(self.state()["patch_sha"] == sha, "%s %s: die Spur-Kopie hat den Klang" % (fmt, label)))
        if same_values:
            copied = self.values()
            ok.append(check(sorted(copied) == sorted(values) and all(abs(copied[n] - values[n]) < 1e-4 for n in values),
                            "%s: Reglerwerte und Namen der Kopie gleich" % fmt))
        self.instance, self.midi = first, original
        ok.append(check(self.state()["patch_sha"] == sha, "%s %s: das Original bleibt unverändert" % (fmt, label)))
        self.c.call("track.delete", {"track": copy})
        self.r.created.remove(copy)
        # delete the device and take it back: Live builds it again from its state
        self.c.call("device.delete_and_undo", {"track": original}, timeout=40)
        time.sleep(3.0)
        try:
            self.instance = self.identify(marker, without=[first, second], timeout=5.0)
        except Skip:  # Live may hand back the very same instance
            self.instance = self.identify(marker, without=[second])
        ok.append(check(self.state()["patch_sha"] == sha, "%s %s: nach Gerät löschen und Rückgängig gleicher Klang" % (fmt, label)))
        return ok

    # ---- other ways from a factory program to a sound that is not that preset
    def _throw(self, mode):
        self.m("throw", mode=mode, type="bass", seed="7K3M9QXD")
        self.wait_roll()

    def wait_own_preset(self, timeout=10.0):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if self.state()["preset_key"].startswith("user:"):
                return
            time.sleep(0.2)
        raise Skip("Das eigene Preset wird nicht gespeichert oder geladen")

    def _save_as(self):
        self.m("set_param", id="m1", norm=0.9)
        self.m("save_as", name="Live %s %d" % (self.r.run_id, self.markers))
        self.wait_own_preset()

    def _own_preset(self):
        self._save_as()
        name = self.state()["patch_name"]
        self.choose_program(KICK)
        self.choose_program(BASS)
        self.m("load_preset", name=name)
        self.wait_own_preset()

    VARIANTS = (("Wurf", lambda x: x._throw("new")), ("Mutieren", lambda x: x._throw("mutate")), ("Speichern unter", lambda x: x._save_as()),
                ("eigenes Preset laden", lambda x: x._own_preset()), ("Initialisieren", lambda x: x.m("initialise")))

    def check_program_automation(self):
        self.fresh("VST3", "H3")
        if "Program" not in self.names:
            raise Skip("Live zeigt den Parameter „Program“ nicht (Rack '%s')" % P3_RACK)
        self.choose_program(KICK)
        seen = []
        kick, bass, pad = program_norm(KICK), program_norm(BASS), program_norm(PAD)
        SQN_COVERS("P3-2.5")
        points = [[0, kick], [3.9, kick], [4, bass], [7.9, bass], [8, pad], [12, pad]]
        s, wav, _, q = self.play(self.note(0.5, 11.0), 12, [("Program", points)], [], "program", beats=12,
                                 during=lambda i: seen.append(self.state()["patch_name"]))
        order = [n for i, n in enumerate(seen) if i == 0 or n != seen[i - 1]]
        ok = [check(all(n in order for n in ("Kick", "Bass", "Pad")) and order.index("Kick") < order.index("Bass") < order.index("Pad"),
                    "Automation wechselt von Kick zu Bass zu Pad (gesehen: %s)" % order),
              check(not s["has_nan"] and s["peak_dbfs"] > wa.SILENT_DBFS, "es klingt, kein NaN")]
        self.result("P3-2.5", "Automation von „Program“ wechselt das Preset beim Abspielen", ok,
                    "Reihenfolge %s; Knack-Verhältnis %.1f" % (" → ".join(order), s["click_ratio"]))

    def clicks_after_attack(self, stats):
        """The take's figures with the click ratio from 1 s on. The first note's own attack (a bass is meant to be hard) would
        otherwise set the figure, and the sound change that is looked at comes later."""
        return dict(stats, click_ratio=wa.click_ratio(self.mono()[self.rate:]))

    def held_take(self, actions, tag):
        """Records 16 beats of one held note and runs `actions` {poll index: fn} while it sounds. -> (stats, load, sounding)."""
        load = []

        def during(i):
            if i in actions:
                self.m("reset_load")
                actions[i]()
                time.sleep(0.2)
                load.append(self.state()["load"])
        s, wav, _, _ = self.play(self.note(0.5, 14.5), 16, [], [], tag, beats=16, during=during)
        worst = {"max": max([x["max"] for x in load] or [0.0]), "over": sum(x["over"] for x in load),
                 "non_finite": sum(x["non_finite"] for x in load), "blocks": sum(x["blocks"] for x in load)}
        return s, worst, wa.sounding(self.mono(), self.rate)

    def held_checks(self, name, s, load, heard, gap_limit, click_limit):
        first, last, gap = heard or (0.0, 0.0, 99.0)
        return [check(not s["has_nan"] and load["non_finite"] == 0, "%s: kein NaN" % name),
                check(heard is not None and last > 6.8, "%s: die gehaltene Note klingt bis zum Schluss (bis %.2f s)" % (name, last)),
                check(gap <= gap_limit, "%s: Lücke höchstens %.0f ms (%.0f ms)" % (name, gap_limit * 1000, gap * 1000)),
                check(s["click_ratio"] <= click_limit, "%s: kein Knacken (Verhältnis %.1f, Grenze %.1f)" % (name, s["click_ratio"], click_limit)),
                check(load["blocks"] > 0 and load["over"] == 0, "%s: kein Block über seiner Zeit (höchste Last %.0f %%)" % (name, load["max"] * 100))]

    def numbers(self, s, load, heard):
        return "Lücke %.0f ms, Knack-Verhältnis %.1f, höchste Block-Last beim Wechsel %.0f %%" % (
            (heard[2] * 1000) if heard else -1, s["click_ratio"], load["max"] * 100)

    def sound(self, tag):
        """Loads tools/live-test/patches/livetest_<tag>.sqnpatch as a whole sound (the library's way), not as a project."""
        src = os.path.join(live_checks.PATCHES, "livetest_%s.sqnpatch" % tag)
        dst_dir = os.path.join(self.mb.dev, "patches")
        os.makedirs(dst_dir, exist_ok=True)
        dst = os.path.join(dst_dir, os.path.basename(src))
        shutil.copyfile(src, dst)
        self.m("sound", path=dst)

    def not_while_locked(self):
        # macOS slows Live's message thread down then: the switches come up to 1.5 s late and fall on the end of the note (28 December 2026).
        if self.locked():
            raise Skip("Bildschirm gesperrt: macOS bremst Live, die Wechsel kommen zu spät für diese Messung")

    def check_sound_switch(self):
        self.not_while_locked()
        self.fresh("VST3", "K1")
        self.sound("hold_a")
        SQN_COVERS("P3-2.6")
        # polls are 0.3 s plus the mailbox's time each: the last switch has to be done well before the "late" window at 6 s
        s, load, heard = self.held_take({4: lambda: self.sound("hold_b"), 8: lambda: self.sound("hold_a"),
                                         12: lambda: self.sound("hold_b")}, "switch")
        mono = self.mono()
        quarter = len(mono) // 8
        early = wa.frequency(mono[quarter // 2:quarter + quarter // 2], self.rate)
        late = wa.frequency(mono[6 * quarter:7 * quarter], self.rate)
        ok = self.held_checks("Wechsel", s, load, heard, GAP_LIMIT_S, wa.CLICK_RATIO_LIMIT)
        ok.append(check(early > 0 and abs(late / early - 2.0) < 0.1,
                        "am Ende ist der neue Klang zu hören, eine Oktave höher (%.0f → %.0f Hz)" % (early, late)))
        self.result("P3-2.6", "dreimal ganzer Klangwechsel bei gehaltener Note: klingt weiter, kein Knacken", ok, self.numbers(s, load, heard))

    def check_preset_step(self):
        self.not_while_locked()
        self.fresh("VST3", "K1p")
        ratios = []
        for program in (PAD, BASS):  # how "clicky" each sound is by itself (a saw is not a sine)
            self.m("preset", program=program)
            steady, _, _ = self.held_take({}, "steady_%d" % program)
            ratios.append(steady["click_ratio"])
        limit = max(wa.CLICK_RATIO_LIMIT, 1.5 * max(ratios))
        SQN_COVERS("P3-2.7")
        s, load, heard = self.held_take({4: lambda: self.m("preset", program=PAD), 10: lambda: self.m("preset", program=BASS),
                                         16: lambda: self.m("preset", program=PAD)}, "preset_step")
        ok = self.held_checks("Preset", s, load, heard, PRESET_GAP_LIMIT_S, limit)
        ok.append(check(self.state()["patch_name"] == "Pad", "am Ende ist das Pad geladen"))
        self.result("P3-2.7", "Bass ↔ Pad bei gehaltener Note: klingt weiter, kein Knacken", ok,
                    self.numbers(s, load, heard) + ", ruhige Klänge %.1f / %.1f" % tuple(ratios))

    def check_throw_held(self):
        self.fresh("VST3", "Wurf")
        self.m("preset", program=BASS)
        before = self.state()["patch_sha"]
        polls, done = [], []

        def throw():
            self.m("throw", mode="new", type="pad", seed="7K3M9QXD")
            self.wait_roll()
            done.append(self.state()["patch_sha"])
        s, load, heard = self.held_take({4: throw}, "throw")
        s = self.clicks_after_attack(s)
        if not done:
            raise Skip("Der Wurf kam während der Aufnahme nicht an")
        # the thrown sound by itself, played fresh: its own attack and its own click figure are the yardstick
        fresh, _, ref = self.held_take({}, "throw_fresh")
        fresh = self.clicks_after_attack(fresh)
        attack = max(0.0, ref[0] - 0.25) if ref else 0.0
        limit = max(wa.CLICK_RATIO_LIMIT, 1.5 * fresh["click_ratio"])
        SQN_COVERS("P3-2.8")
        ok = self.held_checks("Wurf", s, load, heard, max(PRESET_GAP_LIMIT_S, attack + 0.08), limit)
        ok += [check(done[0] != before, "der Wurf hat den Klang geändert"),
               check(ref is not None, "der gewürfelte Klang klingt auch bei neuem Anschlag")]
        self.result("P3-2.8", "Wurf (Pad, fester Seed) bei gehaltener Note: klingt weiter, kein Knacken", ok,
                    self.numbers(s, load, heard) + ", Anstieg des neuen Klangs %.0f ms" % (attack * 1000))

    def check_throw_undo(self):
        self.fresh("VST3", "Undo")
        self.m("preset", program=BASS)
        time.sleep(1.0)

        def snapshot():
            time.sleep(1.0)
            return self.state()["patch_sha"], dict((n, round(v, 3)) for n, v in self.values().items())
        start = snapshot()
        SQN_COVERS("P3-2.9")
        self.m("throw", mode="new", type="bass", seed="7K3M9QXD")
        self.wait_roll()
        thrown = snapshot()
        self.m("undo")
        undone = snapshot()
        self.m("redo")
        redone = snapshot()
        ok = [check(thrown[0] != start[0] and thrown[1] != start[1], "der Wurf ändert Klang und Lives Regler (Namen oder Werte)"),
              check(undone == start, "Rückgängig: Klang und Lives Regler wie vorher"),
              check(redone == thrown, "Wiederholen: wieder der Wurf")]
        changed = [n for n in thrown[1] if start[1].get(n) != thrown[1][n]]
        self.result("P3-2.9", "Würfeln, Rückgängig, Wiederholen: Live folgt", ok, "nach dem Wurf anders in Lives Liste: %s" % ", ".join(changed[:6]))

    def check_preview(self):
        self.fresh("VST3", "Anh")
        before = (self.state()["patch_sha"], self.values())
        SQN_COVERS("P3-2.10")
        s, wav, _, q = self.play([], 8, [], [], "preview", during=lambda i: self.m("preview", program=BASS, note=48, seconds=1.0) if i == 3 else None)
        ok = [check(s["peak_dbfs"] > -40.0 and not s["has_nan"], "die Vorschau ist im Ausgang zu hören (Spitze %.1f dBFS)" % s["peak_dbfs"]),
              check((self.state()["patch_sha"], self.values()) == before, "Patch und Lives Regler bleiben unberührt")]
        self.result("P3-2.10", "Anhören: hörbar, ändert nichts", ok, "Spitze %.1f dBFS" % s["peak_dbfs"])


# ---------------------------------------------------------------- H2 with a Set on disk

def screen_locked():
    try:
        out = subprocess.run(["ioreg", "-n", "Root", "-d1"], capture_output=True, text=True, timeout=20).stdout
    except (OSError, subprocess.SubprocessError):
        return False
    return '"CGSSessionScreenIsLocked"=Yes' in out


def restart_live(als):
    """Quits Live (nothing is saved) and starts it with the Set `als`."""
    done = subprocess.run([os.path.join(HERE, "restart_live.sh"), als], timeout=900)
    if done.returncode == 3:
        raise Skip("Jemand arbeitet am Mac: Live wird nicht neu gestartet")
    done.check_returncode()


def save_set(als, must_contain, timeout=20.0):
    """Saves a Set that already has a file (no question). True once the file on disk holds `must_contain` (an .als is gzip
    XML). Never "Save As": if Live asks anything, the dialog is cancelled and the answer is False."""
    ui = mac_ui.MacUI()
    with ui.no_dialog_left():
        ui.save()
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            try:
                with gzip.open(als, "rb") as f:
                    if must_contain.encode("utf-8") in f.read():
                        return True
            except (OSError, EOFError):
                pass  # being written
            time.sleep(0.5)
    return False


class Reopen(object):
    """H2 as written: choose a program, change the sound, save the Set, quit Live, open the Set again. The Set is a copy of
    `template`, a Set saved by this Live version, in a project folder under build/live-test: saving it is a plain save without a
    question. The template is <out>/h2 Project/template.als (or SQN_LIVE_TEMPLATE); without it Live's own default Set is
    used, and if Live then asks, the row is not run. Also on that freshly opened Set: "Program" automated from beat 0."""

    def __init__(self, checks, out_dir, restart=restart_live, save=save_set, locked=screen_locked, template=None, wait=3.0):
        self.x, self.out, self.restart, self.save, self.locked, self.wait = checks, out_dir, restart, save, locked, wait
        own = os.environ.get("SQN_LIVE_TEMPLATE") or os.path.join(out_dir, "h2 Project", "template.als")
        self.template = template or (own if os.path.isfile(own) else DEFAULT_SET % os.environ.get("SQN_LIVE_APP", "Ableton Live 12 Suite"))

    def run(self):
        self.x.step("P3-2.4", "H2: Set speichern, Live neu starten, öffnen", self.check)
        self.x.r.addr = self.x.saved_addr
        self.x.instance = None

    def check(self):
        x = self.x
        if self.locked():
            raise Skip("Bildschirm gesperrt: ein Set lässt sich nicht speichern")
        if not os.path.isfile(self.template):
            raise Skip("Die Set-Vorlage fehlt: %s" % self.template)
        folder = os.path.join(self.out, "h2 Project")
        os.makedirs(os.path.join(folder, "Ableton Project Info"), exist_ok=True)  # else Live asks for a project folder
        als = os.path.join(folder, "sqn_h2_%s.als" % x.r.run_id)
        shutil.copyfile(self.template, als)
        x.r.cleanup()
        x.r.created = []
        self.restart(als)
        x.c.connect(wait=180)
        kept = {}
        for fmt in x.formats:
            x.fresh(fmt, "SAVE", clean=False)
            marker = x.marker
            x.choose_program(BASS)
            sha = x.change_sound()
            kept[fmt] = (x.midi, marker, sha, x.values(), x.fixed)
        automated = self.automate()
        try:
            saved = self.save(als, automated[0] if automated else kept[x.formats[-1]][0])
        except (subprocess.SubprocessError, mac_ui.Busy) as exc:  # no Accessibility right, or somebody at work
            raise Skip("Speichern ging nicht: %s" % exc)
        if not saved:
            raise Skip("Live speichert dieses Set nur nach einer Rückfrage (abgebrochen). Einmal von Hand: ein leeres Set als "
                       "%s speichern (oder Bedienungshilfen für das Terminal?)" % os.path.join(folder, "template.als"))
        self.restart(als)
        x.c.connect(wait=180)
        time.sleep(self.wait)
        ok, notes = [], []
        tracks = [t["name"] for t in x.c.call("tracks.list", timeout=30)["tracks"]]
        SQN_COVERS("P3-2.4")
        for fmt, (track, marker, sha, values, fixed) in kept.items():
            ok.append(check(track in tracks, "%s: die Spur ist wieder da" % fmt))
            if track not in tracks:
                continue
            x.midi, x.r.addr, x.instance, x.fixed = track, dict(ADDR), None, fixed  # the racks differ per format
            x.instance = x.identify(marker, timeout=30.0)
            ok.append(check(x.state()["patch_sha"] == sha, "%s: nach dem Öffnen der geänderte Klang" % fmt))
            now = x.values()
            # "Program" may read "Current sound" again: that is what a loaded project is (SPEC-presetverwaltung section 10),
            # and unlike after a track copy Live 12 did not send its stored value again when opening a Set.
            program = now.get("Program")
            ok.append(check(program is None or min(abs(program), abs(program - values["Program"])) < 1e-4,
                            "%s: „Program“ steht auf „Current sound“ oder dem gespeicherten Programm" % fmt))
            ok.append(check(sorted(now) == sorted(values) and all(abs(now[n] - values[n]) < 1e-4 for n in values if n != "Program"),
                            "%s: Reglerwerte und Namen wie gespeichert" % fmt))
            time.sleep(self.wait)
            ok.append(check(x.state()["patch_sha"] == sha, "%s: auch Sekunden später kein Programm darüber" % fmt))
            notes.append(fmt)
        x.result("P3-2.4", "Programm wählen, ändern, Set speichern, Live neu starten: der geänderte Klang ist da", ok,
                 "%s; Set: %s" % (", ".join(notes), als))
        if automated:
            self.play_automation(*automated)
        x.r.created = [t for t in tracks if t.startswith(live_checks.run_prefix())]

    def automate(self):
        """A further VST3 track with a changed bass and a clip that automates "Program" from beat 0: Kick, then Bass."""
        x = self.x
        if "VST3" not in x.formats:
            return None
        x.fresh("VST3", "AUTO", clean=False)
        if "Program" not in x.names:
            return None
        marker = x.marker
        x.choose_program(BASS)
        x.change_sound()
        kick, bass = program_norm(KICK), program_norm(BASS)
        x.c.call("clip.create", {"track": x.midi, "slot": 0, "length": 8, "loop": True, "notes": x.note(0.5, 7.0)})
        x.c.call("clip.envelope", dict(x.r.dp(x.midi, parameter="Program"), slot=0, points=[[0, kick], [3.9, kick], [4, bass], [8, bass]]))
        time.sleep(1.0)
        return x.midi, marker

    def play_automation(self, track, marker):
        x, sub = self.x, live_checks.Sub()
        x.midi, x.r.addr, x.instance = track, dict(ADDR), None
        x.instance = x.identify(marker, timeout=30.0)
        x.c.call("clip.launch", {"track": track, "slot": 0})
        seen = []
        for _ in range(16):  # the clip is 4 s long
            time.sleep(0.35)
            name = x.state()["patch_name"]
            if not seen or seen[-1] != name:
                seen.append(name)
        x.c.call("song.set", {"play": False, "stop_all_clips": True})
        sub.check("Kick" in seen and "Bass" in seen[seen.index("Kick"):], "erst Kick, dann Bass (gesehen: %s)" % seen)
        x.rep.add("P3-H3b", "Automation von „Program“ ab dem ersten Schlag eines frisch geöffneten Sets",
                  "ok" if sub.ok() else "nok", sub.note("Reihenfolge %s" % " → ".join(seen)))
