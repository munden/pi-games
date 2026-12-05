/* art_veh.c - vehicle mesh builder (lofted sections, panels, wheels, LOD) shared by the cars and the traffic.
 * See art.h for the model.  Everything here runs at init only.
 */
#include "art.h"

#include <stdlib.h>
#include <string.h>

const ALayout ART_LAY_CAR = { 128, 64,
    { { 0, 0, 64, 24 }, { 0, 24, 64, 24 } }, { 64, 0, 32, 64 }, { 96, 0, 32, 24 }, { 96, 24, 32, 24 },
    { 0, 48, 16, 16 }, { 16, 48, 16, 8 }, { 16, 56, 8, 8 }, { 24, 56, 8, 8 }, { 32, 48, 16, 16 } };
const ALayout ART_LAY_SMALL = { 96, 48,
    { { 0, 0, 48, 18 }, { 0, 18, 48, 18 } }, { 48, 0, 24, 48 }, { 72, 0, 24, 18 }, { 72, 18, 24, 18 },
    { 0, 36, 12, 12 }, { 12, 36, 12, 6 }, { 12, 42, 6, 6 }, { 18, 42, 6, 6 }, { 24, 36, 12, 12 } };

enum { K_SIDE_L, K_SIDE_R, K_TOP, K_FRONT, K_REAR };

static inline float fclampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float flerp(float a, float b, float t) { return a + (b - a) * t; }

/* section interpolated at z */
ASec art_prof(const VDef *d, float z)
{
    int n = d->nsec;
    if (z <= d->sec[0].z) return d->sec[0];
    if (z >= d->sec[n - 1].z) return d->sec[n - 1];
    int k = 0;
    while (k + 2 < n && z > d->sec[k + 1].z) k++;
    const ASec *a = &d->sec[k], *b = &d->sec[k + 1];
    float t = (b->z - a->z) > 1e-6f ? (z - a->z) / (b->z - a->z) : 0.0f;
    ASec o;
    o.z = z; o.ws = flerp(a->ws, b->ws, t); o.ys = flerp(a->ys, b->ys, t); o.wf = flerp(a->wf, b->wf, t); o.yf = flerp(a->yf, b->yf, t);
    o.wb = flerp(a->wb, b->wb, t); o.yb = flerp(a->yb, b->yb, t); o.wr = flerp(a->wr, b->wr, t); o.yr = flerp(a->yr, b->yr, t); o.hard = 0;
    return o;
}

static void extents(const VDef *d, VMesh *m)
{
    m->zmin = d->sec[0].z; m->zmax = d->sec[d->nsec - 1].z;
    float wm = 0.1f, hs = 0.1f;
    for (int i = 0; i < d->nsec; i++) {
        const ASec *s = &d->sec[i];
        wm = fmaxf(wm, fmaxf(fmaxf(s->ws, s->wf), fmaxf(s->wb, s->wr)));
        hs = fmaxf(hs, fmaxf(s->yb, s->yr));
    }
    for (int a = 0; a < d->nax; a++) wm = fmaxf(wm, d->axx[a] + d->wheel_w * 0.5f);
    m->wm = wm; m->hs = hs + 0.06f; m->hf = m->hs;
}

