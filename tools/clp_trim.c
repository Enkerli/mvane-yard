/* SPDX-License-Identifier: GPL-3.0-only */
/* Each Clipper sound's trim (clp.c, fx.c CLP_TRIM), by loudness (0.16; the maintainer: "patches vary widely in overall loudness,
 * some almost inaudible, with the same MIDI"): before, the trim only kept the hardest playing under the limiter, so a
 * pluck's peaks set its level and ordinary playing came out up to 17 dB under the median sound.
 * Now: the ordinary phrase (tools/loud_phrase.h: four-note chords at velocity 100, moderate pressure; a mono sound, a
 * line) is measured at its loudest moment (400 ms, K-weighted), and the trim brings it to TARGET_DB (-18; -26 before the outputs went up 8 dB), up to +12 dB,
 * as far as the hardest playing (reduction(): velocity 127, pressure 100, chords of six) leaves the master limiter
 * working at most LIM_MAX_DB (6), the grit the maintainer heard at 11 dB (2026-11-22) far off. Writes app/clipper/gen/clp_trim.h
 * (Q15, above 32768 a boost), then plays every sound again with its trim: the spread and the limiting left.
 *   make clp-trim */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "clp.c"
#include "loud_phrase.h"
int plat_cpu2_on(void) { return 0; }
int plat_cpu2_run(void (*f)(uint32_t), uint32_t a) { (void)f, (void)a; return 0; }
int plat_cpu2_wait(void) { return 0; }
static int32_t lr[512];
static double TARGET_DB = -18.0;   /* (TARGET=, LIM= in the environment: to try others) */
static double LIM_MAX_DB = 6.0;
/* (0.17.1: "halfway") a chord sound is matched on chords (four notes and a bass), a mono one on a line; played
 * a note at a time, the chord sounds came out a median 6.2 dB under (make loud-report). Halfway: the chord sounds'
 * phrase POLY_UP_DB over the target, so a single note is about 3 dB under a mono sound's and a chord about 3 dB over
 * (a static N^-a, a about 0.25: no gain riding the voices) */
static double POLY_UP_DB = 3.0;
static double target_of(unsigned s) { return TARGET_DB + (clp_sound_mono(s) ? 0.0 : POLY_UP_DB); }
#define BOOST_MAX_DB 12.0
#define HARD_PRS 100u        /* (the maintainer's recordings to 2026-11-22: pressure's median 31, its highest 112) */

static void settle(unsigned blocks)
{
    unsigned b;
    for (b = 0; b < blocks; b++)
        clp_render(lr, 256, 4096);
}
static void ev(uint32_t a, uint32_t b, uint32_t c) { clp_event(a, b & 127u, c & 127u); }
static int32_t g_ord = 32768;                /* the limiter's lowest gain in the ordinary phrase */
static void ren(int32_t *o, uint32_t n)
{
    clp_render(o, n, 4096);
    g_ord = lim_dac.g < g_ord ? lim_dac.g : g_ord;
}
static void load(unsigned s, int32_t q)        /* the sound, at this trim (q < 0: its table's) */
{
    clp_panic();
    clp_select(s);
    settle(40);
    if (q >= 0)
        clp_trim = q;
}
static double loud(unsigned s, int32_t q)      /* the ordinary phrase's loudest moment, dB */
{
    double pk;
    load(s, q);
    g_ord = 32768;
    lp_play(ev, ren, clp_sound_mono(s), 100, 64, 0, &pk);
    settle(80);
    return lp_mmax;
}

/* dB the limiter took off, at its deepest, played hard: velocity 127 and pressure on every note, chords of six
 * struck every quarter second over a held bass, eight of them; a mono sound, eight notes. Pressure HARD_PRS, not 127:
 * The maintainer's playing never reaches it, and 127 made some sounds 25 dB louder than ordinary playing */
static double reduction(unsigned s, int32_t q)
{
    static const uint8_t CH[4][5] = {{52, 55, 59, 64, 67}, {57, 60, 64, 67, 72}, {53, 57, 60, 62, 65}, {55, 59, 62, 65, 67}};
    unsigned b, c, k, r, mono = (unsigned)clp_sound_mono(s);
    int32_t gmin = 32768;
    load(s, q);
    lim_dac.g = 32768, lim_dac.env = LIM_T, lim_dac.hold = 0;
    for (c = 0; c < 6u; c++)
        clp_event(0xD1u + c, HARD_PRS, 0);
    if (mono)
        for (r = 0; r < 8u; r++) {
            clp_event(0x91, 60u + (r % 4u) * 3u, 127);
            for (b = 0; b < 40; b++) {
                clp_render(lr, 256, 4096);
                gmin = lim_dac.g < gmin ? lim_dac.g : gmin;
            }
            clp_event(0x81, 60u + (r % 4u) * 3u, 0);
        }
    else {
        clp_event(0x91, 36, 127);
        for (r = 0; r < 8u; r++) {
            k = r % 4u;
            for (c = 0; c < 5u; c++)
                clp_event(0x92u + c, CH[k][c], 127);
            for (b = 0; b < 43; b++) {
                clp_render(lr, 256, 4096);
                gmin = lim_dac.g < gmin ? lim_dac.g : gmin;
            }
            for (c = 0; c < 5u; c++)
                clp_event(0x82u + c, CH[k][c], 0);
        }
        clp_event(0x81, 36, 0);
    }
    for (c = 0; c < 6u; c++)
        clp_event(0xD1u + c, 0, 0);
    settle(150);
    return -20.0 * log10((double)gmin / 32768.0);
}
static int32_t q_of(double db) { return (int32_t)floor(32768.0 * pow(10.0, db / 20.0) + 0.5); }

