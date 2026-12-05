/* world_road.c - the road surface meshes: lane asphalt, markings / kerbs / barriers, and decals.  Profile driven: every row of a cell
 * is asked for its cross-section (br_track_xs / br_track_lanes) so lane counts 2..6, tapers, medians, parking lanes, bus lanes, tram
 * rails, edge types, roadworks, fork gores and junction boxes all come out of the same code.  On the old 2 + 2 road it produces the
 * old geometry (lane quads of 3.6 m, double centre line, dashed lane lines, kerb 2.4 m, gravel, beam or jersey barrier).
 *
 * Four road levels of detail, chosen per 24 m segment by distance (track.c):
 *   0  < 30 m   1.5 m cells, one 128 x 64 asphalt tile per lane (a texel is about 3 x 5 cm), pieces of kerb and guard rail on a 3 m grid
 *   1  < 75 m   4.8 m cells, 64 x 32 mip
 *   2  < 160 m  8 m cells, 32 x 16 mip, flat kerb and rail
 *   3  beyond   24 m cells, 16 x 8 mip
 * Asphalt is one quad per lane per cell; every quad gets a random flip so the repetition does not show, and a vertex colour made of
 * the lamp pools and a low-frequency "rubber / sun" noise, which gives broad worn patches that Gouraud interpolates smoothly.
 * Markings, kerbs and barriers are separate geometry (crisp, never stretched), decals (skids, manholes, arrows, patches) go in a
 * third mesh with alpha.  All of it is baked into segment-local meshes by track.c. */
#include "track_priv.h"

const float W_RCELL[4] = { 1.5f, 4.8f, 8.0f, 24.0f };

typedef struct { int tun, lod; } CC;
typedef struct { BR_TrackPoint p; BR_RoadXS x; float mh, lw; } Row;

static inline float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static inline float clamp01(float t) { return t < 0 ? 0 : t > 1 ? 1 : t; }
static PG_V3 rowh(const BR_TrackPoint *p, float d, float dy) { PG_V3 v = pg_v3_add(p->pos, pg_v3_scale(p->right, d)); v.y += dy; return v; }
static PG_V3 hright(const BR_TrackPoint *p) { return pg_v3_norm(pg_v3(-p->tan.z, 0, p->tan.x)); }

static void row_at(Row *r, float s)
{
    br_track_at(s, &r->p); br_track_xs(s, &r->x);
    r->mh = r->p.med_half; r->lw = r->x.lane_w > 0.5f ? r->x.lane_w : 3.6f;
}
static float lane_w_r(const Row *r, int i) { return r->lw * clamp01(r->x.nr_f - (float)i); }
static float lane_w_l(const Row *r, int i) { return r->lw * clamp01(r->x.nl_f - (float)i); }
static float redge(const Row *r) { return r->mh + r->lw * r->x.nr_f; }        /* outer edge of the right lanes (before parking) */
static float ledge(const Row *r) { return -(r->mh + r->lw * r->x.nl_f); }

static PG_Color tintc(PG_Color c, int r, int g, int b) { return pg_rgb((uint8_t)(c.r * r / 255), (uint8_t)(c.g * g / 255), (uint8_t)(c.b * b / 255)); }

static float tun_lamp(float s, int lod)
{
    if (lod > 0) return 0.78f;
    float ph = fmodf(s, 12.0f) / 12.0f;
    float t = ph < 0.5f ? ph * 2 : (1 - ph) * 2;
    return 1.0f - 0.5f * t;
}

static float under_dark(float s)
{
    float f = 1.0f, u0, u1;
    if (strand_of(s) != 0) return f;
    for (int n = 0; br_track_feature(BR_TF_UNDERPASS, n, &u0, &u1); n++) {
        float mid = 0.5f * (u0 + u1), ds = fabsf(br_track_delta(mid, s));
        f *= 1.0f - 0.55f * smooth01(1.0f - ds / 12.0f);
    }
    return f;
}

/* worn patches: bilinear hash lattice, 3 m along and one lane across, so the same place looks the same at every level of detail */
static float surf_noise(float s, float d, int lod)
{
    static const float amp[4] = { 0.15f, 0.13f, 0.09f, 0.05f };
    float x = fmodf(s, 65536.0f) / 3.0f, y = (d + BR_ROAD_HALF) / BR_LANE_W;
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float tx = smooth01(x - (float)xi), ty = smooth01(y - (float)yi);
    float a = w_hf((uint32_t)xi * 7919u + (uint32_t)(yi + 9) * 104729u), b = w_hf((uint32_t)(xi + 1) * 7919u + (uint32_t)(yi + 9) * 104729u);
    float c = w_hf((uint32_t)xi * 7919u + (uint32_t)(yi + 10) * 104729u), e = w_hf((uint32_t)(xi + 1) * 7919u + (uint32_t)(yi + 10) * 104729u);
    float n = (a + (b - a) * tx) * (1 - ty) + (c + (e - c) * tx) * ty;
    return 1.0f - amp[lod] * (1.0f - n);
}

static PG_Color ccol(const CC *c, float s, float d, float mul)
{
    if (c->tun) { float l = tun_lamp(s, c->lod) * mul; l = l > 1 ? 1 : l; return pg_rgb((uint8_t)(255 * l), (uint8_t)(244 * l), (uint8_t)(222 * l)); }
    return w_shade(s, d, mul * under_dark(s));
}

static PG_Color pcol(const CC *c, float s, float d, float mul)
{
    if (c->tun) return ccol(c, s, d, mul);
    return w_shade_paint(s, d, mul * under_dark(s));
}

/* ---------------------------------------------------------------- one cell of the markings: rows A and B */
typedef struct { BR_MB *mb; const Row *A, *B; float sa, sb; CC cc; int lod; } M;

