/* Rail Rush - an on-rails 3D arcade game for the Pi touch frame, in the spirit of a light-gun arcade shooter, without
 * guns: a stunt-robot academy where tapping a pop-up target hits it with a splash of paint.
 *
 * Flow: title (ARCADE / SMASH) -> story pictures -> area card -> play (travel, stop, travel ...) -> results.
 * The camera rides a rail through each stage and stops at covers; targets pop up, wind up, and throw harmless paint blobs.
 * ARCADE: 8 charges, hold the DUCK button to hide behind cover and recharge, 4 shield cells, a countdown per stop.
 * SMASH: no reload, no duck, nothing to lose - the countdown only decides when the stop ends.
 * Level data is in levels.c, art in art.c. Everything here is the rules, the camera, the HUD and the story panels. */
#include "game.h"
#include <stdio.h>
#include <string.h>

#define MAXT 20
#define MAXB 16
#define MAXP 240
#define MAXSPLAT 6
#define MAXRIP 16
#define MAXCHG 8
#define MAXSH 4
#define MAXDEF 16
#define FOV 52.0f

typedef enum { ST_TITLE, ST_STORY, ST_CARD, ST_PLAY, ST_RESULT } State;
typedef enum { PH_TRAVEL, PH_STOP, PH_CLEAR, PH_FINISH, PH_FAIL } Phase;
enum { T_CLOSED, T_RISE, T_UP, T_WIND, T_RECOVER, T_RETREAT, T_FLIP };
enum { K_POD = 3 };
enum { P_STAR, P_GLOW, P_RING, P_BLOB, P_MESH, P_CONFETTI };

typedef struct { float x, y, z, yaw, pitch; } Pose;
typedef struct {
    uint8_t used, kind, cover, tint, st, demo, pod;
    float t, lx, ld, x, z, y0, face, vx, life, wind, hp, pop, flash, arm, hov;
} Target;
typedef struct { uint8_t used, big; PG_V3 p0; float t, dur, hit_r; PG_Color c; } Blob;
typedef struct { PG_V3 p, v; float life, max, size, rot, rotv, grav; uint8_t type, mesh, tex; PG_Color c; } Part;
typedef struct { float x, y, life, rot, scale; PG_Color c; } Splat;
typedef struct { float x, y, t; uint8_t hit; } Ripple;
typedef struct { float x, y, w, h; } Rect;

static const PG_Color PAL[5] = { { 70, 150, 255, 255 }, { 255, 74, 60, 255 }, { 70, 224, 120, 255 }, { 255, 166, 44, 255 }, { 176, 96, 255, 255 } };

static struct {
    State state; Phase phase; int mode, lv, stop;
    float st_t, pt, banner_t, clear_t, state_t, story_t, shake, invul, duck, duck_t, play_t, total_t;
    int story;
    uint8_t spawned[MAXDEF]; int nspawned;
    float fx, fz, rx, rz, ex, ez;               /* frame of the current stop */
    Pose from, to; float travel; int expired; int cues;
    int hits, taps, down, total, combo, charges, shield, stars, failed, newbest;
    float recharge_t; int was_ducked;
    float cue_t, warn_t, hurt_t, empty_t, demo_t, hint_t, touch_idle;
    int finish_sfx;
} G;

static Target tg[MAXT];
static Blob bl[MAXB];
static Part pt_[MAXP];
static Splat sp[MAXSPLAT];
static Ripple rp[MAXRIP];
static Scene scene;
static struct { int on, phase, dead; float t, dead_t, x, z, face; int pod[3]; } B;
static struct { int delay; int step; } snd[8];
static struct { PG_Camera cam; PG_V3 eye, fwd, right, up; float focal; } C;
static Pose cur_pose;

/* ------------------------------------------------------------------ small helpers */
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float smoother(float u) { u = clampf(u, 0, 1); return u * u * u * (u * (u * 6 - 15) + 10); }
static float ease_back(float u) { u = clampf(u, 0, 1); float c = 1.9f; float k = u - 1; return 1 + (c + 1) * k * k * k + c * k * k; }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static PG_Color pal_c(int i, float white) { PG_Color c = PAL[i % 5]; return pg_color_lerp(c, pg_rgb(255, 255, 255), white); }

static PG_M4 mT(float x, float y, float z, float ry, float sx, float sy, float sz)
{
    return pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_mul(pg_m4_rot_y(ry), pg_m4_scale(sx, sy, sz)));
}
static void obj(int m, int t, PG_M4 M, PG_Color tint, unsigned fl) { pg3d_mesh(mesh[m], tx[t], &M, tint, fl); }

static const LevelDef *LV(void) { return &LEVELS[G.lv]; }
static const StopDef *SD(void) { return &LEVELS[G.lv].stops[G.stop]; }

static Pose stop_pose(int lv, int i)
{
    const StopDef *s = &LEVELS[lv].stops[i];
    return (Pose){ s->ex, EYE_H, s->ez, s->yaw, s->pitch };
}

static void cam_set(Pose p, float fov)
{
    float cp = cosf(p.pitch);
    C.eye = pg_v3(p.x, p.y, p.z);
    PG_V3 dir = pg_v3(sinf(p.yaw) * cp, -sinf(p.pitch), -cosf(p.yaw) * cp);
    C.cam.eye = C.eye; C.cam.target = pg_v3_add(C.eye, pg_v3_scale(dir, 500)); C.cam.up = pg_v3(0, 1, 0);
    C.cam.fov_deg = fov; C.cam.near = 10; C.cam.far = 7000;
    C.fwd = pg_v3_norm(dir); C.right = pg_v3_norm(pg_v3_cross(C.fwd, C.cam.up)); C.up = pg_v3_cross(C.right, C.fwd);
    C.focal = (PG_H * 0.5f) / tanf(fov * 0.5f * PG_PI / 180.0f);
}
static int proj(PG_V3 p, float *sx, float *sy, float *depth)
{
    PG_V3 d = pg_v3_sub(p, C.eye);
    float z = pg_v3_dot(d, C.fwd);
    if (z < 1) return 0;
    *sx = PG_W * 0.5f + pg_v3_dot(d, C.right) / z * C.focal;
    *sy = PG_H * 0.5f - pg_v3_dot(d, C.up) / z * C.focal;
    *depth = z;
    return 1;
}

/* ------------------------------------------------------------------ sound (only for real events) */
static void sfx_pop(int combo) { pg_sfx_pop(0.5f); pg_sfx_chime(combo % 8, 0.35f); }
static void jingle(int base)       /* level clear: a rising little tune, queued so it plays over time */
{
    for (int i = 0; i < 5; i++) { snd[i].delay = 1 + i * 9; snd[i].step = base + i + (i > 2); }
    for (int i = 5; i < 8; i++) snd[i].delay = 0;
}
static void snd_update(void)
{
    for (int i = 0; i < 8; i++) if (snd[i].delay > 0 && --snd[i].delay == 0) pg_sfx_chime(snd[i].step, 0.45f);
}

/* ------------------------------------------------------------------ particles */
static Part *newpart(void)
{
    for (int i = 0; i < MAXP; i++) if (pt_[i].life <= 0) return &pt_[i];
    return NULL;
}
static void part(int type, PG_V3 p, PG_V3 v, float life, float size, PG_Color c, float grav)
{
    Part *q = newpart(); if (!q) return;
    *q = (Part){ p, v, life, life, size, pg_rand_range(0, PG_TAU), pg_rand_range(-6, 6), grav, (uint8_t)type, 0, 0, c };
}
static void shard(int m, int tex, PG_V3 p, float size, PG_Color c)
{
    Part *q = newpart(); if (!q) return;
    float a = pg_rand_range(0, PG_TAU), s = pg_rand_range(90, 260);
    *q = (Part){ p, pg_v3(cosf(a) * s, pg_rand_range(120, 340), sinf(a) * s * 0.6f), 1.5f, 1.5f, size, pg_rand_range(0, PG_TAU), pg_rand_range(-8, 8), 700, P_MESH, (uint8_t)m, (uint8_t)tex, c };
}
static void burst(PG_V3 p, PG_Color c, float size, int n)
{
    part(P_RING, p, pg_v3(0, 0, 0), 0.45f, size * 1.6f, c, 0);
    part(P_GLOW, p, pg_v3(0, 0, 0), 0.4f, size * 3.0f, c, 0);
    for (int i = 0; i < n; i++) {
        float a = pg_rand_range(0, PG_TAU), s = pg_rand_range(80, 280);
        PG_V3 v = pg_v3(cosf(a) * s, sinf(a) * s + 60, pg_rand_range(-60, 90));
        part(i & 1 ? P_STAR : P_BLOB, p, v, pg_rand_range(0.5f, 0.9f), size * pg_rand_range(0.22f, 0.4f), i & 1 ? pg_rgb(255, 240, 150) : c, 420);
    }
}
static void confetti(PG_V3 p, int n, float spread)
{
    for (int i = 0; i < n; i++) {
        PG_V3 v = pg_v3(pg_rand_range(-spread, spread), pg_rand_range(150, 420), pg_rand_range(-spread, spread) * 0.5f);
        part(P_CONFETTI, p, v, pg_rand_range(1.6f, 2.6f), pg_rand_range(10, 18), pg_hsv(pg_rand_range(0, 360), 0.75f, 1), 260);
    }
}
static void parts_update(void)
{
    for (int i = 0; i < MAXP; i++) {
        Part *q = &pt_[i]; if (q->life <= 0) continue;
        q->v.y -= q->grav * PG_DT; q->p = pg_v3_add(q->p, pg_v3_scale(q->v, PG_DT)); q->rot += q->rotv * PG_DT; q->life -= PG_DT;
        if (q->type == P_CONFETTI) { q->v.x *= 0.985f; q->v.z *= 0.985f; if (q->v.y < -90) q->v.y = -90; }
        if (q->p.y < 2 && q->type != P_CONFETTI && q->type != P_GLOW && q->type != P_RING) { q->p.y = 2; q->v.y *= -0.3f; q->v.x *= 0.7f; q->v.z *= 0.7f; }
    }
}

/* ------------------------------------------------------------------ targets */
static void frame_set(const StopDef *s)
{
    G.ex = s->ex; G.ez = s->ez;
    G.fx = sinf(s->yaw); G.fz = -cosf(s->yaw); G.rx = cosf(s->yaw); G.rz = sinf(s->yaw);
}
static void tgt_world(Target *t)
{
    t->x = G.ex + G.fx * t->ld + G.rx * t->lx;
    t->z = G.ez + G.fz * t->ld + G.rz * t->lx;
    t->face = atan2f(G.ex - t->x, G.ez - t->z);
}
static float cover_h(const Target *t) { return t->cover ? cover_art[t->cover].h : 0; }

static Target *spawn_target(int kind, int cover, float lx, float ld, float hover, int tint, float life, float wind, float vx, int demo)
{
    for (int i = 0; i < MAXT; i++) if (!tg[i].used) {
        Target *t = &tg[i];
        memset(t, 0, sizeof *t);
        t->used = 1; t->kind = (uint8_t)kind; t->cover = (uint8_t)cover; t->tint = (uint8_t)tint; t->st = T_RISE; t->demo = (uint8_t)demo;
        t->lx = lx; t->ld = ld; t->vx = vx; t->life = life; t->wind = wind; t->hov = hover; t->hp = 1;
        tgt_world(t);
        t->y0 = kind == K_DRONE ? hover : cover_h(t) - 20;
        return t;
    }
    return NULL;
}

static PG_V3 tgt_center(const Target *t)
{
    float h = t->kind == K_BOT ? 95 : t->kind == K_BOARD ? 80 : 0;
    float bob = t->kind == K_DRONE ? sinf(pg_time() * 2.3f + t->lx) * 9 : 0;
    float up = t->kind == K_POD ? 0 : h * t->pop;
    return pg_v3(t->x, t->y0 + up + bob, t->z);
}
static float tgt_radius(const Target *t)
{
    float r = t->kind == K_BOT ? 62 : t->kind == K_BOARD ? 60 : t->kind == K_DRONE ? 58 : 66;
    return G.mode == 1 ? r * 1.15f : r;
}
static int tgt_hittable(const Target *t)
{
    if (!t->used || t->st == T_CLOSED || t->st == T_RETREAT || t->st == T_FLIP) return 0;
    return t->st != T_RISE || t->pop > 0.55f;
}

