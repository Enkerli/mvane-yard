#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Each sound's level rebalanced on playing as the maintainer plays (0.17.1; the maintainer, 2026-11-30: tuning the ARP at MASTER 100%,
"I found myself needing to adjust some of their levels, including reducing some"; his recordings: velocity a median
57 to 63, no pressure with the ARP, single notes).

The trims (make clp-trim) match each sound on one phrase at velocity 100 and pressure 64. Played as the ARP plays,
at velocity 60 and no pressure, the sounds come out 7 to 12 dB under it, and not by the same amount: a sound whose
pressure was routed to its level sags without it (the organs 3.5 dB), one whose was not does not (CZ STRING 0.2).
This moves each sound by the median of its distances, in up to three ways of playing (tools/clp_loud.c and yard_loud.c
--real: ARP steps, single notes, chords; velocity 60 to 64, no pressure), from its group's median: the chord
sounds' and the mono sounds' apart, so "halfway" holds (a chord sound's single note about 3 dB under a mono
sound's), and the median sound stays where it is: the sounds move against each other, the instrument as a whole
is not louder. At most MAX_DB either way; a way of playing in which a sound's notes do not come to their level (a
slow pad's ARP steps) is left out for it, and a chord sound's chords stay within CHORD_DB of the median's. A sound
whose level is its pressure (a bowed string: PRESS_DB or more between pressure 64 and none) stays as calibrated,
at pressure 64. The ARP steps are played an octave and two up, where the maintainer's ARP plays (a median note of 78). Writes app/clipper/gen/clp_trim.h (the table, each trim times its
change) and app/synth.c (YARD's factory LEVELs); make clp-rebalance then runs clp-trim's fix (a sound limited past
6 dB played hard comes down) and the loudness report.
  python3 tools/rebalance.py CLP_REAL.txt YARD_REAL.txt
"""
import math
import os
import re
import statistics as st
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
TRIM = os.path.join(ROOT, "app", "clipper", "gen", "clp_trim.h")
SYNTH = os.path.join(ROOT, "app", "synth.c")
MAX_DB = 9.0
SLOW_DB = 6.0                                       # (a way of playing left out: its notes this much under the median's)
CHORD_DB = 4.0                                      # (a chord sound's chords: within this of the median sound's)
PRESS_DB = 4.0                                      # (a sound whose level is its pressure, by this much: left as it is)
SCEN = ["arp", "line", "chord"]


def read(path):
    out = []
    for line in open(path):
        p = line.rstrip("\n").split("\t")
        if len(p) == 8:
            out.append(dict(name=p[0], engine=int(p[1]), preset=int(p[2]), mono=int(p[3]),
                            **{k: float(v) for k, v in zip(SCEN, p[4:7])}, line64=float(p[7])))
    return out


def main(argv):
    rows = read(argv[1]) + read(argv[2])
    ok = [r for r in rows if all(r[k] > -90 for k in SCEN)]
    ref = {m: {k: st.median([r[k] for r in ok if r["mono"] == m]) for k in SCEN} for m in (0, 1)}
    # a way of playing counts for a sound only if its notes come to their level in it: ARP steps of 62 ms and single
    # notes of 0.4 s are over before a slow pad swells (GLASS PAD's steps 15 dB under its notes, where the median
    # chord sound's are 3 under); and a chord sound's chords end within CHORD_DB of the median's, so a sound loud
    # in single notes and not in chords (SITAR) comes down only so far
    gap = {m: {"arp": st.median([r["arp"] - r["line"] for r in ok if r["mono"] == m]),
               "line": st.median([r["line"] - r["chord"] for r in ok if r["mono"] == m])} for m in (0, 1)}
    for r in rows:
        if r not in ok:
            r["db"], r["used"] = 0.0, []
            continue
        if r["line64"] - r["line"] > PRESS_DB:   # (played with pressure: as calibrated, at pressure 64)
            r["db"], r["used"] = 0.0, ["pressure: as calibrated"]
            continue
        g = gap[r["mono"]]
        used = ["chord"]
        if r["line"] - r["chord"] >= g["line"] - SLOW_DB:
            used.append("line")
            if r["arp"] - r["line"] >= g["arp"] - SLOW_DB:
                used.append("arp")
        c = st.median([ref[r["mono"]][k] - r[k] for k in used])
        if not r["mono"]:
            lo = ref[0]["chord"] - r["chord"] - CHORD_DB
            c = max(lo, min(lo + 2 * CHORD_DB, c))
        r["db"], r["used"] = max(-MAX_DB, min(MAX_DB, c)), used
    # the Clipper table
    src = open(TRIM).read()
    body = re.search(r"\{\n(.*)\n\};", src, re.S).group(1)
    table = [[int(x) for x in re.findall(r"\d+", row)] for row in body.split("\n") if row.strip()]
    for r in rows:
        if r["engine"] < len(table) and r["preset"] < 40 and table[r["engine"]][r["preset"]]:
            q = table[r["engine"]][r["preset"]] * 10 ** (r["db"] / 20)
            table[r["engine"]][r["preset"]] = int(min(130000, max(1, round(q))))
    head = src[:src.index("static const uint32_t")]
    head = head.rstrip(" */\n") + ("; then rebalanced on\n * the maintainer's playing (tools/rebalance.py: velocity 60, no pressure, "
                                   "ARP steps, single notes, chords; at most %.0f dB) */\n" % MAX_DB) \
        if "rebalanced" not in head else head
    with open(TRIM, "w") as f:
        f.write(head + "static const uint32_t CLP_TRIM_Q15[NENGINES][40] = {\n")
        for row in table:
            f.write("    {" + ",".join(str(x) for x in row) + "},\n")
        f.write("};\n")
    # YARD's factory LEVELs (half dB; 40..88: -12..+12 dB)
    s = open(SYNTH).read()
    for r in rows:
        if r["engine"] != 255:
            continue
        m = re.search(r'\{"%s", %d, \{[^}]*\[SP_LEVEL\] = (\d+)\}\}' % (re.escape(r["name"]), r["mono"]), s)
        if not m:
            raise SystemExit(f"rebalance: YARD's {r['name']} not found in synth.c")
        old = int(m.group(1))
        new = max(40, min(88, old + round(2 * r["db"])))
        s = s[:m.start(1)] + str(new) + s[m.end(1):]
        r["yard"] = (old, new)
    open(SYNTH, "w").write(s)
    # what moved
    print(f"references (median, dB): chord sounds {ref[0]}, mono sounds {ref[1]}")
    moved = sorted(rows, key=lambda r: -abs(r["db"]))
    print(f"{sum(1 for r in rows if abs(r['db']) >= 3)} of {len(rows)} sounds moved 3 dB or more; the most:")
    for r in moved[:25]:
        extra = f"  LEVEL {r['yard'][0]} -> {r['yard'][1]}" if "yard" in r else ""
        print(f"  {r['name']:<16} {'mono' if r['mono'] else 'poly'} {r['db']:+5.1f} dB "
              f"(arp {r['arp']:.1f}, line {r['line']:.1f}, chord {r['chord']:.1f}; from {'+'.join(r['used'])}){extra}")
    print("YARD's:")
    for r in rows:
        if "yard" in r:
            print(f"  {r['name']:<16} {r['db']:+5.1f} dB  LEVEL {r['yard'][0]} -> {r['yard'][1]}")


if __name__ == "__main__":
    main(sys.argv)
