/* phys3.c - small 3D rigid bodies for the midway booths (see "small 3D rigid bodies" in midway.h).
 *
 * Model.  A body is a cluster of up to four spheres with a quaternion orientation.  Every tick runs SUBSTEPS
 * semi-implicit Euler substeps: gravity, damping, sphere/sphere and sphere/static-box contacts, a few
 * sequential-impulse iterations (normal + Coulomb friction, restitution killed for slow contacts), then a
 * split-off positional push-out.  No malloc, no state between calls except per-call static scratch.
 *
 * Sleep model.  `asleep` bodies are immovable colliders exactly where they were put.  They wake when an
 * awake body or ball hits them faster than world->wake_speed along the contact normal, on mw_body_wake /
 * mw_body_impulse, or when a body listed in rest_on[] is dead, or awake and moving.
 *
 * "Frozen" (cheap rest).  An awake body that has been nearly still (slow linear AND angular speed) for more
 * than FREEZE_TIME seconds keeps its `awake` flag (asleep stays false) but its velocities are zeroed and it is
 * skipped by the integrator: to the other bodies it acts like a sleeper, so it cannot creep or jitter and a
 * settled pile costs almost nothing.  It un-freezes (`still` reset to 0, simulated again) when a ball hits it
 * or a moving body touches it (approach speed above UNFREEZE_SPEED, or the other body moving faster than
 * REST_LIN / REST_ANG, which also covers its support being knocked away), or on mw_body_wake/impulse.  It never
 * returns to `asleep`.
 *
 * Body origin.  mw_body_add() takes the mesh origin.  mw_body_done() moves p to the centre of mass and stores
 * the origin offset in body->com (body frame), so mw_body_matrix() can always rebuild
 * origin = p - rotate(q, com).
 */
#include "midway.h"

#include <math.h>
#include <string.h>

/* ---- tunables */
#define SUBSTEPS        4
#define ITERATIONS      4
#define MAX_CONTACTS    640
#define MAX_SPEED       1400.0f   /* cm/s linear clamp */
#define MAX_SPIN        40.0f     /* rad/s angular clamp */
#define LIN_DAMP        0.03f     /* 1/s, always */
#define ANG_DAMP        0.25f     /* 1/s, always */
#define ROLL_RESIST     5.0f      /* 1/s extra angular damping while touching something (rolling resistance) */
#define PUSH_FRACTION   0.30f     /* share of the remaining penetration removed per substep */
#define PUSH_SLOP       0.05f     /* cm of overlap tolerated */
#define PUSH_MAX        1.5f      /* cm max push-out per contact per substep */
#define BOUNCE_MIN      45.0f     /* cm/s: below this approach speed restitution is 0 ... */
#define BOUNCE_FULL     120.0f    /* ... and ramps up to full restitution here */
#define FREEZE_TIME     0.5f      /* s of near-rest before velocities are zeroed every step */
#define REST_LIN        8.0f      /* cm/s: "near rest" linear speed */
#define REST_ANG        0.9f      /* rad/s: "near rest" angular speed */
#define UNFREEZE_SPEED  20.0f     /* cm/s: an impact this hard resets `still` */
#define SUPPORT_LIN     4.0f      /* cm/s: a moving support wakes whatever rests on it */
#define SUPPORT_ANG     0.15f     /* rad/s */
#define INERTIA_FLOOR   0.4f      /* inertia >= this * mass * rmax^2 (keeps thin shapes stable) */
#define BALL_E_BOX      0.4f
#define BALL_HIT_SPEED  30.0f     /* cm/s approach that counts as a new ball impact */
#define EPS             1e-6f

static const float DT = 1.0f / (60.0f * SUBSTEPS);

/* ------------------------------------------------------------------ small vector helpers */
static inline bool fin(float x) { return isfinite(x); }
static inline bool fin3(PG_V3 v) { return fin(v.x) && fin(v.y) && fin(v.z); }
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }

static PG_V3 clamp_len(PG_V3 v, float m)
{
    float l2 = pg_v3_dot(v, v);
    if (l2 > m * m) return pg_v3_scale(v, m / sqrtf(l2));
    return v;
}

/* 3x3 row-major */
static void quat_rot3(MwQuat q, float r[9])
{
    float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
    float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
    float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
    r[0] = 1 - 2 * (yy + zz); r[1] = 2 * (xy - wz);     r[2] = 2 * (xz + wy);
    r[3] = 2 * (xy + wz);     r[4] = 1 - 2 * (xx + zz); r[5] = 2 * (yz - wx);
    r[6] = 2 * (xz - wy);     r[7] = 2 * (yz + wx);     r[8] = 1 - 2 * (xx + yy);
}

