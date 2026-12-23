// SPDX-License-Identifier: GPL-3.0-only
// Your own sounds, YARD's and Clipper's, and your scales: the FM-1's bank (yard.ysb, app.c yard_bank_t) to lists and
// back; the format of tools/ysb.py (version 3; version 2, 0.11's, had no scales; version 1, 0.10's, YARD's only). Clipper's names (web/clp_names.json, make
// clp-names) turn a change's label into its parameter and back.
export const FAV = 4;                             // (0.17) a sound's flag: a favourite (first in PRESETS, in FAVOURITES)
export const MAGIC = 0x4259564d, CMAGIC = 0x4243564d, SMAGIC = 0x4253564d, N = 32, CN = 32, SN = 16, OV = 14, HYBRID = 12;
export const SIZE1 = 8 + 32 * N, SIZE2 = SIZE1 + 8 + 64 * CN, SIZE = SIZE2 + 8 + 16 * SN, SIZE4 = SIZE + 16;
// (0.17) version 4: the house effects after the scales ("MVHB", on, the reverb's model, DRIVE CHORUS DELAY REVERB SPACE
// 0..127 or 255 as each sound has it), written only when on or set (an older firmware keeps version 3); as ysb.py's
export const HMAGIC = 0x4248564d, HOUSE = ["drive", "chorus", "delay", "reverb", "space"];
// (0.17.1) version 5: the user's levels of factory sounds after the house ("MVLB", 112 of engine (255: YARD's), preset,
// level: int8 half dB, 0 an empty entry), written only when there are some; as ysb.py's
export const LMAGIC = 0x424c564d, LN = 112, SIZE5 = SIZE4 + 8 + 3 * LN;
export const YARD_NAMES = ["SAW", "PAD", "ENSEMBLE", "KEYS", "PLUCK", "BRASS", "LEAD", "BASS", "WIND", "HOLLOW", "FLUTE",
  "REED", "CLAV", "OBOE", "VIOLIN", "STACK", "HORN", "DARK REED", "BRIGHT REED", "BREATHY", "REED CHOIR", "CLEARWATER",
  "VELVET", "ICE LANTERN", "POCKET WIRE", "AIR CHOIR", "ORBIT GLASS"];   // (YARD's factory sounds, app/synth.c's order)
