/* SPDX-License-Identifier: GPL-3.0-only */
/* core/upi.c from the command line, for web/rhythms_test.mjs: each line of stdin "text|rot|ons|short|long|prot|pons";
 * prints "ok STEPS LOOP1 LOOP2 LOOP3 LOOP4" (as app.c's arp_rhythm and arp_rhythm_loop shape and progress it), or "no".
 * With "layout" as its argument: app/settings.h's offsets, for the page's constants. */
#include "../core/upi.h"
#include "../app/settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>

static void out(const upi_pattern *p)
{
    unsigned k;
    putchar(' ');
    for (k = 0; k < p->n; k++)
        putchar((p->on >> k & 1u) ? '1' : '0');
}
int main(int argc, char **argv)
{
    char line[256];
    if (argc > 1 && !strcmp(argv[1], "layout")) {
        printf("{\"size\":%u,\"magic\":%u,\"rhy\":%u,\"user\":%u,\"entry\":%u,\"name\":%u,\"text\":%u,\"rot\":%u,\"prot\":%u,\"pons\":%u}\n",
               (unsigned)sizeof(settings_t), (unsigned)SET_MAGIC, (unsigned)offsetof(settings_t, rhy),
               (unsigned)offsetof(settings_t, rhy_user), (unsigned)sizeof(((settings_t *)0)->rhy_user[0]),
               (unsigned)sizeof(((settings_t *)0)->rhy_user[0].name), (unsigned)offsetof(settings_t, rhy_user[0].text) - (unsigned)offsetof(settings_t, rhy_user),
               (unsigned)offsetof(settings_t, rhy_user[0].rot) - (unsigned)offsetof(settings_t, rhy_user),
               (unsigned)offsetof(settings_t, rhy_user[0].prot) - (unsigned)offsetof(settings_t, rhy_user),
               (unsigned)offsetof(settings_t, rhy_user[0].pons) - (unsigned)offsetof(settings_t, rhy_user));
        return 0;
    }
    while (fgets(line, sizeof line, stdin)) {
        char *f[7] = {0};
        int i = 0, rot, ons, sh, lg, prot, pons;
        unsigned k;
        upi_pattern base, cur, now;
        upi_prog g;
        line[strcspn(line, "\n")] = 0;
        f[0] = strtok(line, "|");
        for (i = 1; i < 7; i++)
            f[i] = strtok(0, "|");
        rot = f[1] ? atoi(f[1]) : 0, ons = f[2] ? atoi(f[2]) : 0, sh = f[3] ? atoi(f[3]) : 0, lg = f[4] ? atoi(f[4]) : 0;
        prot = f[5] ? atoi(f[5]) : 0, pons = f[6] ? atoi(f[6]) : 0;
        if (!f[0] || upi_parse_prog(f[0], &base, &g) != 0) {
            puts("no");
            continue;
        }
        printf("ok");
        out(&base);
        upi_short_long(&base, (uint32_t)sh, (uint32_t)lg);   /* as app.c arp_rhythm */
        upi_transform(&base, (uint32_t)ons, (uint32_t)rot);
        if (!g.kind && pons)             /* (ONS TO: a bare '>' on the text, as app.c) */
            g.kind = 1, g.type = upi_default_transformer(f[0], (uint32_t)strlen(f[0])), g.n = (int16_t)pons;
        cur = base;
        for (k = 0; k < 4u; k++) {   /* as app.c arp_rhythm_loop */
            if (k && g.kind)
                upi_prog_next(&g, &base, &cur, k);
            now = k && g.kind ? cur : (k ? cur : base);
            if (prot && now.n)
                upi_transform(&now, 0, (uint32_t)(((prot * (int)(k % now.n)) % (int)now.n + (int)now.n) % (int)now.n));
            out(&now);
        }
        putchar('\n');
    }
    return 0;
}
