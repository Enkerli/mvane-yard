/* SPDX-License-Identifier: GPL-3.0-only */
/* core/arrtake.c on the desktop: its chord detection against the suite's (chord_vectors.h, made by
 * tools/gen_chord_dict.mjs), and a take played by hand split, arranged, played and saved. Built as the FM-1 builds
 * the arranger (ARR_MAX_NOTES 16: a line of more is arranged a chunk at a time). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "arrtake.h"
#include "chord_vectors.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static arr_scratch S;
static arr_result R[ART_VERSIONS];
static art_raw RAW[ART_MAX_ONS];
static art_take A;
static uint32_t HBUF[1u << 14];
static rec_ring H;

/* a take from events at given times (ms), as the history keeps them */
typedef struct { uint32_t t; uint8_t st, d1, d2; } ev;
static int ev_cmp(const void *x, const void *y)
{
    const ev *a = x, *b = y;
    return a->t < b->t ? -1 : a->t > b->t ? 1 : 0;
}
static ev EV[4096];
static unsigned nev;
static void note(uint32_t t, uint32_t dur, uint8_t ch, uint8_t pitch, uint8_t vel)
{
    EV[nev++] = (ev){t, (uint8_t)(0x90u | ch), pitch, vel};
    EV[nev++] = (ev){t + dur, (uint8_t)(0x80u | ch), pitch, 0};
}
static void cc(uint32_t t, uint8_t st, uint8_t d1, uint8_t d2) { EV[nev++] = (ev){t, st, d1, d2}; }
static void take_of(rec_take *k)
{
    unsigned i;
    /* stable: insertion sort by time (qsort is not stable, and an off and an on at one time keep their order) */
    for (i = 1; i < nev; i++) {
        ev x = EV[i];
        unsigned j = i;
        while (j > 0 && ev_cmp(&EV[j - 1], &x) > 0)
            EV[j] = EV[j - 1], j--;
        EV[j] = x;
    }
    rec_init(&H, HBUF, sizeof HBUF / sizeof HBUF[0]);
    for (i = 0; i < nev; i++)
        rec_put(&H, 1000u + EV[i].t, EV[i].st, EV[i].d1, EV[i].d2);
    rec_capture(&H, 1000u + EV[nev - 1].t + 10u, 0, k);
}

/* what a player sends, with the time it sends it */
typedef struct { uint32_t t; uint8_t st, d1, d2; } msg;
static msg OUT[8192];
static unsigned nout;
static uint32_t now_t;
static art_player AP;
static const int_options *TUNE;          /* the players' tuning (0: equal temperament) */
static void collect(void *ctx, uint8_t st, uint8_t d1, uint8_t d2)
{
    (void)ctx;
    if (nout < sizeof OUT / sizeof OUT[0])
        OUT[nout++] = (msg){now_t, st, d1, d2};
}
static void through(void *ctx, uint8_t st, uint8_t d1, uint8_t d2)
{
    (void)ctx;
    art_play(&AP, st, d1, d2, collect, 0);
}
static void play(const rec_take *k, int arranged, unsigned ver)   /* every ms, to the end */
{
    rec_player pl;
    nout = 0;
    if (arranged) {
        art_play_start(&AP, &A, ver);
        art_play_tune(&AP, TUNE, 0);
    }
    rec_play_start(&pl, k, 0);
    for (now_t = 0; rec_play_poll(&pl, now_t, arranged ? through : collect, 0); now_t++)
        ;
    if (arranged)
        art_play_end(&AP, collect, 0);
}

static void play_switching(const rec_take *k)     /* arranged, the version changed twice in the middle of notes */
{
    rec_player pl;
    nout = 0;
    art_play_start(&AP, &A, 0);
    art_play_tune(&AP, TUNE, 0);
    rec_play_start(&pl, k, 0);
    for (now_t = 0; rec_play_poll(&pl, now_t, through, 0); now_t++)
        if (now_t == 1500u || now_t == 2700u)
            art_play_version(&AP, now_t == 1500u ? 2u : 1u, collect, 0);
    art_play_end(&AP, collect, 0);
}

static void notes_balance(const char *what)      /* every note let go, nothing on the chords' own channels */
{
    int held[16][128];
    unsigned i, ch, p, stuck = 0;
    memset(held, 0, sizeof held);
    for (i = 0; i < nout; i++) {
        unsigned kind = OUT[i].st & 0xF0u;
        ch = OUT[i].st & 15u;
        if (kind == 0x90u && OUT[i].d2)
            held[ch][OUT[i].d1]++;
        else if (kind == 0x80u || kind == 0x90u)
            held[ch][OUT[i].d1]--;
    }
    for (ch = 0; ch < 16u; ch++)
        for (p = 0; p < 128u; p++)
            stuck += held[ch][p] != 0;
    CHECK(!stuck, "%s: %u notes not let go (or let go twice)", what, stuck);
}

