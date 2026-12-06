/* SPDX-License-Identifier: GPL-3.0-only */
/* (0.22) The house reverb's tanks alone, timed as a small in-order core would run them: built for size, without
 * vectors or unrolling (make cushn-cost), the sends full of noise, the best of 15 runs. The plate is the yardstick: it
 * ran on the FM-1 under four horns without xruns; CUSHN (0.22 as first built) did not. Prints each one's time a block
 * and its ratio to the plate's.
 *   make cushn-cost */
#include <stdio.h>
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
static int32_t rin[CTL], wl[CTL], wr[CTL];
static double run(int cushn)
{
    uint32_t b, i, r, seed = 1;
    double best = 1e9;
    song.g[G_RTYPE] = cushn ? RT_CUSHN : RT_PLATE, song.g[G_RSIZE] = 64, song.g[G_RDAMP] = 60, song.g[G_RPRE] = 20;
    pl.ready = 0, cu.ready = 0;
    for (r = 0; r < 15u; r++) {
        double t0 = now();
        for (b = 0; b < 20000u; b++) {
            for (i = 0; i < CTL; i++)
                seed = seed * 1664525u + 1013904223u, rin[i] = (int32_t)(seed >> 20) - 2048;
            if (cushn)
                cushion_run(rin, wl, wr, CTL, 32767, 32767);
            else
                plate_run(rin, wl, wr, CTL, 32767, 32767);
        }
        t0 = (now() - t0) * 1e6 / 20000.0;
        best = t0 < best ? t0 : best;
    }
    return best;
}
int main(void)
{
    double p, c;
    clp_init();
    p = run(0), c = run(1);
    printf("plate  %.3f us a block\ncushn  %.3f us a block, %.2fx the plate\n", p, c, c / p);
    return 0;
}
