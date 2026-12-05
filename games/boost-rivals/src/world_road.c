/* world_road.c - the road surface meshes: lane asphalt, markings / kerbs / barriers, and decals.
 *
 * Four road levels of detail, chosen per 24 m segment by distance (track.c):
 *   0  < 30 m   3.0 m cells, one 128 x 64 asphalt tile per lane (a texel is about 3 x 5 cm), pieces of kerb and guard rail on a 3 m grid
 *   1  < 75 m   4.8 m cells, 64 x 32 mip
 *   2  < 160 m  8 m cells, 32 x 16 mip, flat kerb and rail
 *   3  beyond   24 m cells, 16 x 8 mip
 * Asphalt is one quad per lane per cell; every quad gets a random flip so the repetition does not show, and a vertex colour made of
 * the lamp pools and a low-frequency "rubber / sun" noise, which gives broad worn patches that Gouraud interpolates smoothly.
 * Markings, kerbs and barriers are separate geometry (crisp, never stretched), decals (skids, manholes, arrows, patches) go in a
 * third mesh with alpha.  All of it is baked into segment-local meshes by track.c. */
#include "world.h"

const float W_RCELL[4] = { 1.5f, 4.8f, 8.0f, 24.0f };

typedef struct { int tun, lod; } CC;

static inline float smooth01(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static PG_V3 rowh(const BR_TrackPoint *p, float d, float dy) { PG_V3 v = pg_v3_add(p->pos, pg_v3_scale(p->right, d)); v.y += dy; return v; }
static PG_V3 hright(const BR_TrackPoint *p) { return pg_v3_norm(pg_v3(-p->tan.z, 0, p->tan.x)); }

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
    for (int n = 0; br_track_feature(BR_TF_UNDERPASS, n, &u0, &u1); n++) {
        float mid = 0.5f * (u0 + u1), ds = fabsf(br_track_delta(mid, s));
        f *= 1.0f - 0.55f * smooth01(1.0f - ds / 12.0f);
    }
    return f;
}

