/* midway - a first-person carnival midway for the touch-frame hoop.
 *
 * Every touch DOWN is a thrown play ball that flies into the picture to whatever is drawn under that pixel.
 * Booths stand in a row along a dusk street; two big wooden arrow signs (hold a finger on one for 0.6 s) walk
 * the child to the neighbouring booth.  This file owns the street, the camera, input and the render order.
 * Booths live in booth_<name>.c and only see midway.h. */
#include "core.h"
#include <string.h>

static const MwBooth *const g_booths[] = { &mw_booth_bottles, &mw_booth_balloons, &mw_booth_rings, &mw_booth_frogs, &mw_booth_fuzzy, &mw_booth_ducks, &mw_booth_fishbowl, &mw_booth_skeeball, &mw_booth_plinko, &mw_booth_baskets, &mw_booth_cans, &mw_booth_striker, &mw_booth_plates, &mw_booth_holes, &mw_booth_hoops, &mw_booth_wiffle,
    &mw_booth_tictactoe, &mw_booth_knockdown, &mw_booth_gallery, &mw_booth_nest, &mw_booth_bounce };
#define NB ((int)(sizeof g_booths / sizeof g_booths[0]))

/* ------------------------------------------------------------------ camera: the child standing at the counter */
#define STREET_EYE_Y     130.0f
#define STREET_EYE_Z     260.0f
#define STREET_TARGET_Y  213.0f
#define STREET_TARGET_Z (-380.0f)
#define WALK_SECS     1.6f
#define HOLD_SECS     0.6f
#define LEAN_IN_SECS  1.1f
#define LEAN_OUT_SECS 0.6f

static PG_Camera g_cam;
static float g_cam_x;                 /* world x of the middle of the view */
static int   g_cur;                   /* booth the child stands at (or leaves from) */
static int   g_walk_dir;              /* 0 standing, +-1 walking */
static float g_walk_t;
static float g_lean;                  /* 0 = street view, 1 = the booth's play view */
static bool  g_chain;                 /* walking on past a booth because the sign is still held */
static int   g_pre_dir;               /* +-1: leaning back out before a walk */

static MwView play_view(int i)
{
    MwView v = g_booths[i]->view;
    if (v.fov_deg <= 0.0f) { v.eye = pg_v3(0, 128, 150); v.target = pg_v3(0, 135, -380); v.fov_deg = 50; }
    return v;
}

static void cam_update(void)
{
    float t = pg_time(), bob = 0;
    if (g_walk_dir) {
        float u = g_walk_t / WALK_SECS; u = u > 1 ? 1 : u;
        float e = g_chain ? u : u * u * (3 - 2 * u);                     /* a continued stroll does not stop and start */
        g_cam_x = ((float)g_cur + (float)g_walk_dir * e) * MW_BOOTH_PITCH;
        bob = 2.2f * sinf(u * PG_PI * 6.0f) * sinf(u * PG_PI);
    } else g_cam_x = (float)g_cur * MW_BOOTH_PITCH;
    float sx = 1.5f * sinf(t * 0.45f) + 0.6f * sinf(t * 0.83f + 1.0f), sy = 1.1f * sinf(t * 0.37f);
    float k = g_lean * g_lean * (3 - 2 * g_lean);
    MwView v = play_view(g_cur);
    PG_V3 se = pg_v3(0, STREET_EYE_Y, STREET_EYE_Z), st = pg_v3(0, STREET_TARGET_Y, STREET_TARGET_Z);
    PG_V3 e = pg_v3_add(se, pg_v3_scale(pg_v3_sub(v.eye, se), k));
    PG_V3 tg = pg_v3_add(st, pg_v3_scale(pg_v3_sub(v.target, st), k));
    g_cam.eye = pg_v3(g_cam_x + e.x + sx, e.y + sy + bob, e.z);
    g_cam.target = pg_v3(g_cam_x + tg.x + sx * 0.4f, tg.y + bob * 0.5f, tg.z);
    g_cam.up = pg_v3(0, 1, 0);
    g_cam.fov_deg = MWI_FOV + (v.fov_deg - MWI_FOV) * k; g_cam.near = 10.0f; g_cam.far = 6000.0f;
}

