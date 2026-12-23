/* SPDX-License-Identifier: GPL-3.0-only */
#include "synth.h"
#include <stdint.h>
#ifdef SYNTH_FM1                        /* (WindCore's path in RAM may call no XIP code: fastmath's helpers, static
                                         * inline, are always inlined in this unit; at -Os the compiler would keep some
                                         * out of line, in the flash) */
#define inline __inline__ __attribute__((always_inline))
#endif
#include "fastmath.h"
#ifdef SYNTH_FM1
#undef inline
#endif
#include "wt_tables.h"
#ifdef SYNTH_FM1                        /* (the FM-1's build, fm1.toml o2_cflags) WindCore's per-sample path from RAM */
#include "plat.h"
#define WC_HOT PLAT_RAM_CODE
#define WC_FAR(fn) PLAT_FAR(fn)
#endif
#include "../core/windcore.c"            /* (0.19) WINDCORE: Vane's WindCore, the C port (this unit, at -O2) */
#include "../core/clair.c"               /* (0.22) CLAIR: the suite's electric piano, the C port (this unit, at -O2) */

static float SR = 44100.0f;              /* the sample rate: the FM-1's; another host's with synth_rate */
#define NVOICE 12u

typedef struct {
    uint8_t ch, note, gate, used;
    float vel, level, phase, base, target, poly;
    float ic1, ic2, lp;                  /* the filter's state */
    float sp, ss, sb, sp1, ss1, sb1;     /* pressure, slide and bend, smoothed twice (no zipper) */
    float br, br1;                       /* (POLY+BR, MONO+BR) its breath, smoothed twice */
    float lb, lb_of, mul, mul_of;        /* caches: log2 of the pitch in Hz (for base lb_of), the bend's ratio (for sb) */
    uint32_t nz;                         /* NOISE's generator */
    float phase2, phsub, cont;           /* DETUNE's second saw, SUB's square (two octaves down), PLUCK's contour (1 at
                                          * the note's start, falling at DECAY) */
    uint32_t age;
    /* ONSET's burst: samples left, its envelope (rising, then each sample's fall), its two filters' coefficients and
     * states (a high-pass, then a low-pass: Vane's band), its drive, its level, its noise */
    uint32_t on_n, on_rise, on_fade;
    float on_e, on_ai, on_dm, on_amp, on_drive, on_g1, on_g2, h1, h2, l1, l2;
    uint8_t on_lp, on_hp;
    uint32_t on_nz;
    cl_voice cv;                         /* (0.22) CLAIR: its voice */
} voice_t;

/* ONSET's ten (Vane's Assets/transients/gen_inharmonic.py, its recipes): the band (a high-pass at lo, a low-pass at
 * hi: 0 none), the envelope's rise and fall (ms), the length (ms), the drive (tanh, 0 none), and the level that makes
 * each one's peak about the same (measured: tools/onset_cal.c) */
static const struct { float lo, hi, rise, fall, len, drive, gain; } ONSET[SYNTH_ONSETS] = {
    {0, 0, 0, 0, 0, 0, 0},                       /* OFF */
    {700, 2200, 1.0f, 28, 90, 0, 1.27f},          /* TONGUE: a wind's "tut" */
    {1500, 0, 0.2f, 5, 18, 0, 0.49f},             /* CLICK: a key, mechanical */
    {2500, 0, 5.0f, 75, 130, 0, 0.37f},           /* CHIFF: breath, a soft start */
    {300, 1400, 0.5f, 40, 95, 0, 1.45f},          /* KNOCK: wood */
    {2500, 6000, 0.3f, 16, 45, 0, 0.87f},         /* PICK: a string's friction */
    {900, 3000, 2.0f, 42, 95, 3.0f, 0.89f},       /* BUZZ: a reed's bite */
    {3500, 5000, 0.3f, 90, 150, 0, 1.02f},        /* PING: metallic */
    {1800, 3200, 8.0f, 55, 110, 0, 1.09f},        /* SQUEAK: a finger */
    {400, 1800, 3.0f, 45, 90, 2.5f, 0.97f},       /* SCRATCH: a bow */
    {1200, 0, 0.2f, 14, 35, 0, 0.47f},            /* TICK: a snare's */
};
const char *const SYNTH_TABLE_NAMES[SYNTH_TABLES] = {"WAVE", "OBOE", "VIOLIN", "STACK", "STRINGS", "PLUCK", "PERFECT",
                                                     "WINDCORE"};
typedef char wt_tables_match[WT_N + 2u == SYNTH_TABLES ? 1 : -1];
const char *const SYNTH_ONSET_NAMES[SYNTH_ONSETS] = {"OFF", "TONGUE", "CLICK", "CHIFF", "KNOCK", "PICK", "BUZZ",
                                                     "PING", "SQUEAK", "SCRATCH", "TICK"};

/* YARD's own sounds (0.10, the maintainer 2026-11-22: the light synth to build on), first on PRESETS: TONE REL GLIDE ATTACK DECAY
 * RES DETUNE SUB PLUCK (GLIDE, the PLAY page's, stays as it is); mono: one voice, legato, whatever PLAY says */
/* (0.16) each one's LEVEL measured (make loud: the same ordinary phrase's loudest moment to -18 dB (-26 before the outputs went up 8 dB), as Clipper's
 * trims): they were 16 dB apart, CLAV the quietest, SAW the loudest */
/* (0.16) each sound's LEVEL measured to one loudness on the ordinary phrase (tools/yard_loud.c: chords; a mono sound,
 * a line); (0.17.1: "halfway") the chord sounds 3 dB over it (6 half steps; CLAV 2.5 dB, at LEVEL's top), as
 * Clipper's (tools/clp_trim.c POLY_UP_DB): a single note about 3 dB under a mono sound's, a chord about 3 dB over */
