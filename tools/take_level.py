#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""take_level: how loud each stretch of a take was, through the sound that was on (the take's changes of sound).

    python3 tools/take_level.py recording2.mvt          (make take-level TAKE=recording2.mvt)

The take is played through each sound it used (build/desktop/take_level, take_level_clp), with and without its
pressure; each stretch between two changes of sound is measured over its own 400 ms windows (gated as LUFS is:
-70, then 10 dB under the mean). A line a stretch: when, the sound, its loudness, without pressure, and its
loudest window. Then a line a sound: the median of its stretches. Jumps between neighbours show as the "step"
column (this stretch against the one before, in dB).

    python3 tools/take_level.py recording2.mvt --all 0x10 0x11 0x2064 ...

plays every stretch through every sound listed (codes as in the take: 0x0NNN YARD's place, 0x2NNN Clipper's), so the
sounds are compared on the same notes. COMP=2 in the environment: POLY COMP FULL after the engine, as GLO sets it.
The ARP is not in a take (it plays from the keys), so its steps are not measured here: tools/yard_loud.c --real has
an ARP passage.
"""
import math, os, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
B = os.path.join(HERE, "..", "build", "desktop")


def words(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[8:12])[0]
    return struct.unpack("<%dI" % n, b[16:16 + 4 * n])


def stretches(ws):
    """[(start s, code)] from the take's changes of sound; the stretches with notes in them"""
    t, out, notes = 0, [], []
    for x in ws:
        st = (x >> 16) & 0xFF
        t += (x >> 24) if st else ((x >> 24) << 16 | (x & 0xFFFF))
        if (st & 0xF0) == 0xC0:
            out.append((t / 1000.0, ((x >> 8) & 0x7F) << 7 | (x & 0x7F)))
        elif (st & 0xF0) == 0x90 and (x & 0x7F):
            notes.append(t / 1000.0)
    return out, notes, t / 1000.0


peaks = {}


def render(take, code, nopress, cache={}):
    key = (code, nopress)
    if key not in cache:
        kind, place = code >> 12, code & 0xFFF
        if kind not in (0, 2):
            return None                  # (a user's sound: not in the factory lists)
        tool = os.path.join(B, "take_level" if kind == 0 else "take_level_clp")
        args = [tool, take, str(place)] + (["nopress"] if nopress else [])
        out = subprocess.run(args, capture_output=True, text=True, check=True).stdout.split()
        cache[key] = {round(float(out[i]), 1): float(out[i + 1]) for i in range(0, len(out), 3)}
        peaks[key] = {round(float(out[i]), 1): float(out[i + 2]) for i in range(0, len(out), 3)}
    return cache[key]


def loudness(win, a, b):
    """gated loudness of the 400 ms windows ending in [a + 0.4, b], and the loudest"""
    xs = [v for t, v in win.items() if a + 0.4 <= t <= b and v > -70.0]
    if not xs:
        return None, None
    mean = 10 * math.log10(sum(10 ** (v / 10) for v in xs) / len(xs))
    ys = [v for v in xs if v > mean - 10.0] or xs
    return 10 * math.log10(sum(10 ** (v / 10) for v in ys) / len(ys)), max(xs)


def name(code):
    return ("YARD %d" if code >> 12 == 0 else "CLP %d" if code >> 12 == 2 else "user %d") % (code & 0xFFF)


def main(argv):
    take = argv[1]
    ws = words(take)
    pcs, notes, end = stretches(ws)
    names = {}
    try:                                 # the YARD sounds' names, from the synth's table
        src = open(os.path.join(HERE, "..", "app", "synth.c")).read()
        import re
        tab = src[src.index("SYNTH_SOUNDS[]"):]
        for i, m in enumerate(re.finditer(r'\{"([A-Z0-9 +\-]+)",', tab)):
            names[i] = m.group(1)
    except (OSError, ValueError):
        pass
    print("%-8s %-8s %-22s %7s %8s %7s %6s" % ("from s", "to s", "sound", "LUFS", "no press", "loudest", "step"))
    by, last = {}, None
    for i, (t0, code) in enumerate(pcs):
        t1 = pcs[i + 1][0] if i + 1 < len(pcs) else end + 1.0
        if t1 - t0 < 1.0 or not any(t0 <= n < t1 for n in notes):
            continue
        w, w0 = render(take, code, False), render(take, code, True)
        if w is None:
            continue
        l, mx = loudness(w, t0, t1)
        l0, _ = loudness(w0, t0, t1)
        if l is None:
            continue
        label = name(code) + (" " + names[code & 0xFFF] if code >> 12 == 0 and (code & 0xFFF) in names else "")
        step = "" if last is None else "%+.1f" % (l - last)
        print("%-8.1f %-8.1f %-22s %7.1f %8.1f %7.1f %6s" % (t0, t1, label[:22], l, l0, mx, step))
        by.setdefault(label, []).append(l)
        last = l
    print("\nby sound (median of its stretches):")
    for k, v in sorted(by.items(), key=lambda kv: -sorted(kv[1])[len(kv[1]) // 2]):
        print("  %-24s %6.1f  (%d)" % (k, sorted(v)[len(v) // 2], len(v)))



def matrix(take, codes):
    """every stretch through every sound: each sound's level on the same playing, against the stretch's mean"""
    ws = words(take)
    pcs, notes, end = stretches(ws)
    spans = [(t0, pcs[i + 1][0] if i + 1 < len(pcs) else end + 1.0) for i, (t0, _) in enumerate(pcs)]
    spans = [(a, b) for a, b in spans if b - a >= 1.0 and any(a <= n < b for n in notes)]
    rows = {c: [loudness(render(take, c, False), a, b)[0] for a, b in spans] for c in codes}
    ref = [sum(rows[c][j] for c in codes) / len(codes) for j in range(len(spans))]
    print("%-10s %7s %7s %7s   (dB against the mean of these sounds on the same stretch; spread: across stretches)"
          % ("sound", "median", "min", "max"))
    for c in codes:
        d = sorted(rows[c][j] - ref[j] for j in range(len(spans)))
        print("%-10s %+7.1f %+7.1f %+7.1f   absolute: %5.1f to %5.1f" % (name(c), d[len(d) // 2], d[0], d[-1],
              min(rows[c]), max(rows[c])))


if __name__ == "__main__":
    if len(sys.argv) > 2 and sys.argv[2] == "--all":
        matrix(sys.argv[1], [int(c, 0) for c in sys.argv[3:]])
    else:
        main(sys.argv)
