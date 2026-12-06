#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""CUSHN's constants (app/clipper/src/fx.c, the house reverb's warm room after Vane's Cushion): the lines' lengths
and the early reflections, at the plate's rate (22.05 kHz) and in the plate's memory.
- 16 lines, primes, spread evenly with a jitter between lo and 3.25 x lo (Cushion's 20 to 65 ms), lo as long as
  the plate's memory allows once the pre-delay line (100 ms, then 40 ms of reflections) is taken;
- 12 reflections a side, from 3 to 40 ms, times drawn with a density growing as t^2 (a room's), random signs,
  level (3 ms / t)^0.9, in Q15 at half scale.
    python3 tools/cushn_gen.py
"""
import random

PL_TOTAL = 105 + 79 + 281 + 205 + 512 + 3299 + 1334 + 2756 + 687 + 3124 + 1968 + 2343 + 2206   # fx.c PL_TOTAL
FS = 22050
PRE = 2206 + 882 + 2                                    # fx.c CU_PRE
NL = 16


def primes_upto(n):
    s = bytearray([1]) * (n + 1)
    s[0] = s[1] = 0
    for i in range(2, int(n ** .5) + 1):
        if s[i]:
            s[i * i::i] = bytearray(len(s[i * i::i]))
    return [i for i in range(n + 1) if s[i]]


P = primes_upto(4000)


def lengths(lo_ms, hi_ms, seed=7):
    rng = random.Random(seed)
    lo, hi = lo_ms * FS / 1000, hi_ms * FS / 1000
    out = []
    for k in range(NL):
        x = lo + (hi - lo) * (k + 0.5 + 0.8 * (rng.random() - 0.5)) / NL
        out.append(min(P, key=lambda q: abs(q - x) + (1e9 if q in out else 0)))
    return out


best = None
for lo10 in range(50, 400):
    L = lengths(lo10 / 10, lo10 / 10 * 3.25)
    if sum(L) <= PL_TOTAL - PRE - 8:
        best = (lo10 / 10, L)
lo, L = best
print("lines %.1f-%.1f ms, CU_SUM %d (of %d)" % (lo, lo * 3.25, sum(L), PL_TOTAL - PRE))
print("CU_LEN", L)
# (0.22 lite) the tail at half the rate (11.025 kHz): the same times at half the samples, the nearest distinct primes
H = []
for x in L:
    H.append(min((q for q in P if q not in H), key=lambda q: abs(q - x / 2)))
print("CU_LEN at 11.025 kHz (fx.c)", H, "CU_SUM", sum(H))
rng = random.Random(11)
for side in (0, 1):
    t0, t1, taps = 3.0, 40.0, []
    for j in range(12):
        u = (j + rng.random()) / 12
        t = (t0 ** 3 + (t1 ** 3 - t0 ** 3) * u) ** (1 / 3)
        taps.append((round(t * FS / 1000), (t0 / t) ** 0.9 * (1 if rng.random() < .5 else -1)))
    print("CU_ERD[%d]" % side, [d for d, g in taps])
    print("CU_ERG[%d]" % side, [round(g * 32767 * 0.5) for d, g in taps])