/* a flat strip between lateral d0A..d1A at A and d0B..d1B at B, texture rect uv used from along-fraction fa to fb */
static void strip(const M *m, float d0A, float d1A, float d0B, float d1B, float dy, BR_UV uv, float fa, float fb, int flipu, PG_Color tint, int tinted)
{
    PG_V3 up = pg_v3(0, 1, 0);
    PG_V3 p[4] = { rowh(&m->A->p, d0A, dy), rowh(&m->A->p, d1A, dy), rowh(&m->B->p, d1B, dy), rowh(&m->B->p, d0B, dy) };
    PG_Color col[4] = { pcol(&m->cc, m->sa, d0A, 1), pcol(&m->cc, m->sa, d1A, 1), pcol(&m->cc, m->sb, d1B, 1), pcol(&m->cc, m->sb, d0B, 1) };
    if (tinted) for (int k = 0; k < 4; k++) col[k] = tintc(col[k], tint.r, tint.g, tint.b);
    float va = uv.v1 - (uv.v1 - uv.v0) * fa, vb = uv.v1 - (uv.v1 - uv.v0) * fb;
    float ua = flipu ? uv.u1 : uv.u0, ub = flipu ? uv.u0 : uv.u1;
    float t[8] = { ua, va, ub, va, ub, vb, ua, vb };
    br_mb_quad(m->mb, p, t, col, &up, 0);
}
static void strip_c(const M *m, float d0, float d1, float dy, BR_UV uv, PG_Color tint) { strip(m, d0, d1, d0, d1, dy, uv, 0, 1, 0, tint, 1); }

/* a vertical face from lateral d at height h0..h1 along the cell, facing `inward` (towards the road) */
static void face(const M *m, const BR_TrackPoint *P, const BR_TrackPoint *Q, float sa, float sb, float dP, float dQ, float h0, float h1, BR_UV uv, float va0, float va1, PG_Color tint, int tinted, int side)
{
    PG_V3 inward = pg_v3_scale(hright(P), (float)-side);
    PG_V3 p[4] = { rowh(P, dP, h0), rowh(Q, dQ, h0), rowh(Q, dQ, h1), rowh(P, dP, h1) };
    PG_Color col[4] = { ccol(&m->cc, sa, dP, 1), ccol(&m->cc, sb, dQ, 1), ccol(&m->cc, sb, dQ, 1), ccol(&m->cc, sa, dP, 1) };
    if (tinted) for (int k = 0; k < 4; k++) col[k] = tintc(col[k], tint.r, tint.g, tint.b);
    float t[8] = { uv.u0, va0, uv.u0, va1, uv.u1, va1, uv.u1, va0 };
    br_mb_quad(m->mb, p, t, col, &inward, 0);
}

/* ---------------------------------------------------------------- asphalt */
static void gore_wedge(BR_MB *mb, const BR_TrackPoint *A, const BR_TrackPoint *B, float s_a, float s_b, int lod, const CC *cc)
{
    float la = s_a - br_track_strand_base(br_track_strand(s_a)), lb = s_b - br_track_strand_base(br_track_strand(s_b));
    (void)la; (void)lb;
    int k = br_track_strand(s_a);
    BR_Branch br;
    int found = 0;
    for (int i = 0; br_track_branch(i, &br); i++) if (br.strand == k) { found = 1; break; }
    if (!found) return;
    PG_V3 q[4]; float ss[2] = { s_a, s_b };
    const BR_TrackPoint *R[2] = { A, B };
    PG_V3 e0[2], e1[2];
    for (int e = 0; e < 2; e++) {
        PG_V3 lp = rowh(R[e], R[e]->el, 0);                                    /* the branch's left edge */
        float t = (ss[e] - br.s_enter) / (br.s_exit - br.s_enter);
        float sp = br.s_from + t * (br.s_to - br.s_from), d;
        float sn = br_track_nearest(lp.x, lp.z, sp, &d);
        BR_TrackPoint P; br_track_at(sn, &P);
        e0[e] = lp; e1[e] = rowh(&P, P.er, 0);
        e0[e].y = R[e]->pos.y - R[e]->el * sinf(R[e]->bank); e1[e].y = P.pos.y - P.er * sinf(P.bank);
    }
    q[0] = e0[0]; q[1] = e1[0]; q[2] = e1[1]; q[3] = e0[1];
    BR_UV uv = wr_uv(lod, 0);
    PG_Color col[4] = { ccol(cc, s_a, 0, 1), ccol(cc, s_a, 0, 1), ccol(cc, s_b, 0, 1), ccol(cc, s_b, 0, 1) };
    float t[8] = { uv.u0, uv.v1, uv.u1, uv.v1, uv.u1, uv.v0, uv.u0, uv.v0 };
    PG_V3 up = pg_v3(0, 1, 0);
    br_mb_quad(mb, q, t, col, &up, 0);
}