typedef struct { PG_V3 right, up, fwd; float focal; } Basis;
static Basis basis(void)
{
    Basis b;
    b.fwd = pg_v3_norm(pg_v3_sub(g_cam.target, g_cam.eye));
    b.right = pg_v3_norm(pg_v3_cross(b.fwd, g_cam.up));
    b.up = pg_v3_cross(b.right, b.fwd);
    b.focal = (PG_H * 0.5f) / tanf(g_cam.fov_deg * 0.5f * PG_PI / 180.0f);
    return b;
}

/* same maths as pg3d_ray, but from this file's own camera so that input never depends on render order */
void mwi_cam_ray(float sx, float sy, PG_V3 *ro, PG_V3 *rd)
{
    Basis b = basis();
    PG_V3 d = pg_v3_add(b.fwd, pg_v3_add(pg_v3_scale(b.right, (sx - PG_W * 0.5f) / b.focal), pg_v3_scale(b.up, (PG_H * 0.5f - sy) / b.focal)));
    *ro = g_cam.eye; *rd = pg_v3_norm(d);
}

/* ------------------------------------------------------------------ navigation signs (screen-anchored 3D arrows) */
#define SIGN_CY     446.0f
#define SIGN_CX_L   132.0f
#define SIGN_CX_R   828.0f
#define SIGN_W      160.0f             /* drawn size in px */
#define SIGN_HIT_W   92.0f             /* half extents of the hit rectangle: half the drawn size + 12 px padding */
#define SIGN_HIT_H   68.0f
#define SIGN_DEPTH   70.0f

static float g_wiggle[2];              /* seconds since the sign was touched (large = at rest) */
static float g_ring[2];                /* 0..1 hold progress shown around the sign */

static bool sign_visible(int s) { return s == 0 ? g_cur > 0 : g_cur < NB - 1; }
static float sign_cx(int s) { return s == 0 ? SIGN_CX_L : SIGN_CX_R; }
static int sign_at(float x, float y)
{
    for (int s = 0; s < 2; s++)
        if (sign_visible(s) && fabsf(x - sign_cx(s)) <= SIGN_HIT_W && fabsf(y - SIGN_CY) <= SIGN_HIT_H) return s;
    return -1;
}

static void draw_signs(float t)
{
    Basis b = basis();
    for (int s = 0; s < 2; s++) {
        if (!sign_visible(s)) continue;
        float sx = sign_cx(s), sy = SIGN_CY + 2.0f * sinf(t * 2.1f + (float)s * 2.0f);
        float k = SIGN_DEPTH / b.focal;
        PG_V3 pos = pg_v3_add(g_cam.eye, pg_v3_add(pg_v3_scale(b.fwd, SIGN_DEPTH), pg_v3_add(pg_v3_scale(b.right, (sx - PG_W * 0.5f) * k), pg_v3_scale(b.up, (PG_H * 0.5f - sy) * k))));
        float roll = sinf(g_wiggle[s] * 38.0f) * 0.17f * expf(-g_wiggle[s] * 5.0f);
        float sc = SIGN_W * SIGN_DEPTH / (48.0f * b.focal);
        mwi_sign(pos, b.right, b.up, s == 0 ? 0.30f : -0.30f, roll, sc, s == 1);
    }
}

