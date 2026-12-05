#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The house reverb's impulse responses (tools/cushn_measure.c), measured as Vane's Cushion measures itself
(Vane Cushion/Source/Analysis.h): the decay per octave (T30, and EDT), the echo density (Abel and Huang: when it
reaches 0.7 and 0.95 and stays), ringing (in the late tail, envelope taken out: bins more than 10 dB over their
sixth-of-an-octave neighbourhood, per 10,000, 200 Hz to 8 kHz; noise's is about 0.45), and the level (the tail's
energy against ROOM's). Needs numpy and scipy.
    python3 tools/cushn_measure.py DIR        (DIR: where cushn_measure wrote ir_*.f32)
"""
import sys, os
import numpy as np
from scipy.signal import butter, sosfilt
from scipy.special import erfc

FS = 44100


def decay(h):
    edc = np.cumsum((h * h)[::-1])[::-1]
    if edc[0] <= 0:
        return 0.0, 0.0
    db = 10 * np.log10(np.maximum(edc / edc[0], 1e-30))
    t = np.arange(len(h)) / FS

    def fit(hi, lo):
        m = (db <= hi) & (db >= lo)
        if m.sum() < 10:
            return 0.0
        slope = np.polyfit(t[m], db[m], 1)[0]
        return -60.0 / slope if slope < 0 else 0.0
    return fit(-5, -35), fit(0, -10)


def density(h):
    win, hop = int(0.020 * FS), int(0.001 * FS)
    expect = erfc(1 / np.sqrt(2))
    out = []
    for s in range(0, len(h) - win, hop):
        x = h[s:s + win]
        sd = np.sqrt(np.mean(x * x))
        out.append(np.mean(np.abs(x) > sd) / expect if sd > 0 else 0.0)
    return np.array(out)


def dens_time(ned, level):
    for i in range(len(ned)):
        if np.all(ned[i:i + 10] >= level):
            return i
    return -1


def ringing(h, t0, t1):
    a, b = int(t0 * FS), min(len(h), int(t1 * FS))
    x = h[a:b]
    half = int(0.005 * FS)
    e = np.convolve(h * h, np.ones(2 * half), mode="same")[a:b] / (2 * half)
    rms = np.sqrt(e)
    x = np.where(rms > 0, x / np.where(rms > 0, rms, 1), 0) * np.hanning(len(x))
    N = 1 << int(np.ceil(np.log2(len(x))))
    pw = np.abs(np.fft.rfft(x, N))[: N // 2] ** 2
    cum = np.concatenate([[0], np.cumsum(pw)])
    bin_hz, r = FS / N, 2 ** (1 / 6)
    over = total = 0
    worst = 0.0
    for k in range(int(200 / bin_hz), min(N // 2, int(8000 / bin_hz))):
        lo, hi = int(k / r), min(N // 2 - 1, int(k * r) + 1)
        mean = (cum[hi + 1] - cum[lo]) / (hi + 1 - lo)
        if mean <= 0:
            continue
        ratio = pw[k] / mean
        total += 1
        over += ratio > 10
        worst = max(worst, 10 * np.log10(ratio))
    return 10000 * over / max(total, 1), worst


def main():
    d = sys.argv[1] if len(sys.argv) > 1 else "."
    names = ["room", "plate", "hall", "shimmer", "cushn"]
    ref = None
    bands = [125, 250, 500, 1000, 2000, 4000, 8000]
    print("%-8s %6s %5s | %s | %-11s | %-11s | %s" % ("model", "T30", "EDT", " ".join("%5s" % (
        "%dk" % (f // 1000) if f >= 1000 else f) for f in bands), "density ms", "ringing", "level dB"))
    for n in names:
        p = os.path.join(d, "ir_%s.f32" % n)
        if not os.path.exists(p):
            continue
        st = np.fromfile(p, dtype=np.float32).reshape(-1, 2).astype(np.float64)
        nz = np.nonzero(np.abs(st).sum(1) > 1e-6)[0]
        st = st[nz[0]:] if len(nz) else st
        h = st[:, 0]
        # the decay times from the noise burst's response (from where the burst ends): an impulse spreads into
        # echoes a few steps tall in the 16-bit lines, below where a real send ever leaves them
        q = os.path.join(d, "burst_%s.f32" % n)
        bu = np.fromfile(q, dtype=np.float32).reshape(-1, 2).astype(np.float64)[int(0.020 * FS):, 0] \
            if os.path.exists(q) else h
        t30, edt = decay(bu)
        per = []
        for f in bands:
            sos = butter(2, [f / np.sqrt(2), min(f * np.sqrt(2), FS / 2 * 0.99)], "bandpass", fs=FS, output="sos")
            per.append(decay(sosfilt(sos, bu))[0])
        ned = density(h)
        r1, r2 = ringing(h, 0.15, 0.65), ringing(h, 0.65, 1.15)
        e = float(np.sum(bu * bu))                     # (the level: the burst's tail)
        ref = e if ref is None else ref
        print("%-8s %6.2f %5.2f | %s | %4d / %4d | %4.1f / %4.1f | %+5.1f" % (
            n, t30, edt, " ".join("%5.2f" % x for x in per), dens_time(ned, 0.7), dens_time(ned, 0.95),
            r1[0], r2[0], 10 * np.log10(e / ref)))


def clicks(d):
    """Knobs turned while noise plays (cushn_measure.c's knob_*.f32): a click is a burst of highs. The output's
    second difference (the highs), its energy in 2 ms windows, each over the median of the 50 ms around it; the
    loudest, against the same with the knobs still: dB more than still"""
    def peak(p):
        x = np.fromfile(p, dtype=np.float32).reshape(-1, 2).astype(np.float64)[int(0.3 * FS):, 0]
        h = np.diff(x, 2)
        w = int(0.002 * FS)
        e = np.add.reduceat(h * h, np.arange(0, len(h) - w, w))
        # each window against the median of the 50 ms around it: a knob that only makes the tail brighter or
        # darker moves the neighbourhood too; a click stands out of it
        loc = np.array([np.median(e[max(0, i - 12):i + 13]) for i in range(len(e))])
        return 10 * np.log10((e / loc)[12:-13].max())   # (not the ends, where the neighbourhood is cut short)
    print("\nclicks: the loudest burst of highs over its 50 ms around, dB more than with the knobs still")
    print("%-8s %6s %6s %6s" % ("model", "SIZE", "DAMP", "PRE"))
    for n in ["room", "plate", "hall", "shimmer", "cushn"]:
        p0 = os.path.join(d, "knob_%s_still.f32" % n)
        if not os.path.exists(p0):
            continue
        ref = peak(p0)
        print("%-8s %s" % (n, " ".join("%+6.1f" % (peak(os.path.join(d, "knob_%s_%s.f32" % (n, k))) - ref)
                                         for k in ("size", "damp", "pre"))))


if __name__ == "__main__":
    main()
    clicks(sys.argv[1] if len(sys.argv) > 1 else ".")
