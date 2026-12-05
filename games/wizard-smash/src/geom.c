/* geom.c - convex polyhedra: generators, plane slicing with capped faces, mesh building. */
#include "ws.h"
#include <string.h>

PG_V3 g_cutpts[64];
int   g_ncut;

static PG_V3 newell(const FV *v, int n)
{
    PG_V3 N = { 0, 0, 0 };
    for (int i = 0; i < n; i++) {
        PG_V3 a = v[i].p, b = v[(i + 1) % n].p;
        N.x += (a.y - b.y) * (a.z + b.z); N.y += (a.z - b.z) * (a.x + b.x); N.z += (a.x - b.x) * (a.y + b.y);
    }
    return pg_v3_norm(N);
}

/* add a face, wound CCW seen from outside (the polyhedron contains the origin while it is generated) */
static void face_add(Poly *P, int n, const FV *fv)
{
    if (P->nf >= MAXF || n < 3 || n > MAXFV) return;
    Face *F = &P->f[P->nf];
    F->n = n;
    PG_V3 c = { 0, 0, 0 };
    for (int i = 0; i < n; i++) { F->v[i] = fv[i]; c = pg_v3_add(c, fv[i].p); }
    c = pg_v3_scale(c, 1.0f / (float)n);
    PG_V3 N = newell(F->v, n);
    if (pg_v3_dot(N, c) < 0) {
        for (int i = 0; i < n; i++) F->v[i] = fv[n - 1 - i];
        N = pg_v3_scale(N, -1);
    }
    for (int i = 0; i < n; i++) {
        PG_V3 q = F->v[i].n;
        if (q.x == 0 && q.y == 0 && q.z == 0) F->v[i].n = N;
    }
    P->nf++;
}

static FV bevel_v(const float s[3], int axis, const float h[3], float b)
{
    float p[3], nn[3] = { 0, 0, 0 };
    for (int k = 0; k < 3; k++) p[k] = s[k] * (k == axis ? h[k] : h[k] - b);
    nn[axis] = s[axis];
    return (FV){ pg_v3(p[0], p[1], p[2]), pg_v3(nn[0], nn[1], nn[2]), 0, 0 };
}

static FV lathe_v(const float (*prof)[2], const float *pnr, const float *pny, int i, int j, int n, float rot, int flat, float span, float ymin, int apex)
{
    float th = ((float)j / (float)n + rot) * PG_TAU;
    float thn = apex ? (((float)j + 0.5f) / (float)n + rot) * PG_TAU : th;
    float r = prof[i][0], y = prof[i][1];
    FV f;
    f.p = pg_v3(cosf(th) * r, y, sinf(th) * r);
    f.n = flat ? pg_v3(0, 0, 0) : pg_v3(cosf(thn) * pnr[i], pny[i], sinf(thn) * pnr[i]);
    f.u = (float)j / (float)n * 0.5f; f.v = 1.0f - (y - ymin) / span;
    return f;
}

static uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

/* texture a polyhedron by its bounding box. The tile's side texture is world-scale (TILE_W x TILE_H px) so texel density
 * stays constant: a small face shows a (randomly offset) crop of the tile instead of a squashed copy. */
