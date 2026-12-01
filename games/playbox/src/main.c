/* Playbox - one big physics sandbox: balls, blocks, sand, drawn ramps, balloons, a hand and an eraser.
 * A workshop / lab scene in 3D; physics lives in the z=0 plane (pg_phys), sand is a grid automaton
 * drawn between the back wall and the toys. Fingers do what the selected tool says. */
#include "pg3d.h"
#include "pg_phys.h"
#include "art.h"
#include "sand.h"

#define FLOOR_Y   (-170.0f)
#define TOP_Y     270.0f
#define HALF_W    480.0f
#define WALL_Z    (-300.0f)
#define MAXB      PG_PHYS_MAX_BODIES

enum { K_NONE = 0, K_WALL, K_BALL, K_BLOCK, K_BALLOON, K_PIECE };
enum { T_BALL, T_BLOCK, T_SAND, T_DRAW, T_BALLOON, T_GRAB, T_ERASE, T_COUNT };
#define N_BTN (T_COUNT + 1)           /* the last button is CLEAR */
#define BTN_CLEAR T_COUNT

#define CAP_BALL    36
#define CAP_BLOCK   30
#define CAP_BALLOON 14
#define CAP_PIECE   100
#define SAND_CAP    9000
#define MAX_SPARK   140
#define ERASE_R     34.0f

typedef struct { float x, y, vx, vy, life, max, size; PG_Color c; } Spark;
typedef struct {
    int in_tray, active;
    PG_Body *grab; uint32_t grab_serial; float glx, gly;
    float lx, ly; int cd, made;
    int hue;
} Finger;

static PG_World *W;
static uint32_t serial_of[MAXB];
static int birth[MAXB];
static uint32_t next_serial = 1;
static Finger fin[PG_MAX_TOUCH];
static Spark sparks[MAX_SPARK];
static int tool = T_BALL;
static int press_t[N_BTN];
static int idle_ticks, last_sfx, clear_t = -1000, drop_cd;
static float cam_dx, cam_dy;

/* Fans on every wall. Tap one to switch it on or off; a running fan blows balls, blocks and balloons along its beam. */
typedef struct { float x, y, dx, dy; int on; float spin, kick; } Fan;
#define N_FAN 8
#define FAN_RANGE 560.0f
#define FAN_HALF  78.0f
#define FAN_HIT   50.0f
static Fan fans[N_FAN] = {
    { -446, 160, 1, 0, 0, 0, 0 }, { -446, 0, 1, 0, 0, 0, 0 },
    {  446, 160, -1, 0, 0, 0, 0 }, {  446, 0, -1, 0, 0, 0, 0 },
    { -230, 244, 0, -1, 0, 0, 0 }, {  230, 244, 0, -1, 0, 0, 0 },
    { -300, FLOOR_Y + 12, 0, 1, 0, 0, 0 }, { 300, FLOOR_Y + 12, 0, 1, 0, 0, 0 },
};

static int fan_at(float x, float y)
{
    for (int i = 0; i < N_FAN; i++) if (hypotf(x - fans[i].x, y - fans[i].y) < FAN_HIT) return i;
    return -1;
}

static void fans_step(void)
{
    for (int i = 0; i < N_FAN; i++) {
        Fan *f = &fans[i];
        f->kick *= 0.9f;
        f->spin += f->on ? 0.45f : 0.012f;
        if (!f->on) continue;
        for (int k = 0; k < pg_world_capacity(W); k++) {
            PG_Body *b = pg_world_body(W, k);
            if (!b->alive || b->inv_mass == 0) continue;
            float rx = b->x - f->x, ry = b->y - f->y;
            float along = rx * f->dx + ry * f->dy, side = fabsf(rx * f->dy - ry * f->dx);
            if (along < 0 || along > FAN_RANGE || side > FAN_HALF) continue;
            float k2 = (1.0f - along / FAN_RANGE) * (1.0f - 0.5f * side / FAN_HALF) / b->inv_mass;
            pg_body_apply_force(b, f->dx * 2600.0f * k2, f->dy * 2600.0f * k2);
        }
    }
}

static PG_Tex t_wall, t_fan, t_floor, t_tray, t_slab, t_ramp, t_balloon, t_ball[5], t_block[4], t_icon[N_BTN];
static PG_Mesh *m_ball[3], *m_block, *m_box, *m_btn, *m_icon, *m_tray, *m_post, *m_wall, *m_floor, *m_pipe, *m_fan;

static const uint32_t tool_col[N_BTN] = { 0xE8483C, 0xE89A2C, 0xF0C020, 0x24C0E8, 0xE84CA8, 0x48D060, 0x9A6CF0, 0xE8303C };
static const uint32_t ramp_col[4] = { 0xFF9A30, 0x30D0FF, 0xA0E848, 0xFF58B8 };
static const uint32_t balloon_col[6] = { 0xE83C4C, 0x3C8CF4, 0xF2B01C, 0x2CC878, 0xE450C0, 0x28C8D8 };

