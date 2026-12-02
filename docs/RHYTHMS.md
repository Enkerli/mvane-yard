# Your own rhythms: the mechanism and the playflow (a proposal, 2026-12-01)

**Status (2026-12-02):** built in 0.18: ROTATE and ONSETS (beside RHYTHM); the RHYTHM layer (the LFO button) with
STEPS (four hex digits), SHORT, LONG, ROT BY and ONS TO (progressive, as Serpe's); progressive text (`%N`, `>N`,
`B>N W>N E>N D>N`); your rhythms (14) in the settings record (MVA<, 512 bytes), kept with SAVE on the layer; the
page's Your rhythms (named, typed, previewed loop by loop with the suite's own engine, checked against the
firmware's reading in web/rhythms_test.mjs); the saving fixes (D below: 1 to 3); changes on the downbeat (C1); the layer's ways (EUCLID, BARLOW with B() and
W() on the device, MORSE words, AKSAK parts; settings MVA=, 532 bytes). Later: chains (C3), LENGTH, rhythm from playing. 0.18 gave the ARP RHYTHM: eighteen patterns in the firmware, written in UPI (Serpe's
notation) and parsed on the device by `core/upi.c`. This is how any rhythm could get there, as any pitch-class set
already does. It follows the scales' path on purpose, so nothing new has to be learnt.

## How scales work today (the model to copy)

| Where | What |
|---|---|
| The panel | SEL's layer: K1 to K4 the set's number, a digit each; SELECT the list; **SAVE keeps the number in your list** (up to 16) |
| The page | A Scales table: name, number, tick the notes, or pick a known scale; **Send to the FM-1** with the sounds |
| The bank | `yard.ysb` (OBJ_YARD), version 3's entries: a name (12) and the set (2), read back by the page, in the "Download all" ZIP |
| The lists | SCALE and SELECT step through the named scales, then yours |

## Proposal: three ways in

### 1. Typed on the page (any rhythm)
- **A table:** a Rhythms table beside Scales, with a name and the pattern as UPI text. Under the text field, a live
  preview of the steps (X onset, > accented, . rest), the step count, and any error, as you type. The page runs the
  suite's own parser, the reference that `core/upi.c` is checked against (`tools/gen_upi_vectors.mjs`).
- **What the device can't play:** the page refuses `R()`, `B()`, `W()`, `;N`, `LS()`, `PD()` and anything over 64
  steps, saying why.
- **A menu of examples:** Serpe's names (tresillo, the claves, Euclidean, aksak), each filling in the text.
- **Sending:** Send to the FM-1 with the sounds and scales; rhythms are in the ZIP too. `tools/yard.py rhythms` does
  the same from the command line.

