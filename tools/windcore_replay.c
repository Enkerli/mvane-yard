/* SPDX-License-Identifier: GPL-3.0-only */
/* windcore_replay: a take from the FM-1 (take.mvt, as the page's "everything" archive holds it) played again through
 * one of YARD's sounds (HORN by default), block by block as the FM-1 renders it, timing each block on this computer
 * and counting the subnormal floats in the horns (their delay lines, mouths and vowel filters).
 *
 *   make windcore-replay TAKE=recording3.mvt [SOUND=HORN]
 *
 * Why: the FM-1 showed xruns on single notes just after a chord, while chords themselves were fine. A horn released
 * keeps working until a second of silence, and a decaying filter or delay line goes subnormal (below 1.2e-38),
 * which many FPUs (x86's too, by default) compute far slower. This prints, a second at a time: the slowest block
 * against the mean, the horns sounding, and the subnormals seen; so a change to the tails shows here first. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../app/synth.c"

static float wind_buf_[SYNTH_WIND_BUF];
#define BLK 64u                                  /* (the FM-1's audio block, 48 kHz) */
static int32_t lr[2 * BLK];

static int sub(float x) { return x != 0.0f && fabsf(x) < 1.17549435e-38f; }
static uint32_t subnormals(void)
{
    uint32_t k, i, n = 0;
    for (k = 0; k < wc_have; k++) {
        const wc_engine *e = wce[k];
        for (i = 0; i < SYNTH_WIND_LINE; i++)
            n += (uint32_t)sub(wc_line[k][i]);
        for (i = 0; i < 2u; i++)
            n += (uint32_t)(sub(e->mouth[i].s1) + sub(e->mouth[i].s2) + sub(e->vow[i].z1) + sub(e->vow[i].z2));
        for (i = 0; i < 5u; i++)
            n += (uint32_t)(sub(e->peaks[i].z1) + sub(e->peaks[i].z2));
        n += (uint32_t)(sub(e->scoopNow) + sub(e->respS) + sub(e->bl1) + sub(e->bl2) + sub(e->sh1) + sub(e->nz) +
                        sub(e->nzLo) + sub(e->nzR) + sub(e->nzRlo) + sub(e->uM) + sub(e->lp1) + sub(e->pC));
    }
    return n;
}
static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + 1e-9 * (double)t.tv_nsec;
}

int main(int argc, char **argv)
{
    const char *sound = argc > 2 ? argv[2] : "HORN";
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
    uint32_t hdr[4], *w, s, i, ev = 0, t_ms = 0, block = 0, sec_blocks = 0, sec_sub = 0, sec_horns = 0;
    double sec_max = 0.0, sec_sum = 0.0, all_max = 0.0, all_sum = 0.0;
    uint64_t sample = 0;
    if (!f || fread(hdr, 4, 4, f) != 4 || hdr[0] != 0x3154564Du) {
        fprintf(stderr, "usage: windcore_replay take.mvt [SOUND]\n");
        return 1;
    }
    w = malloc(4u * hdr[2]);
    if (!w || fread(w, 4, hdr[2], f) != hdr[2])
        return 1;
    fclose(f);
    for (s = 0; s < sizeof SYNTH_SOUNDS / sizeof SYNTH_SOUNDS[0]; s++)
        if (!strcmp(SYNTH_SOUNDS[s].name, sound))
            break;
    if (s == sizeof SYNTH_SOUNDS / sizeof SYNTH_SOUNDS[0]) {
        fprintf(stderr, "no sound %s\n", sound);
        return 1;
    }
    synth_rate(48000.0f);
    synth_wind_buffer(wind_buf_, SYNTH_WIND_BUF);
    synth_init(SYNTH_SOUNDS[s].p);
    synth_mode(SYNTH_SOUNDS[s].mono, 0);
    printf("%s: %u events, %.1f s, %s, blocks of %u at 48 kHz\n", argv[1], hdr[2], hdr[3] / 1000.0, sound, BLK);
    printf("  sec  slowest/mean block  horns  subnormals (a block's worst)\n");
    for (;;) {
        double t0, dt;
        uint32_t sb, horns;
        /* the events due by the end of this block (a take's times are milliseconds) */
        while (ev < hdr[2]) {
            uint32_t x = w[ev], st = (x >> 16) & 0xFFu, gap = st ? x >> 24 : ((x >> 24) << 16 | (x & 0xFFFFu));
            if ((uint64_t)(t_ms + gap) * 48u > sample + BLK)
                break;
            t_ms += gap, ev++;
            if (st)
                synth_event(st, (x >> 8) & 0x7Fu, x & 0x7Fu);
        }
        t0 = now_s();
        synth_render(lr, BLK, 4096u);
        dt = now_s() - t0;
        sample += BLK, block++, sec_blocks++;
        sec_max = dt > sec_max ? dt : sec_max, sec_sum += dt, all_sum += dt, all_max = dt > all_max ? dt : all_max;
        sb = subnormals(), horns = synth_wind_sounding();
        sec_sub = sb > sec_sub ? sb : sec_sub, sec_horns = horns > sec_horns ? horns : sec_horns;
        if (sample % 48000u < BLK) {
            printf("  %3u  %6.1f / %4.1f us      %u     %u\n", (unsigned)(sample / 48000u), sec_max * 1e6,
                   sec_sum / sec_blocks * 1e6, sec_horns, sec_sub);
            sec_max = sec_sum = 0.0, sec_blocks = sec_sub = sec_horns = 0;
        }
        if (ev >= hdr[2] && sample > (uint64_t)(hdr[3] + 3000u) * 48u)
            break;
    }
    (void)i;
    printf("all: %u blocks, slowest %.1f us, mean %.1f us (the FM-1's budget a block: %.0f us)\n", block, all_max * 1e6,
           all_sum / block * 1e6, BLK / 48000.0 * 1e6);
    return 0;
}