#define TILE_W 96.0f
#define TILE_H 128.0f
static void poly_uv(Poly *P, int mode, uint32_t seed)
{
    PG_V3 lo = { 1e9f, 1e9f, 1e9f }, hi = { -1e9f, -1e9f, -1e9f };
    for (int f = 0; f < P->nf; f++)
        for (int i = 0; i < P->f[f].n; i++) {
            PG_V3 p = P->f[f].v[i].p;
            lo.x = fminf(lo.x, p.x); lo.y = fminf(lo.y, p.y); lo.z = fminf(lo.z, p.z);
            hi.x = fmaxf(hi.x, p.x); hi.y = fmaxf(hi.y, p.y); hi.z = fmaxf(hi.z, p.z);
        }
    float lov[3] = { lo.x, lo.y, lo.z }, ext[3] = { hi.x - lo.x, hi.y - lo.y, hi.z - lo.z };
    for (int k = 0; k < 3; k++) if (ext[k] < 1) ext[k] = 1;
    float ou = (float)(hash32(seed * 2 + 1) & 1023) / 1023.0f, ov = (float)(hash32(seed * 2 + 2) & 1023) / 1023.0f;
    for (int f = 0; f < P->nf; f++) {
        Face *F = &P->f[f];
        PG_V3 N = newell(F->v, F->n);
        float ax = fabsf(N.x), ay = fabsf(N.y), az = fabsf(N.z);
        int A, B;                                   /* axis indices: A = natural horizontal, B = natural vertical */
        if (ax >= ay && ax >= az) { A = 2; B = 1; } else if (ay >= az) { A = 0; B = 2; } else { A = 0; B = 1; }
        int U = A, V = B;
        if (mode == UV_LONGV && ext[A] > ext[B]) { U = B; V = A; }
        if (mode == UV_LONGU && ext[B] > ext[A]) { U = B; V = A; }
        for (int i = 0; i < F->n; i++) {
            const float p[3] = { F->v[i].p.x, F->v[i].p.y, F->v[i].p.z };
            float tu = (p[U] - lov[U]) / ext[U], tv = (p[V] - lov[V]) / ext[V], u, v;
            if (mode == UV_FIT_Q) { u = tu * 0.5f; v = (1.0f - tv) * 0.5f; }
            else if (mode == UV_FIT_HALF) { u = tu * 0.5f; v = 1.0f - tv; }
            else {
                float ur = ext[U] / TILE_W, vr = ext[V] / TILE_H;
                ur = fminf(ur, 1.0f); vr = fminf(vr, 1.0f);
                u = (ou * (1 - ur) + tu * ur) * 0.5f;
                v = 1.0f - (ov * (1 - vr) + tv * vr);
            }
            F->v[i].u = u; F->v[i].v = v;
        }
    }
}

void poly_box(Poly *P, float hx, float hy, float hz, float b, int uvmode, uint32_t seed)
{
    P->nf = 0;
    float h[3] = { hx, hy, hz };
    if (b < 0.01f) {
        for (int a = 0; a < 3; a++)
            for (int s = -1; s <= 1; s += 2) {
                FV q[4]; int a1 = (a + 1) % 3, a2 = (a + 2) % 3;
                static const int c1[4] = { -1, 1, 1, -1 }, c2[4] = { -1, -1, 1, 1 };
                for (int k = 0; k < 4; k++) {
                    float p[3]; p[a] = s * h[a]; p[a1] = c1[k] * h[a1]; p[a2] = c2[k] * h[a2];
                    q[k] = (FV){ pg_v3(p[0], p[1], p[2]), pg_v3(0, 0, 0), 0, 0 };
                }
                face_add(P, 4, q);
            }
        poly_uv(P, uvmode, seed);
        return;
    }
    /* chamfered box: every corner has 3 vertices, one per face axis, each carrying that face's normal */
#define BV(sx, sy, sz, ax) bevel_v((float[3]){ (float)(sx), (float)(sy), (float)(sz) }, ax, h, b)
    for (int a = 0; a < 3; a++)
        for (int s = -1; s <= 1; s += 2) {
            int a1 = (a + 1) % 3, a2 = (a + 2) % 3; FV q[4];
            static const int c1[4] = { -1, 1, 1, -1 }, c2[4] = { -1, -1, 1, 1 };
            for (int k = 0; k < 4; k++) { float sg[3]; sg[a] = (float)s; sg[a1] = (float)c1[k]; sg[a2] = (float)c2[k]; q[k] = bevel_v(sg, a, h, b); }
            face_add(P, 4, q);
        }
    for (int a = 0; a < 3; a++) {          /* edge strips along axis c between faces a and b */
        int bb = (a + 1) % 3, c = (a + 2) % 3;
        for (int sa = -1; sa <= 1; sa += 2)
            for (int sb = -1; sb <= 1; sb += 2) {
                FV q[4]; float s0[3], s1[3];
                s0[a] = (float)sa; s0[bb] = (float)sb; s0[c] = -1;
                s1[a] = (float)sa; s1[bb] = (float)sb; s1[c] = 1;
                q[0] = bevel_v(s0, a, h, b); q[1] = bevel_v(s1, a, h, b); q[2] = bevel_v(s1, bb, h, b); q[3] = bevel_v(s0, bb, h, b);
                face_add(P, 4, q);
            }
    }
    for (int sx = -1; sx <= 1; sx += 2) for (int sy = -1; sy <= 1; sy += 2) for (int sz = -1; sz <= 1; sz += 2) {
        FV q[3] = { BV(sx, sy, sz, 0), BV(sx, sy, sz, 1), BV(sx, sy, sz, 2) };
        face_add(P, 3, q);
    }
#undef BV
    poly_uv(P, uvmode, seed);
}