void w_road_asphalt(BR_MB *mb, float s_a, float cell, int lod)
{
    Row A, B;
    float s_b = s_a + cell;
    row_at(&A, s_a); row_at(&B, s_b);
    CC cc = { ((A.p.flags | B.p.flags) & BR_TF_TUNNEL) != 0, lod };
    PG_V3 up = pg_v3(0, 1, 0);
    if ((A.p.xflags & BR_XF_JUNC) && (B.p.xflags & BR_XF_JUNC) && A.p.strand != 0) return;       /* inside the junction box the route's own asphalt is the road */
    int nli = (int)ceilf(fmaxf(A.x.nl_f, B.x.nl_f) - 0.001f), nri = (int)ceilf(fmaxf(A.x.nr_f, B.x.nr_f) - 0.001f);
    int q = 0;
    for (int pass = 0; pass < nli + nri; pass++) {
        int right = pass >= nli, i = right ? pass - nli : nli - 1 - pass;
        float wA = right ? lane_w_r(&A, i) : lane_w_l(&A, i), wB = right ? lane_w_r(&B, i) : lane_w_l(&B, i);
        float inA = (right ? 1.0f : -1.0f) * (A.mh + A.lw * (float)i), inB = (right ? 1.0f : -1.0f) * (B.mh + B.lw * (float)i);
        float d0A = right ? inA : inA - wA, d1A = right ? inA + wA : inA, d0B = right ? inB : inB - wB, d1B = right ? inB + wB : inB;
        int qi = q++;
        if (wA + wB < 0.05f) continue;
        uint32_t h = w_hsh((uint32_t)floorf(fmodf(s_a, 65536.0f) / 3.0f + 0.01f) * 131u + (uint32_t)qi * 7919u + 77u);
        int var = (h & 7u) < 3u;
        int fu = lod < 2 ? (int)((h >> 5) & 1u) : 0, fv = lod < 2 ? (int)((h >> 6) & 1u) : 0;
        BR_UV uv = wr_uv(lod, var);
        PG_V3 p[4] = { rowh(&A.p, d0A, 0), rowh(&A.p, d1A, 0), rowh(&B.p, d1B, 0), rowh(&B.p, d0B, 0) };
        PG_Color col[4] = { ccol(&cc, s_a, d0A, surf_noise(s_a, d0A, lod)), ccol(&cc, s_a, d1A, surf_noise(s_a, d1A, lod)),
                            ccol(&cc, s_b, d1B, surf_noise(s_b, d1B, lod)), ccol(&cc, s_b, d0B, surf_noise(s_b, d0B, lod)) };
        if (right && i == nri - 1 && (A.x.flags & PF_BUS)) for (int k = 0; k < 4; k++) col[k] = tintc(col[k], 255, 120, 105);      /* bus lane: red surface */
        float v0 = uv.v0, v1 = uv.v1;
        if (lod == 0) {                                    /* 1.5 m cells (small enough for the near-plane clip to be kind): half a tile each */
            int hh = ((int)floorf(fmodf(s_a, 65536.0f) / 1.5f + 0.01f) & 1) ^ (int)((h >> 7) & 1u);
            float vm = 0.5f * (v0 + v1);
            if (hh) v0 = vm; else v1 = vm;
        }
        float ua = fu ? uv.u1 : uv.u0, ub = fu ? uv.u0 : uv.u1, va = fv ? v0 : v1, vb = fv ? v1 : v0;
        float t[8] = { ua, va, ub, va, ub, vb, ua, vb };
        br_mb_quad(mb, p, t, col, &up, 0);
    }
    /* parking lanes and the closed lane of roadworks: plain asphalt strips beside the driving lanes */
    for (int side = -1; side <= 1; side += 2) {
        float pkA = side < 0 ? A.x.park_l : A.x.park_r, pkB = side < 0 ? B.x.park_l : B.x.park_r;
        float edA = side < 0 ? ledge(&A) : redge(&A), edB = side < 0 ? ledge(&B) : redge(&B);
        float wkA = 0, wkB = 0;
        if (side > 0 && ((A.p.xflags | B.p.xflags) & XF_WORKS)) { wkA = fminf(A.lw, fmaxf(0.0f, A.p.wall_r - edA - 0.25f)); wkB = fminf(B.lw, fmaxf(0.0f, B.p.wall_r - edB - 0.25f)); }
        float wA = (pkA > wkA ? pkA : wkA), wB = (pkB > wkB ? pkB : wkB);
        if (wA + wB < 0.1f) continue;
        BR_UV uv = wr_uv(lod, 1);
        float d0A = side < 0 ? edA - wA : edA, d1A = side < 0 ? edA : edA + wA, d0B = side < 0 ? edB - wB : edB, d1B = side < 0 ? edB : edB + wB;
        PG_V3 p[4] = { rowh(&A.p, d0A, 0), rowh(&A.p, d1A, 0), rowh(&B.p, d1B, 0), rowh(&B.p, d0B, 0) };
        PG_Color col[4] = { ccol(&cc, s_a, d0A, 0.93f), ccol(&cc, s_a, d1A, 0.93f), ccol(&cc, s_b, d1B, 0.93f), ccol(&cc, s_b, d0B, 0.93f) };
        float t[8] = { uv.u0, uv.v1, uv.u1, uv.v1, uv.u1, uv.v0, uv.u0, uv.v0 };
        br_mb_quad(mb, p, t, col, &up, 0);
    }
    if (((A.p.xflags | B.p.xflags) & XF_GORE_L) && A.p.strand != 0) gore_wedge(mb, &A.p, &B.p, s_a, s_b, lod, &cc);
}

/* ---------------------------------------------------------------- markings, kerb, barriers */
static void dashes(const M *m, float dA, float dB, float half, BR_UV uv, int solid)
{
    if (solid) { strip(m, dA - half, dA + half, dB - half, dB + half, 0.014f, uv, 0, 1, 0, pg_rgb(255, 255, 255), 0); return; }
    for (float sd = floorf(m->sa / 12.0f) * 12.0f; sd < m->sb; sd += 12.0f) {
        float a0 = sd < m->sa ? m->sa : sd, a1 = sd + 6.0f > m->sb ? m->sb : sd + 6.0f;
        if (a1 <= a0 + 0.01f) continue;
        Row P, Q; row_at(&P, a0); row_at(&Q, a1);
        float f0 = (a0 - m->sa) / (m->sb - m->sa), f1 = (a1 - m->sa) / (m->sb - m->sa);
        float dP = dA + (dB - dA) * f0, dQ = dA + (dB - dA) * f1;
        M mm = *m; mm.A = &P; mm.B = &Q; mm.sa = a0; mm.sb = a1;
        strip(&mm, dP - half, dP + half, dQ - half, dQ + half, 0.014f, uv, (a0 - sd) / 6.0f, (a1 - sd) / 6.0f, 0, pg_rgb(255, 255, 255), 0);
    }
}

static PG_Color edge_tint(int e)
{
    switch (e) {
    case BR_EDGE_WALL: return pg_rgb(235, 232, 228);
    case BR_EDGE_CLIFF: return pg_rgb(235, 215, 185);
    case BR_EDGE_WATER: return pg_rgb(225, 225, 220);
    case BR_EDGE_OPEN: return pg_rgb(150, 140, 125);
    default: return pg_rgb(255, 255, 255);
    }
}
static float edge_height(int e)
{
    switch (e) {
    case BR_EDGE_JERSEY: return 0.85f;
    case BR_EDGE_WALL: return 5.5f;
    case BR_EDGE_CLIFF: return 0.95f;
    case BR_EDGE_WATER: return 0.7f;
    case BR_EDGE_OPEN: return 0.35f;
    case BR_EDGE_KERB: return 0.0f;
    default: return 0.9f;
    }
}