static inline PG_V3 m3v(const float m[9], PG_V3 v)
{
    return pg_v3(m[0] * v.x + m[1] * v.y + m[2] * v.z,
                 m[3] * v.x + m[4] * v.y + m[5] * v.z,
                 m[6] * v.x + m[7] * v.y + m[8] * v.z);
}

/* Iw = R * diag(1/I) * R^T */
static void inv_inertia_world(const float R[9], PG_V3 inertia, float out[9])
{
    float d[3] = { 1.0f / inertia.x, 1.0f / inertia.y, 1.0f / inertia.z };
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            out[i * 3 + j] = R[i * 3] * d[0] * R[j * 3] + R[i * 3 + 1] * d[1] * R[j * 3 + 1] + R[i * 3 + 2] * d[2] * R[j * 3 + 2];
}

static MwQuat quat_norm(MwQuat q)
{
    float l2 = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
    if (!(l2 > 1e-12f) || !fin(l2)) return mw_quat_identity();
    float k = 1.0f / sqrtf(l2);
    MwQuat r = { q.x * k, q.y * k, q.z * k, q.w * k };
    return r;
}

/* ------------------------------------------------------------------ quaternions */
MwQuat mw_quat_identity(void)
{
    MwQuat q = { 0, 0, 0, 1 };
    return q;
}

MwQuat mw_quat_axis(PG_V3 axis, float rad)
{
    float l = pg_v3_len(axis);
    if (!(l > 1e-8f) || !fin(rad)) return mw_quat_identity();
    float s = sinf(rad * 0.5f) / l;
    MwQuat q = { axis.x * s, axis.y * s, axis.z * s, cosf(rad * 0.5f) };
    return q;
}

PG_V3 mw_quat_rotate(MwQuat q, PG_V3 v)
{
    PG_V3 u = pg_v3(q.x, q.y, q.z);
    PG_V3 t = pg_v3_scale(pg_v3_cross(u, v), 2.0f);
    return pg_v3_add(pg_v3_add(v, pg_v3_scale(t, q.w)), pg_v3_cross(u, t));
}

PG_M4 mw_quat_m4(MwQuat q)
{
    float r[9];
    PG_M4 m;
    q = quat_norm(q);
    quat_rot3(q, r);
    for (int c = 0; c < 3; c++)
        for (int rw = 0; rw < 3; rw++) m.m[c * 4 + rw] = r[rw * 3 + c];
    m.m[3] = m.m[7] = m.m[11] = 0;
    m.m[12] = m.m[13] = m.m[14] = 0;
    m.m[15] = 1;
    return m;
}

/* ------------------------------------------------------------------ world construction */
void mw_world_init(MwWorld *w)
{
    if (!w) return;
    memset(w, 0, sizeof *w);
    w->wake_speed = 25.0f;
}

int mw_world_box(MwWorld *w, PG_V3 lo, PG_V3 hi)
{
    if (!w || w->nbox < 0 || w->nbox >= MW_RB_BOXES) return -1;
    PG_V3 a = pg_v3(fminf(lo.x, hi.x), fminf(lo.y, hi.y), fminf(lo.z, hi.z));
    PG_V3 b = pg_v3(fmaxf(lo.x, hi.x), fmaxf(lo.y, hi.y), fmaxf(lo.z, hi.z));
    w->box_lo[w->nbox] = a;
    w->box_hi[w->nbox] = b;
    return w->nbox++;
}

MwBody *mw_body_add(MwWorld *w, PG_V3 origin, float mass)
{
    if (!w) return NULL;
    int n = w->nb;
    if (n < 0) n = 0;
    if (n >= MW_RB_MAX) {
        n = -1;
        for (int i = 0; i < MW_RB_MAX; i++)
            if (!w->b[i].live) { n = i; break; }
        if (n < 0) return NULL;
    } else {
        w->nb = n + 1;
    }
    MwBody *b = &w->b[n];
    memset(b, 0, sizeof *b);
    b->live = true;
    b->asleep = true;
    b->p = origin;
    b->q = mw_quat_identity();
    b->mass = (fin(mass) && mass > 0.01f) ? mass : 0.01f;
    b->inertia = pg_v3(1, 1, 1);
    b->restitution = 0.35f;
    b->friction = 0.6f;
    b->rest_on[0] = b->rest_on[1] = -1;
    return b;
}

