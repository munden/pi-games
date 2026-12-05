/* crash_body.c - the small 3D rigid body behind every wreck and every piece of debris (T4).
 *
 * A body is a rigid set of contact points (the 8 corners of a box, or the rims of a wheel) with mass and inertia.  Each tick it
 * is stepped in a few substeps: gravity, contacts against the ground plane and the barrier plane taken from the track queries,
 * a handful of sequential-impulse iterations (normal with restitution and a gentle position bias, then Coulomb friction),
 * integration of position and rotation.  The ground is the road plane under the body while it is on the road, and the terrain
 * height beside the barrier once it has left the road (a body above the barrier top flies over it and falls).  A body that has
 * stopped moving goes to sleep.  Nothing is allocated; everything lives in the caller's RBody.
 */
#include "crash_priv.h"

#include <string.h>

#define GRAVITY        9.81f
#define BARRIER_H      1.00f          /* height of the barrier above the road: lower corners touch it, higher ones clear it */
#define BARRIER_THICK  0.55f          /* the barrier's width: beyond inner face + this a body is outside */
#define ITER           5
#define SLOP           0.012f

/* ---------------------------------------------------------------- Mat3 */
Mat3 m3_identity(void) { Mat3 m = { { 1, 0, 0, 0, 1, 0, 0, 0, 1 } }; return m; }
Mat3 m3_euler(float yaw, float pitch, float roll)
{
    float a = -yaw, ca = cosf(a), sa = sinf(a), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    Mat3 m = { { ca * cr + sa * sp * sr, -ca * sr + sa * sp * cr, sa * cp,
                 cp * sr,                cp * cr,                 -sp,
                 -sa * cr + ca * sp * sr, sa * sr + ca * sp * cr, ca * cp } };
    return m;
}
void m3_to_euler(const Mat3 *m, float *yaw, float *pitch, float *roll)
{
    float r12 = m->r[5];
    if (r12 > 1.0f) r12 = 1.0f;
    if (r12 < -1.0f) r12 = -1.0f;
    float p = asinf(-r12), a, r;
    if (fabsf(r12) > 0.9999f) {                              /* gimbal: the roll and the heading are the same rotation; put it all in the heading */
        r = 0.0f;
        a = atan2f((-r12 > 0 ? 1.0f : -1.0f) * m->r[1], m->r[0]);
    } else {
        r = atan2f(m->r[3], m->r[4]);
        a = atan2f(m->r[2], m->r[8]);
    }
    *yaw = -a; *pitch = p; *roll = r;
}
PG_V3 m3_mul(const Mat3 *m, PG_V3 v)
{
    return pg_v3(m->r[0] * v.x + m->r[1] * v.y + m->r[2] * v.z, m->r[3] * v.x + m->r[4] * v.y + m->r[5] * v.z, m->r[6] * v.x + m->r[7] * v.y + m->r[8] * v.z);
}
PG_V3 m3_mul_t(const Mat3 *m, PG_V3 v)
{
    return pg_v3(m->r[0] * v.x + m->r[3] * v.y + m->r[6] * v.z, m->r[1] * v.x + m->r[4] * v.y + m->r[7] * v.z, m->r[2] * v.x + m->r[5] * v.y + m->r[8] * v.z);
}
PG_V3 m3_col(const Mat3 *m, int c) { return pg_v3(m->r[c], m->r[3 + c], m->r[6 + c]); }
PG_M4 m3_to_m4(const Mat3 *m, PG_V3 pos)
{
    PG_M4 o = pg_m4_identity();
    for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) o.m[c * 4 + r] = m->r[r * 3 + c];
    o.m[12] = pos.x; o.m[13] = pos.y; o.m[14] = pos.z;
    return o;
}
void m3_integrate(Mat3 *m, PG_V3 w, float dt)
{
    PG_V3 c[3];
    for (int k = 0; k < 3; k++) {
        PG_V3 col = m3_col(m, k);
        c[k] = pg_v3_add(col, pg_v3_scale(pg_v3_cross(w, col), dt));
    }
    c[0] = pg_v3_norm(c[0]);
    c[1] = pg_v3_norm(pg_v3_sub(c[1], pg_v3_scale(c[0], pg_v3_dot(c[0], c[1]))));
    c[2] = pg_v3_cross(c[0], c[1]);
    for (int k = 0; k < 3; k++) { m->r[k] = c[k].x; m->r[3 + k] = c[k].y; m->r[6 + k] = c[k].z; }
}
Mat3 m3_axis_angle(PG_V3 ax, float ang)
{
    ax = pg_v3_norm(ax);
    float c = cosf(ang), s = sinf(ang), t = 1.0f - c;
    Mat3 m = { { t * ax.x * ax.x + c, t * ax.x * ax.y - s * ax.z, t * ax.x * ax.z + s * ax.y,
                 t * ax.x * ax.y + s * ax.z, t * ax.y * ax.y + c, t * ax.y * ax.z - s * ax.x,
                 t * ax.x * ax.z - s * ax.y, t * ax.y * ax.z + s * ax.x, t * ax.z * ax.z + c } };
    return m;
}

