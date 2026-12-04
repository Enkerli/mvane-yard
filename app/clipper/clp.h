/* SPDX-License-Identifier: GPL-3.0-only */
/* Clipper's synthesizer (isod89/clipper-fm1, after SLOOP and Felucca: app/clipper/src, vendored) inside mvane yard:
 * its 23 engines, their factory sounds, its voices, modulation and effects, as one part, fed by mvane yard's bus.
 * Its own unit (fm1.toml o2): Clipper's names stay in it. Main loop: clp_init, clp_select; the render: clp_event,
 * clp_render. */
#pragma once
#include <stdint.h>

void clp_init(void);
void clp_cores(uint32_t n);                   /* 2: the second core runs (plat_cpu2_set): half the voices there */
uint32_t clp_sounds(void);                    /* the factory sounds, by kind (bass, keys, organ, pad, lead, ...) */
const char *clp_sound_name(uint32_t i);       /* its name, 0 past the last */
const char *clp_sound_engine(uint32_t i);     /* its engine's name */
const char *clp_sound_kind(uint32_t i);
int clp_sound_mono(uint32_t i);              /* 1: a mono sound (legato) */
uint32_t clp_sound_key(uint32_t i);           /* engine << 8 | preset (tools) */
uint32_t clp_sound_cost(uint32_t i);
/* the families (by how each sound behaves: tools/clp_bank.c; its load: tools/clp_cost.c): 0 CHORDS EZ, 1 LEADS EZ,
 * 2 HITS EZ, 3 CHORDS HRD, 4 LEADS HRD, 5 HITS HRD, 6 OTHER; the list runs through them in that order */
uint32_t clp_sound_family(uint32_t i);
const char *clp_family_name(uint32_t f);
uint32_t clp_sound_kind_id(uint32_t i);       /* Clipper's kind: 0 BASS 1 KEYS 2 ORGAN 3 PAD 4 LEAD 5 PLUCK 6 STAB 7 FX 8 none */
void clp_bank_on(int on);                     /* 1 (default): by family; 0: as made, by engine (tools) */
uint32_t clp_sound_old_key(uint32_t i);       /* engine << 8 | preset of index i in the order before 0.10 */
uint32_t clp_sound_of_key(uint32_t key);      /* the index of a sound by its key now (clp_sounds(): none) */          /* 0 LIGHT, 1 MID, 2 HEAVY: its measured CPU (tools/clp_cost.c) */       /* BASS KEYS ORGN PAD LEAD PLCK STAB FX */
void clp_select(uint32_t i);
/* (0.11) the user's Clipper sounds: sound i loaded, then n of its parameters set (id: Clipper's P_*, its range), the
 * reverb's model (-1: as it is); clp_changes: what differs now from the factory sound as it loaded (the macros and
 * sends first), at most max; the reverb's model now; a parameter's label (an EDIT value: engine's); P_COUNT */
#define CLP_OV_MAX 14u
/* (0.17: "house effects for all factory sounds") the same sends and SPACE under every sound as it loads: v the
 * DRIVE CHORUS DELAY REVERB sends and SPACE (0..127; 0xFF: as each sound has it), rtype the reverb's model (-1: as it
 * is); on 0: none. They count as the sound's own (clp_changes leaves them out); a user sound's changes go over them */
void clp_house(int on, const uint8_t v[5], int32_t rtype);
/* (0.17.1: "expose LEVEL consistently across both engines") the sound's own LEVEL, over its factory trim (so
 * the trims can be measured again without losing it): half a dB a step, -36 (-18 dB) to +23 (+11.5 dB), 0 as each
 * sound loads. CC 29 sets it as YARD's LEVEL (64: 0 dB; 0, as YARD's from before it: 0 dB); a user sound keeps it as
 * the change CLP_ID_LEVEL (an id past Clipper's parameters: an earlier firmware leaves it out) */
#define CLP_ID_LEVEL 200u
#define CLP_LEVEL_LO (-36)
#define CLP_LEVEL_HI 23
int32_t clp_level(void);
uint32_t clp_voices_active(void);             /* (0.17.2) voices sounding, held or releasing (clp_voices: held) */
void clp_select_with(uint32_t i, const uint8_t *id, const int16_t *v, uint32_t n, int32_t rtype);
uint32_t clp_changes(uint8_t *id, int16_t *v, uint32_t max);
int32_t clp_reverb_type(void);
const char *clp_param_name(uint32_t i, uint32_t engine);
uint32_t clp_param_count(void);
int32_t clp_param_get(uint32_t id);
/* (0.11) the sound edited on the panel: pages 0 and 1 its engine's eight EDIT values, 2 its envelope; a value's
 * label, its text (an enum's name or the number), a turn of e detents (its new value) */
#define CLP_EDIT_PAGES 3u
const char *clp_edit_label(uint32_t page, uint32_t k);
void clp_edit_text(uint32_t page, uint32_t k, char *out);
int32_t clp_edit_turn(uint32_t page, uint32_t k, int32_t e);                  /* play sound i (main loop: the part switches at its next block) */
void clp_event(uint32_t st, uint32_t d1, uint32_t d2);   /* a MIDI message (render: before clp_render) */
void clp_render(int32_t *lr, uint32_t n, uint32_t master_q12);   /* n stereo frames, 24-bit, MASTER as the render has it */
void clp_fx_side(int32_t *lr, uint32_t n);       /* (0.20) the house effects on YARD's output (after synth_render) */
void clp_panic(void);
uint32_t clp_glide(void);                   /* the sound's GLIDE now, 0..127 (host checks) */
void clp_expr_on(int on);
void clp_trim_on(int on);                    /* 1 (default): each sound's trim (gen/clp_trim.h); 0: as Clipper made it */                    /* 1 (default): the sounds deaf to pressure or slide get a matrix slot for it (tools/clp_expr.c) */
uint32_t clp_voices(void);                  /* voices with their gate open */
void clp_mode(uint32_t mono, uint32_t breath);
uint32_t clp_macro(uint32_t i);              /* BRITE TIMBR MOTN SPACE as CC 16..19 set them: 0..127 */
uint32_t clp_fx(uint32_t i);                 /* DRIVE (CC 12) CHORUS (93) DELAY (94) REVERB (91) sends: 0..127 */
const char *clp_reverb_step(int32_t d);      /* the reverb's model, d steps on (0: as it is) -> its name */   /* mvane yard's SEL: mono legato; breath (CC2) the level */
const char *clp_reverb_name(int32_t rt);       /* (0.20) a reverb model's name; how many models (from 0) */
int32_t clp_reverb_models(void);
