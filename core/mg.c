/* SPDX-License-Identifier: CC0-1.0 */
/* Menagerie's engines on the FM-1 (mg.h says what and how): line for line the suite's cpp/Menagerie.hpp, in float. */
#include "mg.h"
#include "fastmath.h"

#define TAU 6.28318530717959f
#define PI 3.14159265358979f

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static float hz_of(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static float pow10f(float x) { return fm_exp2f(x * 3.32192809f); }
static float cos_turns(float t) { return fm_sin_turns(t + 0.25f); }
static int roundi(float x) { return (int)fm_floorf(x + 0.5f); }

/* atan2 for y >= 0 (the loop filters' phase delays): an octant's polynomial, 1e-5 rad off at worst */
static float atan2_pos(float y, float x)
{
    float ax = fm_fabsf(x), a, s, r;
    if (ax < 1e-30f && y < 1e-30f) return 0.0f;
    a = ax > y ? y / ax : ax / y;
    s = a * a;
    r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (y > ax) r = 1.57079637f - r;
    if (x < 0.0f) r = PI - r;
    return r;
}

/* ---- the building blocks (dsp.js) ---- */

static uint32_t rng_u32(mg_rng *g) { uint32_t x = g->s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; g->s = x; return x; }
static float rng_noise(mg_rng *g) { return (float)rng_u32(g) * (2.0f / 4294967296.0f) - 1.0f; }
static void rng_seed(mg_rng *g, uint32_t s) { g->s = s ? s : 0x9e3779b9u; }

static void env_set(mg_env *e, float a, float d, float s, float r)
{
    e->a = fm_maxf(1e-4f, a); e->d = fm_maxf(1e-3f, d); e->s = clampf(s, 0.0f, 1.0f); e->r = fm_maxf(1e-3f, r);
    e->inc = 1.0f / (e->a * e->sr); e->dk = fm_expf(-4.6f / (e->d * e->sr)); e->rk = fm_expf(-4.6f / (e->r * e->sr));
}
static void env_init(mg_env *e, float sr) { e->sr = sr; e->v = 0.0f; e->stage = 0; env_set(e, 0.005f, 0.3f, 0.7f, 0.3f); }
static void env_gate(mg_env *e, int on)
{
    if (on) e->stage = 1;
    else if (e->stage) e->stage = 4;
}
static float env_next(mg_env *e)
{
    switch (e->stage) {
    case 1: e->v += e->inc; if (e->v >= 1.0f) { e->v = 1.0f; e->stage = 2; } break;
    case 2: e->v = e->s + (e->v - e->s) * e->dk; if (e->v - e->s < 1e-4f) { e->v = e->s; e->stage = 3; } break;
    case 3: e->v = e->s; break;
    case 4: e->v *= e->rk; if (e->v < 1e-5f) { e->v = 0.0f; e->stage = 0; } break;
    default: e->v = 0.0f;
    }
    return e->v;
}

static void decay_set(mg_decay *d, float t60) { d->k = fm_expf(-6.9f / (fm_maxf(1e-3f, t60) * d->sr)); }
static float decay_next(mg_decay *d) { float o = d->v; d->v *= d->k; return o; }

static void svf_set(mg_svf *f, float hz, float res)
{
    float c = clampf(hz, 10.0f, f->sr * 0.45f);
    f->g = fm_tanf(PI * c / f->sr); f->k = 2.0f - 2.0f * clampf(res, 0.0f, 0.985f);
    f->a1 = 1.0f / (1.0f + f->g * (f->g + f->k)); f->a2 = f->g * f->a1; f->a3 = f->g * f->a2;
}
static void svf_init(mg_svf *f, float sr) { f->sr = sr; f->ic1 = f->ic2 = 0.0f; svf_set(f, 1000.0f, 0.2f); }
static float svf_run(mg_svf *f, float x)
{
    float v3 = x - f->ic2, v1 = f->a1 * f->ic1 + f->a2 * v3, v2 = f->ic2 + f->a2 * f->ic1 + f->a3 * v3;
    f->ic1 = 2.0f * v1 - f->ic1; f->ic2 = 2.0f * v2 - f->ic2;
    f->bp = v1; f->hp = x - f->k * v1 - v2;
    return v2;
}

static void pole_hz(mg_pole *p, float hz, float sr) { p->c = 1.0f - fm_expf(-TAU * clampf(hz, 1.0f, sr * 0.49f) / sr); }
static float pole_run(mg_pole *p, float x) { p->y += p->c * (x - p->y); return p->y; }

static float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
static float blep_next(mg_blep *o, float inc, float shape, float pw)
{
    float t = o->ph, saw = 2.0f * t - 1.0f - blep(t, inc), p2 = t + 1.0f - pw, pulse;
    if (p2 >= 1.0f) p2 -= 1.0f;
    pulse = (t < pw ? 1.0f : -1.0f) + blep(t, inc) - blep(p2, inc);
    o->ph += inc; if (o->ph >= 1.0f) o->ph -= 1.0f;
    return saw + (pulse - saw) * shape;
}

static float ap_run(mg_ap *a, float x) { float y = a->a * x + a->x1 - a->a * a->y1; a->x1 = x; a->y1 = y; return y; }

/* ---- the voice: loudness, velocity, the expressions ---- */

static int amp_index(int e)              /* where an engine's attack is (decay, sustain, release follow), or -1 */
{
    switch (e) {
    case MG_E_SUBTRACTIVE: return MG_SUBTRACTIVE_ATTACK;
    case MG_E_FM: return MG_FM_ATTACK;
    case MG_E_PHASEDIST: return MG_PHASEDIST_ATTACK;
    case MG_E_WAVEFOLD: return MG_WAVEFOLD_ATTACK;
    case MG_E_FORMANT: return MG_FORMANT_ATTACK;
    default: return -1;
    }
}
static int vel_index(int e)
{
    switch (e) {
    case MG_E_SUBTRACTIVE: return MG_SUBTRACTIVE_VELOCITY;
    case MG_E_FM: return MG_FM_VELOCITY;
    case MG_E_PHASEDIST: return MG_PHASEDIST_VELOCITY;
    case MG_E_WAVEFOLD: return MG_WAVEFOLD_VELOCITY;
    case MG_E_FORMANT: return MG_FORMANT_VELOCITY;
    case MG_E_KARPLUS: return MG_KARPLUS_VELOCITY;
    default: return MG_MODAL_VELOCITY;
    }
}
static float vel_gain(const mg_voice *v, float x)
{
    float s = v->p[vel_index(v->engine)];
    return (1.0f - s) + s * x * fm_sqrtf(x);   /* x^1.5 */
}
static float pitch(const mg_voice *v) { return v->note + v->bend; }

uint32_t mg_voice_floats(int engine, float sr)
{
    if (engine != MG_E_KARPLUS) return 0u;
    return 2u * ((uint32_t)(sr / (float)MG_KS_LOWEST_HZ) + 9u);   /* the line, and the pluck (no longer than the line) */
}

void mg_voice_init(mg_voice *v, int engine, float sr, float *mem)
{
    uint32_t i;
    uint8_t *b = (uint8_t *)v;
    for (i = 0; i < sizeof *v; i++) b[i] = 0;
    v->engine = engine; v->sr = sr; v->note = 60.0f; v->vel = 0.8f; v->gain = 1.0f;
    env_init(&v->env, sr);
    switch (engine) {
    case MG_E_SUBTRACTIVE: svf_init(&v->u.sub.f, sr); v->u.sub.fe.sr = sr; rng_seed(&v->u.sub.rng, 7u); break;
    case MG_E_FM: for (i = 0; i < 3u; i++) v->u.fm.me[i].sr = sr; break;
    case MG_E_PHASEDIST: v->u.pd.ph2 = 0.3f; v->u.pd.de.sr = sr; break;
    case MG_E_WAVEFOLD: v->u.fold.fe.sr = sr; svf_init(&v->u.fold.lpg, sr); break;
    case MG_E_FORMANT: for (i = 0; i < 3u; i++) svf_init(&v->u.fmt.bp[i], sr); rng_seed(&v->u.fmt.rng, 13u); break;
    case MG_E_KARPLUS: {
        uint32_t n = mg_voice_floats(engine, sr) / 2u;
        v->u.ks.line = mem; v->u.ks.burst = mem ? mem + n : 0; v->u.ks.size = mem ? n : 0u;
        for (i = 0; mem && i < 2u * n; i++) mem[i] = 0.0f;
        svf_init(&v->u.ks.b1, sr); svf_init(&v->u.ks.b2, sr); rng_seed(&v->u.ks.rng, 3u);
        break;
    }
    default: rng_seed(&v->u.modal.rng, 5u); break;
    }
}

void mg_voice_params(mg_voice *v, const float *p)
{
    int a = amp_index(v->engine);
    v->p = p;
    if (a >= 0) env_set(&v->env, p[a], p[a + 1], p[a + 2], p[a + 3]);
    switch (v->engine) {
    case MG_E_SUBTRACTIVE: decay_set(&v->u.sub.fe, p[MG_SUBTRACTIVE_FDECAY] * 3.0f); break;
    case MG_E_FM:
        decay_set(&v->u.fm.me[0], p[MG_FM_D2]); decay_set(&v->u.fm.me[1], p[MG_FM_D3]); decay_set(&v->u.fm.me[2], p[MG_FM_D4]);
        break;
    case MG_E_PHASEDIST: decay_set(&v->u.pd.de, p[MG_PHASEDIST_DCWTIME] * 3.0f); break;
    case MG_E_WAVEFOLD: decay_set(&v->u.fold.fe, p[MG_WAVEFOLD_FOLDTIME] * 3.0f); break;
    case MG_E_KARPLUS:
        svf_set(&v->u.ks.b1, p[MG_KARPLUS_BODYHZ], 0.7f); svf_set(&v->u.ks.b2, p[MG_KARPLUS_BODYHZ] * 4.3f, 0.6f);
        break;
    default: break;
    }
}

static void ks_strike(mg_voice *v)
{
    const float *p = v->p;
    int n = roundi(v->sr / hz_of(pitch(v))), i, off;
    float h, m = 0.0f, *b = v->u.ks.burst;
    if (!b) return;
    if (n > (int)v->u.ks.size) n = (int)v->u.ks.size;
    if (n < 2) n = 2;
    h = p[MG_KARPLUS_HARDNESS] * (0.5f + v->vel * 0.5f);
    pole_hz(&v->u.ks.ex, 400.0f + h * h * 12000.0f, v->sr);
    off = roundi(p[MG_KARPLUS_PICK] * (float)n);
    if (off < 1) off = 1;
    for (i = 0; i < n; i++) b[i] = pole_run(&v->u.ks.ex, rng_noise(&v->u.ks.rng));
    for (i = n - 1; i >= off; i--) b[i] -= b[i - off];   /* the pick's comb, in place (backwards: the raw values) */
    for (i = 0; i < n; i++) m += b[i];
    m /= (float)n;
    for (i = 0; i < n; i++) b[i] -= m;
    v->u.ks.burst_len = n; v->u.ks.k = 0;
}

void mg_voice_on(mg_voice *v, float note, float vel, int legato)
{
    v->note = note; v->vel = vel; v->on = 1;
    if (legato) return;
    v->gain = vel_gain(v, vel);
    switch (v->engine) {
    case MG_E_KARPLUS: v->u.ks.level = 1.0f; ks_strike(v); return;
    case MG_E_MODAL: v->u.modal.mallet = 0; v->u.modal.level = 1.0f; return;
    default: break;
    }
    env_gate(&v->env, 1);
    switch (v->engine) {
    case MG_E_SUBTRACTIVE: v->u.sub.fe.v = 1.0f; break;
    case MG_E_FM: { int k; for (k = 0; k < 3; k++) v->u.fm.me[k].v = 1.0f; for (k = 0; k < 4; k++) v->u.fm.ph[k] = 0.0f; break; }
    case MG_E_PHASEDIST: v->u.pd.de.v = 1.0f; break;
    case MG_E_WAVEFOLD: v->u.fold.fe.v = 1.0f; break;
    case MG_E_FORMANT: v->u.fmt.t = 0.0f; break;
    default: break;
    }
}

void mg_voice_off(mg_voice *v)
{
    v->on = 0;
    if (v->engine != MG_E_KARPLUS && v->engine != MG_E_MODAL) env_gate(&v->env, 0);
}

void mg_voice_expr(mg_voice *v, float press, float mod, float bend) { v->press = press; v->mod = mod; v->bend = bend; }

int mg_voice_active(const mg_voice *v)
{
    if (v->engine == MG_E_KARPLUS) return v->on || v->u.ks.level > 1e-4f;
    if (v->engine == MG_E_MODAL) return v->on || v->u.modal.level > 1e-4f;
    return v->env.stage != 0;
}

/* ---- the engines ---- */

static void run_subtractive(mg_voice *v, float *out, uint32_t n)
{
    const float *p = v->p;
    float hz = hz_of(pitch(v)), i1 = hz / v->sr, i2 = hz * fm_exp2f(p[MG_SUBTRACTIVE_DETUNE] / 12.0f) / v->sr, i3 = hz / 2.0f / v->sr;
    float base = p[MG_SUBTRACTIVE_CUTOFF] * fm_powf(hz / 261.6f, p[MG_SUBTRACTIVE_KEYTRACK]);
    float dr = 1.0f + p[MG_SUBTRACTIVE_DRIVE] * 6.0f, tdr = fm_tanhf(dr);
    float norm = 1.0f / (1.0f + p[MG_SUBTRACTIVE_OSC2] + p[MG_SUBTRACTIVE_SUB]);
    uint32_t i;
    for (i = 0; i < n; i++) {
        float x, y;
        if ((i & 15u) == 0u) {
            float oct = p[MG_SUBTRACTIVE_ENVAMOUNT] * v->u.sub.fe.v * (0.4f + 0.6f * v->vel) + v->press * 1.5f + v->mod;
            svf_set(&v->u.sub.f, base * fm_exp2f(oct), p[MG_SUBTRACTIVE_RESONANCE]);
        }
        decay_next(&v->u.sub.fe);
        x = (blep_next(&v->u.sub.o1, i1, p[MG_SUBTRACTIVE_SHAPE], p[MG_SUBTRACTIVE_WIDTH])
             + p[MG_SUBTRACTIVE_OSC2] * blep_next(&v->u.sub.o2, i2, p[MG_SUBTRACTIVE_SHAPE], p[MG_SUBTRACTIVE_WIDTH])
             + p[MG_SUBTRACTIVE_SUB] * blep_next(&v->u.sub.so, i3, 1.0f, 0.5f)) * norm;
        x += p[MG_SUBTRACTIVE_NOISE] * rng_noise(&v->u.sub.rng);
        y = svf_run(&v->u.sub.f, x);
        if (p[MG_SUBTRACTIVE_DRIVE] > 0.0f) y = fm_tanhf(y * dr) / tdr;
        out[i] += y * env_next(&v->env) * v->gain * 0.7f;
    }
}

/* FM's eight algorithms (fm.js ALGORITHMS): carriers, and each operator's modulators */
static const struct { uint8_t carriers[4], nc, mods[4][3], nm[4]; } ALG[8] = {
    {{0}, 1, {{1}, {2}, {3}, {0}}, {1, 1, 1, 0}},
    {{0}, 1, {{1}, {2, 3}, {0}, {0}}, {1, 2, 0, 0}},
    {{0}, 1, {{1, 2}, {0}, {3}, {0}}, {2, 0, 1, 0}},
    {{0}, 1, {{1, 2, 3}, {0}, {0}, {0}}, {3, 0, 0, 0}},
    {{0, 2}, 2, {{1}, {0}, {3}, {0}}, {1, 0, 1, 0}},
    {{0, 1, 2}, 3, {{3}, {3}, {3}, {0}}, {1, 1, 1, 0}},
    {{0, 1, 2}, 3, {{3}, {0}, {0}, {0}}, {1, 0, 0, 0}},
    {{0, 1, 2, 3}, 4, {{0}, {0}, {0}, {0}}, {0, 0, 0, 0}},
};

static void run_fm(mg_voice *v, float *out, uint32_t n)
{
    const float *p = v->p;
    int a = (int)p[MG_FM_ALGORITHM], k, c;
    float hz = hz_of(pitch(v)), inc[4], ix[4], vb, boost, ms, cg;
    uint8_t carrier[4] = {0, 0, 0, 0};
    uint32_t i;
    if (a < 0 || a > 7) a = 0;
    inc[0] = hz * p[MG_FM_R1] / v->sr;
    inc[1] = hz * p[MG_FM_R2] * p[MG_FM_R1] / v->sr;
    inc[2] = hz * p[MG_FM_R3] * p[MG_FM_R1] / v->sr;
    inc[3] = hz * p[MG_FM_R4] * p[MG_FM_R1] / v->sr;
    vb = (1.0f - p[MG_FM_VELINDEX]) + p[MG_FM_VELINDEX] * v->vel * 1.4f;
    boost = 1.0f + v->press * 0.8f + v->mod * 0.5f;
    ix[0] = 0.0f; ix[1] = 8.0f * p[MG_FM_L2] * p[MG_FM_L2]; ix[2] = 8.0f * p[MG_FM_L3] * p[MG_FM_L3]; ix[3] = 8.0f * p[MG_FM_L4] * p[MG_FM_L4];
    ms = p[MG_FM_MODSUSTAIN];
    cg = 1.0f / (float)ALG[a].nc;
    for (c = 0; c < ALG[a].nc; c++) carrier[ALG[a].carriers[c]] = 1u;
    for (i = 0; i < n; i++) {
        float lvl[4] = {1.0f, 0.0f, 0.0f, 0.0f}, x = 0.0f;
        for (k = 1; k < 4; k++)
            lvl[k] = carrier[k] ? fm_minf(1.0f, ix[k] * 0.5f + 0.2f)
                                : ix[k] * (ms + (1.0f - ms) * decay_next(&v->u.fm.me[k - 1])) * vb * boost;
        for (k = 3; k >= 0; k--) {
            float pm = 0.0f, s;
            int m;
            for (m = 0; m < ALG[a].nm[k]; m++) pm += v->u.fm.y[ALG[a].mods[k][m]];
            if (k == 3) pm += p[MG_FM_FEEDBACK] * 1.6f * (v->u.fm.fb[0] + v->u.fm.fb[1]) * 0.5f;
            s = fm_sinf(TAU * v->u.fm.ph[k] + pm);
            if (k == 3) { v->u.fm.fb[1] = v->u.fm.fb[0]; v->u.fm.fb[0] = s; }
            v->u.fm.y[k] = s * (carrier[k] ? 1.0f : lvl[k]);
            v->u.fm.ph[k] += inc[k]; if (v->u.fm.ph[k] >= 1.0f) v->u.fm.ph[k] -= 1.0f;
        }
        for (c = 0; c < ALG[a].nc; c++) { int cc = ALG[a].carriers[c]; x += v->u.fm.y[cc] * (cc == 0 ? 1.0f : lvl[cc]); }
        out[i] += x * cg * env_next(&v->env) * v->gain * 0.6f;
    }
}

static float pd_warp(float x, float knee) { return x < knee ? x * 0.5f / knee : 0.5f + (x - knee) * 0.5f / (1.0f - knee); }
static float pd_wave(int wave, float ph, float d)
{
    float knee = 0.5f - 0.49f * d;
    switch (wave) {
    case 0: return -cos_turns(pd_warp(ph, knee));
    case 1: { float half = ph * 2.0f; if (half >= 1.0f) half -= 1.0f; return cos_turns(0.5f * pd_warp(half, knee)) * (ph < 0.5f ? 1.0f : -1.0f); }
    case 2: { float k2 = 1.0f - 0.95f * d; return ph < k2 ? -cos_turns(ph / k2) : -1.0f; }
    case 3: return (1.0f - ph) * cos_turns(ph * (1.0f + d * 14.0f)) * 1.2f;
    default: { float win = ph < 0.5f ? 2.0f * ph : 2.0f - 2.0f * ph; return win * cos_turns(ph * (1.0f + d * 14.0f)) * 1.2f; }
    }
}

static void run_phasedist(mg_voice *v, float *out, uint32_t n)
{
    const float *p = v->p;
    float hz = hz_of(pitch(v)), inc = hz / v->sr, inc2 = inc * fm_exp2f(p[MG_PHASEDIST_DETUNE] / 1200.0f);
    float guard = fm_minf(1.0f, 1800.0f / hz);
    int w1 = (int)p[MG_PHASEDIST_WAVE], w2 = (int)p[MG_PHASEDIST_LINE2WAVE];
    uint32_t i;
    for (i = 0; i < n; i++) {
        float d = fm_minf(1.0f, (p[MG_PHASEDIST_DCW] + p[MG_PHASEDIST_DCWENV] * decay_next(&v->u.pd.de) * v->vel
                                 + v->press * 0.4f + v->mod * 0.3f) * guard);
        float y = pd_wave(w1, v->u.pd.ph, d);
        if (p[MG_PHASEDIST_LINE2] > 0.0f) y = (y + p[MG_PHASEDIST_LINE2] * pd_wave(w2, v->u.pd.ph2, d)) / (1.0f + p[MG_PHASEDIST_LINE2]);
        v->u.pd.ph += inc; if (v->u.pd.ph >= 1.0f) v->u.pd.ph -= 1.0f;
        v->u.pd.ph2 += inc2; if (v->u.pd.ph2 >= 1.0f) v->u.pd.ph2 -= 1.0f;
        out[i] += y * env_next(&v->env) * v->gain * 0.5f;
    }
}

static float fold1(float x, float g, float off) { return fm_sinf(PI * 0.5f * (x * g + off)); }

static void run_wavefold(mg_voice *v, float *out, uint32_t n)
{
    const float *p = v->p;
    float hz = hz_of(pitch(v)), inc = hz / v->sr, minc = inc * p[MG_WAVEFOLD_MODRATIO];
    float guard = fm_minf(1.0f, 2500.0f / hz), off = p[MG_WAVEFOLD_SYMMETRY] * 0.5f;
    uint32_t i;
    for (i = 0; i < n; i++) {
        float e = env_next(&v->env), fev = decay_next(&v->u.fold.fe) * v->vel;
        float g = 1.0f + (p[MG_WAVEFOLD_FOLD] + p[MG_WAVEFOLD_FOLDENV] * fev + v->press * 0.5f + v->mod * 0.3f) * 9.0f * guard;
        float m = fm_sin_turns(v->u.fold.mph) * p[MG_WAVEFOLD_MODINDEX] * 4.0f;
        float t = v->u.fold.ph + m * (1.0f / TAU), s = fm_sin_turns(t), tri, x, y;
        float f = t - 0.25f; f -= fm_floorf(f);
        tri = 4.0f * fm_fabsf(f - 0.5f) - 1.0f;             /* (2 / pi) asin(sin(2 pi t)) */
        x = s + (tri - s) * p[MG_WAVEFOLD_TRIANGLE];
        y = fold1(x, g, off) - fold1(0.0f, g, off) * 0.5f;
        if ((i & 15u) == 0u) {
            float q = 1.0f - p[MG_WAVEFOLD_GATE] + p[MG_WAVEFOLD_GATE] * e;
            svf_set(&v->u.fold.lpg, fm_minf(v->sr * 0.45f, 80.0f + 18000.0f * q * q), p[MG_WAVEFOLD_GATERES]);
        }
        y = svf_run(&v->u.fold.lpg, y);
        v->u.fold.ph += inc; if (v->u.fold.ph >= 1.0f) v->u.fold.ph -= 1.0f;
        v->u.fold.mph += minc; if (v->u.fold.mph >= 1.0f) v->u.fold.mph -= 1.0f;
        out[i] += y * e * v->gain * 0.5f;
    }
}

static const float VOWELS[5][3] = {{730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}};

static void run_formant(mg_voice *v, float *out, uint32_t n)
{
    const float *p = v->p;
    static const float gains[3] = {1.0f, 0.5f, 0.25f};
    float vib_inc = p[MG_FORMANT_VIBRATE] / v->sr, hz = hz_of(pitch(v));
    uint32_t i;
    int k;
    for (i = 0; i < n; i++) {
        float vb, inc, src, y = 0.0f;
        if ((i & 31u) == 0u) {
            float move = p[MG_FORMANT_VOWELENV] * fm_expf(-v->u.fmt.t / p[MG_FORMANT_VOWELTIME]);
            float w = clampf(p[MG_FORMANT_VOWEL] + p[MG_FORMANT_VOWELENV] - move + v->mod * 2.0f, 0.0f, 4.0f);
            int j = (int)fm_floorf(w);
            float f;
            if (j > 3) j = 3;
            f = w - (float)j;
            for (k = 0; k < 3; k++)
                svf_set(&v->u.fmt.bp[k], (VOWELS[j][k] + (VOWELS[j + 1][k] - VOWELS[j][k]) * f) * p[MG_FORMANT_SHIFT], p[MG_FORMANT_WIDTH]);
        }
        v->u.fmt.t += 1.0f / v->sr;
        v->u.fmt.vib += vib_inc; if (v->u.fmt.vib >= 1.0f) v->u.fmt.vib -= 1.0f;
        vb = 1.0f + fm_sin_turns(v->u.fmt.vib) * p[MG_FORMANT_VIBRATO] * 0.008f * fm_minf(1.0f, v->u.fmt.t * 2.0f);
        inc = hz * vb / v->sr;
        src = blep_next(&v->u.fmt.o, inc, p[MG_FORMANT_BUZZ], 0.1f + 0.3f * (1.0f - p[MG_FORMANT_BUZZ])) * (1.0f - p[MG_FORMANT_BREATHY])
              + rng_noise(&v->u.fmt.rng) * p[MG_FORMANT_BREATHY] * 1.5f;
        for (k = 0; k < 3; k++) { svf_run(&v->u.fmt.bp[k], src); y += v->u.fmt.bp[k].bp * gains[k]; }
        out[i] += y * env_next(&v->env) * v->gain * (0.6f + v->press * 0.4f);
    }
}

static float line_read(const float *buf, uint32_t size, uint32_t w, float d)
{
    float r = (float)w - d, f;
    uint32_t i;
    while (r < 0.0f) r += (float)size;
    i = (uint32_t)r;
    f = r - (float)i;
    i %= size;
    return buf[i] + (buf[(i + 1u) % size] - buf[i]) * f;
}

static void run_karplus(mg_voice *v, float *out, uint32_t n)
{
    const float *p = v->p;
    float f0 = hz_of(pitch(v)), w = TAU * f0 / v->sr;
    float c = clampf(0.05f + p[MG_KARPLUS_BRIGHT] * 0.94f + v->press * 0.05f, 0.02f, 0.999f), a = 1.0f - c;
    float lp_delay = atan2_pos(a * fm_sinf(w), 1.0f - a * fm_cosf(w)) / w;
    float ap_a = -0.6f * p[MG_KARPLUS_STRETCH], ap_delay = (1.0f - ap_a) / (1.0f + ap_a);
    float len, trip, rel, loss;
    uint32_t i, size = v->u.ks.size;
    if (!size) return;
    v->u.ks.ap[0].a = v->u.ks.ap[1].a = ap_a;
    len = clampf(v->sr / f0 - lp_delay - (p[MG_KARPLUS_STRETCH] > 0.0f ? 2.0f * ap_delay : 0.0f), 2.0f, (float)size - 4.0f);
    trip = pow10f(-3.0f / (p[MG_KARPLUS_T60] * f0));
    rel = pow10f(-3.0f / (p[MG_KARPLUS_RELEASE] * f0));
    loss = v->on ? trip : fm_minf(trip, rel);
    for (i = 0; i < n; i++) {
        float x = 0.0f, y, s;
        if (v->u.ks.k < v->u.ks.burst_len) x = v->u.ks.burst[v->u.ks.k++];
        y = line_read(v->u.ks.line, size, v->u.ks.w, len);
        y = c * y + a * v->u.ks.y1; v->u.ks.y1 = y;
        if (p[MG_KARPLUS_STRETCH] > 0.0f) y = ap_run(&v->u.ks.ap[1], ap_run(&v->u.ks.ap[0], y));
        y *= loss;
        v->u.ks.line[v->u.ks.w] = y + x; v->u.ks.w = (v->u.ks.w + 1u) % size;
        svf_run(&v->u.ks.b1, y); svf_run(&v->u.ks.b2, y);
        s = y + p[MG_KARPLUS_BODY] * (v->u.ks.b1.bp * 1.2f + v->u.ks.b2.bp * 0.6f);
        v->u.ks.level = v->u.ks.level * 0.999f + fm_fabsf(y) * 0.001f;
        out[i] += s * v->gain * 0.8f;
    }
}

/* the materials' modes, as ratios of the fundamental (modal.js MATERIALS) */
static const float M_STRING[24] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24};
static const float M_BAR[9] = {1, 2.756f, 5.404f, 8.933f, 13.344f, 18.64f, 24.81f, 31.87f, 39.81f};
static const float M_MARIMBA[7] = {1, 3.99f, 9.2f, 10.2f, 15.0f, 21.4f, 27.2f};
static const float M_BELL[12] = {0.5f, 1, 1.19f, 1.5f, 2.0f, 2.51f, 2.66f, 3.01f, 4.0f, 4.24f, 5.42f, 6.0f};
static const float M_PLATE[12] = {1, 2.5f, 4, 5, 6.5f, 8.5f, 9, 10, 12.5f, 13, 16, 17};
static const float M_SKIN[12] = {1, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f, 3.6f, 4.06f, 4.15f, 4.6f};
static const float M_BOWL[6] = {1, 2.32f, 4.25f, 6.63f, 9.38f, 12.5f};
static const float M_PIPE[12] = {1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 21, 23};
static const struct { const float *modes; int count; } MATERIAL[8] = {
    {M_STRING, 24}, {M_BAR, 9}, {M_MARIMBA, 7}, {M_BELL, 12}, {M_PLATE, 12}, {M_SKIN, 12}, {M_BOWL, 6}, {M_PIPE, 12}};

