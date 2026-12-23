#!/usr/bin/env python3
"""The filter of pink() (SPEC-formelsprache-v2.0 section 3.2): our own fit, no values taken from elsewhere.

Structure: six one-pole low-passes side by side, one direct and one part delayed by one raster step, all added. The raster
runs at 48 000 values per second. Target: power proportional to 1/f (-3.01 dB per octave) from 20 Hz to 20 kHz.

Usage:  design_pink.py         check the values that the synth uses (core/include/sqn/random_ops.h)
        design_pink.py --fit   fit again from our own start values (least squares, the worst places weighted more)

Only the Python standard library is needed.
"""
import cmath
import math
import sys

RATE = 48000.0
FREQS = [20.0 * 1000.0 ** (i / 240.0) for i in range(241)]
# poles b0..b5, gains b0..b5, direct, delayed
VALUES = [0.99812100, 0.99051735, 0.96389146, 0.86967900, 0.58338401, -0.92218048,
          0.07260166, 0.08375607, 0.15303775, 0.29020443, 0.55258918, -0.08682029,
          0.61615585, 0.14028770]


def response(v, f):
    z = cmath.exp(-2j * math.pi * f / RATE)
    h = v[12] + v[13] * z
    for k in range(6):
        h += v[6 + k] / (1.0 - v[k] * z)
    return h


def deviation(v):
    """dB over the 1/f line at every frequency, without the common level."""
    d = [20.0 * math.log10(abs(response(v, f))) + 10.0 * math.log10(f) for f in FREQS]
    mid = (max(d) + min(d)) / 2.0
    return [x - mid for x in d]


def output_rms(v):
    """RMS of y for white noise that is evenly spread over -1..1 (variance 1/3): power sum of the impulse response."""
    h = [v[12] + sum(v[6:12]), v[13] + sum(v[6 + k] * v[k] for k in range(6))]
    state = [v[6 + k] * v[k] for k in range(6)]
    for _ in range(40000):
        state = [v[k] * state[k] for k in range(6)]
        h.append(sum(state))
    return math.sqrt(sum(x * x for x in h) / 3.0)


def solve(a, b):
    n = len(b)
    m = [row[:] + [b[i]] for i, row in enumerate(a)]
    for c in range(n):
        p = max(range(c, n), key=lambda r: abs(m[r][c]))
        m[c], m[p] = m[p], m[c]
        for r in range(c + 1, n):
            f = m[r][c] / m[c][c]
            for k in range(c, n + 1):
                m[r][k] -= f * m[c][k]
    x = [0.0] * n
    for r in range(n - 1, -1, -1):
        x[r] = (m[r][n] - sum(m[r][k] * x[k] for k in range(r + 1, n))) / m[r][r]
    return x


def fit():
    # Start: corner frequencies evenly spread over the pitches, gains falling by the square root of the frequency.
    corners = [15.0, 70.0, 300.0, 1300.0, 5000.0]
    v = [math.exp(-2.0 * math.pi * f / RATE) for f in corners] + [-0.8]
    v += [0.6 * math.sqrt(f / RATE) * math.sqrt(2.0 * math.pi) for f in corners] + [-0.1, 0.5, 0.1]
    weight = [1.0] * len(FREQS)

    def residual(x):
        if any(abs(p) >= 0.99999 for p in x[:6]):
            return None
        d = [20.0 * math.log10(abs(response(x, f))) + 10.0 * math.log10(f) for f in FREQS]
        mean = sum(w * y for w, y in zip(weight, d)) / sum(weight)
        return [math.sqrt(w) * (y - mean) for w, y in zip(weight, d)]

    for _round in range(30):
        lam = 1e-2
        r = residual(v)
        cost = sum(x * x for x in r)
        for _ in range(60):
            jac = []
            for k in range(14):
                step = 1e-7
                w = v[:]
                w[k] += step
                other = residual(w) or r
                jac.append([(p - q) / step for p, q in zip(other, r)])
            jtj = [[sum(p * q for p, q in zip(jac[i], jac[j])) for j in range(14)] for i in range(14)]
            jtr = [-sum(p * q for p, q in zip(jac[i], r)) for i in range(14)]
            for i in range(14):
                jtj[i][i] *= 1.0 + lam
                jtj[i][i] += 1e-12
            new = [x + dx for x, dx in zip(v, solve(jtj, jtr))]
            nr = residual(new)
            if nr is not None and sum(x * x for x in nr) < cost:
                v, r, lam = new, nr, lam / 3.0
                gain = cost - sum(x * x for x in r)
                cost -= gain
                if gain < 1e-12:
                    break
            else:
                lam *= 10.0
                if lam > 1e8:
                    break
        dev = deviation(v)
        worst = max(map(abs, dev))
        weight = [w * (1.0 + (abs(x) / worst) ** 4) for w, x in zip(weight, dev)]
        top = max(weight)
        weight = [w / top for w in weight]
    # Level: y has an RMS of 1.8 (the output is 0.1 * y, RMS 0.18).
    scale = 1.8 / output_rms(v)
    return v[:6] + [x * scale for x in v[6:]]


def main():
    v = fit() if "--fit" in sys.argv[1:] else VALUES
    print("poles   ", " ".join("%.8f" % x for x in v[:6]))
    print("gains   ", " ".join("%.8f" % x for x in v[6:12]))
    print("direct %.8f  delayed %.8f" % (v[12], v[13]))
    print("largest deviation from 1/f, 20 Hz to 20 kHz: %.4f dB" % max(map(abs, deviation(v))))
    print("RMS of y: %.4f (output: a tenth of it)" % output_rms(v))


main()
