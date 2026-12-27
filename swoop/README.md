# Swoop on the FM-1

Swoop is the MTILT Suite's ribbon instrument over a chord chart: you choose a chord, and your gesture lands on notes
that fit it, gliding through the pitches in between. This firmware is that idea on the M-VAVE FM-1's keys. It is a
prototype (0.1-dev): built and checked in the host simulator, not yet played on a device.

## Playing

- **White keys** play the lead. Each one lands on the lane's note nearest its own pitch, so the keyboard keeps its
  register and every key fits the chord. One voice: the latest key held sounds, and the voice glides between notes.
- **Leaning** on a held white key (F3 to C5, the keys that sense pressure) slides the lead up toward the lane's next
  note. A light rest stays on the note; a full lean arrives at the next one.
- **Black keys** are the chart's chords, left to right. Choosing one changes the chord the lanes follow and sounds the
  pad (the chord's bass and guide tones). Choosing the same one again lets the pad go.

| Control | Does |
| --- | --- |
| ALGO | the lane: guide tones, chord tones, pentatonic, tensions, or the next chord's guide tones |
| PRESET | the chart (six built in) |
| SELECT | the lead's sound |
| PLAY | the pad's sound on or off (the black keys still choose chords) |
| K1 | glide time |
| K2 | how far a full lean goes (0 to 100 % of the way to the next note) |
| K3 | the pad's level |
| K4 | the pad's sound |
| OCT- OCT+ | the white keys' octave |
| SAVE | keeps all of it |

The screen shows the chart's chords (the chosen one lit), the lane, the lead's note with its degree over the chord and
how many cents it sits between notes, and the note each white key lands on in this lane.

## MIDI out

USB MIDI, as MPE (lower zone, 15 members): the lead on channel 2 with its pitch in bends of ±48 semitones, the pad's
notes on channels 3 to 5. The zone's setup goes out at start and again whenever the chart changes, so a computer
plugged in later can turn PRESET once.

## The charts

`charts.h` is made by `swoop/tools/make-charts.mjs` from the suite's Swoop model (`packages/swoop` in mtilt-suite), so
the lanes are the page's and plugin's exactly. The firmware carries no music theory of its own.

```sh
MTILT_SUITE=../mtilt-suite node swoop/tools/make-charts.mjs
```

## Building and checking

```sh
python3 base/tools/build.py swoop --host
swoop/build/host/swoop_host swoop/tests/basic.txt swoop/build/host
python3 base/tools/build.py swoop          # the package (.fwsc), with the FM-1 toolchain
```

CI builds both and uploads `swoop-fm1-<version>`. The package identity (`FM-1_55` in `fm1.toml`) is a development one:
check the FM-1 Firmware Hub's ranges before any release.

## Licence

Swoop's code here and Menagerie's engines (`core/mg.c`) are CC0. The app follows fm1-base's template (MPL-2.0).
