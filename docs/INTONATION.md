# Adaptive intonation on the FM-1: TUNING (0.22-dev)

The suite's adaptive just intonation, on the FM-1. The design, its rules and the maintainer's examples are in the
suite's [docs/INTONATION.md](https://github.com/Enkerli/music-suite/blob/main/docs/INTONATION.md); this page is what
the firmware does with it, where it lives on the panel, what it costs, and what is not done yet.

## In a sentence

Each chord is a slice of one harmonic series: every note is a harmonic of one fundamental, divided down by octaves
(5/4, 3/2, 7/4, 9/8, 15/8 ...). Each note's offset from equal temperament goes out as a pitch bend on the note's own
MPE channel, before its note-on. Common tones stay where they were from one chord to the next, and the rest of the
chord is tuned around them. The pitch level is free to drift.

## On the panel

**SEQ on the SOUND page** (HOME lit, then SEQ): the **TUNING** layer. K1 or SELECT steps through four settings:

| TUNING | What it does |
| --- | --- |
| **EQUAL** (the default) | Nothing: every note as the keys have it. |
| **JUST, 7/4 ALL** | Just, and the minor seventh is the root's 7th harmonic (7/4) in every chord with a third. Dm7 is read 12:14:18:21 (a 7/6 minor third). |
| **JUST, 7/4 DOM** | The 7/4 seventh only in chords with a major third (dominants). Dm7 is 10:12:15:18 (a 6/5 third, a 9/5 seventh). |
| **JUST, NO 7/4** | Rule 1 alone: the simplest reading, whatever the seventh is. |

A chord without a third (sus, quartal) is never bound by the seventh rule, so a quartal stack keeps pure fourths.

The screen shows the setting and the last chord read: each of its notes from the root up, with its offset in cents
and its odd harmonic of the fundamental, and the fundamental it is read over ("OVER C"). For example, Cmaj7 alone
reads `C+0(1) E-14(5) G+2(3) B-12(15)`: harmonics 1, 5, 3 and 15 of C, that is 8:10:12:15.

SAVE keeps the setting with the others (the settings record kept its size: the byte that was spare, `arr_pad`, is
now `tune`).

> **Provisional:** this layer's place (SEQ's SOUND page) is my choice, made so the setting has a home now. GLO's
> MORE page has no free knob. It can move wherever the maintainer prefers.

## What gets tuned

**CHORDS mode.** Each chord is read when it sounds, from the chord before it:
- A note **kept** from the last chord (the same key, still sounding) is not bent again. The new chord is read
  around it, as a held note: "A7 → Em7: E and G stay; B and D are tuned in that context."
- A **new** note gets its offset from the reading: its channel is bent first, then it sounds. Under the legato
  glide, the glide eases back to that offset, not to zero.
- **After 3 seconds of silence** (no chord sounding), the next chord is read afresh, its root at equal
  temperament. This is my choice, not the maintainer's. The drift is free (rule 3), but the bend range is not, and
  other instruments are at equal temperament: a pause sets the level back. Within those 3 s, a chord played after
  the last one is let go is still read from it.
- A single note (no quality latched) is read as a chord of one: it follows the last chord's level.
- The ARP plays a chord's notes on their own channels, so it inherits their tuning.

