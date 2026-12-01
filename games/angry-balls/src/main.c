/* Angry Balls - swipe to launch grumpy balls from a cannon and knock the robots and blobs out of their towers.
 * 2D side view (maintainer-specified): pg_phys bodies at world px, +y up; everything is drawn from a painted sprite
 * atlas (art.c) in a handful of batched draw calls. Levels are data tables in levels.h. */
#include "pg.h"
#include "pg_phys.h"
#include "art.h"
#include "levels.h"
#include <math.h>
#include <stdlib.h>

#define GY        (-160.0f)                    /* world y of the ground top (screen y 430) */
#define SX(x)     (480.0f + (x))
#define SY(y)     (270.0f - (y))
#define PIV_X     (-385.0f)
#define PIV_Y     (GY + 50.0f)
#define MUZ       74.0f
#define MAXENT    160
#define MAXP      280
#define GRACE     90                           /* ticks after a level starts with no damage */
#define MAX_PULL  230.0f

enum { K_NONE, K_PIECE, K_ROCK, K_ENEMY, K_BALL };
enum { MD_PLAY, MD_CLEAR, MD_AGAIN };
enum { P_STAR, P_DUST, P_CHIP, P_RING, P_GHOST, P_SPARK };

typedef struct {
    int used, kind, mat, sub, seed;
    PG_Body *b;
    float w, h, hp, hit_t, squash, sqa, x0, y0, a0;
    int age, still, special_used, ground_t;
    float tr[10][2];
    int trn;
} Ent;

typedef struct { float x, y, vx, vy, rot, vr, life, max, size; PG_Color c; uint8_t kind, sub; } Part;
typedef struct { float dens, fric, rest, thr, k; uint32_t c1, c2; } Mat;
typedef struct { float r, dens; uint32_t col; } BallT;

static const Mat MAT[M_COUNT] = {
    { 1.0f, 0.65f, 0.05f, 150, 0.30f, 0xC8864A, 0x8A5628 },
    { 2.4f, 0.80f, 0.03f, 320, 0.13f, 0xA4A4B0, 0x60606E },
    { 0.9f, 0.40f, 0.08f,  70, 0.60f, 0xBFF0FF, 0x80C8F0 },
};
static const BallT BALLT[BT_COUNT] = {
    { 16, 1.6f, 0xE23A30 }, { 12, 1.4f, 0x3A86F0 }, { 22, 4.5f, 0x8A72D0 }, { 17, 1.8f, 0xF59A1F },
};
static const float EN_R[3] = { 15, 19, 27 };
static const uint32_t EN_COL[3] = { 0xB4C2DC, 0x7CDB4A, 0xB052DC };

/* face styles: balls 0..3, enemies 4..6 */
typedef struct { float ex, ey, er, pr, bs, bt, by; int mouth; uint32_t scl; int visor; } FS;
static const FS FST[7] = {
    { 0.34f, -0.10f, 0.27f, 0.14f, 0.34f, 0.17f, -0.46f, 0, 0xFFFFFF, 0 },
    { 0.36f, -0.12f, 0.30f, 0.15f, 0.18f, 0.13f, -0.54f, 1, 0xFFFFFF, 0 },
    { 0.34f, -0.08f, 0.23f, 0.12f, 0.42f, 0.22f, -0.38f, 2, 0xFFF4D8, 0 },
    { 0.33f, -0.06f, 0.30f, 0.13f, 0.12f, 0.12f, -0.56f, 3, 0xFFFFFF, 0 },
    { 0.33f,  0.00f, 0.17f, 0.17f, 0.00f, 0.00f,  0.00f, 5, 0xFFFFFF, 1 },
    { 0.30f, -0.10f, 0.28f, 0.12f, 0.10f, 0.12f, -0.50f, 4, 0xFFFFFF, 0 },
    { 0.32f, -0.08f, 0.26f, 0.11f, 0.38f, 0.20f, -0.42f, 6, 0xFFF0A0, 0 },
};

static PG_World *W;
static Ent ents[MAXENT];
static Part parts[MAXP];
static int part_i;
static const Level *LV;
static int cur, max_unlocked = 1, stars_of[N_LEVELS];
static int mode, mode_t_, select_open;
static int tick_lv, balls_used, balls_alive, load_delay, cannon_loaded, enemies_alive, settle_t, win_t, calm_t;
static int stars_now, idle_t, special_hint_t;
static float cannon_ang = 0.5f, recoil, load_anim;
static int aim_id = -1, ignore_id = -1;
static float aim_sx, aim_sy, aim_cx, aim_cy, hist[8][2];
static int hist_n;
static int btn_down[PG_MAX_TOUCH];
static uint64_t last_hit_snd;
static int dbg;
static int fired_ever, specials_used_total, en_idx[16], n_en;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static PG_Color col_u(uint32_t rgb, float a) { return pg_alpha(pg_hex(rgb), a); }

/* ------------------------------------------------------------------ buttons */
#define NBTN 2
static const float BTN_X[NBTN] = { 905, 795 }, BTN_Y = 487, BTN_W = 100, BTN_H = 96;
enum { BT_RETRY, BT_SELECT };

static int hit_button(float x, float y)
{
    for (int i = 0; i < NBTN; i++)
        if (fabsf(x - BTN_X[i]) < BTN_W * 0.5f + 12 && fabsf(y - BTN_Y) < BTN_H * 0.5f + 12) return i;
    return -1;
}

/* ------------------------------------------------------------------ particles */
static void part(int kind, float x, float y, float vx, float vy, float size, float life, PG_Color c, float vr)
{
    for (int n = 0; n < MAXP; n++) {
        Part *p = &parts[(part_i + n) % MAXP];
        if (p->life > 0) continue;
        part_i = (part_i + n + 1) % MAXP;
        *p = (Part){ x, y, vx, vy, pg_rand_range(0, PG_TAU), vr, life, life, size, c, (uint8_t)kind, 0 };
        return;
    }
}

static int fx_ok(void) { return pg_frame_ms() < 12.0f; }

static void burst_stars(float x, float y, int n, uint32_t rgb, float speed)
{
    if (!fx_ok()) n /= 2;
    for (int i = 0; i < n; i++) {
        float a = pg_rand_range(0, PG_TAU), s = pg_rand_range(speed * 0.35f, speed);
        PG_Color c = pg_color_lerp(pg_hex(rgb), pg_rgb(255, 240, 120), pg_randf() * 0.6f);
        part(P_STAR, x, y, cosf(a) * s, sinf(a) * s + 80, pg_rand_range(14, 26), pg_rand_range(0.6f, 1.1f), c, pg_rand_range(-6, 6));
    }
}

static void dust(float x, float y, int n, float size, uint32_t rgb)
{
    if (!fx_ok()) n = (n + 1) / 2;
    for (int i = 0; i < n; i++)
        part(P_DUST, x + pg_rand_range(-8, 8), y + pg_rand_range(-4, 6), pg_rand_range(-60, 60), pg_rand_range(10, 70), size * pg_rand_range(0.7f, 1.2f),
             pg_rand_range(0.4f, 0.8f), col_u(rgb, 0.55f), 0);
}

static void chips(float x, float y, int n, uint32_t c1, uint32_t c2, float speed)
{
    if (!fx_ok()) n /= 2;
    for (int i = 0; i < n; i++) {
        float a = pg_rand_range(0.2f, PG_PI - 0.2f), s = pg_rand_range(speed * 0.3f, speed);
        part(P_CHIP, x, y, cosf(a) * s * pg_rand_range(-1.0f, 1.0f) * 1.6f, sinf(a) * s, pg_rand_range(6, 13), pg_rand_range(0.8f, 1.5f),
             pg_hex(pg_rand() & 1 ? c1 : c2), pg_rand_range(-12, 12));
    }
}

/* ----------------------------------------------------------------- entities */
static Ent *ent_new(int kind)
{
    for (int i = 0; i < MAXENT; i++)
        if (!ents[i].used) {
            Ent *e = &ents[i];
            *e = (Ent){ 0 };
            e->used = 1; e->kind = kind; e->seed = (int)(pg_rand() & 1023);
            return e;
        }
    return NULL;
}

static void ent_kill(Ent *e)
{
    if (e->b) pg_world_remove(W, e->b);
    e->b = NULL; e->used = 0;
}

static void count_enemies(void)
{
    enemies_alive = 0;
    for (int i = 0; i < MAXENT; i++) if (ents[i].used && ents[i].kind == K_ENEMY) enemies_alive++;
}

