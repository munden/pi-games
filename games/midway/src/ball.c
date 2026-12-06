/* ball.c - the thrown play balls: solving a throw onto the picture, flying it, bouncing it off the shell,
 * and the intersection helpers that booths use (mw_ball_vs_*, mw_ray_*). */
#include "core.h"
#include <string.h>

#define SUBSTEPS 4

typedef struct { float t_first, leave, r0; PG_V3 w; bool rest; } Ext;
static MwBall g_b[MW_MAX_BALLS];
static Ext    g_e[MW_MAX_BALLS];
static uint32_t g_serial;

MwBall *mw_balls(void) { return g_b; }

/* ================================================================== intersections */
bool mw_ray_sphere(PG_V3 ro, PG_V3 rd, PG_V3 c, float r, float *t)
{
    PG_V3 oc = pg_v3_sub(ro, c);
    float b = pg_v3_dot(oc, rd), cc = pg_v3_dot(oc, oc) - r * r, disc = b * b - cc;
    if (disc < 0) return false;
    float s = sqrtf(disc), t0 = -b - s, t1 = -b + s, tt = t0 >= 0 ? t0 : t1;
    if (tt < 0) return false;
    if (t) *t = tt;
    return true;
}

bool mw_ray_box(PG_V3 ro, PG_V3 rd, PG_V3 lo, PG_V3 hi, float *t)
{
    float tmin = 0, tmax = 1e30f;
    const float o[3] = { ro.x, ro.y, ro.z }, d[3] = { rd.x, rd.y, rd.z }, l[3] = { lo.x, lo.y, lo.z }, h[3] = { hi.x, hi.y, hi.z };
    for (int i = 0; i < 3; i++) {
        if (fabsf(d[i]) < 1e-8f) { if (o[i] < l[i] || o[i] > h[i]) return false; continue; }
        float t0 = (l[i] - o[i]) / d[i], t1 = (h[i] - o[i]) / d[i];
        if (t0 > t1) { float s = t0; t0 = t1; t1 = s; }
        if (t0 > tmin) tmin = t0;
        if (t1 < tmax) tmax = t1;
        if (tmin > tmax) return false;
    }
    if (t) *t = tmin;
    return true;
}

bool mw_ray_plane_y(PG_V3 ro, PG_V3 rd, float y, float *t)
{
    if (fabsf(rd.y) < 1e-7f) return false;
    float tt = (y - ro.y) / rd.y;
    if (tt < 0) return false;
    if (t) *t = tt;
    return true;
}

bool mw_ray_plane_z(PG_V3 ro, PG_V3 rd, float z, float *t)
{
    if (fabsf(rd.z) < 1e-7f) return false;
    float tt = (z - ro.z) / rd.z;
    if (tt < 0) return false;
    if (t) *t = tt;
    return true;
}

static void bounce_out(MwBall *b, PG_V3 n, float rest, PG_V3 *impulse, bool *approaching)
{
    float vn = pg_v3_dot(b->v, n);
    PG_V3 dv = pg_v3(0, 0, 0);
    *approaching = vn < 0;
    if (vn < 0) { dv = pg_v3_scale(n, -(1.0f + rest) * vn); b->v = pg_v3_add(b->v, dv); b->hits++; }
    if (impulse) *impulse = dv;
}

bool mw_ball_vs_sphere(MwBall *b, PG_V3 c, float r, float restitution, PG_V3 *impulse)
{
    if (impulse) *impulse = pg_v3(0, 0, 0);
    PG_V3 d = pg_v3_sub(b->p, c);
    float R = r + b->r, d2 = pg_v3_dot(d, d);
    if (d2 >= R * R) return false;
    float dist = sqrtf(d2);
    PG_V3 n = dist > 1e-4f ? pg_v3_scale(d, 1.0f / dist) : pg_v3(0, 1, 0);
    b->p = pg_v3_add(c, pg_v3_scale(n, R));
    bool app;
    bounce_out(b, n, restitution, impulse, &app);
    return app;
}

