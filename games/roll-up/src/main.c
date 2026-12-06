/* Roll Up - roll a sticky ball around a world of things; whatever is smaller than the ball sticks and makes it bigger.
 * Start among crumbs and coins on a tabletop, end by rolling up houses and towers, then lift off as a little planet.
 * Controls: hold a finger anywhere, the ball rolls toward it (further finger = faster). A controller's left stick works too.
 * Things stick out of the ball where they were picked up, so it grows into a lumpy clump that bumps along; animals walk
 * about and hurry off once the ball can roll them up; a hard bump pops a few things off (the ball never shrinks). */
#include "rollup.h"
#include <stdlib.h>
#include <string.h>

#define GOALS    8
#define MAXATT   200
#define MAXGL    28
#define MAXPART  150
#define GROW_G   0.10f          /* growth: dR = G * s^2 / R, times grow_damp() for a big ball */
#define GROW_DAMP_R 12.0f
#define GROW_DAMP_P 0.9f
#define BTN_X    888.0f
#define BTN_Y    466.0f
#define BTN_R    52.0f

static const float GOAL_R[GOALS] = { 2.0f, 3.6f, 6.4f, 11.0f, 19.0f, 31.0f, 50.0f, 74.0f };
#define FINAL_R  100.0f         /* after the last goal (every building can be picked up) the ring fills once more, then the finale */

/* ---------------------------------------------------------------- state */
typedef struct {
    float x, z, vx, vz, R, Rt;
    float lift;                 /* finale: height above the ground in units of R */
    float rot[9];               /* ball orientation, row-major, ball-local -> world */
    float hop, hopv, sq, sqx, sqz;
    float lump, lumpv;          /* lift from things sticking out underneath: the clump bumps along as it rolls */
} Ball;
typedef struct { uint16_t type; uint8_t var, anim; float s; PG_V3 p; float m[9]; float age, wig; } Att;
typedef struct { PG_V3 lp; float life, life0, size; int kind; } Glint;   /* rides on the ball: lp is ball-local */
enum { GL_TWINKLE, GL_FLASH };
typedef struct { PG_V3 p, v; float life, life0, size, spin; PG_Color c; int kind; } Part;
typedef struct { PG_V3 eye, target, fwd, right, up; float focal; } Cam;
enum { K_STAR, K_DUST, K_CONF, K_GLOW };
enum { ST_PLAY, ST_FINALE };

static Ball B;
static Att  att[MAXATT];
static int  att_n;
static Glint glints[MAXGL];
static int  pop_cd;
static Part parts[MAXPART];
static Cam  C;
static int  goal, state, run_no;
static float fin_t, fade, cam_u, cam_boost, cam_yaw, cam_fx, cam_fz, idle_t, goal_pop;
/* level of detail: full mesh from tri_t0 px, a box from tri_t1 px; tri_cap (mesh triangles before back-face culling) is
 * steered so the frame lands near tri_goal real triangles, and tri_goal itself backs off if the device runs slow */
#define TRI_GOAL 16000.0f
static float tri_t0 = 6.0f, tri_t1 = 1.8f, tri_cap = 18000.0f, tri_goal = TRI_GOAL;
static bool ign[PG_MAX_TOUCH];
static int  pad_quiet, bump_cd, pick_cd, snd_cls;
static int  chime_n; static struct { int t, step; float vol; } chimes[12];
static float picked_total;
static bool dbg_bot; static float bot_tx, bot_tz; static int bot_cd;
static float last_cpu_budget;
static int  town_picked;                                /* town things (buildings) picked up this run, for the log */
static float fx_heat;                                   /* recent pickup effects; decays: a busy moment gets smaller, fainter effects */
static int  clump_tris, clump_full, clump_n;          /* last frame: clump mesh triangles, items at full detail, items drawn (bot log) */

/* ---------------------------------------------------------------- math */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void m3_ident(float *m) { memset(m, 0, 9 * sizeof(float)); m[0] = m[4] = m[8] = 1; }
static void m3_mul(float *o, const float *a, const float *b)
{
    float t[9];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) t[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
    memcpy(o, t, sizeof t);
}
static void m3_axis(float *m, float ax, float ay, float az, float ang)
{
    float c = cosf(ang), s = sinf(ang), t = 1 - c;
    m[0] = t * ax * ax + c;      m[1] = t * ax * ay - s * az; m[2] = t * ax * az + s * ay;
    m[3] = t * ax * ay + s * az; m[4] = t * ay * ay + c;      m[5] = t * ay * az - s * ax;
    m[6] = t * ax * az - s * ay; m[7] = t * ay * az + s * ax; m[8] = t * az * az + c;
}
static void m3_orthonormalize(float *m)
{
    for (int i = 0; i < 3; i++) {
        float *r = &m[i * 3];
        for (int j = 0; j < i; j++) { float *q = &m[j * 3]; float d = r[0] * q[0] + r[1] * q[1] + r[2] * q[2]; r[0] -= d * q[0]; r[1] -= d * q[1]; r[2] -= d * q[2]; }
        float l = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); if (l < 1e-6f) l = 1;
        r[0] /= l; r[1] /= l; r[2] /= l;
    }
}
static PG_V3 m3_apply(const float *m, PG_V3 v) { return pg_v3(m[0] * v.x + m[1] * v.y + m[2] * v.z, m[3] * v.x + m[4] * v.y + m[5] * v.z, m[6] * v.x + m[7] * v.y + m[8] * v.z); }
static PG_V3 m3_apply_t(const float *m, PG_V3 v) { return pg_v3(m[0] * v.x + m[3] * v.y + m[6] * v.z, m[1] * v.x + m[4] * v.y + m[7] * v.z, m[2] * v.x + m[5] * v.y + m[8] * v.z); }
static PG_M4 m4_from(const float *r, float s, PG_V3 p)
{
    PG_M4 o;
    o.m[0] = r[0] * s; o.m[1] = r[3] * s; o.m[2] = r[6] * s; o.m[3] = 0;
    o.m[4] = r[1] * s; o.m[5] = r[4] * s; o.m[6] = r[7] * s; o.m[7] = 0;
    o.m[8] = r[2] * s; o.m[9] = r[5] * s; o.m[10] = r[8] * s; o.m[11] = 0;
    o.m[12] = p.x; o.m[13] = p.y; o.m[14] = p.z; o.m[15] = 1;
    return o;
}
static PG_M4 m4_yaw(float cs, float sn, float s, float x, float y, float z)
{
    PG_M4 o = pg_m4_identity();
    o.m[0] = cs * s; o.m[2] = -sn * s; o.m[5] = s; o.m[8] = sn * s; o.m[10] = cs * s;
    o.m[12] = x; o.m[13] = y; o.m[14] = z;
    return o;
}
static float vmax(void) { return 6.0f * B.R + 3.0f; }
static int size_class(float s) { int c = (int)floorf(log2f(s / 0.15f) + 0.5f); return c < 0 ? 0 : c > 8 ? 8 : c; }
static float cam_unit(void) { return cam_u * (1.0f + cam_boost); }

/* ---------------------------------------------------------------- particles & sound */
static void spawn(int kind, PG_V3 p, PG_V3 v, float life, float size, PG_Color c)
{
    for (int i = 0; i < MAXPART; i++) if (parts[i].life <= 0) {
        parts[i] = (Part){ p, v, life, life, size, pg_rand_range(0, PG_TAU), c, kind };
        return;
    }
}
static PG_Color rcol(void) { return pg_hsv(pg_rand_range(0, 360), 0.55f, 1.0f); }
static void burst(PG_V3 p, int n, float spd, float size, bool conf)
{
    for (int i = 0; i < n; i++) {
        float a = pg_rand_range(0, PG_TAU), e = pg_rand_range(0.2f, 1.2f), sp = spd * pg_rand_range(0.4f, 1.0f);
        PG_V3 v = pg_v3(cosf(a) * cosf(e) * sp, sinf(e) * sp + spd * 0.5f, sinf(a) * cosf(e) * sp);
        spawn(conf ? K_CONF : K_STAR, p, v, pg_rand_range(0.7f, 1.3f), size * pg_rand_range(0.7f, 1.2f), conf ? rcol() : pg_hsv(pg_rand_range(35, 60), 0.5f, 1.0f));
    }
}
static void chime(int step, float vol, int delay)
{
    if (chime_n < 12) { chimes[chime_n].t = delay; chimes[chime_n].step = step; chimes[chime_n].vol = vol; chime_n++; }
}

/* ---------------------------------------------------------------- run setup */
static float dbg_start_size(void) { const char *e = getenv("ROLLUP_START"); return e ? (float)atof(e) : 0.0f; }

static void cam_snap(void);
static void new_run(void)
{
    world_generate();
    memset(&B, 0, sizeof B);
    B.R = B.Rt = 1.0f; m3_ident(B.rot);
    att_n = 0; goal = 0; pop_cd = 0;
    memset(glints, 0, sizeof glints); state = ST_PLAY; fin_t = 0; picked_total = 0; chime_n = 0;
    memset(parts, 0, sizeof parts);
    fx_heat = 0; town_picked = 0;
    cam_boost = 0; idle_t = 0; goal_pop = 0;
    float dbg = dbg_start_size();
    if (dbg > 1.0f && run_no == 0) {
        B.R = B.Rt = dbg;
        B.x = dbg < 2.7f ? 0 : dbg < 8 ? 80 : dbg < 20 ? 200 : dbg < 40 ? 520 : 1000; B.z = B.x * 0.3f;
        while (goal < GOALS && B.Rt >= GOAL_R[goal]) goal++;
    }
    const char *look = getenv("ROLLUP_LOOK");            /* developer helper: start next to the first animal of this kind */
    if (look && run_no == 0) {
        int t = art_type_by_name(look);
        for (int i = 0; i < g_nmovers; i++) if (g_movers[i].alive && g_movers[i].type == t) {
            Mover *m = &g_movers[i];
            B.x = m->x + B.R * 1.4f + m->s * 0.9f; B.z = m->z + B.R * 1.2f + m->s * 0.9f; m->yaw = m->tyaw = 0.7f; m->timer = 30; m->want = 0;
            break;
        }
    }
    cam_snap();
    fade = run_no > 0 ? 1.0f : 0.0f;
    pg_log("roll-up: run %d, %d objects of %d types, start size %.1f", run_no, g_nobjs, g_ntypes, (double)B.R);
    run_no++;
}

