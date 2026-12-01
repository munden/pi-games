/* castle-wall - first person on a castle wall: swipe up to lob rocks and bombs at the horde marching in.
 * Swipe length and speed set the distance, the swipe direction sets the aim. Waves are endless; when the wall falls
 * the best score is saved.  Tuning tables: tuning.h.  Textures: paint.c.  Notes: README.md */
#include "cw.h"
#include "tuning.h"
#include <string.h>
#include <stdlib.h>

#define MAXE    56
#define MAXQ    260
#define MAXP    48
#define MAXFX   320
#define MAXPOP  14
#define NMERL   7
#define MAXPREV (PG_MAX_TOUCH + 1)

/* ---- world layout: +x right, +y up, +z toward the player; the player stands at the origin ---- */
#define EYE_Y      260.0f
#define PITCH      (-14.0f * PG_PI / 180.0f)
#define FOV_DEG    62.0f
#define WALK_Y     110.0f
#define MERL_Z     (-160.0f)
#define GLACIS_Z0  (-170.0f)      /* top of the sloping wall face */
#define GLACIS_Z1  (-480.0f)      /* foot of the wall: enemies gather here */
#define SPAWN_Z    (-1950.0f)
#define GRAV       1100.0f
#define FOCAL      (270.0f / 0.60086f)          /* tan(31 deg) */

#ifndef CW_START_WAVE
#define CW_START_WAVE 1                          /* -DCW_START_WAVE=12 for late-wave tests */
#endif

typedef struct { PG_V3 eye, fwd, right, up; } Basis;
enum { AMMO_ROCK, AMMO_BOMB };
enum { GS_PLAY, GS_CRUMBLE, GS_RESULTS };
enum { WV_BREATHE, WV_ACTIVE };

/* ------------------------------------------------------------------ enemy models */
enum { MS_BOX, MS_CYL8, MS_CYL6, MS_SPH, MS_SPHLO, MS_CONE4, MS_CONE5, MS_CONE8, MS_COUNT };
enum { SL_SKIN, SL_HEAD, SL_CLOTH, SL_METAL, SL_PLANK, SL_SHIELD, SL_ROOF, SL_LOG, SL_BANNER };
enum { R_STAT, R_LEGL, R_LEGR, R_ARML, R_ARMR, R_RAM };
typedef struct { uint8_t mesh, slot, role, lod; float p[3], o[3], s[3], r[3]; } Part;
#define P(m, sl, ro, lo, px, py, pz, ox, oy, oz, sx, sy, sz, rx, ry, rz) \
    { m, sl, ro, lo, { px, py, pz }, { ox, oy, oz }, { sx, sy, sz }, { rx, ry, rz } }
#define PI_F 3.14159265f

#define TROLL_PARTS \
    P(MS_CYL8, SL_SKIN, R_STAT, 1, 0, 108, 0, 0, 0, 0, 36, 36, 28, 0, 0, 0), \
    P(MS_CYL8, SL_CLOTH, R_STAT, 1, 0, 80, 0, 0, 0, 0, 39, 14, 31, 0, 0, 0), \
    P(MS_SPH, SL_HEAD, R_STAT, 1, 0, 162, 8, 0, 0, 0, 27, 24, 25, 0, 0, 0), \
    P(MS_BOX, SL_SKIN, R_LEGL, 0, -17, 70, 0, 0, -35, 0, 12, 35, 12, 0, 0, 0), \
    P(MS_BOX, SL_SKIN, R_LEGR, 0, 17, 70, 0, 0, -35, 0, 12, 35, 12, 0, 0, 0), \
    P(MS_BOX, SL_SKIN, R_ARML, 0, -50, 138, 0, 0, -32, 0, 10, 32, 10, 0, 0, 0), \
    P(MS_BOX, SL_SKIN, R_ARMR, 0, 50, 138, 0, 0, -32, 0, 10, 32, 10, 0, 0, 0), \
    P(MS_CONE5, SL_PLANK, R_ARMR, 0, 50, 138, 0, 0, -48, 18, 17, 40, 17, PI_F, 0, 0), \
    P(MS_BOX, SL_CLOTH, R_LEGL, 0, -17, 70, 0, 0, -68, 5, 14, 5, 17, 0, 0, 0), \
    P(MS_BOX, SL_CLOTH, R_LEGR, 0, 17, 70, 0, 0, -68, 5, 14, 5, 17, 0, 0, 0), \
    P(MS_BOX, SL_SKIN, R_STAT, 1, 0, 172, 22, 0, 0, 0, 24, 5, 8, 0, 0, 0)

static const Part PARTS_GOBLIN[] = {
    P(MS_CYL6, SL_CLOTH, R_STAT, 1, 0, 56, 0, 0, 0, 0, 17, 17, 13, 0, 0, 0),
    P(MS_SPH, SL_HEAD, R_STAT, 1, 0, 88, 3, 0, 0, 0, 21, 19, 19, 0, 0, 0),
    P(MS_CONE4, SL_SKIN, R_STAT, 0, -20, 92, 0, 0, 0, 0, 4, 14, 2, 0, 0, 1.35f),
    P(MS_CONE4, SL_SKIN, R_STAT, 0, 20, 92, 0, 0, 0, 0, 4, 14, 2, 0, 0, -1.35f),
    P(MS_BOX, SL_SKIN, R_LEGL, 0, -8, 40, 0, 0, -20, 0, 6, 20, 6, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_LEGR, 0, 8, 40, 0, 0, -20, 0, 6, 20, 6, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_ARML, 0, -23, 72, 0, 0, -14, 0, 5, 15, 5, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_ARMR, 0, 23, 72, 0, 0, -14, 0, 5, 15, 5, 0, 0, 0),
    P(MS_CONE5, SL_PLANK, R_ARMR, 0, 23, 72, 0, 0, -18, 8, 7, 17, 7, PI_F, 0, 0),
    P(MS_BOX, SL_CLOTH, R_LEGL, 0, -8, 40, 0, 0, -38, 4, 7, 3.5f, 9, 0, 0, 0),
    P(MS_BOX, SL_CLOTH, R_LEGR, 0, 8, 40, 0, 0, -38, 4, 7, 3.5f, 9, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_ARML, 0, -23, 72, 0, 0, -31, 0, 5.5f, 4, 5.5f, 0, 0, 0),
    P(MS_CONE4, SL_HEAD, R_STAT, 0, 0, 86, 20, 0, 0, 0, 3.5f, 6, 3.5f, 1.5708f, 0.785f, 0),
};
static const Part PARTS_SHIELD[] = {
    P(MS_CYL6, SL_CLOTH, R_STAT, 1, 0, 58, 0, 0, 0, 0, 19, 19, 14, 0, 0, 0),
    P(MS_SPH, SL_HEAD, R_STAT, 1, 0, 92, 3, 0, 0, 0, 22, 20, 20, 0, 0, 0),
    P(MS_CONE8, SL_METAL, R_STAT, 1, 0, 108, 3, 0, 0, 0, 21, 14, 21, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_LEGL, 0, -9, 40, 0, 0, -20, 0, 7, 20, 7, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_LEGR, 0, 9, 40, 0, 0, -20, 0, 7, 20, 7, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_ARML, 0, -25, 76, 0, 0, -14, 0, 5, 15, 5, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_ARMR, 0, 25, 76, 0, 0, -14, 0, 5, 15, 5, 0, 0, 0),
    P(MS_BOX, SL_METAL, R_ARMR, 0, 25, 76, 0, 0, -34, 10, 2.5f, 24, 1.5f, 0, 0, 0),
    P(MS_CYL8, SL_SHIELD, R_STAT, 1, -18, 68, 24, 0, 0, 0, 33, 3, 33, 1.5708f, 0, 0),
    P(MS_BOX, SL_METAL, R_LEGL, 0, -9, 40, 0, 0, -38, 4, 8, 3.5f, 10, 0, 0, 0),
    P(MS_BOX, SL_METAL, R_LEGR, 0, 9, 40, 0, 0, -38, 4, 8, 3.5f, 10, 0, 0, 0),
};
static const Part PARTS_TROLL[] = { TROLL_PARTS };
static const Part PARTS_GIANT[] = {
    TROLL_PARTS,
    P(MS_CONE5, SL_CLOTH, R_STAT, 1, -24, 184, 6, 0, 0, 0, 7, 22, 7, 0, 0, 0.7f),
    P(MS_CONE5, SL_CLOTH, R_STAT, 1, 24, 184, 6, 0, 0, 0, 7, 22, 7, 0, 0, -0.7f),
    P(MS_SPHLO, SL_METAL, R_STAT, 0, -46, 148, 0, 0, 0, 0, 18, 12, 18, 0, 0, 0),
    P(MS_SPHLO, SL_METAL, R_STAT, 0, 46, 148, 0, 0, 0, 0, 18, 12, 18, 0, 0, 0),
};
static const Part PARTS_RAM[] = {
    P(MS_BOX, SL_ROOF, R_STAT, 1, -29, 94, 0, 0, 0, 0, 3, 46, 100, 0, 0, -0.7f),
    P(MS_BOX, SL_ROOF, R_STAT, 1, 29, 94, 0, 0, 0, 0, 3, 46, 100, 0, 0, 0.7f),
    P(MS_CYL8, SL_LOG, R_RAM, 1, 0, 66, 0, 0, 0, 0, 13, 95, 13, 1.5708f, 0, 0),
    P(MS_CONE8, SL_METAL, R_RAM, 1, 0, 66, 108, 0, 0, 0, 17, 14, 17, 1.5708f, 0, 0),
    P(MS_BOX, SL_SKIN, R_LEGL, 0, -40, 40, 50, 0, -20, 0, 6, 20, 6, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_LEGR, 0, 40, 40, 50, 0, -20, 0, 6, 20, 6, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_LEGR, 0, -40, 40, -50, 0, -20, 0, 6, 20, 6, 0, 0, 0),
    P(MS_BOX, SL_SKIN, R_LEGL, 0, 40, 40, -50, 0, -20, 0, 6, 20, 6, 0, 0, 0),
    P(MS_CYL6, SL_CLOTH, R_STAT, 1, -64, 60, 50, 0, 0, 0, 12, 16, 12, 0, 0, 0),
    P(MS_SPHLO, SL_HEAD, R_STAT, 1, -64, 90, 52, 0, 0, 0, 15, 14, 14, 0, 0, 0),
    P(MS_CYL6, SL_CLOTH, R_STAT, 0, 64, 60, -50, 0, 0, 0, 12, 16, 12, 0, 0, 0),
    P(MS_SPHLO, SL_HEAD, R_STAT, 0, 64, 90, -48, 0, 0, 0, 15, 14, 14, 0, 0, 0),
};
static const Part PARTS_TOWER[] = {
    P(MS_BOX, SL_PLANK, R_STAT, 1, 0, 52, 0, 0, 0, 0, 62, 50, 62, 0, 0, 0),
    P(MS_BOX, SL_PLANK, R_STAT, 1, 0, 168, 0, 0, 0, 0, 56, 70, 56, 0, 0, 0),
    P(MS_BOX, SL_LOG, R_STAT, 1, 0, 262, 0, 0, 0, 0, 66, 26, 66, 0, 0, 0),
    P(MS_CONE4, SL_ROOF, R_STAT, 1, 0, 333, 0, 0, 0, 0, 92, 46, 92, 0, 0.785398f, 0),
    P(MS_BOX, SL_BANNER, R_STAT, 0, 0, 398, 0, 0, 0, 0, 22, 18, 2, 0, 0, 0),
    P(MS_CYL6, SL_LOG, R_STAT, 1, 0, 26, 38, 0, 0, 0, 26, 76, 26, 0, 0, 1.5708f),
    P(MS_CYL6, SL_LOG, R_STAT, 0, 0, 26, -38, 0, 0, 0, 26, 76, 26, 0, 0, 1.5708f),
    P(MS_BOX, SL_PLANK, R_STAT, 0, 0, 150, 64, 0, 0, 0, 38, 48, 3, 0, 0, 0),
};
typedef struct { const Part *p; int n; int family; } Model;
#define MODEL(a, fam) { a, (int)(sizeof a / sizeof a[0]), fam }
static const Model MODELS[E_COUNT] = {
    MODEL(PARTS_GOBLIN, 0), MODEL(PARTS_SHIELD, 1), MODEL(PARTS_TROLL, 2), MODEL(PARTS_RAM, 0), MODEL(PARTS_GIANT, 3), MODEL(PARTS_TOWER, 0),
};
#define MAXPARTS 20
static PG_M4 PLM[E_COUNT][MAXPARTS];     /* per part: T(o) * Rz * Ry * Rx * S, built once */