void poly_prism(Poly *P, const float (*pts)[2], int n, float hz, int uvmode, uint32_t seed)
{
    P->nf = 0;
    if (n < 3 || n > 6) return;
    float mx = 0, my = 0;
    for (int i = 0; i < n; i++) { mx += pts[i][0]; my += pts[i][1]; }
    mx /= (float)n; my /= (float)n;
    for (int s = -1; s <= 1; s += 2) {
        FV q[6];
        for (int i = 0; i < n; i++) { int k = s > 0 ? i : n - 1 - i; q[i] = (FV){ pg_v3(pts[k][0] - mx, pts[k][1] - my, (float)s * hz), pg_v3(0, 0, 0), 0, 0 }; }
        face_add(P, n, q);
    }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n; FV q[4];
        q[0] = (FV){ pg_v3(pts[i][0] - mx, pts[i][1] - my, -hz), pg_v3(0, 0, 0), 0, 0 };
        q[1] = (FV){ pg_v3(pts[j][0] - mx, pts[j][1] - my, -hz), pg_v3(0, 0, 0), 0, 0 };
        q[2] = (FV){ pg_v3(pts[j][0] - mx, pts[j][1] - my, hz), pg_v3(0, 0, 0), 0, 0 };
        q[3] = (FV){ pg_v3(pts[i][0] - mx, pts[i][1] - my, hz), pg_v3(0, 0, 0), 0, 0 };
        face_add(P, 4, q);
    }
    poly_uv(P, uvmode, seed);
    poly_shift(P, pg_v3(mx, my, 0));
}

void poly_lathe(Poly *P, int n, const float (*prof)[2], int np, int flat, float rot)
{
    P->nf = 0;
    if (n > 18) n = 18;
    float ymin = prof[0][1], ymax = prof[np - 1][1];
    float span = ymax - ymin > 1e-3f ? ymax - ymin : 1;
    float pnr[16], pny[16];
    for (int i = 0; i < np; i++) {
        int i0 = i > 0 ? i - 1 : 0, i1 = i < np - 1 ? i + 1 : np - 1;
        float tx = prof[i1][0] - prof[i0][0], ty = prof[i1][1] - prof[i0][1];
        float nr = ty, ny = -tx, l = sqrtf(nr * nr + ny * ny);
        if (l < 1e-6f) { nr = 1; ny = 0; l = 1; }
        pnr[i] = nr / l; pny[i] = ny / l;
    }
    for (int i = 0; i < np; i++) { if (prof[i][0] < 1e-4f) { pnr[i] = pnr[i] * 0.6f; } }
#define RING(i, j, fn) lathe_v(prof, pnr, pny, (i), (j), n, rot, flat, span, ymin, fn)
    for (int i = 0; i + 1 < np; i++)
        for (int j = 0; j < n; j++) {
            FV q[4]; int k = 0;
            bool a0 = prof[i][0] < 1e-4f, a1 = prof[i + 1][0] < 1e-4f;
            if (a0) { q[k++] = RING(i, j, 1); q[k++] = RING(i + 1, j + 1, 0); q[k++] = RING(i + 1, j, 0); }
            else if (a1) { q[k++] = RING(i, j, 0); q[k++] = RING(i, j + 1, 0); q[k++] = RING(i + 1, j, 1); }
            else { q[k++] = RING(i, j, 0); q[k++] = RING(i, j + 1, 0); q[k++] = RING(i + 1, j + 1, 0); q[k++] = RING(i + 1, j, 0); }
            face_add(P, k, q);
        }
    for (int cap = 0; cap < 2; cap++) {
        int i = cap ? np - 1 : 0;
        if (prof[i][0] < 1e-4f) continue;
        FV q[18];
        for (int j = 0; j < n; j++) {
            float th = ((float)j / (float)n + rot) * PG_TAU;
            q[j].p = pg_v3(cosf(th) * prof[i][0], prof[i][1], sinf(th) * prof[i][0]);
            q[j].n = pg_v3(0, cap ? 1.0f : -1.0f, 0);
            q[j].u = 0.75f + 0.23f * cosf(th); q[j].v = 0.25f + 0.23f * sinf(th);
        }
        face_add(P, n, q);
    }
#undef RING
}

