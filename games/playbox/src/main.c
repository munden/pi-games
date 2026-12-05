/* Playbox 2.0 - a big machine room. Three zones across, two levels high; fixed machinery (dispensers, conveyors, a lift, fans,
 * bumpers, a paddle wheel, a seesaw ...) runs by itself and keeps balls circulating. The child adds toys, sand, ramps and
 * gadgets, taps the big trigger machines (cannon, hatch, rocket, button, drum, pump) and pans the view with the Hand tool or
 * the big arrow tabs. All physics lives in the z=0 plane (pg_phys); the room is real 3D (pg3d); sand is a grid automaton.
 *
 * Files: main.c (game, tools, camera, toys)  world.c (the room and its machines)  sand.c (falling sand)  art.c (textures).
 * Dev switches: PB_VIEW=x,y start camera (world px of the screen centre)  PB_STAT=1 log body counts/lift traffic every 1000 ticks
 *               PB_SLOW=1 pretend the device is struggling (stops spawning)  PB_CHECK=1 compare my touch mapping with pg3d_plane_z. */
#include "pb.h"

#include <stdio.h>
#include <stdlib.h>

enum { T_BALL, T_BLOCK, T_SAND, T_DRAW, T_BALLOON, T_GADGET, T_GRAB, T_ERASE, T_BIN, T_COUNT };
enum { F_NONE = 0, F_TRAY, F_TAB, F_TRIG, F_PAN, F_TOOL };
enum { TAB_L, TAB_R, TAB_V, TAB_COUNT };      /* left, right, and one elevator tab (arrow up on the lower level, down on the upper) */

#define CAP_BALL    40
#define CAP_BLOCK   30
#define CAP_BALLOON 14
#define CAP_PIECE   70
#define SAND_CAP    9000
#define MAX_SPARK   160
#define ERASE_R     34.0f
#define TRAY_TOP    432.0f            /* screen y where the tray starts */
#define BTN_PITCH   106.0f
#define BTN_CY      488.0f

typedef struct { float x, y, vx, vy, life, max, size; PG_Color c; } Spark;
typedef struct {
    int mode, tab, tdir;
    PG_Body *grab; uint32_t gser; float glx, gly;
    float lx, ly, wx, wy, wvx, wvy;
    int cd, made, hue;
} Finger;

PG_World *W;
Meta meta[MAXB];
float view_x, view_y, view_d = 742.0f;

static uint32_t next_serial = 1;
static Finger fin[PG_MAX_TOUCH];
static Spark sparks[MAX_SPARK];
static int tool = T_BALL, sub_ball = BT_STEEL, sub_block = KB_CRATE, sub_gadget = GD_FAN;
static int press_t[T_COUNT], tab_press[TAB_COUNT];
static int idle_ticks, clear_t = -1000, last_generic = -100;
static float cam_x = CAM_XMIN, cam_y = CAM_YMAX, cam_vx, cam_vy;
static int headless, stat_on, slow_forced, check_on;
static float check_err;
static int stat_lift0, stuck_removed;

static PG_Tex t_slab, t_tray, t_ramp, t_balloon, t_ball[6], t_block[4];
static PG_Mesh *m_ball[3], *m_bbox, *m_box, *m_cyl, *m_quad;

static const uint32_t tool_col[T_COUNT] = { 0xE8483C, 0xE89A2C, 0xF0C020, 0x24C0E8, 0xE84CA8, 0x7A6CF0, 0x48D060, 0x9A6CF0, 0xE8303C };
static const uint32_t ramp_col[4] = { 0xFF9A30, 0x30D0FF, 0xA0E848, 0xFF58B8 };
static const uint32_t balloon_col[6] = { 0xE83C4C, 0x3C8CF4, 0xF2B01C, 0x2CC878, 0xE450C0, 0x28C8D8 };

static PG_Color col_of(uint32_t rgb) { return pg_hex(rgb); }

int frame_slow(void)
{
    if (slow_forced) return 1;
    if (headless) return 0;                    /* headless frame times are a software rasteriser's, not the device's */
    return pg_frame_ms() > 12.0f;
}

int sfx_ok(int *last, int min_ticks)
{
    int now = (int)pg_ticks();
    if (now - *last < min_ticks) return 0;
    *last = now;
    return 1;
}

int near_view(float x, float y, float margin)
{
    return fabsf(x - view_x) < 480 + margin && fabsf(y - view_y) < 270 + margin;
}

void scr_to_world(float sx, float sy, float z, float *wx, float *wy)
{
    float s = (view_d - z) / view_d;
    *wx = view_x + (sx - 480.0f) * s;
    *wy = view_y + (270.0f - sy) * s;
}

void world_to_scr(float x, float y, float *sx, float *sy)
{
    *sx = 480.0f + (x - view_x);
    *sy = 270.0f - (y - view_y);
}

/* ---------------------------------------------------------------- bodies */
PG_Body *reg_body(PG_Body *b, int kind, int origin, int type, int var)
{
    if (!b) return NULL;
    b->tag = kind;
    int i = bidx(b);
    meta[i] = (Meta){ next_serial++, (int)pg_ticks(), (uint8_t)origin, (uint8_t)type, (uint8_t)var, 0, 0, 0, 0 };
    return b;
}

void fx_burst(float x, float y, int n, PG_Color c, float speed)
{
    for (int k = 0, i = 0; k < n && i < MAX_SPARK; i++) {
        if (sparks[i].life > 0) continue;
        float a = pg_rand_range(0, PG_TAU), s = pg_rand_range(speed * 0.3f, speed);
        sparks[i] = (Spark){ x, y, cosf(a) * s, sinf(a) * s + 60, 0, 0, pg_rand_range(14, 26), c };
        sparks[i].life = sparks[i].max = pg_rand_range(0.45f, 0.9f);
        k++;
    }
}

