/* SPDX-License-Identifier: GPL-3.0-only */
/* Each Clipper sound's loudness as the FM-1 plays it (trims on, MASTER full), for the same ordinary phrase
 * (tools/loud_phrase.h): velocity 100 and moderate pressure, then with no pressure. One line a sound:
 *   name engine mono trim_dB lufs lufs_nopressure peak momentary_max
 *   make loud
 * (0.17.1) --report: the measurements beside the calibration (tools/loud_report.py, make loud-report), a line a sound:
 *   name engine mono family trim_dB cal one att v64 v127 breath peak   (tab-separated)
 * cal: the phrase the trims were made from (chords, or a mono sound's line), its loudest 400 ms; one: a line of single
 * notes, 0.4 s each (velocity 100, pressure 64), its loudest 400 ms; att: single notes of 125 ms, their loudest 150 ms;
 * v64, v127: one at those velocities; breath: one with CC 2 at 80 in breath mode; peak: the hardest of them, dBFS */
#include <stdio.h>
#include <string.h>
#include "clp.c"
#include "loud_phrase.h"
int plat_cpu2_on(void) { return 0; }
int plat_cpu2_run(void (*f)(uint32_t), uint32_t a) { (void)f, (void)a; return 0; }
int plat_cpu2_wait(void) { return 0; }

static void ev(uint32_t a, uint32_t b, uint32_t c) { clp_event(a, b & 127u, c & 127u); }
static void ren(int32_t *lr, uint32_t n) { clp_render(lr, n, 4096); }

static void fresh(unsigned s, int mono, int breath)   /* the sound loaded anew, settled */
{
    static int32_t lr[2 * LP_BLK];
    unsigned b;
    clp_panic();
    clp_mode((uint32_t)mono, (uint32_t)breath);
    clp_select(s);
    for (b = 0; b < 60; b++)
        clp_render(lr, LP_BLK, 4096);
}
static int report(void)
{
    unsigned s, n = clp_sounds();
    for (s = 0; s < n; s++) {
        unsigned k = clp_sound_key(s), q = (k >> 8) < NENGINES && (k & 0xFFu) < 40u ? CLP_TRIM_Q15[k >> 8][k & 0xFFu] : 0;
        int mono = clp_sound_mono(s);
        double pk, worst = -99.0, cal, one, att, v64, v127, br;
#define PK (worst = pk > worst ? pk : worst)
        fresh(s, mono, 0), lp_play(ev, ren, mono, 100, 64, 0, &pk), cal = lp_mmax, PK;
        fresh(s, mono, 0), lp_line(ev, ren, 100, 64, 0, 0, 69, 0, &pk), one = lp_mmax, PK;
        fresh(s, mono, 0), lp_line(ev, ren, 100, 64, 0, 0, 22, 65, &pk), att = lp_wmax(0.15), PK;
        fresh(s, mono, 0), lp_line(ev, ren, 64, 64, 0, 0, 69, 0, &pk), v64 = lp_mmax, PK;
        fresh(s, mono, 0), lp_line(ev, ren, 127, 64, 0, 0, 69, 0, &pk), v127 = lp_mmax, PK;
        fresh(s, mono, 1), lp_line(ev, ren, 100, 64, 80, 0, 69, 0, &pk), br = lp_mmax, PK;
#undef PK
        printf("%s\t%s\t%d\t%s\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\n", clp_sound_name(s), clp_sound_engine(s),
               mono, clp_family_name(clp_sound_family(s)), q ? 20.0 * log10(q / 32768.0) : 0.0, cal, one, att, v64, v127, br, worst);
    }
    clp_mode(0, 0);
    return 0;
}

int main(int argc, char **argv)
{
    static int32_t lr[2 * LP_BLK];
    unsigned s, n, b;
    clp_init();
    clp_trim_on(1);
    if (argc > 1 && !strcmp(argv[1], "--report"))
        return report();
    n = clp_sounds();
    for (s = 0; s < n; s++) {
        unsigned k = clp_sound_key(s), q = (k >> 8) < NENGINES && (k & 0xFFu) < 40u ? CLP_TRIM_Q15[k >> 8][k & 0xFFu] : 0;
        int mono = clp_sound_mono(s);
        double pk, pk0, l, l0, mm;
        clp_panic();
        clp_select(s);
        for (b = 0; b < 40; b++)
            clp_render(lr, LP_BLK, 4096);
        l = lp_play(ev, ren, mono, 100, 64, 0, &pk);
        mm = lp_mmax;
        clp_panic();
        for (b = 0; b < 80; b++)
            clp_render(lr, LP_BLK, 4096);
        l0 = lp_play(ev, ren, mono, 100, 0, 0, &pk0);
        printf("%-16s %-8s %d %6.1f %6.1f %6.1f %6.1f %6.1f\n", clp_sound_name(s), clp_sound_engine(s), mono,
               q ? 20.0 * log10(q / 32768.0) : 0.0, l, l0, pk, mm);
    }
    return 0;
}
