/* SPDX-License-Identifier: CC0-1.0 */
/* Swoop on the FM-1, the sound: one lead voice and three pad voices of Menagerie's engines (core/mg.c), each part
 * with its own engine and settings. The lead's pitch is continuous: the app moves it and the voice follows legato,
 * so a glide or a lean on a key is heard between the notes. Its own unit at -O2 (fm1.toml o2).
 * The app never touches the voices: it asks (voices.h) and the render does it, at the start of a block.
 * No Karplus-Strong here (its lines would not fit beside the second part): Swoop's sounds are the other engines'. */
#define MG_KS_LOWEST_HZ 25
#include "voices.h"
#include "../core/mg.c"

#define PADS 3u

static mg_voice lead, pad[PADS];
static float params[2][MG_MAX_PARAMS];   /* each part's settings, its voices' (by pointer) */
static int engine[2] = {-1, -1};
static float gain[2] = {0.5f, 0.5f}, level[2] = {0.8f, 0.5f}, gain_now;
static float lead_pitch;
static uint8_t lead_gate, pad_note[PADS];

/* what the app asked for, taken at a block's start (one writer, the main loop; one reader, the render) */
static volatile uint32_t want_seq[2], have_seq[2];
static volatile int want_engine[2];
static volatile float want_params[2][MG_MAX_PARAMS], want_gain[2], want_level[2];
static volatile uint32_t lead_seq, lead_have, pad_seq, pad_have;
static volatile uint8_t want_gate, want_vel, want_pad[PADS], want_npad, want_pvel;
static volatile float want_pitch;
static volatile uint32_t sounding;

void voices_sound(int part, int e, const float *p, float level_db)
{
    uint32_t i;
    const mg_engine_t *en = &MG_ENGINE[e];
    for (i = 0; i < MG_MAX_PARAMS; i++) want_params[part][i] = i < en->count ? p[i] : 0.0f;
    want_gain[part] = 0.5f * fm_db2lin(level_db);
    want_engine[part] = e;
    want_seq[part]++;
}

void voices_level(int part, float g) { want_level[part] = g; want_seq[part]++; }

void voices_lead(int gate, float pitch, uint32_t vel)
{
    want_pitch = pitch;
    want_gate = (uint8_t)(gate != 0);
    if (vel) want_vel = (uint8_t)vel;
    lead_seq++;
}

void voices_pad(const uint8_t *notes, uint32_t n, uint32_t vel)
{
    uint32_t i;
    for (i = 0; i < PADS; i++) want_pad[i] = i < n ? notes[i] : 0u;
    want_npad = (uint8_t)(n < PADS ? n : PADS);
    want_pvel = (uint8_t)vel;
    pad_seq++;
}

uint32_t voices_sounding(void) { return sounding; }

static void take_sound(int part, float sr)
{
    uint32_t i;
    int e;
    if (want_seq[part] == have_seq[part]) return;
    have_seq[part] = want_seq[part];
    e = want_engine[part];
    level[part] = want_level[part];
    if (e < 0) return;
    for (i = 0; i < MG_MAX_PARAMS; i++) params[part][i] = want_params[part][i];
    gain[part] = want_gain[part];
    if (e != engine[part]) {              /* another engine: the part's voices made anew (silent) */
        engine[part] = e;
        if (part == PART_LEAD) { mg_voice_init(&lead, e, sr, 0); lead_gate = 0; }
        else for (i = 0; i < PADS; i++) { mg_voice_init(&pad[i], e, sr, 0); pad_note[i] = 0; }
    }
    if (part == PART_LEAD) mg_voice_params(&lead, params[0]);
    else for (i = 0; i < PADS; i++) mg_voice_params(&pad[i], params[1]);
}

static void take_lead(void)
{
    float p;
    if (lead_seq == lead_have || engine[0] < 0) return;
    lead_have = lead_seq;
    p = want_pitch;
    if (want_gate && !lead_gate) mg_voice_on(&lead, p, (float)want_vel / 127.0f, 0);
    else if (want_gate) { if (p != lead_pitch) mg_voice_on(&lead, p, lead.vel, 1); }   /* legato: the pitch only */
    else if (lead_gate) mg_voice_off(&lead);
    lead_gate = want_gate;
    lead_pitch = p;
}

static void take_pad(void)
{
    uint32_t i, j, n;
    if (pad_seq == pad_have || engine[1] < 0) return;
    pad_have = pad_seq;
    n = want_npad;
    for (i = 0; i < PADS; i++) {          /* a voice keeps sounding a note the new pad shares (no new strike) */
        int keep = 0;
        for (j = 0; j < n; j++) if (pad_note[i] && want_pad[j] == pad_note[i]) keep = 1;
        if (!keep && pad_note[i]) { mg_voice_off(&pad[i]); pad_note[i] = 0; }
    }
    for (j = 0; j < n; j++) {
        int have = 0;
        for (i = 0; i < PADS; i++) if (pad_note[i] == want_pad[j]) have = 1;
        if (have) continue;
        for (i = 0; i < PADS; i++) if (!pad_note[i]) break;
        if (i == PADS) break;
        mg_voice_on(&pad[i], (float)want_pad[j], (float)want_pvel / 127.0f, 0);
        pad_note[i] = want_pad[j];
    }
}

void voices_panic(void)
{
    uint32_t i;
    mg_voice_off(&lead);
    lead_gate = 0;
    for (i = 0; i < PADS; i++) { mg_voice_off(&pad[i]); pad_note[i] = 0; }
    gain_now = 0.0f;
}

void voices_render(int32_t *lr, uint32_t n, uint32_t master_q12, float sr)
{
    static float a[256], b[256];
    uint32_t i, live = 0;
    float ga, gb, m = (float)master_q12 / 4096.0f;
    take_sound(PART_LEAD, sr);
    take_sound(PART_PAD, sr);
    take_lead();
    take_pad();
    if (n > 256u) n = 256u;
    for (i = 0; i < n; i++) a[i] = b[i] = 0.0f;
    if (engine[0] >= 0 && mg_voice_active(&lead)) { mg_voice_render(&lead, a, n); live++; }
    if (engine[1] >= 0) for (i = 0; i < PADS; i++) if (mg_voice_active(&pad[i])) { mg_voice_render(&pad[i], b, n); live++; }
    sounding = live;
    ga = gain[0] * level[0] * level[0] * 1.6f;   /* the levels' curve: the page's (v * v * 1.6) */
    gb = gain[1] * level[1] * level[1] * 1.6f;
    for (i = 0; i < n; i++) {
        float v, s;
        gain_now += (m - gain_now) * 0.004f;   /* MASTER glides: no step */
        v = (a[i] * ga + b[i] * gb) * gain_now;
        s = v / fm_sqrtf(1.0f + v * v) * 8300000.0f;   /* the page's soft limit, then 24-bit */
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = (int32_t)s;
    }
}