PG_Body *spawn_ball(float x, float y, float vx, float vy, int type, int origin)
{
    float r, dens, e, fr, damp = 0.05f;
    int var = 0;
    switch (type) {
    case BT_STEEL:  r = pg_rand_range(14, 19); dens = 1.4f; e = 0.25f; fr = 0.45f; var = 0; break;
    case BT_RUBBER: r = pg_rand_range(18, 24); dens = 0.55f; e = 0.82f; fr = 0.5f; var = pg_rand_int(1, 4); break;
    default:        r = pg_rand_range(30, 34); dens = 0.12f; e = 0.6f; fr = 0.3f; damp = 0.7f; var = 5; break;
    }
    PG_Body *b = reg_body(pg_world_add_circle(W, x, y, r, dens), K_BALL, origin, type, var);
    if (!b) return NULL;
    b->restitution = e; b->friction = fr; b->lin_damp = damp; b->vx = vx; b->vy = vy; b->w = pg_rand_range(-3, 3);
    return b;
}

static PG_Body *add_block(float x, float y, int type)
{
    PG_Body *b = NULL;
    float d = pg_randf();
    switch (type) {
    case KB_DOMINO:
        b = reg_body(pg_world_add_box(W, x, y, 9, 36, 0, 0.8f), K_BLOCK, O_USER, type, 0);
        if (b) { b->friction = 0.8f; b->restitution = 0.05f; }
        break;
    case KB_WHEEL:
        b = reg_body(pg_world_add_circle(W, x, y, 26, 0.5f), K_BLOCK, O_USER, type, 0);
        if (b) { b->friction = 0.9f; b->restitution = 0.3f; b->lin_damp = 0.02f; b->ang_damp = 0.02f; }
        break;
    case KB_CAR:
        b = reg_body(pg_world_add_box(W, x, y, 38, 14, 0, 0.7f), K_BLOCK, O_USER, type, 0);
        if (b) { b->friction = 0.04f; b->restitution = 0.1f; }
        break;
    default: {
        float s = d < 0.5f ? pg_rand_range(20, 26) : pg_rand_range(26, 31);
        b = reg_body(pg_world_add_box(W, x, y, s, s, pg_rand_range(-0.2f, 0.2f), 0.7f), K_BLOCK, O_USER, KB_CRATE, 0);
        if (b) { b->friction = 0.7f; b->restitution = 0.1f; }
        break;
    }
    }
    return b;
}

PG_Body *spawn_balloon(float x, float y, int origin)
{
    float r = pg_rand_range(22, 28);
    PG_Body *b = reg_body(pg_world_add_circle(W, x, y, r, 0.6f), K_BALLOON, origin, 0, (uint8_t)pg_rand_int(0, 5));
    if (!b) return NULL;
    b->restitution = 0.5f; b->friction = 0.2f; b->lin_damp = 0.8f; b->vy = 60;
    return b;
}

static PG_Body *add_piece(float ax, float ay, float bx, float by, int hue)
{
    float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
    if (len < 1.0f) return NULL;
    float ang = atan2f(dy, dx), hx = len * 0.5f + 3.0f, hy = 6.0f, cx = (ax + bx) * 0.5f, cy = (ay + by) * 0.5f;
    PG_Body *b = reg_body(pg_world_add_box(W, cx, cy, hx, hy, ang, 0), K_PIECE, O_USER, 0, (uint8_t)hue);
    if (!b) return NULL;
    b->friction = 0.6f; b->restitution = 0.2f;
    sand_stamp_box(cx, cy, hx, hy, ang, 1);
    return b;
}

static void remove_body(PG_Body *b)
{
    if (kind_of(b) == K_PIECE) {
        float x = b->x, y = b->y, hx = b->hx;
        sand_stamp_box(x, y, b->hx, b->hy, b->angle, 0);
        pg_world_remove(W, b);
        for (int i = 0; i < pg_world_capacity(W); i++) {        /* neighbours may have shared cells */
            PG_Body *q = pg_world_body(W, i);
            if (q->alive && kind_of(q) == K_PIECE && fabsf(q->x - x) < q->hx + hx + 10 && fabsf(q->y - y) < q->hx + hx + 10)
                sand_stamp_box(q->x, q->y, q->hx, q->hy, q->angle, 1);
        }
        return;
    }
    pg_world_remove(W, b);
}

static void poof(const PG_Body *b)
{
    float r = b->kind == PG_BODY_CIRCLE ? b->radius : (b->hx > b->hy ? b->hx : b->hy);
    int k = kind_of(b);
    fx_burst(b->x, b->y, 5 + (int)(r * 0.15f), k == K_BALLOON ? col_of(balloon_col[meta[bidx(b)].var % 6]) : pg_rgb(150, 200, 255), 200);
}

void evict_oldest(int kind, int origin)
{
    PG_Body *best = NULL; uint32_t bs = 0xFFFFFFFFu;
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive || kind_of(b) != kind || meta[i].origin != origin) continue;
        if (meta[i].serial < bs) { bs = meta[i].serial; best = b; }
    }
    if (!best) return;
    poof(best);
    remove_body(best);
}

int count_of(int kind, int origin)
{
    int n = 0;
    for (int i = 0; i < pg_world_capacity(W); i++) {
        const PG_Body *b = pg_world_body(W, i);
        if (b->alive && kind_of(b) == kind && meta[i].origin == origin) n++;
    }
    return n;
}

static void enforce_caps(void)
{
    int n[2][8] = { { 0 } };
    for (int i = 0; i < pg_world_capacity(W); i++) { const PG_Body *b = pg_world_body(W, i); if (b->alive) n[meta[i].origin & 1][kind_of(b)]++; }
    float s = frame_slow() ? 0.6f : 1.0f;        /* degrade gracefully on a struggling device */
    for (; n[O_USER][K_BALL] > (int)((float)CAP_BALL * s); n[O_USER][K_BALL]--) evict_oldest(K_BALL, O_USER);
    for (; n[O_USER][K_BLOCK] > (int)((float)CAP_BLOCK * s); n[O_USER][K_BLOCK]--) evict_oldest(K_BLOCK, O_USER);
    for (; n[O_USER][K_BALLOON] > (int)((float)CAP_BALLOON * s); n[O_USER][K_BALLOON]--) evict_oldest(K_BALLOON, O_USER);
    for (; n[O_USER][K_PIECE] > (int)((float)CAP_PIECE * s); n[O_USER][K_PIECE]--) evict_oldest(K_PIECE, O_USER);
    for (; n[O_MACHINE][K_BALL] > 54; n[O_MACHINE][K_BALL]--) evict_oldest(K_BALL, O_MACHINE);
    for (; n[O_MACHINE][K_BALLOON] > 10; n[O_MACHINE][K_BALLOON]--) evict_oldest(K_BALLOON, O_MACHINE);
}