/* ---------------------------------------------------------------- camera */
/* The camera's scale follows the ball, but stepped by the goals: between two goals the ball slowly fills more of the
 * screen, and when a goal is reached the camera eases back so the world opens up again. */
static float cam_target_unit(void)
{
    float rm = goal > 0 ? GOAL_R[goal - 1] : 1.0f;
    if (rm > B.R) rm = B.R;
    float close = 1.0f - 0.15f * clampf((B.R - 19.0f) / 55.0f, 0, 1);   /* street and town: a little closer, so buildings read big */
    return powf(B.R, 0.65f) * powf(rm, 0.35f) * close;
}
static void cam_compute(void)
{
    float U = cam_unit(), yaw = cam_yaw + 0.045f * sinf(pg_time() * 0.37f);
    float sy = sinf(yaw), cy = cosf(yaw), fy = B.lift * B.R * 0.85f;
    float D = 5.6f * U, H = 2.9f * U;                       /* close and low behind the ball */
    C.eye = pg_v3(cam_fx + sy * D, fy + H, cam_fz + cy * D);
    C.target = pg_v3(cam_fx - sy * 2.2f * U, fy + 1.5f * U, cam_fz - cy * 2.2f * U);
    C.fwd = pg_v3_norm(pg_v3_sub(C.target, C.eye));
    C.right = pg_v3_norm(pg_v3_cross(C.fwd, pg_v3(0, 1, 0)));
    C.up = pg_v3_cross(C.right, C.fwd);
    C.focal = (PG_H * 0.5f) / tanf(25.0f * PG_PI / 180.0f);
}
static void cam_snap(void)
{
    cam_u = cam_target_unit(); cam_fx = B.x; cam_fz = B.z; cam_yaw = 0;
    cam_compute();
}
static bool project(PG_V3 p, float *sx, float *sy)
{
    PG_V3 d = pg_v3_sub(p, C.eye);
    float z = pg_v3_dot(d, C.fwd);
    if (z < 0.01f) return false;
    *sx = PG_W * 0.5f + pg_v3_dot(d, C.right) / z * C.focal;
    *sy = PG_H * 0.5f - pg_v3_dot(d, C.up) / z * C.focal;
    return true;
}

/* ---------------------------------------------------------------- steering */
static bool steer_touch(float *dx, float *dz, float *amt)
{
    const PG_Touch *t = pg_touches(), *best = NULL;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (ign[i] || (t[i].state != PG_TOUCH_DOWN && t[i].state != PG_TOUCH_HELD)) continue;
        if (!best || t[i].ticks > best->ticks) best = &t[i];           /* the oldest finger wins */
    }
    if (!best) return false;
    /* The ball is a joystick centre: the finger's direction from the ball ON SCREEN is the way it rolls (up = away,
     * down = back toward the camera, left/right = sideways). The camera slowly turns toward a sideways roll. The ball
     * sits low on the screen, so pulling down needs a much shorter reach for full speed than pushing up. */
    float sx, sy;
    if (!project(pg_v3(B.x, B.R * 0.6f, B.z), &sx, &sy)) return false;
    float vx = best->x - sx, vy = best->y - sy, pxd = hypotf(vx, vy);
    if (pxd < 1.0f) return false;
    float lat = vx / pxd, fw = -vy / pxd;
    float reach = 190.0f - 110.0f * (fw < 0 ? -fw : 0.0f);
    float a = clampf((pxd - 14.0f) / reach, 0, 1);
    a = a * a * (3 - 2 * a);
    float syw = sinf(cam_yaw), cyw = cosf(cam_yaw);
    float wx = cyw * lat + -syw * fw, wz = -syw * lat + -cyw * fw, l = hypotf(wx, wz);
    if (l < 1e-4f) return false;
    cam_yaw -= lat * a * 0.75f * PG_DT;
    *dx = wx / l; *dz = wz / l; *amt = a;
    return true;
}
static bool steer_pad(float *dx, float *dz, float *amt)
{
    for (int i = 0; i < PG_MAX_PADS; i++) {
        const PG_Pad *p = pg_pad(i);
        if (!p->connected) continue;
        float m = hypotf(p->lx, p->ly);
        if (p->rx != 0) cam_yaw -= p->rx * 1.4f * PG_DT;
        if (m < 0.12f) continue;
        float sy = sinf(cam_yaw), cy = cosf(cam_yaw);
        float fx = -sy, fz = -cy, rx = cy, rz = -sy;
        float vx = rx * p->lx + fx * (-p->ly), vz = rz * p->lx + fz * (-p->ly), l = hypotf(vx, vz);
        if (l < 1e-5f) continue;
        *dx = vx / l; *dz = vz / l; *amt = clampf(m, 0, 1);
        return true;
    }
    return false;
}
static bool steer_bot(float *dx, float *dz, float *amt)
{
    if (!dbg_bot || state != ST_PLAY) return false;
    if (--bot_cd <= 0) {
        bot_cd = 6;
        float best = -1, bx = 0, bz = 0;
        for (int i = 0; i < g_nobjs; i++) {
            const Obj *o = &g_objs[i];
            if (!o->alive || o->s > PICK_RATIO * B.R * 0.98f || o->s < 0.04f * B.R || g_types[o->type].zone < 0) continue;
            float d = hypotf(o->x - B.x, o->z - B.z), sc = o->s * o->s / (d + B.R * 2.0f);
            if (sc > best) { best = sc; bx = o->x; bz = o->z; }
        }
        bot_tx = best > 0 ? bx : 0; bot_tz = best > 0 ? bz : 0;
    }
    static float lx, lz; static int stuck, wander; static float wa;
    if ((pg_ticks() % 60) == 0) { stuck = hypotf(B.x - lx, B.z - lz) < 0.6f * B.R ? stuck + 1 : 0; lx = B.x; lz = B.z; if (stuck >= 1) { wander = 90; wa = pg_rand_range(0, PG_TAU); stuck = 0; } }
    if (wander > 0) { wander--; *dx = cosf(wa); *dz = sinf(wa); *amt = 1; return true; }
    float gx = bot_tx - B.x, gz = bot_tz - B.z, l = hypotf(gx, gz);
    if (l < 1e-3f) return false;
    *dx = gx / l; *dz = gz / l; *amt = 1;
    return true;
}

/* ---------------------------------------------------------------- pickup / bump */
/* The drawn core is smaller than the ball's reach once things start sticking: the clump's outline is made of the things
 * themselves, and they stay in view until the core grows over them. */
static float core_r(void) { return B.R * (0.9f - 0.28f * clampf(B.R - 1.0f, 0, 1)); }
static float att_buried(const Att *a) { return sqrtf(pg_v3_dot(a->p, a->p)) + a->s * 0.6f - core_r(); }   /* < 0: under the surface */
static PG_V3 ball_centre(void) { return pg_v3(B.x, core_r() + B.lump, B.z); }

static Att *att_slot(void)
{
    if (att_n < MAXATT) return &att[att_n++];
    int best = 0; float bv = 1e30f;                                    /* full: reuse the most deeply buried one */
    for (int i = 0; i < att_n; i++) { float b = att_buried(&att[i]); if (b < bv) { bv = b; best = i; } }
    return &att[best];
}

/* Stick something to the ball where it touched. Its centre sits just outside the core, so it pokes out by about half
 * its size; as the ball grows its surface rises over older things and buries them. mw: its orientation, row-major. */
static Att *attach(int type, int var, float s, PG_V3 wp, const float *mw, int anim)
{
    PG_V3 d = pg_v3_sub(wp, ball_centre());
    float l = sqrtf(pg_v3_dot(d, d));
    PG_V3 n = l > 1e-5f ? pg_v3_scale(d, 1.0f / l) : pg_v3(0, -1, 0);
    /* spread things a little off the rolling band, so the whole clump fills up and not just one stripe */
    n = pg_v3_norm(pg_v3_add(n, pg_v3(pg_rand_range(-0.55f, 0.55f), pg_rand_range(-0.3f, 0.3f), pg_rand_range(-0.55f, 0.55f))));
    float D = B.R * 0.95f + 0.05f * s;
    Att *a = att_slot();
    a->type = (uint16_t)type; a->var = (uint8_t)var; a->anim = (uint8_t)anim; a->s = s * 0.96f; a->age = 0; a->wig = pg_rand_range(0, PG_TAU);
    a->p = m3_apply_t(B.rot, pg_v3_scale(n, D));
    float rt[9] = { B.rot[0], B.rot[3], B.rot[6], B.rot[1], B.rot[4], B.rot[7], B.rot[2], B.rot[5], B.rot[8] };
    m3_mul(a->m, rt, mw);
    return a;
}

static void glint_add(const Att *a, int kind)
{
    int slot = -1; float least = 1e9f;
    for (int i = 0; i < MAXGL; i++) {
        if (glints[i].life <= 0) { slot = i; break; }
        if (glints[i].life < least) { least = glints[i].life; slot = i; }
    }
    if (slot < 0 || (kind == GL_TWINKLE && glints[slot].life > 0)) return;      /* twinkles never push out a flash */
    float l = sqrtf(pg_v3_dot(a->p, a->p));
    PG_V3 n = l > 1e-5f ? pg_v3_scale(a->p, 1.0f / l) : pg_v3(0, 1, 0);
    Glint *g = &glints[slot];
    g->kind = kind;
    if (kind == GL_FLASH) { g->lp = pg_v3_add(a->p, pg_v3_scale(n, a->s * 0.5f)); g->life = g->life0 = 0.3f; g->size = fminf(a->s * 1.0f + 0.08f * B.R, 0.45f * cam_unit()); }
    else { g->lp = pg_v3_add(a->p, pg_v3_scale(n, a->s * pg_rand_range(0.3f, 0.8f))); g->life = g->life0 = 0.45f; g->size = a->s * 0.7f + 0.08f * B.R; }
}