bool mw_ball_vs_box(MwBall *b, PG_V3 lo, PG_V3 hi, float restitution, PG_V3 *impulse)
{
    if (impulse) *impulse = pg_v3(0, 0, 0);
    PG_V3 q = pg_v3(fminf(fmaxf(b->p.x, lo.x), hi.x), fminf(fmaxf(b->p.y, lo.y), hi.y), fminf(fmaxf(b->p.z, lo.z), hi.z));
    PG_V3 d = pg_v3_sub(b->p, q);
    float d2 = pg_v3_dot(d, d);
    if (d2 > b->r * b->r) return false;
    PG_V3 n; float pen;
    if (d2 > 1e-8f) { float dist = sqrtf(d2); n = pg_v3_scale(d, 1.0f / dist); pen = b->r - dist; }
    else {                                                                  /* centre inside the box: leave by the nearest face */
        float f[6] = { b->p.x - lo.x, hi.x - b->p.x, b->p.y - lo.y, hi.y - b->p.y, b->p.z - lo.z, hi.z - b->p.z };
        int k = 0;
        for (int i = 1; i < 6; i++) if (f[i] < f[k]) k = i;
        static const PG_V3 dirs[6] = { { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } };
        n = dirs[k]; pen = f[k] + b->r;
    }
    b->p = pg_v3_add(b->p, pg_v3_scale(n, pen));
    bool app;
    bounce_out(b, n, restitution, impulse, &app);
    return app;
}

/* ================================================================== throw solving */
void mwi_arc(PG_V3 p0, PG_V3 target, PG_V3 *v, float *T)
{
    PG_V3 d = pg_v3_sub(target, p0);
    float t = pg_v3_len(d) / 950.0f;
    t = t < 0.25f ? 0.25f : t > 0.6f ? 0.6f : t;
    *v = pg_v3(d.x / t, d.y / t - 0.5f * MW_GRAVITY * t, d.z / t);
    *T = t;
}
PG_V3 mwi_arc_at(PG_V3 p0, PG_V3 v, float t) { return pg_v3(p0.x + v.x * t, p0.y + v.y * t + 0.5f * MW_GRAVITY * t * t, p0.z + v.z * t); }

/* First thing the ray meets inside the booth: counter top, floor, side walls, ceiling, back wall.  Throws that go
 * through the posts, over the awning or into the counter front are nudged onto the nearest sensible surface so
 * that a ball never just vanishes. */
PG_V3 mwi_shell_target(PG_V3 ro, PG_V3 rd)
{
    const float r = MW_BALL_R;
    if (rd.z > -1e-4f) return pg_v3(0, 150, MW_BACK_Z + r);
    float t0 = (0.0f - ro.z) / rd.z;
    PG_V3 q = pg_v3_add(ro, pg_v3_scale(rd, t0));
    if (fabsf(q.x) > MW_HALF_W - 6) { float s = q.x < 0 ? -1.0f : 1.0f; return pg_v3(s * (MW_HALF_W - r), fminf(fmaxf(q.y, 50), 220), -150); }
    if (q.y > MW_CEIL_Y - 6)        return pg_v3(q.x, MW_CEIL_Y - r, -60);
    if (q.y < MW_COUNTER_Y)         return pg_v3(q.x, MW_COUNTER_Y + r, -MW_COUNTER_D * 0.5f);
    float best = 1e30f; PG_V3 n = pg_v3(0, 0, 1);
    float t;
    if (rd.z < 0 && (t = (MW_BACK_Z - q.z) / rd.z) >= 0 && t < best) { best = t; n = pg_v3(0, 0, 1); }
    if (rd.y > 1e-6f && (t = (MW_CEIL_Y - q.y) / rd.y) >= 0 && t < best) { best = t; n = pg_v3(0, -1, 0); }
    if (rd.y < -1e-6f) {
        t = (MW_COUNTER_Y - q.y) / rd.y;
        float zz = q.z + rd.z * t;
        if (t >= 0 && zz >= -MW_COUNTER_D && t < best) { best = t; n = pg_v3(0, 1, 0); }
        t = (0.0f - q.y) / rd.y;
        if (t >= 0 && t < best) { best = t; n = pg_v3(0, 1, 0); }
    }
    if (rd.x > 1e-6f && (t = (MW_HALF_W - q.x) / rd.x) >= 0 && t < best) { best = t; n = pg_v3(-1, 0, 0); }
    if (rd.x < -1e-6f && (t = (-MW_HALF_W - q.x) / rd.x) >= 0 && t < best) { best = t; n = pg_v3(1, 0, 0); }
    PG_V3 h = pg_v3_add(q, pg_v3_scale(rd, best));
    return pg_v3_add(h, pg_v3_scale(n, r * 0.9f));
}

void mwi_balls_clear(void) { memset(g_b, 0, sizeof g_b); memset(g_e, 0, sizeof g_e); }