#ifdef PB_FAKE_MS
static float frame_ms(void) { return 1.0f; }      /* test builds: ignore the (slow) software rasteriser */
#else
static float frame_ms(void) { return pg_frame_ms(); }
#endif
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float btn_cx(int i) { return i == BTN_CLEAR ? 870.0f - 480.0f : 70.0f + 106.0f * (float)i - 480.0f; }
#define BTN_Y (-220.0f)

/* ---------------------------------------------------------------- bodies */
static int bidx(const PG_Body *b) { return (int)(b - pg_world_body(W, 0)); }
static int kind_of(const PG_Body *b) { return b->tag & 15; }
static int var_of(const PG_Body *b) { return b->tag >> 4; }

static PG_Body *reg(PG_Body *b, int kind, int variant)
{
    if (!b) return NULL;
    b->tag = kind | (variant << 4);
    int i = bidx(b);
    serial_of[i] = next_serial++;
    birth[i] = (int)pg_ticks();
    return b;
}

static void add_walls(void)
{
    PG_Body *b;
    b = reg(pg_world_add_box(W, 0, FLOOR_Y - 60, 800, 60, 0, 0), K_WALL, 0); if (b) { b->friction = 0.7f; b->restitution = 0.3f; }
    b = reg(pg_world_add_box(W, 0, TOP_Y + 60, 800, 60, 0, 0), K_WALL, 0); if (b) b->restitution = 0.2f;
    b = reg(pg_world_add_box(W, -HALF_W - 60, 0, 60, 600, 0, 0), K_WALL, 0); if (b) b->restitution = 0.3f;
    b = reg(pg_world_add_box(W, HALF_W + 60, 0, 60, 600, 0, 0), K_WALL, 0); if (b) b->restitution = 0.3f;
}

static void spark_burst(float x, float y, int n, PG_Color c, float speed)
{
    for (int k = 0, i = 0; k < n && i < MAX_SPARK; i++) {
        if (sparks[i].life > 0) continue;
        float a = pg_rand_range(0, PG_TAU), s = pg_rand_range(speed * 0.3f, speed);
        sparks[i] = (Spark){ x, y, cosf(a) * s, sinf(a) * s + 60, 0, 0, pg_rand_range(14, 26), c };
        sparks[i].life = sparks[i].max = pg_rand_range(0.45f, 0.9f);
        k++;
    }
}

static PG_Color col_of(uint32_t rgb) { return pg_hex(rgb); }

static void sfx_gate(int ticks_min) { (void)ticks_min; }

static PG_Body *add_ball(float x, float y, float vx, float vy)
{
    float r = pg_rand_range(13, 24);
    PG_Body *b = reg(pg_world_add_circle(W, x, y, r, 0.5f), K_BALL, pg_rand_int(0, 4));
    if (!b) return NULL;
    b->restitution = 0.5f; b->friction = 0.4f; b->vx = vx; b->vy = vy; b->w = pg_rand_range(-3, 3);
    return b;
}

static PG_Body *add_block(float x, float y)
{
    float hx, hy, d = pg_randf();
    if (d < 0.5f) hx = hy = pg_rand_range(16, 28);
    else if (d < 0.8f) { hx = pg_rand_range(30, 44); hy = pg_rand_range(10, 14); }
    else { hx = pg_rand_range(10, 14); hy = pg_rand_range(28, 40); }
    PG_Body *b = reg(pg_world_add_box(W, x, y, hx, hy, pg_rand_range(-0.2f, 0.2f), 0.7f), K_BLOCK, pg_rand_int(0, 3));
    if (!b) return NULL;
    b->restitution = 0.1f; b->friction = 0.7f;
    return b;
}

static PG_Body *add_balloon(float x, float y)
{
    float r = pg_rand_range(22, 28);
    PG_Body *b = reg(pg_world_add_circle(W, x, y, r, 0.6f), K_BALLOON, pg_rand_int(0, 5));
    if (!b) return NULL;
    b->restitution = 0.5f; b->friction = 0.2f; b->lin_damp = 0.8f; b->vy = 60;
    return b;
}

static PG_Body *add_piece(float ax, float ay, float bx, float by, int hue)
{
    float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
    if (len < 1.0f) return NULL;
    float ang = atan2f(dy, dx), hx = len * 0.5f + 3.0f, hy = 6.0f, cx = (ax + bx) * 0.5f, cy = (ay + by) * 0.5f;
    PG_Body *b = reg(pg_world_add_box(W, cx, cy, hx, hy, ang, 0), K_PIECE, hue);
    if (!b) return NULL;
    b->friction = 0.6f; b->restitution = 0.2f;
    sand_stamp_box(cx, cy, hx, hy, ang, 1);
    return b;
}