static void load_level(int idx)
{
    if (idx < 0) idx = 0;
    if (idx >= N_LEVELS) idx = N_LEVELS - 1;
    cur = idx; LV = &LEVELS[idx];
    pg_world_clear(W);
    for (int i = 0; i < MAXENT; i++) ents[i].used = 0;
    for (int i = 0; i < MAXP; i++) parts[i].life = 0;
    PG_Body *g = pg_world_add_box(W, 0, GY - 100, 1400, 100, 0, 0);
    if (g) { g->friction = 0.85f; g->restitution = 0.15f; }
    PG_Body *wl = pg_world_add_box(W, -560, 0, 60, 600, 0, 0);
    if (wl) wl->restitution = 0.2f;
    n_en = 0;
    for (int i = 0; i < LV->nd; i++) {
        const Def *d = &LV->d[i];
        Ent *e;
        if (d->t == D_ENEMY) {
            e = ent_new(K_ENEMY);
            if (!e) continue;
            float r = EN_R[d->m];
            e->sub = d->m; e->hp = 100;
            e->b = pg_world_add_circle(W, (float)d->x, GY + (float)d->y + r, r, 0.8f);
            if (!e->b) { e->used = 0; continue; }
            e->b->friction = 0.6f; e->b->restitution = 0.12f; e->b->ang_damp = 9.0f;
            if (n_en < 16) en_idx[n_en++] = (int)(e - ents);
        } else {
            e = ent_new(d->t == D_ROCK ? K_ROCK : K_PIECE);
            if (!e) continue;
            e->mat = d->m; e->w = d->w; e->h = d->h; e->hp = 100;
            float dens = d->t == D_ROCK ? 0.0f : MAT[d->m].dens;
            e->b = pg_world_add_box(W, (float)d->x, GY + (float)d->y + (float)d->h * 0.5f, (float)d->w * 0.5f, (float)d->h * 0.5f, 0, dens);
            if (!e->b) { e->used = 0; continue; }
            e->b->friction = d->t == D_ROCK ? 0.8f : MAT[d->m].fric;
            e->b->restitution = d->t == D_ROCK ? 0.1f : MAT[d->m].rest;
            e->b->ang_damp = 0.6f;
        }
        e->b->user = e;
        e->x0 = e->b->x; e->y0 = e->b->y; e->a0 = e->b->angle;
    }
    count_enemies();
    mode = MD_PLAY; mode_t_ = 0; tick_lv = 0; balls_used = 0; balls_alive = 0; settle_t = 0; win_t = 0; calm_t = 0;
    cannon_loaded = 1; load_delay = 0; load_anim = 0; idle_t = 0; aim_id = -1; recoil = 0;
    ignore_id = -1;
    for (int i = 0; i < PG_MAX_TOUCH; i++) btn_down[i] = -1;
    if (dbg) pg_log("level %d: %d bodies, %d enemies", idx + 1, pg_world_count(W), enemies_alive);
}

/* ------------------------------------------------------------------ sound */
static void hit_sound(Ent *ea, Ent *eb, float imp)
{
    uint64_t now = pg_ticks();
    if (imp < 150 || now - last_hit_snd < 4) return;
    last_hit_snd = now;
    float vol = clampf(imp / 1400.0f, 0.1f, 0.55f);
    Ent *o = (ea && ea->kind != K_BALL) ? ea : eb;
    if (o && o->kind == K_ENEMY) pg_sfx_squish(vol * 0.8f, 1.1f);
    else if (o && o->kind == K_PIECE && o->mat == M_GLASS) pg_tone(PG_WAVE_BELL, 1500, 1250, 130, vol * 0.7f);
    else if (o && o->kind == K_PIECE && o->mat == M_WOOD) pg_sfx_tap(vol);
    else pg_sfx_thud(vol);
}

static void hurt(Ent *e, const PG_Body *me, const PG_Body *other, float imp)
{
    if (!e || (e->kind != K_PIECE && e->kind != K_ENEMY) || tick_lv < GRACE) return;
    float thr = e->kind == K_PIECE ? MAT[e->mat].thr : 95.0f, k = e->kind == K_PIECE ? MAT[e->mat].k : 0.5f;
    if (imp <= thr) return;
    float f = other->inv_mass <= 0 ? 1.0f : clampf(sqrtf(me->inv_mass / other->inv_mass), 0.5f, 2.2f);
    e->hp -= (imp - thr) * k * f;
    e->hit_t = 18;
}

static void squash_of(Ent *e, const PG_Body *me, const PG_Body *other, float imp)
{
    if (!e || e->kind != K_BALL) return;
    e->squash = clampf(imp / 700.0f, 0.2f, 1.0f);
    e->sqa = atan2f(-(me->y - other->y), me->x - other->x);
}

static void on_contact(PG_Body *a, PG_Body *b, float imp, float x, float y, void *ud)
{
    (void)ud;
    if (imp < 40) return;
    Ent *ea = (Ent *)a->user, *eb = (Ent *)b->user;
    hurt(ea, a, b, imp);
    hurt(eb, b, a, imp);
    squash_of(ea, a, b, imp);
    squash_of(eb, b, a, imp);
    hit_sound(ea, eb, imp);
    if (imp > 380 && tick_lv > GRACE) dust(SX(x), SY(y), 2, 22, 0xD8C8A8);
    if (imp > 260 && ea && eb && ea->kind != K_BALL && eb->kind != K_BALL) {} /* piece vs piece: quiet */
}

/* -------------------------------------------------------------------- balls */
static Ent *spawn_ball(int type, float x, float y, float vx, float vy, float r)
{
    Ent *e = ent_new(K_BALL);
    if (!e) return NULL;
    e->sub = type;
    e->b = pg_world_add_circle(W, x, y, r, BALLT[type].dens);
    if (!e->b) { e->used = 0; return NULL; }
    e->b->vx = vx; e->b->vy = vy;
    e->b->friction = 0.45f; e->b->restitution = 0.3f; e->b->lin_damp = 0.02f; e->b->ang_damp = 2.5f;
    e->b->user = e;
    balls_alive++;
    return e;
}

static void aim_vec(float *vx, float *vy, int *valid)
{
    float dx = aim_cx - aim_sx, dy = aim_cy - aim_sy;     /* screen px, y down */
    float len = hypotf(dx, dy);
    *valid = 0; *vx = 0; *vy = 0;
    if (len < 22) return;
    float wx = dx, wy = -dy;
    if (dx > 0 && dx > 0.6f * fabsf(dy)) {                 /* quick swipe forward */
        float n = (float)(hist_n < 6 ? hist_n : 6);
        float fvx = 0, fvy = 0;
        if (n >= 2) {
            int i1 = (hist_n - 1) & 7, i0 = (hist_n - (int)n) & 7;
            fvx = (hist[i1][0] - hist[i0][0]) / ((n - 1) * PG_DT);
            fvy = -(hist[i1][1] - hist[i0][1]) / ((n - 1) * PG_DT);
        }
        float fs = hypotf(fvx, fvy), speed, ux, uy;
        if (fs > 150 && fvx > 0) { ux = fvx / fs; uy = fvy / fs; speed = clampf(fs * 0.9f, 520, 1250); }
        else { ux = wx / len; uy = wy / len; speed = clampf(len * 4.0f, 450, 1250); }
        *vx = ux * speed; *vy = uy * speed;
    } else {                                               /* pull back: shoot the opposite way */
        float l2 = fminf(len, MAX_PULL);
        float speed = clampf(l2 * 5.4f, 450, 1250);
        *vx = -wx / len * speed; *vy = -wy / len * speed;
    }
    float ang = atan2f(*vy, *vx), sp = hypotf(*vx, *vy);
    ang = clampf(ang, -0.14f, 1.40f);
    *vx = cosf(ang) * sp; *vy = sinf(ang) * sp;
    *valid = 1;
}

static void muzzle(float ang, float *mx, float *my)
{
    *mx = PIV_X + cosf(ang) * MUZ - recoil * 8 * cosf(ang);
    *my = PIV_Y + sinf(ang) * MUZ - recoil * 8 * sinf(ang);
}

static void fire(float vx, float vy)
{
    if (!cannon_loaded || balls_used >= LV->nb) return;
    int type = LV->balls[balls_used];
    float ang = atan2f(vy, vx), r = BALLT[type].r, mx, my;
    muzzle(ang, &mx, &my);
    Ent *e = spawn_ball(type, mx + cosf(ang) * (r + 6), my + sinf(ang) * (r + 6), vx, vy, r);
    if (!e) return;
    if (dbg) pg_log("fire t=%d used=%d v=%.0f,%.0f", tick_lv, balls_used, vx, vy);
    balls_used++; cannon_loaded = 0; recoil = 1; idle_t = 0; fired_ever = 1;
    special_hint_t = 0;
    pg_sfx_whoosh(0.45f);
    pg_sfx_thud(0.3f);
    dust(SX(mx), SY(my), 4, 24, 0xE8E0D0);
    burst_stars(SX(mx), SY(my), 5, BALLT[type].col, 180);
    cannon_ang = ang;
}

