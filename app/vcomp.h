/* SPDX-License-Identifier: GPL-3.0-only */
/* POLY COMP, voice-count compensation (0.17.2, Alex: the ARP's single notes at MASTER 100% 12 to 14 dB under his
 * block chords on the same sound, so the headphones distort on chords when the ARP is loud enough): the engines'
 * output eased down as more notes are held, by N^-a (N the voices with their gate open): HALF a = 0.25 (five notes
 * -3.5 dB), FULL a = 0.5 (five notes -7 dB, about what five notes add over one). A single note, an ARP's step, a
 * mono sound: untouched. It follows how many notes are held, never the level: velocity, pressure, breath and the
 * envelopes answer as before (not an automatic gain). Down at once (10 ms) when notes are added; back up only as
 * the notes let go have died away: at once if nothing else sounds, slowly (0.6 s) over ringing tails, not at all
 * while nothing is held (a chord's tails keep the gain they had: they never swell). Shared by the FM-1 (app.c) and
 * the native port; after the engine, before LOUD. */
#ifndef MVANE_VCOMP_H
#define MVANE_VCOMP_H
#include <stdint.h>
#include "fastmath.h"

#define VCOMP_STEPS 3u                   /* OFF, HALF, FULL */
static const char *const VCOMP_NAMES[VCOMP_STEPS] = {"OFF", "HALF", "FULL"};
static const float VCOMP_A[VCOMP_STEPS] = {0.0f, 0.25f, 0.5f};

typedef struct { float g; } vcomp_t;

/* lr: n stereo frames, 24-bit in int32; gated: voices held (gate open), active: voices sounding (held or releasing) */
static void vcomp_block(vcomp_t *s, int32_t *lr, uint32_t n, uint32_t step, uint32_t gated, uint32_t active, float sr)
{
    float t, g0, g1, a;
    uint32_t i;
    if (!step || step >= VCOMP_STEPS || !n) {
        s->g = 1.0f;
        return;
    }
    if (s->g <= 0.0f || s->g > 1.0f)
        s->g = 1.0f;
    t = gated > 1u ? fm_powf((float)gated, -VCOMP_A[step]) : 1.0f;
    g0 = s->g;
    if (!active)
        a = 1.0f;                        /* nothing sounds: as a single note will want it */
    else if (t < g0)
        a = 1.0f - fm_expf(-(float)n / (0.010f * sr));
    else if (!gated)
        a = 0.0f;                        /* only tails: they keep their gain */
    else if (active > gated)
        a = 1.0f - fm_expf(-(float)n / (0.6f * sr));
    else
        a = 1.0f;
    g1 = g0 + (t - g0) * a;
    s->g = g1;
    if (g0 == 1.0f && g1 == 1.0f)
        return;
    for (i = 0; i < n; i++) {
        float g = g0 + (g1 - g0) * (float)(i + 1u) / (float)n;
        lr[2u * i] = (int32_t)((float)lr[2u * i] * g);
        lr[2u * i + 1u] = (int32_t)((float)lr[2u * i + 1u] * g);
    }
}
#endif