static void draw_rings(SDL_Renderer *r)
{
    for (int s = 0; s < 2; s++) {
        if (!sign_visible(s) || g_ring[s] <= 0.01f) continue;
        float cx = sign_cx(s), cy = SIGN_CY, R = 108.0f;
        pg_ring(r, cx, cy, R, 7.0f, pg_rgba(255, 255, 255, 70));
        int n = (int)(g_ring[s] * 44.0f);
        for (int k = 0; k < n; k++) {
            float a0 = -PG_PI * 0.5f + PG_TAU * (float)k / 44.0f, a1 = -PG_PI * 0.5f + PG_TAU * (float)(k + 1) / 44.0f;
            pg_line(r, cx + cosf(a0) * R, cy + sinf(a0) * R, cx + cosf(a1) * R, cy + sinf(a1) * R, 9.0f, pg_rgb(255, 214, 80));
        }
        pg_glow(r, cx, cy, 70.0f * g_ring[s], pg_rgba(255, 200, 90, 90));
    }
}

/* ------------------------------------------------------------------ throwing and walking */
typedef struct { int sign; float hold; bool consumed; } Finger;
static Finger g_f[PG_MAX_TOUCH];
static bool   g_have_last;
static uint64_t g_last_tick;
static float  g_last_x, g_last_y;
static int    g_idle;                 /* ticks since the last throw or arrival */

static bool busy(void) { return g_walk_dir != 0 || g_pre_dir != 0; }

/* a finger that started this walk and still rests on its sign keeps the walk going past the next booth */
static bool still_held(int dir)
{
    const PG_Touch *t = pg_touches();
    int s = dir < 0 ? 0 : 1;
    for (int i = 0; i < PG_MAX_TOUCH; i++)
        if (g_f[i].consumed && g_f[i].sign == s && t[i].state == PG_TOUCH_HELD &&
            fabsf(t[i].x - sign_cx(s)) <= SIGN_HIT_W && fabsf(t[i].y - SIGN_CY) <= SIGN_HIT_H) return true;
    return false;
}

static void start_walk(int dir)                  /* first lean back out to the street view, then glide */
{
    g_pre_dir = dir; g_idle = 0;
}

static void try_throw(float x, float y)
{
    uint64_t tick = pg_ticks();
    if (g_have_last && tick - g_last_tick < 8 && fabsf(x - g_last_x) < 70.0f && fabsf(y - g_last_y) < 70.0f && (x - g_last_x) * (x - g_last_x) + (y - g_last_y) * (y - g_last_y) < 4900.0f) return;
    g_have_last = true; g_last_tick = tick; g_last_x = x; g_last_y = y; g_idle = 0;
    PG_V3 ro, rd;
    mwi_cam_ray(x, y, &ro, &rd);
    ro.x -= (float)g_cur * MW_BOOTH_PITCH;                              /* world -> booth space */
    mwi_balls_throw(ro, rd, g_booths[g_cur]);
}

static void input(void)
{
    const PG_Touch *t = pg_touches();
    for (int s = 0; s < 2; s++) g_ring[s] = 0;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        Finger *f = &g_f[i];
        switch (t[i].state) {
        case PG_TOUCH_DOWN: {
            f->sign = -1; f->hold = 0; f->consumed = false;
            int s = sign_at(t[i].x, t[i].y);
            if (s >= 0) {                                    /* a sign never throws; it knocks and starts to fill */
                if (!busy()) { f->sign = s; g_wiggle[s] = 0; mw_snd_knock_wood(260.0f); }
            } else if (!busy()) try_throw(t[i].x, t[i].y);
            break;
        }
        case PG_TOUCH_HELD:
            if (f->sign >= 0 && !f->consumed && !busy()) {
                if (sign_at(t[i].x, t[i].y) == f->sign) {
                    f->hold += PG_DT;
                    if (f->hold >= HOLD_SECS) { f->consumed = true; start_walk(f->sign == 0 ? -1 : 1); }
                } else f->sign = -1;                         /* slid off the sign */
            }
            break;
        default:
            f->sign = -1; f->hold = 0; f->consumed = false;
            break;
        }
        if (f->sign >= 0 && !f->consumed && !busy()) {
            float p = f->hold / HOLD_SECS;
            if (p > g_ring[f->sign]) g_ring[f->sign] = p;
        }
    }
    for (int s = 0; s < 2; s++) g_wiggle[s] += PG_DT;
}