/* The first pickups count extra (quick early reward). From the backyard on each pickup counts for less: the bigger ball
 * sweeps up far more per second, and without this the street and the town (whole buildings) would be over in seconds. */
static float grow_damp(void) { return B.R <= GROW_DAMP_R ? 1.0f : powf(GROW_DAMP_R / B.R, GROW_DAMP_P); }
static void grow(float s) { B.Rt += GROW_G * (1.0f + 3.0f / (B.R * B.R)) * grow_damp() * s * s / B.R; }

/* hop, sparkles, a flash where it stuck, and (unless an animal speaks for itself) a pickup chirp */
static void pick_fx(PG_V3 p, float s, const Att *a, bool chirp)
{
    if (s < 0.04f * B.R) return;                            /* dust-sized next to the ball: grows it, but no fuss */
    B.hopv += 0.9f + clampf(s / B.R, 0, 0.5f);
    int cls = size_class(s);
    if (chirp && cls > snd_cls) snd_cls = cls;
    float U = cam_unit();
    /* sizes are capped against the camera scale (so a house does not light up half the screen), and when many things
     * stick at once each effect is smaller and fainter, so the clump never disappears under a white haze */
    float busy = 1.0f / (1.0f + 0.6f * fx_heat);
    fx_heat += 1.0f;
    int nst = (int)((3.0f + clampf(s / B.R, 0, 0.5f) * 8.0f) * busy + 0.5f);
    if (nst > 0) burst(p, nst, 2.2f * U, fminf(0.28f * U + s * 0.35f, 0.38f * U), false);
    if (busy > 0.25f) spawn(K_GLOW, p, pg_v3(0, 0, 0), 0.35f, fminf(s * 2.0f + 0.5f * U, 0.6f * U), pg_rgba(255, 235, 150, (uint8_t)(170.0f * busy)));
    if (a && s >= 0.08f * B.R && busy > 0.3f) glint_add(a, GL_FLASH);
}

static void pick(Obj *o)
{
    TypeInfo *ti = &g_types[o->type];
    o->alive = 0;
    PG_V3 wp = pg_v3(o->x, ti->halfh * o->s, o->z);
    float ry[9] = { o->cs, 0, o->sn, 0, 1, 0, -o->sn, 0, o->cs };
    Att *a = o->s >= 0.02f * B.R ? attach(o->type, o->var, o->s, wp, ry, 0) : NULL;
    grow(o->s);
    if (ti->zone == NZONES - 1) town_picked++;
    picked_total += o->s;
    pick_fx(wp, o->s, a, true);
}

static void pick_critter(Mover *m)
{
    const TypeInfo *ti = &g_types[m->type];
    m->alive = 0;
    PG_V3 wp = pg_v3(m->x, ti->halfh * m->s, m->z);
    float cs = cosf(m->yaw), sn = sinf(m->yaw);
    float ry[9] = { cs, 0, sn, 0, 1, 0, -sn, 0, cs };
    Att *a = attach(m->type, m->var, m->s, wp, ry, ti->anim);
    grow(m->s);
    picked_total += m->s;
    pick_fx(wp, m->s, a, false);
    snd_animal(ti->anim);
}

/* something that popped off earlier: it sticks again, but it already made the ball grow once */
static void repick_loose(Mover *m)
{
    m->alive = 0;
    PG_V3 wp = pg_v3(m->x, m->y, m->z);
    Att *a = attach(m->type, m->var, m->s / 0.96f, wp, m->m, g_types[m->type].anim);
    pick_fx(wp, m->s, a, true);
}

static Mover *mover_new_loose(void)
{
    int loose = 0, free_i = -1;
    for (int i = 0; i < MAX_MOVERS; i++) {
        if (g_movers[i].alive) { if (g_movers[i].kind == MV_LOOSE) loose++; }
        else if (free_i < 0) free_i = i;
    }
    if (loose >= MAX_LOOSE || free_i < 0) return NULL;
    if (free_i >= g_nmovers) g_nmovers = free_i + 1;
    Mover *m = &g_movers[free_i];
    memset(m, 0, sizeof *m);
    m->alive = 1; m->kind = MV_LOOSE;
    return m;
}

/* A hard bump shakes two or three things loose. They tumble off backwards and can be rolled up again straight away;
 * the ball keeps its size (maintainer decision: nothing is lost). */
static void pop_off(float nx, float nz, float speed)
{
    if (pop_cd > 0 || att_n < 8 || state != ST_PLAY) return;
    PG_V3 c = ball_centre();
    float U = cam_unit();
    int n = speed > 0.8f * vmax() ? 3 : 2, done = 0;
    for (int k = 0; k < n; k++) {
        int best = -1; float bv = -1e9f;
        for (int i = 0; i < att_n; i++) {
            const Att *a = &att[i];
            float bur = att_buried(a);
            if (a->age < 1.0f || bur < 0.3f * a->s || a->s < 0.06f * B.R) continue;      /* must stick out and be worth seeing */
            PG_V3 w = m3_apply(B.rot, a->p);
            float l = sqrtf(pg_v3_dot(w, w)) + 1e-5f;
            float sc = bur / B.R + 0.6f * (w.x * nx + w.z * nz) / l + pg_rand_range(0, 0.2f);     /* prefer the side that hit */
            if (sc > bv) { bv = sc; best = i; }
        }
        if (best < 0) break;
        Mover *m = mover_new_loose();
        if (!m) break;
        Att a = att[best];
        att[best] = att[--att_n];
        PG_V3 w = pg_v3_add(c, m3_apply(B.rot, a.p));
        m->x = w.x; m->y = w.y; m->z = w.z; m->type = a.type; m->var = a.var; m->s = a.s;
        m3_mul(m->m, B.rot, a.m);
        float side = pg_rand_range(-1, 1);
        m->vx = (-nx * 2.2f - nz * side * 1.3f) * U + B.vx * 0.25f;
        m->vz = (-nz * 2.2f + nx * side * 1.3f) * U + B.vz * 0.25f;
        m->vy = pg_rand_range(3.4f, 4.6f) * U;
        float ax = pg_rand_range(-1, 1), ay = pg_rand_range(-1, 1), az = pg_rand_range(-1, 1), al = sqrtf(ax * ax + ay * ay + az * az) + 1e-4f;
        m->ax = ax / al; m->ay = ay / al; m->az = az / al; m->w = pg_rand_range(4.0f, 9.0f);
        done++;
    }
    if (done) { pop_cd = 100; pg_sfx_boing(0.3f, 1.15f); }
}

static void bump(float nx, float nz, float vn)
{
    float U = cam_unit();
    B.sq = clampf(0.08f + (-vn) / vmax() * 0.14f, 0.06f, 0.2f); B.sqx = nx; B.sqz = nz;
    if (bump_cd <= 0 && -vn > 0.18f * vmax()) {
        bump_cd = 16;
        pg_sfx_thud(clampf(0.25f + (-vn) / vmax() * 0.45f, 0.25f, 0.7f));
        for (int i = 0; i < 6; i++) {
            float a = pg_rand_range(0, PG_TAU);
            PG_V3 p = pg_v3(B.x - nx * B.R * 0.9f, B.R * 0.15f, B.z - nz * B.R * 0.9f);
            spawn(K_DUST, p, pg_v3(cosf(a) * 0.9f * U, pg_rand_range(0.4f, 1.0f) * U, sinf(a) * 0.9f * U), pg_rand_range(0.5f, 0.9f), 0.7f * U * pg_rand_range(0.8f, 1.3f), pg_rgba(205, 180, 140, 110));
        }
    }
    if (-vn > 0.5f * vmax()) pop_off(nx, nz, -vn);
}

/* push the ball out of something solid at (ox,oz) with footprint radius foot */
static void solid(float ox, float oz, float foot)
{
    float dx = ox - B.x, dz = oz - B.z, d = sqrtf(dx * dx + dz * dz);
    if (d >= B.R * 0.94f + foot || d <= 1e-4f) return;
    float nx = dx / d, nz = dz / d, pen = B.R * 0.94f + foot - d;
    B.x -= nx * pen; B.z -= nz * pen;
    float vn = B.vx * nx + B.vz * nz;
    if (vn > 0) { bump(nx, nz, -vn); B.vx -= (1.0f + 0.45f) * vn * nx; B.vz -= (1.0f + 0.45f) * vn * nz; }
}

static void collide(void)
{
    float q = B.R * 1.1f + 30.0f;
    int cx0 = world_cell_of(B.x - q), cx1 = world_cell_of(B.x + q), cz0 = world_cell_of(B.z - q), cz1 = world_cell_of(B.z + q);
    for (int cz = cz0; cz <= cz1; cz++)
        for (int cx = cx0; cx <= cx1; cx++) {
            int n; const uint16_t *ids = world_cell(cx, cz, &n);
            for (int k = 0; k < n; k++) {
                Obj *o = &g_objs[ids[k]];
                if (!o->alive) continue;
                const TypeInfo *ti = &g_types[o->type];
                if (ti->zone < 0) continue;                         /* scenery hills: soft walls handle them */
                float dx = o->x - B.x, dz = o->z - B.z, foot = ti->foot * o->s;
                float reach = B.R + foot + 0.5f;
                if (fabsf(dx) > reach || fabsf(dz) > reach) continue;
                if (o->s <= PICK_RATIO * B.R) {
                    if (sqrtf(dx * dx + dz * dz) < B.R * 0.92f + foot * 0.6f) pick(o);
                } else solid(o->x, o->z, foot);
            }
        }
    for (int i = 0; i < g_nmovers; i++) {
        Mover *m = &g_movers[i];
        if (!m->alive) continue;
        const TypeInfo *ti = &g_types[m->type];
        float dx = m->x - B.x, dz = m->z - B.z, foot = ti->foot * m->s, reach = B.R + foot + 0.5f;
        if (fabsf(dx) > reach || fabsf(dz) > reach) continue;
        float d = sqrtf(dx * dx + dz * dz);
        if (m->kind == MV_LOOSE) {
            if (m->age > 0.5f && m->s <= PICK_RATIO * B.R && d < B.R * 0.95f + m->s * 0.5f && m->y < 2.2f * B.R) repick_loose(m);
        } else if (m->s <= PICK_RATIO * B.R) {
            if (d < B.R * 0.92f + foot * 0.6f) pick_critter(m);
        } else solid(m->x, m->z, foot);
    }
}