/* ------------------------------------------------------------------ state */
typedef struct {
    bool alive, dying, boss;
    uint8_t type;
    float x, y, z, vy, tx, tz;
    float hp, maxhp, bscale, spdmul;
    float phase, stun, hurt, strike, kx, kz;
    float dt_, dvx, dvz, spinx, spinz, rotx, rotz;     /* dying tumble */
} Enemy;
typedef struct { float t; uint8_t type, boss; } Spawn;
typedef struct { bool on; int kind; PG_V3 p, v; float rot, spin, trail; int bounces; } Proj;
enum { FX_GLOW, FX_STAR, FX_SMOKE, FX_RING, FX_CHIP };
typedef struct { bool on; int kind; PG_V3 p, v; float life, max, s0, s1, rot, vrot, grav, drag; PG_Color c; } Fx;
typedef struct { bool on; PG_V3 p; float life, max; int val; int kind; } Pop;       /* kind 0 score, 1 text */
typedef struct { bool on, btn; float sx, sy, x, y, hx[8], hy[8], sp[10]; int n, tick; } Fin;
typedef struct { bool ok; float p, D, ax, tof; PG_V3 land, start, vel; } Aim;
typedef struct { bool on; Aim a; int kind; } Preview;
typedef struct { float x; int state; float t, vx, vy, vz, rx, rz, vrx, vrz, y, z, thr; } Merlon;   /* 0 intact 1 falling 2 gone 3 rebuilding */
typedef struct { uint32_t magic, score, wave; } Best;

static Tex T;
static PG_Mesh *M[MS_COUNT], *m_floor[3], *m_glacis, *m_walk, *m_quad, *m_merl, *m_tower, *m_rock, *m_bomb;
static Enemy E[MAXE];
static Spawn Q[MAXQ];
static Proj PR[MAXP];
static Fx FX[MAXFX];
static Pop POP[MAXPOP];
static Fin fin[PG_MAX_TOUCH];
static Preview prev[MAXPREV];
static Merlon MER[NMERL];
static int gs, wv_state, wave, nq, qi, ammo, bombs, score, combo_n, new_best, fx_next, pop_next, first_throw_done;
static Best best;
static float wv_t, wall_hp, bomb_t, combo_t, shake, crumble_t, results_t, idle_t, hand_t, hand_aim, hand_prev, wave_time, repair_glow, bomb_flash;
static float cd_whoosh, cd_thud, cd_pop, cd_wall, cd_boom, cd_chip, pad_charge, pad_ax = 480.0f, fx_scale = 1.0f;
static bool pad_hold, pad_seen;
static PG_Mesh *m_glow1, *m_glow2, *m_far;
static Basis AB;                       /* the steady aiming camera (no shake) */
static struct { bool on; float t; int step; } chimes[8];
static float tree_x[64], tree_z[64], tree_s[64];
static int ntree;

#define WHITE pg_rgb(255, 255, 255)
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float sqf(float v) { return v * v; }

static Basis basis_make(PG_V3 eye, float yaw, float pitch)
{
    Basis b;
    b.eye = eye;
    b.fwd = pg_v3(sinf(yaw) * cosf(pitch), sinf(pitch), -cosf(yaw) * cosf(pitch));
    b.right = pg_v3_norm(pg_v3_cross(b.fwd, pg_v3(0, 1, 0)));
    b.up = pg_v3_cross(b.right, b.fwd);
    return b;
}

static float ground_h(float z)
{
    if (z <= GLACIS_Z1) return 0;
    if (z >= GLACIS_Z0) return WALK_Y;
    return WALK_Y * (z - GLACIS_Z1) / (GLACIS_Z0 - GLACIS_Z1);
}

/* ------------------------------------------------------------------ audio (events only) */
static void snd_pop(void)   { if (cd_pop > 0) return; cd_pop = 0.045f; pg_sfx_pop(0.42f); }
static void snd_thud(float v) { if (cd_thud > 0) return; cd_thud = 0.06f; pg_sfx_thud(v); }
static void snd_whoosh(float v) { if (cd_whoosh > 0) return; cd_whoosh = 0.09f; pg_sfx_whoosh(v); }
static void snd_boom(void)
{
    if (cd_boom > 0) return;
    cd_boom = 0.2f;
    pg_tone(PG_WAVE_NOISE, 1400, 120, 700, 0.55f);
    pg_tone(PG_WAVE_SINE, 110, 38, 650, 0.6f);
}
static void snd_wall(void)
{
    if (cd_wall > 0) return;
    cd_wall = 0.28f;
    pg_tone(PG_WAVE_SINE, 150, 55, 220, 0.5f);
    pg_tone(PG_WAVE_NOISE, 500, 120, 160, 0.3f);
}
static void chime_queue(float delay, int step)
{
    for (int i = 0; i < 8; i++) if (!chimes[i].on) { chimes[i].on = true; chimes[i].t = delay; chimes[i].step = step; return; }
}

/* ------------------------------------------------------------------ effects */
static void fx_add(int kind, PG_V3 p, PG_V3 v, float life, float s0, float s1, PG_Color c, float grav, float drag, float rot, float vrot)
{
    Fx *f = &FX[fx_next];
    fx_next = (fx_next + 1) % MAXFX;
    f->on = true; f->kind = kind; f->p = p; f->v = v; f->life = f->max = life; f->s0 = s0; f->s1 = s1; f->c = c;
    f->grav = grav; f->drag = drag; f->rot = rot; f->vrot = vrot;
}
static int fxn(int n) { int k = (int)((float)n * fx_scale); return k < 1 ? 1 : k; }

static void fx_dust(PG_V3 p, int n, float size, float spread)
{
    for (int i = 0, k = fxn(n); i < k; i++) {
        float a = pg_randf() * PG_TAU, s = pg_rand_range(0.3f, 1.0f) * spread;
        PG_V3 v = pg_v3(cosf(a) * s, pg_rand_range(20, 90), sinf(a) * s * 0.7f);
        float g = pg_rand_range(0.55f, 0.85f);
        fx_add(FX_SMOKE, p, v, pg_rand_range(0.6f, 1.2f), size * 0.5f, size * pg_rand_range(1.0f, 1.8f), pg_rgba((uint8_t)(150 * g + 40), (uint8_t)(128 * g + 34), (uint8_t)(104 * g + 30), 170), -20, 2.2f, 0, 0);
    }
}
static void fx_stars(PG_V3 p, int n, float speed, float size)
{
    for (int i = 0, k = fxn(n); i < k; i++) {
        float a = pg_randf() * PG_TAU, e = pg_rand_range(-0.2f, 1.0f);
        PG_V3 v = pg_v3(cosf(a) * speed * pg_rand_range(0.4f, 1), speed * (0.4f + e) * pg_rand_range(0.5f, 1.1f), sinf(a) * speed * 0.5f);
        PG_Color c = pg_hsv(pg_rand_range(28, 62), pg_rand_range(0.2f, 0.75f), 1);
        fx_add(FX_STAR, p, v, pg_rand_range(0.55f, 0.95f), size, size * 0.3f, c, 600, 1.2f, pg_randf() * 6, pg_rand_range(-8, 8));
    }
}
static void fx_chips(PG_V3 p, int n, float speed)
{
    for (int i = 0, k = fxn(n); i < k; i++) {
        float a = pg_randf() * PG_TAU;
        PG_V3 v = pg_v3(cosf(a) * speed * pg_rand_range(0.3f, 1), speed * pg_rand_range(0.5f, 1.3f), sinf(a) * speed * 0.6f);
        float g = pg_rand_range(0.6f, 1.0f);
        fx_add(FX_CHIP, p, v, pg_rand_range(0.7f, 1.3f), pg_rand_range(5, 10), 3, pg_rgb((uint8_t)(140 * g), (uint8_t)(130 * g), (uint8_t)(118 * g)), 900, 0.2f, 0, 0);
    }
}
static void fx_ring(PG_V3 p, float r0, float r1, float life, PG_Color c)
{
    fx_add(FX_RING, pg_v3(p.x, p.y + 3, p.z), pg_v3(0, 0, 0), life, r0, r1, c, 0, 0, 0, 0);
}
static void fx_pop_enemy(const Enemy *e, bool big)
{
    const EnemyDef *d = &ED[e->type];
    PG_V3 c = pg_v3(e->x, e->y + d->height * e->bscale * 0.5f, e->z);
    fx_stars(c, big ? 22 : 9, big ? 520 : 320, big ? 46 : 26);
    fx_dust(c, big ? 12 : 4, big ? 150 : 70, big ? 160 : 90);
    fx_add(FX_GLOW, c, pg_v3(0, 0, 0), 0.35f, 40, big ? 360 : 150, pg_rgba(255, 200, 110, 180), 0, 0, 0, 0);
}

static void pop_add(PG_V3 p, int val, int kind)
{
    Pop *q = &POP[pop_next];
    pop_next = (pop_next + 1) % MAXPOP;
    q->on = true; q->p = p; q->life = q->max = kind ? 1.3f : 1.0f; q->val = val; q->kind = kind;
}

/* ------------------------------------------------------------------ throwing */
static float power_from(float len, float speed)
{
    float ls = clampf((len - 40.0f) / (SWIPE_LEN_FULL - 40.0f), 0, 1);
    float ss = clampf((speed - SWIPE_SPEED_MIN) / (SWIPE_SPEED_FULL - SWIPE_SPEED_MIN), 0, 1);
    return clampf(0.55f * ls + 0.45f * ss, 0, 1);
}

/* ax = screen column the landing point should appear in, p = power */
static Aim aim_make(float ax, float p)
{
    Aim a;
    a.ok = true;
    a.p = clampf(p, 0, 1);
    a.ax = clampf(ax, -260, 1220);
    a.D = RANGE_MIN + (RANGE_MAX - RANGE_MIN) * powf(a.p, 1.1f);
    float tz = -a.D, gy = ground_h(tz);
    PG_V3 q = pg_v3(0, gy, tz);
    float zc = pg_v3_dot(pg_v3_sub(q, AB.eye), AB.fwd);
    a.land = pg_v3((a.ax - PG_W * 0.5f) / FOCAL * zc, gy, tz);
    a.start = pg_v3_add(pg_v3_add(AB.eye, pg_v3_scale(AB.fwd, 110)), pg_v3(clampf((a.ax - 480.0f) * 0.06f, -30, 30), -62, 0));
    a.tof = clampf(0.85f + a.D * 0.00055f, 0.85f, 2.0f);
    a.vel = pg_v3((a.land.x - a.start.x) / a.tof, (a.land.y - a.start.y + 0.5f * GRAV * a.tof * a.tof) / a.tof, (a.land.z - a.start.z) / a.tof);
    return a;
}

/* swipe (sx,sy)->(x,y) at the given peak speed; false if it is not an upward swipe */
static bool swipe_aim(float sx, float sy, float x, float y, float speed, Aim *out)
{
    float dy = sy - y, dx = x - sx, len = sqrtf(dx * dx + dy * dy);
    if (dy < SWIPE_MIN_UP || fabsf(dx) > 1.7f * dy) return false;
    *out = aim_make(sx + dx * 1.4f, power_from(len, speed));
    return true;
}

static void do_throw(const Aim *a, int kind)
{
    if (kind == AMMO_BOMB && bombs <= 0) kind = AMMO_ROCK;
    for (int i = 0; i < MAXP; i++) {
        if (PR[i].on) continue;
        Proj *p = &PR[i];
        memset(p, 0, sizeof *p);
        p->on = true; p->kind = kind; p->p = a->start; p->v = a->vel; p->spin = pg_rand_range(-9, 9);
        if (kind == AMMO_BOMB) { bombs--; if (bombs <= 0) ammo = AMMO_ROCK; }
        snd_whoosh(0.3f + 0.2f * a->p);
        hand_t = 0.001f; hand_aim = clampf((a->ax - 480.0f) / 480.0f, -1, 1);
        first_throw_done = 1; idle_t = 0;
        return;
    }
}

/* ------------------------------------------------------------------ enemies */
static float wall_dmg_mul(void) { return clampf(WALL_EASY_START + WALL_EASY_RAMP * (float)(wave - 1), WALL_EASY_START, 1.0f); }

static void wall_hit(float amount, PG_V3 at)
{
    if (wall_hp <= 0) return;
#ifdef CW_GODMODE
    amount = 0;                /* dev builds only: lets a huge pile gather for performance tests */
#endif
    amount *= wall_dmg_mul();
    wall_hp -= amount;
    shake = fminf(shake + 2.2f + amount * 0.6f, 14.0f);
    snd_wall();
    fx_dust(at, 3, 70, 90);
    if (cd_chip <= 0) { cd_chip = 0.12f; fx_chips(at, 3, 160); }
    if (wall_hp < 0) wall_hp = 0;
}

