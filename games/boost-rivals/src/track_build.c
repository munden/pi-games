/* track_build.c - builds the strands of the loaded location from its definition (WTrackDef): geometry, elevation, banking, the road
 * profile of every metre, branches, junction cross streets, route variants (ranges, links), reversal, the dense segment tables.
 *
 * Pipeline (all at load, never per frame):
 *   1. a dense polyline of the spine: closed B-spline polygon (legacy) or turtle path; the loop is rotated so s = 0 is the start line,
 *      optionally cut to a route range (and closed by a connector curve);
 *   2. 1 m samples (n = 24 m segments * 24), tangents, curvature, bank, elevation (periodic Hermite knots in s);
 *   3. features, terrain sides, profile sections -> the cross-section of every sample (lanes, median, edges, walls);
 *   4. branches (offset curves from the spine's right edge), junctions (cross streets), crossings (decks);
 *   5. optional reversal of the whole thing at sample level (so everything downstream sees an ordinary forward track);
 *   6. segment tables, spatial grid.
 */
#include "track_priv.h"

#include <stdio.h>

TStrand ST[TS_MAX];
int NST;
const WTrackDef *TD;
int T_reverse;
int NSEGS;
int *SEG_STR, *SEG_K0;
TJunc JN[4];
int NJN;
WProfile *PROFS;
int NPROF;
Feat feats[64];
int nfeats;
BR_TrackRules rules;
OvT OVT[48];
int NOV;
float g_start_s, g_finish_s = -1.0f;

static int g_route_off;                     /* spine s of the route's first sample (route range) */
static float g_route_len;                   /* length of the range in spine s, 0 for the whole loop */
static float g_full = 1.0f;                 /* length of the full source loop in spine s */
static int g_route_kind;
static int g_valid_flags;
static float g_lead, g_run;
float trk_route_off(void) { return (float)g_route_off; }
float trk_route_len(void) { return g_route_len; }
/* spine s of the source definition -> s along the route (may be < 0 or > the route length when it lies outside the range; wraps round the source loop) */
float trk_route_rel(float s)
{
    if (g_route_len <= 0.0f || g_route_len >= g_full) return s - (float)g_route_off;
    float lo = -0.5f * (g_full - g_route_len), r = s - (float)g_route_off - lo;
    r -= floorf(r / g_full) * g_full;
    return r + lo;
}
static int g_route_idx;