**The arranger** (RECORDINGS' SECTION, [ARRANGE.md](ARRANGE.md)). Each part, as the section strikes, is tuned to
the chord under the line note (the frame's chord, from `art_split`), read from the chord struck before. A part held
over keeps its pitch, and the reading is made around it. The lead's bend is its offset plus the line's own bend,
read in the range of the channel it was recorded on: 48 semitones on a member channel, 2 on channel 1. Each pass of
the loop starts afresh, so a looping take doesn't drift from pass to pass. SAVE keeps the version as heard: the
saved notes carry their tuning bends.

**MPE OUT.** Inside, the synths get every bend in their own range (48 semitones on member channels). Out, the same
pitch goes in BEND's range (2, 12, 24, 48 or 96), so an MPE synth set to that range hears the same intonation. At
BEND 2, a bend step is 0.02 cent; at 48, 0.6 cent.

**Back to EQUAL.** What is sounding keeps its pitch. The arranger's parts left bent go straight at once, since
nothing would bend them again. A channel a tuned chord left bent goes straight when the next note takes it.

## Not yet

- **NOTES mode** and **MIDI in** are not tuned: there is no chord context there yet. NOTES could use the scale's
  context, the chord last played, or a chord-scale reading (the suite's `scaleInContext`).
- **A recording played without the arranger** replays the bends it was recorded with (a CHORDS take recorded tuned
  stays tuned). It is not re-read under a new TUNING setting.
- **KEY or SCALE changed while a take plays**: the arranger maps the notes into the new key and scale, but reads the
  chords as recorded. A transposition is fine (the offsets move with the notes); a change of mode is not (the
  intervals change, and the reading doesn't follow).
- **A saved arrangement's bends** are in the synths' range (48). Played back without the arranger, they go out to
  MPE OUT as they are, as any recorded member-channel bend does. They are right only at BEND 48.
- **The live, note-by-note mode** (a line played and the section tuned as it goes) comes with the live arranger.
- **Tuning tables** (Clipper's TUNING: the system, ROOT, A4; the same table for YARD and WINDCORE) are a separate
  item on the roadmap (M11).

## How it is checked

- `core/intone.c` is the suite's engine in C99, single precision, no allocation. `make check` runs
  `core/intone_test.c`: the harmonic tables against libm, the maintainer's examples by name, and 2,946 steps against
  the suite's own answers (`core/intone_vectors.h`, made by `tools/gen_intone_vectors.mjs` from music-suite's
  `packages/theory`): every chord quality alone, on two roots, under each setting, and 240 progressions of 8 chords
  with random held notes. **0 differ; the worst offset is 0.0002 cent.**
- `core/arrtake_test.c` plays a tuned arrangement and checks the MIDI it emits, under each setting: every part's
  note-on has a bend before it; every pair of chord tones sounding together is just within 0.7 cent (the bend's
  resolution); the lead's bend adds the line's own; the saved take matches what was played.
- `app/tests/tuning.txt` (the host simulator, in CI): EQUAL reads nothing; Cmaj7 then Gmaj7 legato (G and B kept, D
  +3.9, F# -9.8); the 3-second reset; the setting kept by SAVE across a restart; the arranger's lead E4 over C at
  -13.7 cents, its bend before its note, in BEND's range out (BEND 2); back to EQUAL, the parts and channels
  straight.

What has not been checked: **nothing has been heard or timed on an FM-1 yet.** The offsets are verified as numbers,
not by ear.

## What it costs

The FM-1 build (`./build.sh`, 2026-12-04), before and after TUNING:

| | Before | After | The build's limit |
| --- | --- | --- | --- |
| Pool | 334,736 B | 335,056 B (+320 B: each line note's chord, and the save's queue) | 344,064 B, 8 KB kept spare: 8.8 KB spare now |
| RAM (`.data` + `.bss`) | 91,264 B | 94,064 B (+2.8 KB) | 98,304 B: 4.1 KB left |
| Flash (the image) | 569,540 B | 574,612 B (+5 KB) | 581,564 B: 6.8 KB left |

RAM: most of it is the search's state (2.5 KB, its table of pair measures kept as a triangle, half the square's
4 KB), kept static rather than on the stack. Flash is now very tight: 6.8 KB left.

Time, on the desktop only: a reading takes 16 µs on average over the test's steps, 160 µs at most (the largest
chords in the dictionary); a 5-note chord about 9 µs, a 7-note one about 20 µs. The FM-1 is far slower: guessing 20 to 50
times, a usual chord would take 0.2 to 1 ms, the worst case several ms. The reading runs on the main loop when a
chord sounds (CHORDS) or a section strikes (the arranger), never in the audio interrupt. That guess is the one to
replace with a measurement on the device.