static void kill_enemy(Enemy *e, float ix, float iz, float knock, int *impact_kills)
{
    const EnemyDef *d = &ED[e->type];
    int pts = e->boss ? BOSS_SCORE + 100 * wave : d->score;
    score += pts;
    if (impact_kills) (*impact_kills)++;
    combo_n++;
    combo_t = COMBO_WINDOW;
    if (combo_n % COMBO_PER_BOMB == 0 && bombs < BOMBS_MAX) {
        bombs++; bomb_flash = 1.0f;
        pg_sfx_sparkle(0.35f);
        pop_add(pg_v3(e->x, e->y + 60, e->z), 0, 1);
    }
    float h = d->height * e->bscale;
    pop_add(pg_v3(e->x, e->y + h + 20, e->z), pts, 0);
    e->dying = true; e->dt_ = 0;
    float dx = e->x - ix, dz = e->z - iz, l = sqrtf(dx * dx + dz * dz);
    if (l < 1) { dx = pg_rand_range(-1, 1); dz = -1; l = 1.4f; }
    float sp = 120 + knock;
    e->dvx = dx / l * sp; e->dvz = dz / l * sp * 0.8f - 100.0f;
    e->vy = 330 + knock * 0.5f + pg_randf() * 100;
    e->spinx = pg_rand_range(-7, 7); e->spinz = pg_rand_range(-7, 7);
    if (e->boss) { shake += 8; bomb_flash = fmaxf(bomb_flash, 0.5f); }
}

static void hurt_enemy(Enemy *e, float dmg, float ix, float iz, float knock, int *impact_kills)
{
    if (e->dying || dmg <= 0) return;
    e->hp -= dmg;
    e->hurt = 0.2f;
    if (e->hp <= 0) kill_enemy(e, ix, iz, knock, impact_kills);
    else {
        const EnemyDef *d = &ED[e->type];
        PG_V3 c = pg_v3(e->x, e->y + d->height * e->bscale * 0.55f, e->z + d->radius * 0.5f);
        fx_stars(c, 3, 180, 18);
        snd_thud(0.3f);
    }
}

static void spawn_enemy(int type, bool boss)
{
    for (int i = 0; i < MAXE; i++) {
        if (E[i].alive) continue;
        Enemy *e = &E[i];
        const EnemyDef *d = &ED[type];
        memset(e, 0, sizeof *e);
        e->alive = true; e->type = (uint8_t)type; e->boss = boss;
        e->bscale = 1.0f;
        float hpmul = 1.0f + WAVE_HP_GROWTH * (float)(wave - 1);
        if (boss) {
            const BossDef *b = &BOSS[(wave / BOSS_EVERY - 1) % 3];
            int cyc = (wave / BOSS_EVERY - 1) / 3;
            hpmul = b->hp_mul * (1.0f + 0.5f * (float)cyc) * (1.0f + 0.02f * (float)wave);
            e->bscale = b->scale_mul;
        }
        e->hp = e->maxhp = d->hp * hpmul;
        e->spdmul = fminf(1.0f + WAVE_SPEED_GROWTH * (float)(wave - 1), 1.45f) * pg_rand_range(0.92f, 1.08f);
        float lane = d->radius * e->bscale;
        e->x = pg_rand_range(-1100, 1100);
        e->z = SPAWN_Z - pg_rand_range(0, 150);
        e->tx = pg_rand_range(-420 + lane * 0.6f, 420 - lane * 0.6f);
        e->tz = GLACIS_Z1 - lane * 0.55f;
        if (boss) e->tx *= 0.4f;
        e->phase = pg_randf() * 6;
        return;
    }
}

static int alive_count(void)
{
    int n = 0;
    for (int i = 0; i < MAXE; i++) if (E[i].alive && !E[i].dying) n++;
    return n;
}

static void build_wave(int w)
{
    float budget = WAVE_BUDGET_A + WAVE_BUDGET_B * (float)w + WAVE_BUDGET_C * (float)w * (float)w;
    float span = fminf(WAVE_SPAWN_SECS_A + WAVE_SPAWN_SECS_B * (float)w, 45.0f);
    nq = 0; qi = 0;
    bool boss = (w % BOSS_EVERY) == 0;
    if (boss) {
        const BossDef *b = &BOSS[(w / BOSS_EVERY - 1) % 3];
        Q[nq].t = 2.5f; Q[nq].type = (uint8_t)b->type; Q[nq].boss = 1; nq++;
        budget *= 0.55f;
    }
    int guard = 0;
    while (budget >= 1.0f && nq < MAXQ && guard++ < 500) {
        float tot = 0, wt[E_COUNT];
        for (int t = 0; t < E_COUNT; t++) {
            wt[t] = 0;
            if (w < ED[t].intro || ED[t].cost > budget) continue;
            wt[t] = ED[t].weight * (t == E_GOBLIN ? 1.0f : 1.0f + 0.1f * (float)(w - ED[t].intro));
            tot += wt[t];
        }
        if (tot <= 0) break;
        float r = pg_randf() * tot;
        int pick = E_GOBLIN;
        for (int t = 0; t < E_COUNT; t++) { if (wt[t] <= 0) continue; if (r < wt[t]) { pick = t; break; } r -= wt[t]; }
        budget -= ED[pick].cost;
        Q[nq].t = pg_rand_range(0.4f, span); Q[nq].type = (uint8_t)pick; Q[nq].boss = 0; nq++;
    }
    for (int i = 1; i < nq; i++) {      /* insertion sort by time */
        Spawn s = Q[i]; int j = i - 1;
        while (j >= 0 && Q[j].t > s.t) { Q[j + 1] = Q[j]; j--; }
        Q[j + 1] = s;
    }
}

static void merlons_reset(void)
{
    for (int i = 0; i < NMERL; i++) {
        memset(&MER[i], 0, sizeof MER[i]);
        MER[i].x = (float)(i - NMERL / 2) * 96.0f;
    }
    /* the order in which merlons crumble as the wall weakens */
    static const float thr[NMERL] = { 0.62f, 0.34f, 0.80f, 0.48f, 0.12f, 0.70f, 0.26f };
    for (int i = 0; i < NMERL; i++) MER[i].thr = thr[i];
}

static void next_wave(void)
{
    wave++;
    wv_state = WV_BREATHE; wv_t = 0; wave_time = 0;
    build_wave(wave);
    if (wave > 1) {
        wall_hp = fminf(WALL_MAX_HP, wall_hp + WALL_REPAIR);
        repair_glow = 1.0f;
        if (bombs < BOMBS_MAX) bombs++;
        pg_sfx_sparkle(0.4f);
    }
    chime_queue(0.0f, 0); chime_queue(0.16f, 2); chime_queue(0.32f, wave % BOSS_EVERY == 0 ? 1 : 4);
    pg_log("wave %d start: %d enemies%s score=%d wall=%.0f", wave, nq, (wave % BOSS_EVERY) == 0 ? " (boss wave)" : "", score, wall_hp);
}

static void game_reset(void)
{
    memset(E, 0, sizeof E); memset(PR, 0, sizeof PR); memset(FX, 0, sizeof FX); memset(POP, 0, sizeof POP);
    memset(fin, 0, sizeof fin); memset(prev, 0, sizeof prev); memset(chimes, 0, sizeof chimes);
    gs = GS_PLAY; wave = CW_START_WAVE - 1; score = 0; wall_hp = WALL_MAX_HP; bombs = BOMBS_START; ammo = AMMO_ROCK;
    bomb_t = BOMB_REFILL_SECS; combo_n = 0; combo_t = 0; shake = 0; crumble_t = 0; results_t = 0; idle_t = 0; hand_t = 0;
    new_best = 0;
    merlons_reset();
    next_wave();
}

/* ------------------------------------------------------------------ impacts */
static void impact_rock(PG_V3 p, float radius, float dmg, bool direct_first, Enemy *direct)
{
    int kills = 0;
    for (int i = 0; i < MAXE; i++) {
        Enemy *e = &E[i];
        if (!e->alive || e->dying) continue;
        const EnemyDef *d = &ED[e->type];
        float r = d->radius * e->bscale * 0.8f + radius;
        if (sqf(e->x - p.x) + sqf(e->z - p.z) > r * r) continue;
        float m = d->rockmul * dmg;
        if (direct_first && e == direct) m *= 1.5f;
        hurt_enemy(e, m, p.x, p.z, 40, &kills);
    }
    if (kills >= 2) {
        int b = (kills - 1) * kills * 10;
        score += b;
        pop_add(pg_v3(p.x, p.y + 90, p.z), kills, 1);
    }
}

static void impact_bomb(PG_V3 p)
{
    int kills = 0;
    for (int i = 0; i < MAXE; i++) {
        Enemy *e = &E[i];
        if (!e->alive || e->dying) continue;
        const EnemyDef *d = &ED[e->type];
        float er = d->radius * e->bscale * 0.7f;
        float dist = sqrtf(sqf(e->x - p.x) + sqf(e->z - p.z));
        if (dist - er > BOMB_RADIUS) continue;
        float k = clampf((dist - er) / BOMB_RADIUS, 0, 1);
        float dmg = BOMB_DMG * (1.0f - 0.55f * k);
        float push = 380.0f * (1.0f - k) + 60.0f;
        hurt_enemy(e, dmg, p.x, p.z, push, &kills);
        if (!e->dying && d->radius < 60.0f) {
            float dx = e->x - p.x, dz = e->z - p.z, l = sqrtf(dx * dx + dz * dz);
            if (l < 1) { dx = 0; dz = -1; l = 1; }
            e->kx += dx / l * push; e->kz += dz / l * push * 0.8f;
            e->vy = 240.0f * (1.0f - k) + 60.0f; e->stun = 0.9f;
        }
    }
    if (kills >= 2) {
        score += (kills - 1) * kills * 10;
        pop_add(pg_v3(p.x, p.y + 140, p.z), kills, 1);
    }
    /* the blast */
    PG_V3 c = pg_v3(p.x, p.y + 40, p.z);
    fx_add(FX_GLOW, c, pg_v3(0, 0, 0), 0.55f, 120, BOMB_RADIUS * 2.0f, pg_rgba(255, 170, 70, 170), 0, 0, 0, 0);
    fx_add(FX_GLOW, c, pg_v3(0, 0, 0), 0.30f, 60, BOMB_RADIUS * 1.0f, pg_rgba(255, 245, 200, 200), 0, 0, 0, 0);
    fx_ring(p, 30, BOMB_RADIUS * 1.15f, 0.6f, pg_rgba(255, 190, 110, 230));
    fx_ring(p, 10, BOMB_RADIUS * 0.8f, 0.45f, pg_rgba(255, 255, 220, 200));
    for (int i = 0, k = fxn(26); i < k; i++) {
        float a = pg_randf() * PG_TAU, s = pg_rand_range(120, 520);
        fx_add(FX_GLOW, c, pg_v3(cosf(a) * s, pg_rand_range(60, 520), sinf(a) * s * 0.6f), pg_rand_range(0.4f, 0.9f), 38, 8, pg_rgba(255, (uint8_t)pg_rand_range(110, 210), 60, 230), 700, 0.6f, 0, 0);
    }
    for (int i = 0, k = fxn(12); i < k; i++) {
        float a = pg_randf() * PG_TAU, s = pg_rand_range(40, 220);
        fx_add(FX_SMOKE, c, pg_v3(cosf(a) * s, pg_rand_range(40, 260), sinf(a) * s * 0.6f), pg_rand_range(1.0f, 1.8f), 70, 230, pg_rgba(60, 50, 46, 170), -40, 1.6f, 0, 0);
    }
    fx_chips(c, 14, 420);
    shake = fminf(shake + 9.0f, 16.0f);
    snd_boom();
}