/* animals wander, pause, and hurry away (slower than the ball) once the ball is big enough to roll them up;
 * loose things fly, tumble and settle, and an animal that was shaken loose walks off again */
static void movers_update(float dt)
{
    float vm = vmax(), U = cam_unit();
    for (int i = 0; i < g_nmovers; i++) {
        Mover *m = &g_movers[i];
        if (!m->alive) continue;
        const TypeInfo *ti = &g_types[m->type];
        m->age += dt;
        if (m->kind == MV_LOOSE) {
            if (m->rest) continue;
            m->vy -= 14.0f * U * dt;
            m->x += m->vx * dt; m->y += m->vy * dt; m->z += m->vz * dt;
            float rm[9], o[9];
            m3_axis(rm, m->ax, m->ay, m->az, m->w * dt); m3_mul(o, rm, m->m); memcpy(m->m, o, sizeof o);
            float floor_y = ti->halfh * m->s * 0.8f;
            if (m->y < floor_y) {
                m->y = floor_y;
                if (m->vy < 0) m->vy = -m->vy * 0.35f;
                m->vx *= 0.7f; m->vz *= 0.7f; m->w *= 0.6f;
                if (m->vy < 1.2f * U) {
                    m->rest = 1; m->vy = m->vx = m->vz = 0;
                    if (ti->anim) {                               /* back on its feet and off it goes */
                        m->kind = MV_CRITTER; m->yaw = m->tyaw = atan2f(m->m[2], m->m[8]); m->y = 0; m->timer = 0.4f; m->spd = 0; m->want = 0;
                    }
                }
            }
            float lim = WORLD_HALF - 6.0f;
            m->x = clampf(m->x, -lim, lim); m->z = clampf(m->z, -lim, lim);
            continue;
        }
        float dx = m->x - B.x, dz = m->z - B.z;
        bool can = state == ST_PLAY && m->s <= PICK_RATIO * B.R;
        if (can && dx * dx + dz * dz < 36.0f * B.R * B.R) {
            m->tyaw = atan2f(dx, dz); m->want = fminf(1.4f * m->s + 0.6f, 0.3f * vm); m->flee = 1;
        } else {
            m->flee = 0;
            m->timer -= dt;
            if (m->timer <= 0) {
                m->timer = pg_rand_range(1.5f, 4.5f);
                if (pg_rand_range(0, 1) < 0.3f) m->want = 0;
                else { m->want = 0.5f * m->s + 0.15f; m->tyaw = m->yaw + pg_rand_range(-1.4f, 1.4f); }
            }
        }
        float lim = WORLD_HALF - 40.0f;
        if (fabsf(m->x) > lim || fabsf(m->z) > lim) m->tyaw = atan2f(-m->x, -m->z);
        float da = remainderf(m->tyaw - m->yaw, PG_TAU), tr = (m->flee ? 4.0f : 2.0f) * dt;
        m->yaw += clampf(da, -tr, tr);
        m->spd += (m->want - m->spd) * (1.0f - expf(-4.0f * dt));
        float sx = sinf(m->yaw), cz = cosf(m->yaw);
        float nx = m->x + sx * m->spd * dt, nz = m->z + cz * m->spd * dt;
        if (((pg_ticks() + (uint32_t)i) & 7) == 0 && m->spd > 0.01f) {
            float foot = ti->foot * m->s;
            if (world_blocked(nx + sx * foot, nz + cz * foot, foot * 0.6f, m->s)) {
                m->tyaw = m->yaw + PG_PI + pg_rand_range(-0.8f, 0.8f); m->want *= 0.5f; m->timer = 1.0f; nx = m->x; nz = m->z;
            }
        }
        m->x = nx; m->z = nz;
        m->gait += m->spd / fmaxf(m->s, 0.1f) * dt * 4.0f;
    }
}

/* ---------------------------------------------------------------- update */
static void restart_check(void)
{
    const PG_Touch *t = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        bool in = hypotf(t[i].x - BTN_X, t[i].y - BTN_Y) < BTN_R + 14.0f;
        if (t[i].state == PG_TOUCH_DOWN) ign[i] = in;
        else if (t[i].state == PG_TOUCH_UP) { if (ign[i] && in) { pg_log("roll-up: restart"); new_run(); } ign[i] = false; }
        else if (t[i].state == PG_TOUCH_NONE) ign[i] = false;
    }
    for (int i = 0; i < PG_MAX_PADS; i++) if (pg_pad(i)->connected && (pg_pad(i)->pressed & PG_PAD_START)) new_run();
}

static void milestone(void)
{
    pg_log("milestone %d: size %.1f at %.0f s", goal + 1, (double)B.Rt, (double)pg_time());
    goal++;
    goal_pop = 1.0f; cam_boost = 0.06f;           /* the stepped camera scale does the big pull-back */
    float U = cam_unit();
    PG_V3 c = pg_v3(B.x, B.R * 1.1f, B.z);
    burst(c, 34, 4.5f * U, 0.5f * U, true);
    static const int steps[5] = { 0, 2, 4, 7, 9 };
    for (int i = 0; i < 5; i++) chime(steps[i], 0.32f, i * 7);
}

