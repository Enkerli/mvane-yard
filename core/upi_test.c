/* SPDX-License-Identifier: GPL-3.0-only */
/* core/upi.c against the suite's JS engine (core/upi_vectors.h, made by tools/gen_upi_vectors.mjs) */
#include "upi.h"
#include "upi_vectors.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    unsigned i, fails = 0, n = sizeof UPI_VECTORS / sizeof UPI_VECTORS[0];
    for (i = 0; i < n; i++) {
        upi_pattern p;
        char got[UPI_MAX + 1], acc[UPI_ACC_MAX + 1];
        unsigned k;
        int r = upi_parse(UPI_VECTORS[i].text, &p);
        if (!UPI_VECTORS[i].ok) {
            if (r == 0) {
                printf("FAIL %-22s should not parse\n", UPI_VECTORS[i].text);
                fails++;
            }
            continue;
        }
        if (r != 0) {
            printf("FAIL %-22s did not parse (expected %s)\n", UPI_VECTORS[i].text, UPI_VECTORS[i].steps);
            fails++;
            continue;
        }
        for (k = 0; k < p.n; k++)
            got[k] = (char)('0' + (int)(p.on >> k & 1u));
        got[p.n] = 0;
        for (k = 0; k < p.acc_n; k++)
            acc[k] = (char)('0' + (int)(p.acc >> k & 1u));
        acc[p.acc_n] = 0;
        if (strcmp(got, UPI_VECTORS[i].steps) || strcmp(acc, UPI_VECTORS[i].acc)) {
            printf("FAIL %-22s %s {%s}, expected %s {%s}\n", UPI_VECTORS[i].text, got, acc, UPI_VECTORS[i].steps,
                   UPI_VECTORS[i].acc);
            fails++;
        }
    }
    {                                    /* the engine's helpers */
        upi_pattern p;
        upi_parse("{10}E(3,8)", &p);
        if (upi_onsets(&p) != 3u || upi_ioi(&p, 0) != 3u || upi_ioi(&p, 3) != 3u || upi_ioi(&p, 6) != 2u
            || !upi_accent(&p, 0) || upi_accent(&p, 1) || !upi_accent(&p, 2) || upi_accent(&p, 3)) {
            printf("FAIL helpers\n");
            fails++;
        }
    }
    {                                    /* ONSETS then ROTATE, against the suite's barlowTransform and rotate */
        unsigned t, nt = sizeof UPI_TX_VECTORS / sizeof UPI_TX_VECTORS[0];
        for (t = 0; t < nt; t++) {
            upi_pattern p;
            char got[UPI_MAX + 1];
            unsigned k;
            upi_parse(UPI_TX_VECTORS[t].text, &p);
            upi_transform(&p, (uint32_t)UPI_TX_VECTORS[t].onsets, (uint32_t)UPI_TX_VECTORS[t].rotate);
            for (k = 0; k < p.n; k++)
                got[k] = (char)('0' + (int)(p.on >> k & 1u));
            got[p.n] = 0;
            if (strcmp(got, UPI_TX_VECTORS[t].steps)) {
                printf("FAIL %-18s onsets %d rotate %d: %s, expected %s\n", UPI_TX_VECTORS[t].text,
                       UPI_TX_VECTORS[t].onsets, UPI_TX_VECTORS[t].rotate, got, UPI_TX_VECTORS[t].steps);
                fails++;
            }
        }
        n += nt;
    }
    {                                    /* SHORT and LONG, against the suite's shortLong */
        unsigned t, nt = sizeof UPI_SL_VECTORS / sizeof UPI_SL_VECTORS[0];
        for (t = 0; t < nt; t++) {
            upi_pattern p;
            char got[UPI_MAX + 1];
            unsigned k;
            upi_parse(UPI_SL_VECTORS[t].text, &p);
            upi_short_long(&p, (uint32_t)UPI_SL_VECTORS[t].shrt, (uint32_t)UPI_SL_VECTORS[t].lng);
            for (k = 0; k < p.n; k++)
                got[k] = (char)('0' + (int)(p.on >> k & 1u));
            got[p.n] = 0;
            if (strcmp(got, UPI_SL_VECTORS[t].steps)) {
                printf("FAIL %-18s short %d long %d: %s, expected %s\n", UPI_SL_VECTORS[t].text, UPI_SL_VECTORS[t].shrt,
                       UPI_SL_VECTORS[t].lng, got, UPI_SL_VECTORS[t].steps);
                fails++;
            }
        }
        n += nt;
    }
    {                                    /* progressive, triggers 1..12, against the suite's progressiveAt */
        unsigned t, nt = sizeof UPI_PG_VECTORS / sizeof UPI_PG_VECTORS[0];
        for (t = 0; t < nt; t++) {
            upi_pattern base, cur;
            upi_prog g;
            unsigned k, j;
            if (upi_parse_prog(UPI_PG_VECTORS[t].text, &base, &g) != 0 || !g.kind) {
                printf("FAIL %-18s not progressive\n", UPI_PG_VECTORS[t].text);
                fails++;
                continue;
            }
            cur = base;
            for (k = 0; k < 12u; k++) {
                char got[UPI_MAX + 1];
                if (k)
                    upi_prog_next(&g, &base, &cur, k);
                for (j = 0; j < cur.n; j++)
                    got[j] = (char)('0' + (int)(cur.on >> j & 1u));
                got[cur.n] = 0;
                if (strcmp(got, UPI_PG_VECTORS[t].steps[k])) {
                    printf("FAIL %-18s trigger %u: %s, expected %s\n", UPI_PG_VECTORS[t].text, k + 1u, got,
                           UPI_PG_VECTORS[t].steps[k]);
                    fails++;
                    break;
                }
            }
        }
        n += nt;
        {
            upi_pattern p;
            upi_prog g;
            if (upi_parse_prog("E(3,8)*2", &p, &g) == 0 || upi_parse_prog("E(3,8)", &p, &g) != 0 || g.kind
                || upi_parse_prog("E(3,8)+E(1,8)", &p, &g) != 0 || g.kind) {
                printf("FAIL progressive edges\n");
                fails++;
            }
        }
    }
    printf("upi_test: %u cases, %u failed\n", n, fails);
    return fails != 0;
}
