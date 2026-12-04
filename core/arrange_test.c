/* SPDX-License-Identifier: GPL-3.0-only */
/* core/arrange.c against the suite's engine (core/arrange_vectors.h, from tools/gen_arrange_vectors.mjs).
 *
 * Per phrase: every note's candidates (the same, in the same order, each costing the same), the chosen path, its
 * cost and feature totals, each note's runner-up and what decided against it, and (for some) the three versions and
 * the weights after learning from a pick among them.
 *
 * The suite sums costs in doubles, this in floats. Where the two choose different paths, the test passes only if
 * the suite's path costs the same as ours under our own arithmetic (a tie, broken by rounding): it counts and prints
 * those, so a real difference can't hide among them. */
#include <stdio.h>
#include <string.h>
#include "arrange.h"
#include "arrange_vectors.h"

static int fails, ties;
static float fabsf_(float x) { return x < 0.0f ? -x : x; }
static int close_to(float a, float b, float tol)
{
    float m = fabsf_(b) > 1.0f ? fabsf_(b) : 1.0f;
    return fabsf_(a - b) <= tol * m;
}
static int same5(const int8_t *a, const int8_t *b) { return memcmp(a, b, 5) == 0; }
static void p5(const int8_t *n)
{
    printf("[%d %d %d %d %d]", n[0], n[1], n[2], n[3], n[4]);
}
#define FAIL(...) do { printf("FAIL %s: ", c->name); printf(__VA_ARGS__); printf("\n"); fails++; } while (0)

static arr_scratch S;
static arr_result R, V[3];

