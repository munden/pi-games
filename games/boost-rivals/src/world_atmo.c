/* world_atmo.c - the atmosphere layer of a location: rain streaks and the wet road, snow fall, dust haze, fog banks, sun glitter on the sea,
 * and the few things of the kit that move (turbine blades, waterfalls).  Everything is a bounded number of camera-facing sprites or
 * dynamic triangles drawn in the FX phase; no allocation, no per-frame mesh building, nothing without the theme asking for it
 * (theme.weather / weather_amt / wet / shimmer).  Flicker stays far below 3 Hz and no sprite is larger than a few centimetres of
 * screen, so there is no strobing and no full-screen flash.  Called from track.c (br_track_render, BR_PH_FX). */
#include "br.h"
#include "loc.h"

#include <stdlib.h>

#define N_RAIN 150
#define N_SNOW 110
#define N_GLINT 56
#define N_ANIM 24

static float frac(float x) { return x - floorf(x); }
static float hf(uint32_t i) { return w_hf(i * 2654435761u + 77u); }

/* fog density along the lap: dust and fog banks drift in and out so the fog is not a constant wall */
float w_atmo_fog_k(float s)
{
    const WTheme *t = w_theme_now();
    if (t->weather != WW_FOG && t->weather != WW_DUST) return 0.0f;
    float a = 0.5f + 0.5f * sinf(s * 0.0042f) * sinf(s * 0.0011f + 1.3f);
    return t->weather_amt * (t->weather == WW_FOG ? (0.35f + 0.65f * a) : 0.5f);
}

