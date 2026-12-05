/* scene.c - the ray caster and baker. Everything "ray traced" here happens once, in init():
 *   - direct sun / moon light with real shadow rays against analytic boxes and spheres (window mullions, furniture, canopies)
 *   - ambient occlusion and ONE bounce of coloured light from 12 cosine-distributed hemisphere rays per light node
 *   - practical lamps with shadow rays
 * for each of the NK key times of the day. At run time the per-vertex colours of the two nearest keys are blended. */
#include "scene.h"
#include <stdlib.h>
#include <string.h>

Key g_keys[NK];

PG_V3 sun_from(float az, float el)
{
    float a = az * PG_PI / 180.0f, e = el * PG_PI / 180.0f;
    return pg_v3(sinf(a) * cosf(e), sinf(e), -cosf(a) * cosf(e));
}

static void keys_init(void)
{
    struct { float az, el; uint32_t sc; float si; uint32_t zen, hor; float amb, lamp, star, win; } d[NK] = {
        { -55, 10, 0xFFA868, 1.9f, 0x4C6A9E, 0xFAA080, 0.70f, 0.30f, 0.15f, 0.35f },   /* dawn */
        { -38, 26, 0xFFE0B2, 1.25f, 0x4C8EEA, 0xB8D6F2, 0.85f, 0.00f, 0.00f, 0.00f },   /* morning */
        {  -6, 52, 0xFFF8E6, 1.35f, 0x3380F2, 0x9ECCF8, 1.00f, 0.00f, 0.00f, 0.00f },   /* noon */
        {  30, 36, 0xFFEBC7, 1.25f, 0x4085E6, 0xBFD9EB, 0.92f, 0.00f, 0.00f, 0.00f },   /* afternoon */
        {  38, 13, 0xFF9442, 2.3f, 0x525CA6, 0xFF9E5A, 0.72f, 0.35f, 0.00f, 0.30f },   /* golden hour */
        {  62, -3, 0xFF6A40, 0.00f, 0x24245A, 0xD9615E, 0.55f, 0.95f, 0.40f, 0.85f },   /* dusk */
        { -18, 38, 0x8CA6FF, 0.55f, 0x080D24, 0x1A244D, 0.55f, 1.00f, 1.00f, 1.00f },   /* night (moon) */
        {  12, 20, 0x8099FF, 0.40f, 0x0F1438, 0x735980, 0.55f, 0.85f, 0.55f, 0.75f },   /* before dawn */
    };
    for (int i = 0; i < NK; i++) {
        g_keys[i].sun = sun_from(d[i].az, d[i].el);
        g_keys[i].sun_col = pg_hex(d[i].sc); g_keys[i].sun_i = d[i].si;
        g_keys[i].zen = pg_hex(d[i].zen); g_keys[i].hor = pg_hex(d[i].hor);
        g_keys[i].amb = d[i].amb; g_keys[i].lamp = d[i].lamp; g_keys[i].star = d[i].star; g_keys[i].win = d[i].win;
    }
}

static float smooth01(float f) { return f * f * (3 - 2 * f); }
static void day_ab(float day, int *a, int *b, float *f)
{
    float p = (day - floorf(day)) * (float)NK;
    int ia = (int)p; if (ia >= NK) ia = NK - 1;
    *a = ia; *b = (ia + 1) % NK; *f = smooth01(p - (float)ia);
}
static float lf(float a, float b, float t) { return a + (b - a) * t; }

Key key_blend(float day)
{
    int a, b; float f; day_ab(day, &a, &b, &f);
    const Key *A = &g_keys[a], *B = &g_keys[b];
    Key k;
    k.sun = pg_v3_norm(pg_v3_lerp(A->sun, B->sun, f));
    k.sun_col = pg_color_lerp(A->sun_col, B->sun_col, f); k.sun_i = lf(A->sun_i, B->sun_i, f);
    k.zen = pg_color_lerp(A->zen, B->zen, f); k.hor = pg_color_lerp(A->hor, B->hor, f);
    k.amb = lf(A->amb, B->amb, f); k.lamp = lf(A->lamp, B->lamp, f); k.star = lf(A->star, B->star, f); k.win = lf(A->win, B->win, f);
    return k;
}

/* ------------------------------------------------------------ building parts */
Part *part_new(Venue *v, PG_Tex tex, unsigned flags)
{
    Part *p = calloc(1, sizeof(Part));
    if (!p) pg_fatal("out of memory");
    p->tex = tex; p->flags = flags; p->tint = pg_rgb(255, 255, 255);
    if (v->np < MAXPARTS) v->parts[v->np++] = p;
    return p;
}