static void update(void)
{
    const float dt = PG_DT;
    restart_check();
    if (bump_cd > 0) bump_cd--;
    if (pick_cd > 0) pick_cd--;
    if (pop_cd > 0) pop_cd--;
    fx_heat *= expf(-2.5f * dt);
    snd_cls = -1;

    float dx = 0, dz = 0, amt = 0;
    bool steer = false, padding = false;
    if (state == ST_PLAY) {
        if (steer_pad(&dx, &dz, &amt)) { steer = padding = true; pad_quiet = 0; }
        else if (steer_bot(&dx, &dz, &amt) || steer_touch(&dx, &dz, &amt)) steer = true;
    }
    if (padding) pg_pad_pointer(false); else if (++pad_quiet > 120) pg_pad_pointer(true);

    float vm = vmax();
    if (state == ST_PLAY) {
        if (steer && amt > 0.001f) {
            float k = 1.0f - expf(-2.6f * dt);
            B.vx += (dx * amt * vm - B.vx) * k; B.vz += (dz * amt * vm - B.vz) * k;
            idle_t = 0;
        } else {
            float f = expf(-1.15f * dt);
            B.vx *= f; B.vz *= f;
            idle_t += dt;
        }
        float sp = hypotf(B.vx, B.vz);
        if (sp > vm * 1.1f) { B.vx *= vm * 1.1f / sp; B.vz *= vm * 1.1f / sp; }
        B.x += B.vx * dt; B.z += B.vz * dt;
        /* soft walls: hills ring the playfield */
        float edge = WORLD_HALF - 20.0f - B.R * 0.5f;
        if (B.x > edge) B.vx -= (B.x - edge) * 5.0f * dt;
        if (B.x < -edge) B.vx -= (B.x + edge) * 5.0f * dt;
        if (B.z > edge) B.vz -= (B.z - edge) * 5.0f * dt;
        if (B.z < -edge) B.vz -= (B.z + edge) * 5.0f * dt;
        B.x = clampf(B.x, -WORLD_HALF + 4, WORLD_HALF - 4); B.z = clampf(B.z, -WORLD_HALF + 4, WORLD_HALF - 4);
        collide();
    } else {
        fin_t += dt;
        float f = expf(-1.5f * dt); B.vx *= f; B.vz *= f; B.x += B.vx * dt; B.z += B.vz * dt;
        B.lift = 0.9f * fin_t * fin_t; if (B.lift > 60) B.lift = 60;
    }

    /* growth, rolling, squash, hop */
    B.R += (B.Rt - B.R) * (1.0f - expf(-5.0f * dt));
    float sp = hypotf(B.vx, B.vz);
    if (sp > 1e-3f && state == ST_PLAY) {
        float ax = B.vz / sp, az = -B.vx / sp, rm[9];
        m3_axis(rm, ax, 0, az, sp * dt / B.R);
        m3_mul(B.rot, rm, B.rot);
    } else if (state == ST_FINALE) {
        float rm[9]; m3_axis(rm, 0, 1, 0, 0.5f * dt); m3_mul(B.rot, rm, B.rot);
    }
    static int ortho; if ((++ortho & 15) == 0) m3_orthonormalize(B.rot);
    /* lumps: whatever sticks out lowest lifts the ball, so the clump bumps along; it drops back under gravity */
    {
        float low = 0;
        for (int i = 0; i < att_n; i++) {
            const Att *a = &att[i];
            float wy = B.rot[3] * a->p.x + B.rot[4] * a->p.y + B.rot[5] * a->p.z;
            float e = -wy + a->s * 0.5f - core_r();
            if (e > low) low = e;
        }
        float want = state == ST_PLAY ? fminf(low, 0.35f * B.R) : 0.0f;
        if (want >= B.lump) { B.lumpv = fminf((want - B.lump) / dt * 0.5f, 3.0f * B.R); B.lump = want; }
        else { B.lumpv -= 45.0f * B.R * dt; B.lump += B.lumpv * dt; if (B.lump < want) { B.lump = want; B.lumpv = 0; } }
    }
    B.hopv += (-B.hop * 150.0f - B.hopv * 9.0f) * dt; B.hop += B.hopv * dt; B.hop = clampf(B.hop, -0.2f, 0.35f);
    B.sq *= expf(-7.0f * dt);
    for (int i = 0; i < att_n; i++) att[i].age += dt;
    for (int i = 0; i < MAXGL; i++) if (glints[i].life > 0) glints[i].life -= dt;
    /* little glints come and go over the clump (each fades in and out; a few at a time, never a strobe) */
    if (att_n > 0 && (pg_ticks() % 5) == 0) {
        PG_V3 tc = pg_v3_sub(C.eye, ball_centre());
        for (int tries = 0; tries < 3; tries++) {
            const Att *a = &att[pg_rand_int(0, att_n - 1)];
            if (a->s < 0.05f * B.R || att_buried(a) < 0.2f * a->s || pg_v3_dot(m3_apply(B.rot, a->p), tc) <= 0) continue;
            glint_add(a, GL_TWINKLE);
            break;
        }
    }
    movers_update(dt);

    /* dust trail when rolling fast */
    if (state == ST_PLAY && sp > 0.55f * vm && (pg_ticks() % 5) == 0) {
        float U = cam_unit();
        spawn(K_DUST, pg_v3(B.x - B.vx / sp * B.R * 0.9f, B.R * 0.1f, B.z - B.vz / sp * B.R * 0.9f), pg_v3(pg_rand_range(-0.2f, 0.2f) * U, 0.35f * U, pg_rand_range(-0.2f, 0.2f) * U), 0.7f, 0.5f * U, pg_rgba(214, 196, 168, 90));
    }

    /* pickup sound: one per tick, biggest class, rate limited */
    if (snd_cls >= 0 && pick_cd <= 0) { snd_pickup(snd_cls); pick_cd = 3; }
    snd_tick(state == ST_PLAY ? clampf(sp / (0.25f * vm), 0, 1) : 0.0f, state == ST_FINALE);
    for (int i = 0; i < chime_n; ) {
        if (--chimes[i].t <= 0) { pg_sfx_chime(chimes[i].step, chimes[i].vol); chimes[i] = chimes[--chime_n]; } else i++;
    }

    if (dbg_bot && (pg_ticks() % 300) == 0) pg_log("bot t=%d R=%.2f pos=(%.0f,%.0f) v=%.1f target=(%.0f,%.0f) picked=%.0f att=%d clump=%d tris (%d of %d full)", (int)pg_ticks(), (double)B.R, (double)B.x, (double)B.z, (double)sp, (double)bot_tx, (double)bot_tz, (double)picked_total, att_n, clump_tris, clump_full, clump_n);
    /* milestones and finale */
    if (state == ST_PLAY) {
        if (goal < GOALS && B.Rt >= GOAL_R[goal]) milestone();
        if (goal >= GOALS && B.Rt >= FINAL_R) {
            state = ST_FINALE; fin_t = 0;
            pg_log("finale: size %.1f at %.0f s, %d town buildings picked up", (double)B.R, (double)pg_time(), town_picked);
            for (int i = 0; i < 7; i++) chime(i * 2 - 2, 0.32f, i * 9);
            burst(pg_v3(B.x, B.R, B.z), 40, 5.0f * cam_unit(), 0.6f * cam_unit(), true);
        }
    } else {
        if ((pg_ticks() % 3) == 0) {
            float a = pg_rand_range(0, PG_TAU);
            PG_V3 p = pg_v3(B.x + cosf(a) * B.R * 2.0f, B.lift * B.R * 0.85f + B.R + pg_rand_range(-1, 1) * B.R, B.z + sinf(a) * B.R * 2.0f);
            spawn(K_STAR, p, pg_v3(0, 0.3f * B.R, 0), 1.0f, 0.5f * B.R, pg_hsv(pg_rand_range(30, 70), 0.4f, 1));
        }
        if (fin_t > 2.2f && fin_t < 2.25f) burst(pg_v3(B.x, B.lift * B.R * 0.85f + B.R, B.z), 30, 6.0f * B.R, 0.6f * B.R, true);
        if (fin_t > 7.0f) fade = clampf((fin_t - 7.0f) / 1.6f, 0, 1);
        if (fin_t > 8.8f) new_run();
    }
    if (state == ST_PLAY && fade > 0) fade = clampf(fade - dt * 0.9f, 0, 1);
    goal_pop *= expf(-2.5f * dt);
    cam_boost *= expf(-0.55f * dt);
    if (state == ST_FINALE) cam_boost = clampf(0.16f * fin_t, 0, 0.9f);

    /* particles */
    for (int i = 0; i < MAXPART; i++) {
        Part *p = &parts[i];
        if (p->life <= 0) continue;
        p->life -= dt;
        if (p->kind == K_STAR || p->kind == K_CONF) p->v.y -= (p->kind == K_CONF ? 2.2f : 1.4f) * cam_unit() * dt;
        p->p = pg_v3_add(p->p, pg_v3_scale(p->v, dt));
        p->spin += dt * 3.0f;
    }

    /* camera */
    cam_u += (cam_target_unit() - cam_u) * (1.0f - expf(-1.8f * dt));
    float lead = state == ST_PLAY ? 0.33f : 0.0f;
    float kf = 1.0f - expf(-5.0f * dt);
    cam_fx += (B.x + B.vx * lead - cam_fx) * kf; cam_fz += (B.z + B.vz * lead - cam_fz) * kf;
    cam_compute();
}

/* ---------------------------------------------------------------- rendering */
static const PG_Color WHITE = { 255, 255, 255, 255 };
static const PG_Color FOG = { 206, 224, 238, 255 };

static float haze_alpha(float d, float U)
{
    float f = clampf((d - 9.0f * U) / (18.0f * U), 0, 1);
    return 1.0f - f * f * (3.0f - 2.0f * f);
}

static float haze_dist(float x, float z, float U)
{
    float dx = x - C.eye.x, dz = z - C.eye.z, ey = fminf(C.eye.y, 3.6f * U);
    return sqrtf(dx * dx + dz * dz + ey * ey);
}

static void draw_sky(SDL_Renderer *r)
{
    float pitch = atan2f(-C.fwd.y, hypotf(C.fwd.x, C.fwd.z));
    float yh = clampf(PG_H * 0.5f - C.focal * tanf(pitch), 40, 500);
    float sp = clampf(B.lift / 30.0f, 0, 1);
    SDL_Color top = { (uint8_t)(54 - 40 * sp), (uint8_t)(112 - 84 * sp), (uint8_t)(212 - 112 * sp), 255 };
    SDL_Color mid = { (uint8_t)(132 - 100 * sp), (uint8_t)(180 - 130 * sp), (uint8_t)(232 - 110 * sp), 255 };
    SDL_Color hor = { (uint8_t)(FOG.r - 120 * sp), (uint8_t)(FOG.g - 130 * sp), (uint8_t)(FOG.b - 90 * sp), 255 };
    SDL_Vertex v[6];
    float ys[3] = { 0, yh * 0.62f, yh };
    SDL_Color cs[3] = { top, mid, hor };
    for (int i = 0; i < 3; i++) {
        v[i * 2].position = (SDL_FPoint){ 0, ys[i] }; v[i * 2].color = cs[i]; v[i * 2].tex_coord = (SDL_FPoint){ 0, 0 };
        v[i * 2 + 1].position = (SDL_FPoint){ PG_W, ys[i] }; v[i * 2 + 1].color = cs[i]; v[i * 2 + 1].tex_coord = (SDL_FPoint){ 0, 0 };
    }
    static const int idx[12] = { 0, 1, 3, 0, 3, 2, 2, 3, 5, 2, 5, 4 };
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_RenderGeometry(r, NULL, v, 6, idx, 12);
    SDL_Vertex g[4];
    g[0].position = (SDL_FPoint){ 0, yh - 0.5f }; g[1].position = (SDL_FPoint){ PG_W, yh - 0.5f }; g[2].position = (SDL_FPoint){ PG_W, PG_H }; g[3].position = (SDL_FPoint){ 0, PG_H };
    for (int i = 0; i < 4; i++) { g[i].color = hor; g[i].tex_coord = (SDL_FPoint){ 0, 0 }; }
    static const int gi[6] = { 0, 1, 2, 0, 2, 3 };
    SDL_RenderGeometry(r, NULL, g, 4, gi, 6);
}

static void draw_clouds(float U)
{
    static const float az[7] = { 0.4f, 1.3f, 2.2f, 3.1f, 4.0f, 4.9f, 5.7f }, el[7] = { 0.16f, 0.22f, 0.12f, 0.2f, 0.15f, 0.24f, 0.13f }, sz[7] = { 9, 12, 8, 11, 10, 13, 9 };
    PG_Tex g = pg3d_builtin(PG3D_TEX_GLOW);
    float t = pg_time() * 0.004f;
    for (int i = 0; i < 7; i++) {
        float a = az[i] + t, e = el[i];
        PG_V3 dir = pg_v3(cosf(e) * sinf(a), sinf(e), -cosf(e) * cosf(a));
        PG_V3 c = pg_v3_add(C.eye, pg_v3_scale(dir, 42.0f * U));
        for (int k = 0; k < 4; k++) {
            PG_V3 o = pg_v3_add(c, pg_v3((float)(k - 1.5f) * sz[i] * 0.5f * U * cosf(a), (float)((k & 1) ? 0.5f : 0.0f) * U, (float)(k - 1.5f) * sz[i] * 0.5f * U * sinf(a)));
            pg3d_sprite(g, o, sz[i] * U * (k == 1 || k == 2 ? 1.3f : 0.95f), sz[i] * U * 0.55f, 0, pg_rgba(255, 255, 255, 215), PG3D_BG | PG3D_NOFOG);
        }
    }
    /* sun glow */
    PG_V3 sd = pg_v3(0.55f, 0.28f, -0.78f);
    pg3d_sprite(g, pg_v3_add(C.eye, pg_v3_scale(pg_v3_norm(sd), 45.0f * U)), 14 * U, 14 * U, 0, pg_rgba(255, 244, 200, 255), PG3D_BG | PG3D_NOFOG | PG3D_ADDITIVE);
}

