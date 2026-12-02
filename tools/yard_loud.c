/* SPDX-License-Identifier: GPL-3.0-only */
/* YARD's factory sounds' loudness, for the same ordinary phrase as Clipper's (tools/loud_phrase.h, tools/clp_loud.c):
 *   name engine mono trim_dB lufs lufs_nopressure peak momentary_max   (the same columns; engine YARD, trim 0)
 *   make loud
 * (0.17.1) --report: as tools/clp_loud.c's, the same columns (family: as PRESETS lists YARD's: mono LEADS EZ, PLUCK 64
 * or more HITS EZ, else CHORDS EZ) */
#include <stdio.h>
#include <string.h>
#include "../app/synth.c"
static float wind_buf_[SYNTH_WIND_BUF];   /* (0.19) WINDCORE's delay line */
#include "loud_phrase.h"
static void ev(uint32_t a, uint32_t b, uint32_t c) { synth_event(a, b & 127u, c & 127u); }
static void ren(int32_t *lr, uint32_t n) { synth_render(lr, n, 4096u); }
static void fresh(unsigned s, int breath)
{
    synth_wind_buffer(wind_buf_, SYNTH_WIND_BUF);
    synth_init(SYNTH_SOUNDS[s].p);
    synth_mode(SYNTH_SOUNDS[s].mono, (uint32_t)breath);
}
static int report(void)
{
    unsigned s;
    for (s = 0; s < SYNTH_NSOUNDS; s++) {
        const synth_sound_t *y = &SYNTH_SOUNDS[s];
        unsigned off = y->p[SP_SUB] > 60u ? 24u : 0u;
        int mono = y->mono;
        const char *fam = SYNTH_TABLE(y->p[SP_TABLE]) == SYNTH_TABLE_WIND ? "LEADS HRD"
                          : mono ? "LEADS EZ" : y->p[SP_PLUCK] >= 64u ? "HITS EZ" : "CHORDS EZ";
        double pk, worst = -99.0, cal, one, att, v64, v127, br;
#define PK (worst = pk > worst ? pk : worst)
        fresh(s, 0), lp_play(ev, ren, mono, 100, 64, off, &pk), cal = lp_mmax, PK;
        fresh(s, 0), lp_line(ev, ren, 100, 64, 0, off, 69, 0, &pk), one = lp_mmax, PK;
        fresh(s, 0), lp_line(ev, ren, 100, 64, 0, off, 22, 65, &pk), att = lp_wmax(0.15), PK;
        fresh(s, 0), lp_line(ev, ren, 64, 64, 0, off, 69, 0, &pk), v64 = lp_mmax, PK;
        fresh(s, 0), lp_line(ev, ren, 127, 64, 0, off, 69, 0, &pk), v127 = lp_mmax, PK;
        fresh(s, 1), lp_line(ev, ren, 100, 64, 80, off, 69, 0, &pk), br = lp_mmax, PK;
#undef PK
        printf("%s\t%s\t%d\t%s\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\n", y->name, "YARD", mono, fam,
               (y->p[SP_LEVEL] ? (int)y->p[SP_LEVEL] - 64 : 0) / 2.0, cal, one, att, v64, v127, br, worst);
    }
    return 0;
}
static int real(void)                    /* (0.17.1) as clp_loud.c --real: engine 255, preset the sound's place */
{
    unsigned s;
    for (s = 0; s < SYNTH_NSOUNDS; s++) {
        const synth_sound_t *y = &SYNTH_SOUNDS[s];
        unsigned off = y->p[SP_SUB] > 60u ? 24u : 0u;
        double pk, arp, line, chord;
        double a12, a24, line64;
        fresh(s, 0), a12 = lp_line(ev, ren, 60, 0, 0, off - 12u, 11, 11, &pk);
        fresh(s, 0), a24 = lp_line(ev, ren, 60, 0, 0, off - 24u, 11, 11, &pk);
        arp = 10.0 * log10((pow(10.0, a12 / 10.0) + pow(10.0, a24 / 10.0)) / 2.0);
        fresh(s, 0), lp_line(ev, ren, 64, 0, 0, off, 69, 0, &pk), line = lp_mmax;
        fresh(s, 0), lp_line(ev, ren, 64, 64, 0, off, 69, 0, &pk), line64 = lp_mmax;
        fresh(s, 0), lp_play(ev, ren, y->mono, 64, 0, off, &pk), chord = lp_mmax;
        printf("%s\t255\t%u\t%d\t%.2f\t%.2f\t%.2f\t%.2f\n", y->name, s, y->mono, arp, line, chord, line64);
    }
    return 0;
}
int main(int argc, char **argv)
{
    unsigned s;
    if (argc > 1 && !strcmp(argv[1], "--real"))
        return real();
    if (argc > 1 && !strcmp(argv[1], "--report"))
        return report();
    for (s = 0; s < SYNTH_NSOUNDS; s++) {
        double pk, pk0, l, l0, mm;
        unsigned off = SYNTH_SOUNDS[s].p[SP_SUB] > 60u ? 24u : 0u;
        synth_wind_buffer(wind_buf_, SYNTH_WIND_BUF);
        synth_init(SYNTH_SOUNDS[s].p);
        synth_mode(SYNTH_SOUNDS[s].mono, 0);
        l = lp_play(ev, ren, SYNTH_SOUNDS[s].mono, 100, 64, off, &pk);
        mm = lp_mmax;
        synth_wind_buffer(wind_buf_, SYNTH_WIND_BUF);
        synth_init(SYNTH_SOUNDS[s].p);
        synth_mode(SYNTH_SOUNDS[s].mono, 0);
        l0 = lp_play(ev, ren, SYNTH_SOUNDS[s].mono, 100, 0, off, &pk0);
        printf("%-16s %-8s %d %6.1f %6.1f %6.1f %6.1f %6.1f\n", SYNTH_SOUNDS[s].name, "YARD", SYNTH_SOUNDS[s].mono, 0.0, l, l0, pk, mm);
    }
    return 0;
}
