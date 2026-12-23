/* SPDX-License-Identifier: CC0-1.0 */
/* Menagerie on the FM-1: the C port of seven of Menagerie's engines (mtilt-suite packages/menagerie, the page's
 * src/engines and its C++ cpp/Menagerie.hpp; CC0 1.0): subtractive, FM (four operators, eight algorithms), phase
 * distortion, wavefolding (with a low-pass gate), formant (three vowel filters), Karplus-Strong and modal. The same
 * voices, one note each, with their settings in the page's order and the page's presets (mg_tables.h, written by
 * the suite's build-c-tables.mjs). What differs, for the FM-1:
 *   - float throughout (the C++ is double; the FM-1's FPU is single precision), fastmath.h's functions;
 *   - wavefolding's triangle from its phase (the same shape as asin(sin)), and a polynomial atan2;
 *   - Karplus-Strong's delay line and pluck are the caller's memory (mg_voice_floats), as WINDCORE's are.
 * Portable C99, freestanding: no allocation, no library. tools/mg_cmp.cpp checks it against the suite's C++. */
#ifndef MVANE_MG_H
#define MVANE_MG_H
#include <stdint.h>
#include "mg_tables.h"

#define MG_MAX_PARAMS 24u
#define MG_MODES 24u

typedef struct { float sr, v, a, d, s, r, inc, dk, rk; int stage; } mg_env;
typedef struct { float sr, v, k; } mg_decay;
typedef struct { float sr, ic1, ic2, g, k, a1, a2, a3, bp, hp; } mg_svf;
typedef struct { float y, c; } mg_pole;
typedef struct { float ph; } mg_blep;
typedef struct { float x1, y1, a; } mg_ap;
typedef struct { uint32_t s; } mg_rng;

/* one voice of one engine; a union of each engine's own state */
typedef struct {
    int engine;
    const float *p;                      /* its settings (the caller's, in the engine's order: mg_tables.h) */
    float sr, note, vel, gain, press, mod, bend;
    int on;
    mg_env env;
    union {
        struct { mg_blep o1, o2, so; mg_svf f; mg_decay fe; mg_rng rng; } sub;
        struct { float ph[4], y[4], fb[2]; mg_decay me[3]; } fm;
        struct { float ph, ph2; mg_decay de; } pd;
        struct { float ph, mph; mg_decay fe; mg_svf lpg; } fold;
        struct { mg_blep o; mg_svf bp[3]; mg_rng rng; float vib, t; } fmt;
        struct { float *line, *burst; uint32_t size, w; int burst_len, k; mg_pole ex; mg_ap ap[2]; mg_rng rng; mg_svf b1, b2; float level, y1; } ks;
        struct { int n, mallet, mallet_len; float c1[MG_MODES], c2[MG_MODES], amp[MG_MODES], y1[MG_MODES], y2[MG_MODES]; mg_rng rng; mg_pole noise_lp; float level; } modal;
    } u;
} mg_voice;

/* floats of the caller's memory a voice of this engine needs at this rate (0: none) */
/* Karplus-Strong's lowest note (Hz): its line is one period of it. The suite's is 20; a firmware short of RAM
 * may set it higher (a lower note then plays at this one). */
#ifndef MG_KS_LOWEST_HZ
#define MG_KS_LOWEST_HZ 20
#endif

uint32_t mg_voice_floats(int engine, float sr);
/* a voice of this engine, silent; mem: mg_voice_floats(engine, sr) floats (or more), kept by the caller */
void mg_voice_init(mg_voice *v, int engine, float sr, float *mem);
/* its settings (kept by pointer: change them in place, then call again) */
void mg_voice_params(mg_voice *v, const float *p);
/* note: MIDI note (fractional allowed); vel 0..1; legato 1: the pitch moves, nothing strikes again */
void mg_voice_on(mg_voice *v, float note, float vel, int legato);
void mg_voice_off(mg_voice *v);
/* press, mod 0..1; bend in semitones */
void mg_voice_expr(mg_voice *v, float press, float mod, float bend);
int mg_voice_active(const mg_voice *v);  /* still sounding (held or ringing) */
/* n samples added into out */
void mg_voice_render(mg_voice *v, float *out, uint32_t n);

/* a setting's 0..1 place and back (the page's toUnit / fromUnit: what a knob turns) */
float mg_to_unit(const mg_param_t *q, float v);
float mg_from_unit(const mg_param_t *q, float u);

#endif