/* returns true when the projectile is used up */
static bool proj_step(Proj *p)
{
    float dt = PG_DT;
    p->v.y -= GRAV * dt;
    p->p = pg_v3_add(p->p, pg_v3_scale(p->v, dt));
    p->rot += p->spin * dt;
    bool bomb = p->kind == AMMO_BOMB;
    float pr = bomb ? 22.0f : 16.0f;
    if ((((int)pg_ticks()) & 1) == 0) {
        if (bomb) fx_add(FX_GLOW, pg_v3_add(p->p, pg_v3(0, pr + 4, 0)), pg_v3(pg_rand_range(-20, 20), 30, 0), 0.28f, 22, 6, pg_rgba(255, 190, 70, 230), 0, 0, 0, 0);
        else fx_add(FX_GLOW, p->p, pg_v3(0, 0, 0), 0.22f, 15, 4, pg_rgba(255, 230, 190, 120), 0, 0, 0, 0);
    }
    /* direct hit on an enemy body */
    if (p->p.z < GLACIS_Z0 - 60.0f) {
        for (int i = 0; i < MAXE; i++) {
            Enemy *e = &E[i];
            if (!e->alive || e->dying) continue;
            const EnemyDef *d = &ED[e->type];
            float er = d->radius * e->bscale * 0.8f + pr;
            float h = d->height * e->bscale;
            if (p->p.y > e->y + h + pr || p->p.y < e->y - pr) continue;
            if (sqf(e->x - p->p.x) + sqf(e->z - p->p.z) > er * er) continue;
            if (bomb) { impact_bomb(p->p); return true; }
            snd_thud(0.4f);
            fx_stars(p->p, 6, 260, 22);
            fx_dust(p->p, 3, 60, 80);
            impact_rock(p->p, ROCK_SPLASH * 0.7f, ROCK_DMG, true, e);
            return true;
        }
    }
    float gy = ground_h(p->p.z);
    if (p->p.y - pr <= gy && p->v.y < 0) {
        PG_V3 at = pg_v3(p->p.x, gy, p->p.z);
        if (bomb) { impact_bomb(at); return true; }
        if (p->bounces == 0) {
            snd_thud(0.55f);
            fx_dust(at, 6, 80, 120);
            fx_chips(at, 4, 200);
            fx_ring(at, 10, ROCK_SPLASH, 0.35f, pg_rgba(255, 240, 210, 140));
            impact_rock(at, ROCK_SPLASH, ROCK_DMG, false, NULL);
        } else {
            snd_thud(0.25f);
            fx_dust(at, 2, 50, 60);
            impact_rock(at, ROCK_SPLASH * 0.5f, ROCK_DMG * 0.5f, false, NULL);
        }
        p->bounces++;
        p->p.y = gy + pr;
        p->v.y = -p->v.y * 0.38f; p->v.x *= 0.65f; p->v.z *= 0.65f;
        if (p->bounces >= 2 || p->v.y < 70.0f) { fx_dust(at, 2, 40, 50); return true; }
    }
    if (p->p.y < -400 || p->p.z < -4000 || fabsf(p->p.x) > 6000) return true;
    return false;
}

/* ------------------------------------------------------------------ update */
static void enemy_step(Enemy *e)
{
    const EnemyDef *d = &ED[e->type];
    float dt = PG_DT;
    if (e->dying) {
        e->dt_ += dt;
        e->vy -= 1300 * dt; e->y += e->vy * dt;
        e->x += e->dvx * dt; e->z += e->dvz * dt;
        e->rotx += e->spinx * dt; e->rotz += e->spinz * dt;
        bool landed = e->y <= 0;
        if (landed) { e->y = 0; e->vy = fabsf(e->vy) * 0.3f; e->dvx *= 0.6f; e->dvz *= 0.6f; }
        if (e->dt_ > 0.85f || (landed && e->dt_ > 0.35f)) {
            fx_pop_enemy(e, e->boss || d->scale > 1.2f || e->type == E_TOWER || e->type == E_RAM);
            snd_pop();
            e->alive = false;
        }
        return;
    }
    e->stun -= dt; e->hurt -= dt;
    e->vy -= 1200 * dt; e->y += e->vy * dt;
    if (e->y <= 0) { e->y = 0; if (e->vy < 0) e->vy = 0; }
    e->x += e->kx * dt; e->z += e->kz * dt;
    float dec = fmaxf(0, 1.0f - 3.0f * dt);
    e->kx *= dec; e->kz *= dec;
    bool atk = e->z >= e->tz - 130.0f;
    if (e->stun > 0) return;
    if (!atk) {
        float dx = e->tx - e->x, dz = e->tz - e->z, l = sqrtf(dx * dx + dz * dz);
        if (l > 1) {
            float sp = d->speed * e->spdmul * (e->boss ? 0.85f : 1.0f) * dt;
            e->x += dx / l * sp; e->z += dz / l * sp;
            e->phase += d->speed * e->spdmul * dt * 0.05f * (e->type == E_GIANT || e->type == E_TOWER ? 0.7f : 1.0f);
        }
        e->strike = 0;
    } else if (wall_hp > 0) {
        e->strike += dt;
        e->phase += dt * 1.5f;
        if (e->strike >= d->period) {
            e->strike -= d->period;
            wall_hit(d->wall_dps * d->period * (e->boss ? 1.3f : 1.0f), pg_v3(e->x, 20, GLACIS_Z1 + 10));
        }
    }
}

static void separate(void)
{
    for (int i = 0; i < MAXE; i++) {
        Enemy *a = &E[i];
        if (!a->alive || a->dying) continue;
        const EnemyDef *da = &ED[a->type];
        float ra = da->radius * a->bscale * 0.75f;
        for (int j = i + 1; j < MAXE; j++) {
            Enemy *b = &E[j];
            if (!b->alive || b->dying) continue;
            const EnemyDef *db = &ED[b->type];
            float rb = db->radius * b->bscale * 0.75f;
            float dx = b->x - a->x, dz = b->z - a->z, min = ra + rb, d2 = dx * dx + dz * dz;
            if (d2 >= min * min) continue;
            float d = sqrtf(d2);
            if (d < 0.01f) { dx = 1; dz = 0; d = 1; }
            float over = (min - d) * 0.5f, ma = ra * ra, mb = rb * rb, sa = mb / (ma + mb), sb = ma / (ma + mb);
            a->x -= dx / d * over * 2 * sa; a->z -= dz / d * over * 2 * sa;
            b->x += dx / d * over * 2 * sb; b->z += dz / d * over * 2 * sb;
        }
        a->x = clampf(a->x, -1250, 1250);
    }
}

static void do_wave_logic(void)
{
    float dt = PG_DT;
    wv_t += dt;
    if (wv_state == WV_BREATHE) {
        if (wv_t >= BREATHER_SECS) { wv_state = WV_ACTIVE; wave_time = 0; }
        return;
    }
    wave_time += dt;
    while (qi < nq && Q[qi].t <= wave_time) {
        if (alive_count() >= MAXE - 6 && !Q[qi].boss) break;
        spawn_enemy(Q[qi].type, Q[qi].boss != 0);
        qi++;
    }
    if (qi >= nq) {
        bool any = false;
        for (int i = 0; i < MAXE; i++) if (E[i].alive) { any = true; break; }
        if (!any) next_wave();
    }
}

static void crumble_start(void)
{
    gs = GS_CRUMBLE; crumble_t = 0;
    pg_log("game over: score=%d wave=%d (tick %llu)", score, wave, (unsigned long long)pg_ticks());
    new_best = score > (int)best.score;
    bool changed = new_best || (uint32_t)wave > best.wave;
    if (new_best) best.score = (uint32_t)score;
    if ((uint32_t)wave > best.wave) best.wave = (uint32_t)wave;
    best.magic = 0xC45713A1u;
    if (changed) pg_save("best", &best, sizeof best);
    if (new_best) pg_log("new best: %u", best.score);
    pg_tone(PG_WAVE_SINE, 330, 90, 1300, 0.45f);
    pg_tone(PG_WAVE_NOISE, 900, 80, 1200, 0.45f);
    shake = 16;
    for (int i = 0; i < NMERL; i++) if (MER[i].state == 0 || MER[i].state == 3) {
        MER[i].state = 1; MER[i].t = 0;
        MER[i].vx = pg_rand_range(-120, 120); MER[i].vy = pg_rand_range(60, 220); MER[i].vz = pg_rand_range(-260, -80);
        MER[i].vrx = pg_rand_range(-3, 3); MER[i].vrz = pg_rand_range(-3, 3);
        MER[i].y = WALK_Y + 20; MER[i].z = MERL_Z;
    }
}

static void merlons_update(void)
{
    float dt = PG_DT, frac = wall_hp / WALL_MAX_HP;
    for (int i = 0; i < NMERL; i++) {
        Merlon *m = &MER[i];
        if (m->state == 0 && frac < m->thr && gs == GS_PLAY) {
            m->state = 1; m->t = 0; m->y = WALK_Y + 20; m->z = MERL_Z; m->rx = m->rz = 0;
            m->vx = pg_rand_range(-80, 80); m->vy = pg_rand_range(80, 180); m->vz = pg_rand_range(-200, -90);
            m->vrx = pg_rand_range(-3, 3); m->vrz = pg_rand_range(-3, 3);
            fx_dust(pg_v3(m->x, WALK_Y + 20, MERL_Z - 10), 8, 90, 120);
            fx_chips(pg_v3(m->x, WALK_Y + 20, MERL_Z - 10), 8, 260);
            snd_thud(0.5f);
        } else if (m->state == 1) {
            m->t += dt;
            m->vy -= GRAV * dt;
            m->x += m->vx * dt; m->y += m->vy * dt; m->z += m->vz * dt; m->rx += m->vrx * dt; m->rz += m->vrz * dt;
            if (m->y < -60 || m->t > 3.0f) m->state = 2;
        } else if (m->state == 2 && gs == GS_PLAY && frac > m->thr + 0.08f) {
            m->state = 3; m->t = 0;
            fx_stars(pg_v3(m->x, WALK_Y + 40, MERL_Z), 5, 150, 20);
        } else if (m->state == 3) {
            m->t += dt;
            if (m->t >= 0.5f) m->state = 0;
        }
    }
}

static void update_buttons_and_touch(void)
{
    const PG_Touch *T_ = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *t = &T_[i];
        Fin *f = &fin[i];
        if (t->state == PG_TOUCH_NONE) { f->on = false; f->btn = false; continue; }
        if (t->state == PG_TOUCH_DOWN) {
            memset(f, 0, sizeof *f);
            bool corner = t->y < 96 && (t->x < 96 || t->x >= PG_W - 96);
            if (gs == GS_RESULTS) {
                if (results_t > 1.0f && fabsf(t->x - 480) < 130 && fabsf(t->y - 452) < 90) game_reset();
                f->btn = true;
                continue;
            }
            if (gs != GS_PLAY || corner) { f->btn = true; continue; }
            float dr = sqrtf(sqf(t->x - 88) + sqf(t->y - 452)), db = sqrtf(sqf(t->x - 872) + sqf(t->y - 452));
            if (dr < 74) { ammo = AMMO_ROCK; f->btn = true; continue; }
            if (db < 74) {
                if (bombs > 0) ammo = AMMO_BOMB; else bomb_flash = 0.4f;
                f->btn = true; continue;
            }
            f->on = true; f->sx = t->x; f->sy = t->y;
        }
        if (!f->on || f->btn) continue;
        for (int k = 7; k > 0; k--) { f->hx[k] = f->hx[k - 1]; f->hy[k] = f->hy[k - 1]; }
        f->hx[0] = t->x; f->hy[0] = t->y; f->x = t->x; f->y = t->y;
        if (f->n < 8) f->n++;
        int j = f->n - 1 < 6 ? f->n - 1 : 6;
        float spd = j > 0 ? sqrtf(sqf(f->hx[0] - f->hx[j]) + sqf(f->hy[0] - f->hy[j])) / ((float)j * PG_DT) : 0;
        f->sp[f->tick % 10] = spd; f->tick++;
        float peak = 0;
        for (int k = 0; k < 10; k++) peak = fmaxf(peak, f->sp[k]);
        Aim a = { 0 };
        bool ok = swipe_aim(f->sx, f->sy, t->x, t->y, peak, &a);
        prev[i].on = ok && t->state != PG_TOUCH_UP; prev[i].a = a; prev[i].kind = ammo;
        if (t->state == PG_TOUCH_UP) {
            if (ok && gs == GS_PLAY) do_throw(&a, ammo);
            f->on = false; prev[i].on = false;
        }
    }
    for (int i = 0; i < PG_MAX_TOUCH; i++) if (!fin[i].on) prev[i].on = false;
}

static void update_pad(void)
{
    const PG_Pad *pd = pg_pad(0);
    pg_pad_pointer(!pd->connected);
    if (!pd->connected) { prev[PG_MAX_TOUCH].on = false; pad_hold = false; pad_charge = 0; return; }
    if (pd->pressed || fabsf(pd->lx) > 0.3f || pd->rt > 0.2f) pad_seen = true;
    if (gs == GS_RESULTS) { if ((pd->pressed & PG_PAD_A) && results_t > 1.0f) game_reset(); return; }
    if (gs != GS_PLAY) return;
    pad_ax = clampf(pad_ax + pd->lx * 520.0f * PG_DT, 60, 900);
    if (pd->pressed & (PG_PAD_X | PG_PAD_LB)) ammo = AMMO_ROCK;
    if ((pd->pressed & (PG_PAD_B | PG_PAD_RB)) && bombs > 0) ammo = AMMO_BOMB;
    bool fire = (pd->held & PG_PAD_A) || pd->rt > 0.25f;
    if (fire) {
        pad_hold = true; pad_charge += PG_DT;
        prev[PG_MAX_TOUCH].on = true; prev[PG_MAX_TOUCH].kind = ammo;
        prev[PG_MAX_TOUCH].a = aim_make(pad_ax, 0.08f + 0.92f * clampf(pad_charge / 1.1f, 0, 1));
    } else if (pad_hold) {
        Aim a = aim_make(pad_ax, 0.08f + 0.92f * clampf(pad_charge / 1.1f, 0, 1));
        do_throw(&a, ammo);
        pad_hold = false; pad_charge = 0; prev[PG_MAX_TOUCH].on = false;
    }
}