static void detection(void)
{
    unsigned i, n = sizeof CHORD_VECTORS / sizeof CHORD_VECTORS[0], bad = 0;
    for (i = 0; i < n; i++) {
        uint8_t pcs[12], root = 255;
        unsigned j;
        int q;
        for (j = 0; j < CHORD_VECTORS[i].n; j++)
            pcs[j] = (uint8_t)(CHORD_VECTORS[i].pcs >> (4u * j) & 15u);
        q = art_detect(pcs, CHORD_VECTORS[i].n, &root);
        if (q < 0 ? CHORD_VECTORS[i].root != 255 : root != CHORD_VECTORS[i].root || art_quality_mask((unsigned)q) != CHORD_VECTORS[i].mask) {
            if (bad++ < 5)
                printf("FAIL detection %u: root %d mask %03x, the suite's %d %03x\n", i, q < 0 ? -1 : root,
                       q < 0 ? 0 : art_quality_mask((unsigned)q), CHORD_VECTORS[i].root, CHORD_VECTORS[i].mask);
        }
    }
    fails += (int)bad;
    printf("arrtake: chord detection, %u pitch-class lists, %u differ from the suite's\n", n, bad);
}

/* C | A7 | F, a bar each at 120 (a beat 500 ms), struck by hand (a few ms apart), and a line over it:
 * E4 G4 (legato, overlapping 30 ms) A4 held across the change to A7 (no line note from the chord), then
 * C#5 B4 (A7), then A4 C5 (F), a breath stream on the line's channel */
static void small_take(rec_take *k)
{
    static const uint8_t CH[3][4] = {{48, 52, 55, 60}, {45, 49, 52, 55}, {41, 45, 48, 53}};
    static const struct { uint32_t t, d; uint8_t p; } L[] = {
        {5, 530, 64}, {500, 530, 67}, {1000, 1600, 69}, {2600, 700, 73}, {3300, 700, 71}, {4002, 1000, 69},
        {5000, 1000, 72}};
    unsigned b, j, i;
    nev = 0;
    for (b = 0; b < 3; b++)
        for (j = 0; j < 4; j++)
            note(b * 2000u + 3u * j, 1990u, (uint8_t)(2u + j), CH[b][j], 80);
    for (i = 0; i < sizeof L / sizeof L[0]; i++)
        note(L[i].t, L[i].d, 9, L[i].p, (uint8_t)(90 + i));
    for (i = 0; i < 60; i++)
        cc(i * 100u + 1u, 0xB9u, 2, (uint8_t)(40 + i));
    cc(2000, 0xE9u, 0, 70);                       /* a bend on the line */
    cc(2100, 0xB3u, 74, 99);                      /* a chord note's own timbre: left out */
    take_of(k);
}

