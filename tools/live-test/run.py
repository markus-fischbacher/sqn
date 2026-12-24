#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Runs the automatable Live steps of docs/TESTPROTOKOLL-phase1.md through the SQN_Test Remote Script.

Python 3 stdlib only, runs outside Live. See tools/live-test/README.md.
"""

import argparse
import datetime
import glob
import os
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dev_mailbox  # noqa: E402
import live_checks  # noqa: E402
import live_phase3  # noqa: E402
import rowcover  # noqa: E402
import wav_analysis as wa  # noqa: E402
from lt_client import Client, LiveError  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PREFIX = "SQN_TEST_"
FORMATS = {"VST3": ("vst3",), "AU": ("audiounit", "au", "auv2")}  # Live 12 lists AUs under "AUv2"
BEATS = 8  # two bars of 4/4
RACKS = {"VST3": "SQN Test VST3", "AU": "SQN Test AU"}  # Instrument Racks Maxx saved with the plugin configured
RACK_UNDER = ["Presets", "Instruments", "Instrument Rack"]
RACK_ADDR = {"device": 0, "chain": 0, "inner": 0}  # rack -> chain 0 -> plugin
BARE_ADDR = {"device": 0}
C3, CHORD = 60, [48, 55, 60, 64, 67, 72]  # Live names MIDI 60 "C3"
# A saved rack keeps the levels it was saved with (Master far down), so that a peak limit could never fail. The level checks run
# with the Init patch's own values, as positions 0..1 of the host parameter: Master -6.02 dB of -60..12, K1 0.6 of 0..1.
LEVEL_DEFAULTS = {"master": (-6.020599913279624 + 60.0) / 72.0, "k1": 0.6}
# Notes start on beat 1, not 0: recording starts with the clip, so an onset at 0 gets cut mid-wave (false click).

# What stays manual, and why. (protocol number, step, reason)
MANUAL = [
    ("1.4, 1.5", "Fenstergröße, Zustand nach Schließen/Öffnen", "GUI des Plugins; Live-Skripte erreichen das Fenster nicht"),
    ("2.2–2.5", "Werks-Presets Kick/Bass/Arp/Pad", "SQN meldet nur 1 Host-Programm (getNumPrograms = 1); ein Preset lässt sich nur im Plugin-Menü wählen"),
    ("2.6, 2.7", "Pegel-/Lautheitsziele", "Hörentscheidung"),
    ("3.x", "Formeln tippen, Tastatur, Fehlermeldung, Hilfe", "Texteingabe im Plugin-Fenster"),
    ("4.x", "Referenz und Tooltips", "GUI"),
    ("5.7 (Doppelklick im Fenster)", "Regler umbenennen", "Das Umbenennen in Lives Liste prüft der Effekt-Teil (P1-5.7, über das Dev-Postfach); der Doppelklick selbst ist `sqn_ui_tests`"),
    ("P2-7.8, P2-7.10, P2-11.7 (Rest)", "Export-Dialog, Set speichern und Live neu starten, Bedienung im Fenster als Automation aufnehmen",
     "Dialoge und Fenster; der Effekt-Teil meldet die prüfbaren Teile als „(Teil)“, die Zeilen bleiben ohne Auto-Eintrag"),
    ("6.x", "Schweres Patch laden", "Datei-Dialog im Plugin; kein Host-Weg"),
    ("7.1–7.4, 7.7, 7.8", "Mono/Legato/Glide, Stimmenzahl, Unison", "Einstellungen sind bewusst nicht automatisierbar, nur im Plugin"),
    ("7.5, 7.6", "Pitch-Bend", "Lives Skript-API kennt keine Pitch-Bend-Hüllkurve in Clips"),
    ("8.x", "Arp, Skalenwechsel, Transport gestoppt", "Preset-Wahl und Skala nur im Plugin; Noten bei gestopptem Transport brauchen MIDI-Eingabe"),
    ("9.1–9.4, 9.6", "Patch speichern/laden, kaputte Datei", "Datei-Dialog im Plugin"),
    ("10.x", "Aliasing und Filter hören", "Hörentscheidung"),
    ("12.x", "Logic Pro", "anderer Host"),
]


class Report(object):
    def __init__(self):
        self.rows = []

    def add(self, nr, step, result, note=""):
        self.rows.append((nr, step, result, note))
        print("  %-9s %-6s %s %s" % (nr, result, step, ("– " + note) if note else ""))
        sys.stdout.flush()

    def markdown(self, header, extra):
        lines = ["# Live-Testlauf (automatisch)", ""] + header + ["", "## Automatisch geprüfte Schritte", "",
                 "| Nr | Schritt | Ergebnis | Notiz |", "| --- | --- | --- | --- |"]
        for nr, step, result, note in self.rows:
            lines.append("| %s | %s | %s | %s |" % (nr, step, result, note.replace("|", "/").replace("\n", " ")))
        lines += ["", "## Bleibt manuell", "", "| Nr | Schritt | Grund |", "| --- | --- | --- |"]
        lines += ["| %s | %s | %s |" % m for m in MANUAL]
        return "\n".join(lines + extra + [""])

    def failed(self):
        return [r for r in self.rows if r[2] == "nok"]

    def skipped(self):
        return [r for r in self.rows if r[2] == "übersprungen"]


def fmt_db(x):
    return "%.1f" % x


class Runner(object):
    def __init__(self, client, report, out_dir, run_id):
        self.c, self.rep, self.out, self.run_id = client, report, out_dir, run_id
        self.created = []
        self.lom_findings = []  # (format, parameter count, first names)
        self.addr = BARE_ADDR  # where the plugin sits on the MIDI track
        self.lom_note = {}  # tag -> how the plugin was loaded

    # ---- helpers
    def new_track(self, kind, label):
        name = "%s%s_%s" % (PREFIX, label, self.run_id)
        self.c.call("track.create", {"name": name, "kind": kind})
        self.created.append(name)
        return name

    def take(self, midi, rec, notes, tag, beats=BEATS, length=None):
        """Play `notes` on `midi` and record the master output on `rec`; returns (stats, wav path)."""
        self.c.call("clip.create", {"track": midi, "slot": 0, "length": length or beats, "notes": notes, "loop": True})
        return self._record(midi, rec, tag, beats)

    def _record(self, midi, rec, tag, beats, during=None):
        req = self.c.send("record.resample", {"track": rec, "slot": 0, "beats": beats,
                                              "launch": [{"track": midi, "slot": 0}]}, timeout=beats + 40.0)
        seen = during() if during else None
        result = self.c.wait(req, 90)
        dst = os.path.join(self.out, "%s_%s.wav" % (self.run_id, tag))
        shutil.copyfile(result["file_path"], dst)
        self.c.call("clip.launch", {"track": midi, "slot": 0, "action": "stop"})
        self.c.call("song.set", {"play": False})
        _, _, channels = wa.read_wav(dst)
        return wa.analyze(channels), dst, seen

    def dp(self, track, **extra):
        """Params for a device op: track plus the plugin's address (rack or bare)."""
        d = {"track": track}
        d.update(self.addr)
        d.update(extra)
        return d

    def find_rack(self, fmt):
        """Browser path of the saved rack for `fmt` in the user library, or None."""
        return self.find_rack_named(RACKS[fmt])

    def find_rack_named(self, name):
        """Browser path of the rack `name` in the user library, or None."""
        want = name.lower()
        try:
            hits = self.c.call("browser.search", {"category": "user_library", "query": name, "under": RACK_UNDER,
                                                  "limit": 20}, timeout=120)["items"]
        except LiveError:
            return None
        for h in hits:
            if h["name"].lower() in (want, want + ".adg"):
                return h["path"]
        return None

    def load_plugin(self, fmt, tag, nr_load, plugin_path):
        """New MIDI + REC track, plugin loaded: via the saved rack when it exists and works, else bare.
        Returns (midi, rec, dev) and sets self.addr."""
        rep, c = self.rep, self.c
        midi, rec = self.new_track("midi", fmt + "_MIDI"), self.new_track("audio", fmt + "_REC")
        rack, why = self.find_rack(fmt), ""
        if rack:
            try:
                c.call("browser.load", {"track": midi, "path": rack}, timeout=60)
                self.addr = RACK_ADDR
                dev = c.call("device.params", self.dp(midi))
                if dev["count"] < 2:  # only "Device On": the rack was saved without a configured plugin
                    why = "Rack geladen, aber das Plugin darin zeigt nur %d Parameter" % dev["count"]
                else:
                    how = "Rack '%s' (%s)" % (RACKS[fmt], "/".join(rack))
            except LiveError as exc:
                why = "Rack lässt sich nicht laden/adressieren: %s" % exc
            if why:
                self.c.call("track.delete", {"track": midi})
                self.created.remove(midi)
                midi = self.new_track("midi", fmt + "_MIDI")
        else:
            why = "Rack '%s' nicht in der User Library (Presets/Instruments/Instrument Rack) gefunden" % RACKS[fmt]
        if why:
            self.addr = BARE_ADDR
            c.call("browser.load", {"track": midi, "path": plugin_path}, timeout=60)
            dev = c.call("device.params", self.dp(midi))
            how = "nacktes Plugin (%s); Parameter-Schritte „manuell“, wenn die LOM sie nicht zeigt" % why
        self.lom_note[tag] = how
        rep.add(nr_load, "Plugin auf MIDI-Spur laden (%s)" % tag, "ok",
                "Weg: %s. Gerät '%s' (%s), Preset-Liste: %s" % (how, dev["name"], dev["class_name"], dev.get("presets", "nicht in LOM")))
        return midi, rec, dev

    def stats_note(self, s, wav):
        return "Spitze %s dBFS, RMS %s dBFS, Knack-Verhältnis %.1f, %s" % (
            fmt_db(s["peak_dbfs"]), fmt_db(s["rms_dbfs"]), s["click_ratio"], os.path.basename(wav))

    # ---- one plugin format
    def run_format(self, fmt, tag, nr_load, nr_sound, param_nr):
        rep, c = self.rep, self.c
        hits = c.call("browser.search", {"query": "Sine Qua Non", "category": "plugins", "limit": 20}, timeout=60)["items"]
        mine = [h for h in hits if len(h["path"]) > 1 and h["path"][1].lower().replace(" ", "") in FORMATS[fmt]]
        if not mine:
            rep.add(nr_load, "Plugin im Live-Browser (%s)" % tag, "nok",
                    "nicht gefunden; Treffer: %s" % [h["path"] for h in hits])
            return
        rep.add(nr_load, "Plugin im Live-Browser (%s)" % tag, "ok", "/".join(mine[0]["path"]))
        midi, rec, dev = self.load_plugin(fmt, tag, nr_load, mine[0]["path"])
        names = [p["name"] for p in dev["parameters"]]
        self.lom_findings.append((tag, dev["count"], names[:12]))

        # Live shows plugin params with its own capitalisation ("K1", "M1"); match names case-insensitively.
        actual = {n.lower(): n for n in names}
        if "helligkeit" in actual:  # Live shows macro m1 under its name in the Init patch
            actual.setdefault("m1", actual["helligkeit"])
        saved = self.set_level_defaults(midi, actual)
        # A bare plugin is at its defaults anyway; a rack without Master plays at whatever level it was saved with.
        unknown_level = self.addr == RACK_ADDR and "master" not in actual

        # 1.3 / 2.1: Init sound
        s, wav, _ = self.take(midi, rec, [{"pitch": C3, "start_time": 1, "duration": 6, "velocity": 100}], tag + "_init")
        bad = wa.problems(s)
        rep.add(nr_sound, "Init: Note C3 aufnehmen, nicht still, kein NaN, Spitze, kein Knacken (%s)" % tag,
                "nok" if bad else "ok", "; ".join(bad) or self.stats_note(s, wav))
        # 2.8: chord, velocity 127
        s, wav, _ = self.take(midi, rec, [{"pitch": p, "start_time": 1, "duration": 2, "velocity": 127} for p in CHORD],
                              tag + "_chord", beats=4, length=4)
        bad = wa.problems(s)
        level = "; Master/K1 für die Messung auf Standard, danach wie vorher (vorher %s)" % ", ".join(
            "%s %.3f" % kv for kv in saved) if saved else ""
        result = "nok" if bad else ("manuell" if unknown_level else "ok")
        if unknown_level:
            level += "; Master fehlt im Rack: Pegel des Racks unbekannt, im Rack „Konfigurieren“ und Master bewegen"
        rep.add("2.8", "Akkord mit 6 Tönen, Velocity 127, Preset Init: Spitze ≤ −1 dBFS (%s)" % tag,
                result, ("; ".join(bad) or self.stats_note(s, wav)) + level)
        for n, value in saved:
            c.call("device.param", self.dp(midi, parameter=n, value=value))

        # parameters (5.x)
        have = lambda n: n.lower() in actual
        name = lambda n: actual.get(n.lower(), n)
        target = name("k1") if have("k1") else (name("Master") if have("Master") else None)
        if target is None:
            for nr, step in ((param_nr + ".5", "Parameter in Lives Liste"), ("5.2/5.4", "Parameter setzen, Klang ändert sich"),
                             ("5.6", "Automation spielt und Parameter folgt")):
                rep.add(nr, "%s (%s)" % (step, tag), "manuell",
                        "LOM zeigt %d Parameter (%s); k1/Master fehlen: einmal „Konfigurieren“ einschalten und k1, Master, m1 bewegen "
                        "(docs/live-test.md)" % (dev["count"], ", ".join(names[:6])))
            return
        missing = [n for n in ("m1", "k1", "Master") if not have(n)]
        rep.add(param_nr + ".5", "Parameter in Lives Liste: m1, k1, Master (%s)" % tag, "nok" if missing else "ok",
                ("fehlt: %s; " % ", ".join(missing) if missing else "") + "LOM zeigt %d von 107 Host-Parametern" % dev["count"])
        info = c.call("device.param", self.dp(midi, parameter=target))
        span = info["max"] - info["min"]
        original = info["value"]
        notes = [{"pitch": C3, "start_time": 1, "duration": 2.5, "velocity": 100}]
        rms = {}
        for label, frac in (("tief", 0.25), ("hoch", 0.75)):
            c.call("device.param", self.dp(midi, parameter=target, value=info["min"] + frac * span))
            s, wav, _ = self.take(midi, rec, notes, "%s_%s_%s" % (tag, target, label), beats=4, length=4)
            rms[label] = s["rms_dbfs"]
        diff = abs(rms["hoch"] - rms["tief"])
        rep.add("5.2/5.4", "Parameter '%s' setzen: Pegel ändert sich messbar (%s)" % (target, tag), "ok" if diff > 1.0 else "nok",
                "RMS tief %s dBFS, hoch %s dBFS (Differenz %.1f dB, erwartet > 1)" % (fmt_db(rms["tief"]), fmt_db(rms["hoch"]), diff))
        if have("m1"):
            m1_before = c.call("device.param", self.dp(midi, parameter=name("m1")))["value"]
            c.call("device.param", self.dp(midi, parameter=name("m1"), value=0.0))
            back = c.call("device.param", self.dp(midi, parameter=name("m1"), value=0.7))["value"]
            rep.add("5.3", "Macro m1 setzen und zurücklesen (%s)" % tag, "ok" if abs(back - 0.7) < 0.02 else "nok", "gelesen %.3f" % back)
            c.call("device.param", self.dp(midi, parameter=name("m1"), value=m1_before))
        # Phase 2: morph and XY pad host params (configured in the racks since 20.12.2026)
        morph = [n for n in ("Morph1", "XY X", "XY Y") if have(n)]
        if morph:
            read = {}
            for n in morph:
                old = c.call("device.param", self.dp(midi, parameter=name(n)))["value"]
                read[n] = c.call("device.param", self.dp(midi, parameter=name(n), value=0.6))["value"]
                c.call("device.param", self.dp(midi, parameter=name(n), value=old))
            bad = [n for n in morph if abs(read[n] - 0.6) >= 0.02]
            rep.add("P2.1", "Morph1, XY X, XY Y setzen und zurücklesen (%s)" % tag, "nok" if bad or len(morph) < 3 else "ok",
                    ", ".join("%s %.3f" % (n, read[n]) for n in morph) + ("; fehlt im Rack: %s" % ", ".join(
                        n for n in ("Morph1", "XY X", "XY Y") if n not in morph) if len(morph) < 3 else ""))

        # 5.6: automation ramp down, played back
        c.call("device.param", self.dp(midi, parameter=target, value=info["max"]))
        c.call("clip.create", {"track": midi, "slot": 0, "length": BEATS, "loop": True,
                               "notes": [{"pitch": C3, "start_time": 1, "duration": BEATS - 1.5, "velocity": 100}]})
        try:
            env = c.call("clip.envelope", dict(self.dp(midi, parameter=target), slot=0, points=[[0, 1.0], [BEATS, 0.0]]))
        except LiveError as exc:  # unverified: Live may refuse envelopes for a device parameter inside a rack
            rep.add("5.6", "Automation auf '%s' (%s)" % (target, tag), "manuell",
                    "Live legt keine Hüllkurve an (%s); Fallback von Hand: Master am Rack-Makro automatisieren" % exc)
            c.call("clip.delete", {"track": midi, "slot": 0})
            c.call("device.param", self.dp(midi, parameter=target, value=original))
            return

        def poll():
            values = []
            for _ in range(10):
                time.sleep(0.3)
                values.append(c.call("device.param", self.dp(midi, parameter=target))["value"])
            return values
        s, wav, values = self._record(midi, rec, tag + "_automation", BEATS, during=poll)
        falling = live_checks.FxChecks.follows(values, rising=False)  # looks only until the clip loops (the poll can run past the take)
        h = s["rms_halves_db"]
        audible = h[0] - h[1] > 3.0
        rep.add("5.6", "Automation auf '%s' (Hüllkurve %s): Parameter folgt, Pegel fällt (%s)" % (target, env["mode"], tag),
                "ok" if falling and audible else "nok",
                "Parameter %s → %s; RMS 1. Hälfte %s, 2. Hälfte %s dBFS" % (
                    round(values[0], 3), round(values[-1], 3), fmt_db(h[0]), fmt_db(h[1])))
        c.call("clip.delete", {"track": midi, "slot": 0})
        c.call("device.param", self.dp(midi, parameter=target, value=original))

    def set_level_defaults(self, midi, actual):
        """Sets the reachable LEVEL_DEFAULTS parameters; returns [(name, value before)] for restoring them."""
        saved = []
        for key, norm in LEVEL_DEFAULTS.items():
            if key in actual:
                info = self.c.call("device.param", self.dp(midi, parameter=actual[key]))
                saved.append((actual[key], info["value"]))
                self.c.call("device.param", self.dp(midi, parameter=actual[key],
                                                    value=info["min"] + norm * (info["max"] - info["min"])))
        return saved

    def save_reopen(self, tag):
        """9.5 / 11.2: save the Set under build/live-test, open it again, compare a parameter. macOS only."""
        c, rep = self.c, self.rep
        midi = [n for n in self.created if "_MIDI_" in n][:1]
        if not midi:
            rep.add("9.5", "Set speichern und neu öffnen", "übersprungen", "keine Plugin-Spur vorhanden")
            return
        midi = midi[0]
        k1 = next((p["name"] for p in c.call("device.params", self.dp(midi))["parameters"] if p["name"].lower() == "k1"), None)
        before = c.call("device.param", self.dp(midi, parameter=k1))["value"] if k1 else None
        set_dir = os.path.join(self.out, "set")
        os.makedirs(set_dir, exist_ok=True)
        name = "sqn_live_test_%s" % self.run_id
        script = ('on run argv\ntell application "Live" to activate\ndelay 0.8\n'
                  'tell application "System Events" to tell process "Live"\n'
                  'keystroke "s" using {command down, shift down}\ndelay 1.5\n'
                  'keystroke "g" using {command down, shift down}\ndelay 0.8\n'
                  'keystroke (item 1 of argv)\ndelay 0.3\nkeystroke return\ndelay 1.0\n'
                  'keystroke "a" using {command down}\nkeystroke (item 2 of argv)\ndelay 0.3\nkeystroke return\n'
                  'end tell\nend run\n')
        try:
            subprocess.run(["osascript", "-e", script, set_dir, name], check=True, timeout=60, capture_output=True)
        except (subprocess.SubprocessError, OSError) as exc:
            rep.add("9.5", "Set speichern (osascript)", "nok", "%s – Accessibility-Recht für das Terminal? (docs/live-test.md)" % exc)
            return
        als = None
        for _ in range(20):
            found = glob.glob(os.path.join(set_dir, "**", name + "*.als"), recursive=True)
            if found:
                als = found[0]
                break
            time.sleep(1)
        if als is None:
            rep.add("9.5", "Set speichern", "nok", "keine .als-Datei unter %s" % set_dir)
            return
        subprocess.run(["open", als], check=True)
        time.sleep(5)
        try:
            c.connect(wait=90)
            names = [t["name"] for t in c.call("tracks.list", timeout=30)["tracks"]]
            after = c.call("device.param", self.dp(midi, parameter=k1))["value"] if before is not None else None
        except (ConnectionError, LiveError, OSError) as exc:
            rep.add("9.5", "Set neu öffnen, Spur und Parameter noch da (%s)" % tag, "nok", str(exc))
            return
        same = midi in names and (before is None or abs(before - after) < 1e-4)
        rep.add("9.5", "Set speichern, neu öffnen: Spur und Parameter noch da (%s)" % tag, "ok" if same else "nok",
                "Spur %s, k1 vorher %s nachher %s (Klang selbst bleibt Handprüfung)" % ("da" if midi in names else "fehlt", before, after))

    def cleanup(self):
        try:
            self.c.call("song.set", {"play": False, "stop_all_clips": True})
            for t in list(self.c.call("tracks.list")["tracks"]):
                if t["managed"]:
                    self.c.call("track.delete", {"track": t["name"]})
        except Exception as exc:  # cleanup must never hide the real error
            print("cleanup failed: %s" % exc, file=sys.stderr)