static void remove_body(PG_Body *b)
{
    int k = kind_of(b);
    float x = b->x, y = b->y;
    if (k == K_PIECE) {
        sand_stamp_box(x, y, b->hx, b->hy, b->angle, 0);
        float hx = b->hx;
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
    spark_burst(b->x, b->y, 5 + (int)(r * 0.15f), kind_of(b) == K_BALLOON ? col_of(balloon_col[var_of(b) % 6]) : pg_rgb(150, 200, 255), 200);
}

static void evict_oldest(int kind)
{
    PG_Body *best = NULL; uint32_t bs = 0xFFFFFFFFu;
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive || kind_of(b) != kind) continue;
        if (serial_of[i] < bs) { bs = serial_of[i]; best = b; }
    }
    if (!best) return;
    poof(best);
    remove_body(best);
}

static void enforce_caps(void)
{
    int n[6] = { 0 };
    for (int i = 0; i < pg_world_capacity(W); i++) { const PG_Body *b = pg_world_body(W, i); if (b->alive) n[kind_of(b)]++; }
    float s = frame_ms() > 12.0f ? 0.6f : 1.0f;        /* degrade gracefully on a struggling device */
    for (; n[K_BALL] > (int)(CAP_BALL * s); n[K_BALL]--) evict_oldest(K_BALL);
    for (; n[K_BLOCK] > (int)(CAP_BLOCK * s); n[K_BLOCK]--) evict_oldest(K_BLOCK);
    for (; n[K_BALLOON] > (int)(CAP_BALLOON * s); n[K_BALLOON]--) evict_oldest(K_BALLOON);
    for (; n[K_PIECE] > (int)(CAP_PIECE * s); n[K_PIECE]--) evict_oldest(K_PIECE);
}

static void do_clear(void)
{
    pg_world_clear(W);
    add_walls();
    sand_clear();
    for (int i = 0; i < PG_MAX_TOUCH; i++) { fin[i].grab = NULL; fin[i].made = 0; }
    for (int i = 0; i < N_FAN; i++) fans[i].on = 0;
    memset(sparks, 0, sizeof sparks);
    memset(serial_of, 0, sizeof serial_of);
    clear_t = (int)pg_ticks();
    for (int i = 0; i < 24; i++) spark_burst(pg_rand_range(-440, 440), pg_rand_range(-120, 220), 1, pg_hsv(pg_rand_range(0, 360), 0.5f, 1), 50);
    pg_sfx_whoosh(0.45f);
}

/* ---------------------------------------------------------------- contacts */
static void on_contact(PG_Body *a, PG_Body *b, float speed, float x, float y, void *ud)
{
    (void)x; (void)y; (void)ud;
    int ka = kind_of(a), kb = kind_of(b);
    if (speed < 170.0f || (ka == K_BALLOON && kb == K_BALLOON)) return;
    int now = (int)pg_ticks();
    if (now - last_sfx < 4) return;
    last_sfx = now;
    float vol = clampf(0.10f + speed / 1500.0f, 0.10f, 0.5f);
    if (ka == K_BLOCK || kb == K_BLOCK) pg_sfx_thud(vol);
    else if (ka == K_BALLOON || kb == K_BALLOON) pg_sfx_boing(vol * 0.5f, 1.5f);
    else pg_sfx_tap(vol);
}

/* ---------------------------------------------------------------- init */
static PG_Mesh *tile_wall(void)
{
    enum { NX = 8, NY = 4 };
    PG_Vertex v[NX * NY * 4]; uint16_t idx[NX * NY * 6];
    float tw = 190, th = 215, x0 = -760, y0 = -400;
    for (int j = 0; j < NY; j++)
        for (int i = 0; i < NX; i++) {
            int q = j * NX + i;
            float shade = 0.80f + 0.2f * (float)((i * 5 + j * 3) % 4) / 3.0f;
            float vign = clampf(1.15f - 0.22f * (float)j - 0.04f * fabsf((float)i - 3.5f), 0.35f, 1.0f);
            uint8_t k = (uint8_t)(255.0f * shade * vign);
            for (int c = 0; c < 4; c++) {
                int cx = c & 1, cy = c >> 1;
                v[q * 4 + c] = (PG_Vertex){ x0 + (float)(i + cx) * tw, y0 + (float)(j + cy) * th, 0, 0, 0, 1, (float)cx, (float)(1 - cy), pg_rgb(k, k, k) };
            }
            static const uint16_t qi[6] = { 0, 1, 3, 0, 3, 2 };
            for (int t = 0; t < 6; t++) idx[q * 6 + t] = (uint16_t)(q * 4 + qi[t]);
        }
    return pg_mesh_build(v, NX * NY * 4, idx, NX * NY * 6);
}