static void modal_setup(mg_voice *v)
{
    const float *p = v->p;
    float f0 = hz_of(pitch(v)), hard;
    int mi = (int)p[MG_MODAL_MATERIAL], k, cnt = 0;
    if (mi < 0 || mi > 7) mi = 1;
    for (k = 0; k < MATERIAL[mi].count && cnt < (int)MG_MODES; k++) {
        float ratio = 1.0f + (MATERIAL[mi].modes[k] - 1.0f) * p[MG_MODAL_SPREAD], f = f0 * ratio, t60, r, w, where, lr;
        if (f > v->sr * 0.45f || f < 20.0f) continue;
        lr = fm_log2f(fm_maxf(1.0f, ratio));
        t60 = p[MG_MODAL_T60] / (1.0f + p[MG_MODAL_DAMPING] * 4.0f * lr);
        if (!v->on) t60 = fm_minf(p[MG_MODAL_RELEASE], t60);
        r = pow10f(-3.0f / (fm_maxf(0.005f, t60) * v->sr));
        w = TAU * f / v->sr;
        v->u.modal.c1[cnt] = 2.0f * r * fm_cosf(w);
        v->u.modal.c2[cnt] = -r * r;
        where = fm_fabsf(fm_sinf(PI * (float)(k + 1) * p[MG_MODAL_POSITION]));
        v->u.modal.amp[cnt] = pow10f(p[MG_MODAL_BRIGHT] * lr / 20.0f) * (0.25f + 0.75f * where) * fm_sinf(w) * (1.0f - r * r) * 40.0f;
        cnt++;
    }
    v->u.modal.n = cnt;
    hard = p[MG_MODAL_HARDNESS] * (0.6f + 0.4f * v->vel);
    v->u.modal.mallet_len = roundi(v->sr * (0.004f - 0.0037f * hard));
    if (v->u.modal.mallet_len < 2) v->u.modal.mallet_len = 2;
    pole_hz(&v->u.modal.noise_lp, 500.0f + hard * 8000.0f, v->sr);
}