const synth_sound_t SYNTH_SOUNDS[] = {
    {"SAW", 0, {56, 60, 30, 24, 64, 0, 0, 0, 0, [SP_LEVEL] = 54}},          /* (0.9's saw, as it was; 0.16: 6 dB down) */
    {"PAD", 0, {48, 96, 30, 86, 64, 20, 72, 0, 0, [SP_LEVEL] = 56}},
    {"ENSEMBLE", 0, {62, 82, 30, 62, 64, 8, 110, 0, 0, [SP_LEVEL] = 54}},
    {"KEYS", 0, {70, 52, 30, 4, 74, 16, 22, 0, 72, [SP_LEVEL] = 56}},
    {"PLUCK", 0, {44, 42, 30, 0, 44, 46, 0, 0, 112, [SP_LEVEL] = 66}},
    {"BRASS", 0, {40, 42, 30, 30, 60, 22, 52, 24, 38, [SP_LEVEL] = 57}},
    {"LEAD", 1, {76, 30, 30, 6, 64, 52, 40, 0, 20, [SP_LEVEL] = 66}},
    {"BASS", 1, {34, 26, 30, 0, 40, 40, 0, 92, 60, [SP_LEVEL] = 72}},
    /* WIND (0.11): a triangle and its breath's noise (with POLY+BR or MONO+BR: the breath the level) */
    {"WIND", 1, {52, 32, 30, 22, 64, 16, 26, 0, 0, 127, 0, 40, 0, [SP_LEVEL] = 60}},
    /* (0.11) the oscillators' choices: TONE REL GLIDE ATTACK DECAY RES DETUNE SUB PLUCK WAVE PW NOISE FILTER */
    {"HOLLOW", 0, {60, 80, 30, 40, 64, 10, 30, 0, 0, 64, 40, 0, 0, [SP_LEVEL] = 47}},     /* a pulse pad: pressure narrows it */
    {"FLUTE", 1, {64, 30, 30, 30, 64, 5, 0, 0, 0, 127, 0, 55, 0, [SP_LEVEL] = 63}},       /* a triangle, breath noise */
    {"REED", 1, {58, 28, 30, 12, 64, 35, 10, 0, 0, 64, 110, 20, 64, [SP_LEVEL] = 51}},    /* a narrow pulse through the bandpass */
    {"CLAV", 0, {80, 20, 30, 0, 30, 40, 0, 0, 100, 64, 100, 0, 127, [SP_LEVEL] = 72}},    /* a narrow pulse, highpassed, plucked */
    /* (0.19) Vane's wavetables (TABLE: the middle of each one's zone); MORPH BY: pressure or breath moves through the
     * table, as Vane's Play */
    {"OBOE", 1, {70, 28, 30, 14, 64, 10, 0, 0, 0, 0, 0, 12, 0, 17, 50, 69, SYNTH_TABLE_V(1), 16, 80}},     /* TONGUE at the start */
    {"VIOLIN", 1, {72, 40, 30, 40, 64, 8, 18, 0, 0, 0, 0, 0, 0, 110, 36, 63, SYNTH_TABLE_V(2), 8, 96}},     /* SCRATCH: a bow */
    {"STACK", 0, {66, 84, 30, 56, 64, 6, 46, 0, 0, 0, 0, 0, 0, 0, 0, 56, SYNTH_TABLE_V(3), 40, 64}},        /* a pad of partials */
    /* (0.19) WINDCORE, Vane's reed woodwind (an engine of its own: its sounds, its family). Its character on the
     * values (synth.h): TONE Bell, REL, GLIDE, ATTACK, DECAY Bloom, RES Body, DETUNE Vibrato, SUB Chiff, PLUCK Response,
     * WAVE HORNS, PW Embouchure, NOISE Air, FILTER Reed, ONSET, ONSET LVL, LEVEL, (WINDCORE), MORPH Mouth, MORPH BY
     * Mouth strength. Not mono: PLAY says (POLY: up to HORNS notes). HORN is Vane's defaults; the others start from it */
    {"HORN", 0, {73, 30, 30, 20, 57, 64, 0, 13, 73, SYNTH_HORNS_V(4), 51, 25, 60, 0, 0, 66, SYNTH_WIND_V, 64, 38}},
    {"DARK REED", 0, {40, 30, 30, 24, 57, 80, 0, 8, 66, SYNTH_HORNS_V(4), 35, 35, 45, 0, 0, 66, SYNTH_WIND_V, 30, 50}},
    {"BRIGHT REED", 0, {100, 26, 30, 14, 50, 60, 0, 25, 90, SYNTH_HORNS_V(4), 85, 18, 80, 0, 0, 64, SYNTH_WIND_V, 100, 45}},
    {"BREATHY", 0, {60, 34, 30, 30, 80, 64, 20, 45, 70, SYNTH_HORNS_V(4), 40, 75, 55, 0, 0, 66, SYNTH_WIND_V, 50, 30}},
    {"REED CHOIR", 0, {60, 60, 30, 50, 90, 70, 35, 10, 70, SYNTH_HORNS_V(4), 48, 30, 60, 0, 0, 66, SYNTH_WIND_V, 64, 38}},
    /* (0.22) CLAIR, the suite's electric piano: the kit's six (Clair EP 0.1), each number as near as YARD's values hold
     * it (tools/clair_sounds.py: CL_FROM's inverse); LEVEL its trim and a measured level. TONE Bell, REL Release,
     * GLIDE, ATTACK Sustain, DECAY, RES Body, DETUNE Stretch, SUB Strike, PLUCK Ring, WAVE Ratio, PW Shimmer, NOISE
     * Space, FMODE Tremolo, ONSET, ONSET LVL, LEVEL, (CLAIR), MORPH Pressure, MORPH BY Breath */
    {"CLEARWATER", 0, {77, 19, 0, 8, 41, 62, 23, 66, 21, 97, 41, 24, 10, 0, 0, 64, SYNTH_CLAIR_V, 89, 64}},
    {"VELVET", 0, {29, 19, 0, 5, 33, 86, 10, 34, 9, 45, 20, 17, 62, 0, 0, 64, SYNTH_CLAIR_V, 89, 64}},
    {"ICE LANTERN", 0, {107, 42, 0, 3, 53, 20, 66, 72, 65, 67, 66, 41, 10, 0, 0, 63, SYNTH_CLAIR_V, 89, 64}},
    {"POCKET WIRE", 0, {64, 6, 0, 0, 12, 118, 5, 117, 6, 30, 8, 5, 10, 0, 0, 69, SYNTH_CLAIR_V, 89, 64}},
    {"AIR CHOIR", 0, {50, 38, 0, 50, 50, 30, 32, 18, 47, 22, 76, 43, 10, 0, 0, 61, SYNTH_CLAIR_V, 119, 119}},
    {"ORBIT GLASS", 0, {104, 31, 0, 15, 29, 50, 116, 86, 51, 37, 44, 30, 36, 0, 0, 64, SYNTH_CLAIR_V, 89, 64}},
};
const unsigned SYNTH_NSOUNDS = sizeof SYNTH_SOUNDS / sizeof SYNTH_SOUNDS[0];

static voice_t vc[NVOICE];
static float bend[16], slide[16], press[16];   /* per channel: semitones, 0..1, 0..1 */
static uint8_t bend_range[16], rpn_msb[16], rpn_lsb[16];
static volatile uint8_t prm[SP_N];
static uint32_t clock_age;
static float gain_now;
static uint8_t mono, breath_on;          /* synth_mode */
/* breath (CC2 / CC11), 0..1: per channel once a channel has sent it (a wind controller's notes follow their own
 * breath, an overdub's and the recording's apart: the maintainer 2026-11-22); a voice on a channel that never has (the panel's
 * keys with a breath controller) follows the latest from any */
static float breath_in, ch_breath[16];
static uint16_t ch_breathed;
static inline __attribute__((always_inline)) float breath_of(uint32_t ch) { return ch_breathed >> (ch & 15u) & 1u ? ch_breath[ch & 15u] : breath_in; }
#define NSTACK 16u
static struct { uint8_t ch, note, vel; } stk[NSTACK];   /* mono: the notes held, the latest last */
static uint32_t nstk;

/* the filter's coefficient by the cutoff in octaves: g = tan(pi fc / SR) and the one-pole's c1 = min(1, 2 pi fc / SR),
 * 16 points an octave from 20 Hz to 16 kHz, interpolated (g within 0.03% below 4 kHz, 0.2% at 16 kHz: a few cents of
 * cutoff). -DSYNTH_EXACT computes them each time instead (for comparison: tools/synth_cmp.c) */
#define FT_LO 4.32192809f                /* log2(20) */
#define FT_HI 13.96578428f               /* log2(16000) */
#define FT_PER 16.0f
#define FT_N 157u                        /* (FT_HI - FT_LO) * FT_PER = 154.3 intervals, and guards */
static float ft_g[FT_N + 1u], ft_c1[FT_N + 1u];
static void ft_init(void)
{
    uint32_t i;
    for (i = 0; i <= FT_N; i++) {
        float fc = fm_exp2f(FT_LO + (float)i * (1.0f / FT_PER));
        ft_g[i] = fm_tanf(3.14159265f * fm_minf(fc, 16000.0f) * (1.0f / SR));
        ft_c1[i] = fm_minf(1.0f, 6.2831853f * fc * (1.0f / SR));
    }
}

static float note_inc(float note) { return 440.0f * fm_exp2f((note - 69.0f) * (1.0f / 12.0f)) * (1.0f / SR); }

void synth_rate(float sr) { SR = sr > 8000.0f ? sr : 44100.0f; }

void synth_init(const uint8_t p[SP_N])
{
    uint32_t i;
    for (i = 0; i < SP_N; i++)
        prm[i] = p[i];
    ft_init();
    for (i = 0; i < NVOICE; i++)
        vc[i].lb_of = vc[i].mul_of = -1.0f, vc[i].nz = 0x9E3779B9u * (i + 1u);
    for (i = 0; i < 16u; i++) {
        bend_range[i] = i ? 48u : 2u;    /* MPE's defaults: members 48, the master 2 */
        slide[i] = 0.5f;                 /* CC74 at rest: 64 (bipolar controllers rest there) */
        rpn_msb[i] = rpn_lsb[i] = 127u;
    }
}