void mw_body_sphere(MwBody *b, PG_V3 local, float radius)
{
    if (!b || b->ns < 0 || b->ns >= MW_RB_SPHERES || !fin3(local) || !fin(radius)) return;
    b->sc[b->ns] = local;
    b->sr[b->ns] = radius < 0.5f ? 0.5f : radius;
    b->ns++;
}

void mw_body_done(MwBody *b)
{
    if (!b || b->ns <= 0) return;
    float mw[MW_RB_SPHERES], mt = 0;
    PG_V3 com = pg_v3(0, 0, 0);
    float rmax = 0;
    for (int i = 0; i < b->ns; i++) {
        mw[i] = b->sr[i] * b->sr[i] * b->sr[i];   /* mass share ~ volume */
        mt += mw[i];
        com = pg_v3_add(com, pg_v3_scale(b->sc[i], mw[i]));
        if (b->sr[i] > rmax) rmax = b->sr[i];
    }
    com = pg_v3_scale(com, 1.0f / mt);
    for (int i = 0; i < b->ns; i++) b->sc[i] = pg_v3_sub(b->sc[i], com);
    b->com = pg_v3_add(b->com, com);
    b->p = pg_v3_add(b->p, mw_quat_rotate(b->q, com));

    PG_V3 in = pg_v3(0, 0, 0);
    for (int i = 0; i < b->ns; i++) {
        float m = b->mass * mw[i] / mt, r2 = b->sr[i] * b->sr[i];
        PG_V3 d = b->sc[i];
        in.x += m * (0.4f * r2 + d.y * d.y + d.z * d.z);
        in.y += m * (0.4f * r2 + d.x * d.x + d.z * d.z);
        in.z += m * (0.4f * r2 + d.x * d.x + d.y * d.y);
    }
    float fl = INERTIA_FLOOR * b->mass * rmax * rmax;
    b->inertia = pg_v3(fmaxf(in.x, fl), fmaxf(in.y, fl), fmaxf(in.z, fl));
}

void mw_body_rests_on(MwWorld *w, MwBody *b, const MwBody *support)
{
    if (!w || !b || !support) return;
    long idx = support - w->b;
    if (idx < 0 || idx >= MW_RB_MAX || &w->b[idx] == b) return;
    if (b->rest_on[0] == (int)idx || b->rest_on[1] == (int)idx) return;
    if (b->rest_on[0] < 0) b->rest_on[0] = (int)idx;
    else b->rest_on[1] = (int)idx;
}

void mw_body_wake(MwBody *b)
{
    if (!b || !b->live) return;
    b->asleep = false;
    b->still = 0;
}

void mw_body_impulse(MwBody *b, PG_V3 at_world, PG_V3 impulse)
{
    if (!b || !b->live || !fin3(impulse) || !fin3(at_world) || b->mass <= 0) return;
    float R[9], Iw[9];
    quat_rot3(b->q, R);
    inv_inertia_world(R, b->inertia, Iw);
    mw_body_wake(b);
    b->v = clamp_len(pg_v3_add(b->v, pg_v3_scale(impulse, 1.0f / b->mass)), MAX_SPEED);
    b->w = clamp_len(pg_v3_add(b->w, m3v(Iw, pg_v3_cross(pg_v3_sub(at_world, b->p), impulse))), MAX_SPIN);
}

PG_M4 mw_body_matrix(const MwBody *b)
{
    if (!b) return pg_m4_identity();
    PG_M4 r = mw_quat_m4(b->q);
    PG_V3 o = pg_v3_sub(b->p, mw_quat_rotate(b->q, b->com));
    r.m[12] = o.x; r.m[13] = o.y; r.m[14] = o.z;
    return r;
}

bool mw_body_upright(const MwBody *b, float max_tilt_rad)
{
    if (!b || !b->live) return false;
    MwQuat q = quat_norm(b->q);
    float up = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);   /* world y of local +y */
    return up >= cosf(clampf(max_tilt_rad, 0.0f, 3.14159f));
}

/* ------------------------------------------------------------------ step scratch */
typedef struct {
    int    a, b;              /* body indices; b == -1: static box / immovable */
    PG_V3  n, ra, rb;         /* n points from b towards a */
    float  pen, kn, bounce, mu;
    float  accN;
    PG_V3  accT;
} Contact;

static Contact g_c[MAX_CONTACTS];
static int     g_nc;
static float   g_R[MW_RB_MAX][9], g_Iw[MW_RB_MAX][9];
static PG_V3   g_ctr[MW_RB_MAX][MW_RB_SPHERES];
static float   g_rad[MW_RB_MAX], g_im[MW_RB_MAX];
static bool    g_touch[MW_RB_MAX];
static MwWorld *g_w;

