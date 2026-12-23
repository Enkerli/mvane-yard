/* SPDX-License-Identifier: GPL-3.0-only */
/* mvane yard's own synth, YARD: 12 voices of a band-limited saw (a second, detuned; a sub square) through a key-tracked
 * lowpass (18 dB/oct, dark to bright, its resonance, PLUCK's contour), the voices' upper half on the second core, with
 * MPE: per-note pitch bend (bend range by RPN 0), slide (CC74 on a member channel), channel and poly pressure; mono
 * legato and breath (CC2 / CC11) for a wind controller.
 * Its own unit at -O2 (fm1.toml o2). The render calls synth_event for each message, then synth_render. */
#pragma once
#include <stdint.h>

/* the master channel's CC74, CC72, CC5, CC73; then (0.10) CC75, CC71, CC20, CC21, CC22: DECAY (PLUCK's fall), RES
 * (the filter's resonance), DETUNE (a second saw), SUB (a square two octaves down), PLUCK (the level falls to a lower
 * sustain and the cutoff from five octaves up, at DECAY) */
/* (0.11) then CC23..26: WAVE (0..42 SAW, 43..84 PULSE, 85..127 TRIANGLE), PW (the pulse's width, 50% down to 5%;
 * pressure narrows it too), NOISE (white noise into the filter; with breath, the breath's), FILTER (0..42 LOWPASS,
 * 43..84 BANDPASS, 85..127 HIGHPASS). Each at 0 leaves a sound as 0.10 made it */
enum { SP_TONE, SP_REL, SP_GLIDE, SP_ATTACK, SP_DECAY, SP_RES, SP_DETUNE, SP_SUB, SP_PLUCK,
       SP_WAVE, SP_PW, SP_NOISE, SP_FMODE, SP_ONSET, SP_ONSET_LVL, SP_LEVEL, SP_TABLE, SP_MORPH, SP_MMOD, SP_N };
#define SP_N_SET 13u                     /* (the settings record keeps the first thirteen in p[]; the rest: their own fields) */
#define SP_N_09 4u                       /* (0.9's settings had the first four) */
#define SP_N_10 9u                       /* (0.10's, the first nine) */
#define SYNTH_WAVE(v) ((v) < 43u ? 0u : (v) < 85u ? 1u : 2u)   /* 0 saw, 1 pulse, 2 triangle */
#define SYNTH_FMODE(v) ((v) < 43u ? 0u : (v) < 85u ? 1u : 2u)  /* 0 lowpass, 1 bandpass, 2 highpass */
/* ONSET (0.15: Vane's attack transients): a noise burst at each note's start, Vane's ten synthesised ones
 * (Assets/transients/gen_inharmonic.py, its recipes), over the note whatever its envelope; ONSET LVL its level */
/* LEVEL (0.16: sounds "vary widely in overall loudness"): the sound's own level, in half dB from 64 (0 dB),
 * -12 to +12 dB as the panel turns it (40..88); 0, a sound from before it, is 0 dB too. The factory sounds' are
 * measured (make loud: the same ordinary phrase to -18 dB, as Clipper's trims) */
#define SYNTH_LEVEL_DB(v) ((v) ? ((float)(v) - 64.0f) * 0.5f : 0.0f)
#define SYNTH_LEVEL_LO 40u
#define SYNTH_LEVEL_HI 88u
#define SYNTH_ONSETS 11u                 /* OFF, then the ten */
#define SYNTH_ONSET(v) ((v) * SYNTH_ONSETS / 128u)
extern const char *const SYNTH_ONSET_NAMES[SYNTH_ONSETS];
#define SYNTH_CC_TONE 74u
#define SYNTH_CC_REL 72u
#define SYNTH_CC_GLIDE 5u
#define SYNTH_CC_ATTACK 73u
#define SYNTH_CC_DECAY 75u
#define SYNTH_CC_RES 71u
#define SYNTH_CC_DETUNE 20u
#define SYNTH_CC_SUB 21u
#define SYNTH_CC_PLUCK 22u
#define SYNTH_CC_WAVE 23u
#define SYNTH_CC_PW 24u
#define SYNTH_CC_NOISE 25u
#define SYNTH_CC_FMODE 26u
#define SYNTH_CC_ONSET 27u
#define SYNTH_CC_ONSET_LVL 28u
#define SYNTH_CC_LEVEL 29u
/* TABLE, MORPH, MORPH BY (0.19, Vane's wavetables: docs/VANE_PORT.md). TABLE 0 leaves WAVE's shape; 1..6 Vane's tables
 * (app/wt_tables.h: OBOE VIOLIN STACK STRINGS PLUCK PERFECT), a turn a step. MORPH: where in the table (its frames,
 * interpolated). MORPH BY: per-note pressure (MPE) or breath moves MORPH up, by up to the whole table. Each at 0
 * leaves a sound as 0.18 made it */
/* (0.19, stage 2) WINDCORE: an engine of its own, Vane's reed woodwind (core/windcore.c) in place of the oscillators
 * and the filter. Up to four horns (HORNS), each a note: POLY plays them as voices, MONO one, legato. Breath blows
 * them (POLY+BR, MONO+BR); from the keys, the envelope (ATTACK, RELEASE) and the velocity do, pressure adding. A
 * sound is WINDCORE's when its TABLE value is WINDCORE's (SYNTH_WIND: kept so, a bank's sound is still 32 bytes);
 * the TABLE knob itself offers only WAVE and the six. Its character on YARD's own values (each 0..127 a control's
 * 0..1, docs/VANE_PORT.md):
 *   TONE Bell, DECAY Bloom, RES Body, DETUNE Vibrato, SUB Chiff, PLUCK Response, WAVE HORNS (1..4), PW Embouchure,
 *   NOISE Air, FILTER Reed, MORPH Mouth (oo ah ee), MORPH BY Mouth strength; ONSET and LEVEL as for any sound */