static void part_reserve(Part *p, int nv, int ni, int nn)
{
    if (p->nv + nv > p->cap_v) { p->cap_v = (p->nv + nv) * 2; p->bv = realloc(p->bv, sizeof(PG_Vertex) * (size_t)p->cap_v); p->vnode = realloc(p->vnode, sizeof(uint16_t) * (size_t)p->cap_v); }
    if (p->ni + ni > p->cap_i) { p->cap_i = (p->ni + ni) * 2; p->bi = realloc(p->bi, sizeof(uint16_t) * (size_t)p->cap_i); }
    if (p->nn + nn > p->cap_n) { p->cap_n = (p->nn + nn) * 2; p->pos = realloc(p->pos, sizeof(PG_V3) * (size_t)p->cap_n); p->nrm = realloc(p->nrm, sizeof(PG_V3) * (size_t)p->cap_n); }
    if (!p->bv || !p->bi || !p->pos || !p->nrm || !p->vnode) pg_fatal("out of memory");
}

void part_grid(Part *p, PG_V3 O, PG_V3 U, PG_V3 V, int nu, int nv, float du, float dv, int tile, const int *holes, int nh)
{
    PG_V3 N = pg_v3_norm(pg_v3_cross(U, V));
    part_reserve(p, nu * nv * 4, nu * nv * 6, (nu + 1) * (nv + 1));
    int base = p->nn;
    for (int j = 0; j <= nv; j++) for (int i = 0; i <= nu; i++) {
        p->pos[base + j * (nu + 1) + i] = pg_v3_add(O, pg_v3_add(pg_v3_scale(U, du * (float)i), pg_v3_scale(V, dv * (float)j)));
        p->nrm[base + j * (nu + 1) + i] = N;
    }
    p->nn += (nu + 1) * (nv + 1);
    for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) {
        bool hole = false;
        for (int h = 0; h < nh; h++) if (i >= holes[h * 4] && i < holes[h * 4 + 2] && j >= holes[h * 4 + 1] && j < holes[h * 4 + 3]) hole = true;
        if (hole) continue;
        float u0, u1, v0, v1;
        if (tile > 0) { u0 = (float)(i % tile) / (float)tile; u1 = u0 + 1.0f / (float)tile; v0 = (float)(j % tile) / (float)tile; v1 = v0 + 1.0f / (float)tile; }
        else { u0 = (float)i / (float)nu; u1 = (float)(i + 1) / (float)nu; v0 = (float)j / (float)nv; v1 = (float)(j + 1) / (float)nv; }
        int idx0 = p->nv;
        for (int c = 0; c < 4; c++) {
            int ci = i + (c == 1 || c == 2), cj = j + (c >= 2);
            int node = base + cj * (nu + 1) + ci;
            PG_Vertex *vx = &p->bv[p->nv];
            vx->x = p->pos[node].x; vx->y = p->pos[node].y; vx->z = p->pos[node].z;
            vx->nx = N.x; vx->ny = N.y; vx->nz = N.z;
            vx->u = (c == 1 || c == 2) ? u1 : u0;
            vx->v = 1.0f - ((c >= 2) ? v1 : v0);
            vx->c = pg_rgb(255, 255, 255);
            p->vnode[p->nv++] = (uint16_t)node;
        }
        uint16_t t[6] = { 0, 1, 2, 0, 2, 3 };
        for (int k = 0; k < 6; k++) p->bi[p->ni++] = (uint16_t)(idx0 + t[k]);
    }
}

static int cells(float size, float cell) { int n = (int)floorf(size / cell + 0.5f); return n < 1 ? 1 : n; }

