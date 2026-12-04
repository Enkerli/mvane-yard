// SPDX-License-Identifier: GPL-3.0-only
// web/rhythms.js against the firmware: the settings record's layout (app/settings.h), and every check and preview
// against core/upi.c as app.c shapes and progresses a rhythm (tools/upi_cli.c). node web/rhythms_test.mjs
import { execFileSync } from "node:child_process";
import { mkdtempSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { readRhythms, writeRhythms, check, preview, EXAMPLES, MAGIC, MAGIC_536, SIZE, USER_AT, ENTRY, NAME } from "./rhythms.js";

const root = new URL("..", import.meta.url).pathname;
const cli = join(mkdtempSync(join(tmpdir(), "upi-")), "upi_cli");
execFileSync("cc", ["-O2", "-std=c99", `-I${root}app`, `-I${root}base/include`, `${root}core/upi.c`, `${root}tools/upi_cli.c`, "-o", cli]);
const L = JSON.parse(execFileSync(cli, ["layout"]).toString());
const want = { size: SIZE, magic: MAGIC, user: USER_AT, entry: ENTRY, name: NAME, text: NAME, rot: 26, prot: 30, pons: 31 };
for (const [k, v] of Object.entries(want)) if (L[k] !== v) throw new Error(`layout ${k}: settings.h ${L[k]}, rhythms.js ${v}`);

// the record: written, read back; the rest of the settings untouched; an older record refused
const rec = new Uint8Array(SIZE);   // (and a 512-byte MVA< below)
new DataView(rec.buffer).setUint32(0, MAGIC, true);
rec[5] = 7, rec[USER_AT - 1] = 0xAD;
const list = [{ name: "son", text: "[0,3,6,10,12]:16", rot: 2, ons: 0, shrt: 0, lng: 0, prot: 0, pons: 0 },
              { slot: 9, name: "", text: "E(1,8)>8", rot: 0, ons: 0, shrt: 0, lng: 0, prot: -3, pons: 0 },
              { name: "aksak", text: "A(2,2,3)", shrt: 4, lng: 3 }];
const out = writeRhythms(rec, list);
const back = readRhythms(out);
if (!back.ok || back.list.length !== 3 || back.list[0].name !== "SON" || back.list[0].slot !== 1 || back.list[0].rot !== 2
    || back.list[2].slot !== 9 || back.list[2].prot !== -3 || back.list[1].slot !== 2 || back.list[1].shrt !== 4
    || out[5] !== 7 || out[USER_AT - 1] !== 0xAD) throw new Error(`round trip: ${JSON.stringify(back)}`);
if (readRhythms(new Uint8Array(56)).ok) throw new Error("an older record should be refused");
{ // 0.19 and 0.20's record (MVA>, 536 bytes, before the arranger's taste): read and written as it is
  const r19 = out.slice(0, 536);
  new DataView(r19.buffer).setUint32(0, MAGIC_536, true);
  if (!readRhythms(r19).ok || writeRhythms(r19, list).length !== 536) throw new Error("the 536-byte MVA> record should be read");
}
let threw = false;
try { writeRhythms(rec, [{ text: "R(3,8)" }]); } catch (e) { threw = true; }
if (!threw) throw new Error("R() should be refused");

// every check and preview as the firmware has it
const cases = [];
for (const [, t] of EXAMPLES) cases.push({ text: t });
for (const t of ["E(3,8)", "A(2,2,3)", "{100}E(8,16)", "E(5,13)", "0xDADA", "E(3,8)%2", "E(7,8)>3"])
  for (const [rot, ons, shrt, lng, prot, pons] of [[0, 0, 0, 0, 0, 0], [1, 0, 0, 0, 0, 0], [0, 5, 0, 0, 0, 0], [0, 0, 3, 4, 0, 0],
       [0, 0, 4, 3, 1, 0], [2, 0, 0, 0, 0, 6], [0, 2, 0, 0, -1, 0], [0, 0, 2, 0, 0, 1]])
    cases.push({ text: t, rot, ons, shrt, lng, prot, pons });
for (const t of ["R(3,8)", "B(5,16)", "W(3,8)", "B(1,17)", "E(3,8);12", "E(3,8)*2", "E(3,65)", "LS(2)"]) cases.push({ text: t });
// the page's own limits (what the record holds): an empty text, more than 16 characters
if (check("").ok || check("0123456789ABCDEFG").ok) throw new Error("the page should refuse empty or long texts");
const lines = cases.map((c) => [c.text, c.rot || 0, c.ons || 0, c.shrt || 0, c.lng || 0, c.prot || 0, c.pons || 0].join("|"));
const res = execFileSync(cli, { input: lines.join("\n") + "\n" }).toString().trim().split("\n");
let n = 0;
cases.forEach((c, i) => {
  const fw = res[i].split(" "), js = check(c.text);
  if ((fw[0] === "ok") !== js.ok) throw new Error(`${c.text}: the FM-1 says ${fw[0]}, the page ${js.ok ? "ok" : js.why}`);
  if (!js.ok) return;
  if (fw[1] !== js.steps.join("")) throw new Error(`${c.text}: steps ${fw[1]} vs ${js.steps.join("")}`);
  const pv = preview(c, 4).map((s) => s.replace(/[X>]/g, "1").replace(/\./g, "0"));
  const fwl = fw.slice(2);
  const moves = !!(js.prog || c.pons || c.prot);
  for (let k = 0; k < (moves ? 4 : 1); k++)
    if (pv[k] !== fwl[k]) throw new Error(`${JSON.stringify(c)}: loop ${k + 1} ${fwl[k]} on the FM-1, ${pv[k]} on the page`);
  n++;
});
console.log(`rhythms.js: all checks passed (the layout, the record, ${cases.length} rhythms as the FM-1 reads them, ${n} previewed)`);