void synth_mode(uint32_t m, uint32_t b)
{
    uint32_t i;
    if (m != mono)                       /* a change of mode lets everything go */
        for (i = 0; i < NVOICE; i++)
            vc[i].gate = 0;
    mono = (uint8_t)(m != 0);
    breath_on = (uint8_t)(b != 0);
    nstk = 0;
}

uint32_t synth_param(uint32_t which) { return which < SP_N ? prm[which] : 0u; }
void synth_set(uint32_t which, uint32_t v)
{
    if (which < SP_N)
        prm[which] = (uint8_t)(v > 127u ? 127u : v);
}

uint32_t synth_voices(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += vc[i].gate;
    return n;
}

uint32_t synth_voices_active(void)       /* (0.17.2, POLY COMP) voices sounding: held, or releasing still audible */
{
    uint32_t i, n = 0;
    for (i = 0; i < NVOICE; i++)
        n += vc[i].gate || vc[i].level >= 1e-4f;
    return n;
}

void synth_panic(void)
{
    uint32_t i;
    for (i = 0; i < NVOICE; i++)
        vc[i].gate = 0, vc[i].level = 0.0f;
}

static void onset_start(voice_t *v, uint32_t vel);
static int32_t wind_slot(uint32_t j);
static void voice_on(uint32_t ch, uint32_t note, uint32_t vel)
{
    uint32_t i, best = 0, half[2] = {0, 0};
    float best_score = 1e9f;
    voice_t *v;
    for (i = 0; i < NVOICE; i++)         /* (the voices sounding in each half: a tie goes to the emptier one, so a
                                          * chord spreads over both cores) */
        half[i >= NVOICE / 2u] += vc[i].gate || vc[i].level >= 1e-4f;
    for (i = 0; i < NVOICE; i++) {       /* the same note again, else a free voice (nearest pitch: it glides), else the oldest */
        float score;
        v = &vc[i];
        if (SYNTH_WIND(prm) && wind_slot(i) < 0)   /* (WINDCORE: only the horns' voices) */
            continue;
        if (v->gate && v->ch == ch && v->note == note) {
            best = i;
            break;
        }
        /* the voice that last played this note, still releasing or not: it starts again, no glide (a repeated
         * note or chord sounded smeared, its voices gliding in from others': the maintainer, 2026-11-22) */
        if (!v->gate && v->used && v->note == note)
            score = -1.0f + v->level * 1e-3f;
        else
            score = v->gate ? 1000.0f - (float)(clock_age - v->age) * 1e-3f
                            : (v->used ? fm_fabsf((float)v->note - (float)note) : 200.0f) + v->level * 50.0f +
                                  (float)half[i >= NVOICE / 2u] * 0.01f;
        if (score < best_score)
            best_score = score, best = i;
    }
    v = &vc[best];
    v->target = note_inc((float)note);
    if (!v->used || !prm[SP_GLIDE])
        v->base = v->target;
    v->ch = (uint8_t)ch;
    v->note = (uint8_t)note;
    v->vel = 0.4f + 0.6f * (float)vel * (1.0f / 127.0f);   /* velocity: about 8 dB of level, and brightness */
    v->poly = 0.0f;
    v->sp = v->sp1 = fm_maxf(press[ch], press[0]);   /* the controls start where they are: no sweep from the last note */
    v->ss = v->ss1 = slide[ch];
    v->sb = v->sb1 = bend[ch] + (ch ? bend[0] : 0.0f);
    v->br = v->br1 = breath_of(ch);
    v->cont = 1.0f;
    v->gate = 1;
    v->used = 1;
    v->age = ++clock_age;
    cl_voice_on(&v->cv);                 /* (CLAIR: struck again) */
    onset_start(v, vel);
}

/* (ONSET) a note's burst from its start: the type's band, envelope and length at this sample rate, its level by
 * ONSET LVL (squared: a gentle start) and the velocity; a legato note has none */
static void onset_start(voice_t *v, uint32_t vel)
{
    uint32_t t = SYNTH_ONSET(prm[SP_ONSET]);
    float lv = (float)prm[SP_ONSET_LVL] * (1.0f / 127.0f), rise;
    v->on_n = 0;
    if (!t || t >= SYNTH_ONSETS || lv <= 0.0f)
        return;
    rise = fm_maxf(1.0f, ONSET[t].rise * 0.001f * SR);
    v->on_n = (uint32_t)(ONSET[t].len * 0.001f * SR);
    v->on_rise = (uint32_t)rise;
    v->on_fade = (uint32_t)(0.003f * SR);           /* (a 3 ms fade at its end: no click) */
    v->on_e = 0.0f, v->on_ai = 1.0f / rise;
    v->on_dm = fm_exp2f(-1.4427f / (ONSET[t].fall * 0.001f * SR));
    v->on_amp = 1.6f * lv * lv * ONSET[t].gain * (0.4f + 0.6f * (float)vel * (1.0f / 127.0f));   /* (full: a note's peak) */
    v->on_drive = ONSET[t].drive;
    v->on_hp = ONSET[t].lo > 0.0f, v->on_lp = ONSET[t].hi > 0.0f;
    v->on_g1 = fm_tanf(3.14159265f * fm_minf(ONSET[t].lo, 0.45f * SR) / SR);
    v->on_g2 = fm_tanf(3.14159265f * fm_minf(ONSET[t].hi, 0.45f * SR) / SR);
    v->h1 = v->h2 = v->l1 = v->l2 = 0.0f;
    if (!v->on_nz)
        v->on_nz = 0x2545F491u ^ (uint32_t)(v - vc) * 0x9E3779B9u;
}
static inline __attribute__((always_inline)) float onset_tick(voice_t *v)   /* its next sample */
{
    float x, a1, a2, a3, w1, w2, w3, e;
    const float k = 1.41421356f;     /* (Butterworth: two poles each) */
    uint32_t n = v->on_n--;
    v->on_nz = v->on_nz * 1664525u + 1013904223u;
    x = (float)(int32_t)v->on_nz * (1.0f / 2147483648.0f) * 1.7320508f;   /* (unit spread, as Vane's normal noise) */
    if (v->on_hp) {                  /* the band's low edge: the SVF's high-pass */
        a1 = 1.0f / (1.0f + v->on_g1 * (v->on_g1 + k)), a2 = v->on_g1 * a1, a3 = v->on_g1 * a2;
        w3 = x - v->h2, w1 = a1 * v->h1 + a2 * w3, w2 = v->h2 + a2 * v->h1 + a3 * w3;
        v->h1 = 2.0f * w1 - v->h1, v->h2 = 2.0f * w2 - v->h2;
        x = x - k * w1 - w2;
    }
    if (v->on_lp) {                  /* its high edge: the low-pass */
        a1 = 1.0f / (1.0f + v->on_g2 * (v->on_g2 + k)), a2 = v->on_g2 * a1, a3 = v->on_g2 * a2;
        w3 = x - v->l2, w1 = a1 * v->l1 + a2 * w3, w2 = v->l2 + a2 * v->l1 + a3 * w3;
        v->l1 = 2.0f * w1 - v->l1, v->l2 = 2.0f * w2 - v->l2;
        x = w2;
    }
    if (v->on_drive > 0.0f)          /* BUZZ, SCRATCH: grit */
        x = fm_tanhf(x * v->on_drive);
    if (v->on_rise) {
        v->on_rise--;
        v->on_e += v->on_ai;
        e = v->on_e;
    } else
        e = v->on_e *= v->on_dm;
    if (n <= v->on_fade)
        e *= (float)n / (float)v->on_fade;
    return x * e * v->on_amp;
}

/* mono: one voice; a note played while another is held slides to it (legato: the envelope goes on), its release
 * goes back to the note still held, the last release lets go */