/* worn patches: bilinear hash lattice, 3 m along and one lane across, so the same place looks the same at every level */
static float surf_noise(float s, float d, int lod)
{
    static const float amp[4] = { 0.15f, 0.13f, 0.09f, 0.05f };
    float x = s / 3.0f, y = (d + BR_ROAD_HALF) / BR_LANE_W;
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

/* quad across d0..d1 between rows A and B.  The texture rect `uv` is used from along-fraction fa to fb, optionally mirrored */
static void rquad(BR_MB *mb, const BR_TrackPoint *A, const BR_TrackPoint *B, float sa, float sb, float d0, float d1, float dy, BR_UV uv,
                  float fa, float fb, int flipu, const CC *c, float mul)
{
    PG_V3 up = pg_v3(0, 1, 0);
    PG_V3 p[4] = { rowh(A, d0, dy), rowh(A, d1, dy), rowh(B, d1, dy), rowh(B, d0, dy) };
    PG_Color col[4] = { pcol(c, sa, d0, mul), pcol(c, sa, d1, mul), pcol(c, sb, d1, mul), pcol(c, sb, d0, mul) };
    float va = uv.v1 - (uv.v1 - uv.v0) * fa, vb = uv.v1 - (uv.v1 - uv.v0) * fb;
    float ua = flipu ? uv.u1 : uv.u0, ub = flipu ? uv.u0 : uv.u1;
    float t[8] = { ua, va, ub, va, ub, vb, ua, vb };
    br_mb_quad(mb, p, t, col, &up, 0);
}

/* ---------------------------------------------------------------- asphalt */
void w_road_asphalt(BR_MB *mb, float s_a, float cell, int lod)
{
    BR_TrackPoint A, B;
    float s_b = s_a + cell;
    br_track_at(s_a, &A); br_track_at(s_b, &B);
    CC cc = { ((A.flags | B.flags) & BR_TF_TUNNEL) != 0, lod };
    PG_V3 up = pg_v3(0, 1, 0);
    for (int q = 0; q < BR_LANES; q++) {
        float d0 = -BR_ROAD_HALF + BR_LANE_W * (float)q, d1 = d0 + BR_LANE_W;
        uint32_t h = w_hsh((uint32_t)floorf(s_a / 3.0f + 0.01f) * 131u + (uint32_t)q * 7919u + 77u);
        int var = (h & 7u) < 3u;
        int fu = lod < 2 ? (int)((h >> 5) & 1u) : 0, fv = lod < 2 ? (int)((h >> 6) & 1u) : 0;
        BR_UV uv = wr_uv(lod, var);
        PG_V3 p[4] = { rowh(&A, d0, 0), rowh(&A, d1, 0), rowh(&B, d1, 0), rowh(&B, d0, 0) };
        PG_Color col[4] = { ccol(&cc, s_a, d0, surf_noise(s_a, d0, lod)), ccol(&cc, s_a, d1, surf_noise(s_a, d1, lod)),
                            ccol(&cc, s_b, d1, surf_noise(s_b, d1, lod)), ccol(&cc, s_b, d0, surf_noise(s_b, d0, lod)) };
        float v0 = uv.v0, v1 = uv.v1;
        if (lod == 0) {                                    /* 1.5 m cells (small enough for the near-plane clip to be kind): half a tile each */
            int hh = ((int)floorf(s_a / 1.5f + 0.01f) & 1) ^ (int)((h >> 7) & 1u);
            float vm = 0.5f * (v0 + v1);
            if (hh) v0 = vm; else v1 = vm;
        }
        float ua = fu ? uv.u1 : uv.u0, ub = fu ? uv.u0 : uv.u1, va = fv ? v0 : v1, vb = fv ? v1 : v0;
        float t[8] = { ua, va, ub, va, ub, vb, ua, vb };
        br_mb_quad(mb, p, t, col, &up, 0);
    }
}

/* ---------------------------------------------------------------- markings, kerb, barriers */
static int jersey_here(const BR_TrackPoint *A)
{
    return w_track_region() == BR_REGION_CITY || (A->flags & (BR_TF_BRIDGE | BR_TF_DAM | BR_TF_UNDERPASS | BR_TF_VIADUCT));
}

void w_road_marks(BR_MB *mb, float s_a, float cell, int lod)
{
    BR_TrackPoint A, B;
    float s_b = s_a + cell;
    br_track_at(s_a, &A); br_track_at(s_b, &B);
    CC cc = { ((A.flags | B.flags) & BR_TF_TUNNEL) != 0, lod };
    float wA = A.wall, wB = B.wall;
    PG_V3 up = pg_v3(0, 1, 0);
    uint32_t hc = w_hsh((uint32_t)floorf(s_a / 3.0f + 0.01f) * 313u + 5u);
    BR_UV white = wm_uv(WM_WHITE), dbl = wm_uv(WM_DBL);
    /* edge lines, double centre line */
    for (int side = -1; side <= 1; side += 2) {
        float e0 = (float)side * 6.60f, e1 = (float)side * 6.88f;
        rquad(mb, &A, &B, s_a, s_b, e0 < e1 ? e0 : e1, e0 < e1 ? e1 : e0, 0.014f, white, 0, 1, (int)((hc >> (side + 1)) & 1u), &cc, 1.0f);
    }
    rquad(mb, &A, &B, s_a, s_b, -0.45f, 0.45f, 0.014f, dbl, 0, 1, (int)(hc & 1u), &cc, 1.0f);
    /* dashed lane lines on the lane edges, 6 m on / 6 m off */
    BR_UV yel = wm_uv(WM_WHITE);
    for (float sd = floorf(s_a / 12.0f) * 12.0f; sd < s_b; sd += 12.0f) {
        float a0 = sd < s_a ? s_a : sd, a1 = sd + 6.0f > s_b ? s_b : sd + 6.0f;
        if (a1 <= a0 + 0.01f) continue;
        BR_TrackPoint P, Q;
        br_track_at(a0, &P); br_track_at(a1, &Q);
        for (int side = -1; side <= 1; side += 2)
            rquad(mb, &P, &Q, a0, a1, (float)side * BR_LANE_W - 0.11f, (float)side * BR_LANE_W + 0.11f, 0.014f, yel, (a0 - sd) / 6.0f, (a1 - sd) / 6.0f, 0, &cc, 1.0f);
    }
    /* kerb and shoulder: pieces on a 3 m grid, so the stripes stay put whatever the level of detail */
    for (int side = -1; side <= 1; side += 2) {
        float k1A = wA < 9.65f ? wA : 9.6f, k1B = wB < 9.65f ? wB : 9.6f;
        if (lod >= 2) {
            BR_UV uv = wm_uv(WM_KERBFAR);
            float fa = (k1A - BR_ROAD_HALF) / 2.4f, fb = (k1B - BR_ROAD_HALF) / 2.4f, f = 0.5f * (fa + fb); if (f > 1) f = 1;
            float uw = uv.u1 - uv.u0;
            PG_V3 p[4] = { rowh(&A, side * BR_ROAD_HALF, 0.012f), rowh(&A, side * k1A, 0.0f), rowh(&B, side * k1B, 0.0f), rowh(&B, side * BR_ROAD_HALF, 0.012f) };
            PG_Color col[4] = { ccol(&cc, s_a, side * BR_ROAD_HALF, 1), ccol(&cc, s_a, side * k1A, 1), ccol(&cc, s_b, side * k1B, 1), ccol(&cc, s_b, side * BR_ROAD_HALF, 1) };
            float t[8] = { uv.u0, uv.v1, uv.u0 + uw * f, uv.v1, uv.u0 + uw * f, uv.v0, uv.u0, uv.v0 };
            br_mb_quad(mb, p, t, col, &up, 0);
        } else {
            BR_UV uv = wm_uv(WM_KERB);
            float uw = uv.u1 - uv.u0;
            for (float sk = floorf(s_a / 3.0f) * 3.0f; sk < s_b - 0.01f; sk += 3.0f) {
                float a0 = sk < s_a ? s_a : sk, a1 = sk + 3.0f > s_b ? s_b : sk + 3.0f;
                if (a1 <= a0 + 0.01f) continue;
                BR_TrackPoint P, Q; br_track_at(a0, &P); br_track_at(a1, &Q);
                float k1P = P.wall < 9.65f ? P.wall : 9.6f, k1Q = Q.wall < 9.65f ? Q.wall : 9.6f;
                float f = 0.5f * ((k1P - BR_ROAD_HALF) / 2.4f + (k1Q - BR_ROAD_HALF) / 2.4f); if (f > 1) f = 1;
                float va = uv.v1 - (uv.v1 - uv.v0) * (a0 - sk) / 3.0f, vb = uv.v1 - (uv.v1 - uv.v0) * (a1 - sk) / 3.0f;
                PG_V3 p[4] = { rowh(&P, side * BR_ROAD_HALF, 0.012f), rowh(&P, side * k1P, 0.0f), rowh(&Q, side * k1Q, 0.0f), rowh(&Q, side * BR_ROAD_HALF, 0.012f) };
                PG_Color col[4] = { ccol(&cc, a0, side * BR_ROAD_HALF, 1), ccol(&cc, a0, side * k1P, 1), ccol(&cc, a1, side * k1Q, 1), ccol(&cc, a1, side * BR_ROAD_HALF, 1) };
                float t[8] = { uv.u0, va, uv.u0 + uw * f, va, uv.u0 + uw * f, vb, uv.u0, vb };
                br_mb_quad(mb, p, t, col, &up, 0);
            }
        }
        if (wA > 9.7f || wB > 9.7f) {                              /* gravel run-off between the kerb and a set-back barrier */
            float g0A = 9.6f, g0B = 9.6f, g1A = wA > 9.6f ? wA : 9.6f, g1B = wB > 9.6f ? wB : 9.6f;
            PG_V3 q[4] = { rowh(&A, side * g0A, 0.0f), rowh(&A, side * g1A, -0.05f), rowh(&B, side * g1B, -0.05f), rowh(&B, side * g0B, 0.0f) };
            PG_Color gc[4] = { ccol(&cc, s_a, side * g0A, 1), ccol(&cc, s_a, side * g1A, 1), ccol(&cc, s_b, side * g1B, 1), ccol(&cc, s_b, side * g0B, 1) };
            BR_UV gu = wm_uv(WM_GRAVEL);
            float gt[8] = { gu.u0, gu.v1, gu.u1, gu.v1, gu.u1, gu.v0, gu.u0, gu.v0 };
            br_mb_quad(mb, q, gt, gc, &up, 0);
        }
    }
    if (cc.tun) return;                                            /* the tunnel shell takes the place of the barrier */
    /* barriers: inner face and top, pieces on a 3 m grid at the finer levels (every piece has a post) */
    int jersey = jersey_here(&A);
    float h = jersey ? 0.85f : 0.9f;
    BR_UV uvf = wm_uv(lod >= 2 ? (jersey ? WM_JERSEY : WM_BEAMFAR) : (jersey ? WM_JERSEY : WM_BEAM));
    BR_UV uvt = wm_uv(WM_BEAMFAR);
    for (int side = -1; side <= 1; side += 2) {
        PG_V3 inward = pg_v3_scale(hright(&A), (float)-side);
        if (lod >= 2) {
            PG_V3 p[4] = { rowh(&A, side * wA, 0), rowh(&B, side * wB, 0), rowh(&B, side * wB, h), rowh(&A, side * wA, h) };
            PG_Color col[4] = { ccol(&cc, s_a, side * wA, 1), ccol(&cc, s_b, side * wB, 1), ccol(&cc, s_b, side * wB, 1), ccol(&cc, s_a, side * wA, 1) };
            float t[8] = { uvf.u0, uvf.v0, uvf.u0, uvf.v1, uvf.u1, uvf.v1, uvf.u1, uvf.v0 };
            br_mb_quad(mb, p, t, col, &inward, 0);
            PG_V3 q[4] = { rowh(&A, side * wA, h), rowh(&A, side * (wA + 0.35f), h), rowh(&B, side * (wB + 0.35f), h), rowh(&B, side * wB, h) };
            float tt[8] = { uvt.u0, uvt.v0, uvt.u0, uvt.v0, uvt.u0, uvt.v1, uvt.u0, uvt.v1 };
            br_mb_quad(mb, q, tt, col, &up, 0);
            continue;
        }
        for (float sk = floorf(s_a / 3.0f) * 3.0f; sk < s_b - 0.01f; sk += 3.0f) {
            float a0 = sk < s_a ? s_a : sk, a1 = sk + 3.0f > s_b ? s_b : sk + 3.0f;
            if (a1 <= a0 + 0.01f) continue;
            BR_TrackPoint P, Q; br_track_at(a0, &P); br_track_at(a1, &Q);
            float wP = P.wall, wQ = Q.wall;
            float va = uvf.v0 + (uvf.v1 - uvf.v0) * (a0 - sk) / 3.0f, vb = uvf.v0 + (uvf.v1 - uvf.v0) * (a1 - sk) / 3.0f;
            PG_V3 p[4] = { rowh(&P, side * wP, 0), rowh(&Q, side * wQ, 0), rowh(&Q, side * wQ, h), rowh(&P, side * wP, h) };
            PG_Color col[4] = { ccol(&cc, a0, side * wP, 1), ccol(&cc, a1, side * wQ, 1), ccol(&cc, a1, side * wQ, 1), ccol(&cc, a0, side * wP, 1) };
            float t[8] = { uvf.u0, va, uvf.u0, vb, uvf.u1, vb, uvf.u1, va };
            br_mb_quad(mb, p, t, col, &inward, 0);
            PG_V3 q[4] = { rowh(&P, side * wP, h), rowh(&P, side * (wP + 0.35f), h), rowh(&Q, side * (wQ + 0.35f), h), rowh(&Q, side * wQ, h) };
            float tt[8] = { uvt.u0, uvt.v0, uvt.u0, uvt.v0, uvt.u0, uvt.v1, uvt.u0, uvt.v1 };
            br_mb_quad(mb, q, tt, col, &up, 0);
        }
    }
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

void w_road_decals(BR_MB *mb, float s0, float s1)
{
    int city = w_track_region() == BR_REGION_CITY;
    /* every 10 m window decides on its own, from its index only: placement never depends on the level of detail */
    for (int g = (int)floorf(s0 / 10.0f); g * 10 < (int)ceilf(s1); g++) {
        uint32_t h = w_hsh((uint32_t)g * 2654435761u + 0x51u + (uint32_t)br_track_index() * 977u);
        float s = (float)g * 10.0f + 10.0f * w_hf(h + 1u);
        if (s < s0 || s >= s1) continue;
        int tun = has_flag(s, BR_TF_TUNNEL);
        if (has_flag(s, BR_TF_JUMP | BR_TF_UNDERPASS)) continue;
        int lane = (int)(w_hf(h + 2u) * 4.0f) & 3;
        float lc = br_lane_centre(lane);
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
            Dec dr = { s, (w_hf(h + 10u) < 0.5f ? -1.0f : 1.0f) * 6.5f, 0.7f, 0.9f, 0, WD_GRATE, 0 };
            dec_quad(mb, &dr, tun);
        }
    }
    /* painted arrows, one per lane every 130 m, pointing the way that lane travels */
    for (int g = (int)floorf(s0 / 130.0f); g * 130 < (int)ceilf(s1); g++) {
        float s = (float)g * 130.0f + 40.0f;
        if (s < s0 || s >= s1 || has_flag(s, BR_TF_TUNNEL | BR_TF_JUMP | BR_TF_UNDERPASS | BR_TF_BRIDGE)) continue;
        for (int lane = 0; lane < BR_LANES; lane++) {
            Dec a = { s, br_lane_centre(lane), 1.25f, 4.6f, 0, WD_ARROW, br_lane_dir(lane) < 0 };
            dec_quad(mb, &a, 0);
        }
    }
}