/* barrier pieces (inner face and top) on one side from a0 to a1 at lateral wall distance of rows P, Q */
static void barrier_piece(const M *m, const Row *P, const Row *Q, float a0, float a1, int side, int edge, float va, float vb, BR_UV uvf, BR_UV uvt)
{
    float wP = side < 0 ? P->p.wall_l : P->p.wall_r, wQ = side < 0 ? Q->p.wall_l : Q->p.wall_r;
    float h = edge_height(edge);
    if (h <= 0) return;
    PG_Color tint = edge_tint(edge);
    int tinted = edge != BR_EDGE_BEAM && edge != BR_EDGE_JERSEY;
    face(m, &P->p, &Q->p, a0, a1, side * wP, side * wQ, 0, h, uvf, va, vb, tint, tinted, side);
    PG_V3 up = pg_v3(0, 1, 0);
    PG_V3 q[4] = { rowh(&P->p, side * wP, h), rowh(&P->p, side * (wP + 0.35f), h), rowh(&Q->p, side * (wQ + 0.35f), h), rowh(&Q->p, side * wQ, h) };
    PG_Color col[4] = { ccol(&m->cc, a0, side * wP, 1), ccol(&m->cc, a0, side * wP, 1), ccol(&m->cc, a1, side * wQ, 1), ccol(&m->cc, a1, side * wQ, 1) };
    if (tinted) for (int k = 0; k < 4; k++) col[k] = tintc(col[k], tint.r, tint.g, tint.b);
    float tt[8] = { uvt.u0, uvt.v0, uvt.u0, uvt.v0, uvt.u0, uvt.v1, uvt.u0, uvt.v1 };
    br_mb_quad(m->mb, q, tt, col, &up, 0);
}

static void cone(BR_MB *mb, PG_V3 base, PG_Color c)
{
    BR_UV uv = wm_uv(WM_WHITE);
    br_mb_prism(mb, base, pg_v3(base.x, base.y + 0.75f, base.z), 0.26f, 0.05f, 5, uv, c, 0);
}

/* crosswalk bars and stop lines of the junctions */
static void junction_marks(const M *m)
{
    BR_UV white = wm_uv(WM_WHITE);
    int strand = br_track_strand(m->sa);
    float base = br_track_strand_base(strand), la = m->sa - base, lb = m->sb - base;
    for (int j = 0; j < br_junction_count(); j++) {
        BR_Junction J; br_junction(j, &J);
        float sn = sinf(J.angle * PG_PI / 180.0f); if (sn < 0.3f) sn = 0.3f;
        float sh = J.half_width / sn + 0.5f;
        float cw[2], stop_l[2]; int nd = 0;
        if (strand == 0) {
            cw[0] = J.s - sh - 2.6f; stop_l[0] = J.s - sh - 5.6f;         /* approach with the route (right half) */
            cw[1] = J.s + sh + 2.6f; stop_l[1] = J.s + sh + 5.6f;         /* approach against it (left half) */
            nd = 2;
        } else if (strand == J.strand) {
            cw[0] = J.conflict_a - base - 2.6f; stop_l[0] = J.conflict_a - base - 5.6f;
            cw[1] = J.conflict_b - base + 2.6f; stop_l[1] = J.conflict_b - base + 5.6f;
            nd = 2;
        }
        for (int e = 0; e < nd; e++) {
            if (cw[e] >= la && cw[e] < lb) {                                   /* zebra bars along the traffic, every metre across the road */
                Row R; row_at(&R, base + cw[e]);
                for (float d = R.p.el + 0.6f; d < R.p.er - 0.5f; d += 1.1f) {
                    Row P, Q; row_at(&P, base + cw[e] - 1.5f); row_at(&Q, base + cw[e] + 1.5f);
                    M mm = *m; mm.A = &P; mm.B = &Q; mm.sa = base + cw[e] - 1.5f; mm.sb = base + cw[e] + 1.5f;
                    strip_c(&mm, d, d + 0.55f, 0.016f, white, pg_rgb(255, 255, 255));
                }
            }
            if (stop_l[e] >= la && stop_l[e] < lb) {
                Row P, Q; row_at(&P, base + stop_l[e] - 0.25f); row_at(&Q, base + stop_l[e] + 0.25f);
                M mm = *m; mm.A = &P; mm.B = &Q; mm.sa = base + stop_l[e] - 0.25f; mm.sb = base + stop_l[e] + 0.25f;
                if (e == 0) strip_c(&mm, P.mh, redge(&P), 0.016f, white, pg_rgb(255, 255, 255));
                else if (P.x.nl_f > 0.5f) strip_c(&mm, ledge(&P), -P.mh, 0.016f, white, pg_rgb(255, 255, 255));
            }
        }
    }
}

/* the start line and (open routes) the finish line: a chequer across the whole width of the drivable lanes */
static void line_marks(const M *m)
{
    if (strand_of(m->sa) != 0) return;
    float marks[2] = { br_track_start_s(), br_track_finish_s() };
    BR_UV white = wm_uv(WM_WHITE);
    for (int k = 0; k < 2; k++) {
        float sl = marks[k];
        if (sl < 0 || sl < m->sa - 1.0f || sl >= m->sb) continue;
        if (sl < m->sa) continue;
        for (int r = 0; r < 2; r++) {
            float a0 = sl - 0.9f + (float)r * 0.9f, a1 = a0 + 0.9f;
            Row P, Q; row_at(&P, a0); row_at(&Q, a1);
            M mm = *m; mm.A = &P; mm.B = &Q; mm.sa = a0; mm.sb = a1;
            float lo = ledge(&P), hi = redge(&P);
            int n = (int)((hi - lo) / 0.9f);
            for (int c = 0; c < n; c++) {
                int black = (c + r) & 1;
                strip_c(&mm, lo + 0.9f * (float)c, lo + 0.9f * (float)(c + 1), 0.017f, white, black ? pg_rgb(25, 25, 28) : pg_rgb(255, 255, 255));
            }
        }
    }
}

