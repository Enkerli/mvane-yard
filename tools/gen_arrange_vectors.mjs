// SPDX-License-Identifier: GPL-3.0-only
// Arranger test vectors for core/arrange.c, made by the suite's own engine (music-suite packages/arrange), which is
// the reference:
//   (cd ../music-suite && npm run build-packages)      # the engine is read from its dist/
//   node tools/gen_arrange_vectors.mjs [path/to/music-suite]   (default ../mtilt-suite or ../music-suite, or $MTILT_SUITE)
// writes core/arrange_vectors.h. Each case is a phrase (chords and a melody) for a section, with:
//   - every note's candidates (their notes, technique and cost under the default weights), in the suite's order;
//   - the chosen path, its cost and feature totals, and each note's runner-up and what decided against it;
//   - for some cases, three versions (seeded) and the weights after learning from a pick among them.
// Phrases: the spec's three test phrases (docs/ARRANGE.md §13), the barbershop and chorale test lines, and melodies
// from the suite's melody generator over a few progressions, so the cases are lines the arranger will really see.
import { writeFileSync, existsSync } from "node:fs";
import { resolve, dirname } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
const here = dirname(fileURLToPath(import.meta.url));
const suite = resolve(process.argv[2] || process.env.MTILT_SUITE || process.env.MUSIC_SUITE
  || [resolve(here, "../../mtilt-suite"), resolve(here, "../../music-suite")].find((p) => existsSync(p)) || resolve(here, "../../music-suite"));
const imp = (p) => import(pathToFileURL(resolve(suite, p)).href);
const A = await imp("packages/arrange/dist/index.js");
const { generateMelody } = await imp("packages/melody/dist/index.js");

// ── the C side's feature order (core/arrange.h): named features, then tech:<t>@<bucket> ──
const NAMED = ["range", "crowd", "rests", "flat9", "motion", "leap", "switch", "divisi", "parallel", "ring", "double5",
  "bariAbove", "gap", "clash", "omit5", "double3", "topSecond", "par58", "hidden58", "overlap", "leadingTone",
  "seventhRes", "innerLeap", "awkward", "bassMotion", "outerSimilar", "moveOnPassing"];
const FEATS = [...NAMED, ...A.TECHNIQUES.flatMap((t) => ["short", "mid", "long"].map((b) => `tech:${t}@${b}`))];
const fi = (k) => { const i = FEATS.indexOf(k); if (i < 0) throw new Error(`unknown feature ${k}`); return i; };
const dw = A.defaultWeights();
if (Object.keys(dw).join() !== FEATS.join()) throw new Error("the suite's defaultWeights() order changed: update arrange.h");
const ti = (t) => A.TECHNIQUES.indexOf(t);

// ── phrases ──
const NAMES = { C: 0, Db: 1, D: 2, Eb: 3, E: 4, F: 5, Gb: 6, G: 7, Ab: 8, A: 9, Bb: 10, B: 11 };
const m = (s) => { const r = /^([A-G]b?)(-?\d)$/.exec(s); return NAMES[r[1]] + 12 * (Number(r[2]) + 1); };
const line = (notes, tpb = 480) => { let t = 0; return notes.map(([p, beats]) => { const n = { pitch: m(p), startTick: t, durationTicks: beats * tpb, velocity: 96 }; t += beats * tpb; return n; }); };
const SECTIONS = { soli: [A.SAX_SOLI, "ARR_SAX_SOLI"], barbershop: [A.BARBERSHOP, "ARR_QUARTET"], satb: [A.SATB, "ARR_CHOIR"] };
const RANGE = { soli: [62, 79], barbershop: [50, 62], satb: [64, 76] };   // where generated melodies sit (concert)

const cases = [];
const add = (name, section, chords, mel, extra = {}) => cases.push({ name, section, chords, mel, ...extra });
add("spec A", "soli", "Cm7 | F7 | Bbmaj7", line([["Eb5", 1], ["D5", 1], ["C5", 1], ["Bb4", 1], ["A4", 1], ["C5", 1], ["Eb5", 1], ["E5", 1], ["F5", 4]]), { versions: 2 });
add("spec B", "soli", "Gm7 | C7 | Fmaj7", line([["D4", 1], ["C4", 1], ["Bb3", 1], ["A3", 1], ["G3", 2], ["Bb3", 2], ["A3", 4]]));
add("spec C", "soli", "Bb6 | Eb7", line([["Bb4", 0.5], ["C5", 0.5], ["D5", 0.5], ["Db5", 0.5], ["D5", 0.5], ["F5", 0.5], ["G5", 0.5], ["Gb5", 0.5], ["G5", 2], ["Eb5", 2]]), { versions: 7 });
add("spec A, no drops", "soli", "Cm7 | F7 | Bbmaj7", line([["Eb5", 1], ["D5", 1], ["C5", 1], ["Bb4", 1], ["A4", 1], ["C5", 1], ["Eb5", 1], ["E5", 1], ["F5", 4]]),
  { exclude: ["drop2", "drop24", "close"] });