/* ------------------------------------------------------------------ slicing */
static void addv(Face *F, FV v) { if (F->n < MAXFV) F->v[F->n++] = v; }

static void cutpt(PG_V3 p)
{
    for (int i = 0; i < g_ncut; i++) { PG_V3 d = pg_v3_sub(g_cutpts[i], p); if (pg_v3_dot(d, d) < 0.01f) return; }
    if (g_ncut < 64) g_cutpts[g_ncut++] = p;
}

static FV fv_lerp(FV a, FV b, float t)
{
    FV o;
    o.p = pg_v3_lerp(a.p, b.p, t); o.n = pg_v3_norm(pg_v3_lerp(a.n, b.n, t));
    o.u = a.u + (b.u - a.u) * t; o.v = a.v + (b.v - a.v) * t;
    return o;
}

int poly_split(const Poly *src, PG_V3 n, float d, Poly *pos, Poly *neg)
{
    const float eps = 0.03f;
    pos->nf = neg->nf = 0; g_ncut = 0;
    for (int f = 0; f < src->nf; f++) {
        const Face *F = &src->f[f];
        float s[MAXFV]; bool anyp = false, anyn = false;
        for (int k = 0; k < F->n; k++) {
            s[k] = pg_v3_dot(n, F->v[k].p) - d;
            if (fabsf(s[k]) < eps) s[k] = 0;
            if (s[k] > 0) anyp = true;
            if (s[k] < 0) anyn = true;
        }
        Face A, B; A.n = B.n = 0;
        for (int k = 0; k < F->n; k++) {
            int k2 = (k + 1) % F->n;
            float sa = s[k], sb = s[k2];
            if (sa >= 0) addv(&A, F->v[k]);
            if (sa <= 0) addv(&B, F->v[k]);
            if ((sa > 0 && sb < 0) || (sa < 0 && sb > 0)) {
                FV x = fv_lerp(F->v[k], F->v[k2], sa / (sa - sb));
                addv(&A, x); addv(&B, x); cutpt(x.p);
            }
            if (sa == 0) cutpt(F->v[k].p);
        }
        if (anyp && A.n >= 3 && pos->nf < MAXF) pos->f[pos->nf++] = A;
        if (anyn && B.n >= 3 && neg->nf < MAXF) neg->f[neg->nf++] = B;
    }
    if (g_ncut < 3 || g_ncut > MAXFV || pos->nf < 3 || neg->nf < 3 || pos->nf >= MAXF || neg->nf >= MAXF) return 0;

    PG_V3 c = { 0, 0, 0 };
    for (int i = 0; i < g_ncut; i++) c = pg_v3_add(c, g_cutpts[i]);
    c = pg_v3_scale(c, 1.0f / (float)g_ncut);
    PG_V3 a = fabsf(n.x) < 0.9f ? pg_v3(1, 0, 0) : pg_v3(0, 1, 0);
    PG_V3 u = pg_v3_norm(pg_v3_cross(n, a)), v = pg_v3_cross(n, u);
    float ang[64], ca[64], cb[64]; int ord[64];
    float half = 1e-3f;
    for (int i = 0; i < g_ncut; i++) {
        PG_V3 q = pg_v3_sub(g_cutpts[i], c);
        ca[i] = pg_v3_dot(q, u); cb[i] = pg_v3_dot(q, v);
        ang[i] = atan2f(cb[i], ca[i]); ord[i] = i;
        if (fabsf(ca[i]) > half) half = fabsf(ca[i]);
        if (fabsf(cb[i]) > half) half = fabsf(cb[i]);
    }
    for (int i = 1; i < g_ncut; i++) { int k = ord[i], j = i - 1; while (j >= 0 && ang[ord[j]] > ang[k]) { ord[j + 1] = ord[j]; j--; } ord[j + 1] = k; }
    Face Cn, Cp; Cn.n = Cp.n = g_ncut;
    for (int i = 0; i < g_ncut; i++) {
        int k = ord[i];
        FV q; q.p = g_cutpts[k]; q.u = 0.75f + 0.23f * ca[k] / half; q.v = 0.25f + 0.23f * cb[k] / half;
        q.n = n; Cn.v[i] = q;                         /* neg half: outward normal +n, CCW seen from +n */
        q.n = pg_v3_scale(n, -1); Cp.v[g_ncut - 1 - i] = q;
    }
    neg->f[neg->nf++] = Cn;
    pos->f[pos->nf++] = Cp;
    return 1;
}

