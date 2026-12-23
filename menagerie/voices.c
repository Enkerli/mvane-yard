/* SPDX-License-Identifier: CC0-1.0 */
/* Menagerie on the FM-1, the sound: four voices of one of Menagerie's engines (core/mg.c), played by the events the
 * app queues (keys, MIDI) and drift, all in the audio interrupt. Its own unit at -O2 (fm1.toml o2).
 * The app never touches the voices: it asks (voices.h) and the render does it, at the start of a block. */
/* Karplus-Strong down to 25 Hz (G0), not the suite's 20: its four lines fit the FM-1's RAM that way. */
#define MG_KS_LOWEST_HZ 25
#include "voices.h"
#include "../core/mg.c"

#define VOICES 4u

static mg_voice voice[VOICES];
static int8_t voice_note[VOICES];        /* the key each voice plays, -1 none */
static uint32_t voice_age[VOICES], age;
static float ks_mem[VOICES][2u * (44100u / MG_KS_LOWEST_HZ + 9u)];   /* Karplus-Strong's lines (mg_voice_floats at 44.1 kHz) */
static float params[MG_MAX_PARAMS];      /* the sound's settings, the voices' (by pointer) */
static int engine = -1;
static float gain = 0.5f, gain_now = 0.0f;
static float press, mod, bend;

/* what the app asked for, taken at a block's start */
static volatile uint32_t want_seq, have_seq;
static volatile int want_engine;
static volatile float want_params[MG_MAX_PARAMS];
static volatile float want_gain;

/* events from the app's main loop (keys): one writer, one reader */
#define QN 64u
static volatile uint32_t q_ev[QN];
static volatile uint32_t q_w, q_r;

/* drift (evolve.js Drift): the settings wander around their home in their 0..1 places */
static volatile uint8_t drift_on;
static float drift_home[MG_MAX_PARAMS], drift_u[MG_MAX_PARAMS];
static uint8_t drift_free[MG_MAX_PARAMS];
static mg_rng drift_rng = {11u};

static volatile uint32_t sounding;       /* voices sounding, for the screen */

void voices_ask(int e, const float *p, float level_db)
{
    uint32_t i;
    const mg_engine_t *en = &MG_ENGINE[e];
    for (i = 0; i < MG_MAX_PARAMS; i++) want_params[i] = i < en->count ? p[i] : 0.0f;
    want_gain = 0.5f * fm_db2lin(level_db);
    want_engine = e;
    want_seq++;
}

void voices_event(uint32_t st, uint32_t d1, uint32_t d2)
{
    uint32_t w = q_w, nw = (w + 1u) % QN;
    if (nw == q_r) return;
    q_ev[w] = st | d1 << 8 | d2 << 16;
    q_w = nw;
}

void voices_drift(int on) { drift_on = (uint8_t)(on != 0); }
uint32_t voices_sounding(void) { return sounding; }

static void drift_start(void)
{
    const mg_engine_t *en = &MG_ENGINE[engine];
    uint32_t i;
    for (i = 0; i < en->count; i++) {
        const mg_param_t *q = &en->params[i];
        drift_home[i] = drift_u[i] = mg_to_unit(q, params[i]);
        drift_free[i] = (uint8_t)(q->curve != MG_INT && !(q->group[0] == 'r' && q->group[1] == 'e'));   /* not "response" */
    }
}

static float gauss(void)
{
    float u = fm_maxf(1e-12f, (float)rng_u32(&drift_rng) * (1.0f / 4294967296.0f)), v = (float)rng_u32(&drift_rng) * (1.0f / 4294967296.0f);
    return fm_sqrtf(-2.0f * fm_logf(u)) * fm_sin_turns(v + 0.25f);
}

static void drift_step(float seconds)    /* width 0.08, rate 0.3: the page's defaults */
{
    const mg_engine_t *en = &MG_ENGINE[engine];
    const float theta = 0.3f, s = 0.08f * fm_sqrtf(2.0f * theta * seconds);
    uint32_t i;
    for (i = 0; i < en->count; i++) {
        if (drift_free[i]) drift_u[i] = fm_clampf(drift_u[i] + theta * (drift_home[i] - drift_u[i]) * seconds + s * gauss(), 0.0f, 1.0f);
        params[i] = mg_from_unit(&en->params[i], drift_u[i]);
    }
    for (i = 0; i < VOICES; i++) mg_voice_params(&voice[i], params);
}