static bool body_ok(const MwBody *b) { return b->live && b->ns > 0; }
/* inert = takes no part in the dynamics this step: asleep, or frozen (awake but at rest for > FREEZE_TIME) */
static inline bool inert(const MwBody *b) { return b->asleep || b->still > FREEZE_TIME; }

static void body_refresh(int i, bool need_inertia)
{
    MwBody *b = &g_w->b[i];
    quat_rot3(b->q, g_R[i]);
    for (int s = 0; s < b->ns; s++) g_ctr[i][s] = pg_v3_add(b->p, m3v(g_R[i], b->sc[s]));
    if (need_inertia) inv_inertia_world(g_R[i], b->inertia, g_Iw[i]);
}

static float restitution_for(float e, float approach)
{
    return e * clampf((approach - BOUNCE_MIN) / (BOUNCE_FULL - BOUNCE_MIN), 0.0f, 1.0f);
}

static void apply_impulse(int i, PG_V3 J, PG_V3 r)
{
    MwBody *b = &g_w->b[i];
    b->v = pg_v3_add(b->v, pg_v3_scale(J, g_im[i]));
    b->w = pg_v3_add(b->w, m3v(g_Iw[i], pg_v3_cross(r, J)));
}

static inline PG_V3 vel_at(int i, PG_V3 r)
{
    const MwBody *b = &g_w->b[i];
    return pg_v3_add(b->v, pg_v3_cross(b->w, r));
}

/* effective inverse mass of body i along unit direction d at arm r */
static inline float eff_inv(int i, PG_V3 d, PG_V3 r)
{
    if (g_im[i] <= 0) return 0;
    PG_V3 rn = pg_v3_cross(r, d);
    return g_im[i] + pg_v3_dot(d, pg_v3_cross(m3v(g_Iw[i], rn), r));
}

static void wake_for_contact(int i)
{
    MwBody *b = &g_w->b[i];
    b->asleep = false;
    b->still = 0;
    b->v = b->w = pg_v3(0, 0, 0);
    g_im[i] = 1.0f / b->mass;
    inv_inertia_world(g_R[i], b->inertia, g_Iw[i]);
}

/* a: awake body index; b: other body index or -1 (box); p: world contact point; n: from b towards a. */
static void add_contact(int a, int bi, PG_V3 n, PG_V3 p, float pen)
{
    MwBody *A = &g_w->b[a];
    MwBody *B = bi >= 0 ? &g_w->b[bi] : NULL;
    PG_V3 ra = pg_v3_sub(p, A->p);
    PG_V3 rb = B ? pg_v3_sub(p, B->p) : pg_v3(0, 0, 0);
    PG_V3 vrel = vel_at(a, ra);
    if (B && !inert(B)) vrel = pg_v3_sub(vrel, vel_at(bi, rb));
    float approach = -pg_v3_dot(vrel, n);

    if (B && !B->asleep && inert(B)) {          /* frozen: a moving body or a hard hit thaws it */
        if (approach > UNFREEZE_SPEED || pg_v3_len(A->v) > REST_LIN || pg_v3_len(A->w) > REST_ANG) wake_for_contact(bi);
    } else if (B && B->asleep) {
        /* a hard hit, or a body that is *resting on* this sleeper (rest_on) moving against it faster than
         * wake_speed in any direction: a collapsing stack scrapes and loads the bodies underneath */
        bool load = (A->rest_on[0] == bi || A->rest_on[1] == bi) && pg_v3_dot(vrel, vrel) > g_w->wake_speed * g_w->wake_speed;
        if (approach > g_w->wake_speed || load) wake_for_contact(bi);
    }
    if (g_nc >= MAX_CONTACTS) return;
    if (approach > UNFREEZE_SPEED) {
        A->still = 0;
        if (B && !inert(B)) B->still = 0;
    }
    if (approach > A->knock) A->knock = approach;
    if (B && approach > B->knock) B->knock = approach;

    Contact *c = &g_c[g_nc++];
    c->a = a;
    c->b = (B && !inert(B)) ? bi : -1;
    c->n = n;
    c->ra = ra;
    c->rb = rb;
    c->pen = pen;
    float e = B ? fminf(A->restitution, B->restitution) : A->restitution;
    c->mu = B ? sqrtf(fmaxf(A->friction, 0) * fmaxf(B->friction, 0)) : A->friction;
    c->bounce = approach > BOUNCE_MIN ? restitution_for(e, approach) * approach : 0.0f;
    c->kn = eff_inv(a, n, ra) + (c->b >= 0 ? eff_inv(c->b, n, rb) : 0.0f);
    c->accN = 0;
    c->accT = pg_v3(0, 0, 0);
    g_touch[a] = true;
    if (c->b >= 0) g_touch[c->b] = true;
}

