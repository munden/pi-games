/* booth_bottles.c - PLACEHOLDER: glass bottles on a shelf that pop when hit (replaced by the real booth). */
#include "midway.h"

#define N 6
typedef struct { PG_V3 p; bool up; float t; int col; } Bot;
static Bot g_t[N];
static PG_Mesh *g_shelf, *g_bottle;
static int g_hits;
static float g_clock;
static const float R_HIT = 18.0f;

static void reset(void)
{
    for (int i = 0; i < N; i++) { g_t[i].p = pg_v3(-115.0f + 46.0f * (float)i, 98.0f, -150.0f); g_t[i].up = true; g_t[i].t = 0; g_t[i].col = i; }
}
static void init(void)
{
    static const float prof[] = { 5.2f, 0, 7.2f, 3, 7.6f, 8, 7.6f, 24, 6.4f, 29, 3.4f, 35, 2.5f, 41, 2.9f, 44, 2.6f, 46 };
    g_bottle = mw_mesh_lathe(prof, 9, 14, true, true);
    g_shelf = pg_mesh_bevel_box(140, 4, 24, 1.6f);
    reset();
}
static void shutdown(void) { pg_mesh_free(g_bottle); pg_mesh_free(g_shelf); }
static void enter(void) {}

static void update(bool active)
{
    g_clock += PG_DT;
    for (int i = 0; i < N; i++) if (!g_t[i].up && (g_t[i].t += PG_DT) > 1.6f && !mw_prize_busy()) g_t[i].up = true;
}

static void ball(MwBall *b, float dt)
{
    for (int i = 0; i < N; i++) {
        if (!g_t[i].up) continue;
        PG_V3 c = pg_v3(g_t[i].p.x, g_t[i].p.y + 18.0f, g_t[i].p.z);
        if (mw_ball_vs_sphere(b, c, R_HIT, 0.5f, NULL)) {
            g_t[i].up = false; g_t[i].t = 0;
            mw_snd_clink_glass(420.0f);
            mw_fx_shards(c, 10, pg_rgb(150, 230, 210));
            mw_cheer(c);
            if (++g_hits % 5 == 0) mw_prize(c);
        }
    }
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    float best = 1e30f, t;
    for (int i = 0; i < N; i++)
        if (g_t[i].up && mw_ray_sphere(ro, rd, pg_v3(g_t[i].p.x, g_t[i].p.y + 18.0f, g_t[i].p.z), R_HIT + 10.0f, &t) && t < best) best = t;
    if (best > 1e29f) return false;
    *hit = pg_v3_add(ro, pg_v3_scale(rd, best));
    return true;
}

static PG_V3 hint(void)
{
    for (int i = 0; i < N; i++) if (g_t[i].up) return pg_v3(g_t[i].p.x, g_t[i].p.y + 18.0f, g_t[i].p.z + 18.0f);
    return pg_v3(0, 120, -150);
}

static void draw(bool active)
{
    PG_M4 m = pg_m4_translate(0, 94, -150);
    mw_mesh(g_shelf, mw_tex(MW_TEX_WOOD_DARK), &m, pg_rgb(255, 255, 255), 0);
    static const uint8_t col[3][3] = { { 90, 220, 170 }, { 255, 170, 60 }, { 110, 170, 255 } };
    for (int i = 0; i < N; i++) {
        if (!g_t[i].up) continue;
        PG_M4 bm = pg_m4_mul(pg_m4_translate(g_t[i].p.x, g_t[i].p.y, g_t[i].p.z), pg_m4_scale(0.82f, 0.82f, 0.82f));      /* ~38 cm tall */
        mw_mesh(g_bottle, mw_tex(MW_TEX_GLASS), &bm, pg_rgb(col[i % 3][0], col[i % 3][1], col[i % 3][2]), 0);
        mw_shadow(g_t[i].p.x, 98.4f, g_t[i].p.z, 12.0f, 0.5f);
    }
}

const MwBooth mw_booth_bottles = {
    "bottles",
    { { 200, 36, 40, 255 }, { 246, 228, 192, 255 }, { 70, 138, 166, 255 }, { 158, 34, 34, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }          /* the default play view */
};
