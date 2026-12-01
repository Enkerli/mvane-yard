# Your own rhythms: the mechanism and the playflow (a proposal, 2026-12-01)

**Status: to decide, not built.** 0.18 gave the ARP RHYTHM: eighteen patterns in the firmware, written in UPI (Serpe's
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

### 2. Made on the panel, while playing
- **The list:** RHYTHM (the ARP's third page, K2) lists the eighteen, then yours.
- **On the spot:** K3 ONSETS and K4 STEPS, both unused there now, make a Euclidean pattern on the spot.
  - Turning either makes the current rhythm `E(onsets,steps)`, starting from what it was (TRESILLO: 3 and 8).
  - The screen shows the steps as they change, so you hear and see Euclid's distribution move.
- **Keeping one:** SAVE on that page keeps the current rhythm in your list as its text (`E(5,13)`), as SEL and SAVE
  keep a scale. The page names it afterwards.

### 3. Later: from what you played
The history already holds every note with its time. Let RHYTHM take the last phrase's onsets, quantized to RATE, as
a pattern: you play a rhythm on one key, and the arpeggiator plays it with any notes. It would be stored as digits
(`1001001000101000`), so it can be named and edited on the page like any other. This fits mvane yard's "keep it after
the fact".

## Storage
- **In the bank** (version 5, "MVRB"): 14 rhythms of a name (12 bytes) and the text (20 characters) is 456 bytes. The
  bank is 3368 of 3840 bytes now, so this leaves 16.
- **Text, not the parsed steps** (which would take 28 bytes each):
  - the screen shows the notation;
  - the page edits what was written;
  - the ZIP stays readable.
  Twenty characters cover every built-in (the longest, `[0,3,6,10,12]:16`, is 16).
- **The choice:** bits 3 to 7 of the settings' `arp_latch` byte, 32 places: 18 built-ins and 14 of yours. More would
  need a new settings record (its own migration) or fewer built-ins.

## Open questions
1. **Euclid on the panel:** where does a rotation go? The page has K1 SOURCE, K2 RHYTHM, K3 ONSETS, K4 STEPS. Options:
   - SELECT turned while K2 is touched;
   - a fourth page;
   - SOURCE moved to the second page's last knob, if FEEL can share.
2. **Text or steps in the bank?** Text is proposed.
3. **Fourteen of yours:** is that enough, or is it worth a settings migration for more?
4. **Rhythm from playing:** in this round, or after?
5. **Beyond the ARP:** should a rhythm also gate CHORDS without the ARP? The ARP's CHORD mode already comps with a
   rhythm.
