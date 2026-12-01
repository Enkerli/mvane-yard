/* SPDX-License-Identifier: GPL-3.0-only */
/* UPI on the device (core/upi.h): a port of music-suite packages/upi/src/upi.js's parser, the subset that fits 64
 * steps. Each rule names the JS it follows; core/upi_test.c checks the two agree. No allocation, no floating point,
 * no recursion deeper than a combination's upi_terms (one level) and Bjorklund's build (bounded by the steps). */
#include "upi.h"
#include "port.h"                       /* (no libc on the FM-1: mvane_copy, mvane_zero) */
#include "upi_barlow.h"                 /* (Barlow's ranks, made from the suite's weights) */

typedef struct {
    uint32_t n;
    uint8_t s[UPI_MAX];
} upi_steps_t;

static uint32_t upi_strlen(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}
static int upi_lower(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }
static int upi_is_space(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static int upi_is_digit(int c) { return c >= '0' && c <= '9'; }

/* a slice of the text, trimmed */
typedef struct {
    const char *p;
    uint32_t n;
} upi_span_t;
static upi_span_t upi_trim(upi_span_t t)
{
    while (t.n && upi_is_space(t.p[0]))
        t.p++, t.n--;
    while (t.n && upi_is_space(t.p[t.n - 1u]))
        t.n--;
    return t;
}
static int upi_eq_ci(upi_span_t t, const char *w)
{
    uint32_t i;
    for (i = 0; i < t.n && w[i]; i++)
        if (upi_lower(t.p[i]) != w[i])
            return 0;
    return i == t.n && !w[i];
}

/* ── Bjorklund (rhythm.js euclideanRhythm, from the C++ engine: the same tie-breaking) ───────────────────────── */
static uint32_t upi_ec_counts[UPI_MAX + 2u], upi_ec_rem[UPI_MAX + 2u];
static void upi_ec_build(int l, upi_steps_t *o)
{
    uint32_t i;
    if (l == -1) {
        if (o->n < UPI_MAX)
            o->s[o->n++] = 0;
    } else if (l == -2) {
        if (o->n < UPI_MAX)
            o->s[o->n++] = 1;
    } else {
        for (i = 0; i < upi_ec_counts[l]; i++)
            upi_ec_build(l - 1, o);
        if (upi_ec_rem[l] != 0)
            upi_ec_build(l - 2, o);
    }
}
static void upi_rotate_right(upi_steps_t *o, int32_t by)
{
    uint8_t t[UPI_MAX];
    uint32_t i, n = o->n, r;
    if (!n)
        return;
    r = (uint32_t)(((by % (int32_t)n) + (int32_t)n) % (int32_t)n);
    for (i = 0; i < n; i++)
        t[i] = o->s[(i + n - r) % n];
    mvane_copy(o->s, t, n);
}
static void upi_euclid(uint32_t k, uint32_t n, int32_t rot, upi_steps_t *o)
{
    uint32_t divisor, i, first;
    int level = 0;
    o->n = 0;
    if (k > n)
        k = n;
    if (!k) {
        o->n = n;
        mvane_zero(o->s, n);
        return;
    }
    divisor = n - k;
    upi_ec_rem[0] = k;
    do {
        upi_ec_counts[level] = divisor / upi_ec_rem[level];
        upi_ec_rem[level + 1] = divisor % upi_ec_rem[level];
        divisor = upi_ec_rem[level];
        level++;
    } while (upi_ec_rem[level] > 1u);
    upi_ec_counts[level] = divisor;
    upi_ec_build(level, o);
    while (o->n < n)
        o->s[o->n++] = 0;
    for (first = 0; first < n && !o->s[first]; first++)
        ;
    if (first > 0 && first < n)
        upi_rotate_right(o, -(int32_t)first);
    if (rot)
        upi_rotate_right(o, rot);
    (void)i;
}

/* upi_polygon (upi.js): vertex i at round(i * n / k), every caller's n a multiple of k, so exact */
static void upi_polygon(uint32_t k, uint32_t off, uint32_t n, upi_steps_t *o)
{
    uint32_t i;
    o->n = n;
    mvane_zero(o->s, n);
    for (i = 0; i < k; i++)
        o->s[((i * n + k / 2u) / k % n + off) % n] = 1;
}

/* ── small readers over a span ─────────────────────────────────────────────────────────────────────────── */
typedef struct {
    const char *p, *e;
} upi_rd_t;
static void upi_rd_ws(upi_rd_t *r)
{
    while (r->p < r->e && upi_is_space(*r->p))
        r->p++;
}
static int upi_rd_ch(upi_rd_t *r, int c)
{
    upi_rd_ws(r);
    if (r->p < r->e && upi_lower(*r->p) == c) {
        r->p++;
        return 1;
    }
    return 0;
}
static int upi_rd_uint(upi_rd_t *r, uint32_t *v)
{
    uint32_t x = 0;
    int any = 0;
    upi_rd_ws(r);
    while (r->p < r->e && upi_is_digit(*r->p)) {
        x = x * 10u + (uint32_t)(*r->p - '0');
        if (x > 100000u)
            return 0;
        r->p++, any = 1;
    }
    *v = x;
    return any;
}
static int upi_rd_int(upi_rd_t *r, int32_t *v)
{
    uint32_t u;
    int neg = 0;
    upi_rd_ws(r);
    if (r->p < r->e && *r->p == '-')
        neg = 1, r->p++;
    if (!upi_rd_uint(r, &u))
        return 0;
    *v = neg ? -(int32_t)u : (int32_t)u;
    return 1;
}
static int upi_rd_end(upi_rd_t *r)
{
    upi_rd_ws(r);
    return r->p == r->e;
}

/* ── Morse (upi.js morseToSteps) ───────────────────────────────────────────────────────────────────────── */
static const char *const upi_MORSE[26] = {".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-",
                                      ".-..", "--", "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-",
                                      ".--", "-..-", "-.--", "--.."};
static int upi_morse_emit(upi_steps_t *o, uint32_t len)
{
    uint32_t i;
    if (o->n + len > UPI_MAX)
        return 0;
    o->s[o->n++] = 1;
    for (i = 1; i < len; i++)
        o->s[o->n++] = 0;
    return 1;
}
static int upi_morse_sym(upi_steps_t *o, int c, uint32_t sl, uint32_t ll)
{
    if (c == '.')
        return upi_morse_emit(o, sl);
    if (c == '-')
        return upi_morse_emit(o, ll);
    if (c == ' ') {
        if (o->n >= UPI_MAX)
            return 0;
        o->s[o->n++] = 0;
    }
    return 1;                            /* (anything else: nothing, as the JS) */
}
static int upi_morse(upi_span_t t, uint32_t sl, uint32_t ll, upi_steps_t *o)
{
    uint32_t i, letters = 0;
    const char *q;
    t = upi_trim(t);
    o->n = 0;
    if (upi_eq_ci(t, "sos"))
        t.p = "...---...", t.n = 9;
    else if (upi_eq_ci(t, "cq"))
        t.p = "-.-.--.-", t.n = 8;
    for (i = 0; i < t.n; i++)
        if (upi_lower(t.p[i]) >= 'a' && upi_lower(t.p[i]) <= 'z')
            letters = 1;
    for (i = 0; i < t.n; i++) {
        int c = upi_lower(t.p[i]);
        if (letters && c >= 'a' && c <= 'z') {
            for (q = upi_MORSE[c - 'a']; *q; q++)
                if (!upi_morse_sym(o, *q, sl, ll))
                    return 0;
        } else if (!upi_morse_sym(o, c, sl, ll))
            return 0;
    }
    return 1;
}

/* ── numbers, leftmost = LSB (upi.js bitsFromValue: hex and octal digits little-endian) ───────────────────── */
static int upi_digit_val(int c, uint32_t base)
{
    uint32_t v = upi_is_digit(c) ? (uint32_t)(c - '0') : (upi_lower(c) >= 'a' && upi_lower(c) <= 'f') ? (uint32_t)(upi_lower(c) - 'a' + 10) : 99u;
    return v < base ? (int)v : -1;
}

static int upi_parse_term(upi_span_t t, upi_steps_t *o);

/* a + b - c ... (upi.js: split on top-level + and -, each term spread over the lcm) */
static uint32_t upi_gcd(uint32_t a, uint32_t b)
{
    while (b) {
        uint32_t t = a % b;
        a = b, b = t;
    }
    return a;
}
typedef struct {
    int poly;                            /* a bare P(k,o): spread as a upi_polygon */
    uint32_t k;
    int32_t off;
    uint32_t len;
    upi_steps_t st;
} upi_term_t;
static upi_term_t upi_terms[8];
static int upi_is_poly(upi_span_t t, uint32_t *k, int32_t *off, uint32_t *x, int *has_x)
{
    upi_rd_t r = {t.p, t.p + t.n};
    *has_x = 0, *x = 1;
    if (!upi_rd_ch(&r, 'p') || !upi_rd_ch(&r, '(') || !upi_rd_uint(&r, k) || !upi_rd_ch(&r, ',') || !upi_rd_int(&r, off))
        return 0;
    if (upi_rd_ch(&r, ',')) {
        if (!upi_rd_uint(&r, x))
            return 0;
        *has_x = 1;
    }
    return upi_rd_ch(&r, ')') && upi_rd_end(&r);
}
static int upi_all_digits(upi_span_t t)
{
    uint32_t i;
    t = upi_trim(t);
    if (!t.n)
        return 0;
    for (i = 0; i < t.n; i++)
        if (!upi_is_digit(t.p[i]))
            return 0;
    return 1;
}
static int upi_combine(upi_span_t t, upi_steps_t *o, int *handled)
{
    uint32_t i, nt = 0, depth = 0, L = 1, j;
    char ops[8];
    upi_span_t sp[8];
    const char *cur = t.p;
    int every_poly_add = 1;
    char op = '+';
    *handled = 0;
    for (i = 0; i < t.n; i++) {
        char c = t.p[i];
        if (c == '(')
            depth++;
        else if (c == ')' && depth)
            depth--;
        if (!depth && (c == '+' || c == '-')) {
            upi_span_t s = upi_trim((upi_span_t){cur, (uint32_t)(t.p + i - cur)});
            if (s.n) {
                if (nt >= 8u)
                    return -1;
                ops[nt] = op, sp[nt++] = s;
                cur = t.p + i + 1, op = c;
            }
        }
    }
    {
        upi_span_t s = upi_trim((upi_span_t){cur, (uint32_t)(t.p + t.n - cur)});
        if (s.n) {
            if (nt >= 8u)
                return -1;
            ops[nt] = op, sp[nt++] = s;
        }
    }
    if (nt < 2u)
        return 0;
    for (i = 0; i < nt; i++)
        if (upi_all_digits(sp[i]))
            return 0;                    /* (E(3,8)+2: a progressive offset, not a combination: not here) */
    *handled = 1;
    for (i = 0; i < nt; i++) {
        uint32_t k, x;
        int32_t off;
        int hx;
        if (!upi_is_poly(sp[i], &k, &off, &x, &hx) || ops[i] != '+')
            every_poly_add = 0;
    }
    if (every_poly_add) {                /* polygons joined by +: each over the lcm of k*x */
        for (i = 0; i < nt; i++) {
            uint32_t k, x;
            int32_t off;
            int hx;
            upi_is_poly(sp[i], &k, &off, &x, &hx);
            if (!k || !x)
                return -1;
            L = L / upi_gcd(L, k * x) * (k * x);
            if (L > UPI_MAX)
                return -1;
            upi_terms[i].k = k, upi_terms[i].off = off;
        }
        o->n = L;
        mvane_zero(o->s, L);
        for (i = 0; i < nt; i++) {
            upi_steps_t p;
            upi_polygon(upi_terms[i].k, (uint32_t)(((upi_terms[i].off % (int32_t)L) + (int32_t)L) % (int32_t)L), L, &p);
            for (j = 0; j < L; j++)
                o->s[j] |= p.s[j];
        }
        return 1;
    }
    for (i = 0; i < nt; i++) {           /* each a shape over one shared cycle */
        uint32_t k, x;
        int32_t off;
        int hx;
        upi_term_t *tm = &upi_terms[i];
        if (upi_is_poly(sp[i], &k, &off, &x, &hx) && !hx) {
            tm->poly = 1, tm->k = k, tm->off = off, tm->len = k;
            if (!k)
                return -1;
        } else {
            tm->poly = 0;
            if (upi_parse_term(sp[i], &tm->st) != 0)
                return -1;
            tm->len = tm->st.n ? tm->st.n : 1u;
        }
        L = L / upi_gcd(L, tm->len) * tm->len;
        if (L > UPI_MAX)
            return -1;
    }
    for (i = 0; i < nt; i++) {
        upi_steps_t p;
        upi_term_t *tm = &upi_terms[i];
        if (tm->poly)
            upi_polygon(tm->k, (uint32_t)(((tm->off % (int32_t)L) + (int32_t)L) % (int32_t)L), L, &p);
        else {
            p.n = L;
            mvane_zero(p.s, L);
            for (j = 0; j < tm->st.n; j++)
                if (tm->st.s[j])
                    p.s[(j * L + tm->st.n / 2u) / tm->st.n % L] = 1;   /* round(j * L / n): L a multiple of n, exact */
        }
        if (!i) {
            mvane_copy(o, &p, (unsigned)sizeof p);
            continue;
        }
        for (j = 0; j < L; j++)
            o->s[j] = ops[i] == '+' ? (o->s[j] | p.s[j]) : (uint8_t)(o->s[j] && !p.s[j]);
    }
    return 1;
}

/* one pattern, without the accent prefix (upi.js parseUPI's body, in its order) */
static int upi_parse_term(upi_span_t t, upi_steps_t *o)
{
    static const struct {
        const char *name, *upi;
    } SH[] = {{"tri", "P(3,0)"}, {"pent", "P(5,0)"}, {"hex", "P(6,0)"}, {"hept", "P(7,0)"}, {"oct", "P(8,0)"},
              {"tresillo", "E(3,8)"}, {"cinquillo", "E(5,8)"}};
    uint32_t i, k, n, x;
    int32_t v;
    int handled, hx;
    upi_rd_t r;
    t = upi_trim(t);
    o->n = 0;
    if (!t.n)
        return -1;
    for (i = 0; i < t.n; i++)
        if (t.p[i] == ';' || t.p[i] == '{')
            return -1;                   /* (;N quantization: not here; an accent prefix inside: not a term) */
    if (t.n >= 3u && (upi_lower(t.p[t.n - 1u]) == ')')) {
        for (i = 0; i + 2u < t.n; i++)
            if ((upi_lower(t.p[i]) == 'l' && upi_lower(t.p[i + 1u]) == 's' && t.p[i + 2u] == '(')
                || (upi_lower(t.p[i]) == 'p' && upi_lower(t.p[i + 1u]) == 'd' && t.p[i + 2u] == '('))
                return -1;               /* (LS(), PD(): durations and microtiming, not here) */
    }
    for (i = 0; i < sizeof SH / sizeof SH[0]; i++)
        if (upi_eq_ci(t, SH[i].name)) {
            t.p = SH[i].upi, t.n = upi_strlen(SH[i].upi);
            break;
        }
    r.p = t.p, r.e = t.p + t.n;
    /* A(2,2,3) */
    if (upi_rd_ch(&r, 'a') && upi_rd_ch(&r, '(')) {
        uint32_t g;
        o->n = 0;
        do {
            if (!upi_rd_uint(&r, &g) || g < 1u)
                return -1;
            if (!upi_morse_emit(o, g))
                return -1;
        } while (upi_rd_ch(&r, ','));
        if (upi_rd_ch(&r, ')') && upi_rd_end(&r))
            return 0;
        return -1;
    }
    /* Morse: D:s,l or L:s,l first; then M:..., dots and dashes only, or a word */
    {
        upi_span_t body = t;
        uint32_t sl = 1, ll = 2, has_dm = 0, dots = 0, other = 0, word = 1;
        r.p = t.p, r.e = t.p + t.n;
        if ((upi_rd_ch(&r, 'd') || (r.p = t.p, upi_rd_ch(&r, 'l'))) && upi_rd_ch(&r, ':')) {
            if (upi_rd_uint(&r, &sl) && upi_rd_ch(&r, ',') && upi_rd_uint(&r, &ll)) {
                has_dm = 1;
                sl = sl < 1u ? 1u : sl, ll = ll < 1u ? 1u : ll;
                body = upi_trim((upi_span_t){r.p, (uint32_t)(t.p + t.n - r.p)});
            }
        }
        if (body.n >= 2u && upi_lower(body.p[0]) == 'm' && body.p[1] == ':') {
            if (upi_morse((upi_span_t){body.p + 2, body.n - 2u}, sl, ll, o) && o->n)
                return 0;
            if (!o->n)
                goto not_morse;
            return -1;
        }
        for (i = 0; i < body.n; i++) {
            char c = body.p[i];
            if (c == '.' || c == '-')
                dots = 1;
            else if (!upi_is_space(c))
                other = 1;
            if (!(upi_lower(c) >= 'a' && upi_lower(c) <= 'z'))
                word = 0;
        }
        if ((dots && !other) || (word && body.n)) {
            if (!upi_morse(body, sl, ll, o))
                return -1;
            if (o->n)
                return 0;
        }
        (void)has_dm;
    }
not_morse:
    /* a + b - c */
    for (i = 0; i < t.n; i++)
        if (t.p[i] == '+' || t.p[i] == '-')
            break;
    if (i < t.n) {
        int c = upi_combine(t, o, &handled);
        if (c < 0)
            return -1;
        if (handled)
            return 0;
    }
    r.p = t.p, r.e = t.p + t.n;
    /* E(k,n) E(k,n,r) */
    if (upi_rd_ch(&r, 'e') && upi_rd_ch(&r, '(') && upi_rd_uint(&r, &k) && upi_rd_ch(&r, ',') && upi_rd_uint(&r, &n)) {
        v = 0;
        if (upi_rd_ch(&r, ',') && !upi_rd_int(&r, &v))
            return -1;
        if (!upi_rd_ch(&r, ')') || !upi_rd_end(&r) || n < 1u || n > UPI_MAX)
            return -1;
        upi_euclid(k, n, v, o);
        return 0;
    }
    /* P(k,o) P(k,o,x) */
    if (upi_is_poly(t, &k, &v, &x, &hx)) {
        n = k * x;
        if (n < 1u || n > UPI_MAX)
            return -1;
        upi_polygon(k, (uint32_t)(((v % (int32_t)n) + (int32_t)n) % (int32_t)n), n, o);
        return 0;
    }
    r.p = t.p, r.e = t.p + t.n;
    /* D(k,n): the complement of E(n-k,n) */
    if (upi_rd_ch(&r, 'd') && upi_rd_ch(&r, '(') && upi_rd_uint(&r, &k) && upi_rd_ch(&r, ',') && upi_rd_uint(&r, &n) && upi_rd_ch(&r, ')')
        && upi_rd_end(&r)) {
        if (n < 1u || n > UPI_MAX)
            return -1;
        upi_euclid(n >= k ? n - k : 0u, n, 0, o);
        for (i = 0; i < n; i++)
            o->s[i] = (uint8_t)!o->s[i];
        return 0;
    }
    /* 0x94 o44 d73, each with :w */
    if (t.n >= 2u && (t.p[0] == '0' && upi_lower(t.p[1]) == 'x')) {
        uint32_t nd = 0, w;
        o->n = 0;
        for (i = 2; i < t.n && t.p[i] != ':'; i++, nd++)
            if (upi_digit_val(t.p[i], 16) < 0)
                return -1;
        if (!nd)
            return -1;
        w = nd * 4u;
        if (i < t.n) {
            r.p = t.p + i + 1, r.e = t.p + t.n;
            if (!upi_rd_uint(&r, &w) || !upi_rd_end(&r))
                return -1;
        }
        if (w < 1u || w > UPI_MAX)
            return -1;
        o->n = w;
        mvane_zero(o->s, w);
        for (i = 0; i < nd; i++) {        /* digit i (leftmost first) holds steps 4i..4i+3, its low bit first */
            uint32_t d = (uint32_t)upi_digit_val(t.p[2u + i], 16), b;
            for (b = 0; b < 4u; b++)
                if (4u * i + b < w)
                    o->s[4u * i + b] = (uint8_t)(d >> b & 1u);
        }
        return 0;
    }
    if (t.n >= 2u && upi_lower(t.p[0]) == 'o' && upi_digit_val(t.p[1], 8) >= 0) {
        uint32_t nd = 0, w;
        for (i = 1; i < t.n && t.p[i] != ':'; i++, nd++)
            if (upi_digit_val(t.p[i], 8) < 0)
                return -1;
        w = nd * 3u;
        if (i < t.n) {
            r.p = t.p + i + 1, r.e = t.p + t.n;
            if (!upi_rd_uint(&r, &w) || !upi_rd_end(&r))
                return -1;
        }
        if (w < 1u || w > UPI_MAX)
            return -1;
        o->n = w;
        mvane_zero(o->s, w);
        for (i = 0; i < nd; i++) {
            uint32_t d = (uint32_t)upi_digit_val(t.p[1u + i], 8), b;
            for (b = 0; b < 3u; b++)
                if (3u * i + b < w)
                    o->s[3u * i + b] = (uint8_t)(d >> b & 1u);
        }
        return 0;
    }
    if (t.n >= 2u && upi_lower(t.p[0]) == 'd' && upi_is_digit(t.p[1])) {
        uint64_t val = 0;
        uint32_t w = 0, bits = 0;
        for (i = 1; i < t.n && upi_is_digit(t.p[i]); i++) {
            if (val > (UINT64_MAX - 9u) / 10u)
                return -1;
            val = val * 10u + (uint64_t)(t.p[i] - '0');
        }
        if (i < t.n) {
            if (t.p[i] != ':')
                return -1;
            r.p = t.p + i + 1, r.e = t.p + t.n;
            if (!upi_rd_uint(&r, &w) || !upi_rd_end(&r))
                return -1;
        } else {
            uint64_t q = val;
            while (q)
                bits++, q >>= 1;
            w = bits ? bits : 1u;
        }
        if (w < 1u || w > UPI_MAX)
            return -1;
        o->n = w;
        for (i = 0; i < w; i++)
            o->s[i] = (uint8_t)(val >> i & 1u);
        return 0;
    }
    /* [0,3,6]:8 */
    if (t.p[0] == '[') {
        uint32_t idx[UPI_MAX], ni = 0, mx = 0, len;
        r.p = t.p + 1, r.e = t.p + t.n;
        upi_rd_ws(&r);
        if (!upi_rd_ch(&r, ']')) {
            do {
                if (!upi_rd_uint(&r, &idx[ni]))
                    return -1;
                if (idx[ni] + 1u > mx)
                    mx = idx[ni] + 1u;
                if (++ni >= UPI_MAX)
                    return -1;
            } while (upi_rd_ch(&r, ','));
            if (!upi_rd_ch(&r, ']'))
                return -1;
        }
        len = ni ? mx : 16u;             /* (an empty list: the JS's ctx.n, 16) */
        if (upi_rd_ch(&r, ':') && !upi_rd_uint(&r, &len))
            return -1;
        if (!upi_rd_end(&r) || len < 1u || len > UPI_MAX)
            return -1;
        o->n = len;
        mvane_zero(o->s, len);
        for (i = 0; i < ni; i++)
            if (idx[i] < len)
                o->s[idx[i]] = 1;
        return 0;
    }
    /* 10010010, b10010010 */
    i = (upi_lower(t.p[0]) == 'b') ? 1u : 0u;
    if (i < t.n) {
        uint32_t j;
        for (j = i; j < t.n; j++)
            if (t.p[j] != '0' && t.p[j] != '1')
                return -1;
        if (t.n - i > UPI_MAX)
            return -1;
        o->n = t.n - i;
        for (j = i; j < t.n; j++)
            o->s[j - i] = (uint8_t)(t.p[j] == '1');
        return 0;
    }
    return -1;
}

int upi_parse(const char *text, upi_pattern *p)
{
    upi_span_t t = {text ? text : "", text ? upi_strlen(text) : 0u};
    upi_steps_t st;
    uint32_t i, an = 0;
    uint32_t acc = 0;
    mvane_zero(p, sizeof *p);
    p->n = 1;
    t = upi_trim(t);
    if (t.n && t.p[0] == '{') {          /* {1010}: the accents, per onset; anything but 0 and 1 ignored */
        for (i = 1; i < t.n && t.p[i] != '}'; i++)
            if (t.p[i] == '0' || t.p[i] == '1') {
                if (an >= UPI_ACC_MAX)
                    return -1;
                acc |= (uint32_t)(t.p[i] == '1') << an++;
            }
        if (i >= t.n)
            return -1;
        t.p += i + 1u, t.n -= i + 1u;
    }
    if (upi_parse_term(t, &st) != 0 || st.n < 1u || st.n > UPI_MAX)
        return -1;
    p->n = (uint8_t)st.n;
    for (i = 0; i < st.n; i++)
        if (st.s[i])
            p->on |= (uint64_t)1u << i;
    p->acc = acc, p->acc_n = (uint8_t)an;
    return 0;
}

uint32_t upi_onsets(const upi_pattern *p)
{
    uint32_t i, c = 0;
    for (i = 0; i < p->n; i++)
        c += (uint32_t)(p->on >> i & 1u);
    return c;
}

uint32_t upi_ioi(const upi_pattern *p, uint32_t step)
{
    uint32_t d;
    for (d = 1; d < p->n; d++)
        if (p->on >> ((step + d) % p->n) & 1u)
            return d;
    return p->n;
}

/* ── ONSETS and ROTATE (rhythm.js barlowTransform's dilute and concentrate, with their defaults; upi.js rotate) ── */
static uint32_t upi_rank(uint32_t n, uint32_t i) { return UPI_BARLOW_RANK[n * (n - 1u) / 2u + i]; }
void upi_transform(upi_pattern *p, uint32_t onsets, uint32_t rotate)
{
    uint32_t n = p->n, cur = upi_onsets(p), i, j, m = 0;
    uint8_t pos[UPI_MAX];
    if (!n)
        return;
    if (onsets && onsets != cur) {
        int fill = onsets > cur;
        for (i = 0; i < n; i++)          /* the onsets (thinning) or the rests (filling), in step order */
            if ((uint32_t)(p->on >> i & 1u) != (uint32_t)fill)
                pos[m++] = (uint8_t)i;
        for (i = 1; i < m; i++) {        /* a stable insertion sort, as the JS's sort (stable) */
            uint8_t v = pos[i];
            for (j = i; j > 0; j--) {
                uint32_t a = pos[j - 1u], b = v;
                int after;               /* a after b? */
                if (fill)                /* the strongest first */
                    after = upi_rank(n, a) < upi_rank(n, b);
                else if ((a == 0u) != (b == 0u))   /* thinning: the downbeat last */
                    after = a == 0u;
                else                     /* the weakest first */
                    after = upi_rank(n, a) > upi_rank(n, b);
                if (!after)
                    break;
                pos[j] = pos[j - 1u];
            }
            pos[j] = v;
        }
        for (i = 0, j = fill ? onsets - cur : cur - onsets; i < m && i < j; i++)
            p->on = fill ? p->on | (uint64_t)1u << pos[i] : p->on & ~((uint64_t)1u << pos[i]);
    }
    rotate %= n;
    if (rotate) {
        uint64_t mask = n == 64u ? ~(uint64_t)0 : ((uint64_t)1u << n) - 1u;
        p->on = ((p->on << rotate) | (p->on >> (n - rotate))) & mask;
    }
}