#define SYNTH_TABLES 8u                  /* (stored) WAVE, the six, WINDCORE */
#define SYNTH_TABLE_WIND 7u
#define SYNTH_TABLE(v) ((v) * SYNTH_TABLES / 128u)
#define SYNTH_TABLE_V(t) (((t) * 128u + 64u) / SYNTH_TABLES)   /* a choice's middle value */
/* (0.22) CLAIR, the suite's electric piano (core/clair.c, Clair EP 0.1, CC0): an engine of its own, its sounds marked
 * by TABLE's very last value (127, inside WINDCORE's zone, which stores 120: a WINDCORE sound stays one). Its numbers on
 * YARD's values (synth.c CL_FROM): RES Body, TONE Bell, WAVE Ratio (1 to 18, a quarter a step), DETUNE Stretch, SUB
 * Strike, DECAY Decay, PLUCK Ring, REL Release, ATTACK Sustain, PW Shimmer, NOISE Space, FMODE Tremolo, MORPH Pressure,
 * MORPH BY Breath; GLIDE, ONSET and LEVEL as YARD's. Its room's lines take WINDCORE's memory (never both at once) */
#define SYNTH_CLAIR_V 127u
#define SYNTH_CLAIR(p) ((p)[SP_TABLE] == SYNTH_CLAIR_V)
#define SYNTH_WIND(p) (SYNTH_TABLE((p)[SP_TABLE]) == SYNTH_TABLE_WIND && !SYNTH_CLAIR(p))   /* a WINDCORE sound */
#define SYNTH_WIND_V SYNTH_TABLE_V(SYNTH_TABLE_WIND)
#define SYNTH_CLAIR_RATIO(v) (1.0f + 0.25f * (float)(((v) * 68u + 63u) / 127u))   /* WAVE as Clair's ratio, 1..18 */
#define SYNTH_HORNS_MAX 4u
#define SYNTH_HORNS(v) (1u + (v) * SYNTH_HORNS_MAX / 128u)        /* WAVE's value as HORNS, 1..4 */
#define SYNTH_HORNS_V(h) ((((h) - 1u) * 128u + 64u) / SYNTH_HORNS_MAX)
/* WINDCORE's memory, the caller's (the FM-1's pool): per horn its engine's state (up to 2 KB) and its delay line
 * (2048 floats, 8 KB: F#1 at 44.1 kHz); 40 KB for the four. Fewer floats, fewer horns; none, WINDCORE silent */
#define SYNTH_WIND_ENG 576u              /* floats for an engine's state (wc_engine: 2088 B, its control caches included) */
#define SYNTH_WIND_LINE 2048u
#define SYNTH_WIND_PER (SYNTH_WIND_ENG + SYNTH_WIND_LINE)
#define SYNTH_WIND_BUF (SYNTH_HORNS_MAX * SYNTH_WIND_PER)
void synth_wind_buffer(float *buf, uint32_t n);
uint32_t synth_wind_sounding(void);
/* (0.19) each core's share of the voices' render, timed: a clock (the FM-1's plat_ticks24, per_us its ticks a
 * microsecond), then synth_core_pct(0 or 1): what the voices took on that core, % of the block's time, smoothed */
void synth_clock(uint32_t (*now)(void), uint32_t per_us);
uint32_t synth_core_pct(uint32_t k);      /* the horns sounding (not resting) */
extern const char *const SYNTH_TABLE_NAMES[SYNTH_TABLES];
#define SYNTH_CC_TABLE 30u
#define SYNTH_CC_MORPH 31u
#define SYNTH_CC_MMOD 85u

/* YARD's own sounds (app.c: first on PRESETS): their parameters; mono, one voice whatever PLAY says */
typedef struct {
    const char *name;
    uint8_t mono;
    uint8_t p[SP_N];
} synth_sound_t;
extern const synth_sound_t SYNTH_SOUNDS[];
extern const unsigned SYNTH_NSOUNDS;

void synth_rate(float sr);              /* another sample rate than the FM-1's 44.1 kHz (VIBE FM), before synth_init */
void synth_init(const uint8_t p[SP_N]);
void synth_event(uint32_t st, uint32_t d1, uint32_t d2);
/* n stereo frames into lr (24-bit), at gain (MASTER as the render gets it, 0..4096) */
#define SYNTH_BLOCK 256u                 /* frames synth_render renders at most (app.c checks APP_BLOCK against it) */
void synth_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void synth_panic(void);
/* mono 1: one voice, legato (a note over a held one slides, the envelope goes on); breath 1: CC2 or CC11 (any
 * channel) is the level and opens the filter, notes silent without it */
void synth_mode(uint32_t mono, uint32_t breath);
uint32_t synth_param(uint32_t which);   /* SP_*: the value the sound has now (a take may move it) */
void synth_set(uint32_t which, uint32_t v);
uint32_t synth_voices(void);
uint32_t synth_voices_active(void);      /* (0.17.2) held or releasing */
/* the second core: plat_cpu2_run / plat_cpu2_wait (the upper half of the voices there, while it sounds); 0: one core */
void synth_cores(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void));
uint32_t synth_split_blocks(void);     /* blocks the second core took part in (tests) */            /* voices with their gate open */