static void draw_ground(float U)
{
    int L = 0;
    while (L < 8 && 1.25f * (float)(1 << L) < 1.2f * U) L++;
    float cs = 1.25f * (float)(1 << L);
    int N = (int)ceilf(40.0f * U / cs) + 2; N = (N + 1) & ~1; if (N > 40) N = 40; if (N < 8) N = 8;
    int ix, iz;
    /* centre the block on a point between eye and ball so the far side is covered */
    float bx = (C.eye.x + B.x) * 0.5f, bz = (C.eye.z + B.z) * 0.5f;
    ix = (int)floorf(bx / cs); iz = (int)floorf(bz / cs);
    float fl = sqrtf(C.fwd.x * C.fwd.x + C.fwd.z * C.fwd.z); if (fl < 1e-4f) fl = 1;
    float fx = C.fwd.x / fl, fz = C.fwd.z / fl;
    for (int j = -N / 2; j < N / 2; j++)
        for (int i = -N / 2; i < N / 2; i++) {
            int a = ix + i, b = iz + j;
            float cx = ((float)a + 0.5f) * cs, cz = ((float)b + 0.5f) * cs;
            float rx = cx - C.eye.x, rz = cz - C.eye.z;
            float depth = rx * fx + rz * fz, lat = rx * (-fz) + rz * fx;
            if (depth + cs * 0.75f < 3.2f * U || fabsf(lat) > (depth + cs) * 1.15f + cs) continue;      /* cells nearer than the lowest visible ray are never seen */
            float m = fmaxf(fabsf(cx), fabsf(cz));
            if (m > WORLD_HALF + 500) continue;
            int z = m < 40 ? 0 : m < 120 ? 1 : m < 320 ? 2 : m < 720 ? 3 : 4;
            uint32_t h = ((uint32_t)a * 73856093u) ^ ((uint32_t)b * 19349663u) ^ ((uint32_t)L * 83492791u);
            h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
            float br = 0.86f + 0.14f * (float)(h & 255) / 255.0f, bg = clampf(br + 0.02f * (float)((h >> 8) & 3) - 0.02f, 0, 1);
            PG_Color tint = pg_rgb((uint8_t)(255 * br), (uint8_t)(255 * bg), (uint8_t)(255 * br));
            float x0 = (float)a * cs, z0 = (float)b * cs;
            float dcx = cx - C.eye.x, dcz = cz - C.eye.z, dc = sqrtf(dcx * dcx + dcz * dcz + C.eye.y * C.eye.y);
            int n = dc < 5.0f * cs ? 4 : dc < 9.0f * cs ? 2 : 1;          /* affine texturing warps big quads near the camera: subdivide those */
            PG_Vertex g[5][5];
            bool any = false;
            for (int j2 = 0; j2 <= n; j2++)
                for (int i2 = 0; i2 <= n; i2++) {
                    float fx = (float)i2 / (float)n, fz = (float)j2 / (float)n, vx = x0 + cs * fx, vz = z0 + cs * fz;
                    float al = haze_alpha(haze_dist(vx, vz, U), U);
                    if (al > 0.02f) any = true;
                    g[j2][i2] = (PG_Vertex){ vx, 0, vz, 0, 1, 0, fx, fz, pg_rgba(tint.r, tint.g, tint.b, (uint8_t)(255.0f * al)) };
                }
            if (!any) continue;
            for (int j2 = 0; j2 < n; j2++)
                for (int i2 = 0; i2 < n; i2++) {
                    pg3d_tri(g_ground[z], &g[j2][i2], &g[j2 + 1][i2], &g[j2 + 1][i2 + 1], PG3D_BG | PG3D_TWOSIDED);
                    pg3d_tri(g_ground[z], &g[j2][i2], &g[j2 + 1][i2 + 1], &g[j2][i2 + 1], PG3D_BG | PG3D_TWOSIDED);
                }
        }
}

static void draw_hills_ring(float U, float fog_end)
{
    for (int i = 0; i < 20; i++) {
        float a = (float)i * PG_TAU / 20.0f + 0.3f, d = fog_end * (1.0f + 0.05f * (float)(i % 3));
        float fl = sqrtf(C.fwd.x * C.fwd.x + C.fwd.z * C.fwd.z);
        if (fl > 1e-4f && (cosf(a) * C.fwd.x + sinf(a) * C.fwd.z) / fl < 0.35f) continue;     /* only hills in front: no clipping slivers */
        float ry = U * (0.8f + 0.45f * (float)((i * 7) % 4)), r = ry * (4.5f + 1.0f * (float)(i % 2));
        PG_M4 m = pg_m4_identity();
        m.m[0] = r; m.m[5] = ry; m.m[10] = r; m.m[12] = C.eye.x + cosf(a) * d; m.m[13] = 0; m.m[14] = C.eye.z + sinf(a) * d;
        pg3d_mesh(g_mesh_hill, g_sheet[2], &m, pg_rgb(190, 220, 236), PG3D_BG);
    }
}

/* things between the camera and the ball fade out, so the ball is never lost behind a lamp or a chair */
static PG_V3 occ_eye, occ_dir; static float occ_len;
static void occ_setup(void)
{
    occ_eye = C.eye;
    PG_V3 eb = pg_v3_sub(pg_v3(B.x, B.R, B.z), C.eye);
    occ_len = sqrtf(pg_v3_dot(eb, eb));
    occ_dir = occ_len > 1e-4f ? pg_v3_scale(eb, 1.0f / occ_len) : pg_v3(0, 0, -1);
}
static float occ_alpha(float x, float y, float z, float s)
{
    PG_V3 d = pg_v3(x - occ_eye.x, y - occ_eye.y, z - occ_eye.z);
    float t = pg_v3_dot(d, occ_dir);
    if (t <= 0 || t > occ_len - B.R * 0.6f) return 1.0f;
    PG_V3 q = pg_v3_sub(d, pg_v3_scale(occ_dir, t));
    float perp = sqrtf(pg_v3_dot(q, q)), lim = s * 0.9f + B.R * 0.9f;
    return perp >= lim ? 1.0f : 0.3f + 0.7f * clampf((perp - lim * 0.7f) / (lim * 0.3f), 0, 1);
}

#define MAXCAND 9000
typedef struct { int idx; float px; } Cand;
static Cand cands[MAXCAND];

static int draw_world(float U, float fog_end)
{
    int ncand = 0;
    float rad = fog_end + 8.0f * U + 40.0f; (void)U;
    float tiny = 0.02f * B.R;
    int cx0 = world_cell_of(C.eye.x - rad), cx1 = world_cell_of(C.eye.x + rad), cz0 = world_cell_of(C.eye.z - rad), cz1 = world_cell_of(C.eye.z + rad);
    float focal = C.focal;
    for (int cz = cz0; cz <= cz1; cz++)
        for (int cx = cx0; cx <= cx1; cx++) {
            int n; const uint16_t *ids = world_cell(cx, cz, &n);
            for (int k = 0; k < n && ncand < MAXCAND; k++) {
                const Obj *o = &g_objs[ids[k]];
                if (!o->alive || o->s < tiny) continue;
                const TypeInfo *ti = &g_types[o->type];
                if (ti->zone < 0 && (B.lift > 2.0f || pg_v3_dot(pg_v3(o->x - C.eye.x, 0, o->z - C.eye.z), C.fwd) < 0.25f * o->s)) continue;
                float oy = ti->halfh * o->s;
                PG_V3 rel = pg_v3(o->x - C.eye.x, oy - C.eye.y, o->z - C.eye.z);
                float depth = pg_v3_dot(rel, C.fwd), s = o->s;
                if (depth < -s) continue;
                float dist = sqrtf(pg_v3_dot(rel, rel));
                if (dist - s > fog_end) continue;
                float lat = pg_v3_dot(rel, C.right);
                if (fabsf(lat) > depth * 0.95f + s * 1.6f) continue;
                float px = s * focal / (dist > s ? dist : s);
                if (px < tri_t1) continue;
                cands[ncand].idx = (int)ids[k]; cands[ncand].px = px; ncand++;
            }
        }
    for (int i = 0; i < g_nmovers && ncand < MAXCAND; i++) {          /* animals and loose things join the same list */
        const Mover *m = &g_movers[i];
        if (!m->alive) continue;
        const TypeInfo *ti = &g_types[m->type];
        float s = m->s, oy = m->kind == MV_LOOSE ? m->y : ti->halfh * s;
        PG_V3 rel = pg_v3(m->x - C.eye.x, oy - C.eye.y, m->z - C.eye.z);
        float depth = pg_v3_dot(rel, C.fwd);
        if (depth < -s) continue;
        float dist = sqrtf(pg_v3_dot(rel, rel));
        if (dist - s > fog_end || fabsf(pg_v3_dot(rel, C.right)) > depth * 0.95f + s * 1.6f) continue;
        float px = s * focal / (dist > s ? dist : s);
        if (px < tri_t1) continue;
        cands[ncand].idx = -1 - i; cands[ncand].px = px * 1.5f; ncand++;     /* a little priority: they are alive */
    }
    int used = 0;                 /* estimated visible triangles (back faces are culled by the SDK, so scale) */
    int glows = 0;
    PG_Tex glow = pg3d_builtin(PG3D_TEX_GLOW);
    float pulse = 0.5f + 0.5f * sinf(pg_time() * 5.0f);
    /* nearest / biggest first: counting sort by log2 of the apparent size */
    static int bucket[MAXCAND], order[MAXCAND];
    int cnt[33] = { 0 };
    for (int c = 0; c < ncand; c++) { int q = (int)(log2f(cands[c].px) * 2.0f); q = q < 0 ? 0 : q > 31 ? 31 : q; bucket[c] = 31 - q; cnt[bucket[c] + 1]++; }
    for (int i = 0; i < 32; i++) cnt[i + 1] += cnt[i];
    for (int c = 0; c < ncand; c++) order[cnt[bucket[c]]++] = c;
    for (int oi = 0; oi < ncand; oi++) {
            int c = order[oi];
            if (cands[c].idx < 0) {
                const Mover *m = &g_movers[-1 - cands[c].idx];
                const TypeInfo *ti = &g_types[m->type];
                float s = m->s, oy = m->kind == MV_LOOSE ? m->y : ti->halfh * s, px = cands[c].px / 1.5f;
                float hz = haze_alpha(haze_dist(m->x, m->z, U) - s * 0.5f, U);
                if (hz < 0.04f) continue;
                if (state == ST_PLAY) hz *= occ_alpha(m->x, oy, m->z, s);
                int lod = px >= tri_t0 ? 0 : 1, tr = lod == 0 ? ti->tris[m->var] : ti->lodtris[m->var];
                if (used + tr > (int)tri_cap) { if (lod == 0 && used + 12 <= (int)tri_cap) { lod = 1; tr = 12; } else continue; }
                used += tr;
                PG_M4 M;
                if (m->kind == MV_LOOSE) M = m4_from(m->m, s, pg_v3(m->x, oy, m->z));
                else {
                    float walk = clampf(m->spd / (0.3f * s + 0.1f), 0, 1);
                    float bob = fabsf(sinf(m->gait)) * 0.09f * s * walk, yaw = m->yaw + 0.12f * sinf(m->gait) * walk;     /* waddle */
                    M = m4_yaw(cosf(yaw), sinf(yaw), s, m->x, oy + bob, m->z);
                }
                pg3d_mesh(lod == 0 ? ti->mesh[m->var] : ti->lod[m->var], g_sheet[ti->sheet], &M, hz > 0.98f ? WHITE : pg_rgba(255, 255, 255, (uint8_t)(255.0f * hz)), 0);
                if (px >= 7) pg3d_blob_shadow(m->x, 0.02f, m->z, ti->foot * s * 1.25f + 0.15f * s, (px > 40 ? 0.45f : 0.35f) * hz);
                if (state == ST_PLAY && s <= PICK_RATIO * B.R && glows < 40 && px > 5) {
                    float dx = m->x - B.x, dz = m->z - B.z;
                    if (dx * dx + dz * dz < 64.0f * B.R * B.R) {
                        glows++;
                        float gs = fmaxf(s * 2.2f, 0.18f * U) * (0.9f + 0.25f * pulse);
                        pg3d_sprite(glow, pg_v3(m->x, oy * 0.35f + 0.02f, m->z), gs, gs, 0, pg_rgba(255, 228, 110, (uint8_t)(70 + 60 * pulse)), PG3D_ADDITIVE | PG3D_NOFOG);
                    }
                }
                continue;
            }
            bool big = cands[c].px >= tri_t0;
            const Obj *o = &g_objs[cands[c].idx];
            const TypeInfo *ti = &g_types[o->type];
            int lod = big ? 0 : 1, tr = lod == 0 ? ti->tris[o->var] : ti->lodtris[o->var];
            if (used + tr > (int)tri_cap) { if (lod == 0 && used + 12 <= (int)tri_cap) { lod = 1; tr = 12; } else continue; }
            used += tr;
            float oy = ti->halfh * o->s;
            PG_M4 m = m4_yaw(o->cs, o->sn, o->s, o->x, oy, o->z);
            PG_Mesh *mesh = lod == 0 ? ti->mesh[o->var] : ti->lod[o->var];
            float hz = haze_alpha(haze_dist(o->x, o->z, U) - o->s * 0.5f, U);
            if (hz < 0.04f) continue;
            if (state == ST_PLAY) hz *= occ_alpha(o->x, oy, o->z, o->s);
            pg3d_mesh(mesh, g_sheet[ti->sheet], &m, hz > 0.98f ? WHITE : pg_rgba(255, 255, 255, (uint8_t)(255.0f * hz)), 0);
            if (cands[c].px >= 7) {
                float fr = ti->foot * o->s;
                if (ti->zone >= 0) pg3d_blob_shadow(o->x, 0.02f, o->z, fr * 1.25f + 0.15f * o->s, (cands[c].px > 40 ? 0.45f : 0.35f) * hz);
            }
            if (ti->zone >= 0 && state == ST_PLAY && o->s <= PICK_RATIO * B.R && glows < 40) {
                float dx = o->x - B.x, dz = o->z - B.z;
                if (dx * dx + dz * dz < 64.0f * B.R * B.R && cands[c].px > 5) {
                    glows++;
                    float gs = fmaxf(o->s * 2.2f, 0.18f * U) * (0.9f + 0.25f * pulse);
                    pg3d_sprite(glow, pg_v3(o->x, oy * 0.35f + 0.02f, o->z), gs, gs, 0, pg_rgba(255, 228, 110, (uint8_t)(70 + 60 * pulse)), PG3D_ADDITIVE | PG3D_NOFOG);
                }
            }
    }
    return used;
}

