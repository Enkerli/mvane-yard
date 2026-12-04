/* SPDX-License-Identifier: GPL-3.0-only */
/* yard_factory: YARD's factory sounds (app/synth.c SYNTH_SOUNDS) as the page's list (web/ysb.js YARD_FACTORY), so
 * "Add a sound from" starts from what the FM-1 plays. make yard-factory writes it; tools/sync_check.py checks it.
 * (0.20: "I'm not finding WindCore sounds in the webapp ... things in sync in editing and saving and documenting") */
#include <stdio.h>
#include "../app/synth.c"

int main(void)
{
    unsigned s, k;
    printf("export const YARD_FACTORY = [   // (make yard-factory: app/synth.c's SYNTH_SOUNDS; values in PARAMS' order)\n");
    for (s = 0; s < SYNTH_NSOUNDS; s++) {
        printf("  { name: \"%s\", mono: %s, p: [", SYNTH_SOUNDS[s].name, SYNTH_SOUNDS[s].mono ? "true" : "false");
        for (k = 0; k < SP_N; k++)
            printf("%s%u", k ? ", " : "", SYNTH_SOUNDS[s].p[k]);
        printf("] },\n");
    }
    printf("];\n");
    return 0;
}
