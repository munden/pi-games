/* scenery.c - the world around the road.
 *
 *  - backdrop (BR_PH_BACKDROP, follows the camera): sky dome gradient, stars, sun or moon, a far ridge or skyline ring and the
 *    floor (sea / city ground / valley), plus the lighting and fog of the theme (darker and warmer inside a tunnel);
 *  - per-segment objects baked into meshes at three detail levels: lamp posts, reflective posts, chevron boards, pictogram signs,
 *    palms, pines, bushes, villas, boulders (scenery sheet of paint.c) and city buildings with lit windows and neon-like panels
 *    (own sheets, drawn unlit);
 *  - the glow sprites: every lamp, tunnel strip, neon panel, sign, reflector and chevron has an additive light, listed per segment
 *    and drawn when the segment is drawn.  br_world_lights() returns them to other modules.
 *
 * Objects repeat at fixed spacings on both sides (that repetition is what sells speed).  Everything is deterministic: placement
 * depends only on the track and the seed, so the meshes and the light lists always agree. */
#include "world.h"
#include "loc.h"

typedef struct {
    PG_Mesh *m[SC_N][3][2];                    /* [category][lod][ascending / descending] */
    PG_V3 origin;
    BR_Light *lt; int nlt;
    int built;
} SegScn;
static SegScn *SC;
static int nseg_built;
static PG_Mesh *m_sky, *m_stars, *m_floor, *m_ridge[3], *m_cloud;
static int floor_mat;
static int g_bg_front;                       /* BG triangles the backdrop phase submitted this frame (sky, floor, ridges, landmarks) */
static const float RING_R[3] = { 1230.0f, 1150.0f, 1070.0f };

typedef struct { float s; int side, pict; } Sign;
static Sign signs[160];
static int nsigns;

/* ---------------------------------------------------------------- deterministic variation */
static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static float rnd(uint32_t a, uint32_t b, uint32_t c) { return (float)(hsh(a * 73856093u ^ b * 19349663u ^ c * 83492791u) & 0xFFFFu) / 65535.0f; }
static PG_Color col3(float r, float g, float b) { return pg_rgb((uint8_t)(r > 255 ? 255 : r), (uint8_t)(g > 255 ? 255 : g), (uint8_t)(b > 255 ? 255 : b)); }
static PG_Color mixc(PG_Color a, PG_Color b, float t) { return pg_color_lerp(a, b, t); }
static PG_V3 rowpos(const BR_TrackPoint *p, float d, float dy) { PG_V3 v = pg_v3_add(p->pos, pg_v3_scale(p->right, d)); v.y += dy; return v; }
static float smooth_fade(float d, float maxd) { float t = (d - 0.55f * maxd) / (0.45f * maxd); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }
static PG_V3 hdir(const BR_TrackPoint *t) { return pg_v3_norm(pg_v3(-t->tan.z, 0, t->tan.x)); }
static PG_V3 fdir(const BR_TrackPoint *t) { return pg_v3_norm(pg_v3(t->tan.x, 0, t->tan.z)); }