static PG_Mesh *tile_floor(void)
{
    enum { NX = 14, NZ = 4 };
    PG_Vertex v[NX * NZ * 4]; uint16_t idx[NX * NZ * 6];
    float tw = 100, td = 85, x0 = -700, z0 = WALL_Z;
    for (int j = 0; j < NZ; j++)
        for (int i = 0; i < NX; i++) {
            int q = j * NX + i;
            uint8_t k = (uint8_t)(150 + 105 * j / (NZ - 1));     /* darker at the back wall: depth */
            for (int c = 0; c < 4; c++) {
                int cx = c & 1, cz = c >> 1;
                v[q * 4 + c] = (PG_Vertex){ x0 + (float)(i + cx) * tw, 0, z0 + (float)(j + cz) * td, 0, 1, 0, (float)cx, (float)cz, pg_rgb(k, k, k) };
            }
            static const uint16_t qi[6] = { 0, 2, 3, 0, 3, 1 };
            for (int t = 0; t < 6; t++) idx[q * 6 + t] = (uint16_t)(q * 4 + qi[t]);
        }
    return pg_mesh_build(v, NX * NZ * 4, idx, NX * NZ * 6);
}

static void build_start(void)
{
    /* two ramps, a small tower and a few balls: the sandbox is alive from the first second */
    for (int i = 0; i < 12; i++) {
        float x0 = -330 + i * 22.0f, y0 = 120 - i * 14.0f;
        add_piece(x0, y0, x0 + 22, y0 - 14, 1);
    }
    for (int i = 0; i < 10; i++) {
        float x0 = 330 - i * 22.0f, y0 = 20 - i * 12.0f;
        add_piece(x0, y0, x0 - 22, y0 - 12, 0);
    }
    for (int i = 0; i < 4; i++) { PG_Body *b = add_block(150, FLOOR_Y + 30 + i * 60.0f); if (b) { b->angle = 0; } }
    add_block(190, FLOOR_Y + 14);
    add_ball(-340, 190, 40, 0); add_ball(-300, 230, 20, 0); add_ball(300, 130, -20, 0);
}

static int init(SDL_Renderer *r)
{
    (void)r;
    W = pg_world_new(0, -900);
    if (!W) pg_fatal("physics world");
    pg_world_set_contact_fn(W, on_contact, NULL);
    sand_init(r, pg_rand());

    t_wall = art_wall(); t_fan = art_fan(); t_floor = art_floor(); t_tray = art_tray(); t_slab = art_slab();
    t_ramp = art_ramp(); t_balloon = art_balloon();
    for (int i = 0; i < 5; i++) t_ball[i] = art_ball(i);
    for (int i = 0; i < 4; i++) t_block[i] = art_block(i);
    for (int i = 0; i < N_BTN; i++) t_icon[i] = art_icon(i);

    m_ball[0] = pg_mesh_sphere(1, 16, 10); m_ball[1] = pg_mesh_sphere(1, 12, 8); m_ball[2] = pg_mesh_sphere(1, 8, 6);
    m_block = pg_mesh_bevel_box(1, 1, 1, 0.22f);
    m_box = pg_mesh_box(1, 1, 1);
    m_btn = pg_mesh_bevel_box(44, 44, 14, 10);
    m_icon = pg_mesh_quad(34, 34);
    m_tray = pg_mesh_bevel_box(520, 52, 14, 8);
    m_post = pg_mesh_box(14, 300, 14);
    m_wall = tile_wall(); m_floor = tile_floor();
    m_pipe = pg_mesh_cylinder(16, 780, 12);
    m_fan = pg_mesh_quad(100, 100);

    pg3d_sky(pg_hex(0x0C1830), pg_hex(0x18305C));
    pg3d_light(pg_v3(0.45f, 0.75f, 0.55f), pg_hex(0xFFEBCB), pg_hex(0x8C98C8), pg_hex(0x54486A));

    add_walls();
    build_start();
    return 0;
}

static void shutdown(void)
{
    for (int i = 0; i < 3; i++) pg_mesh_free(m_ball[i]);
    pg_mesh_free(m_block); pg_mesh_free(m_box); pg_mesh_free(m_btn); pg_mesh_free(m_icon); pg_mesh_free(m_tray);
    pg_mesh_free(m_post); pg_mesh_free(m_wall); pg_mesh_free(m_floor); pg_mesh_free(m_pipe); pg_mesh_free(m_fan);
    sand_shutdown();
    pg_world_free(W);
}

/* ---------------------------------------------------------------- touch */
static void wpos(const PG_Touch *t, float *x, float *y)
{
    PG_V3 p;
    if (pg3d_plane_z(t->x, t->y, 0, &p) && isfinite(p.x) && isfinite(p.y)) { *x = p.x; *y = p.y; }
    else { *x = t->x - PG_W * 0.5f; *y = PG_H * 0.5f - t->y; }
}

