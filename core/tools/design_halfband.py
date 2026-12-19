#!/usr/bin/env python3
"""Designs the allpass coefficients of the polyphase IIR halfband filters in oversample.h.

H(z) = 1/2 * (A0(z^2) + z^-1 * A1(z^2)), A0/A1 = cascades of first-order allpasses
(a + z^-1) / (1 + a z^-1). Coefficients alternate between A0 and A1 (sorted ascending).
The design minimizes the worst stopband gain for a given stopband edge (a minimax fit by
Nelder-Mead, pure Python, no libraries). Usage: design_halfband.py <n_coefs> <stop_edge>
where stop_edge is the stopband start as a fraction of the filter's output rate (0.25 .. 0.5).
"""
import cmath, math, random, sys

def mag(a, w):
    z1 = cmath.exp(-2j * w)  # z^-2
    def ap(cs):
        r = 1
        for c in cs:
            r *= (c + z1) / (1 + c * z1)
        return r
    return abs(0.5 * (ap(a[0::2]) + cmath.exp(-1j * w) * ap(a[1::2])))

def cost(a, ws, grid, p):
    if any(c <= 0 or c >= 1 for c in a):
        return 1e9
    return sum(mag(a, w) ** p for w in grid) ** (1.0 / p)

def design(n, stop):
    ws = 2 * math.pi * stop
    grid = [ws + (math.pi - ws) * i / 200 for i in range(201)]
    best = None
    random.seed(1)
    for _ in range(12):
        x = sorted(random.uniform(0.02, 0.98) for _ in range(n))
        for p in (4, 16, 64):  # tighten towards the minimax solution
            x = nelder_mead(lambda v: cost(v, ws, grid, p), x)
        c = max(mag(x, w) for w in grid)
        if best is None or c < best[0]:
            best = (c, sorted(x))
    return best

def nelder_mead(f, x0, iters=1500):
    n = len(x0)
    pts = [x0] + [[x0[j] + (0.03 if j == i else 0) for j in range(n)] for i in range(n)]
    vals = [f(p) for p in pts]
    for _ in range(iters):
        order = sorted(range(n + 1), key=lambda i: vals[i])
        pts = [pts[i] for i in order]; vals = [vals[i] for i in order]
        cen = [sum(p[j] for p in pts[:-1]) / n for j in range(n)]
        refl = [cen[j] + (cen[j] - pts[-1][j]) for j in range(n)]
        fr = f(refl)
        if fr < vals[0]:
            ex = [cen[j] + 2 * (cen[j] - pts[-1][j]) for j in range(n)]
            fe = f(ex)
            pts[-1], vals[-1] = (ex, fe) if fe < fr else (refl, fr)
        elif fr < vals[-2]:
            pts[-1], vals[-1] = refl, fr
        else:
            con = [cen[j] + 0.5 * (pts[-1][j] - cen[j]) for j in range(n)]
            fc = f(con)
            if fc < vals[-1]:
                pts[-1], vals[-1] = con, fc
            else:
                pts = [pts[0]] + [[pts[0][j] + 0.5 * (p[j] - pts[0][j]) for j in range(n)] for p in pts[1:]]
                vals = [vals[0]] + [f(p) for p in pts[1:]]
    return pts[0]

if __name__ == "__main__":
    n, stop = int(sys.argv[1]), float(sys.argv[2])
    c, a = design(n, stop)
    print("stopband max %.1f dB" % (20 * math.log10(c)))
    print(", ".join("%.9f" % v for v in a))
