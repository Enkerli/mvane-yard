/* SPDX-License-Identifier: GPL-3.0-only */
/* The house reverb's models on this computer (0.22, CUSHN): each one's impulse response, written as raw float32
 * stereo at 44.1 kHz for tools/cushn_measure.py (decay per octave, echo density, ringing, as Vane's Cushion measures
 * itself), and each one's cost a block, timed with the sends full of noise. The FM-1's figure: about 1.25% of the
 * FM-1 a microsecond here (tools/clp_cost.c's fit).
 *   make cushn-measure */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "clp.c"
int plat_cpu2_on(void) { return 0; }
int plat_cpu2_run(void (*f)(uint32_t), uint32_t a) { (void)f, (void)a; return 0; }
int plat_cpu2_wait(void) { return 0; }
static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}
static int32_t z[CTL], rin[CTL], wl[CTL], wr[CTL];
static void model(int32_t rt, int32_t size, int32_t damp, int32_t pre)
{
    uint32_t b;
    song.g[G_RTYPE] = (int16_t)rt, song.g[G_RSIZE] = (int16_t)size, song.g[G_RDAMP] = (int16_t)damp;
    song.g[G_RPRE] = (int16_t)pre;
    for (b = 0; b < 400u; b++)                          /* (past any change of family's fade, and its tail) */
        fx_buses(z, z, z, wl, wr, CTL);
}
int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    static const char *const NAME[5] = {"room", "plate", "hall", "shimmer", "cushn"};
    int32_t rt, size = argc > 2 ? atoi(argv[2]) : 64, damp = argc > 3 ? atoi(argv[3]) : 60;
    uint32_t b, i, r, seed = 1;
    clp_init();
    for (rt = 0; rt < 5; rt++) {
        char path[512];
        FILE *f;
        double t0, us;
        for (r = 0; r < 2u; r++) {                      /* the impulse response, then a burst of noise (20 ms) */
        model(rt, size, damp, 0);
        snprintf(path, sizeof path, "%s/%s_%s.f32", dir, r ? "burst" : "ir", NAME[rt]);
        f = fopen(path, "wb");
        for (b = 0; b < 44100u * 4u / CTL; b++) {       /* 4 s */
            for (i = 0; i < CTL; i++)
                if (r)
                    seed = seed * 1664525u + 1013904223u, rin[i] = b < 28u ? (int32_t)(seed >> 16) - 32768 : 0;
                else
                    rin[i] = b == 0 && i == 0 ? 32767 * 2 : 0;
            memset(wl, 0, sizeof wl), memset(wr, 0, sizeof wr);
            fx_buses(z, z, rin, wl, wr, CTL);
            for (i = 0; i < CTL; i++) {
                float s[2] = {wl[i] / 32768.0f, wr[i] / 32768.0f};
                fwrite(s, sizeof s, 1, f);
            }
        }
        fclose(f);
        }
        us = 1e9;
        for (r = 0; r < 15u; r++) {                     /* (the best of 15 runs: the least disturbed) */
            t0 = now();
            for (b = 0; b < 20000u; b++) {
                for (i = 0; i < CTL; i++)
                    seed = seed * 1664525u + 1013904223u, rin[i] = (int32_t)(seed >> 20) - 2048;
                fx_buses(z, z, rin, wl, wr, CTL);
            }
            t0 = (now() - t0) * 1e6 / 20000.0;
            us = t0 < us ? t0 : us;
        }
        printf("%-8s %.2f us a block (the whole bus, chorus and delay idle)\n", NAME[rt], us);
    }
    /* the knobs turned while noise plays: each model, each of SIZE, DAMP and PRE jumping every 150 ms between two
     * values (and a run with the knobs still), 3 s each, for cushn_measure.py's clicks */
    for (rt = 0; rt < 5; rt++) {
        static const char *const KN[4] = {"still", "size", "damp", "pre"};
        static const int16_t LO[4] = {0, 30, 10, 0}, HI[4] = {0, 110, 120, 40};
        uint32_t kn;
        for (kn = 0; kn < 4u; kn++) {
            char path[512];
            FILE *f;
            model(rt, kn == 1u ? LO[1] : size, kn == 2u ? LO[2] : damp, 0);
            snprintf(path, sizeof path, "%s/knob_%s_%s.f32", dir, NAME[rt], KN[kn]);
            f = fopen(path, "wb");
            for (b = 0; b < 44100u * 3u / CTL; b++) {
                int16_t v = (b / (44100u * 15u / 100u / CTL)) & 1u ? HI[kn] : LO[kn];
                if (kn == 1u) song.g[G_RSIZE] = v;
                if (kn == 2u) song.g[G_RDAMP] = v;
                if (kn == 3u) song.g[G_RPRE] = v;
                for (i = 0; i < CTL; i++)
                    seed = seed * 1664525u + 1013904223u, rin[i] = ((int32_t)(seed >> 16) - 32768) >> 2;
                memset(wl, 0, sizeof wl), memset(wr, 0, sizeof wr);
                fx_buses(z, z, rin, wl, wr, CTL);
                for (i = 0; i < CTL; i++) {
                    float o[2] = {wl[i] / 32768.0f, wr[i] / 32768.0f};
                    fwrite(o, sizeof o, 1, f);
                }
            }
            fclose(f);
        }
    }
    return 0;
}