static int hit_button(float x, float y)
{
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < N_BTN; i++) {
        float dx = fabsf(x - btn_cx(i)), dy = fabsf(y - BTN_Y);
        if (dx <= 56 && dy <= 56 && dx + dy < bd) { bd = dx + dy; best = i; }
    }
    return best;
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

static void press_button(int i)
{
    press_t[i] = 12;
    if (i == BTN_CLEAR) { do_clear(); return; }
    if (i != tool) {
        tool = i;
        for (int k = 0; k < PG_MAX_TOUCH; k++) fin[k].grab = NULL;
        pg_sfx_tap(0.3f);
    }
}

static void erase_at(float x, float y)
{
    int popped = 0;
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive) continue;
        int k = kind_of(b);
        if (k == K_WALL || k == K_NONE) continue;
        float sz = k == K_PIECE ? b->hx : b->kind == PG_BODY_CIRCLE ? b->radius : (b->hx > b->hy ? b->hx : b->hy);
        float dx = b->x - x, dy = b->y - y;
        if (dx * dx + dy * dy > (ERASE_R + sz * 0.8f) * (ERASE_R + sz * 0.8f)) continue;
        if (k == K_BALLOON) popped = 1;
        poof(b);
        remove_body(b);
    }
    sand_erase(x, y, ERASE_R);
    if (popped) pg_sfx_pop(0.45f);
}

static void touch_play(int slot, const PG_Touch *t)
{
    Finger *f = &fin[slot];
    float x, y; wpos(t, &x, &y);
    x = clampf(x, -HALF_W + 24, HALF_W - 24);
    y = clampf(y, FLOOR_Y + 28, TOP_Y - 24);
    int down = t->state == PG_TOUCH_DOWN, up = t->state == PG_TOUCH_UP;
    float tvx = t->vx, tvy = -t->vy;
    float degrade = frame_ms() > 12.0f ? 2.0f : 1.0f;
    if (f->cd > 0) f->cd--;

    switch (tool) {
    case T_BALL:
        if (!up && (down || f->cd == 0)) { add_ball(x, y, clampf(tvx * 0.2f, -300, 300) + pg_rand_range(-30, 30), clampf(tvy * 0.2f, -300, 300)); f->cd = (int)(7 * degrade); }
        break;
    case T_BLOCK:
        if (!up && (down || f->cd == 0)) { add_block(x, y); f->cd = (int)(13 * degrade); }
        break;
    case T_BALLOON:
        if (down) {
            PG_Body *b = pick_near(x, y, 1);
            if (b) { poof(b); remove_body(b); pg_sfx_pop(0.5f); f->cd = 10; break; }
        }
        if (!up && (down || f->cd == 0)) { if (!pick_near(x, y, 1)) add_balloon(x, y); f->cd = (int)(14 * degrade); }
        break;
    case T_SAND:
        if (!up) {
            float cx = (x + HALF_W) / SD_CELL, cy = (TOP_Y - y) / SD_CELL;
            if (sand_count() < SAND_CAP) sand_pour(cx - 1, cy, cx + 1, cy + 1, ((int)(pg_ticks() / 110) + slot) % SD_HUES, 5);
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
    case T_GRAB:
        if (down) {
            PG_Body *b = pick_near(x, y, 0);
            if (b && kind_of(b) != K_PIECE) { f->grab = b; f->grab_serial = serial_of[bidx(b)]; pg_body_world_to_local(b, x, y, &f->glx, &f->gly); }
        } else if (f->grab) {
            if (!f->grab->alive || serial_of[bidx(f->grab)] != f->grab_serial) f->grab = NULL;
            else if (up) {
                f->grab->vx = clampf(tvx * 0.8f, -1400, 1400); f->grab->vy = clampf(tvy * 0.8f, -1400, 1400);
                f->grab = NULL;
            } else {
                pg_body_grab_step(f->grab, f->glx, f->gly, x, y, 7.0f, 0.8f, PG_DT);
                float sp = pg_body_speed(f->grab);
                if (sp > 1800) { f->grab->vx *= 1800 / sp; f->grab->vy *= 1800 / sp; }
            }
        }
        break;
    case T_ERASE:
        if (!up) erase_at(x, y);
        break;
    default: break;
    }
}

static void update(void)
{
    const PG_Touch *t = pg_touches();
    int any = 0;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        Finger *f = &fin[i];
        if (t[i].state == PG_TOUCH_NONE) { f->active = 0; continue; }
        any = 1;
        float x, y; wpos(&t[i], &x, &y);
        if (t[i].state == PG_TOUCH_DOWN) {
            f->in_tray = 0; f->active = 1; f->grab = NULL; f->cd = 0;
            int fi = fan_at(x, y);
            if (fi >= 0) {                                   /* a tap on a fan switches it, whatever tool is chosen */
                fans[fi].on = !fans[fi].on; fans[fi].kick = 1;
                if (fans[fi].on) pg_sfx_whoosh(0.4f); else pg_sfx_tap(0.4f);
                f->active = 0;
                continue;
            }
            if (y <= FLOOR_Y) {
                f->in_tray = 1;
                int b = hit_button(x, y);
                if (b >= 0) press_button(b);
            }
        }
        if (f->in_tray || !f->active) continue;
        touch_play(i, &t[i]);
        if (t[i].state == PG_TOUCH_UP) f->active = 0;
    }
    idle_ticks = any ? 0 : idle_ticks + 1;

    /* a little life while nobody plays: a ball drops now and then */
    if (idle_ticks > 240 && --drop_cd <= 0) {
        int nb = 0;
        for (int i = 0; i < pg_world_capacity(W); i++) { const PG_Body *b = pg_world_body(W, i); if (b->alive && kind_of(b) == K_BALL) nb++; }
        if (nb < 8) add_ball(pg_rand_range(-380, 380), TOP_Y - 30, 0, 0);
        drop_cd = 150;
    }

    /* balloons float and lift whatever they touch */
    float tm = pg_time();
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive || kind_of(b) != K_BALLOON) continue;
        float m = 1.0f / b->inv_mass;
        pg_body_apply_force(b, sinf(tm * 1.1f + (float)i) * m * 90.0f, m * (900.0f + 650.0f));
        if (b->vy > 240) b->vy = 240;
    }
    fans_step();
    pg_world_step(W, PG_DT);
    for (int i = 0; i < pg_world_capacity(W); i++) {          /* nothing may leave the box */
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive || b->inv_mass == 0) continue;
        if (b->y < FLOOR_Y - 80 || b->y > TOP_Y + 120 || fabsf(b->x) > HALF_W + 120) { b->x = clampf(b->x, -HALF_W + 40, HALF_W - 40); b->y = 100; b->vx = b->vy = 0; }
    }
    enforce_caps();
    sand_step();
    if (sand_count() > SAND_CAP) sand_trim(30);
    for (int i = 0; i < MAX_SPARK; i++) {
        Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        s->vy -= 420 * PG_DT; s->x += s->vx * PG_DT; s->y += s->vy * PG_DT; s->life -= PG_DT;
    }
    for (int i = 0; i < N_BTN; i++) if (press_t[i] > 0) press_t[i]--;
}