/* ------------------------------------------------------------------ game */
static int init(SDL_Renderer *r)
{
    (void)r;
    mwi_art_init();
    mwi_fx_init();
    for (int i = 0; i < NB; i++) mwi_art_theme(i, &g_booths[i]->theme);
    for (int i = 0; i < NB; i++) if (g_booths[i]->init) g_booths[i]->init();
    mwi_prize_init();
    g_cur = 0;
    { const char *e = SDL_getenv("MW_BOOTH"); int n = e ? SDL_atoi(e) : 0; if (n > 0 && n < NB) g_cur = n; }   /* dev switch: start at booth n */
    g_walk_dir = 0; g_pre_dir = 0; g_lean = 1.0f; g_wiggle[0] = g_wiggle[1] = 9.0f;
    cam_update();
    if (g_booths[g_cur]->enter) g_booths[g_cur]->enter();
    return 0;
}

static void update(void)
{
    if (g_pre_dir) {
        g_lean -= PG_DT / LEAN_OUT_SECS;
        if (g_lean <= 0) {
            g_lean = 0; g_walk_dir = g_pre_dir; g_pre_dir = 0; g_walk_t = 0;
            mwi_balls_clear(); mwi_fx_clear(); mwi_prize_clear();
        }
    } else if (!g_walk_dir && g_lean < 1.0f) {
        g_lean += PG_DT / LEAN_IN_SECS;
        if (g_lean > 1.0f) g_lean = 1.0f;
    }
    if (g_walk_dir) {
        g_walk_t += g_chain ? PG_DT * 1.6f : PG_DT;
        if (g_walk_t >= WALK_SECS) {
            g_cur += g_walk_dir; g_walk_t = 0; g_idle = 0;
            int nx = g_cur + g_walk_dir;
            if (nx >= 0 && nx < NB && still_held(g_walk_dir)) g_chain = true;      /* keep strolling */
            else {
                g_walk_dir = 0; g_chain = false;
                if (g_booths[g_cur]->enter) g_booths[g_cur]->enter();
            }
        }
    }
    cam_update();
    input();
    for (int i = 0; i < NB; i++) g_booths[i]->update(i == g_cur && !g_walk_dir);
    if (!g_walk_dir) { mwi_balls_step(g_booths[g_cur]); g_idle++; }
    mwi_fx_update();
    mwi_prize_update();
}

/* the "throw here" cue: a see-through ball arcs up from the lower middle of the view to the hint spot */
static void draw_ghost(const MwBooth *b, float t)
{
    if (busy() || g_idle < 180) return;
    PG_V3 hint = b->hint ? b->hint() : pg_v3(0, 150, MW_BACK_Z + 10);
    const float TG = 1.5f;                                              /* the cue flies in slow motion so the arc can be followed */
    float pg_ = fmodf((float)(g_idle - 180) / 60.0f, 3.2f);
    PG_V3 ro, rd;
    mwi_cam_ray(480, 470, &ro, &rd);
    ro.x -= (float)g_cur * MW_BOOTH_PITCH;
    PG_V3 p0 = pg_v3_add(ro, pg_v3_scale(rd, 45.0f)), v;
    float T;
    mwi_arc(p0, hint, &v, &T);
    float ph = pg_ < TG ? powf(pg_ / TG, 2.4f) * T : T + (pg_ - TG);                  /* time along the arc, then time since landing */
    float fade_in = (float)(g_idle - 180) < 18.0f ? (float)(g_idle - 180) / 18.0f : 1.0f;
    if (ph < T) {
        for (int k = 1; k < 12; k++) {                                   /* the whole arc as a dotted line, lit up as the ball passes */
            float tk = T * (float)k / 12.0f;
            if (tk < ph - 0.02f) continue;
            PG_V3 q = mwi_arc_at(p0, v, tk);
            float lit = 1.0f - fminf(1.0f, (tk - ph) / (T * 0.5f));
            float sz = 5.0f + 5.0f * ((float)k / 12.0f);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), q, sz * 2.0f, sz * 2.0f, 0, pg_rgba(255, 226, 150, (uint8_t)((40 + 70 * lit) * fade_in)), PG3D_ADDITIVE);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), q, sz, sz, 0, pg_rgba(255, 240, 200, (uint8_t)((110 + 90 * lit) * fade_in)), PG3D_ADDITIVE);
        }
        PG_V3 p = mwi_arc_at(p0, v, ph);
        float a = (ph < 0.08f ? ph / 0.08f : 1.0f) * fade_in;
        mwi_ghost_ball(p, MW_BALL_R, pg_rgba(255, 244, 220, (uint8_t)(150 * a)));
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 2.5f * MW_BALL_R, 2.5f * MW_BALL_R, 0, pg_rgba(255, 214, 140, (uint8_t)(110 * a)), PG3D_ADDITIVE);
    }
    if (pg_ >= TG * 0.92f && pg_ < TG + 0.9f) {                           /* the landing spot glows and a ring swells */
        float u = (pg_ - TG * 0.92f) / (TG * 0.08f + 0.9f), k = 1.0f - u;
        mw_sprite(mwi_tex_ring(), hint, 24.0f + 80.0f * u, 24.0f + 80.0f * u, 0, pg_rgba(255, 230, 160, (uint8_t)(255 * k * fade_in)), PG3D_ADDITIVE);
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), hint, 46.0f * (0.6f + 0.4f * k), 46.0f * (0.6f + 0.4f * k), 0, pg_rgba(255, 214, 130, (uint8_t)(150 * k * fade_in)), PG3D_ADDITIVE);
    }
    (void)t;
}