add("spec C, perfect fourths, no anticipation", "soli", "Bb6 | Eb7", line([["Bb4", 0.5], ["C5", 0.5], ["D5", 0.5], ["Db5", 0.5], ["D5", 0.5], ["F5", 0.5], ["G5", 0.5], ["Gb5", 0.5], ["G5", 2], ["Eb5", 2]]),
  { quartalDiatonic: false, anticipation: false });
add("spec B, an octave down, unfitted", "soli", "Gm7 | C7 | Fmaj7", line([["D3", 1], ["C3", 1], ["Bb2", 1], ["A2", 1], ["G2", 2], ["Bb2", 2], ["A2", 4]]), { fitLead: false });
add("spec B, an octave down", "soli", "Gm7 | C7 | Fmaj7", line([["D3", 1], ["C3", 1], ["Bb2", 1], ["A2", 1], ["G2", 2], ["Bb2", 2], ["A2", 4]]));
// approach notes a scale step from the next chord, and long notes with room for a tension (the baritone on the root)
add("approaches, five notes", "soli", "Dm7 | G7 | Cmaj7 | A7 | Dm7 | G7 | C6", line([["F5", 1], ["E5", 1], ["D5", 1], ["C5", 1], ["B4", 2], ["A4", 2],
  ["E5", 4], ["G5", 2], ["Bb4", 1], ["Db5", 1], ["A4", 3], ["E5", 1], ["F5", 2], ["Ab4", 2], ["A4", 4]]));
// the avoid note of G7 a scale step over its resolution (approach-diatonic, the baritone on G under the moved voices)
add("diatonic approaches", "soli", "G7 | G7 | Am7 | Am7", line([["C5", 1], ["B4", 3], ["C6", 1], ["B5", 3], ["F5", 1], ["E5", 3], ["Bb4", 1], ["A4", 3]]));
add("circle", "barbershop", "C | A7 | D7 | G7 | C", line([["G3", 2], ["E3", 2], ["A3", 2], ["G3", 2], ["Gb3", 3], ["E3", 1],
  ["Gb3", 2], ["A3", 2], ["G3", 2], ["F3", 1], ["E3", 1], ["D3", 2], ["E3", 2]]), { versions: 3 });
add("chorale", "satb", "C F | C G | Am D7 | G G7 | C Am | Dm G7 | C", line([["E5", 2], ["F5", 2], ["E5", 2], ["D5", 2], ["C5", 2], ["D5", 1], ["C5", 1], ["B4", 4],
  ["C5", 2], ["C5", 2], ["A4", 2], ["B4", 2], ["C5", 4]]), { versions: 5 });
const PROGS = [
  ["ii-V-I", "Dm7 | G7 | Cmaj7 | Cmaj7"],
  ["minor", "Cm7 | Fm7 | Dm7b5 G7 | Cm6"],
  ["turnaround", "Fmaj7 D7 | Gm7 C7 | Am7 D7 | Gm7 C7"],
  ["blues", "Bb7 | Eb7 | Bb7 | F7"],
  ["modal", "Dm7 | Dm7 | Ebmaj7 | Dm7"],
  ["hymn", "G C | D G | Em Am | D7 G"],
];
let seed = 11;
for (const [label, prog] of PROGS)
  for (const section of ["soli", "barbershop", "satb"]) {
    const frames = A.framesFromLeadsheet(prog);
    const g = generateMelody(frames, { seed: seed++, range: RANGE[section] });
    add(`${label}, ${section}`, section, prog, g.notes.slice(0, 32).map((n) => ({ ...n, velocity: n.velocity ?? 96 })),
      seed % 3 === 0 ? { versions: seed } : {});
  }