static void mono_to(uint32_t ch, uint32_t note, uint32_t vel, int legato)
{
    voice_t *v = &vc[0];
    v->target = note_inc((float)note);
    if (!legato) {
        if (!v->used || !prm[SP_GLIDE])
            v->base = v->target;
        v->vel = 0.4f + 0.6f * (float)vel * (1.0f / 127.0f);
        v->cont = 1.0f;
        v->gate = 1;
        v->age = ++clock_age;
        cl_voice_on(&v->cv);             /* (CLAIR: struck; legato, it goes on) */
        onset_start(v, vel);             /* (a new note, not a legato one: its burst) */
    } else if (ch != v->ch && bend[ch] != 0.0f)
        v->base = v->target;             /* (0.20: legato onto a channel already bent, the app's legato glide: the bend
                                          * is the glide, not a slide from the last note as well) */
    v->ch = (uint8_t)ch;
    v->note = (uint8_t)note;
    v->used = 1;
    v->sb = v->sb1 = bend[ch] + (ch ? bend[0] : 0.0f);
}

static void mono_event(uint32_t ch, uint32_t note, uint32_t vel)
{
    uint32_t i, j;
    for (i = j = 0; i < nstk; i++)       /* the note, out of the stack wherever it is */
        if (!(stk[i].ch == ch && stk[i].note == note))
            stk[j++] = stk[i];
    nstk = j;
    if (vel) {
        int legato = vc[0].gate && nstk > 0;
        if (nstk == NSTACK) {
            for (i = 1; i < NSTACK; i++)
                stk[i - 1] = stk[i];
            nstk--;
        }
        stk[nstk].ch = (uint8_t)ch, stk[nstk].note = (uint8_t)note, stk[nstk].vel = (uint8_t)vel;
        nstk++;
        mono_to(ch, note, vel, legato);
    } else if (vc[0].gate && vc[0].ch == ch && vc[0].note == note) {
        if (nstk)
            mono_to(stk[nstk - 1].ch, stk[nstk - 1].note, stk[nstk - 1].vel, 1);
        else
            vc[0].gate = 0;
    }
}

void synth_event(uint32_t st, uint32_t d1, uint32_t d2)
{
    uint32_t kind = st & 0xF0u, ch = st & 0x0Fu, i;
    if (mono && (kind == 0x90u || kind == 0x80u))
        mono_event(ch, d1, kind == 0x90u ? d2 : 0u);
    else if (kind == 0x90u && d2)
        voice_on(ch, d1, d2);
    else if (kind == 0x80u || kind == 0x90u) {
        for (i = 0; i < NVOICE; i++)
            if (vc[i].gate && vc[i].ch == ch && vc[i].note == d1)
                vc[i].gate = 0;
    } else if (kind == 0xA0u) {          /* poly pressure */
        for (i = 0; i < NVOICE; i++)
            if (vc[i].gate && vc[i].ch == ch && vc[i].note == d1)
                vc[i].poly = (float)d2 * (1.0f / 127.0f);
    } else if (kind == 0xD0u)
        press[ch] = (float)d1 * (1.0f / 127.0f);
    else if (kind == 0xE0u)
        bend[ch] = ((float)(d2 << 7 | d1) - 8192.0f) * (1.0f / 8192.0f) * (float)bend_range[ch];
    else if (kind == 0xB0u) {
        if (d1 == SYNTH_CC_TONE) {
            if (ch)
                slide[ch] = (float)d2 * (1.0f / 127.0f);   /* MPE slide: this note's brightness, 64 neutral */
            else
                prm[SP_TONE] = (uint8_t)d2;
        } else if (d1 == 2u || d1 == 11u) {   /* breath (CC2), or expression (CC11) from a wind controller */
            breath_in = ch_breath[ch] = (float)d2 * (1.0f / 127.0f);
            ch_breathed |= (uint16_t)(1u << ch);
        }
        else if (d1 == SYNTH_CC_REL && !ch)
            prm[SP_REL] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_GLIDE && !ch)
            prm[SP_GLIDE] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_ATTACK && !ch)
            prm[SP_ATTACK] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_DECAY && !ch)
            prm[SP_DECAY] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_RES && !ch)
            prm[SP_RES] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_DETUNE && !ch)
            prm[SP_DETUNE] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_SUB && !ch)
            prm[SP_SUB] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_PLUCK && !ch)
            prm[SP_PLUCK] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_WAVE && !ch)
            prm[SP_WAVE] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_PW && !ch)
            prm[SP_PW] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_NOISE && !ch)
            prm[SP_NOISE] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_FMODE && !ch)
            prm[SP_FMODE] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_ONSET && !ch)
            prm[SP_ONSET] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_ONSET_LVL && !ch)
            prm[SP_ONSET_LVL] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_LEVEL && !ch)
            prm[SP_LEVEL] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_TABLE && !ch)
            prm[SP_TABLE] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_MORPH && !ch)
            prm[SP_MORPH] = (uint8_t)d2;
        else if (d1 == SYNTH_CC_MMOD && !ch)
            prm[SP_MMOD] = (uint8_t)d2;
        else if (d1 == 101u)
            rpn_msb[ch] = (uint8_t)d2;
        else if (d1 == 100u)
            rpn_lsb[ch] = (uint8_t)d2;
        else if (d1 == 6u && rpn_msb[ch] == 0u && rpn_lsb[ch] == 0u)
            bend_range[ch] = (uint8_t)(d2 > 96u ? 96u : d2);   /* RPN 0: this channel's bend range */
        else if (d1 == 121u) {           /* reset controllers */
            bend[ch] = press[ch] = 0.0f;
            slide[ch] = 0.5f;
        }
        else if (d1 == 123u) {
            for (i = 0; i < NVOICE; i++)
                vc[i].gate = 0;
            nstk = 0;
        }
    }
}

/* the block's values, worked out once (synth_render), read by both cores' voices */
static struct {
    uint32_t n;
    float rel, att, glide, tone, batt, k, rgain, dec, pluck, sus, sub, det, dmul, g2, pw, noise;
    uint32_t wave, fmode;
    uint32_t table;                      /* TABLE: 0 WAVE's shape, else Vane's table table - 1; SYNTH_TABLE_WIND */
    float morph, mmod;                   /* MORPH, 0..1; MORPH BY, 0..1 */
    uint32_t clair;                      /* (0.22) CLAIR plays (table then 0) */
    cl_patch cp;                         /* .. its numbers, from the values (clair_block) */
} bk;

static uint8_t cl_ready;                 /* (0.22) CLAIR's room set in WINDCORE's memory (clair_block) */
/* ---- (0.19, stage 2) WINDCORE: Vane's WindCore (core/windcore.c), up to four horns ---- */
/* the horns' voices: two in each half, so a chord of them spreads over both cores (voices 0, 6, 1, 7); MONO: the
 * first (vc[0], mono_to's) */
static const uint8_t WC_VOICE[SYNTH_HORNS_MAX] = {0, NVOICE / 2u, 1, NVOICE / 2u + 1u};
static wc_engine *wce[SYNTH_HORNS_MAX];  /* each horn's engine and delay line: the caller's memory (synth_wind_buffer) */
static float *wc_line[SYNTH_HORNS_MAX];
static uint32_t wc_have;                 /* horns the memory holds */
static float *wc_mem;                    /* (0.22) that memory, and its floats: CLAIR's room takes it while it plays */
static uint32_t wc_mem_n;
static uint8_t wc_ready, wc_idle[SYNTH_HORNS_MAX] = {1, 1, 1, 1};
static uint8_t wc_knob[11] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};   /* the values last made into
                                                                                       * its character */