/* ---------------------------------------------------------------- projections (pixel space of the sheet) */
static void proj(const VDef *d, const VMesh *m, int kind, PG_V3 p, float *px, float *py)
{
    const ALayout *L = d->lay;
    float Lz = m->zmax - m->zmin, u = (p.z - m->zmin) / Lz;
    switch (kind) {
        case K_SIDE_L: case K_SIDE_R: {
            const ARect *r = &L->side[kind == K_SIDE_R];
            if (kind == K_SIDE_R) u = 1.0f - u;
            *px = r->x + u * r->w; *py = r->y + (1.0f - p.y / m->hs) * r->h; break; }
        case K_TOP:   *px = L->top.x + (p.x + m->wm) / (2 * m->wm) * L->top.w; *py = L->top.y + u * L->top.h; break;
        case K_FRONT: *px = L->front.x + (1.0f - (p.x + m->wm) / (2 * m->wm)) * L->front.w; *py = L->front.y + (1.0f - p.y / m->hs) * L->front.h; break;
        default:      *px = L->rear.x + (p.x + m->wm) / (2 * m->wm) * L->rear.w; *py = L->rear.y + (1.0f - p.y / m->hs) * L->rear.h; break;
    }
}
static const ARect *rect_of(const ALayout *L, int kind)
{
    switch (kind) { case K_SIDE_L: return &L->side[0]; case K_SIDE_R: return &L->side[1]; case K_TOP: return &L->top; case K_FRONT: return &L->front; default: return &L->rear; }
}
static void uv_of(const VDef *d, const VMesh *m, int kind, PG_V3 p, float *u, float *v)
{
    float px, py;
    proj(d, m, kind, p, &px, &py);
    const ARect *r = rect_of(d->lay, kind);
    px = fclampf(px, (float)r->x + 0.5f, (float)(r->x + r->w) - 0.5f);
    py = fclampf(py, (float)r->y + 0.5f, (float)(r->y + r->h) - 0.5f);
    *u = px / (float)d->lay->w; *v = py / (float)d->lay->h;
}
static BR_UV tile_uv(const ALayout *L, ARect r)
{
    BR_UV t = { ((float)r.x + 0.5f) / (float)L->w, ((float)r.y + 0.5f) / (float)L->h, ((float)(r.x + r.w) - 0.5f) / (float)L->w, ((float)(r.y + r.h) - 0.5f) / (float)L->h };
    return t;
}

/* ---------------------------------------------------------------- emission helpers */
static void quad_out(BR_MB *a, BR_MB *b, const PG_V3 p[4], const PG_V3 n[4], const float uv[8], const PG_Color c[4])
{
    PG_V3 avg = pg_v3_norm(pg_v3_add(pg_v3_add(n[0], n[1]), pg_v3_add(n[2], n[3])));
    PG_V3 g1 = pg_v3_cross(pg_v3_sub(p[1], p[0]), pg_v3_sub(p[2], p[0])), g2 = pg_v3_cross(pg_v3_sub(p[2], p[0]), pg_v3_sub(p[3], p[0]));
    int ok1 = pg_v3_dot(g1, g1) > 1e-9f, ok2 = pg_v3_dot(g2, g2) > 1e-9f;
    if (!ok1 && !ok2) return;
    BR_MB *mbs[2] = { a, b };
    for (int k = 0; k < 2; k++) {
        BR_MB *mb = mbs[k];
        if (!mb) continue;
        int id[4];
        for (int i = 0; i < 4; i++) id[i] = br_mb_vertex(mb, p[i], n[i], uv[i * 2], uv[i * 2 + 1], c[i]);
        if (ok1) { if (pg_v3_dot(g1, avg) >= 0) br_mb_index(mb, id[0], id[1], id[2]); else br_mb_index(mb, id[0], id[2], id[1]); }
        if (ok2) { if (pg_v3_dot(g2, avg) >= 0) br_mb_index(mb, id[0], id[2], id[3]); else br_mb_index(mb, id[0], id[3], id[2]); }
    }
}
static void tri_out(BR_MB *a, BR_MB *b, const PG_V3 p[3], PG_V3 n, const float uv[6], PG_Color c)
{
    PG_V3 g = pg_v3_cross(pg_v3_sub(p[1], p[0]), pg_v3_sub(p[2], p[0]));
    if (pg_v3_dot(g, g) < 1e-9f) return;
    BR_MB *mbs[2] = { a, b };
    for (int k = 0; k < 2; k++) {
        BR_MB *mb = mbs[k];
        if (!mb) continue;
        int id[3];
        for (int i = 0; i < 3; i++) id[i] = br_mb_vertex(mb, p[i], n, uv[i * 2], uv[i * 2 + 1], c);
        if (pg_v3_dot(g, n) >= 0) br_mb_index(mb, id[0], id[1], id[2]); else br_mb_index(mb, id[0], id[2], id[1]);
    }
}

static PG_V3 ring_pt(const ASec *s, int i)
{
    switch (i) {
        case 0: return pg_v3(-s->ws, s->ys, s->z);
        case 1: return pg_v3(-s->wf, s->yf, s->z);
        case 2: return pg_v3(-s->wb, s->yb, s->z);
        case 3: return pg_v3(-s->wr, s->yr, s->z);
        case 4: return pg_v3( s->wr, s->yr, s->z);
        case 5: return pg_v3( s->wb, s->yb, s->z);
        case 6: return pg_v3( s->wf, s->yf, s->z);
        default: return pg_v3( s->ws, s->ys, s->z);
    }
}
static float ring_ao(int i, int bumper)
{
    static const float ao[8] = { 0.60f, 0.90f, 1.0f, 1.0f, 1.0f, 1.0f, 0.90f, 0.60f };
    float k = ao[i & 7];
    return bumper ? k * 0.92f : k;
}