static void update(void)
{
    float dt = PG_DT;
    fx_scale = pg_frame_ms() > 11.0f ? 0.5f : 1.0f;
    cd_whoosh -= dt; cd_thud -= dt; cd_pop -= dt; cd_wall -= dt; cd_boom -= dt; cd_chip -= dt;
    shake = fmaxf(0, shake - 7.0f * dt);
    bomb_flash = fmaxf(0, bomb_flash - dt * 2); repair_glow = fmaxf(0, repair_glow - dt * 0.8f);
    idle_t += dt;
    if (hand_t > 0) { hand_t += dt / 0.55f; if (hand_t >= 1) hand_t = 0; }
    for (int i = 0; i < 8; i++) {
        if (!chimes[i].on) continue;
        chimes[i].t -= dt;
        if (chimes[i].t <= 0) { pg_sfx_chime(chimes[i].step, 0.55f); chimes[i].on = false; }
    }

    if (gs == GS_PLAY) {
        update_buttons_and_touch();
        update_pad();
        do_wave_logic();
        if (bombs < BOMBS_MAX) { bomb_t -= dt; if (bomb_t <= 0) { bomb_t = BOMB_REFILL_SECS; bombs++; bomb_flash = 1; pg_sfx_sparkle(0.3f); } }
        else bomb_t = BOMB_REFILL_SECS;
        if (combo_t > 0) { combo_t -= dt; if (combo_t <= 0) combo_n = 0; }
    } else {
        update_buttons_and_touch();
        update_pad();
        for (int i = 0; i < MAXPREV; i++) prev[i].on = false;
    }
    for (int i = 0; i < MAXP; i++) if (PR[i].on && proj_step(&PR[i])) PR[i].on = false;
    for (int i = 0; i < MAXE; i++) if (E[i].alive) enemy_step(&E[i]);
    separate();
    merlons_update();
    for (int i = 0; i < MAXFX; i++) {
        Fx *f = &FX[i];
        if (!f->on) continue;
        f->life -= dt;
        if (f->life <= 0) { f->on = false; continue; }
        f->v.y -= f->grav * dt;
        float k = fmaxf(0, 1.0f - f->drag * dt);
        f->v.x *= k; f->v.z *= k; if (f->kind != FX_CHIP) f->v.y *= k;
        f->p = pg_v3_add(f->p, pg_v3_scale(f->v, dt));
        if (f->kind == FX_CHIP && f->p.y < ground_h(f->p.z) + 2 && f->v.y < 0) { f->p.y = ground_h(f->p.z) + 2; f->v.y *= -0.35f; f->v.x *= 0.6f; f->v.z *= 0.6f; }
        f->rot += f->vrot * dt;
    }
    for (int i = 0; i < MAXPOP; i++) if (POP[i].on) { POP[i].life -= dt; POP[i].p.y += 38 * dt; if (POP[i].life <= 0) POP[i].on = false; }

    if (gs == GS_PLAY) {
        if (wall_hp <= 0) crumble_start();
    } else if (gs == GS_CRUMBLE) {
        crumble_t += dt;
        shake = fmaxf(shake, 8.0f * (1.0f - crumble_t / 3.2f));
        if ((((int)pg_ticks()) % 6) == 0 && crumble_t < 2.6f)
            fx_dust(pg_v3(pg_rand_range(-300, 300), WALK_Y, pg_rand_range(-400, -170)), 3, 130, 120);
        if (crumble_t > 3.4f) {
            gs = GS_RESULTS; results_t = 0;
            if (new_best) { chime_queue(0.1f, 0); chime_queue(0.3f, 2); chime_queue(0.5f, 4); chime_queue(0.7f, 5); chime_queue(0.95f, 7); }
        }
    } else {
        results_t += dt;
    }
}

/* ------------------------------------------------------------------ scene meshes (built once) */
typedef struct { PG_Vertex *v; uint16_t *idx; int nv, ni; } MB;
static void mb_init(MB *b, int quads)
{
    b->v = malloc((size_t)quads * 4 * sizeof *b->v);
    b->idx = malloc((size_t)quads * 6 * sizeof *b->idx);
    if (!b->v || !b->idx) pg_fatal("out of memory (scene)");
    b->nv = b->ni = 0;
}
static void mb_quad(MB *b, PG_V3 a, PG_V3 bb, PG_V3 c, PG_V3 d, PG_V3 n, PG_Color col)
{
    static const float u[4] = { 0, 1, 1, 0 }, v[4] = { 1, 1, 0, 0 };
    PG_V3 p[4] = { a, bb, c, d };
    uint16_t base = (uint16_t)b->nv;
    for (int k = 0; k < 4; k++) b->v[b->nv++] = (PG_Vertex){ p[k].x, p[k].y, p[k].z, n.x, n.y, n.z, u[k], v[k], col };
    static const int ix[6] = { 0, 1, 2, 0, 2, 3 };
    for (int k = 0; k < 6; k++) b->idx[b->ni++] = (uint16_t)(base + ix[k]);
}
static PG_Mesh *mb_done(MB *b)
{
    PG_Mesh *m = pg_mesh_build(b->v, b->nv, b->idx, b->ni);
    free(b->v); free(b->idx);
    return m;
}

static void build_scene(void)
{
    static const float zr[10] = { -480, -640, -840, -1100, -1450, -1900, -2500, -3400, -4800, -7000 };
    MB fb[3], farb;
    for (int v = 0; v < 3; v++) mb_init(&fb[v], 110);
    mb_init(&farb, 60);
    for (int r = 0; r < 9; r++) {
        float z0 = zr[r], z1 = zr[r + 1], dz = z0 - z1, w = dz * 1.3f, X = -z1 * 1.25f + 400.0f;
        int n = (int)ceilf(2 * X / w);
        float tw = 2 * X / (float)n;
        for (int c = 0; c < n; c++) {
            float x0 = -X + (float)c * tw, x1 = x0 + tw;
            int var = pg_rand_int(0, 2);
            uint8_t g = (uint8_t)pg_rand_int(196, 232);
            if (r < 6) mb_quad(&fb[var], pg_v3(x0, 0, z0), pg_v3(x1, 0, z0), pg_v3(x1, 0, z1), pg_v3(x0, 0, z1), pg_v3(0, 1, 0), pg_rgb(g, g, g));
            else mb_quad(&farb, pg_v3(x0, 0, z0), pg_v3(x1, 0, z0), pg_v3(x1, 0, z1), pg_v3(x0, 0, z1), pg_v3(0, 1, 0), pg_rgb((uint8_t)(g * 0.27f), (uint8_t)(g * 0.45f), (uint8_t)(g * 0.18f)));
        }
    }
    for (int v = 0; v < 3; v++) m_floor[v] = mb_done(&fb[v]);
    m_far = mb_done(&farb);

    MB gb; mb_init(&gb, 60);
    PG_V3 gn = pg_v3_norm(pg_v3(0, 310, -110));
    for (int i = 0; i < 5; i++) {
        float za = lerpf(GLACIS_Z0, GLACIS_Z1, (float)i / 5.0f), zb = lerpf(GLACIS_Z0, GLACIS_Z1, (float)(i + 1) / 5.0f);
        float ya = ground_h(za), yb = ground_h(zb);
        for (int c = 0; c < 11; c++) {
            float x0 = -660.0f + 120.0f * (float)c, x1 = x0 + 120;
            uint8_t g = (uint8_t)pg_rand_int(236, 255);
            mb_quad(&gb, pg_v3(x0, ya, za), pg_v3(x1, ya, za), pg_v3(x1, yb, zb), pg_v3(x0, yb, zb), gn, pg_rgb(g, g, g));
        }
    }
    m_glacis = mb_done(&gb);

    MB wb; mb_init(&wb, 12);
    for (int c = 0; c < 10; c++) {
        float x0 = -700.0f + 140.0f * (float)c;
        mb_quad(&wb, pg_v3(x0, WALK_Y, -40), pg_v3(x0 + 140, WALK_Y, -40), pg_v3(x0 + 140, WALK_Y, -172), pg_v3(x0, WALK_Y, -172), pg_v3(0, 1, 0), WHITE);
    }
    m_walk = mb_done(&wb);
}

/* ------------------------------------------------------------------ render */
static inline PG_M4 mm(PG_M4 a, PG_M4 b) { return pg_m4_mul(a, b); }
static inline PG_M4 tr(float x, float y, float z) { return pg_m4_translate(x, y, z); }
#define ADD_FL (PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG)

static PG_Tex slot_tex(int fam, int slot)
{
    switch (slot) {
    case SL_SKIN: return T.skin[fam];
    case SL_HEAD: return T.head[fam];
    case SL_CLOTH: return T.cloth[fam];
    case SL_METAL: return T.metal;
    case SL_PLANK: return T.plank;
    case SL_SHIELD: return T.shield;
    case SL_ROOF: return T.roof;
    case SL_LOG: return T.log;
    default: return T.banner;
    }
}

static void bg_quad(PG_Tex tex, float cx, float cy, float z, float w, float h, PG_Color tint, bool mirror)
{
    PG_M4 m = mm(tr(cx, cy, z), pg_m4_scale(mirror ? -w * 0.5f : w * 0.5f, h * 0.5f, 1));
    pg3d_mesh(m_quad, tex, &m, tint, PG3D_BG | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
}

static void ground_ring(PG_V3 c, float rad, PG_Color col)
{
    float x0 = c.x - rad, x1 = c.x + rad, z0 = c.z + rad, z1 = c.z - rad, y = c.y;
    PG_Vertex a = { x0, y, z0, 0, 1, 0, 0, 1, col }, b = { x1, y, z0, 0, 1, 0, 1, 1, col }, cc = { x1, y, z1, 0, 1, 0, 1, 0, col }, d = { x0, y, z1, 0, 1, 0, 0, 0, col };
    pg3d_tri(T.ring, &a, &b, &cc, ADD_FL | PG3D_TWOSIDED);
    pg3d_tri(T.ring, &a, &cc, &d, ADD_FL | PG3D_TWOSIDED);
}

static void draw_sky(float tm)
{
    PG_M4 m = mm(tr(0, 500, -7500), pg_m4_scale(16000, 800, 1));
    pg3d_mesh(m_glow1, pg3d_white(), &m, WHITE, PG3D_BG | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
    m = mm(tr(0, 3200, -7500), pg_m4_scale(16000, 1900, 1));
    pg3d_mesh(m_glow2, pg3d_white(), &m, WHITE, PG3D_BG | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
    /* the setting sun */
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(-1700, 1500, -7400), 3600, 2600, 0, pg_rgba(255, 190, 110, 255), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), pg_v3(-1700, 1500, -7380), 620, 620, 0, pg_rgba(255, 240, 190, 255), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
    float sw = sinf(tm * 0.05f) * 140.0f;
    for (int i = 0; i < 4; i++) {            /* storm clouds, two layers */
        float x = -5700.0f + 3800.0f * (float)i + sw;
        bg_quad(T.cloud[i & 1], x, 2100, -6200, 3800, 1425, pg_rgb(255, 255, 255), (i & 1) != 0);
        bg_quad(T.cloud[(i + 1) & 1], x * 0.85f - sw * 2.0f + 400.0f, 3300, -5400, 3200, 1200, pg_rgb(210, 190, 220), (i & 1) == 0);
    }
    for (int i = 0; i < 4; i++) bg_quad(T.mount, -5700.0f + 3800.0f * (float)i, 550, -6400, 3800, 1900, WHITE, (i & 1) != 0);
    for (int i = 0; i < 4; i++) bg_quad(T.hills, -4200.0f + 2800.0f * (float)i, 140, -4600, 2800, 875, WHITE, (i & 1) == 0);
    for (int i = 0; i < 4; i++) bg_quad(T.treeline, -3000.0f + 2000.0f * (float)i, 100, -3200, 2000, 500, pg_rgb(230, 200, 215), (i & 1) != 0);
}

static void draw_enemy(const Enemy *e, const Basis *cb, float tm, bool far)
{
    const EnemyDef *d = &ED[e->type];
    const Model *md = &MODELS[e->type];
    PG_V3 pos = pg_v3(e->x, e->y, e->z);
    (void)pos; (void)cb;
    float sc = d->scale * e->bscale;
    float hs = e->hurt > 0 ? clampf(e->hurt / 0.2f, 0, 1) : 0;
    float walk = sinf(e->phase * 6.0f), bob = fabsf(walk) * 3.0f * sc;
    bool atk = !e->dying && e->z >= e->tz - 130.0f && e->stun <= 0;
    float s = clampf(e->strike / d->period, 0, 1);
    float legang = atk ? 0.0f : walk * 0.75f;
    float armL = atk ? -0.9f * clampf(s / 0.7f, 0, 1) : -walk * 0.6f, armR;
    if (atk) armR = s < 0.7f ? -2.5f * (s / 0.7f) : -2.5f + 3.1f * ((s - 0.7f) / 0.3f);
    else armR = walk * 0.6f;
    float ramz = atk ? (s < 0.7f ? -50.0f * (s / 0.7f) : -50.0f + 130.0f * ((s - 0.7f) / 0.3f)) : sinf(e->phase * 3.0f) * 18.0f;
    PG_M4 base;
    float sxz = sc * (1.0f + 0.1f * hs), sy = sc * (1.0f - 0.14f * hs);
    if (e->dying) {
        float hc = d->height * e->bscale * 0.5f;
        base = mm(tr(e->x, e->y + hc, e->z), mm(pg_m4_rot_z(e->rotz), mm(pg_m4_rot_x(e->rotx), mm(tr(0, -hc, 0), pg_m4_scale(sc, sc, sc)))));
        legang = sinf(e->dt_ * 14) * 0.9f; armL = -1.2f; armR = 1.2f;
    } else {
        float roll = e->type == E_TOWER ? sinf(e->phase * 3.0f) * 0.02f : walk * 0.04f;
        base = mm(tr(e->x, e->y + (e->type == E_TOWER ? 0 : bob), e->z), mm(pg_m4_rot_z(roll), pg_m4_scale(sxz, sy, sxz)));
    }
    PG_Color tint = e->boss ? pg_rgb(255, 228, 160) : WHITE;
    if (hs > 0) tint = pg_rgb(255, (uint8_t)(255 - 120 * hs), (uint8_t)(255 - 140 * hs));
    for (int k = 0; k < md->n; k++) {
        const Part *pt = &md->p[k];
        if (far && !pt->lod) continue;
        PG_M4 pm = mm(base, tr(pt->p[0], pt->p[1], pt->p[2] + (pt->role == R_RAM ? ramz : 0.0f)));
        float a = 0;
        switch (pt->role) {
        case R_LEGL: a = legang; break;
        case R_LEGR: a = -legang; break;
        case R_ARML: a = armL; break;
        case R_ARMR: a = armR; break;
        default: break;
        }
        if (a != 0) pm = mm(pm, pg_m4_rot_x(a));
        pm = mm(pm, PLM[e->type][k]);
        int mesh = pt->mesh;
        if (far) mesh = mesh == MS_CYL8 ? MS_CYL6 : mesh == MS_SPH ? MS_SPHLO : mesh == MS_CONE8 ? MS_CONE5 : mesh;
        pg3d_mesh(M[mesh], slot_tex(md->family, pt->slot), &pm, tint, 0);
    }
    if (e->boss && !e->dying) {
        float h = d->height * e->bscale;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(e->x, e->y + h + 24, e->z + 10), 90 * e->bscale, 90 * e->bscale, 0, pg_rgba(255, 210, 90, (uint8_t)(150 + 60 * sinf(tm * 4))), ADD_FL);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), pg_v3(e->x, e->y + h + 24, e->z + 12), 50 * e->bscale, 50 * e->bscale, tm * 1.5f, pg_rgba(255, 236, 140, 255), PG3D_UNLIT | PG3D_NOFOG);
    }
}