static void split_and_arrange(void)
{
    rec_take k;
    unsigned i, v, q;
    int r;
    static const uint8_t LINE[] = {64, 67, 69, 73, 71, 69, 72};
    small_take(&k);
    r = art_split(&A, &k, 500, RAW);
    CHECK(r == ART_OK, "split: %d", r);
    CHECK(A.nline == sizeof LINE, "line: %u notes, not %u", A.nline, (unsigned)sizeof LINE);
    for (i = 0; i < A.nline && i < sizeof LINE; i++)
        CHECK(A.line[i].pitch == LINE[i], "line note %u: %u, not %u", i, A.line[i].pitch, LINE[i]);
    CHECK(A.line[0].dur == 495u, "line note 0 cut where the next starts: %u", A.line[0].dur);
    CHECK(A.nframes == 3, "frames: %u", A.nframes);
    if (A.nframes == 3) {
        CHECK(A.frame[0].chord.root == 0 && A.frame[0].chord.mask == 0x091, "C: %u %03x", A.frame[0].chord.root, A.frame[0].chord.mask);
        CHECK(A.frame[1].chord.root == 9 && A.frame[1].chord.mask == (1u << 9 | 1u << 1 | 1u << 4 | 1u << 7), "A7: %u %03x",
              A.frame[1].chord.root, A.frame[1].chord.mask);
        CHECK(A.frame[2].chord.root == 5, "F: %u", A.frame[2].chord.root);
        CHECK(A.frame[0].start == 0 && A.frame[1].start == 2000u && A.frame[2].start == 4000u, "frame starts");
        CHECK(A.frame[0].chord.id != A.frame[1].chord.id && A.frame[1].chord.id != A.frame[2].chord.id, "ids");
    }
    CHECK(A.first_ch == 9, "the line's channel: %u", A.first_ch);

    art_begin(&A, &ARR_SAX_SOLI);
    while ((r = art_step(&A, 0, 7, &S, R)) > 0)
        ;
    CHECK(A.done == A.chunks && A.nver >= 1, "arranged: %u of %u chunks, %u versions", A.done, A.chunks, A.nver);
    for (v = 0; v < ART_VERSIONS; v++)
        for (i = 0; i < A.nline; i++) {
            const int8_t *pt = A.pitch[v][i];
            CHECK(pt[0] == A.line[i].pitch + A.shift, "version %u note %u: the lead %d, the line %d", v, i, pt[0],
                  A.line[i].pitch + A.shift);
            for (q = 1; q < ARR_SAX_SOLI.n; q++)
                CHECK(pt[q] == ARR_REST || (pt[q] <= pt[0] && pt[q] >= ARR_SAX_SOLI.part[q].lo), "version %u note %u part %u: %d",
                      v, i, q, pt[q]);
        }

    /* played: the section on channels 2-6, nothing of the chords, the line's breath on every part, its bend on the lead */
    play(&k, 1, 0);
    {
        unsigned ons = 0, breath[16] = {0}, bends = 0, stray = 0;
        for (i = 0; i < nout; i++) {
            unsigned kind = OUT[i].st & 0xF0u, ch = OUT[i].st & 15u;
            if (kind == 0x90u && OUT[i].d2) {
                ons++;
                stray += ch < ART_CH0 || ch >= ART_CH0 + ARR_SAX_SOLI.n;
            }
            if (kind == 0xB0u && OUT[i].d1 == 2)
                breath[ch]++;
            if (kind == 0xE0u)
                bends += ch == ART_CH0;
            if (kind == 0xB0u && OUT[i].d1 == 74)
                stray++;
        }
        CHECK(!stray, "%u messages off the section's channels", stray);
        CHECK(ons >= A.nline, "%u notes struck for %u line notes", ons, A.nline);
        for (q = 0; q < ARR_SAX_SOLI.n; q++)
            CHECK(breath[ART_CH0 + q] == 60, "part %u: %u breath messages, not 60", q, breath[ART_CH0 + q]);
        CHECK(bends == 1, "the lead's bends: %u", bends);
        notes_balance("played");
    }

    /* the version changed as it plays (K4 while it loops): the note sounding struck again, nothing left hanging */
    if (A.nver == ART_VERSIONS) {
        unsigned before;
        play(&k, 1, 0);
        before = nout;
        play_switching(&k);
        CHECK(nout > before, "switching: %u messages, %u without", nout, before);
        notes_balance("switching");
        play(&k, 1, 0);                  /* (OUT again as the arrangement plays: the save below compares with it) */
    }

    /* saved, a few words at a time: plays exactly as the arrangement did */
    {
        static uint32_t W[8192];
        static msg P[8192];
        art_words aw;
        rec_take saved;
        unsigned nw = 0, got, np = nout, same = 1;
        memcpy(P, OUT, sizeof(msg) * nout);
        art_words_start(&aw, &A, 0, &k);
        art_play_tune(&aw.p, TUNE, 0);
        while ((got = art_words_next(&aw, W + nw, 8)) > 0)
            nw += got;
        memset(&saved, 0, sizeof saved);
        saved.flat = W, saved.count = nw, saved.duration_ms = k.duration_ms;
        play(&saved, 0, 0);
        notes_balance("saved");
        /* (the end: the player releases parts at its end, the words release them as the take's last event) */
        for (i = 0; i < np && i < nout && same; i++)
            if (P[i].st != OUT[i].st || P[i].d1 != OUT[i].d1 || P[i].d2 != OUT[i].d2 || (P[i].t != OUT[i].t && (P[i].st & 0xF0u) != 0x80u))
                same = 0, printf("FAIL saved: message %u: %02x %u %u at %u, played %02x %u %u at %u\n", i, OUT[i].st,
                                 OUT[i].d1, OUT[i].d2, OUT[i].t, P[i].st, P[i].d1, P[i].d2, P[i].t);
        CHECK(same && np == nout, "saved: %u messages, played %u", nout, np);
    }
}

