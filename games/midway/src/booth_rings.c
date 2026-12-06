/* booth_rings.c - PLACEHOLDER: turning plush-felt drums that thump when hit (replaced by the real booth). */
#include "midway.h"

#define N 5
typedef struct { PG_V3 p; bool up; float t, kick; int col; } Drum;
static Drum g_t[N];
static PG_Mesh *g_cyl;
static int g_hits;
static float g_clock;

static void reset(void)
{
    for (int i = 0; i < N; i++) { g_t[i].p = pg_v3(-116.0f + 58.0f * (float)i, 118.0f + 18.0f * (float)(i & 1), -150.0f); g_t[i].up = true; g_t[i].kick = 0; g_t[i].col = i; }
}
static void init(void) { g_cyl = pg_mesh_cylinder(17.0f, 12.0f, 14); reset(); }
static void shutdown(void) { pg_mesh_free(g_cyl); }
static void enter(void) {}

static void update(bool active)
{
    g_clock += PG_DT;
    for (int i = 0; i < N; i++) {
        if (g_t[i].kick > 0) g_t[i].kick -= PG_DT * 2.5f;
        if (!g_t[i].up && (g_t[i].t += PG_DT) > 1.5f && !mw_prize_busy()) g_t[i].up = true;
    }
}

static void ball(MwBall *b, float dt)
{
    for (int i = 0; i < N; i++) {
        if (!g_t[i].up || !mw_ball_vs_sphere(b, g_t[i].p, 25.0f, 0.5f, NULL)) continue;
        g_t[i].up = false; g_t[i].t = 0; g_t[i].kick = 1;
        mw_snd_soft(380.0f);
        mw_fx_puff(g_t[i].p, 34.0f, pg_rgb(255, 230, 190));
        mw_cheer(g_t[i].p);
        if (++g_hits % 5 == 0) mw_prize(g_t[i].p);
    }
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    float best = 1e30f, t;
    for (int i = 0; i < N; i++) if (g_t[i].up && mw_ray_sphere(ro, rd, g_t[i].p, 34.0f, &t) && t < best) best = t;
    if (best > 1e29f) return false;
    *hit = pg_v3_add(ro, pg_v3_scale(rd, best));
    return true;
}

static PG_V3 hint(void)
{
    for (int i = 0; i < N; i++) if (g_t[i].up) return pg_v3_add(g_t[i].p, pg_v3(0, 0, 18));
    return pg_v3(0, 120, -150);
}

static void draw(bool active)
{
    static const uint8_t col[5][3] = { { 60, 190, 110 }, { 250, 190, 50 }, { 235, 80, 90 }, { 70, 150, 250 }, { 190, 100, 235 } };
    for (int i = 0; i < N; i++) {
        if (!g_t[i].up) continue;
        float sq = 1.0f + 0.15f * g_t[i].kick;
        PG_M4 m = pg_m4_mul(pg_m4_translate(g_t[i].p.x, g_t[i].p.y, g_t[i].p.z), pg_m4_mul(pg_m4_rot_x(1.2f), pg_m4_mul(pg_m4_rot_y(g_clock * 0.8f + (float)i), pg_m4_scale(1.15f * sq, 1.15f / sq, 1.15f * sq))));
        mw_mesh(g_cyl, mw_tex(MW_TEX_FELT), &m, pg_rgb(col[i][0], col[i][1], col[i][2]), 0);
        mw_shadow(g_t[i].p.x, 0.5f, g_t[i].p.z, 26.0f, 0.4f);
    }
}

const MwBooth mw_booth_rings = {
    "rings",
    { { 30, 146, 84, 255 }, { 244, 238, 212, 255 }, { 176, 62, 84, 255 }, { 26, 104, 64, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }          /* the default play view */
};