static void draw_hand(const Basis *cb, float tm)
{
    float a = hand_t, sw = a > 0 ? sinf(a * PG_PI) : 0;
    hand_prev = lerpf(hand_prev, hand_aim, 0.1f);
    float hx = hand_prev * 38.0f, hy = -52.0f + 34.0f * sw, hz = -122.0f - 52.0f * sw;
    PG_M4 cm;
    memset(&cm, 0, sizeof cm);
    cm.m[0] = cb->right.x; cm.m[1] = cb->right.y; cm.m[2] = cb->right.z;
    cm.m[4] = cb->up.x; cm.m[5] = cb->up.y; cm.m[6] = cb->up.z;
    cm.m[8] = -cb->fwd.x; cm.m[9] = -cb->fwd.y; cm.m[10] = -cb->fwd.z;
    cm.m[12] = cb->eye.x; cm.m[13] = cb->eye.y; cm.m[14] = cb->eye.z; cm.m[15] = 1;
    float idle = sinf(tm * 1.6f) * 2.0f;
    PG_M4 hb = mm(cm, mm(tr(hx, hy + idle, hz), mm(pg_m4_rot_x(-0.45f * sw), pg_m4_rot_y(-hand_prev * 0.25f))));
    PG_M4 ab = mm(hb, pg_m4_rot_x(0.95f));
    PG_M4 m;
    m = mm(ab, mm(tr(0, 0, 46), mm(pg_m4_rot_x(1.5708f), pg_m4_scale(11, 34, 11))));
    pg3d_mesh(M[MS_CYL8], T.metal, &m, WHITE, 0);
    m = mm(ab, mm(tr(0, 0, 16), mm(pg_m4_rot_x(1.5708f), pg_m4_scale(13.5f, 8, 13.5f))));
    pg3d_mesh(M[MS_CYL8], T.cloth[0], &m, WHITE, 0);
    m = mm(hb, pg_m4_scale(11.5f, 7.5f, 12.5f));                      /* armoured glove: palm, finger plates, thumb */
    pg3d_mesh(M[MS_BOX], T.metal, &m, WHITE, 0);
    for (int k = 0; k < 4; k++) {
        m = mm(hb, mm(tr(-8.4f + 5.6f * (float)k, 1.5f, -17), pg_m4_scale(2.8f, 5.5f, 6.5f)));
        pg3d_mesh(M[MS_BOX], T.metal, &m, pg_rgb(235, 235, 245), 0);
    }
    m = mm(hb, mm(tr(-13, -1, -6), mm(pg_m4_rot_y(0.5f), pg_m4_scale(3.5f, 4.5f, 8))));
    pg3d_mesh(M[MS_BOX], T.metal, &m, WHITE, 0);
    /* the ammunition in the hand: comes back with a little pop after a throw */
    float pop = a > 0.55f ? (a - 0.55f) / 0.45f : (a > 0 ? 0.0f : 1.0f);
    if (pop > 0.01f) {
        float k = pop < 1 ? 0.6f + 0.4f * pop + 0.25f * sinf(pop * PG_PI) : 1.0f;
        PG_M4 am = mm(hb, tr(0, 18, -20));
        if (ammo == AMMO_BOMB) {
            m = mm(am, mm(pg_m4_rot_y(tm * 0.8f), pg_m4_scale(15 * k, 15 * k, 15 * k)));
            pg3d_mesh(m_bomb, T.bomb, &m, WHITE, 0);
            PG_V3 top = pg_m4_apply(&am, pg_v3(0, 19 * k, 0));
            float fl = 0.75f + 0.25f * sinf(tm * 31);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), top, 34 * fl, 34 * fl, 0, pg_rgba(255, 180, 60, 230), ADD_FL);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), top, 13, 13, 0, pg_rgba(255, 250, 210, 255), ADD_FL);
        } else {
            m = mm(am, mm(pg_m4_rot_y(tm * 0.8f), pg_m4_scale(16 * k, 13.5f * k, 15 * k)));
            pg3d_mesh(m_rock, T.rock, &m, WHITE, 0);
        }
    }
}

static void draw_towers(const Basis *cb, float tm)
{
    (void)cb;
    for (int s = -1; s <= 1; s += 2) {
        float x = (float)s * 320.0f;
        PG_M4 m = tr(x, 120, -300);
        pg3d_mesh(m_tower, T.stone, &m, WHITE, 0);
        m = mm(tr(x, 262, -300), mm(pg_m4_rot_y(0.785398f), pg_m4_scale(62, 30, 62)));
        pg3d_mesh(M[MS_CONE4], T.roof, &m, WHITE, 0);
        /* banner hanging on the tower front, gently waving (dynamic quads) */
        float bw = 26, y0 = 215, y1 = 85, z = -252.0f;
        for (int i = 0; i < 4; i++) {
            float ta = (float)i / 4.0f, tb = (float)(i + 1) / 4.0f;
            float ya = lerpf(y0, y1, ta), yb = lerpf(y0, y1, tb);
            float wa = sinf(tm * 2.1f + ta * 3.0f + (float)s) * 5.0f * ta, wb = sinf(tm * 2.1f + tb * 3.0f + (float)s) * 5.0f * tb;
            PG_Vertex a = { x - bw - (float)s * 24.0f, ya, z + wa, 0, 0, 1, 0, ta, WHITE }, b = { x + bw - (float)s * 24.0f, ya, z + wa, 0, 0, 1, 1, ta, WHITE };
            PG_Vertex c = { x + bw - (float)s * 24.0f, yb, z + wb, 0, 0, 1, 1, tb, WHITE }, d = { x - bw - (float)s * 24.0f, yb, z + wb, 0, 0, 1, 0, tb, WHITE };
            pg3d_tri(T.banner, &a, &d, &c, PG3D_TWOSIDED);
            pg3d_tri(T.banner, &a, &c, &b, PG3D_TWOSIDED);
        }
        /* torch on the inner face */
        PG_V3 tp = pg_v3((float)s * 264.0f, 160, -280);
        PG_M4 pm = mm(tr(tp.x, tp.y - 20, tp.z), pg_m4_scale(3.5f, 22, 3.5f));
        pg3d_mesh(M[MS_CYL6], T.torchpost, &pm, WHITE, 0);
        float fl = 0.8f + 0.2f * sinf(tm * 13.0f + (float)s * 2.0f) + 0.1f * sinf(tm * 29.0f);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tp.x, tp.y + 12, tp.z + 4), 120 * fl, 120 * fl, 0, pg_rgba(255, 140, 50, 150), ADD_FL);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tp.x, tp.y + 8, tp.z + 6), 30 * fl, 44 * fl, 0, pg_rgba(255, 190, 70, 255), ADD_FL);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tp.x, tp.y + 6, tp.z + 8), 13, 22 * fl, 0, pg_rgba(255, 250, 200, 255), ADD_FL);
    }
}

static void draw_merlons(void)
{
    for (int i = 0; i < NMERL; i++) {
        const Merlon *m = &MER[i];
        if (m->state == 2) continue;
        PG_M4 mt;
        if (m->state == 1) mt = mm(tr(m->x, m->y, m->z), mm(pg_m4_rot_z(m->rz), pg_m4_rot_x(m->rx)));
        else {
            float k = m->state == 3 ? clampf(m->t / 0.5f, 0, 1) : 1.0f;
            mt = mm(tr(m->x, WALK_Y, MERL_Z), mm(pg_m4_scale(1, k, 1), tr(0, 22, 0)));
        }
        pg3d_mesh(m_merl, T.stone, &mt, WHITE, 0);
        if (m->state != 1 && i + 1 < NMERL && MER[i + 1].state != 1) {   /* the low wall in the crenel between two merlons */
            PG_M4 sm = mm(tr(m->x + 48, WALK_Y + 9, MERL_Z), pg_m4_scale(31, 9, 13));
            pg3d_mesh(M[MS_BOX], T.stone, &sm, WHITE, 0);
        }
    }
}

