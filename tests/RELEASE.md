# Release checklist (0.20)

What to check before a release, on the FM-1 and around it, especially what the FM-1 Firmware Hub shows
and installs. The automatic checks (CI, `tests/run_tests.sh`) run the simulator; this list is for what
only a person with the device can tell. The newcomer test is [usertest/README.md](usertest/README.md).

For each line: pass, fail or skip, and a note. Keep a run's results as `tests/RELEASE-<version>.md` (a copy
of this list with the boxes ticked), or in the checklist page, which Claude can read back.

## Glide (new in 0.20)

Legato glides, detached does not. GLIDE on the PLAY page; try a YARD, a WINDCORE and a Clipper sound.

- [ ] **CHORDS: a chord over the last glides**. Release first: the next chord starts fresh.
- [ ] **HOLD: every change glides**
- [ ] **NOTES poly: a key over a held key glides**. From the nearest held note. A detached key does not glide.
- [ ] **NOTES poly: a chord struck at once does not glide into itself**. A key held under 40 ms is not glided from. Does 40 ms feel right?
- [ ] **NOTES mono: from the latest key**. PLAY's MONO, and a mono sound.
- [ ] **ARP: GATE 100% glides, GATE 50% does not**. CHORD mode's steps never glide.
- [ ] **SPREAD staggers a chord's glide**. Low voices first, high ones up to four times longer.
- [ ] **BEND 2**. GLO K4 all the way left: 2. An MPE synth on the output bends 2 semitones; the FM-1's own glides still whole.
- [ ] **MPE OUT on and off sound the same**. On: an MPE synth on the output glides too. Off: one channel out, no glide bends.
- [ ] **Clipper sounds the detector flagged**. STRINGS ENSEMBLE, PHYS CELLO BOW, PHASE CZ RESO in mono legato: a whole glide, or one that stops partway?
- [ ] **MIDI in plays without glide**. Expected for now. Is it a problem with your controllers?

## Sounds since 0.17.1

0.19 brought Vane's sounds to the FM-1.

- [ ] **WINDCORE slurs: no hiss**. MONO+BR with the Diosynth, CHIFF and ONSET at 0: slurred notes start clean (key noise off until it has its own control).
- [ ] **WINDCORE: level against YARD and Clipper**. Patch-surf with an ARP and a held chord: no jarring jumps.
- [ ] **WINDCORE with a breath controller**. POLY+BR and MONO+BR; notes silent until you blow.
- [ ] **TABLE: OBOE, VIOLIN, STACK**
- [ ] **POLY COMP and LOUD**. Chords eased down by their number of notes; +3 and +6 DB on the output.
- [ ] **FX on a YARD or WINDCORE sound: the house effects**. K1 CHORUS, K2 REVERB, K3 SPACE, K4 ROOM; SELECT on, off. Do the starting values (CHORUS 24, REVERB 36, HALL) suit? Watch the xruns with REED CHOIR.
- [ ] **The page: WINDCORE sounds**. Add a sound from HORN; its row in the WINDCORE table with EDIT's names; Send, then play it on the FM-1.
- [ ] **SAVE with only LEVEL changed**. Keeps the level for the factory sound, with no copy.

## Playing and recording since 0.17.1

- [ ] **The RHYTHM layer, page by page**. STEPS, EUCLID, BARLOW, MORSE, AKSAK, SHAPE; a change while the ARP plays lands on the next downbeat.
- [ ] **Your rhythms**. Kept with SAVE; sent from the page in the settings file.
- [ ] **ARP modes in knob order, SCALE last**
- [ ] **Program Change in**. From a DAW or controller: plain, with CC32, with CC0 1 to 4.
- [ ] **Changes of sound in a recording**. Change sound while recording: it plays back with the changes; the MIDI file carries them.
- [ ] **Saving**. A recording saves itself after 4 s of rest; SAVE while it plays keeps it at its end and says what it kept.

## Stability and connections

- [ ] **Hitting REC**. Known: xruns when REC is pressed. How disruptive: a click, a gap, a stumble in the ARP?
- [ ] **Thirty minutes of mixed playing**. No crash or hang; the xrun count on screen stays low, under chords and fast ARPs.
- [ ] **USB audio both ways, and MIDI with a DAW**. Recording the FM-1 at full level; MIDI in and out.
- [ ] **USB host (GLO + SELECT)**. A controller with its own power, such as the Diosynth.
- [ ] **VIBE FM plugin**. If the Hub ships it with the release: mvane yard 0.20 runs in a DAW.

## The first five minutes

As a newcomer, with only the manual's box.

- [ ] **Follow the first-five-minutes box**. Each step does what it says, in order, on the device.
- [ ] **Two errands from the manual**. Pick any two (USB AUDIO, PHONES MAX, a recording into a slot): done from the manual alone.

## Install and upgrade (after the Hub)

Once the Hub has 0.20: the path most people take, over the last release. For later.

- [ ] **Install through the Hub over 0.17.1**. The Hub shows it as built from source (provenance); flashing completes; the screen shows 0.20.
- [ ] **Settings survive the upgrade**. Sound, KEY, SCALE, QUANT, PLAY mode, USB AUDIO, PHONES MAX, MPE OUT as they were.
- [ ] **0.17.1's recordings survive**. All slots there; each plays, loops, overdubs. Expected: no glide from the sounds' own GLIDE any more.
- [ ] **Your sounds, favourites and levels survive**. Your own sounds, favourites, factory sounds whose LEVEL you changed.
- [ ] **The page after updating**. Connect; download a take as MIDI and .mvt; send settings. The manual says SAVE once on the FM-1 after updating: check the page says so when it needs it.
- [ ] **A first start**. With settings erased: the defaults in the manual's first-five-minutes box; SAW at its measured level.
- [ ] **Install the file with M-Flasher**. The other common path: it backs up first, then installs mvane-yard-0.20.fwsc.
- [ ] **Back to 0.17.1 and up again (optional)**. If the Hub offers it: what 0.17.1 does with 0.20's settings and recordings; nothing lost on the way back up.

## Before the tag (at the desk)

CI, the release tests, the card's text, the notes: checked at the desk, nothing on the device.

- [ ] **CI green on main's commit**. The firmware workflow on the commit to be tagged.
- [ ] **tests/run_tests.sh passes**. The release builder runs this list, not CI's. program.txt was missing from it (added).
- [ ] **The Hub card says what 0.20 is**. app/fm1.toml description (at most 600 characters; now 583) and tagline: WINDCORE and TABLE are not mentioned. docs/media/card.png current.
- [ ] **The manual the Hub links is 0.20's**. docs/MANUAL.md on main: GLIDE, WINDCORE, TABLE, RHYTHM, Program Change sections present.
- [ ] **Release notes since 0.17.1**. A short human summary (0.18 rhythms, 0.19 Vane's sounds, 0.20 glide, Program Change, saving), not only GitHub's generated list.
- [ ] **The release is named 0.20**. After the tag: mvane-yard-0.20.fwsc, firmware.json and the .rfm1 on the release; the screen shows 0.20, not 0.20.N+commit.