int main(int argc, char **argv)
{
    static uint32_t q[64][40];
    static double before[512], lim0[512];
    unsigned s, n, e, p, it, boosted = 0, cut = 0, capped = 0, left3 = 0;
    double worst = 0;
    FILE *f;
    static double got[512], ord[512];
    if (getenv("TARGET"))
        TARGET_DB = atof(getenv("TARGET"));
    if (getenv("LIM"))
        LIM_MAX_DB = atof(getenv("LIM"));
    if (getenv("POLY"))
        POLY_UP_DB = atof(getenv("POLY"));
    clp_init();
    clp_trim_on(0);
    n = clp_sounds();
    if (argc > 2 && !strcmp(argv[1], "fix")) {   /* (0.17.1) the table built in, each sound measured as the FM-1
                                                  * loads it (its trim from the table, the worst of three runs): one
                                                  * limited past LIM_MAX_DB played hard comes down by the excess (the
                                                  * search's own readings missed some: step sequences, bells, drones,
                                                  * whose state goes from one load to the next); the table to argv[2] */
        unsigned fixed = 0, t;
        clp_trim_on(1);
        for (e = 0; e < 23u; e++)
            for (p = 0; p < 40u; p++)
                q[e][p] = CLP_TRIM_Q15[e][p];
        for (s = 0; s < n; s++) {
            unsigned k = clp_sound_key(s);
            double r = 0;
            for (t = 0; t < 3u; t++) {
                double x = reduction(s, -1);
                r = x > r ? x : r;
            }
            if (r > LIM_MAX_DB + 0.5 && (k >> 8) < 23u && (k & 0xFFu) < 40u && q[k >> 8][k & 0xFFu]) {
                q[k >> 8][k & 0xFFu] = (uint32_t)(q[k >> 8][k & 0xFFu] * pow(10.0, -(r - LIM_MAX_DB) / 20.0) + 0.5);
                printf("  %-16s %-8s limited %.1f dB played hard: %.1f dB down\n", clp_sound_name(s), clp_sound_engine(s),
                       r, r - LIM_MAX_DB);
                fixed++;
            }
        }
        f = fopen(argv[2], "w");
        if (!f)
            return 1;
        fprintf(f, "/* generated by tools/clp_trim.c (make clp-trim): each factory sound's trim, Q15 (above 32768 a boost), "
                   "[engine][preset]:\n * its ordinary phrase's loudest moment to %.0f dB (a chord sound's %+.0f dB over), the "
                   "hardest playing limited %.0f dB at most (checked as loaded); 0 none */\nstatic const uint32_t "
                   "CLP_TRIM_Q15[NENGINES][40] = {\n", TARGET_DB, POLY_UP_DB, LIM_MAX_DB);
        for (e = 0; e < 23u; e++) {
            fprintf(f, "    {");
            for (p = 0; p < 40u; p++)
                fprintf(f, "%u%s", q[e][p], p < 39u ? "," : "");
            fprintf(f, "},\n");
        }
        fprintf(f, "};\n");
        fclose(f);
        printf("clp_trim fix: %u sounds brought down to %.0f dB of limiting\n", fixed, LIM_MAX_DB);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "survey")) {   /* each sound at no trim: its loudness, the limiting played hard
                                                     * at no trim and at +12 dB (to choose TARGET_DB and LIM_MAX_DB) */
        for (s = 0; s < n; s++)
            printf("%-16s %-8s %d %6.1f %5.1f %5.1f\n", clp_sound_name(s), clp_sound_engine(s), clp_sound_mono(s),
                   loud(s, 32768), reduction(s, 32768), reduction(s, q_of(12.0)));
        return 0;
    }
    for (s = 0; s < n && s < 512u; s++) {
        unsigned k = clp_sound_key(s);
        double l, db, r, up;
        before[s] = loud(s, q_of(-30.0)) + 30.0;    /* (a reading under the limiter: as made, it would be) */
        db = target_of(s) - before[s];
        for (it = 0; it < 8u; it++) {            /* to the target, as far as the limiter lets it */
            db = db > BOOST_MAX_DB ? BOOST_MAX_DB : db < -40.0 ? -40.0 : db;
            r = reduction(s, q_of(db));
            if (r > LIM_MAX_DB) {
                db -= r - LIM_MAX_DB + 0.2;
                capped += it == 0u;
                continue;
            }
            l = loud(s, q_of(db));
            up = target_of(s) - l;
            if (fabs(up) < 0.3 || (up > 0 && (db >= BOOST_MAX_DB || r > LIM_MAX_DB - 0.3)))
                break;
            db += up;
        }
        /* (0.17.1) the last turn may have left the limiter unchecked, and some sounds are not the same twice (step
         * sequences, noise, drones): the worst of three runs, and down until it holds (the hardest playing at most
         * LIM_MAX_DB; bells and plucks raised 3 dB went past it) */
        for (it = 0; it < 6u; it++) {
            unsigned t;
            for (r = 0, t = 0; t < 3u; t++) {
                double x = reduction(s, q_of(db));
                r = x > r ? x : r;
            }
            if (r <= LIM_MAX_DB + 0.2)
                break;
            db -= r - LIM_MAX_DB + 0.2;
        }
        lim0[s] = r;
        got[s] = loud(s, q_of(db));
        ord[s] = -20.0 * log10(g_ord / 32768.0);
        if ((k >> 8) < 64u && (k & 0xFFu) < 40u)
            q[k >> 8][k & 0xFFu] = (uint32_t)q_of(db);
        boosted += db > 0.5, cut += db < -0.5;
    }
    f = fopen(argc > 1 ? argv[1] : "app/clipper/gen/clp_trim.h", "w");
    if (!f)
        return 1;
    fprintf(f, "/* generated by tools/clp_trim.c (make clp-trim): each factory sound's trim, Q15 (above 32768 a boost), "
               "[engine][preset]:\n * its ordinary phrase's loudest moment to %.0f dB (a chord sound's %+.0f dB over), the hardest "
               "playing limited %.0f dB at most; 0 none */\nstatic const uint32_t CLP_TRIM_Q15[NENGINES][40] = {\n", TARGET_DB,
            POLY_UP_DB, LIM_MAX_DB);
    for (e = 0; e < 23u; e++) {
        fprintf(f, "    {");
        for (p = 0; p < 40u; p++)
            fprintf(f, "%u%s", q[e][p], p < 39u ? "," : "");
        fprintf(f, "},\n");
    }
    fprintf(f, "};\n");
    fclose(f);
    printf("clp_trim: %u sounds, %u turned up, %u down, %u held back by the limiter\n", n, boosted, cut, capped);
    {
        double lo = 99, hi = -99;
        unsigned u3 = 0, u6 = 0;
        for (s = 0; s < n && s < 512u; s++) {
            lo = got[s] < lo ? got[s] : lo, hi = got[s] > hi ? got[s] : hi;
            u3 += got[s] < target_of(s) - 3.0, u6 += got[s] < target_of(s) - 6.0;
        }
        {
            double o[512], t;
            unsigned i, j;
            for (i = 0; i < n && i < 512u; i++)
                o[i] = ord[i];
            for (i = 0; i < n && i < 512u; i++)
                for (j = i + 1; j < n && j < 512u; j++)
                    if (o[j] < o[i])
                        t = o[i], o[i] = o[j], o[j] = t;
            printf("the limiter in the ordinary phrase: median %.1f dB, 90%% under %.1f, the deepest %.1f\n", o[n / 2],
                   o[n * 9 / 10], o[n - 1]);
        }
        printf("target %.0f dB, limiting at most %.0f dB played hard: %.1f to %.1f dB; %u over 3 dB under, %u over 6\n",
               TARGET_DB, LIM_MAX_DB, lo, hi, u3, u6);
        for (s = 0; s < n && s < 512u; s++)
            if (got[s] < target_of(s) - 6.0)
                printf("  %-16s %-8s %.1f dB, limited %.1f played hard\n", clp_sound_name(s), clp_sound_engine(s), got[s], lim0[s]);
    }
    if (argc > 2) {                              /* (built again with the table: what is left) */
        static double after[512];
        double lo = 99, hi = -99;
        unsigned under6 = 0;
        clp_trim_on(1);
        for (s = 0; s < n && s < 512u; s++) {
            double r = reduction(s, -1), l = after[s] = loud(s, -1);
            left3 += r > LIM_MAX_DB + 0.5;
            if (r > worst)
                worst = r;
            lo = l < lo ? l : lo, hi = l > hi ? l : hi;
            under6 += l < target_of(s) - 6.0;
            if (l < target_of(s) - 6.0 || r > LIM_MAX_DB + 0.5)
                printf("  %-16s %-8s %.1f dB (%.1f as made; limited %.1f dB played hard)\n", clp_sound_name(s),
                       clp_sound_engine(s), l, before[s], r);
        }
        printf("with the trims: %.1f to %.1f dB; %u sounds over 6 dB under %.0f; %u limited over %.1f dB, the deepest "
               "%.1f\n", lo, hi, under6, TARGET_DB, left3, LIM_MAX_DB + 0.5, worst);
    }
    return 0;
}