static uint32_t wc_quiet[SYNTH_HORNS_MAX];   /* samples each has been silent (it rests after a second) */
typedef char wc_engine_fits[sizeof(wc_engine) <= SYNTH_WIND_ENG * sizeof(float) ? 1 : -1];
void synth_wind_buffer(float *buf, uint32_t n)
{
    uint32_t k;
    /* (the memory is only ever an engine's state and its line: a pool, carved) */
    wc_have = buf ? n / SYNTH_WIND_PER : 0u;
    wc_mem = buf, wc_mem_n = buf ? n : 0u;
    if (wc_have > SYNTH_HORNS_MAX)
        wc_have = SYNTH_HORNS_MAX;
    for (k = 0; k < SYNTH_HORNS_MAX; k++) {
        wce[k] = k < wc_have ? (wc_engine *)(void *)(buf + k * SYNTH_WIND_PER) : 0;
        wc_line[k] = k < wc_have ? buf + k * SYNTH_WIND_PER + SYNTH_WIND_ENG : 0;
        wc_idle[k] = 1;
    }
    wc_ready = 0;
    cl_ready = 0;
}
uint32_t synth_wind_sounding(void)
{
    uint32_t k, n = 0;
    if (!SYNTH_WIND(prm))
        return 0u;
    for (k = 0; k < wc_have; k++)
        n += !wc_idle[k];
    return n;
}
static uint32_t wind_horns(void)         /* the horns playing now: MONO one, POLY HORNS (as many as the memory holds) */
{
    uint32_t h = mono ? 1u : SYNTH_HORNS(prm[SP_WAVE]);
    return h < wc_have ? h : wc_have;
}
static int32_t wind_slot(uint32_t j)     /* voice j's horn, or -1 */
{
    uint32_t k, h = wind_horns();
    for (k = 0; k < h; k++)
        if (WC_VOICE[k] == j)
            return (int32_t)k;
    return -1;
}
/* YARD's values as WindCore's controls: each 0..127 the control's 0..1 */
static const uint8_t WC_FROM_SP[11] = {SP_NOISE, SP_PW, SP_PLUCK, SP_RES, SP_TONE, SP_DETUNE, SP_SUB, SP_MORPH, SP_MMOD,
                                       SP_DECAY, SP_FMODE};
static const uint8_t WC_TO_CTL[11] = {WCC_AIR, WCC_BITE, WCC_RESPONSE, WCC_BODY, WCC_BELL, WCC_VIBRATO, WCC_CHIFF, WCC_MOUTH,
                                      WCC_MOUTHDEPTH, WCC_BLOOM, WCC_REED};
static void wind_block(void)             /* (synth_render, before the cores split) ready, its character as the values */
{
    uint32_t i, k, changed = 0;
    if (!wc_have)
        return;
    if (!wc_ready) {
        cl_ready = 0;                    /* (the memory is the horns' again: CLAIR's room starts afresh next time) */
        for (k = 0; k < wc_have; k++) {
            wce[k]->seed = 74565u + 7919u * k;   /* (each horn's own noise) */
            wc_prepare(wce[k], SR, 1u, wc_line[k], SYNTH_WIND_LINE);
            wc_idle[k] = 1, wc_quiet[k] = 0;
        }
        wc_ready = 1, changed = 1;
    }
    for (i = 0; i < 11u; i++)
        changed |= wc_knob[i] != prm[WC_FROM_SP[i]];
    if (changed) {
        float pos[WC_NCONTROLS];
        for (i = 0; i < WC_NCONTROLS; i++)
            pos[i] = wc_control_default(i);
        pos[WCC_KEYNOISE] = 0.0f;        /* (0.20) no key noise: Vane's control starts at 0.2, its engine at 0; on
                                          * the FM-1 no knob reached it, so a slur always hissed (its own control: to
                                          * come) */
        for (i = 0; i < 11u; i++)
            wc_knob[i] = prm[WC_FROM_SP[i]], pos[WC_TO_CTL[i]] = (float)wc_knob[i] * (1.0f / 127.0f);
        for (k = 0; k < wc_have; k++)
            wc_character(wce[k], pos);
    }
}
#define WIND_GAIN 1.6f                   /* (its level beside a YARD voice's; LEVEL measures each sound) */
/* a horn's voice: the breath (POLY+BR, MONO+BR), or the envelope and the velocity with pressure adding; the note
 * and the bend; no filter (the horn has its own), ONSET over it. Horn k is voice v's alone (either core) */
WC_HOT static void wind_voice(voice_t *v, uint32_t k, float *acc)   /* (the FM-1: from RAM) */
{
    uint32_t n = bk.n, i0, i;
    wc_engine *e = wce[k];
    float p = fm_maxf(fm_maxf(press[v->ch], press[0]), v->poly), b = bend[v->ch] + (v->ch ? bend[0] : 0.0f);
    if (!wc_ready)
        return;
    if (v->gate)
        wc_idle[k] = 0, wc_quiet[k] = 0;
    if (wc_idle[k]) {
        v->level = 0.0f, v->on_n = 0;
        return;
    }
    for (i0 = 0; i0 < n; i0 += 16u) {
        uint32_t end = i0 + 16u < n ? i0 + 16u : n;
        float bt = breath_of(v->ch), a = breath_on ? bk.batt : bk.att, wb;
        v->br1 += (bt - v->br1) * 0.15f, v->br += (v->br1 - v->br) * 0.15f;
        v->sp1 += (p - v->sp1) * 0.04f, v->sp += (v->sp1 - v->sp) * 0.04f;
        v->sb1 += (b - v->sb1) * 0.04f, v->sb += (v->sb1 - v->sb) * 0.04f;
        /* (after a release these decay toward 0 and, unflushed, go subnormal: the level and the pressure became the
         * horn's breath, and four horns computing on subnormals cost twice as much, at the end of every chord) */
        v->level = fm_flush(v->level), v->br1 = fm_flush(v->br1), v->br = fm_flush(v->br);
        v->sp1 = fm_flush(v->sp1), v->sp = fm_flush(v->sp), v->sb1 = fm_flush(v->sb1), v->sb = fm_flush(v->sb);
        WC_FAR(wc_set_pitch)(e, (float)v->note, v->sb);   /* (once in 16: from the flash) */
        for (i = i0; i < end; i++) {
            float y;
            v->level += v->gate ? (v->vel - v->level) * a : -v->level * bk.rel;
            wb = breath_on ? v->br : v->level * (0.8f + 0.5f * v->sp);
            e->breath = fm_clampf(wb, 0.0f, 1.0f);   /* (wc_set_breath and wc_set_gate, inline: from RAM) */
            e->tongue_target = (v->gate || (!breath_on && v->level > 0.01f)) && !e->above ? 1.0f : 0.0f;
            y = wc_tick(e) * WIND_GAIN;
            acc[i] += y;
            if (v->on_n)
                acc[i] += onset_tick(v);
            wc_quiet[k] = fm_fabsf(y) < 1e-5f ? wc_quiet[k] + 1u : 0u;
        }
    }
    if (!v->gate && wc_quiet[k] > (uint32_t)SR)   /* a second of silence: it rests (nothing to render) */
        wc_idle[k] = 1, v->level = 0.0f;
}

/* ---- (0.22) CLAIR: the suite's electric piano (core/clair.c), a voice a YARD voice, its room after them ---- */
static cl_room cl_rm;
#define CL_GAIN 3.2f                     /* (its level beside a YARD voice's, the room's 0.78 in it; LEVEL measures each
                                          * sound: make loud) */
static void clair_block(void)            /* (synth_render, before the cores split) its numbers from the values */
{
    cl_patch *p = &bk.cp;
    uint32_t k;
    p->body = (float)prm[SP_RES] * (1.0f / 127.0f);
    p->bell = (float)prm[SP_TONE] * (1.0f / 127.0f);
    p->ratio = SYNTH_CLAIR_RATIO(prm[SP_WAVE]);
    p->stretch = (float)prm[SP_DETUNE] * (1.0f / 127.0f);
    p->strike = (float)prm[SP_SUB] * (1.0f / 127.0f);
    p->decay = 0.25f + (float)prm[SP_DECAY] * (8.75f / 127.0f);   /* (the kit's ranges: 0.25 .. 9 s) */
    p->ring = 0.06f + (float)prm[SP_PLUCK] * (2.94f / 127.0f);    /* 0.06 .. 3 s */
    p->release = 0.04f + (float)prm[SP_REL] * (1.96f / 127.0f);   /* 0.04 .. 2 s */
    p->sustain = (float)prm[SP_ATTACK] * (1.0f / 127.0f);
    p->shimmer = (float)prm[SP_PW] * (1.0f / 127.0f);
    p->space = (float)prm[SP_NOISE] * (1.0f / 127.0f);
    p->tremolo = (float)prm[SP_FMODE] * (1.0f / 127.0f);
    p->press = (float)prm[SP_MORPH] * (1.0f / 127.0f);
    p->breath = (float)prm[SP_MMOD] * (1.0f / 127.0f);
    p->slide = 0.8f, p->velocity = 0.75f;   /* (the kit's own, on no knob: Pocket Wire's 0.62 velocity too) */
    if (!cl_ready) {                     /* the room in WINDCORE's memory: the horns start afresh after */
        cl_room_set(&cl_rm, wc_mem, wc_mem_n, SR);
        for (k = 0; k < SYNTH_HORNS_MAX; k++)
            wc_idle[k] = 1;
        wc_ready = 0, cl_ready = 1;
    }
}
/* a voice: its key (the gate), velocity, pitch and glide, MPE pressure, slide and bend, breath, as YARD's; ONSET over
 * it. Each voice is either core's alone */
