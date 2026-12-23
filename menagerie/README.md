# Menagerie on the FM-1

A firmware of its own for the M-VAVE FM-1, beside mvane yard in this repository: seven of Menagerie's synth engines
(mtilt-suite's packages/menagerie, CC0) on the keys, with their presets, four settings at a time on the knobs, and
drift to let a held sound wander. Flash one or the other: mvane yard stays as it is.

| Control | |
| --- | --- |
| keys | play (velocity, and pressure as poly aftertouch); four voices |
| SELECT | the engine: subtractive, FM, phase distortion, wavefolding, formant, Karplus-Strong, modal |
| PRESET | its preset |
| ALGO | which four settings K1 to K4 turn (the page shows "SET 1/5") |
| K1 to K4 | those settings (in their own curves: a detent is 1/64 of the range, a whole step for a choice) |
| OCT- OCT+ | the octave, ±2 |
| PLAY | drift on or off |
| SAVE | keeps the engine, the preset, the settings as turned, the octave and drift |

MIDI in over USB or TRS: notes, CC1 mod, CC2/CC11 and pressure, bend ±2. The keys go out over USB.

The engines are `core/mg.c`, a C port of the suite's C++ (float, fastmath.h), and `core/mg_tables.h`, written by the
suite's `packages/menagerie/cpp/build-c-tables.mjs` (`make mg-tables SUITE=../mtilt-suite`). `make mg-cmp
SUITE=../mtilt-suite` renders every preset at five notes through both: within 0.6 dB, the spectrum within 0.1 dB.

## Build and test

    python3 base/tools/build.py menagerie --host
    menagerie/build/host/menagerie_host menagerie/tests/basic.txt menagerie/build/host
    python3 base/tools/build.py menagerie        # menagerie/build/menagerie.fwsc: the JieLi toolchain (see the README)

CI builds it on every push, as `menagerie-fm1-<version>` beside mvane yard's download. Install with M-Flasher (it
backs up first). Karplus-Strong goes down to 25 Hz here (the suite's goes to 20), so its four strings fit the FM-1's RAM. Not done yet: Clair, the wavetable engines (their tables need more memory than the FM-1 has), the
waveguide, PCM and granular; nobody has played it on an FM-1 yet.