static void run_modal(mg_voice *v, float *out, uint32_t n)
{
    const float *p = v->p;
    float bow;
    uint32_t i;
    int k;
    modal_setup(v);
    bow = (p[MG_MODAL_BOW] + v->press * 0.6f) * (v->on ? 1.0f : 0.0f);
    for (i = 0; i < n; i++) {
        float x = 0.0f, s = 0.0f;
        if (v->u.modal.mallet < v->u.modal.mallet_len) {
            x = 0.5f - 0.5f * cos_turns((float)v->u.modal.mallet / (float)v->u.modal.mallet_len);
            v->u.modal.mallet++;
            x += p[MG_MODAL_NOISE] * rng_noise(&v->u.modal.rng) * x;
        }
        if (bow > 0.0f) x += bow * 0.02f * pole_run(&v->u.modal.noise_lp, rng_noise(&v->u.modal.rng));
        for (k = 0; k < v->u.modal.n; k++) {
            float y = v->u.modal.c1[k] * v->u.modal.y1[k] + v->u.modal.c2[k] * v->u.modal.y2[k] + x * v->u.modal.amp[k];
            v->u.modal.y2[k] = v->u.modal.y1[k]; v->u.modal.y1[k] = y; s += y;
        }
        v->u.modal.level = v->u.modal.level * 0.999f + fm_fabsf(s) * 0.001f;
        out[i] += s * v->gain * 1.6f;
    }
}