typedef struct { BR_MB *grp[AP_PANELS + 1]; BR_MB *full; } Out;

static int group_of(const VDef *d, int s, int q, int nstr)
{
    if (s == 0) return AP_FBUMP;
    if (s == nstr - 1) return AP_RBUMP;
    if (d->bonnet0 >= 0 && s >= d->bonnet0 && s < d->bonnet1 && q >= 2 && q <= 4) return AP_BONNET;
    if (d->boot0 >= 0 && s >= d->boot0 && s < d->boot1 && q >= 2 && q <= 4) return AP_BOOT;
    if (d->door0 >= 0 && s >= d->door0 && s < d->door1) { if (q == 1 || q == 2) return AP_DOOR_L; if (q == 4 || q == 5) return AP_DOOR_R; }
    return AP_PANELS;
}

/* the loft: sections `sel[0..ns)` (indices into d->sec), ring points `ring[0..nr)` (indices 0..7) */
static void loft(const VDef *d, const VMesh *m, const int *sel, int ns, const int *ring, int nr, Out *o, int lod0)
{
    int nstr = ns - 1, nq = nr - 1;
    PG_V3 P[ART_MAXSEC][8];
    PG_V3 F[ART_MAXSEC][7];
    for (int a = 0; a < ns; a++) for (int i = 0; i < nr; i++) P[a][i] = ring_pt(&d->sec[sel[a]], ring[i]);
    for (int s = 0; s < nstr; s++)
        for (int q = 0; q < nq; q++) {
            PG_V3 f = pg_v3_cross(pg_v3_sub(P[s][q + 1], P[s][q]), pg_v3_sub(P[s + 1][q], P[s][q]));
            PG_V3 f2 = pg_v3_cross(pg_v3_sub(P[s + 1][q + 1], P[s + 1][q]), pg_v3_sub(P[s + 1][q], P[s][q + 1]));
            f = pg_v3_add(f, f2);
            PG_V3 cen = pg_v3_scale(pg_v3_add(pg_v3_add(P[s][q], P[s][q + 1]), pg_v3_add(P[s + 1][q], P[s + 1][q + 1])), 0.25f);
            const ASec *sa = &d->sec[sel[s]], *sb = &d->sec[sel[s + 1]];
            PG_V3 axis = pg_v3(0, 0.5f * (0.5f * (sa->ys + sa->yr) + 0.5f * (sb->ys + sb->yr)), 0.5f * (sa->z + sb->z));
            PG_V3 R = pg_v3_sub(cen, axis);
            f = pg_v3_norm(f);
            if (pg_v3_dot(f, R) < 0) f = pg_v3_scale(f, -1.0f);
            F[s][q] = f;
        }
    for (int s = 0; s < nstr; s++)
        for (int q = 0; q < nq; q++) {
            PG_V3 fq = F[s][q];
            int kind;
            if (fabsf(fq.z) > 0.80f) kind = fq.z < 0 ? K_FRONT : K_REAR;
            else if (fq.y > 0.55f) kind = K_TOP;
            else {
                float cx = P[s][q].x + P[s][q + 1].x + P[s + 1][q].x + P[s + 1][q + 1].x;
                kind = cx < 0 ? K_SIDE_L : K_SIDE_R;
            }
            int g = lod0 ? group_of(d, s, q, nstr) : AP_PANELS;
            PG_V3 pt[4], nr4[4]; float uv[8]; PG_Color col[4];
            int cs[4] = { s, s, s + 1, s + 1 }, cq[4] = { q, q + 1, q + 1, q };
            for (int k = 0; k < 4; k++) {
                int a = cs[k], b = cq[k];
                pt[k] = P[a][b];
                PG_V3 acc = pg_v3(0, 0, 0);
                for (int da = -1; da <= 0; da++)
                    for (int db = -1; db <= 0; db++) {
                        int s2 = a + da, q2 = b + db;
                        if (s2 < 0 || s2 >= nstr || q2 < 0 || q2 >= nq) continue;
                        if (s2 != s && d->sec[sel[a]].hard) continue;
                        if (q2 != q && d->crisp && (ring[b] == 3 || ring[b] == 4 || ring[b] == 2)) continue;
                        acc = pg_v3_add(acc, F[s2][q2]);
                    }
                nr4[k] = pg_v3_norm(pg_v3_len(acc) > 1e-6f ? acc : fq);
                uv_of(d, m, kind, pt[k], &uv[k * 2], &uv[k * 2 + 1]);
                float ao = ring_ao(ring[b], g == AP_FBUMP || g == AP_RBUMP);
                uint8_t v = (uint8_t)(255.0f * ao);
                col[k] = pg_rgb(v, v, v);
            }
            quad_out(o->grp[g], o->full, pt, nr4, uv, col);
        }
    /* end caps */
    for (int end = 0; end < 2; end++) {
        int a = end ? ns - 1 : 0;
        PG_V3 n = pg_v3(0, 0.12f, end ? 1.0f : -1.0f);
        n = pg_v3_norm(n);
        for (int i = 1; i + 1 < nr; i++) {
            PG_V3 tp[3] = { P[a][0], P[a][i], P[a][i + 1] };
            float uv[6];
            for (int k = 0; k < 3; k++) uv_of(d, m, end ? K_REAR : K_FRONT, tp[k], &uv[k * 2], &uv[k * 2 + 1]);
            tri_out(o->grp[lod0 ? (end ? AP_RBUMP : AP_FBUMP) : AP_PANELS], o->full, tp, n, uv, pg_rgb(235, 235, 235));
        }
    }
}