static void throw_blob(PG_V3 from, int big, PG_Color c)
{
    for (int i = 0; i < MAXB; i++) if (!bl[i].used) {
        bl[i] = (Blob){ 1, (uint8_t)big, from, 0, big ? 1.15f : 0.95f, big ? 62 : 46, c };
        return;
    }
}

static void warn_sound(void)
{
    if (G.warn_t > 0) return;
    G.warn_t = 0.35f;
    pg_tone(PG_WAVE_TRI, 360, 250, 220, 0.3f);
}

static void kill_target(Target *t, int by_player)
{
    PG_V3 c = tgt_center(t);
    PG_Color col = pal_c(t->tint, 0.2f);
    (void)by_player;
    if (!t->demo) { G.down++; G.combo++; }
    sfx_pop(G.combo);
    burst(c, col, t->kind == K_POD ? 110 : 80, 9);
    if (t->kind == K_BOT) {
        for (int i = 0; i < 4; i++) shard(M_SHARD_BOX, TX_BOT, c, 1.0f, col);
        shard(M_SHARD_SPH, TX_BOT, pg_v3(c.x, c.y + 40, c.z), 2.2f, pg_rgb(255, 255, 255));
        shard(M_SHARD_SPH, TX_BOT, pg_v3(c.x, c.y + 40, c.z), 1.2f, col);
    } else if (t->kind == K_DRONE) {
        for (int i = 0; i < 3; i++) shard(M_SHARD_BOX, TX_BOT, c, 1.0f, col);
        shard(M_ROTOR, TX_BOT, c, 1.0f, pg_rgb(255, 255, 255)); shard(M_ROTOR, TX_BOT, c, 1.0f, pg_rgb(255, 255, 255));
        shard(M_SHARD_SPH, TX_BOT, c, 1.6f, col);
    } else if (t->kind == K_BOARD) {
        for (int i = 0; i < 3; i++) shard(M_SHARD_BOX, TX_CRATE, c, 0.8f, pg_rgb(255, 255, 255));
        t->st = T_FLIP; t->t = 0; return;
    } else {                                       /* pod: lid closes, machine groans no more */
        for (int i = 0; i < 5; i++) shard(M_SHARD_SPH, TX_BOSS, c, 1.4f, col);
        t->st = T_CLOSED; t->t = 0; t->pop = 0;
        B.phase++; B.t = 0;
        if (B.phase >= 3) { B.dead = 1; B.dead_t = 0; }
        return;
    }
    t->used = 0;
}

static void blob_land(Blob *b)
{
    if (G.mode == 0 && G.duck > 0.7f) {
        /* hits the cover: a small splat low on the screen, no harm */
        for (int i = MAXSPLAT - 1; i > 0; i--) sp[i] = sp[i - 1];
        sp[0] = (Splat){ pg_rand_range(200, 760), pg_rand_range(330, 420), 2.0f, pg_rand_range(-0.4f, 0.4f), 0.7f, b->c };
        pg_sfx_thud(0.35f);
    } else {
        for (int i = MAXSPLAT - 1; i > 0; i--) sp[i] = sp[i - 1];
        sp[0] = (Splat){ pg_rand_range(220, 740), pg_rand_range(130, 300), 3.0f, pg_rand_range(-0.5f, 0.5f), b->big ? 1.5f : 1.1f, b->c };
        G.shake = 0.8f;
        if (G.invul <= 0) { pg_sfx_squish(0.5f, 0.7f); }
        if (G.mode == 0 && G.invul <= 0) { G.invul = 0.7f; G.combo = 0; G.hurt_t = 0.5f; if (G.shield > 0) G.shield--; if (G.shield <= 0 && G.phase != PH_FAIL && G.phase != PH_FINISH) { G.phase = PH_FAIL; G.pt = 0; G.failed = 1; } }
    }
    b->used = 0;
}

static void target_update(Target *t, int attacks)
{
    float dt = PG_DT;
    t->t += dt;
    if (t->flash > 0) t->flash -= dt;
    if (t->vx != 0 && t->st != T_FLIP) {
        t->lx += t->vx * dt;
        float lim = t->kind == K_DRONE ? 370 : 340;
        if (t->lx > lim) { t->lx = lim; t->vx = -t->vx; } else if (t->lx < -lim) { t->lx = -lim; t->vx = -t->vx; }
        tgt_world(t);
    }
    float assist = G.mode == 1 ? 1.0f : 0.0f;
    PG_V3 hand = tgt_center(t);
    switch (t->st) {
    case T_CLOSED: break;
    case T_RISE:
        t->pop = ease_back(t->t / 0.38f);
        if (t->t >= 0.38f) { t->pop = 1; t->st = T_UP; t->t = 0; }
        break;
    case T_UP: {
        t->pop = 1;
        if (t->kind == K_BOARD) { float life = (t->life > 0 ? t->life : 6) * (1 + assist * 0.5f); if (t->t >= life) { t->st = T_RETREAT; t->t = 0; } }
        else if (attacks && t->t >= t->wind + assist * 1.0f) { t->st = T_WIND; t->t = 0; warn_sound(); }
        else if (!attacks && t->t >= 5) { t->st = T_RETREAT; t->t = 0; }
        if (t->kind == K_POD) { t->life += dt; if (t->life > 12 && t->hp > 1) { t->hp -= 1; t->life = 0; } }
        break; }
    case T_WIND: {
        float tele = (t->tint == 1 ? 0.7f : 0.95f) * (G.mode == 1 ? 1.25f : 1.0f);
        if (t->kind == K_POD) tele = 1.1f;
        t->arm = clampf(t->t / (tele * 0.8f), 0, 1);
        if (t->t >= tele) {
            PG_V3 from = hand; if (t->kind == K_BOT) from.y += 50;
            throw_blob(from, t->kind == K_POD, pal_c(t->tint, 0.1f));
            pg_sfx_whoosh(0.25f);
            t->st = t->kind == K_POD ? T_UP : T_RECOVER; t->t = 0; t->wind = 1.7f;
        }
        break; }
    case T_RECOVER:
        t->arm = clampf(1.0f - t->t / 0.25f, 0, 1);
        if (t->t >= 1.0f) { t->st = T_RETREAT; t->t = 0; }
        break;
    case T_RETREAT:
        t->pop = 1 - smoother(t->t / 0.4f); t->arm = 0;
        if (t->t >= 0.4f) t->used = 0;
        break;
    case T_FLIP:
        t->pop = 1 - smoother(t->t / 0.5f);
        if (t->t >= 0.5f) t->used = 0;
        break;
    }
}

static int active_normal(void)
{
    int n = 0;
    for (int i = 0; i < MAXT; i++) if (tg[i].used && tg[i].kind != K_POD && tg[i].st != T_RETREAT && tg[i].st != T_FLIP) n++;
    return n;
}

static void clear_field(void)
{
    for (int i = 0; i < MAXT; i++) if (tg[i].used && tg[i].st != T_RETREAT && tg[i].st != T_FLIP && tg[i].st != T_CLOSED) { tg[i].st = T_RETREAT; tg[i].t = 0; }
    for (int i = 0; i < MAXB; i++) bl[i].used = 0;
}

/* ------------------------------------------------------------------ shooting */
static void add_ripple(float x, float y, int hit)
{
    for (int i = 0; i < MAXRIP; i++) if (rp[i].t <= 0) { rp[i] = (Ripple){ x, y, 0.28f, (uint8_t)hit }; return; }
}

static void shoot(float x, float y)
{
    if (G.mode == 0) {
        if (G.duck > 0.3f) return;
        if (G.charges <= 0) { G.empty_t = 1.2f; add_ripple(x, y, 0); return; }
        G.charges--;
    }
    G.taps++;
    /* nearest thing under the finger wins; paint blobs in the air first because they are closer */
    int bi = -1, ti = -1; float bd = 1e9f;
    for (int i = 0; i < MAXB; i++) {
        if (!bl[i].used) continue;
        float u = bl[i].t / bl[i].dur;
        PG_V3 p = pg_v3_lerp(bl[i].p0, pg_v3_add(C.eye, pg_v3_add(pg_v3_scale(C.fwd, 30), pg_v3(0, -20, 0))), u);
        float sx, sy, d; if (!proj(p, &sx, &sy, &d)) continue;
        float r = C.focal * bl[i].hit_r / d + 16;
        float dd = hypotf(x - sx, y - sy);
        if (dd < r && d < bd) { bd = d; bi = i; }
    }
    if (bi < 0) for (int i = 0; i < MAXT; i++) {
        Target *t = &tg[i];
        if (!tgt_hittable(t) || t->demo != (G.state == ST_TITLE)) continue;
        PG_V3 c = tgt_center(t); float sx, sy, d; if (!proj(c, &sx, &sy, &d)) continue;
        float r = C.focal * tgt_radius(t) / d + 14;
        if (hypotf(x - sx, y - sy) < r && d < bd) { bd = d; ti = i; }
    }
    if (bi >= 0) {
        Blob *b = &bl[bi];
        float u = b->t / b->dur;
        PG_V3 p = pg_v3_lerp(b->p0, pg_v3_add(C.eye, pg_v3_scale(C.fwd, 30)), u);
        burst(p, b->c, 60, 6); pg_sfx_tap(0.45f);
        b->used = 0; G.hits++; G.combo++; add_ripple(x, y, 1);
    } else if (ti >= 0) {
        Target *t = &tg[ti];
        G.hits++;
        t->hp -= 1; add_ripple(x, y, 1);
        if (t->hp <= 0) kill_target(t, 1);
        else {
            t->flash = 0.18f; G.shake = 0.35f;
            PG_V3 c = tgt_center(t); burst(c, pal_c(t->tint, 0.4f), 70, 5); pg_sfx_thud(0.5f); pg_tone(PG_WAVE_BELL, 700, 520, 180, 0.3f);
        }
    } else { G.combo = 0; add_ripple(x, y, 0); }
}

/* ------------------------------------------------------------------ level flow */
static void begin_travel(void)
{
    G.phase = PH_TRAVEL; G.pt = 0;
    G.to = stop_pose(G.lv, G.stop);
    if (G.stop == 0) {
        G.from = G.to; G.from.z += 900; G.from.x += 260; G.from.y = 340; G.from.pitch = 0.42f; G.from.yaw -= 0.35f;
    } else G.from = stop_pose(G.lv, G.stop - 1);
    G.travel = SD()->travel;
    clear_field();
    G.cue_t = 0;
}

static void begin_stop(void)
{
    const StopDef *s = SD();
    G.phase = PH_STOP; G.st_t = 0; G.expired = 0; G.banner_t = 0.9f;
    memset(G.spawned, 0, sizeof G.spawned); G.nspawned = 0;
    frame_set(s);
    if (s->boss) {
        memset(&B, 0, sizeof B);
        B.on = 1; B.x = s->ex + G.fx * 700; B.z = s->ez + G.fz * 700; B.face = atan2f(G.ex - B.x, G.ez - B.z);
        static const float podx[3] = { -168, 168, 0 }, pody[3] = { 228, 228, 328 }, podz[3] = { 80, 80, 78 };
        for (int i = 0; i < 3; i++) {
            Target *t = spawn_target(K_POD, 0, 0, 0, 0, i == 0 ? 3 : i == 1 ? 4 : 1, 0, 0, 0, 0);
            if (!t) continue;
            t->st = T_CLOSED; t->pod = (uint8_t)(i + 1); t->hp = G.mode == 1 ? 3 : 4; t->pop = 0;
            float cs = cosf(B.face), sn = sinf(B.face);
            t->x = B.x + podx[i] * cs + podz[i] * sn; t->z = B.z - podx[i] * sn + podz[i] * cs; t->y0 = pody[i];
            B.pod[i] = (int)(t - tg);
        }
    }
}