/* Tuned (docs/INTONATION.md): every part's note has its bend before it, and the section's notes sounding together make
 * just intervals: in C and F (4:5:6) the third 386.3 cents over the root, the fifth 702.0; in A7 (4:5:6:7) the seventh
 * 968.8 (rule 2 off: the seventh not checked, 9/5 there). Read from the MIDI the player sends, not from the engine. The line's own bend rides on the lead's. Saved,
 * it plays as it did. Then the same take under each setting of the seventh rule */
static float cents_of(unsigned v) { return ((float)v - 8192.0f) * (100.0f * (float)ART_BEND_RANGE / 8192.0f); }
static void tuned_take(void)
{
    static const float JUST[12] = {0.0f, -1, -1, -1, 386.3137f, -1, -1, 701.955f, -1, -1, 968.8259f, -1};
    rec_take k;
    int_options o;
    unsigned i, q, sev;
    small_take(&k);
    CHECK(art_split(&A, &k, 500, RAW) == ART_OK, "tuned: split");
    art_begin(&A, &ARR_SAX_SOLI);
    while (art_step(&A, 0, 7, &S, R) > 0)
        ;
    for (sev = 0; sev < 3u; sev++) {
        float bend[16], pitch[16];
        int sounding[16], bent[16];
        unsigned ons = 0, unbent = 0, pairs = 0, off = 0, li = 0, lead_checked = 0;
        int_default_options(&o);
        o.seventh = (uint8_t)sev;
        TUNE = &o;
        play(&k, 1, 0);
        for (q = 0; q < 16u; q++)
            bend[q] = 0.0f, sounding[q] = -1, bent[q] = 0;
        for (q = 0; q < ARR_SAX_SOLI.n; q++)
            if (ARR_SAX_SOLI.part[q].lead)
                li = q;
        for (i = 0; i < nout; i++) {
            unsigned kind = OUT[i].st & 0xF0u, ch = OUT[i].st & 15u, f = 0, c;
            if (kind == 0xE0u) {
                bend[ch] = cents_of((unsigned)OUT[i].d2 << 7 | OUT[i].d1), bent[ch] = 1;
                if (ch == ART_CH0 + li && OUT[i].t >= 2000u && sounding[ch] >= 0 && OUT[i].t == 2000u) {
                    /* the line's bend at 2000 ms (70 << 7: 4.5 semitones in a 48-semitone range) on the lead's offset */
                    CHECK(fabsf(bend[ch] - (pitch[ch] - 100.0f * (float)sounding[ch]) - 450.0f) < 1.0f,
                          "rule %u: the lead's bend %.1f, its note's offset %.1f", sev, (double)bend[ch],
                          (double)(pitch[ch] - 100.0f * (float)sounding[ch]));
                    lead_checked++;
                }
                if (ch == ART_CH0 + li && sounding[ch] >= 0 && OUT[i].t != 2000u)
                    pitch[ch] = 100.0f * (float)sounding[ch] + bend[ch];
                continue;
            }
            if (kind == 0x80u || (kind == 0x90u && !OUT[i].d2)) {
                if (sounding[ch] == OUT[i].d1)
                    sounding[ch] = -1;
                continue;
            }
            if (kind != 0x90u || ch < ART_CH0 || ch >= ART_CH0 + ARR_SAX_SOLI.n)
                continue;
            ons++;
            unbent += !bent[ch];
            bent[ch] = 0;
            sounding[ch] = OUT[i].d1;
            pitch[ch] = 100.0f * (float)OUT[i].d1 + bend[ch] - (ch == ART_CH0 + li && OUT[i].t >= 2000u ? 450.0f : 0.0f);
            while (f + 1u < A.nframes && A.frame[f + 1u].start <= OUT[i].t)
                f++;
            for (c = ART_CH0; c < ART_CH0 + ARR_SAX_SOLI.n; c++) {   /* against every part sounding with it */
                unsigned r = A.frame[f].chord.root, a = (OUT[i].d1 + 12u - r) % 12u, b;
                float want, got;
                if (c == ch || sounding[c] < 0)
                    continue;
                b = ((unsigned)sounding[c] + 12u - r) % 12u;
                if (JUST[a] < 0.0f || JUST[b] < 0.0f || (sev == INT_SEV_NONE && (a == 10u || b == 10u)) || !(A.frame[f].chord.mask >> OUT[i].d1 % 12u & 1u) ||
                    !(A.frame[f].chord.mask >> (unsigned)sounding[c] % 12u & 1u))
                    continue;            /* (a tension, or a note held from the chord before: not checked) */
                want = JUST[a] - JUST[b];
                got = pitch[ch] - pitch[c] - 100.0f * (float)(((int)OUT[i].d1 - (int)r) - ((int)sounding[c] - (int)r)) +
                      100.0f * (float)((int)a - (int)b);
                pairs++;
                if (fabsf(got - want) > 0.7f && off++ < 4)
                    printf("FAIL rule %u at %u ms: parts on %u and %u (%u, %u over %u): %.2f cents apart, just %.2f\n", sev,
                           OUT[i].t, ch, c, OUT[i].d1, sounding[c], r, (double)got, (double)want);
            }
        }
        CHECK(ons >= A.nline && !unbent, "rule %u: %u notes struck, %u without their bend", sev, ons, unbent);
        CHECK(pairs > 10u && !off, "rule %u: %u pairs of chord tones, %u not just", sev, pairs, off);
        CHECK(lead_checked == 1u, "rule %u: the lead's bend checked %u times", sev, lead_checked);
        notes_balance("tuned");
        if (sev == 0)
            printf("arrtake: tuned, %u notes, %u pairs of chord tones sounding together, all just\n", ons, pairs);
    }
    /* saved, tuned: plays as it did */
    {
        static uint32_t W[8192];
        static msg P[8192];
        art_words aw;
        rec_take saved;
        unsigned nw = 0, got, np, same = 1;
        int_default_options(&o);
        TUNE = &o;
        play(&k, 1, 0);
        np = nout;
        memcpy(P, OUT, sizeof(msg) * nout);
        art_words_start(&aw, &A, 0, &k);
        art_play_tune(&aw.p, TUNE, 0);
        while ((got = art_words_next(&aw, W + nw, 8)) > 0)
            nw += got;
        memset(&saved, 0, sizeof saved);
        saved.flat = W, saved.count = nw, saved.duration_ms = k.duration_ms;
        play(&saved, 0, 0);
        for (i = 0; i < np && i < nout && same; i++)
            if (P[i].st != OUT[i].st || P[i].d1 != OUT[i].d1 || P[i].d2 != OUT[i].d2)
                same = 0;
        CHECK(same && np == nout, "tuned, saved: %u messages, played %u", nout, np);
    }
    TUNE = 0;
}