void mwi_balls_throw(PG_V3 ro, PG_V3 rd, const MwBooth *booth)
{
    int slot = -1;
    for (int i = 0; i < MW_MAX_BALLS; i++) if (!g_b[i].live) { slot = i; break; }
    if (slot < 0) {                                                       /* recycle the oldest ball that is not held */
        uint32_t oldest = 0xFFFFFFFFu;
        for (int i = 0; i < MW_MAX_BALLS; i++)
            if (!g_b[i].held && g_b[i].serial < oldest) { oldest = g_b[i].serial; slot = i; }
        if (slot < 0) slot = 0;
    }
    PG_V3 hit, target;
    if (booth && booth->aim && booth->aim(ro, rd, &hit)) target = pg_v3_sub(hit, pg_v3_scale(rd, MW_BALL_R * 0.5f));
    else target = mwi_shell_target(ro, rd);
    PG_V3 p0 = pg_v3_add(ro, pg_v3_scale(rd, 45.0f)), v;
    float T;
    mwi_arc(p0, target, &v, &T);
    MwBall *b = &g_b[slot];
    memset(b, 0, sizeof *b);
    b->live = true; b->p = p0; b->v = v; b->r = MW_BALL_R; b->color = (int)(g_serial & 3u); b->aim = target; b->serial = ++g_serial;
    b->spin = pg_v3(pg_rand_range(0, PG_TAU), pg_rand_range(0, PG_TAU), pg_rand_range(0, PG_TAU));
    Ext *e = &g_e[slot];
    e->t_first = -1; e->leave = 0; e->r0 = MW_BALL_R; e->rest = false;
    e->w = pg_v3(pg_rand_range(-9, 9), pg_rand_range(-4, 4), pg_rand_range(-9, 9));
    mwi_snd_whoosh();
}

/* ================================================================== flight */
static void contact(MwBall *b, Ext *e, PG_V3 n, float vn, float rest, int surf, float fric)
{
    float s = -vn;
    b->v = pg_v3_add(b->v, pg_v3_scale(n, -(1.0f + rest) * vn));
    PG_V3 vt = pg_v3_sub(b->v, pg_v3_scale(n, pg_v3_dot(b->v, n)));
    b->v = pg_v3_sub(b->v, pg_v3_scale(vt, fric));
    if (s > 16.0f) { b->hits++; if (s > 40.0f) mwi_snd_ball(s, surf); }
    PG_V3 roll = pg_v3_scale(pg_v3_cross(n, b->v), -1.0f / b->r);
    e->w = pg_v3_lerp(e->w, roll, 0.6f);
    if (n.y > 0.7f) e->rest = true;
}

static void shell(MwBall *b, Ext *e)
{
    const float r = b->r;
    PG_V3 imp;
    PG_V3 lo = pg_v3(-MW_HALF_W, 0, -MW_COUNTER_D), hi = pg_v3(MW_HALF_W, MW_COUNTER_Y, 0);
    float vy0 = b->v.y;
    if (mw_ball_vs_box(b, lo, hi, 0.5f, &imp)) {
        float s = pg_v3_len(imp);
        PG_V3 n = s > 1e-4f ? pg_v3_scale(imp, 1.0f / s) : pg_v3(0, 1, 0);
        if (s > 16.0f) mwi_snd_ball(s, 1);
        PG_V3 vt = pg_v3_sub(b->v, pg_v3_scale(n, pg_v3_dot(b->v, n)));
        b->v = pg_v3_sub(b->v, pg_v3_scale(vt, 0.06f));
        if (n.y > 0.7f) e->rest = true;
        (void)vy0;
    }
    if (b->p.z < 0) {
        float vn;
        if (b->p.x < -MW_HALF_W + r) { b->p.x = -MW_HALF_W + r; if ((vn = b->v.x * 1.0f) < 0) contact(b, e, pg_v3(1, 0, 0), vn, 0.34f, 2, 0.10f); }
        if (b->p.x > MW_HALF_W - r)  { b->p.x = MW_HALF_W - r;  if ((vn = -b->v.x) < 0)      contact(b, e, pg_v3(-1, 0, 0), vn, 0.34f, 2, 0.10f); }
        if (b->p.z < MW_BACK_Z + r)  { b->p.z = MW_BACK_Z + r;  if ((vn = b->v.z) < 0)       contact(b, e, pg_v3(0, 0, 1), vn, 0.34f, 2, 0.10f); }
        if (b->p.y > MW_CEIL_Y - r)  { b->p.y = MW_CEIL_Y - r;  if ((vn = b->v.y) > 0) { vn = -vn; contact(b, e, pg_v3(0, -1, 0), vn, 0.30f, 2, 0.10f); } }
        if (b->p.z < -MW_COUNTER_D && b->p.y < r) {
            b->p.y = r;
            if (b->v.y < 0) contact(b, e, pg_v3(0, 1, 0), b->v.y, 0.55f, 0, 0.10f);
        }
    }
}