static void floor_quads(const VDef *d, const VMesh *m, Out *o, int lod0)
{
    const ALayout *L = d->lay;
    BR_UV t = tile_uv(L, L->floor);
    float uv[8] = { t.u0, t.v1, t.u1, t.v1, t.u1, t.v0, t.u0, t.v0 };
    PG_Color w[4] = { pg_rgb(255, 255, 255), pg_rgb(255, 255, 255), pg_rgb(255, 255, 255), pg_rgb(255, 255, 255) };
    PG_V3 dn[4] = { pg_v3(0, -1, 0), pg_v3(0, -1, 0), pg_v3(0, -1, 0), pg_v3(0, -1, 0) };
    (void)m;
    int n = d->nsec;
    int ranges[3][2] = { { 0, 1 }, { 1, n - 2 }, { n - 2, n - 1 } };
    int nr = lod0 ? 3 : 1;
    if (!lod0) { ranges[0][0] = 0; ranges[0][1] = n - 1; }
    for (int r = 0; r < nr; r++) {
        const ASec *a = &d->sec[ranges[r][0]], *b = &d->sec[ranges[r][1]];
        PG_V3 p[4] = { pg_v3(-a->ws, a->ys, a->z), pg_v3(a->ws, a->ys, a->z), pg_v3(b->ws, b->ys, b->z), pg_v3(-b->ws, b->ys, b->z) };
        quad_out(o->grp[AP_PANELS], o->full, p, dn, uv, w);
    }
}

/* boxes and little parts */
static void add_box(Out *o, int grp, PG_V3 c, float hx, float hy, float hz, BR_UV uv, int open_bottom)
{
    PG_V3 x = pg_v3(1, 0, 0), y = pg_v3(0, 1, 0), z = pg_v3(0, 0, 1);
    br_mb_box(o->grp[grp], c, x, y, z, hx, hy, hz, uv, pg_rgb(235, 235, 235), open_bottom);
    br_mb_box(o->full, c, x, y, z, hx, hy, hz, uv, pg_rgb(235, 235, 235), open_bottom);
}
static void add_quad2(Out *o, int grp, const PG_V3 p[4], BR_UV uv)
{
    PG_V3 hint = pg_v3_norm(pg_v3_cross(pg_v3_sub(p[1], p[0]), pg_v3_sub(p[2], p[0])));
    br_mb_quad_uv(o->grp[grp], p, uv, NULL, &hint, 1);
    br_mb_quad_uv(o->full, p, uv, NULL, &hint, 1);
}