static void do_clear(void)
{
    world_clear_user();
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (b->alive && kind_of(b) != K_FIXED) pg_world_remove(W, b);
    }
    sand_clear();
    world_restamp();
    for (int i = 0; i < PG_MAX_TOUCH; i++) { fin[i].grab = NULL; fin[i].made = 0; }
    memset(sparks, 0, sizeof sparks);
    world_reset();
    clear_t = (int)pg_ticks();
    float cx = view_x, cy = view_y;
    for (int i = 0; i < 24; i++) fx_burst(cx + pg_rand_range(-440, 440), cy + pg_rand_range(-120, 220), 1, pg_hsv(pg_rand_range(0, 360), 0.5f, 1), 50);
    pg_sfx_whoosh(0.4f);
}

/* ---------------------------------------------------------------- contacts */
static void on_contact(PG_Body *a, PG_Body *b, float speed, float x, float y, void *ud)
{
    (void)ud;
    if (world_contact(a, b, speed)) return;
    int ka = kind_of(a), kb = kind_of(b);
    int user = (ka != K_FIXED && meta[bidx(a)].origin == O_USER && ka != K_NONE) || (kb != K_FIXED && meta[bidx(b)].origin == O_USER && kb != K_NONE);
    if (!user || speed < 200.0f || (ka == K_BALLOON && kb == K_BALLOON) || !near_view(x, y, 40)) return;
    if (!sfx_ok(&last_generic, 5)) return;
    float vol = clampf(0.08f + speed / 2400.0f, 0.08f, 0.32f);
    if (ka == K_BLOCK || kb == K_BLOCK) pg_sfx_thud(vol);
    else if (ka == K_BALLOON || kb == K_BALLOON) pg_sfx_boing(vol * 0.5f, 1.5f);
    else pg_sfx_tap(vol);
}

/* ---------------------------------------------------------------- init */
static int init(SDL_Renderer *r)
{
    const char *e;
    headless = SDL_GetCurrentVideoDriver() && SDL_strcmp(SDL_GetCurrentVideoDriver(), "dummy") == 0;
    stat_on = SDL_getenv("PB_STAT") != NULL; slow_forced = SDL_getenv("PB_SLOW") != NULL; check_on = SDL_getenv("PB_CHECK") != NULL;
    W = pg_world_new(0, -900);
    if (!W) pg_fatal("physics world");
    pg_world_set_contact_fn(W, on_contact, NULL);
    sand_init(r, pg_rand());

    t_slab = art_slab(); t_tray = art_tray(); t_ramp = art_ramp(); t_balloon = art_balloon();
    for (int i = 0; i < 6; i++) t_ball[i] = art_ball(i);
    for (int i = 0; i < 4; i++) t_block[i] = art_block(i);
    world_init(r);

    m_ball[0] = pg_mesh_sphere(1, 16, 10); m_ball[1] = pg_mesh_sphere(1, 12, 8); m_ball[2] = pg_mesh_sphere(1, 8, 6);
    m_bbox = pg_mesh_bevel_box(1, 1, 1, 0.22f);
    m_box = pg_mesh_box(1, 1, 1);
    m_cyl = pg_mesh_cylinder(1, 1, 14);
    m_quad = pg_mesh_quad(1, 1);

    pg3d_sky(pg_hex(0x0C1830), pg_hex(0x18305C));
    pg3d_light(pg_v3(0.45f, 0.75f, 0.55f), pg_hex(0xFFEBCB), pg_hex(0x8C98C8), pg_hex(0x54486A));

    world_build();
    world_reset();
    if ((e = SDL_getenv("PB_VIEW"))) {
        float vx = cam_x, vy = cam_y;
        if (sscanf(e, "%f,%f", &vx, &vy) == 2) { cam_x = clampf(vx, CAM_XMIN, CAM_XMAX); cam_y = clampf(vy, CAM_YMIN, CAM_YMAX); }
    }
    view_x = cam_x; view_y = cam_y;
    return 0;
}

static void shutdown(void)
{
    for (int i = 0; i < 3; i++) pg_mesh_free(m_ball[i]);
    pg_mesh_free(m_bbox); pg_mesh_free(m_box); pg_mesh_free(m_cyl); pg_mesh_free(m_quad);
    world_shutdown();
    sand_shutdown();
    pg_world_free(W);
}

/* ---------------------------------------------------------------- tray, tabs */
static float btn_cx(int i) { return 480.0f + ((float)i - 4.0f) * BTN_PITCH; }

static int hit_button(float sx, float sy)
{
    if (sy < TRAY_TOP) return -1;
    int i = (int)floorf((sx - (480.0f - 4.5f * BTN_PITCH)) / BTN_PITCH);
    return i < 0 ? 0 : i >= T_COUNT ? T_COUNT - 1 : i;
}

static int elevator_up(void) { return cam_y < (CAM_YMIN + CAM_YMAX) * 0.5f; }   /* which way the elevator tab points right now */

static int tab_visible(int t)
{
    switch (t) {
    case TAB_L: return cam_x > CAM_XMIN + 30;
    case TAB_R: return cam_x < CAM_XMAX - 30;
    default:    return 1;
    }
}

static void tab_center(int t, float *x, float *y)
{
    switch (t) {
    case TAB_L: *x = 46; *y = 215; break;
    case TAB_R: *x = 914; *y = 215; break;
    default:    *x = 480; *y = 52; break;
    }
}

static int hit_tab(float sx, float sy)
{
    for (int t = 0; t < TAB_COUNT; t++) {
        if (!tab_visible(t)) continue;
        float cx, cy; tab_center(t, &cx, &cy);
        if (fabsf(sx - cx) <= 58 && fabsf(sy - cy) <= 58) return t;
    }
    return -1;
}