/* ---------------------------------------------------------------- backdrop meshes */
static PG_Mesh *build_sky(void)
{
    const WTheme *th = w_theme();
    BR_MB *mb = br_mb_new();
    PG_Color ring_c[6] = { th->sky_hor, th->sky_hor, mixc(th->sky_hor, th->sky_mid, 0.5f), th->sky_mid, mixc(th->sky_mid, th->sky_zen, 0.6f), th->sky_zen };
    static const float rr[6] = { 1800, 1800, 1800, 1800, 1500, 600 }, ry[6] = { -500, 0, 160, 520, 1400, 1900 };
    const int ns = 12;
    for (int i = 0; i < ns; i++) {
        float a0 = PG_TAU * (float)i / (float)ns, a1 = PG_TAU * (float)(i + 1) / (float)ns;
        for (int k = 0; k + 1 < 6; k++) {
            PG_V3 p[4] = { pg_v3(sinf(a0) * rr[k], ry[k], -cosf(a0) * rr[k]), pg_v3(sinf(a1) * rr[k], ry[k], -cosf(a1) * rr[k]),
                           pg_v3(sinf(a1) * rr[k + 1], ry[k + 1], -cosf(a1) * rr[k + 1]), pg_v3(sinf(a0) * rr[k + 1], ry[k + 1], -cosf(a0) * rr[k + 1]) };
            PG_Color c[4] = { ring_c[k], ring_c[k], ring_c[k + 1], ring_c[k + 1] };
            float uv[8] = { 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f };
            PG_V3 in = pg_v3_sub(pg_v3(0, 600, 0), pg_v3_scale(pg_v3_add(p[0], p[2]), 0.5f));
            br_mb_quad(mb, p, uv, c, &in, 0);
        }
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

/* a link route blends the sky: the dome's vertex colours follow the theme at the player (same ring heights as build_sky) */
static void recolor_sky(const WTheme *th)
{
    if (!m_sky) return;
    PG_Color ring_c[6] = { th->sky_hor, th->sky_hor, mixc(th->sky_hor, th->sky_mid, 0.5f), th->sky_mid, mixc(th->sky_mid, th->sky_zen, 0.6f), th->sky_zen };
    static const float ry[6] = { -500, 0, 160, 520, 1400, 1900 };
    for (int i = 0; i < m_sky->nv; i++)
        for (int k = 0; k < 6; k++)
            if (fabsf(m_sky->v[i].y - ry[k]) < 0.5f) { m_sky->v[i].c = ring_c[k]; break; }
}

static PG_Mesh *build_stars(void)
{
    BR_MB *mb = br_mb_new();
    static const float rr[4] = { 1700, 1650, 1300, 500 }, ry[4] = { 650, 950, 1350, 1620 };   /* above the cloud layer only */
    const int ns = 24;
    BR_UV uv = wk_uv(WK_STARS);
    for (int i = 0; i < ns; i++) {
        float a0 = PG_TAU * (float)i / (float)ns, a1 = PG_TAU * (float)(i + 1) / (float)ns;
        for (int k = 0; k + 1 < 4; k++) {
            PG_V3 p[4] = { pg_v3(sinf(a0) * rr[k], ry[k], -cosf(a0) * rr[k]), pg_v3(sinf(a1) * rr[k], ry[k], -cosf(a1) * rr[k]),
                           pg_v3(sinf(a1) * rr[k + 1], ry[k + 1], -cosf(a1) * rr[k + 1]), pg_v3(sinf(a0) * rr[k + 1], ry[k + 1], -cosf(a0) * rr[k + 1]) };
            PG_V3 in = pg_v3_sub(pg_v3(0, 600, 0), pg_v3_scale(pg_v3_add(p[0], p[2]), 0.5f));
            float flip = (i + k) & 1 ? 1.0f : 0.0f;
            float u0 = flip ? uv.u1 : uv.u0, u1 = flip ? uv.u0 : uv.u1;
            float t[8] = { u0, uv.v1, u1, uv.v1, u1, uv.v0, u0, uv.v0 };
            float fade = k == 0 ? 0.55f : 1.0f;
            PG_Color c[4] = { col3(255 * fade, 255 * fade, 255 * fade), col3(255 * fade, 255 * fade, 255 * fade), col3(255, 255, 255), col3(255, 255, 255) };
            br_mb_quad(mb, p, t, c, &in, 0);
        }
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

static PG_Mesh *build_floor(void)
{
    const WTheme *th = w_theme();
    int mat = th->backdrop == 0 && !w_track_inland() ? W2_SEA : th->backdrop == 1 ? W2_CITY : W2_VALLEY;      /* an inland location has land, not sea, to the horizon */
    floor_mat = mat;
    BR_UV uv0 = w2_uv(mat);
    BR_MB *mb = br_mb_new();
    static const float R[] = { 0, 30, 70, 130, 230, 420, 800, 1600, 5200 };
    const int nr = 9, ns = 16;
    for (int i = 0; i < ns; i++) {
        float a0 = PG_TAU * (float)i / (float)ns, a1 = PG_TAU * (float)(i + 1) / (float)ns;
        for (int k = 0; k + 1 < nr; k++) {
            PG_V3 p[4] = { pg_v3(sinf(a0) * R[k], 0, -cosf(a0) * R[k]), pg_v3(sinf(a1) * R[k], 0, -cosf(a1) * R[k]),
                           pg_v3(sinf(a1) * R[k + 1], 0, -cosf(a1) * R[k + 1]), pg_v3(sinf(a0) * R[k + 1], 0, -cosf(a0) * R[k + 1]) };
            PG_Color c = th->floor_tint;
            PG_Color cc[4] = { c, c, c, c };
            float flip = (i & 1) ? 1.0f : 0.0f;
            float u0 = flip ? uv0.u1 : uv0.u0, u1 = flip ? uv0.u0 : uv0.u1;
            float t[8] = { u0, uv0.v1, u1, uv0.v1, u1, uv0.v0, u0, uv0.v0 };
            PG_V3 up = pg_v3(0, 1, 0);
            br_mb_quad(mb, p, t, cc, &up, 0);
        }
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

static int ring_tex_id(int ring)
{
    const WTheme *th = w_theme();
    if (th->backdrop == 1) return ring == 0 ? WK_SKYLINE : ring == 1 ? WK_SKYLINE2 : -1;
    if (th->backdrop == 0) return ring == 0 ? WK_RIDGE : ring == 1 ? WK_RIDGE2 : -1;
    return ring == 0 ? WK_RIDGE : ring == 1 ? WK_RIDGE2 : WK_RIDGE3;
}

/* far ranges or skyline rings: three layers with rising haze, nearer layers lower and darker */
static PG_Mesh *build_ridge(int ring)
{
    const WTheme *th = w_theme();
    int id = ring_tex_id(ring);
    if (id < 0) return NULL;
    BR_MB *mb = br_mb_new();
    BR_UV uv = wk_uv(id);
    static const float hs[3] = { 1.0f, 0.62f, 0.40f }, haze[3] = { 0.55f, 0.36f, 0.18f };
    float R = RING_R[ring];
    const int ns = 24;
    for (int i = 0; i < ns; i++) {
        float a0 = PG_TAU * (float)i / (float)ns, a1 = PG_TAU * (float)(i + 1) / (float)ns, am = 0.5f * (a0 + a1);
        float h = th->ridge_h * hs[ring] * (0.75f + 0.5f * rnd((uint32_t)i + (uint32_t)ring * 31u, 3, 5));
        if (th->backdrop == 0) { if (rnd((uint32_t)i + (uint32_t)ring * 17u, 8, 1) < 0.45f) continue; h *= 0.55f; }       /* coast: low hills here and there, open sea between */
        PG_V3 p[4] = { pg_v3(sinf(a0) * R, -8, -cosf(a0) * R), pg_v3(sinf(a1) * R, -8, -cosf(a1) * R),
                       pg_v3(sinf(a1) * R, h, -cosf(a1) * R), pg_v3(sinf(a0) * R, h, -cosf(a0) * R) };
        PG_V3 in = pg_v3(-sinf(am), 0, cosf(am));
        float flip = ((i + ring) & 1) ? 1.0f : 0.0f;
        float u0 = flip ? uv.u1 : uv.u0, u1 = flip ? uv.u0 : uv.u1;
        float t[8] = { u0, uv.v1, u1, uv.v1, u1, uv.v0, u0, uv.v0 };
        PG_Color tint = th->backdrop == 1 ? mixc(th->ridge_tint, pg_rgb(255, 255, 255), 0.25f) : th->ridge_tint;
        PG_Color hi = mixc(tint, th->fog, haze[ring]);
        PG_Color lo = mixc(tint, th->fog, 0.75f);
        PG_Color c[4] = { lo, lo, hi, hi };
        br_mb_quad(mb, p, t, c, &in, 0);
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

static PG_Mesh *build_cloud(void)
{
    const WTheme *th = w_theme();
    BR_MB *mb = br_mb_new();
    BR_UV uv = wk_uv(WK_CLOUD);
    const int ns = 18;
    static const float R = 1650.0f;
    PG_Color base = th->stars ? mixc(th->sky_mid, th->sky_hor, 0.5f) : mixc(th->sky_hor, pg_rgb(255, 240, 230), 0.45f);
    PG_Color hi = th->stars ? mixc(th->sky_mid, th->sky_hor, 0.25f) : mixc(th->sky_mid, th->sky_hor, 0.35f);
    for (int band = 0; band < 2; band++) {
        float y0 = band ? 380.0f : 150.0f, y1 = y0 + (band ? 210.0f : 190.0f);
        for (int i = 0; i < ns; i++) {
            float a0 = PG_TAU * (float)i / (float)ns, a1 = PG_TAU * (float)(i + 1) / (float)ns;
            PG_V3 p[4] = { pg_v3(sinf(a0) * R, y0, -cosf(a0) * R), pg_v3(sinf(a1) * R, y0, -cosf(a1) * R), pg_v3(sinf(a1) * R, y1, -cosf(a1) * R), pg_v3(sinf(a0) * R, y1, -cosf(a0) * R) };
            float flip = ((i + band) & 1) ? 1.0f : 0.0f;
            float u0 = flip ? uv.u1 : uv.u0, u1 = flip ? uv.u0 : uv.u1;
            float t[8] = { u0, uv.v1, u1, uv.v1, u1, uv.v0, u0, uv.v0 };
            PG_Color c[4] = { base, base, hi, hi };
            br_mb_quad(mb, p, t, c, NULL, 1);
        }
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

/* ---------------------------------------------------------------- placement helpers */
static void place(float s, int side, float o, PG_V3 *p)
{
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 h = hdir(&t);
    *p = pg_v3_add(pg_v3(t.pos.x, 0, t.pos.z), pg_v3_scale(h, (float)side * ((side < 0 ? t.wall_l : t.wall_r) + 0.35f + o)));
    p->y = br_track_ground(s, side, o);
}

static PG_Color shade_at(float s, int side, float o, float mul)
{
    BR_TrackPoint t; br_track_at(s, &t);
    return w_shade(s, side * ((side < 0 ? t.wall_l : t.wall_r) + 0.35f + o), mul);
}

static int structure_at(int flags) { return (flags & (BR_TF_BRIDGE | BR_TF_DAM | BR_TF_VIADUCT)) != 0; }

static void lamp_head(float s, int side, int deck, PG_V3 *base, PG_V3 *head)
{
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 h = hdir(&t);
    float off = side * ((side < 0 ? t.wall_l : t.wall_r) + (deck ? 0.12f : 0.9f));
    PG_V3 b = pg_v3_add(pg_v3(t.pos.x, deck ? t.pos.y : br_track_ground(s, side, 0.55f), t.pos.z), pg_v3_scale(h, off));
    if (deck) b.y = t.pos.y - off * sinf(t.bank);
    PG_V3 top = pg_v3(b.x, b.y + 9.0f, b.z);
    PG_V3 tip = pg_v3_add(top, pg_v3_scale(h, -side * 2.8f)); tip.y += 0.5f;
    *base = b;
    *head = pg_v3(tip.x, tip.y - 0.2f, tip.z);
}

/* ---------------------------------------------------------------- light list */
static void add_light(SegScn *sc, PG_V3 pos, PG_Color col, float size, int kind, float s)
{
    if (sc->nlt >= 40) return;
    BR_Light *l = &sc->lt[sc->nlt++];
    l->pos = pos; l->col = col; l->size = size; l->kind = kind; l->s = s;
}

/* ---------------------------------------------------------------- object emitters (scenery sheet) */
static BR_MB *sc_mbs[SC_N];
static void emit_lamp(BR_MB *mb, float s, int side, int deck, int lod)
{
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 h = hdir(&t), b, head;
    lamp_head(s, side, deck, &b, &head);
    PG_V3 top = pg_v3(b.x, b.y + 9.0f, b.z);
    BR_UV pole = br_uv_scn(BRS_POLE);
    PG_Color c = shade_at(s, side, 0.9f, 1.0f);
    if (lod == 0) br_mb_prism(mb, b, top, 0.13f, 0.08f, 4, pole, c, 0);
    else {                                                     /* two crossed blades: 4 triangles */
        PG_V3 f = fdir(&t);
        for (int k = 0; k < 2; k++) {
            PG_V3 w = k ? pg_v3_scale(h, 0.11f) : pg_v3_scale(f, 0.11f);
            PG_V3 p[4] = { pg_v3_sub(b, w), pg_v3_add(b, w), pg_v3_add(top, pg_v3_scale(w, 0.7f)), pg_v3_sub(top, pg_v3_scale(w, 0.7f)) };
            { PG_Color c4[4] = { c, c, c, c }; br_mb_quad_uv(mb, p, pole, c4, NULL, 1); }
        }
    }
    PG_V3 tip = pg_v3_add(top, pg_v3_scale(h, -side * 2.8f)); tip.y += 0.5f;
    br_mb_prism(mb, top, tip, 0.07f, 0.06f, 3, pole, c, 0);
    PG_V3 f = fdir(&t);
    PG_V3 a = pg_v3_add(tip, pg_v3_scale(f, -0.5f)), cc = pg_v3_add(tip, pg_v3_scale(f, 0.5f));
    PG_V3 sx = pg_v3_scale(h, 0.35f);
    PG_V3 q[4] = { pg_v3_sub(a, sx), pg_v3_add(a, sx), pg_v3_add(cc, sx), pg_v3_sub(cc, sx) };
    PG_V3 dn = pg_v3(0, -1, 0);
    q[0].y = q[1].y = q[2].y = q[3].y = tip.y - 0.12f;
    br_mb_quad_uv(mb, q, br_uv_scn(BRS_LAMP), NULL, &dn, 0);
}

static void emit_post(BR_MB *mb, float s, int side)
{
    PG_V3 b; place(s, side, 0.55f, &b);
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 f = fdir(&t);
    PG_Color c = shade_at(s, side, 0.55f, 1.0f);
    PG_V3 w = pg_v3_scale(f, 0.1f);
    PG_V3 p[4] = { pg_v3_sub(b, w), pg_v3_add(b, w), pg_v3_add(pg_v3(b.x, b.y + 1.05f, b.z), w), pg_v3_sub(pg_v3(b.x, b.y + 1.05f, b.z), w) };
    { PG_Color c4[4] = { c, c, c, c }; br_mb_quad_uv(mb, p, br_uv_scn(BRS_POST), c4, NULL, 1); }
}

static void emit_chevron(BR_MB *mb, float s, int side)
{
    PG_V3 b; place(s, side, 1.4f, &b);
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 tan = fdir(&t), h = hdir(&t);
    PG_Color c = shade_at(s, side, 1.4f, 1.0f);
    br_mb_prism(mb, b, pg_v3(b.x, b.y + 1.5f, b.z), 0.05f, 0.05f, 3, br_uv_scn(BRS_POLE), c, 0);
    PG_V3 cen = pg_v3(b.x, b.y + 1.75f, b.z), w = pg_v3_scale(h, 0.7f);
    PG_V3 lo = pg_v3(cen.x, cen.y - 0.6f, cen.z), hi = pg_v3(cen.x, cen.y + 0.6f, cen.z);
    PG_V3 p[4] = { pg_v3_sub(lo, w), pg_v3_add(lo, w), pg_v3_add(hi, w), pg_v3_sub(hi, w) };
    PG_V3 hint = pg_v3_scale(tan, -1.0f);
    br_mb_quad_uv(mb, p, br_uv_scn(BRS_CHEVRON), NULL, &hint, 0);
}

static void emit_palm(BR_MB *mb, float s, int side, uint32_t seed, int lod)
{
    float o = 1.0f + 3.5f * rnd(seed, 1, 1);
    PG_V3 b; place(s, side, o, &b);
    PG_Color cl = shade_at(s, side, o, 1.0f);
    float h = 6.0f + 2.5f * rnd(seed, 2, 1), lean = (rnd(seed, 3, 1) - 0.5f) * 1.6f, yaw = PG_TAU * rnd(seed, 4, 1);
    PG_V3 top = pg_v3(b.x + cosf(yaw) * lean, b.y + h, b.z + sinf(yaw) * lean);
    br_mb_prism(mb, b, top, 0.26f, 0.13f, lod == 2 ? 3 : 4, br_uv_scn(BRS_PALM_TRUNK), cl, 0);
    BR_UV fr = br_uv_scn(BRS_FROND);
    for (int k = 0; k < (lod == 2 ? 2 : 4); k++) {
        float a = yaw + PG_TAU * ((float)k + 0.4f * rnd(seed, 5, (uint32_t)k)) / (lod == 2 ? 2.0f : 4.0f);
        PG_V3 dir = pg_v3(cosf(a), 0, sinf(a)), perp = pg_v3(-sinf(a), 0, cosf(a));
        PG_V3 tip = pg_v3_add(top, pg_v3_add(pg_v3_scale(dir, 3.1f), pg_v3(0, -1.0f, 0)));
        PG_V3 mid = pg_v3_add(top, pg_v3(0, 0.25f, 0));
        PG_V3 p[4] = { pg_v3_sub(mid, pg_v3_scale(perp, 0.55f)), pg_v3_add(mid, pg_v3_scale(perp, 0.55f)), pg_v3_add(tip, pg_v3_scale(perp, 0.45f)), pg_v3_sub(tip, pg_v3_scale(perp, 0.45f)) };
        float uv[8] = { fr.u0, fr.v1, fr.u0, fr.v0, fr.u1, fr.v0, fr.u1, fr.v1 };
        PG_Color c4[4] = { cl, cl, cl, cl };
        br_mb_quad(mb, p, uv, c4, &dir, 1);
    }
}

static void emit_pine(BR_MB *mb, float s, int side, uint32_t seed, int lod, float o0, float o1)
{
    float o = o0 + (o1 - o0) * rnd(seed, 1, 2);
    PG_V3 b; place(s, side, o, &b);
    float h = 6.5f + 4.5f * rnd(seed, 2, 2);
    PG_Color cl = shade_at(s, side, o, 1.0f);
    float sy = w_track_snow();
    if (sy > 0 && b.y > sy - 12.0f) {                           /* frosted crowns at altitude */
        float k = (b.y - (sy - 12.0f)) / 24.0f; k = k > 1 ? 1 : k;
        cl = mixc(cl, col3(235, 240, 250), k * 0.75f);
    }
    BR_UV uv = wp_uv(rnd(seed, 5, 2) < 0.5f ? WP_PINE0 : WP_PINE1);
    float yaw = PG_TAU * rnd(seed, 4, 2), hw = h * 0.30f;
    for (int k = 0; k < (lod == 2 ? 1 : 2); k++) {                    /* crossed alpha cards with a painted tiered pine */
        float a = yaw + (float)k * PG_PI * 0.5f;
        PG_V3 dir = pg_v3(cosf(a), 0, sinf(a)), hint = pg_v3(-dir.z, 0, dir.x);
        PG_V3 bt = pg_v3(b.x, b.y - 0.15f, b.z), tp = pg_v3(b.x, b.y + h, b.z);
        PG_V3 p[4] = { pg_v3_sub(bt, pg_v3_scale(dir, hw)), pg_v3_add(bt, pg_v3_scale(dir, hw)), pg_v3_add(tp, pg_v3_scale(dir, hw)), pg_v3_sub(tp, pg_v3_scale(dir, hw)) };
        PG_Color c4[4] = { cl, cl, cl, cl };
        br_mb_quad_uv(mb, p, uv, c4, &hint, 1);
    }
}

static void emit_bush(BR_MB *mb, float s, int side, uint32_t seed)
{
    float o = 0.9f + 2.2f * rnd(seed, 1, 3);
    PG_V3 b; place(s, side, o, &b);
    PG_Color cl = shade_at(s, side, o, 1.0f);
    BR_UV uv = wp_uv(WP_BUSH);
    float yaw = PG_PI * rnd(seed, 2, 3), w = 1.1f + 0.8f * rnd(seed, 3, 3), hh = 1.1f + 0.5f * rnd(seed, 4, 3);
    for (int k = 0; k < 2; k++) {
        float a = yaw + (float)k * PG_PI * 0.5f;
        PG_V3 dir = pg_v3(cosf(a), 0, sinf(a));
        PG_V3 p[4] = { pg_v3_sub(b, pg_v3_scale(dir, w)), pg_v3_add(b, pg_v3_scale(dir, w)), pg_v3_add(pg_v3(b.x, b.y + hh, b.z), pg_v3_scale(dir, w)), pg_v3_sub(pg_v3(b.x, b.y + hh, b.z), pg_v3_scale(dir, w)) };
        PG_V3 hint = pg_v3(-dir.z, 0, dir.x);
        PG_Color c4[4] = { cl, cl, cl, cl };
        br_mb_quad_uv(mb, p, uv, c4, &hint, 1);
    }
}

static void emit_boulder(BR_MB *mb, float s, int side, uint32_t seed)
{
    float o = 0.8f + 1.5f * rnd(seed, 1, 6);
    PG_V3 b; place(s, side, o, &b);
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 f = fdir(&t), h = hdir(&t);
    float w = 0.9f + 0.9f * rnd(seed, 2, 6), hh = 0.7f + 0.8f * rnd(seed, 3, 6);
    PG_Color cl = shade_at(s, side, o, 0.95f);
    PG_V3 c = pg_v3(b.x, b.y + hh * 0.4f, b.z);
    br_mb_box(mb, c, h, pg_v3(0, 1, 0), f, w, hh * 0.6f, w * 0.8f, br_uv_scn(BRS_BOULDER), cl, 1);
}

static void emit_villa(BR_MB *mb, float s, int side, uint32_t seed)
{
    float o = 24.0f + 12.0f * rnd(seed, 1, 4);
    PG_V3 b; place(s, side, o, &b);
    float w = 4.2f + 1.5f * rnd(seed, 2, 4), l = 5.0f + 2.0f * rnd(seed, 3, 4), hh = 3.2f + 1.0f * rnd(seed, 4, 4);
    BR_TrackPoint t; br_track_at(s, &t);
    PG_V3 tan = fdir(&t), h = hdir(&t);
    PG_Color cl = shade_at(s, side, o, 1.0f);
    PG_V3 c = pg_v3(b.x, b.y + hh * 0.5f - 0.3f, b.z);
    br_mb_box(mb, c, h, pg_v3(0, 1, 0), tan, w, hh * 0.5f + 0.3f, l, br_uv_scn(BRS_VILLA_WALL), cl, 1);
    PG_V3 apex = pg_v3(b.x, b.y + hh + 1.7f, b.z);
    PG_V3 base = pg_v3(b.x, b.y + hh, b.z);
    PG_V3 corner[4] = { pg_v3_add(pg_v3_add(base, pg_v3_scale(h, -w * 1.1f)), pg_v3_scale(tan, -l * 1.1f)), pg_v3_add(pg_v3_add(base, pg_v3_scale(h, w * 1.1f)), pg_v3_scale(tan, -l * 1.1f)),
                        pg_v3_add(pg_v3_add(base, pg_v3_scale(h, w * 1.1f)), pg_v3_scale(tan, l * 1.1f)), pg_v3_add(pg_v3_add(base, pg_v3_scale(h, -w * 1.1f)), pg_v3_scale(tan, l * 1.1f)) };
    BR_UV ru = br_uv_scn(BRS_VILLA_ROOF);
    for (int i = 0; i < 4; i++) {
        PG_V3 mid = pg_v3_scale(pg_v3_add(corner[i], corner[(i + 1) % 4]), 0.5f);
        PG_V3 hint = pg_v3(mid.x - b.x, 0.8f, mid.z - b.z);
        float t6[6] = { ru.u0, ru.v1, ru.u1, ru.v1, 0.5f * (ru.u0 + ru.u1), ru.v0 };
        br_mb_tri(mb, corner[i], corner[(i + 1) % 4], apex, t6, cl, &hint, 0);
    }
}

/* ---------------------------------------------------------------- signs (pictograms, lit) */
static void gen_signs(void)
{
    static const struct { int flag, pict; } want[] = {
        { BR_TF_TUNNEL, WS_PICT_TUNNEL }, { BR_TF_BRIDGE, WS_PICT_BRIDGE }, { BR_TF_DAM, WS_PICT_BRIDGE }, { BR_TF_JUMP, WS_PICT_DOWN }, { BR_TF_HAIRPIN, -1 } };
    nsigns = 0;
    float L = br_track_length();
    for (size_t w = 0; w < sizeof want / sizeof want[0]; w++) {
        float s0, s1;
        for (int n = 0; br_track_feature(want[w].flag, n, &s0, &s1) && nsigns + 2 < 160; n++) {
            int pict = want[w].pict;
            if (pict < 0) { BR_TrackPoint t; br_track_at(0.5f * (s0 + s1), &t); pict = t.curv > 0 ? WS_PICT_RIGHT : WS_PICT_LEFT; }
            float a = br_track_wrap(s0 - 190.0f), b = br_track_wrap(s0 - 95.0f);
            signs[nsigns++] = (Sign){ a, 1, pict };
            signs[nsigns++] = (Sign){ b, 1, pict };
        }
    }
    int region = w_track_region();
    int gp = region == BR_REGION_COAST ? WS_PICT_WAVES : region == BR_REGION_MOUNTAIN ? WS_PICT_PEAKS : WS_PICT_ESS;
    for (float s = 260.0f; s < L - 120.0f && nsigns < 160; s += 520.0f) signs[nsigns++] = (Sign){ s, 1, gp };
    /* drop signs that would stand on a structure, in a tunnel or beside nothing */
    int k = 0;
    for (int i = 0; i < nsigns; i++) {
        BR_TrackPoint t; br_track_at(signs[i].s, &t);
        int ok = !(t.flags & (BR_TF_TUNNEL | BR_TF_BRIDGE | BR_TF_DAM | BR_TF_UNDERPASS)) && (signs[i].side < 0 ? t.side_l : t.side_r) != BR_SIDE_NONE;
        if (ok) signs[k++] = signs[i];
    }
    nsigns = k;
}

static void sign_geom(const Sign *sg, PG_V3 *post_base, PG_V3 *centre, PG_V3 *hn)
{
    BR_TrackPoint t; br_track_at(sg->s, &t);
    PG_V3 b; place(sg->s, sg->side, 2.2f, &b);
    *post_base = b;
    *centre = pg_v3(b.x, b.y + 3.6f, b.z);
    *hn = pg_v3_scale(fdir(&t), -1.0f);
}

static void emit_sign(BR_MB *mb_scn, BR_MB *mb_g, const Sign *sg)
{
    PG_V3 b, c, hn;
    sign_geom(sg, &b, &c, &hn);
    BR_TrackPoint t; br_track_at(sg->s, &t);
    PG_V3 h = hdir(&t);
    br_mb_prism(mb_scn, pg_v3(b.x, b.y - 0.3f, b.z), pg_v3(b.x, b.y + 2.6f, b.z), 0.07f, 0.07f, 3, br_uv_scn(BRS_POLE), pg_rgb(255, 255, 255), 0);
    PG_V3 w = pg_v3_scale(h, 1.25f);
    PG_V3 p[4] = { pg_v3_sub(pg_v3(c.x, c.y - 1.25f, c.z), w), pg_v3_add(pg_v3(c.x, c.y - 1.25f, c.z), w), pg_v3_add(pg_v3(c.x, c.y + 1.25f, c.z), w), pg_v3_sub(pg_v3(c.x, c.y + 1.25f, c.z), w) };
    br_mb_quad_uv(mb_g, p, ws_uv(sg->pict), NULL, &hn, 0);
}

/* ---------------------------------------------------------------- one 6 m window of roadside objects */
static void emit_window(BR_MB *mb, BR_MB *mbg, BR_MB *mbp, float s_lo, float s_hi, int lod)
{
    BR_TrackPoint t; br_track_at(0.5f * (s_lo + s_hi), &t);
    if (t.flags & BR_TF_TUNNEL) return;
    int deck = (t.flags & BR_TF_BRIDGE) != 0, structure = structure_at(t.flags);
    int region = w_track_region();
    float sp = br_track_length() / (float)w_lamp_count();
    for (int k = (int)ceilf(s_lo / sp - 0.5f); k < w_lamp_count() && w_lamp_s(k) < s_hi; k++) {
        if (k < 0 || w_lamp_s(k) < s_lo || !w_lamp_on(k)) continue;
        for (int side = -1; side <= 1; side += 2)
            if (!w_kit_lamp(sc_mbs, w_lamp_s(k), side, deck, lod)) emit_lamp(mb, w_lamp_s(k), side, deck, lod);
    }
    for (int i = 0; i < nsigns; i++)
        if (signs[i].s >= s_lo && signs[i].s < s_hi) emit_sign(mb, mbg, &signs[i]);
    if (structure) return;
    if (lod == 0)
        for (float s = ceilf(s_lo / 12.0f) * 12.0f; s < s_hi; s += 12.0f) {
            BR_TrackPoint p; br_track_at(s, &p);
            if (p.flags & BR_TF_UNDERPASS) continue;
            if (p.side_l != BR_SIDE_NONE) emit_post(mb, s, -1);
            if (p.side_r != BR_SIDE_NONE) emit_post(mb, s, 1);
        }
    if (lod <= 1)
        for (float s = ceilf(s_lo / 12.0f) * 12.0f; s < s_hi; s += 12.0f) {
            BR_TrackPoint p; br_track_at(s, &p);
            if (p.flags & BR_TF_UNDERPASS) continue;
            if (fabsf(p.curv) > 1.0f / 300.0f && ((int)(s / 12.0f) & 1) == 0) emit_chevron(mb, s, p.curv > 0 ? -1 : 1);
        }
    if (w_kit_active_at(0.5f * (s_lo + s_hi))) return;         /* a location's kit places every roadside prop itself (world_kit.c) */
    if (region == BR_REGION_CITY) return;                      /* the city is made of walls and facades, see world_walls.c */
    for (int side = -1; side <= 1; side += 2) {
        int type = side < 0 ? t.side_l : t.side_r;
        if (type == BR_SIDE_NONE) continue;
        uint32_t sd = (uint32_t)(side + 2);
        if (type == BR_SIDE_CLIFF || type == BR_SIDE_FLAT) {                   /* coast: palms */
            for (float s = ceilf(s_lo / 30.0f) * 30.0f; s < s_hi; s += 30.0f) {
                uint32_t seed = (uint32_t)(s) * 31u + sd * 977u;
                float j = rnd(seed, 9, 9);
                if (j < 0.25f) continue;
                emit_palm(mb, s + 4.0f * j, side, seed, lod);
            }
        } else if (type == BR_SIDE_HILL || type == BR_SIDE_FOREST || type == BR_SIDE_ROCKCUT || type == BR_SIDE_DROP) {
            float spc = lod == 2 ? 40.0f : type == BR_SIDE_FOREST ? 12.0f : 16.0f;
            if (type == BR_SIDE_ROCKCUT) spc = 30.0f;
            for (float s = ceilf(s_lo / spc) * spc; s < s_hi; s += spc) {
                uint32_t seed = (uint32_t)(s) * 31u + sd * 977u;
                float j = rnd(seed, 9, 9);
                if (j < 0.22f) continue;
                if (type == BR_SIDE_ROCKCUT) { if (lod < 2) emit_boulder(mb, s + 3.0f * j, side, seed); continue; }
                float o0 = type == BR_SIDE_DROP ? 1.0f : 3.5f, o1 = type == BR_SIDE_DROP ? 4.0f : type == BR_SIDE_FOREST ? 9.0f : 14.0f;
                emit_pine(mbp, s + 3.0f * j, side, seed, lod, o0, o1);
            }
        }
        if (lod == 0 && (type == BR_SIDE_HILL || type == BR_SIDE_FLAT || type == BR_SIDE_FOREST))
            for (float s = ceilf(s_lo / 10.0f) * 10.0f; s < s_hi; s += 10.0f) {
                uint32_t seed = (uint32_t)(s) * 17u + sd * 313u;
                if (rnd(seed, 7, 7) < 0.45f) emit_bush(mbp, s + 2.0f * rnd(seed, 8, 8), side, seed);
            }
        if (lod <= 1 && type == BR_SIDE_HILL && region == BR_REGION_COAST)
            for (float s = ceilf(s_lo / 96.0f) * 96.0f; s < s_hi; s += 96.0f) {
                uint32_t seed = (uint32_t)(s) * 5u + sd;
                if (rnd(seed, 6, 6) < 0.8f) emit_villa(mb, s, side, seed);
            }
    }
}

/* ---------------------------------------------------------------- the lights of one segment */
static void gen_lights(int seg, SegScn *sc)
{
    float s0 = br_track_seg_s0(seg), s1 = s0 + BR_SEG_LEN;
    const WTheme *th = w_theme();
    BR_TrackPoint mid; br_track_at(0.5f * (s0 + s1), &mid);
    float sp = br_track_length() / (float)w_lamp_count();
    for (int k = (int)ceilf(s0 / sp - 0.5f); k < w_lamp_count() && w_lamp_s(k) < s1; k++) {
        if (k < 0 || w_lamp_s(k) < s0 || !w_lamp_on(k)) continue;
        BR_TrackPoint t; br_track_at(w_lamp_s(k), &t);
        for (int side = -1; side <= 1; side += 2) {
            PG_V3 b, hd; lamp_head(w_lamp_s(k), side, (t.flags & BR_TF_BRIDGE) != 0, &b, &hd);
            add_light(sc, hd, th->lamp_col, 2.0f, BR_LIGHT_LAMP, w_lamp_s(k));
        }
    }
    { PG_V3 kl[4]; int nk = w_kit_lights(seg, kl, 4); for (int i = 0; i < nk; i++) add_light(sc, kl[i], th->lamp_col, 2.0f, BR_LIGHT_LAMP, s0); }
    for (float s = ceilf(s0 / 12.0f) * 12.0f; s < s1; s += 12.0f) {
        BR_TrackPoint p; br_track_at(s, &p);
        if (p.flags & BR_TF_TUNNEL) {
            for (int side = -1; side <= 1; side += 2) { PG_V3 pos = rowpos(&p, side * 2.6f, 7.0f); add_light(sc, pos, pg_rgb(255, 232, 180), 2.4f, BR_LIGHT_TUNNEL, s); }
            continue;
        }
        if (p.flags & BR_TF_UNDERPASS) continue;
        if (structure_at(p.flags)) continue;
        if (p.side_l != BR_SIDE_NONE) { PG_V3 b; place(s, -1, 0.55f, &b); add_light(sc, pg_v3(b.x, b.y + 0.95f, b.z), pg_rgb(255, 150, 40), 0.55f, BR_LIGHT_REFLECTOR, s); }
        if (p.side_r != BR_SIDE_NONE) { PG_V3 b; place(s, 1, 0.55f, &b); add_light(sc, pg_v3(b.x, b.y + 0.95f, b.z), pg_rgb(225, 235, 255), 0.55f, BR_LIGHT_REFLECTOR, s); }
        if (fabsf(p.curv) > 1.0f / 300.0f && ((int)(s / 12.0f) & 1) == 0) {
            int side = p.curv > 0 ? -1 : 1;
            PG_V3 b; place(s, side, 1.4f, &b);
            add_light(sc, pg_v3(b.x, b.y + 1.75f, b.z), pg_rgb(255, 200, 40), 0.9f, BR_LIGHT_CHEVRON, s);
        }
    }
    for (int i = 0; i < nsigns; i++)
        if (signs[i].s >= s0 && signs[i].s < s1) {
            PG_V3 b, c, hn; sign_geom(&signs[i], &b, &c, &hn);
            add_light(sc, pg_v3_add(c, pg_v3_scale(hn, 0.5f)), pg_rgb(150, 190, 255), 3.6f, BR_LIGHT_SIGN, signs[i].s);
        }
    for (int i = 0; i < w_gantry_count(); i++)                  /* gantry boards */
        if (w_gantry_s(i) >= s0 && w_gantry_s(i) < s1) {
            BR_TrackPoint g; br_track_at(w_gantry_s(i), &g);
            for (int k = 0; k < 2; k++) add_light(sc, rowpos(&g, k ? 3.6f : -3.6f, 5.8f), pg_rgb(190, 235, 200), 3.0f, BR_LIGHT_SIGN, w_gantry_s(i));
        }
    if (w_track_region() == BR_REGION_CITY)                    /* rooftop neon of the buildings */
        for (int side = -1; side <= 1; side += 2) {
            WBld b; w_bld_get(seg, side, &b);
            BR_TrackPoint t; br_track_at(b.s, &t);
            if (!b.neon || b.lot || (t.flags & (BR_TF_TUNNEL | BR_TF_BRIDGE | BR_TF_UNDERPASS | BR_TF_DAM)) || (side < 0 ? t.side_l : t.side_r) != BR_SIDE_CITY) continue;
            static const uint32_t nc[8] = { 0xFF3FA8, 0x2FD8FF, 0xFFB020, 0x6CFF7A, 0xB46CFF, 0xFF5A3C, 0x3FFFD0, 0xFFE63C };
            PG_V3 c, tr, ac; float w, pw;
            w_bld_neon(seg, side, &c, &w, &pw, &tr, &ac);
            uint32_t k = nc[(b.neon - 1) & 7];
            add_light(sc, pg_v3_add(c, pg_v3_scale(tr, 1.2f)), pg_rgb((uint8_t)(k >> 16), (uint8_t)(k >> 8), (uint8_t)k), pw * 1.9f, BR_LIGHT_NEON, b.s);
        }
    float u0, u1;                                              /* underpass: two lamps under the cross-road */
    for (int n = 0; br_track_feature(BR_TF_UNDERPASS, n, &u0, &u1); n++) {
        float sc_ = 0.5f * (u0 + u1);
        if (sc_ >= s0 && sc_ < s1) {
            BR_TrackPoint c; br_track_at(sc_, &c);
            for (int side = -1; side <= 1; side += 2) add_light(sc, rowpos(&c, side * 3.6f, 5.0f), pg_rgb(255, 225, 170), 2.6f, BR_LIGHT_TUNNEL, sc_);
        }
    }
}

/* warm lamp pools on the asphalt: additive glow quads, one per lamp and side, cut at the segment borders so no seam can show */
static void emit_pools(BR_MB *mb, float s0, float s1)
{
    const WTheme *th = w_theme();
    if (th->lamp_mode == 0 || w_lamp_count() < 1) return;
    float k = th->base < 0.5f ? 1.0f : 0.35f;
    float Lsp = br_track_length() / (float)w_lamp_count(), R = 9.0f;
    PG_Color c = pg_rgba(th->lamp_col.r, (uint8_t)(th->lamp_col.g * 0.9f), (uint8_t)(th->lamp_col.b * 0.6f), (uint8_t)(235.0f * k));
    PG_V3 up = pg_v3(0, 1, 0);
    for (int i = (int)floorf((s0 - R) / Lsp - 0.5f); i <= (int)ceilf((s1 + R) / Lsp); i++) {
        if (i < 0 || i >= w_lamp_count() || !w_lamp_on(i)) continue;
        float ls = w_lamp_s(i), a0 = fmaxf(s0, ls - R), a1 = fminf(s1, ls + R);
        if (a1 <= a0 + 0.05f) continue;
        for (int side = -1; side <= 1; side += 2) {
            float d0 = side * -1.0f, d1 = side * 10.0f;
            float va = (a0 - (ls - R)) / (2 * R), vb = (a1 - (ls - R)) / (2 * R);
            float ss[4] = { a0, a0, a1, a1 }, dd[4] = { d0, d1, d1, d0 };
            PG_V3 p[4];
            for (int q = 0; q < 4; q++) {
                BR_TrackPoint t; br_track_at(ss[q], &t);
                p[q] = rowpos(&t, dd[q], 0); p[q].y = br_track_height(ss[q], dd[q]) + 0.05f;
            }
            PG_Color cc[4] = { c, c, c, c };
            float tx[8] = { 0, va, 1, va, 1, vb, 0, vb };
            br_mb_quad(mb, p, tx, cc, &up, 1);
            br_mb_block(mb);
        }
    }
}

/* ---------------------------------------------------------------- build / free (segments are built lazily by track.c) */

void br_scenery_free_seg(int i)
{
    if (!SC || i < 0 || i >= nseg_built || !SC[i].built) return;
    for (int c = 0; c < SC_N; c++)
        for (int l = 0; l < 3; l++) br_mesh_free_pair(SC[i].m[c][l][0], SC[i].m[c][l][1]);
    free(SC[i].lt);
    memset(&SC[i], 0, sizeof SC[i]);
}

static void free_segments(void)
{
    if (!SC) return;
    for (int i = 0; i < nseg_built; i++) br_scenery_free_seg(i);
    free(SC); SC = NULL; nseg_built = 0;
    for (int c = 0; c < SC_N; c++) if (sc_mbs[c]) { br_mb_free(sc_mbs[c]); sc_mbs[c] = NULL; }
}

void br_scenery_build_seg(int i)
{
    if (!SC || i < 0 || i >= nseg_built || SC[i].built) return;
    BR_MB **mbs = sc_mbs;
    float s0 = br_track_seg_s0(i);
    BR_TrackPoint m; br_track_at(s0 + BR_SEG_LEN * 0.5f, &m);
    SC[i].origin = m.pos;
    SC[i].lt = malloc(40 * sizeof(BR_Light));
    if (!SC[i].lt) pg_fatal("out of memory (lights)");
    gen_lights(i, &SC[i]);
    for (int lod = 0; lod < 3; lod++) {
        for (int c = 0; c < SC_N; c++) br_mb_reset(mbs[c]);
        for (int w = 0; w < 4; w++) {
            emit_window(mbs[SC_OBJ], mbs[SC_SGN], mbs[SC_PROP], s0 + (float)w * 6.0f, s0 + (float)(w + 1) * 6.0f, lod);
            br_mb_block(mbs[SC_OBJ]); br_mb_block(mbs[SC_SGN]); br_mb_block(mbs[SC_PROP]);
        }
        w_walls_segment(mbs, i, lod);
        w_kit_segment(mbs, i, lod);
        emit_pools(mbs[SC_POOL], s0, s0 + BR_SEG_LEN);
        for (int c = 0; c < SC_N; c++)
            if (br_mb_tris(mbs[c]) > 0) SC[i].m[c][lod][0] = br_mb_finish_pair(mbs[c], SC[i].origin, &SC[i].m[c][lod][1]);
    }
    SC[i].built = 1;
}

static void build_segments(void)
{
    int n = br_track_segments();
    SC = calloc((size_t)n, sizeof *SC);
    if (!SC) pg_fatal("out of memory (scenery)");
    nseg_built = n;
    for (int c = 0; c < SC_N; c++) if (!sc_mbs[c]) sc_mbs[c] = br_mb_new();
    w_gantry_gen();
}

static void build_backdrop(void)
{
    m_sky = build_sky();
    m_stars = build_stars();
    m_floor = build_floor();
    for (int r = 0; r < 3; r++) m_ridge[r] = build_ridge(r);
    m_cloud = build_cloud();
}

static void free_backdrop(void)
{
    pg_mesh_free(m_sky); pg_mesh_free(m_stars); pg_mesh_free(m_floor); pg_mesh_free(m_cloud);
    for (int r = 0; r < 3; r++) { pg_mesh_free(m_ridge[r]); m_ridge[r] = NULL; }
    m_sky = m_stars = m_floor = m_cloud = NULL;
}

void br_scenery_rebuild(void)
{
    free_segments();
    free_backdrop();
    gen_signs();
    build_backdrop();
    build_segments();
}

/* ---------------------------------------------------------------- module */
int br_scenery_init(void)
{
    w_tex_init();
    gen_signs();
    build_backdrop();
    build_segments();
    return 0;
}
void br_scenery_update(void) {}

static int env_skip(const char *name)
{
    const char *e = getenv("BR_SKIP");
    return e && strstr(e, name) != NULL;
}

static PG_Tex cat_tex(int c)
{
    switch (c) {
    case SC_FA0: return wf_tex(0);
    case SC_FA1: return wf_tex(2);
    case SC_FA2: return wf_tex(4);
    case SC_SHOP: return wsf_tex();
    case SC_TREE: return wt_tex(WT_PINE);
    case SC_LOW: return wt_tex(WT_HEDGE);
    case SC_OBJ: return br_tex()->scenery;
    case SC_PROP: return wp_tex();
    case SC_POOL: return pg3d_builtin(PG3D_TEX_GLOW);
    case SC_KA0: case SC_KA1: case SC_KB0: case SC_KB1: case SC_KC0: case SC_KC1: case SC_KD0: case SC_KD1: return lt_tex(c);
    default: return w_tex()->sgn;
    }
}

/* BG triangles the roadside objects of a segment cost at a detail level (the culling budget of track.c counts with these) */
int br_scenery_segment_tris(int seg, int lod, int against)
{
    if (!SC || seg < 0 || seg >= nseg_built || !SC[seg].built || lod < 0 || lod > 2) return 0;
    int n = 0;
    for (int c = 0; c < SC_N; c++) { const PG_Mesh *mesh = SC[seg].m[c][lod][against ? 0 : 1]; if (mesh) n += mesh->ni / 3; }
    return n;
}
int br_scenery_bg_front(void) { return g_bg_front; }
void br_scenery_segment(int seg, int lod, int against) { br_scenery_segment_ex(seg, lod, against); }
/* olod < 0: draw only the glows (the culling dropped this segment's objects); otherwise the objects at detail level olod */
void br_scenery_segment_ex(int seg, int olod, int against)
{
    static int skip_obj = -1, skip_lt = -1;
    int lod = olod < 0 ? 0 : olod;
    if (skip_obj < 0) { skip_obj = env_skip("roadside"); skip_lt = env_skip("glows"); }
    if (!SC || seg < 0 || seg >= nseg_built || !SC[seg].built) return;
    const SegScn *sc = &SC[seg];
    const BR_View *v = br_view();
    if (!skip_obj && olod >= 0) {
        PG_M4 m = pg_m4_translate(sc->origin.x, sc->origin.y, sc->origin.z);
        PG_Color white = pg_rgb(255, 255, 255);
        for (int c = 0; c < SC_N; c++) {
            const PG_Mesh *mesh = sc->m[c][lod][against ? 0 : 1];
            if (!mesh) continue;
            unsigned fl = c == SC_POOL ? PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG : c <= SC_KD1 ? PG3D_BG | PG3D_UNLIT | (c >= SC_KB0 ? PG3D_TWOSIDED : 0u) : PG3D_BG | (c == SC_OBJ ? PG3D_TWOSIDED : c == SC_TREE || c == SC_LOW || c == SC_PROP ? PG3D_UNLIT | PG3D_TWOSIDED : PG3D_UNLIT);
            pg3d_mesh(mesh, cat_tex(c), &m, white, fl);
        }
    }
    if (skip_lt) return;
    PG_Tex glow = pg3d_builtin(PG3D_TEX_GLOW);
    int in_tun = br_track_tunnel(br_player()->s) > 0.25f;
    for (int i = 0; i < sc->nlt; i++) {
        const BR_Light *l = &sc->lt[i];
        float dx = l->pos.x - v->eye.x, dy = l->pos.y - v->eye.y, dz = l->pos.z - v->eye.z;
        float d = sqrtf(dx * dx + dy * dy + dz * dz);
        float maxd = 330.0f; float k = 1.0f;
        switch (l->kind) {
        case BR_LIGHT_LAMP:      maxd = 340.0f; k = 1.0f; break;
        case BR_LIGHT_TUNNEL:    maxd = in_tun ? 260.0f : 100.0f; k = 0.8f; break;
        case BR_LIGHT_NEON:      maxd = 260.0f; k = 0.75f; break;
        case BR_LIGHT_SIGN:      maxd = 200.0f; k = 0.7f; break;
        case BR_LIGHT_REFLECTOR: maxd = 80.0f; k = 0.9f; break;
        default:                 maxd = 100.0f; k = 0.8f; break;
        }
        if (d > maxd || d < 1.5f) continue;
        float fwdd = dx * v->fwd.x + dy * v->fwd.y + dz * v->fwd.z;
        if (fwdd < 1.0f) continue;
        float fade = 1.0f - smooth_fade(d, maxd);
        float size = l->size * (1.0f + d * (l->kind == BR_LIGHT_REFLECTOR || l->kind == BR_LIGHT_CHEVRON ? 0.012f : 0.012f * 3.5f));
        if (size > 6.0f) size = 6.0f;                           /* halos never grow into a wash over the frame */
        float a = 190.0f * k * fade;
        pg3d_sprite(glow, l->pos, size, size, 0, pg_rgba(l->col.r, l->col.g, l->col.b, (uint8_t)(a > 255 ? 255 : a)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        w_atmo_wet_glow(l, d, fade);
    }
}

int br_world_lights(PG_V3 eye, PG_V3 fwd, float max_dist, BR_Light *out, int max)
{
    int n = 0;
    for (int i = 0; i < nseg_built && n < max; i++) {
        if (!SC[i].built) continue;
        float dx = SC[i].origin.x - eye.x, dz = SC[i].origin.z - eye.z;
        if (dx * dx + dz * dz > (max_dist + 30.0f) * (max_dist + 30.0f)) continue;
        for (int j = 0; j < SC[i].nlt && n < max; j++) {
            const BR_Light *l = &SC[i].lt[j];
            PG_V3 d = pg_v3_sub(l->pos, eye);
            float dd = pg_v3_len(d);
            if (dd > max_dist || pg_v3_dot(d, fwd) < 0) continue;
            out[n++] = *l;
        }
    }
    return n;
}

void br_scenery_render(SDL_Renderer *r, int phase)
{
    (void)r;
    if (phase != BR_PH_BACKDROP) return;
    w_dev_frame();
    lt_service();                                             /* paint a pending location texture set (first frame / after a load) */
    if (w_theme_follow(br_player()->s)) recolor_sky(w_theme_now());
    const WTheme *th = w_theme_now();
    const BR_View *v = br_view();
    float tun = br_track_tunnel(br_player()->s);
    pg3d_light(th->key_dir, mixc(th->key, th->tun_key, tun), mixc(th->amb_up, th->tun_up, tun), mixc(th->amb_dn, th->tun_dn, tun));
    float fk = w_atmo_fog_k(br_player()->s);                  /* dust / fog banks pull the fog in */
    pg3d_fog(mixc(mixc(th->fog, (th->weather == WW_DUST ? pg_rgb(204, 172, 124) : pg_rgb(214, 214, 222)), 0.7f * fk), th->tun_fog, tun), (th->fog0 - 70.0f * tun) * (1.0f - 0.85f * fk), (th->fog1 - 280.0f * tun) * (1.0f - 0.78f * fk));

    PG_M4 mc = pg_m4_translate(v->eye.x, v->eye.y, v->eye.z);
    unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED;
    pg3d_mesh(m_sky, pg3d_white(), &mc, pg_rgb(255, 255, 255), fl);
    if (th->stars) pg3d_mesh(m_stars, wk_tex(WK_STARS), &mc, pg_rgb(255, 255, 255), fl);
    if (th->orb_size > 0) {
        PG_V3 sp = pg_v3_add(v->eye, pg_v3_scale(th->orb_dir, 1500.0f));
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), sp, th->orb_size * 3.0f, th->orb_size * 3.0f, 0, pg_rgba(th->orb_glow.r, th->orb_glow.g, th->orb_glow.b, 120), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), sp, th->orb_size, th->orb_size, 0, pg_rgba(th->orb_col.r, th->orb_col.g, th->orb_col.b, 255), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
    }
    if (m_cloud) pg3d_mesh(m_cloud, wk_tex(WK_CLOUD), &mc, pg_rgb(255, 255, 255), fl);
    PG_M4 ms = pg_m4_translate(v->eye.x, BR_SEA_Y, v->eye.z);
    unsigned ffl = PG3D_BG | (th->backdrop == 0 && !w_track_inland() ? PG3D_UNLIT : 0);
    pg3d_mesh(m_floor, w2_tex(floor_mat), &ms, th->backdrop == 0 && !w_track_inland() ? mixc(th->base_tint, pg_rgb(255, 255, 255), 0.3f) : pg_rgb(255, 255, 255), ffl);
    for (int r = 0; r < 3; r++)
        if (m_ridge[r]) pg3d_mesh(m_ridge[r], wk_tex(ring_tex_id(r)), &ms, pg_rgb(255, 255, 255), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
    g_bg_front = m_sky->ni / 3 + (th->stars && m_stars ? m_stars->ni / 3 : 0) + (m_cloud ? m_cloud->ni / 3 : 0) + m_floor->ni / 3 + (th->orb_size > 0 ? 4 : 0);
    for (int r = 0; r < 3; r++) if (m_ridge[r]) g_bg_front += m_ridge[r]->ni / 3;
    g_bg_front += w_kit_backdrop();                             /* the location's landmarks */
}

void br_scenery_shutdown(void)
{
    free_segments();
    free_backdrop();
}