static void blast(Ent *src)
{
    float bx = src->b->x, by = src->b->y, R = 125;
    for (int i = 0; i < MAXENT; i++) {
        Ent *e = &ents[i];
        if (!e->used || !e->b || e == src || e->kind == K_ROCK || e->kind == K_BALL) continue;
        float dx = e->b->x - bx, dy = e->b->y - by, d = hypotf(dx, dy);
        if (d > R) continue;
        float f = 1.0f - d / R, nx = d > 1 ? dx / d : 0, ny = d > 1 ? dy / d : 1;
        float dv = 520 * f, im = e->b->inv_mass > 0 ? 1.0f / e->b->inv_mass : 0;
        pg_body_apply_impulse(e->b, nx * dv * im, (ny * 0.7f + 0.5f) * dv * im, e->b->x, e->b->y);
        float dmg = e->kind == K_ENEMY ? 240 * f : (e->mat == M_STONE ? 90 : 150) * f;
        e->hp -= dmg; e->hit_t = 18;
    }
    part(P_RING, SX(bx), SY(by), 0, 0, 40, 0.5f, col_u(0xFFD070, 0.9f), 0);
    part(P_RING, SX(bx), SY(by), 0, 0, 25, 0.35f, col_u(0xFFFFFF, 0.8f), 0);
    burst_stars(SX(bx), SY(by), 14, 0xFFB030, 420);
    dust(SX(bx), SY(by), 8, 40, 0xB8A890);
    pg_tone(PG_WAVE_NOISE, 1800, 200, 320, 0.45f);
    pg_sfx_thud(0.55f);
}

static void use_special(void)
{
    for (int i = 0; i < MAXENT; i++) {
        Ent *e = &ents[i];
        if (!e->used || e->kind != K_BALL || e->special_used) continue;
        PG_Body *b = e->b;
        float sp = hypotf(b->vx, b->vy);
        e->special_used = 1; specials_used_total++;
        float x = SX(b->x), y = SY(b->y);
        switch (e->sub) {
        case BT_RED: {
            float k = clampf(1550.0f / fmaxf(sp, 1.0f), 1.0f, 1.6f);
            b->vx *= k; b->vy *= k;
            part(P_RING, x, y, 0, 0, 24, 0.4f, col_u(0xFFB090, 0.9f), 0);
            for (int j = 0; j < 8; j++) part(P_SPARK, x, y, -b->vx * 0.15f + pg_rand_range(-60, 60), -b->vy * 0.15f + pg_rand_range(-60, 60), 26, 0.4f, col_u(0xFF8040, 0.8f), 0);
            pg_sfx_whoosh(0.5f);
            break; }
        case BT_TRIO: {
            for (int s = -1; s <= 1; s += 2) {
                float a = atan2f(b->vy, b->vx) + (float)s * 0.26f;
                Ent *n = spawn_ball(BT_TRIO, b->x - sinf(a) * 0.0f + (float)s * 0.0f, b->y + (float)s * 13.0f, cosf(a) * sp, sinf(a) * sp, 11);
                if (n) n->special_used = 1;
            }
            part(P_RING, x, y, 0, 0, 22, 0.4f, col_u(0xA0D0FF, 0.9f), 0);
            burst_stars(x, y, 6, 0x60B0FF, 200);
            pg_sfx_sparkle(0.35f);
            break; }
        case BT_CHUNK:
            b->vx *= 0.15f; b->vy = -1350;
            for (int j = 0; j < 6; j++) part(P_DUST, x + pg_rand_range(-10, 10), y + 10, pg_rand_range(-40, 40), pg_rand_range(40, 120), 24, 0.5f, col_u(0xC8C0F0, 0.5f), 0);
            part(P_RING, x, y, 0, 0, 26, 0.4f, col_u(0xC8B8FF, 0.9f), 0);
            pg_sfx_whoosh(0.5f);
            break;
        case BT_BOOM:
            blast(e);
            ent_kill(e); balls_alive--;
            break;
        }
        return;
    }
}

/* ------------------------------------------------------------- break / pop */
static void pop_enemy(Ent *e)
{
    float x = SX(e->b->x), y = SY(e->b->y);
    burst_stars(x, y, 12, EN_COL[e->sub], 380);
    chips(x, y, e->sub == 0 ? 8 : 6, e->sub == 0 ? 0xAEBBD0 : EN_COL[e->sub], e->sub == 0 ? 0xFFC83C : 0x1F7A2C, 300);
    part(P_RING, x, y, 0, 0, 30, 0.45f, col_u(0xFFFFFF, 0.8f), 0);
    dust(x, y, 4, 30, 0xE8E0D0);
    Part *g = NULL;
    part(P_GHOST, x, y, 0, 40, EN_R[e->sub] * 2.4f, 0.35f, pg_rgb(255, 255, 255), 0);
    for (int i = 0; i < MAXP; i++) if (parts[i].kind == P_GHOST && parts[i].life == parts[i].max) g = &parts[i];
    if (g) { g->sub = (uint8_t)e->sub; g->rot = e->b->angle; }
    pg_sfx_pop(0.6f);
    ent_kill(e);
}

static void break_piece(Ent *e)
{
    float x = SX(e->b->x), y = SY(e->b->y);
    int n = 6 + (int)(e->w * e->h / 500.0f);
    if (n > 16) n = 16;
    chips(x, y, n, MAT[e->mat].c1, MAT[e->mat].c2, 340);
    dust(x, y, 3, 30, e->mat == M_STONE ? 0xB0B0BC : e->mat == M_WOOD ? 0xD8B888 : 0xD8F0FF);
    if (e->mat == M_GLASS) burst_stars(x, y, 3, 0xC0F0FF, 200);
    if (e->mat == M_WOOD) { pg_tone(PG_WAVE_NOISE, 2600, 500, 150, 0.30f); pg_sfx_tap(0.35f); }
    else if (e->mat == M_STONE) { pg_tone(PG_WAVE_NOISE, 900, 180, 220, 0.38f); pg_sfx_thud(0.45f); }
    else { pg_tone(PG_WAVE_BELL, 1700, 1300, 140, 0.30f); pg_tone(PG_WAVE_BELL, 2200, 1900, 100, 0.18f); }
    ent_kill(e);
}

/* ------------------------------------------------------------------- update */
static float calm_speed(void)
{
    float m = 0;
    for (int i = 0; i < MAXENT; i++) {
        Ent *e = &ents[i];
        if (!e->used || !e->b || e->kind == K_ROCK || e->kind == K_BALL) continue;
        float s = pg_body_speed(e->b);
        if (s > m) m = s;
    }
    return m;
}

static void start_clear(void)
{
    mode = MD_CLEAR; mode_t_ = 0;
    if (dbg) pg_log("CLEAR level %d used=%d", cur + 1, balls_used);
    int left = LV->nb - balls_used;
    (void)left;
    stars_now = balls_used <= LV->s3 ? 3 : balls_used <= LV->s2 ? 2 : 1;
    if (stars_now > stars_of[cur]) stars_of[cur] = stars_now;
    if (cur + 2 > max_unlocked) max_unlocked = cur + 2;
    if (max_unlocked > N_LEVELS) max_unlocked = N_LEVELS;
}

static void handle_touch(void)
{
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *tc = &t[i];
        if (tc->state == PG_TOUCH_NONE) { if (i == ignore_id) ignore_id = -1; continue; }
        if (tc->state == PG_TOUCH_DOWN) {
            btn_down[i] = hit_button(tc->x, tc->y);
            if (btn_down[i] >= 0) continue;
            if (select_open || mode != MD_PLAY) continue;
            if (balls_alive > 0) {
                use_special();
            } else if (cannon_loaded && aim_id < 0) {
                aim_id = i; aim_sx = aim_cx = tc->x; aim_sy = aim_cy = tc->y;
                hist_n = 0; hist[0][0] = tc->x; hist[0][1] = tc->y; hist_n = 1;
                idle_t = 0;
            }
        }
        if (i == aim_id && (tc->state == PG_TOUCH_HELD || tc->state == PG_TOUCH_UP)) {
            aim_cx = tc->x; aim_cy = tc->y;
            hist[hist_n & 7][0] = tc->x; hist[hist_n & 7][1] = tc->y; hist_n++;
            if (tc->state == PG_TOUCH_UP) {
                float vx, vy; int ok;
                aim_vec(&vx, &vy, &ok);
                if (ok && cannon_loaded) fire(vx, vy);
                aim_id = -1;
            }
        }
        if (tc->state == PG_TOUCH_UP) {
            int b = btn_down[i]; btn_down[i] = -1;
            int sel_hit = -1;
            if (select_open) {
                float sxx = tc->sx, syy = tc->sy;
                for (int k = 0; k < N_LEVELS; k++) {
                    float cx = 69.0f + (float)(k % 5) * 168.0f + 75.0f, cy = 135.0f + (float)(k / 5) * 148.0f + 65.0f;
                    if (fabsf(sxx - cx) < 75 && fabsf(syy - cy) < 65 && fabsf(tc->x - cx) < 75 && fabsf(tc->y - cy) < 65) sel_hit = k;
                }
            }
            if (b >= 0 && hit_button(tc->x, tc->y) == b) {
                if (b == BT_RETRY) { select_open = 0; load_level(cur); }
                else select_open = !select_open;
            } else if (sel_hit >= 0 && b < 0) {
                if (sel_hit < max_unlocked) { select_open = 0; load_level(sel_hit); }
            } else if (select_open && b < 0 && (tc->sy < 90 || tc->sy > 450)) select_open = 0;
        }
    }
    if (aim_id >= 0 && t[aim_id].state == PG_TOUCH_NONE) aim_id = -1;
}