static void extras(const VDef *d, const VMesh *m, Out *o)
{
    const ALayout *L = d->lay;
    BR_UV dark = tile_uv(L, L->dark), sw = tile_uv(L, L->swatch);
    const ASec *tail = &d->sec[d->nsec - 2], *roof = &d->sec[d->s_roof_r];
    float wm = m->wm;
    if (d->wing == 1) {                                   /* duck tail lip on the boot deck */
        add_box(o, AP_BOOT, pg_v3(0, tail->yr + 0.04f, tail->z - 0.02f), tail->wr * 1.25f, 0.03f, 0.10f, sw, 0);
    } else if (d->wing == 2) {                            /* big wing on two struts */
        float y = tail->yr + 0.34f, z = tail->z + 0.02f, hw = fminf(wm * 0.86f, tail->wf * 0.98f);
        add_box(o, AP_BOOT, pg_v3(0, y, z), hw, 0.028f, 0.17f, dark, 0);
        for (int sd = -1; sd <= 1; sd += 2) {
            PG_V3 p[4] = { pg_v3(sd * hw * 0.55f, tail->yr - 0.02f, z - 0.05f), pg_v3(sd * hw * 0.55f, tail->yr - 0.02f, z + 0.05f), pg_v3(sd * hw * 0.55f, y, z + 0.05f), pg_v3(sd * hw * 0.55f, y, z - 0.05f) };
            add_quad2(o, AP_BOOT, p, dark);
            PG_V3 e[4] = { pg_v3(sd * hw, y - 0.07f, z - 0.17f), pg_v3(sd * hw, y - 0.07f, z + 0.17f), pg_v3(sd * hw, y + 0.07f, z + 0.17f), pg_v3(sd * hw, y + 0.07f, z - 0.17f) };
            add_quad2(o, AP_BOOT, e, sw);
        }
    } else if (d->wing == 3) {                            /* twin fins and a lip */
        float z = tail->z - 0.05f;
        add_box(o, AP_BOOT, pg_v3(0, tail->yr + 0.04f, z), tail->wr * 1.1f, 0.025f, 0.12f, dark, 0);
        for (int sd = -1; sd <= 1; sd += 2) {
            float x = sd * tail->wr * 1.05f;
            PG_V3 p[4] = { pg_v3(x, tail->yr, z - 0.5f), pg_v3(x, tail->yr, z + 0.16f), pg_v3(x, tail->yr + 0.42f, z + 0.16f), pg_v3(x, tail->yr + 0.12f, z - 0.5f) };
            add_quad2(o, AP_BOOT, p, sw);
        }
    } else if (d->wing == 4) {                            /* roof sign (taxi) */
        add_box(o, AP_PANELS, pg_v3(0, roof->yr + 0.07f, flerp(d->sec[d->s_roof_f].z, d->sec[d->s_roof_r].z, 0.45f)), 0.30f, 0.07f, 0.12f, sw, 0);
    }
    if (d->mirrors && d->door0 >= 0) {
        const ASec *a = &d->sec[d->door0];
        for (int sd = -1; sd <= 1; sd += 2) {
            float x = sd * (a->wb + 0.02f);
            PG_V3 p[4] = { pg_v3(x, a->yb + 0.02f, a->z - 0.02f), pg_v3(x + sd * 0.13f, a->yb + 0.03f, a->z + 0.06f), pg_v3(x + sd * 0.13f, a->yb + 0.12f, a->z + 0.06f), pg_v3(x, a->yb + 0.12f, a->z - 0.02f) };
            add_quad2(o, sd < 0 ? AP_DOOR_L : AP_DOOR_R, p, sw);
        }
    }
}

static void inner_box(const VDef *d, const VMesh *m, Out *o)
{
    const ALayout *L = d->lay;
    BR_UV dark = tile_uv(L, L->dark);
    int a = 1, b = d->nsec - 2;
    float z0 = d->sec[a].z + 0.1f, z1 = d->sec[b].z - 0.1f;
    float wmax = 0, ys = 9, yb = 0;
    for (int i = a; i <= b; i++) { wmax = fmaxf(wmax, d->sec[i].wb); ys = fminf(ys, d->sec[i].ys); yb = fmaxf(yb, d->sec[i].yb); }
    PG_V3 x = pg_v3(1, 0, 0), y = pg_v3(0, 1, 0), z = pg_v3(0, 0, 1);
    br_mb_box(o->grp[AP_PANELS], pg_v3(0, 0.5f * (ys + yb) + 0.05f, 0.5f * (z0 + z1)), x, y, z, wmax * 0.80f, 0.5f * (yb - ys) - 0.02f, 0.5f * (z1 - z0), dark, pg_rgb(200, 200, 200), 1);
    (void)m;
}

