/* SPDX-License-Identifier: GPL-3.0-only */
/* core/intone.c against the suite's engine (core/intone_vectors.h, tools/gen_intone_vectors.mjs), and the maintainer's
 * examples by name */
#include <math.h>
#include <stdio.h>
#include <time.h>
#include "intone.h"
#include "intone_vectors.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int near(float a, float b, float tol) { return fabsf(a - b) <= tol; }
static uint16_t mask_of(unsigned root, const int *ivs, unsigned n)
{
    uint16_t m = 0;
    unsigned i;
    for (i = 0; i < n; i++)
        m |= (uint16_t)(1u << ((root + (unsigned)ivs[i]) % 12u));
    return m;
}
static const int DOM7[4] = {0, 4, 7, 10}, MIN7[4] = {0, 3, 7, 10}, MAJ[3] = {0, 4, 7};

static void tables(void)
{
    unsigned h;
    for (h = 1; h < 64u; h += 2u) {
        float c = fmodf(1200.0f * log2f((float)h), 1200.0f);
        CHECK(near(int_harmonic_cents(h), c, 0.01f), "harmonic %u: %f, libm %f", h, (double)int_harmonic_cents(h), (double)c);
    }
    CHECK(near(int_pair(3, 9), log2f(3.0f), 1e-5f), "3:9 is 1:3");
    CHECK(near(int_pair(5, 3), log2f(15.0f), 1e-5f), "5:3");
}

static void examples(void)
{
    int_options o;
    int_reading a7, next;
    int_prev p;
    const unsigned A = 9, E = 4, D = 2, G = 7, B = 11;
    int_default_options(&o);
    int_read(A, mask_of(A, DOM7, 4), 0, &o, &a7);
    CHECK(near(a7.off[A], 0.0f, 0.01f) && near(a7.off[E], 1.955f, 0.01f) && near(a7.off[G], -31.174f, 0.01f),
          "A7 4:5:6:7 over A: A %.2f E %.2f G %.2f", (double)a7.off[A], (double)a7.off[E], (double)a7.off[G]);
    /* A7 -> Em7: E and G stay; B and D tuned in their context (harmonics 9 and 21 of A) */
    int_prev_of(&p, &a7);
    int_read(E, mask_of(E, MIN7, 4), &p, &o, &next);
    CHECK(near(next.off[E], a7.off[E], 0.01f) && near(next.off[G], a7.off[G], 0.01f), "A7 -> Em7 keeps E and G");
    CHECK(near(next.off[B], 3.910f, 0.01f) && near(next.off[D], -29.219f, 0.01f), "A7 -> Em7: B %.2f D %.2f",
          (double)next.off[B], (double)next.off[D]);
    /* A7 -> Dm7: A stays, D a just fifth below it, whatever the seventh rule */
    for (o.seventh = 0; o.seventh < 3u; o.seventh++) {
        int_read(D, mask_of(D, MIN7, 4), &p, &o, &next);
        CHECK(near(next.off[A], 0.0f, 0.01f) && near(next.off[A] - next.off[D], 1.955f, 0.01f), "A7 -> Dm7 (rule %u)",
              (unsigned)o.seventh);
    }
    /* a held note never moves: C -> Am7 with E held */
    int_default_options(&o);
    int_read(0, mask_of(0, MAJ, 3), 0, &o, &a7);
    int_prev_of(&p, &a7);
    p.held = 1u << E;
    int_read(A, mask_of(A, MIN7, 4), &p, &o, &next);
    CHECK(near(next.off[E], a7.off[E], 0.01f), "held E stays: %.2f vs %.2f", (double)next.off[E], (double)a7.off[E]);
}

static void vectors(void)
{
    unsigned i, n = sizeof INTONE_VECTORS / sizeof INTONE_VECTORS[0], bad = 0, pc;
    int_reading r;
    int_prev p;
    int_options o;
    float worst = 0.0f;
    clock_t t0 = clock(), tmax = 0;
    for (i = 0; i < n; i++) {
        clock_t t1;
        int differ = 0;
        int_default_options(&o);
        o.seventh = INTONE_VECTORS[i].sev;
        if (!INTONE_VECTORS[i].seq) {
            int_prev_of(&p, &r);
            p.held = INTONE_VECTORS[i].held;
        }
        t1 = clock();
        int_read(INTONE_VECTORS[i].root, INTONE_VECTORS[i].mask, INTONE_VECTORS[i].seq ? 0 : &p, &o, &r);
        t1 = clock() - t1;
        tmax = t1 > tmax ? t1 : tmax;
        differ |= r.fund != INTONE_VECTORS[i].fund || !near(r.level, INTONE_VECTORS[i].level, 0.02f);
        for (pc = 0; pc < 12u; pc++) {
            float d = fabsf(int_offset(&r, pc, &o) - INTONE_VECTORS[i].off[pc]);
            worst = d > worst ? d : worst;
            differ |= d > 0.02f;
        }
        if (differ && bad++ < 5)
            printf("differs: step %u (root %u mask %03x held %03x rule %u): fund %u level %.3f, the suite's %u %.3f\n", i,
                   INTONE_VECTORS[i].root, INTONE_VECTORS[i].mask, INTONE_VECTORS[i].held, INTONE_VECTORS[i].sev, r.fund,
                   (double)r.level, INTONE_VECTORS[i].fund, (double)INTONE_VECTORS[i].level);
    }
    CHECK(!bad, "%u of %u steps differ from the suite", bad, n);
    printf("intone: %u steps against the suite, %u differ, worst offset %.4f cents; %.1f us a reading on average, %.1f at "
           "most (desktop)\n", n, bad, (double)worst, (double)(clock() - t0) * 1e6 / CLOCKS_PER_SEC / n,
           (double)tmax * 1e6 / CLOCKS_PER_SEC);
}

int main(void)
{
    tables();
    examples();
    vectors();
    printf(fails ? "intone_test: %d failures\n" : "intone_test: ok\n", fails);
    return fails != 0;
}
