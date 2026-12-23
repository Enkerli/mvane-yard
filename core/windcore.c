/* SPDX-License-Identifier: GPL-3.0-only */
/* WindCore, the C port (core/windcore.h): Vane's WindCore/WindCore.h, Engine, line for line where it can be. The
 * C++'s names are kept (pM, zetaE, aIn ...), so the two read side by side. Left out: the voice in the mouth
 * (setMouthInput, voiceSing, voiceAir) and the third and fourth vowel resonances (a tracked voice's): Vane's
 * VoiceTracker is not on the FM-1. */
#include "windcore.h"
#include "windcore_os1.h"
/* (0.20, not Vane's) a slur's timing: the shortest crossfade an upward slur may take; and the output gain's rise, in
 * Fingers' times (see key_to) */
#define WC_KEY_MIN 0.0025f
#define WC_OG_RISE 2.0f
#include "fastmath.h"

/* WC_HOT: the per-sample path (wc_tick, tick_internal, read_tap), and WC_FAR, its calls out to the control rate's
 * (control, respond_control): the FM-1 build runs the first from RAM, out of the way of the flash cache's misses, and
 * calls the second through a pointer (app/synth.c sets both: plat.h's PLAT_RAM_CODE and PLAT_FAR). Elsewhere, plain */
#ifndef WC_HOT
#define WC_HOT
#define WC_FAR(fn) (&(fn))
#endif

#define PI_F 3.14159265358979f
#define KC 343.0f                        /* the speed of sound, m/s */

