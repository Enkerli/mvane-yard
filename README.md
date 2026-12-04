# mvane yard

A custom firmware for the M-VAVE FM-1, on [fm1-base](https://github.com/charlesvestal/fm1-base). See
[docs/MANUAL.md](docs/MANUAL.md) for how to play it, [docs/ROADMAP.md](docs/ROADMAP.md) for where it is going,
[docs/CONTEXT.md](docs/CONTEXT.md) for how it fits with the [Music Suite](https://github.com/Enkerli/music-suite) (Vane, ProgGenie, Serpe), and
[CREDITS.md](CREDITS.md) for whose work it builds on: Coral Flower's chord mode, Clipper's synth, fm1-base.

**What it is (0.20):** a lead, bass and chord instrument for the FM-1.
- **Pitch:** notes, or chords from any pitch-class set (all 4096; the named scales first, then up to 16 of yours) on the
  white keys (the manual's *Exploring scales* says how to find one), their qualities latched and combined on the black keys as on Coral Flower, over a separate bass with
  smooth voice leading.
- **Sound:** YARD, mvane yard's own light synth (16 sounds, three on Vane's wavetables), WINDCORE, Vane's reed model (5 sounds, up to four horns), and Clipper's 337 factory sounds, with your own versions
  of both, effects and house effects; MPE in and out over USB; breath from a wind controller.
- **The arpeggiator:** nine modes, VELO and FEEL, SOURCE (live, the recording, or both) and RHYTHM: patterns written in
  UPI, the notation of the suite's rhythm explorer, Serpe.
- **A recorder that is always on:** play, then decide to keep it. Eight slots, looped, overdubbed, moved to another
  key or scale as they play, out as MIDI, with the changes of sound made while playing. The history sleeps when you stop, so waiting costs nothing.
- **USB:** duplex audio and MIDI (from fm1-base); host to a USB MIDI device (a Diosynth).

The controls, page by page and layer by layer: [docs/MANUAL.md](docs/MANUAL.md), or the one-page
[cheat sheet](https://enkerli.github.io/mvane-yard/cheatsheet.html).

MIDI in (USB, TRS) plays the synth with MPE: per-note pitch bend (bend range by RPN), slide (CC74 on a member
channel), channel and poly pressure; Program Change (with Bank Select) changes the sound. It goes into the history too.

## Your take on the computer

The take SAVE keeps is a file over USB (fm1-base's companion services). Two ways to get it:

- **The page**, https://enkerli.github.io/mvane-yard/ (`web/index.html`): Connect, see the take as a piano roll, **Download as MIDI** (or `.mvt`), or send a
  MIDI file to the FM-1 as the take PLAY plays; settings download and restore. Chrome or Edge. To run it from a checkout
  instead: `python3 -m http.server 8737 --directory web`, then http://localhost:8737 (Web MIDI needs HTTPS or localhost).
- **The command line**: `python3 tools/yard.py take` writes slot 1's take as `take1.mid` (`--slot N`, or `takes` for
  all eight); `tools/yard.py put song.mid --slot 3` sends a MIDI file
  (notes, controllers, pressure, bend; tracks merged; tempo honoured); `tools/yard.py settings` saves the settings; `tools/yard.py sounds` your own YARD sounds as JSON (`--put` sends them).
  Needs `pip install mido python-rtmidi`.

Stop PLAY first: the FM-1 refuses files while a take plays. Download as MIDI puts everything on one channel, so a DAW makes one clip of it
(each note's pressure as poly aftertouch: per-note pressure in Bitwig); `--mpe` or the page's MIDI with MPE channels
keeps a channel a note. In the VIBE FM plugin the take stays in memory (no flash there).

## Layout

| Path | What |
| --- | --- |
| `core/` | Portable C99, no platform calls and no C library: `chords` (pitch-class sets, chord types, voicing styles, names), `harmony` (whole-loop voice leading, for ProgGenie), `rec` (history, capture, player, take files), `upi` (Serpe's rhythm notation, for the ARP's RHYTHM), `wind` (the Breath Router's core, shared with Flue), `arrange` (the suite's arranger: a line in, a sax soli, quartet or choir out), `arrtake` (a recording arranged: its line and chords split, played and saved as a section; RECORDINGS' SECTION and VERSION, [docs/ARRANGE.md](docs/ARRANGE.md)), `intone` (the suite's adaptive just intonation: each chord one harmonic series, TUNING, [docs/INTONATION.md](docs/INTONATION.md)). Shared by the firmware, the native port and the tools |
| `app/` | The firmware app: `app.c` (panel, bus, recorder, chords, arpeggiator), `synth.c` (YARD, at -O2), `clipper/` (Clipper's synth, vendored), `fm1.toml`, the host-simulator tests |
| `base/` | fm1-base, a git submodule pinned at 565fafe (with felucca-bsp inside) |
| `tools/` | `yard.py` (takes, settings, sounds and scales over USB), `mvt2mid.py` (take to MIDI), `panel_map.py` (the panel map, the cheat sheet, the tasks), measuring and calibration tools, their tests |
| `web/` | The page: takes as MIDI, MIDI as a take, sounds, scales, settings, the cheat sheet (`take.js` and `ysb.js` convert; `lib/companion.js` and `fm1ports.js` are fm1-base's, MPL-2.0) |
| `vibe/` | The native port for the VIBE FM (its own UI, the same synth and recorder) |
| `docs/` | The manual, the roadmap, the sounds, loudness and optimisation notes, the Vane feasibility study, the earlier starter notes |

## Build and test

    git clone --recursive <this repository>
    make check                   # core checks on the desktop (any C compiler)
    ./build.sh --host            # the host simulator, then:
    app/build/host/mvane-yard_host app/tests/basic.txt app/build/host
    ./build.sh                   # app/build/mvane-yard.fwsc: needs the JieLi toolchain (below)

The host build needs Python 3 with Pillow and FriBiDi (`brew install fribidi` on macOS).

The JieLi toolchain only runs on Linux x86-64. Three ways to get the `.fwsc`:

1. **GitHub Actions** (`.github/workflows/build.yml`): every push builds it; download `mvane-yard-X.Y.N+COMMIT` from the run (N counts the commits since the last release, so builds go up one by one; the version is the file's name and what the screen and the page show).
2. **A Linux x86-64 PC:** `base/tools/setup_toolchain.sh --only uv,python,jieli,ac79-sdk`, then `./build.sh`.
3. **A Mac, in a container:** install Docker or Podman; `base/tools/build.py` runs the toolchain in the pinned
   image by itself.

Install with M-Flasher (it backs up first) or M-Patcher, or `python3 base/tools/fm1_install.py app/build/mvane-yard.fwsc`. Back up the current firmware
first.

## Releases

Tag `vX.Y` (or `vX.Y-beta` for a pre-release) and push the tag: `.github/workflows/release.yml` (fm1-base's, through
the shared FM-1 builder `zvenson/fm1-build`) builds the package from source, runs `tests/run_tests.sh`, attests the
build's provenance (which the FM-1 Firmware Hub checks) and publishes the release with `mvane-yard-X.Y.fwsc`,
`firmware.json` and the `.rfm1`.

**Version numbers.** A release is `X.Y` (its tag `vX.Y`). The builds between releases are named `X.Y.N+commit`:
`X.Y` the release being prepared (`APP_VERSION` in `app/app.h`), `N` the commits since the latest release's tag, then
the commit itself; that name is on the FM-1's screen, the page and the package's file. The last release before 0.20
was 0.17.1; 0.18 and 0.19 were working stages, never released, and the docs still mark what came with them. Until
0.20, builds kept the base 0.15 (so `0.15.29+9643893` is 29 commits after 0.17.1). After a release, the base moves to
the next one.

## Licence

GPL-3.0-only (see `LICENSE`), compatible with Clipper's and Coral Flower's (both GPL-3.0); credits in
[CREDITS.md](CREDITS.md). fm1-base and
felucca-bsp stay MPL-2.0. The firmware builds without Bluetooth, so none of JieLi's closed libraries are linked.