static void substep(MwBall *b, Ext *e, const MwBooth *active)
{
    const float dt = PG_DT / (float)SUBSTEPS;
    b->p.x += b->v.x * dt; b->p.y += b->v.y * dt + 0.5f * MW_GRAVITY * dt * dt; b->p.z += b->v.z * dt;
    b->v.y += MW_GRAVITY * dt;
    if (active && active->ball) active->ball(b, dt);
    if (!b->live || b->held) return;
    e->rest = false;
    shell(b, e);
    if (e->rest) {                                                          /* rolling resistance, and a ball that has settled stays put */
        float k = expf(-1.1f * dt);
        b->v.x *= k; b->v.z *= k;
        if (fabsf(b->v.y) < 12.0f && b->v.x * b->v.x + b->v.z * b->v.z < 36.0f) b->v = pg_v3(0, 0, 0);
    }
}

void mwi_balls_step(const MwBooth *active)
{
    for (int i = 0; i < MW_MAX_BALLS; i++) {
        MwBall *b = &g_b[i];
        Ext *e = &g_e[i];
        if (!b->live || b->held) continue;
        b->age += PG_DT;
        for (int s = 0; s < SUBSTEPS && b->live && !b->held; s++) substep(b, e, active);
        if (!b->live || b->held) continue;
        if (b->hits > 0 && e->t_first < 0) e->t_first = b->age;
        /* spin for drawing */
        b->spin = pg_v3_add(b->spin, pg_v3_scale(e->w, PG_DT));
        if (e->rest) e->w = pg_v3_scale(e->w, 1.0f - 1.5f * PG_DT);
        /* leaving toward the player, falling out of the world */
        if (b->p.z > 28.0f && b->v.z > 10.0f && e->leave <= 0) e->leave = 0.25f;
        if (b->p.y < -90 || fabsf(b->p.x) > 520 || b->p.z > 420 || b->p.z < MW_BACK_Z - 60) { b->live = false; continue; }
        float scale = 1.0f;
        float end = e->t_first >= 0 ? fminf(e->t_first + 4.0f, 6.0f) : 6.0f;
        if (b->age > end) {
            float k = (b->age - end) / 0.35f;
            if (k >= 1.0f) { b->live = false; continue; }
            scale = 1.0f - k * k * (3 - 2 * k);
        }
        if (e->leave > 0) { e->leave -= PG_DT; if (e->leave <= 0) { b->live = false; continue; } scale *= e->leave / 0.25f; }
        b->r = e->r0 * (scale < 0.02f ? 0.02f : scale);
    }
}

/* ================================================================== drawing */
void mw_draw_ball(const MwBall *b)
{
    static const uint8_t col[4][3] = { { 236, 52, 46 }, { 48, 112, 240 }, { 255, 200, 30 }, { 50, 190, 90 } };
    PG_V3 eye = mwi_eye_booth();
    float d = pg_v3_len(pg_v3_sub(b->p, eye));
    const PG_Mesh *m = d < 150.0f ? mw_ball_mesh() : mwi_ball_lo();
    PG_M4 M = pg_m4_mul(pg_m4_translate(b->p.x, b->p.y, b->p.z),
              pg_m4_mul(pg_m4_rot_x(b->spin.x), pg_m4_mul(pg_m4_rot_y(b->spin.y), pg_m4_mul(pg_m4_rot_z(b->spin.z), pg_m4_scale(b->r, b->r, b->r)))));
    const uint8_t *c = col[b->color & 3];
    mw_mesh(m, mw_tex(MW_TEX_RUBBER), &M, pg_rgb(c[0], c[1], c[2]), 0);
    mw_shine(b->p, b->r, 0.8f);
    /* blob shadow on whatever is below: the counter top or the floor behind it */
    float fy = -1;
    if (b->p.z < 0) fy = (b->p.z > -MW_COUNTER_D && b->p.y > MW_COUNTER_Y) ? MW_COUNTER_Y : (b->p.z <= -MW_COUNTER_D ? 0.0f : -1.0f);
    if (fy >= 0) {
        float h = b->p.y - b->r - fy;
        if (h > -2.0f) mw_shadow(b->p.x, fy + 0.4f, b->p.z, b->r * (1.5f + h * 0.006f), 0.6f / (1.0f + h / 70.0f));
    }
}

void mwi_balls_draw(const MwBooth *active)
{
    for (int i = 0; i < MW_MAX_BALLS; i++) {
        if (!g_b[i].live) continue;
        if (active && active->draw_ball) active->draw_ball(&g_b[i]);
        else mw_draw_ball(&g_b[i]);
    }
}