void mg_voice_render(mg_voice *v, float *out, uint32_t n)
{
    if (!v->p || !mg_voice_active(v)) return;
    switch (v->engine) {
    case MG_E_SUBTRACTIVE: run_subtractive(v, out, n); break;
    case MG_E_FM: run_fm(v, out, n); break;
    case MG_E_PHASEDIST: run_phasedist(v, out, n); break;
    case MG_E_WAVEFOLD: run_wavefold(v, out, n); break;
    case MG_E_FORMANT: run_formant(v, out, n); break;
    case MG_E_KARPLUS: run_karplus(v, out, n); break;
    default: run_modal(v, out, n); break;
    }
}

float mg_to_unit(const mg_param_t *q, float v)
{
    if (q->curve == MG_EXP) return clampf(fm_logf(v / q->min) / fm_logf(q->max / q->min), 0.0f, 1.0f);
    return clampf((v - q->min) / (q->max - q->min), 0.0f, 1.0f);
}

float mg_from_unit(const mg_param_t *q, float u)
{
    float v;
    u = clampf(u, 0.0f, 1.0f);
    if (q->curve == MG_EXP) return q->min * fm_powf(q->max / q->min, u);
    v = q->min + u * (q->max - q->min);
    return q->curve == MG_INT ? fm_floorf(v + 0.5f) : v;
}
