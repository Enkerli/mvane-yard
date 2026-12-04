// SPDX-License-Identifier: GPL-3.0-only
// Your rhythms (0.18): the settings record's fourteen (app/settings.h rhy_user), read and written by the page; each
// checked as the FM-1 will read it (core/upi.c, the subset of UPI it plays) and previewed with the suite's own engine
// (web/lib/upi, the reference core/upi.c is tested against). Pure functions: web/rhythms_test.mjs checks them.
import { parseUPI, rotate, barlowTransform, shortLong } from "./lib/upi/upi.js";
import { parseProgressive, progressiveAt, defaultTransformer } from "./lib/upi/progressive.js";

export const MAGIC = 0x4d56413f;                     // "MVA?": the 0.21 record, 732 bytes (the arranger's taste after
                                                     // 0.19's "MVA>", 536; 0.18's "MVA=", 532; "MVA<", 512)
export const MAGIC_536 = 0x4d56413e, MAGIC_532 = 0x4d56413d, MAGIC_512 = 0x4d56413c;
export const SIZE = 732, USER_AT = 64, USER_N = 14, ENTRY = 32, NAME = 10, TEXT = 16, MAX_STEPS = 64;

const ascii = (s) => /^[\x20-\x7e]*$/.test(s);

/** The settings file's rhythms, or { ok: false, why } for a record the page must not touch. */
export function readRhythms(bytes) {
  const b = bytes instanceof Uint8Array ? bytes : new Uint8Array(bytes);
  const magic = b.length >= 4 ? new DataView(b.buffer, b.byteOffset, b.length).getUint32(0, true) : 0;
  if (!(b.length === SIZE && magic === MAGIC) && !(b.length === 536 && magic === MAGIC_536)
      && !(b.length === 532 && magic === MAGIC_532)
      && !(b.length === 512 && magic === MAGIC_512))
    return { ok: false, why: b.length < 512 ? "older" : "unknown" };
  const list = [];
  const str = (at, n) => { let s = ""; for (let i = 0; i < n && b[at + i]; i++) s += String.fromCharCode(b[at + i]); return s; };
  for (let k = 0; k < USER_N; k++) {
    const at = USER_AT + k * ENTRY, text = str(at + NAME, TEXT);
    if (!text) continue;
    list.push({ slot: k + 1, name: str(at, NAME), text, rot: b[at + 26], ons: b[at + 27], shrt: b[at + 28], lng: b[at + 29],
                prot: (b[at + 30] << 24) >> 24, pons: b[at + 31] });
  }
  return { ok: true, list };
}

/** The same record with these rhythms in it (the rest of the settings as they were); each entry checked first. */
export function writeRhythms(bytes, list) {
  const r = readRhythms(bytes);
  if (!r.ok) throw new Error("these settings are older than 0.18's: SAVE once on the FM-1, then read them again");
  if (list.length > USER_N) throw new Error(`${USER_N} rhythms at most`);
  const b = new Uint8Array(bytes);
  b.fill(0, USER_AT, USER_AT + USER_N * ENTRY);
  const used = new Set(list.filter((e) => e.slot >= 1 && e.slot <= USER_N).map((e) => e.slot));
  let free = 1;
  for (const e of list) {
    const c = check(e.text);
    if (!c.ok) throw new Error(`${e.text || "(empty)"}: ${c.why}`);
    const name = (e.name || "").toUpperCase();
    if (name.length > NAME || !ascii(name)) throw new Error(`${name}: a name is ${NAME} plain letters at most`);
    let slot = e.slot >= 1 && e.slot <= USER_N ? e.slot : 0;
    if (!slot) { while (used.has(free)) free++; slot = free; used.add(slot); }
    const at = USER_AT + (slot - 1) * ENTRY;
    for (let i = 0; i < name.length; i++) b[at + i] = name.charCodeAt(i);
    for (let i = 0; i < e.text.length; i++) b[at + NAME + i] = e.text.charCodeAt(i);
    const u8 = (v, lo, hi) => Math.max(lo, Math.min(hi, Math.round(Number(v) || 0)));
    b[at + 26] = u8(e.rot, 0, MAX_STEPS - 1);
    b[at + 27] = u8(e.ons, 0, MAX_STEPS);
    b[at + 28] = u8(e.shrt, 0, 16);
    b[at + 29] = u8(e.lng, 0, 16);
    b[at + 30] = u8(e.prot, -15, 15) & 0xff;
    b[at + 31] = u8(e.pons, 0, MAX_STEPS);
  }
  return b;
}

