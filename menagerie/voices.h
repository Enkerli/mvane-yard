/* SPDX-License-Identifier: CC0-1.0 */
/* Menagerie on the FM-1, the sound (voices.c): what the app asks of it. voices_ask, voices_event and voices_drift from
 * the main loop; voices_midi and voices_render in the audio interrupt (voices_render takes the asks first). */
#pragma once
#include <stdint.h>
#include "../core/mg_tables.h"

void voices_ask(int engine, const float *params, float level_db);   /* another sound (or new settings), from the next block */
void voices_event(uint32_t st, uint32_t d1, uint32_t d2);           /* a key's message, queued for the next block */
void voices_drift(int on);
void voices_midi(uint32_t st, uint32_t d1, uint32_t d2);            /* MIDI in (the render's) */
void voices_render(int32_t *lr, uint32_t n, uint32_t master_q12, float sr);
void voices_panic(void);
uint32_t voices_sounding(void);
float voices_to_unit(int engine, uint32_t which, float v);
float voices_from_unit(int engine, uint32_t which, float u);