/* ---------------------------------------------------------------- wheels */
static PG_Mesh *build_wheel(const VDef *d, int side, int n, int cap)
{
    const ALayout *L = d->lay;
    BR_MB *mb = br_mb_new();
    BR_UV tt = tile_uv(L, L->tread);
    float R = d->wheel_r, hw = d->wheel_w * 0.5f;
    for (int i = 0; i < n; i++) {
        float a0 = PG_TAU * (float)i / (float)n, a1 = PG_TAU * (float)(i + 1) / (float)n;
        PG_V3 p[4] = { pg_v3(-hw, cosf(a0) * R, sinf(a0) * R), pg_v3(hw, cosf(a0) * R, sinf(a0) * R), pg_v3(hw, cosf(a1) * R, sinf(a1) * R), pg_v3(-hw, cosf(a1) * R, sinf(a1) * R) };
        PG_V3 n4[4] = { pg_v3(0, cosf(a0), sinf(a0)), pg_v3(0, cosf(a0), sinf(a0)), pg_v3(0, cosf(a1), sinf(a1)), pg_v3(0, cosf(a1), sinf(a1)) };
        float uv[8] = { tt.u0, tt.v1, tt.u1, tt.v1, tt.u1, tt.v0, tt.u0, tt.v0 };
        PG_Color c[4] = { pg_rgb(255, 255, 255), pg_rgb(255, 255, 255), pg_rgb(255, 255, 255), pg_rgb(255, 255, 255) };
        quad_out(mb, NULL, p, n4, uv, c);
    }
    if (cap) {
        float xo = side * hw;
        float cx = ((float)L->rim.x + (float)L->rim.w * 0.5f) / (float)L->w, cy = ((float)L->rim.y + (float)L->rim.h * 0.5f) / (float)L->h;
        float rx = ((float)L->rim.w * 0.5f - 0.7f) / (float)L->w, ry = ((float)L->rim.h * 0.5f - 0.7f) / (float)L->h;
        for (int i = 1; i + 1 < n; i++) {
            float a[3] = { 0, PG_TAU * (float)i / (float)n, PG_TAU * (float)(i + 1) / (float)n };
            PG_V3 p[3]; float uv[6];
            for (int k = 0; k < 3; k++) {
                p[k] = pg_v3(xo, cosf(a[k]) * R, sinf(a[k]) * R);
                uv[k * 2] = cx + cosf(a[k]) * rx; uv[k * 2 + 1] = cy + sinf(a[k]) * ry;
            }
            tri_out(mb, NULL, p, pg_v3((float)side, 0, 0), uv, pg_rgb(255, 255, 255));
        }
    }
    PG_Mesh *me = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return me;
}

/* ---------------------------------------------------------------- build */
static PG_Mesh *finish_group(BR_MB *mb, PG_V3 *centre)
{
    if (br_mb_tris(mb) == 0) { if (centre) *centre = pg_v3(0, 0, 0); return NULL; }
    PG_V3 c = pg_v3(0, 0, 0);
    if (centre) {
        const PG_Vertex *v = br_mb_data(mb);
        int nv = br_mb_verts(mb);
        for (int i = 0; i < nv; i++) { c.x += v[i].x; c.y += v[i].y; c.z += v[i].z; }
        c = pg_v3_scale(c, 1.0f / (float)nv);
        *centre = c;
    }
    return br_mb_finish(mb, c, 0);
}