static int tool_icon(int t)
{
    switch (t) {
    case T_BALL: return IC_BALL0 + sub_ball;
    case T_BLOCK: return IC_BLOCK0 + sub_block;
    case T_SAND: return IC_SAND;
    case T_DRAW: return IC_DRAW;
    case T_BALLOON: return IC_BALLOON;
    case T_GADGET: return IC_FAN + sub_gadget;
    case T_GRAB: return IC_HAND;
    case T_ERASE: return IC_ERASE;
    default: return IC_BIN;
    }
}

static void press_button(int i)
{
    press_t[i] = 12;
    if (i == T_BIN) { do_clear(); return; }
    if (i == tool) {                                    /* tap the selected tool again: next kind */
        if (i == T_BALL) sub_ball = (sub_ball + 1) % BT_COUNT;
        else if (i == T_BLOCK) sub_block = (sub_block + 1) % KB_COUNT;
        else if (i == T_GADGET) sub_gadget = (sub_gadget + 1) % GD_COUNT;
        else return;
        pg_sfx_tap(0.22f);
        return;
    }
    tool = i;
    for (int k = 0; k < PG_MAX_TOUCH; k++) fin[k].grab = NULL;
    pg_sfx_tap(0.22f);
}

/* ---------------------------------------------------------------- touch */
static void wpos(const PG_Touch *t, float *x, float *y)
{
    *x = view_x + (t->x - 480.0f);
    *y = view_y + (270.0f - t->y);
}

static PG_Body *pick_near(float x, float y, int only_balloon)
{
    static const float off[9][2] = { { 0, 0 }, { 12, 0 }, { -12, 0 }, { 0, 12 }, { 0, -12 }, { 9, 9 }, { -9, 9 }, { 9, -9 }, { -9, -9 } };
    for (int k = 0; k < 9; k++) {
        PG_Body *b = pg_world_pick(W, x + off[k][0], y + off[k][1]);
        if (b && b->alive && b->inv_mass > 0 && (!only_balloon || kind_of(b) == K_BALLOON)) return b;
    }
    return NULL;
}

static void erase_at(float x, float y)
{
    int popped = 0;
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive) continue;
        int k = kind_of(b);
        if (k == K_FIXED || k == K_GADGET || k == K_NONE) continue;
        float sz = k == K_PIECE ? b->hx : b->kind == PG_BODY_CIRCLE ? b->radius : (b->hx > b->hy ? b->hx : b->hy);
        float dx = b->x - x, dy = b->y - y;
        if (dx * dx + dy * dy > (ERASE_R + sz * 0.8f) * (ERASE_R + sz * 0.8f)) continue;
        if (k == K_BALLOON) popped = 1;
        poof(b);
        remove_body(b);
    }
    gadget_erase(x, y, ERASE_R);
    sand_erase(x, y, ERASE_R);
    if (popped) pg_sfx_pop(0.4f);
}

static void touch_play(int slot, const PG_Touch *t)
{
    Finger *f = &fin[slot];
    float x, y; wpos(t, &x, &y);
    x = clampf(x, 30, WORLD_W - 30);
    y = clampf(y, 30, WORLD_H - 30);
    int down = t->state == PG_TOUCH_DOWN, up = t->state == PG_TOUCH_UP;
    float tvx = t->vx, tvy = -t->vy;
    float degrade = frame_slow() ? 2.0f : 1.0f;
    if (f->cd > 0) f->cd--;
    /* world velocity of the finger (it includes the view gliding under it) */
    if (down) { f->wvx = f->wvy = 0; }
    else { f->wvx = lerpf(f->wvx, (x - f->wx) / PG_DT, 0.4f); f->wvy = lerpf(f->wvy, (y - f->wy) / PG_DT, 0.4f); }
    f->wx = x; f->wy = y;

    switch (tool) {
    case T_BALL:
        if (!up && (down || f->cd == 0)) {
            spawn_ball(x, y, clampf(tvx * 0.2f, -300, 300) + pg_rand_range(-30, 30), clampf(tvy * 0.2f, -300, 300), sub_ball, O_USER);
            f->cd = (int)((sub_ball == BT_BEACH ? 12 : 7) * degrade);
        }
        break;
    case T_BLOCK:
        if (!up && (down || f->cd == 0)) { add_block(x, y, sub_block); f->cd = (int)(14 * degrade); }
        break;
    case T_BALLOON:
        if (down) {
            PG_Body *b = pick_near(x, y, 1);
            if (b) { poof(b); remove_body(b); pg_sfx_pop(0.45f); f->cd = 10; break; }
        }
        if (!up && (down || f->cd == 0)) { if (!pick_near(x, y, 1)) spawn_balloon(x, y, O_USER); f->cd = (int)(14 * degrade); }
        break;
    case T_SAND:
        if (!up && sand_count() < SAND_CAP) {
            float cx = x / SD_CELL, cy = (SD_TOP - y) / SD_CELL;
            sand_pour(cx - 1, cy, cx + 1, cy + 1, ((int)(pg_ticks() / 110) + slot) % SD_HUES, 5);
        }
        break;
    case T_DRAW:
        if (down) { f->lx = x; f->ly = y; f->made = 0; f->hue = pg_rand_int(0, 3); }
        else if (!up) {
            float dx = x - f->lx, dy = y - f->ly;
            if (dx * dx + dy * dy >= 14 * 14) {
                float len = sqrtf(dx * dx + dy * dy), k = len > 40 ? 40 / len : 1;      /* a fast stroke is cut into pieces */
                float nx = f->lx + dx * k, ny = f->ly + dy * k;
                if (add_piece(f->lx, f->ly, nx, ny, f->hue)) f->made++;
                f->lx = nx; f->ly = ny;
            }
        } else if (f->made == 0) add_piece(x - 18, y, x + 18, y, f->hue);          /* a tap makes a little shelf */
        break;
    case T_GADGET:
        if (down) {
            int g = gadget_add(sub_gadget, x, y);
            if (g >= 0) pg_sfx_tap(0.25f);
        }
        break;
    case T_GRAB:
        if (f->grab) {
            if (!f->grab->alive || meta[bidx(f->grab)].serial != f->gser) f->grab = NULL;
            else if (up) {
                float s = frame_slow() ? 0.6f : 0.8f;
                f->grab->vx = clampf(f->wvx * s, -1000, 1000); f->grab->vy = clampf(f->wvy * s, -1000, 1000);
                f->grab = NULL;
            } else {
                meta[bidx(f->grab)].held = 1;
                pg_body_grab_step(f->grab, f->glx, f->gly, x, y, 7.0f, 0.8f, PG_DT);
                float sp = pg_body_speed(f->grab);
                if (sp > 1200) { f->grab->vx *= 1200 / sp; f->grab->vy *= 1200 / sp; }
            }
        }
        break;
    case T_ERASE:
        if (!up) erase_at(x, y);
        break;
    default: break;
    }
}