static void start_level(int lv)
{
    G.lv = lv; G.stop = 0;
    level_build(lv, &scene);
    memset(tg, 0, sizeof tg); memset(bl, 0, sizeof bl); memset(pt_, 0, sizeof pt_); memset(sp, 0, sizeof sp); memset(&B, 0, sizeof B);
    G.hits = G.taps = G.down = G.combo = 0; G.charges = MAXCHG; G.shield = MAXSH; G.failed = 0; G.play_t = 0; G.duck = 0;
    G.total = 0;
    for (int i = 0; i < LEVELS[lv].nstops; i++) { G.total += LEVELS[lv].stops[i].ndefs; if (LEVELS[lv].stops[i].boss) G.total += 3; }
    G.state = ST_PLAY; G.state_t = 0;
    pg_log("rail-rush: start area %d mode %s", lv + 1, G.mode ? "smash" : "arcade");
    begin_travel();
}

static void goto_state(State s) { G.state = s; G.state_t = 0; }

static void finish_level(void)
{
    float acc = G.taps > 0 ? (float)G.hits / (float)G.taps : 0;
    float frac = G.total > 0 ? (float)G.down / (float)G.total : 0;
    if (G.failed) G.stars = 0;
    else if (G.mode == 0) G.stars = acc >= 0.72f ? 3 : acc >= 0.5f ? 2 : 1;
    else G.stars = frac >= 0.9f ? 3 : frac >= 0.65f ? 2 : 1;
    goto_state(ST_RESULT);
    pg_log("rail-rush: area %d %s stars=%d hits=%d/%d down=%d/%d t=%.1f", G.lv + 1, G.failed ? "failed" : "clear", G.stars, G.hits, G.taps, G.down, G.total, (double)G.play_t);
    if (!G.failed) jingle(2);
}

/* ------------------------------------------------------------------ UI geometry */
static const Rect R_DUCK = { 716, 408, 214, 118 };
static const Rect R_CARD_A = { 90, 270, 360, 232 }, R_CARD_S = { 510, 270, 360, 232 };
static const Rect R_RETRY = { 380, 420, 130, 100 }, R_HOME = { 540, 420, 130, 100 }, R_FWD = { 700, 420, 150, 100 };

static int in_rect(const PG_Touch *t, Rect r, float pad) { return t->x >= r.x - pad && t->x < r.x + r.w + pad && t->y >= r.y - pad && t->y < r.y + r.h + pad; }

/* ------------------------------------------------------------------ update */
static void go_story(int idx) { G.story = idx; G.story_t = 0; goto_state(ST_STORY); }

static void after_story(void)
{
    if (G.story == 1) { goto_state(ST_CARD); G.lv = 0; level_build(0, &scene); }
    else if (G.story == 2) { goto_state(ST_CARD); G.lv = 1; level_build(1, &scene); }
    else if (G.story == 3) { goto_state(ST_CARD); G.lv = 2; level_build(2, &scene); }
    else if (G.story == 4) { G.lv = 0; level_build(0, &scene); memset(&B, 0, sizeof B); goto_state(ST_TITLE); G.demo_t = 0; }
    else go_story(G.story + 1);
}

static void update_title(const PG_Touch *t)
{
    G.demo_t += PG_DT;
    if (G.demo_t > 1.3f) {                /* a few targets pop up now and then so the picture is alive; a tap smashes them */
        G.demo_t = 0;
        int n = 0; for (int i = 0; i < MAXT; i++) if (tg[i].used) n++;
        if (n < 4) {
            static const float lx[5] = { -300, -110, 110, 300, 0 };
            static const int cv[5] = { COV_BOX, COV_CRATE, COV_BARREL, COV_CRATE, COV_BOX };
            int k = pg_rand_int(0, 4);
            spawn_target(pg_rand_int(0, 1) ? K_BOT : K_BOARD, cv[k], lx[k], pg_rand_range(340, 480), 0, pg_rand_int(0, 4), 5, 99, 0, 1);
        }
    }
    for (int i = 0; i < MAXT; i++) if (tg[i].used) target_update(&tg[i], 0);
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state != PG_TOUCH_DOWN) continue;
        if (G.state_t > 0.3f && in_rect(&t[i], R_CARD_A, 0)) { G.mode = 0; memset(tg, 0, sizeof tg); go_story(0); return; }
        if (G.state_t > 0.3f && in_rect(&t[i], R_CARD_S, 0)) { G.mode = 1; memset(tg, 0, sizeof tg); go_story(0); return; }
        shoot(t[i].x, t[i].y);
    }
}

static void update_play(const PG_Touch *t)
{
    const StopDef *s = SD();
    G.play_t += PG_DT;
    if (G.invul > 0) G.invul -= PG_DT;
    if (G.hurt_t > 0) G.hurt_t -= PG_DT;
    int duck_held = 0;
    if (G.mode == 0 && (G.phase == PH_STOP || G.phase == PH_TRAVEL))
        for (int i = 0; i < PG_MAX_TOUCH; i++) if (t[i].state != PG_TOUCH_NONE && t[i].state != PG_TOUCH_UP && in_rect(&t[i], R_DUCK, 12)) duck_held = 1;
    G.duck = clampf(G.duck + (duck_held ? 1 : -1) * PG_DT * 6.0f, 0, 1);
    if (G.mode == 0 && duck_held && G.duck > 0.6f && G.charges < MAXCHG) {
        G.recharge_t += PG_DT;
        if (G.recharge_t >= 0.07f) {
            G.recharge_t = 0; G.charges++;
            pg_tone(PG_WAVE_BELL, pg_note_hz(G.charges - 1) * 1.0f, pg_note_hz(G.charges - 1) * 1.0f, 90, 0.22f);
            if (G.charges == MAXCHG) pg_sfx_chime(7, 0.4f);
        }
    } else if (!duck_held) G.recharge_t = 0;

    /* taps become shots only while a stop is running */
    /* ARCADE: one shot, then a short cooldown, so a palm or six fingers landing together cost one charge, not the lot */
    static int shot_cd;
    if (shot_cd > 0) shot_cd--;
    if (G.phase == PH_STOP)
        for (int i = 0; i < PG_MAX_TOUCH; i++) if (t[i].state == PG_TOUCH_DOWN && !(G.mode == 0 && in_rect(&t[i], R_DUCK, 12))) {
            if (G.mode == 0) { if (shot_cd > 0) continue; shot_cd = 11; }
            shoot(t[i].x, t[i].y);
        }

    for (int i = 0; i < MAXT; i++) if (tg[i].used) {
        int att = G.phase == PH_STOP || G.phase == PH_TRAVEL;
        target_update(&tg[i], att && !(G.phase == PH_FAIL));
    }
    for (int i = 0; i < MAXB; i++) if (bl[i].used) { bl[i].t += PG_DT; if (bl[i].t >= bl[i].dur) blob_land(&bl[i]); }

    switch (G.phase) {
    case PH_TRAVEL:
        G.pt += PG_DT;
        if (G.pt >= G.travel) begin_stop();
        break;
    case PH_STOP: {
        G.st_t += PG_DT;
        if (G.banner_t > 0) G.banner_t -= PG_DT;
        int spawned_now = 0;
        if (!G.expired) for (int i = 0; i < s->ndefs; i++) {
            if (G.spawned[i] || G.st_t < s->defs[i].t) continue;
            const TargetDef *d = &s->defs[i];
            G.spawned[i] = 1; G.nspawned++;
            Target *tt = spawn_target(d->kind, d->cover, d->dx, d->dd, d->dy, d->tint, d->life, d->wind, (float)d->vx, 0);
            if (!tt) { G.spawned[i] = 0; G.nspawned--; continue; }
            spawned_now = 1;
            if (tt->kind == K_BOARD || tt->kind == K_BOT) burst(pg_v3(tt->x, cover_h(tt) + 6, tt->z), pal_c(tt->tint, 0.5f), 36, 0);
        }
        if (spawned_now && G.cue_t <= 0) { G.cue_t = 0.4f; pg_tone(PG_WAVE_SINE, 520, 700, 110, 0.22f); }
        if (s->boss && B.on) {
            B.t += PG_DT;
            if (!B.dead && B.phase < 3 && B.t > 1.4f) {
                Target *p = &tg[B.pod[B.phase]];
                if (p->used && p->st == T_CLOSED) { p->st = T_RISE; p->t = 0; p->wind = 1.2f; p->life = 0; pg_sfx_whoosh(0.3f); }
            }
            if (B.dead) {
                B.dead_t += PG_DT;
                if (((int)(B.dead_t * 60)) % 9 == 0 && B.dead_t < 1.6f) {
                    PG_V3 c = pg_v3(B.x + pg_rand_range(-140, 140), pg_rand_range(60, 330), B.z + 40);
                    burst(c, pal_c(pg_rand_int(0, 4), 0.2f), 120, 8); shard(M_SHARD_BOX, TX_BOSS, c, 2.4f, pg_rgb(255, 230, 160)); shard(M_SHARD_SPH, TX_BOSS, c, 2.4f, pg_rgb(255, 120, 80));
                    pg_sfx_pop(0.35f);
                }
            }
        }
        if (G.cue_t > 0) G.cue_t -= PG_DT;
        if (!G.expired && G.st_t >= s->tmax && !(s->boss && !B.dead)) {
            G.expired = 1;                           /* time is up: whatever is still standing throws once more, then leaves */
            for (int i = 0; i < MAXT; i++) if (tg[i].used && tg[i].kind != K_BOARD && tg[i].kind != K_POD && tg[i].st == T_UP) {
                if (G.mode == 0) { tg[i].st = T_WIND; tg[i].t = 0.5f; warn_sound(); } else { tg[i].st = T_RETREAT; tg[i].t = 0; }
            }
            for (int i = 0; i < MAXT; i++) if (tg[i].used && tg[i].kind == K_BOARD && tg[i].st == T_UP) { tg[i].st = T_RETREAT; tg[i].t = 0; }
        }
        int all_spawned = G.expired || G.nspawned >= s->ndefs;
        int boss_ok = !s->boss || B.dead_t > 2.2f;
        if (all_spawned && boss_ok && active_normal() == 0) {
            int any_blob = 0; for (int i = 0; i < MAXB; i++) if (bl[i].used) any_blob = 1;
            if (!any_blob || G.expired) {
                G.phase = PH_CLEAR; G.clear_t = 0;
                pg_sfx_sparkle(0.4f);
            }
        }
        break; }
    case PH_CLEAR:
        G.clear_t += PG_DT;
        if (G.clear_t > 1.1f) {
            G.stop++;
            if (G.stop >= LV()->nstops) { G.phase = PH_FINISH; G.pt = 0; G.stop = LV()->nstops - 1; jingle(0); confetti(pg_v3(C.eye.x + C.fwd.x * 200, 300, C.eye.z + C.fwd.z * 200), 30, 160); }
            else begin_travel();
        }
        break;
    case PH_FINISH:
        G.pt += PG_DT;
        if (((int)(G.pt * 60)) % 20 == 0 && G.pt < 2.4f) confetti(pg_v3(C.eye.x + C.fwd.x * 260 + pg_rand_range(-160, 160), 330, C.eye.z + C.fwd.z * 260), 10, 120);
        if (G.pt > 3.2f) finish_level();
        break;
    case PH_FAIL:
        G.pt += PG_DT;
        if (G.pt < 0.1f) clear_field();
        if (G.pt > 1.8f) finish_level();
        break;
    }
}

static void update_story(const PG_Touch *t)
{
    G.story_t += PG_DT;
    for (int i = 0; i < PG_MAX_TOUCH; i++) if (t[i].state == PG_TOUCH_DOWN && G.story_t > 0.35f) { after_story(); return; }
    if (G.story_t > 8.0f) after_story();
}

static void update_card(const PG_Touch *t)
{
    for (int i = 0; i < PG_MAX_TOUCH; i++) if (t[i].state == PG_TOUCH_DOWN && G.state_t > 0.4f) { start_level(G.lv); return; }
    if (G.state_t > 2.6f) start_level(G.lv);
}