void poly_props(const Poly *P, float *vol, PG_V3 *cen)
{
    float V = 0; PG_V3 C = { 0, 0, 0 };
    for (int f = 0; f < P->nf; f++) {
        const Face *F = &P->f[f];
        for (int k = 1; k + 1 < F->n; k++) {
            PG_V3 a = F->v[0].p, b = F->v[k].p, c = F->v[k + 1].p;
            float t = pg_v3_dot(a, pg_v3_cross(b, c)) / 6.0f;
            V += t; C = pg_v3_add(C, pg_v3_scale(pg_v3_add(pg_v3_add(a, b), c), t * 0.25f));
        }
    }
    if (V < 1e-3f) { *vol = 0; *cen = pg_v3(0, 0, 0); return; }
    *vol = V; *cen = pg_v3_scale(C, 1.0f / V);
}

void poly_shift(Poly *P, PG_V3 by)
{
    for (int f = 0; f < P->nf; f++)
        for (int k = 0; k < P->f[f].n; k++) P->f[f].v[k].p = pg_v3_add(P->f[f].v[k].p, by);
}

int poly_to_mesh(const Poly *P, PG_Mesh *m)
{
    int nv = 0, ni = 0;
    for (int f = 0; f < P->nf; f++) { nv += P->f[f].n; ni += 3 * (P->f[f].n - 2); }
    if (nv > MESH_NV || ni > MESH_NI) return 0;
    int vi = 0, ii = 0;
    for (int f = 0; f < P->nf; f++) {
        const Face *F = &P->f[f];
        int base = vi;
        for (int k = 0; k < F->n; k++) {
            PG_Vertex *o = &m->v[vi++];
            o->x = F->v[k].p.x; o->y = F->v[k].p.y; o->z = F->v[k].p.z;
            o->nx = F->v[k].n.x; o->ny = F->v[k].n.y; o->nz = F->v[k].n.z;
            o->u = F->v[k].u; o->v = F->v[k].v; o->c = pg_rgb(255, 255, 255);
        }
        for (int k = 1; k + 1 < F->n; k++) { m->idx[ii++] = (uint16_t)base; m->idx[ii++] = (uint16_t)(base + k); m->idx[ii++] = (uint16_t)(base + k + 1); }
    }
    m->nv = nv; m->ni = ni; m->radius = 0;
    return 1;
}