void part_box(Part *p, PG_V3 lo, PG_V3 hi, float cell, bool bottom)
{
    float sx = hi.x - lo.x, sy = hi.y - lo.y, sz = hi.z - lo.z;
    int nx = cells(sx, cell), ny = cells(sy, cell), nz = cells(sz, cell);
    PG_V3 X = pg_v3(1, 0, 0), Y = pg_v3(0, 1, 0), Z = pg_v3(0, 0, 1), mX = pg_v3(-1, 0, 0), mZ = pg_v3(0, 0, -1);
    part_grid(p, pg_v3(lo.x, lo.y, hi.z), X, Y, nx, ny, sx / (float)nx, sy / (float)ny, 0, NULL, 0);           /* +z */
    part_grid(p, pg_v3(hi.x, lo.y, lo.z), mX, Y, nx, ny, sx / (float)nx, sy / (float)ny, 0, NULL, 0);          /* -z */
    part_grid(p, pg_v3(lo.x, lo.y, lo.z), Z, Y, nz, ny, sz / (float)nz, sy / (float)ny, 0, NULL, 0);           /* -x */
    part_grid(p, pg_v3(hi.x, lo.y, hi.z), mZ, Y, nz, ny, sz / (float)nz, sy / (float)ny, 0, NULL, 0);          /* +x */
    part_grid(p, pg_v3(lo.x, hi.y, hi.z), X, mZ, nx, nz, sx / (float)nx, sz / (float)nz, 0, NULL, 0);          /* +y */
    if (bottom) part_grid(p, pg_v3(lo.x, lo.y, lo.z), X, Z, nx, nz, sx / (float)nx, sz / (float)nz, 0, NULL, 0);   /* -y */
    (void)Y;
}

void part_mesh(Part *p, const PG_Mesh *m, const PG_M4 *mm, PG_Color tint)
{
    part_reserve(p, m->nv, m->ni, m->nv);
    int base = p->nv;
    for (int i = 0; i < m->nv; i++) {
        PG_V3 q = pg_m4_apply(mm, pg_v3(m->v[i].x, m->v[i].y, m->v[i].z));
        PG_V3 n0 = pg_m4_apply(mm, pg_v3(m->v[i].x + m->v[i].nx, m->v[i].y + m->v[i].ny, m->v[i].z + m->v[i].nz));
        PG_V3 n = pg_v3_norm(pg_v3_sub(n0, pg_m4_apply(mm, pg_v3(m->v[i].x, m->v[i].y, m->v[i].z))));
        PG_Vertex *vx = &p->bv[p->nv];
        *vx = m->v[i]; vx->x = q.x; vx->y = q.y; vx->z = q.z; vx->nx = n.x; vx->ny = n.y; vx->nz = n.z; vx->c = tint;
        p->pos[p->nn] = q; p->nrm[p->nn] = n;
        p->vnode[p->nv++] = (uint16_t)p->nn++;
    }
    for (int i = 0; i < m->ni; i++) p->bi[p->ni++] = (uint16_t)(base + m->idx[i]);
}

void part_finish(Part *p)
{
    p->m = pg_mesh_build(p->bv, p->nv, p->bi, p->ni);
    free(p->bv); free(p->bi); p->bv = NULL; p->bi = NULL;
    p->lit = calloc((size_t)p->nn * NK * 3, 1);
    if (!p->m || !p->lit) pg_fatal("out of memory");
}

void venue_occ_box(Venue *v, PG_V3 lo, PG_V3 hi, PG_Color alb) { if (v->no < MAXOCC) v->occ[v->no++] = (Occ){ lo, hi, alb }; }
void venue_occ_sph(Venue *v, PG_V3 c, float r, PG_Color alb) { if (v->ns < MAXSPH) v->sph[v->ns++] = (OccS){ c, r, alb }; }

Part *venue_box(Venue *v, PG_V3 lo, PG_V3 hi, PG_Tex tex, float cell, unsigned flags, PG_Color alb, bool occ, bool bottom)
{
    Part *p = part_new(v, tex, flags);
    part_box(p, lo, hi, cell, bottom);
    if (occ) venue_occ_box(v, lo, hi, alb);
    return p;
}

/* ------------------------------------------------------------ ray casting */
static bool ray_box(PG_V3 o, PG_V3 d, const Occ *b, float tmax, float *tout, int *axis)
{
    float t0 = 0.0f, t1 = tmax; int ax = 0;
    const float oo[3] = { o.x, o.y, o.z }, dd[3] = { d.x, d.y, d.z }, lo[3] = { b->lo.x, b->lo.y, b->lo.z }, hi[3] = { b->hi.x, b->hi.y, b->hi.z };
    for (int i = 0; i < 3; i++) {
        if (fabsf(dd[i]) < 1e-7f) { if (oo[i] < lo[i] || oo[i] > hi[i]) return false; continue; }
        float inv = 1.0f / dd[i], ta = (lo[i] - oo[i]) * inv, tb = (hi[i] - oo[i]) * inv;
        if (ta > tb) { float tt = ta; ta = tb; tb = tt; }
        if (ta > t0) { t0 = ta; ax = i; }
        if (tb < t1) t1 = tb;
        if (t0 > t1) return false;
    }
    if (t0 <= 0.0f) return false;
    *tout = t0; if (axis) *axis = ax;
    return true;
}