static void update_result(const PG_Touch *t)
{
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (t[i].state != PG_TOUCH_DOWN || G.state_t < 0.7f) continue;
        if (in_rect(&t[i], R_RETRY, 8)) { start_level(G.lv); return; }
        if (in_rect(&t[i], R_HOME, 8)) { memset(tg, 0, sizeof tg); memset(&B, 0, sizeof B); G.lv = 0; level_build(0, &scene); goto_state(ST_TITLE); G.demo_t = 0; return; }
        if (!G.failed && in_rect(&t[i], R_FWD, 8)) {
            if (G.lv + 1 < LEVEL_COUNT) go_story(G.lv + 2); else go_story(4);
            return;
        }
    }
    for (int i = 0; i < MAXT; i++) tg[i].used = 0;
}

static void update(void)
{
    const PG_Touch *t = pg_touches();
    G.state_t += PG_DT;
    if (G.warn_t > 0) G.warn_t -= PG_DT;
    if (G.shake > 0) G.shake = fmaxf(0, G.shake - PG_DT * 1.6f);
    if (G.empty_t > 0) G.empty_t -= PG_DT;
    for (int i = 0; i < MAXRIP; i++) if (rp[i].t > 0) rp[i].t -= PG_DT;
    for (int i = 0; i < MAXSPLAT; i++) if (sp[i].life > 0) sp[i].life -= PG_DT;
    snd_update(); parts_update();
    switch (G.state) {
    case ST_TITLE: update_title(t); break;
    case ST_STORY: update_story(t); break;
    case ST_CARD: update_card(t); break;
    case ST_PLAY: update_play(t); break;
    case ST_RESULT: update_result(t); break;
    }
}

/* ------------------------------------------------------------------ camera for the current state */
static Pose play_pose(void)
{
    Pose p;
    if (G.phase == PH_TRAVEL) {
        float u = clampf(G.pt / G.travel, 0, 1), s = smoother(u), sw = sinf(PG_PI * s);
        float dir = (G.stop & 1) ? 1.0f : -1.0f;
        p.x = lerpf(G.from.x, G.to.x, s); p.z = lerpf(G.from.z, G.to.z, s);
        p.y = lerpf(G.from.y, G.to.y, s) + (G.stop == 0 ? 0 : sw * 70);
        p.yaw = lerpf(G.from.yaw, G.to.yaw, s) + (G.stop == 0 ? 0 : sw * 0.3f * dir);
        p.pitch = lerpf(G.from.pitch, G.to.pitch, s) - (G.stop == 0 ? 0 : sw * 0.1f);
    } else if (G.phase == PH_FINISH) {
        p = stop_pose(G.lv, LV()->nstops - 1);
        float k = smoother(G.pt / 3.2f);
        p.x += G.fx * 90 * k; p.z += G.fz * 90 * k; p.y += 30 * k;
    } else p = stop_pose(G.lv, G.stop);
    if (G.phase != PH_TRAVEL) { p.x += sinf(pg_time() * 0.6f) * 5 * (1 - G.duck); p.y += sinf(pg_time() * 0.8f) * 2.5f; }
    float dk = smoother(G.duck);
    if (G.phase == PH_FAIL) dk = smoother(clampf(G.pt / 0.4f, 0, 1));
    p.y -= 68 * dk; p.pitch += 0.06f * dk;
    if (G.shake > 0) { p.x += sinf(G.state_t * 61) * 5 * G.shake; p.y += cosf(G.state_t * 53) * 4 * G.shake; }
    return p;
}

/* ------------------------------------------------------------------ rendering: scenery */
static void env_set(int lv)
{
    const LevelDef *L = &LEVELS[lv];
    pg3d_sky(L->sky_top, L->sky_bot);
    pg3d_light(L->ldir, L->key, L->amb_up, L->amb_dn);
    pg3d_fog(L->fog, L->fog_s, L->fog_e);
}

static void backdrop(int theme)
{
    if (theme == TH_HARBOUR) {
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(-500, 120, -5200), 3800, 2400, 0, pg_rgba(255, 150, 60, 200), PG3D_BG | PG3D_NOFOG);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(-500, 140, -5100), 620, 620, 0, pg_rgb(255, 232, 160), PG3D_BG | PG3D_NOFOG);
        PG_M4 m = mT(0, 520, -4300, 0, 8200, 1500, 1); obj(M_QUAD, TX_SKYL1, m, pg_rgb(255, 190, 170), PG3D_BG | PG3D_NOFOG);
        m = mT(-3300, 520, -1000, 1.5708f, 8200, 1500, 1); obj(M_QUAD, TX_SKYL1, m, pg_rgb(255, 170, 160), PG3D_BG | PG3D_NOFOG);
        m = mT(3300, 520, -1000, -1.5708f, 8200, 1500, 1); obj(M_QUAD, TX_SKYL1, m, pg_rgb(255, 170, 160), PG3D_BG | PG3D_NOFOG);
    } else if (theme == TH_ROOF) {
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(-900, 700, -5200), 3000, 3000, 0, pg_rgba(230, 150, 255, 150), PG3D_BG | PG3D_NOFOG);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(-900, 760, -5100), 360, 360, 0, pg_rgb(255, 245, 225), PG3D_BG | PG3D_NOFOG);
        PG_M4 m = mT(0, 640, -4700, 0, 9000, 1900, 1); obj(M_QUAD, TX_SKYL2, m, pg_rgb(255, 255, 255), PG3D_BG | PG3D_NOFOG);
    }
}

static void render_scene_props(float cull_far)
{
    float fxh = C.fwd.x, fzh = C.fwd.z, hl = sqrtf(fxh * fxh + fzh * fzh); if (hl < 0.01f) hl = 1;
    fxh /= hl; fzh /= hl;
    for (int i = 0; i < scene.nprops; i++) {
        const Prop *p = &scene.props[i];
        float dx = p->x - C.eye.x, dz = p->z - C.eye.z;
        float fwd = dx * fxh + dz * fzh, side = fabsf(dx * -fzh + dz * fxh);
        float rad = p->radius;
        if (!(p->flags & PG3D_NOFOG)) {
            if (fwd < -rad || fwd > cull_far + rad) continue;
            if (side > (fwd + rad) * 1.15f + rad) continue;
        }
        PG_M4 m = mT(p->x, p->y, p->z, p->yaw, p->sx, p->sy, p->sz);
        obj(p->mesh, p->tex, m, p->tint, p->flags);
        if (!(p->flags & PG3D_BG) && p->mesh <= M_CYL10 && p->y > 5 && p->y < 60 && p->sy >= 36 && fwd < 1300) pg3d_blob_shadow(p->x, 0.5f, p->z, 0.75f * fmaxf(p->sx, p->sz), 0.35f);
    }
    float tm = pg_time();
    for (int i = 0; i < scene.nglows; i++) {
        const Glow *g = &scene.glows[i];
        float dx = g->x - C.eye.x, dz = g->z - C.eye.z;
        if (dx * C.fwd.x + dz * C.fwd.z < 0 || dx * dx + dz * dz > cull_far * cull_far) continue;
        float k = g->pulse > 0 ? 0.75f + 0.25f * sinf(tm * g->pulse * 2 + g->x) : 1;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(g->x, g->y, g->z), g->size * k, g->size * k, 0, pg_alpha(g->c, 0.65f), PG3D_ADDITIVE);
    }
}

/* ------------------------------------------------------------------ rendering: actors */
static void draw_bot(const Target *t)
{
    float tm = pg_time();
    float pop = t->pop < 0.02f ? 0.02f : t->pop;
    float sq = 1.0f;
    PG_Color tint = pal_c(t->tint, 0.28f);
    if (t->flash > 0) tint = pg_rgb(255, 255, 255);
    float shake = t->st == T_WIND ? sinf(tm * 40) * 3 * t->arm : 0;
    PG_M4 base = mT(t->x + shake, t->y0, t->z, t->face, 1, pop * sq, 1);
    obj(M_BOT, TX_BOT, base, tint, 0);
    float ang = 0.14f + t->arm * 2.9f;
    PG_M4 arm = pg_m4_mul(base, pg_m4_mul(pg_m4_translate(48, 100, 0), pg_m4_rot_z(ang)));
    obj(M_BOTARM, TX_BOT, arm, tint, 0);
    if (t->st == T_WIND) {
        PG_V3 h = pg_m4_apply(&arm, pg_v3(0, -56, 0));
        float k = 0.5f + 0.5f * t->arm;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), h, 120 * k, 120 * k, 0, pg_alpha(pal_c(t->tint, 0.2f), 0.9f), PG3D_ADDITIVE);
    }
    PG_V3 top = pg_v3(t->x, t->y0 + 215 * pop, t->z);
    if (t->st == T_WIND) pg3d_sprite(tx[TX_WARN], pg_v3(top.x, top.y + 16 + sinf(tm * 12) * 4, top.z), 54, 54, 0, pg_rgb(255, 255, 255), 0);
    PG_V3 e = pg_v3(t->x, t->y0 + 186 * pop, t->z);
    if (pop > 0.9f) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), e, 38, 38, 0, pg_alpha(pal_c(t->tint, 0.4f), 0.8f), PG3D_ADDITIVE);
}

static void draw_drone(const Target *t)
{
    float tm = pg_time();
    float pop = t->pop < 0.02f ? 0.02f : t->pop;
    float bob = sinf(tm * 2.3f + t->lx) * 9;
    float tilt = clampf(t->vx * 0.004f, -0.3f, 0.3f);
    PG_Color tint = pal_c(t->tint, 0.28f);
    if (t->flash > 0) tint = pg_rgb(255, 255, 255);
    float yaw = t->face;
    PG_M4 base = pg_m4_mul(pg_m4_translate(t->x, t->y0 + bob, t->z), pg_m4_mul(pg_m4_rot_y(yaw), pg_m4_mul(pg_m4_rot_z(-tilt), pg_m4_scale(pop * 1.15f, pop * 1.15f, pop * 1.15f))));
    obj(M_DRONE, TX_BOT, base, tint, 0);
    for (int i = 0; i < 4; i++) {
        float a = PG_PI * 0.25f + (float)i * PG_PI * 0.5f;
        PG_M4 r = pg_m4_mul(base, pg_m4_mul(pg_m4_translate(cosf(a) * 66, 22, sinf(a) * 66), pg_m4_rot_y(tm * 28 + (float)i)));
        obj(M_ROTOR, TX_BOT, r, pg_rgb(255, 255, 255), 0);
    }
    PG_V3 c = pg_v3(t->x, t->y0 + bob, t->z);
    if (t->y0 + bob > 20) pg3d_blob_shadow(t->x, 0.6f, t->z, 70 * pop, 0.35f * pop);
    if (t->st == T_WIND) {
        float k = 0.5f + 0.5f * t->arm;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(c.x, c.y - 28, c.z), 130 * k, 130 * k, 0, pg_alpha(pal_c(t->tint, 0.2f), 0.9f), PG3D_ADDITIVE);
        pg3d_sprite(tx[TX_WARN], pg_v3(c.x, c.y + 82 + sinf(tm * 12) * 4, c.z), 54, 54, 0, pg_rgb(255, 255, 255), 0);
    }
}

static void draw_board(const Target *t)
{
    float pop = t->pop < 0.03f ? 0.03f : t->pop;
    float tilt = t->st == T_FLIP ? t->t * -4.0f : (1 - clampf(pop, 0, 1)) * -1.2f;
    PG_Color tint = t->flash > 0 ? pg_rgb(255, 255, 255) : pg_rgb(255, 255, 255);
    PG_M4 base = pg_m4_mul(pg_m4_translate(t->x, t->y0, t->z), pg_m4_mul(pg_m4_rot_y(t->face), pg_m4_mul(pg_m4_rot_x(tilt), pg_m4_scale(1, pop, 1))));
    obj(M_BOARD, TX_BOARD, base, tint, 0);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(t->x, t->y0 + 80 * pop, t->z), 46, 46, 0, pg_alpha(pal_c(t->tint, 0.3f), 0.5f), PG3D_ADDITIVE);
}