static void render_world(SDL_Renderer *r, float tm)
{
    float sh = shake;
    float yaw = (sinf(tm * 53.0f) + sinf(tm * 37.0f + 1)) * 0.5f * sh * 0.0012f + sinf(tm * 0.31f) * 0.010f;
    float pitch = PITCH + (sinf(tm * 61.0f + 2) + sinf(tm * 43.0f)) * 0.5f * sh * 0.0012f + sinf(tm * 0.5f) * 0.006f;
    float drop = 0;
    if (gs != GS_PLAY && crumble_t > 0) { float k = clampf(crumble_t / 3.2f, 0, 1); drop = -k * k * 70.0f; pitch -= k * 0.10f; }
    if (gs == GS_RESULTS) { drop = -70; pitch -= 0.10f; }
    PG_V3 eye = pg_v3(sinf(tm * 0.37f) * 6.0f, EYE_Y + sinf(tm * 0.8f) * 2.5f + drop, 0);
    Basis cb = basis_make(eye, yaw, pitch);
    PG_Camera cam;
    cam.eye = eye; cam.target = pg_v3_add(eye, pg_v3_scale(cb.fwd, 1000)); cam.up = pg_v3(0, 1, 0);
    cam.fov_deg = FOV_DEG; cam.near = 25; cam.far = 9000;
    pg3d_begin(&cam);
    draw_sky(tm);
    PG_M4 id = pg_m4_identity();
    for (int v = 0; v < 3; v++) pg3d_mesh(m_floor[v], T.grass[v], &id, WHITE, PG3D_BG | PG3D_TWOSIDED);
    pg3d_mesh(m_far, T.farfield, &id, WHITE, PG3D_BG | PG3D_TWOSIDED);
    pg3d_mesh(m_glacis, T.glacis, &id, WHITE, PG3D_BG | PG3D_TWOSIDED);
    pg3d_mesh(m_walk, T.walk, &id, WHITE, PG3D_BG | PG3D_TWOSIDED);

    /* distant camp fires and the army's dust */
    for (int i = 0; i < 5; i++) {
        float fl = 0.7f + 0.3f * sinf(tm * 9.0f + (float)i * 2.3f);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(-2600.0f + 1300.0f * (float)i, 40, -3100.0f - 120.0f * (float)(i & 1)), 150 * fl, 150 * fl, 0, pg_rgba(255, 130, 50, 190), ADD_FL);
    }
    for (int i = 0; i < ntree; i++) {
        float h = tree_s[i];
        pg3d_sprite(T.tree, pg_v3(tree_x[i], h * 0.5f, tree_z[i]), h * 0.6f, h, 0, WHITE, 0);
    }
    /* shadows */
    for (int i = 0; i < MAXE; i++) {
        const Enemy *e = &E[i];
        if (!e->alive) continue;
        const EnemyDef *d = &ED[e->type];
        float air = e->y / 300.0f;
        pg3d_blob_shadow(e->x, ground_h(e->z) + 0.6f, e->z, d->radius * e->bscale * 1.45f * (1.0f - 0.3f * clampf(air, 0, 1)), 0.55f * (1.0f - 0.5f * clampf(air, 0, 1)));
    }
    for (int i = 0; i < MAXP; i++) {
        const Proj *p = &PR[i];
        if (p->on) pg3d_blob_shadow(p->p.x, ground_h(p->p.z) + 0.8f, p->p.z, 28 + 0.04f * p->p.y * 0, 0.5f);
    }
    draw_towers(&cb, tm);
    draw_merlons();
    {   /* nearest enemies get the detailed model until the triangle allowance for detail is used up */
        static const float cost[E_COUNT] = { 240, 290, 310, 340, 380, 170 };
        int idx[MAXE], n = 0;
        float dep[MAXE];
        for (int i = 0; i < MAXE; i++) {
            if (!E[i].alive) continue;
            float dz = pg_v3_dot(pg_v3_sub(pg_v3(E[i].x, E[i].y, E[i].z), cb.eye), cb.fwd);
            int j = n++;
            while (j > 0 && dep[idx[j - 1]] > dz) { idx[j] = idx[j - 1]; j--; }
            idx[j] = i; dep[i] = dz;
        }
        float allowance = 3600.0f;
        for (int k = 0; k < n; k++) {
            const Enemy *e = &E[idx[k]];
            bool far = dep[idx[k]] > ED[e->type].lod_dist || allowance < cost[e->type];
            if (!far) allowance -= cost[e->type];
            draw_enemy(e, &cb, tm, far);
        }
    }
    for (int i = 0; i < MAXP; i++) {
        const Proj *p = &PR[i];
        if (!p->on) continue;
        if (p->kind == AMMO_BOMB) {
            PG_M4 m = mm(tr(p->p.x, p->p.y, p->p.z), mm(pg_m4_rot_x(p->rot), mm(pg_m4_rot_z(p->rot * 0.7f), pg_m4_scale(22, 22, 22))));
            pg3d_mesh(m_bomb, T.bomb, &m, WHITE, 0);
            float fl = 0.7f + 0.3f * sinf(tm * 40 + (float)i);
            PG_V3 top = pg_v3(p->p.x, p->p.y + 28, p->p.z);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), top, 60 * fl, 60 * fl, 0, pg_rgba(255, 170, 60, 220), ADD_FL);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), top, 22, 22, 0, pg_rgba(255, 250, 210, 255), ADD_FL);
        } else {
            PG_M4 m = mm(tr(p->p.x, p->p.y, p->p.z), mm(pg_m4_rot_x(p->rot), mm(pg_m4_rot_z(p->rot * 0.6f), pg_m4_scale(17, 14, 15))));
            pg3d_mesh(m_rock, T.rock, &m, WHITE, 0);
        }
    }
    for (int i = 0; i < MAXFX; i++) {
        const Fx *f = &FX[i];
        if (!f->on) continue;
        float t = 1.0f - f->life / f->max, sz = lerpf(f->s0, f->s1, t), fade = f->life / f->max;
        PG_Color c = f->c;
        switch (f->kind) {
        case FX_GLOW:
            c.a = (uint8_t)(c.a * fade);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), f->p, sz, sz, 0, c, ADD_FL);
            break;
        case FX_STAR:
            c.a = (uint8_t)(255 * clampf(fade * 2.5f, 0, 1));
            pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), f->p, sz, sz, f->rot, c, PG3D_UNLIT | PG3D_NOFOG);
            c.a = (uint8_t)(110 * fade);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), f->p, sz * 2.2f, sz * 2.2f, 0, c, ADD_FL);
            break;
        case FX_SMOKE:
            c.a = (uint8_t)(c.a * fade);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), f->p, sz, sz, 0, c, PG3D_UNLIT | PG3D_NOFOG);
            break;
        case FX_RING:
            c.a = (uint8_t)(c.a * fade);
            ground_ring(f->p, sz, c);
            break;
        default:
            pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), f->p, sz, sz, 0, c, PG3D_NOFOG);
            break;
        }
    }
    /* throw preview: dotted arc and the landing marker */
    for (int i = 0; i < MAXPREV; i++) {
        if (!prev[i].on) continue;
        const Aim *a = &prev[i].a;
        bool bomb = prev[i].kind == AMMO_BOMB && bombs > 0;
        PG_Color col = bomb ? pg_rgba(255, 150, 60, 255) : pg_rgba(255, 244, 200, 255);
        for (int k = 0; k < 14; k++) {
            float t = a->tof * ((float)(k + 1) / 15.0f);
            PG_V3 q = pg_v3(a->start.x + a->vel.x * t, a->start.y + a->vel.y * t - 0.5f * GRAV * t * t, a->start.z + a->vel.z * t);
            float pulse = 0.65f + 0.35f * sinf(tm * 8.0f - (float)k * 0.6f);
            float sz = 14.0f + 0.012f * -q.z;
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), q, sz * 2.0f, sz * 2.0f, 0, pg_alpha(col, 0.55f * pulse), ADD_FL);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), q, sz * 0.8f, sz * 0.8f, 0, pg_alpha(WHITE, 0.9f * pulse), PG3D_UNLIT | PG3D_NOFOG);
        }
        float rr = bomb ? BOMB_RADIUS : ROCK_SPLASH + 20.0f, pulse = 0.85f + 0.15f * sinf(tm * 7.0f);
        ground_ring(pg_v3(a->land.x, a->land.y + 2, a->land.z), rr * pulse, pg_alpha(col, 0.9f));
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(a->land.x, a->land.y + 8, a->land.z), rr * 0.9f, rr * 0.9f, 0, pg_alpha(col, 0.3f), ADD_FL);
    }
    if (gs == GS_PLAY) draw_hand(&cb, tm);
    pg3d_end(r);
}

/* ------------------------------------------------------------------ HUD */
static void icon(SDL_Renderer *r, SDL_Texture *t, float cx, float cy, float w, float h, float alpha, float ang)
{
    SDL_SetTextureAlphaMod(t, (uint8_t)(255.0f * clampf(alpha, 0, 1)));
    SDL_FRect d = { cx - w * 0.5f, cy - h * 0.5f, w, h };
    SDL_RenderCopyExF(r, t, NULL, &d, (double)ang * 180.0 / PG_PI, NULL, SDL_FLIP_NONE);
}

static int text_w(int scale, const char *s) { return (int)strlen(s) * 6 * scale; }
static void text_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *s)
{
    float x = cx - (float)text_w(scale, s) * 0.5f;
    pg_text(r, x + (float)scale, y + (float)scale, scale, pg_rgba(10, 6, 20, (uint8_t)(c.a * 0.8f)), "%s", s);
    pg_text(r, x, y, scale, c, "%s", s);
}
static void text_l(SDL_Renderer *r, float x, float y, int scale, PG_Color c, const char *s)
{
    pg_text(r, x + (float)scale, y + (float)scale, scale, pg_rgba(10, 6, 20, (uint8_t)(c.a * 0.8f)), "%s", s);
    pg_text(r, x, y, scale, c, "%s", s);
}

static void ammo_button(SDL_Renderer *r, float cx, float cy, SDL_Texture *ico, bool sel, bool enabled, float flash, float tm)
{
    float R = 58.0f;
    pg_disc(r, cx, cy + 5, R + 6, pg_rgba(0, 0, 0, 90));
    if (sel) {
        pg_glow(r, cx, cy, 100, pg_rgba(255, 190, 90, (uint8_t)(150 + 50 * sinf(tm * 4))));
        pg_ring(r, cx, cy, R + 8 + 2 * sinf(tm * 5), 4, pg_rgba(255, 214, 120, 255));
    }
    pg_disc(r, cx, cy, R, sel ? pg_rgba(78, 50, 30, 235) : pg_rgba(32, 26, 40, 215));
    pg_ring(r, cx, cy, R - 3, 5, sel ? pg_rgba(232, 180, 72, 255) : pg_rgba(120, 112, 130, 255));
    if (flash > 0) pg_disc(r, cx, cy, R, pg_rgba(255, 90, 60, (uint8_t)(120 * flash)));
    icon(r, ico, cx, cy + 1, 86, 86, enabled ? (sel ? 1.0f : 0.8f) : 0.35f, 0);
}