/* ---------------------------------------------------------------- render */
static void draw_scene_back(float tm)
{
    PG_M4 m = pg_m4_translate(0, 20, WALL_Z);
    pg3d_mesh(m_wall, t_wall, &m, pg_rgb(255, 255, 255), PG3D_BG);
    /* pipes along the wall, slowly turning fans */
    m = pg_m4_mul(pg_m4_translate(0, 150, WALL_Z + 22), pg_m4_rot_z(PG_PI * 0.5f));
    pg3d_mesh(m_pipe, t_ramp, &m, col_of(0xE87A24), PG3D_BG);
    m = pg_m4_mul(pg_m4_translate(0, 112, WALL_Z + 22), pg_m4_rot_z(PG_PI * 0.5f));
    pg3d_mesh(m_pipe, t_ramp, &m, col_of(0x20B8B0), PG3D_BG);
    m = pg_m4_translate(0, -170, -130 + 10);
    pg3d_mesh(m_floor, t_floor, &m, pg_rgb(255, 255, 255), PG3D_BG);
    for (int i = 0; i < 3; i++) {                                    /* soft lamps washing the wall */
        float x = -330 + 330.0f * (float)i, pul = 0.5f + 0.1f * sinf(tm * 0.8f + (float)i * 2);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, 300, WALL_Z + 30), 520, 360, 0, pg_alpha(col_of(i == 1 ? 0xFFB060 : 0x60A8FF), pul * 0.55f), PG3D_ADDITIVE);
    }
    for (int i = 0; i < 22; i++) {                                   /* drifting dust motes in the air */
        float fx = sinf((float)i * 12.9898f) * 43758.5f; fx -= floorf(fx);
        float fy = sinf((float)i * 78.233f) * 12345.6f; fy -= floorf(fy);
        float x = -480 + fx * 960 + sinf(tm * 0.3f + (float)i) * 20, y = -150 + fmodf(fy * 440 + tm * (8 + (float)(i % 5) * 3), 440);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y, -80), 9, 9, 0, pg_rgba(180, 210, 255, 90), PG3D_ADDITIVE);
    }
}

