// SPDX-License-Identifier: GPL-3.0-only
// node web/take_test.mjs: take.js's conversions round-trip (the page's take <-> MIDI)
import { readTake, writeTake, writeMid, readMid, notesOf, flatten } from "./take.js";
const ev = [[0, 0xb0, 74, 60], [0, 0x91, 48, 90], [400, 0x92, 60, 100], [600, 0x82, 60, 0], [600, 0xd2, 40, 0],
  [610, 0xe2, 0, 80], [7000, 0x81, 48, 0], [200000, 0x93, 67, 80], [200100, 0x83, 67, 0]];
const t = readTake(writeTake(ev));
if (JSON.stringify(t.events) !== JSON.stringify(ev) || t.duration !== 200100) throw new Error("take round trip");
const back = readMid(writeMid(t));
if (JSON.stringify(back) !== JSON.stringify(ev)) throw new Error("MIDI round trip: " + JSON.stringify(back));
const n = notesOf(t.events, t.duration);
if (n.length !== 3 || n[0].off !== 7000) throw new Error("notes");
const f = flatten([[0, 0x91, 60, 90], [0, 0x92, 60, 90], [5, 0xd1, 40, 0], [9, 0xb0, 101, 0], [10, 0x81, 60, 0], [20, 0x82, 60, 0]]);
if (JSON.stringify(f) !== JSON.stringify([[0, 0x90, 60, 90], [5, 0xa0, 60, 40], [20, 0x80, 60, 0]])) throw new Error("flatten: " + JSON.stringify(f));
// (0.20) changes of sound: the take's 14-bit code <-> Bank Select and Program Change, both ways; a program with no
// such bank (another file's) dropped
{
  const pc = [[0, 0xc0, 0x20, 0x05], [0, 0x90, 60, 100], [300, 0xc0, 0x01, 0x03], [600, 0x80, 60, 0]];   // Clipper 5; YARD 131
  const mid = readMid(writeMid({ events: pc, duration: 600 }));
  if (JSON.stringify(mid) !== JSON.stringify(pc)) throw new Error("program round trip: " + JSON.stringify(mid));
  const one = readMid(writeMid({ events: flatten(pc), duration: 600 }));
  if (JSON.stringify(one) !== JSON.stringify(pc)) throw new Error("program, flattened: " + JSON.stringify(one));
  const trk = [0, 0xb0, 0, 0, 0, 0xc0, 9, 5, 0x90, 60, 90, 0, 0xff, 0x2f, 0];   // CC0 0, program 9, a note
  const other = readMid(Uint8Array.from([0x4d, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 0, 0, 1, 1, 0xf4, 0x4d, 0x54, 0x72, 0x6b,
    0, 0, 0, trk.length, ...trk]));
  if (other.length !== 1 || other[0][1] !== 0x90) throw new Error("a bankless program: " + JSON.stringify(other));
}
console.log("take.js: all checks passed");