void w_road_marks(BR_MB *mb, float s_a, float cell, int lod)
{
    Row A, B;
    float s_b = s_a + cell;
    row_at(&A, s_a); row_at(&B, s_b);
    CC cc = { ((A.p.flags | B.p.flags) & BR_TF_TUNNEL) != 0, lod };
    M m = { mb, &A, &B, s_a, s_b, cc, lod };
    PG_V3 up = pg_v3(0, 1, 0);
    uint32_t hc = w_hsh((uint32_t)floorf(fmodf(s_a, 65536.0f) / 3.0f + 0.01f) * 313u + 5u);
    BR_UV white = wm_uv(WM_WHITE), dbl = wm_uv(WM_DBL), yel = wm_uv(WM_YELLOW);
    int inbox = ((A.p.xflags | B.p.xflags) & XF_JUNC) != 0;
    int med = A.x.med;
    float mhA = A.mh, mhB = B.mh;
    if (med < BR_MED_KERB && (mhA > 0.2f || mhB > 0.2f)) med = B.x.med >= BR_MED_KERB ? B.x.med : BR_MED_KERB;   /* a median that is still growing in a profile blend (the old type is nearer): never leave the strip a hole to the ground under it */
    int one_way = A.x.nl_f < 0.01f && B.x.nl_f < 0.01f;
    int taper = ((A.p.xflags | B.p.xflags) & (XF_TAPER_L | XF_TAPER_R)) != 0;
    /* edge lines */
    if (!inbox)
        for (int side = -1; side <= 1; side += 2) {
            if (side < 0 && one_way) {
                strip_c(&m, 0.32f, 0.6f, 0.014f, white, pg_rgb(255, 255, 255));
                continue;
            }
            if (((A.p.xflags | B.p.xflags) & (side < 0 ? XF_OPEN_L : XF_OPEN_R))) continue;
            float eA = side < 0 ? ledge(&A) : redge(&A), eB = side < 0 ? ledge(&B) : redge(&B);
            float pk = side < 0 ? A.x.park_l : A.x.park_r;
            float half = taper ? 0.22f : 0.14f;
            if (pk > 0.5f) strip(&m, eA - half, eA + half, eB - half, eB + half, 0.014f, white, 0, 1, (int)((hc >> (side + 1)) & 1u), pg_rgb(255, 255, 255), 0);
            else {
                float o0 = side * 0.60f, o1 = side * 0.32f;
                float a0 = eA - o0, a1 = eA - o1, b0 = eB - o0, b1 = eB - o1;
                strip(&m, a0 < a1 ? a0 : a1, a0 < a1 ? a1 : a0, b0 < b1 ? b0 : b1, b0 < b1 ? b1 : b0, 0.014f, white, 0, 1, (int)((hc >> (side + 1)) & 1u), pg_rgb(255, 255, 255), 0);
            }
        }
    /* the median */
    if (!inbox && !one_way) {
        if (med == BR_MED_DOUBLE && mhA < 0.1f) strip(&m, -0.45f, 0.45f, -0.45f, 0.45f, 0.014f, dbl, 0, 1, (int)(hc & 1u), pg_rgb(255, 255, 255), 0);
        else if (med == BR_MED_DASH) dashes(&m, 0, 0, 0.11f, yel, 0);
        else if (med >= BR_MED_KERB && (mhA > 0.2f || mhB > 0.2f)) {
            PG_Color top = med == BR_MED_TREES ? pg_rgb(80, 135, 62) : med == BR_MED_BARRIER ? pg_rgb(150, 145, 135) : pg_rgb(200, 198, 190);
            strip(&m, -mhA, mhA, -mhB, mhB, 0.17f, med == BR_MED_BARRIER ? wm_uv(WM_GRAVEL) : white, 0, 1, 0, top, med != BR_MED_BARRIER);
            for (int side = -1; side <= 1; side += 2) {                       /* kerb lips (or the barrier faces) on both sides of the strip */
                BR_UV uvj = wm_uv(WM_JERSEY);
                float h = med == BR_MED_BARRIER ? 0.85f : 0.17f;
                PG_V3 inward = pg_v3_scale(hright(&A.p), (float)side);          /* faces the lane on its side */
                PG_V3 p[4] = { rowh(&A.p, side * mhA, 0), rowh(&B.p, side * mhB, 0), rowh(&B.p, side * mhB, h), rowh(&A.p, side * mhA, h) };
                PG_Color col[4] = { ccol(&cc, s_a, side * mhA, 1), ccol(&cc, s_b, side * mhB, 1), ccol(&cc, s_b, side * mhB, 1), ccol(&cc, s_a, side * mhA, 1) };
                float t[8] = { uvj.u0, uvj.v0, uvj.u0, uvj.v1, uvj.u1, uvj.v1, uvj.u1, uvj.v0 };
                br_mb_quad(mb, p, t, col, &inward, 0);
            }
        }
    }
    /* lane dividers: dashed (solid beside a bus lane) between same-direction lanes, 6 m on / 6 m off */
    if (!inbox) {
        int nri = (int)ceilf(fmaxf(A.x.nr_f, B.x.nr_f) - 0.001f), nli = (int)ceilf(fmaxf(A.x.nl_f, B.x.nl_f) - 0.001f);
        for (int side = -1; side <= 1; side += 2) {
            int n = side > 0 ? nri : nli;
            for (int i = 1; i < n; i++) {
                float dA = side * (A.mh + A.lw * (float)i), dB = side * (B.mh + B.lw * (float)i);
                float nA = side > 0 ? A.x.nr_f : A.x.nl_f;
                if (nA - (float)i < 0.02f && (side > 0 ? B.x.nr_f : B.x.nl_f) - (float)i < 0.02f) continue;
                int solid = (side > 0 && i == n - 1 && (A.x.flags & PF_BUS)) || (side > 0 && i == 1 && (A.x.flags & PF_TRAM));
                dashes(&m, dA, dB, 0.11f, white, solid);
            }
        }
        if (A.x.flags & PF_TRAM) {                                           /* tram rails in the innermost right lane */
            float c = A.mh + 0.5f * A.lw;
            for (int k = -1; k <= 1; k += 2) strip_c(&m, c + (float)k * 0.72f - 0.07f, c + (float)k * 0.72f + 0.07f, 0.02f, white, pg_rgb(150, 152, 165));
        }
        for (int side = -1; side <= 1; side += 2) {                          /* parking bay ticks every 6 m */
            float pk = side < 0 ? A.x.park_l : A.x.park_r;
            if (pk < 0.8f || lod > 1) continue;
            for (float sd = ceilf(s_a / 6.0f) * 6.0f; sd < s_b; sd += 6.0f) {
                Row P, Q; row_at(&P, sd - 0.06f); row_at(&Q, sd + 0.06f);
                float e = side < 0 ? ledge(&P) : redge(&P);
                M mm = m; mm.A = &P; mm.B = &Q; mm.sa = sd - 0.06f; mm.sb = sd + 0.06f;
                strip_c(&mm, side < 0 ? e - pk : e, side < 0 ? e : e + pk, 0.014f, white, pg_rgb(255, 255, 255));
            }
        }
    }
    if (lod < 2) { junction_marks(&m); line_marks(&m); }
    /* kerb / shoulder strip and gravel run-off, per side */
    for (int side = -1; side <= 1; side += 2) {
        if (((A.p.xflags | B.p.xflags) & (side < 0 ? XF_OPEN_L : XF_OPEN_R))) continue;
        int edge = side < 0 ? A.x.edge_l : A.x.edge_r;
        float eA = side < 0 ? A.p.el : A.p.er, eB = side < 0 ? B.p.el : B.p.er;
        float wA = side < 0 ? A.p.wall_l : A.p.wall_r, wB = side < 0 ? B.p.wall_l : B.p.wall_r;
        float shA = wA - fabsf(eA), shB = wB - fabsf(eB);
        if (shA < 0.05f && shB < 0.05f) continue;
        if (edge == BR_EDGE_KERB) {                                          /* raised pavement: lip + pavement slab up to the wall */
            PG_Color pave = pg_rgb(196, 193, 184);
            strip(&m, eA, side * wA, eB, side * wB, 0.15f, white, 0, 1, 0, pave, 1);
            PG_V3 outw = pg_v3_scale(hright(&A.p), (float)-side);
            BR_UV uvj = wm_uv(WM_KERBFAR);
            PG_V3 p[4] = { rowh(&A.p, eA, 0), rowh(&B.p, eB, 0), rowh(&B.p, eB, 0.15f), rowh(&A.p, eA, 0.15f) };
            PG_Color col[4] = { ccol(&cc, s_a, eA, 1), ccol(&cc, s_b, eB, 1), ccol(&cc, s_b, eB, 1), ccol(&cc, s_a, eA, 1) };
            float t[8] = { uvj.u0, uvj.v0, uvj.u0, uvj.v1, uvj.u0 + 1, uvj.v1, uvj.u0 + 1, uvj.v0 };
            br_mb_quad(mb, p, t, col, &outw, 0);
            continue;
        }
        float kwA = fminf(shA, 2.4f), kwB = fminf(shB, 2.4f);
        if (lod >= 2) {
            BR_UV uv = wm_uv(WM_KERBFAR);
            float f = 0.5f * (kwA + kwB) / 2.4f; if (f > 1) f = 1;
            float uw = uv.u1 - uv.u0;
            PG_V3 p[4] = { rowh(&A.p, eA, 0.012f), rowh(&A.p, eA + side * kwA, 0.0f), rowh(&B.p, eB + side * kwB, 0.0f), rowh(&B.p, eB, 0.012f) };
            PG_Color col[4] = { ccol(&cc, s_a, eA, 1), ccol(&cc, s_a, eA + side * kwA, 1), ccol(&cc, s_b, eB + side * kwB, 1), ccol(&cc, s_b, eB, 1) };
            float t[8] = { uv.u0, uv.v1, uv.u0 + uw * f, uv.v1, uv.u0 + uw * f, uv.v0, uv.u0, uv.v0 };
            br_mb_quad(mb, p, t, col, &up, 0);
        } else {
            BR_UV uv = wm_uv(WM_KERB);
            float uw = uv.u1 - uv.u0;
            for (float sk = floorf(s_a / 3.0f) * 3.0f; sk < s_b - 0.01f; sk += 3.0f) {
                float a0 = sk < s_a ? s_a : sk, a1 = sk + 3.0f > s_b ? s_b : sk + 3.0f;
                if (a1 <= a0 + 0.01f) continue;
                Row P, Q; row_at(&P, a0); row_at(&Q, a1);
                float eP = side < 0 ? P.p.el : P.p.er, eQ = side < 0 ? Q.p.el : Q.p.er;
                float wP = side < 0 ? P.p.wall_l : P.p.wall_r, wQ = side < 0 ? Q.p.wall_l : Q.p.wall_r;
                float kP = fminf(fmaxf(wP - fabsf(eP), 0), 2.4f), kQ = fminf(fmaxf(wQ - fabsf(eQ), 0), 2.4f);
                float f = 0.5f * (kP + kQ) / 2.4f; if (f > 1) f = 1;
                float va = uv.v1 - (uv.v1 - uv.v0) * (a0 - sk) / 3.0f, vb = uv.v1 - (uv.v1 - uv.v0) * (a1 - sk) / 3.0f;
                PG_V3 p[4] = { rowh(&P.p, eP, 0.012f), rowh(&P.p, eP + side * kP, 0.0f), rowh(&Q.p, eQ + side * kQ, 0.0f), rowh(&Q.p, eQ, 0.012f) };
                PG_Color col[4] = { ccol(&cc, a0, eP, 1), ccol(&cc, a0, eP + side * kP, 1), ccol(&cc, a1, eQ + side * kQ, 1), ccol(&cc, a1, eQ, 1) };
                float t[8] = { uv.u0, va, uv.u0 + uw * f, va, uv.u0 + uw * f, vb, uv.u0, vb };
                br_mb_quad(mb, p, t, col, &up, 0);
            }
        }
        if (shA > 2.5f || shB > 2.5f) {                              /* gravel run-off between the kerb and a set-back barrier */
            float g0A = eA + side * kwA, g0B = eB + side * kwB, g1A = side * wA, g1B = side * wB;
            PG_V3 q[4] = { rowh(&A.p, g0A, 0.0f), rowh(&A.p, g1A, -0.05f), rowh(&B.p, g1B, -0.05f), rowh(&B.p, g0B, 0.0f) };
            PG_Color gc[4] = { ccol(&cc, s_a, g0A, 1), ccol(&cc, s_a, g1A, 1), ccol(&cc, s_b, g1B, 1), ccol(&cc, s_b, g0B, 1) };
            BR_UV gu = wm_uv(WM_GRAVEL);
            float gt[8] = { gu.u0, gu.v1, gu.u1, gu.v1, gu.u1, gu.v0, gu.u0, gu.v0 };
            br_mb_quad(mb, q, gt, gc, &up, 0);
        }
    }
    /* roadworks: cones along the closed lane, every 3 m */
    if (lod < 2 && ((A.p.xflags | B.p.xflags) & XF_WORKS))
        for (float sc = ceilf(s_a / 3.0f) * 3.0f; sc < s_b; sc += 3.0f) {
            Row P; row_at(&P, sc);
            PG_V3 b = rowh(&P.p, redge(&P) + 0.5f, 0.0f);
            cone(mb, b, (int)(sc / 3.0f) & 1 ? pg_rgb(255, 120, 30) : pg_rgb(255, 150, 50));
        }
    if (cc.tun) return;                                            /* the tunnel shell takes the place of the barrier */
    /* barriers: inner face and top, pieces on a 3 m grid at the finer levels (every piece has a post) */
    for (int side = -1; side <= 1; side += 2) {
        if (((A.p.xflags | B.p.xflags) & (side < 0 ? XF_OPEN_L : XF_OPEN_R))) continue;
        int edge = side < 0 ? A.x.edge_l : A.x.edge_r;
        BR_UV uvf = wm_uv(lod >= 2 ? (edge == BR_EDGE_JERSEY ? WM_JERSEY : WM_BEAMFAR) : (edge == BR_EDGE_JERSEY ? WM_JERSEY : WM_BEAM));
        if (edge != BR_EDGE_BEAM && edge != BR_EDGE_JERSEY) uvf = wm_uv(WM_JERSEY);
        BR_UV uvt = wm_uv(WM_BEAMFAR);
        if (lod >= 2) { barrier_piece(&m, &A, &B, s_a, s_b, side, edge, uvf.v0, uvf.v1, uvf, uvt); continue; }
        for (float sk = floorf(s_a / 3.0f) * 3.0f; sk < s_b - 0.01f; sk += 3.0f) {
            float a0 = sk < s_a ? s_a : sk, a1 = sk + 3.0f > s_b ? s_b : sk + 3.0f;
            if (a1 <= a0 + 0.01f) continue;
            Row P, Q; row_at(&P, a0); row_at(&Q, a1);
            float va = uvf.v0 + (uvf.v1 - uvf.v0) * (a0 - sk) / 3.0f, vb = uvf.v0 + (uvf.v1 - uvf.v0) * (a1 - sk) / 3.0f;
            M mm = m; mm.A = &P; mm.B = &Q;
            barrier_piece(&mm, &P, &Q, a0, a1, side, edge, va, vb, uvf, uvt);
        }
    }
    /* barrier-divided carriageways: the barrier faces were drawn with the median strip; a jersey top for them */
}