def list_params(c, fmt):
    """Print what the LOM shows for a freshly loaded plugin (the "Konfigurieren" question), then clean up."""
    name = PREFIX + "LIST_" + datetime.datetime.now().strftime("%H%M%S")
    c.call("track.create", {"name": name, "kind": "midi"})
    try:
        hits = c.call("browser.search", {"query": "Sine Qua Non", "category": "plugins", "limit": 20}, timeout=60)["items"]
        mine = [h for h in hits if len(h["path"]) > 1 and h["path"][1].lower().replace(" ", "") in FORMATS[fmt]]
        if not mine:
            print("plugin not found in the browser (%s)" % fmt)
            return 1
        rack = Runner(c, None, "", "").find_rack(fmt)
        addr = RACK_ADDR if rack else BARE_ADDR
        print("%s: %s" % (fmt, ("rack " + "/".join(rack)) if rack else "no saved rack '%s', bare plugin" % RACKS[fmt]))
        c.call("browser.load", {"track": name, "path": rack or mine[0]["path"]}, timeout=60)
        dev = c.call("device.params", dict(addr, track=name))
        print("%s: %s (%s), %d parameters, presets: %s" % (fmt, dev["name"], dev["class_name"], dev["count"], dev.get("presets")))
        for p in dev["parameters"]:
            print("  %3d %-24s %s .. %s  value %s" % (p["index"], p["name"], p["min"], p["max"], p["value"]))
        return 0
    finally:
        c.call("track.delete", {"track": name})


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dry-run", action="store_true", help="only check the connection and list what would run")
    ap.add_argument("--formats", default="VST3,AU", help="comma list of VST3, AU (default both)")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "live-test"))
    ap.add_argument("--save-reopen", action="store_true", help="also save the Set and reopen it (osascript, see README)")
    ap.add_argument("--list-params", action="store_true", help="print every parameter the LOM shows for the plugin, then exit")
    ap.add_argument("--no-fx", action="store_true", help="skip the checks that need the effects rack and the dev mailbox (live_checks.py)")
    ap.add_argument("--fx-only", default="", help="comma list of row names for the effects-rack checks, e.g. P2-7.9,P1-5.7 (default all)")
    ap.add_argument("--rows-dir", default=None, help="where the per-row results go (default $SQN_ROWS_DIR or build/product/rows)")
    ap.add_argument("--phase3-only", action="store_true", help="only the phase 3 checks (live_phase3.py)")
    ap.add_argument("--no-phase3", action="store_true", help="skip the phase 3 checks")
    ap.add_argument("--h2-reopen", action="store_true",
                    help="phase 3: also save a test Set, restart Live twice and check the sound (restart_live.sh, Cmd+S by osascript)")
    ap.add_argument("--connect-wait", type=float, default=0.0)
    args = ap.parse_args(argv)
    formats = [f.strip().upper() for f in args.formats.split(",") if f.strip()]
    if any(f not in FORMATS for f in formats):
        ap.error("formats: VST3, AU")

    c = Client()
    try:
        info = c.connect(wait=args.connect_wait)
    except ConnectionError as exc:
        print("ERROR:", exc, file=sys.stderr)
        return 2
    health = c.call("health")
    song = c.call("song.get")
    print("Connected: Live %s, SQN_Test %s, tempo %s, %d tracks" % (
        ".".join(map(str, info["live"])), info["script"], song["tempo"], health["tracks"]))
    if args.dry_run:
        for f in formats:
            hits = c.call("browser.search", {"query": "Sine Qua Non", "category": "plugins", "limit": 20}, timeout=60)["items"]
            mine = [h["path"] for h in hits if len(h["path"]) > 1 and h["path"][1].lower().replace(" ", "") in FORMATS[f]]
            print("[%s] plugin in browser: %s" % (f, "/".join(mine[0]) if mine else "NOT FOUND"))
            rack = Runner(c, None, "", "").find_rack(f)
            print("[%s] saved rack: %s" % (f, "/".join(rack) if rack else "not found (bare plugin, parameter steps manual)"))
        print("Would, per format: create tracks %sMIDI_*/%sREC_*, load plugin, record Init (8 beats) and a 6-note chord,"
              % (PREFIX, PREFIX))
        print("set a parameter low/high and compare level, write an automation ramp and read it back, record it;")
        print("then delete the tracks it created. Manual steps: see report.md.")
        return 0

    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    if args.list_params:
        return list_params(c, formats[0])
    run_id = datetime.datetime.now().strftime("%H%M%S")
    rep = Report()
    runner = Runner(c, rep, out, run_id)
    rowcover.start("sqn_live_tests", args.rows_dir or rowcover.default_rows_dir())
    saved = {"tempo": song["tempo"], "quantization": song["quantization"]}
    try:
        runner.cleanup()  # leftovers of a crashed run
        c.call("song.set", {"tempo": 120.0, "quantization": 0, "play": False, "record_mode": False})
        for f in [] if args.phase3_only else formats:
            print("\n== %s ==" % f)
            nr = ("1.1, 1.2", "1.3") if f == "VST3" else ("11.1", "11.1")
            runner.run_format(f, f, nr[0], nr[1], "5" if f == "VST3" else "11.2/5")
            if f != formats[-1]:
                runner.cleanup()
        if "VST3" in formats and not args.no_fx and not args.phase3_only:
            print("\n== Effekt-Rack und Dev-Postfach (VST3) ==")
            runner.cleanup()
            live_checks.FxChecks(runner, dev_mailbox.Mailbox(), [x for x in args.fx_only.split(',') if x]).run_all()
        if args.save_reopen:
            runner.save_reopen(formats[0])
        if not args.no_phase3:
            print("\n== Phase 3 ==")
            runner.cleanup()
            only = [x for x in args.fx_only.split(",") if x]
            checks = live_phase3.Phase3Checks(runner, dev_mailbox.Mailbox(), formats, only)
            checks.run_all()
            if args.h2_reopen:  # last: it restarts Live
                live_phase3.Reopen(checks, out).run()
    except Exception as exc:
        rep.add("-", "Abbruch", "nok", "%s: %s" % (exc.__class__.__name__, exc))
    finally:
        try:
            runner.cleanup()
            c.call("song.set", {"tempo": saved["tempo"], "quantization": saved["quantization"]})
        except Exception as exc:
            print("restore failed: %s" % exc, file=sys.stderr)
    header = ["Stand: %s, Live %s, SQN_Test %s, Formate: %s." % (
        datetime.date.today().isoformat(), ".".join(map(str, info["live"])), info["script"], ", ".join(formats))]
    extra = ["", "## Befund: was die LOM von SQN zeigt", "", "| Format | Parameter in der LOM | erste Namen |", "| --- | --- | --- |"]
    extra += ["| %s | %d von 75 | %s |" % (t, n, ", ".join(names)) for t, n, names in runner.lom_findings]
    extra += ["", "Ladeweg: " + "; ".join("%s: %s" % kv for kv in sorted(runner.lom_note.items()))]
    path = os.path.join(out, "report.md")
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(rep.markdown(header, extra))
    rowcover.current().end()
    print("\nReport: %s (%d nok, %d übersprungen)" % (path, len(rep.failed()), len(rep.skipped())))
    return 1 if rep.failed() else 0


if __name__ == "__main__":
    sys.exit(main())