static void update_balls(void)
{
    for (int i = 0; i < MAXENT; i++) {
        Ent *e = &ents[i];
        if (!e->used || e->kind != K_BALL || !e->b) continue;
        PG_Body *b = e->b;
        e->age++;
        e->squash *= 0.88f;
        if ((e->age & 1) == 0) {
            for (int k = 9; k > 0; k--) { e->tr[k][0] = e->tr[k - 1][0]; e->tr[k][1] = e->tr[k - 1][1]; }
            e->tr[0][0] = b->x; e->tr[0][1] = b->y;
            if (e->trn < 10) e->trn++;
        }
        float sp = pg_body_speed(b);
        int on_ground = b->y < GY + b->radius + 5.0f;
        e->ground_t = (on_ground && sp < 220) ? e->ground_t + 1 : 0;
        e->still = (sp < 40 || (on_ground && e->age > 50 && sp < 130)) ? e->still + 1 : 0;
        if (b->x > 740 || b->x < -600 || b->y < GY - 140 || e->still > 28 || e->ground_t > 36 || e->age > 900) {
            dust(SX(b->x), SY(b->y), 2, 20, 0xE0D8C8);
            if (dbg) pg_log("ball end t=%d age=%d still=%d gt=%d x=%.0f y=%.0f", tick_lv, e->age, e->still, e->ground_t, b->x, b->y);
            ent_kill(e);
            balls_alive--;
        }
    }
    if (balls_alive == 0 && !cannon_loaded && balls_used < LV->nb && load_delay == 0) load_delay = 35;
    if (load_delay > 0 && --load_delay == 0) { cannon_loaded = 1; load_anim = 0; }
}

static void update(void)
{
    tick_lv++;
    mode_t_++;
    idle_t++;
    handle_touch();

    pg_world_step(W, PG_DT);

    for (int i = 0; i < MAXENT; i++) {
        Ent *e = &ents[i];
        if (!e->used || !e->b) continue;
        if (e->hit_t > 0) e->hit_t -= 1;
        if (e->kind != K_ROCK && e->kind != K_BALL && fabsf(e->b->vx) + fabsf(e->b->vy) < 10.0f && fabsf(e->b->w) < 0.5f) { e->b->vx = e->b->vy = e->b->w = 0; }
        if (e->kind == K_PIECE && e->hp <= 0) break_piece(e);
        else if (e->kind == K_ENEMY && (e->hp <= 0 || e->b->x > 560 || e->b->y < GY - 120)) pop_enemy(e);
    }
    update_balls();
    count_enemies();

    /* cannon visual state */
    recoil *= 0.88f;
    if (cannon_loaded && load_anim < 1) load_anim += 0.08f;
    {
        float target = 0.55f + sinf(pg_time() * 0.9f) * 0.03f;
        if (aim_id >= 0) { float vx, vy; int ok; aim_vec(&vx, &vy, &ok); if (ok) target = atan2f(vy, vx); }
        cannon_ang += (target - cannon_ang) * 0.35f;
    }

    if (dbg && (tick_lv == 120 || tick_lv == 600)) { for (int i = 0; i < MAXENT; i++) { Ent *e = &ents[i]; if (e->used && e->b && e->kind != K_ROCK) if (fabsf(e->b->x - e->x0) + fabsf(e->b->y - e->y0) > 0.3f) pg_log("t%d k%d m%d at %.0f,%.0f dx=%.1f dy=%.1f a=%.3f hp=%.0f", tick_lv, e->kind, e->mat, e->x0, e->y0, e->b->x - e->x0, e->b->y - e->y0, e->b->angle, e->hp); } }
    if (dbg && tick_lv == 30 && SDL_getenv("AB_WIN")) for (int i = 0; i < MAXENT; i++) if (ents[i].used && ents[i].kind == K_ENEMY) ents[i].hp = 0;
    if (dbg && tick_lv == 420) pg_log("END enemies=%d pieces=%d", enemies_alive, pg_world_count(W));
    if (dbg && tick_lv == 600) {
        float mx = 0; int n = 0;
        for (int i = 0; i < MAXENT; i++) {
            Ent *e = &ents[i];
            if (!e->used || !e->b || e->kind == K_ROCK) continue;
            float d = hypotf(e->b->x - e->x0, e->b->y - e->y0) + fabsf(e->b->angle - e->a0) * 20.0f;
            if (d > mx) mx = d;
            n++;
        }
        pg_log("level %d settle check: %d bodies drift=%.3f px, enemies=%d", cur + 1, n, mx, enemies_alive);
    }

    if (mode == MD_PLAY) {
        if (enemies_alive == 0) { if (++win_t > 50) start_clear(); }
        else if (balls_alive == 0 && !cannon_loaded && balls_used >= LV->nb) {
            calm_t = calm_speed() < 25 ? calm_t + 1 : 0;
            if (++settle_t > 420 || calm_t > 40) { mode = MD_AGAIN; mode_t_ = 0; if (dbg) pg_log("AGAIN level %d enemies=%d", cur + 1, enemies_alive); }
        }
    } else if (mode == MD_CLEAR) {
        if (mode_t_ == 30 || mode_t_ == 52 || mode_t_ == 74) {
            int s = mode_t_ == 30 ? 0 : mode_t_ == 52 ? 1 : 2;
            if (s < stars_now) { pg_sfx_chime(s * 2 + 2, 0.5f); burst_stars(480.0f + ((float)s - 1) * 110.0f, 235, 8, 0xFFD030, 300); }
        }
        if (mode_t_ == 100 && stars_now == 3) pg_sfx_sparkle(0.4f);
        if (mode_t_ == 12 || mode_t_ == 100) for (int k = 0; k < 6; k++) part(P_STAR, pg_rand_range(200, 760), 520, pg_rand_range(-60, 60), pg_rand_range(420, 620), pg_rand_range(14, 24), 1.6f, pg_hsv(pg_rand_range(0, 360), 0.6f, 1.0f), pg_rand_range(-5, 5));
        if (mode_t_ > 230) {
            if (cur + 1 < N_LEVELS) load_level(cur + 1);
            else { load_level(0); select_open = 1; }
        }
    } else if (mode == MD_AGAIN) {
        if (mode_t_ > 160) load_level(cur);
    }

    /* particles */
    for (int i = 0; i < MAXP; i++) {
        Part *p = &parts[i];
        if (p->life <= 0) continue;
        p->life -= PG_DT;
        switch (p->kind) {
        case P_STAR: case P_CHIP:
            p->vy -= 700 * PG_DT;
            p->x += p->vx * PG_DT; p->y -= p->vy * PG_DT; p->rot += p->vr * PG_DT;
            if (p->kind == P_CHIP && p->y > 430 - 2 && p->vy < 0) { p->y = 428; p->vy *= -0.35f; p->vx *= 0.6f; p->vr *= 0.5f; }
            break;
        case P_DUST:
            p->vx *= 0.96f; p->vy *= 0.96f; p->size += 28 * PG_DT;
            p->x += p->vx * PG_DT; p->y -= p->vy * PG_DT;
            break;
        case P_RING: p->size += 220 * PG_DT; break;
        case P_GHOST: p->y -= p->vy * PG_DT; break;
        default:
            p->x += p->vx * PG_DT; p->y -= p->vy * PG_DT;
            break;
        }
    }
}

