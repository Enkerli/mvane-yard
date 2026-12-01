# Your own rhythms: the mechanism and the playflow (a proposal, 2026-12-01)

**Status:** ROTATE and ONSETS are built (0.18: K3 and K4 beside RHYTHM, kept with SAVE in the settings' 0.18
record). Your own rhythms are not built yet: see "Storage". 0.18 gave the ARP RHYTHM: eighteen patterns in the firmware, written in UPI (Serpe's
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