static void draw_ball(float U)
{
    float Rc0 = core_r();
    float y = Rc0 + B.R * (0.12f * B.hop + 0.018f * sinf(pg_time() * 2.4f)) + B.lump + B.lift * B.R * 0.85f;
    PG_V3 pos = pg_v3(B.x, y, B.z);
    float Rc = Rc0 * (1.0f + 0.10f * B.hop);
    /* squash along the bump normal, volume preserving */
    float q = B.sq, nx = B.sqx, nz = B.sqz;
    float sw[9] = { 1 + q * 0.5f - 1.5f * q * nx * nx, 0, -1.5f * q * nx * nz, 0, 1 + q * 0.5f, 0, -1.5f * q * nx * nz, 0, 1 + q * 0.5f - 1.5f * q * nz * nz };
    float A[9];
    m3_mul(A, sw, B.rot);
    PG_M4 m = m4_from(A, Rc, pos);
    if (goal >= 1) pg3d_mesh(g_mesh_ball_lo, g_tex_junk, &m, pg_rgb(214, 206, 200), 0);  /* covered: coarser and darker, gaps read as depth */
    else pg3d_mesh(g_mesh_ball, g_tex_ball, &m, WHITE, 0);
    pg3d_shine(pos, Rc, 0.35f);
    if (state == ST_PLAY || B.lift < 1) pg3d_blob_shadow(B.x, 0.02f, B.z, B.R * 1.35f, 0.55f);

    /* stuck things: recent ones first so they always get triangles; buried ones are skipped. They simplify as the run goes
     * on: a new pickup shows its full mesh for 3 s, then the coarse version, and a box once it has sunk into the clump; the
     * clump's allowance also shrinks with every goal, so the ball costs less the bigger it gets. Full models may use 40% of
     * it and coarse ones up to 80%; the rest go in as boxes, so a big clump still shows a lot of things (whole buildings at
     * the end) instead of a few detailed ones on a bare core. */
    int budget = 7000 - 250 * goal, used = 0;
    clump_full = clump_n = 0;
    float t = pg_time();
    PG_V3 tcam = pg_v3_norm(pg_v3_sub(C.eye, pos));
    for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < att_n; i++) {
        const Att *a = &att[i];
        if ((a->age < 3.0f) != (pass == 0) || att_buried(a) < -0.02f * B.R) continue;
        const TypeInfo *ti = &g_types[a->type];
        PG_V3 wl = m3_apply(B.rot, a->p), wp = pg_v3_add(pos, wl);
        if (a->s < 0.25f * B.R && pg_v3_dot(wl, tcam) < -0.35f * sqrtf(pg_v3_dot(wl, wl))) continue;    /* hidden behind the core */
        float pop = 1.0f + 0.35f * clampf(1.0f - a->age / 0.25f, 0, 1);
        float rw[9];
        m3_mul(rw, B.rot, a->m);
        if (a->anim) {                                         /* animals keep wriggling on the ball */
            float wg[9], tmp[9];
            m3_axis(wg, 0, 0, 1, 0.3f * sinf(t * 6.5f + a->wig));
            m3_mul(tmp, rw, wg); memcpy(rw, tmp, sizeof tmp);
        }
        PG_V3 d = pg_v3_sub(wp, C.eye);
        float dist = sqrtf(pg_v3_dot(d, d)), px = a->s * C.focal / (dist > a->s ? dist : a->s);
        if (px < 2.5f) continue;
        bool sunk = att_buried(a) < 0.3f * a->s;
        int lod = sunk || px < 6.0f ? 2 : ((a->age < 3.0f && px >= 8.0f) || px >= 110.0f) ? 0 : 1;    /* 0 full, 1 coarse, 2 box */
        const int tri_of[3] = { ti->tris[a->var], ti->midtris[a->var], 12 };
        const int cap_of[3] = { budget * 2 / 5, budget * 4 / 5, budget };
        while (lod < 2 && used + tri_of[lod] > cap_of[lod]) lod++;                                   /* over its share: simpler */
        if (used + tri_of[lod] > budget) continue;
        used += tri_of[lod];
        PG_M4 pm = m4_from(rw, a->s * pop, wp);
        PG_Mesh *mesh = lod == 0 ? ti->mesh[a->var] : lod == 1 ? ti->mid[a->var] : ti->lod[a->var];
        pg3d_mesh(mesh, g_sheet[ti->sheet], &pm, WHITE, 0);
        clump_full += lod == 0; clump_n++;
    }
    clump_tris = used;
    /* glints and pickup flashes ride on the ball */
    PG_Tex glow = pg3d_builtin(PG3D_TEX_GLOW), star = pg3d_builtin(PG3D_TEX_STAR);
    for (int i = 0; i < MAXGL; i++) {
        const Glint *g = &glints[i];
        if (g->life <= 0) continue;
        PG_V3 wp = pg_v3_add(pos, m3_apply(B.rot, g->lp));
        float k = 1.0f - g->life / g->life0;
        if (g->kind == GL_FLASH) {
            float sz = g->size * (0.5f + 0.8f * k), al = 1.0f - k;
            pg3d_sprite(star, wp, sz, sz, k * 1.5f, pg_rgba(255, 214, 70, (uint8_t)(255 * al)), PG3D_ADDITIVE | PG3D_NOFOG);
            pg3d_sprite(glow, wp, sz * 1.2f, sz * 1.2f, 0, pg_rgba(255, 240, 160, (uint8_t)(110 * al)), PG3D_ADDITIVE | PG3D_NOFOG);
        } else {
            float env = sinf(PG_PI * k), sz = g->size * (0.4f + 0.6f * env);
            PG_Color c = pg_rgba(255, 255, 255, (uint8_t)(230 * env));
            pg3d_sprite(glow, wp, sz * 1.7f, sz * 0.16f, 0, c, PG3D_ADDITIVE | PG3D_NOFOG);
            pg3d_sprite(glow, wp, sz * 0.16f, sz * 1.7f, 0, c, PG3D_ADDITIVE | PG3D_NOFOG);
            pg3d_sprite(glow, wp, sz * 0.5f, sz * 0.5f, 0, pg_alpha(c, 0.8f), PG3D_ADDITIVE | PG3D_NOFOG);
        }
    }
    (void)U;
    if (state == ST_FINALE && fin_t > 0.8f) {                  /* planet ring and a small moon */
        float k = clampf((fin_t - 0.8f) / 1.5f, 0, 1);
        float rr[9], tl[9], o[9];
        m3_axis(rr, 0, 1, 0, fin_t * 0.7f); m3_axis(tl, 0, 0, 1, 0.38f); m3_mul(o, tl, rr);
        PG_M4 rm = m4_from(o, B.R * 1.95f * k, pos);
        rm.m[5] *= 0.55f;
        pg3d_mesh(g_mesh_torus_ring, g_tex_ring, &rm, WHITE, PG3D_TWOSIDED);
        float ma = fin_t * 1.3f;
        PG_V3 mp = pg_v3_add(pos, pg_v3(cosf(ma) * B.R * 2.8f * k, sinf(ma * 0.7f) * B.R * 0.6f, sinf(ma) * B.R * 2.8f * k));
        float mi[9]; m3_ident(mi);
        PG_M4 mm = m4_from(mi, B.R * 0.22f * k, mp);
        pg3d_mesh(g_mesh_ball, g_tex_ball, &mm, WHITE, 0);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pos, B.R * 5.0f * k, B.R * 5.0f * k, 0, pg_rgba(255, 230, 160, 90), PG3D_ADDITIVE | PG3D_NOFOG);
    }
}