/* ------------------------------------------------------------------- render */
static void draw_backdrop(float tm)
{
    b_grad(0, 0, 960, 200, pg_hex(0x1C4FC4), pg_hex(0x5FB4F0));
    b_grad(0, 200, 960, 440, pg_hex(0x5FB4F0), pg_hex(0xFFD6A0));
    /* sun with a halo */
    b_spr(C_GLOW, 835, 105, 330, 330, 0, col_u(0xFFE0A0, 0.55f));
    b_spr(C_DISC, 835, 105, 62, 62, 0, col_u(0xFFF4D0, 0.95f));
    for (int i = 0; i < 4; i++) {
        float cx = fmodf(120.0f + (float)i * 290.0f + tm * (3.0f + (float)i), 1240.0f) - 140.0f;
        b_spr(i & 1 ? C_CLOUD1 : C_CLOUD0, cx, 70.0f + (float)(i * 37 % 90), 190, 83, 0, pg_rgba(255, 255, 255, 220));
    }
    float off = fmodf(tm * 1.5f, 256.0f);
    for (int i = -1; i < 5; i++) b_spr(C_HILL_FAR, 128.0f + (float)i * 256.0f - off, 385, 256, 90, 0, pg_rgb(255, 255, 255));
    off = fmodf(tm * 4.0f, 256.0f);
    for (int i = -1; i < 5; i++) {
        float x0 = (float)i * 256.0f - off;
        b_spr(C_HILL_MID, x0 + 128.0f, 430 - 35.0f - 6, 256, 70, 0, pg_rgb(255, 255, 255));
        static const float tx[3] = { 38, 118, 202 };
        for (int k = 0; k < 3; k++) {
            int tile = ((i + (int)(tm * 4.0f / 256.0f)) % 7 + 7) % 7;
            float hx = tx[k] + (float)((tile * 31 + k * 17) % 23);
            float base_y = 430 - 6 - art_hill_mid(hx);
            if (((tile + k) & 3) == 0) continue;
            if ((tile + k) & 1) b_spr(C_PINE, x0 + hx, base_y - 28, 40, 64, 0, pg_rgba(190, 220, 210, 255));
            else b_spr(C_TREE, x0 + hx, base_y - 26, 46, 56, 0, pg_rgba(190, 225, 205, 255));
        }
    }
}

static void rot2(float *x, float *y, float c, float s) { float nx = *x * c - *y * s, ny = *x * s + *y * c; *x = nx; *y = ny; }

static void mouth_curve(float cx, float cy, float R, float ca, float sa, float m, float c, float th, PG_Color col)
{
    float px = 0, py = 0;
    for (int k = 0; k <= 6; k++) {
        float u = ((float)k / 6.0f) * 2 - 1;
        float lx = u * m * R, ly = c * R * u * u;
        rot2(&lx, &ly, ca, sa);
        if (k > 0) b_line(px, py, cx + lx, cy + ly, th * R, col);
        px = cx + lx; py = cy + ly;
    }
    b_spr(C_DISC, px, py, th * R, th * R, 0, col);
    float lx = -m * R, ly = c * R;
    rot2(&lx, &ly, ca, sa);
    b_spr(C_DISC, cx + lx, cy + ly, th * R, th * R, 0, col);
}

/* mood: 0 normal, 1 scared, 2 hurt, 3 happy, 4 flying/determined */
static void face(int st, float cx, float cy, float R, float tilt, float lookx, float looky, float open, int mood, float tm, int small)
{
    const FS *f = &FST[st];
    float ca = cosf(tilt), sa = sinf(tilt);
    float er = f->er * R, pr = f->pr * R, eo = open;
    PG_Color dark = pg_hex(st == 6 ? 0x1A0A28 : 0x2A1418);
    if (mood == 1) { er *= 1.22f; pr *= 0.65f; }
    if (mood == 4) er *= 1.06f;
    if (mood == 2) eo *= 0.3f;
    if (mood == 3) eo = fminf(eo, 0.55f);
    for (int s = -1; s <= 1; s += 2) {
        float ex = (float)s * f->ex * R, ey = f->ey * R;
        if (mood == 1) ex += sinf(tm * 45 + (float)s) * 0.06f * R;
        float px = ex, py = ey;
        rot2(&px, &py, ca, sa);
        float X = cx + px, Y = cy + py;
        if (f->visor) {
            uint32_t g = mood == 1 ? 0xFFF080 : mood == 2 ? 0xFF8060 : mood == 3 ? 0x90FFB0 : 0x60F0FF;
            float h = fmaxf(er * 2.0f * eo, 2.0f);
            b_spr(C_GLOW, X, Y, er * 4.4f, er * 4.4f, 0, col_u(g, 0.35f));
            b_spr(C_DISC, X, Y, er * 2.0f, h, tilt, pg_hex(g));
            b_spr(C_DISC, X - er * 0.3f, Y - h * 0.2f, er * 0.7f, fmaxf(h * 0.35f, 1.0f), 0, pg_rgba(255, 255, 255, 200));
            continue;
        }
        b_spr(C_EYE, X, Y, er * 2.0f, fmaxf(er * 2.0f * eo, 2.0f), tilt, pg_hex(f->scl));
        if (eo > 0.45f && mood != 2 && mood != 3) {
            float room = (er - pr) * 0.85f;
            float lx = clampf(lookx, -1, 1) * room, ly = clampf(looky, -1, 1) * room * eo;
            b_spr(C_DISC, X + lx, Y + ly, pr * 2.0f, pr * 2.0f * (0.45f + 0.55f * eo), 0, dark);
            b_spr(C_DISC, X + lx - pr * 0.35f, Y + ly - pr * 0.4f, pr * 0.8f, pr * 0.8f, 0, pg_rgba(255, 255, 255, 230));
        } else if (mood == 2) {   /* squint */
            b_line(X - er * 0.8f, Y - er * 0.5f, X + er * 0.1f, Y, er * 0.28f, dark);
            b_line(X - er * 0.8f, Y + er * 0.5f, X + er * 0.1f, Y, er * 0.28f, dark);
        } else if (mood == 3) {   /* happy arc */
            b_spr(C_DISC, X, Y + er * 0.2f, er * 1.5f, er * 0.5f, tilt, dark);
        }
        if (f->bt > 0) {
            float slope = f->bs * R, by = f->by * R, bw = er * 1.2f;
            if (mood == 1) { slope = -slope * 0.6f; by -= 0.08f * R; }
            if (mood == 2) slope = -slope * 0.4f;
            if (mood == 3) { slope = 0; by -= 0.04f * R; }
            float ix = ex - (float)s * bw, iy = by + slope, ox = ex + (float)s * bw, oy = by - slope;
            rot2(&ix, &iy, ca, sa); rot2(&ox, &oy, ca, sa);
            b_line(cx + ix, cy + iy, cx + ox, cy + oy, f->bt * R, dark);
            b_spr(C_DISC, cx + ix, cy + iy, f->bt * R, f->bt * R, 0, dark);
            b_spr(C_DISC, cx + ox, cy + oy, f->bt * R, f->bt * R, 0, dark);
        }
    }
    if (small) return;
    float my = 0.42f * R, mx = cx - my * sa, mY = cy + my * ca;
    PG_Color mc = pg_hex(0x3A1220);
    if (mood == 1) {
        b_spr(C_DISC, mx, mY, 0.26f * R, 0.32f * R, 0, mc);
        b_spr(C_DISC, mx, mY + 0.05f * R, 0.16f * R, 0.14f * R, 0, pg_hex(0xB04058));
        return;
    }
    switch (f->mouth) {
    case 0: mouth_curve(mx, mY, R, ca, sa, 0.20f, mood == 3 ? -0.14f : 0.10f, 0.09f, mc); break;
    case 1: mouth_curve(mx + 0.05f * R, mY, R, ca, sa, 0.18f, mood == 3 ? -0.16f : -0.07f, 0.08f, mc); break;
    case 2: mouth_curve(mx, mY + 0.02f * R, R, ca, sa, 0.28f, mood == 3 ? -0.12f : 0.06f, 0.11f, mc); break;
    case 3:
        b_line(mx - 0.22f * R, mY, mx + 0.22f * R, mY, 0.2f * R, mc);
        for (int k = -1; k <= 1; k++) b_line(mx + (float)k * 0.1f * R, mY - 0.08f * R, mx + (float)k * 0.1f * R, mY + 0.08f * R, 0.025f * R, pg_rgb(255, 255, 255));
        break;
    case 4: mouth_curve(mx, mY, R, ca, sa, 0.24f, mood == 2 ? 0.05f : -0.12f, 0.09f, mc); break;
    case 5: b_line(mx - 0.16f * R, mY, mx + 0.16f * R, mY, 0.07f * R, pg_hex(0x1C2438)); break;
    default:
        mouth_curve(mx, mY, R, ca, sa, 0.30f, mood == 3 ? -0.14f : 0.07f, 0.12f, mc);
        b_line(mx - 0.14f * R, mY + 0.03f * R, mx - 0.14f * R, mY + 0.17f * R, 0.09f * R, pg_rgb(255, 255, 240));
        b_line(mx + 0.14f * R, mY + 0.03f * R, mx + 0.14f * R, mY + 0.17f * R, 0.09f * R, pg_rgb(255, 255, 240));
        break;
    }
}