static void long_take(void)                       /* 70 line notes over a vamp: 64 arranged, the rest as it was */
{
    rec_take k;
    unsigned i, passed = 0, line_ch = 0;
    int r;
    nev = 0;
    for (i = 0; i < 70; i++)
        note(i * 250u, 240, 9, (uint8_t)(72 + (i * 5u) % 7u), 100);
    for (i = 0; i < 9; i++) {
        note(i * 2000u, 1990, 2, 48, 70);
        note(i * 2000u, 1990, 3, 52, 70);
        note(i * 2000u, 1990, 4, i & 1u ? 57 : 55, 70);
    }
    take_of(&k);
    r = art_split(&A, &k, 500, RAW);
    CHECK(r == ART_OK && A.nline == ART_MAX_LINE && A.lost, "long: split %d, %u line notes, lost %u", r, A.nline, A.lost);
    art_begin(&A, &ARR_QUARTET);
    CHECK(A.chunks == (ART_MAX_LINE + ARR_MAX_NOTES - 1u) / ARR_MAX_NOTES, "chunks: %u", A.chunks);
    while (art_step(&A, 0, 7, &S, R) > 0)
        ;
    play(&k, 1, 1);
    for (i = 0; i < nout; i++)
        if ((OUT[i].st & 0xF0u) == 0x90u && OUT[i].d2 && OUT[i].t >= 64u * 250u) {
            passed++;
            line_ch += (OUT[i].st & 15u) == 9u;
        }
    CHECK(line_ch == 6, "past the arrangement: %u line notes as they were (of %u notes), not 6", line_ch, passed);
    notes_balance("long");
}

static void no_chords(void)
{
    rec_take k;
    unsigned i;
    nev = 0;
    for (i = 0; i < 8; i++)
        note(i * 500u, 480, 1, (uint8_t)(60 + i), 100);
    take_of(&k);
    CHECK(art_split(&A, &k, 500, RAW) == ART_ERR_NO_CHORDS, "a line alone: no chords");
}

int main(void)
{
    detection();
    split_and_arrange();
    tuned_take();
    long_take();
    no_chords();
    printf("arrtake: a take split, arranged in %u-note chunks, played and saved; %d failures (state %u bytes)\n",
           (unsigned)ARR_MAX_NOTES, fails, (unsigned)sizeof(art_take));
    return fails ? 1 : 0;
}
