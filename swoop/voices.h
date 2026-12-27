/* SPDX-License-Identifier: CC0-1.0 */
/* Swoop on the FM-1, the sound (voices.c): one lead voice that glides, three pad voices, each part on its own
 * Menagerie engine (core/mg.c); the app gives both parts the same sound (one sound for the lead and the pad). The app asks from the main loop; voices_render takes the asks at a block's start, in
 * the audio interrupt. */
#pragma once
#include <stdint.h>
#include "../core/mg_tables.h"

enum { PART_LEAD, PART_PAD };
void voices_sound(int part, int engine, const float *params, float level_db);  /* a part's sound, from the next block */
void voices_level(int part, float gain);                                       /* a part's level, 0..1 */
void voices_lead(int gate, float pitch, uint32_t vel);   /* the lead: gate, its pitch (a MIDI note, fractional), velocity */
void voices_pad(const uint8_t *notes, uint32_t n, uint32_t vel);   /* the pad's notes (n 0: the pad lets go) */
void voices_render(int32_t *lr, uint32_t n, uint32_t master_q12, float sr);
void voices_panic(void);
uint32_t voices_sounding(void);
