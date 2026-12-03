/* SPDX-License-Identifier: GPL-3.0-only */
/* glide_test (0.20): which sounds glide, and how. For every sound, C4 then G4, four ways, and the pitch followed every
 * 10 ms (YIN); a way "glides" when the pitch passes through the notes in between (a glide), not when it jumps (two
 * notes, a tail and the new one, or one after the other):
 *   ENG   poly, the engine's own GLIDE: C let go and G started at the same moment (CHORDS' voice leading does this)
 *   OVL   poly, legato as one plays it: G starts while C is still held, C let go 60 ms later
 *   MONO  the sound in mono, legato (G while C is held)
 *   BEND  GLIDE 0; G alone on its own channel, bent to C at its start and eased back to 0 over 200 ms (MPE glide's
 *         way): whether the sound follows a note's own bend at all
 *   MLEG  the legato glide in mono, as app.c plays it (0.20): GLIDE 0, C held on its channel, G on another bent to C
 *         as it comes in, eased back: one glide, from C (not from C less 7, nor a slide on top of the bend)
 *   build/desktop/glide_test       (YARD's sounds)    build/desktop/glide_test_clp   (Clipper's)
 *   make glide-test
 * A line a sound: its place, name, then G (glides), - (jumps), ? (no pitch found: a noise, a drum, a silent sound),
 * L (MLEG: glided, but from under C). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef TL_CLP
#include "clp.c"
int plat_cpu2_on(void) { return 0; }
int plat_cpu2_run(void (*f)(uint32_t), uint32_t a) { (void)f, (void)a; return 0; }
int plat_cpu2_wait(void) { return 0; }
#else
#include "../app/synth.c"
static float wind_buf_[SYNTH_WIND_BUF];
#endif

#define SR_ 44100.0
#define GL 100u                         /* GLIDE for ENG, OVL, MONO: about half a second (either engine) */
#define BLK 64u
#define NMAX (44100u * 2u)
static float out[NMAX];
static uint32_t nout;

static void ev(uint32_t st, uint32_t d1, uint32_t d2)
{
#ifdef TL_CLP
    clp_event(st, d1 & 127u, d2 & 127u);
#else
    synth_event(st, d1 & 127u, d2 & 127u);
#endif
}
static void ren_ms(uint32_t ms)
{
    static int32_t lr[2 * BLK];
    uint32_t b, i, nb = (uint32_t)(ms * SR_ / 1000.0 / BLK + 0.5);
    for (b = 0; b < nb; b++) {
#ifdef TL_CLP
        clp_render(lr, BLK, 4096);
#else
        synth_render(lr, BLK, 4096u);
#endif
        for (i = 0; i < BLK && nout < NMAX; i++)
            out[nout++] = (float)lr[2u * i] / 8388608.0f;
    }
}
static void bend_to(uint32_t ch, double semis)      /* the member channel's bend, 48 semitones its range (as the app's) */
{
    int32_t v = 8192 + (int32_t)lround(semis * 8192.0 / 48.0);
    v = v < 0 ? 0 : v > 16383 ? 16383 : v;
    ev(0xE0u | ch, (uint32_t)v & 0x7Fu, (uint32_t)v >> 7);
}
static void fresh(unsigned s, int mono, uint32_t glide)
{
    static int32_t lr[2 * BLK];
    unsigned b;
#ifdef TL_CLP
    clp_panic();
    clp_mode((uint32_t)mono, 0);
    clp_select(s);
    for (b = 0; b < 60u; b++)
        clp_render(lr, BLK, 4096);
    ev(0xB0, 5, glide);                          /* GLIDE: the PLAY page's, as app.c sends it after a load */
#else
    synth_panic();
    memset(vc, 0, sizeof vc);                   /* (no voice remembers a note from the test before) */
    synth_wind_buffer(wind_buf_, SYNTH_WIND_BUF);
    synth_init(SYNTH_SOUNDS[s].p);
    synth_mode((uint32_t)(mono | SYNTH_SOUNDS[s].mono), 0);
    synth_event(0xB0, SYNTH_CC_GLIDE, glide);
    for (b = 0; b < 4u; b++)
        synth_render(lr, BLK, 4096u);
#endif
    nout = 0;
}

