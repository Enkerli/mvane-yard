/* SPDX-License-Identifier: GPL-3.0-only */
/* WindCore on the FM-1: the C port of Vane's reed woodwind (Vane WindCore/WindCore.h, its Engine; docs/VANE_PORT.md,
 * stage 2). The same model, part for part:
 *   - the reed: one damped mode driving a Bernoulli flow through the reed channel, solved exactly each sample;
 *   - the bore: a cone with its tip cut off (a lossy cylinder, the missing tip's inertance, the mouthpiece chamber),
 *     its length a delay read at up to four taps (a key moving crossfades two bore lengths);
 *   - the tone holes: a lowpass in the reflection, the radiated sound what isn't reflected;
 *   - the mouth: two tract resonances upstream of the reed; and as heard, two vowel resonances on the output;
 *   - life (wobble, shimmer, drift, vibrato, the slur's dip), the onset (chiff, key noise, scoop), response and
 *     bloom, the body's peaks, the bell's shelf.
 * What differs: float throughout (the C++ has double in its control maths); fastmath's functions in place of libm's;
 * the rate inside is the host's times `os` (1 or 2: the C++ always 2), and the delay line is the caller's (its length
 * a power of two, enough for the lowest note: at 44.1 kHz and os 1, 2048 floats reach F#1). Calibration (tuning and
 * level per note, the controls' trims) is Vane's, generated into core/windcore_data.h (tools/gen_windcore.py).
 * Portable C99, freestanding: no allocation, no library. */
#ifndef MVANE_WINDCORE_H
#define MVANE_WINDCORE_H
#include <stdint.h>
#include "windcore_data.h"

#define WC_TAPS 4u
#define WC_DEC_N 48u                     /* the decimator's taps (os 2) */
#define WC_CTL 16u                       /* the control rate at 2x: every 16 internal samples (as the C++); at 1x, WC_CTL1 */
#define WC_CTL1 16u                      /* at 1x (the FM-1): the same; 32 was tried (0.19) and did not calibrate */

typedef struct { float note, g, target, d, d_inc, bend; } wc_tap;   /* (0.22) bend: the tap's own (the sounding one's
                                                                        * follows the horn's; one fading keeps its own) */
typedef struct { float s1, s2, g, k, den, A; } wc_mode;
typedef struct { float b0, b1, b2, a1, a2, z1, z2; } wc_peak;

typedef struct {
    wc_params p;                         /* the settings as set (wc_character: from the controls) */
    float trim_w[16];                    /* each trim's weight (wc_character): the per-note tuning and level on top of
                                          * WC_CENTS and WC_GAIN */
    uint32_t seed;
    /* (the rest: the engine's state, as the C++'s) */
    float fs_host, fs, T;
    uint32_t os;
    float *buf;
    uint32_t mask;
    int32_t w, cur_tap;
    wc_tap taps[WC_TAPS];
    wc_mode mouth[2];
    float uM, pPrev, rx, rv, gamma, tongue, tongue_target, breath;
    float lp1, lpA, bz1, bz2, b0, b1, b2, a1, a2;
    float nz, nzA;
    float aIn, bCh, rCh, gCh, pC, zetaS, layS, wr, qr, airS;
    float gAtk, gRel, tUp, tDown, gTarget, keyRate, pMTarget, pM, zetaE;
    float keyMul, keyNow, c_keyNow, c_ogUp;   /* (0.20) a slur: its crossfade (keyRate x keyMul); the gain falling, rising */
    float dec[2 * WC_DEC_N], decH[WC_DEC_N];
    uint32_t dec_pos;
    float sh1, shA, shG, outG;
    wc_params q;                         /* the settings in force at the note played */
    float noteS;
    float burstT, burstAmp, burstTau;
    uint8_t tongue_was_low, above, first, pad;
    float bl1, bl2, respS, respA, respMix, scoopNow;
    uint32_t resp_tick;
    float nzLo, nzLoA, nzR, nzRA, nzRlo, nzRloA;
    wc_peak peaks[5];
    float bodyScale, bodyDone, bodyAmt;
    wc_peak vow[2];
    float vowS, vowDepthS, vowDone, vowDepthDone;
    float ln[4], lifeBreath, lifeEmb, lifeCents, vibPhase, noteAge, slurPhase;
    uint32_t life_rng;
    uint32_t tick, ctl;                  /* the sample within the control period; the period (WC_CTL, WC_CTL1) */
    int32_t held, cur_note;
    uint32_t rng;
    float x1, bend_semis;
    float Wc, gb;                        /* (the control rate's) the bore's W, the chamber's gCh / bCh */
    float zeta_inc;                      /* zetaE's step a sample (its pow once a control period, ramped) */
    float ipM, burstInv;                 /* 1 / pM (a Newton step a sample); 1 / burstTau */
    /* control()'s results that depend only on the settings (and the rate), or on the note once its glide has
     * settled: made again only when one of those changes, so a held note costs only what moves. The same
     * numbers from the same expressions: the sound is exactly as without (make windcore-golden) */
    uint8_t dirty, pad2[3];              /* the settings changed (wc_character, wc_prepare, wc_reset) */
    float c_sm, c_key, c_lifeA[4], c_lifeK[4], c_slur, c_gl, c_nzA, c_scoop, c_kn[2], c_respK, c_bloom;
    float c_mouthA[2];                   /* each mouth resonance's depth, where m->A glides to */
    float c_noteS, c_x1, c_breath;       /* the inputs of what follows, as last made */
    int32_t c_note;                      /* cur_note for c_fNow, c_og */
    float c_fNow, c_og, c_air, c_bb, c_share;
    float c_tune[WC_TAPS];               /* each tap's tune_cents, at c_tuneN */
    int32_t c_tuneN[WC_TAPS];
} wc_engine;

/* the controls (WC_CONTROLS, each 0..1) into the settings and the trims' weights, as Vane's Character */
void wc_character(wc_engine *e, const float pos[WC_NCONTROLS]);
float wc_control_default(uint32_t i);    /* a control's default position, 0..1 */
/* the rate (the host's), os 1 or 2, the delay line (n floats, a power of two); the settings at the character's
 * defaults; then reset */
void wc_prepare(wc_engine *e, float host_rate, uint32_t os, float *buf, uint32_t n);
void wc_reset(wc_engine *e);
/* a host voice's use: the note as a fractional MIDI number without bend; a jump over half a semitone is a key moving */
void wc_set_pitch(wc_engine *e, float note, float bend_semis);
void wc_set_gate(wc_engine *e, int on);
void wc_set_breath(wc_engine *e, float b);   /* 0..1 */
void wc_tongue_stroke(wc_engine *e);
void wc_note_on(wc_engine *e, int note);
void wc_note_off(wc_engine *e, int note);
float wc_tick(wc_engine *e);             /* one host-rate sample */

#endif