static void render(SDL_Renderer *r)
{
    float t = pg_time();
    pg3d_begin(&g_cam);
    mwi_look();
    mwi_set_eye(g_cam.eye);
    mwi_backdrop(&g_cam, t);

    /* booths near the view, far ones first; the one nearest the camera draws as "active" */
    int order[MWI_MAX_BOOTHS], n = 0, nearest = 0;
    float bestd = 1e30f;
    for (int i = 0; i < NB; i++) {
        float d = fabsf((float)i * MW_BOOTH_PITCH - g_cam_x);
        if (d < bestd) { bestd = d; nearest = i; }
        if (d < MW_BOOTH_PITCH * 1.2f) order[n++] = i;
    }
    for (int a = 1; a < n; a++)
        for (int b = a; b > 0 && fabsf((float)order[b] * MW_BOOTH_PITCH - g_cam_x) > fabsf((float)order[b - 1] * MW_BOOTH_PITCH - g_cam_x); b--) { int s = order[b]; order[b] = order[b - 1]; order[b - 1] = s; }
    for (int k = 0; k < n; k++) {
        int i = order[k];
        mwi_set_offset((float)i * MW_BOOTH_PITCH);
        mwi_shell(i, fabsf((float)i * MW_BOOTH_PITCH - g_cam_x) < MW_BOOTH_PITCH * 0.6f, t);
        g_booths[i]->draw(i == nearest);
        if (fabsf((float)i * MW_BOOTH_PITCH - g_cam_x) < MW_BOOTH_PITCH * 0.6f) mwi_prize_draw_row();
    }
    if (!g_walk_dir) {
        mwi_set_offset((float)g_cur * MW_BOOTH_PITCH);
        mwi_balls_draw(g_booths[g_cur]);
        draw_ghost(g_booths[g_cur], t);
        mwi_fx_draw();
    }
    if (!g_walk_dir) { mwi_set_offset((float)g_cur * MW_BOOTH_PITCH); mwi_prize_draw_flying(); }
    draw_signs(t);
    pg3d_end(r);
    draw_rings(r);
}

static void shutdown(void)
{
    for (int i = 0; i < NB; i++) if (g_booths[i]->shutdown) g_booths[i]->shutdown();
    mwi_prize_shutdown();
    mwi_art_shutdown();
}

static const PG_Game game = { "midway", "Midway", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