/* ---------------------------------------------------------------- decals */
typedef struct { float s, d, w, l, rot; int id, flip; } Dec;

static void dec_quad(BR_MB *mb, const Dec *dc, int tun)
{
    BR_TrackPoint P; br_track_at(dc->s, &P);
    PG_V3 f = pg_v3_norm(pg_v3(P.tan.x, 0, P.tan.z)), h = hright(&P);
    PG_V3 c = pg_v3_add(pg_v3(P.pos.x, 0, P.pos.z), pg_v3_scale(h, dc->d));
    c.y = br_track_height(dc->s, dc->d) + 0.022f;
    float ca = cosf(dc->rot), sa = sinf(dc->rot);
    PG_V3 fx = pg_v3_add(pg_v3_scale(f, ca), pg_v3_scale(h, sa)), hx = pg_v3_add(pg_v3_scale(h, ca), pg_v3_scale(f, -sa));
    PG_V3 p[4], up = pg_v3(0, 1, 0);
    p[0] = pg_v3_add(pg_v3_add(c, pg_v3_scale(hx, -dc->w * 0.5f)), pg_v3_scale(fx, -dc->l * 0.5f));
    p[1] = pg_v3_add(pg_v3_add(c, pg_v3_scale(hx, dc->w * 0.5f)), pg_v3_scale(fx, -dc->l * 0.5f));
    p[2] = pg_v3_add(pg_v3_add(c, pg_v3_scale(hx, dc->w * 0.5f)), pg_v3_scale(fx, dc->l * 0.5f));
    p[3] = pg_v3_add(pg_v3_add(c, pg_v3_scale(hx, -dc->w * 0.5f)), pg_v3_scale(fx, dc->l * 0.5f));
    for (int k = 0; k < 4; k++) p[k].y = br_track_height(dc->s + (k >= 2 ? dc->l * 0.5f : -dc->l * 0.5f), dc->d + (k == 1 || k == 2 ? dc->w * 0.5f : -dc->w * 0.5f)) + 0.022f;
    BR_UV uv = wd_uv(dc->id);
    PG_Color col[4];
    for (int k = 0; k < 4; k++) {
        float ss = dc->s + (k >= 2 ? dc->l * 0.5f : -dc->l * 0.5f), dd = dc->d + (k == 1 || k == 2 ? dc->w * 0.5f : -dc->w * 0.5f);
        col[k] = tun ? pg_rgb(150, 142, 128) : (dc->id == WD_ARROW || dc->id == WD_HATCH ? w_shade_paint(ss, dd, 1.0f) : w_shade(ss, dd, 1.0f));
    }
    float va = dc->flip ? uv.v0 : uv.v1, vb = dc->flip ? uv.v1 : uv.v0;
    float t[8] = { uv.u0, va, uv.u1, va, uv.u1, vb, uv.u0, vb };
    br_mb_quad(mb, p, t, col, &up, 0);
}