static void draw_tray(float tm)
{
    PG_M4 m = pg_m4_translate(0, -222, 0);
    pg3d_mesh(m_tray, t_tray, &m, pg_rgb(255, 255, 255), 0);
    m = pg_m4_translate(-HALF_W - 14, 0, 0); pg3d_mesh(m_post, t_tray, &m, pg_rgb(150, 160, 180), 0);
    m = pg_m4_translate(HALF_W + 14, 0, 0);  pg3d_mesh(m_post, t_tray, &m, pg_rgb(150, 160, 180), 0);
    for (int i = 0; i < N_BTN; i++) {
        float x = btn_cx(i), lift = 0, k = 0.55f;
        int sel = (i == tool);
        if (sel) { lift = 8; k = 1.0f; }
        if (press_t[i] > 0) lift -= 4;
        PG_Color c = col_of(tool_col[i]);
        c = pg_rgb((uint8_t)(c.r * k), (uint8_t)(c.g * k), (uint8_t)(c.b * k));
        const float zb = 34.0f, ps = (742.0f - zb) / 742.0f;      /* drawn in front of the tray, pre-shrunk so it lands on its touch area */
        x *= ps;
        m = pg_m4_translate(x, BTN_Y * ps, zb + lift);
        pg3d_mesh(m_btn, t_slab, &m, c, 0);
        m = pg_m4_translate(x, BTN_Y * ps, zb + lift + 15);
        pg3d_mesh(m_icon, t_icon[i], &m, sel ? pg_rgb(255, 255, 255) : pg_rgb(215, 215, 225), PG3D_UNLIT);
        if (sel) {
            float pul = 0.65f + 0.2f * sinf(tm * 4);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, BTN_Y * ps, zb + 8), 190, 190, 0, pg_alpha(col_of(tool_col[i]), pul * 0.5f), PG3D_ADDITIVE);
        }
    }
}