void art_veh_build(const VDef *d, VMesh *out)
{
    memset(out, 0, sizeof *out);
    extents(d, out);
    Out o;
    for (int g = 0; g <= AP_PANELS; g++) o.grp[g] = br_mb_new();
    o.full = br_mb_new();
    BR_MB *innermb = br_mb_new();
    int sel[ART_MAXSEC], ring[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };
    for (int i = 0; i < d->nsec; i++) sel[i] = i;
    loft(d, out, sel, d->nsec, ring, 8, &o, 1);
    floor_quads(d, out, &o, 1);
    extras(d, out, &o);
    {   Out oi = o; oi.grp[AP_PANELS] = innermb; inner_box(d, out, &oi); }
    out->full = br_mb_finish(o.full, pg_v3(0, 0, 0), 0);
    out->hull = br_mb_finish(o.grp[AP_PANELS], pg_v3(0, 0, 0), 0);
    out->inner = br_mb_finish(innermb, pg_v3(0, 0, 0), 0);
    br_mb_free(innermb);
    for (int g = 0; g < AP_PANELS; g++) out->panel[g] = finish_group(o.grp[g], &out->pcentre[g]);
    for (int g = 0; g <= AP_PANELS; g++) br_mb_free(o.grp[g]);
    br_mb_free(o.full);
    out->tris_full = out->full->ni / 3;
    out->wheel[0] = build_wheel(d, -1, d->wseg, 1);
    out->wheel[1] = build_wheel(d, 1, d->wseg, 1);
    out->tris_wheel = out->wheel[0]->ni / 3;

    /* LOD 1 */
    {
        BR_MB *mb = br_mb_new();
        Out o1; for (int g = 0; g <= AP_PANELS; g++) o1.grp[g] = mb; o1.full = NULL;
        int s1[ART_MAXSEC], n1 = 0;
        for (int i = 0; i < ART_MAXSEC && d->lod1_sec[i] >= 0; i++) s1[n1++] = d->lod1_sec[i];
        int ring1[6] = { 0, 2, 3, 4, 5, 7 };
        loft(d, out, s1, n1, ring1, 6, &o1, 0);
        /* floor */
        {
            const ALayout *L = d->lay;
            BR_UV t = tile_uv(L, L->floor);
            float uv[8] = { t.u0, t.v1, t.u1, t.v1, t.u1, t.v0, t.u0, t.v0 };
            PG_Color w[4] = { pg_rgb(255, 255, 255), pg_rgb(255, 255, 255), pg_rgb(255, 255, 255), pg_rgb(255, 255, 255) };
            PG_V3 dn[4] = { pg_v3(0, -1, 0), pg_v3(0, -1, 0), pg_v3(0, -1, 0), pg_v3(0, -1, 0) };
            const ASec *a = &d->sec[s1[0]], *b = &d->sec[s1[n1 - 1]];
            PG_V3 p[4] = { pg_v3(-a->ws, a->ys, a->z), pg_v3(a->ws, a->ys, a->z), pg_v3(b->ws, b->ys, b->z), pg_v3(-b->ws, b->ys, b->z) };
            quad_out(mb, NULL, p, dn, uv, w);
        }
        if (d->wing >= 2) {          /* a single flat plane for the wing */
            const ALayout *L = d->lay;
            BR_UV dark = tile_uv(L, L->dark);
            const ASec *tail = &d->sec[d->nsec - 2];
            float y = tail->yr + (d->wing == 2 ? 0.34f : 0.2f), hw = tail->wf * (d->wing == 2 ? 0.95f : 1.0f);
            PG_V3 p[4] = { pg_v3(-hw, y, tail->z - 0.15f), pg_v3(-hw, y, tail->z + 0.15f), pg_v3(hw, y, tail->z + 0.15f), pg_v3(hw, y, tail->z - 0.15f) };
            PG_V3 hint = pg_v3(0, 1, 0);
            br_mb_quad_uv(mb, p, dark, NULL, &hint, 1);
        }
        out->lod1 = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
        br_mb_free(mb);
        out->tris_lod1 = out->lod1->ni / 3;
        int n5 = d->wseg > 6 ? 5 : (d->wseg > 5 ? 5 : 4);
        out->wheel1[0] = build_wheel(d, -1, n5, 1);
        out->wheel1[1] = build_wheel(d, 1, n5, 1);
        out->tris_wheel1 = out->wheel1[0]->ni / 3;
    }
    out->tris_total = out->tris_full + out->tris_wheel * 2 * d->nax;
    out->tris_total1 = out->tris_lod1 + out->tris_wheel1 * 2 * d->nax;
}

void art_veh_free(VMesh *m)
{
    pg_mesh_free(m->full); pg_mesh_free(m->hull); pg_mesh_free(m->inner); pg_mesh_free(m->lod1);
    for (int g = 0; g < AP_PANELS; g++) pg_mesh_free(m->panel[g]);
    for (int i = 0; i < 2; i++) { pg_mesh_free(m->wheel[i]); pg_mesh_free(m->wheel1[i]); }
    memset(m, 0, sizeof *m);
}