/* ---------------------------------------------------------------- camera */
static void camera_step(float pan_dx, float pan_dy, int panning, float tab_x, float tab_y)
{
    const float dt = PG_DT;
    if (panning) {
        cam_x += pan_dx; cam_y += pan_dy;
        cam_vx = lerpf(cam_vx, pan_dx / dt, 0.35f); cam_vy = lerpf(cam_vy, pan_dy / dt, 0.35f);
    } else if (tab_x != 0 || tab_y != 0) {
        cam_vx += (tab_x * 440.0f - cam_vx) * 0.06f; cam_vy += (tab_y * 380.0f - cam_vy) * 0.06f;
        cam_x += cam_vx * dt; cam_y += cam_vy * dt;
    } else {
        cam_vx *= 0.955f; cam_vy *= 0.955f;
        if (fabsf(cam_vx) < 4) cam_vx = 0;
        if (fabsf(cam_vy) < 4) cam_vy = 0;
        cam_x += cam_vx * dt; cam_y += cam_vy * dt;
    }
    cam_vx = clampf(cam_vx, -900, 900); cam_vy = clampf(cam_vy, -800, 800);
    /* soft limits: a little give past the end, then eased back */
    const float give = 70.0f;
    if (!panning) {
        if (cam_x < CAM_XMIN) { cam_x += (CAM_XMIN - cam_x) * 0.14f; cam_vx *= 0.8f; }
        if (cam_x > CAM_XMAX) { cam_x += (CAM_XMAX - cam_x) * 0.14f; cam_vx *= 0.8f; }
        if (cam_y < CAM_YMIN) { cam_y += (CAM_YMIN - cam_y) * 0.14f; cam_vy *= 0.8f; }
        if (cam_y > CAM_YMAX) { cam_y += (CAM_YMAX - cam_y) * 0.14f; cam_vy *= 0.8f; }
    }
    cam_x = clampf(cam_x, CAM_XMIN - give, CAM_XMAX + give);
    cam_y = clampf(cam_y, CAM_YMIN - give, CAM_YMAX + give);
}

