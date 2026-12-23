#!/usr/bin/env python3
"""Independent reimplementation of the operators of language version 2 (docs/SPEC-formelsprache-v2.0.md) in Python.

It shares no code with the C++: integers are Python integers, doubles are Python floats (IEEE 754, no fused
multiply-add), float arguments and results are rounded with struct. It writes core/tests/operators_v2_golden.inc,
which the C++ test sqn_operators_v2_tests compares bit for bit (all values and hashes over long streams).

Usage:  ref_operators_v2.py           write the file
        ref_operators_v2.py --check   fail if the file does not match this script (used by ctest)
"""
import math
import os
import struct
import sys

OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "operators_v2_golden.inc"))
M = (1 << 64) - 1
GOLDEN = 0x9E3779B97F4A7C15


def mix(z):
    z = (z + GOLDEN) & M
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & M
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & M
    return z ^ (z >> 31)


def seed(slot, call, note, unison):
    return mix(mix(mix(mix(slot) ^ call) ^ note) ^ unison)


def random_int(s, i):
    return (mix((s + i * GOLDEN) & M) >> 40) - 8388608


def random_value(s, i):
    return random_int(s, i) / 8388608.0  # exact in float


_F = struct.Struct("<f")
_U = struct.Struct("<I")


def f32(x):
    return _F.unpack(_F.pack(x))[0]


def bits32(x):
    return _U.unpack(_F.pack(x))[0]


def bits64(x):
    return struct.unpack("<Q", struct.pack("<d", x))[0]


def fnv(words):
    h = 0xCBF29CE484222325
    for w in words:
        h = ((h ^ w) * 0x100000001B3) & M
    return h


def arg(x, lo, hi):
    x = f32(x)
    v = x if math.isfinite(x) else 0.0
    return min(max(v, lo), hi)


# ---------------------------------------------------------------- operators (dt = 1 / rate of the slot)

def whole_rate(dt):
    return int(1.0 / dt + 0.5)


