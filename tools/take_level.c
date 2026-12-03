/* SPDX-License-Identifier: GPL-3.0-only */
/* take_level: a take from the FM-1 (an "everything" archive's .mvt) played through one sound, and its loudness every
 * 100 ms (K-weighted, 400 ms windows, as tools/loud_phrase.h measures), so the same playing can be compared across
 * sounds. The take's own changes of sound are ignored here: tools/take_level.py plays each stretch through the sound
 * that was on, and compares them.
 *
 *   build/desktop/take_level   take.mvt PLACE [nopress]   (YARD: PLACE in SYNTH_SOUNDS, as a take's code 0x0NNN)
 *   build/desktop/take_level_clp take.mvt PLACE [nopress] (Clipper: PLACE in clp's list, as a take's code 0x2NNN)
 *   make take-level TAKE=recording2.mvt
 * COMP=0|1|2 in the environment: POLY COMP OFF, HALF, FULL after the engine, as the FM-1 has it (GLO's setting).
 *
 * Prints a line per 100 ms: the time (s), the window's loudness (dB of full scale, -99 for silence) and the hop's peak
 * (dBFS, before the master limiter). nopress: the
 * take's pressure left out (channel and poly), to hear what pressure adds. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef TL_CLP
#include "clp.c"
int plat_cpu2_on(void) { return 0; }
int plat_cpu2_run(void (*f)(uint32_t), uint32_t a) { (void)f, (void)a; return 0; }
int plat_cpu2_wait(void) { return 0; }
#else
#include "../app/synth.c"
static float wind_buf_[SYNTH_WIND_BUF];
#endif
#include "loud_phrase.h"
#include "../app/vcomp.h"                 /* POLY COMP, as app.c runs it after the engine */

#define HOP 4410u                        /* 100 ms at 44.1 kHz */
static void ev(uint32_t st, uint32_t d1, uint32_t d2)
{
#ifdef TL_CLP
    clp_event(st, d1, d2);
#else
    synth_event(st, d1, d2);
#endif
}
static uint32_t comp;
static void ren(int32_t *lr, uint32_t n)
{
    static vcomp_t vc;
#ifdef TL_CLP
    clp_render(lr, n, 4096);
    vcomp_block(&vc, lr, n, comp, clp_voices(), clp_voices_active(), 44100.0f);
#else
    synth_render(lr, n, 4096u);
    vcomp_block(&vc, lr, n, comp, synth_voices(), synth_voices_active(), 44100.0f);
#endif
}

int main(int argc, char **argv)
{
    static int32_t lr[2 * LP_BLK];
    static double win[4];                /* the last four 100 ms hops' summed power */
    uint32_t hdr[4], *w, nw, place, i, e = 0, t_ms = 0, hop_n = 0, nh = 0;
    uint64_t sample = 0;
    double hop_p = 0.0, hop_pk = 0.0;
    int nopress = argc > 3 && !strcmp(argv[3], "nopress");
    lp_bq f[2][2];
    FILE *fp = argc > 2 ? fopen(argv[1], "rb") : 0;
    if (!fp || fread(hdr, 4, 4, fp) != 4 || hdr[0] != 0x3154564Du) {
        fprintf(stderr, "usage: take_level take.mvt PLACE [nopress]\n");
        return 1;
    }
    comp = getenv("COMP") ? (uint32_t)atoi(getenv("COMP")) : 0u;
    nw = hdr[2], place = (uint32_t)strtoul(argv[2], 0, 0);
    w = malloc(4u * nw + 4u);
    if (!w || fread(w, 4, nw, fp) != nw)
        return 1;
    fclose(fp);
#ifdef TL_CLP
    clp_init();
    clp_trim_on(1);
    if (place >= clp_sounds())
        return fprintf(stderr, "no Clipper sound %u\n", place), 1;
    clp_panic();
    clp_mode((uint32_t)clp_sound_mono(place), 0);
    clp_select(place);
    for (i = 0; i < 60u; i++)
        clp_render(lr, LP_BLK, 4096);
#else
    if (place >= SYNTH_NSOUNDS)
        return fprintf(stderr, "no YARD sound %u\n", place), 1;
    synth_wind_buffer(wind_buf_, SYNTH_WIND_BUF);
    synth_init(SYNTH_SOUNDS[place].p);
    synth_mode(SYNTH_SOUNDS[place].mono, 0);
#endif
    lp_kweight(f[0]), lp_kweight(f[1]);
    for (;;) {
        while (e < nw) {                 /* the events due by this block's end (a take's times are milliseconds) */
            uint32_t x = w[e], st = (x >> 16) & 0xFFu, gap = st ? x >> 24 : ((x >> 24) << 16 | (x & 0xFFFFu));
            if ((uint64_t)(t_ms + gap) * 441u > (sample + LP_BLK) * 10u)
                break;
            t_ms += gap, e++;
            if (st && (st & 0xF0u) != 0xC0u && !(nopress && ((st & 0xF0u) == 0xD0u || (st & 0xF0u) == 0xA0u)))
                ev(st, (x >> 8) & 0x7Fu, x & 0x7Fu);
        }
        ren(lr, LP_BLK);
        for (i = 0; i < LP_BLK; i++) {
            uint32_t c;
            for (c = 0; c < 2u; c++) {
                double x = lr[2u * i + c] / 8388608.0, y = lp_bq_run(&f[c][1], lp_bq_run(&f[c][0], x));
                hop_p += y * y, hop_pk = fabs(x) > hop_pk ? fabs(x) : hop_pk;
            }
            if (++hop_n == HOP) {
                double m;
                win[nh & 3u] = hop_p, nh++, hop_p = 0.0, hop_n = 0;
                m = (win[0] + win[1] + win[2] + win[3]) / (4.0 * HOP);
                printf("%.1f\t%.1f\t%.1f\n", nh * 0.1, m > 1e-10 ? -0.691 + 10.0 * log10(m) : -99.0,
                       20.0 * log10(hop_pk + 1e-9));
                hop_pk = 0.0;
            }
        }
        sample += LP_BLK;
        if (e >= nw && sample > (uint64_t)(hdr[3] + 2000u) * 441u / 10u)
            return 0;
    }
}