/* ---------------------------------------------------------------- update */
static void update(void)
{
    const PG_Touch *t = pg_touches();
    float tm = pg_time();
    int any = 0, panning = 0;
    float pan_dx = 0, pan_dy = 0, tab_x = 0, tab_y = 0;
    for (int i = 0; i < MAXB; i++) meta[i].held = 0;
    for (int i = 0; i < TAB_COUNT; i++) if (tab_press[i] > 0) tab_press[i]--;

    /* pass 1: what did each finger land on? panning and tabs move the view */
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        Finger *f = &fin[i];
        if (t[i].state == PG_TOUCH_NONE) { f->mode = F_NONE; continue; }
        any = 1;
        if (t[i].state == PG_TOUCH_DOWN) {
            f->mode = F_TOOL; f->grab = NULL; f->cd = 0; f->made = 0;
            float x, y; wpos(&t[i], &x, &y);
            int b = hit_button(t[i].x, t[i].y), tb = b >= 0 ? -1 : hit_tab(t[i].x, t[i].y);
            if (b >= 0) { f->mode = F_TRAY; press_button(b); }
            else if (tb >= 0) { f->mode = F_TAB; f->tab = tb; f->tdir = elevator_up() ? 1 : -1; }
            else {
                int tr = world_trigger_at(x, y);
                if (tr >= 0) { f->mode = F_TRIG; world_trigger_fire(tr); }
                else if (tool == T_GRAB) {
                    PG_Body *g = pick_near(x, y, 0);
                    if (g && kind_of(g) != K_PIECE && kind_of(g) != K_FIXED && kind_of(g) != K_GADGET) {
                        f->grab = g; f->gser = meta[bidx(g)].serial; pg_body_world_to_local(g, x, y, &f->glx, &f->gly);
                    } else f->mode = F_PAN;
                }
            }
        }
        if (f->mode == F_TAB && t[i].state != PG_TOUCH_UP) {
            tab_press[f->tab] = 3;
            if (f->tab == TAB_L) tab_x -= 1; else if (f->tab == TAB_R) tab_x += 1;
            else tab_y += (float)f->tdir;                  /* the direction is locked when the finger lands */
        }
        if (f->mode == F_PAN && !panning && t[i].state != PG_TOUCH_UP) {
            panning = 1;
            pan_dx = t[i].px - t[i].x;                 /* the world follows the finger */
            pan_dy = t[i].y - t[i].py;
            if (t[i].state == PG_TOUCH_DOWN) { pan_dx = pan_dy = 0; }
        }
    }
    tab_x = clampf(tab_x, -1, 1); tab_y = clampf(tab_y, -1, 1);
    if ((tab_x < 0 && cam_x <= CAM_XMIN) || (tab_x > 0 && cam_x >= CAM_XMAX)) tab_x = 0;     /* stop at the ends */
    if ((tab_y < 0 && cam_y <= CAM_YMIN) || (tab_y > 0 && cam_y >= CAM_YMAX)) tab_y = 0;
    camera_step(pan_dx, pan_dy, panning, tab_x, tab_y);
    if (stat_on && SDL_getenv("PB_CAM") && ((int)(tm * 60.0f + 0.5f) % 20) == 0) pg_log("PB_CAM tick=%d cam=%.0f,%.0f", (int)(tm * 60.0f + 0.5f), cam_x, cam_y);
    {   /* the view, with a small gentle sway: touches and drawing both use exactly this */
        view_x = cam_x + sinf(tm * 0.31f) * 5.0f; view_y = cam_y + sinf(tm * 0.23f) * 2.5f;
    }

    /* pass 2: tools */
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        Finger *f = &fin[i];
        if (t[i].state == PG_TOUCH_NONE) continue;
        if (f->mode == F_TOOL) touch_play(i, &t[i]);
        else if (f->mode == F_PAN && tool == T_GRAB) { /* nothing: the hand pans on empty space */ }
        if (t[i].state == PG_TOUCH_UP) f->mode = F_NONE;
    }
    idle_ticks = any ? 0 : idle_ticks + 1;

    /* the room and everything in it */
    for (int i = 0; i < pg_world_capacity(W); i++) {                 /* balloons float and lift whatever they touch */
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive || kind_of(b) != K_BALLOON) continue;
        float m = 1.0f / b->inv_mass;
        pg_body_apply_force(b, sinf(tm * 1.1f + (float)i) * m * 90.0f, m * (900.0f + 650.0f));
        if (b->vy > 240) b->vy = 240;
    }
    world_pre_step();
    pg_world_step(W, PG_DT);
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive || b->inv_mass == 0) continue;
        int k = kind_of(b);
        if (b->y < -90 || b->y > WORLD_H + 90 || b->x < -60 || b->x > WORLD_W + 60) {         /* nothing leaves the room */
            if (meta[i].origin == O_MACHINE) { pg_world_remove(W, b); continue; }
            b->x = clampf(b->x, 80, WORLD_W - 80); b->y = clampf(b->y, 200, WORLD_H - 80); b->vx = b->vy = 0;
        }
        if (k == K_BALLOON && meta[i].origin == O_MACHINE && (int)pg_ticks() - meta[i].birth > 1500) { poof(b); pg_world_remove(W, b); continue; }
        if (k == K_BALL && meta[i].origin == O_MACHINE) {                                    /* a ball stuck for 15 s goes back to the pipes */
            float sp = pg_body_speed(b);
            meta[i].still = sp < 10.0f ? meta[i].still + 1 : 0;
            if (meta[i].still > 900 && !meta[i].held) { stuck_removed++; poof(b); pg_world_remove(W, b); continue; }
        }
        if (k == K_BLOCK && meta[i].type == KB_CAR) meta[i].roll += (b->vx * b->c + b->vy * b->s) * PG_DT / 11.0f;
    }
    enforce_caps();
    sand_step();
    if (sand_count() > SAND_CAP) sand_trim(30);
    for (int i = 0; i < MAX_SPARK; i++) {
        Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        s->vy -= 420 * PG_DT; s->x += s->vx * PG_DT; s->y += s->vy * PG_DT; s->life -= PG_DT;
    }
    for (int i = 0; i < T_COUNT; i++) if (press_t[i] > 0) press_t[i]--;

    if (stat_on && pg_ticks() % 1000 == 999) {
        int dynn = 0;
        for (int i = 0; i < pg_world_capacity(W); i++) { const PG_Body *b = pg_world_body(W, i); if (b->alive && b->inv_mass > 0) dynn++; }
        int zc[6] = { 0 };
        for (int i = 0; i < pg_world_capacity(W); i++) {
            const PG_Body *b = pg_world_body(W, i);
            if (b->alive && kind_of(b) == K_BALL && meta[i].origin == O_MACHINE) zc[(b->y >= 450 ? 0 : 3) + (int)clampf(floorf(b->x / 960.0f), 0, 2)]++;
        }
        pg_log("PB_STAT zones(upper A B C | lower A B C)=%d %d %d | %d %d %d stuck_removed=%d", zc[0], zc[1], zc[2], zc[3], zc[4], zc[5], stuck_removed);
        pg_log("PB_STAT tick=%llu bodies=%d dynamic=%d machine_balls=%d user_balls=%d blocks=%d balloons=%d pieces=%d lift_passes_per_1000=%d sand=%d",
               (unsigned long long)pg_ticks() + 1, pg_world_count(W), dynn, count_of(K_BALL, O_MACHINE), count_of(K_BALL, O_USER),
               count_of(K_BLOCK, O_USER), count_of(K_BALLOON, O_USER) + count_of(K_BALLOON, O_MACHINE), count_of(K_PIECE, O_USER),
               world_lift_passes() - stat_lift0, sand_count());
        stat_lift0 = world_lift_passes();
    }
}

/* ---------------------------------------------------------------- render */
static void draw_tray(float tm)
{
    float x, y;
    const float zt = 30.0f, st = (view_d - zt) / view_d;
    scr_to_world(480, 486, zt, &x, &y);
    PG_M4 m = pg_m4_trs2(x, y, zt, 0, 490 * st, 56 * st, 14 * st);
    pg3d_mesh(m_bbox, t_tray, &m, pg_rgb(255, 255, 255), 0);
    for (int i = 0; i < T_COUNT; i++) {
        float lift = 0, k = 0.55f;
        int sel = i == tool;
        if (sel) { lift = 8; k = 1.0f; }
        if (press_t[i] > 0) lift -= 4;
        PG_Color c = col_of(tool_col[i]);
        c = pg_rgb((uint8_t)(c.r * k), (uint8_t)(c.g * k), (uint8_t)(c.b * k));
        const float zb = 40.0f, s = (view_d - zb) / view_d;
        float bx, by; scr_to_world(btn_cx(i), BTN_CY, zb + lift, &bx, &by);
        float s2 = (view_d - zb - lift) / view_d;
        m = pg_m4_trs2(bx, by, zb + lift, 0, 48 * s2, 47 * s2, 14 * s2);
        pg3d_mesh(m_bbox, t_slab, &m, c, 0);
        m = pg_m4_trs2(bx, by, zb + lift + 15, 0, 36 * s2, 36 * s2, 1);
        pg3d_mesh(m_quad, art_icon(tool_icon(i)), &m, sel ? pg_rgb(255, 255, 255) : pg_rgb(215, 215, 225), PG3D_UNLIT);
        if (sel) {
            float pul = 0.65f + 0.2f * sinf(tm * 4);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(bx, by, zb + 8), 190 * s, 190 * s, 0, pg_alpha(col_of(tool_col[i]), pul * 0.5f), PG3D_ADDITIVE);
        }
        (void)s;
    }
}

