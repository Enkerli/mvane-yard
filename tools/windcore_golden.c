/* windcore_golden: WindCore's output, bit for bit, as one hash (make windcore-golden).
 *
 * For changes that are meant to leave the sound exactly as it was (caching, reordering what the compiler may not
 * reorder anyway): the hash before and after must be the same. It renders a performance the way synth.c's
 * wind_voice drives a horn (the pitch once in 16 samples, the breath and the tongue every sample) at both rates
 * (1x, the FM-1's; 2x, Vane's), with several characters, a knob turned in the middle of a note, slurs, a bend,
 * breath swells, a tongued repeat and a release into silence.
 *
 * The hash is of this machine's floats: compare on one machine, one compiler, before and after. (A different
 * compiler or flags can round a few results differently; that is not a change in the engine.) */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "windcore.h"

#define LINE 2048u
static float line[LINE];
static wc_engine eng;
static uint64_t h = 1469598103934665603ull;   /* FNV-1a over the output's bits */
static double sumsq;
static uint32_t count;

static void take(float y)
{
    uint32_t b, i;
    memcpy(&b, &y, 4);
    for (i = 0; i < 4u; i++)
        h = (h ^ ((b >> (8u * i)) & 0xffu)) * 1099511628211ull;
    sumsq += (double)y * y, count++;
}

/* n samples: breath b0 to b1, the gate, the note (with a bend in semitones) */
static void play(uint32_t n, float note, float bend, float b0, float b1, int gate)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        float t = (float)i / (float)n, vib = bend * (float)((i / 997u) & 1u);
        if ((i & 15u) == 0u)
            wc_set_pitch(&eng, note, vib);
        eng.breath = b0 + (b1 - b0) * t;
        eng.tongue_target = gate && !eng.above ? 1.0f : 0.0f;
        take(wc_tick(&eng));
    }
}

static void character(uint32_t seed)
{
    float pos[WC_NCONTROLS];
    uint32_t i, r = seed;
    for (i = 0; i < WC_NCONTROLS; i++) {
        r = r * 1664525u + 1013904223u;
        pos[i] = seed ? (float)(r >> 8) * (1.0f / 16777216.0f) : wc_control_default(i);
    }
    wc_character(&eng, pos);
}

static void performance(float rate, uint32_t os, uint32_t seed)
{
    uint32_t sr = (uint32_t)rate;
    eng.seed = 74565u + seed;
    wc_prepare(&eng, rate, os, line, LINE);
    character(seed);
    wc_note_on(&eng, 60);
    play(sr / 4u, 60.0f, 0.0f, 0.0f, 0.7f, 1);       /* a swell */
    play(sr / 2u, 60.0f, 0.3f, 0.7f, 0.7f, 1);       /* held, a bend */
    wc_note_on(&eng, 67), wc_note_off(&eng, 60);     /* a slur up */
    play(sr / 3u, 67.0f, 0.0f, 0.7f, 0.5f, 1);
    character(seed * 7u + 3u);                        /* a knob in the middle of the note */
    play(sr / 3u, 67.0f, 0.0f, 0.5f, 0.9f, 1);
    wc_note_on(&eng, 48), wc_note_off(&eng, 67);     /* down a fifth and more */
    play(sr / 3u, 48.0f, -0.5f, 0.9f, 0.4f, 1);
    wc_note_off(&eng, 48);                            /* tongued: off, on again */
    play(sr / 50u, 48.0f, 0.0f, 0.4f, 0.4f, 0);
    wc_note_on(&eng, 48);
    play(sr / 3u, 48.0f, 0.0f, 0.4f, 0.8f, 1);
    wc_note_on(&eng, 84), wc_note_off(&eng, 48);     /* high */
    play(sr / 4u, 84.0f, 0.0f, 0.8f, 0.8f, 1);
    wc_note_off(&eng, 84);
    play(sr / 2u, 84.0f, 0.0f, 0.8f, 0.0f, 0);       /* the release */
}

int main(void)
{
    static const uint32_t SEEDS[] = {0u, 1u, 12345u, 777u};
    uint32_t s, os;
    for (os = 1u; os <= 2u; os++)
        for (s = 0; s < sizeof SEEDS / sizeof SEEDS[0]; s++)
            performance(os == 1u ? 48000.0f : 44100.0f, os, SEEDS[s]);
    printf("windcore_golden: %u samples, rms %.6f, hash %016llx\n", count, count ? __builtin_sqrt(sumsq / count) : 0.0,
           (unsigned long long)h);
    return 0;
}
