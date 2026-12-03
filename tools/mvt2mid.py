#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A take from the FM-1 (take.mvt: core/rec.h) to a standard MIDI file, and back.

  tools/mvt2mid.py take.mvt [out.mid]      one channel, one clip in a DAW: each note's pressure as poly aftertouch
  tools/mvt2mid.py --mpe take.mvt [out.mid]   the MPE channels kept (a DAW may split them into a clip each)
                                           1 ms = 1 tick at 120 bpm (500 ticks a beat)
  tools/mvt2mid.py --info take.mvt         what it holds
"""
import struct, sys

MAGIC = 0x3154564D
TPB = 500  # ticks a beat: at the file's 120 bpm a tick is a millisecond

def read_take(path):
    b = open(path, "rb").read()
    magic, ver, count, dur = struct.unpack_from("<4I", b)
    if magic != MAGIC or ver != 1 or len(b) < 16 + 4 * count:
        raise SystemExit(f"{path}: not an mvane take")
    words = struct.unpack_from(f"<{count}I", b, 16)
    t, events = 0, []
    for w in words:
        st = (w >> 16) & 0xFF
        if st == 0:
            t += (w >> 24) << 16 | (w & 0xFFFF)  # a time word: the gap's top byte in dt
            continue
        t += w >> 24
        events.append((t, st, (w >> 8) & 0x7F, w & 0x7F))
    return events, dur

def flatten(events):
    """MPE on 16 channels -> one channel: notes on channel 1 (a note held twice sounds once), a member channel's
    pressure as poly aftertouch on its notes, its slide (CC74) and bend as channel 1's; the MPE set-up dropped"""
    held = {c: set() for c in range(16)}   # notes on each channel
    count = {}                              # how many channels hold a note
    out = []
    for t, st, d1, d2 in events:
        kind, ch = st & 0xF0, st & 15
        if kind == 0x90 and d2:
            held[ch].add(d1)
            count[d1] = count.get(d1, 0) + 1
            if count[d1] == 1:
                out.append((t, 0x90, d1, d2))
        elif kind in (0x80, 0x90):
            if d1 in held[ch]:
                held[ch].discard(d1)
                count[d1] -= 1
                if count[d1] == 0:
                    out.append((t, 0x80, d1, 0))
        elif kind == 0xD0:
            if ch == 0:
                out.append((t, 0xD0, d1, 0))
            else:
                out += [(t, 0xA0, n, d1) for n in sorted(held[ch])]
        elif kind == 0xA0:
            out.append((t, 0xA0, d1, d2))
        elif kind == 0xB0:
            if d1 not in (100, 101, 6, 38):  # the MPE configuration and bend ranges
                out.append((t, 0xB0, d1, d2))
        elif kind == 0xE0:
            out.append((t, 0xE0, d1, d2))
        elif kind == 0xC0:  # a change of sound, kept (write_mid makes it MIDI's)
            out.append((t, 0xC0, d1, d2))
    return out


def program_to_midi(t, st, d1, d2):
    """(0.20) a take's change of sound (0xC0, the sound's 14-bit code in both data bytes: its kind, 0 YARD, 1 the
    user's YARD sounds, 2 Clipper, 3 the user's Clipper sounds, over its index's 12 bits) as Bank Select and Program
    Change: CC0 1 + the kind, CC32 the index's top bits, the program its low 7 (as web/take.js)"""
    code, ch = d1 << 7 | d2, st & 15
    kind, idx = code >> 12, code & 0xFFF
    return [(t, 0xB0 | ch, 0, 1 + kind), (t, 0xB0 | ch, 32, idx >> 7), (t, 0xC0 | ch, idx & 0x7F, 0)]


def program_from_midi(bank0, bank32, prog):
    """Bank Select and Program Change -> the take's (d1, d2); None without such a bank (another file's program)"""
    if not 1 <= bank0 <= 4:
        return None
    code = (bank0 - 1) << 12 | ((bank32 << 7 | prog) & 0xFFF)
    return code >> 7, code & 0x7F


def vlq(n):
    out = [n & 0x7F]
    while n > 0x7F:
        n >>= 7
        out.insert(0, 0x80 | (n & 0x7F))
    return bytes(out)

def write_mid(events, dur, path):
    trk, last = bytearray(b"\x00\xff\x51\x03\x07\xa1\x20"), 0  # tempo 120 bpm
    for t, st, d1, d2 in [m for e in events for m in (program_to_midi(*e) if e[1] & 0xF0 == 0xC0 else [e])]:
        trk += vlq(t - last) + bytes([st, d1] if st & 0xF0 in (0xC0, 0xD0) else [st, d1, d2])
        last = t
    trk += vlq(max(0, dur - last)) + b"\xff\x2f\x00"
    open(path, "wb").write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, TPB) + b"MTrk" + struct.pack(">I", len(trk)) + trk)

def main(argv):
    if len(argv) >= 2 and argv[0] == "--info":
        ev, dur = read_take(argv[1])
        notes = sum(1 for e in ev if e[1] & 0xF0 == 0x90 and e[3])
        chans = sorted({e[1] & 15 for e in ev})
        print(f"{argv[1]}: {dur / 1000:.1f} s, {len(ev)} events, {notes} notes, channels {[c + 1 for c in chans]}")
        return
    mpe = "--mpe" in argv
    argv = [a for a in argv if a != "--mpe"]
    if not argv:
        raise SystemExit(__doc__)
    out = argv[1] if len(argv) > 1 else argv[0].rsplit(".", 1)[0] + ".mid"
    ev, dur = read_take(argv[0])
    write_mid(ev if mpe else flatten(ev), dur, out)
    print(f"{out}: {len(ev)} events, {dur / 1000:.1f} s")

if __name__ == "__main__":
    main(sys.argv[1:])