static bool ray_sph(PG_V3 o, PG_V3 d, const OccS *s, float tmax, float *tout)
{
    PG_V3 oc = pg_v3_sub(o, s->c);
    float b = pg_v3_dot(oc, d), c = pg_v3_dot(oc, oc) - s->r * s->r, disc = b * b - c;
    if (disc < 0) return false;
    float t = -b - sqrtf(disc);
    if (t <= 0 || t > tmax) return false;
    *tout = t; return true;
}

static bool occluded(const Venue *v, PG_V3 o, PG_V3 d, float tmax)
{
    float t;
    for (int i = 0; i < v->no; i++) if (ray_box(o, d, &v->occ[i], tmax, &t, NULL)) return true;
    for (int i = 0; i < v->ns; i++) if (ray_sph(o, d, &v->sph[i], tmax, &t)) return true;
    return false;
}

typedef struct { bool hit; PG_V3 n; PG_Color alb; } Hit;
static Hit trace(const Venue *v, PG_V3 o, PG_V3 d)
{
    Hit h = { false, { 0, 1, 0 }, { 0, 0, 0, 0 } };
    float best = 1e9f, t; int ax;
    for (int i = 0; i < v->no; i++) if (ray_box(o, d, &v->occ[i], best, &t, &ax) && t < best) {
        best = t; h.hit = true; h.alb = v->occ[i].alb;
        float dd[3] = { d.x, d.y, d.z }, nn[3] = { 0, 0, 0 }; nn[ax] = dd[ax] > 0 ? -1.0f : 1.0f;
        h.n = pg_v3(nn[0], nn[1], nn[2]);
    }
    for (int i = 0; i < v->ns; i++) if (ray_sph(o, d, &v->sph[i], best, &t) && t < best) {
        best = t; h.hit = true; h.alb = v->sph[i].alb;
        h.n = pg_v3_norm(pg_v3_sub(pg_v3_add(o, pg_v3_scale(d, t)), v->sph[i].c));
    }
    return h;
}

#define NR 12
static PG_V3 tdir[NR];

static PG_V3 sky_rad(const Key *k, PG_V3 d)
{
    float up = d.y > 0 ? sqrtf(d.y) : 0;
    PG_V3 hor = pg_v3(k->hor.r / 255.0f, k->hor.g / 255.0f, k->hor.b / 255.0f), zen = pg_v3(k->zen.r / 255.0f, k->zen.g / 255.0f, k->zen.b / 255.0f);
    PG_V3 c = pg_v3_lerp(hor, zen, up);
    if (d.y < 0) c = pg_v3_scale(hor, 0.5f);
    return pg_v3_scale(c, k->amb);
}