def noise(s, sr, n):
    rate = whole_rate(1.0 / sr)
    return [random_value(s, k * 48000 // rate) for k in range(n)]


class Pink:
    def __init__(self):
        self.b = [0.0] * 7

    def y(self, w):
        b = self.b
        b[0] = 0.99812100 * b[0] + w * 0.07260166
        b[1] = 0.99051735 * b[1] + w * 0.08375607
        b[2] = 0.96389146 * b[2] + w * 0.15303775
        b[3] = 0.86967900 * b[3] + w * 0.29020443
        b[4] = 0.58338401 * b[4] + w * 0.55258918
        b[5] = -0.92218048 * b[5] + w * (-0.08682029)
        y = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.61615585
        b[6] = w * 0.14028770
        return y


def pink(s, sr, n):
    rate = whole_rate(1.0 / sr)
    f = Pink()
    out, held, j = [], 0.0, 0
    for k in range(n):
        i = k * 48000 // rate
        while j <= i:
            v = f.y(random_value(s, j)) * 0.1
            held = f32(min(max(v, -1.0), 1.0))
            j += 1
        out.append(held)
    return out


def randstep(s, rate, sr, slow, n):
    dt = 1.0 / sr
    r = arg(rate, 0.0, 1000.0 if slow else 48000.0)
    u, j, out = 0.0, 0, []
    for _ in range(n):
        out.append(random_value(s, j))
        u = u + r * dt
        while u >= 1.0:
            u = u - 1.0
            j += 1
    return out


def logistic_step(r, x):
    x = (r * x) * (1.0 - x)
    return min(max(x, 1e-6), 1.0 - 1e-6)


def logistic(s, r, rate, sr, slow, n):
    dt = 1.0 / sr
    rr = arg(r, 3.57, 4.0)
    sp = arg(rate, 0.0, 1000.0 if slow else 48000.0)
    x = 0.1 + 0.8 * ((mix(s) >> 11) * 2.0 ** -53)
    u, out = 0.0, []
    for _ in range(n):
        out.append(f32(2.0 * x - 1.0))
        u = u + sp * dt
        while u >= 1.0:
            u = u - 1.0
            x = logistic_step(rr, x)
    return out


def lorenz_step(x, y, z):
    h = 0.02
    k = 8.0 / 3.0

    def d(x, y, z):
        return 10.0 * (y - x), x * (28.0 - z) - y, x * y - k * z

    ax, ay, az = d(x, y, z)
    bx, by, bz = d(x + 0.5 * h * ax, y + 0.5 * h * ay, z + 0.5 * h * az)
    cx, cy, cz = d(x + 0.5 * h * bx, y + 0.5 * h * by, z + 0.5 * h * bz)
    ex, ey, ez = d(x + h * cx, y + h * cy, z + h * cz)
    s = h / 6.0
    return (x + s * (ax + 2.0 * bx + 2.0 * cx + ex), y + s * (ay + 2.0 * by + 2.0 * cy + ey),
            z + s * (az + 2.0 * bz + 2.0 * cz + ez))


def lorenz_starts():
    p, done, out = (1.0, 1.0, 1.0), 0, []
    for j in range(64):
        while done < 1000 + 500 * j:
            p = lorenz_step(*p)
            done += 1
        out.append(p)
    return out


def lorenz(s, starts, freq, sr, slow, n):
    dt = 1.0 / sr
    f = arg(freq, 0.0, 100.0 if slow else 2000.0)
    start = starts[mix(s) % 64]
    old, cur = start[0], lorenz_step(*start)
    u, out = 0.0, []
    for _ in range(n):
        v = (old + (cur[0] - old) * u) / 20.0
        out.append(f32(min(max(v, -1.0), 1.0)))
        u = u + 37.5 * f * dt
        while u >= 1.0:
            u = u - 1.0
            old, cur = cur[0], lorenz_step(*cur)
    return out


def phasor(f, sr, n, every=1):
    dt = 1.0 / sr
    inc = arg(f, -20000.0, 20000.0) * dt
    top = float.fromhex("0x1.fffffep-1")
    floor = math.floor
    p, out = 0.0, []
    for k in range(n):
        if k % every == 0:
            v = f32(p)
            out.append(top if v >= 1.0 else v)
        p = p + inc
        p = p - floor(p)
        if p >= 1.0:
            p = 0.0
    return out, p


# ---------------------------------------------------------------- the golden file

def hexd(x):
    return float(x).hex()


def make():
    lines = ["// GENERATED by core/tools/ref_operators_v2.py (independent Python reimplementation). Do not edit by hand.", ""]

    def table(struct_name, decl, name, rows):
        lines.append("struct %s { %s };" % (struct_name, decl))
        lines.append("inline constexpr %s %s[] = {" % (struct_name, name))
        lines.extend("    {%s}," % r for r in rows)
        lines.append("};")
        lines.append("")

    seeds = [(1, 0, 60, 0), (1, 1, 60, 0), (2, 0, 60, 0), (1, 0, 61, 0), (1, 0, 60, 7), (0x101, 0, 57, 0), (4294967295, 15, 127, 7)]
    table("SeedRow", "uint32_t slot, call; int note, unison; uint64_t seed;", "kSeedRows",
          ["%du, %du, %d, %d, 0x%016xull" % (a, b, c, d, seed(a, b, c, d)) for a, b, c, d in seeds])

    s = seed(1, 0, 57, 0)
    lines.append("inline constexpr uint64_t kStreamSeed = 0x%016xull;" % s)
    lines.append("inline constexpr int32_t kRandomInts[5] = {%s};  // seed 0" % ", ".join(str(random_int(0, i)) for i in range(5)))
    f = Pink()
    ys, want = [], (0, 1, 2, 3, 4, 999, 9999)
    for i in range(10000):
        y = f.y(random_value(0, i))
        if i in want:
            ys.append("%d, %s" % (i, hexd(y)))
    lines.append("")
    table("PinkRow", "int step; double y;", "kPinkY", ys)

    rows = []
    for sr in (8000, 44100, 48000, 96000, 192000, 384000):
        rows.append("%d, 0x%016xull, 0x%016xull" % (sr, fnv(map(bits32, noise(s, sr, 20000))), fnv(map(bits32, pink(s, sr, 20000)))))
    table("NoiseRow", "int sr; uint64_t noise, pink;", "kNoiseRows", rows)

    # (rate, sr, slow)
    rows = []
    for rate, sr, slow in ((0.0, 48000, 0), (7.3, 48000, 0), (48000.0, 48000, 0), (48000.0, 44100, 0), (1e30, 48000, 0), (-5.0, 48000, 0),
                           (12345.6, 96000, 0), (5000.0, 1500, 1), (333.3, 1500, 1)):
        rows.append("%sf, %d, %s, 0x%016xull" % (float(f32(rate)).hex(), sr, "true" if slow else "false",
                                                  fnv(map(bits32, randstep(s, rate, sr, slow, 20000)))))
    table("StepRow", "float rate; int sr; bool slow; uint64_t hash;", "kStepRows", rows)

    # (r, rate, sr, slow): the first 10 000 values
    rows = []
    for r, rate, sr, slow in ((3.57, 48000, 48000, 0), (3.7, 48000, 48000, 0), (3.83, 48000, 48000, 0), (3.9, 48000, 48000, 0),
                              (4.0, 48000, 48000, 0), (100.0, 48000, 44100, 0), (-1.0, 9000, 48000, 0), (3.9, 1e6, 1500, 1), (3.8, 6.0, 1500, 1)):
        rows.append("%sf, %sf, %d, %s, 0x%016xull" % (float(f32(r)).hex(), float(f32(rate)).hex(), sr, "true" if slow else "false",
                                                       fnv(map(bits32, logistic(s, r, rate, sr, slow, 10000)))))
    table("LogisticRow", "float r, rate; int sr; bool slow; uint64_t hash;", "kLogisticRows", rows)

    x = 0.3
    lx = []
    for k in range(1, 10001):
        x = logistic_step(3.9, x)
        if k in (1, 2, 3, 10000):
            lx.append("%d, %s" % (k, hexd(x)))
    table("ChaosRow", "int step; double x;", "kLogisticX", lx)
    p, lz = (1.0, 1.0, 1.0), []
    for k in range(1, 10001):
        p = lorenz_step(*p)
        if k in (1, 1000, 10000):
            lz.append("%d, %s" % (k, hexd(p[0])))
    table("LorenzRow", "int step; double x;", "kLorenzX", lz)

    starts = lorenz_starts()
    lines.append("inline constexpr uint64_t kLorenzStartHash = 0x%016xull;  // 64 points, x y z" % fnv(bits64(v) for q in starts for v in q))
    hashes = []
    for q in starts:  # the first 10 000 values of x from each start point
        xs = []
        for _ in range(10000):
            q = lorenz_step(*q)
            xs.append(bits64(q[0]))
        hashes.append("0x%016xull" % fnv(xs))
    lines.append("inline constexpr uint64_t kLorenzRunHashes[64] = {")
    for i in range(0, 64, 4):
        lines.append("    " + ", ".join(hashes[i:i + 4]) + ",")
    lines.append("};")
    lines.append("")

    rows = []
    for freq, sr, slow, sd in ((440.0, 48000, 0, s), (2000.0, 44100, 0, s), (1e30, 48000, 0, s), (0.7, 96000, 0, seed(2, 0, 60, 0)),
                               (100.0, 1500, 1, s), (500.0, 1500, 1, seed(3, 1, 40, 2))):
        rows.append("0x%016xull, %sf, %d, %s, 0x%016xull" % (sd, float(f32(freq)).hex(), sr, "true" if slow else "false",
                                                             fnv(map(bits32, lorenz(sd, starts, freq, sr, slow, 20000)))))
    table("LorenzOpRow", "uint64_t seed; float freq; int sr; bool slow; uint64_t hash;", "kLorenzOpRows", rows)

    rows = []
    for freq, sr in ((440.0, 48000), (-440.0, 44100), (-1e-30, 48000), (1e-30, 48000), (1e30, 48000), (-1e30, 96000), (0.3, 1500), (19999.0, 8000)):
        out, p = phasor(freq, sr, 20000)
        rows.append("%sf, %d, 0x%016xull, %s" % (float(f32(freq)).hex(), sr, fnv(map(bits32, out)), hexd(p)))
    table("PhasorRow", "float f; int sr; uint64_t hash; double phase;", "kPhasorRows", rows)
    out, p = phasor(440.7, 48000, 10000000, every=1000)
    lines.append("inline constexpr uint64_t kPhasorLongHash = 0x%016xull;  // 10 million samples at 440.7 Hz, every 1000th value" % fnv(map(bits32, out)))
    lines.append("inline constexpr double kPhasorLongPhase = %s;" % hexd(p))
    return "\n".join(lines) + "\n"


def main():
    text = make()
    if "--check" in sys.argv[1:]:
        with open(OUT, encoding="utf-8") as fh:
            if fh.read() != text:
                sys.exit("ref_operators_v2: %s is stale, run core/tools/ref_operators_v2.py" % OUT)
        return
    with open(OUT, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)
    print("wrote", OUT)


main()