static void clair_voice(voice_t *v, float *acc)
{
    uint32_t n = bk.n, i0, i;
    float p = fm_maxf(fm_maxf(press[v->ch], press[0]), v->poly), b = bend[v->ch] + (v->ch ? bend[0] : 0.0f);
    float vel = (v->vel - 0.4f) * (1.0f / 0.6f), inc[16];
    cl_coef c;
    cl_seg sg;
    if (v->cv.gate <= 0.0f && !v->on_n) {
        v->level = 0.0f;
        return;
    }
    cl_coef_set(&c, &bk.cp, (float)v->note, SR);
    for (i0 = 0; i0 < n; i0 += 16u) {
        uint32_t end = i0 + 16u < n ? i0 + 16u : n;
        v->br1 += (breath_of(v->ch) - v->br1) * 0.15f, v->br += (v->br1 - v->br) * 0.15f;
        v->sp1 += (p - v->sp1) * 0.04f, v->sp += (v->sp1 - v->sp) * 0.04f;
        v->ss1 += (slide[v->ch] - v->ss1) * 0.04f, v->ss += (v->ss1 - v->ss) * 0.04f;
        v->sb1 += (b - v->sb1) * 0.04f, v->sb += (v->sb1 - v->sb) * 0.04f;
        v->br1 = fm_flush(v->br1), v->br = fm_flush(v->br), v->sp1 = fm_flush(v->sp1), v->sp = fm_flush(v->sp);
        v->ss1 = fm_flush(v->ss1), v->ss = fm_flush(v->ss), v->sb1 = fm_flush(v->sb1), v->sb = fm_flush(v->sb);
        if (v->sb != v->mul_of)          /* (a bend at rest costs nothing) */
            v->mul = fm_exp2f(v->sb * (1.0f / 12.0f)), v->mul_of = v->sb;
        for (i = i0; i < end; i++)
            v->base += (v->target - v->base) * bk.glide, inc[i - i0] = fm_minf(v->base * v->mul, 0.47f);
        if (v->cv.gate > 0.0f) {
            cl_seg_set(&sg, &bk.cp, inc[0], v->sp, 2.0f * v->ss - 1.0f, breath_on ? v->br : 0.0f,
                       breath_on ? 1.0f : 0.0f, vel, SR);
            cl_voice_run(&v->cv, &bk.cp, &c, &sg, inc, v->gate, acc + i0, end - i0);
        }
        for (i = i0; i < end && v->on_n; i++)
            acc[i] += onset_tick(v);
    }
    v->level = v->cv.gate;               /* (for the voices' allocation and the cores' split) */
}

/* (TABLE) a voice's read of its table for these 16 samples: the level whose top harmonic stays under Nyquist at this
 * pitch (the highest of them that does: WT_HARM[l] x inc under 0.45), and the two frames either side of MORPH */
typedef struct {
    const int16_t *a, *b;                /* the two frames' cycles at that level */
    float len, fr;                       /* the cycle's samples; between a and b, 0..1 */
    uint32_t mask;
} wt_read;
static void wt_pick(wt_read *w, uint32_t t, float morph, float inc)
{
    uint32_t nf = WT_FRAMES[t], l = 0, f0;
    float pos;
    while (l + 1u < WT_LEVELS && (float)WT_HARM[l] * inc > 0.45f)
        l++;
    pos = fm_clampf(morph, 0.0f, 1.0f) * (float)(nf - 1u);
    f0 = (uint32_t)pos;
    if (f0 >= nf - 1u)
        f0 = nf > 1u ? nf - 2u : 0u, pos = (float)(nf - 1u);
    w->fr = nf > 1u ? pos - (float)f0 : 0.0f;
    w->a = &WT_DATA[WT_OFF[t] + f0 * WT_PER + WT_LOFF[l]];
    w->b = nf > 1u ? w->a + WT_PER : w->a;
    w->len = (float)WT_LEN[l];
    w->mask = WT_LEN[l] - 1u;
}
/* its sample at phase t (0..1): two frames, two samples each, interpolated */
static inline float wt_osc(const wt_read *w, float t)
{
    float x = t * w->len, f, sa, sb;
    uint32_t i = (uint32_t)x, j;
    f = x - (float)i;
    i &= w->mask, j = (i + 1u) & w->mask;
    sa = (float)w->a[i] + ((float)w->a[j] - (float)w->a[i]) * f;
    sb = (float)w->b[i] + ((float)w->b[j] - (float)w->b[i]) * f;
    return (sa + (sb - sa) * w->fr) * (1.0f / 32000.0f);
}

/* a saw's step smoothed (polyBLEP: the division only next to the step) at phase t, increment inc */
static inline float blep_saw(float t, float inc)
{
    float s = 2.0f * t - 1.0f;
    if (t < inc) {
        float x = t / inc;
        s -= x + x - x * x - 1.0f;
    } else if (t > 1.0f - inc) {
        float x = (t - 1.0f) / inc;
        s -= x * x + x + x + 1.0f;
    }
    return s;
}
/* the oscillator at phase t: SAW; PULSE of width pw (two saws a width apart, their difference: no DC, both steps
 * smoothed); TRIANGLE (its corners only bend: harmonics fall 12 dB an octave, little left to alias) */
static inline float yosc(uint32_t wave, float t, float inc, float pw)
{
    if (wave == 1u) {
        float t2 = t + pw;
        if (t2 >= 1.0f)
            t2 -= 1.0f;
        return 0.5f * (blep_saw(t, inc) - blep_saw(t2, inc)) * 1.6f;
    }
    if (wave == 2u)
        return 1.0f - 4.0f * fm_fabsf(t - 0.5f);
    return blep_saw(t, inc);
}

