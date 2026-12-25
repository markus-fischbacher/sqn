#!/usr/bin/env python3
"""Sums up the CSV files of sqn_dice_net_run: dice_net_report.py DIR [OTHER_DIR to compare the bytes]."""
import collections
import csv
import glob
import math
import random
import sys

REASONS = ["", "document", "cost", "outlier", "silent", "gap", "too loud", "noise", "bass high", "tail", "level"]


def load(folder):
    rows = []
    for name in sorted(glob.glob(folder + "/part-*.csv")):
        with open(name, newline="") as f:
            rows += list(csv.DictReader(f))
    return rows


def quantile(values, q):
    values = sorted(values)
    return values[min(len(values) - 1, int(q * len(values)))] if values else float("nan")


def distance(a, b):
    return sum(abs(x - y) for x, y in zip(a, b)) / len(a)


def variety(ok):
    """How different the throws are: formula sets, sounds, and the mean dB distance of their coarse spectrograms."""
    shapes = collections.Counter(r["shape"] for r in ok)
    pictures = [bytes.fromhex(r["picture"]) for r in ok]
    rng = random.Random(1)  # the same pairs every time
    pairs = [distance(*rng.sample(pictures, 2)) for _ in range(100000)]
    nearest = [min(distance(p, q) for q in pictures if q is not p) for p in rng.sample(pictures, min(200, len(pictures)))]
    print(f"  variety: {len(shapes)} formula sets (commonest {100 * shapes.most_common(1)[0][1] / len(ok):.1f} %), "
          f"{len({r['sound'] for r in ok})} different sounds of {len(ok)}")
    print(f"  spectrogram distance dB: median {quantile(pairs, .5):.1f}, 5 % {quantile(pairs, .05):.1f}, "
          f"pairs under 2 dB {100 * sum(d < 2 for d in pairs) / len(pairs):.2f} %, nearest neighbour median {quantile(nearest, .5):.1f}")


def main():
    rows = load(sys.argv[1])
    print(f"throws: {len(rows)}")
    groups = collections.defaultdict(list)
    for r in rows:
        groups[(r["mode"], r["type"])].append(r)
    for (mode, kind), g in sorted(groups.items()):
        ok = [r for r in g if r["ok"] == "1"]
        first = sum(r["ok"] == "1" and r["attempts"] == "1" for r in g)
        attempts = sum(int(r["attempts"]) for r in g)
        reasons = collections.Counter(int(x) for r in g for x in r["rejected"].split("+") if x)
        errors = collections.Counter(r["error"] for r in g if r["error"])
        ms = [float(r["ms"]) for r in g]
        print(f"\n{mode} {kind}: {len(g)} throws, first attempt {100 * first / len(g):.2f} %, "
              f"rejected attempts {100 * sum(reasons.values()) / max(1, attempts):.2f} %, failed {len(g) - len(ok)} {dict(errors)}")
        print("  reasons: " + (", ".join(f"{REASONS[k]} {v}" for k, v in reasons.most_common()) or "none"))
        print(f"  time ms: median {quantile(ms, .5):.0f}, 95 % {quantile(ms, .95):.0f}, worst {max(ms):.0f}")
        lufs = [float(r["lufs"]) for r in ok]
        gain = [float(r["gain_db"]) for r in ok]
        print(f"  LUFS {min(lufs):.2f} .. {max(lufs):.2f} (5 % {quantile(lufs, .05):.2f}, median {quantile(lufs, .5):.2f}); "
              f"peak max {max(float(r['peak_db']) for r in ok):.2f} dBFS; patch gain {min(gain):.2f} .. {max(gain):.2f} dB")
        tail = [float(r["tail_db"]) for r in ok]
        if ok and "picture" in ok[0]:
            voices = [int(r["voices"]) for r in ok]
            print(f"  unison {min(int(r['unison']) for r in ok)} .. {max(int(r['unison']) for r in ok)}, "
                  f"voices the budget allows {min(voices)} .. {max(voices)}")
            variety(ok)
        print(f"  got through: NaN/inf {sum(int(r['nan']) > 0 for r in ok)}, silent (< -50 LUFS) {sum(not v >= -50 for v in lufs)}, "
              f"tail over -60 dBFS at final level {sum(v > -60 for v in tail)} (worst {max(tail) if tail else -math.inf:.1f}), "
              f"quieter than -21.25 LUFS {sum(v < -21.25 for v in lufs)}, peak over -1 dBFS {sum(float(r['peak_db']) > -1.0 for r in ok)}")
    if len(sys.argv) > 2:
        key = lambda r: (r["mode"], r["type"], r["index"])
        other = {key(r): r for r in load(sys.argv[2])}
        same = sum(all(r[c] == other.get(key(r), {}).get(c) for c in ("ok", "attempts", "rejected", "patch", "sound")) for r in rows)
        print(f"\nsecond run: {same} of {len(rows)} identical (patch bytes, sound, attempts, reasons)")


if __name__ == "__main__":
    main()