static float blink_open(int seed)
{
    int ph = (int)((pg_ticks() + (uint64_t)seed * 13) % 230);
    return ph < 9 ? fabsf((float)ph - 4.0f) / 4.0f * 0.9f + 0.1f : 1.0f;
}

static void shadow_at(float wx, float wy_bottom, float width, float alpha_k)
{
    float h = wy_bottom - GY;
    if (h < 0) h = 0;
    float a = 0.42f * alpha_k / (1.0f + h / 140.0f);
    b_spr(C_GLOW, SX(wx), SY(GY) + 3, width * 1.4f / (1.0f + h / 400.0f), 14, 0, pg_rgba(8, 20, 30, (uint8_t)(a * 255.0f)));
}

static void draw_piece(const Ent *e)
{
    const PG_Body *b = e->b;
    float x = SX(b->x), y = SY(b->y), ang = -b->angle;
    int cell = e->kind == K_ROCK ? C_ROCK : e->mat == M_STONE ? C_STONE : e->mat == M_GLASS ? C_GLASS : e->h > e->w ? C_WOOD_V : C_WOOD_H;
    float corner = e->mat == M_STONE ? 7 : e->mat == M_GLASS ? 6 : e->kind == K_ROCK ? 10 : 6;
    float dmg = e->kind == K_ROCK ? 0 : 1.0f - e->hp / 100.0f;
    uint8_t shade = (uint8_t)(255.0f - clampf(dmg, 0, 1) * 70.0f);
    PG_Color tint = pg_rgba(shade, shade, shade, 255);
    if (e->hit_t > 12) tint = pg_rgb(255, 255, 255);
    b_nine(cell, x, y, e->w, e->h, ang, corner, tint);
    if (e->kind != K_PIECE) return;
    int stage = (e->hp < 66 ? 1 : 0) + (e->hp < 33 ? 1 : 0);
    if (!stage) return;
    float lng = e->w > e->h ? e->w : e->h, sht = e->w > e->h ? e->h : e->w;
    int n = (int)(lng / 30.0f) + 1;
    float ax = e->w > e->h ? cosf(ang) : -sinf(ang), ay = e->w > e->h ? sinf(ang) : cosf(ang);
    float sz = clampf(sht * 1.15f, 14, 34);
    for (int i = 0; i < n; i++) {
        if (stage == 1 && (i & 1)) continue;
        float t = (((float)i + 0.5f) / (float)n - 0.5f) * lng * 0.9f;
        b_spr(C_CRACK0 + (e->seed + i) % 3, x + ax * t, y + ay * t, sz, sz, ang + (float)((e->seed + i * 7) % 5) * 0.6f, pg_rgba(255, 255, 255, 230));
    }
}

static int nearest_ball(float x, float y, float *bx, float *by, float *dist)
{
    int found = 0;
    float best = 1e9f;
    for (int i = 0; i < MAXENT; i++) {
        const Ent *e = &ents[i];
        if (!e->used || e->kind != K_BALL || !e->b) continue;
        float d = hypotf(e->b->x - x, e->b->y - y);
        if (d < best) { best = d; *bx = e->b->x; *by = e->b->y; found = 1; }
    }
    *dist = best;
    return found;
}

static void draw_enemy(const Ent *e, float tm)
{
    const PG_Body *b = e->b;
    float R = EN_R[e->sub], rs = e->sub == 0 ? 25.0f : 26.0f, s = R / rs;
    float x = SX(b->x), y = SY(b->y), rot = -b->angle * 0.3f;
    float bx, by, dist;
    int ball = nearest_ball(b->x, b->y, &bx, &by, &dist);
    float tx = ball ? bx : PIV_X, ty = ball ? by : PIV_Y;
    float lx = tx - b->x, ly = -(ty - b->y), ll = hypotf(lx, ly);
    if (ll > 1) { lx /= ll; ly /= ll; }
    int mood = 0;
    if (mode == MD_AGAIN) mood = 3;
    else if (e->hit_t > 0 || e->hp < 45) mood = 2;
    else if (ball && dist < 330) mood = 1;
    float br = 1.0f + 0.025f * sinf(tm * 3.0f + (float)e->seed);
    float sx = br, sy = 1.0f / br;
    if (e->hit_t > 0) { sx = 1.1f; sy = 0.9f; }
    if (mode == MD_AGAIN) { float j = fabsf(sinf(tm * 9.0f + (float)e->seed)) * 5.0f; y -= j; }
    shadow_at(b->x, b->y - R, R * 2.2f, 1.0f);
    b_spr(C_EN0 + e->sub, x, y - 4.0f * s, 64 * s * sx, 64 * s * sy, rot, pg_rgb(255, 255, 255));
    face(4 + e->sub, x, y, R, rot, lx, ly, blink_open(e->seed), mood, tm, 0);
}

static void draw_ball_at(int type, float x, float y, float R, float vx, float vy, const Ent *e, float tm, int mood)
{
    float s = R / 26.0f, ang = 0, sxf = 1, syf = 1;
    float sp = hypotf(vx, vy);
    if (e && e->squash > 0.05f) { ang = e->sqa; sxf = 1 - 0.25f * e->squash; syf = 1.0f / sxf; }
    else if (sp > 200) { ang = atan2f(-vy, vx); float st = clampf(sp / 4500.0f, 0, 0.18f); sxf = 1 + st; syf = 1.0f / sxf; }
    b_spr(C_BALL0 + type, x, y - 2.0f * s, 64 * s * sxf, 64 * s * syf, ang, pg_rgb(255, 255, 255));
    float tilt = sp > 200 ? clampf(atan2f(-vy, vx) * 0.5f, -0.7f, 0.7f) : 0;
    float lk = sp > 200 ? 1.0f : 0.8f;
    face(type, x, y, R, tilt, lk, sp > 200 ? clampf(-vy / sp, -1, 1) * 0.5f : 0.1f, blink_open(e ? e->seed : 5), mood, tm, 0);
}

static void draw_cannon(float tm, int pass)
{
    float px = SX(PIV_X), py = SY(PIV_Y);
    float ca = cosf(cannon_ang), sa = sinf(cannon_ang);
    if (pass == 0) {
        shadow_at(PIV_X, GY, 120, 1.0f);
        b_spr(C_WHEEL, px - 2, SY(GY) - 22, 46, 46, -recoil * 0.4f, pg_rgb(255, 255, 255));
        b_nine(C_WOOD_H, px - 4, SY(GY) - 40, 74, 24, 0, 6, pg_rgb(255, 255, 255));
        b_nine(C_WOOD_H, px - 4, SY(GY) - 52, 46, 22, 0, 6, pg_rgb(235, 225, 215));
    } else {
        float d = 48.0f - 22.0f - recoil * 8.0f;
        b_spr(C_BARREL, px + ca * d, py - sa * d, 96, 40, -cannon_ang, pg_rgb(255, 255, 255));
        b_spr(C_DISC, px, py, 26, 26, 0, pg_hex(0x7A4A1C));
        b_spr(C_DISC, px - 1, py - 1, 18, 18, 0, pg_hex(0xE8B050));
        b_spr(C_DISC, px - 3, py - 3, 6, 6, 0, pg_rgba(255, 255, 255, 200));
        if (cannon_loaded && balls_used < LV->nb) {   /* the next ball sits in the muzzle, face first */
            int type = LV->balls[balls_used];
            float R = BALLT[type].r * clampf(load_anim * 1.2f, 0.01f, 1.0f);
            float dd = MUZ + 2 - recoil * 8;
            draw_ball_at(type, px + ca * dd, py - sa * dd, R, 0, 0, NULL, tm, aim_id >= 0 ? 4 : 0);
        }
    }
}