static void draw_pod(const Target *t)
{
    float tm = pg_time();
    PG_V3 p = pg_v3(t->x, t->y0, t->z);
    float open = t->st == T_CLOSED ? 0 : clampf(t->pop, 0, 1);
    PG_M4 lid = pg_m4_mul(pg_m4_translate(p.x, p.y + 90 * open, p.z), pg_m4_mul(pg_m4_rot_y(B.face), pg_m4_scale(1.0f - 0.3f * open, 1.0f - 0.3f * open, 1)));
    if (open < 0.99f) obj(M_LID, TX_BOSS, lid, pg_rgb(255, 255, 255), 0);
    if (open > 0.05f) {
        float pulse = 1 + 0.06f * sinf(tm * 8);
        float s = open * pulse * (t->flash > 0 ? 1.12f : 1.0f);
        PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z + 0), pg_m4_mul(pg_m4_rot_y(B.face), pg_m4_scale(s, s, s)));
        PG_Color tint = t->flash > 0 ? pg_rgb(255, 255, 255) : pal_c(t->tint, 0.45f);
        obj(M_POD, TX_BOSS, m, tint, 0);
        float k = t->st == T_WIND ? 1.0f + 1.0f * t->arm : 0.8f;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(p.x, p.y, p.z + 20), 150 * k * open, 150 * k * open, 0, pg_alpha(pal_c(t->tint, 0.2f), 0.9f), PG3D_ADDITIVE);
        if (t->st == T_WIND) pg3d_sprite(tx[TX_WARN], pg_v3(p.x, p.y + 80, p.z + 30), 60, 60, 0, pg_rgb(255, 255, 255), 0);
    }
}

static void draw_boss(void)
{
    if (!B.on) return;
    float tm = pg_time();
    if (B.dead && B.dead_t > 1.7f) {
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(B.x, 160, B.z + 60), 700 * clampf(1.7f + 1.0f - B.dead_t, 0, 1), 700, 0, pg_alpha(pg_rgb(255, 220, 140), 0.5f), PG3D_ADDITIVE);
    } else {
        float sh = B.dead ? sinf(tm * 50) * 3 : 0;
        float sy = 1.0f + 0.012f * sinf(tm * 1.7f);
        PG_M4 m = pg_m4_mul(pg_m4_translate(B.x + sh, 0, B.z), pg_m4_mul(pg_m4_rot_y(B.face), pg_m4_scale(1, sy, 1)));
        obj(M_BOSS, TX_BOSS, m, pg_rgb(255, 255, 255), 0);
        pg3d_blob_shadow(B.x, 0.8f, B.z, 330, 0.5f);
        for (int s = -1; s <= 1; s += 2) {          /* little lights on the machine */
            PG_V3 l = pg_v3(B.x + (float)s * 60 * cosf(B.face), 386, B.z - (float)s * 60 * sinf(B.face));
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), l, 70, 70, 0, pg_alpha(pg_rgb(255, 120, 60), 0.5f + 0.4f * sinf(tm * 3 + (float)s)), PG3D_ADDITIVE);
        }
    }
    /* the golden gear pops out at the end and floats toward the player */
    if (B.dead && B.dead_t > 1.6f) {
        float k = clampf((B.dead_t - 1.6f) / 1.6f, 0, 1);
        PG_V3 p = pg_v3_lerp(pg_v3(B.x, 240, B.z + 40), pg_v3(C.eye.x + C.fwd.x * 190, 180 + sinf(tm * 3) * 6, C.eye.z + C.fwd.z * 190), smoother(k));
        PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y + sinf(k * PG_PI) * 140, p.z), pg_m4_mul(pg_m4_rot_y(tm * 1.6f), pg_m4_scale(1.1f, 1.1f, 1.1f)));
        obj(M_GEAR, TX_GOLD, m, pg_rgb(255, 255, 255), 0);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(p.x, p.y + sinf(k * PG_PI) * 140, p.z + 20), 230, 230, 0, pg_alpha(pg_rgb(255, 210, 90), 0.8f), PG3D_ADDITIVE);
    }
}

static void render_actors(void)
{
    float tm = pg_time();
    for (int i = 0; i < MAXT; i++) {
        const Target *t = &tg[i];
        if (!t->used) continue;
        if (t->kind == K_POD) { draw_pod(t); continue; }
        if (t->cover) {                                         /* cover first: sorted with the rest, it hides the rising target */
            const CoverArt *ca = &cover_art[t->cover];
            PG_M4 m = pg_m4_mul(pg_m4_translate(t->x - (G.fx) * 0, ca->h * 0.5f, t->z), pg_m4_rot_y(t->face));
            m = pg_m4_translate(t->x, ca->h * 0.5f, t->z); m = pg_m4_mul(m, pg_m4_rot_y(t->face));
            /* put the cover a little in front of the target (toward the camera) */
            PG_V3 toward = pg_v3(sinf(t->face), 0, cosf(t->face));
            m = pg_m4_mul(pg_m4_translate(toward.x * 32, 0, toward.z * 32), m);
            pg3d_mesh(ca->mesh, tx[ca->tex], &m, pg_rgb(255, 255, 255), 0);
            pg3d_blob_shadow(t->x + toward.x * 32, 0.6f, t->z + toward.z * 32, 105, 0.5f);
        }
        if (t->kind == K_BOT) draw_bot(t);
        else if (t->kind == K_DRONE) draw_drone(t);
        else draw_board(t);
        if (t->kind != K_DRONE && !t->cover) pg3d_blob_shadow(t->x, 0.6f, t->z, 60, 0.4f);
    }
    draw_boss();
    /* paint blobs in flight */
    for (int i = 0; i < MAXB; i++) {
        const Blob *b = &bl[i]; if (!b->used) continue;
        float u = b->t / b->dur;
        PG_V3 to = pg_v3_add(C.eye, pg_v3_add(pg_v3_scale(C.fwd, 30), pg_v3(0, -20, 0)));
        PG_V3 p = pg_v3_lerp(b->p0, to, u);
        p.y += sinf(PG_PI * u) * 36;
        float sz = b->big ? 96 : 68;
        float dist = pg_v3_dot(pg_v3_sub(p, C.eye), C.fwd);
        if (sz > dist * 0.55f) sz = dist * 0.55f;                       /* never swallow the whole screen on arrival */
        float fade = clampf((1.0f - u) / 0.18f, 0, 1);
        if (sz < 4) continue;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, sz * 2.2f, sz * 2.2f, 0, pg_alpha(b->c, 0.5f * fade), PG3D_ADDITIVE);
        pg3d_sprite(tx[TX_BLOB], p, sz, sz, tm * 6 + (float)i, pg_alpha(b->c, fade), 0);
        pg3d_blob_shadow(p.x, 0.6f, p.z, 26, 0.3f);
    }
    /* particles */
    for (int i = 0; i < MAXP; i++) {
        const Part *q = &pt_[i]; if (q->life <= 0) continue;
        float k = clampf(q->life / (q->max * 0.5f), 0, 1);
        switch (q->type) {
        case P_STAR: pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), q->p, q->size * k, q->size * k, q->rot, q->c, 0); break;
        case P_GLOW: pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), q->p, q->size * (1.2f - q->life / q->max * 0.5f), q->size * (1.2f - q->life / q->max * 0.5f), 0, pg_alpha(q->c, q->life / q->max), PG3D_ADDITIVE); break;
        case P_RING: { float g = 1 - q->life / q->max; pg3d_sprite(tx[TX_RING], q->p, q->size * (0.3f + g), q->size * (0.3f + g), 0, pg_alpha(q->c, 1 - g), PG3D_ADDITIVE); break; }
        case P_BLOB: pg3d_sprite(tx[TX_BLOB], q->p, q->size * k * 1.6f, q->size * k * 1.6f, q->rot, q->c, 0); break;
        case P_CONFETTI: pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), q->p, q->size * (0.3f + 0.7f * fabsf(sinf(q->rot * 2))), q->size, q->rot, q->c, 0); break;
        case P_MESH: {
            PG_M4 m = pg_m4_mul(pg_m4_translate(q->p.x, q->p.y, q->p.z), pg_m4_mul(pg_m4_rot_y(q->rot), pg_m4_mul(pg_m4_rot_x(q->rot * 1.7f), pg_m4_scale(q->size * k, q->size * k, q->size * k))));
            obj(q->mesh, q->tex, m, q->c, 0);
            break; }
        }
    }
}

/* the cover wall that rises in front of the camera when ducking */
static void render_duck_wall(float duck)
{
    if (duck < 0.01f) return;
    float k = smoother(duck);
    float top_rel = lerpf(-200, -22, k);
    PG_V3 f = pg_v3(C.fwd.x, 0, C.fwd.z); f = pg_v3_norm(f);
    PG_V3 c = pg_v3_add(C.eye, pg_v3_scale(f, 80)); c.y = C.eye.y + top_rel - 22;
    float yaw = atan2f(-f.x, -f.z) * 0 + atan2f(f.x, -f.z);
    PG_M4 m = pg_m4_mul(pg_m4_translate(c.x, c.y, c.z), pg_m4_rot_y(-yaw));
    m = pg_m4_mul(m, pg_m4_scale(250, 44, 22));
    obj(M_BOX, TX_METAL, m, pg_rgb(200, 205, 225), PG3D_NOFOG);
}

static void render_world(int lv, int with_actors, float cull_far)
{
    env_set(lv);
    backdrop(LEVELS[lv].theme);
    render_scene_props(cull_far);
    if (with_actors) render_actors();
}

/* ------------------------------------------------------------------ 2D drawing helpers */
static void tri_fill(SDL_Renderer *r, float x0, float y0, float x1, float y1, float x2, float y2, PG_Color c)
{
    SDL_Color sc = { c.r, c.g, c.b, c.a };
    SDL_Vertex v[3] = { { { x0, y0 }, sc, { 0, 0 } }, { { x1, y1 }, sc, { 0, 0 } }, { { x2, y2 }, sc, { 0, 0 } } };
    SDL_RenderGeometry(r, NULL, v, 3, NULL, 0);
}
static void fill_rect(SDL_Renderer *r, float x, float y, float w, float h, PG_Color c)
{
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_FRect rc = { x, y, w, h };
    SDL_RenderFillRectF(r, &rc);
}
static void draw_ui(SDL_Renderer *r, int id, float cx, float cy, float scale, float alpha, float ang)
{
    SDL_Texture *t = ui_tex[id]; if (!t) return;
    SDL_SetTextureAlphaMod(t, (Uint8)(clampf(alpha, 0, 1) * 255));
    SDL_FRect d = { cx - ui_w[id] * scale * 0.5f, cy - ui_h[id] * scale * 0.5f, ui_w[id] * scale, ui_h[id] * scale };
    SDL_RenderCopyExF(r, t, NULL, &d, (double)(ang * 180.0f / PG_PI), NULL, SDL_FLIP_NONE);
}
static void text_o(SDL_Renderer *r, float x, float y, int scale, PG_Color c, PG_Color edge, const char *s)
{
    for (int dy = -2; dy <= 2; dy += 2) for (int dx = -2; dx <= 2; dx += 2) if (dx || dy) pg_text(r, x + (float)dx * (scale > 3 ? 1.5f : 1), y + (float)dy * (scale > 3 ? 1.5f : 1), scale, edge, "%s", s);
    pg_text(r, x, y, scale, c, "%s", s);
}
static void text_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *s)
{
    text_o(r, cx - (float)pg_text_width_px(s, scale) * 0.5f, y, scale, c, pg_rgb(10, 8, 30), s);
}
static void panel(SDL_Renderer *r, Rect b, PG_Color fill, PG_Color edge)
{
    fill_rect(r, b.x - 4, b.y - 4, b.w + 8, b.h + 8, edge);
    fill_rect(r, b.x, b.y, b.w, b.h, fill);
    fill_rect(r, b.x, b.y, b.w, b.h * 0.45f, pg_rgba(255, 255, 255, 22));
}