static void check_case(const av_case *c)
{
    arr_options o;
    float w[ARR_NFEAT], want[ARR_NFEAT];
    uint8_t tspath[ARR_MAX_NOTES];
    unsigned i, k, same_path = 1, cands_ok = 1;
    int rc;
    memset(&o, 0, sizeof o);
    o.section = c->section;
    o.exclude = c->exclude;
    o.no_anticipation = c->no_anticipation;
    o.no_fit_lead = c->no_fit_lead;
    o.quartal_perfect_only = c->quartal_perfect_only;
    rc = arr_arrange(&AV_MELODY[c->mel0], c->nmel, &AV_FRAMES[c->frame0], c->nframes, &o, &S, &R);
    if (rc != ARR_OK) {
        FAIL("arr_arrange returned %d", rc);
        return;
    }
    if (R.n != c->nnotes || R.shift != c->shift || R.truncated) {
        FAIL("%u notes, shift %d, truncated %u; the suite: %u notes, shift %d", R.n, R.shift, R.truncated, c->nnotes,
             c->shift);
        return;
    }
    /* the candidates: the same notes, techniques and costs, in the suite's order */
    for (i = 0, k = c->cand0; i < R.n; i++) {
        unsigned j, n = S.count[i];   /* taken from ours: a count that differs shows as a mismatch or in the total */
        for (j = 0; j < n; j++) {
            const av_cand *x = &AV_CANDS[k + j];
            const arr_cand *y = &S.cand[i][j];
            if (!same5(x->notes, y->notes) || x->tech != y->tech) {
                printf("FAIL %s: note %u candidate %u: ", c->name, i, j);
                p5(y->notes);
                printf(" %s, the suite ", ARR_TECH_NAMES[y->tech]);
                p5(x->notes);
                printf(" %s\n", ARR_TECH_NAMES[x->tech]);
                fails++;
                cands_ok = 0;
                break;
            }
            if (!close_to(y->node, x->cost, 1e-4f)) {
                FAIL("note %u candidate %u (%s) costs %.6f, the suite %.6f", i, j, ARR_TECH_NAMES[y->tech],
                     (double)y->node, (double)x->cost);
                cands_ok = 0;
            }
        }
        k += n;
        if (!cands_ok)
            return;
    }
    {   /* the totals: the C side must not have more or fewer candidates overall */
        unsigned next = (unsigned)(c + 1 < AV_CASES + sizeof AV_CASES / sizeof AV_CASES[0] ? c[1].cand0
                                                                                          : sizeof AV_CANDS / sizeof AV_CANDS[0]);
        if (k != next) {
            FAIL("%u candidates in all, the suite %u", k - c->cand0, next - c->cand0);
            return;
        }
    }
    /* the path */
    for (i = 0; i < R.n; i++) {
        const av_note *e = &AV_NOTES[c->note0 + i];
        tspath[i] = e->index;
        if (!same5(R.note[i].pitch, e->pitch) || R.note[i].tech != e->tech)
            same_path = 0;
    }
    arr_default_weights(w);
    if (!same_path) {
        float ours = arr_path_cost(&S, c->section, w, tspath, R.n), mine;
        uint8_t cpath[ARR_MAX_NOTES];
        for (i = 0; i < R.n; i++)
            for (k = 0; k < S.count[i]; k++)
                if (same5(S.cand[i][k].notes, R.note[i].pitch))
                    cpath[i] = (uint8_t)k;
        mine = arr_path_cost(&S, c->section, w, cpath, R.n);
        if (!close_to(ours, mine, 1e-5f)) {
            FAIL("a different path: ours costs %.6f, the suite's %.6f (under our arithmetic)", (double)mine,
                 (double)ours);
            return;
        }
        printf("tie  %s: a different path of the same cost (%.6f)\n", c->name, (double)mine);
        ties++;
    }
    if (!close_to(R.cost, c->cost, 1e-4f))
        FAIL("cost %.6f, the suite %.6f", (double)R.cost, (double)c->cost);
    if (same_path) {
        memset(want, 0, sizeof want);
        for (i = 0; i < c->nfeat; i++)
            want[AV_FEATS[c->feat0 + i].f] = AV_FEATS[c->feat0 + i].v;
        for (k = 0; k < ARR_NFEAT; k++)
            if (!close_to(R.features[k], want[k], 1e-4f)) {
                char name[32];
                arr_feature_name(k, name);
                FAIL("feature %s totals %.6f, the suite %.6f", name, (double)R.features[k], (double)want[k]);
            }
        for (i = 0; i < R.n; i++) {     /* runner-up and what decided */
            const av_note *e = &AV_NOTES[c->note0 + i];
            const arr_voiced *v = &R.note[i];
            if (v->runner_tech != e->runner_tech || !same5(v->runner_pitch, e->runner)) {
                if (close_to(v->margin, e->margin, 1e-4f)) {
                    printf("tie  %s: note %u, another runner-up of the same margin\n", c->name, i);
                    ties++;
                    continue;
                }
                FAIL("note %u runner-up %s, the suite's %s (margins %.6f, %.6f)", i,
                     v->runner_tech < ARR_NTECH ? ARR_TECH_NAMES[v->runner_tech] : "none",
                     e->runner_tech < ARR_NTECH ? ARR_TECH_NAMES[e->runner_tech] : "none", (double)v->margin,
                     (double)e->margin);
                continue;
            }
            if (e->runner_tech < ARR_NTECH && !close_to(v->margin, e->margin, 1e-4f))
                FAIL("note %u margin %.6f, the suite %.6f", i, (double)v->margin, (double)e->margin);
            if (v->decided != e->decided) {
                char a[32] = "a tie", b[32] = "a tie";
                if (v->decided >= 0)
                    arr_feature_name((unsigned)v->decided, a);
                if (e->decided >= 0)
                    arr_feature_name((unsigned)e->decided, b);
                if (close_to(v->decided_by, e->decided_by, 1e-4f)) {
                    printf("tie  %s: note %u, decided by %s here, %s there, each counting %.6f\n", c->name, i, a, b,
                           (double)e->decided_by);
                    ties++;
                } else
                    FAIL("note %u decided by %s, the suite %s (%.6f)", i, a, b, (double)e->decided_by);
            }
        }
    }
    /* versions, and learning from a pick */
    if (c->nversions) {
        uint8_t lean[3];
        unsigned nv = arr_versions(&AV_MELODY[c->mel0], c->nmel, &AV_FRAMES[c->frame0], c->nframes, &o, 3, c->seed,
                                   &S, V, lean);
        if (nv != c->nversions) {
            FAIL("%u versions, the suite %u", nv, c->nversions);
            return;
        }
        for (k = 0; k < nv; k++) {
            const av_version *e = &AV_VERSIONS[c->version0 + k];
            if (lean[k] != e->lean) {
                FAIL("version %u leans toward %s, the suite's toward %s", k,
                     lean[k] < ARR_NTECH ? ARR_TECH_NAMES[lean[k]] : "-", e->lean < ARR_NTECH ? ARR_TECH_NAMES[e->lean] : "-");
                return;
            }
            for (i = 0; i < V[k].n; i++)
                if (!same5(V[k].note[i].pitch, e->pitch[i]))
                    break;
            if (i < V[k].n) {
                if (close_to(V[k].cost, e->cost, 1e-4f)) {
                    printf("tie  %s: version %u, another path of the same cost\n", c->name, k);
                    ties++;
                } else {
                    FAIL("version %u differs at note %u (cost %.6f, the suite %.6f)", k, i, (double)V[k].cost,
                         (double)e->cost);
                    return;
                }
            }
        }
        if (c->learned >= 0) {
            const av_learned *e = &AV_LEARNED[c->learned];
            const float *rej[2];
            unsigned nr = 0;
            for (k = 0; k < nv; k++)
                if (k != e->pick)
                    rej[nr++] = V[k].features;
            arr_default_weights(w);
            arr_learn(w, V[e->pick].features, rej, nr, 0.15f);
            for (k = 0; k < ARR_NFEAT; k++)
                if (!close_to(w[k], e->w[k], 1e-4f)) {
                    char name[32];
                    arr_feature_name(k, name);
                    FAIL("learned %s = %.6f, the suite %.6f", name, (double)w[k], (double)e->w[k]);
                }
        }
    }
}

static void check_names(void)
{
    char buf[32];
    unsigned f;
    const av_case *c = &AV_CASES[0];
    for (f = 0; f < ARR_NFEAT; f++) {
        arr_feature_name(f, buf);
        if (arr_feature_index(buf) != (int)f)
            FAIL("feature %u (%s) does not name itself", f, buf);
    }
    arr_feature_name(ARR_F_TECH + 3 * ARR_T_APP_DIMINISHED + 2, buf);
    if (strcmp(buf, "tech:approach-diminished@long") != 0)
        FAIL("feature name %s", buf);
    if (arr_feature_index("tech:nope@mid") != -1 || arr_feature_index("motion") != ARR_F_MOTION)
        FAIL("arr_feature_index");
}

int main(void)
{
    unsigned i, n = sizeof AV_CASES / sizeof AV_CASES[0];
    check_names();
    for (i = 0; i < n; i++)
        check_case(&AV_CASES[i]);
    printf("arrange: %u phrases, %d ties broken differently, %d failures (scratch %u bytes, result %u bytes)\n", n, ties,
           fails, (unsigned)sizeof S, (unsigned)sizeof R);
    return fails != 0;
}
