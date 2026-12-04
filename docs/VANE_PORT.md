# Vane on the FM-1: the port, a model at a time (branch `vane-port`, from 2026-12-02)

The plan follows [VANE.md](VANE.md), the feasibility study, which still holds. The maintainer's order:
1. the wavetable model (WT);
2. WindCore, from barebones (MPE and a wind controller, an expansion of YARD) to featureful (transients,
   microtuning);
3. Frankensax later, if possible.

The aim is to merge back into main. If it all can't fit in one firmware, some of mvane yard's features come off and
there are two specialised firmwares built from the same code. Every model is written in portable C, so the native
port (VIBE FM) gets it too.

## The shape: Vane's models as YARD's sources

YARD already has what a model needs:
- its parameters (`SP_*`), and EDIT's pages to turn them;
- recorded CCs, your own sounds (`yard.ysb`), the page's table;
- the native port's DAW parameters and the sync check;
- MPE, mono legato, breath (POLY+BR and MONO+BR);
- ONSET (Vane's synthesised attack transients, since 0.15);
- the filter, the envelope, the effects' buses.

So each Vane model is a source inside YARD, not a third engine. A YARD sound picks its source, and everything after
the oscillator (filter, envelope, PLUCK, ONSET, LEVEL) stays as it is.

| Model | What it is in YARD | Memory | Status |
|---|---|---|---|
| **WT** | TABLE (0: the classic waves, WAVE; 1..6: Vane's tables), MORPH (where in the table), MORPH BY (pressure or breath moves it) | 42.7 KB of flash (6 tables, 42 frames, a mip pyramid from 256 samples, 16-bit); no RAM | stage 1: built (below) |
| **WindCore** | TABLE's last choice, WINDCORE: one horn (a reed, a cone, a mouth); breath, or the keys, blow it; nine knobs its character | the image grows 82 KB with stage 1's tables (CI); 1.9 KB of RAM; 8 KB of pool (its delay line) | stage 2: built (below) |
| **Frankensax** | Silverwood's model, extrapolated | private: not in this repository; a hook at most | later |

## What there is to spend (the CI build of 2026-12-02, 962eb0e)

- **Flash:** an image of 450,896 B, about 130 KB free.
- **RAM** (`.data` + `.bss`): 90,368 of 98,304 B, about 8 KB free.
- **Pool:** 326,736 of 344,064 B, about 17 KB free; the history takes 128 KB of it.

WT fits in flash alone. WindCore needs pool RAM for its delay lines: OPTIMIZATION.md's 64 KB history option is the
known way to free it.

## Stage 1, WT: the steps
1. **The tables:** `tools/gen_wt.py` reads Vane's tables (`Vane/Assets/library/*.wav`, AKWF, CC0;
   `Assets/HarmonicStack.wav`).
   - Each frame (2048 samples) is turned into harmonics by a DFT.
   - The tool picks up to 8 frames per table, evenly spread, and builds a pyramid per frame: 64 harmonics in 256
     samples, then 32 in 128, and so on down to 1 in 4 (four samples to the top harmonic's cycle at every level, so
     linear interpolation stays clean).
   - It writes `app/wt_tables.h` (16-bit, in flash).
2. **The oscillator:** TABLE 1..6 replaces WAVE's shape. The phase reads the level whose harmonics stay under
   Nyquist at that pitch, interpolated between two frames (MORPH) and two samples. DETUNE's second oscillator and SUB
   stay as they are.
3. **The parameters:** SP_TABLE, SP_MORPH and SP_MMOD (MORPH BY: per-note pressure, or breath, moving MORPH up),
   on CC 30, 31 and 85.
   - **Pages:** YARD's EDIT gains a fourth page, TABLE MORPH MORPH BY.
   - **Storage:** a sound's 32 bytes hold them exactly (SP_N 19); the settings record grows by four bytes.
   - **Elsewhere:** the native port's DAW parameters and CC table, ysb.py and ysb.js, the page's YARD table.
4. **The sounds:** factory sounds for WT, from Vane's (Oboe, Violin, Harmonic Stack), with breath and pressure on
   MORPH.
5. **The checks:** host tests that a table plays, morphs and stays under Nyquist; CPU measured (`make yard-render`);
   sync_check, ysb round trips.

### Stage 1 as built (2026-12-02)
- **The tables:** `tools/gen_wt.py` → `app/wt_tables.h`: OBOE, VIOLIN, STACK, STRINGS, PLUCK, PERFECT; 42 frames,
  42,672 bytes. Each table normalised to its own peak over every level.
- **The oscillator** (`app/synth.c`, `wt_pick` and `wt_osc`):
  - every 16 samples, a voice picks the level whose top harmonic stays under 0.45 of the rate, and the two frames
    either side of MORPH (with MORPH BY: the larger of the note's pressure and, under POLY+BR or MONO+BR, its breath);
  - each sample reads two frames, two samples each, interpolated. DETUNE's second oscillator reads the same table.
- **The parameters:**
  - SP_TABLE, SP_MORPH and SP_MMOD, on CC 30, 31 and 85. SP_N is now 19, so a bank sound's 32 bytes are full (a
    bank from before has zeros there: TABLE 0).
  - The settings record is "MVA>", 536 bytes; 0.18's "MVA=" (532) is read and moved on, on the FM-1 and in the
    native port.
  - The native port has a fifth SOUND page and three DAW parameters after every existing number (none moves).
  - ysb.py, ysb.js, the page's YARD table and the cheat sheet have the three too.
- **The sounds:** OBOE and VIOLIN (mono, TONGUE and SCRATCH onsets, breath or pressure through the table), STACK (a
  pad). Their LEVELs are measured with `make loud-report`: OBOE -20.5, VIOLIN -20.3, STACK -18.1 LUFS, beside LEAD's
  -20.7 and PAD's -18.2.
- **The checks:**
  - `make wt-test`: every table plays at every pitch, MORPH changes the sound, no note reads a level over Nyquist;
  - yard.txt: the fourth page turns and plays; rhythm_tx.txt: 0.18's record migrates;
  - the whole of `tests/run_tests.sh` passes.
- **CPU, on this computer** (`make yard-render`, against SAW's chord):

  | Sound | Against SAW's chord |
  |---|---|
  | OBOE | 0.35x |
  | VIOLIN | 0.47x |
  | STACK (a chord, DETUNE: two table oscillators a voice) | 2.15x |
  | ENSEMBLE (the same with saws) | 1.17x |

  On the FM-1 this still has to be measured. If STACK's chord is too heavy, the options are:
  - read one frame when MORPH sits on one;
  - mix the two frames once a block;
  - or keep tables to mono and light chords (a table pad as a HRD sound).
- **Still to do:** listen on the FM-1, measure its load; the native build (Zig, the VIBE SDK) in CI.

## Stage 2, WindCore barebones: the steps
1. **A C port** of `Vane/WindCore/WindCore.h` (and its data) as `app/windcore.c`:
   - float, no C library (port.h's and fastmath's sqrt and exp);
   - its delay sized for the FM-1's lowest note;
   - one times the rate first (VANE.md: about half the cost), two as an option to judge by ear.
2. **A comparison** with the C++, built here: the same performance rendered by both, their levels and spectra
   compared, not bit for bit (float against double).
3. **YARD's source WIND:**
   - mono;
   - breath (CC2 or CC11, or pressure) blows it;
   - MPE bend and slide; ONSET over it; YARD's filter after it (or bypassed);
   - a handful of character controls first: Air, Mouth, Embouchure, Response, Body, Bloom, Chiff, Vibrato, the
     "Play" depth of Vane's brief.
4. **CPU on the FM-1:** at most a mono WindCore voice beside a light chord sound (VANE.md); POLY COMP and the two cores
   as they are.

### Stage 2 as built (2026-12-02)
- **The port** (`core/windcore.c`, `core/windcore.h`): Vane's `WindCore/WindCore.h` Engine, part for part, in
  freestanding C99 float (fastmath in place of libm). The internal rate is the host's times 1 or 2 (Vane: always 2).
  The delay line is the caller's: 2048 floats (8 KB) reach F#1 at 44.1 kHz and 1x. Left out for now: the mouth input
  (a voice into the tract) and the third and fourth vowels.
- **The calibration** (`tools/gen_windcore.py` → `core/windcore_data.h`): Vane's Params, its Character controls (27,
  with their curves and trims), and its per-note tuning and level, from `WindCore.h` and `WindCoreData.h`.
- **At 1x, a correction:** Vane tuned WindCore at 2x, and at 1x the bore's delay and losses shift each note a little.
  `make windcore-cal` measures that, note by note, against the C++, and writes `core/windcore_os1.h`.
- **The comparison** (`make windcore-cmp`, `tools/windcore_cmp.cpp`; it needs Vane beside mvane-yard, `VANE=`): the
  C++ and the port play the same phrase (74 segments: notes, slurs, breath swells, bends). Results:
  - at 2x, within 0.01 cent and 0.00 dB of the C++ on average;
  - at 1x, within 1.7 cents and 0.5 dB (worst 7 cents, 1.5 dB).

  Both renders are kept in `build/desktop` to listen to. This one is not in CI: CI has no Vane checkout.
- **In YARD:**
  - TABLE's eighth choice is WINDCORE (`SYNTH_TABLES` 8; the stage-1 values on this branch moved with it).
  - One horn plays, the newest held note's, mono whatever PLAY says.
  - Breath blows it under POLY+BR and MONO+BR; otherwise the envelope and the velocity do, and pressure blows harder.
  - Bend every 16 samples; a legato step is a key moving (Vane's tap crossfade); ONSET over it.
  - No YARD filter. The nine knobs are its character (MANUAL: NOISE AIR, PW EMBOUCHURE, PLUCK RESPONSE, RES BODY, TONE
    BELL, DETUNE VIBRATO, SUB CHIFF, MORPH MOUTH, MORPH BY MOUTH STR); the screen names them so, and shows - for
    WAVE, FILTER and DECAY.
  - After a second of silence it rests and costs nothing.
- **The sound:** HORN (LEADS HRD), its LEVEL measured to -20.6 LUFS beside LEAD's -20.7.
- **CPU, on this computer:**
  - optimised from about 8 to 6.4 ms of CPU per second of sound standalone, with the same comparison figures:
    - the chamber's division and the bore's W once a control period;
    - zetaE's pow once a period, ramped;
    - the denormal flushes once a period;
  - in YARD (`make yard-render`), HORN costs 6.05x SAW's chord, about 1,060 instructions a sample (callgrind). The
    FM-1's figure is still to come.
  - If it is too heavy there, the next candidates are the body's five peaks (the largest per-sample cost after the
    reed), the mouth's band-pass, and the 3rd-order tap reads (linear for a held note).
- **The checks:** `app/tests/windcore.txt` (HORN plays from the keys, through a legato step, falls silent; under
  MONO+BR, breath alone blows it); `make wt-test` covers the eighth TABLE; the whole of `tests/run_tests.sh` passes.
- **Memory, the firmware as CI builds it** (stages 1 and 2 together, against 962eb0e):
  - image: 532,656 B, from 450,896 (+82 KB: the tables 43 KB, WindCore and its calibration the rest; about 16 KB of
    it calibration, of which the trims table's 8 KB can shrink);
  - RAM (.data + .bss): 92,352 of 98,304 B, about 6 KB still free;
  - pool: 334,928 of 344,064 B, about 9 KB still free (the delay line took 8 KB).

  So everything fits in one firmware so far. RAM and pool are now tight: a second horn, or 2x's larger delay line,
  needs OPTIMIZATION.md's 64 KB history option first.

### Stage 2, after the first test on the FM-1 (2026-12-02)
The maintainer's test of the build above: PERFECT's 6% CPU went to 31% under WINDCORE, so one horn costs about a quarter
of the FM-1's CPU. Vane's tables are cheaper than most of Clipper's sounds. Two things were confusing: WINDCORE sat
among the tables, and its one sound was hard to find (in LEADS HRD). And it played mono under POLY. So:
- **An engine of its own.**
  - Its sounds are the WINDCORE family in PRESETS, after the EZ families.
  - The screen names the engine WINDCORE, and EDIT has its own four pages: PLAYER (MOUTH, MOUTH STR, EMBOUCHURE, AIR),
    HORN (REED, BODY, BELL, RESPONSE), HANDS, LIFE (CHIFF, BLOOM, VIBRATO, HORNS), then ONSET and LEVEL.
  - YARD's TABLE stops at PERFECT. Inside, a WINDCORE sound is still YARD's 32 bytes (its TABLE value marks it), so
    sounds, banks, CCs, the page and the native port need no new format.
- **Polyphonic:** up to four horns, each a note, two on each core (voices 0, 6, 1, 7). HORNS (1 to 4) sets how many;
  MONO plays one, legato.
- **Two more of Vane's controls:** BLOOM (on DECAY's place) and REED (on FILTER's).
- **Five sounds:** HORN (Vane's defaults), DARK REED, BRIGHT REED, BREATHY, REED CHOIR. Each was made from the
  controls without listening, and each LEVEL measured to about -18 LUFS played as a chord.
- **The horn's per-sample code from RAM.** It had run from the flash, through the XIP cache.
  - `wc_tick` and `tick_internal` are now `PLAT_RAM_CODE`: 2,920 B of the 32 KB RAM-code region.
  - The control rate's code (every 16 samples) stays in the flash, called through `PLAT_FAR` (fm1.toml
    `ram_code_allow`).
  - synth.c's FM-1 build (`-DSYNTH_FM1`) forces fastmath's helpers inline, since at -Os some stayed in the flash.
  - Not yet measured on the FM-1.
- **Memory** (built here with the FM-1 toolchain):
  - the history went from 128 KB (32,768 events) to 64 KB (16,384), OPTIMIZATION.md's option. A take saved before
    still loads: a slot still holds 128 KB;
  - the four horns take 40 KB of the pool (each 2 KB of state and an 8 KB delay line), and the engine's state left
    .bss;
  - image 533,292 B; RAM 90,496 of 98,304 (7.8 KB free); pool 302,160 of 344,064 (41 KB free).
- **CPU here** (`make yard-render`): four horns playing a chord cost about 20x SAW's chord (one horn about 5x).
- **To check on the FM-1:** the CPU with one to four horns, now from RAM; the five sounds by ear.

### Stage 2, after the second test (2026-12-03)
The maintainer's second test:
- four horns read 110% CPU, with xruns; three were fine;
- WINDCORE sounded much quieter than the other engines;
- is the load shared between the two cores?

The CPU figure is the first core's time in the audio callback, which includes waiting for the second core. 110% for
four is what one core doing everything would read (25% a horn, plus the base), so the split has to be measured, not
assumed. So:
- **CORES** (EDIT's last page, K4; YARD's third): what the voices take on each core, % of the block's time, timed
  with the 24 MHz clock (`synth_clock`, `synth_core_pct`). With four horns playing, about the same on both says the
  split works; one high and one near 0 says it doesn't.
- **Fewer divisions a sample** (each costs many cycles on the FM-1's FPU; it has no square root or fused
  multiply-add either). None of these moves `make windcore-cmp`'s figures (1.65 cents, 0.46 dB at 1x):
  - one bore tap sounding (a held note): read directly, no shares to divide;
  - `-dp / pM`: 1/pM exact once a control period, a Newton step each sample between;
  - the chiff's `burstT / burstTau`: a multiply by the reciprocal set at the onset.
- **The horn's whole per-sample loop from RAM:** `wind_voice` too now (4,480 B of RAM code). It calls `wc_tick`
  directly, and the control rate's `wc_set_pitch` through `PLAT_FAR`.
- **Tried and not kept:** the control rate at 32 samples instead of 16 (half of `control()`'s cost). At 1x the
  tuning moved by up to 13 cents a note and the calibration did not converge.
- **Louder:** the five sounds' LEVEL up 4 dB. A single note now measures about -19.5 LUFS, beside LEAD's -20.8; a
  chord is louder than YARD's chord sounds, and the soft limiter keeps it clean.
- **Still open,** each one changing the sound, so to judge by ear:
  - the body's five resonances and the two vowels: seven biquads in series a sample, the longest dependent chain;
    fewer resonances, or one shared body for all the horns after their sum (one chain, not four);
  - the bore's read: a 4-point Lagrange interpolation; linear for a held note would cost a third;
  - the reed's two square roots (fastmath's three Newton steps each): two steps;
  - synth.c at -O2 instead of -Os (the build gives every separate unit Clipper's -Os); WindCore in a unit of its
    own would need fm1-base to let units have their own flags.

## Stage 3 and after
- **WindCore's other character controls** and its curves.
- **Transients:** YARD's ONSET first; Vane's recorded ones (CC0) only natively, or on the FM-1 at about 100 KB.
- **Microtuning:** a tuning per degree, from a short list, as Vane's internal tunings, since MTS-ESP isn't there.
- **Frankensax:** a private build.

## Third round (2026-12-03): the same sound, less work

Nothing here changes the sound, except one glitch fixed (below). To check on the FM-1: CORES with four horns, against the reading before.

- **synth.c at -O2.** fm1.toml's `o2_cflags` hold `-Os` for Clipper's sake, and fm1-base gives all o2 units the same flags, so YARD and WindCore were built for size. `tools/ir_speed.py` (fm1-base's `ir_pass`) takes `optsize` off synth.c's functions before their code is made. Clipper's object is the same, code and data, byte for byte. No synth.c function is among the 64-bit-multiply notes. The image grows by about 5 KB, and the RAM code by 1 KB (11.2 of 32 KB).
- **control() made again only for what moved.** About half of its work depends only on the settings (the glide, the rates, the mouth's resonances, the air's filter), or on the note once its glide has settled (the horn's proportions, the cone, the tone holes' filter with its tanf and expf, the per-note gain and tuning, the bell). It is now made when the settings change (`wc_character`) or the note moves, and kept otherwise. The breath's `powf` is kept while the breath holds.
- **Silent taps skipped.** Every tap that had ever held a note computed its delay each control period (nine trigonometric calls). After four notes, three of them were silent and never read. Now only the taps that sound, or are fading in or out, compute theirs.
- **The glitch, also in Vane's C++.** A tap just keyed was read before its delay was placed (up to 16 samples, at a delay of -1 plus a stale step: the wrong place in the line, faint). It is now not read until placed. This is fixed in both the port and Vane's `WindCore.h`; `make windcore-cmp` agrees as before (2x 0.01 cents, 1x 1.65 cents).
- **`make windcore-golden`** renders a performance (both rates, four characters, a knob turned mid-note, slurs, a bend, a tongued repeat, a release) and prints a hash of its exact bits. With the glitch fixed, the hash is the same with the caches, without them, and without the tap skip (a2a87578227b01cc on the maintainer's Linux build machine). Changes meant to keep the sound exactly should keep the hash.

## Fourth round (2026-12-03): xruns on single notes after a chord

What was reported: chords of four horns held at about 50%, but isolated notes played just after a chord gave xruns
(almost 300 in a short session).

What the take showed (`make windcore-replay TAKE=recording3.mvt`, the session's own recording played through HORN):
after a release, the horns' tails decayed into **subnormal floats** (below 1.2e-38) and stayed there. The mouth's two
resonances, the vowel's two filters, the breath follower, the scoop and the noise filters were never flushed, and the
delay line was refilled every sample from them. The output sat at about 1e-42 and never reached zero. A horn keeps
working until it has heard a second of quiet, so for that second after a chord, all four horns computed subnormals.
Many FPUs take far longer on those; x86 does by default. Up to 21 subnormal fields were seen at once, in the seconds
just after each chord.

The fix: these states go through `fm_flush` (below 1e-20 they are 0) once a control period, and so does the wave
written to the delay line. Below 1e-20 is about -400 dB, far under anything heard: `make windcore-golden` gives the same
hash as before (a2a87578227b01cc), and `make windcore-cmp` is unchanged.

### The key noise that hissed on (0.20)

With a breath controller in MONO+BR, a chiff-like hiss followed every slurred note even with CHIFF and ONSET at 0.
The port keeps the burst's rate as a reciprocal (`burstInv`, a multiply a sample in place of the C++'s division by
`burstTau`). The tongued chiff set it; the key noise (the smaller burst when the fingers move in a slur, `keyNoise`
0.2 by default, on no knob) set only `burstTau`. With CHIFF off, `burstInv` stayed at its start value, 1.0: each key
noise rose over a second and lasted about ten, adding 2 to 3 dB of noise above 3 kHz for seconds after every slur.
With CHIFF up, the key noise took the chiff's time instead of its own (0.6 of it). Now both set it, and the start value
matches `burstTau`. `make windcore-golden` changes on purpose, from a2a87578227b01cc to 3111d7e71378dc29 (this machine);
`make windcore-cmp`, which measures settled notes, is unchanged.

Key noise itself is off on the FM-1 for now: Vane's control for it starts at 0.2 (its engine at 0), but no knob on the
FM-1 reached it, so it played on every slur whatever the panel said. It wants a control of its own (the fourth
WINDCORE page has K4 free; the sound record has no free value, so it needs the bank format to grow).

### The "fwoop" on wide slurs, and the spike after it (0.20, not Vane's)

A trill sounded smooth, but a wide slur had a soft flip-flap between the notes. On a slur WindCore crossfades from
the old note's bore tap to the new one over the fingers' time (`keyTime`, 10 ms by default), and smooths the output
gain over 0.4 of it. Over a wide interval the two taps sound very different, so the middle of the fade is a moment
where neither speaks fully: the level dipped 3 to 9 dB under the new note's for up to 60 ms, more the wider the jump.

A first change made every slur wider than two semitones fade faster (down to 1.5 ms). Upward it helped; downward it
traded the dip for a spike. A recording from the FM-1 (HORN, MONO+BR, octaves 81 to 69 at breath near 30) showed
it in the waveform: twice the level for 1 to 3 ms, then the drop. Two causes, found by playing the take's .mvt
through the port: each note has its own output gain (the low note at low breath 2.35 times the high one's, +7.4 dB),
and it reached the new value in 2 ms while the bore still rang with the old note, lifting it; and a fast crossfade
down reads the longer bore before it rings, a click of its own (62 to 50: 2.4x).

Now: an upward slur wider than two semitones fades faster, by half the interval (2.5 ms at the least); downward keeps
Vane's time; the output gain rises over twice the crossfade's time and falls as before. Through that take, slurs of
three semitones or more peaking over 1.2 times the level around them: 12 before either change, 21 with the first,
9 now (over 1.5x: 3, 11, 2); the octave down at 8.1 s, 1.65x, 2.18x, 1.16x. Rendered slurs at breath 0.7, the
deepest dip under the new note: fifth up 3.3 to 1.5 dB, octave up 5.3 to 3.0, nineteen up 7.2 to 2.1. Downward slurs
dip as in Vane (octave 5.4 dB, nineteen 6 to 10 dB while the longer bore builds up). `make windcore-golden` changes
(91c0242a1471154d on this machine); `make windcore-cmp`, settled notes, is unchanged.

On this computer, after the fix: no subnormals anywhere in the take, and the mean block fell from 49 to 30 us. The
slowest blocks move from run to run, so they are this computer's scheduler, not the code. The test on the FM-1 is the
same session again: chords, then single notes, watching the xrun count.

### Continued: the voices' own envelopes and smoothers

The next session gave more xruns, now heard at the end of held chords. The flushes above had covered WindCore's fields,
but the subnormals came from earlier in the chain, in synth.c: each voice's release envelope (`level`) and its
pressure smoothers (`sp`, `sp1`) decay toward 0 after a release, and the level becomes the horn's breath. The count
above looked only at WindCore's fields, so it missed them. The claim above ("no subnormals anywhere in the take") was
wrong.

The replay now asks the processor itself (x86's flag for a subnormal operand, any variable) and keeps each block's
fastest of five runs, so this computer's interruptions drop out. For the second take, through HORN:

- before: in the second after each chord's release, every block met subnormals and the mean block rose from about 30 to
  47 to 50 us (four horns releasing cost half again as much as four horns held);
- after (`level`, `br`, `sp`, `sb` and their first stages flushed once in 16 samples in `wind_voice`): no block meets a
  subnormal, and the seconds after a release cost what the held chord did. The take's mean block: 30.5 to 24.0 us.

The same was true of every YARD sound (13,000 to 32,000 of the take's 42,700 blocks), from the same smoothers, PLUCK's
contour and the voice filter's state. These are flushed in the YARD voices' loop too. The x86 denormal-trap run of the
take (each subnormal operand's source line) finds none left, except CLAV's last envelope steps (32 in 54 s).

The sound is unchanged: `make yard-render`'s 21 sounds are byte for byte the same file, `yard-race` agrees on two
cores, and the WindCore golden hash is a2a87578227b01cc as before.

How much a subnormal costs the FM-1's FPU is not known from here. The xruns' timing (at releases, then gone) is what
points to it. The test is a session of held chords on the FM-1, with the xrun count.

### Continued: a released horn left on the wrong core

The third session: hundreds of xruns on a single note after a big chord. On one core the take showed nothing (no
subnormals; the note about a quarter of the chord's cost). The FM-1 has two: `synth_render` hands the upper half of
the voices (horns 6 and 7) to the second core when one of them is sounding, judged by its gate or its level over
1e-4. A released horn works on until a second of quiet (`wc_idle`), long after its level falls under 1e-4. So for
most of that second the upper half counted as silent, and the first core rendered all four horns, twice its share
with the chord held, while the single note played.

The fix: an upper-half horn not yet at rest counts as sounding. The replay now emulates the two cores (the second
core's job timed apart, a block costing the longer share). With the fix, through HORN:

| take | worst second, before | after | slowest block, before | after |
|---|---|---|---|---|
| 11:00 | 29.2 us | 15.4 us | 42.1 us | 22.1 us |
| 11:27 | 29.2 us | 15.5 us | 41.7 us | 25.1 us |
| 12:07 | 23.9 us | 17.3 us | 41.7 us | 25.3 us |

("Before" is with the subnormal fixes above: this is the split alone.) The seconds after a release now cost what the
held chord did. The sound is unchanged: `yard-render`'s file is byte for byte the same, `yard-race` agrees on two
threads (more blocks split now: 15,836 against 14,927), the golden hash is a2a87578227b01cc.

All three reports came just after chords: isolated notes, the end of held chords, a note after a big chord. This,
more than the subnormals, is probably what they shared.