static inline float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static inline float wrap_pi(float a) { while (a > PG_PI) a -= PG_TAU; while (a < -PG_PI) a += PG_TAU; return a; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

float trk_edge_default_sh(int e)
{
    switch (e) {
    case EDGE_JERSEY: return 1.6f;
    case EDGE_KERB: return 3.0f;
    case EDGE_WALL: return 1.2f;
    case EDGE_CLIFF: return 1.2f;
    case EDGE_OPEN: return 12.0f;
    case EDGE_WATER: return 3.4f;
    default: return 2.4f;
    }
}

/* ================================================================ dense polylines */
typedef struct { float *x, *z, *cum; int n; float total; } Poly;

static void poly_alloc(Poly *p, int n)
{
    p->x = malloc(sizeof(float) * (size_t)n); p->z = malloc(sizeof(float) * (size_t)n); p->cum = malloc(sizeof(float) * (size_t)n);
    if (!p->x || !p->z || !p->cum) pg_fatal("track: out of memory (polyline %d)", n);
    p->n = n; p->total = 0;
}
static void poly_free(Poly *p) { free(p->x); free(p->z); free(p->cum); memset(p, 0, sizeof *p); }
static void poly_cum(Poly *p)
{
    p->cum[0] = 0;
    for (int j = 1; j < p->n; j++) p->cum[j] = p->cum[j - 1] + hypotf(p->x[j] - p->x[j - 1], p->z[j] - p->z[j - 1]);
    p->total = p->cum[p->n - 1];
}

/* point at arclength a (clamped) */
static void poly_at(const Poly *p, float a, float *x, float *z)
{
    if (a <= 0) { *x = p->x[0]; *z = p->z[0]; return; }
    if (a >= p->total) { *x = p->x[p->n - 1]; *z = p->z[p->n - 1]; return; }
    int lo = 0, hi = p->n - 2;
    while (lo < hi) { int mid = (lo + hi + 1) / 2; if (p->cum[mid] <= a) lo = mid; else hi = mid - 1; }
    float seg = p->cum[lo + 1] - p->cum[lo], f = seg > 0 ? (a - p->cum[lo]) / seg : 0;
    *x = p->x[lo] + (p->x[lo + 1] - p->x[lo]) * f; *z = p->z[lo] + (p->z[lo + 1] - p->z[lo]) * f;
}

static void bspl(const WTrackDef *T, float u, float *x, float *y)
{
    int n = T->ncp;
    float fl = floorf(u); int i = (int)fl; float t = u - fl;
    int i0 = ((i - 1) % n + n) % n, i1 = ((i) % n + n) % n, i2 = ((i + 1) % n + n) % n, i3 = ((i + 2) % n + n) % n;
    float b0 = (1 - t) * (1 - t) * (1 - t) / 6.0f, b1 = (3 * t * t * t - 6 * t * t + 4) / 6.0f;
    float b2 = (-3 * t * t * t + 3 * t * t + 3 * t + 1) / 6.0f, b3 = t * t * t / 6.0f;
    *x = b0 * T->cp[i0][0] + b1 * T->cp[i1][0] + b2 * T->cp[i2][0] + b3 * T->cp[i3][0];
    *y = b0 * T->cp[i0][1] + b1 * T->cp[i1][1] + b2 * T->cp[i2][1] + b3 * T->cp[i3][1];
}

#define DPS 128
static void poly_from_cp(const WTrackDef *T, Poly *p)
{
    int nd = T->ncp * DPS;
    poly_alloc(p, nd + 1);
    for (int j = 0; j <= nd; j++) {
        float x, y;
        bspl(T, (float)j / (float)DPS, &x, &y);
        p->x[j] = x; p->z[j] = -y;
    }
    poly_cum(p);
}

/* turtle path: headings are degrees clockwise from north (x = east, z = -north); a closed loop is made exact by spreading the
 * heading residual over the whole length and the position residual with a smooth correction */
static float g_closure_pos, g_closure_hdg;
static void poly_from_path(const WTrackDef *T, Poly *p)
{
    const float STEP = 0.5f;
    int cap = 64;
    for (int i = 0; i < T->npath; i++) {
        if (T->path[i].op == TC_STRAIGHT) cap += (int)(T->path[i].a / STEP) + 2;
        else if (T->path[i].op == TC_ARC) cap += (int)(T->path[i].a * fabsf(T->path[i].b) * PG_PI / 180.0f / STEP) + 2;
    }
    poly_alloc(p, cap);
    float *hd = malloc(sizeof(float) * (size_t)cap);
    if (!hd) pg_fatal("track: out of memory (path)");
    int n = 0;
    float x = 0, z = 0, h = 0;                                    /* h in radians, clockwise from north */
    p->x[0] = 0; p->z[0] = 0; hd[0] = 0; n = 1;
    for (int i = 0; i < T->npath && T->path[i].op != TC_END; i++) {
        const TCmd *c = &T->path[i];
        float len = c->op == TC_STRAIGHT ? c->a : c->a * fabsf(c->b) * PG_PI / 180.0f;
        float turn = c->op == TC_ARC ? c->b * PG_PI / 180.0f : 0.0f;                   /* total turn, + right */
        if (len <= 0.01f) continue;
        int steps = (int)ceilf(len / STEP);
        float dl = len / (float)steps, dh = turn / (float)steps;
        for (int k = 0; k < steps && n < cap; k++) {
            float hm = h + dh * 0.5f;
            x += sinf(hm) * dl; z += -cosf(hm) * dl; h += dh;
            p->x[n] = x; p->z[n] = z; hd[n] = h; n++;
        }
    }
    p->n = n;
    poly_cum(p);
    if (T->nlegs > 0) { free(hd); return; }                 /* a chained route is open: no closure correction */
    float hres = wrap_pi(h);                                                              /* heading residual: a closed loop turns 0 or 2 pi */
    g_closure_hdg = hres * 180.0f / PG_PI;
    /* integrate again with the corrected heading */
    {
        float xx = 0, zz = 0, prev = 0;
        for (int j = 1; j < n; j++) {
            float u = p->cum[j] / p->total;
            float hj = hd[j] - hres * u, hp = j == 1 ? 0.0f : hd[j - 1] - hres * (p->cum[j - 1] / p->total);
            float dl = p->cum[j] - p->cum[j - 1], hm = 0.5f * (hj + hp);
            xx += sinf(hm) * dl; zz += -cosf(hm) * dl; prev = hj;
            p->x[j] = xx; p->z[j] = zz;
        }
        (void)prev;
    }
    float ex = p->x[n - 1], ez = p->z[n - 1];
    g_closure_pos = hypotf(ex, ez);
    for (int j = 1; j < n; j++) {                                                         /* pull the end onto the start */
        float u = p->cum[j] / p->total, w = smooth01(u);
        w = u * u * (3.0f - 2.0f * u);
        p->x[j] -= ex * w; p->z[j] -= ez * w;
    }
    p->x[n - 1] = 0; p->z[n - 1] = 0;
    free(hd);
    poly_cum(p);
}

/* sub-polyline from arclength a0 over length len (the source is a closed loop: wraps), into out */
static void poly_extract(const Poly *src, float a0, float len, Poly *out)
{
    int cap = src->n + 8;
    poly_alloc(out, cap);
    int n = 0;
    float x, z;
    a0 = fmodf(a0, src->total); if (a0 < 0) a0 += src->total;
    poly_at(src, a0, &x, &z); out->x[n] = x; out->z[n] = z; n++;
    float end = a0 + len;
    int j = 1;
    while (j < src->n && src->cum[j] <= a0) j++;
    for (int pass = 0; pass < 2 && n < cap - 2; pass++) {
        float base = pass * src->total;
        for (; j < src->n && n < cap - 2; j++) {
            float a = src->cum[j] + base;
            if (a >= end) break;
            out->x[n] = src->x[j]; out->z[n] = src->z[j]; n++;
        }
        if (src->cum[src->n - 1] + base >= end) break;
        j = 1;
    }
    float xe, ze;
    float ae = fmodf(end, src->total);
    int wraps = len >= src->total - 0.01f && g_route_kind != ROUTE_LINK;                  /* a whole closed loop ends where it began; a link chain is open */
    poly_at(src, wraps ? 0.0f : (g_route_kind == ROUTE_LINK ? fminf(end, src->total) : ae), &xe, &ze);
    if (wraps) { xe = out->x[0]; ze = out->z[0]; }
    out->x[n] = xe; out->z[n] = ze; n++;
    out->n = n;
    poly_cum(out);
}

/* append a smooth connector curve from the end pose of `p` back to its start pose (cubic Hermite) */
static void poly_close_connector(Poly *p, float want_len)
{
    int n = p->n;
    int back = n >= 6 ? 5 : 1;
    float tx0 = p->x[n - 1] - p->x[n - 1 - back], tz0 = p->z[n - 1] - p->z[n - 1 - back], l0 = hypotf(tx0, tz0); if (l0 < 1e-3f) l0 = 1;
    tx0 /= l0; tz0 /= l0;
    float tx1 = p->x[back] - p->x[0], tz1 = p->z[back] - p->z[0], l1 = hypotf(tx1, tz1); if (l1 < 1e-3f) l1 = 1;
    tx1 /= l1; tz1 /= l1;
    float chord = hypotf(p->x[0] - p->x[n - 1], p->z[0] - p->z[n - 1]);
    float M = fmaxf(want_len > 0 ? want_len * 0.5f : 0.0f, fmaxf(50.0f, 1.2f * chord));
    int steps = 160;
    Poly q; poly_alloc(&q, n + steps + 2);
    memcpy(q.x, p->x, sizeof(float) * (size_t)n); memcpy(q.z, p->z, sizeof(float) * (size_t)n);
    int m = n;
    float x0 = p->x[n - 1], z0 = p->z[n - 1], x1 = p->x[0], z1 = p->z[0];
    for (int k = 1; k <= steps; k++) {
        float t = (float)k / (float)steps, t2 = t * t, t3 = t2 * t;
        float h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t, h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
        q.x[m] = h00 * x0 + h10 * M * tx0 + h01 * x1 + h11 * M * tx1;
        q.z[m] = h00 * z0 + h10 * M * tz0 + h01 * z1 + h11 * M * tz1;
        m++;
    }
    q.x[m - 1] = x1; q.z[m - 1] = z1;
    q.n = m;
    poly_cum(&q);
    poly_free(p); *p = q;
}

/* ================================================================ strands */
static void st_alloc(TStrand *st, int kind, int nseg, int closed)
{
    memset(st, 0, sizeof *st);
    st->kind = kind; st->closed = closed;
    st->nseg = nseg;
    st->n = nseg * (int)BR_SEG_LEN;
    st->S = calloc((size_t)st->n + 2, sizeof(Smp));
    if (!st->S) pg_fatal("track: out of memory (strand %d)", st->n);
}

const TStrand *trk_strand(int i) { return &ST[i < 0 ? 0 : i >= NST ? NST - 1 : i]; }

static inline const Smp *smp_c(const TStrand *st, int k)
{
    if (st->closed) { k %= st->n; if (k < 0) k += st->n; }
    else { if (k < 0) k = 0; if (k > st->n) k = st->n; }
    return &st->S[k];
}

void trk_samples_at(const TStrand *st, float local, const Smp **a, const Smp **b, float *f)
{
    if (st->closed) {
        float L = (float)st->n;
        if (!isfinite(local)) local = 0;
        local = fmodf(local, L); if (local < 0) local += L;
        int k = (int)local; if (k >= st->n) k = st->n - 1;
        *a = &st->S[k]; *b = &st->S[(k + 1) % st->n]; *f = local - (float)k;
    } else {
        if (!isfinite(local) || local < 0) local = 0;
        if (local > (float)st->n) local = (float)st->n;
        int k = (int)local; if (k >= st->n) k = st->n - 1;
        *a = &st->S[k]; *b = &st->S[k + 1]; *f = local - (float)k;
    }
}

/* ---------------------------------------------------------------- geometry of one strand from a sampled polyline */
static void sample_poly(TStrand *st, const Poly *p)
{
    int n = st->n, cnt = st->closed ? n : n + 1;
    st->ds = p->total / (float)n;
    for (int k = 0; k < cnt; k++) {
        float x, z;
        poly_at(p, (float)k * st->ds, &x, &z);
        st->S[k].x = x; st->S[k].z = z;
    }
}

static void geom_finish(TStrand *st, float gain, float maxb)
{
    int n = st->n, cnt = st->closed ? n : n + 1;
    float *ang = malloc(sizeof(float) * (size_t)cnt * 2), *cv;
    if (!ang) pg_fatal("track: out of memory (geometry)");
    cv = ang + cnt;
    for (int k = 0; k < cnt; k++) {
        const Smp *a = smp_c(st, k - 1), *b = smp_c(st, k + 1);
        float tx = b->x - a->x, tz = b->z - a->z, l = hypotf(tx, tz);
        if (l < 1e-6f) { tx = 0; tz = -1; l = 1; }
        st->S[k].tx = tx / l; st->S[k].tz = tz / l;
        ang[k] = atan2f(st->S[k].tx, -st->S[k].tz);
    }
    for (int k = 0; k < cnt; k++) {
        int a = k - 1, b = k + 1;
        if (!st->closed) { if (a < 0) a = 0; if (b > cnt - 1) b = cnt - 1; }
        else { a = (a + n) % n; b = b % n; }
        float span = (!st->closed && (b - a) < 2) ? (float)(b - a) * st->ds : 2.0f * st->ds;
        cv[k] = span > 0 ? wrap_pi(ang[b] - ang[a]) / span : 0;
    }
    for (int k = 0; k < cnt; k++) {
        float sum = 0; int c = 0;
        for (int o = -6; o <= 6; o++) {
            int i = k + o;
            if (st->closed) i = ((i % n) + n) % n; else { if (i < 0) i = 0; if (i > cnt - 1) i = cnt - 1; }
            sum += cv[i]; c++;
        }
        st->S[k].curv = sum / (float)c;
        float b = st->S[k].curv * gain; b = b < -maxb ? -maxb : b > maxb ? maxb : b;
        st->S[k].bank = b;
    }
    free(ang);
}

/* ---------------------------------------------------------------- elevation: periodic Hermite knots in s (the spine) */
static void herm(const WKnot *a, float sa, const WKnot *b, float sb, float s, float *y, float *m)
{
    float h = sb - sa, t = (s - sa) / h, t2 = t * t, t3 = t2 * t;
    float h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t, h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
    *y = h00 * a->y + h10 * h * a->m + h01 * b->y + h11 * h * b->m;
    float d00 = 6 * t2 - 6 * t, d10 = 3 * t2 - 4 * t + 1, d01 = -6 * t2 + 6 * t, d11 = 3 * t2 - 2 * t;
    *m = (d00 * a->y + d10 * h * a->m + d01 * b->y + d11 * h * b->m) / h;
}

static void elev_eval(const WKnot *K, int n, float period, float s, float *y, float *m)
{
    const WKnot *a, *b; float sa, sb;
    s = fmodf(s, period); if (s < 0) s += period;
    if (s < K[0].s) { a = &K[n - 1]; sa = K[n - 1].s - period; b = &K[0]; sb = K[0].s; }
    else {
        int i = 0;
        while (i < n - 1 && s >= K[i + 1].s) i++;
        a = &K[i]; sa = K[i].s;
        if (i == n - 1) { b = &K[0]; sb = K[0].s + period; } else { b = &K[i + 1]; sb = K[i + 1].s; }
    }
    herm(a, sa, b, sb, s, y, m);
}

/* ================================================================ profile attributes */
static const WProfile P_STD = { 2, 2, 3.6f, 0.0f, MED_DOUBLE, EDGE_AUTO, EDGE_AUTO, 2.4f, 2.4f, 0, 0, 0 };

static void resolve_profiles(const WTrackDef *T)
{
    free(PROFS);
    NPROF = T->nprof > 0 ? T->nprof : 1;
    PROFS = calloc((size_t)NPROF, sizeof(WProfile));
    if (!PROFS) pg_fatal("track: out of memory (profiles)");
    for (int i = 0; i < NPROF; i++) {
        WProfile p = T->nprof > 0 ? T->prof[i] : P_STD;
        if (p.lane_w <= 0) p.lane_w = 3.6f;
        if (p.sh_l <= 0) p.sh_l = trk_edge_default_sh(p.edge_l);
        if (p.sh_r <= 0) p.sh_r = trk_edge_default_sh(p.edge_r);
        if (p.med >= MED_KERB && p.med_w < 1.0f) p.med_w = p.med == MED_BARRIER ? 3.0f : 2.0f;
        if (p.med < MED_KERB) p.med_w = 0;
        PROFS[i] = p;
    }
}

static int resolve_edge(int e, uint32_t flags, int region)
{
    if (e != EDGE_AUTO) return e;
    if (region == BR_REGION_CITY || (flags & (BR_TF_BRIDGE | BR_TF_DAM | BR_TF_UNDERPASS | BR_TF_VIADUCT))) return EDGE_JERSEY;
    return EDGE_BEAM;
}

/* fill the cross-section of a sample by blending profile a into b with t (0..1) */
static void fill_xs(Smp *o, const WProfile *A, const WProfile *B, float t)
{
    o->nl = lerpf((float)A->nl, (float)B->nl, t);
    o->nr = lerpf((float)A->nr, (float)B->nr, t);
    o->lw = lerpf(A->lane_w, B->lane_w, t);
    o->mh = 0.5f * lerpf(A->med_w, B->med_w, t);
    o->pkl = lerpf(A->park_l, B->park_l, t); o->pkr = lerpf(A->park_r, B->park_r, t);
    float shl = lerpf(A->sh_l, B->sh_l, t), shr = lerpf(A->sh_r, B->sh_r, t);
    const WProfile *D = t >= 0.5f ? B : A;
    o->med = D->med;
    o->pf = D->flags;
    o->dr = 1; o->dl = -1;
    if (D->nr == 0) o->dl = 1;
    o->el = -(o->mh + o->nl * o->lw + o->pkl);
    o->er = o->mh + o->nr * o->lw + o->pkr;
    if (D->nl == 0) { o->el = 0; o->mh = 0; }
    if (D->nr == 0) { o->er = 0; o->mh = 0; }
    o->wl = -o->el + shl; o->wr = o->er + shr;
    if (o->wl < 1.0f) o->wl = 1.0f;
    if (o->wr < 1.0f) o->wr = 1.0f;
}

/* ================================================================ route cutting helpers */
static float rel_s(float s) { return trk_route_rel(s); }
static float rel_s1(float s0, float s1) { return trk_route_rel(s0) + (s1 - s0); }

/* ================================================================ main strand attributes */
static void build_spine_attrs(const WTrackDef *T, TStrand *st, float Lfull)
{
    int n = st->n;
    Smp *S = st->S;
    int legacy = T->nprof == 0;
    float *wraw = malloc(sizeof(float) * (size_t)n);
    if (!wraw) pg_fatal("track: out of memory (walls)");
    for (int k = 0; k < n; k++) { S[k].flags = 0; S[k].xf = 0; S[k].sl = (uint8_t)T->side_l; S[k].sr = (uint8_t)T->side_r; wraw[k] = BR_WALL_HALF; }
    nfeats = 0;
    (void)Lfull;
    for (int i = 0; i < T->nft && nfeats < 60; i++) {
        const WFeat *f = &T->ft[i];
        float s0 = rel_s(f->s0), s1 = rel_s1(f->s0, f->s1);
        if (s1 < 0 || s0 > (float)n) continue;
        feats[nfeats].flag = f->flag; feats[nfeats].s0 = s0 < 0 ? 0 : s0; feats[nfeats].s1 = s1 > (float)n ? (float)n : s1; nfeats++;
        int a = (int)ceilf(s0), b = (int)floorf(s1);
        if (a < 0) a = 0;
        if (b > n - 1) b = n - 1;
        for (int k = a; k <= b; k++) {
            S[k].flags |= (uint32_t)f->flag;
            if (f->flag & BR_TF_BRIDGE) wraw[k] = 8.4f;
            else if (f->flag == BR_TF_TUNNEL) wraw[k] = 8.5f;
            else if (f->flag == BR_TF_UNDERPASS) wraw[k] = 9.0f;
            else if (f->flag == BR_TF_WIDE) wraw[k] = 14.0f;
        }
    }
    for (int i = 0; i < T->nsd; i++) {
        float s0 = rel_s(T->sd[i].s0), s1 = rel_s1(T->sd[i].s0, T->sd[i].s1);
        int a = (int)ceilf(s0), b = (int)floorf(s1);
        if (a < 0) a = 0;
        if (b > n - 1) b = n - 1;
        for (int k = a; k <= b; k++) { S[k].sl = (uint8_t)T->sd[i].left; S[k].sr = (uint8_t)T->sd[i].right; }
    }
    int region = T->region;
    if (legacy) {
        for (int k = 0; k < n; k++) {                  /* the old walls: soften width changes over +-12 samples */
            float sum = 0;
            for (int o = -12; o <= 12; o++) sum += wraw[st->closed ? ((k + o) % n + n) % n : (k + o < 0 ? 0 : k + o > n - 1 ? n - 1 : k + o)];
            float w = sum / 25.0f;
            fill_xs(&S[k], &PROFS[0], &PROFS[0], 0);
            S[k].wl = S[k].wr = w;
            S[k].prof = 0;
        }
    } else {
        /* sections */
        int ns = T->nps > 0 ? T->nps : 1;
        for (int k = 0; k < n; k++) {
            float s = (float)k + (float)g_route_off;
            if (g_route_len > 0.0f) s -= floorf(s / g_full) * g_full;           /* a route range may run over the start line of the source loop */
            int cur = 0;
            if (T->nps > 0) { for (int i = 0; i < ns; i++) if (T->ps[i].s0 <= s + 1e-3f) cur = i; }
            int prev = cur > 0 ? cur - 1 : ns - 1;
            int pa = T->nps > 0 ? T->ps[prev].prof : 0, pb = T->nps > 0 ? T->ps[cur].prof : 0;
            float tp = T->nps > 0 && T->ps[cur].taper > 0 ? T->ps[cur].taper : 70.0f;
            float t = (T->nps > 0 && (cur > 0 || st->closed || g_route_off > 0)) ? smooth01((s - (T->nps > 0 ? T->ps[cur].s0 : 0.0f)) / tp) : 1.0f;
            if (T->nps > 0 && cur == 0 && !st->closed && g_route_off == 0) t = 1.0f;
            if (pa < 0 || pa >= NPROF) pa = 0;
            if (pb < 0 || pb >= NPROF) pb = 0;
            fill_xs(&S[k], &PROFS[pa], &PROFS[pb], t);
            S[k].prof = (uint8_t)(t >= 0.5f ? pb : pa);
            S[k].ed_l = 0; S[k].ed_r = 0;
            if (t >= 0.0f) { S[k].ed_l = (uint8_t)PROFS[pb].edge_l; S[k].ed_r = (uint8_t)PROFS[pb].edge_r; }
            float nlf = S[k].nl - floorf(S[k].nl + 0.001f), nrf = S[k].nr - floorf(S[k].nr + 0.001f);
            if (nlf > 0.02f && nlf < 0.98f) S[k].xf |= XF_TAPER_L;
            if (nrf > 0.02f && nrf < 0.98f) S[k].xf |= XF_TAPER_R;
        }
    }
    for (int k = 0; k < n; k++) {
        if (legacy) { S[k].ed_l = S[k].ed_r = 0; }
        S[k].ed_l = (uint8_t)resolve_edge(S[k].ed_l, S[k].flags, region);
        S[k].ed_r = (uint8_t)resolve_edge(S[k].ed_r, S[k].flags, region);
    }
    for (int k = 0; k < n; k++) S[k].kit = KIT_DEFAULT;
    for (int i = 0; i < T->nkit; i++) {
        int a = (int)ceilf(rel_s(T->kit[i].s0)), b = (int)floorf(rel_s1(T->kit[i].s0, T->kit[i].s1));
        if (a < 0) a = 0;
        if (b > n - 1) b = n - 1;
        int kit = T->kit[i].kit, kl = -1, kr = -1;                       /* the kit decides the roadside: ground, buildings, trees, rock */
        switch (kit) {
        case KIT_TOWN: case KIT_BOULEVARD: kl = kr = BR_SIDE_CITY; break;
        case KIT_FOREST: kl = kr = BR_SIDE_FOREST; break;
        case KIT_ROCK: kl = kr = BR_SIDE_ROCKCUT; break;
        case KIT_MOTORWAY: kl = kr = BR_SIDE_FLAT; break;
        case KIT_PORT: kl = BR_SIDE_CITY; kr = BR_SIDE_WATER; break;
        case KIT_COAST: kl = BR_SIDE_HILL; kr = BR_SIDE_CLIFF; break;
        default: break;
        }
        for (int k = a; k <= b; k++) {
            S[k].kit = (uint8_t)kit;
            if (kl >= 0 && !(S[k].flags & (BR_TF_BRIDGE | BR_TF_TUNNEL | BR_TF_UNDERPASS))) { S[k].sl = (uint8_t)kl; S[k].sr = (uint8_t)kr; }
        }
    }
    NOV = 0;
    for (int i = 0; i < T->nov && NOV < 48; i++) {
        float s0 = rel_s(T->ov[i].s0), s1 = rel_s1(T->ov[i].s0, T->ov[i].s1);
        if (s1 < 0 || s0 > (float)n) continue;
        OVT[NOV].s0 = s0; OVT[NOV].s1 = s1; OVT[NOV].kind = T->ov[i].kind; NOV++;
    }
    /* roadworks: the outer right lane is taken out of use */
    for (int i = 0; i < T->nwk; i++) {
        float s0 = rel_s(T->wk[i].s0), s1 = rel_s1(T->wk[i].s0, T->wk[i].s1);
        int a = (int)ceilf(s0), b = (int)floorf(s1);
        if (a < 0) a = 0;
        if (b > n - 1) b = n - 1;
        for (int k = a; k <= b; k++) { S[k].xf |= XF_WORKS; S[k].flags |= BR_TF_WORKS; }
        for (int k = a - 60; k <= b + 60; k++) {                       /* the closed lane narrows the road: the barrier moves in with a taper */
            if (k < 0 || k > n - 1) continue;
            float w = k < a ? smooth01((float)(k - (a - 60)) / 60.0f) : k > b ? 1.0f - smooth01((float)(k - b) / 60.0f) : 1.0f;
            float cut = w * S[k].lw;
            if (S[k].nr - 1.0f < 0.5f) continue;
            S[k].nr -= w; S[k].er -= cut; S[k].wr -= cut;
            if (S[k].xf & XF_WORKS) S[k].xf |= XF_TAPER_R;
        }
    }
    free(wraw);
}

/* ================================================================ finalisation: copy the closing sample, segment tables */
static void close_open(TStrand *st)
{
    if (st->closed) return;
    st->S[st->n] = st->S[st->n - 1];
    /* the extra end sample continues the tangent and the geometry */
    Smp *e = &st->S[st->n], *p = &st->S[st->n - 1];
    e->x = p->x + p->tx * st->ds; e->z = p->z + p->tz * st->ds; e->y = p->y + p->slope * st->ds;
}

static void seg_tables(void)
{
    NSEGS = 0;
    for (int i = 0; i < NST; i++) { ST[i].seg0 = NSEGS; NSEGS += ST[i].nseg; }
    if (NSEGS > BR_MAX_SEGS) pg_fatal("track too long: %d segments (max %d)", NSEGS, BR_MAX_SEGS);
    free(SEG_STR); free(SEG_K0);
    SEG_STR = malloc(sizeof(int) * (size_t)NSEGS); SEG_K0 = malloc(sizeof(int) * (size_t)NSEGS);
    if (!SEG_STR || !SEG_K0) pg_fatal("track: out of memory (segments)");
    for (int i = 0; i < NST; i++)
        for (int j = 0; j < ST[i].nseg; j++) { SEG_STR[ST[i].seg0 + j] = i; SEG_K0[ST[i].seg0 + j] = j * (int)BR_SEG_LEN; }
}

void trk_free_all(void)
{
    for (int i = 0; i < NST; i++) { free(ST[i].S); ST[i].S = NULL; }
    NST = 0; NSEGS = 0; NJN = 0; nfeats = 0;
    free(SEG_STR); free(SEG_K0); SEG_STR = SEG_K0 = NULL;
}

/* ================================================================ reversal at sample level */
static uint32_t swap_xf(uint32_t x)
{
    uint32_t o = x & ~(uint32_t)(XF_OPEN_L | XF_OPEN_R | XF_GORE_L | XF_GORE_R | XF_TAPER_L | XF_TAPER_R);
    if (x & XF_OPEN_L) o |= XF_OPEN_R;
    if (x & XF_OPEN_R) o |= XF_OPEN_L;
    if (x & XF_GORE_L) o |= XF_GORE_R;
    if (x & XF_GORE_R) o |= XF_GORE_L;
    if (x & XF_TAPER_L) o |= XF_TAPER_R;
    if (x & XF_TAPER_R) o |= XF_TAPER_L;
    return o;
}

static void mirror_smp(Smp *o, const Smp *s, int keepdir)
{
    *o = *s;
    o->tx = -s->tx; o->tz = -s->tz;
    o->curv = -s->curv; o->slope = -s->slope; o->bank = -s->bank;
    o->xf = swap_xf(s->xf);
    o->sl = s->sr; o->sr = s->sl;
    o->ed_l = s->ed_r; o->ed_r = s->ed_l;
    o->nl = s->nr; o->nr = s->nl;
    o->pkl = s->pkr; o->pkr = s->pkl;
    o->el = -s->er; o->er = -s->el;
    o->wl = s->wr; o->wr = s->wl;
    keepdir = keepdir || (s->pf & PF_KEEPDIR);
    o->dl = keepdir ? s->dr : (int8_t)-s->dr;
    o->dr = keepdir ? s->dl : (int8_t)-s->dl;
}

static void reverse_strand(TStrand *st, int keepdir)
{
    int n = st->n, cnt = st->closed ? n : n + 1;
    Smp *tmp = malloc(sizeof(Smp) * (size_t)cnt);
    if (!tmp) pg_fatal("track: out of memory (reverse)");
    for (int j = 0; j < cnt; j++) {
        int i = st->closed ? (n - j) % n : n - j;
        mirror_smp(&tmp[j], &st->S[i], keepdir);
    }
    memcpy(st->S, tmp, sizeof(Smp) * (size_t)cnt);
    free(tmp);
    if (!st->closed) {                      /* the end sample was an extrapolation: redo it for the new end */
        close_open(st);
    }
}

/* ================================================================ branches (track_junc.c builds the geometry; the entry points are here) */
void trk_build_branches(const WTrackDef *T);
void trk_build_junctions(const WTrackDef *T);
void trk_build_crossings(const WTrackDef *T);
void trk_reverse_extras(float L);

/* ================================================================ the whole build */
static void build_rules(const WTrackDef *T)
{
    memset(&rules, 0, sizeof rules);
    rules.traffic_class = T->traffic_class;
    rules.traffic_per_10s = T->traffic_per_10s > 0.0f ? T->traffic_per_10s : T->traffic_class ? 4.0f : 2.0f;
    rules.start_speed = 80.0f / BR_KMH;
    rules.length = (float)ST[0].n;
    rules.lap_estimate = T->lap_estimate > 0.0f ? T->lap_estimate : (float)ST[0].n / 54.7f;
    rules.region = T->region;
    int lmin = 99, lmax = 0;
    for (int k = 0; k < ST[0].n; k += 4) {
        const Smp *s = &ST[0].S[k];
        int l = (int)floorf(s->nl + 0.001f) + (int)floorf(s->nr + 0.001f);
        if (l < lmin) lmin = l;
        if (l > lmax) lmax = l;
    }
    rules.lanes_min = lmin; rules.lanes_max = lmax; rules.lanes = lmax > 4 ? lmax : 4;
    if (T->nprof == 0) rules.lanes = BR_LANES;
    rules.branches = 0; rules.junctions = NJN; rules.crossings = T->nxg;
    for (int i = 1; i < NST; i++) if (ST[i].kind == TK_BRANCH) rules.branches++;
    rules.junction_free = rules.branches == 0 && rules.junctions == 0;
    rules.reversed = T_reverse;
    rules.route = g_route_idx;
    rules.open_route = g_route_kind == ROUTE_LINK;
}

void trk_build_all(const WTrackDef *T, int reverse, int route)
{
    trk_free_all();
    TD = T;
    T_reverse = reverse;
    g_route_off = 0; g_route_len = 0; g_route_kind = ROUTE_FULL;
    resolve_profiles(T);

    /* ---- the dense polyline of the spine */
    Poly full, use;
    memset(&full, 0, sizeof full);
    g_closure_pos = g_closure_hdg = 0;
    if (T->path && T->npath > 0) poly_from_path(T, &full); else poly_from_cp(T, &full);
    int nseg_full = (int)floorf(full.total / BR_SEG_LEN + 0.5f);
    float ds_full = full.total / (float)(nseg_full * (int)BR_SEG_LEN);
    g_full = (float)(nseg_full * (int)BR_SEG_LEN);
    int shift = (int)T->start_off;
    float Lfull_s = (float)(nseg_full * (int)BR_SEG_LEN);
    const WRoute *R = (route > 0 && route < T->nroutes + 1 && T->routes) ? &T->routes[route - 1] : NULL;
    if (R && R->kind == ROUTE_FULL) R = NULL;
    g_route_idx = R ? route : 0; g_lead = g_run = 0;
    if (R) {
        float s0 = R->s0, s1 = R->s1;
        if (s1 <= s0) s1 += Lfull_s;
        float lead = 0, run = 0;
        if (R->kind == ROUTE_LINK) { lead = ceilf((T->lead_in > 0 ? T->lead_in : 60.0f) / BR_SEG_LEN) * BR_SEG_LEN; run = ceilf((T->run_out > 0 ? T->run_out : 120.0f) / BR_SEG_LEN) * BR_SEG_LEN; }
        s0 -= lead; s1 += run;
        if (R->kind == ROUTE_LINK && (s1 - s0) * ds_full > full.total) s1 = s0 + full.total / ds_full;     /* an open chain never wraps */
        g_route_off = (int)s0; g_route_len = s1 - s0; g_route_kind = R->kind;
        g_lead = lead; g_run = run;
        poly_extract(&full, (s0 + (float)shift) * ds_full, (s1 - s0) * ds_full, &use);
        if (R->kind == ROUTE_RANGE_LOOP) poly_close_connector(&use, R->connector_len);
    } else {
        poly_extract(&full, (float)shift * ds_full, full.total, &use);
    }
    if (getenv("BR_CHAINDBG")) pg_log("build: full %.1f m, use %.1f m, route off %d len %.1f lead %.0f run %.0f", (double)full.total, (double)use.total, g_route_off, (double)g_route_len, (double)g_lead, (double)g_run);
    poly_free(&full);

    int closed = !(R && R->kind == ROUTE_LINK);
    int nseg = (int)floorf(use.total / BR_SEG_LEN + 0.5f);
    if (nseg < 4) nseg = 4;
    NST = 1;
    TStrand *sp = &ST[0];
    st_alloc(sp, TK_MAIN, nseg, closed);
    sample_poly(sp, &use);
    sp->base = 0;
    float gain = T->bank_gain > 0 ? T->bank_gain : 2.5f, maxb = T->bank_max > 0 ? T->bank_max : 0.07f;
    geom_finish(sp, gain, maxb);
    poly_free(&use);

    /* ---- elevation */
    {
        int nk = T->nkn;
        float period = (float)sp->n;
        if (R) {
            /* the knots of the range, shifted; ends from the full-loop curve; a closed range wraps over the connector */
            WKnot *kk = malloc(sizeof(WKnot) * (size_t)(nk + 4));
            if (!kk) pg_fatal("track: out of memory (knots)");
            int m = 0; float y, sl;
            float len = g_route_len;
            elev_eval(T->kn, nk, Lfull_s, (float)g_route_off, &y, &sl);
            kk[m++] = (WKnot){ 0, y, sl };
            for (int i = 0; i < nk; i++) {
                float s = T->kn[i].s - (float)g_route_off;
                if (s < 0) s += Lfull_s;
                if (s > 8.0f && s < len - 8.0f) kk[m++] = (WKnot){ s, T->kn[i].y, T->kn[i].m };
            }
            elev_eval(T->kn, nk, Lfull_s, (float)g_route_off + len, &y, &sl);
            kk[m++] = (WKnot){ len, y, sl };
            /* sort by s (the shift can reorder) */
            for (int i = 1; i < m; i++) { WKnot v = kk[i]; int j = i - 1; while (j >= 0 && kk[j].s > v.s) { kk[j + 1] = kk[j]; j--; } kk[j + 1] = v; }
            if (closed) {
                int cnt = sp->n;
                for (int k = 0; k < cnt; k++) {
                    float yy, mm;
                    if ((float)k <= len) elev_eval(kk, m, period, (float)k, &yy, &mm);
                    else elev_eval(kk, m, period, (float)k, &yy, &mm);
                    sp->S[k].y = yy; sp->S[k].slope = mm;
                }
            } else {
                for (int k = 0; k <= sp->n; k++) {
                    float yy, mm; float kf = (float)k * (len / (float)sp->n);
                    if (kf >= kk[0].s && kf <= kk[m - 1].s) {
                        int i = 0; while (i < m - 2 && kf >= kk[i + 1].s) i++;
                        herm(&kk[i], kk[i].s, &kk[i + 1], kk[i + 1].s, kf, &yy, &mm);
                    } else { yy = kk[m - 1].y; mm = kk[m - 1].m; }
                    sp->S[k].y = yy; sp->S[k].slope = mm;
                }
            }
            free(kk);
        } else {
            for (int k = 0; k < sp->n; k++) {
                float y, m;
                elev_eval(T->kn, nk, period, (float)k, &y, &m);
                sp->S[k].y = y; sp->S[k].slope = m;
            }
        }
    }
    close_open(sp);
    build_spine_attrs(T, sp, Lfull_s);

    /* ---- bank overrides */
    for (int i = 0; i < T->nbk; i++) {
        float a = rel_s(T->bk[i].s0), b = rel_s1(T->bk[i].s0, T->bk[i].s1), tgt = T->bk[i].deg * PG_PI / 180.0f;
        for (int k = 0; k < sp->n; k++) {
            float s = (float)k, w;
            if (s < a - 40.0f || s > b + 40.0f) continue;
            if (s < a) w = smooth01((s - (a - 40.0f)) / 40.0f); else if (s > b) w = 1.0f - smooth01((s - b) / 40.0f); else w = 1.0f;
            sp->S[k].bank = lerpf(sp->S[k].bank, tgt, w);
        }
    }
    if (!sp->closed) sp->S[sp->n].bank = sp->S[sp->n - 1].bank;

    /* ---- extras */
    g_start_s = closed ? 0.0f : g_lead; g_finish_s = closed ? -1.0f : (float)sp->n - g_run;
    trk_build_branches(T);
    trk_build_junctions(T);
    trk_build_crossings(T);

    for (int i = 0; i < NST; i++) close_open(&ST[i]);
    if (reverse) {
        float L = (float)sp->n;
        for (int i = 0; i < NST; i++) reverse_strand(&ST[i], ST[i].kind != TK_MAIN);
        for (int i = 0; i < nfeats; i++) { float a = L - feats[i].s1, b = L - feats[i].s0; feats[i].s0 = a; feats[i].s1 = b; }
        trk_reverse_extras(L);
        if (!closed) { float a = L - g_finish_s, b = L - g_start_s; g_start_s = a; g_finish_s = b; }
    }
    seg_tables();
    trk_xing_pairs_build();
    build_rules(T);
    trk_build_grid();
    trk_dev_after_build();
    (void)g_valid_flags;
}

/* a control-polygon track as turtle commands, for link routes (trk_compose): the range [s0, s1] of the legacy layout, cut every 20 m into
 * short arcs whose turn is the change of the tangent heading.  Returns the number of commands (at most `max`). */
int trk_cp_to_path(const WTrackDef *T, float s0, float s1, TCmd *out, int max)
{
    if (!T->cp || T->ncp < 4 || s1 <= s0 || max < 4) return 0;
    Poly full;
    memset(&full, 0, sizeof full);
    poly_from_cp(T, &full);
    int nseg_full = (int)floorf(full.total / BR_SEG_LEN + 0.5f);
    float ds_full = full.total / (float)(nseg_full * (int)BR_SEG_LEN);
    float shift = (float)(int)T->start_off;
    const float STEP = 20.0f;
    int n = (int)ceilf((s1 - s0) / STEP);
    if (n > max - 1) n = max - 1;
    if (n > 419) n = 419;
    float st = (s1 - s0) / (float)n;
    float px[420], pz[420], hd[420];
    for (int i = 0; i <= n; i++) {
        float a = (s0 + st * (float)i + shift) * ds_full;
        a = fmodf(a, full.total); if (a < 0) a += full.total;
        poly_at(&full, a, &px[i], &pz[i]);
    }
    poly_free(&full);
    for (int i = 0; i <= n; i++) {
        int a = i > 0 ? i - 1 : 0, b = i < n ? i + 1 : n;
        hd[i] = atan2f(px[b] - px[a], -(pz[b] - pz[a]));
    }
    int m = 0;
    float chord = 0;
    for (int i = 0; i < n; i++) chord += hypotf(px[i + 1] - px[i], pz[i + 1] - pz[i]);
    float fit = chord > 1.0f ? (s1 - s0) / chord : 1.0f;                  /* the commands add up to exactly s1 - s0 */
    for (int i = 0; i < n && m < max; i++) {
        float turn = wrap_pi(hd[i + 1] - hd[i]);
        float len = hypotf(px[i + 1] - px[i], pz[i + 1] - pz[i]) * fit;
        if (len < 0.05f) continue;
        float deg = turn * 180.0f / PG_PI;
        if (fabsf(deg) < 0.03f) out[m++] = (TCmd)T_STRAIGHT(len);
        else out[m++] = (TCmd){ TC_ARC, len / fabsf(turn), deg };
    }
    return m;
}