static void draw_bodies(float tm, int lod)
{
    int tick = (int)pg_ticks();
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive) continue;
        int k = kind_of(b);
        if (k == K_FIXED || k == K_GADGET || k == K_NONE || !near_view(b->x, b->y, 90)) continue;
        int v = meta[i].var;
        float age = (float)(tick - meta[i].birth);
        float pop = age < 14 ? 1.0f + 0.22f * sinf(age / 14.0f * PG_PI) * (1.0f - age / 14.0f) - 0.3f * (1.0f - age / 14.0f) * (1.0f - age / 14.0f) : 1.0f;
        if (k == K_BALL) {
            float r = b->radius * pop;
            PG_M4 m = pg_m4_trs2(b->x, b->y, 0, b->angle, r, r, r);
            pg3d_mesh(m_ball[lod], t_ball[v % 6], &m, pg_rgb(255, 255, 255), 0);
            pg3d_shine(pg_v3(b->x, b->y, 0), r, meta[i].type == BT_STEEL ? 0.8f : 0.55f);
        } else if (k == K_BLOCK) {
            int ty = meta[i].type;
            if (ty == KB_WHEEL) {
                float r = b->radius * pop;
                PG_M4 m = pg_m4_mul(pg_m4_trs2(b->x, b->y, 0, b->angle, 1, 1, 1), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(r, 17, r)));
                pg3d_mesh(m_cyl, t_block[2], &m, pg_rgb(255, 255, 255), 0);
            } else if (ty == KB_CAR) {
                PG_M4 m = pg_m4_trs2(b->x, b->y + 2 * pop, 0, b->angle, b->hx * pop, b->hy * pop, 15);
                pg3d_mesh(m_bbox, t_block[3], &m, pg_rgb(255, 255, 255), 0);
                for (int sd = -1; sd <= 1; sd += 2) {
                    float lx = 23.0f * (float)sd * pop, ly = -13.0f * pop;
                    float wx = b->x + b->c * lx - b->s * ly, wy = b->y + b->s * lx + b->c * ly;
                    PG_M4 wm = pg_m4_mul(pg_m4_trs2(wx, wy, 0, meta[i].roll, 1, 1, 1), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(11 * pop, 21, 11 * pop)));
                    pg3d_mesh(m_cyl, t_block[2], &wm, pg_rgb(255, 255, 255), 0);
                }
            } else {
                float hz = clampf((b->hx < b->hy ? b->hx : b->hy) * 0.9f + 6.0f, 14, 26);
                PG_M4 m = pg_m4_trs2(b->x, b->y, 0, b->angle, b->hx * pop, b->hy * pop, hz);
                pg3d_mesh(m_bbox, t_block[ty == KB_DOMINO ? 1 : 0], &m, pg_rgb(255, 255, 255), 0);
            }
        } else if (k == K_BALLOON) {
            float r = b->radius * pop;
            PG_M4 m = pg_m4_trs2(b->x, b->y, 0, b->angle * 0.2f, r, r * 1.16f, r);
            pg3d_mesh(m_ball[lod], t_balloon, &m, col_of(balloon_col[v % 6]), 0);
            pg3d_shine(pg_v3(b->x - r * 0.1f, b->y + r * 0.2f, 0), r * 0.9f, 0.8f);
            float sx = b->x, sy = b->y - r * 1.16f, px = sx, py = sy;       /* a curly string */
            for (int s = 1; s <= 4; s++) {
                float nx = sx + sinf(tm * 2.0f + (float)s * 1.3f + (float)i) * 5.0f * (float)s * 0.6f, ny = sy - 9.0f * (float)s;
                PG_Vertex a = { px - 1.2f, py, 0, 0, 0, 1, 0, 0, pg_rgb(225, 232, 245) }, bb = { px + 1.2f, py, 0, 0, 0, 1, 1, 0, pg_rgb(225, 232, 245) };
                PG_Vertex c = { nx + 1.2f, ny, 0, 0, 0, 1, 1, 1, pg_rgb(200, 208, 225) }, d = { nx - 1.2f, ny, 0, 0, 0, 1, 0, 1, pg_rgb(200, 208, 225) };
                pg3d_tri(pg3d_white(), &a, &bb, &c, PG3D_UNLIT | PG3D_TWOSIDED);
                pg3d_tri(pg3d_white(), &a, &c, &d, PG3D_UNLIT | PG3D_TWOSIDED);
                px = nx; py = ny;
            }
        } else if (k == K_PIECE) {
            PG_M4 m = pg_m4_trs2(b->x, b->y, 0, b->angle, b->hx, b->hy, 16);
            pg3d_mesh(m_box, t_ramp, &m, col_of(ramp_col[v & 3]), 0);
        }
    }
}