/* sphere (centre c, radius r) against an AABB: returns true with outward normal and penetration */
static bool sphere_box(PG_V3 c, float r, PG_V3 lo, PG_V3 hi, PG_V3 *n, float *pen, PG_V3 *pt)
{
    PG_V3 q = pg_v3(clampf(c.x, lo.x, hi.x), clampf(c.y, lo.y, hi.y), clampf(c.z, lo.z, hi.z));
    PG_V3 d = pg_v3_sub(c, q);
    float d2 = pg_v3_dot(d, d);
    if (d2 > EPS * EPS) {
        if (d2 >= r * r) return false;
        float dist = sqrtf(d2);
        *n = pg_v3_scale(d, 1.0f / dist);
        *pen = r - dist;
        *pt = q;
        return true;
    }
    /* centre inside the box: leave through the nearest face */
    float dl[6] = { c.x - lo.x, hi.x - c.x, c.y - lo.y, hi.y - c.y, c.z - lo.z, hi.z - c.z };
    int k = 0;
    for (int i = 1; i < 6; i++)
        if (dl[i] < dl[k]) k = i;
    static const float ax[6][3] = { {-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1} };
    *n = pg_v3(ax[k][0], ax[k][1], ax[k][2]);
    *pen = r + dl[k];
    *pt = pg_v3_sub(c, pg_v3_scale(*n, dl[k]));
    return true;
}

static void wake_supported(MwWorld *w, int nb)
{
    for (int pass = 0; pass < 4; pass++) {
        bool any = false;
        for (int i = 0; i < nb; i++) {
            MwBody *b = &w->b[i];
            if (!b->live || !b->asleep) continue;
            for (int k = 0; k < 2; k++) {
                int j = b->rest_on[k];
                if (j < 0 || j >= nb || j == i) continue;
                const MwBody *s = &w->b[j];
                bool wake = !s->live;
                if (!wake && !s->asleep) {
                    wake = pg_v3_len(s->v) > SUPPORT_LIN || pg_v3_len(s->w) > SUPPORT_ANG;
                }
                if (wake) {
                    b->asleep = false;
                    b->still = 0;
                    b->v = b->w = pg_v3(0, 0, 0);
                    g_im[i] = 1.0f / b->mass;
                    inv_inertia_world(g_R[i], b->inertia, g_Iw[i]);
                    any = true;
                    break;
                }
            }
        }
        if (!any) break;
    }
}

static void gather(MwWorld *w, int nb)
{
    g_nc = 0;
    for (int i = 0; i < nb; i++) {
        MwBody *A = &w->b[i];
        if (!body_ok(A) || inert(A)) continue;
        for (int s = 0; s < A->ns; s++) {
            PG_V3 c = g_ctr[i][s];
            float r = A->sr[s];
            for (int k = 0; k < w->nbox; k++) {
                PG_V3 n, pt;
                float pen;
                if (!sphere_box(c, r, w->box_lo[k], w->box_hi[k], &n, &pen, &pt)) continue;
                add_contact(i, -1, n, pt, pen);
            }
        }
        for (int j = 0; j < nb; j++) {
            const MwBody *B = &w->b[j];
            if (j == i || !body_ok(B)) continue;
            if (!inert(B) && j < i) continue;
            PG_V3 dc = pg_v3_sub(A->p, B->p);
            float rr = g_rad[i] + g_rad[j];
            if (pg_v3_dot(dc, dc) > rr * rr) continue;
            for (int s = 0; s < A->ns; s++) {
                for (int t = 0; t < B->ns; t++) {
                    PG_V3 d = pg_v3_sub(g_ctr[i][s], g_ctr[j][t]);
                    float rs = A->sr[s] + B->sr[t], d2 = pg_v3_dot(d, d);
                    if (d2 >= rs * rs) continue;
                    float dist = sqrtf(d2);
                    PG_V3 n = dist > EPS ? pg_v3_scale(d, 1.0f / dist) : pg_v3(0, 1, 0);
                    float pen = rs - dist;
                    PG_V3 pt = pg_v3_add(g_ctr[j][t], pg_v3_scale(n, B->sr[t] - 0.5f * pen));
                    add_contact(i, j, n, pt, pen);
                }
            }
        }
    }
}

