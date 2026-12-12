# mvane yard manual (0.20)

mvane yard is a performance firmware for the M-VAVE FM-1, on [The Firmware Hub](https://thefirmwarehub.com/). Play
notes or chords from any pitch-class set (all 4096: the familiar scales, and sets
no one calls a scale), through YARD (mvane yard's own synth, 16 sounds), WINDCORE (Vane's reed model, 5 sounds) or Clipper's 337 factory
sounds, with MPE and breath, while a recorder keeps everything you play: keep a phrase after the fact, loop it,
overdub it, move it to another key or scale, save it in one of eight slots, take it to your computer as MIDI.

![mvane yard's controls: the panel, the knob pages, the layers, errands](media/panel-map.svg)

The knob pages and layers as an accessible table: [the cheat sheet](https://enkerli.github.io/mvane-yard/cheatsheet.html)
(also on [the page](https://enkerli.github.io/mvane-yard/#controls)); tasks to learn or test the panel, their answers
hidden: [try it](https://enkerli.github.io/mvane-yard/tasks.html).

## Install

From The Firmware Hub (Install, in Chrome or Edge), or with **M-Flasher**: install `mvane-yard-X.Y.fwsc`. Back up
the firmware you have first (M-Flasher does it before it installs). Your settings, sounds and recordings stay across
updates. The same firmware plays in **VIBE FM VST** (the plugin) two ways: converted by the Hub (`mvane yard`), or
native (`mvane yard native`, below).

## The first five minutes

- **It starts** in CHORDS, key C, MAJOR (2741), QUANT BASIC, the sound SAW, POLY; chords of five voices and a bass,
  OPEN; the qualities bank with **M7** latched; MPE OUT on, BEND 48, USB AUDIO FULL, PHONES MAX 100%; the ARP off
  (UP, 1/16, 50%, one octave, 120 BPM); recording slot 1, LOOP off.
- **The first white key, F3, is the key's tonic**; the white keys climb the scale's degrees from there.
- **Chords that follow the scale**: a quality (a black key) is the same whatever the scale, so in MINOR the M7
  latched still plays major sevenths. For chords from the scale, set QUANT to FULL (PLAY page, K1), or EDIT's BANK to
  SCALE; or latch the minor qualities (m7).
- **Pick the slot before you keep a recording**: changing slots with a recording not saved warns (NOT SAVED, AGAIN:
  LEAVE IT) and a second turn leaves it unsaved; what you played is still in the history, so REC can keep it again.
- **SAVE** keeps the settings as they are now; without it, a restart brings back the last ones saved.

## Exploring scales

mvane yard plays any scale that fits in the twelve notes of an octave, not only the familiar ones, so it can be a
way to explore scales: dial one, hear it, change it, hear the difference. Three parts of the firmware do this
together: the scale's number, the SEL layer that dials it, and the ARP's SCALE mode.

**A scale is a number.** Think of the twelve notes from the key up as twelve switches, each with a value: the key
note 1, the next semitone 2, then 4, 8, 16, and so on, doubling up to 2048 for the major seventh. Add up the values
of the notes that are on and you have the scale's number. C major is 2741 (1 + 4 + 16 + 32 + 128 + 512 + 2048).
Change one note and the number changes by that note's value: take away the E (16) and put in the E flat (8), and
2741 becomes 2733, the melodic minor. Music theory calls these numbers pitch-class sets, and there are 4096 of them.
mvane yard always keeps the key note, so 2048 of them sound different (an even number plays as the next odd one).

**Dialling one: the SEL layer.** Hold SEL, or tap it to leave it open. The four knobs are the number's four digits:
K1 the thousands (0 to 4), K2 the hundreds, K3 the tens, K4 the units. The scale changes as you turn. The screen
shows the number, the twelve notes as squares from the key (lit: in the scale), and a name when the set has one
(about 60 are known, among them HIRAJOSHI 397, PERSIAN 2419 and Messiaen's modes). SELECT steps through the named
list instead, and SAVE keeps the number in your own list (up to 16), which the PLAY page's SCALE knob reaches after
the named scales.

Choosing a scale by its decimal digits is a strange way to do it, and a useful one. The digits do not line up with
the notes, so a knob does not add or remove one particular note. A turn of K4 often changes only the notes just
above the key, and a turn of K2 or K1 lands on a rather different set. That makes it a way to wander through sets
you would not have thought to pick, with the name on the screen when you land on a known one.

**Hearing it.**

- **CHORDS** (QUANT BASIC, the default): the white keys are the scale's degrees. A five-note scale has five degrees
  to the octave, a nine-note one nine. The qualities on the black keys stay what they are; with QUANT FULL they
  follow the scale too, which is where an unusual set shows its colour in harmony.
- **NOTES** (QUANT BASIC or FULL): each key snaps to the nearest note of the scale, so the keyboard plays that scale
  and nothing else.
- **The ARP's SCALE mode** (the ARP layer, K1 MODE, the last of the modes): hold a note and the arpeggiator plays
  random notes of the scale, from that note up OCTAVES octaves, never the same one twice in a row. This is an
  unusual mode for an arpeggiator: it does not go through the notes you hold, it improvises on the scale above the
  lowest of them. Leave it running and turn SEL's knobs: each new number is heard at once, as a line, without your
  choosing its notes. RATE, GATE, OCTAVES, RHYTHM and FEEL shape it as they shape the other modes.
- **A recording** plays in the scale set now: loop a phrase played in MAJOR and dial other numbers while it plays;
  each note moves to the same degree of the new scale.

**Where the numbers come from.** The same numbering runs through the [Music Suite](https://github.com/Enkerli/music-suite)'s
tools ([docs/CONTEXT.md](CONTEXT.md)), and [Ian Ring's list](https://ianring.com/musictheory/scales/) describes all
4096 sets by the same numbers: their names, their modes, which of them are scales in the usual sense. The page's
scale editor ticks notes and shows the number, or the other way round. The reference is under
[Scales: pitch-class sets](#scales-pitch-class-sets) below.

## The panel in three ideas

1. **Two knob pages.** K1 to K4 are either the **PLAY** page (QUANT, KEY, SCALE, GLIDE) or the **SOUND** page (the
   sound's four main values). **HOME** switches them; HOME is lit on SOUND. The screen names the four knobs above
   them, always.
2. **Layers.** FX, SEL, ENV, EDIT, GLO, SEQ and ARP each change what K1 to K4 and SELECT do. **Hold** the button and turn
   (let go: back), or **tap** it to leave the layer open and tap it again to close it. The screen names the open
   layer. **EDIT, GLO and SEQ follow the page**: on PLAY, EDIT is the CHORD layer, GLO the SETTINGS and SEQ the
   RECORDINGS; on SOUND, EDIT is the sound's editing, GLO is MORE and SEQ is TUNING. With EDIT or GLO open, HOME flips
   it to its other half; an open SEQ closes instead (tap it again on the other page).
3. **SELECT moves through what the layer lists**: on the pages, the sound families; in a layer, its list (the chord
   type, the slot, the scale, the next page).

**A sound's three layers** (0.17), the same for every sound, whatever its engine (the screen names the engine on
each): **EDIT** on the SOUND page, the engine's own values; **ENV**, the envelope; **FX**, the effects. SAVE in any of
them keeps the sound; SAVE held a moment keeps it as a favourite too. LFO is the RHYTHM layer (0.18).

## Errands

| To | Do |
| --- | --- |
| Play with a wind controller (POLY+BREATH) | On the PLAY page (HOME unlit): tap GLO, turn K1 to POLY+BR (or MONO+BR), tap GLO |
| Record the FM-1 into the computer at full level | PLAY page: tap GLO, turn K2 to FULL (MASTER: it follows the volume), tap GLO |
| Make the headphones quieter at the top | HOME to SOUND (lit): tap GLO (MORE), turn K1 (PHONES MAX), tap GLO |
| Make it louder in headphones | HOME to SOUND: tap GLO (MORE), turn K3 (LOUD) to +3 DB or +6 DB, tap GLO |
| Host a USB MIDI device (a Diosynth) | GLO, turn SELECT right; left: back to the computer (see USB) |
| Use a scale by its number | Tap SEL, set the digits with K1 to K4 (2741 C major, 1723 PCO); SAVE keeps it in your list; tap SEL |
| Keep what you just played | Tap REC: the last phrase (hold REC: the whole history); PLAY to hear it, PLAY to stop; SAVE into the slot |
| Loop and overdub | On the PLAY page (HOME unlit): tap SEQ, K2 LOOP ON, tap SEQ; PLAY; tap REC: overdub from now (the pass whole at its end: a layer); tap REC again: stop at the pass's end; hold REC: undo the last |
| Another slot | PLAY page: tap SEQ, turn SELECT (or K1), tap SEQ |
| Hear a line you played as a sax section, a barbershop quartet or a choir | Record chords and a line over them (play both, or loop the chords and overdub the line); on the PLAY page, tap SEQ, K3 SECTION (SOLI, QUARTET, CHOIR); PLAY; K4 VERSION 1 to 3 as it plays; SAVE keeps the one you hear (see The arranger) |
| Edit a sound and keep it | HOME to SOUND, tap EDIT, turn (SELECT: the next page), SAVE, tap EDIT; the envelope: tap ENV; the effects: tap FX |
| Mark a sound a favourite | With EDIT (SOUND page), ENV or FX open, hold SAVE a moment: FAVOURITE; it is first on PRESETS, in FAVOURITES (again: no longer one) |
| Softer contrast in the ARP | Tap ARP, SELECT (the second page), K3 VELO down (EVEN: all alike), K4 FEEL (accents), tap ARP |
| The same effects on every sound, the factory ones too | On a Clipper sound with the CHORUS, REVERB, SPACE and ROOM you want: tap FX, SELECT (page 2), K3 HOUSE right, tap FX (left: off) |
| The same effects on all your sounds | The page's Your sounds: CHORUS, REVERB, SPACE ..., Apply, Send to the FM-1 (or `tools/yard.py sounds --fx "CHO=4,REV=8,SPACE=12"`) |
| Everything off | OCT- and OCT+ together |

## The screen

| Where | What |
| --- | --- |
| Top left | NOTES or CHORDS (ARP or ARP LATCH beside it while the arpeggiator runs; USB HOST, lit, while the port hosts a device); for a moment after you change something, what changed |
| Top right | The sound |
| Middle (CHORDS) | The chord sounding (or the last one, dimmed); below: key, scale, chord type (IN SCALE on QUANT FULL: the quality bent to the scale), voicing, voices + BASS, the pitch-class set's number, HOLD |
| Middle (NOTES) | The notes held |
| Knob row | What K1 to K4 do now, the one you turn lit, with its value |
| A layer open | Its name, its four knobs, and what SELECT does |
| HISTORY | How much playing the history holds, % FULL; ASLEEP once you stop playing; FULL: SAVE when it has reached a recording not yet saved |
| RECORDING n/8 | The recording in the slot, its length; PLAYING, LOOPING, OVERDUB n, NOT SAVED |
| Bottom | CPU (x2 while the second core renders half the voices), XR (missed audio deadlines: should stay 0; with n SW near a change of sound, n FL near a flash write), PK and SW (the worst block since the last change of sound, and in the second after it, in % of a block's time), Q (events lost and repaired), the sound's cost (EZ, HRD), HOST, the play mode (MONO SOUND: a mono sound under POLY) |

## Controls

### The knob pages (HOME switches them)

| Page | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| **PLAY** (as Coral Flower's) | QUANT (OFF, BASIC, FULL) | KEY | SCALE (the named list) | GLIDE |
| **SOUND**, a YARD sound | TONE | ATTACK | DECAY | RELEASE |
| **SOUND**, a Clipper sound | BRITE | TIMBR | MOTN | SPACE (Clipper's four macros) |

On both pages SELECT goes to the next family's first sound. Every turn on these pages is recorded with what you play
(CC 5, 16 to 19, 72 to 75), so a recording replays it.

### The layers (hold the button and turn; or tap it open, tap it closed)

| Layer | K1 | K2 | K3 | K4 | SELECT |
| --- | --- | --- | --- | --- | --- |
| **GLO** on the PLAY page: SETTINGS | PLAY (POLY, MONO, POLY+BR, MONO+BR) | USB AUDIO (MASTER: at the volume; FULL: full level) | MPE OUT (ON, OFF) | BEND (2, 12, 24, 48, 96: MPE OUT's bend range, below) | the USB port: right, host to a MIDI device; left, a computer |
| **GLO** on the SOUND page: MORE | PHONES MAX (100% to 10%) | SPREAD (a chord's glide, voice by voice: OFF, 100% to 400%) | LOUD (OFF, +3 DB, +6 DB: the output's compressor) | POLY COMP (0.17.2: OFF, HALF, FULL) | |
| **EDIT** on the PLAY page: CHORD | VOICING (CLOSE, OPEN, WIDE, PAIRS) | VOICES (3 to 6) | BASS (ON, OFF) | BANK (QUALITY, SCALE) | the chord type |
| **EDIT** on the SOUND page, a YARD sound (four pages) | DETUNE / WAVE / ONSET / TABLE | SUB / PW / ONSET LVL / MORPH | RES / NOISE / LEVEL / MORPH BY | PLUCK / FILTER / - / - | the next page; SAVE keeps the sound |
| **EDIT** on the SOUND page, a WINDCORE sound (four pages) | MOUTH / REED / CHIFF / ONSET | MOUTH STR / BODY / BLOOM / ONSET LVL | EMBOUCHURE / BELL / VIBRATO / LEVEL | AIR / RESPONSE / HORNS / - | the next page; SAVE keeps the sound |
| **EDIT** on the SOUND page, a Clipper sound (three pages) | its engine's values 1 / 5 / - | 2 / 6 / - | 3 / 7 / LEVEL (0.17.1) | 4 / 8 / - | the next page; SAVE keeps the sound |
| **ENV** (0.17), every sound | ATTACK | DECAY | SUSTAIN (YARD: PLUCK) | RELEASE | SAVE keeps the sound |
| **FX**, a Clipper sound (two pages, 0.17) | DRIVE / SPACE | CHORUS / ROOM (the reverb's model) | DELAY / HOUSE (right: this sound's effects under every sound; left: off) | REVERB / - (sends; CC 12, 93, 94, 91; SPACE 19) | the other page; SAVE keeps the sound |
| **FX**, a YARD or WINDCORE sound (0.20, for now) | CHORUS | REVERB | SPACE | ROOM | HOUSE on, off (the house effects themselves, every sound's) |
| **SEL**: SCALE | thousands (0 to 4) | hundreds | tens | units (at most 4095) | the named list, then yours; SAVE keeps the number in your list |
| **SEQ** on the PLAY page: RECORDINGS | SLOT (1 to 8) | LOOP (OFF, ON) | SECTION (0.21: OFF, SOLI, QUARTET, CHOIR) | VERSION (1 to 3) | the slot |
| **SEQ** on the SOUND page: TUNING (0.21) | TUNING (EQUAL; JUST, 7/4 ALL; JUST, 7/4 DOM; JUST, NO 7/4) | - | - | - | TUNING |
| **ARP** (PLAY while ARP is lit: the ARP on, off) | MODE / TEMPO / SOURCE | RATE / LATCH / RHYTHM | GATE / VELO / ROTATE | OCTAVES / FEEL / ONSETS | the next page (three) |
| **LFO**: RHYTHM, STEPS (0.18; six pages) | STEPS 1-4 (a hex digit: beat 1) | STEPS 5-8 (beat 2) | STEPS 9-12 (beat 3) | STEPS 13-16 (beat 4) | the next page (left: the one before); SAVE keeps the rhythm in your list |
| **LFO**: EUCLID | ONSETS | STEPS (1 to 64) | ROTATE | | the next page |
| **LFO**: BARLOW | ONSETS | STEPS (1 to 64) | WOLRAB (OFF, ON) | | the next page |
| **LFO**: MORSE | WORD (SOS, CQ, OM ... RUMBA) | SHORT (1 to 8 steps) | LONG (1 to 8 steps) | | the next page |
| **LFO**: AKSAK | PART 1 (EMPTY, SHORT, SHORT SHORT, LONG, LONG SHORT, SHORT LONG, LONG LONG) | PART 2 | PART 3 | PART 4 | the next page |
| **LFO**: SHAPE (any rhythm) | SHORT (the short gaps, in steps; AS WRITTEN) | LONG (the long gaps) | ROT BY (a turn each loop; OFF) | ONS TO (an onset each loop toward it; OFF) | the next page |

### Buttons and encoders

| Control | Does |
| --- | --- |
| **MASTER** | The volume (PHONES MAX sets its top for the headphones and speaker) |
| **ALGORITHM** | NOTES (left) / CHORDS (right) |
| **PRESETS** | The sound, by family; in each, YARD's first, then yours, then Clipper's (a fast turn: the next family) |
| **SELECT** | What the layer lists (above); on the pages, the next or previous family's first sound |
| **HOME** | The PLAY page / the SOUND page (lit); with GLO or EDIT open, their other half |
| **OCT- / OCT+** | The octave (-2 to +2); both together: panic, everything off |
| **REC** | Tap: keep the last phrase (everything since the last 3 s of silence). Hold: keep the whole history. While a recording loops: tap, overdub from now (again: stop at the pass's end); hold, undo the last layer |
| **PLAY** | Play / stop the recording. While ARP is lit (its layer open or held, or the arpeggiator running): the arpeggiator on, off; with SEQ's open or held as well: both together |
| **SAVE** | The settings, and a recording not yet saved into its slot (playing: at its end); the screen says what it kept. A recording also saves itself once you rest (nothing playing, 4 s without a note), since a flash write pauses the sound. With SEL open: the scale into your list. With EDIT on the SOUND page, ENV or FX open: the sound (held a moment: as a favourite too, or no longer one) |
| **ARP** | Its layer, as the others; lit while open or running (PLAY then: the arpeggiator on, off) |
| **FX, SEL, ENV, EDIT, GLO, SEQ, ARP** | Their layers (above) |
| **LFO** | The RHYTHM layer (0.18), as the other layers: STEPS, EUCLID, BARLOW, MORSE and AKSAK make a rhythm of its own; SHAPE shapes any rhythm; SAVE in it keeps the rhythm playing in your list (14) |

## Playing

### The keys

- **White keys**: in NOTES, notes from F3 (OCT moves them); in CHORDS, the scale's degrees, climbing the keyboard
  (higher keys are voiced higher).
- **Velocity** on every key. **Pressure** on the 20 keys from F3 to C5, each its own: how much harder you press than
  the key rests (not where your finger sits: the keys have no Y axis). The top row, C#5 to G5, has velocity only. In
  NOTES, with MPE OUT on, each note goes out on its own MPE channel with its own pressure (so a DAW or an MPE synth
  hears each note's pressure apart); in CHORDS, the chord key's pressure goes to channel 1 and moves every voice.
- **BEND** (GLO on PLAY, K4: 2, 12, 24, 48, 96; 48 at first): the bend range MPE OUT tells the synth on the output
  (MPE's members, RPN 0), so its glides land where the FM-1's do. 2 is the usual range outside MPE (0.20); a glide
  wider than BEND starts there on the output. Inside, the FM-1's own sounds glide the whole way whatever BEND is.
  MIDI in: channel 1's bend is read at 2 semitones, a member channel's at 48 (MPE's defaults), and channel 1's
  keeps its 2 semitones when an overdub moves it to a channel of its own.
- **Black keys**: in NOTES, notes; in CHORDS, the chord's type (below). F#5 is HOLD in CHORDS.

### GLIDE: legato glides, detached does not (0.20)

GLIDE (the PLAY page, K4) is one glide for every sound and every mode: a note glides when it comes in **legato**,
while what it follows is still sounding, and starts fresh when it is **detached**. GLIDE sets how long (OFF: none).

- **CHORDS**: a chord played while the last still sounds glides from it, voice by voice (voice leading, below); a
  chord after the last was let go starts fresh. With **HOLD**, every chord follows one still sounding: each glides.
- **NOTES, poly**: a key pressed while others are held glides from the nearest of them (a chord of keys pressed over
  another glides voice by voice). A key held less than 40 ms is not glided from, so a chord struck at once does not
  glide into itself.
- **NOTES, mono** (PLAY's MONO, or a mono sound): a key pressed while others are held glides from the latest.
- **ARP**: a step glides from the one before when that one still sounds: GATE 100%. At lower GATE the steps are
  detached and do not glide. CHORD mode's steps are chords: they do not glide.

It works the same on YARD, WINDCORE and Clipper's sounds: each new note starts bent to the note it follows and eases
back (its own pitch bend, on its own channel, which every engine follows). The sounds' own glide is off, since it
glided only some sounds, in some modes. A recording keeps the glides as they sounded. With MPE OUT on, an MPE synth
on the output glides alike; with MPE OUT off the output is one channel, and the glides stay inside.

MIDI in plays without glide: its notes come as they are (an MPE controller's own bends still move them), and CC 5
(glide time) on channel 1 is left out. A recording made before 0.20 plays with the glides it recorded (MPE glide's,
with SPREAD up), not with the sounds' own glide it had then.

### CHORDS

- **Black keys** pick the chord type and stay latched (lit). A chord sounding takes the new type at once.
  - **Combine** (as Coral Flower): press black keys together, and they latch together. In the qualities bank they
    merge: the third held most wins (on a tie, the last pressed), a quality with the other third is left out, the
    added degrees join, and a sus with a third adds its 2nd or 4th: M6 + M9 is 6/9, M7 + S4 is maj7 add4, S2 + S4 is
    sus2 add4. The screen shows them as M6+M9. (In the scale bank the last one pressed counts.)
  - **Single notes**: tap the only latched key again, and it unlatches; the white keys then play the degree's root
    alone (NOTE on screen). Latch a quality while a note sounds, and it opens into the chord, its voices gliding from
    the note.
  - **The qualities bank** (the default, Coral Flower's top row): **M6 M7 M9 S2 S4 m6 m7 m9 M m**, on the white
    key's root whatever the scale says.
  - **The scale bank** (EDIT's BANK: SCALE): **STACK** (thirds of the scale: 7th, 9th, then 13th and 11th), **7**,
    **TRIAD**, **ADD9**, **SUS**, **6/9**, **QUARTAL**, **11** (no third), **FIFTHS**, **V/** (the degree's
    dominant).
- **F#5 is HOLD**: a chord keeps sounding after you let its key go; the next white key changes it; HOLD again stops
  it. A held chord follows a change of sound.
- Every chord has a separate **bass** (EDIT: BASS) and 3 to 6 **upper voices** (EDIT: VOICES).
- **Voice leading**: each chord is voiced from the one before, so the voices move as little as they can; notes the
  two chords share are held, the moving voices glide (GLIDE sets how long).
- **Voicings** (EDIT: VOICING): CLOSE (within about an octave), OPEN (drop-2-like), WIDE (every gap a fourth or
  more), PAIRS (the 3rd and 7th low, the root and 5th above: two pairs of fifths; more voices on top).
- **SPREAD** (GLO on SOUND): each moving voice glides in its own time, the lowest in GLIDE's, the highest up to four
  times longer, so a change of chord blooms rather than moving as a block. SPREAD OFF: the voices together.

### QUANT (to the scale, not in time; as Coral Flower's)

- **OFF**: CHORDS: the white keys are roots a semitone apart, the tonic on the fifth key. NOTES: as printed.
- **BASIC** (the default): CHORDS: the white keys are the scale's degrees. NOTES: each key snaps to the nearest tone
  of the scale (down on a tie: C# to C in C major).
- **FULL**: as BASIC, and each tone of a fixed quality snaps to the scale too (the chords become diatonic), and so do
  the notes coming in over MIDI (USB, TRS, a hosted device). A note's release finds the note it became, even after the
  scale or QUANT has changed.

### Scales: pitch-class sets

**A scale is a number**, 0 to 4095, as in the Music Suite: each of the twelve semitones above the key is a bit (the
key 1, a semitone up 2, a whole tone up 4 ... the major seventh 2048), and the scale is their sum. C major is 2741
(1 + 4 + 16 + 32 + 128 + 512 + 2048), the minor 1453, the whole-tone scale 1365, the chromatic 4095. The key is
always in: an even number plays as the next odd one. SEL's layer shows the number, its name when it has one, and the
twelve semitones from the key (the key lit). It is saved with the settings.

**The named list**, on the PLAY page's SCALE and on SEL's SELECT, bright to dark: LYDIAN, MAJOR (the default),
MIXOLYDIAN, DORIAN, MINOR, PHRYGIAN, LOCRIAN; MAJ PENTA, SUS PENTA, MIN PENTA; MAJ BLUES, MIN BLUES; MEL MIN, HARM
MIN; WHOLE TONE, OCT H-W, OCT W-H, AUGMENTED; PCO (1723) and NOODLING (1267); CHROMATIC. Then **your own** (up to 16):
on SEL's layer, set a number and SAVE. The page names, renumbers and removes them; one without a name shows as its
number.

**Known names**: dial a number and the screen names it when it is a known scale, listed or not (HIRAJOSHI 397,
PERSIAN 2419, the bebop scales, Messiaen's modes ...: about 60). Every set, all 4096, is on
[Ian Ring's list](https://ianring.com/musictheory/scales/), by the same numbers. Only some of them are scales:
2048 contain the key note (mvane yard always adds it), and of those 1490 have no gap wider than a major third,
Ian Ring's rule for a scale. The others work too: chords and runs from a set with wide gaps. The page's scale editor: tick a
scale's notes, pick a known scale, or type its number.

### ARP

**ARP is a layer like the others**: hold it, or tap it open (tap again to close). **PLAY turns the arpeggiator on
and off while ARP is engaged**: its layer open or held, or the arpeggiator running (the ARP button lit, even with its
layer closed). The screen says ARP, or ARP LATCH; ARP and PLAY light while it runs. With SEQ's layer open or held as
well, PLAY starts the arpeggiator and the recording together, and stops both if either runs. A chord that sounds (its
key held, or HOLD) goes into the arpeggiator when it starts, and sounds again as a chord when it stops; so do the
keys held in NOTES. Changing the sound while it runs keeps its notes. The layer's knobs: MODE (UP, DOWN,
UP-DOWN, DOWN-UP, UP+DOWN, RANDOM, AS PLAYED, CHORD, SCALE), RATE (1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32), GATE (5% to 100%),
OCTAVES (1 to 4); SELECT: TEMPO (40 to 240 BPM), LATCH, **VELO** and **FEEL** (0.17). VELO is how much of each
note's velocity contrast the steps keep, against the mean of the notes held: 40% by default, so a key barely touched
under a loud chord is softer, not near silent (AS PLAYED at 100%, EVEN at 0%: all at the mean); no step goes under
32. FEEL (30% by default; OFF to 100%) accents each beat's first step, a little less the half beat, and adds a
little randomness, as a hand would. It plays what would sound, a step at a time: in NOTES the
keys you hold, in CHORDS the chord's voices (the bass too), and the notes coming in over MIDI. UP-DOWN and DOWN-UP
turn at the ends without repeating them, UP+DOWN repeats them, RANDOM never plays the same twice in a row, CHORD plays
them all together (a comping rhythm), **SCALE** (0.16) plays a random tone of the scale, from the lowest note held up
OCTAVES octaves, never the same twice in a row (weights by degree, the root most, are on the roadmap). Each note goes out on its key's channel at its velocity, so that key's pressure
shapes it (its velocity through VELO and FEEL). **LATCH** keeps the notes after you let go; a new press after letting go of everything starts a new set.
**SOURCE** (0.17.1, the layer's third page, K1) is what the ARP takes in. **LIVE** (the default, as before): the
keys, the chords and MIDI in; a recording keeps what the ARP played and plays as it was. **TAKE**: the recording
playing (its notes as they play now, in the key and scale set while it loops), the live playing direct beside it.
**BOTH**: the two together. ARP open, SEQ held, PLAY starts the recording and the ARP together. Turning the ARP on
or off, or changing SOURCE, while a recording plays moves its sounding notes into the ARP or back to the synth at
once; when the recording stops, its notes leave the ARP (LATCH too). Only the steps from live notes are recorded: an
overdub under TAKE keeps the recording's own notes and what you add, not the arpeggio, so it is arpeggiated afresh
as it plays (and a note you overdub joins it on the next pass). Its settings are kept with SAVE;
ON and LATCH are not (it starts off).

**RHYTHM** (0.18, the third page, K2, beside SOURCE): which of the ARP's steps play. The step is still RATE, so at
1/16 an eight-step pattern is half a bar. An onset plays the next note (or the chord, in CHORD); a rest plays nothing
and lets the last note ring, and GATE is then a share of the time to the next onset, so a pattern's long notes are
long. Accents lift a step's velocity halfway to 127; they count onsets, carrying on across loops, so ACCENT 3 IN 8
moves its accent round the bar. On that page the screen shows the pattern: X an onset, > accented, . a rest. The
rhythms are written in UPI, the notation of Serpe, the suite's rhythm explorer (leftmost the first step):

| RHYTHM | UPI | What it is |
|---|---|---|
| EVEN | | every step (as before 0.18) |
| TRESILLO | `E(3,8)` | `X..X..X.` |
| CINQUILLO | `E(5,8)` | `X.XX.XX.` |
| SON CLAVE | `[0,3,6,10,12]:16` | the 3-2 son clave |
| RUMBA CLAVE | `[0,3,7,10,12]:16` | the 3-2 rumba clave |
| BOSSA | `[0,3,6,10,13]:16` | the bossa nova clave |
| BEMBE | `E(7,12)` | the bembé bell, in twelve |
| E 5 OF 16, E 7 OF 16, E 9 OF 16 | `E(5,16)` ... | Euclidean, over a bar of sixteenths |
| SHIKO | `[0,4,6,10,12]:16` | the shiko clave (Toussaint's six: son, rumba, bossa, shiko ...) |
| AKSAK 2+2+3, AKSAK 2+2+2+3 | `A(2,2,3)`, `A(2,2,2,3)` | sevens and nines, as in Balkan and Turkish meters |
| 3 OVER 4 | `P(3,0)+P(4,0)` | three against four, in twelve |
| ACCENT 3 IN 8 | `{100}11111111` | every step, every third accented |
| ACCENT 5 IN 16 | `{10000}E(12,16)` | twelve of sixteen, every fifth accented |
| SHUFFLE | `101` | long, short (best at 1/8T) |
| SOS | `M:sos` | Morse, for fun |

**ROTATE** (K3) and **ONSETS** (K4), beside RHYTHM, change any of them, whatever it is written in:
- **ROTATE** turns the pattern by steps: at 1, the tresillo `X..X..X.` becomes `.X..X..X`.
- **ONSETS** thins it or fills it, by how strong each step is in its bar (Barlow's indispensability, as in Serpe).
  Fewer onsets: the weakest go first, the downbeat last. More: the strongest rests fill first. The tresillo at five
  keeps its three and adds the two strongest places.
- **Order:** ONSETS acts first, then ROTATE, and the screen shows the result as you turn. A new RHYTHM starts as
  written.

RHYTHM, ROTATE and ONSETS are kept with SAVE. **On the downbeat** (0.18): while the ARP plays, a change of rhythm
or of any of its values shows on the screen at once and is heard from the pattern's next start, so a switch stays in
time; with nothing playing it is at once.

**The RHYTHM layer** (0.18): **LFO**, held or tapped open like the other layers. SELECT moves through its six pages:
five ways to make a rhythm of its own, then SHAPE. Turning a knob on a way's page makes RHYTHM that way's rhythm (the
one after the firmware's 18 in the list), as UPI text, so everything below applies to it, and SAVE keeps it.
- **STEPS** (hex): K1 to K4 are four hex digits, `0xDADA` to start, so 16 steps written as UPI writes them. Each digit
  is a beat of four sixteenths (K1 the first beat; within it, its lowest bit the first sixteenth). It starts from the
  rhythm playing when that fits 16 steps.
- **EUCLID**: K1 ONSETS, K2 STEPS (1 to 64), K3 ROTATE: `E(5,13,2)`.
- **BARLOW**: K1 ONSETS, K2 STEPS, K3 WOLRAB: `B(5,16)`, the onsets placed by Barlow's indispensability from the
  downbeat, or `W(5,16)`, the other way round (the weakest first). Barlow and Euclid agree on twos and fours and part
  on odd and prime lengths.
- **MORSE**: K1 a word (SOS, CQ, OM, PI, DUB, SON, JAZZ, FUNK, SOUL, SAMBA, SALSA, TANGO, BLUES, RUMBA), K2 SHORT and
  K3 LONG in steps (1 to 8): `D:1,2 SOS`.
- **AKSAK**: K1 to K4 are four parts, each empty, short, short-short, long, long-short, short-long or long-long. An
  empty part lengthens the part before it (its last short becomes long; a long gains a rest); empty parts at the end
  do nothing. Short / long-short / empty / empty is `.-.` (2 3 2); short / empty / long-short / empty is `--.` (3 3 2,
  the tresillo). Written `D:2,3` and the dots and dashes; SHAPE's SHORT and LONG then re-weight it (`..-` at 3 and 4:
  3 3 4).
- **SHAPE**, the last page: **SHORT** and **LONG**: a pattern's gaps from one onset to the next are short (the shortest) or long (the
  others); these set their lengths in steps, on any rhythm (AS WRITTEN: as they are). AKSAK 2+2+3 at 3 and 4 is
  3 3 4; at 4 and 3 it is 4 4 3, long shorter than short. They act first, then ONSETS and ROTATE.
- **ROT BY** and **ONS TO**: progressive, as in Serpe. Each loop the rhythm turns ROT BY steps more; or moves one
  onset toward ONS TO and starts again from the rhythm as shaped once it gets there. Onsets come and go the way the
  rhythm was made: a Euclidean one by Euclid, a Barlow one by Barlow, Wolrab's by Wolrab; anything else (hex, a
  clave, Morse) by Barlow's ranking. Your own rhythms can also be written that way: `E(3,8)%1` turns a step a loop,
  `E(1,8)>8` grows an onset a loop by Euclid, `E(1,8)B>8` by Barlow (a letter before `>` chooses: B W E D).
- **SAVE**, with the layer open: the rhythm playing, with all its values, kept in **your list** (up to 14, in the
  settings: RHYTHM lists them after STEPS). Choosing one of yours brings its values back; SAVE on it again keeps
  its new values in its place; the same rhythm and values kept twice: the one already there is chosen.

**On the page** (Your rhythms): your fourteen, named, typed or changed in the same notation, each with its steps as
the FM-1 will play them (each loop, when it moves), and checked as the FM-1 reads it: what it can't play (random,
Barlow's `B()`, `;N`, `LS()`, `*N`) is refused there, with why. Send writes them into the settings file; the rest of
the settings stay as they are. The page needs the settings in 0.18's form: SAVE once on the FM-1 after updating.

### MPE, wind controllers, MIDI in

- **MIDI in** (USB or the TRS jack) plays the sound with MPE: per-note pitch bend (the range from RPN 0, 48 by default
  on member channels), slide (CC 74 on a member channel, centred on 64), channel and poly pressure. mvane yard sends
  an MPE configuration message when a computer connects.
- **Program Change** (0.20) picks a sound. Without Bank Select (or with CC0 at 0), it counts places on PRESETS' list:
  program 0 is the first sound, and CC32 adds 128 for each step (CC32 1, program 4: the 133rd). With CC0 at 1 to 4,
  it names a sound the way the recordings' MIDI files do (below), so it finds the same sound even after your
  favourites have moved the list.
- **Breath** (GLO, K1: POLY+BR or MONO+BR): CC 2 or CC 11 from a wind controller sets the level and the brightness;
  notes are silent until you blow (tried with a Diosynth). Each channel's breath is its own; the panel's keys follow
  the latest from any. POLY+BR plays the sound's voices, MONO+BR one, legato.
- **While a recording plays**, MIDI in moves out of its way: what comes in on channel 1 or on a channel the recording
  uses goes to a member channel it does not use, the highest free first, so each overdub from a one-channel
  controller lands on a channel of its own.
- **MONO** is legato: a note played over a held one moves to it without restarting the envelope (gliding, from the
  panel's keys: GLIDE above); letting it go returns to the note still held.

## Sounds

PRESETS steps through the sounds in families, by how each behaves; in each family YARD's come first, then your own, then Clipper's (the full list:
[SOUNDS.md](SOUNDS.md)). With the same MIDI they all play at about the same loudness, 8 dB louder than 0.15 (0.16):
if the headphones distort at the top of MASTER, lower PHONES MAX (GLO on the SOUND page).

**POLY COMP** (0.17.2; GLO on the SOUND page, K4): chords eased down by how many notes are held, so single notes
(an ARP's steps) and chords come out nearer each other at one MASTER: N notes at N^-0.25 (HALF: five notes -3.5 dB)
or N^-0.5 (FULL: five notes -7 dB, about what five notes add over one). A single note, a mono sound: untouched. It
follows the number of notes held, never the level: velocity, pressure, breath and the envelopes answer as before. Down
at once when notes are added, back up only as the ones let go die away (a chord's tails never swell). On the FM-1's
headphone output, which distorts on loud chords well before USB or a line input does (with a MiniFuse 2): FULL
leaves chords clean at a MASTER where the ARP is loud enough. OFF by default, kept with SAVE (in LOUD's byte);
natively, the DAW parameter Poly comp.

**LOUD** (GLO on the SOUND page, K3): a gentle compressor on the output, for headphones straight from the FM-1 (its
analog output is clean and flat into a line input, but weaker into headphones: measured against USB, 2026-11-24).
+3 DB brings a held chord up about 1 to 4 dB, +6 DB about 2 to 6, a loud chord sound already near the ceiling
hardly at all (0.17.1: the chord sounds now come louder from the calibration), the peaks staying under full scale; quiet
tails, reverbs and single notes come up most. It is on the render, so a USB recording has it too; OFF by default, kept with SAVE. Natively, the DAW
parameter Loud.

| Family | What | For |
| --- | --- | --- |
| **CHORDS EZ** | Sustained, polyphonic, light: YARD's SAW, PAD, ENSEMBLE, BRASS, HOLLOW, STACK; SAMPLE's pads, the WHEEL organs, PHASE's keys | Chords, with CPU to spare |
| **LEADS EZ** | Mono, sustained, light: YARD's LEAD, BASS, WIND, FLUTE, REED, OBOE, VIOLIN; most mono leads and basses | A wind controller |
| **WINDCORE** | Vane's reed model: HORN, DARK REED, BRIGHT REED, BREATHY, REED CHOIR, and yours made from them | Breath, MPE; heavy on the CPU |
| **HITS EZ** | Short, polyphonic, light: YARD's KEYS, PLUCK, CLAV; light plucks, bells, stabs | Stabs, hits, arpeggios |
| **CHORDS HRD**, **LEADS HRD**, **HITS HRD** | The same, heavier on the CPU | |
| **OTHER** | Mono and short, percussion, noises | |

**EZ** and **HRD** are the load on the FM-1 (a chord of six on its two cores: EZ about 40% or less), not the size of
the sound. A fast turn of PRESETS, or SELECT on the pages, goes to the next family's first sound. A mono sound shows
MONO when you pick it, and MONO SOUND on the bottom line under POLY: it plays one note of a chord.

### YARD

mvane yard's own synth, lighter on the CPU than any of Clipper's: an oscillator (WAVE: a band-limited SAW, a PULSE of
width PW, or a TRIANGLE), a second one detuned (DETUNE), a square two octaves down (SUB), noise (NOISE; with breath,
the breath's), through a filter that follows the note (TONE dark to bright, RES its resonance; FILTER: LOW 18 dB/oct,
BAND or HIGH 12 dB/oct); PLUCK lowers the sustain and opens the filter from five octaves up at each note, falling at
DECAY: one knob from a pad to a pluck. Pressure brightens and narrows the pulse, slide moves the cutoff, breath is the
level. 16 sounds: SAW, PAD, ENSEMBLE, KEYS, PLUCK, BRASS, HOLLOW, CLAV, STACK; LEAD, BASS, WIND, FLUTE, REED, OBOE,
VIOLIN (mono).

- **ONSET** (0.15): a short noise burst at the start of each note, Vane's ten synthesised attack transients (TONGUE,
  CLICK, CHIFF, KNOCK, PICK, BUZZ, PING, SQUEAK, SCRATCH, TICK), over the note whatever its envelope, so a slow pad
  still has its articulation; louder with the velocity; none on a legato note. ONSET LVL at full: about the note's own
  peak.
- **LEVEL** (0.16): the sound's own level, half a dB a turn, -12 to +12 dB. The factory sounds come measured to the
  same loudness (SAW 6 dB down, CLAV 9.5 up). A sound kept before 0.16 plays at 0 dB.
- **TABLE** (0.19, the fourth page): Vane's wavetables in place of WAVE's shape: OBOE, VIOLIN, STACK (Vane's
  Harmonic Stack), STRINGS, PLUCK, PERFECT (the Adventure Kid Waveforms, CC0); WAVE keeps the shape above. **MORPH**
  is where in the table (its frames, blended); **MORPH BY** lets each note's pressure, or the breath, move MORPH up,
  as Vane's Play does. DETUNE, SUB, NOISE, the filter and ONSET work over a table as over a wave. OBOE, VIOLIN and
  STACK are made this way.
- Every value is a CC on channel 1, recorded with what you play: TONE 74, ATTACK 73, DECAY 75, RELEASE 72, RES 71,
  DETUNE 20, SUB 21, PLUCK 22, WAVE 23, PW 24, NOISE 25, FILTER 26, ONSET 27, ONSET LVL 28, LEVEL 29, TABLE 30,
  MORPH 31, MORPH BY 85.
- A YARD sound brings its values; GLIDE stays the PLAY page's; the mono ones play one voice whatever PLAY says.

### WINDCORE

Vane's WindCore, an engine of its own: a physical model of a reed woodwind (a reed, a conical bore, tone holes, a
mouth), from Vane, the maintainer's synth. Its sounds are the WINDCORE family in PRESETS (after the EZ families); the
screen names the engine WINDCORE.

- **Horns:** up to four, each a note. Under POLY they play as voices, up to HORNS of them (a fifth note takes the
  oldest's horn); under MONO, one, legato (a step moves its key, as a finger does).
- **Blowing:** breath blows them (POLY+BR or MONO+BR); from the keys, the envelope (ATTACK, RELEASE) and the velocity
  do, and pressure blows harder. MPE bend bends each; ONSET plays over them.
- **The CPU:** each horn costs about a quarter of the FM-1's CPU (the first measure, with the horn's code from the
  flash; since, it runs from RAM). Two horns go on each core. HRD on the bottom line; lower HORNS if it stutters.
- **EDIT's four pages** (SELECT: the next), each value a CC on channel 1:

  | Page | K1 | K2 | K3 | K4 |
  | --- | --- | --- | --- | --- |
  | 1 PLAYER | MOUTH: the vowel (oo, ah, ee), CC 31 | MOUTH STR: how much, CC 85 | EMBOUCHURE: the lip on the reed, soft to pinched, CC 24 | AIR: breath noise, CC 25 |
  | 2 HORN | REED: its stiffness, CC 26 | BODY: the instrument's resonances, CC 71 | BELL: its brightness, CC 74 | RESPONSE: how quickly the tone opens with breath, CC 22 |
  | 3 HANDS, LIFE | CHIFF: the onset's breath, CC 21 | BLOOM: how slowly the tone follows the breath, CC 75 | VIBRATO, CC 20 | HORNS: 1 to 4, CC 23 |
  | 4 | ONSET | ONSET LVL | LEVEL | CORES: what the horns take on each core, % (a test of the split) |

  On the SOUND page the knobs are BELL, ATTACK, BLOOM, RELEASE; ENV's, ATTACK, BLOOM, RESPONSE, RELEASE.
- **Yours:** SAVE keeps a WINDCORE sound among yours, in the WINDCORE family. YARD's TABLE doesn't offer WINDCORE: it
  is an engine, not a table.
- Vane's other character controls (cone, chamber, tone holes, the life's wobble and drift, ...) stay at Vane's
  defaults for now.

### Clipper's sounds

337 of Clipper's factory sounds (WAVE left out for RAM; ACID, NOISE and LOFI out of the list), dry as Clipper ships
them. They answer MPE, pressure, the mod wheel, expression, sustain, breath and the usual CCs (71 resonance, 72
release, 73 attack, 74 cutoff, 75 decay, 5 glide, 16 to 19 the macros). A sound that pressure or slide left unchanged
as Clipper made it gets them routed when it loads (pressure to its tone and a little to its level, slide to its
tone). Each is trimmed (0.16) so that ordinary playing comes out at one loudness, the hardest playing limited 6 dB at
most (`make clp-trim`). Their own glide stays off: GLIDE is the legato glide, for every sound (above).

**LEVEL** (0.17.1), as YARD's: EDIT on the SOUND page, its third page, K3: the sound's own level over its measured
one, half a dB a turn, -18 to +11.5 dB, CC 29 (64: 0 dB; recorded, and a recording made on YARD sets it too). Each
sound loads at 0 dB; SAVE keeps it with the sound (a change named LEVEL, in half dB: LEVEL -6 is -3 dB; back to 0 dB,
the change goes). It is apart from the factory trim, so the trims can be measured again without losing it, and it
changes only the level: velocity, pressure, breath and the filter answer as before. On the page, the batch row's
LEVEL (dB) sets it on many sounds at once (favourites only, if ticked); 0 brings them back to their measured level.

**Loudness, measured** (`make loud-report`, `build/desktop/loud_report.md`): every sound played several ways beside
the phrase its trim was made from: single notes, short notes (the attack), velocity 64 and 127, breath. As of 0.17.1:
the chord sounds (polyphonic) are calibrated **halfway** (the maintainer's choice, 0.17.1): on their chords 3 dB over a mono
sound on its line, so a single note of theirs is a median 3.4 dB under a mono sound's (6.2 before) and a chord about
3 dB over; within a family single notes spread 2 to 5 dB. A static offset (no gain riding the number of voices);
velocity (a median 6 dB from 64 to 127) and breath answer as before. Then **rebalanced on how the maintainer plays**
(`make clp-rebalance`, 0.17.1: his recordings, velocity a median 57 to 63, no pressure with the ARP, its notes a
median of F#5): each sound moved by the median of its distances from the others in ARP steps, single notes and
chords at velocity 60 and no pressure, up to 9 dB (a slow pad's ARP steps left out; a chord sound's chords kept
within 4 dB of the others'; a sound played with pressure, a bowed string, as it was). Played so, the chord sounds'
single notes now spread 3.8 dB (10% to 90%; 7.8 before), their chords 4.1 (6.1), the mono sounds' about 0 (5.1);
the instrument as a whole is no louder. Your own YARD sounds keep the LEVEL they were
saved with (a chord sound of yours from before 0.17.1 plays 3 dB under its factory sound now: LEVEL up 6 steps).

### Your own sounds

EDIT on the SOUND page, ENV or FX open, then **SAVE** keeps the sound playing (over itself if it is already yours), up
to 32 of YARD's and 32 of Clipper's, kept across a restart.
- A **YARD** sound: its sixteen values, saved under its source's name and its place (CLAV 3), listed in its family after YARD's (mono: LEADS EZ; PLUCK 64
  or more: HITS EZ; else CHORDS EZ).
- A **Clipper** sound: a factory sound and up to 14 changes (its macros, its engine's values on EDIT, its envelope
  on ENV, its sends and SPACE on FX) and the reverb's model; saved as its sound's name and a + (GLASS PAD+), first in
  that sound's family.
- **Your levels of factory sounds** (0.17.1): on a factory sound, turn its LEVEL (EDIT on the SOUND page, its last
  page: K3, YARD's and Clipper's alike) and SAVE: when LEVEL is all that changed, the level is kept for that factory
  sound (LEVEL KEPT), not as a copy among yours, and it loads at it from then on; back to 0 dB and SAVE: AS MEASURED.
  Up to 112 of them, apart from your 32 + 32 sounds. Another change too, and SAVE makes a sound of yours as before;
  SAVE held, a favourite. The page lists them (Your levels of factory sounds: change, remove, add); in the JSON,
  `"levels": [{"sound": "CZ STRING", "level": -14}, {"yard": "SAW", "level": 4}]` (half dB). The bank is then version
  5, which 0.17's firmware does not read: update the FM-1 before sending one.
- **Favourites** (0.17): SAVE held a moment on those layers keeps the sound and marks it a favourite (FAVOURITE on the
  screen; a factory sound becomes yours first). Favourites come first on PRESETS, in a family of their own,
  FAVOURITES, and stay in their own family too. Held again on a favourite: no longer one. The page's ★ column
  marks them too.

On the computer they are one file, `yard.ysb`: the page's **Your sounds** card lists them to edit, add or remove
(0.20: YARD's and WINDCORE's in two tables, each with the names the FM-1's EDIT shows; **Add a sound from** any
factory sound, HORN or REED CHOIR as well as SAW; ENGINE moves one between YARD, a table and WINDCORE),
mark as favourites, send back, or save as JSON; **Load a file** takes a JSON, a `.ysb`, or a whole **Download all**
ZIP (its sounds and scales); `tools/yard.py sounds` fetches them as JSON, `--put mine.json` sends them.

**The same effects on many sounds** (0.17): the card's row of DRIVE, CHORUS, DELAY, REVERB, SPACE and ROOM sets
those on every Clipper sound of yours (or the favourites only), replacing each one's own, a field left empty leaving
it be; then Send to the FM-1. From the command line, on the FM-1 at once: `tools/yard.py sounds --fx
"CHO=4,REV=8,SPACE=12" [--reverb HALL] [--favourites]`; on files: `tools/ysb.py fx IN.json OUT.json CHO=4 REV=8
SPACE=12`. A sound that would pass 14 changes is left as it was (and named). YARD's sounds have no effects of their
own yet: they take the house effects (below).

**Effects on YARD and WINDCORE sounds, for now** (0.20, a stopgap): YARD's sounds have no effects of their own yet
(they will once the sound record grows, in a later release). Until then they play through the **house effects**,
and FX on a YARD or WINDCORE sound sets those directly: K1 CHORUS, K2 REVERB, K3 SPACE (more reverb, a little
delay), K4 ROOM (the reverb's model); SELECT turns HOUSE on or off. With HOUSE off, the first turn turns it on from a
starting point meant for YARD's sounds: CHORUS 24, REVERB 36, SPACE 0, HALL (for what the house had not set). Two
things to know: the house is every sound's, so Clipper's sounds take these too as they load (a Clipper sound of yours
keeps its own changes over them); and a turn is kept two seconds after the last one (SELECT at once). Saving a YARD
sound does not keep effects with it.

**The reverb's models** (ROOM, on either FX page): ROOM (four lines, light), PLATE, HALL and SHIMR (Clipper's plate,
a hall, a shimmer an octave up), and **CUSHN** (0.21): a small warm room after Cushion, Vane's reverb for wind and
voice sections, for sax sections, choirs and YARD's or WINDCORE's held notes. Its tail starts from the sound itself
(no ringing: no tone stands out of it) and is smooth within about a tenth of a second; its highs die sooner than its
mids, its lows a little sooner too (no boom); early reflections, random and darker as they come later, give it a
room's first 40 ms. Its knobs on Clipper's REVERB page: SIZE is the decay (0.3 to 3 s; 0.26 to 2.4 measured), DAMP
the warmth (how much sooner the highs die), PRE the pre-delay; turning them makes no clicks or zipper (they glide, and
a new PRE cross-fades). It takes the plate's memory, so it costs no RAM. Its tail runs at half the plate's rate
(its early reflections do not), so it costs about twice the plate to run, not the four and a half times it did at
first (xruns with WINDCORE's horns; `make cushn-cost`). Measured on a computer with `make cushn-measure` (the decay per octave, echo density, ringing, level, and the
clicks while its knobs turn, against the other models).

**House effects** (0.17): one set of effects under every Clipper sound as it loads, Clipper's 337 factory sounds
too, without making each one yours. On the FM-1: on a Clipper sound with the CHORUS, REVERB, SPACE and ROOM you
want, FX, SELECT to its second page, **K3 HOUSE** right: ON: EVERY SOUND (kept at once, across a restart); left:
OFF. DRIVE and DELAY stay each sound's own unless the page sets them. (0.20) YARD's and WINDCORE's sounds play through the house
effects too (CHORUS, REVERB, SPACE, ROOM, and DELAY if the page set it), and FX on one of them sets them (above). A sound of yours keeps its own changes over
the house's (and saving a sound keeps only what differs from them). On the page: the same row's **Make them the
house effects** (an empty field: as each sound has it) and **house effects on**, then Send to the FM-1; from the
command line, `tools/yard.py sounds --house "CHO=4,REV=8,SPACE=12" [--reverb HALL]`, `--house off`. They live in
`yard.ysb` (version 4; the JSON's `"house": {"on", "drive", "chorus", "delay", "reverb", "space", "room"}`, null:
as each sound has it); a bank without them stays version 3, which earlier firmwares read. Natively: on a Clipper sound's SOUND
page, F6 to its third page (SPACE, HOUSE), encoder 2 HOUSE right or left; kept in the project's bank as on the FM-1. In the JSON a
YARD sound is `{"slot", "name", "mono", "tone", "release", "glide", "attack", "decay", "res", "detune", "sub",
"pluck", "wave", "pw", "noise", "filter", "onset", "onset_level", "level", "table", "morph", "morph_by"}` (0 to
127; wave and filter 0, 64, 127; level 64 is 0 dB, a half dB a step; table 120 is WINDCORE, whose sounds keep the
same keys read as its controls: morph MOUTH, morph_by MOUTH STR, pw EMBOUCHURE, noise AIR, filter REED, res BODY,
tone BELL, pluck RESPONSE, sub CHIFF, decay BLOOM, detune VIBRATO, wave HORNS), a Clipper sound `{"slot", "name", "sound" (or "engine" and "preset"), "reverb",
"changes": [{"id" or "name", "value"}]}`; either may have `"favourite": true`.

## The recorder

- **Always on**, from power-on: everything you play goes into the history (notes, pressure, knob moves, MIDI in), as
  events (16,384 of them since 0.19: roughly 4 to 15 minutes of playing with pressure; the room went to WINDCORE's
  horns). A pause longer than 4 s is kept as 4 s.
- **REC** keeps a recording from the history: a tap, the last phrase; held, everything. Nothing is copied: it is
  protected in the history until you save it (FULL: SAVE if you play on until the history reaches it).
- **PLAY** replays it through the current sound: try a recording through different sounds.
- **Changes of sound** (0.20): turning PRESETS while you play is part of the recording. A recording with a change of
  sound in it starts on the sound it started on and changes where you changed, each time it loops; a recording with
  no change in it plays through whatever sound is on, as before. A change made just before a phrase is its opening
  sound (it adds no silence ahead of it); one made after its last note belongs to the next recording. A change while
  overdubbing goes into the layer. MIDI in's Program Change counts as a change of sound too.
- **In any scale**: while a recording plays, change the KEY or the SCALE and it follows, each note to the same
  degree of the new scale (from C major to C minor, E becomes Eb). A scale with fewer or more tones takes the degrees
  in proportion.
- **LOOP** (SEQ on the PLAY page, K2): the recording plays again from its start when it ends, on time (the screen: LOOPING). The loop
  is the recording's length: from its first note to where you tapped REC.
- **Overdub**: while it loops, tap **REC**: from that moment (0.17; before, from the next pass) what you play goes in
  with the recording (OVERDUB 1, 2 ...), and at the end of each pass that pass becomes the recording, whole from its
  top: a layer. Tap REC again to stop at the end of the pass; PLAY stops at once (the pass under way is not kept). **Hold REC** while it
  loops: the last layer undone. Each layer is a copy in the history, so a long, busy loop fills it sooner.
- **SAVE** writes the recording into the current slot (playing: at its end). It also saves itself once you rest: nothing playing, 4 s without a note (0.18). The sound pauses while the flash is written, which is why it waits for quiet.
- **The arranger** (0.21, [ARRANGE.md](ARRANGE.md)): the recording arranged for a section. Record a line over chords
  (both at once, the chords on the keys and the line from a wind controller; or the chords first, looped, and the line
  overdubbed). On RECORDINGS (SEQ on the PLAY page), turn **K3 SECTION**: SOLI (five saxes), QUARTET (barbershop, the lead second) or
  CHOIR (SATB). It finds the line (each onset's highest note, above the chords under it) and the chords (two beats at
  a time, at the ARP's TEMPO), and voices every line note for the section, in three versions: **K4 VERSION** picks
  one, at once, even as it plays (the note sounding struck again in it), so you can compare them as it loops. Each
  part plays on its own MIDI channel, from 2 up: SOLI's five on 2 to 6, QUARTET's and CHOIR's four on 2 to 5 (the
  quartet's lead, its second part, on 3). With MPE OUT on, they go out that way too (a track each in a DAW); with it
  off, every part goes out on channel 1. All of them play through the current sound; the line's breath, expression
  and pressure go to every part, its bend to the lead. **SAVE** keeps the version you hear
  in the slot, as notes, and the arranger learns from your pick (its taste, kept in the settings, moves toward the
  version kept and away from the others, as the suite's does). Until then the slot still holds the recording as it
  was: K3 back to OFF plays it again, and an arrangement never saves itself. While one is on, REC does not overdub
  (save it first: an overdub then layers over the section). NO CHORDS UNDER THE LINE: the recording has fewer than
  three notes under the line. A long line is arranged 16 notes at a time, a chunk a screen frame (the panel stays
  live); after 64 line notes, the recording plays on as it was (ARRANGED (PART)).
- **TUNING** (0.21, [INTONATION.md](INTONATION.md)): just intonation by chord context. SEQ on the SOUND page, K1 or
  SELECT: EQUAL (the default), or JUST, with the minor seventh as 7/4 in every chord with a third (7/4 ALL), in
  dominant chords alone (7/4 DOM), or in none (NO 7/4). Each chord in CHORDS mode, and each part the arranger
  strikes, is read as one harmonic series: each note is bent on its own channel before it sounds. Notes kept from
  the chord before stay where they were, and the rest of the chord is tuned around them; after 3 s with no chord, the
  next one starts afresh. The screen shows the last chord read: each note's offset in cents and its harmonic, and
  the fundamental. With MPE OUT, the bends go out in BEND's range. NOTES mode and MIDI in are not tuned yet.
- **Slots**: SEQ on the PLAY page, then SELECT (or K1), picks one of eight. Moving away from a recording not saved: the first turn
  warns, a second within 3 s drops it. A recording sent from the computer makes its slot the current one.

## Your recordings on the computer

- **The page**, <https://enkerli.github.io/mvane-yard/>, in Chrome or Edge with the FM-1 plugged in by a data cable
  (stop PLAY first): Connect; the eight slots; a piano roll; **Download as MIDI** (one channel, each note's pressure
  as poly aftertouch), **MIDI with MPE channels**, **Download .mvt**; **Send a MIDI or .mvt file to this slot**;
  **Download all (ZIP)**; your sounds and scales; the settings, out and back.
- **Changes of sound** are in both MIDI files as Bank Select and Program Change: CC0 says what kind of sound (1
  YARD's, 2 your YARD sounds, 3 Clipper's, 4 your Clipper sounds), CC32 and the program its number in that kind.
  Sent back to a slot, or played into MIDI in, they pick the same sound again. In a DAW they are ordinary program
  changes, which another instrument will read its own way.
- **.mvt** is mvane yard's own recording format, the recording whole as the FM-1 keeps and plays it (each event one
  32-bit word: the time since the one before, then a MIDI message). The MIDI files are made from it.
- **The command line**: `python3 tools/yard.py take --slot 3`, `yard.py takes`, `yard.py put song.mid --slot 5`,
  `yard.py settings`, `yard.py ls` (needs `pip install mido python-rtmidi`).

## The plugin (VIBE FM VST)

- **mvane yard**, converted by the Hub from the FM-1 firmware: it plays as on the FM-1, the FM-1's panel on screen.
  Recordings stay in memory while the session is open.
- **mvane yard native**, written for VIBE FM (480 x 320): the same YARD (sample for sample), chords, scales,
  recorder and ARP, with Clipper's sounds; K1 to K6 the pages (SOUND, PLAY, CHORD, ARP, SCALE, SEQ), encoders 1 to 4
  their values (F6: the next four), F1 NOTES / CHORDS, F2 HOLD, F3 the play mode; the pads are the eight recording
  slots and REC, PLAY, STOP, LOOP, SAVE, UNDO, HOLD, ARP. Its values are the DAW's parameters, the settings, sounds and
  recordings kept with the project.

## USB

The FM-1 is a USB audio interface (duplex: it records itself into the computer, and plays the computer's audio) and a
USB MIDI device. GLO, K2 (USB AUDIO): MASTER, the recording at the volume; FULL, at full level whatever the volume.

**USB host**: GLO, SELECT right: the FM-1 hosts a USB MIDI device plugged into its USB-C port, such as the Diosynth
(the screen names it; USB HOST at the top). The FM-1 gives the port no power, and most devices wait for the host's
5 V before they connect: put a hub with its own power supply between them, or an OTG adapter that brings 5 V to the
device. Meanwhile there is no computer: no USB audio, no files. GLO, SELECT left: back to the computer.

## Known limits

- Clipper's code has 64-bit multiplies beside 16-bit loads, which on this CPU can occasionally flip a register bit
  and crash (felucca-bsp's docs/CPU.md). If mvane yard crashes or glitches on Clipper's sounds, say so.
- The FM-1's analog stage can distort at high levels with headphones: PHONES MAX lowers the top.
- Clipper's sounds use both cores (half the voices each); some cost far more than others: watch CPU on the screen.
- YARD's sounds have no effects of their own yet, only the house effects (FX on them sets those, for now); the knobs' CCs are fixed (a map that makes sense is on the roadmap).
