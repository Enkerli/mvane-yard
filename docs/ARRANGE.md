# The arranger on the FM-1

**One line in, a section out.** You play a melody; it comes back as a sax soli, a barbershop quartet or an SATB
choir, every note voiced, the whole phrase chosen at once. Then it offers versions, and your picks teach it a taste.

This is music-suite's arranger (its [docs/ARRANGE.md](https://github.com/Enkerli/music-suite/blob/main/docs/ARRANGE.md),
the package `@enkerli/arrange`) ported to C for the FM-1. The suite decided the order on 2026-12-04: barbershop,
counterpoint, SATB, the plugin, then "the FM-1: a C port of the core, and a 'playflow' firmware on the Hub".

**Where it stands (2026-12-04):**

| Step | State |
| --- | --- |
| The core in C, `core/arrange.c` and `core/arrange.h` | **Done**, checked on the desktop against the suite's engine |
| On the FM-1 | **Not yet**: not compiled for the AC79, not timed there, no memory taken from the pool |
| The playflow (how you use it on the device) | **A proposal** (below), to decide with the maintainer before building |

Counterpoint (the suite's `counterpoint.ts`) is not ported: the three sections are.

## What the port does

Everything the suite's engine does to choose an arrangement, step for step:

- **The sections**: five saxes (two altos, two tenors, a baritone; one written range, C4 to C6, moved by each
  transposition), a barbershop quartet (the lead second, the baritone free to cross) and a choir.
- **The candidates for each note**: block voicings (close, drop 2, drop 3, drop 2 and 4, five notes, spread,
  quartal, four parts, trio, unison), approaches to the next note (chromatic, diatonic, its dominant, a diminished
  seventh), barbershop's voicings (bass on the root or the fifth, passing notes, the next chord's dominant seventh)
  and the chorale's (root position and inversions, the leading tone and the seventh never doubled, passing notes).
  Each checked by the same hard rules: ranges, order, no stray minor ninths.
- **The features** each candidate and each move between candidates is scored on (crowding low in the spectrum,
  comfortable range, rests, parallel octaves and fifths, leaps, ring, doubling ...), the **search** (Viterbi over the
  whole phrase), and the **trace**: for every note, the runner-up and the feature that counted most against it.
- **Versions** (seeded: the same call gives the same three) and **learning** from a pick among them (the suite's
  Bradley-Terry step, rate 0.15).
- **Taste files**: the weights are a fixed array, in the order of the suite's `defaultWeights()`, and each has the
  suite's name (`motion`, `tech:drop2@mid`), so the device can read and write the page's taste files.

How a melody becomes a phrase is the suite's too: the highest note at each onset, cut where the next starts; moved
by octaves when it doesn't fit the lead's range; a note that anticipates the next chord heard against it.

### What differs, and why

- **Floats, not doubles.** The FM-1's FPU is single precision, and `base/` refuses soft-double code. Where two paths
  cost exactly the same, rounding can pick the other one. The test tells those apart from real differences (below).
- **Fixed sizes.** A phrase is at most 32 notes, a note at most 48 candidates (the suite's engine makes up to about
  42). Both can be lowered at build time (`ARR_MAX_NOTES`, `ARR_MAX_CANDS`). A longer line is arranged a phrase at
  a time; `truncated` says when a note had more candidates than fit.
- **No library.** `exp`, `log`, `sqrt` and `cos` are small local approximations, used only by learning and versions;
  note frequencies come from twelve semitone ratios and powers of two.
- **Two features counting exactly the same** for the runner-up: the C side names the first in its order; the suite
  names the first in the order its keys were made. Both say how much it counted (`decided_by`).
- **One quirk kept on purpose.** In the suite, a note past the last chord is heard against the first chord, or as
  an anticipation of the second when it belongs to it (the barbershop test line's last E3 is heard against A7). The
  port does the same, so the two agree; the fix belongs in the suite first, then here and in the vectors.

## How it is checked

`make check` runs `core/arrange_test.c` against `core/arrange_vectors.h`, which the suite's own engine writes:

```bash
(cd ../music-suite && npm run build-packages)     # the engine is read from its dist/
node tools/gen_arrange_vectors.mjs                # or pass music-suite's path, or set MUSIC_SUITE
make check
```

The phrases: the spec's three test phrases (with exclusions, perfect fourths only, no anticipation, an unfitted
octave), the barbershop "around the circle", the chorale, and 18 melodies from the suite's melody generator over
six progressions (ii-V-I, minor, a turnaround, a blues, modal, a hymn), one per section. For each:

| What | How closely |
| --- | --- |
| Every note's candidates: their notes and techniques, in order | exactly |
| Each candidate's cost under the default weights | within 1e-4 |
| The chosen path | exactly, or a tie: the suite's path costs the same as ours under our arithmetic (within 1e-5) |
| The path's cost, and its feature totals | within 1e-4 |
| Each note's runner-up, its margin and what decided | exactly, or a tie (the same margin; the same amount) |
| Three versions and their leans | exactly, or a version of the same cost |
| The weights after learning from a pick | within 1e-4 |

**Result (2026-12-04): 27 phrases, 279 notes, 2,850 candidates, no failures.** Seven ties were broken the other way,
and the test prints each one: two whole paths of the same cost (the chorale, a blues for the quartet), two versions
of the same cost, two runners-up of the same margin, and one note decided by `omit5` here and `innerLeap` there,
each counting 0.5. It also builds with clang, and with the extra warnings that catch a stray `double`.

## What it costs

Measured on the desktop, to measure again on the FM-1:

| | |
| --- | --- |
| Scratch (the caller's, from the pool) | 63 KB at 32 notes x 48 candidates; about 32 KB at 16 notes |
| A result | 1.7 KB (three versions: 5 KB) |
| Code | about 23 KB (`-Os`, x86-64) |
| Time | the slowest phrase (the chorale) 1.2 ms on a desktop core |

The AC79 is far slower than a desktop core: guessing 20 to 50 times, a phrase would take 25 to 60 ms and three
versions a few hundred. That is fine on the control side, between notes, and never in audio rendering. The pool is
the tighter budget: today the history and the take use most of it (ROADMAP's memory notes). The scratch is only
needed while arranging, so it could share a buffer with something that is idle then.

## The playflow (a proposal)

The suite's wind-controller player: "plays a line and hears a section ... live ... on the FM-1". The engine chooses a
whole phrase at once, so the first version is call and response; a truly live one comes after.

**1. A phrase, then the section (first).**
- You play a line, on the keys or from a wind controller over USB MIDI, over chords: a chord you hold, a loop, or
  later the chart (roadmap 17) or ProgGenie (16).
- An ARRANGE gesture takes the last phrase from the history, the way REC's tap already takes the last phrase, and
  the chords under it from the same history.
- The section plays it back: on MIDI out a channel per part (as the plugin does), and on the FM-1's own voices with
  the current sound until there is a sound per part (multitimbral, ROADMAP).
- Three versions on three pads. You pick one; the taste moves toward it.
- The taste is kept on the device (96 weights, under 400 bytes; the suite keeps one for all three sections) and
  moves to and from the page as the suite's taste file, so a taste trained on the FM-1 arranges in the plugin, and the reverse.
- The section picked on a knob: soli, quartet, choir.

**2. Live (later).** The same features, chosen note by note: each note's candidate given the one before, with no look
ahead (the first half of the search). Rougher than the whole phrase, but it answers as you play. Whether it is good
enough is for the ear to judge; the phrase mode stays the reference.

What to decide first, with the maintainer: where ARRANGE lives on the panel, which gesture takes the phrase, and
whether the first build sends the section over MIDI only (the cheapest, and what the plugin does) or sounds on the
FM-1 too.

## The API, in short

```c
static arr_scratch S;                 /* from the pool on the FM-1 */
arr_result r[3];
uint8_t lean[3];
arr_options o = { &ARR_QUARTET };     /* or ARR_SAX_SOLI, ARR_CHOIR; weights 0: the defaults */

arr_arrange(melody, n, frames, nframes, &o, &S, &r[0]);          /* r[0].note[i].pitch[part], .tech, .runner_*, .decided */
unsigned nv = arr_versions(melody, n, frames, nframes, &o, 3, seed, &S, r, lean);
arr_learn(weights, r[pick].features, rejected, nv - 1, 0.15f);   /* rejected: the others' features */
```

Chords are a root, a 12-bit mask of pitch classes and an identity (two frames of the same symbol share it); notes and
frames are in ticks. `core/arrange.h` has the details.