/* voices j0..j1-1 into acc (the core's own: a voice touches its own state only) */
static void render_voices(uint32_t j0, uint32_t j1, float *acc)
{
    uint32_t j, n = bk.n;
    for (j = 0; j < n; j++)
        acc[j] = 0.0f;
    for (j = j0; j < j1; j++) {
        voice_t *v = &vc[j];
        float p, b, k = bk.k, tone = bk.tone,
                    shape = -1.5f + 9.0f * tone * tone * (3.0f - 2.0f * tone) + 0.8f * (v->vel - 0.4f);
        uint32_t i0;
        if (bk.clair) {                  /* (0.22) CLAIR */
            clair_voice(v, acc);
            continue;
        }
        if (bk.table == SYNTH_TABLE_WIND) {   /* WINDCORE: a horn a voice (wind_slot's); the others silent */
            int32_t k = wind_slot(j);
            if (k >= 0)
                WC_FAR(wind_voice)(v, (uint32_t)k, acc);   /* (the FM-1: from RAM) */
            else
                v->level = 0.0f, v->on_n = 0;
            continue;
        }
        if (!v->gate && v->level < 1e-4f && !v->on_n)
            continue;
        p = fm_maxf(fm_maxf(press[v->ch], press[0]), v->poly);
        b = bend[v->ch] + (v->ch ? bend[0] : 0.0f);
        /* every 16 samples: the controls glide toward where MIDI left them (two stages of about 9 ms), and the filter
         * follows: a control arriving 50 times a second in steps moves the sound smoothly */
        for (i0 = 0; i0 < n; i0 += 16u) {
            float mul, fc, g, a1, a2, a3, c1, oct;
            uint32_t i, end = i0 + 16u < n ? i0 + 16u : n;
            float bt = breath_of(v->ch), br, a = breath_on ? bk.batt : bk.att;
            v->br1 += (bt - v->br1) * 0.15f, v->br += (v->br1 - v->br) * 0.15f;   /* (a gentle curve) */
            br = v->br * (0.6f + 0.4f * v->br);
            float tv = breath_on ? v->vel * br : v->vel;
            v->sp1 += (p - v->sp1) * 0.04f, v->sp += (v->sp1 - v->sp) * 0.04f;   /* two stages, ~9 ms each */
            v->ss1 += (slide[v->ch] - v->ss1) * 0.04f, v->ss += (v->ss1 - v->ss) * 0.04f;
            v->sb1 += (b - v->sb1) * 0.04f, v->sb += (v->sb1 - v->sb) * 0.04f;
            /* (the smoothers decay toward 0 when a control returns there, and PLUCK's contour on a long note: below
             * 1e-20 they are 0, or every sample after computes on subnormals, twice as slow; as wind_voice) */
            v->br1 = fm_flush(v->br1), v->br = fm_flush(v->br), v->sp1 = fm_flush(v->sp1), v->sp = fm_flush(v->sp);
            v->ss1 = fm_flush(v->ss1), v->ss = fm_flush(v->ss), v->sb1 = fm_flush(v->sb1), v->sb = fm_flush(v->sb);
            v->cont = fm_flush(v->cont), v->ic1 = fm_flush(v->ic1), v->ic2 = fm_flush(v->ic2), v->lp = fm_flush(v->lp);
            if (v->sb != v->mul_of)      /* (a bend at rest costs nothing) */
                v->mul = fm_exp2f(v->sb * (1.0f / 12.0f)), v->mul_of = v->sb;
            mul = v->mul;
            if (v->gate || v->cont > 1e-4f)   /* PLUCK's contour: down at DECAY, from the note's start */
                v->cont *= bk.dec;
            tv *= bk.sus + (1.0f - bk.sus) * v->cont;
            /* the cutoff follows the note: tone 0 under the fundamental (a sine), 127 eight octaves above; pressure
             * up to three more; slide four octaves either way of 64; PLUCK's contour up to five */
            oct = shape + 3.0f * v->sp + 8.0f * (v->ss - 0.5f) + (breath_on ? 4.0f * br - 1.5f : 0.0f) +
                  bk.pluck * 5.0f * v->cont;
#ifdef SYNTH_EXACT
            fc = fm_clampf(v->base * mul * SR * fm_exp2f(oct), 20.0f, 16000.0f);
            g = fm_tanf(3.14159265f * fc * (1.0f / SR));
            c1 = fm_minf(1.0f, 6.2831853f * fc * (1.0f / SR));
#else
            if (v->base != v->lb_of)     /* (the pitch's log again only while it glides) */
                v->lb = fm_log2f(v->base * SR), v->lb_of = v->base;
            fc = (fm_clampf(v->lb + v->sb * (1.0f / 12.0f) + oct, FT_LO, FT_HI) - FT_LO) * FT_PER;
            {
                uint32_t ix = (uint32_t)fc;
                float fr = fc - (float)ix;
                g = ft_g[ix] + (ft_g[ix + 1u] - ft_g[ix]) * fr;
                c1 = ft_c1[ix] + (ft_c1[ix + 1u] - ft_c1[ix]) * fr;
            }
#endif
            a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            {
            /* PW: pressure narrows the pulse (MPE: each note's own) */
            float pw = fm_maxf(0.03f, bk.pw - 0.35f * v->sp), nzg = bk.noise * (breath_on ? 1.5f * br : 1.0f);
            wt_read w1, w2;
            if (bk.table) {              /* TABLE: MORPH, pressure or breath moving it up (MORPH BY) */
                float m = bk.morph + bk.mmod * fm_maxf(v->sp, breath_on ? v->br : 0.0f);
                float i1 = v->base * mul;
                wt_pick(&w1, bk.table - 1u, m, i1);
                wt_pick(&w2, bk.table - 1u, m, i1 * bk.dmul);
            }
            for (i = i0; i < end; i++) {
                float s, t, inc, v1, v2, v3;
                v->base += (v->target - v->base) * bk.glide;
                inc = v->base * mul;
                v->phase += inc;
                if (v->phase >= 1.0f)
                    v->phase -= 1.0f;
                t = v->phase;
                s = bk.table ? wt_osc(&w1, t) : yosc(bk.wave, t, inc, pw);   /* (SAW: the same samples as before WAVE) */
                if (bk.g2 > 0.0f) {      /* DETUNE: a second oscillator, a little sharp, beating against the first */
                    float i2 = inc * bk.dmul, s2;
                    v->phase2 += i2;
                    if (v->phase2 >= 1.0f)
                        v->phase2 -= 1.0f;
                    s2 = bk.table ? wt_osc(&w2, v->phase2) : yosc(bk.wave, v->phase2, i2, pw);
                    s = (s + bk.g2 * s2) * (1.0f / (1.0f + 0.5f * bk.g2));
                }
                if (nzg > 0.0f) {        /* NOISE: white, into the filter (a wind's breath) */
                    v->nz = v->nz * 1664525u + 1013904223u;
                    s += nzg * ((float)(int32_t)v->nz * (1.0f / 2147483648.0f));
                }
                if (bk.sub > 0.0f) {     /* SUB: a square two octaves down (0.11: -24 rather than -12), its two
                                          * steps smoothed */
                    float is = inc * 0.25f, q, ts;
                    v->phsub += is;
                    if (v->phsub >= 1.0f)
                        v->phsub -= 1.0f;
                    ts = v->phsub;
                    q = ts < 0.5f ? 1.0f : -1.0f;
                    if (ts < is) {
                        float x = ts / is;
                        q += x + x - x * x - 1.0f;
                    } else if (ts > 1.0f - is) {
                        float x = (ts - 1.0f) / is;
                        q += x * x + x + x + 1.0f;
                    } else if (ts > 0.5f - is && ts < 0.5f + is) {
                        float x = (ts - 0.5f) / is;
                        q -= x < 0.0f ? x * x + x + x + 1.0f : x + x - x * x - 1.0f;
                    }
                    s += bk.sub * q;
                }
                v3 = s - v->ic2;         /* state-variable lowpass (12 dB/oct, RES its resonance), then a one-pole:
                                          * 18 dB/oct */
                v1 = a1 * v->ic1 + a2 * v3;
                v2 = v->ic2 + a2 * v->ic1 + a3 * v3;
                v->ic1 = 2.0f * v1 - v->ic1;
                v->ic2 = 2.0f * v2 - v->ic2;
                if (!bk.fmode)           /* LOWPASS: the SVF's low, then the one-pole: 18 dB/oct */
                    v->lp += (v2 - v->lp) * c1;
                else                     /* BANDPASS, HIGHPASS: the SVF's own outputs (12 dB/oct), their level made
                                          * up (they lose the fundamental: a chord 15 to 20 dB down without) */
                    v->lp = bk.fmode == 1u ? 3.0f * v1 : 4.0f * (s - k * v1 - v2);
                v->level += v->gate ? (tv - v->level) * a : -v->level * bk.rel;
                acc[i] += v->lp * v->level;
                if (v->on_n)             /* ONSET: its burst, over the note whatever its envelope */
                    acc[i] += onset_tick(v);
            }
            }
        }
        v->ic1 = fm_flush(v->ic1), v->ic2 = fm_flush(v->ic2), v->lp = fm_flush(v->lp);
    }
}

