/* art_veh.c - vehicle mesh builder (lofted sections, panels, wheels, LOD) shared by the cars and the traffic.
 * See art.h for the model.  Everything here runs at init only.
 */
#include "art.h"

#include <stdlib.h>
#include <string.h>

const ALayout ART_LAY_CAR = { 128, 124,        /* round 2: front island 72x36 like the tail (was 48x18), flanks 96x24 (was 72x20), top 48x76 (was 36x66): lamps, grille, roundels and the windscreen get 1.3 to 2.5x the texels */
    { { 0, 76, 96, 24 }, { 0, 100, 96, 24 } }, { 76, 0, 48, 76 }, { 0, 40, 72, 36 }, { 0, 0, 72, 40 },
    { 98, 76, 16, 16 }, { 98, 92, 12, 6 }, { 98, 98, 12, 6 }, { 98, 104, 12, 6 }, { 98, 112, 6, 6 }, { 104, 112, 6, 6 } };
const ALayout ART_LAY_SMALL = { 96, 64,
    { { 0, 28, 60, 16 }, { 0, 44, 60, 16 } }, { 72, 0, 24, 64 }, { 48, 0, 24, 22 }, { 0, 0, 48, 28 },
    { 60, 22, 12, 12 }, { 0, 60, 16, 4 }, { 60, 40, 12, 10 }, { 60, 50, 12, 8 }, { 60, 34, 6, 6 }, { 66, 34, 6, 6 } };
const ALayout ART_LAY_BIG = { 128, 64,
    { { 0, 0, 128, 16 }, { 0, 16, 128, 16 } }, { 96, 32, 32, 32 }, { 48, 32, 32, 24 }, { 0, 32, 48, 32 },
    { 80, 32, 16, 16 }, { 48, 56, 16, 8 }, { 64, 56, 16, 8 }, { 80, 48, 16, 8 }, { 80, 56, 8, 8 }, { 88, 56, 8, 8 } };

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

float art_crown(const VDef *d, const ASec *s)
{
    float c = d->crown > 0.0f ? d->crown : 0.035f;
    return c * fminf(1.0f, s->wr / 0.6f);
}

int art_ring_pt(const ASec *s, int i, float crown, float *x, float *y)
{
    switch (i) {
        case 0: *x = -s->ws; *y = s->ys; break;
        case 1: *x = -s->wf; *y = s->yf; break;
        case 2: *x = -s->wb; *y = s->yb; break;
        case 3: *x = -s->wr; *y = s->yr; break;
        case 4: *x = 0.0f;   *y = s->yr + crown; break;
        case 5: *x =  s->wr; *y = s->yr; break;
        case 6: *x =  s->wb; *y = s->yb; break;
        case 7: *x =  s->wf; *y = s->yf; break;
        default: *x = s->ws; *y = s->ys; break;
    }
    return 1;
}