// ── run the reference ──
const hex = (n) => "0x" + n.toString(16).toUpperCase();
const f32 = (x) => { if (!Number.isFinite(x)) throw new Error("non-finite"); const s = Math.fround(x).toPrecision(9); return (s.includes(".") || s.includes("e") ? s : s + ".0") + "f"; };
const notesC = (ns) => "{" + [0, 1, 2, 3, 4].map((i) => (ns[i] == null ? -1 : ns[i])).join(", ") + "}";
const out = [];
const rows = { frames: [], melody: [], cands: [], expect: [], feats: [], versions: [], learned: [] };
let stats = { notes: 0, cands: 0, maxCands: 0 };
for (const c of cases) {
  const [parts, sectionC] = SECTIONS[c.section];
  const frames = A.framesFromLeadsheet(c.chords);
  const ids = [];
  const frameRows = frames.map((f) => {
    let id = ids.indexOf(f.chord.symbol);
    if (id < 0) { id = ids.length; ids.push(f.chord.symbol); }
    const mask = [...new Set(f.chord.pcs.map((p) => ((p % 12) + 12) % 12))].reduce((a, pc) => a | (1 << pc), 0);
    return `{${f.start}, ${f.end}, {${((f.chord.rootPc % 12) + 12) % 12}, ${hex(mask)}, ${id}}}`;
  });
  const opts = {
    section: parts, ...(c.anticipation === false && { anticipation: false }), ...(c.fitLead === false && { fitLead: false }),
    candidates: { ...(c.exclude && { exclude: c.exclude }), ...(c.quartalDiatonic === false && { quartalDiatonic: false }) },
  };
  const r = A.arrange(c.mel, frames, opts);
  const li = A.leadIndex(parts);
  const style = A.sectionStyle(parts);
  const trans = style === "satb" ? A.satbTransition : A.transitionFeatures;
  const w = A.defaultWeights();
  const { through } = A.search(r.candidates, w, li, trans);
  const c0 = rows.cands.length, f0 = rows.frames.length, m0 = rows.melody.length, e0 = rows.expect.length;
  rows.frames.push(...frameRows);
  rows.melody.push(...c.mel.map((n) => `{${n.startTick}, ${n.durationTicks}, ${n.pitch}, ${n.velocity ?? 96}}`));
  const counts = [];
  r.candidates.forEach((cs, i) => {
    counts.push(cs.length);
    stats.cands += cs.length; stats.maxCands = Math.max(stats.maxCands, cs.length);
    for (const k of cs) rows.cands.push(`{${notesC(k.notes)}, ${ti(k.technique)}, ${f32(A.costUnder(w, k.features))}}`);
    const ci = r.path[i], chosen = cs[ci];
    // the runner-up and what decided against it, as arrange.ts finds them (the key, not its words)
    let ri = -1;
    through[i].forEach((v, k) => { if (k !== ci && (ri < 0 || v < through[i][ri])) ri = k; });
    let runner = "{-1, -1, -1, -1, -1}", rtech = A.TECHNIQUES.length, margin = 0, decided = -1, decidedD = 0;
    if (ri >= 0) {
      const local = (x) => {
        const f = { ...x.features };
        if (i > 0) A.addInto(f, trans(r.candidates[i - 1][r.path[i - 1]], x, li));
        if (i < r.candidates.length - 1) A.addInto(f, trans(x, r.candidates[i + 1][r.path[i + 1]], li));
        return f;
      };
      const fc = local(chosen), fr = local(cs[ri]);
      let best = "", bestD = 0;
      for (const k of new Set([...Object.keys(fc), ...Object.keys(fr)])) {
        const d = (w[k] ?? 0) * ((fr[k] ?? 0) - (fc[k] ?? 0));
        if (d > bestD) { bestD = d; best = k; }
      }
      runner = notesC(cs[ri].notes); rtech = ti(cs[ri].technique); margin = through[i][ri] - through[i][ci];
      decided = best ? fi(best) : -1; decidedD = bestD;
    }
    rows.expect.push(`{${notesC(chosen.notes)}, ${ti(chosen.technique)}, ${ci}, ${runner}, ${rtech}, ${f32(margin)}, ${decided}, ${f32(decidedD)}}`);
  });
  stats.notes += counts.length;
  const feats = Object.entries(r.features).filter(([, v]) => v !== 0).map(([k, v]) => `{${fi(k)}, ${f32(v)}}`);
  const ft0 = rows.feats.length;
  rows.feats.push(...feats);
  // versions, and learning from a pick among them
  let v0 = rows.versions.length, nv = 0, learned = -1;
  if (c.versions) {
    const vs = A.arrangeVersions(c.mel, frames, { ...opts, count: 3, seed: c.versions });
    nv = vs.length;
    for (const v of vs) {
      const lean = v.index === 0 ? A.TECHNIQUES.length : ti(v.lean.replace("leaning toward ", ""));
      rows.versions.push(`{${lean}, ${f32(v.result.cost)}, {${v.result.trace.notes.map((t) => notesC(t.notes)).join(", ")}}}`);
    }
    if (vs.length > 1) {
      const pick = vs.length - 1;
      const model = A.learnFromChoice(A.createPreferenceModel("arrange"), vs, pick);
      const eff = A.effectiveWeights(model, A.defaultWeights());
      learned = rows.learned.length;
      rows.learned.push(`{${pick}, {${FEATS.map((k) => f32(eff[k])).join(", ")}}}`);
    }
  }
  out.push(`    {${JSON.stringify(c.name)}, &${sectionC}, ${c.exclude ? hex(c.exclude.reduce((a, t) => a | (1 << ti(t)), 0)) : 0}, `
    + `${c.anticipation === false ? 1 : 0}, ${c.fitLead === false ? 1 : 0}, ${c.quartalDiatonic === false ? 1 : 0}, `
    + `${f0}, ${frameRows.length}, ${m0}, ${c.mel.length}, ${c0}, ${e0}, ${counts.length}, ${r.trace.header.options.leadShift ?? 0}, `
    + `${f32(r.cost)}, ${ft0}, ${feats.length}, ${v0}, ${nv}, ${c.versions ?? 0}, ${learned}},`);
}

