/* booth_balloons.c - PLACEHOLDER: bobbing rubber balloons that pop when hit (replaced by the real booth). */
#include "midway.h"

#define N 7
typedef struct { PG_V3 home, p; bool up; float t, ph; int col; } Bal;
static Bal g_t[N];
static PG_Mesh *g_sph;
static int g_hits;
static float g_clock;

static void reset(void)
{
    for (int i = 0; i < N; i++) {
        g_t[i].home = pg_v3(-126.0f + 42.0f * (float)i, 140.0f + 28.0f * (float)((i * 5) % 3), -150.0f - 26.0f * (float)(i & 1));
        g_t[i].p = g_t[i].home; g_t[i].up = true; g_t[i].t = 0; g_t[i].ph = (float)i * 1.3f; g_t[i].col = i;
    }
}
static void init(void) { g_sph = pg_mesh_sphere(1.0f, 14, 10); reset(); }
static void shutdown(void) { pg_mesh_free(g_sph); }
static void enter(void) {}

static void update(bool active)
{
    g_clock += PG_DT;
    for (int i = 0; i < N; i++) {
        Bal *b = &g_t[i];
        b->p = pg_v3(b->home.x + 5.0f * sinf(g_clock * 0.9f + b->ph), b->home.y + 7.0f * sinf(g_clock * 1.3f + b->ph), b->home.z);
        if (!b->up && (b->t += PG_DT) > 1.4f && !mw_prize_busy()) b->up = true;
    }
}

static void ball(MwBall *b, float dt)
{
    for (int i = 0; i < N; i++) {
        if (!g_t[i].up || !mw_ball_vs_sphere(b, g_t[i].p, 21.0f, 0.4f, NULL)) continue;
        g_t[i].up = false; g_t[i].t = 0;
        mw_fx_puff(g_t[i].p, 30.0f, pg_rgb(255, 250, 240));
        mw_fx_shards(g_t[i].p, 12, pg_rgb(255, 90, 120));
        pg_sfx_pop(0.4f);
        mw_cheer(g_t[i].p);
        if (++g_hits % 5 == 0) mw_prize(g_t[i].p);
    }
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    float best = 1e30f, t;
    for (int i = 0; i < N; i++) if (g_t[i].up && mw_ray_sphere(ro, rd, g_t[i].p, 32.0f, &t) && t < best) best = t;
    if (best > 1e29f) return false;
    *hit = pg_v3_add(ro, pg_v3_scale(rd, best));
    return true;
}

static PG_V3 hint(void)
{
    for (int i = 0; i < N; i++) if (g_t[i].up) return pg_v3_add(g_t[i].p, pg_v3(0, 0, 16));
    return pg_v3(0, 150, -150);
}

static void draw(bool active)
{
    static const uint8_t col[5][3] = { { 240, 60, 70 }, { 60, 130, 250 }, { 255, 200, 40 }, { 70, 205, 110 }, { 190, 90, 230 } };
    for (int i = 0; i < N; i++) {
        if (!g_t[i].up) continue;
        PG_M4 m = pg_m4_mul(pg_m4_translate(g_t[i].p.x, g_t[i].p.y, g_t[i].p.z), pg_m4_scale(19.0f, 22.0f, 19.0f));
        mw_mesh(g_sph, mw_tex(MW_TEX_RUBBER), &m, pg_rgb(col[i % 5][0], col[i % 5][1], col[i % 5][2]), 0);
        mw_shine(g_t[i].p, 19.0f, 0.7f);
    }
}

const MwBooth mw_booth_balloons = {
    "balloons",
    { { 34, 92, 206, 255 }, { 252, 204, 52, 255 }, { 132, 86, 178, 255 }, { 36, 74, 156, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }          /* the default play view */
};