static void take_ask(float sr)
{
    uint32_t i;
    int e;
    if (want_seq == have_seq) return;
    have_seq = want_seq;
    e = want_engine;
    for (i = 0; i < MG_MAX_PARAMS; i++) params[i] = want_params[i];
    gain = want_gain;
    if (e != engine) {                    /* another engine: its voices made anew (silent) */
        engine = e;
        for (i = 0; i < VOICES; i++) { mg_voice_init(&voice[i], e, sr, ks_mem[i]); voice_note[i] = -1; }
    }
    for (i = 0; i < VOICES; i++) mg_voice_params(&voice[i], params);
    if (drift_on) drift_start();
}

static void note_on(uint32_t note, uint32_t vel)
{
    uint32_t i, pick = 0;
    for (i = 0; i < VOICES; i++)          /* a free voice, else the oldest */
        if (!mg_voice_active(&voice[i])) { pick = i; break; } else if (voice_age[i] < voice_age[pick]) pick = i;
    if (i == VOICES) for (i = 1, pick = 0; i < VOICES; i++) if (voice_age[i] < voice_age[pick]) pick = i;
    mg_voice_expr(&voice[pick], press, mod, bend);
    mg_voice_on(&voice[pick], (float)note, (float)vel / 127.0f, 0);
    voice_note[pick] = (int8_t)note;
    voice_age[pick] = ++age;
}

static void note_off(uint32_t note)
{
    uint32_t i;
    for (i = 0; i < VOICES; i++)
        if (voice_note[i] == (int8_t)note && voice[i].on) { mg_voice_off(&voice[i]); voice_note[i] = -1; }
}

void voices_midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    uint32_t k = st & 0xF0u, i;
    int expr = 0;
    if (engine < 0) return;
    if (k == 0x90u && d2) note_on(d1, d2);
    else if (k == 0x80u || k == 0x90u) note_off(d1);
    else if (k == 0xB0u && d1 == 1u) { mod = (float)d2 / 127.0f; expr = 1; }
    else if (k == 0xB0u && (d1 == 2u || d1 == 11u)) { press = (float)d2 / 127.0f; expr = 1; }
    else if (k == 0xD0u) { press = (float)d1 / 127.0f; expr = 1; }
    else if (k == 0xA0u) { press = (float)d2 / 127.0f; expr = 1; }   /* the keys' own pressure, as one */
    else if (k == 0xE0u) { bend = (float)((int32_t)(d2 << 7 | d1) - 8192) / 8192.0f * 2.0f; expr = 1; }
    else if (k == 0xB0u && (d1 == 123u || d1 == 120u)) for (i = 0; i < VOICES; i++) { mg_voice_off(&voice[i]); voice_note[i] = -1; }
    if (expr) for (i = 0; i < VOICES; i++) mg_voice_expr(&voice[i], press, mod, bend);
}

void voices_panic(void)
{
    uint32_t i;
    for (i = 0; i < VOICES; i++) { mg_voice_off(&voice[i]); voice_note[i] = -1; }
    gain_now = 0.0f;
}

void voices_render(int32_t *lr, uint32_t n, uint32_t master_q12, float sr)
{
    static float mono[256];
    uint32_t i, live = 0;
    float target;
    static uint8_t drifting;
    take_ask(sr);
    while (q_r != q_w) {
        uint32_t e = q_ev[q_r];
        q_r = (q_r + 1u) % QN;
        voices_midi(e & 0xFFu, (e >> 8) & 0x7Fu, (e >> 16) & 0x7Fu);
    }
    if (n > 256u) n = 256u;
    for (i = 0; i < n; i++) mono[i] = 0.0f;
    if (engine >= 0) {
        for (i = 0; i < VOICES; i++) if (mg_voice_active(&voice[i])) { mg_voice_render(&voice[i], mono, n); live++; }
        if (drift_on && !drifting) drift_start();
        drifting = drift_on;
        if (drifting) drift_step((float)n / sr);
    }
    sounding = live;
    target = gain * (float)master_q12 / 4096.0f;
    for (i = 0; i < n; i++) {
        float v, s;
        gain_now += (target - gain_now) * 0.004f;   /* MASTER and a new sound's level glide: no step */
        v = mono[i] * gain_now;
        s = v / fm_sqrtf(1.0f + v * v) * 8300000.0f;   /* the page's soft limit, then 24-bit */
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = (int32_t)s;
    }
}

float voices_to_unit(int e, uint32_t which, float v) { return mg_to_unit(&MG_ENGINE[e].params[which], v); }
float voices_from_unit(int e, uint32_t which, float u) { return mg_from_unit(&MG_ENGINE[e].params[which], u); }