static void draw_shield_cell(SDL_Renderer *r, float x, float y, int on)
{
    fill_rect(r, x - 2, y - 2, 36, 26, pg_rgb(8, 12, 30));
    fill_rect(r, x, y, 32, 22, on ? pg_rgb(40, 190, 255) : pg_rgb(30, 44, 70));
    if (on) { fill_rect(r, x, y, 32, 8, pg_rgb(150, 235, 255)); pg_glow(r, x + 16, y + 11, 26, pg_rgba(40, 190, 255, 120)); }
    fill_rect(r, x + 34, y + 6, 4, 10, pg_rgb(8, 12, 30));
}
static void draw_charge(SDL_Renderer *r, float x, float y, int on)
{
    pg_rect(r, x, y, 12, 34, 0, pg_rgb(10, 8, 24));
    pg_rect(r, x, y, 8, 30, 0, on ? pg_rgb(255, 214, 70) : pg_rgb(60, 56, 70));
    if (on) { pg_rect(r, x - 1.5f, y - 2, 3, 22, 0, pg_rgb(255, 250, 190)); pg_disc(r, x, y - 15, 4.5f, pg_rgb(255, 120, 50)); }
}
static void draw_chevrons(SDL_Renderer *r, float cx, float cy, float s, PG_Color c)
{
    for (int i = 0; i < 2; i++) {
        float y = cy - 8 * s + (float)i * 16 * s;
        pg_line(r, cx - 20 * s, y, cx, y + 14 * s, 7 * s, c); pg_line(r, cx + 20 * s, y, cx, y + 14 * s, 7 * s, c);
    }
}
static void draw_duck_button(SDL_Renderer *r, float pressed, int empty)
{
    float tm = pg_time();
    Rect b = R_DUCK;
    PG_Color edge = pressed > 0.5f ? pg_rgb(255, 255, 255) : empty ? pg_color_lerp(pg_rgb(255, 150, 40), pg_rgb(255, 240, 120), 0.5f + 0.5f * sinf(tm * 8)) : pg_rgb(70, 190, 255);
    panel(r, b, pressed > 0.5f ? pg_rgb(40, 110, 170) : pg_rgb(18, 26, 56), edge);
    /* a little wall with a head peeking? no: just the cover wall and two chevrons pointing down */
    fill_rect(r, b.x + 20, b.y + b.h - 40, b.w - 40, 26, pg_rgb(150, 150, 140));
    for (int i = 0; i < 6; i++) fill_rect(r, b.x + 20 + (float)i * 28, b.y + b.h - 40, 14, 26, pg_rgb(210, 60, 50));
    draw_chevrons(r, b.x + b.w * 0.5f, b.y + 36 + (empty ? sinf(tm * 8) * 5 : 0), 1.5f, empty ? pg_rgb(255, 230, 120) : pg_rgb(150, 220, 255));
}

static void draw_countdown(SDL_Renderer *r, float secs, float alpha)
{
    if (secs < 0) secs = 0;
    int s = (int)secs, h = (int)((secs - (float)s) * 100);
    char a[8], b[8];
    snprintf(a, sizeof a, "%02d", s); snprintf(b, sizeof b, "%02d", h);
    PG_Color blue = pg_rgba(90, 200, 255, (uint8_t)(255 * alpha));
    float x = 480 - (float)pg_text_width_px(a, 9) * 0.5f - 22;
    text_o(r, x, 438, 9, blue, pg_rgba(8, 20, 70, (uint8_t)(255 * alpha)), a);
    text_o(r, x + (float)pg_text_width_px(a, 9) + 6, 462, 5, blue, pg_rgba(8, 20, 70, (uint8_t)(255 * alpha)), b);
}

static void draw_hud(SDL_Renderer *r)
{
    float tm = pg_time();
    if (G.state != ST_PLAY) return;
    int stopping = G.phase == PH_STOP || G.phase == PH_CLEAR;
    float tleft = G.phase == PH_STOP ? SD()->tmax - G.st_t : G.phase == PH_CLEAR ? SD()->tmax - G.st_t : SD()->tmax;
    if (G.phase == PH_FINISH || G.phase == PH_FAIL) tleft = 0;
    draw_countdown(r, tleft, stopping ? 1.0f : 0.55f);
    /* stop pips (area progress) */
    for (int i = 0; i < LV()->nstops; i++) {
        PG_Color c = i < G.stop || (i == G.stop && G.phase >= PH_CLEAR) ? pg_rgb(255, 214, 70) : i == G.stop ? pg_rgb(255, 255, 255) : pg_rgb(70, 70, 100);
        pg_disc(r, 480 - (float)(LV()->nstops - 1) * 15 + (float)i * 30, 524, 6, pg_rgb(10, 8, 30)); pg_disc(r, 480 - (float)(LV()->nstops - 1) * 15 + (float)i * 30, 524, 4.2f, c);
    }
    if (G.mode == 0) {
        for (int i = 0; i < MAXSH; i++) draw_shield_cell(r, 28 + (float)i * 46, 450, i < G.shield);
        float shake = G.empty_t > 0 ? sinf(tm * 50) * 3 : 0;
        for (int i = 0; i < MAXCHG; i++) draw_charge(r, 40 + (float)i * 22 + shake, 505, i < G.charges);
        draw_duck_button(r, G.duck, G.charges == 0 && G.phase == PH_STOP);
    } else {
        /* SMASH: nothing to lose, nothing to reload - an endless-ring badge and the smashed count */
        pg_ring(r, 56, 480, 22, 7, pg_rgb(255, 190, 60)); pg_ring(r, 96, 480, 22, 7, pg_rgb(255, 120, 50));
        pg_disc(r, 76, 480, 6, pg_rgb(255, 240, 150));
        char b[16]; snprintf(b, sizeof b, "%d", G.down);
        text_o(r, 140, 466, 4, pg_rgb(255, 255, 255), pg_rgb(10, 8, 30), b);
    }
    int sec = (int)G.play_t;
    char tb[16]; snprintf(tb, sizeof tb, "%02d:%02d", sec / 60, sec % 60);
    text_o(r, 800, 372, 2, pg_rgb(210, 220, 255), pg_rgb(10, 8, 30), tb);
    /* prompts */
    if (G.phase == PH_TRAVEL) {
        float k = 0.7f + 0.3f * sinf(tm * 8);
        draw_ui(r, UI_WAIT, 130, 400, 1.0f, k, 0);
    }
    if (G.phase == PH_STOP && G.banner_t > 0) {
        float u = clampf((0.9f - G.banner_t) / 0.25f, 0, 1), a = clampf(G.banner_t / 0.3f, 0, 1);
        draw_ui(r, UI_ACTION, 480, 190, ease_back(u) * 1.0f, a, 0);
    }
    if (G.phase == PH_CLEAR || (G.phase == PH_TRAVEL && G.pt < 0.6f && G.stop > 0)) draw_ui(r, UI_EXTEND, 480, 404, 1.0f, 1, 0);
    if (G.phase == PH_TRAVEL && G.pt > 0.2f) {
        /* GO arrow while the camera rolls on */
    }
    if (G.phase == PH_CLEAR) draw_ui(r, UI_GO, 480, 200, 0.9f + 0.1f * sinf(tm * 10), clampf(1.1f - G.clear_t, 0, 1) + 0.4f, 0);
    if (G.phase == PH_FINISH) draw_ui(r, UI_CLEAR, 480, 190, ease_back(G.pt / 0.5f), 1, 0);
    if (G.phase == PH_FAIL) draw_ui(r, UI_AGAIN, 480, 190, ease_back(G.pt / 0.5f), 1, 0);
    /* paint splats on the lens */
    for (int i = 0; i < MAXSPLAT; i++) {
        if (sp[i].life <= 0) continue;
        float a = clampf(sp[i].life / 1.2f, 0, 1);
        SDL_Texture *t = ui_tex[UI_SPLAT];
        SDL_SetTextureColorMod(t, sp[i].c.r, sp[i].c.g, sp[i].c.b); SDL_SetTextureAlphaMod(t, (Uint8)(a * 215));
        float s = 256 * sp[i].scale * (0.8f + 0.2f * clampf((3.0f - sp[i].life) * 8, 0, 1));
        SDL_FRect d = { sp[i].x - s * 0.5f, sp[i].y - s * 0.5f, s, s };
        SDL_RenderCopyExF(r, t, NULL, &d, (double)(sp[i].rot * 57.3f), NULL, SDL_FLIP_NONE);
        SDL_SetTextureColorMod(t, 255, 255, 255);
    }
    /* red edge when hurt (no flashing: one soft pulse) */
    if (G.hurt_t > 0) {
        float a = G.hurt_t / 0.5f;
        fill_rect(r, 0, 0, 40, PG_H, pg_rgba(255, 40, 30, (uint8_t)(80 * a))); fill_rect(r, PG_W - 40, 0, 40, PG_H, pg_rgba(255, 40, 30, (uint8_t)(80 * a)));
    }
    /* boss: weak point pips */
    if (SD()->boss && B.on && !B.dead && G.phase == PH_STOP && B.phase < 3) {
        const Target *p = &tg[B.pod[B.phase]];
        float sx, sy, d;
        if (p->used && p->st != T_CLOSED && proj(pg_v3(p->x, p->y0 - 66, p->z), &sx, &sy, &d)) {
            int n = G.mode == 1 ? 3 : 4;
            for (int i = 0; i < n; i++) {
                float x = sx + ((float)i - (float)(n - 1) * 0.5f) * 18;
                pg_disc(r, x, sy, 8, pg_rgb(10, 8, 30)); pg_disc(r, x, sy, 6, (float)i < p->hp ? pg_rgb(255, 214, 70) : pg_rgb(60, 56, 80));
            }
        }
    }
}

static void draw_ripples(SDL_Renderer *r)
{
    for (int i = 0; i < MAXRIP; i++) if (rp[i].t > 0) {
        float k = 1 - rp[i].t / 0.28f;
        pg_ring(r, rp[i].x, rp[i].y, 10 + 34 * k, 4 * (1 - k) + 1, rp[i].hit ? pg_rgba(255, 240, 160, (uint8_t)(220 * (1 - k))) : pg_rgba(170, 180, 210, (uint8_t)(110 * (1 - k))));
    }
}

/* ------------------------------------------------------------------ title, card, results */
static void draw_icon_arcade(SDL_Renderer *r, float cx, float cy)
{
    pg_disc(r, cx - 60, cy, 46, pg_rgb(20, 14, 40)); pg_disc(r, cx - 60, cy, 42, pg_rgb(245, 245, 240)); pg_disc(r, cx - 60, cy, 31, pg_rgb(226, 59, 46));
    pg_disc(r, cx - 60, cy, 21, pg_rgb(245, 245, 240)); pg_disc(r, cx - 60, cy, 11, pg_rgb(226, 59, 46));
    for (int i = 0; i < 4; i++) draw_charge(r, cx + 20 + (float)i * 18, cy - 20, i < 3);
    draw_shield_cell(r, cx + 20, cy + 20, 1); draw_shield_cell(r, cx + 62, cy + 20, 1);
    draw_chevrons(r, cx + 50, cy + 66, 0.7f, pg_rgb(150, 220, 255));
}
static void draw_icon_smash(SDL_Renderer *r, float cx, float cy)
{
    float tm = pg_time();
    for (int i = 0; i < 3; i++) {
        float x = cx - 80 + (float)i * 80, y = cy + (i == 1 ? -10.0f : 8.0f) + sinf(tm * 3 + (float)i) * 4;
        pg_glow(r, x, y, 56, pg_rgba(255, 170, 60, 140));
        pg_disc(r, x, y, 30, pg_rgb(20, 14, 40)); pg_disc(r, x, y, 26, PAL[i + 1]);
        for (int k = 0; k < 8; k++) { float a = (float)k * PG_TAU / 8 + tm; pg_line(r, x + cosf(a) * 34, y + sinf(a) * 34, x + cosf(a) * 48, y + sinf(a) * 48, 5, pg_rgb(255, 240, 150)); }
    }
    pg_ring(r, cx - 24, cy + 66, 16, 6, pg_rgb(255, 190, 60)); pg_ring(r, cx + 12, cy + 66, 16, 6, pg_rgb(255, 120, 50));
}

