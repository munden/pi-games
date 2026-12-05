/* scenery.c - the world around the road: sky dome, sun, sea, far hills (backdrop phase), the lighting and fog for the time of
 * day (late afternoon, darker inside the tunnel), and the roadside objects baked into per-segment meshes (posts, lamps, palms,
 * pines, bushes, fences, chevron boards, gantries, villas).
 *
 * Backdrop meshes follow the camera (infinitely far).  Per-segment meshes come in three detail levels; each is built with
 * 6 m blocks so the painter order can run either way along the road (see track.c).
 */
#include "br.h"

#include <stdlib.h>
#include <string.h>

typedef struct { PG_Mesh *a[3], *b[3]; PG_V3 origin; } SegScn;
static SegScn *SC;
static PG_Mesh *m_sky, *m_sea, *m_hills;
static PG_V3 sun_dir;                                 /* unit vector TO the sun */

/* ---------------------------------------------------------------- deterministic variation */
static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static float rnd(uint32_t a, uint32_t b, uint32_t c) { return (float)(hsh(a * 73856093u ^ b * 19349663u ^ c * 83492791u) & 0xFFFFu) / 65535.0f; }

static PG_Color col3(float r, float g, float b) { return pg_rgb((uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b)); }

/* ---------------------------------------------------------------- backdrop meshes */
static PG_Mesh *build_sky(void)
{
    BR_MB *mb = br_mb_new();
    static const struct { float r, y; PG_Color c; } ring[] = {
        { 1800, -500, { 0xF6, 0xCF, 0xA2, 255 } }, { 1800, 0, { 0xF8, 0xCE, 0x9E, 255 } }, { 1800, 160, { 0xEE, 0xC0, 0xA0, 255 } },
        { 1800, 520, { 0x8F, 0xB1, 0xDC, 255 } }, { 1500, 1400, { 0x4A, 0x7C, 0xC4, 255 } }, { 600, 1900, { 0x2E, 0x5E, 0xB0, 255 } } };
    const int nr = 6, ns = 20;
    for (int i = 0; i < ns; i++) {
        float a0 = PG_TAU * (float)i / (float)ns, a1 = PG_TAU * (float)(i + 1) / (float)ns;
        for (int k = 0; k + 1 < nr; k++) {
            PG_V3 p[4] = { pg_v3(sinf(a0) * ring[k].r, ring[k].y, -cosf(a0) * ring[k].r), pg_v3(sinf(a1) * ring[k].r, ring[k].y, -cosf(a1) * ring[k].r),
                           pg_v3(sinf(a1) * ring[k + 1].r, ring[k + 1].y, -cosf(a1) * ring[k + 1].r), pg_v3(sinf(a0) * ring[k + 1].r, ring[k + 1].y, -cosf(a0) * ring[k + 1].r) };
            PG_Color c[4] = { ring[k].c, ring[k].c, ring[k + 1].c, ring[k + 1].c };
            float uv[8] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
            PG_V3 in = pg_v3(0, 0.3f, 0);
            in = pg_v3_sub(pg_v3(0, 600, 0), pg_v3_scale(pg_v3_add(p[0], p[2]), 0.5f));
            br_mb_quad(mb, p, uv, c, &in, 0);
        }
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

static PG_Mesh *build_sea(void)
{
    BR_MB *mb = br_mb_new();
    static const float R[] = { 0, 28, 70, 140, 260, 480, 900, 1700, 5200 };
    const int nr = 9, ns = 16;
    for (int i = 0; i < ns; i++) {
        float a0 = PG_TAU * (float)i / (float)ns, a1 = PG_TAU * (float)(i + 1) / (float)ns;
        for (int k = 0; k + 1 < nr; k++) {
            PG_V3 p[4] = { pg_v3(sinf(a0) * R[k], 0, -cosf(a0) * R[k]), pg_v3(sinf(a1) * R[k], 0, -cosf(a1) * R[k]),
                           pg_v3(sinf(a1) * R[k + 1], 0, -cosf(a1) * R[k + 1]), pg_v3(sinf(a0) * R[k + 1], 0, -cosf(a0) * R[k + 1]) };
            float f = (float)k / (float)(nr - 2);
            PG_Color c0 = col3(255, 255, 255), c1 = col3(255 - 70 * f, 255 - 40 * f, 255 - 20 * f);
            PG_Color c[4] = { c0, c0, c1, c1 };
            float u0 = (float)(i & 3) * 0.25f, uw = 0.25f, v0 = (float)(k & 3) * 0.25f;
            float uv[8] = { u0, v0 + 0.25f, u0 + uw, v0 + 0.25f, u0 + uw, v0, u0, v0 };
            PG_V3 up = pg_v3(0, 1, 0);
            br_mb_quad(mb, p, uv, c, &up, 0);
        }
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

static PG_Mesh *build_hills(void)
{
    BR_MB *mb = br_mb_new();
    const int ns = 24;
    const float R = 1250.0f;
    for (int i = 0; i < ns; i++) {
        float a0 = PG_TAU * (float)i / (float)ns, a1 = PG_TAU * (float)(i + 1) / (float)ns, am = 0.5f * (a0 + a1);
        float dx = sinf(am), dz = -cosf(am);
        if (!(dz < -0.30f || dx < -0.55f)) continue;                       /* hills on the north and west; open sea east and south */
        float h = 110.0f + 90.0f * rnd((uint32_t)i, 3, 5);
        PG_V3 p[4] = { pg_v3(sinf(a0) * R, -8, -cosf(a0) * R), pg_v3(sinf(a1) * R, -8, -cosf(a1) * R), pg_v3(sinf(a1) * R, h, -cosf(a1) * R), pg_v3(sinf(a0) * R, h, -cosf(a0) * R) };
        PG_V3 in = pg_v3(-dx, 0, -dz);
        PG_Color c[4] = { col3(255, 235, 215), col3(255, 235, 215), col3(235, 235, 245), col3(235, 235, 245) };
        float flip = (i & 1) ? 1.0f : 0.0f;
        float uv[8] = { flip, 1, 1 - flip, 1, 1 - flip, 0, flip, 0 };
        br_mb_quad(mb, p, uv, c, &in, 0);
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

/* ---------------------------------------------------------------- per-segment objects */
static void place(float s, int side, float o, PG_V3 *p)
{
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 h = pg_v3_norm(pg_v3(-t.tan.z, 0, t.tan.x));
    *p = pg_v3_add(pg_v3(t.pos.x, 0, t.pos.z), pg_v3_scale(h, (float)side * (t.wall + 0.35f + o)));
    p->y = br_track_ground(s, side, o);
}

static void cone(BR_MB *mb, PG_V3 base, float radius, float height, int n, BR_UV uv, PG_Color col, float yaw0)
{
    PG_V3 apex = pg_v3(base.x, base.y + height, base.z);
    for (int i = 0; i < n; i++) {
        float a0 = yaw0 + PG_TAU * (float)i / (float)n, a1 = yaw0 + PG_TAU * (float)(i + 1) / (float)n, am = 0.5f * (a0 + a1);
        PG_V3 p0 = pg_v3(base.x + cosf(a0) * radius, base.y, base.z + sinf(a0) * radius), p1 = pg_v3(base.x + cosf(a1) * radius, base.y, base.z + sinf(a1) * radius);
        PG_V3 hint = pg_v3(cosf(am), 0.5f, sinf(am));
        float t[6] = { uv.u0, uv.v1, uv.u1, uv.v1, 0.5f * (uv.u0 + uv.u1), uv.v0 };
        br_mb_tri(mb, p0, p1, apex, t, col, &hint, 0);
    }
}

static void emit_post(BR_MB *mb, float s, int side)
{
    PG_V3 b; place(s, side, 0.55f, &b);
    BR_UV uv = br_uv_scn(BRS_POST);
    br_mb_prism(mb, b, pg_v3(b.x, b.y + 1.05f, b.z), 0.10f, 0.08f, 4, uv, pg_rgb(255, 255, 255), 0);
}

static void emit_lamp(BR_MB *mb, float s, int side, int bridge)
{
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 h = pg_v3_norm(pg_v3(-t.tan.z, 0, t.tan.x));
    float off = side * (t.wall + (bridge ? 0.12f : 0.9f));
    PG_V3 b = pg_v3_add(pg_v3(t.pos.x, bridge ? t.pos.y : br_track_ground(s, side, 0.55f), t.pos.z), pg_v3_scale(h, off));
    if (bridge) b.y = t.pos.y - off * sinf(t.bank);
    PG_V3 top = pg_v3(b.x, b.y + 9.0f, b.z);
    BR_UV pole = br_uv_scn(BRS_POLE);
    br_mb_prism(mb, b, top, 0.13f, 0.08f, 5, pole, pg_rgb(255, 255, 255), 0);
    PG_V3 tip = pg_v3_add(top, pg_v3_scale(h, -side * 2.8f)); tip.y += 0.5f;
    br_mb_prism(mb, top, tip, 0.07f, 0.06f, 4, pole, pg_rgb(255, 255, 255), 0);
    PG_V3 a = pg_v3_add(tip, pg_v3_scale(pg_v3_norm(pg_v3(t.tan.x, 0, t.tan.z)), -0.5f)), c = pg_v3_add(tip, pg_v3_scale(pg_v3_norm(pg_v3(t.tan.x, 0, t.tan.z)), 0.5f));
    PG_V3 sx = pg_v3_scale(h, 0.35f);
    PG_V3 q[4] = { pg_v3_sub(a, sx), pg_v3_add(a, sx), pg_v3_add(c, sx), pg_v3_sub(c, sx) };
    PG_V3 dn = pg_v3(0, -1, 0);
    q[0].y = q[1].y = q[2].y = q[3].y = tip.y - 0.12f;
    br_mb_quad_uv(mb, q, br_uv_scn(BRS_LAMP), NULL, &dn, 0);
}

static void emit_palm(BR_MB *mb, float s, int side, uint32_t seed)
{
    float o = 1.0f + 3.5f * rnd(seed, 1, 1);
    PG_V3 b; place(s, side, o, &b);
    float h = 6.0f + 2.5f * rnd(seed, 2, 1), lean = (rnd(seed, 3, 1) - 0.5f) * 1.6f, yaw = PG_TAU * rnd(seed, 4, 1);
    PG_V3 top = pg_v3(b.x + cosf(yaw) * lean, b.y + h, b.z + sinf(yaw) * lean);
    br_mb_prism(mb, b, top, 0.26f, 0.13f, 5, br_uv_scn(BRS_PALM_TRUNK), pg_rgb(255, 255, 255), 0);
    BR_UV fr = br_uv_scn(BRS_FROND);
    for (int k = 0; k < 5; k++) {
        float a = yaw + PG_TAU * ((float)k + 0.4f * rnd(seed, 5, (uint32_t)k)) / 5.0f;
        PG_V3 dir = pg_v3(cosf(a), 0, sinf(a)), perp = pg_v3(-sinf(a), 0, cosf(a));
        PG_V3 tip = pg_v3_add(top, pg_v3_add(pg_v3_scale(dir, 3.1f), pg_v3(0, -1.0f, 0)));
        PG_V3 mid = pg_v3_add(top, pg_v3(0, 0.25f, 0));
        PG_V3 p[4] = { pg_v3_sub(mid, pg_v3_scale(perp, 0.55f)), pg_v3_add(mid, pg_v3_scale(perp, 0.55f)), pg_v3_add(tip, pg_v3_scale(perp, 0.45f)), pg_v3_sub(tip, pg_v3_scale(perp, 0.45f)) };
        /* the frond texture runs root (u0) to tip (u1), so map u along the length */
        float uv[8] = { fr.u0, fr.v1, fr.u0, fr.v0, fr.u1, fr.v0, fr.u1, fr.v1 };
        br_mb_quad(mb, p, uv, NULL, &dir, 1);
    }
}

static void emit_pine(BR_MB *mb, float s, int side, uint32_t seed)
{
    float o = 4.0f + 14.0f * rnd(seed, 1, 2);
    PG_V3 b; place(s, side, o, &b);
    float h = 6.5f + 4.5f * rnd(seed, 2, 2), r = 1.7f + 0.8f * rnd(seed, 3, 2);
    br_mb_prism(mb, pg_v3(b.x, b.y - 0.3f, b.z), pg_v3(b.x, b.y + 1.8f, b.z), 0.22f, 0.18f, 4, br_uv_scn(BRS_PALM_TRUNK), pg_rgb(255, 255, 255), 0);
    BR_UV uv = br_uv_scn(BRS_PINE);
    float yaw = PG_TAU * rnd(seed, 4, 2);
    cone(mb, pg_v3(b.x, b.y + 1.4f, b.z), r, h * 0.62f, 7, uv, pg_rgb(255, 255, 255), yaw);
    cone(mb, pg_v3(b.x, b.y + 1.4f + h * 0.38f, b.z), r * 0.72f, h * 0.62f, 7, uv, pg_rgb(235, 245, 235), yaw + 0.4f);
}

static void emit_bush(BR_MB *mb, float s, int side, uint32_t seed)
{
    float o = 0.9f + 2.2f * rnd(seed, 1, 3);
    PG_V3 b; place(s, side, o, &b);
    BR_UV uv = br_uv_scn(BRS_BUSH);
    float yaw = PG_PI * rnd(seed, 2, 3), w = 1.1f + 0.8f * rnd(seed, 3, 3), hh = 1.1f + 0.5f * rnd(seed, 4, 3);
    for (int k = 0; k < 2; k++) {
        float a = yaw + (float)k * PG_PI * 0.5f;
        PG_V3 dir = pg_v3(cosf(a), 0, sinf(a));
        PG_V3 p[4] = { pg_v3_sub(b, pg_v3_scale(dir, w)), pg_v3_add(b, pg_v3_scale(dir, w)), pg_v3_add(pg_v3(b.x, b.y + hh, b.z), pg_v3_scale(dir, w)), pg_v3_sub(pg_v3(b.x, b.y + hh, b.z), pg_v3_scale(dir, w)) };
        PG_V3 hint = pg_v3(-dir.z, 0, dir.x);
        br_mb_quad_uv(mb, p, uv, NULL, &hint, 1);
    }
}

static void emit_fence(BR_MB *mb, float s0, float len, int side)
{
    float s1 = s0 + len;
    PG_V3 a, b;
    place(s0, side, 3.0f, &a); place(s1, side, 3.0f, &b);
    BR_UV uv = br_uv_scn(BRS_FENCE);
    PG_V3 p[4] = { a, b, pg_v3(b.x, b.y + 1.0f, b.z), pg_v3(a.x, a.y + 1.0f, a.z) };
    PG_V3 hint = pg_v3_norm(pg_v3_cross(pg_v3_sub(b, a), pg_v3(0, 1, 0)));
    float uvs[8] = { uv.u0, uv.v1, uv.u1, uv.v1, uv.u1, uv.v0, uv.u0, uv.v0 };
    br_mb_quad(mb, p, uvs, NULL, &hint, 1);
}

static void emit_chevron(BR_MB *mb, float s, int side)
{
    PG_V3 b; place(s, side, 1.4f, &b);
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 tan = pg_v3_norm(pg_v3(t.tan.x, 0, t.tan.z)), h = pg_v3_norm(pg_v3(-t.tan.z, 0, t.tan.x));
    br_mb_prism(mb, b, pg_v3(b.x, b.y + 1.5f, b.z), 0.05f, 0.05f, 4, br_uv_scn(BRS_POLE), pg_rgb(255, 255, 255), 0);
    /* board faces the approaching driver (against the direction of play), tilted to the road */
    PG_V3 c = pg_v3(b.x, b.y + 1.75f, b.z), w = pg_v3_scale(h, 0.7f);
    PG_V3 p[4] = { pg_v3_sub(pg_v3(c.x, c.y - 0.6f, c.z), w), pg_v3_add(pg_v3(c.x, c.y - 0.6f, c.z), w), pg_v3_add(pg_v3(c.x, c.y + 0.6f, c.z), w), pg_v3_sub(pg_v3(c.x, c.y + 0.6f, c.z), w) };
    PG_V3 hint = pg_v3_scale(tan, -1.0f);
    br_mb_quad_uv(mb, p, br_uv_scn(BRS_CHEVRON), NULL, &hint, 0);
}

static void emit_gantry(BR_MB *mb, float s)
{
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 tan = pg_v3_norm(pg_v3(t.tan.x, 0, t.tan.z)), h = pg_v3_norm(pg_v3(-t.tan.z, 0, t.tan.x));
    BR_UV steel = br_uv_scn(BRS_STEEL);
    float off = t.wall + 1.2f;
    for (int side = -1; side <= 1; side += 2) {
        PG_V3 b = pg_v3_add(pg_v3(t.pos.x, br_track_ground(s, side, 0.9f), t.pos.z), pg_v3_scale(h, side * off));
        br_mb_prism(mb, pg_v3(b.x, b.y - 0.5f, b.z), pg_v3(b.x, b.y + 7.6f, b.z), 0.28f, 0.24f, 5, steel, pg_rgb(255, 255, 255), 0);
    }
    PG_V3 c = pg_v3(t.pos.x, t.pos.y + 7.4f, t.pos.z);
    br_mb_box(mb, c, h, pg_v3(0, 1, 0), tan, off + 0.3f, 0.32f, 0.32f, steel, pg_rgb(255, 255, 255), 0);
    PG_V3 q = pg_v3(c.x, c.y - 0.4f, c.z);
    PG_V3 front = pg_v3_add(q, pg_v3_scale(tan, -0.4f));
    PG_V3 w = pg_v3_scale(h, 5.2f);
    PG_V3 p[4] = { pg_v3_sub(pg_v3(front.x, front.y - 2.6f, front.z), w), pg_v3_add(pg_v3(front.x, front.y - 2.6f, front.z), w), pg_v3_add(pg_v3(front.x, front.y + 0.2f, front.z), w), pg_v3_sub(pg_v3(front.x, front.y + 0.2f, front.z), w) };
    PG_V3 hint = pg_v3_scale(tan, -1.0f);
    br_mb_quad_uv(mb, p, br_uv_scn(BRS_SIGN), NULL, &hint, 0);
}

static void emit_villa(BR_MB *mb, float s, int side, uint32_t seed)
{
    float o = 24.0f + 12.0f * rnd(seed, 1, 4);
    PG_V3 b; place(s, side, o, &b);
    float w = 4.2f + 1.5f * rnd(seed, 2, 4), l = 5.0f + 2.0f * rnd(seed, 3, 4), hh = 3.2f + 1.0f * rnd(seed, 4, 4);
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 tan = pg_v3_norm(pg_v3(t.tan.x, 0, t.tan.z)), h = pg_v3_norm(pg_v3(-t.tan.z, 0, t.tan.x));
    PG_V3 c = pg_v3(b.x, b.y + hh * 0.5f - 0.3f, b.z);
    br_mb_box(mb, c, h, pg_v3(0, 1, 0), tan, w, hh * 0.5f + 0.3f, l, br_uv_scn(BRS_VILLA_WALL), pg_rgb(255, 255, 255), 1);
    /* hipped roof: a 4 sided cone */
    PG_V3 apex = pg_v3(b.x, b.y + hh + 1.7f, b.z);
    PG_V3 corner[4] = { pg_v3_add(pg_v3_add(pg_v3(b.x, b.y + hh, b.z), pg_v3_scale(h, -w * 1.1f)), pg_v3_scale(tan, -l * 1.1f)),
                        pg_v3_add(pg_v3_add(pg_v3(b.x, b.y + hh, b.z), pg_v3_scale(h, w * 1.1f)), pg_v3_scale(tan, -l * 1.1f)),
                        pg_v3_add(pg_v3_add(pg_v3(b.x, b.y + hh, b.z), pg_v3_scale(h, w * 1.1f)), pg_v3_scale(tan, l * 1.1f)),
                        pg_v3_add(pg_v3_add(pg_v3(b.x, b.y + hh, b.z), pg_v3_scale(h, -w * 1.1f)), pg_v3_scale(tan, l * 1.1f)) };
    BR_UV ru = br_uv_scn(BRS_VILLA_ROOF);
    for (int i = 0; i < 4; i++) {
        PG_V3 mid = pg_v3_scale(pg_v3_add(corner[i], corner[(i + 1) % 4]), 0.5f);
        PG_V3 hint = pg_v3(mid.x - b.x, 0.8f, mid.z - b.z);
        float t6[6] = { ru.u0, ru.v1, ru.u1, ru.v1, 0.5f * (ru.u0 + ru.u1), ru.v0 };
        br_mb_tri(mb, corner[i], corner[(i + 1) % 4], apex, t6, pg_rgb(255, 255, 255), &hint, 0);
    }
}

/* everything whose position falls in [s_lo, s_hi) for one detail level */
static void emit_window(BR_MB *mb, float s_lo, float s_hi, int lod)
{
    BR_TrackPoint t; br_track_at(0.5f * (s_lo + s_hi), &t);
    int tunnel = (t.flags & BR_TF_TUNNEL) != 0, bridge = (t.flags & BR_TF_BRIDGE) != 0;
    if (tunnel) return;
    uint32_t base = (uint32_t)(s_lo);
    /* delineator posts every 12 m on both sides (near only; not on the bridge) */
    if (lod == 0 && !bridge)
        for (float s = ceilf(s_lo / 12.0f) * 12.0f; s < s_hi; s += 12.0f) { emit_post(mb, s, -1); emit_post(mb, s, 1); }
    /* lamps every 36 m, alternating sides */
    if (lod <= 1)
        for (float s = ceilf(s_lo / 36.0f) * 36.0f; s < s_hi; s += 36.0f) { int k = (int)(s / 36.0f); emit_lamp(mb, s, (k & 1) ? 1 : -1, bridge); }
    if (bridge) return;
    /* chevron boards on the outside of tight bends */
    if (lod == 0 && fabsf(t.curv) > 1.0f / 300.0f)
        for (float s = ceilf(s_lo / 12.0f) * 12.0f; s < s_hi; s += 12.0f) emit_chevron(mb, s, t.curv > 0 ? -1 : 1);
    /* trees, bushes, fences, villas, per side */
    for (int side = -1; side <= 1; side += 2) {
        int type = side < 0 ? t.side_l : t.side_r;
        if (type == BR_SIDE_NONE) continue;
        uint32_t sd = (uint32_t)(side + 2);
        float sp = type == BR_SIDE_HILL ? 15.0f : 30.0f;
        for (float s = ceilf(s_lo / sp) * sp; s < s_hi; s += sp) {
            uint32_t seed = (uint32_t)(s) * 31u + sd * 977u;
            float j = rnd(seed, 9, 9);
            if (j < 0.25f) continue;
            if (type == BR_SIDE_HILL) emit_pine(mb, s + 3.0f * j, side, seed);
            else emit_palm(mb, s + 4.0f * j, side, seed);
        }
        if (lod == 0) {
            for (float s = ceilf(s_lo / 10.0f) * 10.0f; s < s_hi; s += 10.0f) {
                uint32_t seed = (uint32_t)(s) * 17u + sd * 313u;
                if (rnd(seed, 7, 7) < 0.55f) emit_bush(mb, s + 2.0f * rnd(seed, 8, 8), side, seed);
            }
            if (type != BR_SIDE_CLIFF) for (float s = ceilf(s_lo / 6.0f) * 6.0f; s < s_hi; s += 6.0f) emit_fence(mb, s, 6.0f, side);
        }
        if (type == BR_SIDE_HILL)
            for (float s = ceilf(s_lo / 96.0f) * 96.0f; s < s_hi; s += 96.0f) {
                uint32_t seed = (uint32_t)(s) * 5u + sd;
                if (rnd(seed, 6, 6) < 0.8f) emit_villa(mb, s, side, seed);
            }
    }
    (void)base;
    int seg = (int)(s_lo / BR_SEG_LEN);
    if (seg % 25 == 4 && s_lo - (float)seg * BR_SEG_LEN < 0.1f) {
        float gs = (float)seg * BR_SEG_LEN + 12.0f;
        int clear = 1;                                   /* no sign gantries on or near the bridge, tunnel, hairpin and the jump */
        for (float o = -160.0f; o <= 200.0f; o += 40.0f) { BR_TrackPoint tp; br_track_at(gs + o, &tp); if (tp.flags) clear = 0; }
        if (clear) emit_gantry(mb, gs);
    }
}

static void build_segments(void)
{
    int n = br_track_segments();
    SC = calloc((size_t)n, sizeof *SC);
    if (!SC) pg_fatal("out of memory (scenery)");
    BR_MB *mb = br_mb_new();
    for (int i = 0; i < n; i++) {
        float s0 = (float)i * BR_SEG_LEN;
        BR_TrackPoint m; br_track_at(s0 + BR_SEG_LEN * 0.5f, &m);
        SC[i].origin = m.pos;
        for (int lod = 0; lod < 3; lod++) {
            br_mb_reset(mb);
            for (int w = 0; w < 4; w++) { emit_window(mb, s0 + (float)w * 6.0f, s0 + (float)(w + 1) * 6.0f, lod); br_mb_block(mb); }
            if (br_mb_tris(mb) > 0) SC[i].a[lod] = br_mb_finish_pair(mb, SC[i].origin, &SC[i].b[lod]);
        }
    }
    br_mb_free(mb);
}

/* ---------------------------------------------------------------- module */
int br_scenery_init(void)
{
    sun_dir = pg_v3_norm(pg_v3(-0.80f, 0.27f, 0.50f));
    m_sky = build_sky();
    m_sea = build_sea();
    m_hills = build_hills();
    build_segments();
    return 0;
}
void br_scenery_update(void) {}

void br_scenery_segment(int seg, int lod, int against)
{
    { static int skip = -1; if (skip < 0) { const char *e = getenv("BR_SKIP"); skip = e && strstr(e, "roadside") ? 1 : 0; } if (skip) return; }
    if (!SC || seg < 0 || seg >= br_track_segments()) return;
    const SegScn *sc = &SC[seg];
    if (!sc->a[lod]) return;
    PG_M4 m = pg_m4_translate(sc->origin.x, sc->origin.y, sc->origin.z);
    pg3d_mesh(against ? sc->a[lod] : sc->b[lod], br_tex()->scenery, &m, pg_rgb(255, 255, 255), PG3D_BG | PG3D_TWOSIDED);
}

static PG_Color mixc(PG_Color a, PG_Color b, float t) { return pg_color_lerp(a, b, t); }

void br_scenery_render(SDL_Renderer *r, int phase)
{
    (void)r;
    if (phase != BR_PH_BACKDROP) return;
    const BR_View *v = br_view();
    float tun = br_track_tunnel(br_player()->s);
    /* late afternoon light, dimmed and warmed inside the tunnel */
    PG_Color key_o = pg_rgb(255, 214, 160), key_i = pg_rgb(70, 62, 48);
    PG_Color up_o = pg_rgb(128, 148, 190), up_i = pg_rgb(150, 125, 90);
    PG_Color dn_o = pg_rgb(112, 92, 72), dn_i = pg_rgb(110, 90, 62);
    pg3d_light(sun_dir, mixc(key_o, key_i, tun), mixc(up_o, up_i, tun), mixc(dn_o, dn_i, tun));
    PG_Color fog_o = pg_rgb(0xE8, 0xC4, 0xA2), fog_i = pg_rgb(0x28, 0x1E, 0x14);
    pg3d_fog(mixc(fog_o, fog_i, tun), 140.0f - 70.0f * tun, 470.0f - 280.0f * tun);

    PG_M4 mc = pg_m4_translate(v->eye.x, v->eye.y, v->eye.z);
    const BR_Tex *tx = br_tex();
    unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED;
    pg3d_mesh(m_sky, tx->sky, &mc, pg_rgb(255, 255, 255), fl);
    /* sun: a warm soft glow and a bright core, behind everything */
    PG_V3 sp = pg_v3_add(v->eye, pg_v3_scale(sun_dir, 1500.0f));
    pg3d_sprite(tx->flame, sp, 1100.0f, 1100.0f, 0, pg_rgba(255, 190, 120, 120), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
    pg3d_sprite(tx->flame, sp, 420.0f, 420.0f, 0, pg_rgba(255, 232, 190, 255), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
    PG_M4 ms = pg_m4_translate(v->eye.x, BR_SEA_Y, v->eye.z);
    pg3d_mesh(m_sea, tx->sea, &ms, pg_rgb(255, 255, 255), PG3D_BG | PG3D_UNLIT);
    PG_M4 mh = pg_m4_translate(v->eye.x, BR_SEA_Y, v->eye.z);
    pg3d_mesh(m_hills, tx->hills, &mh, pg_rgb(255, 255, 255), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
}

void br_scenery_shutdown(void)
{
    if (SC) {
        int n = br_track_segments();
        for (int i = 0; i < n; i++) for (int l = 0; l < 3; l++) br_mesh_free_pair(SC[i].a[l], SC[i].b[l]);
        free(SC); SC = NULL;
    }
    pg_mesh_free(m_sky); pg_mesh_free(m_sea); pg_mesh_free(m_hills);
    m_sky = m_sea = m_hills = NULL;
}