static int has_flag(float s, int flag) { BR_TrackPoint p; br_track_at(s, &p); return (p.flags & flag) != 0; }
static int has_xflag(float s, int flag) { BR_TrackPoint p; br_track_at(s, &p); return (p.xflags & flag) != 0; }

void w_road_decals(BR_MB *mb, float s0, float s1)
{
    int city = w_track_region() == BR_REGION_CITY;
    float sb = fmodf(s0, 65536.0f) - s0;                       /* hashes use s inside a 64 km window (float precision of the high strands) */
    /* every 10 m window decides on its own, from its index only: placement never depends on the level of detail */
    for (int g = (int)floorf((s0 + sb) / 10.0f); g * 10 < (int)ceilf(s1 + sb); g++) {
        uint32_t h = w_hsh((uint32_t)g * 2654435761u + 0x51u + (uint32_t)br_track_index() * 977u);
        float s = (float)g * 10.0f + 10.0f * w_hf(h + 1u) - sb;
        if (s < s0 || s >= s1) continue;
        int tun = has_flag(s, BR_TF_TUNNEL);
        if (has_flag(s, BR_TF_JUMP | BR_TF_UNDERPASS) || has_xflag(s, XF_JUNC)) continue;
        BR_Lanes L; br_track_lanes(s, &L);
        if (L.n < 1) continue;
        int lane = (int)(w_hf(h + 2u) * (float)L.n) % L.n;
        float lc = L.d[lane];
        float r = w_hf(h + 3u);
        Dec d = { s, lc + (w_hf(h + 4u) - 0.5f) * 1.2f, 1.0f, 1.0f, 0, WD_OIL, 0 };
        if (r < 0.08f) {                                    /* a pair of skid streaks, slightly angled */
            float rot = (w_hf(h + 5u) - 0.5f) * 0.10f;
            Dec a = { s, lc - 0.75f, 0.42f, 11.0f, rot, WD_SKID, 0 }, b = { s, lc + 0.75f, 0.42f, 11.0f, rot, WD_SKID2, 0 };
            dec_quad(mb, &a, tun); dec_quad(mb, &b, tun);
        } else if (r < 0.22f) { d.id = WD_OIL; d.w = 1.2f + w_hf(h + 6u) * 0.8f; d.l = d.w * 1.3f; d.rot = w_hf(h + 7u) * 6.0f; dec_quad(mb, &d, tun); }
        else if (r < 0.36f) { d.id = WD_PATCH; d.w = 2.0f + w_hf(h + 6u) * 1.2f; d.l = 2.0f + w_hf(h + 7u) * 2.0f; d.d = lc; d.flip = (int)(h & 1u); dec_quad(mb, &d, tun); }
        else if (city && r < 0.52f) { d.id = WD_MANHOLE; d.w = d.l = 0.95f; d.d = lc + (w_hf(h + 8u) < 0.5f ? -0.9f : 0.9f); dec_quad(mb, &d, tun); }
        if (city && !tun && w_hf(h + 9u) < 0.10f) {         /* drain gratings along the kerb */
            BR_RoadXS x; br_track_xs(s, &x);
            Dec dr = { s, (w_hf(h + 10u) < 0.5f ? -1.0f : 1.0f) * (x.edge_r == BR_EDGE_KERB ? 0.0f : 0.0f), 0.7f, 0.9f, 0, WD_GRATE, 0 };
            dr.d = (w_hf(h + 10u) < 0.5f ? x.el + 0.45f : x.er - 0.45f);
            if (x.el > -0.5f && dr.d < 0) dr.d = x.er - 0.45f;
            dec_quad(mb, &dr, tun);
        }
    }
    /* painted arrows, one per lane every 130 m, pointing the way that lane travels */
    for (int g = (int)floorf((s0 + sb) / 130.0f); g * 130 < (int)ceilf(s1 + sb); g++) {
        float s = (float)g * 130.0f + 40.0f - sb;
        if (s < s0 || s >= s1 || has_flag(s, BR_TF_TUNNEL | BR_TF_JUMP | BR_TF_UNDERPASS | BR_TF_BRIDGE) || has_xflag(s, XF_JUNC | XF_TAPER_L | XF_TAPER_R)) continue;
        BR_RoadXS x; br_track_xs(s, &x);
        if (x.flags & PF_NOARROWS) continue;
        BR_Lanes L; br_track_lanes(s, &L);
        for (int lane = 0; lane < L.n; lane++) {
            if (L.kind[lane] & (BR_LANE_TRAM | BR_LANE_WORKS | BR_LANE_TAPER)) continue;
            Dec a = { s, L.d[lane], 1.25f, 4.6f, 0, WD_ARROW, L.dir[lane] < 0 };
            dec_quad(mb, &a, 0);
        }
    }
    /* taper hatching: a lane that is appearing or vanishing gets chevron hatching every 8 m while it is wide enough to see */
    for (float s = ceilf((s0 + sb) / 8.0f) * 8.0f - sb; s < s1; s += 8.0f) {
        if (s < s0 || has_flag(s, BR_TF_TUNNEL)) continue;
        BR_Lanes L; br_track_lanes(s, &L);
        for (int lane = 0; lane < L.n; lane++)
            if ((L.kind[lane] & BR_LANE_TAPER) && L.w[lane] > 1.2f) {
                Dec a = { s, L.d[lane], L.w[lane] * 0.8f, 6.0f, 0, WD_HATCH, 0 };
                dec_quad(mb, &a, 0);
            }
    }
}