static void solve(void)
{
    for (int it = 0; it < ITERATIONS; it++) {
        for (int k = 0; k < g_nc; k++) {
            Contact *c = &g_c[k];
            if (c->kn <= EPS) continue;
            int a = c->a, b = c->b;
            PG_V3 vrel = vel_at(a, c->ra);
            if (b >= 0) vrel = pg_v3_sub(vrel, vel_at(b, c->rb));
            float vn = pg_v3_dot(vrel, c->n);
            float lam = (c->bounce - vn) / c->kn;
            float nacc = fmaxf(c->accN + lam, 0.0f);
            lam = nacc - c->accN;
            c->accN = nacc;
            PG_V3 J = pg_v3_scale(c->n, lam);
            apply_impulse(a, J, c->ra);
            if (b >= 0) apply_impulse(b, pg_v3_scale(J, -1), c->rb);

            /* friction */
            vrel = vel_at(a, c->ra);
            if (b >= 0) vrel = pg_v3_sub(vrel, vel_at(b, c->rb));
            vn = pg_v3_dot(vrel, c->n);
            PG_V3 vt = pg_v3_sub(vrel, pg_v3_scale(c->n, vn));
            float vtl = pg_v3_len(vt);
            if (vtl < 1e-4f) continue;
            PG_V3 t = pg_v3_scale(vt, 1.0f / vtl);
            float kt = eff_inv(a, t, c->ra) + (b >= 0 ? eff_inv(b, t, c->rb) : 0.0f);
            if (kt <= EPS) continue;
            PG_V3 nt = pg_v3_add(c->accT, pg_v3_scale(t, -vtl / kt));
            float lim = c->mu * c->accN, nl = pg_v3_len(nt);
            if (nl > lim) nt = pg_v3_scale(nt, nl > EPS ? lim / nl : 0.0f);
            PG_V3 dT = pg_v3_sub(nt, c->accT);
            c->accT = nt;
            apply_impulse(a, dT, c->ra);
            if (b >= 0) apply_impulse(b, pg_v3_scale(dT, -1), c->rb);
        }
    }
}

static void push_out(void)
{
    for (int k = 0; k < g_nc; k++) {
        const Contact *c = &g_c[k];
        float pe = c->pen - PUSH_SLOP;
        if (pe <= 0) continue;
        float corr = fminf(pe * PUSH_FRACTION, PUSH_MAX);
        float ia = g_im[c->a], ib = c->b >= 0 ? g_im[c->b] : 0.0f, sum = ia + ib;
        if (sum <= 0) continue;
        MwBody *A = &g_w->b[c->a];
        A->p = pg_v3_add(A->p, pg_v3_scale(c->n, corr * ia / sum));
        if (c->b >= 0) {
            MwBody *B = &g_w->b[c->b];
            B->p = pg_v3_sub(B->p, pg_v3_scale(c->n, corr * ib / sum));
        }
    }
}

static void substep(MwWorld *w, int nb)
{
    wake_supported(w, nb);
    for (int i = 0; i < nb; i++) {
        MwBody *b = &w->b[i];
        g_touch[i] = false;
        if (!body_ok(b) || inert(b)) continue;
        b->v.y += MW_GRAVITY * DT;
        b->v = clamp_len(pg_v3_scale(b->v, 1.0f - LIN_DAMP * DT), MAX_SPEED);
        b->w = clamp_len(pg_v3_scale(b->w, 1.0f - ANG_DAMP * DT), MAX_SPIN);
    }
    gather(w, nb);
    solve();
    for (int i = 0; i < nb; i++) {
        MwBody *b = &w->b[i];
        if (!body_ok(b) || inert(b)) continue;
        b->v = clamp_len(b->v, MAX_SPEED);
        b->w = clamp_len(b->w, MAX_SPIN);
        if (g_touch[i]) b->w = pg_v3_scale(b->w, fmaxf(0.0f, 1.0f - ROLL_RESIST * DT));
        b->p = pg_v3_add(b->p, pg_v3_scale(b->v, DT));
        PG_V3 wv = b->w;
        MwQuat q = b->q;
        MwQuat dq = { q.w * wv.x + wv.y * q.z - wv.z * q.y,
                      q.w * wv.y + wv.z * q.x - wv.x * q.z,
                      q.w * wv.z + wv.x * q.y - wv.y * q.x,
                      -(wv.x * q.x + wv.y * q.y + wv.z * q.z) };
        q.x += 0.5f * DT * dq.x; q.y += 0.5f * DT * dq.y;
        q.z += 0.5f * DT * dq.z; q.w += 0.5f * DT * dq.w;
        b->q = quat_norm(q);
    }
    push_out();
    for (int i = 0; i < nb; i++)
        if (body_ok(&w->b[i]) && !inert(&w->b[i])) body_refresh(i, true);
}