static void overlay(SDL_Renderer *r, float tm)
{
    bool play = gs == GS_PLAY;
    if (play || gs == GS_CRUMBLE) {
        /* wall health: a wall pictogram and a bar */
        static float lag = WALL_MAX_HP;
        lag = lag > wall_hp ? fmaxf(wall_hp, lag - 28.0f * PG_DT) : wall_hp;
        float frac = clampf(wall_hp / WALL_MAX_HP, 0, 1), fl = clampf(lag / WALL_MAX_HP, 0, 1);
        float bx = 246, bw = 220, by = 32, bh = 24;
        pg_rect(r, bx + bw * 0.5f, by, bw + 10, bh + 10, 0, pg_rgba(14, 10, 24, 200));
        pg_rect(r, bx + bw * 0.5f, by, bw + 4, bh + 4, 0, pg_rgba(150, 120, 80, 255));
        pg_rect(r, bx + bw * 0.5f, by, bw, bh, 0, pg_rgba(40, 22, 28, 255));
        if (fl > frac) pg_rect(r, bx + bw * (frac + fl) * 0.5f, by, bw * (fl - frac), bh - 4, 0, pg_rgba(255, 240, 220, 230));
        PG_Color hc = frac > 0.5f ? pg_color_lerp(pg_rgb(240, 200, 50), pg_rgb(70, 210, 70), (frac - 0.5f) * 2) : pg_color_lerp(pg_rgb(235, 50, 40), pg_rgb(240, 200, 50), frac * 2);
        if (frac < 0.3f) hc = pg_color_lerp(hc, pg_rgb(255, 130, 110), 0.5f + 0.5f * sinf(tm * 9));
        if (frac > 0) {
            pg_rect(r, bx + bw * frac * 0.5f, by, bw * frac, bh - 4, 0, hc);
            pg_rect(r, bx + bw * frac * 0.5f, by - 6, bw * frac, 5, 0, pg_rgba(255, 255, 255, 90));
        }
        float wob = (repair_glow > 0 ? sinf(tm * 30) * 2 * repair_glow : 0) + (frac < 0.3f ? sinf(tm * 20) * 1.5f : 0);
        if (repair_glow > 0) pg_glow(r, 212, 32, 60, pg_rgba(120, 255, 140, (uint8_t)(200 * repair_glow)));
        icon(r, T.ico_wall, 212 + wob, 32, 58, 58, 1, 0);
        icon(r, T.ico_flag, 508, 34, 46, 46, 1, 0);
        char buf[32];
        snprintf(buf, sizeof buf, "%d", wave);
        text_l(r, 534, 18, 4, pg_rgb(255, 232, 170), buf);
        icon(r, T.ico_star, 652, 34, 40, 40, 1, 0);
        snprintf(buf, sizeof buf, "%d", score > 9999999 ? 9999999 : score);
        text_l(r, 678, 18, 4, pg_rgb(255, 220, 90), buf);
        if (best.score > 0) {
            snprintf(buf, sizeof buf, "BEST %u", best.score);
            text_l(r, 678, 52, 2, pg_rgba(255, 255, 255, 170), buf);
        }
    }
    if (play) {
        /* every finger on the glass gets a soft glow */
        for (int i = 0; i < PG_MAX_TOUCH; i++) {
            if (!fin[i].on) continue;
            pg_glow(r, fin[i].x, fin[i].y, 54, pg_rgba(255, 236, 190, 120));
            pg_ring(r, fin[i].x, fin[i].y, 24 + 3 * sinf(tm * 9), 3, pg_rgba(255, 240, 210, 190));
        }
        /* ammo buttons in the bottom corners */
        ammo_button(r, 88, 452, T.ico_rock, ammo == AMMO_ROCK, true, 0, tm);
        ammo_button(r, 872, 452, T.ico_bomb, ammo == AMMO_BOMB, bombs > 0, bomb_flash > 0.35f ? bomb_flash : 0, tm);
        for (int k = 0; k < BOMBS_MAX; k++) {
            float px = 872 - 50.0f + 20.0f * (float)k, py = 388;
            pg_disc(r, px, py, 8, pg_rgba(0, 0, 0, 150));
            if (k < bombs) { pg_disc(r, px, py, 6.5f, pg_rgb(255, 160, 50)); pg_disc(r, px - 1.5f, py - 2, 2.5f, pg_rgb(255, 235, 170)); }
            else pg_ring(r, px, py, 5.5f, 1.5f, pg_rgba(190, 150, 120, 160));
        }
        if (bombs < BOMBS_MAX) pg_ring(r, 872, 452, 66, 4, pg_rgba(255, 200, 90, 120 + (uint8_t)(100 * (1.0f - bomb_t / BOMB_REFILL_SECS))));
        if (bomb_flash > 0.5f) pg_glow(r, 872, 452, 120, pg_rgba(255, 200, 90, (uint8_t)(200 * (bomb_flash - 0.5f) * 2)));

        /* invitation: a ghost finger swiping up until the child has found it */
        bool any = false;
        for (int i = 0; i < PG_MAX_TOUCH; i++) any |= fin[i].on;
        if (!any && !pad_seen && (!first_throw_done || idle_t > 7.0f)) {
            float u = fmodf(tm, 2.6f) / 1.5f, e = u >= 1 ? 1.0f : 1.0f - powf(1.0f - u, 2.0f);
            float a = u >= 1 ? clampf(1.0f - (u - 1.0f) * 3.0f, 0, 1) : clampf(u * 6.0f, 0, 1);
            float fx = 480, fy = 480 - 190 * e;
            for (int k = 0; k < 8; k++) {
                float kk = e - (float)k * 0.06f;
                if (kk < 0) break;
                pg_glow(r, fx, 480 - 190 * kk, 26 - (float)k * 2, pg_rgba(255, 240, 200, (uint8_t)(160 * a * (1 - (float)k / 8))));
            }
            pg_glow(r, fx, fy, 60, pg_rgba(255, 230, 170, (uint8_t)(170 * a)));
            icon(r, T.ico_hand, fx + 8, fy + 44, 60, 90, a * 0.9f, -0.12f);
        }
    }
    char buf[48];
    if (play || gs == GS_CRUMBLE) {
        /* chain counter */
        if (play && combo_n >= 3 && combo_t > 0) {
            snprintf(buf, sizeof buf, "x%d", combo_n);
            float k = clampf(combo_t / COMBO_WINDOW, 0, 1);
            icon(r, T.ico_star, 480 - (float)text_w(5, buf) * 0.5f - 34, 128, 48, 48, k, tm);
            text_c(r, 480, 108, 5, pg_hsv(40.0f + (float)(combo_n % 8) * 12.0f, 0.55f, 1), buf);
            pg_rect(r, 480, 150, 120 * k, 5, 0, pg_rgba(255, 220, 120, 200));
        }
        /* floating score and multi-hit texts, anchored in the world */
        for (int i = 0; i < MAXPOP; i++) {
            const Pop *q = &POP[i];
            if (!q->on) continue;
            float sx, sy, dp;
            if (!pg3d_project(q->p, &sx, &sy, &dp)) continue;
            float a = clampf(q->life / (q->max * 0.5f), 0, 1);
            sx = clampf(sx, 60, PG_W - 60); sy = clampf(sy, 110, PG_H - 150);
            if (q->kind == 0) { snprintf(buf, sizeof buf, "+%d", q->val); text_c(r, sx, sy, 3, pg_rgba(255, 226, 110, (uint8_t)(255 * a)), buf); }
            else if (q->val == 0) {
                icon(r, T.ico_bomb, sx - 30, sy + 10, 44, 44, a, 0);
                text_c(r, sx + 14, sy - 2, 4, pg_rgba(255, 170, 70, (uint8_t)(255 * a)), "+1");
            } else { snprintf(buf, sizeof buf, "%d HITS", q->val); text_c(r, sx, sy, 4, pg_rgba(255, 140, 90, (uint8_t)(255 * a)), buf); }
        }
        /* hit points over big or hurt enemies */
        for (int i = 0; i < MAXE; i++) {
            const Enemy *e = &E[i];
            if (!e->alive || e->dying || e->hp >= e->maxhp || e->maxhp < 3.0f) continue;
            const EnemyDef *d = &ED[e->type];
            float sx, sy, dp;
            if (!pg3d_project(pg_v3(e->x, e->y + d->height * e->bscale + 18, e->z), &sx, &sy, &dp)) continue;
            float w = e->boss ? 130.0f : 52.0f, f = clampf(e->hp / e->maxhp, 0, 1);
            sy = clampf(sy, 96, PG_H - 120);
            pg_rect(r, sx, sy, w + 4, 10, 0, pg_rgba(10, 6, 20, 210));
            pg_rect(r, sx - w * (1 - f) * 0.5f, sy, w * f, 6, 0, f > 0.5f ? pg_rgb(110, 220, 80) : f > 0.25f ? pg_rgb(240, 200, 60) : pg_rgb(240, 70, 50));
        }
    }
    /* wave announcement during the breather */
    if (play && wv_state == WV_BREATHE) {
        float t = wv_t, a = clampf(t / 0.3f, 0, 1) * clampf((BREATHER_SECS - t) / 0.6f, 0, 1);
        snprintf(buf, sizeof buf, "WAVE %d", wave);
        float y = 150 - 14 * (1 - clampf(t / 0.35f, 0, 1));
        text_c(r, 480, y, 12, pg_rgba(255, 224, 140, (uint8_t)(255 * a)), buf);
        if ((wave % BOSS_EVERY) == 0) text_c(r, 480, y + 112, 7, pg_rgba(255, 90, 70, (uint8_t)(255 * a)), "BOSS");
        
    }

    if (gs == GS_RESULTS) {
        float a = clampf(results_t / 0.6f, 0, 1);
        pg_rect(r, 480, 270, PG_W, PG_H, 0, pg_rgba(10, 6, 24, (uint8_t)(175 * a)));
        pg_rect(r, 480, 270, 560, 400, 0, pg_rgba(32, 22, 40, (uint8_t)(230 * a)));
        pg_rect(r, 480, 270, 548, 388, 0, pg_rgba(52, 36, 52, (uint8_t)(230 * a)));
        icon(r, T.ico_crack, 480, 96, 96, 96, a, 0);
        text_c(r, 480, 132, 7, pg_rgba(255, 120, 80, (uint8_t)(255 * a)), "GAME OVER");
        icon(r, T.ico_flag, 330, 222, 46, 46, a, 0);
        snprintf(buf, sizeof buf, "WAVE %d", wave);
        text_l(r, 366, 204, 5, pg_rgba(255, 232, 170, (uint8_t)(255 * a)), buf);
        icon(r, T.ico_star, 330, 280, 46, 46, a, 0);
        snprintf(buf, sizeof buf, "%d", score);
        text_l(r, 366, 262, 5, pg_rgba(255, 220, 90, (uint8_t)(255 * a)), buf);
        if (new_best) {
            float pu = 1.0f + 0.06f * sinf(tm * 6);
            text_c(r, 480, 312 - (pu - 1) * 80, 7, pg_hsv(40.0f + 20.0f * sinf(tm * 3), 0.6f, 1), "NEW BEST!");
            for (int k = 0; k < 18; k++) {
                float ph = (float)k * 0.7f + tm * (0.5f + 0.05f * (float)(k % 5));
                float cx = 480 + sinf(ph * 1.3f + (float)k) * 330, cy = fmodf(ph * 90.0f + (float)k * 53.0f, 560.0f) - 10;
                icon(r, T.ico_star, cx, cy, 26 + (float)(k % 3) * 8, 26 + (float)(k % 3) * 8, 0.9f * a, ph * 2);
            }
        } else {
            snprintf(buf, sizeof buf, "BEST %u  WAVE %u", best.score, best.wave);
            text_c(r, 480, 326, 3, pg_rgba(220, 210, 235, (uint8_t)(220 * a)), buf);
        }
        float pu = 1.0f + 0.05f * sinf(tm * 5);
        pg_glow(r, 480, 452, 120 * pu, pg_rgba(90, 255, 140, (uint8_t)(110 * a)));
        icon(r, T.ico_play, 480, 452, 136 * pu, 136 * pu, a, 0);
    }
}

/* ------------------------------------------------------------------ boilerplate */
static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    render_world(r, tm);
    overlay(r, tm);
}

static int init(SDL_Renderer *r)
{
    paint_all(r, &T);
    M[MS_BOX] = pg_mesh_box(1, 1, 1);
    M[MS_CYL8] = pg_mesh_cylinder(1, 1, 8);
    M[MS_CYL6] = pg_mesh_cylinder(1, 1, 6);
    M[MS_SPH] = pg_mesh_sphere(1, 10, 6);
    M[MS_SPHLO] = pg_mesh_sphere(1, 6, 3);
    M[MS_CONE4] = pg_mesh_cone(1, 1, 4);
    M[MS_CONE5] = pg_mesh_cone(1, 1, 5);
    M[MS_CONE8] = pg_mesh_cone(1, 1, 8);
    m_quad = pg_mesh_quad(1, 1);
    m_glow1 = pg_mesh_quad(1, 1); m_glow2 = pg_mesh_quad(1, 1);
    pg_mesh_gradient_y(m_glow1, pg_rgba(255, 168, 98, 255), pg_rgba(212, 92, 122, 255));
    pg_mesh_gradient_y(m_glow2, pg_rgba(212, 92, 122, 255), pg_rgba(40, 26, 84, 0));
    m_merl = pg_mesh_bevel_box(18, 22, 14, 5);
    m_tower = pg_mesh_bevel_box(46, 120, 46, 8);
    m_rock = pg_mesh_sphere(1, 10, 6);
    m_bomb = pg_mesh_sphere(1, 12, 8);
    for (int t = 0; t < E_COUNT; t++)
        for (int k = 0; k < MODELS[t].n && k < MAXPARTS; k++) {
            const Part *p = &MODELS[t].p[k];
            PG_M4 m = mm(tr(p->o[0], p->o[1], p->o[2]), mm(pg_m4_rot_z(p->r[2]), mm(pg_m4_rot_y(p->r[1]), mm(pg_m4_rot_x(p->r[0]), pg_m4_scale(p->s[0], p->s[1], p->s[2])))));
            PLM[t][k] = m;
        }
    build_scene();
    AB = basis_make(pg_v3(0, EYE_Y, 0), 0, PITCH);
    for (int i = 0; i < 64; i++) {
        float z = -700.0f - (float)i * 80.0f - pg_rand_range(0, 60);
        float side = (i & 1) ? 1.0f : -1.0f;
        tree_z[i] = z;
        tree_x[i] = side * (0.62f * -z + 260.0f + pg_rand_range(0, 700));
        tree_s[i] = pg_rand_range(240, 420);
    }
    ntree = 64;
    pg3d_sky(pg_hex(0x14103c), pg_hex(0x2a1a50));
    pg3d_light(pg_v3(-0.45f, 0.75f, 0.65f), pg_rgb(255, 188, 128), pg_rgb(92, 84, 138), pg_rgb(72, 58, 72));
    pg3d_fog(pg_rgb(226, 138, 118), 700, 3800);
    Best b;
    memset(&best, 0, sizeof best);
    if (pg_load("best", &b, sizeof b) && b.magic == 0xC45713A1u) best = b;
    game_reset();
    return 0;
}

static void shutdown(void)
{
    for (int i = 0; i < MS_COUNT; i++) pg_mesh_free(M[i]);
    for (int i = 0; i < 3; i++) pg_mesh_free(m_floor[i]);
    pg_mesh_free(m_glacis); pg_mesh_free(m_walk); pg_mesh_free(m_quad); pg_mesh_free(m_merl); pg_mesh_free(m_tower);
    pg_mesh_free(m_rock); pg_mesh_free(m_bomb); pg_mesh_free(m_glow1); pg_mesh_free(m_glow2); pg_mesh_free(m_far);
    paint_free(&T);
}

static const PG_Game game = { "castle-wall", "Castle Wall", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
