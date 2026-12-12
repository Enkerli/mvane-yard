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
| The playflow: a recording arranged, `core/arrtake.c` and RECORDINGS' K3 SECTION, K4 VERSION | **Built (0.21-dev)**: checked on the desktop and in the host simulator |
| On the FM-1 | **Compiled and fits** (the build's checks pass: sizes below); **not yet run or timed on a device** |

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
- **Fixed sizes.** On the FM-1 a phrase is at most 16 notes and a note at most 36 candidates (the suite's test
  phrases need at most 33); the desktop test uses 32 and 48, so the suite's longest test phrases fit whole. Both are
  build-time constants (`ARR_MAX_NOTES`, `ARR_MAX_CANDS`). A longer line is arranged 16 notes at a time
  (`core/arrtake.c`); `truncated` says when a note had more candidates than fit (it keeps the first 36).
- **No library.** `exp`, `log`, `sqrt` and `cos` are small local approximations, used only by learning and versions;
  note frequencies come from twelve semitone ratios and powers of two.
- **Two features counting exactly the same** for the runner-up: the C side names the first in its order; the suite
  names the first in the order its keys were made. Both say how much it counted (`decided_by`).

## How it is checked

`make check` runs `core/arrange_test.c` against `core/arrange_vectors.h`, which the suite's own engine writes
(and `core/arrtake_test.c`, the playflow's, below):

```bash
(cd ../music-suite && npm run build-packages)     # the engine is read from its dist/
node tools/gen_arrange_vectors.mjs                # or pass music-suite's path, or set MUSIC_SUITE
make check
```

The phrases: the spec's three test phrases (with exclusions, perfect fourths only, no anticipation, an unfitted
octave), two lines for the saxes that reach the approaches and the five-note voicing (the baritone on the root),
the barbershop "around the circle", the chorale, and 18 melodies from the suite's melody generator over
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

**Result (2026-12-05): 29 phrases, 302 notes, 3,078 candidates, no failures.** Seven ties were broken the other way,
and the test prints each one: two whole paths of the same cost (the chorale, a blues for the quartet), two versions
of the same cost, two runners-up of the same margin, and one note decided by `omit5` here and `innerLeap` there,
each counting 0.5. It also builds with clang, and with the extra warnings that catch a stray `double`.

## What it costs

The FM-1 build (`./build.sh`, 2026-12-04), before and after the arranger and the playflow:

| | Before | After | The build's limit |
| --- | --- | --- | --- |
| Pool | 303,184 B | 334,736 B (+31.6 KB) | 344,064 B, 8 KB kept spare: 9.3 KB spare now |
| RAM (`.data` + `.bss`) | 90,752 B | 91,264 B | 98,304 B |
| Flash (the image) | 542,572 B | 569,540 B (+27 KB) | 581,564 B: 12 KB left |

What the pool holds: the scratch (24 KB at 16 notes x 36 candidates, shared with the split's working memory),
three results (3 KB), the arrangement (4.3 KB) and the saving's state. Flash is now the tighter budget: 12 KB left
for whatever comes next.

Time, measured on the desktop only: a phrase of the suite's (the chorale) 1.2 ms; in the playflow, a chunk of 16
line notes with its three versions 1 to 4 ms (SATB the slowest). The AC79 is far slower than a desktop core:
guessing 20 to 50 times, a chunk would take up to 0.1 to 0.2 s. Arranging runs one chunk per screen frame on the
main loop, never in the audio interrupt, so the sound goes on; the panel and MIDI in wait that long once per chunk.
That is the guess to replace with a measurement on the device. Its stack: about 4.5 KB at the deepest (the
desktop's measure), of the main loop's 24 KB.

## The playflow (built, 0.21-dev)

The suite's wind-controller player: "plays a line and hears a section ... live ... on the FM-1". The engine chooses a
whole phrase at once, so this first version is call and response: play, then hear it arranged. A truly live one
(note by note) comes after.

**On the panel** (RECORDINGS, the SEQ layer on the PLAY page, whose K3 and K4 were free; on the SOUND page, SEQ is
TUNING):

1. Record a line over chords: both at once (the chords on the keys, the line from a wind controller over USB MIDI),
   or the chords first, looped, and the line overdubbed over them. REC keeps it, as always.
2. **K3 SECTION**: OFF, SOLI (five saxes), QUARTET (barbershop), CHOIR (SATB). From OFF it goes to the one chosen
   last. The recording is split into its line and chords and arranged in three versions, a chunk of 16 line notes a
   screen frame; the screen says ARRANGED, SOLI: VERSIONS 1-3.
3. **PLAY**: the section plays the recording, through the current sound and out over MIDI, each part on its own
   channel from MIDI channel 2, the first MPE member, top part first (with MPE OUT on, a part a track in a DAW, as the
   plugin does; with it off, every part goes out on channel 1):

   | SECTION | Channel 2 | 3 | 4 | 5 | 6 |
   | --- | --- | --- | --- | --- | --- |
   | SOLI | alto 1 (the lead) | alto 2 | tenor 1 | tenor 2 | baritone |
   | QUARTET | tenor | lead | baritone | bass | |
   | CHOIR | soprano (the lead) | alto | tenor | bass | |

   The line's breath, expression and pressure go to every part (the section breathes with the player); its pitch
   bend to the lead only. The chords' own notes are left out: the section plays them now.
4. **K4 VERSION**: 1 to 3, at once, even while it plays (the line note sounding is struck again in the new version),
   so the versions can be compared as the recording loops. Each version after the first leans on a technique (the
   screen names it: MORE DROP2).
5. **SAVE**: the version heard is kept in the slot as notes (an ordinary recording: it loops, exports as MIDI, and
   can be overdubbed or arranged again), and the taste learns from the pick, the suite's way (the kept version's
   features against each other version's, rate 0.15). The taste is in the settings record, so SAVE keeps it too.

**Decided along the way** (the proposal's open questions):
- *Where*: RECORDINGS' K3 and K4, not pads: the pads are the keyboard, and the knobs were free on that layer.
- *Which gesture takes the phrase*: none of its own. The arranger works on the recording in the slot, whatever made it
  (REC's tap, a loop and its overdubs, a recording sent from the page).
- *MIDI only, or sounding*: both, through the bus every recording plays on: the FM-1's voices with the current
  sound (one sound for every part until the FM-1 is multitimbral) and MIDI out, a channel a part.
- *Saving*: only SAVE keeps an arrangement. A recording kept by REC still saves itself once you rest; an arrangement
  never does (it would teach the taste a pick no one made). K3 back to OFF plays the recording as it was.
- *Overdub*: not while an arrangement is heard (the overdub's first pass copies the recording's own words, not the
  section's). Save it first; an overdub then layers over the section.

**How a recording is split** (`core/arrtake.c`): the suite's `lineAndChords`, adapted to live playing rather than a
sequencer's grid:
- notes starting within 40 ms of each other are one onset (a chord struck by hand is never exactly together);
- an onset's highest note is a line note when it is above every note under it still sounding, and, when it is
  below the line note sounding, that one ends within 80 ms (a line moving down legato, not a chord changing under a
  held note);
- each line note is cut where the next one starts; the whole line is moved by octaves to the lead's range once (the
  suite's octave fit), so every chunk is in the same octave;
- the chords: the notes under, two beats at a time at the ARP's TEMPO, by the suite's own chord detection (its
  dictionary, 171 qualities, generated into `core/chord_dict.h`), equal neighbours merged, the first stretched back
  to the start. A note counts in a span when it sounds there for a quarter of the span or half of itself (the suite
  counts any overlap): a chord changed a few milliseconds late by hand would otherwise put a stray chord in the next
  span. Fewer than three notes under the line: NO CHORDS UNDER THE LINE.

**Limits**: 64 line notes are arranged (after them, the recording plays on as it was: ARRANGED (PART)); 512 notes
in all; 32 chords. The chunks of 16 are arranged apart, so a long line's voicings meet at the joins without the
search seeing across them.

**How it is checked**: `make check` runs `core/arrtake_test.c`: the chord detection against the suite's on 5,583
pitch-class lists (every set of two or more, and shuffled ones: none differs); a recording played by hand (chords
struck a few ms apart, a legato line, a note held across a chord change, breath and a bend) split, arranged for each
section, played, switched between versions mid-note, and saved a few words at a time (the saved recording plays
exactly as the arrangement did, every note let go); a line of 70 notes (64 arranged, the rest as it was); a line
alone (no chords). The host simulator runs `app/tests/arrange.txt` (in CI): chords and a line over MIDI in, REC,
K3, PLAY (the lead on channel 2, the chords' notes not heard), K4, OFF and back, no overdub and no saving by itself
while arranged, SAVE (the taste learned), a restart (the section in the slot, the taste kept), SAVE while it plays.

**The taste**: 96 weights, stored as their differences from the defaults in thousandths (`settings_t.arr_taste`,
the record now 732 bytes, magic "MVA?"; 0.19 and 0.20's 536-byte record is read and moved on, by the FM-1, the
VIBE port and the page). One taste for every section, as the suite keeps it.

**Tuned** (0.21-dev, [INTONATION.md](INTONATION.md)): with TUNING set to JUST, each part, as the section strikes,
is bent before its note to the chord under the line note, read as one harmonic series from the chord before (a part
held over keeps its pitch). `art_play_tune` turns it on; the app sends each bend to the synths and to MPE OUT in
their own ranges (`art_bend_fn`).

**Not yet**: timing on the device; the taste to and from the page as the suite's taste file (the names and order
are the suite's already, so it is a page feature to add); a sound per part (multitimbral, ROADMAP); the live mode:
the same features chosen note by note, each note's candidate given the one before (the first half of the search),
rougher than the whole phrase but answering as you play, for the ear to judge.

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

A recording, with `core/arrtake.h` (the firmware's use of it is in `app/app.c`, "the arranger"):

```c
art_split(&a, &take, beat_ms, raw);                  /* its line and chords; ART_ERR_NO_CHORDS ... */
art_begin(&a, &ARR_QUARTET);
while (art_step(&a, weights, seed, &scratch, r) > 0) /* a chunk a call */
    ;
art_play_start(&p, &a, version);                     /* then each message the take's player emits: */
art_play(&p, st, d1, d2, emit, ctx);                 /* the section's messages out */
art_words_start(&w, &a, version, &take);             /* or the arranged take's words, to save */
while ((n = art_words_next(&w, out, 128)) > 0) ...
```