static void draw_hud(SDL_Renderer *r, float tm)
{
    /* arrow tabs: big translucent plates with a chevron, only where there is more room to go */
    for (int t = 0; t < TAB_COUNT; t++) {
        if (!tab_visible(t)) continue;
        float cx, cy; tab_center(t, &cx, &cy);
        float ang = t == TAB_L ? PG_PI : t == TAB_R ? 0 : elevator_up() ? -PG_PI * 0.5f : PG_PI * 0.5f;
        float pr = tab_press[t] > 0 ? 1.0f : 0.0f, pul = 0.5f + 0.5f * sinf(tm * 2.6f + (float)t);
        pg_disc(r, cx, cy, 41, pg_rgba(8, 16, 36, (uint8_t)(120 + 70 * pr)));
        pg_ring(r, cx, cy, 39, 4, pg_rgba(120, 220, 255, (uint8_t)(150 + 80 * pr + 25 * pul)));
        float ca = cosf(ang), sa = sinf(ang);
        float px[3] = { -8, 11, -8 }, py[3] = { -18, 0, 18 };      /* chevron pointing along `ang` (screen y is down) */
        float qx[3], qy[3];
        for (int k = 0; k < 3; k++) { qx[k] = cx + px[k] * ca - py[k] * sa; qy[k] = cy + px[k] * sa + py[k] * ca; }
        pg_line(r, qx[0], qy[0], qx[1], qy[1], 10, pg_rgb(255, 255, 255));
        pg_line(r, qx[1], qy[1], qx[2], qy[2], 10, pg_rgb(255, 255, 255));
    }
    world_minimap(r, 116, 14, 150, 58);
    /* little dots under the tools that have several kinds: the lit one is selected */
    for (int i = 0; i < T_COUNT; i++) {
        int n = i == T_BALL ? BT_COUNT : i == T_BLOCK ? KB_COUNT : i == T_GADGET ? GD_COUNT : 0;
        int cur = i == T_BALL ? sub_ball : i == T_BLOCK ? sub_block : sub_gadget;
        for (int k = 0; k < n; k++) pg_disc(r, btn_cx(i) + ((float)k - (float)(n - 1) * 0.5f) * 9.0f, 528, 2.6f, k == cur ? pg_rgb(255, 255, 255) : pg_rgba(255, 255, 255, 90));
    }
}

static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    PG_Camera cam = pg3d_camera_2d_fov(40);
    view_d = cam.eye.z - cam.target.z;
    cam.eye.x += view_x; cam.target.x += view_x; cam.eye.y += view_y; cam.target.y += view_y;
    pg3d_begin(&cam);

    if (check_on) {                    /* my screen<->world formula against the SDK's picking */
        PG_V3 p;
        for (int k = 0; k < 4; k++) {
            float sx = 100 + 250.0f * (float)k, sy = 60 + 100.0f * (float)k;
            if (pg3d_plane_z(sx, sy, 0, &p)) {
                float wx = view_x + (sx - 480.0f), wy = view_y + (270.0f - sy);
                float e = fmaxf(fabsf(p.x - wx), fabsf(p.y - wy));
                if (e > check_err) check_err = e;
            }
        }
        if (pg_ticks() % 300 == 299) pg_log("PB_CHECK max mapping error vs pg3d_plane_z: %.4f px (view %.1f,%.1f)", check_err, view_x, view_y);
    }

    /* ---- batch 1: the room, soft shadows (everything that must sit behind the sand) */
    world_draw_back(tm);
    int nvis = 0;
    for (int i = 0; i < pg_world_capacity(W); i++) {
        const PG_Body *b = pg_world_body(W, i);
        if (!b->alive) continue;
        int k = kind_of(b);
        if (k != K_BALL && k != K_BLOCK && k != K_BALLOON) continue;
        if (!near_view(b->x, b->y, 90)) continue;
        if (k != K_BLOCK) nvis++;
        float sz = b->kind == PG_BODY_CIRCLE ? b->radius : (b->hx > b->hy ? b->hx : b->hy);
        float fl = b->y > DECK_TOP - 5 ? DECK_TOP : 0.0f;
        float h = clampf(1.0f - (b->y - fl) / 300.0f, 0.0f, 1.0f);
        pg3d_blob_shadow(b->x, fl + 1, 0, sz * 1.5f, (k == K_BALLOON ? 0.3f : 0.55f) * h);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_SHADOW), pg_v3(b->x + 16, b->y - 14, WALL_Z + 60), sz * 3.0f, sz * 3.0f, 0, pg_rgba(255, 255, 255, 110), PG3D_BG);
    }
    pg3d_flush(r);

    /* ---- the sand: a 2D texture pinned to the z=0 plane */
    {
        float ox, oy; world_to_scr(0, SD_TOP, &ox, &oy);
        sand_draw(r, ox, oy);
    }

    /* ---- batch 2: machines, toys, sparks, glows, tray */
    int lod = nvis <= 14 ? 0 : nvis <= 28 ? 1 : 2;
    world_draw_front(tm, lod);
    draw_bodies(tm, lod);
    for (int i = 0; i < MAX_SPARK; i++) {
        const Spark *s = &sparks[i];
        if (s->life <= 0 || !near_view(s->x, s->y, 40)) continue;
        float k = clampf(s->life / s->max * 1.6f, 0, 1);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(s->x, s->y, 40), s->size * k, s->size * k, s->life * 5, pg_alpha(s->c, k), PG3D_ADDITIVE);
    }
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state == PG_TOUCH_NONE || t[i].state == PG_TOUCH_UP || fin[i].mode != F_TOOL) continue;
        float x, y; wpos(&t[i], &x, &y);
        float sz = tool == T_ERASE ? ERASE_R * 2.6f : 70;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y, 60), sz, sz, 0, pg_alpha(col_of(tool_col[tool]), 0.55f), PG3D_ADDITIVE);
    }
    float ct = (float)((int)pg_ticks() - clear_t) / 60.0f;       /* bin: a ring of light sweeps outwards (slow, never a flash) */
    if (ct >= 0 && ct < 0.8f)
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(view_x, view_y, 50), 400 + ct * 1500, 400 + ct * 1500, 0, pg_alpha(pg_rgb(255, 220, 160), (0.8f - ct) * 0.5f), PG3D_ADDITIVE);
    /* an inviting pointing hand at the trigger machine nearest to the view, when nobody is touching */
    if (idle_ticks > 90) {
        float tx, ty;
        if (world_trigger_near(view_x, view_y, &tx, &ty) >= 0 && near_view(tx, ty, -40)) {
            float a = clampf((float)(idle_ticks - 90) / 40.0f, 0, 1), bob = sinf(tm * 4.0f) * 12.0f;
            pg3d_sprite(art_icon(IC_HAND), pg_v3(tx + 10, ty - 62 + bob, 70), 92, 92, 0.25f, pg_alpha(pg_rgb(255, 255, 255), a), PG3D_UNLIT);
        }
    }
    draw_tray(tm);
    pg3d_end(r);
    draw_hud(r, tm);
}

static const PG_Game game = { "playbox", "Playbox", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
