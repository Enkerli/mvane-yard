/* SPDX-License-Identifier: GPL-3.0-only */
/* YARD's TABLE (0.19, Vane's wavetables, app/wt_tables.h): every table plays at every MORPH, MORPH moves the sound,
 * and no note reads a level whose top harmonic is over 0.45 of the rate (no aliasing, DETUNE's 30 cents included).
 *   make wt-test */
#include <math.h>
#include <stdio.h>
#include "../app/synth.c"

static int bad;
static double render(uint32_t table, uint32_t morph, uint32_t note, double *spec_hi)
{
    uint8_t p[SP_N];
    static int32_t lr[2 * SYNTH_BLOCK];
    double ss = 0.0, d = 0.0, last = 0.0;
    uint32_t i, k, n = 0;
    for (i = 0; i < SP_N; i++)
        p[i] = SYNTH_SOUNDS[0].p[i];
    p[SP_TABLE] = (uint8_t)((table * 128u + 64u) / SYNTH_TABLES), p[SP_MORPH] = (uint8_t)morph, p[SP_TONE] = 127;
    synth_init(p);
    synth_mode(0, 0);
    synth_event(0x90u, note, 100u);
    for (k = 0; k < 60u; k++) {
        synth_render(lr, SYNTH_BLOCK, 4096u);
        for (i = 0; k > 20u && i < SYNTH_BLOCK; i++) {
            double v = lr[2 * i] / 8388608.0;
            if (v != v)
                bad++, printf("FAIL table %u morph %u note %u: NaN\n", table, morph, note);
            ss += v * v, d += (v - last) * (v - last), last = v, n++;
        }
    }
    synth_panic();
    *spec_hi = sqrt(d / n);              /* (the first difference's level: the brightness, roughly) */
    return sqrt(ss / n);
}

int main(void)
{
    uint32_t t, l, note, checked = 0;
    for (t = 0; t < WT_N; t++)           /* each level's harmonics as the header says (the generator's pyramid) */
        for (l = 0; l < WT_LEVELS; l++)
            if (WT_LEN[l] != 4u * WT_HARM[l] || (l && WT_LOFF[l] != WT_LOFF[l - 1] + WT_LEN[l - 1]))
                bad++, printf("FAIL table %u level %u: its layout\n", t, l);
    synth_rate(44100.0f);
    for (note = 0; note < 128u; note++) {   /* the level each note reads: under 0.45, with DETUNE's 30 cents */
        float inc = note_inc((float)note) * 1.0191f;
        wt_read w;
        wt_pick(&w, 0, 0.0f, inc);
        for (l = 0; l < WT_LEVELS && WT_LEN[l] != (uint16_t)w.len; l++)
            ;
        if (l == WT_LEVELS || ((float)WT_HARM[l] * inc > 0.45f && l + 1u < WT_LEVELS)
            || (l && (float)WT_HARM[l - 1] * inc <= 0.45f))
            bad++, printf("FAIL note %u: level %u (%u harmonics at %.4f of the rate)\n", note, l, WT_HARM[l], inc);
        checked++;
    }
    for (t = 1; t < SYNTH_TABLE_WIND; t++) {   /* each table, at its ends and middle, low to high */
        double b0, b1, r0, r1;
        static const uint32_t NOTES[] = {24, 48, 60, 84, 108, 120};
        for (l = 0; l < sizeof NOTES / sizeof NOTES[0]; l++) {
            double r = render(t, 64, NOTES[l], &b0);
            if (r < 0.003)
                bad++, printf("FAIL %s note %u: silent (%.5f)\n", SYNTH_TABLE_NAMES[t], NOTES[l], r);
        }
        r0 = render(t, 0, 60, &b0), r1 = render(t, 127, 60, &b1);
        if (WT_FRAMES[t - 1] > 1u && fabs(b0 / r0 - b1 / r1) < 1e-3 * (b0 / r0))
            bad++, printf("FAIL %s: MORPH 0 and 127 sound the same\n", SYNTH_TABLE_NAMES[t]);
        printf("  %-8s %u frames: MORPH 0 rms %.4f bright %.3f, MORPH 127 rms %.4f bright %.3f\n", SYNTH_TABLE_NAMES[t],
               WT_FRAMES[t - 1], r0, b0 / r0, r1, b1 / r1);
    }
    if (bad)
        return printf("wt_test: %d failed\n", bad), 1;
    printf("wt_test: all checks passed (%u tables, %u notes' levels under Nyquist)\n", WT_N, checked);
    return 0;
}