static void draw_card_btn(SDL_Renderer *r, Rect b, PG_Color col, int is_smash, float tm, int hint)
{
    float bob = hint ? sinf(tm * 4) * 4 : 0;
    Rect bb = { b.x, b.y + bob, b.w, b.h };
    pg_glow(r, bb.x + bb.w * 0.5f, bb.y + bb.h * 0.5f, 260, pg_alpha(col, 0.18f));
    panel(r, bb, pg_rgba(14, 10, 40, 235), col);
    if (is_smash) draw_icon_smash(r, bb.x + bb.w * 0.5f, bb.y + bb.h * 0.45f); else draw_icon_arcade(r, bb.x + bb.w * 0.5f, bb.y + bb.h * 0.45f);
    text_c(r, bb.x + bb.w * 0.5f, bb.y + bb.h - 52, 5, pg_rgb(255, 255, 255), is_smash ? "SMASH" : "ARCADE");
}

static void draw_hand(SDL_Renderer *r, float x, float y, float ang)
{
    /* a pointing hand made of discs and a thick finger */
    PG_Color skin = pg_rgb(255, 214, 170), edge = pg_rgb(30, 18, 40);
    float ca = cosf(ang), sa = sinf(ang);
    pg_line(r, x, y, x + ca * 60, y + sa * 60, 30, edge); pg_line(r, x, y, x + ca * 60, y + sa * 60, 22, skin);
    pg_disc(r, x + ca * 66, y + sa * 66, 34, edge); pg_disc(r, x + ca * 66, y + sa * 66, 28, skin);
}

static void render_title_ui(SDL_Renderer *r)
{
    float tm = pg_time();
    fill_rect(r, 0, 0, PG_W, 190, pg_rgba(8, 6, 30, 120));
    float s = 0.92f + 0.03f * sinf(tm * 1.6f);
    draw_ui(r, UI_LOGO, 480, 100, s, 1, 0);
    text_c(r, 480, 178, 2, pg_rgb(255, 220, 140), "ROBO ACADEMY STUNT COURSE");
    int cue = G.state_t > 2.0f;
    draw_card_btn(r, R_CARD_A, pg_rgb(70, 190, 255), 0, tm, cue && ((int)(tm * 0.6f) & 1) == 0);
    draw_card_btn(r, R_CARD_S, pg_rgb(255, 150, 60), 1, tm, cue && ((int)(tm * 0.6f) & 1) == 1);
    if (cue) { float hx = ((int)(tm * 0.6f) & 1) ? R_CARD_S.x + 300 : R_CARD_A.x + 300; draw_hand(r, hx + 20 + sinf(tm * 4) * 8, 260 + sinf(tm * 4) * 10, 2.3f); }
}

static void draw_scene_dim(SDL_Renderer *r, int a) { fill_rect(r, 0, 0, PG_W, PG_H, pg_rgba(6, 6, 24, (uint8_t)a)); }

static void draw_stars(SDL_Renderer *r, float cx, float cy, int n, float t)
{
    for (int i = 0; i < 3; i++) {
        float k = ease_back((t - 0.5f - (float)i * 0.3f) / 0.4f);
        int on = i < n;
        float sc = (i == 1 ? 1.05f : 0.82f) * (on ? k : 1.0f);
        float dx = ((float)i - 1) * 150, dy = i == 1 ? -14.0f : 0.0f;
        SDL_Texture *tex = ui_tex[on ? UI_STAR : UI_STAR_OFF];
        SDL_SetTextureAlphaMod(tex, 255);
        float s = 128 * sc * 1.2f;
        if (t < 0.5f + (float)i * 0.3f && on) continue;
        SDL_FRect d = { cx + dx - s * 0.5f, cy + dy - s * 0.5f, s, s };
        SDL_RenderCopyF(r, tex, NULL, &d);
        if (on && k > 0.9f) pg_glow(r, cx + dx, cy + dy, 90, pg_rgba(255, 200, 60, 70));
    }
}

static void icon_retry(SDL_Renderer *r, Rect b)
{
    float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
    pg_ring(r, cx, cy, 26, 9, pg_rgb(255, 255, 255));
    tri_fill(r, cx + 6, cy - 44, cx + 6, cy - 12, cx + 36, cy - 28, pg_rgb(255, 255, 255));
}
static void icon_home(SDL_Renderer *r, Rect b)
{
    float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
    tri_fill(r, cx - 36, cy - 4, cx + 36, cy - 4, cx, cy - 36, pg_rgb(255, 255, 255));
    fill_rect(r, cx - 26, cy - 4, 52, 36, pg_rgb(255, 255, 255)); fill_rect(r, cx - 8, cy + 10, 16, 22, pg_rgb(40, 60, 110));
}
static void icon_next(SDL_Renderer *r, Rect b)
{
    float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
    tri_fill(r, cx - 24, cy - 36, cx - 24, cy + 36, cx + 38, cy, pg_rgb(255, 255, 255));
}

static void render_result_ui(SDL_Renderer *r)
{
    float tm = pg_time(), t = G.state_t;
    draw_scene_dim(r, 150);
    int fail = G.failed;
    draw_ui(r, fail ? UI_AGAIN : (G.lv == 0 ? UI_CLR1 : G.lv == 1 ? UI_CLR2 : UI_CLR3), 480, 66, ease_back(t / 0.5f) * (fail ? 1.0f : 1.0f), 1, 0);
    int sec = (int)G.play_t, cs = (int)((G.play_t - (float)sec) * 100);
    char b[48];
    text_c(r, 480, 112, 2, pg_rgb(230, 235, 255), "YOUR TIME");
    snprintf(b, sizeof b, "%d'%02d\"%02d", sec / 60, sec % 60, cs);
    text_c(r, 480, 134, 6, pg_rgb(255, 255, 255), b);
    draw_stars(r, 480, 262, G.stars, t);
    if (G.mode == 0) { int acc = G.taps > 0 ? G.hits * 100 / G.taps : 0; text_c(r, 480, 340, 2, pg_rgb(255, 120, 100), "ACCURACY"); snprintf(b, sizeof b, "%d%%  (%d/%d)", acc, G.hits, G.taps); }
    else { text_c(r, 480, 340, 2, pg_rgb(255, 190, 80), "SMASHED"); snprintf(b, sizeof b, "%d / %d", G.down, G.total); }
    text_c(r, 480, 362, 4, pg_rgb(255, 150, 120), b);
    if (t > 0.7f) {
        PG_Color e = pg_rgb(255, 255, 255);
        panel(r, R_RETRY, fail ? pg_rgb(210, 110, 20) : pg_rgb(40, 70, 130), fail ? pg_color_lerp(pg_rgb(255, 160, 40), pg_rgb(255, 240, 150), 0.5f + 0.5f * sinf(tm * 5)) : e);
        icon_retry(r, R_RETRY);
        panel(r, R_HOME, pg_rgb(40, 70, 130), e); icon_home(r, R_HOME);
        if (!fail) {
            panel(r, R_FWD, pg_rgb(30, 150, 80), pg_color_lerp(pg_rgb(150, 255, 190), e, 0.5f + 0.5f * sinf(tm * 5)));
            icon_next(r, R_FWD);
        }
    }
}

/* ------------------------------------------------------------------ story panels: 3D pictures made of the game's own models */
static void story_floor(int tex, float size, int n, float y, PG_Color tint)
{
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++)
        obj(M_FLOOR, tex, mT(((float)i - (float)(n - 1) * 0.5f) * size, y, 200 - (float)j * size, 0, size, 1, size), tint, PG3D_BG);
}
static void hero(float x, float y, float z, float yaw, float scale, float armang, float tm, PG_Color tint)
{
    PG_M4 base = mT(x, y, z, yaw, scale, scale, scale);
    obj(M_BOT, TX_BOT, base, tint, 0);
    PG_M4 arm = pg_m4_mul(base, pg_m4_mul(pg_m4_translate(48, 100, 0), pg_m4_rot_z(armang)));
    obj(M_BOTARM, TX_BOT, arm, tint, 0);
    pg3d_blob_shadow(x, y + 0.6f, z, 70 * scale, 0.45f);
    (void)tm;
}
static void gear_show(float x, float y, float z, float scale, float tm)
{
    PG_M4 m = pg_m4_mul(pg_m4_translate(x, y + sinf(tm * 2) * 10, z), pg_m4_mul(pg_m4_rot_y(tm * 0.9f), pg_m4_scale(scale, scale, scale)));
    obj(M_GEAR, TX_GOLD, m, pg_rgb(255, 255, 255), 0);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(x, y + sinf(tm * 2) * 10, z + 30), 240 * scale, 240 * scale, 0, pg_alpha(pg_rgb(255, 210, 90), 0.85f), PG3D_ADDITIVE);
}