const header = `/* GENERATED by tools/gen_arrange_vectors.mjs from music-suite packages/arrange (the reference). Do not edit.
 * ${cases.length} phrases, ${stats.notes} notes, ${stats.cands} candidates (at most ${stats.maxCands} for one note). */
typedef struct { int8_t notes[5]; uint8_t tech; float cost; } av_cand;            /* cost: its own, default weights */
typedef struct {
    int8_t pitch[5]; uint8_t tech, index;                                            /* the chosen candidate */
    int8_t runner[5]; uint8_t runner_tech; float margin; int16_t decided; float decided_by; /* runner-up, if any */
} av_note;
typedef struct { uint16_t f; float v; } av_feat;
typedef struct { uint8_t lean; float cost; int8_t pitch[${ARR_MAX_NOTES_JS()}][5]; } av_version;
typedef struct { uint8_t pick; float w[ARR_NFEAT]; } av_learned;
typedef struct {
    const char *name; const arr_section *section; uint32_t exclude;
    uint8_t no_anticipation, no_fit_lead, quartal_perfect_only;
    uint16_t frame0, nframes, mel0, nmel, cand0, note0, nnotes; int8_t shift;
    float cost; uint16_t feat0, nfeat, version0, nversions; uint32_t seed; int16_t learned;
} av_case;
static const arr_frame AV_FRAMES[] = {
${rows.frames.map((x) => "    " + x + ",").join("\n")}
};
static const arr_note AV_MELODY[] = {
${rows.melody.map((x) => "    " + x + ",").join("\n")}
};
static const av_cand AV_CANDS[] = {
${rows.cands.map((x) => "    " + x + ",").join("\n")}
};
static const av_note AV_NOTES[] = {
${rows.expect.map((x) => "    " + x + ",").join("\n")}
};
static const av_feat AV_FEATS[] = {
${rows.feats.map((x) => "    " + x + ",").join("\n")}
};
static const av_version AV_VERSIONS[] = {
${rows.versions.map((x) => "    " + x + ",").join("\n") || "    {0, 0.0f, {{0}}},"}
};
static const av_learned AV_LEARNED[] = {
${rows.learned.map((x) => "    " + x + ",").join("\n") || "    {0, {0}},"}
};
static const av_case AV_CASES[] = {
${out.join("\n")}
};
`;
function ARR_MAX_NOTES_JS() { return 32; }
writeFileSync(resolve(here, "../core/arrange_vectors.h"), header);
console.log(`wrote core/arrange_vectors.h: ${cases.length} phrases, ${stats.notes} notes, ${stats.cands} candidates (max ${stats.maxCands} per note)`);