// <yard-factory>
export const YARD_FACTORY = [   // (make yard-factory: app/synth.c's SYNTH_SOUNDS; values in PARAMS' order)
  { name: "SAW", mono: false, p: [56, 60, 30, 24, 64, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0] },
  { name: "PAD", mono: false, p: [48, 96, 30, 86, 64, 20, 72, 0, 0, 0, 0, 0, 0, 0, 0, 56, 0, 0, 0] },
  { name: "ENSEMBLE", mono: false, p: [62, 82, 30, 62, 64, 8, 110, 0, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0] },
  { name: "KEYS", mono: false, p: [70, 52, 30, 4, 74, 16, 22, 0, 72, 0, 0, 0, 0, 0, 0, 56, 0, 0, 0] },
  { name: "PLUCK", mono: false, p: [44, 42, 30, 0, 44, 46, 0, 0, 112, 0, 0, 0, 0, 0, 0, 66, 0, 0, 0] },
  { name: "BRASS", mono: false, p: [40, 42, 30, 30, 60, 22, 52, 24, 38, 0, 0, 0, 0, 0, 0, 57, 0, 0, 0] },
  { name: "LEAD", mono: true, p: [76, 30, 30, 6, 64, 52, 40, 0, 20, 0, 0, 0, 0, 0, 0, 66, 0, 0, 0] },
  { name: "BASS", mono: true, p: [34, 26, 30, 0, 40, 40, 0, 92, 60, 0, 0, 0, 0, 0, 0, 72, 0, 0, 0] },
  { name: "WIND", mono: true, p: [52, 32, 30, 22, 64, 16, 26, 0, 0, 127, 0, 40, 0, 0, 0, 60, 0, 0, 0] },
  { name: "HOLLOW", mono: false, p: [60, 80, 30, 40, 64, 10, 30, 0, 0, 64, 40, 0, 0, 0, 0, 47, 0, 0, 0] },
  { name: "FLUTE", mono: true, p: [64, 30, 30, 30, 64, 5, 0, 0, 0, 127, 0, 55, 0, 0, 0, 63, 0, 0, 0] },
  { name: "REED", mono: true, p: [58, 28, 30, 12, 64, 35, 10, 0, 0, 64, 110, 20, 64, 0, 0, 51, 0, 0, 0] },
  { name: "CLAV", mono: false, p: [80, 20, 30, 0, 30, 40, 0, 0, 100, 64, 100, 0, 127, 0, 0, 72, 0, 0, 0] },
  { name: "OBOE", mono: true, p: [70, 28, 30, 14, 64, 10, 0, 0, 0, 0, 0, 12, 0, 17, 50, 69, 24, 16, 80] },
  { name: "VIOLIN", mono: true, p: [72, 40, 30, 40, 64, 8, 18, 0, 0, 0, 0, 0, 0, 110, 36, 63, 40, 8, 96] },
  { name: "STACK", mono: false, p: [66, 84, 30, 56, 64, 6, 46, 0, 0, 0, 0, 0, 0, 0, 0, 56, 56, 40, 64] },
  { name: "HORN", mono: false, p: [73, 30, 30, 20, 57, 64, 0, 13, 73, 112, 51, 25, 60, 0, 0, 66, 120, 64, 38] },
  { name: "DARK REED", mono: false, p: [40, 30, 30, 24, 57, 80, 0, 8, 66, 112, 35, 35, 45, 0, 0, 66, 120, 30, 50] },
  { name: "BRIGHT REED", mono: false, p: [100, 26, 30, 14, 50, 60, 0, 25, 90, 112, 85, 18, 80, 0, 0, 64, 120, 100, 45] },
  { name: "BREATHY", mono: false, p: [60, 34, 30, 30, 80, 64, 20, 45, 70, 112, 40, 75, 55, 0, 0, 66, 120, 50, 30] },
  { name: "REED CHOIR", mono: false, p: [60, 60, 30, 50, 90, 70, 35, 10, 70, 112, 48, 30, 60, 0, 0, 66, 120, 64, 38] },
  { name: "CLEARWATER", mono: false, p: [77, 19, 0, 8, 41, 62, 23, 66, 21, 97, 41, 24, 10, 0, 0, 64, 127, 89, 64] },
  { name: "VELVET", mono: false, p: [29, 19, 0, 5, 33, 86, 10, 34, 9, 45, 20, 17, 62, 0, 0, 64, 127, 89, 64] },
  { name: "ICE LANTERN", mono: false, p: [107, 42, 0, 3, 53, 20, 66, 72, 65, 67, 66, 41, 10, 0, 0, 63, 127, 89, 64] },
  { name: "POCKET WIRE", mono: false, p: [64, 6, 0, 0, 12, 118, 5, 117, 6, 30, 8, 5, 10, 0, 0, 69, 127, 89, 64] },
  { name: "AIR CHOIR", mono: false, p: [50, 38, 0, 50, 50, 30, 32, 18, 47, 22, 76, 43, 10, 0, 0, 61, 127, 119, 119] },
  { name: "ORBIT GLASS", mono: false, p: [104, 31, 0, 15, 29, 50, 116, 86, 51, 37, 44, 30, 36, 0, 0, 64, 127, 89, 64] },
];
// </yard-factory>
export const PARAMS = ["tone", "release", "glide", "attack", "decay", "res", "detune", "sub", "pluck", "wave", "pw", "noise", "filter",
  "onset", "onset_level", "level", "table", "morph", "morph_by"];   // (0.19: Vane's wavetables, TABLE 0 WAVE's shape)   // (0.16: LEVEL, half dB from 64; 0, from before it: 0 dB)   // (0.15: ONSET, its type as the panel steps it: OFF, TONGUE ... TICK, each a band of 0..127)
