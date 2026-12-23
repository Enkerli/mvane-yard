/* SPDX-License-Identifier: CC0-1.0 */
/* Clair on the FM-1: the C port of Clair EP 0.1, the suite's sample-free electric piano (mtilt-suite
 * packages/clair/cpp/Clair.hpp, after clair.ts; CC0 1.0, Alex's kit of 2026-12-22). The same voice:
 *   - two phase-modulation pairs on one fundamental: a 2x body, and a "tine" at RATIO with STRETCH;
 *   - a short struck partial (STRIKE) for the hit, its own fall;
 *   - the decay, the tine's ring, the release, a sustain floor that pressure, breath and slide lift;
 *   - after the voices, the room: a chorus-like shimmer, two crossed taps (SPACE), the tremolo.
 * What differs, for the FM-1:
 *   - float throughout (the C++ is double; the FM-1's FPU is single precision);
 *   - a polynomial sine in place of the 4097-point table (5.9e-7 off at worst);
 *   - the controls once every 16 samples (YARD's control rate): pressure, slide, breath, the pitch's factors;
 *   - a voice is mono (YARD sums its voices); the room makes the stereo from that sum;
 *   - the room's lines are the caller's memory, half each (on the FM-1 WINDCORE's: 0.119 s, the C++'s 0.12 s; the
 *     last tap reads 0.094 s);
 *   - no click of a stolen voice, no soft clip (YARD's limiter after), no patch glide.
 * Portable C99, freestanding: no allocation, no library (fastmath.h). */
#ifndef MVANE_CLAIR_H
#define MVANE_CLAIR_H
#include <stdint.h>

/* a sound's numbers, in Clair's own units (clair.ts limits); trim is the caller's (LEVEL) */
typedef struct {
    float body, bell, ratio, stretch, strike, decay, ring, release, shimmer, space, tremolo, sustain, slide, press,
        breath, velocity;
} cl_patch;

/* a voice's state */
typedef struct {
    float a, m, h, b;                    /* phases, in turns: the fundamental, the body's modulator (2x), the tine's,
                                          * the strike's partial */
    float e, t, hit, attack, gate;       /* the decay, the tine's ring, the hit, the 0.5 ms attack, the gate (release) */
} cl_voice;

/* a voice's coefficients for a block (cl_coef_set: its note and the patch) */
typedef struct {
    float d, t, k, rel, fast, sm;
} cl_coef;

/* what a voice's controls make of the patch for 16 samples (cl_seg_set) */
typedef struct {
    float body0, body1, bodyu;           /* the body's index: (body0 + body1 (t + .48 hit)) bodyu */
    float idx0, idx1, idx2;              /* the tine's index: key edge (idx0 + idx1 t + idx2 hit) */
    float bite, c2, floor_, amp;         /* the strike, the body's 2x partial, the sustain floor, the level */
    float tine_inc;                      /* the tine's step beyond f x ratio (stretch's fixed beat) */
} cl_seg;

/* the room, after the voices: its lines are the caller's memory (2 x len floats) */
typedef struct {
    float *l, *r;
    uint32_t len, w, tap1, tap2;
    float wet_l, wet_r, phase, rate, d1, d2;
} cl_room;

#define CL_ROOM_SEC 0.12f                /* the C++'s lines (CL_ROOM_SEC x the rate, each: cl_room_floats) */
#define CL_SOUNDS 6u

extern const cl_patch CL_BANK[CL_SOUNDS];   /* Clearwater, Velvet Current, Ice Lantern, Pocket Wire, Air Choir,
                                              * Orbit Glass (the kit's order) */
extern const char *const CL_NAMES[CL_SOUNDS];

void cl_voice_on(cl_voice *v);
/* note: MIDI note (fractional allowed); rate: Hz */
void cl_coef_set(cl_coef *c, const cl_patch *p, float note, float rate);
/* f: the pitch in cycles a sample; press, air 0..1; lift -1..1 (slide, 64 at 0); active 1 while a breath controller
 * plays (CC2: the level then follows the breath); vel 0..1 (the note's velocity) */
void cl_seg_set(cl_seg *s, const cl_patch *p, float f, float press, float lift, float air, float active, float vel,
                float rate);
/* n samples of the voice added into acc, its pitch inc[i] (cycles a sample) each sample; held: the key (or pedal)
 * down. Returns 0 once the voice has died (its gate under 1e-4) */
int cl_voice_run(cl_voice *v, const cl_patch *p, const cl_coef *c, const cl_seg *s, const float *inc, int held,
                 float *acc, uint32_t n);
/* the room: its memory, floats / 2 a line (cl_room_floats: as the C++; at least 0.095 s, else no room) */
uint32_t cl_room_floats(float rate);
void cl_room_set(cl_room *r, float *mem, uint32_t floats, float rate);
void cl_room_clear(cl_room *r);
/* the voices' sum in, stereo out (in place of the C++'s output stage, before its volume and soft clip) */
void cl_room_run(cl_room *r, const cl_patch *p, const float *in, float *out_l, float *out_r, uint32_t n);

#endif
