/* SPDX-License-Identifier: CC0-1.0 */
/* Clair EP's voice and room in C (clair.h): Clair.hpp's renderSpan, line for line where it can be, in float. */
#include "clair.h"
#include "fastmath.h"
#ifndef CL_HOT                           /* (the FM-1: the per-sample code's section, synth.c sets it) */
#define CL_HOT
#endif
#ifndef CL_INLINE
#define CL_INLINE static inline
#endif

#ifdef CL_WITH_BANK                      /* (the desktop's tools: the kit's six as it has them; the firmware stores its
                                          * sounds as YARD's values, synth.c) */
/* body bell ratio stretch strike decay ring release shimmer space tremolo sustain slide press breath velocity */
const cl_patch CL_BANK[CL_SOUNDS] = {
    {.49f, .61f, 14, .18f, .52f, 3.1f, .55f, .34f, .32f, .19f, .08f, .06f, .8f, .7f, .5f, .75f},     /* Clearwater */
    {.68f, .23f, 7, .08f, .27f, 2.5f, .26f, .34f, .16f, .13f, .49f, .04f, .8f, .7f, .5f, .75f},      /* Velvet Current */
    {.16f, .84f, 10, .52f, .57f, 3.9f, 1.56f, .69f, .52f, .32f, .08f, .02f, .8f, .7f, .5f, .75f},    /* Ice Lantern */
    {.93f, .5f, 5, .04f, .92f, 1.08f, .19f, .14f, .06f, .04f, .08f, 0, .8f, .7f, .5f, .62f},          /* Pocket Wire */
    {.24f, .39f, 4, .25f, .14f, 3.7f, 1.15f, .62f, .6f, .34f, .08f, .39f, .8f, .94f, .94f, .75f},     /* Air Choir */
    {.39f, .82f, 6, .91f, .68f, 2.25f, 1.25f, .52f, .35f, .24f, .28f, .12f, .8f, .7f, .5f, .75f},     /* Orbit Glass */
};
const char *const CL_NAMES[CL_SOUNDS] = {"Clearwater", "Velvet Current", "Ice Lantern", "Pocket Wire", "Air Choir",
                                         "Orbit Glass"};
#endif

