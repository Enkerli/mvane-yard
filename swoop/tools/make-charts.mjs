#!/usr/bin/env node
// SPDX-License-Identifier: CC0-1.0
// Writes swoop/charts.h: Swoop's charts for the FM-1, worked out by Swoop's own model (the MTILT Suite's
// packages/swoop, on the suite's chord dictionary), so the firmware carries no music theory of its own and its lanes
// are exactly the page's. Each pad: its symbol, root and bass, the set of each lane (the suite's mask, C = 1, pc i =
// bit i), the notes the pad sounds (bass and guide tones) and the twelve pitch classes spelled and named as degrees
// over the chord, in the screen's letters. And swoop/swoop_layout.h: the suite's layout rules in C (which lanes ALGO
// steps through, in what order), copied from packages/swoop/cpp.
//
// It reads the suite's checkout (default ../mtilt-suite beside this repository; or MTILT_SUITE=/path):
//   node swoop/tools/make-charts.mjs            # write it
//   node swoop/tools/make-charts.mjs --check    # exit 1 if it is out of date
import { readFileSync, writeFileSync, existsSync } from "node:fs";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";

const here = import.meta.dirname;
const suite = resolve(process.env.MTILT_SUITE || join(here, "../../../mtilt-suite"));
const S = await import(pathToFileURL(join(suite, "packages/swoop/src/index.js")).href);

export const CHARTS = {
  ...S.STARTERS,
  "Blues in F": "F7 | Bb7 | F7 | C7 | Bb7 | F7 | C7 | F7",
  "Rhythm bridge": "D7 | G7 | C7 | F7",
  Modal: "Dm9 | Em7 | Fmaj7#11 | G13",
};
const MAX_PADS = 11;                     // the FM-1's black keys
const LANES = ["guides", "chord", "penta", "tensions", "next"];
const ascii = (s) => String(s).replaceAll("♭", "b").replaceAll("♯", "#").replaceAll("𝄫", "bb").replaceAll("𝄪", "x")
  .replaceAll("∆", "maj").replaceAll("°", "dim").replaceAll("ø", "m7b5");
const up = ascii;                    // the screen's B and XS fonts have lower case
const q = (a) => a.map((x) => `"${x}"`).join(", ");

export function chartsSource() {
  const out = [
    "/* SPDX-License-Identifier: CC0-1.0 */",
    "/* Made by swoop/tools/make-charts.mjs from the MTILT Suite's packages/swoop (its chord dictionary). Do not edit by hand. */",
    "#pragma once",
    "#include <stdint.h>",
    `#define SW_MAX_PADS ${MAX_PADS}`,
    `#define SW_LANES ${LANES.length}`,
    "enum { SW_GUIDES, SW_CHORD, SW_PENTA, SW_TENSIONS, SW_NEXT };",
    "typedef struct {",
    "    const char *symbol;",
    "    uint8_t root, bass;",
    "    uint16_t mask[SW_LANES];             /* each lane's set: pc i = bit i (C = 1); the next lane is the next pad's */",
    "    uint8_t pad[3], npad;                /* what the pad sounds: its bass and its guide tones (MIDI notes) */",
    "    const char *name[12], *degree[12];   /* each pitch class spelled over the chord, and its degree */",
    "} sw_pad_t;",
    "typedef struct { const char *name; uint8_t count; sw_pad_t pads[SW_MAX_PADS]; } sw_chart_t;",
    "static const sw_chart_t SW_CHARTS[] = {",
  ];
  for (const [name, text] of Object.entries(CHARTS)) {
    const chords = S.parseChart(text);
    if (chords.length > MAX_PADS) throw new Error(`${name}: more than ${MAX_PADS} pads`);
    const pads = chords.map((c, i) => {
      const masks = LANES.map((lane) => (lane === "chord" ? c.masks.chord : S.laneMask(chords, i, lane)));
      const pad = [36 + c.bass, ...S.bits(c.masks.guides).map((x) => x + 48 + (x < 4 ? 12 : 0))].slice(0, 3);
      const pcs = [...Array(12).keys()];
      return `        {"${ascii(c.symbol)}", ${c.root}, ${c.bass}, {${masks.join(", ")}}, {${pad.join(", ")}}, ${pad.length},\n` +
        `         {${q(pcs.map((p) => up(S.spell(c, p))))}},\n` +
        `         {${q(pcs.map((p) => ascii(S.degreeOf(c, p))))}}}`;
    });
    out.push(`    {"${up(name)}", ${chords.length}, {\n${pads.join(",\n")}}},`);
  }
  out.push("};");
  out.push("#define SW_NCHARTS (sizeof SW_CHARTS / sizeof SW_CHARTS[0])");
  return out.join("\n") + "\n";
}

/** The board's layout (which lanes ALGO steps through, in what order): the suite's own rules in C, copied as they are. */
export function layoutSource() {
  const src = readFileSync(join(suite, "packages/swoop/cpp/swoop_layout.h"), "utf8");
  return "/* Copied by swoop/tools/make-charts.mjs from the MTILT Suite's packages/swoop/cpp/swoop_layout.h. Do not edit by hand. */\n" + src;
}

if (process.argv[1] && import.meta.filename === process.argv[1]) {
  for (const [name, src] of [["charts.h", chartsSource()], ["swoop_layout.h", layoutSource()]]) {
    const file = join(here, "..", name);
    if (process.argv.includes("--check")) {
      if (!existsSync(file) || readFileSync(file, "utf8") !== src) { console.error(`${file} is out of date: run node swoop/tools/make-charts.mjs`); process.exit(1); }
    } else { writeFileSync(file, src); console.log("wrote", file, (src.length / 1024).toFixed(0) + " KB"); }
  }
}