/** Can the FM-1 play this text? { ok, why, steps (its base), prog (Serpe's progressive tail, or null) } */
export function check(text) {
  const t = String(text ?? "").trim();
  if (!t) return { ok: false, why: "empty" };
  if (t.length > TEXT || !ascii(t)) return { ok: false, why: `${TEXT} plain characters at most` };
  if (/(^|[^a-z0-9])r\s*\(/i.test(t)) return { ok: false, why: "R() (random) is not on the FM-1" };
  if (/;|\bls\s*\(|\bpd\s*\(/i.test(t)) return { ok: false, why: ";N, LS() and PD() are not on the FM-1" };
  const prog = parseProgressive(t);
  if (prog && prog.kind === "lengthen") return { ok: false, why: "*N (lengthening, random) is not on the FM-1" };
  const r = parseUPI(prog ? prog.base : t);
  if (!r.ok) return { ok: false, why: r.error || "not understood" };
  if (!r.steps.length || r.steps.length > MAX_STEPS) return { ok: false, why: `1 to ${MAX_STEPS} steps` };
  return { ok: true, steps: r.steps, accents: r.accentPattern || [], prog };
}

/** The first `loops` loops as the FM-1 plays them: SHORT and LONG, ONSETS, ROTATE, then progressive (the text's, or
 *  ONS TO), with ROT BY on top; each loop as "X..>" (X an onset, > accented, . a rest), or null if it won't play. */
export function preview(e, loops = 4) {
  const c = check(e.text);
  if (!c.ok) return null;
  let base = shortLong(c.steps, e.shrt || 0, e.lng || 0);
  if (e.ons) base = barlowTransform(base, Math.min(e.ons, base.length));
  base = rotate(base, e.rot || 0);
  const desc = c.prog || (e.pons ? { kind: "transform", base: "", type: defaultTransformer(e.text), target: e.pons } : null);
  const out = [];
  let onset = 0;
  for (let k = 0; k < loops; k++) {
    let s = desc ? progressiveAt(desc, k + 1, { parseBase: () => ({ steps: base.slice() }) }).steps : base;
    if (e.prot) s = rotate(s, e.prot * k);
    out.push(s.map((on) => (!on ? "." : c.accents.length && c.accents[onset++ % c.accents.length] ? ">" : "X")).join(""));
    if (!desc && !e.prot) break;
  }
  return out;
}

/** Examples for the "Add" menu: the notation's range, as the FM-1 reads it. */
export const EXAMPLES = [
  ["Tresillo", "E(3,8)"], ["Cinquillo", "E(5,8)"], ["Son clave", "[0,3,6,10,12]:16"], ["Rumba clave", "[0,3,7,10,12]:16"],
  ["Bossa", "[0,3,6,10,13]:16"], ["Gahu", "[0,3,6,10,14]:16"], ["Bembe", "E(7,12)"], ["Aksak 2+2+3", "A(2,2,3)"],
  ["Morse, aksak", "D:2,3 ..-"], ["Four hex digits", "0xDADA"], ["3 against 4", "P(3,0)+P(4,0)"],
  ["Accents moving", "{100}E(8,16)"], ["A turn a loop", "E(3,8)%1"], ["Growing", "E(1,8)>8"], ["Thinning", "E(7,8)>3"],
  ["Wolrab", "E(1,8)W>5"], ["Morse word", "M:sos"],
];