void mw_world_step(MwWorld *w)
{
    if (!w) return;
    int nb = clampf((float)w->nb, 0, MW_RB_MAX);
    if (w->nbox > MW_RB_BOXES) w->nbox = MW_RB_BOXES;
    if (w->nbox < 0) w->nbox = 0;
    if (!(w->wake_speed >= 0)) w->wake_speed = 25.0f;
    g_w = w;

    static PG_V3 save_p[MW_RB_MAX];
    static MwQuat save_q[MW_RB_MAX];
    for (int i = 0; i < nb; i++) {
        MwBody *b = &w->b[i];
        b->knock = 0;
        save_p[i] = b->p;
        save_q[i] = b->q;
        if (!body_ok(b)) continue;
        if (b->ns > MW_RB_SPHERES) b->ns = MW_RB_SPHERES;
        if (!(b->mass > 0.01f)) b->mass = 0.01f;
        g_im[i] = inert(b) ? 0.0f : 1.0f / b->mass;
        float rad = 0;
        for (int s = 0; s < b->ns; s++) rad = fmaxf(rad, pg_v3_len(b->sc[s]) + b->sr[s]);
        g_rad[i] = rad;
        body_refresh(i, !inert(b));
    }
    for (int sub = 0; sub < SUBSTEPS; sub++) substep(w, nb);

    for (int i = 0; i < nb; i++) {
        MwBody *b = &w->b[i];
        if (!b->live) continue;
        if (!fin3(b->p) || !fin3(b->v) || !fin3(b->w) || !fin(b->q.x + b->q.y + b->q.z + b->q.w)) {
            b->p = fin3(save_p[i]) ? save_p[i] : pg_v3(0, 0, 0);
            b->q = fin(save_q[i].x + save_q[i].y + save_q[i].z + save_q[i].w) ? save_q[i] : mw_quat_identity();
            b->v = b->w = pg_v3(0, 0, 0);
            b->still = 0;
            continue;
        }
        if (b->asleep || b->still > FREEZE_TIME) continue;
        if (pg_v3_len(b->v) < REST_LIN && pg_v3_len(b->w) < REST_ANG) b->still += 1.0f / 60.0f;
        else b->still = 0;
        if (b->still > FREEZE_TIME) b->v = b->w = pg_v3(0, 0, 0);
    }
}

