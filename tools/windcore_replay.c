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
#ifdef __SSE__
#include <xmmintrin.h>   /* (x86: its flag for a subnormal operand, any variable, anywhere in the render) */
#define DE_CLEAR() _mm_setcsr(_mm_getcsr() & ~2u)
#define DE_SEEN() ((_mm_getcsr() >> 1) & 1u)
#else
#define DE_CLEAR() ((void)0)
#define DE_SEEN() 0u
#endif
#include "../app/synth.c"

static float wind_buf_[SYNTH_WIND_BUF];
#define BLK 64u                                  /* (the FM-1's audio block, 48 kHz) */
static int32_t lr[2 * BLK];

static int sub(float x) { return x != 0.0f && fabsf(x) < 1.17549435e-38f; }
/* the FM-1's two cores, emulated: the job synth_render hands the second core runs here at once, timed apart; a
 * block's time on the FM-1 is the longer of the two shares */
static double now_s(void);
static double job_s;
static uint32_t handed;
static int cpu2_run_(void (*fn)(uint32_t), uint32_t arg)
{
    double t0 = now_s();
    fn(arg);
    job_s += now_s() - t0, handed++;
    return 1;
}
static int cpu2_wait_(void) { return 0; }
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

/* one pass of the take: each block's time into t[]; on the first pass, the horns sounding and each block's events */
static uint32_t *w, nw, len_ms;
/* subs[]: the horns' subnormal fields, and (bit 16) whether the processor met any subnormal in the block */
static uint8_t *horns_at, *ev_at, *off_at;
static uint32_t pass(uint32_t s, double *t, int first, uint32_t *subs)
{
    uint32_t ev = 0, t_ms = 0, block = 0;
    uint64_t sample = 0;
    synth_rate(48000.0f);
    synth_wind_buffer(wind_buf_, SYNTH_WIND_BUF);
    synth_init(SYNTH_SOUNDS[s].p);
    synth_mode(SYNTH_SOUNDS[s].mono, 0);
    synth_cores(cpu2_run_, cpu2_wait_);
    for (;;) {
        double t0;
        while (ev < nw) {        /* the events due by the end of this block (a take's times are milliseconds) */
            uint32_t x = w[ev], st = (x >> 16) & 0xFFu, gap = st ? x >> 24 : ((x >> 24) << 16 | (x & 0xFFFFu));
            if ((uint64_t)(t_ms + gap) * 48u > sample + BLK)
                break;
            t_ms += gap, ev++;
            if (st) {
                uint32_t d1 = (x >> 8) & 0x7Fu, d2 = x & 0x7Fu;
                if (first && (st & 0xF0u) != 0xD0u)
                    ev_at[block]++;
                if (first && ((st & 0xF0u) == 0x80u || ((st & 0xF0u) == 0x90u && !d2)))
                    off_at[block]++;
                synth_event(st, d1, d2);
            }
        }
        DE_CLEAR();
        job_s = 0.0;
        t0 = now_s();
        synth_render(lr, BLK, 4096u);
        t0 = now_s() - t0 - job_s;       /* the first core's share; the second's is job_s */
        t[block] = t0 > job_s ? t0 : job_s;
        if (first)
            horns_at[block] = (uint8_t)synth_wind_sounding(), subs[block] = subnormals() + (DE_SEEN() << 16);
        sample += BLK, block++;
        if (ev >= nw && sample > (uint64_t)(len_ms + 3000u) * 48u)
            return block;
    }
}

int main(int argc, char **argv)
{
    const char *sound = argc > 2 ? argv[2] : "HORN";
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
    uint32_t hdr[4], s, b, r, nb = 0, cap, *subs, sec;
    double *best, *t, all_sum = 0.0;
    if (!f || fread(hdr, 4, 4, f) != 4 || hdr[0] != 0x3154564Du) {
        fprintf(stderr, "usage: windcore_replay take.mvt [SOUND]\n");
        return 1;
    }
    nw = hdr[2], len_ms = hdr[3];
    w = malloc(4u * nw);
    if (!w || fread(w, 4, nw, f) != nw)
        return 1;
    fclose(f);
    for (s = 0; s < sizeof SYNTH_SOUNDS / sizeof SYNTH_SOUNDS[0]; s++)
        if (!strcmp(SYNTH_SOUNDS[s].name, sound))
            break;
    if (s == sizeof SYNTH_SOUNDS / sizeof SYNTH_SOUNDS[0]) {
        fprintf(stderr, "no sound %s\n", sound);
        return 1;
    }
    cap = (len_ms + 4000u) * 48u / BLK + 2u;
    best = malloc(cap * sizeof *best), t = malloc(cap * sizeof *t), subs = malloc(cap * 4u);
    horns_at = calloc(cap, 1), ev_at = calloc(cap, 1), off_at = calloc(cap, 1);
    /* the take five times, each block's fastest kept: this computer's interruptions gone, the code's own cost left */
    for (r = 0; r < 5u; r++) {
        nb = pass(s, t, r == 0, subs);
        for (b = 0; b < nb; b++)
            best[b] = r == 0 || t[b] < best[b] ? t[b] : best[b];
    }
    printf("%s: %u events, %.1f s, %s, blocks of %u at 48 kHz (each block's fastest of 5 runs)\n", argv[1], nw,
           len_ms / 1000.0, sound, BLK);
    printf("  sec  slowest/mean block  horns  subnormals  releases  (blocks meeting subnormals)\n");
    for (sec = 0; sec * 750u < nb; sec++) {
        double mx = 0.0, sum = 0.0;
        uint32_t n = 0, h = 0, sb = 0, off = 0, de = 0;
        for (b = sec * 750u; b < nb && b < (sec + 1u) * 750u; b++, n++) {
            mx = best[b] > mx ? best[b] : mx, sum += best[b];
            h = horns_at[b] > h ? horns_at[b] : h, off += off_at[b];
            sb = (subs[b] & 0xFFFFu) > sb ? subs[b] & 0xFFFFu : sb, de += subs[b] >> 16;
        }
        printf("  %3u  %6.1f / %4.1f us      %u     %3u        %u        %u\n", sec, mx * 1e6, sum / n * 1e6, h, sb, off, de);
    }
    /* the slowest blocks, and what had just happened */
    printf("the 12 slowest blocks: time, cost, horns, events in the 4 blocks before (releases)\n");
    for (r = 0; r < 12u; r++) {
        uint32_t m = 0, e = 0, o = 0, j;
        for (b = 1; b < nb; b++)
            if (best[b] > best[m])
                m = b;
        for (j = m >= 4u ? m - 4u : 0u; j <= m; j++)
            e += ev_at[j], o += off_at[j];
        printf("  %7.3f s  %6.1f us  %u  %u (%u)\n", m * (double)BLK / 48000.0, best[m] * 1e6, horns_at[m], e, o);
        best[m] = -best[m];
    }
    for (b = 0; b < nb; b++)
        all_sum += fabs(best[b]);
    printf("all: %u blocks, mean %.1f us (the FM-1's budget a block: %.0f us)\n", nb, all_sum / nb * 1e6,
           BLK / 48000.0 * 1e6);
    return 0;
}