/* the second core (fm1-base's plat_cpu2_*, given by the app: synth_cores), the upper half of the voices */
static int (*cpu2_run)(void (*)(uint32_t), uint32_t);
static int (*cpu2_wait)(void);
static float acc2[SYNTH_BLOCK];
static uint32_t split_blocks;
/* (0.19) each core's share of the block, timed (synth_clock): what the voices took on each, in ticks */
static uint32_t (*clk_now)(void);
static float clk_per_s, core_pct[2];
static volatile uint32_t core2_ticks;
void synth_clock(uint32_t (*now)(void), uint32_t per_us) { clk_now = now, clk_per_s = (float)per_us * 1e6f; }
uint32_t synth_core_pct(uint32_t k) { return k < 2u ? (uint32_t)(core_pct[k] + 0.5f) : 0u; }
static void half_job(uint32_t arg)
{
    uint32_t t0 = clk_now ? clk_now() : 0u;
    (void)arg;
    render_voices(NVOICE / 2u, NVOICE, acc2);
    core2_ticks = clk_now ? clk_now() - t0 : 0u;
}
void synth_cores(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void)) { cpu2_run = run, cpu2_wait = wait; }
uint32_t synth_split_blocks(void) { return split_blocks; }

static inline float limit(float s)       /* clean to half scale, then bends smoothly toward 0.95; to 24 bits */
{
    if (s > 0.5f || s < -0.5f)
        s = (s > 0.0f ? 1.0f : -1.0f) * (0.5f + 0.45f * fm_tanhf((fm_fabsf(s) - 0.5f) * (1.0f / 0.45f)));
    return s * 8300000.0f;
}
void synth_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, handed = 0, j, busy = 0;
    /* each voice: a seven-note chord at full velocity peaks near -10 dBFS (the FM-1's output stage distorts well
     * before digital full scale: the maintainer, 2026-11-21) */
    float gain = (float)master_q12 * (1.0f / 4096.0f) * 0.15f;   /* (0.16: 0.06 before, x 2.5 as Clipper's, clp.c) */
    if (prm[SP_LEVEL] && prm[SP_LEVEL] != 64u)  /* LEVEL: the sound's own (0 and 64: 0 dB, as before it) */
        gain *= fm_exp2f(SYNTH_LEVEL_DB(prm[SP_LEVEL]) * (1.0f / 6.0206f));
    float rel_s = 0.005f * fm_exp2f((float)prm[SP_REL] * (8.6f / 127.0f));      /* 5 ms .. 2 s */
    float att_s = 0.002f * fm_exp2f((float)prm[SP_ATTACK] * (10.0f / 127.0f));  /* 2 ms .. 2 s */
    float dec_s = 0.03f * fm_exp2f((float)prm[SP_DECAY] * (7.0f / 127.0f));     /* 30 ms .. 3.8 s */
    float res = (float)prm[SP_RES] * (1.0f / 127.0f), pl = (float)prm[SP_PLUCK] * (1.0f / 127.0f);
    float det = (float)prm[SP_DETUNE] * (1.0f / 127.0f);
    float acc[SYNTH_BLOCK];
    if (n > SYNTH_BLOCK)
        n = SYNTH_BLOCK;
    bk.n = n;
    bk.rel = 1.0f - fm_exp2f(-4.0f / (SR * rel_s));
    bk.att = 1.0f - fm_exp2f(-4.0f / (SR * att_s));
    bk.dec = fm_exp2f(-16.0f / (SR * dec_s) * 1.4427f);   /* a tick's fall: e^(-16 / (SR dec_s)) */
    bk.glide = prm[SP_GLIDE] ? 4.0f / (SR * 0.005f * fm_exp2f((float)prm[SP_GLIDE] * (8.6f / 127.0f))) : 1.0f;
    if (bk.glide > 1.0f)
        bk.glide = 1.0f;
    if (mono && bk.glide >= 1.0f)        /* mono: legato always slides, 20 ms when GLIDE is 0 */
        bk.glide = 4.0f / (SR * 0.02f);
    bk.tone = (float)prm[SP_TONE] * (1.0f / 127.0f);
    bk.batt = 1.0f - fm_exp2f(-4.0f / (SR * 0.004f));   /* breath: the level within 4 ms */
    bk.k = 1.1f - 1.0f * res * (2.0f - res);   /* RES: the SVF's damping, 1.1 (as before RES) .. 0.1 (rings) */
    bk.pluck = pl;
    bk.sus = 1.0f - 0.85f * pl;          /* PLUCK: the level falls to this, the cutoff from five octaves up */
    bk.sub = (float)prm[SP_SUB] * (0.8f / 127.0f);
    bk.g2 = det > 0.0f ? 1.0f : 0.0f;
    bk.wave = SYNTH_WAVE(prm[SP_WAVE]);
    bk.fmode = SYNTH_FMODE(prm[SP_FMODE]);
    bk.pw = 0.5f - 0.45f * (float)prm[SP_PW] * (1.0f / 127.0f);   /* 50% .. 5% */
    bk.noise = (float)prm[SP_NOISE] * (0.9f / 127.0f);
    bk.clair = SYNTH_CLAIR(prm);
    bk.table = bk.clair ? 0u : SYNTH_TABLE(prm[SP_TABLE]);
    if (bk.table == SYNTH_TABLE_WIND)    /* WINDCORE: its character, for every horn */
        wind_block();
    if (bk.clair)                        /* (0.22) CLAIR: its numbers, its room */
        clair_block();
    bk.morph = (float)prm[SP_MORPH] * (1.0f / 127.0f);
    bk.mmod = (float)prm[SP_MMOD] * (1.0f / 127.0f);
    bk.dmul = fm_exp2f(det * det * (0.3f / 12.0f) + 0.002f);   /* up to 30 cents sharp */
    for (j = NVOICE / 2u; j < NVOICE; j++) {   /* the upper half sounding: worth the second core */
        int32_t k = bk.table == SYNTH_TABLE_WIND ? wind_slot(j) : -1;
        /* (WINDCORE: a horn works until a second of quiet, long after its level falls under 1e-4; counted by its
         * level, a released horn of the upper half went to the first core, beside the lower half's: after a chord,
         * the first core rendered all four horns, twice its share, and a single note there gave xruns) */
        busy |= vc[j].gate || vc[j].level >= 1e-4f || (k >= 0 && !wc_idle[k]);
    }
    core2_ticks = 0;                     /* (before the job: it writes its own time) */
    if (busy && cpu2_run && cpu2_run(half_job, 0))
        handed = 1;
    {
        uint32_t t0 = clk_now ? clk_now() : 0u, t1;
        int on2;
        render_voices(0, handed ? NVOICE / 2u : NVOICE, acc);
        t1 = clk_now ? clk_now() - t0 : 0u;
        on2 = handed;
        if (handed && cpu2_wait && cpu2_wait() < 0)   /* given up: its voices here */
            render_voices(NVOICE / 2u, NVOICE, acc2), on2 = 0;
        else if (handed)
            split_blocks++;
        if (clk_now && n) {              /* smoothed over about 16 blocks, in % of the block's time */
            float k = 100.0f * SR / (clk_per_s * (float)n);
            core_pct[0] += ((float)t1 * k - core_pct[0]) * 0.0625f;
            core_pct[1] += ((float)(on2 ? core2_ticks : 0u) * k - core_pct[1]) * 0.0625f;
        }
    }
    if (handed) {
        for (i = 0; i < n; i++)
            acc[i] += acc2[i];
    }
    if (bk.clair) {                      /* (0.22) CLAIR: its room, the stereo (the right in acc2, free now) */
        cl_room_run(&cl_rm, &bk.cp, acc, acc, acc2, n);
        gain *= CL_GAIN / (0.55f + 0.45f * bk.k * (1.0f / 1.1f));   /* (RES is its BODY: no make-up) */
    }
    for (i = 0; i < n; i++) {   /* MASTER, then a soft limiter: no hard clip at any volume */
        float s, g;
        gain_now += (gain - gain_now) * 0.004f;
        g = gain_now * (0.55f + 0.45f * bk.k * (1.0f / 1.1f));   /* (RES: its peak, partly made up) */
        s = limit(acc[i] * g);
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = bk.clair ? (int32_t)limit(acc2[i] * g) : (int32_t)s;
    }
}