static float wc_atanf(float x)           /* |error| < 1e-5 rad */
{
    float a = fm_fabsf(x), r, z, s;
    int inv = a > 1.0f;
    if (inv)
        a = 1.0f / a;
    z = a * a;
    s = ((((0.0208351f * z - 0.0851330f) * z + 0.1801410f) * z - 0.3302995f) * z + 0.9998660f);
    r = a * s;
    if (inv)
        r = 0.5f * PI_F - r;
    return x < 0.0f ? -r : r;
}
static float wc_atan2f(float y, float x)
{
    if (x > 0.0f)
        return wc_atanf(y / x);
    if (x < 0.0f)
        return y >= 0.0f ? wc_atanf(y / x) + PI_F : wc_atanf(y / x) - PI_F;
    return y > 0.0f ? 0.5f * PI_F : y < 0.0f ? -0.5f * PI_F : 0.0f;
}
static float note_hz(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t lroundf_(float x) { return (int32_t)(x < 0.0f ? x - 0.5f : x + 0.5f); }
static void pf_set(wc_params *p, uint32_t i, float v) { ((float *)p)[i] = v; }

/* the per-note tuning and level: the base tables and the trims' weights (Vane's Character::rebuild, on the fly) */
static float tune_cents(const wc_engine *e, int32_t n)
{
    float c = WC_CENTS[wc_ix(n)] + (e->os == 1u ? (float)WC_OS1_CENTS[n] * 0.01f : 0.0f);   /* (one times the rate: its own) */
    uint32_t k;
    for (k = 0; k < 16u; k++)
        if (e->trim_w[k] != 0.0f)
            c += e->trim_w[k] * (float)WC_TRIMS[k].cents[wc_ix(n)] * 0.01f;
    return c;
}
static float gain_db(const wc_engine *e, int32_t n)
{
    float g = WC_GAIN[wc_ix(n)] + (e->os == 1u ? (float)WC_OS1_GAIN[n] * 0.01f : 0.0f);
    uint32_t k;
    for (k = 0; k < 16u; k++)
        if (e->trim_w[k] != 0.0f)
            g += e->trim_w[k] * (float)WC_TRIMS[k].gain[wc_ix(n)] * 0.01f;
    return g;
}

/* ---- the character (Vane's WindCharacter.h) ---- */
static float to_physical(uint32_t i, float v)
{
    const wc_control *c = &WC_CONTROLS[i];
    if (c->scale == 1u)
        return c->lo * fm_powf(c->hi / c->lo, v);
    if (c->scale == 2u)
        return c->lo + (c->hi - c->lo) * v * v;
    return c->lo + (c->hi - c->lo) * v;
}
float wc_control_default(uint32_t i)
{
    const wc_control *c = &WC_CONTROLS[i % WC_NCONTROLS];
    if (c->scale == 1u)
        return fm_logf(c->def / c->lo) / fm_logf(c->hi / c->lo);
    if (c->scale == 2u)
        return fm_sqrtf(fm_maxf(0.0f, (c->def - c->lo) / (c->hi - c->lo)));
    return (c->def - c->lo) / (c->hi - c->lo);
}
void wc_character(wc_engine *e, const float pos[WC_NCONTROLS])
{
    uint32_t i;
    e->dirty = 1;                        /* (control: what depends only on the settings, made again) */
    for (i = 0; i < 16u; i++)
        e->trim_w[i] = 0.0f;
    for (i = 0; i < WC_NCONTROLS; i++) {
        const wc_control *c = &WC_CONTROLS[i];
        float x = fm_clampf(pos[i], 0.0f, 1.0f), d;
        pf_set(&e->p, c->field, to_physical(i, x));
        if (c->trim < 0)
            continue;
        d = wc_control_default(i);
        if (fm_fabsf(x - d) < 1e-6f)
            continue;
        if (x > d)
            e->trim_w[2 * c->trim + 1] += (x - d) / (1.0f - d);
        else
            e->trim_w[2 * c->trim] += (d - x) / d;
    }
}

/* ---- the engine ---- */
static void design_decimator(wc_engine *e)
{
    float sum = 0.0f;
    uint32_t i;
    for (i = 0; i < WC_DEC_N; i++) {
        float n = (float)i - (float)(WC_DEC_N - 1u) * 0.5f, fc = 0.225f;
        float s = fm_fabsf(n) < 1e-9f ? 2.0f * fc : fm_sinf(2.0f * PI_F * fc * n) / (PI_F * n);
        float win = 0.42f - 0.5f * fm_cosf(2.0f * PI_F * (float)i / (float)(WC_DEC_N - 1u)) +
                    0.08f * fm_cosf(4.0f * PI_F * (float)i / (float)(WC_DEC_N - 1u));
        e->decH[i] = s * win, sum += e->decH[i];
    }
    for (i = 0; i < WC_DEC_N; i++)
        e->decH[i] /= sum;
}

void wc_prepare(wc_engine *e, float host_rate, uint32_t os, float *buf, uint32_t n)
{
    e->p = WC_DEFAULTS;
    {
        uint32_t i;
        for (i = 0; i < 16u; i++)
            e->trim_w[i] = 0.0f;
    }
    if (!e->seed)
        e->seed = 74565u;
    e->fs_host = host_rate;
    e->os = os == 2u ? 2u : 1u;
    e->ctl = e->os == 2u ? WC_CTL : WC_CTL1;   /* (its control period: as the C++ at 2x; at 1x, half as often) */
    e->fs = host_rate * (float)e->os;
    e->T = 1.0f / e->fs;
    e->buf = buf;
    e->mask = n - 1u;
    /* (the C++ fixes these for its 96 kHz: here at the rate inside) */
    e->nzLoA = 1.0f - fm_expf(-2.0f * PI_F * 700.0f / e->fs);
    e->nzRA = 1.0f - fm_expf(-2.0f * PI_F * 1800.0f / e->fs);
    e->nzRloA = 1.0f - fm_expf(-2.0f * PI_F * 150.0f / e->fs);
    design_decimator(e);
    wc_reset(e);
}

void wc_reset(wc_engine *e)
{
    uint32_t i;
    for (i = 0; i <= e->mask; i++)
        e->buf[i] = 0.0f;
    e->w = 0, e->uM = 0, e->pPrev = 0, e->pC = 0, e->rx = 0, e->rv = 0, e->gamma = 0;
    e->pM = e->pMTarget = e->p.embMin, e->tongue = e->tongue_target = 0;
    e->ipM = 1.0f / fm_maxf(1e-9f, e->pM);   /* (embMin: pM never below it) */
    e->lp1 = 0, e->bz1 = e->bz2 = 0, e->nz = 0;
    for (i = 0; i < 2u; i++) {
        wc_mode z = {0, 0, 0, 0, 0, 0};
        e->mouth[i] = z;
    }
    for (i = 0; i < WC_TAPS; i++) {
        wc_tap t = {-1.0f, 0.0f, 0.0f, -1.0f, 0.0f, 0.0f};
        e->taps[i] = t;
    }
    for (i = 0; i < 2u * WC_DEC_N; i++)
        e->dec[i] = 0.0f;
    e->dec_pos = 0;
    e->sh1 = 0, e->tick = 0, e->held = 0, e->cur_note = -1, e->cur_tap = -1, e->x1 = -1.0f, e->rng = e->seed;
    e->bend_semis = 0, e->zetaS = -1.0f, e->first = 1, e->breath = 0, e->zetaE = 0, e->noteS = -1.0f, e->above = 0;
    e->q = e->p, e->burstT = 0, e->burstAmp = 0, e->burstTau = 0.008f, e->burstInv = 1.0f / 0.008f; e->keyMul = 1.0f;
    e->tongue_was_low = 1;
    e->nzLo = e->nzR = e->nzRlo = 0, e->bl1 = e->bl2 = 0, e->respS = 0, e->respA = 1, e->respMix = 1, e->scoopNow = 0;
    e->resp_tick = 0;
    for (i = 0; i < 5u; i++) {
        wc_peak z = {1, 0, 0, 0, 0, 0, 0};
        e->peaks[i] = z;
    }
    e->bodyScale = e->bodyDone = e->bodyAmt = -1.0f;
    for (i = 0; i < 2u; i++) {
        wc_peak z = {1, 0, 0, 0, 0, 0, 0};
        e->vow[i] = z;
    }
    e->vowS = -1.0f, e->vowDepthS = 0, e->vowDone = e->vowDepthDone = -9.0f;
    for (i = 0; i < 4u; i++)
        e->ln[i] = 0;
    e->lifeBreath = e->lifeEmb = 1, e->lifeCents = 0, e->vibPhase = 0, e->noteAge = 0, e->slurPhase = 1;
    e->life_rng = e->seed * 2654435761u + 0x9E3779B1u;
    e->lpA = 1, e->b0 = 1, e->b1 = e->b2 = e->a1 = e->a2 = 0, e->nzA = 1;
    e->outG = 1, e->shA = 0, e->shG = 1;
    e->dirty = 1, e->c_note = -999, e->c_breath = -1.0f, e->c_bloom = -1.0f;
    for (i = 0; i < WC_TAPS; i++)
        e->c_tuneN[i] = -999;
}

/* the reflection filter's phase lag at wn (rad/sample) */
static float filter_lag(const wc_engine *e, float wn)
{
    float c1 = fm_cosf(wn), s1 = -fm_sinf(wn), c2 = fm_cosf(2.0f * wn), s2 = -fm_sinf(2.0f * wn);
    float nr = e->b0 + e->b1 * c1 + e->b2 * c2, ni = e->b1 * s1 + e->b2 * s2;
    float dr = 1.0f + e->a1 * c1 + e->a2 * c2, di = e->a1 * s1 + e->a2 * s2;
    float lr = 1.0f - (1.0f - e->lpA) * c1, li = -(1.0f - e->lpA) * s1;   /* lpA / (1 - (1 - lpA) z^-1)'s denominator */
    return -(wc_atan2f(ni, nr) - wc_atan2f(di, dr) - wc_atan2f(li, lr));
}

/* the round trip's delay (samples) that puts the bore's first resonance at f */
static float delay_for(const wc_engine *e, float f)
{
    float wn = 2.0f * PI_F * f * e->T;
    float wc = wn * e->bCh, X = 0.5f * e->aIn / fm_tanf(0.5f * wn) - wc / (1.0f + wc * e->rCh * wc * e->rCh);
    float theta = X > 1e-9f ? PI_F - wc_atanf(1.0f / X) : 0.5f * PI_F;
    float rr = wn / fm_maxf(1e-6f, e->wr), reed_lag = wc_atan2f(e->qr * rr, 1.0f - rr * rr);   /* the reed answers late */
    return fm_maxf(2.0f, (2.0f * theta - filter_lag(e, wn) - e->p.reedComp * reed_lag) / wn);
}

static float curve_at(const float *c, int32_t n0, float fr)   /* (0.22: the table's span, windcore_data.h) */
{
    float a = c[wc_ix(n0)];
    return a + fr * (c[wc_ix(n0 + 1)] - a);
}

static void biquad_peak(wc_peak *k, float f, float db, float Q, float fs_host)
{
    float A = fm_exp2f(db * (1.0f / 40.0f) * 3.32192809f), w0 = 6.2831853f * fm_minf(0.45f * fs_host, f) / fs_host;
    float al = fm_sinf(w0) / (2.0f * Q), cs = fm_cosf(w0), a0 = 1.0f + al / A;
    k->b0 = (1.0f + al * A) / a0, k->b1 = -2.0f * cs / a0, k->b2 = (1.0f - al * A) / a0;
    k->a1 = -2.0f * cs / a0, k->a2 = (1.0f - al / A) / a0;
}

static float zeta_of(const wc_engine *e, float pM)
{
    return e->zetaS * fm_sqrtf(pM) * (e->q.embFloor + (1.0f - e->q.embFloor) * fm_powf(fm_maxf(pM, 1e-9f), e->q.embTrack)) *
           (1.0f + e->p.loudOpen * pM * pM);
}
/* control()'s numbers that depend only on the settings and the rate: made when they change (e->dirty) */
static void control_settings(wc_engine *e)
{
    static const float HZ[4] = {4.5f, 0.8f, 3.5f, 2.0f};
    const wc_params *p = &e->p;
    float dt = (float)e->ctl * e->T;
    uint32_t i, m;
    e->c_sm = 1.0f - fm_expf(-dt / fm_maxf(1e-4f, p->glide));
    e->c_key = 1.0f - fm_expf(-dt / fm_maxf(1e-4f, p->keyTime * 0.4f));
    for (i = 0; i < 4u; i++) {
        float a = 1.0f - fm_expf(-6.2831853f * HZ[i] * dt);
        e->c_lifeA[i] = a, e->c_lifeK[i] = fm_sqrtf(3.0f * (2.0f - a) / a);
    }
    e->c_slur = dt / fm_maxf(0.005f, p->slurTime);
    e->c_gl = 1.0f - fm_expf(-dt / 0.02f);
    e->qr = p->reedDamp;
    e->c_nzA = 1.0f - fm_expf(-2.0f * PI_F * p->airTone * e->T);
    for (i = 0; i < 2u; i++) {   /* the mouth's resonances (band-passes with a known instantaneous part) */
        wc_mode *md = &e->mouth[i];
        float f = fm_minf(0.4f * e->fs, p->mouthFreq * (i == 0 ? 1.0f : p->mouth2Ratio));
        float g = fm_tanf(PI_F * f * e->T), k = 1.0f / fm_maxf(0.5f, p->mouthQ);
        md->g = g, md->k = k, md->den = 1.0f / (1.0f + k * g + g * g);
        e->c_mouthA[i] = p->mouthDepth * (i == 0 ? 1.0f : p->mouth2Level);
    }
    e->c_scoop = fm_expf(-(float)e->ctl * e->T / 0.045f);
    e->gAtk = 1.0f - fm_expf(-e->T / fm_maxf(1e-4f, p->breathAttack + p->weight));
    e->gRel = 1.0f - fm_expf(-e->T / fm_maxf(1e-4f, p->breathRelease + 0.5f * p->weight));
    e->tUp = e->T / fm_maxf(1e-4f, p->tongueTime), e->tDown = e->T / fm_maxf(1e-4f, p->tongueStop);
    e->keyRate = e->T / fm_maxf(1e-4f, p->keyTime);
    e->keyNow = e->keyRate * e->keyMul;
    e->c_keyNow = 1.0f - fm_expf(-dt * e->keyMul / fm_maxf(1e-4f, p->keyTime * 0.4f));
    e->c_ogUp = 1.0f - fm_expf(-dt * e->keyMul / fm_maxf(1e-4f, p->keyTime * WC_OG_RISE));
    for (i = 0; i < 2u; i++) {           /* (1 - g)^ctl, g the attack's or the release's */
        float kn = 1.0f - (i == 0 ? e->gAtk : e->gRel);
        for (m = 1u; m < e->ctl; m <<= 1)
            kn *= kn;
        e->c_kn[i] = kn;
    }
    e->shA = 1.0f - fm_expf(-2.0f * PI_F * 2000.0f / e->fs_host);
}

static void control(wc_engine *e)
{
    const wc_params *p = &e->p;
    float dt = (float)e->ctl * e->T;
    float sm, key;
    uint32_t i;
    int dirty = e->dirty, horn;
    if (dirty)
        control_settings(e);
    sm = e->c_sm, key = e->c_keyNow;

    {   /* life: slow random movement of breath, embouchure and pitch, vibrato, the dip at a slur */
        float hump, grow;
        for (i = 0; i < 4u; i++) {
            float white;
            e->life_rng = e->life_rng * 1664525u + 1013904223u;
            white = (float)(int32_t)e->life_rng * (1.0f / 2147483648.0f);
            e->ln[i] += e->c_lifeA[i] * (white * e->c_lifeK[i] - e->ln[i]);
        }
        e->noteAge += dt;
        e->slurPhase = fm_minf(1.0f, e->slurPhase + e->c_slur);
        hump = fm_sinf(PI_F * e->slurPhase);
        e->lifeBreath = fm_exp2f(p->wobble * 2.0f * fm_tanhf(0.5f * (0.5f * e->ln[0] + 0.85f * e->ln[1])) *
                                 (3.32192809f / 20.0f)) *
                        (1.0f - fm_clampf(p->slurDip, 0.0f, 0.95f) * hump * hump);
        e->lifeEmb = 1.0f + p->shimmer * 2.0f * fm_tanhf(0.5f * e->ln[2]);
        grow = fm_clampf((e->noteAge - p->vibDelay) / 0.3f, 0.0f, 1.0f);
        e->vibPhase += 6.2831853f * p->vibRate * dt;
        if (e->vibPhase > 6.2831853f)
            e->vibPhase -= 6.2831853f;
        e->lifeCents = p->drift * 2.0f * fm_tanhf(0.5f * e->ln[3]) +
                       p->vibDepth * grow * grow * (3.0f - 2.0f * grow) * fm_sinf(e->vibPhase);
    }
    {   /* the horn's proportions at this note (gliding with the keys in a slur) */
        float nt = fm_minf((float)clampi(e->cur_note < 0 ? 60 : e->cur_note, 0, 127), p->hornTop), fr;
        int32_t n0;
        e->noteS = e->noteS < 0.0f ? nt : e->noteS + key * (nt - e->noteS);
        horn = dirty || e->noteS != e->c_noteS;   /* (the glide settled, the settings as they were: as last time) */
        e->c_noteS = e->noteS;
        n0 = clampi((int32_t)e->noteS, 0, 126), fr = e->noteS - (float)n0;
        if (horn) {
        e->q = *p;
        e->q.cutoffK = p->cutoffK * curve_at(WC_CURVES[WC_CUTOFF], n0, fr);
        e->q.lossRatio = p->lossRatio * curve_at(WC_CURVES[WC_LOSS_RATIO], n0, fr);
        e->q.coneBeta = fm_clampf(p->coneBeta * curve_at(WC_CURVES[WC_CONE_BETA], n0, fr), 0.115f, 0.42f);
        e->q.chamber = fm_clampf(p->chamber * curve_at(WC_CURVES[WC_CHAMBER], n0, fr), 0.9f, 2.2f);
        e->q.baffle = fm_clampf(p->baffle * curve_at(WC_CURVES[WC_BAFFLE], n0, fr), 1.0f, 12.0f);
        e->q.aperture = fm_clampf(p->aperture * curve_at(WC_CURVES[WC_APERTURE], n0, fr), 0.5f, 2.6f);
        e->q.lay = fm_clampf(p->lay * curve_at(WC_CURVES[WC_LAY], n0, fr), 0.004f, 0.35f);
        e->q.embTrack = fm_clampf(p->embTrack * curve_at(WC_CURVES[WC_EMB_TRACK], n0, fr), 0.0f, 1.0f);
        e->q.boreLoss = fm_minf(0.998f, p->boreLoss * curve_at(WC_CURVES[WC_BORE_LOSS], n0, fr));
        e->q.bell = p->bell + curve_at(WC_BELL_ADD, n0, fr);
        e->q.embFloor = fm_clampf(p->embFloor + curve_at(WC_FLOOR_ADD, n0, fr), 0.0f, 0.95f);
        e->c_air = p->air * fm_exp2f(p->airTilt * (e->noteS - 60.0f) * (3.32192809f / 20.0f));
        e->shG = fm_exp2f(e->q.bell * (3.32192809f / 20.0f));
        }
    }
    {   /* the mouth as heard: two vowel resonances, gliding over about 20 ms */
        float gl = e->c_gl;
        e->vowS = e->vowS < 0.0f ? p->vowel : e->vowS + gl * (fm_clampf(p->vowel, 0.0f, 1.0f) - e->vowS);
        e->vowDepthS += gl * (fm_maxf(0.0f, p->vowelDepth) - e->vowDepthS);
        if (fm_fabsf(e->vowS - e->vowDone) > 0.002f || fm_fabsf(e->vowDepthS - e->vowDepthDone) > 0.02f) {
            /* oo (320, 900 Hz), ah (700, 1200), ee (300, 2300): straight lines between them in log frequency */
            static const float F1[3] = {320.0f, 700.0f, 300.0f}, F2[3] = {900.0f, 1200.0f, 2300.0f};
            float u = e->vowS * 2.0f, t, f[2], g[2];
            int32_t k = u < 1.0f ? 0 : 1;
            t = u - (float)k;
            f[0] = F1[k] * fm_powf(F1[k + 1] / F1[k], t), f[1] = F2[k] * fm_powf(F2[k + 1] / F2[k], t);
            g[0] = 0.75f * e->vowDepthS, g[1] = e->vowDepthS;
            for (k = 0; k < 2; k++)
                biquad_peak(&e->vow[k], f[k], g[k], fm_maxf(0.5f, p->vowelQ), e->fs_host);
            e->vowDone = e->vowS, e->vowDepthDone = e->vowDepthS;
        }
    }
    {   /* the body: its frequencies follow the horn's size for this part of the range */
        static const float NOTE[8] = {0, 45, 52, 64, 72, 78, 86, 127};
        static const float SCALE[8] = {0.73f, 0.73f, 1.0f, 1.0f, 1.12f, 1.3f, 1.75f, 1.75f};
        int32_t k = 0;
        float t, target;
        while (k < 6 && e->noteS > NOTE[k + 1])
            k++;
        t = fm_clampf((e->noteS - NOTE[k]) / (NOTE[k + 1] - NOTE[k]), 0.0f, 1.0f);
        target = (SCALE[k] + t * (SCALE[k + 1] - SCALE[k])) * p->bodySize;
        e->bodyScale = e->bodyScale < 0.0f ? target : e->bodyScale + 0.003f * (target - e->bodyScale);
        if (fm_fabsf(e->bodyScale - e->bodyDone) > 0.002f * e->bodyScale || fm_fabsf(p->body - e->bodyAmt) > 1e-4f) {
            static const float HZ[5] = {450.0f, 800.0f, 1650.0f, 2800.0f, 5600.0f};
            static const float DB[5] = {3.0f, -4.0f, 5.0f, 3.5f, -5.0f};
            static const float Q[5] = {1.4f, 2.0f, 1.6f, 1.5f, 0.9f};
            for (k = 0; k < 5; k++)
                biquad_peak(&e->peaks[k], HZ[k] * e->bodyScale, p->body * DB[k], Q[k], e->fs_host);
            e->bodyDone = e->bodyScale, e->bodyAmt = p->body;
        }
    }
    {   /* the horn follows the note: the missing cone a share of the full cone, up to coneMax */
        float fNow, x1T;
        if (dirty || e->cur_note != e->c_note) {
            e->c_note = e->cur_note;
            e->c_fNow = note_hz(fm_minf((float)(e->cur_note < 0 ? 60 : e->cur_note), p->hornTop));
            e->c_og = p->outGain * fm_exp2f(gain_db(e, clampi(e->cur_note, 0, 127)) * (3.32192809f / 20.0f));
        }
        fNow = e->c_fNow;
        x1T = fm_minf(p->coneMax, e->q.coneBeta * KC / (2.0f * fNow));
        e->x1 = e->x1 < 0.0f ? x1T : e->x1 + key * (x1T - e->x1);
        horn = horn || e->x1 != e->c_x1;
        e->c_x1 = e->x1;
    }
    if (horn) {
        e->aIn = KC / (e->x1 * e->fs);
        e->bCh = e->fs * e->q.chamber * e->x1 / (3.0f * KC);
        e->rCh = 3.0f / fm_maxf(0.05f, e->q.chamber * e->q.baffle);   /* the chamber: a volume behind a resistance */
        e->gCh = 1.0f / (1.0f / fm_maxf(1e-6f, e->bCh) + e->rCh);
        e->Wc = 1.0f / (1.0f + 0.5f * e->aIn + e->gCh);   /* (constant until the next control period) */
        e->gb = e->gCh / fm_maxf(1e-6f, e->bCh);
    }
    {   /* the tone holes' cutoff: a 2nd-order lowpass, gain boreLoss */
        float fc = fm_clampf(e->q.cutoffK / e->x1, p->cutoffMin, 0.35f * e->fs);
        float K = fm_tanf(PI_F * fc * e->T), qf = 0.7071f, n = 1.0f / (1.0f + K / qf + K * K), fl;
        e->b0 = K * K * n * e->q.boreLoss, e->b1 = 2.0f * e->b0, e->b2 = e->b0;
        e->a1 = 2.0f * (K * K - 1.0f) * n, e->a2 = (1.0f - K / qf + K * K) * n;
        fl = fm_minf(fm_minf(p->lossHz, 0.45f * e->fs), e->q.lossRatio * e->q.coneBeta * KC / (2.0f * e->x1) / 0.3f);
        e->lpA = 1.0f - fm_expf(-2.0f * PI_F * fl * e->T);
        e->wr = 2.0f * PI_F * fm_minf(0.2f * e->fs, fm_maxf(p->reedFreq, p->reedLift * e->q.coneBeta * KC / (2.0f * e->x1))) * e->T;
    }
    if (e->zetaS < 0.0f)
        e->zetaS = e->q.aperture, e->layS = e->q.lay, e->airS = p->air;
    e->zetaS += sm * (e->q.aperture * e->lifeEmb - e->zetaS);
    e->layS += sm * (e->q.lay - e->layS);
    e->airS += sm * (e->c_air - e->airS);
    e->nzA = e->c_nzA;
    for (i = 0; i < 2u; i++)
        e->mouth[i].A += sm * (e->c_mouthA[i] - e->mouth[i].A);
    {   /* breath to mouth pressure: the embouchure opens as the player blows harder */
        float bb, share;
        if (dirty || e->breath != e->c_breath) {
            e->c_breath = e->breath;
            e->c_bb = fm_powf(fm_maxf(e->breath, 1e-9f), p->breathCurve);
            e->c_share = p->breathFloor * fm_minf(1.0f, e->breath / fm_maxf(1e-4f, p->breathKnee)) +
                         (p->breathTop - p->breathFloor) * e->c_bb;
        }
        bb = e->c_bb, share = e->c_share;
        e->pMTarget = (p->embMin + (1.0f - p->embMin) * bb) * e->lifeBreath;
        e->gTarget = share * e->pMTarget;
    }
    e->scoopNow = fm_flush(e->scoopNow * e->c_scoop);
    {   /* zetaE (the embouchure's opening): its pow at this period's start and where pM will be at its end, ramped
         * between (pM moves smoothly: it eases toward pMTarget at gAtk or gRel a sample) */
        float kn = e->c_kn[e->pMTarget > e->pM ? 0 : 1], pm1, z0, z1;   /* (1 - g)^ctl */
        pm1 = e->pMTarget + (e->pM - e->pMTarget) * kn;
        z0 = zeta_of(e, e->pM), z1 = zeta_of(e, pm1);
        e->zetaE = z0, e->zeta_inc = (z1 - z0) / (float)e->ctl;
    }

    {   /* the taps' delays (pitch, bend, the tuning table) */
        float embS = fm_sqrtf(e->pM);
        int32_t ni;
        float og;
        for (i = 0; i < WC_TAPS; i++) {
            wc_tap *t = &e->taps[i];
            float f, D;
            if (t->note < 0.0f)
                continue;
            if (t->g <= 0.0f && t->target <= 0.0f) {   /* silent, and staying so: never read until key_to sets it */
                t->d_inc = 0.0f;
                continue;
            }
            ni = clampi(lroundf_(t->note), 0, 127);
            if (dirty || ni != e->c_tuneN[i])
                e->c_tuneN[i] = ni, e->c_tune[i] = tune_cents(e, ni);
            f = note_hz(t->note + t->bend + 0.01f * (e->lifeCents + e->scoopNow) +
                        (e->c_tune[i] + (WC_LOUD[wc_ix(ni)] + WC_BEND[wc_ix(ni)] * embS) * embS) * 0.01f);
            D = fm_minf((float)e->mask - 8.0f, delay_for(e, f));
            if (t->d < 0.0f)
                t->d = D, t->d_inc = 0.0f;
            else
                t->d_inc = (D - t->d) / (float)e->ctl;
        }
        og = e->c_og;
        e->outG = e->first ? og : e->outG + (og > e->outG ? fm_minf(key, e->c_ogUp) : key) * (og - e->outG);
        e->first = 0;
    }
    e->dirty = 0;
}

static void key_to(wc_engine *e, float note, float bend)
{
    float gmax = 0.0f;
    uint32_t i, best = 0;
    /* (0.22) intervals here are the pitches sounding (note + bend): a legato glide keys a new note bent back to the
     * old pitch, no jump at all */
    /* (0.20, not Vane's) a wide slur up crossfades faster: two bore lengths far apart, summed, are two tubes at once
     * (a dip, a "fwoop", after the jump); Fingers' time divided by half the interval in semitones, WC_KEY_MIN at the
     * least. Down, Fingers' time as Vane's: there a fast crossfade reads the longer bore before it rings and clicks.
     * The output gain, each note's own, rises over twice the crossfade's time (it falls as fast as before): rising
     * at once, it lifted the old note still ringing (a spike of 2x, an octave down at low breath) */
    if (e->cur_tap >= 0 && note + bend > e->taps[e->cur_tap].note + e->taps[e->cur_tap].bend + 2.0f) {
        float iv = note + bend - (e->taps[e->cur_tap].note + e->taps[e->cur_tap].bend), kt = fm_maxf(1e-4f, e->p.keyTime);
        e->keyMul = fm_minf(iv * 0.5f, fm_maxf(1.0f, kt / WC_KEY_MIN));
    } else
        e->keyMul = 1.0f;
    e->keyNow = e->keyRate * e->keyMul;
    e->c_keyNow = 1.0f - fm_expf(-(float)e->ctl * e->T * e->keyMul / fm_maxf(1e-4f, e->p.keyTime * 0.4f));
    e->c_ogUp = 1.0f - fm_expf(-(float)e->ctl * e->T * e->keyMul / fm_maxf(1e-4f, e->p.keyTime * WC_OG_RISE));
    e->cur_note = lroundf_(note);
    for (i = 0; i < WC_TAPS; i++)
        gmax = fm_maxf(gmax, e->taps[i].g);
    if (gmax <= 0.0f) {                  /* the first note: nothing sounds, the horn can simply be set */
        e->taps[0].g = 1.0f;
        e->x1 = -1.0f;
    } else {                             /* every other change is a key moving, tongued or not */
        for (i = 1; i < WC_TAPS; i++)
            if (e->taps[i].g < e->taps[best].g)
                best = i;
        for (i = 0; i < WC_TAPS; i++)
            e->taps[i].target = 0.0f;
        if (e->tongue > 0.5f)
            e->slurPhase = 0.0f;         /* a slur: the breath gives for a moment */
        if (e->tongue > 0.5f && e->p.keyNoise > 0.0f)
            e->burstT = 0.0f, e->burstAmp = e->p.keyNoise, e->burstTau = fm_maxf(0.001f, 0.6f * e->p.chiffTime),
            e->burstInv = 1.0f / e->burstTau;   /* (0.20: burstInv was left as it was, 1 / the last chiff's time or
                                                 * 1 s with CHIFF off: the key noise swelled over a second and
                                                 * hissed on for ten, after every slurred note) */
    }
    e->taps[best].note = note, e->taps[best].bend = bend, e->taps[best].target = 1.0f, e->taps[best].d = -1.0f, e->taps[best].d_inc = 0.0f;
    e->cur_tap = (int32_t)best, e->noteAge = 0.0f;
}

/* the note and the bend (semitones). The bend moves the sounding tap only: a tap fading out keeps the bend it had.
 * (0.22: the bend was the horn's, every tap's: the legato glide keys a new note bent back to the old one, -23
 * semitones say, and the old tap, still ringing as it faded, leapt as far within a control period: a click on every
 * glided note, ARP at GATE 100%, mono legato) */
void wc_set_pitch(wc_engine *e, float note, float bend)
{
    e->bend_semis = bend;
    note = fm_clampf(note, 0.0f, 127.0f);
    e->above = note > e->p.topNote + 0.5f;
    if (e->above) {                      /* out of range: silent, the horn keeps its last note */
        e->tongue_target = 0.0f;
        return;
    }
    if (e->cur_tap >= 0 && fm_fabsf(note - e->taps[e->cur_tap].note) <= 0.5f) {
        e->taps[e->cur_tap].note = note, e->taps[e->cur_tap].bend = bend;
        return;
    }
    key_to(e, note, bend);
}
void wc_set_gate(wc_engine *e, int on) { e->tongue_target = on && !e->above ? 1.0f : 0.0f; }
void wc_set_breath(wc_engine *e, float b) { e->breath = fm_clampf(b, 0.0f, 1.0f); }
void wc_tongue_stroke(wc_engine *e) { e->tongue = 0.0f, e->tongue_was_low = 1; }
void wc_note_on(wc_engine *e, int note)
{
    note = note < 0 ? 0 : note > 127 ? 127 : note;
    e->held++;
    e->above = (float)note > e->p.topNote;
    if (e->above) {
        e->tongue_target = 0.0f;
        return;
    }
    key_to(e, (float)note, e->bend_semis);
    e->tongue_target = 1.0f;
}
void wc_note_off(wc_engine *e, int note)
{
    (void)note;
    if (e->held > 0)
        e->held--;
    if (e->held == 0)
        e->tongue_target = 0.0f;
}

WC_HOT static float read_tap(const wc_engine *e, float d)
{
    int32_t di = (int32_t)d;
    float fr = d - (float)di;
    uint32_t m = e->mask, i = (uint32_t)(e->w - di) & m;
    const float *b = e->buf;
    float y0 = b[(i + 1u) & m], y1 = b[i], y2 = b[(i - 1u) & m], y3 = b[(i - 2u) & m];
    /* 3rd-order Lagrange, fr between y1 (delay di) and y2 (delay di + 1) */
    float c0 = y1, c1 = y2 - y0 * (1.0f / 3.0f) - y1 * 0.5f - y3 * (1.0f / 6.0f);
    float c2 = 0.5f * (y0 + y2) - y1, c3 = (1.0f / 6.0f) * (y3 - y0) + 0.5f * (y1 - y2);
    return ((c3 * fr + c2) * fr + c1) * fr + c0;
}

WC_HOT static float tick_internal(wc_engine *e)
{
    const wc_params *p = &e->p;
    float pin = 0.0f, gsum = 0.0f, refl, pMinus, radiated, Sm = 0.0f, Bm = 0.0f, W, V, o, open, kz, A, B, Bk, u, dp;
    float white, un, direct = 0.0f, pr;
    uint32_t i;
    if (e->tick == 0)
        WC_FAR(control)(e);
    e->tick = e->tick + 1u < e->ctl ? e->tick + 1u : 0u;

    /* the bore: what comes back from the open end */
    for (i = 0; i < WC_TAPS; i++) {
        wc_tap *t = &e->taps[i];
        if (t->target > t->g)
            t->g = fm_minf(t->target, t->g + e->keyNow);
        else if (t->target < t->g)
            t->g = fm_maxf(t->target, t->g - e->keyNow);
        if (t->note >= 0.0f)
            t->d += t->d_inc;
        gsum += t->g;
    }
    /* (a tap just keyed has no delay until the next control period, d < 0: it is not read till then) */
    if (gsum > 0.0f && e->taps[e->cur_tap < 0 ? 0 : e->cur_tap].g == gsum) {
        const wc_tap *t = &e->taps[e->cur_tap < 0 ? 0 : e->cur_tap];
        if (t->d >= 0.0f)
            pin = read_tap(e, t->d);     /* one tap sounding (a held note): its share is 1, no division */
    } else if (gsum > 0.0f) {
        float ssum = 0.0f;
        for (i = 0; i < WC_TAPS; i++)
            if (e->taps[i].g > 0.0f && e->taps[i].d >= 0.0f) {
                float s = e->taps[i].g / gsum, smv = s * s * (3.0f - 2.0f * s);   /* a smooth share */
                pin += smv * read_tap(e, e->taps[i].d);
                ssum += smv;
            }
        if (ssum > 0.0f)
            pin /= ssum;
    }
    e->lp1 += e->lpA * (pin - e->lp1);
    refl = e->b0 * e->lp1 + e->bz1;
    e->bz1 = e->b1 * e->lp1 - e->a1 * refl + e->bz2;
    e->bz2 = e->b2 * e->lp1 - e->a2 * refl;
    pMinus = -refl;
    radiated = pin - refl;

    /* breath and tongue */
    e->gamma += (e->gTarget > e->gamma ? e->gAtk : e->gRel) * (e->gTarget - e->gamma);
    e->pM += (e->pMTarget > e->pM ? e->gAtk : e->gRel) * (e->pMTarget - e->pM);
    e->zetaE += e->zeta_inc;             /* (control: once a period, ramped) */
    if (e->tongue_target > e->tongue)
        e->tongue = fm_minf(e->tongue_target, e->tongue + e->tUp);
    else if (e->tongue_target < e->tongue)
        e->tongue = fm_maxf(e->tongue_target, e->tongue - e->tDown);
    if (e->tongue < 0.02f)               /* the onset: the tongue leaving the reed starts a burst */
        e->tongue_was_low = 1;
    else if (e->tongue_was_low && e->tongue > 0.05f) {
        e->tongue_was_low = 0;
        if (p->chiff > 0.0f)
            e->burstT = 0.0f, e->burstAmp = p->chiff, e->burstTau = fm_maxf(0.001f, p->chiffTime),
            e->burstInv = 1.0f / e->burstTau;
        e->scoopNow = p->scoop;
    }

    /* the mouth: pressure at the reed = gamma - (the tract's impedance x the flow) */
    for (i = 0; i < 2u; i++) {
        const wc_mode *m = &e->mouth[i];
        if (m->A <= 0.0f)
            continue;
        Sm += m->A * m->k * (m->s1 - m->g * m->s2) * m->den;
        Bm += m->A * m->k * m->g * m->den;
    }

    /* the bore seen from the reed: p = V + W u */
    W = e->Wc;
    V = W * (2.0f * pMinus - e->uM - 0.5f * e->aIn * e->pPrev + e->gCh * e->pC);

    /* the reed channel's flow, solved exactly with the linear parts */
    o = 1.0f + e->rx;
    open = 0.5f * (o + fm_sqrtf(o * o + e->layS * e->layS));
    kz = e->zetaE * open * e->tongue * e->tongue * (3.0f - 2.0f * e->tongue);
    A = e->gamma - Sm - V, B = W + Bm, Bk = B * kz;
    if (A >= 0.0f)
        u = kz * 0.5f * (-Bk + fm_sqrtf(Bk * Bk + 4.0f * A));
    else
        u = -kz * 0.5f * (-Bk + fm_sqrtf(Bk * Bk - 4.0f * A));
    dp = A - B * u;

    /* turbulence: noise carried by the flow */
    e->rng = e->rng * 1664525u + 1013904223u;
    white = (float)(int32_t)e->rng * (1.0f / 2147483648.0f);
    e->nz += e->nzA * (white - e->nz);
    un = e->airS * fm_fabsf(u) * e->nz * 8.0f;
    if (e->burstAmp > 0.0f) {
        float xb, env, c, share, air, reed;
        e->burstT += e->T;
        xb = e->burstT * e->burstInv;
        env = e->burstAmp * xb * fm_expf(1.0f - xb) * fm_sqrtf(fm_maxf(0.0f, e->gamma));   /* grows with breath */
        c = fm_clampf(p->chiffColor, 0.0f, 1.0f);
        share = 0.25f + c * (p->chiffDirect - 0.25f);   /* reed: a quarter heard directly; air: chiffDirect */
        e->nzLo += e->nzLoA * (e->nz - e->nzLo);
        e->nzR += e->nzRA * (white - e->nzR), e->nzRlo += e->nzRloA * (e->nzR - e->nzRlo);
        un += (1.0f - share) * env * (c * e->nz + (1.0f - c) * 2.0f * e->nzR) * 1.5f;   /* through the horn: pitched */
        air = (e->nz - e->nzLo) * 0.35f;     /* air: noise from about 700 Hz to 5 kHz */
        reed = (e->nzR - e->nzRlo) * 0.9f;   /* reed: rougher, darker, about 150 Hz to 1.8 kHz */
        direct = share * env * (c * air + (1.0f - c) * reed);
        if (xb > 10.0f)
            e->burstAmp = 0.0f;
    }
    pr = V + W * (u + un);

    /* the state */
    e->uM += 0.5f * e->aIn * (pr + e->pPrev);
    e->uM *= 0.99995f;
    e->pPrev = pr;
    e->pC += e->gb * (pr - e->pC);
    e->buf[e->w] = fm_flush(pr - pMinus);   /* the outgoing wave (below 1e-20 it is 0: a released horn's line
                                             * would otherwise fill with subnormals, which an FPU computes slowly) */
    e->w = (int32_t)((uint32_t)(e->w + 1) & e->mask);
    for (i = 0; i < 2u; i++) {
        wc_mode *m = &e->mouth[i];
        float bp, v1, lp;
        if (m->A <= 0.0f) {
            m->s1 = m->s2 = 0.0f;
            continue;
        }
        bp = (m->g * (u - m->s2) + m->s1) * m->den;   /* the band-pass, unit drive */
        v1 = bp - m->s1;
        m->s1 = bp + v1;
        lp = m->s2 + m->g * bp;
        m->s2 = lp + m->g * bp;
    }
    /* 1 / pM: exact once a control period, else one Newton step from the last (pM moves smoothly: the error is
     * the square of its relative change a sample) */
    e->ipM = e->tick == 1u ? 1.0f / e->pM : e->ipM * (2.0f - e->pM * e->ipM);
    e->rv += e->wr * (e->wr * (-dp * e->ipM - e->rx) - e->qr * e->rv);   /* rv: the velocity x T */
    e->rx += e->rv;
    if (e->rx < -1.5f)
        e->rx = -1.5f, e->rv = 0.0f;
    if (e->tick == 0u) {                 /* (once a control period: nothing denormal stays) */
        e->rx = fm_flush(e->rx), e->rv = fm_flush(e->rv), e->uM = fm_flush(e->uM), e->pC = fm_flush(e->pC);
        e->bz1 = fm_flush(e->bz1), e->bz2 = fm_flush(e->bz2), e->lp1 = fm_flush(e->lp1);
        e->nz = fm_flush(e->nz), e->nzLo = fm_flush(e->nzLo), e->nzR = fm_flush(e->nzR), e->nzRlo = fm_flush(e->nzRlo);
        for (i = 0; i < 2u; i++)         /* (the mouth's resonances ring down too) */
            e->mouth[i].s1 = fm_flush(e->mouth[i].s1), e->mouth[i].s2 = fm_flush(e->mouth[i].s2);
    }
    return radiated + direct;
}

static inline __attribute__((always_inline)) float peak_tick(wc_peak *k, float y)
{
    float o = k->b0 * y + k->z1;
    k->z1 = k->b1 * y - k->a1 * o + k->z2;
    k->z2 = k->b2 * y - k->a2 * o;
    return o;
}

/* the response's filter, once in 16 host samples: the tone opens with breath, the breath followed with a lag (bloom) */
static void respond_control(wc_engine *e)
{
    const wc_params *p = &e->p;
    float w, f0, fc;
    if (p->bloom != e->c_bloom) {        /* (the bloom's lag: when the setting moves, at once) */
        float tau = fm_maxf(0.002f, p->bloom / 2.3f);
        e->c_bloom = p->bloom, e->c_respK = 1.0f - fm_expf(-16.0f / (e->fs_host * tau));
    }
    e->respS = fm_flush(e->respS + e->c_respK * (e->breath - e->respS));
    w = fm_clampf(1.0f - p->respond * (1.0f - e->respS), 0.0f, 1.0f);
    f0 = note_hz((float)(e->cur_note < 0 ? 60 : e->cur_note)) * 1.2f;
    fc = fm_minf(0.45f * e->fs_host, f0 * fm_powf(fm_maxf(1.0f, 12000.0f / f0), w * fm_sqrtf(w)));
    e->respA = 1.0f - fm_expf(-2.0f * PI_F * fc / e->fs_host), e->respMix = w * w * w;
}
WC_HOT float wc_tick(wc_engine *e)
{
    const wc_params *p = &e->p;
    float y = 0.0f, lpv;
    uint32_t i;
    if (e->os == 2u) {                   /* two inside, through the decimator */
        const float *d;
        for (i = 0; i < 2u; i++) {
            float v = tick_internal(e);
            e->dec[e->dec_pos] = v, e->dec[e->dec_pos + WC_DEC_N] = v;
            e->dec_pos = (e->dec_pos + 1u) % WC_DEC_N;
        }
        d = e->dec + e->dec_pos;
        for (i = 0; i < WC_DEC_N; i++)
            y += d[i] * e->decH[i];
    } else
        y = tick_internal(e);
    /* the response: the tone opens with breath (a two-pole lowpass from just above the note to fully open), the
     * breath followed with a lag (bloom) */
    if (p->respond > 0.001f) {
        if ((e->resp_tick++ & 15u) == 0u)
            WC_FAR(respond_control)(e);
        e->bl1 += e->respA * (y - e->bl1), e->bl2 += e->respA * (e->bl1 - e->bl2);
        y = e->bl2 + e->respMix * (y - e->bl2);
    } else
        e->bl1 = e->bl2 = y, e->respS = e->breath;
    lpv = e->sh1 + e->shA * (y - e->sh1);   /* the bell's shelf (first order, 2 kHz) */
    e->sh1 = lpv;
    y = lpv + e->shG * (y - lpv);
    if (e->bodyAmt > 0.0f)
        for (i = 0; i < 5u; i++)
            y = peak_tick(&e->peaks[i], y);
    if (e->vowDepthDone > 0.01f)
        for (i = 0; i < 2u; i++)
            y = peak_tick(&e->vow[i], y);
    if (e->tick == 0u) {
        e->bl1 = fm_flush(e->bl1), e->bl2 = fm_flush(e->bl2), e->sh1 = fm_flush(e->sh1);
        for (i = 0; i < 5u; i++)
            e->peaks[i].z1 = fm_flush(e->peaks[i].z1), e->peaks[i].z2 = fm_flush(e->peaks[i].z2);
        for (i = 0; i < 2u; i++)         /* (the vowel's filters: they held the output at 1e-42 after a release) */
            e->vow[i].z1 = fm_flush(e->vow[i].z1), e->vow[i].z2 = fm_flush(e->vow[i].z2);
    }
    return y * e->outG;
}