### 2. Changed on the panel, while playing: the same for every notation
- **The list:** RHYTHM (the ARP's third page, K2) lists the eighteen, then yours.
- **Two transforms, whatever the rhythm is written in:** Euclidean, a polygon, digits, hex, an onset list, Morse,
  additive, a combination. They act on its steps, not on its notation:
  - **K3 ROTATE**, 0 to steps-1: the pattern turned, its first step later in the bar (Serpe's rotate).
  - **K4 ONSETS**, 1 to steps: thinned or filled by Barlow's indispensability. Removing takes out the weakest onsets
    first, keeping the downbeat; adding fills in the strongest rests first. This is Serpe's Barlow transform. So
    TRESILLO at 5 onsets keeps its three and adds the two strongest places, and SOS thins to its strongest dots.
  - The screen shows the steps as they change.
- **Kept with SAVE:** on that page, SAVE keeps the current rhythm in your list as its text with the two values
  (`E(3,8)`, rotate 2, onsets 5). Until then a change applies to the rhythm playing and is not kept, since the
  settings have no room for it. The page names it afterwards, and its table has the same two fields.
- **One engine:** the page previews with the suite's own functions (`rotate`, `barlowTransform` in packages/upi), and
  the device ports them to C with test vectors from them, as `core/upi.c` was. Barlow's table is integer arithmetic,
  so the two agree exactly.

### 3. Later: from what you played
The history already holds every note with its time. Let RHYTHM take the last phrase's onsets, quantized to RATE, as
a pattern: you play a rhythm on one key, and the arpeggiator plays it with any notes. It would be stored as digits
(`1001001000101000`), so it can be named and edited on the page like any other. This fits mvane yard's "keep it after
the fact".

## Storage
**The bank is nearly full.** Since 0.17.1 it also holds your levels of factory sounds (344 bytes), so it is 3712 of
its 3840 bytes, leaving 128. Fourteen rhythms of a name (12 bytes), the text (18 characters), ROTATE and ONSETS
need 456 bytes. The options:

| Where | Cost | |
|---|---|---|
| **The settings record** (proposed) | It grows from 56 to about 512 bytes (of 3840) | Its 0.18 version is already in place. SAVE keeps it, and the page reads and writes the settings file already (Download, Restore). The rhythms then travel with the settings, not with the sounds and scales. |
| A store object of its own | Two 4 KB sectors taken from the recordings' area (about 3% of it) | The cleanest split, but a recording stored at the end of the area would have to move first. |
| What fits in the bank's 128 bytes | Six rhythms with text and no names | Not what was decided (fourteen). |

**The choice of rhythm** stays in bits 3 to 7 of the settings' `arp_latch` byte: 32 places, 18 built-ins and 14 of
yours. **ROTATE and ONSETS** are in the 0.18 settings record (`arp_rot`, `arp_ons`).

## Next, from playing 0.18 (2026-12-01): proposals
The maintainer's notes: the rhythms are fun, but how they play out is about **performing them and chaining them**;
four hex digits on K1 to K4 would be fun (`0xDADA`); aksak is fun when short and long change (`..-` as 2 2 3, 3 3 4,
or 4 4 3 when long is shorter than short); 3+3+2 was the tresillo again (replaced by SHIKO).

**A. STEPS: four hex digits on the knobs** (a fourth ARP page)
- **The knobs:** K1 to K4 are one hex digit each, so 16 steps written as UPI writes them: `0xDADA`, little-endian.
  Each digit is four steps, so each knob is a beat of four sixteenths. K1 is beat one, and 0 to F is every way to
  fill that beat.
- **The result:** turning a knob makes the current rhythm `0x....`, as SEL's digits make a scale. ROTATE and ONSETS
  still apply, and SAVE keeps it in your list.

**B. SHORT and LONG: the aksak knobs** (the same for every notation)
- **What they do:** a pattern's intervals, from one onset to the next, fall into short and long (the shortest
  interval, and the rest). SHORT and LONG set their lengths in steps:
  - `A(2,2,3)` at 3 and 4 is 3 3 4; at 4 and 3 it is 4 4 3.
  - `..-` written `D:2,3` is the same idea in Morse.
- **Any notation:** they act on any pattern, as ROTATE and ONSETS do. The tresillo's 3 3 2 at SHORT 2, LONG 3 is
  2 2 3; in clave terms, its long and short swap.
- **Where:** a fifth page, or shared with LENGTH when that comes (SHORT, LONG, LENGTH, -).

**C. Performing: changes in time, and rhythms that move**
1. **In time:** a change of RHYTHM, ROTATE or ONSETS while the ARP runs lands on the pattern's next downbeat,
   not mid-bar. This is small, and probably first.
2. **Progressive, as Serpe has it** (the suite's `progressive.js`): a rhythm that changes each time it comes round.
   - `E(3,8)%1` rotates one step a loop.
   - `E(1,8)>8` gains an onset a loop, up to eight: by Euclid, as the base is Euclidean (with no letter before `>`,
     the base's own generator: Serpe's convention since 2026-12-02; `E(1,8)B>8` by Barlow).
   - On the panel, ROTATE and ONSETS could take "a step each loop" values. In your list it would simply be the
     text, and the page previews it loop by loop.
3. **Chains:** a list of your rhythms, each for N loops, then the next, like a setlist of patterns (TRESILLO 2,
   CINQUILLO 2, SON 4). This needs its own small format and a place in the settings record. Later.

**D. Saving (not rhythms, but heard while playing them)**
- **What SAVE does now:**
  - **Outside a sound's or a scale's layer:** it writes the settings, and the recording into its slot unless that
    recording is playing; then it says "RECORDING: STOP IT FIRST" and keeps only the settings.
  - **REC** only captures into the slot in memory, marked NOT SAVED.
  - **The sound stops** for each flash sector erased (fm1-base), which is the "everything stops".
- **Proposed:**
  1. SAVE says what it kept: "SAVED: SETTINGS + RECORDING 3", or "SETTINGS (RECORDING PLAYING)".
  2. A recording captured and not saved is written by itself once you stop playing (the history asleep, a few
     seconds of quiet), when the flash's pause cannot be heard.
  3. SAVE while a recording plays keeps it as soon as it stops ("SAVING WHEN IT STOPS") instead of refusing.
  - With 2 and 3, SAVE is for the settings and for sounds; the recordings take care of themselves.

## Decided (2026-12-01)
1. **The panel's mechanism:** the same for every notation, not Euclid's alone. Hence ROTATE and ONSETS above.
2. **The bank:** text, not steps.
3. **Fourteen of yours** is enough.
4. **Rhythm from playing:** after this round.
5. **Beyond the ARP:** not for now.

## Still open
1. **K4:** ONSETS (density, by Barlow) as above, or LENGTH (the pattern re-gridded to N steps, Serpe's `;N`, its
   shape kept)? ONSETS is the more musical of the two; LENGTH can wait for a page of its own.
2. **Whether a change before SAVE should survive** a power cycle. It would need room in the settings: a new record,
   or the two values kept in the bank as "the current one".