void venue_bake(Venue *v)
{
    for (int i = 0; i < NR; i++) {
        float u = ((float)i + 0.5f) / NR, r = sqrtf(u), phi = (float)i * 2.39996323f;
        tdir[i] = pg_v3(r * cosf(phi), r * sinf(phi), sqrtf(1.0f - u));
    }
    const float EXPO = 1.15f;
    for (int pi = 0; pi < v->np; pi++) {
        Part *p = v->parts[pi];
        for (int n = 0; n < p->nn; n++) {
            PG_V3 P = p->pos[n], N = p->nrm[n];
            PG_V3 po = pg_v3_add(P, pg_v3_scale(N, 2.0f));
            PG_V3 T = fabsf(N.y) < 0.9f ? pg_v3_norm(pg_v3_cross(pg_v3(0, 1, 0), N)) : pg_v3(1, 0, 0), B = pg_v3_cross(N, T);
            float rot = (float)((n * 2654435761u) >> 8 & 255) / 255.0f * PG_TAU, cr = cosf(rot), sr = sinf(rot);
            Hit hit[NR]; PG_V3 dirs[NR];
            for (int i = 0; i < NR; i++) {
                float x = tdir[i].x * cr - tdir[i].y * sr, y = tdir[i].x * sr + tdir[i].y * cr;
                dirs[i] = pg_v3_norm(pg_v3_add(pg_v3_scale(T, x), pg_v3_add(pg_v3_scale(B, y), pg_v3_scale(N, tdir[i].z))));
                hit[i] = trace(v, po, dirs[i]);
            }
            for (int k = 0; k < NK; k++) {
                const Key *K = &g_keys[k];
                PG_V3 sc = pg_v3(K->sun_col.r / 255.0f, K->sun_col.g / 255.0f, K->sun_col.b / 255.0f), L = pg_v3(0, 0, 0);
                float sun_e = K->sun_i;
                if (sun_e > 0.01f) {
                    float ndl = pg_v3_dot(N, K->sun);
                    if (ndl > 0 && !occluded(v, po, K->sun, 1e5f)) L = pg_v3_scale(sc, sun_e * ndl);
                }
                PG_V3 skyavg = pg_v3_scale(pg_v3_add(sky_rad(K, pg_v3(0, 1, 0)), sky_rad(K, pg_v3(1, 0.2f, 0))), 0.5f), amb = pg_v3(0, 0, 0);
                for (int i = 0; i < NR; i++) {
                    if (!hit[i].hit) amb = pg_v3_add(amb, sky_rad(K, dirs[i]));
                    else {
                        float sd = fmaxf(0.0f, pg_v3_dot(hit[i].n, K->sun)) * sun_e * 0.80f;
                        PG_V3 E = pg_v3_add(pg_v3_scale(skyavg, 0.95f), pg_v3_scale(sc, sd));
                        amb = pg_v3_add(amb, pg_v3(E.x * hit[i].alb.r / 255.0f, E.y * hit[i].alb.g / 255.0f, E.z * hit[i].alb.b / 255.0f));
                    }
                }
                L = pg_v3_add(L, pg_v3_scale(amb, 1.0f / NR));
                for (int li = 0; li < v->nl; li++) {
                    const Lamp *lp = &v->lamp[li];
                    if (lp->k[k] < 0.01f) continue;
                    PG_V3 d = pg_v3_sub(lp->pos, po); float dist = pg_v3_len(d); d = pg_v3_scale(d, 1.0f / dist);
                    float ndl = pg_v3_dot(N, d);
                    if (ndl <= 0 || occluded(v, po, d, dist - 3.0f)) continue;
                    float att = 1.0f / (1.0f + (dist / lp->rad) * (dist / lp->rad));
                    L = pg_v3_add(L, pg_v3_scale(pg_v3(lp->col.r / 255.0f, lp->col.g / 255.0f, lp->col.b / 255.0f), lp->k[k] * ndl * att * 3.2f));
                }
                float c3[3] = { L.x * EXPO, L.y * EXPO, L.z * EXPO };
                for (int c = 0; c < 3; c++) {
                    float q = powf(c3[c] > 1 ? 1 : c3[c], 0.88f);
                    p->lit[((size_t)n * NK + (size_t)k) * 3 + (size_t)c] = (uint8_t)(q * 255.0f + 0.5f);
                }
            }
        }
    }
    for (int pi = 0; pi < v->np; pi++) { v->total_v += v->parts[pi]->m ? v->parts[pi]->m->nv : 0; }
}

void venue_blend(Venue *v, float day, bool all)
{
    int a, b; float f; day_ab(day, &a, &b, &f);
    int fi = (int)(f * 256.0f), gi = 256 - fi;
    int remaining = all ? v->total_v : (v->total_v + 5) / 6;
    int pi = 0, vi = v->cursor;
    int pos = 0;
    while (pi < v->np && vi >= v->parts[pi]->m->nv) { vi -= v->parts[pi]->m->nv; pi++; }
    (void)pos;
    if (pi >= v->np) { pi = 0; vi = 0; }
    while (remaining > 0 && v->np > 0) {
        Part *p = v->parts[pi];
        PG_Mesh *m = p->m;
        for (; vi < m->nv && remaining > 0; vi++, remaining--) {
            const uint8_t *A = &p->lit[((size_t)p->vnode[vi] * NK + (size_t)a) * 3], *B = &p->lit[((size_t)p->vnode[vi] * NK + (size_t)b) * 3];
            m->v[vi].c = pg_rgb((uint8_t)((A[0] * gi + B[0] * fi) >> 8), (uint8_t)((A[1] * gi + B[1] * fi) >> 8), (uint8_t)((A[2] * gi + B[2] * fi) >> 8));
        }
        if (vi >= m->nv) { vi = 0; pi++; if (pi >= v->np) pi = 0; }
        if (all && pi == 0 && vi == 0) break;
    }
    int cur = 0;
    for (int i = 0; i < pi; i++) cur += v->parts[i]->m->nv;
    v->cursor = all ? 0 : cur + vi;
}

void scene_init_keys(void) { keys_init(); }