static void draw_particles(void)
{
    PG_Tex star = pg3d_builtin(PG3D_TEX_STAR), glow = pg3d_builtin(PG3D_TEX_GLOW);
    for (int i = 0; i < MAXPART; i++) {
        const Part *p = &parts[i];
        if (p->life <= 0) continue;
        float t = p->life / p->life0;
        switch (p->kind) {
        case K_STAR: case K_CONF: {
            float k = t > 0.3f ? 1.0f : t / 0.3f;
            pg3d_sprite(star, p->p, p->size * k, p->size * k, p->spin, p->c, PG3D_NOFOG);
            if (p->kind == K_STAR) pg3d_sprite(glow, p->p, p->size * 2.2f * k, p->size * 2.2f * k, 0, pg_alpha(p->c, 0.5f), PG3D_ADDITIVE | PG3D_NOFOG);
            break; }
        case K_DUST: {
            PG_Color c = p->c; c.a = (uint8_t)(c.a * t);
            float s = p->size * (1.4f - 0.6f * t);
            pg3d_sprite(glow, p->p, s * 1.3f, s * 1.3f, 0, c, PG3D_NOFOG);
            break; }
        default: {
            float s = p->size * (1.0f + 1.6f * (1.0f - t));
            PG_Color c = p->c; c.a = (uint8_t)(c.a * t);
            pg3d_sprite(glow, p->p, s, s, 0, c, PG3D_ADDITIVE | PG3D_NOFOG);
            break; }
        }
    }
}

static void draw_cue(float U)
{
    if (state != ST_PLAY || idle_t < 2.5f) return;
    float t = pg_time(), k = clampf((idle_t - 2.5f) * 1.2f, 0, 1);
    PG_Tex ar = g_tex_arrow;
    float fx = -sinf(cam_yaw), fz = -cosf(cam_yaw);
    for (int i = 0; i < 3; i++) {
        float ph = fmodf(t * 1.3f - (float)i * 0.28f, 1.0f); if (ph < 0) ph += 1;
        float dist = B.R * (2.2f + 1.6f * (float)i + 0.35f * sinf(t * 3.0f));
        PG_V3 p = pg_v3(B.x + fx * dist, B.R * 1.9f + 0.25f * B.R * sinf(t * 3.0f + (float)i), B.z + fz * dist);
        pg3d_sprite(ar, p, 0.9f * B.R, 0.9f * B.R, 0, pg_rgba(255, 238, 150, (uint8_t)(220 * k * (1.0f - 0.25f * (float)i))), PG3D_NOFOG);
    }
    (void)U;
}

static void arc(SDL_Renderer *r, float cx, float cy, float rad, float a0, float a1, float th, PG_Color c)
{
    int n = (int)(fabsf(a1 - a0) / 0.1f) + 1;
    float px = cx + rad * cosf(a0), py = cy + rad * sinf(a0);
    for (int i = 1; i <= n; i++) {
        float a = a0 + (a1 - a0) * (float)i / (float)n, x = cx + rad * cosf(a), y = cy + rad * sinf(a);
        pg_line(r, px, py, x, y, th, c);
        px = x; py = y;
    }
}
static void icon_draw(SDL_Renderer *r, int idx, float cx, float cy, float size, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca)
{
    SDL_Texture *t = art_icon(idx);
    if (!t) return;
    SDL_SetTextureColorMod(t, cr, cg, cb); SDL_SetTextureAlphaMod(t, ca);
    SDL_FRect d = { cx - size * 0.5f, cy - size * 0.5f, size, size };
    SDL_RenderCopyF(r, t, NULL, &d);
}

static void draw_hud(SDL_Renderer *r)
{
    float t = pg_time();
    float rx = 78, ry = 460, rr = 50;
    /* meter ring with the next goal's picture */
    pg_disc(r, rx, ry, rr + 8, pg_rgba(16, 20, 44, 170));
    pg_ring(r, rx, ry, rr, 7, pg_rgba(255, 255, 255, 50));
    float prev = goal > 0 ? GOAL_R[goal - 1] : 1.0f, next = goal < GOALS ? GOAL_R[goal] : FINAL_R;
    float p = clampf((B.R - prev) / (next - prev), 0, 1);
    if (p > 0.01f) arc(r, rx, ry, rr, -PG_PI * 0.5f, -PG_PI * 0.5f + PG_TAU * p, 7, pg_rgb(255, 205, 60));
    float pop = 1.0f + 0.35f * goal_pop;
    int ic = goal < GOALS ? goal : GOALS - 1;
    icon_draw(r, ic, rx, ry, 56 * pop, 255, 255, 255, 255);
    if (goal_pop > 0.05f) pg_glow(r, rx, ry, 70 + 40 * goal_pop, pg_rgba(255, 220, 120, (uint8_t)(120 * goal_pop)));
    /* the ladder of pictures: what has been unlocked so far */
    pg_rect(r, 30, 253, 40, 286, 0, pg_rgba(16, 20, 44, 120));
    for (int i = 0; i < GOALS; i++) {
        float x = 30, y = 372 - 34.0f * (float)i;
        if (i < goal) icon_draw(r, i, x, y, 30, 255, 255, 255, 255);
        else if (i == goal && state == ST_PLAY) { float k = 0.5f + 0.5f * sinf(t * 4.0f); icon_draw(r, i, x, y, 30 + 4 * k, 200, 200, 220, 200); pg_ring(r, x, y, 17, 2, pg_rgba(255, 220, 100, (uint8_t)(120 + 100 * k))); }
        else icon_draw(r, i, x, y, 28, 70, 74, 100, 150);
    }
    /* restart button */
    bool down = false;
    const PG_Touch *tt = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) if (ign[i] && tt[i].state != PG_TOUCH_NONE) down = true;
    pg_disc(r, BTN_X, BTN_Y, BTN_R + 6, pg_rgba(16, 20, 44, 190));
    pg_disc(r, BTN_X, BTN_Y, BTN_R, down ? pg_rgb(255, 170, 60) : pg_rgb(54, 110, 220));
    pg_ring(r, BTN_X, BTN_Y, BTN_R - 2, 3, pg_rgba(255, 255, 255, 120));
    icon_draw(r, 8, BTN_X, BTN_Y, 66, 255, 255, 255, 255);
    if (fade > 0.001f) pg_rect(r, PG_W * 0.5f, PG_H * 0.5f, PG_W + 4, PG_H + 4, 0, pg_rgba(12, 16, 40, (uint8_t)(255 * fade)));
}

static void render(SDL_Renderer *r)
{
    float U = cam_unit();
    float fog_end = 27.0f * U;
    PG_Camera cam = { C.eye, C.target, pg_v3(0, 1, 0), 50.0f, 0.1f * U, 70.0f * U };
    draw_sky(r);
    pg3d_light(pg_v3(0.5f, 0.85f, 0.4f), pg_rgb(165, 150, 125), pg_rgb(125, 135, 165), pg_rgb(96, 88, 84));
    pg3d_fog(FOG, 1.0f, 0.0f);          /* vertex fog can only darken a textured surface: haze is done with alpha instead */
    pg3d_begin(&cam);
    draw_clouds(U);
    draw_ground(U);
    if (B.lift < 2.0f) draw_hills_ring(U, fog_end);
    occ_setup();
    int used = draw_world(U, fog_end);
    draw_ball(U);
    draw_cue(U);
    draw_particles();
    pg3d_end(r);
    /* adapt level of detail to the triangle budget (feedback from last frame's real count) */
    int tr = pg3d_last_tris();
    float fm = pg_frame_ms();                                  /* the game's own CPU per frame (headless: without the software rasteriser) */
    if (fm > 11.0f) tri_goal *= 0.99f; else if (fm < 9.0f) tri_goal *= 1.003f;
    tri_goal = clampf(tri_goal, 6000.0f, TRI_GOAL);
    if (tr > tri_goal * 1.1f) tri_cap *= 0.8f; else if (tr > tri_goal) tri_cap *= 0.97f; else if (tr < tri_goal * 0.88f) tri_cap *= 1.02f;
    tri_cap = clampf(tri_cap, 3000.0f, 40000.0f);
    last_cpu_budget = (float)used;
    draw_hud(r);
}

static int init(SDL_Renderer *r)
{
    art_init(r);
    snd_init();
    dbg_bot = getenv("ROLLUP_BOT") != NULL;
    pg_pad_pointer(true);
    new_run();
    return 0;
}

static void shutdown(void) { art_shutdown(); }

static const PG_Game game = { "roll-up", "Roll Up", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