export const ONSETS = ["OFF", "TONGUE", "CLICK", "CHIFF", "KNOCK", "PICK", "BUZZ", "PING", "SQUEAK", "SCRATCH", "TICK"];
export const DEFAULT = { tone: 56, release: 60, glide: 30, attack: 24, decay: 64, res: 0, detune: 0, sub: 0, pluck: 0,
  wave: 0, pw: 0, noise: 0, filter: 0, onset: 0, onset_level: 0, level: 0, table: 0, morph: 0,
  morph_by: 0 };   // (0.11, 0.15: 0 leaves a sound as it was)
const MACROS = ["BRITE", "TIMBR", "MOTN", "SPACE"];

export const LEVEL_ID = 200;                     // (0.17.1) a Clipper sound's own LEVEL: half dB, -36..+23 (app clp.h)
export function label(names, id, engine) {      // a parameter's label (an EDIT value: its engine's)
  if (id === LEVEL_ID) return "LEVEL";
  if (id >= names.edit0) return (names.edit[String(engine)] || [])[id - names.edit0] || "";
  return names.labels[id] || "";
}
export const soundName = (names, e, p) => (names.sounds.find((s) => s.engine === e && s.preset === p) || {}).name || "?";
export function paramOf(names, text, engine) {  // a label (or #id) -> the parameter (HYBRID's macros: its M1..M4)
  const t = String(text).trim().toUpperCase();
  if (/^#?\d+$/.test(t)) return Number(t.replace("#", ""));
  if (t === "LEVEL") return LEVEL_ID;
  if (MACROS.includes(t) && engine === HYBRID) return names.edit0 + 4 + MACROS.indexOf(t);
  const ids = [];
  for (let i = 0; i < names.params; i++) if (label(names, i, engine) === t) ids.push(i);
  if (ids.length !== 1) throw new Error(`${text}: ${ids.length ? "more than one parameter" : "no parameter"} by that name (use #id)`);
  return ids[0];
}

function slots(items, n, what) {
  const out = new Array(n).fill(null), later = [];
  for (const s of items || []) {
    if (s.slot === undefined || s.slot === null) { later.push(s); continue; }
    if (!Number.isInteger(s.slot) || s.slot < 1 || s.slot > n) throw new Error(`${s.name || "?"}: slot ${s.slot}, not 1..${n}`);
    if (out[s.slot - 1]) throw new Error(`${what}: slot ${s.slot} twice`);
    out[s.slot - 1] = s;
  }
  for (const s of later) {
    const k = out.indexOf(null);
    if (k < 0) throw new Error(`more than ${n} ${what}`);
    out[k] = s;
  }
  return out;
}
function putName(raw, o, s, fallback) {
  const name = String(s.name ?? fallback).toUpperCase();
  if (![...name].every((c) => c >= " " && c <= "~")) throw new Error(`${name}: the screen shows ASCII letters, digits and signs only`);
  for (let k = 0; k < Math.min(12, name.length); k++) raw[o + k] = name.charCodeAt(k);
  return name;
}
const getName = (raw, o) => { let s = ""; for (let k = 0; k < 12 && raw[o + k]; k++) s += raw[o + k] >= 32 && raw[o + k] <= 126 ? String.fromCharCode(raw[o + k]) : "?"; return s; };

export function toJson(raw, names) {            // yard.ysb's bytes -> {format, version, sounds, clipper}
  const out = { format: "mvane-yard-sounds", version: 3, sounds: [], clipper: [], scales: [] };
  if (!raw || ![SIZE1, SIZE2, SIZE, SIZE4, SIZE5].includes(raw.length)) return out;
  const v = new DataView(raw.buffer, raw.byteOffset, raw.byteLength);
  if (v.getUint32(0, true) !== MAGIC || ![1, 2, 3, 4, 5].includes(raw[4])) return out;
  if (raw.length === SIZE5 && raw[4] === 5 && v.getUint32(SIZE4, true) === LMAGIC) {
    out.version = 5, out.levels = [];
    for (let i = 0; i < LN; i++) {
      const o = SIZE4 + 8 + 3 * i, e = raw[o], p = raw[o + 1], lv = v.getInt8(o + 2);
      if (!lv) continue;
      if (e === 255) out.levels.push({ yard: YARD_NAMES[p] ?? `#${p}`, level: lv });
      else out.levels.push({ sound: names ? soundName(names, e, p) : "?", engine: e, preset: p, level: lv });
    }
  }
  if ([SIZE4, SIZE5].includes(raw.length) && [4, 5].includes(raw[4]) && v.getUint32(SIZE, true) === HMAGIC) {
    const rt = v.getInt8(SIZE + 5), r = names ? rt - names.reverb.min : -1;
    out.version = Math.max(4, out.version);
    out.house = { on: !!raw[SIZE + 4], room: names && r >= 0 && r < names.reverb.names.length ? names.reverb.names[r] : null };
    HOUSE.forEach((k, j) => { out.house[k] = raw[SIZE + 6 + j] <= 127 ? raw[SIZE + 6 + j] : null; });
  }
  for (let i = 0; i < N; i++) {
    const o = 8 + 32 * i;
    if (!(raw[o + 12] & 1)) continue;
    const s = { slot: i + 1, name: getName(raw, o), mono: !!(raw[o + 12] & 2), favourite: !!(raw[o + 12] & FAV) };
    PARAMS.forEach((k, j) => { s[k] = Math.min(127, raw[o + 13 + j]); });
    out.sounds.push(s);
  }
  if (raw.length === SIZE1 || raw[4] === 1 || v.getUint32(SIZE1, true) !== CMAGIC) return out;
  if ([SIZE, SIZE4, SIZE5].includes(raw.length) && [3, 4, 5].includes(raw[4]) && v.getUint32(SIZE2, true) === SMAGIC)
    for (let i = 0; i < SN; i++) {
      const o = SIZE2 + 8 + 16 * i, p = v.getUint16(o + 12, true);
      if (p & 0x8000) out.scales.push({ slot: i + 1, name: getName(raw, o), pcs: p & 0xfff });
    }
  for (let i = 0; i < CN; i++) {
    const o = SIZE1 + 8 + 64 * i;
    if (!(raw[o + 12] & 1)) continue;
    const engine = raw[o + 13], preset = raw[o + 14], rtype = v.getInt8(o + 15), n = Math.min(OV, raw[o + 16]);
    const changes = [];
    for (let k = 0; k < n; k++) {
      const id = raw[o + 20 + 3 * k], value = v.getInt16(o + 21 + 3 * k, true);
      changes.push({ id, name: names ? label(names, id, engine) : "", value });
    }
    const r = names ? rtype - names.reverb.min : -1;
    out.clipper.push({ slot: i + 1, name: getName(raw, o), engine, preset, sound: names ? soundName(names, engine, preset) : "?",
      reverb: names && r >= 0 && r < names.reverb.names.length ? names.reverb.names[r] : null,
      favourite: !!(raw[o + 12] & FAV), changes });
  }
  return out;
}

export function fromJson(d, names) {            // the lists -> yard.ysb's bytes (version 3); throws on a bad sound
  if (d.format !== undefined && d.format !== "mvane-yard-sounds") throw new Error(`not mvane yard's sounds (${d.format})`);
  const raw = new Uint8Array(SIZE), v = new DataView(raw.buffer);
  v.setUint32(0, MAGIC, true);
  raw[4] = 3, raw[5] = N;
  slots(d.sounds, N, "YARD sounds").forEach((s, i) => {
    if (!s) return;
    const o = 8 + 32 * i, name = putName(raw, o, s, `USER ${i + 1}`);
    raw[o + 12] = 1 | (s.mono ? 2 : 0) | (s.favourite ? FAV : 0);
    PARAMS.forEach((k, j) => {
      const x = s[k] ?? DEFAULT[k];
      if (!Number.isInteger(x) || x < 0 || x > 127) throw new Error(`${name}: ${k} ${x}, not 0..127`);
      raw[o + 13 + j] = x;
    });
  });
  v.setUint32(SIZE1, CMAGIC, true);
  raw[SIZE1 + 4] = CN;
  slots(d.clipper, CN, "Clipper sounds").forEach((s, i) => {
    if (!s) return;
    if (!names) throw new Error("Clipper's names are needed (clp_names.json)");
    const o = SIZE1 + 8 + 64 * i, name = putName(raw, o, s, `CLIPPER ${i + 1}`);
    let engine = s.engine, preset = s.preset;
    if (engine === undefined || preset === undefined) {
      const m = names.sounds.find((x) => x.name === String(s.sound || "").toUpperCase());
      if (!m) throw new Error(`${name}: no Clipper sound named ${s.sound}`);
      engine = m.engine, preset = m.preset;
    } else if (!names.sounds.some((x) => x.engine === engine && x.preset === preset)) throw new Error(`${name}: no Clipper sound at ${engine}/${preset}`);
    let rtype = -1;
    if (s.reverb !== null && s.reverb !== undefined && s.reverb !== "") {
      const r = names.reverb.names.indexOf(String(s.reverb).toUpperCase());
      if (r < 0) throw new Error(`${name}: reverb ${s.reverb}, not one of ${names.reverb.names.join(", ")}`);
      rtype = names.reverb.min + r;
    }
    const ch = s.changes || [];
    if (ch.length > OV) throw new Error(`${name}: ${ch.length} changes, ${OV} at most`);
    raw[o + 12] = 1 | (s.favourite ? FAV : 0), raw[o + 13] = engine, raw[o + 14] = preset;
    v.setInt8(o + 15, rtype);
    raw[o + 16] = ch.length;
    ch.forEach((c, k) => {
      const id = c.id ?? paramOf(names, c.name, engine);
      if (!Number.isInteger(id) || id < 0 || (id >= names.params && id !== LEVEL_ID)) throw new Error(`${name}: parameter ${id}`);
      if (id === LEVEL_ID && !(Number.isInteger(c.value) && c.value >= -36 && c.value <= 23)) throw new Error(`${name}: LEVEL ${c.value}, not -36..23 (half dB)`);
      if (!Number.isInteger(c.value) || c.value < -32768 || c.value > 32767) throw new Error(`${name}: ${label(names, id, engine) || id}: value ${c.value}`);
      raw[o + 20 + 3 * k] = id;
      v.setInt16(o + 21 + 3 * k, c.value, true);
    });
  });
  v.setUint32(SIZE2, SMAGIC, true);
  raw[SIZE2 + 4] = SN;
  slots(d.scales, SN, "scales").forEach((s, i) => {
    if (!s) return;
    const o = SIZE2 + 8 + 16 * i;
    if (!Number.isInteger(s.pcs) || s.pcs < 0 || s.pcs > 4095) throw new Error(`scale ${s.name || ""}: ${s.pcs}, not 0..4095`);
    putName(raw, o, s, "");
    v.setUint16(o + 12, 0x8000 | s.pcs, true);
  });
  const h = d.house || {}, lv = d.levels || [];
  if (!lv.length && !(h.on || h.room || HOUSE.some((k) => h[k] !== null && h[k] !== undefined))) return raw;
  const out = new Uint8Array(lv.length ? SIZE5 : SIZE4), w = new DataView(out.buffer);   // (0.17) version 4, the house effects
  out.set(raw);
  out[4] = 4;
  let rt = -1;
  if (h.room) {
    const r = names ? names.reverb.names.indexOf(String(h.room).toUpperCase()) : -1;
    if (r < 0) throw new Error(`house: room ${h.room}${names ? `, not one of ${names.reverb.names.join(", ")}` : ""}`);
    rt = names.reverb.min + r;
  }
  w.setUint32(SIZE, HMAGIC, true);
  out[SIZE + 4] = h.on ? 1 : 0;
  w.setInt8(SIZE + 5, rt);
  HOUSE.forEach((k, j) => {
    const x = h[k];
    if (x !== null && x !== undefined && (!Number.isInteger(x) || x < 0 || x > 127)) throw new Error(`house: ${k} ${x}, not 0..127`);
    out[SIZE + 6 + j] = x === null || x === undefined ? 255 : x;
  });
  if (lv.length) {                                 // (0.17.1) version 5: the levels of factory sounds
    if (lv.length > LN) throw new Error(`levels: ${lv.length}, ${LN} at most`);
    out[4] = 5;
    w.setUint32(SIZE4, LMAGIC, true);
    out[SIZE4 + 4] = LN;
    const seen = new Set();
    lv.forEach((x, i) => {
      if (!Number.isInteger(x.level) || x.level < -36 || x.level > 23 || x.level === 0) throw new Error(`levels: ${JSON.stringify(x)}: level, -36..23 half dB, not 0`);
      let e, p;
      if (x.yard !== undefined) {
        p = YARD_NAMES.indexOf(String(x.yard).toUpperCase()), e = 255;
        if (p < 0) throw new Error(`levels: no YARD sound named ${x.yard}`);
      } else if (x.engine !== undefined && x.preset !== undefined) {
        e = x.engine, p = x.preset;
        if (!names || !names.sounds.some((y) => y.engine === e && y.preset === p)) throw new Error(`levels: no Clipper sound at ${e}/${p}`);
      } else {
        const m = names && names.sounds.find((y) => y.name === String(x.sound || "").toUpperCase());
        if (!m) throw new Error(`levels: no Clipper sound named ${x.sound}`);
        e = m.engine, p = m.preset;
      }
      if (seen.has(`${e}/${p}`)) throw new Error(`levels: ${JSON.stringify(x)} twice`);
      seen.add(`${e}/${p}`);
      const o = SIZE4 + 8 + 3 * i;
      out[o] = e, out[o + 1] = p;
      w.setInt8(o + 2, x.level);
    });
  }
  return out;
}

// (0.17: "applying some similar FX across the board") the same changes on many Clipper sounds: values
// {label or #id: value} (CHO, REV, DLY, DST, SPACE, or any of a sound's parameters), each replacing that parameter's
// change or added; reverb a model's name, or null (as each has it); favourites: only those. A sound that would pass
// OV changes keeps its own. -> {done, skipped: [{name, why}]}; as tools/ysb.py fx
export const FX_IDS = { DRIVE: 33, DST: 33, CHORUS: 34, CHO: 34, DELAY: 35, DLY: 35, REVERB: 36, REV: 36 };   // (the sends,
// whatever the engine: an engine's own values may share a label, DST)
export function fx(clipper, names, values, { reverb = null, favourites = false } = {}) {
  if (reverb !== null && !names.reverb.names.includes(String(reverb).toUpperCase()))
    throw new Error(`reverb ${reverb}, not one of ${names.reverb.names.join(", ")}`);
  let done = 0;
  const skipped = [];
  for (const s of clipper) {
    if (favourites && !s.favourite) continue;
    try {
      const ch = (s.changes || []).map((c) => ({ ...c, id: c.id ?? paramOf(names, c.name, s.engine) }));
      for (const [k, v] of Object.entries(values)) {
        const id = FX_IDS[String(k).toUpperCase()] ?? paramOf(names, k, s.engine), hit = ch.find((c) => c.id === id);
        if (id === LEVEL_ID && v === 0) { if (hit) ch.splice(ch.indexOf(hit), 1); continue; }   // (0 dB: as measured)
        if (hit) hit.value = v;
        else ch.push({ id, name: label(names, id, s.engine), value: v });
      }
      if (ch.length > OV) { skipped.push({ name: s.name, why: `${ch.length} changes, ${OV} at most` }); continue; }
      s.changes = ch;
      if (reverb !== null) s.reverb = String(reverb).toUpperCase();
      done++;
    } catch (e) { skipped.push({ name: s.name, why: e.message }); }
  }
  return { done, skipped };
}