static void render_story_scene(SDL_Renderer *r, int idx, float t)
{
    PG_Camera cam;
    float k = clampf(t / 8, 0, 1);
    switch (idx) {
    case 0: {                                           /* academy at night: the golden gear on its stand */
        pg3d_sky(pg_rgb(14, 16, 48), pg_rgb(70, 40, 110)); pg3d_light(pg_v3(0.4f, 0.8f, 0.6f), pg_rgb(255, 240, 220), pg_rgb(130, 140, 190), pg_rgb(70, 70, 100)); pg3d_fog(pg_rgb(30, 24, 70), 900, 2600);
        cam = pg3d_camera_2d_fov(46); cam.eye = pg_v3(lerpf(-30, 20, k), 150, lerpf(560, 470, k)); cam.target = pg_v3(0, 130, 0); pg3d_begin(&cam);
        story_floor(TX_LABFLOOR, 260, 7, 0, pg_rgb(255, 255, 255));
        for (int i = -3; i <= 3; i++) obj(M_QUAD, TX_LABWALL, mT((float)i * 330, 260, -420, 0, 330, 520, 1), pg_rgb(200, 215, 235), PG3D_BG);
        obj(M_CYL, TX_METAL, mT(0, 60, 0, 0, 150, 120, 150), pg_rgb(255, 255, 255), 0);
        obj(M_TORUS, TX_GOLD, mT(0, 124, 0, 0, 200, 200, 200), pg_rgb(255, 255, 255), 0);
        pg3d_blob_shadow(0, 0.6f, 0, 150, 0.5f);
        gear_show(0, 250, 0, 1.5f, t);
        hero(-250, 0, 120, 0.5f, 1.1f, 0.14f + (0.5f + 0.5f * sinf(t * 5)) * 2.6f, t, pg_rgb(150, 215, 255));
        for (int i = 0; i < 3; i++) hero(200 + (float)i * 120, fabsf(sinf(t * 3 + (float)i)) * 22, 80 - (float)i * 50, -0.5f, 0.8f, 0.14f, t, pal_c(i + 1, 0.3f));
        for (int i = 0; i < 4; i++) pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(-120 + (float)i * 90, 220 + sinf(t * 3 + (float)i) * 30, 60), 26, 26, t + (float)i, pg_rgb(255, 235, 150), 0);
        break; }
    case 1: {                                           /* Big Bolt rolls off with the gear */
        pg3d_sky(pg_rgb(60, 16, 40), pg_rgb(255, 120, 60)); pg3d_light(pg_v3(0.4f, 0.8f, 0.6f), pg_rgb(255, 220, 190), pg_rgb(170, 130, 160), pg_rgb(90, 60, 70)); pg3d_fog(pg_rgb(200, 90, 70), 900, 2800);
        cam = pg3d_camera_2d_fov(48); cam.eye = pg_v3(-60, 170, 640); cam.target = pg_v3(lerpf(40, 120, k), 150, 0); pg3d_begin(&cam);
        story_floor(TX_LABFLOOR, 260, 7, 0, pg_rgb(255, 210, 200));
        for (int i = -3; i <= 3; i++) obj(M_QUAD, TX_LABWALL, mT((float)i * 330, 260, -500, 0, 330, 520, 1), pg_rgb(255, 200, 180), PG3D_BG);
        float bx = lerpf(60, 360, smoother(k));
        PG_M4 m = pg_m4_mul(pg_m4_translate(bx, 0, -60), pg_m4_mul(pg_m4_rot_y(-0.6f - k * 0.5f), pg_m4_scale(1.0f, 1.0f + 0.01f * sinf(t * 6), 1.0f)));
        obj(M_BOSS, TX_BOSS, m, pg_rgb(255, 255, 255), 0); pg3d_blob_shadow(bx, 0.6f, -60, 300, 0.5f);
        gear_show(bx - 20, 140, 90, 0.9f, t);
        float sh = sinf(t * 30) * 4;
        hero(-260 + sh, 0, 140, 0.5f, 1.15f, 2.7f, t, pg_rgb(150, 215, 255));
        pg3d_sprite(tx[TX_WARN], pg_v3(-190, 255 + sinf(t * 8) * 6, 140), 60, 60, 0, pg_rgb(255, 255, 255), 0);
        for (int i = 0; i < 6; i++) pg3d_sprite(tx[TX_BLOB], pg_v3(bx + 160 + (float)i * 30, 80 + fabsf(sinf(t * 2 + (float)i)) * 120, 120 - (float)i * 20), 40, 40, t * 3, pal_c(i, 0.1f), 0);
        break; }
    case 2: {                                           /* to the city: the trail leads to the skyline */
        pg3d_sky(pg_rgb(40, 30, 100), pg_rgb(255, 130, 90)); pg3d_light(pg_v3(0.4f, 0.8f, 0.6f), pg_rgb(255, 200, 170), pg_rgb(150, 130, 190), pg_rgb(100, 80, 90)); pg3d_fog(pg_rgb(220, 120, 100), 1000, 3600);
        cam = pg3d_camera_2d_fov(50); cam.eye = pg_v3(lerpf(-120, 40, k), 120, 520); cam.target = pg_v3(60, 150, -600); pg3d_begin(&cam);
        story_floor(TX_PLANK, 260, 9, 0, pg_rgb(255, 255, 255));
        obj(M_QUAD, TX_SKYL2, mT(0, 560, -3000, 0, 9000, 1900, 1), pg_rgb(255, 255, 255), PG3D_BG | PG3D_NOFOG);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(0, 200, -3100), 3200, 2200, 0, pg_rgba(255, 150, 70, 180), PG3D_BG | PG3D_NOFOG);
        for (int i = 0; i < 9; i++) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(-60 + (float)i * 14, 3, 200 - (float)i * 140), 90, 90, 0, pg_alpha(pg_rgb(255, 210, 90), 0.5f + 0.4f * sinf(t * 6 - (float)i)), PG3D_ADDITIVE);
        PG_M4 m = pg_m4_mul(pg_m4_translate(120, 0, -1100), pg_m4_rot_y(0.2f)); m = pg_m4_mul(m, pg_m4_scale(0.8f, 0.8f, 0.8f));
        obj(M_BOSS, TX_BOSS, m, pg_rgb(255, 255, 255), 0);
        hero(-150, fabsf(sinf(t * 7)) * 14, 200, -0.25f, 1.1f, 2.4f, t, pg_rgb(150, 215, 255));
        for (int i = 0; i < 2; i++) obj(M_CONE, TX_METAL, mT(-420 + (float)i * 40, 30, -300 - (float)i * 80, 0, 60, 70, 60), pg_rgb(255, 150, 60), 0);
        break; }
    case 3: {                                           /* the lab door */
        pg3d_sky(pg_rgb(10, 22, 36), pg_rgb(30, 70, 90)); pg3d_light(pg_v3(0.3f, 0.8f, 0.55f), pg_rgb(220, 240, 235), pg_rgb(140, 170, 190), pg_rgb(60, 80, 90)); pg3d_fog(pg_rgb(22, 52, 66), 800, 2600);
        cam = pg3d_camera_2d_fov(48); cam.eye = pg_v3(0, 170, lerpf(700, 520, k)); cam.target = pg_v3(0, 200, -400); pg3d_begin(&cam);
        story_floor(TX_LABFLOOR, 260, 7, 0, pg_rgb(255, 255, 255));
        for (int i = -3; i <= 3; i++) obj(M_QUAD, TX_LABWALL, mT((float)i * 330, 260, -520, 0, 330, 520, 1), pg_rgb(200, 215, 235), PG3D_BG);
        obj(M_QUAD, TX_DOOR, mT(0, 250, -515, 0, 560, 560, 1), pg_rgb(255, 255, 255), 0);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(0, 250, -490), 700 + sinf(t * 3) * 40, 700 + sinf(t * 3) * 40, 0, pg_alpha(pg_rgb(255, 80, 40), 0.55f), PG3D_ADDITIVE);
        hero(-200, 0, 80, 0.45f, 1.15f, 2.7f, t, pg_rgb(150, 215, 255));
        for (int i = 0; i < 3; i++) hero(190 + (float)i * 110, 0, 40 - (float)i * 40, -0.4f, 0.85f, 0.14f + (i == 1 ? 2.6f : 0), t, pal_c(i + 1, 0.3f));
        break; }
    default: {                                          /* party: the gear is home */
        pg3d_sky(pg_rgb(40, 30, 110), pg_rgb(255, 150, 90)); pg3d_light(pg_v3(0.4f, 0.8f, 0.6f), pg_rgb(255, 235, 210), pg_rgb(170, 160, 210), pg_rgb(100, 90, 110)); pg3d_fog(pg_rgb(230, 130, 100), 1000, 3000);
        cam = pg3d_camera_2d_fov(46); cam.eye = pg_v3(lerpf(-40, 40, k), 160, 560); cam.target = pg_v3(0, 160, 0); pg3d_begin(&cam);
        story_floor(TX_LABFLOOR, 260, 7, 0, pg_rgb(255, 235, 220));
        for (int i = -3; i <= 3; i++) obj(M_QUAD, TX_LABWALL, mT((float)i * 330, 260, -450, 0, 330, 520, 1), pg_rgb(255, 220, 200), PG3D_BG);
        obj(M_CYL, TX_METAL, mT(0, 60, 0, 0, 150, 120, 150), pg_rgb(255, 255, 255), 0); obj(M_TORUS, TX_GOLD, mT(0, 124, 0, 0, 200, 200, 200), pg_rgb(255, 255, 255), 0);
        pg3d_blob_shadow(0, 0.6f, 0, 150, 0.5f);
        gear_show(0, 260, 0, 1.6f, t);
        hero(-230, fabsf(sinf(t * 5)) * 60, 120, 0.4f, 1.15f, 2.8f, t, pg_rgb(150, 215, 255));
        for (int i = 0; i < 3; i++) hero(190 + (float)i * 90, fabsf(sinf(t * 4 + (float)i)) * 40, 100 - (float)i * 60, -0.4f, 0.8f, 2.6f, t, pal_c(i + 1, 0.3f));
        PG_M4 m = pg_m4_mul(pg_m4_translate(-420, 0, -120), pg_m4_mul(pg_m4_rot_y(0.5f), pg_m4_scale(0.7f, 0.7f, 0.7f)));
        obj(M_BOSS, TX_BOSS, m, pg_rgb(255, 255, 255), 0);
        for (int i = 0; i < 70; i++) {
            float ph = (float)i * 0.37f, y = 520 - fmodf(t * 120 + (float)i * 53, 560);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(-440 + fmodf((float)i * 97, 880) + sinf(t * 2 + ph) * 30, y, -60 + fmodf((float)i * 31, 260)), 14, 20, t * 3 + ph, pg_hsv(fmodf((float)i * 47, 360), 0.75f, 1), 0);
        }
        break; }
    }
    pg3d_end(r);
}

static void render_story_ui(SDL_Renderer *r)
{
    float tm = pg_time();
    static const char *cap[5] = { "GOLDEN GEAR", "UH-OH!", "TO THE ROOFS!", "THE LAB!", "YOU DID IT!" };
    fill_rect(r, 0, 0, PG_W, 42, pg_rgb(6, 4, 18)); fill_rect(r, 0, PG_H - 74, PG_W, 74, pg_rgb(6, 4, 18));
    fill_rect(r, 0, 42, PG_W, 4, pg_rgb(255, 190, 60)); fill_rect(r, 0, PG_H - 78, PG_W, 4, pg_rgb(255, 190, 60));
    text_c(r, 480, PG_H - 62, 5, pg_rgb(255, 232, 150), cap[G.story % 5]);
    float bob = sinf(tm * 5) * 5;
    Rect b = { 830 + bob, 470, 100, 60 };
    tri_fill(r, b.x + 20, b.y + 6, b.x + 20, b.y + 54, b.x + 80, b.y + 30, pg_rgb(255, 214, 70));
    for (int i = 0; i < 5; i++) pg_disc(r, 100 + (float)i * 18, 506, 5, (i == G.story) ? pg_rgb(255, 214, 70) : pg_rgb(80, 76, 110));
}

/* ------------------------------------------------------------------ render */
static void render_card_scene(SDL_Renderer *r)
{
    Pose p = stop_pose(G.lv, 0);
    float k = clampf(G.state_t / 2.6f, 0, 1);
    p.z += lerpf(900, 760, k); p.y = lerpf(340, 300, k); p.pitch = 0.42f; p.x += 260; p.yaw -= 0.35f;
    cam_set(p, FOV);
    pg3d_begin(&C.cam);
    render_world(G.lv, 0, LV()->fog_e);
    pg3d_end(r);
}

static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    if (G.state == ST_STORY) { render_story_scene(r, G.story, G.story_t); render_story_ui(r); return; }
    if (G.state == ST_CARD) {
        render_card_scene(r);
        draw_scene_dim(r, 70);
        float u = clampf(G.state_t / 0.4f, 0, 1);
        fill_rect(r, 0, 170, PG_W, 190, pg_rgba(8, 6, 30, 200)); fill_rect(r, 0, 170, PG_W, 4, pg_rgb(255, 190, 60)); fill_rect(r, 0, 356, PG_W, 4, pg_rgb(255, 190, 60));
        draw_ui(r, UI_STAGE1 + G.lv, 480, 235, ease_back(u), 1, 0);
        text_c(r, 480, 300, 4, pg_rgb(255, 232, 150), LV()->name);
        /* tap hint: a bobbing arrow */
        tri_fill(r, 840 + sinf(tm * 5) * 5, 420, 840 + sinf(tm * 5) * 5, 480, 900 + sinf(tm * 5) * 5, 450, pg_rgb(255, 214, 70));
        return;
    }
    Pose p;
    if (G.state == ST_TITLE) {
        Pose a = stop_pose(0, 1);
        a.x += sinf(tm * 0.25f) * 60; a.y += 14 + sinf(tm * 0.2f) * 10; a.yaw += sinf(tm * 0.2f) * 0.06f; a.pitch = 0.1f;
        p = a;
        frame_set(&LEVELS[0].stops[1]);
        for (int i = 0; i < MAXT; i++) if (tg[i].used) tgt_world(&tg[i]);
    } else p = play_pose();
    cur_pose = p;
    cam_set(p, FOV + (G.state == ST_PLAY && G.phase == PH_TRAVEL ? 0 : 0));
    pg3d_begin(&C.cam);
    render_world(G.lv, 1, LV()->fog_e);
    if (G.state == ST_PLAY) render_duck_wall(G.phase == PH_FAIL ? smoother(clampf(G.pt / 0.4f, 0, 1)) : G.duck);
    pg3d_end(r);
    if (G.state == ST_TITLE) render_title_ui(r);
    else if (G.state == ST_PLAY) { draw_hud(r); }
    else if (G.state == ST_RESULT) render_result_ui(r);
    draw_ripples(r);
}

/* ------------------------------------------------------------------ init */
static int init(SDL_Renderer *r)
{
    if (art_init(r)) return 1;
    memset(&G, 0, sizeof G);
    G.state = ST_TITLE; G.lv = 0; G.mode = 0;
    level_build(0, &scene);
    G.hits = G.taps = 0;
    return 0;
}

static void shutdown(void) { art_free(); }

static const PG_Game game = { "rail-rush", "Rail Rush", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