static void extents(const VDef *d, VMesh *m)
{
    m->zmin = d->sec[0].z; m->zmax = d->sec[d->nsec - 1].z;
    float wm = 0.1f, hs = 0.1f;
    for (int i = 0; i < d->nsec; i++) {
        const ASec *s = &d->sec[i];
        wm = fmaxf(wm, fmaxf(fmaxf(s->ws, s->wf), fmaxf(s->wb, s->wr)));
        hs = fmaxf(hs, fmaxf(s->yb, s->yr + art_crown(d, s)));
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
ARect art_rect(const ALayout *L, int kind) { return *rect_of(L, kind); }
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

static PG_V3 ring_pt(const VDef *d, const ASec *s, int i)
{
    float x, y;
    art_ring_pt(s, i, art_crown(d, s), &x, &y);
    return pg_v3(x, y, s->z);
}
static float ring_ao(int i, int bumper)
{
    static const float ao[9] = { 0.55f, 0.88f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.88f, 0.55f };
    float k = ao[i % 9];
    return bumper ? k * 0.94f : k;
}

typedef struct { BR_MB *grp[AP_PANELS + 1]; BR_MB *full; } Out;

static int group_of(const VDef *d, int s, int q, int nstr)
{
    if (s == 0) return AP_FBUMP;
    if (s == nstr - 1) return AP_RBUMP;
    if (d->bonnet0 >= 0 && s >= d->bonnet0 && s < d->bonnet1 && q >= 2 && q <= 5) return AP_BONNET;
    if (d->boot0 >= 0 && s >= d->boot0 && s < d->boot1 && q >= 2 && q <= 5) return AP_BOOT;
    if (d->door0 >= 0 && s >= d->door0 && s < d->door1) { if (q == 1 || q == 2) return AP_DOOR_L; if (q == 5 || q == 6) return AP_DOOR_R; }
    return AP_PANELS;
}

/* the loft: sections `sel[0..ns)` (indices into d->sec), ring points `ring[0..nr)` (indices 0..7) */
static void loft(const VDef *d, const VMesh *m, const int *sel, int ns, const int *ring, int nr, Out *o, int lod0)
{
    int nstr = ns - 1, nq = nr - 1;
    PG_V3 P[ART_MAXSEC][ART_NR];
    PG_V3 F[ART_MAXSEC][ART_NR - 1];
    for (int a = 0; a < ns; a++) for (int i = 0; i < nr; i++) P[a][i] = ring_pt(d, &d->sec[sel[a]], ring[i]);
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
            if (fabsf(fq.z) > 0.50f) kind = fq.z < 0 ? K_FRONT : K_REAR;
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
                        if (q2 != q && d->crisp && (ring[b] == 2 || ring[b] == 3 || ring[b] == 5 || ring[b] == 6)) continue;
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
static void add_pipe(Out *o, int grp, PG_V3 a, PG_V3 b, float r, int n, BR_UV uv)
{
    br_mb_prism(o->grp[grp], a, b, r, r, n, uv, pg_rgb(240, 240, 240), 0);
    br_mb_prism(o->full, a, b, r, r, n, uv, pg_rgb(240, 240, 240), 0);
}

static void extras(const VDef *d, const VMesh *m, Out *o)
{
    const ALayout *L = d->lay;
    BR_UV dark = tile_uv(L, L->dark), sw = tile_uv(L, L->swatch), ch = tile_uv(L, L->chrome);
    const ASec *tail = &d->sec[d->wing_sec > 0 ? d->wing_sec : d->nsec - 2], *last = &d->sec[d->nsec - 1], *roof = &d->sec[d->s_roof_r];
    float wm = m->wm;
    float tcr = art_crown(d, tail);
    if (d->wing == 1) {                                   /* duck tail lip on the boot deck */
        add_box(o, AP_BOOT, pg_v3(0, tail->yr + tcr + 0.025f, tail->z - 0.04f), tail->wr * 1.30f, 0.028f, 0.09f, sw, 0);
    } else if (d->wing == 2) {                            /* big wing on two struts with end plates */
        float y = tail->yr + 0.36f, z = tail->z + 0.02f, hw = fminf(wm * 0.90f, tail->wf * 1.0f);
        add_box(o, AP_BOOT, pg_v3(0, y, z), hw, 0.022f, 0.115f, dark, 0);
        for (int sd = -1; sd <= 1; sd += 2) {
            add_box(o, AP_BOOT, pg_v3(sd * (hw + 0.012f), y + 0.015f, z), 0.012f, 0.085f, 0.15f, sw, 0);
            add_box(o, AP_BOOT, pg_v3(sd * hw * 0.5f, 0.5f * (y + tail->yr + tcr) - 0.01f, z), 0.022f, 0.5f * (y - tail->yr - tcr) - 0.02f, 0.045f, ch, 1);
        }
    } else if (d->wing == 3) {                            /* twin fins and a lip */
        float z = tail->z - 0.02f;
        add_box(o, AP_BOOT, pg_v3(0, tail->yr + tcr + 0.025f, z), tail->wr * 1.1f, 0.022f, 0.10f, dark, 0);
        for (int sd = -1; sd <= 1; sd += 2)
            add_box(o, AP_BOOT, pg_v3(sd * tail->wf * 0.97f, tail->yr + 0.17f, z - 0.30f), 0.016f, 0.17f, 0.32f, sw, 0);
    } else if (d->wing == 4) {                            /* roof sign (taxi) */
        add_box(o, AP_PANELS, pg_v3(0, roof->yr + 0.07f, flerp(d->sec[d->s_roof_f].z, d->sec[d->s_roof_r].z, 0.45f)), 0.30f, 0.07f, 0.12f, sw, 0);
    } else if (d->wing == 6) {                            /* ducktail with a small blade */
        add_box(o, AP_BOOT, pg_v3(0, tail->yr + tcr + 0.05f, tail->z - 0.02f), tail->wr * 1.35f, 0.04f, 0.08f, sw, 0);
    }
    if (d->hoops) {                                       /* roll hoop behind the seats */
        const ASec *h = &d->sec[d->s_roof_r];
        float z = h->z - 0.25f, y1 = h->yr + 0.30f;
        ASec hp = art_prof(d, z);
        float y0 = hp.yb;
        add_box(o, AP_PANELS, pg_v3(0, y1, z), hp.wr + 0.04f, 0.028f, 0.035f, ch, 1);
        for (int sd = -1; sd <= 1; sd += 2)
            add_box(o, AP_PANELS, pg_v3(sd * (hp.wr + 0.02f), 0.5f * (y0 + y1) - 0.02f, z), 0.028f, 0.5f * (y1 - y0), 0.035f, ch, 1);
    }
    if (d->mirrors && d->door0 >= 0) {
        const ASec *a = &d->sec[d->door0];
        for (int sd = -1; sd <= 1; sd += 2)
            add_box(o, sd < 0 ? AP_DOOR_L : AP_DOOR_R, pg_v3(sd * (a->wb + 0.045f), a->yb + 0.07f, a->z + 0.10f), 0.065f, 0.042f, 0.035f, sw, 1);
    }
    /* exhaust tips: the fx flames start at (+-exh_x, last.ys + 0.12, last.z + 0.05) */
    if (d->exh_x > 0 && (d->style == ASTYLE_CAR || d->style == ASTYLE_TAXI)) {
        float r = d->exh_r > 0 ? d->exh_r : 0.045f;
        if (d->exh_style == 2) r *= 1.35f;
        int race = d->lay == &ART_LAY_CAR;
        for (int sd = -1; sd <= 1; sd += 2) {
            if (!race && sd < 0) continue;
            float x = sd * d->exh_x, y = last->ys + 0.12f;
            if (d->exh_style == 1) add_box(o, AP_RBUMP, pg_v3(x, y, last->z - 0.04f), r * 1.5f, r * 0.8f, 0.11f, ch, 1);
            else add_pipe(o, AP_RBUMP, pg_v3(x, y, last->z - 0.18f), pg_v3(x, y, last->z + 0.07f), r, 6, ch);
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
    if (cap) {                                    /* dished face: a fan around a hub pushed in a little */
        float xo = side * hw;
        float cx = ((float)L->rim.x + (float)L->rim.w * 0.5f) / (float)L->w, cy = ((float)L->rim.y + (float)L->rim.h * 0.5f) / (float)L->h;
        float rx = ((float)L->rim.w * 0.5f - 0.7f) / (float)L->w, ry = ((float)L->rim.h * 0.5f - 0.7f) / (float)L->h;
        float dish = fminf(0.045f, hw * 0.4f);
        PG_Color wc = pg_rgb(255, 255, 255);
        int ids[24];
        int nn = n > 24 ? 24 : n;
        int hub = br_mb_vertex(mb, pg_v3(xo - side * dish, 0, 0), pg_v3((float)side, 0, 0), cx, cy, wc);
        for (int i = 0; i < nn; i++) {
            float a = PG_TAU * (float)i / (float)nn, ca = cosf(a), sa = sinf(a);
            PG_V3 nv = pg_v3_norm(pg_v3((float)side, ca * 0.35f, sa * 0.35f));
            ids[i] = br_mb_vertex(mb, pg_v3(xo, ca * R, sa * R), nv, cx + ca * rx, cy + sa * ry, wc);
        }
        for (int i = 0; i < nn; i++) {
            int j = (i + 1) % nn;
            PG_V3 pa = pg_v3(xo - side * dish, 0, 0);
            float a0 = PG_TAU * (float)i / (float)nn, a1 = PG_TAU * (float)j / (float)nn;
            PG_V3 pb = pg_v3(xo, cosf(a0) * R, sinf(a0) * R), pc = pg_v3(xo, cosf(a1) * R, sinf(a1) * R);
            PG_V3 g = pg_v3_cross(pg_v3_sub(pb, pa), pg_v3_sub(pc, pa));
            if (g.x * (float)side >= 0) br_mb_index(mb, hub, ids[i], ids[j]); else br_mb_index(mb, hub, ids[j], ids[i]);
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
    int sel[ART_MAXSEC], ring[ART_NR] = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
    for (int i = 0; i < d->nsec; i++) sel[i] = i;
    loft(d, out, sel, d->nsec, ring, ART_NR, &o, 1);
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

    /* LOD 1: same silhouette, fewer sections and no roof crown; the tail lamps live in the texture */
    {
        BR_MB *mb = br_mb_new();
        Out o1; for (int g = 0; g <= AP_PANELS; g++) o1.grp[g] = mb; o1.full = NULL;
        int s1[ART_MAXSEC], n1 = 0;
        for (int i = 0; i < ART_MAXSEC && d->lod1_sec[i] >= 0; i++) s1[n1++] = d->lod1_sec[i];
        int ring1[8] = { 0, 1, 2, 3, 5, 6, 7, 8 };
        loft(d, out, s1, n1, ring1, 8, &o1, 0);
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
        if (d->wing == 2 || d->wing == 3 || d->wing == 6) {          /* a single flat plane for the wing */
            const ALayout *L = d->lay;
            BR_UV dark = tile_uv(L, L->dark);
            const ASec *tail = &d->sec[d->wing_sec > 0 ? d->wing_sec : d->nsec - 2];
            float y = tail->yr + (d->wing == 2 ? 0.36f : 0.12f), hw = tail->wf * (d->wing == 2 ? 0.95f : 1.0f);
            PG_V3 p[4] = { pg_v3(-hw, y, tail->z - 0.12f), pg_v3(-hw, y, tail->z + 0.12f), pg_v3(hw, y, tail->z + 0.12f), pg_v3(hw, y, tail->z - 0.12f) };
            PG_V3 hint = pg_v3(0, 1, 0);
            br_mb_quad_uv(mb, p, dark, NULL, &hint, 1);
        }
        out->lod1 = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
        br_mb_free(mb);
        out->tris_lod1 = out->lod1->ni / 3;
        int n5 = d->nax > 2 ? 4 : d->wseg > 6 ? 6 : 5;
        out->wheel1[0] = build_wheel(d, -1, n5, 1);
        out->wheel1[1] = build_wheel(d, 1, n5, 1);
        out->tris_wheel1 = out->wheel1[0]->ni / 3;
    }
    out->tris_total = out->tris_full + out->tris_wheel * 2 * d->nax;
    out->tris_total1 = out->tris_lod1 + out->tris_wheel1 * 2 * d->nax;
    art_veh_bake(d, out);
}

void art_veh_free(VMesh *m)
{
    pg_mesh_free(m->full); pg_mesh_free(m->hull); pg_mesh_free(m->inner); pg_mesh_free(m->lod1);
    for (int g = 0; g < AP_PANELS; g++) pg_mesh_free(m->panel[g]);
    for (int i = 0; i < 2; i++) { pg_mesh_free(m->wheel[i]); pg_mesh_free(m->wheel1[i]); }
    for (int k = 0; k < 5; k++) free(m->bake[k]);
    memset(m, 0, sizeof *m);
}