static void draw_bodies(float tm, int lod)
{
    for (int i = 0; i < pg_world_capacity(W); i++) {
        PG_Body *b = pg_world_body(W, i);
        if (!b->alive) continue;
        int k = kind_of(b), v = var_of(b);
        float age = (float)((int)pg_ticks() - birth[i]);
        float pop = age < 14 ? 1.0f + 0.22f * sinf(age / 14.0f * PG_PI) * (1.0f - age / 14.0f) - 0.3f * (1.0f - age / 14.0f) * (1.0f - age / 14.0f) : 1.0f;
        if (k == K_BALL) {
            float r = b->radius * pop;
            PG_M4 m = pg_m4_trs2(b->x, b->y, 0, b->angle, r, r, r);
            pg3d_mesh(m_ball[lod], t_ball[v % 5], &m, pg_rgb(255, 255, 255), 0);
            pg3d_shine(pg_v3(b->x, b->y, 0), r, 0.55f);
        } else if (k == K_BLOCK) {
            float hz = clampf((b->hx < b->hy ? b->hx : b->hy) * 0.9f + 6.0f, 14, 26);
            PG_M4 m = pg_m4_trs2(b->x, b->y, 0, b->angle, b->hx * pop, b->hy * pop, hz);
            pg3d_mesh(m_block, t_block[v % 4], &m, pg_rgb(255, 255, 255), 0);
        } else if (k == K_BALLOON) {
            float r = b->radius * pop;
            PG_M4 m = pg_m4_trs2(b->x, b->y, 0, b->angle * 0.2f, r, r * 1.16f, r);
            pg3d_mesh(m_ball[lod], t_balloon, &m, col_of(balloon_col[v % 6]), 0);
            pg3d_shine(pg_v3(b->x - r * 0.1f, b->y + r * 0.2f, 0), r * 0.9f, 0.8f);
            /* a curly string */
            float sx = b->x, sy = b->y - r * 1.16f, px = sx, py = sy;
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

static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    cam_dx = sinf(tm * 0.31f) * 9.0f; cam_dy = sinf(tm * 0.23f) * 4.0f;
    PG_Camera cam = pg3d_camera_2d_fov(40);
    cam.eye.x += cam_dx; cam.target.x += cam_dx; cam.eye.y += cam_dy; cam.target.y += cam_dy;
    pg3d_begin(&cam);

    /* ---- batch 1: room, tray, soft shadows (everything that must sit behind the sand) */
    draw_scene_back(tm);
    draw_tray(tm);
    int nb = 0, nblk = 0, nbal = 0, npc = 0, nsp = 0;
    for (int i = 0; i < pg_world_capacity(W); i++) {
        const PG_Body *b = pg_world_body(W, i);
        if (!b->alive) continue;
        int k = kind_of(b);
        float sz = b->kind == PG_BODY_CIRCLE ? b->radius : (b->hx > b->hy ? b->hx : b->hy);
        if (k == K_BALL) nb++; else if (k == K_BLOCK) nblk++; else if (k == K_BALLOON) nbal++; else if (k == K_PIECE) { npc++; continue; } else continue;
        float h = clampf(1.0f - (b->y - FLOOR_Y) / 420.0f, 0.0f, 1.0f);
        pg3d_blob_shadow(b->x, FLOOR_Y + 1, 0, sz * 1.5f, (k == K_BALLOON ? 0.35f : 0.6f) * h);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_SHADOW), pg_v3(b->x + 16, b->y - 14, WALL_Z + 60), sz * 3.0f, sz * 3.0f, 0, pg_rgba(255, 255, 255, 120), PG3D_BG);
    }
    for (int i = 0; i < MAX_SPARK; i++) if (sparks[i].life > 0) nsp++;
    pg3d_flush(r);

    /* ---- the sand: a 2D texture pinned to the z=0 plane (follows the swaying camera) */
    float sx, sy, sd;
    float ox = 0, oy = 0;
    if (pg3d_project(pg_v3(-HALF_W, TOP_Y, 0), &sx, &sy, &sd)) { ox = sx; oy = sy; }
    sand_draw(r, ox, oy);

    /* ---- batch 2: toys, ramps, sparks, glows */
    for (int i = 0; i < N_FAN; i++) {                         /* the wall fans and their wind */
        const Fan *f = &fans[i];
        float sc = 0.40f * (1.0f + 0.15f * f->kick), flat = f->dy != 0 ? 0.45f : 1.0f, narrow = f->dx != 0 ? 0.45f : 1.0f;
        PG_M4 fm = pg_m4_mul(pg_m4_translate(f->x, f->y, 4), pg_m4_mul(pg_m4_scale(sc * narrow, sc * flat, 1), pg_m4_rot_z(f->spin)));
        pg3d_mesh(m_fan, t_fan, &fm, f->on ? pg_rgb(255, 255, 255) : pg_rgb(150, 156, 170), PG3D_UNLIT | PG3D_TWOSIDED);
        if (!f->on) continue;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(f->x, f->y, 8), 120, 120, 0, pg_rgba(120, 220, 255, 150), PG3D_ADDITIVE);
        for (int k = 0; k < 7; k++) {                         /* streaks drifting down the beam */
            float d = fmodf(tm * 420.0f + (float)k * 83.0f + (float)i * 37.0f, FAN_RANGE);
            float off = sinf((float)(k * 7 + i) * 1.7f) * FAN_HALF * 0.8f, al = 1.0f - d / FAN_RANGE;
            float px = f->x + f->dx * d + f->dy * off, py = f->y + f->dy * d - f->dx * off;
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(px, py, 6), f->dx != 0 ? 46 : 12, f->dx != 0 ? 12 : 46, 0, pg_rgba(190, 235, 255, (uint8_t)(110.0f * al)), PG3D_ADDITIVE);
        }
    }
    float budget = 8200.0f - 1500.0f - (float)nblk * 44 - (float)npc * 12 - (float)nsp * 4 - (float)(nb + nbal + nblk) * 4;
    float per = budget / (float)((nb + nbal) > 0 ? (nb + nbal) : 1);
    int lod = per >= 330 ? 0 : per >= 200 ? 1 : 2;
    draw_bodies(tm, lod);

    for (int i = 0; i < MAX_SPARK; i++) {
        const Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        float k = clampf(s->life / s->max * 1.6f, 0, 1);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(s->x, s->y, 40), s->size * k, s->size * k, s->life * 5, pg_alpha(s->c, k), PG3D_ADDITIVE);
    }
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state == PG_TOUCH_NONE || t[i].state == PG_TOUCH_UP || fin[i].in_tray) continue;
        float x, y; wpos(&t[i], &x, &y);
        float sz = tool == T_ERASE ? ERASE_R * 2.6f : 70;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y, 60), sz, sz, 0, pg_alpha(col_of(tool_col[tool]), 0.55f), PG3D_ADDITIVE);
    }
    /* clear: a ring of light sweeps outwards */
    float ct = (float)((int)pg_ticks() - clear_t) / 60.0f;
    if (ct >= 0 && ct < 0.7f)
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(0, 0, 50), 400 + ct * 1800, 400 + ct * 1800, 0, pg_alpha(pg_rgb(255, 220, 160), (0.7f - ct) * 0.9f), PG3D_ADDITIVE);
    /* an inviting hand when nobody has touched for a while */
    if (idle_ticks > 150) {
        float a = clampf((float)(idle_ticks - 150) / 60.0f, 0, 1);
        float bob = sinf(tm * 3.0f) * 14.0f;
        pg3d_sprite(t_icon[T_GRAB], pg_v3(btn_cx(tool), -105 + bob, 70), 84, 84, 0, pg_alpha(pg_rgb(255, 255, 255), a), PG3D_UNLIT);
    }
    pg3d_end(r);
    (void)sfx_gate;
}

static const PG_Game game = { "playbox", "Playbox", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