/* ------------------------------------------------------------------ thrown balls */
MwBody *mw_world_ball(MwWorld *w, MwBall *ball, float ball_mass)
{
    if (!w || !ball || !ball->live || !fin3(ball->p) || !fin3(ball->v) || !(ball->r > 0)) return NULL;
    float bm = (fin(ball_mass) && ball_mass > 0.01f) ? ball_mass : 0.01f;
    float ibm = 1.0f / bm;
    int nb = w->nb < MW_RB_MAX ? (w->nb < 0 ? 0 : w->nb) : MW_RB_MAX;
    int nbox = w->nbox < MW_RB_BOXES ? (w->nbox < 0 ? 0 : w->nbox) : MW_RB_BOXES;
    MwBody *best = NULL;
    float best_app = 0;
    bool counted = false;

    for (int k = 0; k < nbox; k++) {
        PG_V3 n, pt;
        float pen;
        if (!sphere_box(ball->p, ball->r, w->box_lo[k], w->box_hi[k], &n, &pen, &pt)) continue;
        ball->p = pg_v3_add(ball->p, pg_v3_scale(n, pen));
        float vn = pg_v3_dot(ball->v, n);
        if (vn >= 0) continue;
        float app = -vn;
        float e = restitution_for(BALL_E_BOX, app);
        PG_V3 vt = pg_v3_sub(ball->v, pg_v3_scale(n, vn));
        ball->v = pg_v3_add(pg_v3_scale(vt, 1.0f - fminf(0.5f, 4.0f * DT)), pg_v3_scale(n, -e * vn));
        if (app > BALL_HIT_SPEED && !counted) { ball->hits++; counted = true; }
    }

    for (int i = 0; i < nb; i++) {
        MwBody *b = &w->b[i];
        if (!body_ok(b)) continue;
        float rad = 0;
        for (int s = 0; s < b->ns; s++) rad = fmaxf(rad, pg_v3_len(b->sc[s]) + b->sr[s]);
        PG_V3 dc = pg_v3_sub(ball->p, b->p);
        float rr = rad + ball->r;
        if (pg_v3_dot(dc, dc) > rr * rr) continue;

        float R[9], Iw[9];
        quat_rot3(b->q, R);
        bool have_iw = false;
        for (int s = 0; s < b->ns; s++) {
            PG_V3 cs = pg_v3_add(b->p, m3v(R, b->sc[s]));
            PG_V3 d = pg_v3_sub(ball->p, cs);
            float rs = ball->r + b->sr[s], d2 = pg_v3_dot(d, d);
            if (d2 >= rs * rs) continue;
            float dist = sqrtf(d2);
            PG_V3 n = dist > EPS ? pg_v3_scale(d, 1.0f / dist) : pg_v3(0, 1, 0);
            float pen = rs - dist;
            PG_V3 pt = pg_v3_add(cs, pg_v3_scale(n, b->sr[s]));
            PG_V3 r = pg_v3_sub(pt, b->p);
            PG_V3 vb = b->asleep ? pg_v3(0, 0, 0) : pg_v3_add(b->v, pg_v3_cross(b->w, r));
            PG_V3 rel = pg_v3_sub(ball->v, vb);
            float vn = pg_v3_dot(rel, n);
            float app = -vn;

            if (b->asleep && app > w->wake_speed) {
                b->asleep = false;
                b->still = 0;
                b->v = b->w = pg_v3(0, 0, 0);
                vb = pg_v3(0, 0, 0);
            } else if (!b->asleep && b->still > FREEZE_TIME) {      /* frozen: thaw on a real hit */
                vb = pg_v3(0, 0, 0);
                if (app > UNFREEZE_SPEED) b->still = 0;
            } else if (!b->asleep && app > UNFREEZE_SPEED) {
                b->still = 0;
            }
            bool dyn = !inert(b);
            if (dyn && !have_iw) { inv_inertia_world(R, b->inertia, Iw); have_iw = true; }
            float imb = dyn ? 1.0f / b->mass : 0.0f;
            if (app > b->knock) b->knock = app;

            if (vn < 0) {
                PG_V3 rn = pg_v3_cross(r, n);
                float ang = dyn ? pg_v3_dot(n, pg_v3_cross(m3v(Iw, rn), r)) : 0.0f;
                float e = restitution_for(fminf(b->restitution, 0.9f), app);
                float j = -(1.0f + e) * vn / (ibm + imb + ang);
                PG_V3 J = pg_v3_scale(n, j);
                ball->v = pg_v3_add(ball->v, pg_v3_scale(J, ibm));
                if (dyn) {
                    b->v = pg_v3_add(b->v, pg_v3_scale(J, -imb));
                    b->w = pg_v3_add(b->w, m3v(Iw, pg_v3_cross(r, pg_v3_scale(J, -1))));
                    /* a little friction so glancing hits spin the target */
                    PG_V3 vt = pg_v3_sub(rel, pg_v3_scale(n, vn));
                    float vtl = pg_v3_len(vt);
                    if (vtl > 1e-3f) {
                        PG_V3 t = pg_v3_scale(vt, 1.0f / vtl);
                        PG_V3 rt = pg_v3_cross(r, t);
                        float kt = ibm + imb + pg_v3_dot(t, pg_v3_cross(m3v(Iw, rt), r));
                        float jt = fminf(0.5f * b->friction * j, vtl / kt);
                        PG_V3 Jt = pg_v3_scale(t, jt);
                        ball->v = pg_v3_sub(ball->v, pg_v3_scale(Jt, ibm));
                        b->v = pg_v3_add(b->v, pg_v3_scale(Jt, imb));
                        b->w = pg_v3_add(b->w, m3v(Iw, pg_v3_cross(r, Jt)));
                    }
                    b->v = clamp_len(b->v, MAX_SPEED);
                    b->w = clamp_len(b->w, MAX_SPIN);
                }
                if (app > BALL_HIT_SPEED && !counted) { ball->hits++; counted = true; }
            }
            /* positional correction, split by mass */
            float share = dyn ? imb / (ibm + imb) : 0.0f;
            ball->p = pg_v3_add(ball->p, pg_v3_scale(n, pen * (1.0f - share)));
            if (dyn) b->p = pg_v3_sub(b->p, pg_v3_scale(n, pen * share));
            if (app > best_app && app > 10.0f) { best_app = app; best = b; }
        }
    }
    return best;
}