CL_INLINE float cl_unit(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
CL_INLINE float cl_frac(float x) { return x - fm_floorf(x); }
/* sin(2 pi x), x in turns: to [-1/4, 1/4], then an odd polynomial of degree 7 (5.9e-7 off at worst; the kit's table,
 * 4097 points interpolated, is about 3e-7) */
CL_INLINE float cl_sine(float x)
{
    float x2;
    x -= fm_floorf(x + 0.5f);
    if (x > 0.25f)
        x = 0.5f - x;
    else if (x < -0.25f)
        x = -0.5f - x;
    x2 = x * x;
    return x * (6.283164044f + x2 * (-41.33714234f + x2 * (81.34076764f + x2 * -70.99341998f)));
}

void cl_voice_on(cl_voice *v)
{
    v->a = v->m = v->h = v->b = v->attack = 0.0f;
    v->e = v->t = v->hit = v->gate = 1.0f;
}

/* e^(-x / y): one copy of the exponential for the coefficients (the FM-1's flash is tight: inlined six times it took
 * 1.2 KB more) */
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static float cl_fall(float x, float y) { return fm_expf(-x / y); }

void cl_coef_set(cl_coef *c, const cl_patch *p, float note, float rate)
{
    float speed = cl_fall((60.0f - note) * 0.693147181f, 57.0f) / rate;   /* 2^((note - 60) / 57) / rate */
    c->d = cl_fall(3.0f * speed, p->decay);
    c->t = cl_fall(3.0f * speed, p->ring);
    c->k = cl_fall(speed, 0.033f);
    c->rel = cl_fall(6.0f * (0.57f + 0.5f), rate * p->release);   /* (the key's lift: the C++'s .5 for a plain off) */
    c->fast = 1.0f - cl_fall(1.0f, rate * 0.00048f);
    c->sm = 1.0f - cl_fall(1.0f, rate * 0.003f);
}

void cl_seg_set(cl_seg *s, const cl_patch *p, float f, float press, float lift, float air, float active, float vel,
                float rate)
{
    float pr = press * p->press, li = lift * p->slide, wind = air * p->breath;
    float energy = cl_unit(0.78f * pr + 0.76f * wind);
    float ve = 1.0f - p->velocity * (1.0f - vel);
    float open = cl_unit(0.47f + 0.55f * li + 0.29f * energy);
    float inv = 1.0f / (f > 1e-6f ? f : 1e-6f);
    float key = cl_unit((0.46f * inv - 1.3f) / (p->ratio + 1.0f));
    float bu = p->body * cl_unit((0.47f * inv - 1.0f) * 0.2f) * 0.159155f;   /* (radians to turns) */
    float ke = key * cl_unit(0.21f + 0.78f * open + 0.19f * energy) * p->bell * 0.159155f;
    float lp = li > 0.0f ? li : 0.0f;
    float control = (1.0f + 0.54f * pr) * (1.0f + p->breath * (1.36f * air - 0.86f * active));
    s->body0 = bu * (0.20f + 0.66f * open + 0.35f * energy);
    s->body1 = bu * 0.7f * ve;
    s->bodyu = 1.0f;
    s->idx0 = ke * (0.25f + 1.15f * lp + 0.86f * energy);
    s->idx1 = ke * (1.02f * ve + 1.03f * ve * ve);
    s->idx2 = ke * 0.59f * ve;
    s->bite = cl_unit((0.46f * inv - 2.0f) * 0.2f) * p->strike * ve;
    s->c2 = (0.05f + 0.19f * open) * p->body * cl_unit(0.46f * inv - 2.0f);
    s->floor_ = cl_unit(p->sustain + 0.56f * energy + 0.14f * lp);
    s->amp = 0.168f * fm_sqrtf(ve) * (0.33f + 0.67f * ve) * control * cl_unit(0.48f * inv - 1.0f);
    s->tine_inc = 0.47f * p->stretch / rate;
}

CL_HOT int cl_voice_run(cl_voice *v, const cl_patch *p, const cl_coef *c, const cl_seg *s, const float *inc, int held,
                        float *acc, uint32_t n)
{
    uint32_t i;
    float ratio = p->ratio + p->stretch * 0.071f, sratio = 3.003f + 3.78f * p->stretch;
    float a = v->a, m = v->m, h = v->h, b = v->b, e = v->e, t = v->t, hit = v->hit, att = v->attack, gate = v->gate;
    for (i = 0; i < n; i++) {
        float f = inc[i], s2a = cl_sine(2.0f * a), core, tine, body, strike = 0.0f, bh = s->bite * hit;
        core = cl_sine(a + (s->body0 + s->body1 * (t + 0.48f * hit)) * cl_sine(m));
        tine = cl_sine(a + (s->idx0 + s->idx1 * t + s->idx2 * hit) * cl_sine(h));
        if (bh > 1e-5f)                  /* (the hit falls in tens of ms: its partial costs nothing after) */
            strike = bh * (0.33f * cl_sine(b) + 0.18f * s2a);
        body = core * 0.56f + tine * 0.44f + s->c2 * s2a;
        att += (1.0f - att) * c->fast;
        gate = held ? gate + (1.0f - gate) * c->sm : gate * c->rel;
        acc[i] += (body * (e + (1.0f - e) * s->floor_) + strike) * s->amp * att * gate;
        a += f, a -= a >= 1.0f ? 1.0f : 0.0f;
        m = cl_frac(m + 2.0f * f);
        h = cl_frac(h + f * ratio + s->tine_inc);
        b = cl_frac(b + f * sratio);
        e *= c->d, t *= c->t, hit *= c->k;
        if (gate < 1e-4f) {
            v->gate = 0.0f;
            return 0;
        }
    }
    v->a = a, v->m = m, v->h = h, v->b = b, v->attack = att, v->gate = gate;
    /* (falling toward 0 these go subnormal: below 1e-20 they are 0, as YARD's states) */
    v->e = fm_flush(e), v->t = fm_flush(t), v->hit = fm_flush(hit);
    return 1;
}

uint32_t cl_room_floats(float rate) { return 2u * ((uint32_t)(CL_ROOM_SEC * rate) + 1u); }

void cl_room_set(cl_room *r, float *mem, uint32_t floats, float rate)
{
    uint32_t len = mem ? floats / 2u : 0u;
    r->rate = rate;
    r->tap1 = (uint32_t)(0.0713f * rate + 0.5f);
    r->tap2 = (uint32_t)(0.0937f * rate + 0.5f);
    if (len < (uint32_t)(0.0185f * rate) + 2u || len <= r->tap2)   /* (too short for the taps: no room) */
        len = 0;
    r->len = len, r->l = len ? mem : 0, r->r = len ? mem + len : 0;
    cl_room_clear(r);
}

void cl_room_clear(cl_room *r)
{
    uint32_t i;
    for (i = 0; i < r->len; i++)
        r->l[i] = r->r[i] = 0.0f;
    r->w = 0, r->wet_l = r->wet_r = r->phase = 0.0f;
}

CL_HOT void cl_room_run(cl_room *r, const cl_patch *p, const float *in, float *out_l, float *out_r, uint32_t n)
{
    uint32_t i, len = r->len;
    float rate = r->rate, step = 0.39f / rate, shim = p->shimmer * 0.57f, space = p->space * 0.77f;
    if (!len) {                          /* (no memory: the voices as they are) */
        for (i = 0; i < n; i++)
            out_l[i] = out_r[i] = in[i];
        return;
    }
    for (i = 0; i < n; i++) {
        uint32_t w = r->w, ix, iy;
        float ph = r->phase, a = in[i], b = in[i], x, y, cl, cr, t;
        x = (float)(w + len) - rate * (0.012f + 0.0024f * cl_sine(ph));
        y = (float)(w + len) - rate * (0.015f + 0.0027f * cl_sine(ph + 0.31f));
        ix = (uint32_t)x, iy = (uint32_t)y;
        cl = r->l[ix % len] * ((float)(ix + 1u) - x) + r->l[(ix + 1u) % len] * (x - (float)ix);
        cr = r->r[iy % len] * ((float)(iy + 1u) - y) + r->r[(iy + 1u) % len] * (y - (float)iy);
        r->wet_l += 0.31f * (r->r[(w + len - r->tap1) % len] - r->wet_l);
        r->wet_r += 0.31f * (r->l[(w + len - r->tap2) % len] - r->wet_r);
        r->wet_l = fm_flush(r->wet_l), r->wet_r = fm_flush(r->wet_r);
        r->l[w] = a + 0.56f * r->wet_l, r->r[w] = b + 0.51f * r->wet_r;
        t = p->tremolo * cl_sine(ph * 11.0f);
        out_l[i] = (a + shim * cl + space * r->wet_l) * (1.0f + 0.44f * t);
        out_r[i] = (b + shim * cr + space * r->wet_r) * (1.0f - 0.44f * t);
        r->w = w + 1u == len ? 0u : w + 1u;
        ph += step;
        r->phase = ph >= 1.0f ? ph - 1.0f : ph;
    }
}