/* YIN on 2048 samples at sample a: the pitch as a MIDI note, or -1 */
static double yin(uint32_t a)
{
    static float d[1100];
    const uint32_t W = 2048u, LO = 20u, HI = 1000u;
    uint32_t t, j;
    double run = 0.0, e = 0.0;
    if (a + W + HI > nout)
        return -1.0;
    for (j = 0; j < W; j++)
        e += (double)out[a + j] * out[a + j];
    if (e < 1e-7 * W)
        return -1.0;
    d[0] = 1.0f;
    for (t = 1; t < HI; t++) {
        double s = 0.0;
        for (j = 0; j < W; j++) {
            double x = (double)out[a + j] - out[a + j + t];
            s += x * x;
        }
        run += s;
        d[t] = (float)(run > 0.0 ? s * t / run : 1.0);
    }
    for (t = LO; t < HI - 1u; t++)
        if (d[t] < 0.2f) {
            double p;
            while (t + 1u < HI - 1u && d[t + 1u] < d[t])
                t++;
            p = t + 0.5 * (d[t - 1] - d[t + 1]) / (d[t - 1] - 2.0 * d[t] + d[t + 1] + 1e-12);
            return 69.0 + 12.0 * log2(SR_ / p / 440.0);
        }
    return -1.0;
}
/* the transition at sample at: did the pitch pass between C and G (as each sounds alone: pa before, pb at the end)? */
static char judge(uint32_t at, int alone)
{
    uint32_t a, seen = 0, mid = 0;
    double pa = yin(at > 6000u ? at - 6000u : 0u), pb = yin(nout - 2048u - 1000u - 10u), c;
    if (alone && pb >= 0.0)
        pa = pb - 7.0;                           /* (G alone, bent from C: C as G's pitch less 7) */
    if (pa < 0.0 || pb < 0.0)
        return '?';
    c = pa + 3.5;                                /* (G is 7 up from C: the middle is 3.5 over C as it sounds) */
    for (a = at; a + 3048u < nout && a < at + (uint32_t)(0.35 * SR_); a += 441u) {
        double p = yin(a), q;
        if (p < 0.0)
            continue;
        seen++;
        if (getenv("TRACE"))
            fprintf(stderr, " %.1f", p);
        q = p - 12.0 * round((p - c) / 12.0);    /* (an octave off: folded to the nearest copy) */
        mid += q > pa + 0.4 && q < pa + 6.6;   /* (between C and G, as each sounds: not either) */
    }
    if (getenv("TRACE"))
        fprintf(stderr, "  [pa %.1f pb %.1f]\n", pa, pb);
    return !seen ? '?' : mid >= 3u ? 'G' : '-';
}

/* MLEG: as judge, and the first pitch after the change near C (as it sounds before), not 7 under it */
static char judge_from(uint32_t at)
{
    double pa = yin(at > 6000u ? at - 6000u : 0u), p0 = yin(at + 441u);
    char g = judge(at, 0);
    if (g == 'G' && pa >= 0.0 && p0 >= 0.0 && p0 - 12.0 * round((p0 - pa) / 12.0) < pa - 1.5)   /* (an octave off:
                                                                                                * folded) */
        return 'L';                              /* (started low: a slide on top of the bend) */
    return g;
}
static char way(unsigned s, int k)
{
    uint32_t at;
    switch (k) {
    case 0:                                      /* ENG */
        fresh(s, 0, GL);
        ev(0x91, 60, 100), ren_ms(300);
        at = nout, ev(0x81, 60, 0), ev(0x91, 67, 100), ren_ms(700), ev(0x81, 67, 0);
        break;
    case 1:                                      /* OVL */
        fresh(s, 0, GL);
        ev(0x91, 60, 100), ren_ms(300);
        at = nout, ev(0x92, 67, 100), ren_ms(60), ev(0x81, 60, 0), ren_ms(640), ev(0x82, 67, 0);
        break;
    case 2:                                      /* MONO */
        fresh(s, 1, GL);
        ev(0x91, 60, 100), ren_ms(300);
        at = nout, ev(0x92, 67, 100), ren_ms(60), ev(0x81, 60, 0), ren_ms(640), ev(0x82, 67, 0);
        break;
    default: {                                   /* BEND, MLEG */
        uint32_t i;
        fresh(s, k == 4, 0);
        if (k == 4)
            ev(0x91, 60, 100), ren_ms(300);
        bend_to(2, -7.0);
        if (k == 3)
            ren_ms(20);
        at = nout, ev(0x92, 67, 100);
        for (i = 1; i <= 25u; i++) {             /* 8 ms steps, smoothstep, as glide_tick */
            double x = i / 25.0;
            ren_ms(8);
            bend_to(2, -7.0 * (1.0 - x * x * (3.0 - 2.0 * x)));
        }
        ren_ms(500), ev(0x82, 67, 0), ev(0x81, 60, 0), bend_to(2, 0.0);
    }
    }
    return k == 4 ? judge_from(at) : judge(at, k == 3);
}

int main(void)
{
    unsigned s, n;
#ifdef TL_CLP
    clp_init();
    clp_trim_on(1);
    n = clp_sounds();
#else
    n = SYNTH_NSOUNDS;
#endif
    printf("place\tname\tENG\tOVL\tMONO\tBEND\tMLEG\n");
    for (s = getenv("ONLY") ? (unsigned)atoi(getenv("ONLY")) : 0u; s < n; s++) {
        char r[5];
        int k;
        for (k = 0; k < 5; k++)
            r[k] = way(s, k);
#ifdef TL_CLP
        printf("%u\t%s %s\t%c\t%c\t%c\t%c\t%c\n", s, clp_sound_engine(s), clp_sound_name(s), r[0], r[1], r[2], r[3], r[4]);
#else
        printf("%u\t%s\t%c\t%c\t%c\t%c\t%c\n", s, SYNTH_SOUNDS[s].name, r[0], r[1], r[2], r[3], r[4]);
#endif
        fflush(stdout);
        if (getenv("ONLY"))
            break;
    }
    return 0;
}