static int trajectory(float vx, float vy, float alpha, float phase)
{
    float mx, my;
    float ang = atan2f(vy, vx);
    muzzle(ang, &mx, &my);
    int shown = 0;
    for (int k = 1; k <= 30; k++) {
        float t = ((float)k + phase) * 0.055f;
        float x = mx + vx * t, y = my + vy * t - 450.0f * t * t;
        if (y < GY + 3 || x > 700) break;
        int hit = 0;
        for (int i = 0; i < MAXENT && !hit; i++) {
            const Ent *e = &ents[i];
            if (e->used && e->b && e->kind != K_BALL && pg_body_contains(e->b, x, y)) hit = 1;
        }
        float fade = 1.0f - (float)k / 36.0f;
        float sz = 4.5f + 4.5f * fade;
        b_spr(C_DISC, SX(x), SY(y), sz + 3.0f, sz + 3.0f, 0, pg_rgba(20, 30, 70, (uint8_t)(90.0f * alpha * fade)));
        b_spr(C_DISC, SX(x), SY(y), sz, sz, 0, pg_rgba(255, 255, 255, (uint8_t)(255.0f * alpha * (0.5f + 0.5f * fade))));
        shown++;
        if (hit) {
            b_spr(C_STAR, SX(x), SY(y), 22, 22, pg_time() * 2.0f, pg_rgba(255, 220, 90, (uint8_t)(220.0f * alpha)));
            break;
        }
    }
    return shown;
}

static int demo_vec(float *vx, float *vy, float *fx, float *fy, float *alpha)
{
    if (select_open || mode != MD_PLAY || !cannon_loaded || aim_id >= 0 || idle_t < 150) return 0;
    int ph = (idle_t - 150) % 170;
    float p = clampf(((float)ph - 20.0f) / 70.0f, 0, 1);
    p = p * p * (3 - 2 * p);
    *fx = 520.0f - 150.0f * p; *fy = 250.0f + 80.0f * p;
    *alpha = clampf((float)ph / 15.0f, 0, 1) * clampf((float)(150 - ph) / 20.0f, 0, 1);
    float dx = -150.0f * p, dy = -80.0f * p, len = hypotf(dx, dy);
    if (len < 22) { *vx = 0; *vy = 0; return 1; }
    float sp = clampf(len * 5.4f, 450, 1250);
    *vx = -dx / len * sp; *vy = -dy / len * sp;
    return 1;
}

static void draw_hud_queue(float tm)
{
    int hm = mode == MD_CLEAR ? 3 : 0;
    for (int i = 0; i < LV->nb; i++) {
        float x = 44.0f + (float)i * 46.0f, y = 490.0f;
        int type = LV->balls[i];
        float R = 17.0f * (BALLT[type].r > 20 ? 1.05f : BALLT[type].r < 14 ? 0.8f : 0.95f);
        if (i < balls_used) {
            b_spr(C_RING, x, y, 38, 38, 0, pg_rgba(255, 255, 255, 70));
        } else {
            float bob = i == balls_used && cannon_loaded ? 0 : sinf(tm * 3.0f + (float)i) * 1.5f;
            b_spr(C_GLOW, x, y + 12, 40, 10, 0, pg_rgba(0, 0, 0, 90));
            draw_ball_at(type, x, y + bob, R, 0, 0, NULL, tm, hm);
        }
    }
}

static void draw_buttons(void)
{
    for (int i = 0; i < NBTN; i++) {
        PG_Color c = i == BT_RETRY ? pg_hex(0xE8A020) : pg_hex(0x2F86E8);
        if (i == BT_SELECT && select_open) c = pg_hex(0x38C060);
        b_spr(C_GLOW, BTN_X[i], BTN_Y + 8, BTN_W + 24, 34, 0, pg_rgba(0, 0, 0, 120));
        b_nine(C_BTN, BTN_X[i], BTN_Y, BTN_W, BTN_H, 0, 14, c);
        b_spr(i == BT_RETRY ? C_I_RETRY : C_I_GRID, BTN_X[i], BTN_Y - 2, 62, 62, 0, pg_rgb(255, 255, 255));
    }
}

static void draw_star_big(float x, float y, float sz, int earned, float rot)
{
    if (earned) {
        b_spr(C_STAR, x, y + 3, sz * 1.06f, sz * 1.06f, rot, pg_hex(0xA05A00));
        b_spr(C_STAR, x, y, sz, sz, rot, pg_hex(0xFFD02A));
    } else {
        b_spr(C_STAR, x, y, sz, sz, rot, pg_rgba(70, 80, 100, 230));
    }
}