/* ---------------------------------------------------------------- bodies */
static void rb_defaults(RBody *b)
{
    memset(b, 0, sizeof *b);
    b->R = m3_identity();
    b->e_g = 0.28f; b->mu_g = 0.62f; b->e_w = 0.34f; b->mu_w = 0.30f;
    b->s_hint = -1.0f;
    b->gn = pg_v3(0, 1, 0);
}
void rb_box(RBody *b, PG_V3 h, float mass)
{
    rb_defaults(b);
    b->half = h;
    b->inv_m = 1.0f / mass;
    b->inv_I = pg_v3(3.0f / (mass * (h.y * h.y + h.z * h.z)), 3.0f / (mass * (h.x * h.x + h.z * h.z)), 3.0f / (mass * (h.x * h.x + h.y * h.y)));
    for (int i = 0; i < 8; i++) b->pt[i] = pg_v3((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z);
    b->npts = 8;
    b->radius = pg_v3_len(h);
}
void rb_prism(RBody *b, float radius, float half_len, int sides, float mass)
{
    rb_defaults(b);
    if (sides < 3) sides = 3;
    if (sides > RB_MAXPTS / 2) sides = RB_MAXPTS / 2;
    b->half = pg_v3(half_len, radius, radius);
    b->inv_m = 1.0f / mass;
    float ia = 0.5f * mass * radius * radius, ip = mass * (3.0f * radius * radius + 4.0f * half_len * half_len) / 12.0f;
    b->inv_I = pg_v3(1.0f / ia, 1.0f / ip, 1.0f / ip);
    for (int i = 0; i < sides; i++) {
        float a = PG_TAU * (float)i / (float)sides;
        b->pt[i] = pg_v3(-half_len, cosf(a) * radius, sinf(a) * radius);
        b->pt[sides + i] = pg_v3(half_len, cosf(a) * radius, sinf(a) * radius);
    }
    b->npts = sides * 2;
    b->radius = sqrtf(radius * radius + half_len * half_len);
    b->e_g = 0.40f; b->mu_g = 0.45f;
}

static PG_V3 iw_mul(const RBody *b, PG_V3 x)              /* world inverse inertia times x */
{
    PG_V3 l = m3_mul_t(&b->R, x);
    l = pg_v3(l.x * b->inv_I.x, l.y * b->inv_I.y, l.z * b->inv_I.z);
    return m3_mul(&b->R, l);
}
PG_V3 rb_vel_at(const RBody *b, PG_V3 at) { return pg_v3_add(b->v, pg_v3_cross(b->w, pg_v3_sub(at, b->p))); }
void rb_impulse(RBody *b, PG_V3 J, PG_V3 at)
{
    b->v = pg_v3_add(b->v, pg_v3_scale(J, b->inv_m));
    b->w = pg_v3_add(b->w, iw_mul(b, pg_v3_cross(pg_v3_sub(at, b->p), J)));
    b->state &= ~RB_ASLEEP; b->rest_t = 0;
}

typedef struct { PG_V3 n, r, t; float pen, e, mu, vn0, jn, jt, kn, kt; int wall; } Contact;

static float eff_mass_inv(const RBody *b, PG_V3 r, PG_V3 n)
{
    PG_V3 rn = pg_v3_cross(r, n);
    return b->inv_m + pg_v3_dot(n, pg_v3_cross(iw_mul(b, rn), r));
}
static void apply(RBody *b, PG_V3 J, PG_V3 r)
{
    b->v = pg_v3_add(b->v, pg_v3_scale(J, b->inv_m));
    b->w = pg_v3_add(b->w, iw_mul(b, pg_v3_cross(r, J)));
}

void rb_step(RBody *b, float dt)
{
    b->imp_ground = b->imp_wall = 0; b->scrape = 0; b->wall_scrape = 0;
    if (b->state & RB_ASLEEP) return;

    /* ---- the track frame under the body (once per tick): the road it is over, the barrier of ITS side, the median, and the level it is on */
    float d;
    b->s = br_track_nearest(b->p.x, b->p.z, b->s_hint, &d);
    {   /* thrown off a deck or a ramp onto the road below: adopt that road once the body is clearly beyond the edge of its own and above the other */
        BR_RoadXS xh; br_track_xs(b->s, &xh);
        if (d < xh.el - 1.0f || d > xh.er + 1.0f) {
            float d2, s2 = br_track_nearest(b->p.x, b->p.z, -1.0f, &d2);
            if (s2 != b->s) {
                BR_RoadXS x2; br_track_xs(s2, &x2);
                float y2 = br_track_height(s2, d2), yh = br_track_height(b->s, d);
                if (d2 >= x2.el - 0.5f && d2 <= x2.er + 0.5f && y2 <= b->p.y + 1.2f && y2 < yh - 1.5f) { b->s = s2; d = d2; }
            }
        }
    }
    b->s_hint = b->s; b->d = d;
    BR_TrackPoint tp;
    br_track_at(b->s, &tp);
    BR_RoadXS xs; br_track_xs(b->s, &xs);
    PG_V3 up = pg_v3_norm(tp.up);
    PG_V3 hr = pg_v3_norm(pg_v3(tp.right.x, 0, tp.right.z));
    float side = d >= 0 ? 1.0f : -1.0f;
    int open_side = side > 0 ? xs.open_r : xs.open_l;                          /* a fork, a merge or an opening: no barrier on this side */
    float wall = side > 0 ? xs.wr : xs.wl;
    float edge = open_side ? (side > 0 ? xs.er : -xs.el) + 0.4f : wall + BARRIER_THICK;
    int med = (xs.med == BR_MED_BARRIER || xs.med == BR_MED_TREES) && xs.med_half > 0.3f && xs.lanes_left > 0 && xs.lanes_right > 0;
    int off = fabsf(d) > edge;
    PG_V3 g0, gn;
    if (!off) { g0 = br_track_world(b->s, d); gn = up; }
    else {
        float gy = br_track_ground(b->s, (int)side, fabsf(d) - edge);
        g0 = pg_v3(b->p.x, gy, b->p.z); gn = pg_v3(0, 1, 0);
    }
    b->gn = gn; b->ground_y = g0.y;
    b->state &= ~(RB_ON_GROUND | RB_ON_WALL | RB_OFF_ROAD);
    if (off) {
        b->state |= RB_OFF_ROAD;
        if (g0.y <= BR_SEA_Y + 0.3f && b->p.y < g0.y + 0.8f) b->state |= RB_SPLASH;
    }

    int nsub = (int)ceilf(dt * 150.0f);
    if (nsub < 1) nsub = 1;
    if (nsub > 4) nsub = 4;
    float h = dt / (float)nsub;
    int touched = 0;

    for (int sub = 0; sub < nsub; sub++) {
        b->v.y -= GRAVITY * h;
        Contact cs[RB_MAXPTS * 2];
        int nc = 0;
        PG_V3 r_w[RB_MAXPTS];
        for (int i = 0; i < b->npts; i++) {
            r_w[i] = m3_mul(&b->R, b->pt[i]);
            PG_V3 pos = pg_v3_add(b->p, r_w[i]);
            float height = pg_v3_dot(gn, pg_v3_sub(pos, g0));
            if (height < 0 && nc < RB_MAXPTS * 2) {
                Contact *c = &cs[nc++];
                c->n = gn; c->r = r_w[i]; c->pen = -height; c->e = b->e_g; c->mu = b->mu_g; c->wall = 0; c->jn = c->jt = 0;
            }
            if (!off) {
                float dc = d + pg_v3_dot(pg_v3_sub(pos, b->p), hr);
                float pw = side * dc - wall;
                if (!open_side && pw > 0 && pw < BARRIER_THICK + 0.4f && height < BARRIER_H && nc < RB_MAXPTS * 2) {
                    Contact *c = &cs[nc++];
                    c->n = pg_v3_scale(hr, -side); c->r = r_w[i]; c->pen = pw; c->e = b->e_w; c->mu = b->mu_w; c->wall = 1; c->jn = c->jt = 0;
                }
                if (med) {                                                     /* the median barrier between the carriageways is a wall for a tumbling body too */
                    float pm = xs.med_half - side * dc;
                    if (pm > 0 && pm < 2.0f * xs.med_half + 0.4f && height < BARRIER_H && nc < RB_MAXPTS * 2) {
                        Contact *c = &cs[nc++];
                        c->n = pg_v3_scale(hr, side); c->r = r_w[i]; c->pen = pm; c->e = b->e_w; c->mu = b->mu_w; c->wall = 1; c->jn = c->jt = 0;
                    }
                }
            }
        }
        for (int k = 0; k < nc; k++) {
            Contact *c = &cs[k];
            PG_V3 vr = pg_v3_add(b->v, pg_v3_cross(b->w, c->r));
            c->vn0 = pg_v3_dot(vr, c->n);
            PG_V3 vt = pg_v3_sub(vr, pg_v3_scale(c->n, c->vn0));
            float vtl = pg_v3_len(vt);
            c->t = vtl > 0.02f ? pg_v3_scale(vt, 1.0f / vtl) : pg_v3(0, 0, 0);
            c->kn = eff_mass_inv(b, c->r, c->n);
            c->kt = vtl > 0.02f ? eff_mass_inv(b, c->r, c->t) : c->kn;
        }
        for (int it = 0; it < ITER; it++) {
            for (int k = 0; k < nc; k++) {
                Contact *c = &cs[k];
                PG_V3 vr = pg_v3_add(b->v, pg_v3_cross(b->w, c->r));
                float vn = pg_v3_dot(vr, c->n);
                float want = (-c->vn0 > 2.0f) ? -c->e * c->vn0 : 0.0f;
                float bias = (c->pen - SLOP) * (0.25f / h);
                if (bias < 0) bias = 0;
                if (bias > 3.5f) bias = 3.5f;
                if (c->vn0 < -2.0f) bias = bias * 0.3f;               /* a hard hit already bounces; do not add to it */
                float target = want > bias ? want : bias;
                float dj = (target - vn) / c->kn;
                float nj = c->jn + dj;
                if (nj < 0) nj = 0;
                dj = nj - c->jn; c->jn = nj;
                apply(b, pg_v3_scale(c->n, dj), c->r);
                if (c->t.x != 0 || c->t.y != 0 || c->t.z != 0) {
                    vr = pg_v3_add(b->v, pg_v3_cross(b->w, c->r));
                    float vt = pg_v3_dot(vr, c->t);
                    float djt = -vt / c->kt;
                    float lim = c->mu * c->jn;
                    float nt = c->jt + djt;
                    if (nt > lim) nt = lim;
                    if (nt < -lim) nt = -lim;
                    djt = nt - c->jt; c->jt = nt;
                    apply(b, pg_v3_scale(c->t, djt), c->r);
                }
            }
        }
        /* results */
        for (int k = 0; k < nc; k++) {
            const Contact *c = &cs[k];
            if (c->jn <= 0) continue;
            float imp = -c->vn0;
            if (c->wall) {
                b->state |= RB_ON_WALL;
                if (imp > b->imp_wall) b->imp_wall = imp;
                PG_V3 vr = rb_vel_at(b, pg_v3_add(b->p, c->r));
                float vt = pg_v3_len(pg_v3_sub(vr, pg_v3_scale(c->n, pg_v3_dot(vr, c->n))));
                if (vt > b->wall_scrape) { b->wall_scrape = vt; b->wall_at = pg_v3_add(b->p, c->r); }
            } else {
                touched = 1;
                b->state |= RB_ON_GROUND;
                if (imp > b->imp_ground) b->imp_ground = imp;
                PG_V3 vr = rb_vel_at(b, pg_v3_add(b->p, c->r));
                float vt = pg_v3_len(pg_v3_sub(vr, pg_v3_scale(c->n, pg_v3_dot(vr, c->n))));
                if (vt > b->scrape) { b->scrape = vt; b->scrape_at = pg_v3_add(b->p, c->r); }
            }
        }
        /* integrate (a little air drag so nothing spins forever) */
        b->p = pg_v3_add(b->p, pg_v3_scale(b->v, h));
        m3_integrate(&b->R, b->w, h);
        float k = expf(-0.12f * h);
        b->w = pg_v3_scale(b->w, k);
        b->v = pg_v3_scale(b->v, expf(-0.02f * h));
        /* a body that ended up deep inside the ground (terrain rose under it) is lifted out */
        for (int i = 0; i < b->npts; i++) {
            PG_V3 pos = pg_v3_add(b->p, m3_mul(&b->R, b->pt[i]));
            float height = pg_v3_dot(gn, pg_v3_sub(pos, g0));
            if (height < -1.2f) { b->p = pg_v3_add(b->p, pg_v3_scale(gn, -height)); if (b->v.y < 0) b->v.y = 0; }
        }
    }
    if (touched) b->air_t = 0; else b->air_t += dt;

    /* rest */
    float sp = pg_v3_len(b->v), sw = pg_v3_len(b->w);
    if ((b->state & RB_ON_GROUND) && sp < 0.35f && sw < 0.45f) b->rest_t += dt; else b->rest_t = 0;
    if (b->rest_t > 0.6f) { b->state |= RB_ASLEEP; b->v = pg_v3(0, 0, 0); b->w = pg_v3(0, 0, 0); }
}
