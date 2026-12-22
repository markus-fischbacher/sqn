#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Builds the Instrument Rack "SQN Test FX VST3" for run.py from the rack Maxx saved by hand ("SQN Test VST3").

Why: Live shows a script only the plug-in parameters that were configured (Configure button); that is a GUI step. The rack file lists
the configured parameters by VST3 parameter ID, so this script copies the saved rack and adds the 19 effect controls and "Slot 1 On" ..
"Slot 8 On" to that list. Nothing else in the file changes (the plug-in state, the chain). The new rack is written next to the old one in the
user library; run.py's effect checks (protocol rows 7.9, 7.10, 11.7, ...) load it. Python 3 stdlib only, no network.

The VST3 parameter ID that JUCE gives a parameter is the Java-style hash of its string ID, masked to 31 bits (checked against the IDs of
m1, k1, xy_x and xy_y in the saved rack). The host IDs come from core/src/effects.cpp and core/src/host_params.cpp (kFx, "slotN_on").

  make_racks.py            write the FX rack if it is missing or the base rack changed
  make_racks.py --check    only say whether it is up to date (exit 1 if not), write nothing
"""
import argparse
import gzip
import os
import re
import sys

USER_LIB = os.path.expanduser("~/Music/Ableton/User Library/Presets/Instruments/Instrument Rack")
BASE, FX = "SQN Test VST3.adg", "SQN Test FX VST3.adg"
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))


def vst3_id(string_id):
    h = 0
    for ch in string_id:
        h = (h * 31 + ord(ch)) & 0xFFFFFFFF
    return h & 0x7FFFFFFF


def effect_host_ids(root=ROOT):
    """The host IDs of the effect controls, in the plug-in's order, read from core/src/effects.cpp (the single source)."""
    with open(os.path.join(root, "core", "src", "effects.cpp"), encoding="utf-8") as f:
        text = f.read()
    block = text.split("constexpr FxInfo kFx[kFxCount] = {", 1)[1].split("};", 1)[0]
    return re.findall(r'\{"[a-z_]+",\s*"(fx_[a-z_]+)",\s*"([^"]+)"', block)  # (host id, default name)


def extra_params(root=ROOT):
    """(string id, name) of everything the FX rack adds, in list order: effects first, then the slot switches."""
    out = [(hid, name) for hid, name in effect_host_ids(root)]
    out += [("slot%d_on" % i, "Slot %d On" % i) for i in range(1, 9)]
    return out


def build(xml, params):
    """Adds PluginParameterSettings for `params` to the Vst3Preset's ParameterSettings."""
    ids = [int(x) for x in re.findall(r'<ParameterId Value="(-?\d+)"', xml)]
    count = len(ids)
    if count == 0 or "</ParameterSettings>" not in xml:
        raise SystemExit("make_racks: the base rack has no configured parameters (is it the VST3 rack?)")
    items = []
    for n, (sid, _name) in enumerate(params):
        pid = vst3_id(sid)
        if pid in ids:
            continue
        i = count + len(items)
        items.append(
            '\t\t\t\t\t\t\t<PluginParameterSettings Id="%d">\n\t\t\t\t\t\t\t\t<Index Value="%d" />\n\t\t\t\t\t\t\t\t<VisualIndex Value="%d" />\n'
            '\t\t\t\t\t\t\t\t<ParameterId Value="%d" />\n\t\t\t\t\t\t\t\t<Type Value="PluginFloatParameter" />\n'
            '\t\t\t\t\t\t\t\t<MacroControlIndex Value="-1" />\n\t\t\t\t\t\t\t\t<MidiControllerRange />\n\t\t\t\t\t\t\t\t<LomId Value="0" />\n'
            '\t\t\t\t\t\t\t</PluginParameterSettings>\n' % (i, i, i, pid))
    xml = xml.replace("\t\t\t\t\t\t</ParameterSettings>", "".join(items) + "\t\t\t\t\t\t</ParameterSettings>", 1)
    # the rack names itself by file: keep the preset reference pointing at the new file
    return xml.replace("Instrument Rack/SQN Test VST3.adg", "Instrument Rack/SQN Test FX VST3.adg")


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--dir", default=USER_LIB, help="folder with the base rack (default: Live's user library)")
    args = ap.parse_args(argv)
    base, fx = os.path.join(args.dir, BASE), os.path.join(args.dir, FX)
    if not os.path.isfile(base):
        print("make_racks: no base rack %s (see docs/live-test.md step 5)" % base, file=sys.stderr)
        return 1
    with gzip.open(base, "rb") as f:
        xml = f.read().decode("utf-8")
    new = build(xml, extra_params())
    if os.path.isfile(fx):
        with gzip.open(fx, "rb") as f:
            if f.read().decode("utf-8") == new:
                print("make_racks: %s is up to date" % FX)
                return 0
    if args.check:
        print("make_racks: %s is missing or out of date" % FX)
        return 1
    with gzip.GzipFile(fx, "wb", mtime=0) as f:
        f.write(new.encode("utf-8"))
    print("make_racks: wrote %s (%d configured parameters)" % (fx, len(re.findall("<PluginParameterSettings ", new))))
    return 0


if __name__ == "__main__":
    sys.exit(main())