static void render(SDL_Renderer *r)
{
    if (dbg == 2) return;   /* AB_FAST: skip drawing in long headless balance runs */
    float tm = pg_time();
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    b_begin();
    draw_backdrop(tm);

    /* ground */
    for (int i = -1; i < 16; i++) b_spr(C_GROUND, 32.0f + (float)i * 64.0f, 460, 64, 64, 0, pg_rgb(255, 255, 255));
    b_grad(0, 491, 960, 540, pg_hex(0x4E3220), pg_hex(0x26160C));
    static const float bush_x[3] = { 205, 480, 935 };
    for (int i = 0; i < 3; i++) b_spr(C_BUSH, bush_x[i], 417 + sinf(tm * 0.8f + (float)i) * 0.6f, 62, 31, 0, pg_rgba(210, 235, 220, 255));

    draw_cannon(tm, 0);
    for (int i = 0; i < MAXENT; i++) {
        const Ent *e = &ents[i];
        if (!e->used || !e->b) continue;
        if (e->kind == K_ROCK || (e->kind == K_PIECE && e->mat != M_GLASS)) {
            if (e->kind == K_PIECE) shadow_at(e->b->x, e->b->y - fmaxf(e->w, e->h) * 0.5f, e->w > e->h ? e->w : e->h, 0.7f);
            draw_piece(e);
        }
    }
    for (int i = 0; i < MAXENT; i++) if (ents[i].used && ents[i].b && ents[i].kind == K_ENEMY) draw_enemy(&ents[i], tm);
    for (int i = 0; i < MAXENT; i++) if (ents[i].used && ents[i].b && ents[i].kind == K_PIECE && ents[i].mat == M_GLASS) draw_piece(&ents[i]);
    draw_cannon(tm, 1);

    /* flying balls, trails and the "tap now" cue */
    for (int i = 0; i < MAXENT; i++) {
        const Ent *e = &ents[i];
        if (!e->used || !e->b || e->kind != K_BALL) continue;
        const PG_Body *b = e->b;
        for (int k = 1; k < e->trn; k++) {
            float a = 0.35f * (1.0f - (float)k / 10.0f);
            b_spr(C_GLOW, SX(e->tr[k][0]), SY(e->tr[k][1]), BALLT[e->sub].r * 2.2f, BALLT[e->sub].r * 2.2f, 0, col_u(BALLT[e->sub].col, a));
        }
        shadow_at(b->x, b->y - BALLT[e->sub].r, BALLT[e->sub].r * 2.0f, 0.8f);
        draw_ball_at(e->sub, SX(b->x), SY(b->y), b->radius, b->vx, b->vy, e, tm, pg_body_speed(b) > 250 ? 4 : 0);
        if (!e->special_used && e->age > 10) {
            float pulse = 0.5f + 0.5f * sinf(tm * 9.0f);
            b_spr(C_RING, SX(b->x), SY(b->y), b->radius * (3.0f + pulse * 0.7f), b->radius * (3.0f + pulse * 0.7f), 0, col_u(0xFFFFFF, 0.55f * pulse + 0.15f));
            if (specials_used_total < 2 && e->age > 20 && e->age < 150) {
                float tap = fmaxf(0.0f, sinf(tm * 7.0f));
                b_spr(C_HAND, SX(b->x) + 26, SY(b->y) + 60 - tap * 12, 44, 55, 0.0f, pg_rgba(255, 255, 255, 235));
            }
        }
    }

    /* aiming feedback */
    float dvx, dvy, dfx, dfy, dal;
    if (aim_id >= 0) {
        float vx, vy; int ok;
        aim_vec(&vx, &vy, &ok);
        b_line(aim_sx, aim_sy, aim_cx, aim_cy, 4, pg_rgba(255, 255, 255, 70));
        b_spr(C_RING, aim_sx, aim_sy, 40, 40, 0, pg_rgba(255, 255, 255, 120));
        b_spr(C_RING, aim_cx, aim_cy, 64, 64, 0, pg_rgba(255, 240, 160, 200));
        if (ok) trajectory(vx, vy, 1.0f, fmodf(tm * 6.0f, 1.0f));
    } else if (demo_vec(&dvx, &dvy, &dfx, &dfy, &dal)) {
        if (dvx != 0 || dvy != 0) trajectory(dvx, dvy, dal * 0.8f, fmodf(tm * 6.0f, 1.0f));
        b_spr(C_RING, dfx, dfy, 52, 52, 0, pg_rgba(255, 255, 255, (uint8_t)(110.0f * dal)));
        b_spr(C_HAND, dfx + 3, dfy + 36, 70, 88, 0, pg_rgba(255, 255, 255, (uint8_t)(235.0f * dal)));
    }

    /* grass fringe in front of the feet, particles */
    for (int i = -1; i < 16; i++) b_spr_part(C_GROUND, 0, 0, 1, 8.0f / 64.0f, 32.0f + (float)i * 64.0f, 432, 64, 8, 0, pg_rgb(255, 255, 255));
    for (int i = 0; i < MAXP; i++) {
        const Part *p = &parts[i];
        if (p->life <= 0 || p->kind == P_SPARK) continue;
        float k = p->life / p->max;
        switch (p->kind) {
        case P_STAR: b_spr(C_STAR, p->x, p->y, p->size * (k > 0.3f ? 1.0f : k / 0.3f), p->size * (k > 0.3f ? 1.0f : k / 0.3f), p->rot, p->c); break;
        case P_DUST: b_spr(C_GLOW, p->x, p->y, p->size * 2.0f, p->size * 2.0f, 0, pg_alpha(p->c, p->c.a / 255.0f * k)); break;
        case P_CHIP: b_spr(C_WHITE, p->x, p->y, p->size, p->size * 0.62f, p->rot, pg_alpha(p->c, k > 0.25f ? 1.0f : k / 0.25f)); break;
        case P_RING: b_spr(C_RING, p->x, p->y, p->size * 2, p->size * 2, 0, pg_alpha(p->c, p->c.a / 255.0f * k)); break;
        case P_GHOST: {
            float g = 1.0f + (1.0f - k) * 0.5f;
            b_spr(C_EN0 + p->sub, p->x, p->y, p->size * g, p->size * g, p->rot, pg_rgba(255, 255, 255, (uint8_t)(255.0f * k)));
            break; }
        default: break;
        }
    }
    b_flush(r, 0);

    /* additive pass: glows and sparks */
    for (int i = 0; i < MAXP; i++) {
        const Part *p = &parts[i];
        if (p->life <= 0) continue;
        float k = p->life / p->max;
        if (p->kind == P_SPARK) b_spr(C_GLOW, p->x, p->y, p->size * 2 * k, p->size * 2 * k, 0, pg_alpha(p->c, k));
        else if (p->kind == P_STAR) b_spr(C_GLOW, p->x, p->y, p->size * 2.2f * k, p->size * 2.2f * k, 0, pg_alpha(p->c, 0.45f * k));
    }
    b_spr(C_GLOW, SX(PIV_X) + cosf(cannon_ang) * MUZ, SY(PIV_Y) - sinf(cannon_ang) * MUZ, 50, 50, 0, pg_rgba(255, 220, 140, (uint8_t)(recoil * 220.0f)));
    b_flush(r, 1);

    /* HUD */
    draw_hud_queue(tm);
    draw_buttons();
    {   /* top centre: level number plate and one little face per enemy */
        float pw = 120.0f + (float)n_en * 30.0f;
        b_nine(C_BTN, 480, 32, pw, 46, 0, 12, pg_rgba(24, 34, 60, 215));
        for (int i = 0; i < n_en; i++) {
            const Ent *e = &ents[en_idx[i]];
            int alive = e->used && e->kind == K_ENEMY;
            float x = 480.0f + 36.0f + ((float)i - ((float)n_en - 1.0f) * 0.5f) * 30.0f;
            int sub = alive ? e->sub : 1;
            b_spr(C_EN0 + sub, x, 32, 30, 30, 0, alive ? pg_rgb(255, 255, 255) : pg_rgba(60, 70, 90, 140));
        }
    }
    if (mode == MD_CLEAR) {
        b_grad(0, 0, 960, 540, pg_rgba(0, 0, 20, 90), pg_rgba(0, 0, 20, 130));
        b_nine(C_BTN, 480, 235, 452, 202, 0, 16, pg_hex(0xFFC030));
        b_nine(C_BTN, 480, 235, 440, 190, 0, 14, pg_rgba(24, 34, 70, 245));
        for (int k = 0; k < 3; k++) {
            float t = clampf(((float)mode_t_ - 28.0f - (float)k * 22.0f) / 16.0f, 0, 1);
            float e = t < 1 ? 1.0f + 2.7f * (t - 1) * (t - 1) * (t - 1) + 1.7f * (t - 1) * (t - 1) : 1.0f;
            float sz = 110.0f * (t > 0 ? e : 0.0f) * (k == 1 ? 1.12f : 1.0f);
            draw_star_big(480.0f + ((float)k - 1.0f) * 125.0f, 240.0f - (k == 1 ? 8.0f : 0.0f), sz, k < stars_now, (float)(k - 1) * 0.12f);
        }
    } else if (mode == MD_AGAIN) {
        float p = 1.0f + 0.08f * sinf(tm * 5.0f);
        b_grad(0, 0, 960, 540, pg_rgba(0, 0, 20, 60), pg_rgba(0, 0, 20, 90));
        b_nine(C_BTN, 480, 235, 242, 212, 0, 16, pg_hex(0x2F86E8));
        b_nine(C_BTN, 480, 235, 230, 200, 0, 14, pg_rgba(24, 34, 70, 235));
        b_spr(C_I_RETRY, 480, 235, 130 * p, 130 * p, tm * 0.6f, pg_hex(0xFFC030));
    }
    if (select_open) {
        b_grad(0, 0, 960, 540, pg_rgba(5, 10, 30, 190), pg_rgba(5, 10, 30, 210));
        b_nine(C_BTN, 480, 273, 900, 345, 0, 14, pg_rgba(30, 44, 86, 240));
        for (int k = 0; k < N_LEVELS; k++) {
            float cx = 69.0f + (float)(k % 5) * 168.0f + 75.0f, cy = 135.0f + (float)(k / 5) * 148.0f + 65.0f;
            int locked = k >= max_unlocked;
            PG_Color c = locked ? pg_hex(0x4A5068) : stars_of[k] ? pg_hex(0x38B870) : pg_hex(0x3A86F0);
            if (k == cur) b_nine(C_BTN, cx, cy, 160, 140, 0, 14, pg_hex(0xFFD02A));
            b_nine(C_BTN, cx, cy, 150, 130, 0, 12, c);
            if (locked) b_spr(C_I_LOCK, cx, cy + 8, 60, 60, 0, pg_rgba(255, 255, 255, 190));
            else {
                for (int j = 0; j < LEVELS[k].nb; j++)
                    b_spr(C_BALL0 + LEVELS[k].balls[j], cx + ((float)j - ((float)LEVELS[k].nb - 1.0f) * 0.5f) * 25.0f, cy + 8, 24, 24, 0, pg_rgb(255, 255, 255));
                for (int j = 0; j < 3; j++) draw_star_big(cx + ((float)j - 1.0f) * 34.0f, cy + 42, 30, j < stars_of[k], 0);
            }
        }
    }
    b_flush(r, 0);

    if (select_open) {
        for (int k = 0; k < N_LEVELS; k++) {
            float cx = 69.0f + (float)(k % 5) * 168.0f + 75.0f, cy = 135.0f + (float)(k / 5) * 148.0f + 65.0f;
            char s[8];
            SDL_snprintf(s, sizeof s, "%d", k + 1);
            int tw = pg_text_width_px(s, 5);
            pg_text(r, cx - (float)tw * 0.5f + 2, cy - 55 + 2, 5, pg_rgba(0, 0, 0, 120), "%s", s);
            pg_text(r, cx - (float)tw * 0.5f, cy - 55, 5, pg_rgb(255, 255, 255), "%s", s);
        }
    } else {
        char s[8];
        SDL_snprintf(s, sizeof s, "%d", cur + 1);
        pg_text(r, 480.0f - 36.0f - (float)pg_text_width_px(s, 3), 20, 3, pg_rgb(255, 255, 255), "%s", s);
    }
}

static int init(SDL_Renderer *r)
{
    if (art_init(r) != 0) return -1;
    dbg = SDL_getenv("AB_DEBUG") != NULL;
    if (dbg && SDL_getenv("AB_FAST")) dbg = 2;
    W = pg_world_new(0, -900);
    if (!W) pg_fatal("angry-balls: cannot create the physics world");
    pg_world_set_quality(W, 3, 12);
    pg_world_set_contact_fn(W, on_contact, NULL);
    const char *lv = SDL_getenv("AB_LEVEL");
    int start = 0;
    if (lv) { start = atoi(lv) - 1; max_unlocked = N_LEVELS; }
    for (int i = 0; i < PG_MAX_TOUCH; i++) btn_down[i] = -1;
    load_level(start);
    if (SDL_getenv("AB_SELECT")) select_open = 1;
    return 0;
}

static void shutdown(void)
{
    if (W) pg_world_free(W);
    W = NULL;
    art_free();
}

static const PG_Game game = { "angry-balls", "Angry Balls", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