/* reflections of lamps and neon in a wet road: a tall soft streak under every light (called from the light loop of scenery.c) */
void w_atmo_wet_glow(const BR_Light *l, float d, float fade)
{
    const WTheme *t = w_theme_now();
    if (t->wet < 0.05f || (l->kind != BR_LIGHT_LAMP && l->kind != BR_LIGHT_NEON && l->kind != BR_LIGHT_TUNNEL)) return;
    if (d > 160.0f) return;
    BR_TrackPoint tp;
    br_track_at(l->s, &tp);
    PG_V3 p = pg_v3(l->pos.x, tp.pos.y + 0.05f, l->pos.z);
    float w = (0.9f + d * 0.012f) * 1.0f, h = w * 5.0f;
    p.y += h * 0.3f;
    float a = 120.0f * t->wet * fade;
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, w, h, 0, pg_rgba(l->col.r, l->col.g, l->col.b, (uint8_t)(a > 200 ? 200 : a)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
}

static void rain(const BR_View *v, float amt)
{
    int n = (int)((float)N_RAIN * amt);
    float t = pg_time();
    PG_Tex glow = pg3d_builtin(PG3D_TEX_GLOW);
    for (int i = 0; i < n; i++) {
        float u = hf((uint32_t)i * 3u), w = hf((uint32_t)i * 3u + 1u), ph = hf((uint32_t)i * 3u + 2u);
        float fall = frac(t * (2.6f + 0.8f * u) + ph);                            /* 0..1 down the column */
        PG_V3 right = pg_v3(v->fwd.z, 0, -v->fwd.x);
        float dist = 3.0f + 26.0f * u * u, lat = (w - 0.5f) * (6.0f + dist * 1.1f);
        PG_V3 p = pg_v3_add(v->eye, pg_v3_add(pg_v3_scale(v->fwd, dist), pg_v3_scale(right, lat)));
        p.y = v->eye.y + 9.0f - fall * 11.0f;
        pg3d_sprite(glow, p, 0.05f + 0.01f * dist * 0.1f, 0.9f + 0.05f * dist, 0, pg_rgba(190, 205, 230, 70), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
    }
}
static void snow(const BR_View *v, float amt)
{
    int n = (int)((float)N_SNOW * amt);
    float t = pg_time();
    PG_Tex disc = pg3d_builtin(PG3D_TEX_DISC);
    for (int i = 0; i < n; i++) {
        float u = hf((uint32_t)i * 5u + 11u), w = hf((uint32_t)i * 5u + 12u), ph = hf((uint32_t)i * 5u + 13u), dr = hf((uint32_t)i * 5u + 14u);
        float fall = frac(t * (0.32f + 0.15f * u) + ph);
        PG_V3 right = pg_v3(v->fwd.z, 0, -v->fwd.x);
        float dist = 3.0f + 30.0f * u, lat = (w - 0.5f) * (6.0f + dist * 1.1f) + sinf(t * 0.8f + dr * 6.0f) * 0.7f;
        PG_V3 p = pg_v3_add(v->eye, pg_v3_add(pg_v3_scale(v->fwd, dist), pg_v3_scale(right, lat)));
        p.y = v->eye.y + 8.0f - fall * 10.0f;
        float sz = 0.07f + 0.02f * dist * 0.1f;
        pg3d_sprite(disc, p, sz, sz, 0, pg_rgba(246, 248, 255, 200), PG3D_UNLIT | PG3D_NOFOG);
    }
}

/* sun glitter on the water beside the road: slow twinkles on the water side(s), toward the sun */
static void glitter(const BR_View *v, float amt)
{
    BR_TrackPoint tp;
    float ps = br_player()->s;
    PG_Tex sp = lt_tex(lt_cat(KR_SPARK));
    BR_UV u = lt_uv(KR_SPARK);
    (void)sp; (void)u;
    float t = pg_time();
    int n = (int)((float)N_GLINT * amt);
    for (int i = 0; i < n; i++) {
        float f = hf((uint32_t)i * 7u + 3u), g = hf((uint32_t)i * 7u + 4u), h = hf((uint32_t)i * 7u + 5u);
        float s = ps + 25.0f + f * 330.0f;
        br_track_at(s, &tp);
        int side = (i & 1) ? 1 : -1;
        int type = side < 0 ? tp.side_l : tp.side_r;
        if (type != BR_SIDE_WATER) continue;
        float lat = (side < 0 ? tp.wall_l : tp.wall_r) + 6.0f + g * 90.0f;
        PG_V3 p = pg_v3_add(tp.pos, pg_v3_scale(tp.right, (float)side * lat));
        p.y = BR_SEA_Y + 0.25f;
        float tw = 0.5f + 0.5f * sinf(t * (1.4f + 0.8f * h) + h * 40.0f);          /* well under 3 Hz */
        float sz = 0.6f + 0.016f * (s - ps);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, sz * 1.6f, sz * 0.5f, 0, pg_rgba(255, 220, 170, (uint8_t)(150.0f * tw)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
    }
    (void)v;
}

/* turbine blades and waterfall overlays: the near placements of the kit, redrawn each frame with a moving transform */
static void anim_props(const BR_View *v)
{
    float ps = br_player()->s, t = pg_time();
    PG_V3 pos[N_ANIM], U[N_ANIM], W[N_ANIM];
    float p0[N_ANIM];
    PG_Tex tex7 = lt_tex(SC_KD1), tex6 = lt_tex(SC_KD1);
    (void)tex6; (void)v;
    int n = w_kit_near(KP_TURBINE, ps, 520.0f, pos, U, W, p0, N_ANIM);
    BR_UV cu = lt_uv(KR_CONC);
    PG_Tex tc = lt_tex(lt_cat(KR_CONC));
    for (int i = 0; i < n; i++) {
        float h = p0[i] > 0.05f ? p0[i] : 46.0f;
        PG_V3 hub = pg_v3_add(pos[i], pg_v3_add(pg_v3_scale(U[i], -2.6f), pg_v3(0, h + 1.1f, 0)));
        for (int b = 0; b < 3; b++) {
            float a = t * 0.55f + (float)b * (PG_TAU / 3.0f) + (float)i * 1.7f;
            PG_V3 d = pg_v3_add(pg_v3_scale(W[i], cosf(a)), pg_v3(0, sinf(a), 0));
            PG_V3 side = pg_v3_scale(U[i], 0.0f);
            PG_V3 nrm = pg_v3_scale(U[i], -1.0f);
            PG_V3 tipd = pg_v3_scale(d, 24.0f), root = pg_v3_scale(d, 1.6f);
            PG_V3 wv = pg_v3(-d.y * W[i].x, d.x * 1.0f, -d.y * W[i].z);                 /* sideways in the rotor plane */
            (void)side;
            PG_V3 a0 = pg_v3_add(hub, pg_v3_add(root, pg_v3_scale(wv, 0.7f))), a1 = pg_v3_add(hub, pg_v3_sub(root, pg_v3_scale(wv, 0.7f)));
            PG_V3 a2 = pg_v3_add(hub, pg_v3_add(tipd, pg_v3_scale(wv, 0.1f))), a3 = pg_v3_add(hub, pg_v3_sub(tipd, pg_v3_scale(wv, 0.1f)));
            PG_Color c = pg_rgb(235, 235, 240);
            PG_Vertex V[4];
            PG_V3 P[4] = { a0, a1, a3, a2 };
            float uu[4] = { cu.u0, cu.u1, cu.u1, cu.u0 }, vv[4] = { cu.v1, cu.v1, cu.v0, cu.v0 };
            for (int k = 0; k < 4; k++) V[k] = (PG_Vertex){ P[k].x, P[k].y, P[k].z, nrm.x, nrm.y, nrm.z, uu[k], vv[k], c };
            pg3d_tri(tc, &V[0], &V[1], &V[2], PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
            pg3d_tri(tc, &V[0], &V[2], &V[3], PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
        }
    }
    n = w_kit_near(KP_WATERFALL, ps, 420.0f, pos, U, W, p0, N_ANIM);
    BR_UV fu = lt_uv(KR_FALLS);
    PG_Tex tf = lt_tex(lt_cat(KR_FALLS));
    (void)tex7;
    for (int i = 0; i < n; i++) {
        float h = p0[i] > 0.05f ? p0[i] : 26.0f;
        PG_V3 base = pg_v3_add(pos[i], pg_v3_scale(U[i], 5.75f));
        PG_V3 lo0 = pg_v3_add(base, pg_v3_add(pg_v3_scale(W[i], -3.0f), pg_v3(0, 1.0f, 0))), lo1 = pg_v3_add(base, pg_v3_add(pg_v3_scale(W[i], 3.0f), pg_v3(0, 1.0f, 0)));
        PG_V3 hi0 = pg_v3_add(lo0, pg_v3(0, h - 2.0f, 0)), hi1 = pg_v3_add(lo1, pg_v3(0, h - 2.0f, 0));
        PG_V3 nrm = pg_v3_scale(U[i], -1.0f);
        float sc = frac(t * 0.45f), seg = (fu.v1 - fu.v0);
        PG_Color c = pg_rgb(255, 255, 255);
        PG_Vertex a = { lo0.x, lo0.y, lo0.z, nrm.x, nrm.y, nrm.z, fu.u0, fu.v0 + seg * sc, c }, b = { lo1.x, lo1.y, lo1.z, nrm.x, nrm.y, nrm.z, fu.u1, fu.v0 + seg * sc, c };
        PG_Vertex d = { hi1.x, hi1.y, hi1.z, nrm.x, nrm.y, nrm.z, fu.u1, fu.v0 + seg * (sc + (h - 2.0f) / 8.0f), c }, e = { hi0.x, hi0.y, hi0.z, nrm.x, nrm.y, nrm.z, fu.u0, fu.v0 + seg * (sc + (h - 2.0f) / 8.0f), c };
        /* the strip tiles vertically: the texture is clamped to the sheet, so the scroll is a crop that moves; two stacked bands hide the seam */
        a.v = fu.v0 + seg * (0.5f * sc); b.v = a.v; d.v = fu.v0 + seg * (0.5f * sc + 0.5f); e.v = d.v;
        pg3d_tri(tf, &a, &b, &d, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
        pg3d_tri(tf, &a, &d, &e, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
    }
}

/* fog banks and dust: the SDK's fog fades vertex colours before the texture multiplies them, so a pale fog cannot wash a dark road out.  The
 * haze is therefore drawn as a few big soft additive glows ahead of the car, brightest where the bank is thickest (alpha follows the bank). */
static void veil(const BR_View *v, int kind, float k)
{
    if (k < 0.04f) return;
    PG_Color c = kind == WW_DUST ? pg_rgb(214, 168, 104) : pg_rgb(196, 204, 218);
    PG_Tex glow = pg3d_builtin(PG3D_TEX_GLOW);
    PG_V3 f = pg_v3_norm(pg_v3(v->fwd.x, 0.0f, v->fwd.z));
    for (int i = 0; i < 5; i++) {
        float d = 60.0f + 55.0f * (float)i, size = 260.0f + 150.0f * (float)i;
        PG_V3 p = pg_v3_add(v->eye, pg_v3_scale(f, d));
        p.y = v->eye.y - 4.0f + 2.0f * (float)i;
        float a = (kind == WW_DUST ? 34.0f : 40.0f) * k;
        pg3d_sprite(glow, p, size, size * 0.5f, 0, pg_rgba(c.r, c.g, c.b, (uint8_t)(a > 90.0f ? 90.0f : a)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
    }
}

void w_atmo_draw(void)
{
    const WTheme *t = w_theme_now();
    const BR_View *v = br_view();
    if (!v) return;
    if (br_track_tunnel(br_player()->s) < 0.3f) {
        if (t->weather == WW_RAIN) rain(v, t->weather_amt);
        else if (t->weather == WW_SNOW) snow(v, t->weather_amt);
        if (t->shimmer > 0.01f) glitter(v, t->shimmer);
    }
    if (t->weather == WW_FOG || t->weather == WW_DUST) veil(v, t->weather, w_atmo_fog_k(br_player()->s) * (1.0f - br_track_tunnel(br_player()->s)));
    anim_props(v);
}
