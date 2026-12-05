/* wizard-smash - twelve little places (a cottage, a market, a windmill, a forge, ...) made of whole buildings with things
 * inside. Pick a staff with the one button at the bottom left (ice / fire / cut / black hole), then take them apart.
 * Everything physical is a convex polyhedron: drawn, collided and sliced with the same data. See README.md. */
#include "ws.h"
#include <string.h>
#include <stdlib.h>

#define MAXB   128
#define MAXCV  240
#define MAXSH  90
#define MAXFX  280
#define MAXORB 90
#define MAXFB  5
#define MAXHOLE 3
#define MAXCON 2400
#define GRAV   1000.0f
#define XB     520.0f
#define ZBACK  360.0f
#define ZFRONT 150.0f
#define NAREA  12

enum { ST_ICE, ST_FIRE, ST_CUT, ST_HOLE, ST_COUNT };

typedef struct {
    bool alive, asleep, grounded, orig, mount, spin;
    uint32_t gen, supgen[3];
    int sup[3], nsup;
    int mat;
    PG_Color tint;
    PG_V3 p, v, w, ax, ay, az, home, sc, sax, lo, hi;
    bool aabb_ok;
    float mass, im, iI, r, vol;
    int nf; PG_V3 pn[MAXF]; float pd[MAXF];
    int ncv; PG_V3 cv[MAXCV];
    float sleep_t, frozen, scorch, appear, die, age, impact, burn, glow;
    PG_Color gcol;
    bool gnd; int below;
    PG_V3 swallow;
    bool swallowing;
    Poly poly;
} Body;

typedef struct { PG_V3 p, v; float a, b, va, vb, size, life, maxlife; int mat; bool alive; PG_Color tint; } Shard;
enum { FX_GLOW, FX_STAR, FX_SMOKE, FX_RING, FX_BIG };
typedef struct { PG_V3 p, v; float life, max, s0, s1, rot, vrot, grav, drag; PG_Color c; int kind; bool alive; } Fx;
typedef struct { bool on; PG_V3 p, v; float t; } Fireball;
typedef struct { bool on; int slot; PG_V3 p; float depth, t, energy, swallowed, rh; int mats[24], nmat; } Hole;
typedef struct { bool alive; int hole, kind; float r, th, y, life, max, size; } Orb;          /* matter spiralling into a hole */
typedef struct { bool on; PG_V3 p, X, W; float t, radius; } Shock;
typedef struct { int mode; float sx, sy, lx, ly, hold; int hole; } Slot;
typedef struct { float x0, y0, x1, y1, life; } Slash;
typedef struct { PG_V3 eye, fwd, right, up; float focal; PG_Camera cam; } Cam;
typedef struct { int a, b; PG_V3 pt, n; float depth, kinv, acc, bias, acc0; uint32_t key; PG_V3 ra, rb; } Con;
typedef struct { uint32_t key; float acc; } Prev;

static Tex T;
static Body B[MAXB];
static PG_Mesh *bmesh[MAXB];
static Shard SHD[MAXSH];
static Fx FX[MAXFX];
static Orb ORB[MAXORB];
static Shock SHK[3];
static Fireball FB[MAXFB];
static Hole HO[MAXHOLE];
static Slot SL[PG_MAX_TOUCH];
static Slash SLASH[6];
static Con CON[MAXCON];
static Prev PREV[MAXCON];
static int ncon, nprev;
static uint32_t gen_counter = 1;
static Cam C;
static int staff = ST_ICE, staff_prev = ST_ICE;
static float staff_pulse, idle_t, aim_x = 640, aim_y = 330, tip_x = 640, tip_y = 360;
static float snd_hit, snd_frz, snd_brk, snd_swl;
static int fx_next, sh_next, orb_next;
static int hint_i = -1;
static PG_Mesh *m_sph, *m_cyl, *m_tor, *m_head_ice, *m_shard, *m_swirl_tor;
static PG_Mesh *m_box, *m_sph8, *m_cone8, *m_cyl8, *m_gable, *m_ground[3], *m_far;
static int ncut_last_a = -1, ncut_last_b = -1;
static PG_V3 g_lat;

/* area state */
static int area, n_orig, nprop, dev_wake, dev_log, dev_log_v;
static const AreaInfo *AI;
static Piece PCS[MAXPIECE];
static Prop PRS[MAXPROP];
static float calm_t, area_time;
static int trans, trans_to;                 /* 0 playing, 1 celebrating, 2 fading out, 3 fading in */
static float trans_t, fade;
static float cam_e[3], cam_t[3], cam_fov;

/* single-button UI */
#define BTN_Y     462.0f
#define BTN_SX    78.0f
#define BTN_AX    882.0f
#define BTN_R     76.0f                 /* hit radius: the 128 px picture plus 12 px of padding */
#define BTN_KEEP  108.0f                /* a finger that started on a button may wander this far */
#define STAFF_COOL 0.6f
#define AREA_HOLD  0.45f
static float btn_cool, swap_t, area_hold_vis, btn_press_s, btn_press_a;

#define WHITE pg_rgb(255, 255, 255)
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline PG_V3 v3(float x, float y, float z) { return pg_v3(x, y, z); }
static inline PG_V3 vadd(PG_V3 a, PG_V3 b) { return pg_v3_add(a, b); }
static inline PG_V3 vsub(PG_V3 a, PG_V3 b) { return pg_v3_sub(a, b); }
static inline PG_V3 vmul(PG_V3 a, float k) { return pg_v3_scale(a, k); }
static inline float vdot(PG_V3 a, PG_V3 b) { return pg_v3_dot(a, b); }
static inline PG_V3 vcross(PG_V3 a, PG_V3 b) { return pg_v3_cross(a, b); }
static inline float vlen(PG_V3 a) { return pg_v3_len(a); }
static inline bool v3ok(PG_V3 a) { return isfinite(a.x) && isfinite(a.y) && isfinite(a.z); }
static inline PG_V3 rnd_dir(void)
{
    PG_V3 d = v3(pg_rand_range(-1, 1), pg_rand_range(-1, 1), pg_rand_range(-1, 1));
    if (vdot(d, d) < 0.01f) d = v3(0, 1, 0);
    return pg_v3_norm(d);
}
static bool snd_ok(float *last, float gap) { float t = pg_time(); if (t - *last < gap) return false; *last = t; return true; }
static inline float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

/* ------------------------------------------------------------------ camera */
static void cam_set(float t)
{
    PG_Camera c;
    c.eye = v3(cam_e[0] + sinf(t * 0.31f) * 22, cam_e[1] + sinf(t * 0.23f) * 5, cam_e[2]);
    c.target = v3(cam_t[0] + sinf(t * 0.31f) * 8, cam_t[1], cam_t[2]);
    c.up = v3(0, 1, 0); c.fov_deg = cam_fov; c.near = 20; c.far = 6000;
    C.cam = c; C.eye = c.eye;
    C.fwd = pg_v3_norm(vsub(c.target, c.eye));
    C.right = pg_v3_norm(vcross(C.fwd, c.up));
    C.up = vcross(C.right, C.fwd);
    C.focal = (PG_H * 0.5f) / tanf(c.fov_deg * 0.5f * PG_PI / 180.0f);
}
static PG_V3 ray_dir(float sx, float sy)
{
    PG_V3 d = vadd(C.fwd, vadd(vmul(C.right, (sx - PG_W * 0.5f) / C.focal), vmul(C.up, (PG_H * 0.5f - sy) / C.focal)));
    return pg_v3_norm(d);
}
static bool project(PG_V3 p, float *sx, float *sy, float *depth)
{
    PG_V3 d = vsub(p, C.eye);
    float z = vdot(d, C.fwd);
    if (z < 20) return false;
    *sx = PG_W * 0.5f + vdot(d, C.right) / z * C.focal;
    *sy = PG_H * 0.5f - vdot(d, C.up) / z * C.focal;
    if (depth) *depth = z;
    return true;
}

/* ------------------------------------------------------------------ particles */
static void fx_add(int kind, PG_V3 p, PG_V3 v, float life, float s0, float s1, PG_Color c, float grav, float drag)
{
    int i = -1;
    for (int k = 0; k < MAXFX; k++) { int j = (fx_next + k) % MAXFX; if (!FX[j].alive) { i = j; break; } }
    if (i < 0) { i = fx_next; }
    fx_next = (i + 1) % MAXFX;
    FX[i] = (Fx){ p, v, life, life, s0, s1, pg_rand_range(0, PG_TAU), pg_rand_range(-3, 3), grav, drag, c, kind, true };
}
static void shard_add(PG_V3 p, PG_V3 v, int mat, float size, PG_Color tint)
{
    int i = -1;
    for (int k = 0; k < MAXSH; k++) { int j = (sh_next + k) % MAXSH; if (!SHD[j].alive) { i = j; break; } }
    if (i < 0) i = sh_next;
    sh_next = (i + 1) % MAXSH;
    float life = pg_rand_range(2.6f, 4.2f);
    SHD[i] = (Shard){ p, v, pg_rand_range(0, PG_TAU), pg_rand_range(0, PG_TAU), pg_rand_range(-9, 9), pg_rand_range(-9, 9), size, life, life, mat, true, tint };
}
static void burst_sparks(PG_V3 p, int n, float speed, PG_Color c, float grav)
{
    for (int i = 0; i < n; i++) {
        PG_V3 d = rnd_dir();
        fx_add(pg_rand() & 1 ? FX_STAR : FX_GLOW, p, vmul(d, pg_rand_range(speed * 0.3f, speed)), pg_rand_range(0.5f, 1.1f), pg_rand_range(10, 22), 2, c, grav, 1.5f);
    }
}

/* ------------------------------------------------------------------ bodies */
static PG_V3 b_world(const Body *b, PG_V3 l) { return v3(b->p.x + b->ax.x * l.x + b->ay.x * l.y + b->az.x * l.z, b->p.y + b->ax.y * l.x + b->ay.y * l.y + b->az.y * l.z, b->p.z + b->ax.z * l.x + b->ay.z * l.y + b->az.z * l.z); }
static PG_V3 b_wdir(const Body *b, PG_V3 l) { return v3(b->ax.x * l.x + b->ay.x * l.y + b->az.x * l.z, b->ax.y * l.x + b->ay.y * l.y + b->az.y * l.z, b->ax.z * l.x + b->ay.z * l.y + b->az.z * l.z); }
static PG_V3 b_local(const Body *b, PG_V3 w) { PG_V3 d = vsub(w, b->p); return v3(vdot(d, b->ax), vdot(d, b->ay), vdot(d, b->az)); }
static PG_V3 b_ldir(const Body *b, PG_V3 w) { return v3(vdot(w, b->ax), vdot(w, b->ay), vdot(w, b->az)); }

static void body_aabb(Body *b)
{
    PG_V3 lo = { 1e9f, 1e9f, 1e9f }, hi = { -1e9f, -1e9f, -1e9f };
    for (int k = 0; k < b->ncv; k++) {
        PG_V3 w = b_world(b, b->cv[k]);
        lo.x = fminf(lo.x, w.x); lo.y = fminf(lo.y, w.y); lo.z = fminf(lo.z, w.z);
        hi.x = fmaxf(hi.x, w.x); hi.y = fmaxf(hi.y, w.y); hi.z = fmaxf(hi.z, w.z);
    }
    b->lo = lo; b->hi = hi; b->aabb_ok = true;
}

static const float DENS[M_COUNT] = {
    0.5f, 0.45f, 2.0f, 1.5f, 0.7f, 0.4f, 1.0f, 2.0f, 1.0f,                      /* crate barrel stone crystal pumpkin plank urn brick ice */
    0.5f, 0.5f, 1.2f, 0.5f, 0.4f, 0.25f, 1.2f, 1.6f, 0.5f, 0.45f, 3.0f, 2.2f,  /* logwall log plaster timber shingle thatch tile slate window door iron grate */
    0.25f, 0.2f, 0.6f, 0.6f, 0.3f, 0.2f, 3.0f, 0.3f                             /* hay awning books sack snow banner gold leaf */
};
static bool is_wood(int m) { return m == M_CRATE || m == M_BARREL || m == M_PLANK || m == M_LOGWALL || m == M_LOG || m == M_TIMBER || m == M_DOOR || m == M_SHINGLE || m == M_HAY || m == M_BOOKS; }

static PG_V3 face_norm(const Face *F)
{
    PG_V3 N = { 0, 0, 0 };
    for (int i = 0; i < F->n; i++) {
        PG_V3 a = F->v[i].p, b = F->v[(i + 1) % F->n].p;
        N.x += (a.y - b.y) * (a.z + b.z); N.y += (a.z - b.z) * (a.x + b.x); N.z += (a.x - b.x) * (a.y + b.y);
    }
    return pg_v3_norm(N);
}

/* derive collision planes, hull vertices, mass and the render mesh from b->poly (origin = centre of mass) */
static bool body_setup(Body *b, int idx)
{
    float vol; PG_V3 cen;
    poly_props(&b->poly, &vol, &cen);
    if (vol < 800.0f) return false;
    b->vol = vol;
    b->nf = b->poly.nf;
    for (int f = 0; f < b->nf; f++) {
        const Face *F = &b->poly.f[f];
        PG_V3 c = { 0, 0, 0 };
        for (int k = 0; k < F->n; k++) c = vadd(c, F->v[k].p);
        c = vmul(c, 1.0f / (float)F->n);
        b->pn[f] = face_norm(F); b->pd[f] = vdot(b->pn[f], c);
    }
    b->ncv = 0;
    float r2 = 0, sum2 = 0;
    /* collision points: every vertex plus points along long edges (an edge resting on a face has no vertex in the middle) */
#define ADDCV(P_) do { PG_V3 p_ = (P_); bool dup = false; \
        for (int j = 0; j < b->ncv; j++) { PG_V3 d_ = vsub(b->cv[j], p_); if (vdot(d_, d_) < 0.25f) { dup = true; break; } } \
        if (!dup && b->ncv < MAXCV) { b->cv[b->ncv++] = p_; float d2 = vdot(p_, p_); sum2 += d2; if (d2 > r2) r2 = d2; } } while (0)
    for (int f = 0; f < b->poly.nf; f++) {
        const Face *F = &b->poly.f[f];
        for (int k = 0; k < F->n; k++) {
            PG_V3 p = F->v[k].p, q = F->v[(k + 1) % F->n].p;
            ADDCV(p);
            float len = vlen(vsub(q, p));
            int ne = len > 50.0f ? (int)(len / 40.0f) : 0;
            for (int e = 1; e <= ne; e++) ADDCV(pg_v3_lerp(p, q, (float)e / (float)(ne + 1)));
        }
    }
#undef ADDCV
    if (b->ncv < 4) return false;
    b->r = sqrtf(r2);
    b->mass = clampf(vol * DENS[b->mat] * 1e-6f, 0.01f, 50.0f);
    b->im = 1.0f / b->mass;
    b->iI = 1.0f / (0.24f * b->mass * (sum2 / (float)b->ncv));
    if (!poly_to_mesh(&b->poly, bmesh[idx])) return false;
    return true;
}

static void body_free(int i) { B[i].alive = false; B[i].gen = ++gen_counter; }
static void wake(int i) { if (B[i].alive) { B[i].asleep = false; B[i].sleep_t = 0; B[i].spin = false; } }

static int body_alloc(void)
{
    for (int i = 0; i < MAXB; i++) if (!B[i].alive) return i;
    return -1;
}

static void shatter(int i, bool icy);
static void crumble(int i);

/* free a slot by crumbling the smallest piece that is not protected */
static int evict_small(int protect_a, int protect_b)
{
    int best = -1; float br = 1e9f;
    for (int i = 0; i < MAXB; i++) {
        if (!B[i].alive || B[i].die > 0 || i == protect_a || i == protect_b) continue;
        float score = B[i].r + (B[i].asleep ? 0.0f : 18.0f) + (B[i].orig ? 40.0f : 0.0f);
        if (score < br) { br = score; best = i; }
    }
    if (best >= 0) { crumble(best); return best; }
    return -1;
}

static void dust_burst(PG_V3 p, float r, int n)
{
    for (int i = 0; i < n; i++) {
        PG_V3 d = rnd_dir();
        fx_add(FX_SMOKE, vadd(p, vmul(d, r * 0.5f)), v3(d.x * 40, fabsf(d.y) * 50 + 20, d.z * 40), pg_rand_range(0.7f, 1.3f), r * 0.5f, r * 1.4f, pg_rgba(170, 160, 150, 120), 0, 1.5f);
    }
}

static void spawn_shards(const Body *b, int n, float spd, bool ice)
{
    float rr = fminf(b->r, 70.0f);
    for (int k = 0; k < n; k++) {
        PG_V3 d = rnd_dir();
        PG_V3 lp = v3(pg_rand_range(-rr, rr) * 0.5f, pg_rand_range(-rr, rr) * 0.5f, pg_rand_range(-rr, rr) * 0.5f);
        PG_V3 p = b_world(b, lp);
        PG_V3 v = vadd(vmul(b->v, 0.6f), vmul(d, pg_rand_range(spd * 0.3f, spd)));
        v.y += 80;
        shard_add(p, v, ice ? M_ICE : b->mat, pg_rand_range(5, 9) + rr * 0.07f, b->tint);
    }
}

static void crumble(int i)
{
    Body *b = &B[i];
    spawn_shards(b, 4 + (int)(b->r / 12), 220, b->frozen > 0);
    dust_burst(b->p, b->r, 3);
    body_free(i);
}

static void shatter(int i, bool icy)
{
    Body *b = &B[i];
    PG_V3 p = b->p; float r = fminf(b->r, 80.0f);
    spawn_shards(b, (int)clampf(8 + r / 6, 8, 20), 420, icy || b->frozen > 0);
    for (int k = 0; k < 6; k++) fx_add(FX_STAR, vadd(p, vmul(rnd_dir(), r * 0.6f)), vmul(rnd_dir(), 160), 0.9f, 22, 3, pg_rgba(190, 235, 255, 255), 80, 1.2f);
    fx_add(FX_GLOW, p, v3(0, 0, 0), 0.4f, r * 1.2f, r * 3.2f, pg_rgba(120, 190, 255, 200), 0, 0);
    dust_burst(p, r, 3);
    if (snd_ok(&snd_brk, 0.09f)) {
        pg_tone(PG_WAVE_NOISE, 5200, 1400, 170, 0.26f);
        pg_tone(PG_WAVE_BELL, pg_note_hz(pg_rand_int(6, 8)), pg_note_hz(pg_rand_int(4, 6)), 380, 0.2f);
    }
    body_free(i);
}

/* ---- what rests on what. A sleeping body wakes as soon as one of its supports is gone or moving. */
static bool sup_broken(const Body *b)
{
    for (int s = 0; s < b->nsup; s++) {
        const Body *o = &B[b->sup[s]];
        if (!o->alive || o->gen != b->supgen[s] || !o->asleep || o->die > 0) return true;
    }
    return false;
}

static void compute_supports(int i)
{
    Body *a = &B[i];
    a->nsup = 0; a->grounded = false;
    const float margin = 1.6f;
    for (int k = 0; k < a->ncv; k++) if (b_world(a, a->cv[k]).y < margin) { a->grounded = true; return; }
    int fb[3], nfb = 0;
    for (int j = 0; j < MAXB && a->nsup < 3; j++) {
        if (j == i || !B[j].alive || B[j].die > 0) continue;
        Body *o = &B[j];
        PG_V3 dd = vsub(a->p, o->p); float rr = a->r + o->r + 3;
        if (vdot(dd, dd) > rr * rr) continue;
        bool up = false, touch = false;
        for (int k = 0; k < a->ncv && !up; k++) {                 /* my vertices against its faces: its face points up -> I rest on it */
            PG_V3 l = b_local(o, b_world(a, a->cv[k]));
            float best = -1e9f; int bf = -1; bool out = false;
            for (int f = 0; f < o->nf; f++) { float s = vdot(o->pn[f], l) - o->pd[f]; if (s > margin) { out = true; break; } if (s > best) { best = s; bf = f; } }
            if (!out && bf >= 0) { touch = true; if (b_wdir(o, o->pn[bf]).y > 0.6f) up = true; }
        }
        for (int k = 0; k < o->ncv && !up; k++) {                 /* its vertices against my faces: my face points down -> it holds me up */
            PG_V3 l = b_local(a, b_world(o, o->cv[k]));
            float best = -1e9f; int bf = -1; bool out = false;
            for (int f = 0; f < a->nf; f++) { float s = vdot(a->pn[f], l) - a->pd[f]; if (s > margin) { out = true; break; } if (s > best) { best = s; bf = f; } }
            if (!out && bf >= 0) { touch = true; if (b_wdir(a, a->pn[bf]).y < -0.6f) up = true; }
        }
        if (up) { a->sup[a->nsup] = j; a->supgen[a->nsup] = o->gen; a->nsup++; }
        else if (touch && nfb < 3) fb[nfb++] = j;
    }
    if (a->nsup == 0) for (int k = 0; k < nfb; k++) { a->sup[k] = fb[k]; a->supgen[k] = B[fb[k]].gen; a->nsup++; }
}

/* ---- pieces -> bodies */
static int lathe_profile(const Piece *p, float (*pr)[2])
{
    float r = p->a, h = p->b, t = p->d;
    switch (p->lv) {
    case LV_BARREL: { static const float k[6][2] = { { 0.72f, -1 }, { 0.92f, -0.74f }, { 1, -0.25f }, { 1, 0.25f }, { 0.92f, 0.74f }, { 0.72f, 1 } }; for (int i = 0; i < 6; i++) { pr[i][0] = k[i][0] * r; pr[i][1] = k[i][1] * h; } return 6; }
    case LV_URN: { static const float k[7][2] = { { 0.42f, -1 }, { 0.8f, -0.67f }, { 1, -0.17f }, { 1, 0.28f }, { 0.8f, 0.67f }, { 0.5f, 0.88f }, { 0.45f, 1 } }; for (int i = 0; i < 7; i++) { pr[i][0] = k[i][0] * r; pr[i][1] = k[i][1] * h; } return 7; }
    case LV_PUMPKIN: { static const float k[7][2] = { { 0.37f, -1 }, { 0.74f, -0.77f }, { 0.95f, -0.35f }, { 1, 0 }, { 0.95f, 0.35f }, { 0.74f, 0.77f }, { 0.37f, 1 } }; for (int i = 0; i < 7; i++) { pr[i][0] = k[i][0] * r; pr[i][1] = k[i][1] * h; } return 7; }
    case LV_BALL: { static const float k[5][2] = { { 0.45f, -1 }, { 0.85f, -0.6f }, { 1, 0 }, { 0.85f, 0.6f }, { 0.45f, 1 } }; for (int i = 0; i < 5; i++) { pr[i][0] = k[i][0] * r; pr[i][1] = k[i][1] * h; } return 5; }
    case LV_BOTTLE: { static const float k[5][2] = { { 0.8f, -1 }, { 1, -0.8f }, { 1, 0 }, { 0.32f, 0.55f }, { 0.32f, 1 } }; for (int i = 0; i < 5; i++) { pr[i][0] = k[i][0] * r; pr[i][1] = k[i][1] * h; } return 5; }
    case LV_BOWL: { static const float k[3][2] = { { 0.5f, -1 }, { 1, 0.4f }, { 0.95f, 1 } }; for (int i = 0; i < 3; i++) { pr[i][0] = k[i][0] * r; pr[i][1] = k[i][1] * h; } return 3; }
    case LV_CRYSTAL: pr[0][0] = r; pr[0][1] = -h; pr[1][0] = r; pr[1][1] = h * 0.3f; pr[2][0] = 0; pr[2][1] = h; return 3;
    case LV_DOME: { static const float k[4][2] = { { 1, -1 }, { 0.92f, -0.1f }, { 0.62f, 0.55f }, { 0, 1 } }; for (int i = 0; i < 4; i++) { pr[i][0] = k[i][0] * r; pr[i][1] = k[i][1] * h; } return 4; }
    case LV_POT: pr[0][0] = r * 0.7f; pr[0][1] = -h; pr[1][0] = r; pr[1][1] = h; return 2;
    case LV_CONE: case LV_FRUSTUM: pr[0][0] = r; pr[0][1] = -h; pr[1][0] = t; pr[1][1] = h; return 2;
    default: pr[0][0] = r; pr[0][1] = -h; pr[1][0] = r; pr[1][1] = h; return 2;
    }
}

static int spawn_piece(int idx, const Piece *p)
{
    int i = body_alloc();
    if (i < 0) return -1;
    Body *b = &B[i];
    memset(b, 0, sizeof *b);
    uint32_t seed = (uint32_t)idx * 7919u + (uint32_t)p->mat * 31u + (uint32_t)area * 101u;
    Poly *P = &b->poly;
    switch (p->kind) {
    case K_PRISM: poly_prism(P, p->pt, p->npt, p->c, p->uvmode, seed); break;
    case K_LATHE: {
        float pr[8][2]; int np = lathe_profile(p, pr);
        int n = p->nside ? p->nside : 12;
        poly_lathe(P, n, pr, np, p->lv == LV_CRYSTAL, p->rsv ? 0.5f / (float)n : 0.0f);
        break; }
    default: {
        float m = fminf(p->a, fminf(p->b, p->c)), bev = fminf(p->bev, 0.42f * m);
        poly_box(P, p->a, p->b, p->c, bev < 0.8f ? 0 : bev, p->uvmode, seed);
        break; }
    }
    float vol; PG_V3 cen;
    poly_props(P, &vol, &cen);
    if (vol < 800.0f) { b->alive = false; return -1; }
    poly_shift(P, vmul(cen, -1));
    b->mat = p->mat; b->tint = p->tint;
    b->ax = p->ax; b->ay = p->ay; b->az = p->az;
    b->p = vadd(p->p, vadd(vmul(p->ax, cen.x), vadd(vmul(p->ay, cen.y), vmul(p->az, cen.z))));
    b->home = b->p;
    if (!body_setup(b, i)) { b->alive = false; return -1; }
    b->alive = true; b->gen = ++gen_counter; b->asleep = true; b->orig = true;
    b->mount = p->mount; b->spin = p->spin; b->sc = p->sc; b->sax = p->sax;
    b->glow = p->glow; b->gcol = p->gcol;
    b->below = -1;
    b->appear = -(0.05f + p->p.y * 0.0016f + pg_randf() * 0.12f);
    return i;
}

/* ------------------------------------------------------------------ rays / picking */
static float ray_body(const Body *b, PG_V3 ro, PG_V3 rd, float pad)
{
    PG_V3 oc = vsub(b->p, ro);
    float tc_ = vdot(oc, rd), d2 = vdot(oc, oc) - tc_ * tc_, R = b->r + pad;
    if (d2 > R * R) return -1;
    PG_V3 o = b_local(b, ro), d = b_ldir(b, rd);
    float t0 = 0, t1 = 1e9f;
    for (int f = 0; f < b->nf; f++) {
        float den = vdot(b->pn[f], d), num = b->pd[f] + pad - vdot(b->pn[f], o);
        if (fabsf(den) < 1e-6f) { if (num < 0) return -1; continue; }
        float t = num / den;
        if (den < 0) { if (t > t0) t0 = t; } else if (t < t1) t1 = t;
        if (t0 > t1) return -1;
    }
    return t0;
}

static int pick_body(float sx, float sy, float pad, float *tout)
{
    PG_V3 rd = ray_dir(sx, sy);
    int best = -1; float bt = 1e9f;
    for (int i = 0; i < MAXB; i++) {
        if (!B[i].alive || B[i].die > 0 || B[i].appear < 0.3f) continue;
        float t = ray_body(&B[i], C.eye, rd, pad);
        if (t >= 0 && t < bt) { bt = t; best = i; }
    }
    if (tout) *tout = bt;
    return best;
}

/* where does the ray under a finger land? first object, else floor, else back wall */
static PG_V3 aim_point(float sx, float sy, int *body)
{
    PG_V3 rd = ray_dir(sx, sy), o = C.eye;
    float t;
    int bi = pick_body(sx, sy, 0, &t);
    if (body) *body = bi;
    if (bi < 0) {
        t = 1500;
        if (rd.y < -0.01f) { float tf = -o.y / rd.y; if (tf < t) t = tf; }
        if (rd.z < -0.01f) { float tw = (-ZBACK - o.z) / rd.z; if (tw < t) t = tw; }
    }
    return vadd(o, vmul(rd, t));
}

/* ------------------------------------------------------------------ slicing */
static bool cut_body(int i, PG_V3 n, float d, float slide, float sep_up, float sep_dn)
{
    ncut_last_a = ncut_last_b = -1;
    Body *b = &B[i];
    static Poly pa, pb;
    PG_V3 nl = b_ldir(b, n);
    float dl = d - vdot(n, b->p);
    if (!poly_split(&b->poly, nl, dl, &pa, &pb)) return false;
    PG_V3 cp[64]; int ncp = g_ncut;
    for (int k = 0; k < ncp; k++) cp[k] = b_world(b, g_cutpts[k]);
    float vol[2]; PG_V3 cen[2];
    poly_props(&pa, &vol[0], &cen[0]); poly_props(&pb, &vol[1], &cen[1]);
    if (vol[0] < b->vol * 0.03f || vol[1] < b->vol * 0.03f) return false;
    int j = body_alloc();
    if (j < 0) { j = evict_small(i, -1); }
    if (j < 0) return false;

    PG_V3 p0 = b->p, v0 = b->v, w0 = b->w, ax = b->ax, ay = b->ay, az = b->az;
    int mat = b->mat; PG_Color tint = b->tint; float fr = b->frozen, sc = b->scorch, app = b->appear, gl = b->glow; PG_Color gc = b->gcol;
    int slot[2] = { i, j };
    Poly *src[2] = { &pa, &pb };
    PG_V3 sl = pg_v3_sub(v3(0, -1, 0), vmul(n, vdot(v3(0, -1, 0), n)));
    float sll = vlen(sl);
    sl = sll > 0.25f ? vmul(sl, 1.0f / sll) : v3(0, 0, 0);
    if (vlen(g_lat) > 0.1f) { sl = vadd(vmul(sl, 0.5f), g_lat); float l2 = vlen(sl); if (l2 > 1e-3f) sl = vmul(sl, 1.0f / l2); }
    bool okh[2] = { true, true };
    for (int h = 0; h < 2; h++) {
        Body *q = &B[slot[h]];
        if (slot[h] != i) memset(q, 0, sizeof *q);
        memcpy(&q->poly, src[h], sizeof(Poly));
        poly_shift(&q->poly, vmul(cen[h], -1));
        q->ax = ax; q->ay = ay; q->az = az; q->mat = mat; q->tint = tint; q->frozen = fr; q->scorch = sc; q->appear = app < 1 ? 1 : app;
        q->glow = gl; q->gcol = gc; q->orig = false; q->spin = false; q->mount = false; q->nsup = 0; q->grounded = false;
        PG_V3 off = vadd(vadd(vmul(ax, cen[h].x), vmul(ay, cen[h].y)), vmul(az, cen[h].z));
        q->p = vadd(p0, off);
        q->p = vadd(q->p, vmul(n, h == 0 ? 5.0f : -5.0f));
        q->v = vadd(v0, vcross(w0, off));
        q->w = w0;
        PG_V3 sp = h == 0 ? vadd(vmul(n, sep_up), vmul(sl, slide)) : vmul(n, -sep_dn);
        q->v = vadd(q->v, sp);
        q->w = vadd(q->w, vmul(vcross(n, rnd_dir()), h == 0 ? 1.2f : 0.6f));
        q->below = -1;
        okh[h] = body_setup(q, slot[h]);
        q->alive = true; q->gen = ++gen_counter; q->asleep = false;
        if (!okh[h]) q->alive = false;
    }
    ncut_last_a = okh[0] ? i : -1; ncut_last_b = okh[1] ? j : -1;
    for (int h = 0; h < 2; h++) {
        if (okh[h] && B[slot[h]].r < 12.0f) { crumble(slot[h]); if (h == 0) ncut_last_a = -1; else ncut_last_b = -1; }
    }
    int stars = ncp > 8 ? 8 : ncp;
    for (int k = 0; k < stars; k++) {
        fx_add(FX_STAR, cp[k], vmul(rnd_dir(), 70), 0.8f, 18, 2, pg_rgb(210, 250, 255), 40, 1.5f);
        if (k % 2 == 0) fx_add(FX_GLOW, cp[k], v3(0, 0, 0), 0.45f, 36, 6, pg_rgba(120, 230, 255, 220), 0, 0);
    }
    return true;
}

static int do_cut(float x0, float y0, float x1, float y1)
{
    PG_V3 d0 = ray_dir(x0, y0), d1 = ray_dir(x1, y1);
    PG_V3 n = vcross(d0, d1);
    if (vlen(n) < 1e-5f) return 0;
    n = pg_v3_norm(n);
    if (fabsf(n.y) > 0.25f) { if (n.y < 0) n = vmul(n, -1); } else if (n.x < 0) n = vmul(n, -1);
    float d = vdot(n, C.eye);
    g_lat = vmul(vsub(d1, d0), (y1 >= y0 ? 1.0f : -1.0f)); g_lat = pg_v3_norm(g_lat);
    bool was[MAXB];
    for (int i = 0; i < MAXB; i++) was[i] = B[i].alive && B[i].die <= 0 && B[i].appear >= 0.5f;
    int cuts = 0;
    float segx = x1 - x0, segy = y1 - y0, sl2 = segx * segx + segy * segy;
    for (int i = 0; i < MAXB; i++) {
        if (!was[i] || !B[i].alive) continue;
        Body *b = &B[i];
        float s = vdot(n, b->p) - d;
        if (fabsf(s) > b->r * 0.98f) continue;
        float sx, sy, dep;
        if (!project(b->p, &sx, &sy, &dep)) continue;
        float t = clampf(((sx - x0) * segx + (sy - y0) * segy) / sl2, -0.15f, 1.15f);
        float dx = sx - (x0 + segx * t), dy = sy - (y0 + segy * t);
        float rpx = b->r * C.focal / dep;
        if (sqrtf(dx * dx + dy * dy) > rpx * 0.95f + 8) continue;
        if (cut_body(i, n, d, 300, 140, 70)) cuts++;
    }
    if (cuts) {
        pg_tone(PG_WAVE_NOISE, 4200, 900, 150, 0.2f);
        pg_sfx_whoosh(0.22f);
        pg_tone(PG_WAVE_BELL, pg_note_hz(7), pg_note_hz(7) * 0.99f, 420, 0.15f);
    }
    return cuts;
}

/* a random blast fracture through a body */
static void blast_cut(int i, PG_V3 center, float strength)
{
    Body *b = &B[i];
    PG_V3 n = rnd_dir();
    PG_V3 q = pg_v3_lerp(b->p, center, 0.2f);
    g_lat = v3(0, 0, 0);
    if (!cut_body(i, n, vdot(n, q), 0, 0, 0)) return;
    int arr[2] = { ncut_last_a, ncut_last_b };
    for (int k = 0; k < 2; k++) {
        if (arr[k] < 0 || !B[arr[k]].alive) continue;
        Body *h = &B[arr[k]];
        PG_V3 dir = pg_v3_norm(vadd(vsub(h->p, center), v3(0, 25, 0)));
        h->v = vadd(h->v, vmul(dir, strength * pg_rand_range(0.8f, 1.2f)));
        h->w = vadd(h->w, vmul(rnd_dir(), 6));
    }
}

static void impulse(int i, PG_V3 dv, float spin)
{
    Body *b = &B[i];
    wake(i);
    b->v = vadd(b->v, dv);
    b->w = vadd(b->w, vmul(rnd_dir(), spin));
}

/* ------------------------------------------------------------------ spells */
static void freeze_body(int i)
{
    Body *b = &B[i];
    float r = fminf(b->r, 80.0f);
    b->frozen = 1;
    for (int k = 0; k < 9; k++) fx_add(FX_STAR, vadd(b->p, vmul(rnd_dir(), r * 0.7f)), vmul(rnd_dir(), 90), 1.0f, 22, 4, pg_rgba(200, 240, 255, 255), 40, 1.2f);
    fx_add(FX_GLOW, b->p, v3(0, 0, 0), 0.6f, r * 1.3f, r * 3.0f, pg_rgba(90, 170, 255, 210), 0, 0);
    fx_add(FX_RING, b->p, v3(0, 0, 0), 0.6f, r * 0.8f, r * 3.0f, pg_rgba(170, 225, 255, 255), 0, 0);
    if (snd_ok(&snd_frz, 0.14f)) {
        pg_tone(PG_WAVE_BELL, pg_note_hz(8), pg_note_hz(9), 320, 0.18f);
        pg_sfx_sparkle(0.18f);
    }
}

static void staff_tip_world(PG_V3 *tip);

static void ice_touch(float sx, float sy, bool is_down, int ticks)
{
    float t;
    int i = pick_body(sx, sy, 12, &t);
    PG_V3 tip; staff_tip_world(&tip);
    if (i >= 0) {
        PG_V3 hit = vadd(C.eye, vmul(ray_dir(sx, sy), t));
        for (int k = 1; k <= 7; k++) fx_add(FX_GLOW, pg_v3_lerp(tip, hit, (float)k / 8.0f), v3(0, 0, 0), 0.18f, 26, 8, pg_rgba(150, 220, 255, 230), 0, 0);
        staff_pulse = 1;
        if (B[i].frozen > 0) { if (is_down) shatter(i, true); }
        else freeze_body(i);
    } else if (is_down || ticks % 5 == 0) {
        PG_V3 hit = aim_point(sx, sy, NULL);
        for (int k = 0; k < 3; k++) fx_add(FX_STAR, hit, vmul(rnd_dir(), 80), 0.6f, 16, 2, pg_rgba(170, 225, 255, 255), 30, 1.5f);
        fx_add(FX_GLOW, hit, v3(0, 0, 0), 0.3f, 20, 60, pg_rgba(110, 190, 255, 160), 0, 0);
    }
}

static void fire_launch(float sx, float sy)
{
    int slot = -1;
    for (int i = 0; i < MAXFB; i++) if (!FB[i].on) { slot = i; break; }
    if (slot < 0) return;
    PG_V3 tip; staff_tip_world(&tip);
    PG_V3 target = aim_point(sx, sy, NULL);
    float T_ = 0.5f;
    PG_V3 v = vmul(vsub(target, tip), 1.0f / T_);
    v.y += 0.5f * 450.0f * T_;
    FB[slot] = (Fireball){ true, tip, v, 0 };
    staff_pulse = 1;
    pg_sfx_whoosh(0.3f);
    pg_tone(PG_WAVE_TRI, 220, 90, 260, 0.18f);
}

static void fire_explode(PG_V3 p)
{
    const float R = 135;
    int budget = 3;
    for (int i = 0; i < MAXB; i++) {
        if (!B[i].alive || B[i].die > 0) continue;
        Body *b = &B[i];
        float d = vlen(vsub(b->p, p)) - b->r * 0.5f;
        if (d >= R) continue;
        float f = clampf(1.0f - (d < 0 ? 0 : d) / R, 0, 1);
        PG_V3 dir = pg_v3_norm(vadd(vsub(b->p, p), v3(0, 35, 0)));
        float sz = 70.0f / (b->r + 30.0f);
        b->scorch = clampf(b->scorch + f * 0.9f, 0, 1);
        b->burn = 1.6f;
        if (b->frozen > 0 && f > 0.3f) { shatter(i, true); continue; }
        if (f > 0.82f && b->r < 30) { crumble(i); continue; }
        impulse(i, vmul(dir, 560 * f * sz), 6 * f);
        if (f > 0.5f && b->r > 22 && budget > 0) { budget--; blast_cut(i, p, 160 * f); }
    }
    for (int k = 0; k < MAXSH; k++) if (SHD[k].alive) {
        PG_V3 dd = vsub(SHD[k].p, p); float d = vlen(dd);
        if (d < R) SHD[k].v = vadd(SHD[k].v, vmul(pg_v3_norm(dd), 500 * (1 - d / R)));
    }
    fx_add(FX_BIG, p, v3(0, 0, 0), 0.5f, 60, 330, pg_rgba(255, 150, 50, 230), 0, 0);
    fx_add(FX_BIG, p, v3(0, 0, 0), 0.35f, 40, 190, pg_rgba(255, 235, 150, 255), 0, 0);
    fx_add(FX_RING, p, v3(0, 0, 0), 0.5f, 40, 380, pg_rgba(255, 190, 110, 255), 0, 0);
    for (int k = 0; k < 26; k++) {
        PG_V3 d = rnd_dir(); d.y = fabsf(d.y) * 0.8f + 0.2f;
        fx_add(pg_rand() & 1 ? FX_GLOW : FX_STAR, p, vmul(d, pg_rand_range(120, 520)), pg_rand_range(0.7f, 1.5f), pg_rand_range(10, 24), 2, pg_rgba(255, (uint8_t)pg_rand_range(120, 210), 60, 255), 380, 1.3f);
    }
    for (int k = 0; k < 7; k++) fx_add(FX_SMOKE, vadd(p, vmul(rnd_dir(), 40)), v3(pg_rand_range(-30, 30), pg_rand_range(40, 120), pg_rand_range(-30, 30)), pg_rand_range(1.0f, 1.8f), 50, 130, pg_rgba(70, 60, 60, 150), 0, 1.0f);
    pg_tone(PG_WAVE_NOISE, 1600, 160, 420, 0.36f);
    pg_tone(PG_WAVE_SINE, 120, 42, 520, 0.45f);
}

static void fireballs_update(void)
{
    for (int i = 0; i < MAXFB; i++) {
        Fireball *f = &FB[i];
        if (!f->on) continue;
        f->t += PG_DT;
        f->v.y -= 450 * PG_DT;
        PG_V3 np = vadd(f->p, vmul(f->v, PG_DT));
        bool hit = false;
        if (np.y < 6 || np.z < -ZBACK - 20 || np.x < -XB - 30 || np.x > XB + 30 || np.z > 520 || f->t > 1.6f) hit = true;
        for (int k = 0; k < MAXB && !hit; k++) {
            Body *b = &B[k];
            if (!b->alive || b->die > 0 || b->appear < 0.3f) continue;
            if (vlen(vsub(b->p, np)) > b->r + 14) continue;
            PG_V3 l = b_local(b, np); bool in = true;
            for (int q = 0; q < b->nf; q++) if (vdot(b->pn[q], l) - b->pd[q] > 14) { in = false; break; }
            if (in) hit = true;
        }
        for (int k = 0; k < 2; k++) fx_add(FX_GLOW, vadd(f->p, vmul(f->v, PG_DT * (float)k * 0.5f)), v3(pg_rand_range(-30, 30), pg_rand_range(-10, 40), pg_rand_range(-30, 30)), 0.45f, 34, 6, pg_rgba(255, (uint8_t)pg_rand_range(90, 170), 40, 230), 120, 1.0f);
        f->p = np;
        if (hit) { if (np.y < 6) np.y = 6; fire_explode(np); f->on = false; }
    }
}

/* ---- black hole: physics. The look is in hole.c; here matter is pulled round and in, and fed into the disc as orbs. */
static float hole_rh(float t) { return 16.0f + 48.0f * smooth01(t / 3.4f); }
static float hole_rp(float t) { return 150.0f + 190.0f * smooth01(t / 2.5f); }

static void hole_view(const Hole *h, HoleView *v)
{
    v->p = h->p; v->rh = h->rh; v->t = h->t;
    hole_frame(C.eye, C.fwd, C.right, C.up, h->p, &v->X, &v->N, &v->W, &v->U, &v->F);
}

static void orb_add(int hole, int kind, float r, float th, float y, float life, float size)
{
    int i = -1;
    for (int k = 0; k < MAXORB; k++) { int j = (orb_next + k) % MAXORB; if (!ORB[j].alive) { i = j; break; } }
    if (i < 0) i = orb_next;
    orb_next = (i + 1) % MAXORB;
    ORB[i] = (Orb){ true, hole, kind, r, th, y, life, life, size };
}

/* matter at world position q falling in: a few bright orbs in the disc plane at that angle */
static void feed_disc(int hi, PG_V3 q, int n)
{
    HoleView v; hole_view(&HO[hi], &v);
    PG_V3 rel = vsub(q, HO[hi].p);
    float th = atan2f(vdot(rel, v.W), vdot(rel, v.X));
    for (int k = 0; k < n; k++) orb_add(hi, 1, HO[hi].rh * pg_rand_range(2.4f, 3.6f), th + pg_rand_range(-0.5f, 0.5f), pg_rand_range(-0.2f, 0.2f) * HO[hi].rh, pg_rand_range(1.0f, 1.8f), pg_rand_range(7, 12));
}

static void hole_explode(Hole *h)
{
    float tt = clampf(h->t / 3.0f, 0, 1);
    float E = clampf(520 + 620 * tt + h->swallowed * 5, 520, 1700);
    float Re = 330 + 200 * tt;
    PG_V3 p = h->p;
    int budget = 4;
    for (int i = 0; i < MAXB; i++) {
        Body *b = &B[i];
        if (!b->alive || b->die > 0) continue;
        float d = vlen(vsub(b->p, p));
        if (d > Re + b->r) continue;
        float f = clampf(1.0f - d / (Re + b->r), 0.05f, 1);
        PG_V3 dir = pg_v3_norm(vadd(vsub(b->p, p), v3(pg_rand_range(-10, 10), 30, -60)));
        if (b->frozen > 0 && f > 0.4f) { shatter(i, true); continue; }
        impulse(i, vmul(dir, E * f * (70.0f / (b->r + 35.0f))), 6 * f);
        if (f > 0.6f && b->r > 22 && budget > 0) { budget--; blast_cut(i, p, 220 * f); }
    }
    for (int k = 0; k < MAXSH; k++) if (SHD[k].alive) {
        PG_V3 dd = vsub(SHD[k].p, p); float d = vlen(dd);
        if (d < Re) SHD[k].v = vadd(SHD[k].v, vmul(pg_v3_norm(dd), E * 0.8f * (1 - d / Re)));
    }
    int n = (int)clampf(8.0f + (float)h->nmat * 2.0f + h->swallowed * 0.1f, 8, 30);
    for (int k = 0; k < n; k++) {
        int mat = h->nmat > 0 ? h->mats[pg_rand() % (uint32_t)h->nmat] : pg_rand_int(0, M_ICE - 1);
        shard_add(p, vmul(rnd_dir(), pg_rand_range(300, 800)), mat, pg_rand_range(6, 12), WHITE);
    }
    /* release: an expanding shock ring (flat in the disc plane and camera-facing), flung matter and sparks. No full-screen flash. */
    for (int k = 0; k < 3; k++) if (!SHK[k].on) {
        HoleView v; hole_view(h, &v);
        SHK[k] = (Shock){ true, p, v.X, v.W, 0, Re * 1.15f };
        break;
    }
    fx_add(FX_RING, p, v3(0, 0, 0), 0.8f, 20, 480, pg_rgba(255, 236, 190, 255), 0, 0);
    fx_add(FX_RING, p, v3(0, 0, 0), 1.0f, 14, 340, pg_rgba(255, 170, 90, 230), 0, 0);
    fx_add(FX_BIG, p, v3(0, 0, 0), 0.5f, 40, 180, pg_rgba(255, 190, 120, 130), 0, 0);
    for (int k = 0; k < 28; k++) fx_add(pg_rand() & 1 ? FX_GLOW : FX_STAR, p, vmul(rnd_dir(), pg_rand_range(150, 600)), pg_rand_range(0.7f, 1.4f), pg_rand_range(10, 20), 2, pg_rgba(255, (uint8_t)pg_rand_range(170, 230), (uint8_t)pg_rand_range(90, 160), 255), 100, 1.3f);
    pg_tone(PG_WAVE_SINE, 150, 40, 600, 0.45f);
    pg_tone(PG_WAVE_NOISE, 700, 120, 420, 0.18f);
    h->on = false;
    for (int k = 0; k < MAXORB; k++) if (ORB[k].alive && ORB[k].hole == (int)(h - HO)) ORB[k].alive = false;
}

static void holes_update(void)
{
    for (int hi = 0; hi < MAXHOLE; hi++) {
        Hole *h = &HO[hi];
        if (!h->on) continue;
        h->t += PG_DT;
        h->rh = hole_rh(h->t);
        float core = h->rh * 1.1f, Rp = hole_rp(h->t);
        if (h->t > 6.5f) { hole_explode(h); continue; }
        /* follow the finger */
        const PG_Touch *t = pg_touches();
        if (h->slot >= 0 && t[h->slot].state != PG_TOUCH_NONE) {
            PG_V3 rd = ray_dir(t[h->slot].x, t[h->slot].y);
            float den = vdot(rd, C.fwd);
            PG_V3 target = vadd(C.eye, vmul(rd, h->depth / (den > 0.2f ? den : 0.2f)));
            target.y = clampf(target.y, 50, 340); target.x = clampf(target.x, -XB + 30, XB - 30); target.z = clampf(target.z, -ZBACK + 30, ZFRONT - 30);
            h->p = pg_v3_lerp(h->p, target, 0.2f);
        }
        HoleView hv; hole_view(h, &hv);
        for (int i = 0; i < MAXB; i++) {
            Body *b = &B[i];
            if (!b->alive || b->die > 0) continue;
            PG_V3 dd = vsub(h->p, b->p); float d = vlen(dd);
            if (d > Rp + b->r) continue;
            float s = clampf(1.0f - d / (Rp + b->r), 0, 1);
            wake(i);
            PG_V3 dir = vmul(dd, 1.0f / (d + 1.0f));
            PG_V3 tang = pg_v3_norm(vcross(hv.N, vmul(dir, -1)));        /* round the hole in the sense the disc turns */
            float a = 2800 * s * s + 260 * s;
            b->v = vadd(b->v, vmul(dir, a * PG_DT));
            b->v = vadd(b->v, vmul(tang, a * 0.55f * PG_DT));
            b->v.y += 380 * s * PG_DT;
            b->v = vmul(b->v, 1.0f - 2.5f * s * PG_DT);
            if (d < core + b->r * 0.3f + 8) {
                b->die = 0.3f; b->swallowing = true; b->swallow = h->p;
                h->energy += b->r; h->swallowed += b->r;
                if (h->nmat < 24) h->mats[h->nmat++] = b->mat;
                feed_disc(hi, b->p, 2 + (int)(b->r / 24));
                if (snd_ok(&snd_swl, 0.16f)) pg_tone(PG_WAVE_SINE, 260, 90, 200, 0.16f);
            }
        }
        for (int k = 0; k < MAXSH; k++) {
            Shard *s = &SHD[k];
            if (!s->alive) continue;
            PG_V3 dd = vsub(h->p, s->p); float d = vlen(dd);
            if (d > Rp) continue;
            float sc = 1.0f - d / Rp;
            PG_V3 dir = vmul(dd, 1.0f / (d + 1.0f));
            s->v = vadd(s->v, vadd(vmul(dir, 3600 * sc * sc * PG_DT), vmul(pg_v3_norm(vcross(hv.N, vmul(dir, -1))), 1500 * sc * PG_DT)));
            s->v = vmul(s->v, 1.0f - 3.0f * sc * PG_DT);
            if (d < core + 6) { s->alive = false; h->swallowed += 1; if (h->nmat < 24) h->mats[h->nmat++] = s->mat; if ((pg_ticks() & 1) == 0) feed_disc(hi, s->p, 1); }
        }
        /* dust drifting in from far out, spiralling */
        if (pg_ticks() % 2 == 0) orb_add(hi, 0, h->rh * pg_rand_range(4.5f, 8.5f), pg_rand_range(0, PG_TAU), pg_rand_range(-0.5f, 0.5f) * h->rh, pg_rand_range(2.0f, 3.4f), pg_rand_range(3.5f, 6.5f));
        /* a gentle pull on the sky: handled in the draw (stars drift tangentially) */
    }
    for (int i = 0; i < MAXORB; i++) {
        Orb *o = &ORB[i];
        if (!o->alive) continue;
        Hole *h = &HO[o->hole];
        if (!h->on) { o->alive = false; continue; }
        o->life -= PG_DT;
        float rh = h->rh;
        if (o->life <= 0 || o->r < rh * 1.12f) { o->alive = false; continue; }
        float w = 2.6f * powf(rh / o->r, 1.5f) * (o->kind ? 1.25f : 1.0f);          /* Keplerian: inner turns faster */
        o->th += w * PG_DT * 3.0f;
        o->r -= (10.0f + 70.0f * powf(rh / o->r, 2.0f) * (o->kind ? 2.0f : 1.0f)) * PG_DT;
        o->y *= 1.0f - 1.6f * PG_DT;
    }
    for (int k = 0; k < 3; k++) if (SHK[k].on) { SHK[k].t += PG_DT; if (SHK[k].t > 0.9f) SHK[k].on = false; }
}

/* ------------------------------------------------------------------ physics */
static const float PLN[5][4] = { { 0, 1, 0, 0 }, { 1, 0, 0, -XB }, { -1, 0, 0, -XB }, { 0, 0, 1, -ZBACK }, { 0, 0, -1, -ZFRONT } };

static int prev_cmp(const void *pa, const void *pb) { uint32_t a = ((const Prev *)pa)->key, b = ((const Prev *)pb)->key; return a < b ? -1 : a > b ? 1 : 0; }

/* key = (body a, body b, vertex id): the same physical contact point across frames, so its impulse can be warm-started */
static void add_con(int a, int b, PG_V3 pt, PG_V3 n, float depth, uint32_t vid)
{
    if (ncon >= MAXCON) return;
    Con *c = &CON[ncon++];
    memset(c, 0, sizeof *c);
    c->a = a; c->b = b; c->pt = pt; c->n = n; c->depth = depth;
    c->key = ((uint32_t)a << 20) | ((uint32_t)(b + 1) << 10) | (vid & 1023u);
    if (nprev > 0) {
        Prev q = { c->key, 0 };
        const Prev *f = bsearch(&q, PREV, (size_t)nprev, sizeof(Prev), prev_cmp);
        if (f) c->acc0 = f->acc;
    }
}

/* Contacts of X's vertices into Y. The contact normal is one face of Y for the whole pair: the face X penetrates least
 * (a separating-axis style choice), not a different "shallowest" face per vertex. Stacked boxes put their corners exactly on
 * the edge of the box below, where per-vertex choices pick side faces and the stack sinks through itself. */
static void pair_verts(int x, int y)
{
    Body *X = &B[x], *Y = &B[y];
    if (X->ncv > MAXCV) return;
    float wl[MAXCV][3]; bool have[MAXCV];                  /* X's vertices in Y's frame, made on demand */
    memset(have, 0, (size_t)X->ncv);
#define WL(k) (have[k] ? wl[k] : (have[k] = true, ({ PG_V3 l_ = b_local(Y, b_world(X, X->cv[k])); wl[k][0] = l_.x; wl[k][1] = l_.y; wl[k][2] = l_.z; wl[k]; })))
    /* the face turned most toward X goes first: it usually wins, and every later face can stop at its first vertex that is deeper */
    PG_V3 toX = b_ldir(Y, vsub(X->p, Y->p));
    int f0 = 0; float bd = -1e9f;
    for (int f = 0; f < Y->nf; f++) { float d = vdot(Y->pn[f], toX); if (d > bd) { bd = d; f0 = f; } }
    int bf = -1; float bm = -1e9f;
    float tl = sqrtf(vdot(toX, toX)) * 0.3f;
    for (int q = 0; q < Y->nf; q++) {
        int f = q == 0 ? f0 : (q - 1 < f0 ? q - 1 : q);
        if (q > 0 && vdot(Y->pn[f], toX) < -tl) continue;      /* a face turned away from X cannot be the shallowest */
        PG_V3 n = Y->pn[f]; float mn = 1e9f; bool worse = false;
        for (int k = 0; k < X->ncv; k++) {
            const float *l = WL(k);
            float s = n.x * l[0] + n.y * l[1] + n.z * l[2] - Y->pd[f];
            if (s < mn) { mn = s; if (mn < bm) { worse = true; break; } }
        }
        if (worse) continue;
        if (mn > 0.4f) return;                             /* a separating plane: no contact at all */
        if (mn > bm) { bm = mn; bf = f; }                  /* least penetration over the faces */
    }
    if (bf < 0) return;
    PG_V3 nw = b_wdir(Y, Y->pn[bf]);
    int found = 0;
    for (int k = 0; k < X->ncv; k++) {
        const float *l = WL(k);
        bool in = true;
        for (int f = 0; f < Y->nf; f++) { float s = Y->pn[f].x * l[0] + Y->pn[f].y * l[1] + Y->pn[f].z * l[2] - Y->pd[f]; if (s > 0.4f) { in = false; break; } }
        if (!in) continue;
        float sd = Y->pn[bf].x * l[0] + Y->pn[bf].y * l[1] + Y->pn[bf].z * l[2] - Y->pd[bf];
        add_con(x, y, b_world(X, X->cv[k]), nw, -sd, (uint32_t)k);
        if (++found >= 8) break;
    }
#undef WL
}

static void apply_forces(Body *b)
{
    b->v.y -= GRAV * PG_DT;
    float damp = 1.0f - 0.12f * PG_DT;
    b->v = vmul(b->v, damp);
    b->w = vmul(b->w, 1.0f - 0.35f * PG_DT);
    float sp = vlen(b->v); if (sp > 1500) b->v = vmul(b->v, 1500 / sp);
    float ws = vlen(b->w); if (ws > 16) b->w = vmul(b->w, 16 / ws);
}

static void move_body(Body *b)
{
    b->p = vadd(b->p, vmul(b->v, PG_DT));
    PG_V3 *ax[3] = { &b->ax, &b->ay, &b->az };
    for (int k = 0; k < 3; k++) *ax[k] = vadd(*ax[k], vmul(vcross(b->w, *ax[k]), PG_DT));
    b->ax = pg_v3_norm(b->ax);
    b->az = pg_v3_norm(vsub(b->az, vmul(b->ax, vdot(b->ax, b->az))));
    b->ay = vcross(b->az, b->ax);
}

static PG_V3 rot_about(PG_V3 v, PG_V3 k, float c, float s) { return vadd(vadd(vmul(v, c), vmul(vcross(k, v), s)), vmul(k, vdot(k, v) * (1 - c))); }

/* windmill sails turn while they sit asleep */
static void spin_step(Body *b)
{
    float a = 0.42f * PG_DT, c = cosf(a), s = sinf(a);
    PG_V3 rel = vsub(b->p, b->sc);
    b->p = vadd(b->sc, rot_about(rel, b->sax, c, s));
    b->ax = rot_about(b->ax, b->sax, c, s); b->ay = rot_about(b->ay, b->sax, c, s); b->az = rot_about(b->az, b->sax, c, s);
}

static int con_cmp(const void *pa, const void *pb)
{
    float ya = ((const Con *)pa)->pt.y, yb = ((const Con *)pb)->pt.y;
    return ya < yb ? -1 : ya > yb ? 1 : 0;
}

static void physics(void)
{
    const bool slow = pg_frame_ms() > 12.0f;          /* the Pi is struggling: settle and sleep sooner */
    for (int i = 0; i < MAXB; i++) {
        Body *b = &B[i];
        if (!b->alive) continue;
        b->age += PG_DT;
        if (b->appear < 1) { b->appear += PG_DT / 0.7f; if (b->appear > 1) b->appear = 1; }
        if (b->die > 0) {
            b->die -= PG_DT;
            if (b->swallowing) b->p = pg_v3_lerp(b->p, b->swallow, 0.3f);
            if (b->die <= 0) { if (!b->swallowing) burst_sparks(b->p, 3, 90, pg_rgba(210, 190, 160, 255), 0); body_free(i); }
            continue;
        }
        if (b->burn > 0) {
            b->burn -= PG_DT;
            if ((pg_ticks() + (uint64_t)i) % 6 == 0) fx_add(FX_GLOW, vadd(b->p, vmul(rnd_dir(), fminf(b->r, 60) * 0.6f)), v3(pg_rand_range(-12, 12), pg_rand_range(30, 80), pg_rand_range(-12, 12)), 0.8f, 16, 4, pg_rgba(255, 130, 40, 220), -60, 0.5f);
        }
        if (b->asleep) {
            if (b->appear >= 1) {
                if (b->spin) spin_step(b);
                if (b->nsup > 0 && !b->grounded && sup_broken(b)) wake(i);
            }
            continue;
        }
        if (!v3ok(b->p) || !v3ok(b->v) || !v3ok(b->w)) { body_free(i); continue; }
        apply_forces(b);
        b->gnd = false; b->below = -1; b->impact = 0;
    }
    ncon = 0;
    for (int i = 0; i < MAXB; i++) {
        Body *b = &B[i];
        if (!b->alive || b->die > 0 || b->asleep) continue;
        for (int k = 0; k < b->ncv; k++) {
            PG_V3 w = b_world(b, b->cv[k]);
            for (int p = 0; p < 5; p++) {
                float s = PLN[p][0] * w.x + PLN[p][1] * w.y + PLN[p][2] * w.z - PLN[p][3];
                if (s < 0.4f) add_con(i, -1, w, v3(PLN[p][0], PLN[p][1], PLN[p][2]), -s, (uint32_t)(k * 5 + p));
            }
        }
    }
    for (int i = 0; i < MAXB; i++) {
        Body *b = &B[i];
        if (!b->alive || b->die > 0) continue;
        if (!b->asleep || b->spin || !b->aabb_ok) body_aabb(b);
    }
    int pairs = 0;
    for (int i = 0; i < MAXB; i++) {
        Body *a = &B[i];
        if (!a->alive || a->die > 0) continue;
        for (int j = i + 1; j < MAXB; j++) {
            Body *b = &B[j];
            if (!b->alive || b->die > 0) continue;
            if (a->asleep && b->asleep) continue;
            if (a->hi.x + 1.5f < b->lo.x || b->hi.x + 1.5f < a->lo.x || a->hi.y + 1.5f < b->lo.y || b->hi.y + 1.5f < a->lo.y ||
                a->hi.z + 1.5f < b->lo.z || b->hi.z + 1.5f < a->lo.z) continue;
            if (a->asleep || b->asleep) {
                int sl = a->asleep ? i : j;
                float sp = vlen(a->asleep ? b->v : a->v);
                if (sp > 140) wake(sl);
            }
            if (++pairs > 900) break;
            pair_verts(i, j); pair_verts(j, i);
        }
    }
    /* solver: contacts are solved lowest first (alternating the direction) so support propagates up a stack quickly */
    qsort(CON, (size_t)ncon, sizeof(Con), con_cmp);
    for (int c = 0; c < ncon; c++) {
        Con *k = &CON[c];
        Body *a = &B[k->a], *b = k->b >= 0 ? &B[k->b] : NULL;
        k->ra = vsub(k->pt, a->p); k->rb = b ? vsub(k->pt, b->p) : v3(0, 0, 0);
        float ima = a->asleep ? 0 : a->im, iia = a->asleep ? 0 : a->iI;
        float imb = b && !b->asleep ? b->im : 0, iib = b && !b->asleep ? b->iI : 0;
        PG_V3 rn_a = vcross(k->ra, k->n), rn_b = vcross(k->rb, k->n);
        float kk = ima + imb + vdot(rn_a, rn_a) * iia + vdot(rn_b, rn_b) * iib;
        k->kinv = kk > 1e-9f ? 1.0f / kk : 0;
        PG_V3 va = vadd(a->v, vcross(a->w, k->ra)), vb = b ? vadd(b->v, vcross(b->w, k->rb)) : v3(0, 0, 0);
        float vn = vdot(vsub(va, vb), k->n);
        float e = a->frozen > 0 ? 0.05f : a->mat == M_PUMPKIN ? 0.3f : 0.15f;
        k->bias = vn < -150 ? -e * vn : 0;
        if (vn < -90) { if (-vn > a->impact) a->impact = -vn; if (b && -vn > b->impact) b->impact = -vn; }
        if (k->acc0 > 0 && vn > -150) {       /* warm start: re-apply last frame's support impulse */
            float w0 = k->acc0 * 0.9f; k->acc = w0;
            PG_V3 P = vmul(k->n, w0);
            if (!a->asleep) { a->v = vadd(a->v, vmul(P, ima)); a->w = vadd(a->w, vmul(vcross(k->ra, P), iia)); }
            if (b && !b->asleep) { b->v = vsub(b->v, vmul(P, imb)); b->w = vsub(b->w, vmul(vcross(k->rb, P), iib)); }
        }
    }
    int iters = ncon > 500 ? 6 : 10;
    for (int it = 0; it < iters; it++)
        for (int ci = 0; ci < ncon; ci++) {
            int c = (it & 1) ? ncon - 1 - ci : ci;
            Con *k = &CON[c];
            Body *a = &B[k->a], *b = k->b >= 0 ? &B[k->b] : NULL;
            bool sa = a->asleep, sb = !b || b->asleep;
            float ima = sa ? 0 : a->im, iia = sa ? 0 : a->iI, imb = sb ? 0 : b->im, iib = sb ? 0 : b->iI;
            PG_V3 va = vadd(a->v, vcross(a->w, k->ra)), vb = b ? vadd(b->v, vcross(b->w, k->rb)) : v3(0, 0, 0);
            PG_V3 vr = vsub(va, vb);
            float vn = vdot(vr, k->n);
            float jn = (k->bias - vn) * k->kinv;
            float na = k->acc + jn; if (na < 0) na = 0;
            jn = na - k->acc; k->acc = na;
            PG_V3 P = vmul(k->n, jn);
            if (!sa) { a->v = vadd(a->v, vmul(P, ima)); a->w = vadd(a->w, vmul(vcross(k->ra, P), iia)); }
            if (!sb) { b->v = vsub(b->v, vmul(P, imb)); b->w = vsub(b->w, vmul(vcross(k->rb, P), iib)); }
            /* friction */
            va = vadd(a->v, vcross(a->w, k->ra)); vb = b ? vadd(b->v, vcross(b->w, k->rb)) : v3(0, 0, 0);
            vr = vsub(va, vb);
            PG_V3 vt = vsub(vr, vmul(k->n, vdot(vr, k->n)));
            float vtl = vlen(vt);
            if (vtl > 1e-4f && k->acc > 0) {
                PG_V3 tdir = vmul(vt, 1.0f / vtl);
                PG_V3 rt_a = vcross(k->ra, tdir), rt_b = vcross(k->rb, tdir);
                float kt = ima + imb + vdot(rt_a, rt_a) * iia + vdot(rt_b, rt_b) * iib;
                if (kt > 1e-9f) {
                    float jt = -vtl / kt, mu = 0.7f * k->acc;
                    jt = clampf(jt, -mu, mu);
                    PG_V3 Pt = vmul(tdir, jt);
                    if (!sa) { a->v = vadd(a->v, vmul(Pt, ima)); a->w = vadd(a->w, vmul(vcross(k->ra, Pt), iia)); }
                    if (!sb) { b->v = vsub(b->v, vmul(Pt, imb)); b->w = vsub(b->w, vmul(vcross(k->rb, Pt), iib)); }
                }
            }
        }
    nprev = 0;
    for (int c = 0; c < ncon; c++) if (CON[c].acc > 0) { PREV[nprev].key = CON[c].key; PREV[nprev].acc = CON[c].acc; nprev++; }
    qsort(PREV, (size_t)nprev, sizeof(Prev), prev_cmp);
    /* position correction (averaged per body so many contact points do not add up) */
    static PG_V3 corr[MAXB]; static int cnt[MAXB];
    memset(corr, 0, sizeof corr); memset(cnt, 0, sizeof cnt);
    for (int c = 0; c < ncon; c++) {
        Con *k = &CON[c];
        Body *a = &B[k->a], *b = k->b >= 0 ? &B[k->b] : NULL;
        bool sa = a->asleep, sb = !b || b->asleep;
        if (!sa && k->n.y > 0.6f) { if (k->b < 0) a->gnd = true; else a->below = k->b; }
        if (!sb && k->n.y < -0.6f && b) b->below = k->a;
        float pen = clampf(k->depth - 0.5f, 0, 14) * 0.5f;
        if (pen <= 0) continue;
        float ia = sa ? 0 : a->im, ib = sb ? 0 : b->im;
        float tot = ia + ib; if (tot <= 0) continue;
        if (!sa) { corr[k->a] = vadd(corr[k->a], vmul(k->n, pen * ia / tot)); cnt[k->a]++; }
        if (!sb) { corr[k->b] = vsub(corr[k->b], vmul(k->n, pen * ib / tot)); cnt[k->b]++; }
    }
    for (int i = 0; i < MAXB; i++) {
        Body *b = &B[i];
        if (!b->alive || b->die > 0 || b->asleep) continue;
        move_body(b);
        if (cnt[i] > 0) b->p = vadd(b->p, vmul(corr[i], 1.0f / (float)cnt[i]));
    }

    for (int i = 0; i < MAXB; i++) {
        Body *b = &B[i];
        if (!b->alive || b->die > 0 || b->asleep) continue;
        if (b->frozen > 0 && b->impact > 360) { shatter(i, true); continue; }
        if (b->impact > 170 && snd_ok(&snd_hit, 0.085f)) {
            float vol = clampf(0.14f + b->impact / 2600.0f, 0.14f, 0.4f);
            if (b->mat == M_CRYSTAL || b->mat == M_WINDOW || b->frozen > 0) pg_tone(PG_WAVE_BELL, pg_note_hz(pg_rand_int(4, 9)), pg_note_hz(pg_rand_int(4, 9)), 300, vol * 0.7f);
            else if (is_wood(b->mat)) pg_sfx_tap(vol);
            else pg_sfx_thud(vol);
            if (b->impact > 420) dust_burst(b->p, fminf(b->r, 60) * 0.5f, 1);
        }
        /* sleep */
        float sp = vlen(b->v), ws = vlen(b->w);
        bool support = b->gnd || (b->below >= 0 && B[b->below].asleep);
        if (support && sp < (slow ? 45.0f : 14.0f) && ws < (slow ? 1.6f : 0.5f)) b->sleep_t += PG_DT; else b->sleep_t = 0;
        if (b->sleep_t > (slow ? 0.2f : 0.45f)) {
            b->asleep = true; b->v = v3(0, 0, 0); b->w = v3(0, 0, 0); b->aabb_ok = false;
            if (b->gnd) { b->grounded = true; b->nsup = 0; }
            else {
                compute_supports(i);
                if (!b->grounded && b->nsup == 0 && b->below >= 0) { b->sup[0] = b->below; b->supgen[0] = B[b->below].gen; b->nsup = 1; }
            }
        }
    }
}

static void shards_update(void)
{
    for (int i = 0; i < MAXSH; i++) {
        Shard *s = &SHD[i];
        if (!s->alive) continue;
        s->life -= PG_DT;
        if (s->life <= 0) { s->alive = false; continue; }
        s->v.y -= GRAV * PG_DT;
        s->p = vadd(s->p, vmul(s->v, PG_DT));
        s->a += s->va * PG_DT; s->b += s->vb * PG_DT;
        float h = s->size * 0.4f;
        if (s->p.y < h) { s->p.y = h; if (s->v.y < -60) s->v.y *= -0.35f; else s->v.y = 0; s->v.x *= 0.75f; s->v.z *= 0.75f; s->va *= 0.6f; s->vb *= 0.6f; }
        if (s->p.x < -XB) { s->p.x = -XB; s->v.x = fabsf(s->v.x) * 0.5f; } if (s->p.x > XB) { s->p.x = XB; s->v.x = -fabsf(s->v.x) * 0.5f; }
        if (s->p.z < -ZBACK) { s->p.z = -ZBACK; s->v.z = fabsf(s->v.z) * 0.5f; } if (s->p.z > ZFRONT) { s->p.z = ZFRONT; s->v.z = -fabsf(s->v.z) * 0.5f; }
        if (!v3ok(s->p)) s->alive = false;
    }
}

static void fx_update(void)
{
    for (int i = 0; i < MAXFX; i++) {
        Fx *f = &FX[i];
        if (!f->alive) continue;
        f->life -= PG_DT;
        if (f->life <= 0) { f->alive = false; continue; }
        f->v.y -= f->grav * PG_DT;
        if (f->drag > 0) f->v = vmul(f->v, 1.0f - f->drag * PG_DT);
        f->p = vadd(f->p, vmul(f->v, PG_DT));
        f->rot += f->vrot * PG_DT;
    }
}

/* ------------------------------------------------------------------ staff geometry */
static const PG_Color ACCENT[ST_COUNT] = { { 130, 215, 255, 255 }, { 255, 140, 50, 255 }, { 150, 240, 255, 255 }, { 255, 190, 110, 255 } };

static void staff_geom(PG_V3 *base, PG_V3 *tip)
{
    PG_V3 d = ray_dir(tip_x, tip_y);
    *tip = vadd(C.eye, vmul(d, 215));
    *base = vadd(C.eye, vadd(vmul(C.right, 84), vadd(vmul(C.up, -138), vmul(C.fwd, 170))));
}
static void staff_tip_world(PG_V3 *tip) { PG_V3 b; staff_geom(&b, tip); }

/* ------------------------------------------------------------------ areas */
static uint32_t hsh2(int x, int y) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }

static int ground_variant(const AreaInfo *a, int xi, int zi, float cx, float cz)
{
    uint32_t h = hsh2(xi + 40, zi + 70) % 11;
    int splotch = h < 1 ? 1 : h < 3 ? 2 : 0;
    switch (a->gpat) {
    case GP_PATH: if (fabsf(cx - a->gx) < 110 && cz > a->gz - 220) return 1; return splotch == 1 ? 0 : splotch;
    case GP_BANDZ:
        if (cz < a->gz) return 1;
        return splotch == 1 ? 0 : splotch;
    case GP_BANDX: if (fabsf(cx - a->gx) < a->gz) return 1; return splotch == 1 ? 0 : splotch;
    default: return splotch;
    }
}

static void ground_build(void)
{
    static PG_Vertex gv[3][140 * 4]; static uint16_t gi[3][140 * 6]; int gnv[3] = { 0, 0, 0 }, gni[3] = { 0, 0, 0 };
    for (int zi = 0; zi < 10; zi++)
        for (int xi = 0; xi < 14; xi++) {
            float x0 = -700 + 100.0f * (float)xi, z0 = -480 + 100.0f * (float)zi;
            int v = ground_variant(AI, xi, zi, x0 + 50, z0 + 50);
            PG_Vertex *q = &gv[v][gnv[v]]; int b = gnv[v];
            q[0] = (PG_Vertex){ x0, 0, z0 + 100, 0, 1, 0, 0, 1, WHITE }; q[1] = (PG_Vertex){ x0 + 100, 0, z0 + 100, 0, 1, 0, 1, 1, WHITE };
            q[2] = (PG_Vertex){ x0 + 100, 0, z0, 0, 1, 0, 1, 0, WHITE }; q[3] = (PG_Vertex){ x0, 0, z0, 0, 1, 0, 0, 0, WHITE };
            gnv[v] += 4;
            uint16_t id[6] = { (uint16_t)b, (uint16_t)(b + 1), (uint16_t)(b + 2), (uint16_t)b, (uint16_t)(b + 2), (uint16_t)(b + 3) };
            for (int k = 0; k < 6; k++) gi[v][gni[v]++] = id[k];
        }
    for (int v = 0; v < 3; v++) { if (m_ground[v]) pg_mesh_free(m_ground[v]); m_ground[v] = gnv[v] ? pg_mesh_build(gv[v], gnv[v], gi[v], gni[v]) : NULL; }
    if (!m_far) {
        static PG_Vertex fv[14 * 8 * 4]; static uint16_t fi[14 * 8 * 6]; int nv = 0, ni = 0;
        for (int zi = 0; zi < 8; zi++)
            for (int xi = 0; xi < 14; xi++) {
                float x0 = -2800 + 400.0f * (float)xi, z0 = -3400 + 400.0f * (float)zi;
                int b = nv;
                fv[nv++] = (PG_Vertex){ x0, -0.5f, z0 + 400, 0, 1, 0, 0, 1, WHITE }; fv[nv++] = (PG_Vertex){ x0 + 400, -0.5f, z0 + 400, 0, 1, 0, 1, 1, WHITE };
                fv[nv++] = (PG_Vertex){ x0 + 400, -0.5f, z0, 0, 1, 0, 1, 0, WHITE }; fv[nv++] = (PG_Vertex){ x0, -0.5f, z0, 0, 1, 0, 0, 0, WHITE };
                uint16_t id[6] = { (uint16_t)b, (uint16_t)(b + 1), (uint16_t)(b + 2), (uint16_t)b, (uint16_t)(b + 2), (uint16_t)(b + 3) };
                for (int k = 0; k < 6; k++) fi[ni++] = id[k];
            }
        m_far = pg_mesh_build(fv, nv, fi, ni);
    }
}

static void load_area(int n)
{
    n = ((n % NAREA) + NAREA) % NAREA;
    area = n; AI = area_info(n);
    for (int i = 0; i < MAXB; i++) { if (B[i].alive) body_free(i); }
    memset(SHD, 0, sizeof SHD); memset(FX, 0, sizeof FX); memset(ORB, 0, sizeof ORB); memset(FB, 0, sizeof FB); memset(HO, 0, sizeof HO); memset(SHK, 0, sizeof SHK);
    for (int i = 0; i < PG_MAX_TOUCH; i++) { SL[i].hole = -1; if (SL[i].mode >= 2) SL[i].mode = -1; }
    pg3d_sky(AI->sky_top, AI->sky_bot);
    pg3d_light(AI->ldir, AI->lkey, AI->lamb, AI->lgnd);
    pg3d_fog(AI->fog, AI->fog0, AI->fog1);
    for (int k = 0; k < 3; k++) { cam_e[k] = AI->eye[k]; cam_t[k] = AI->tgt[k]; }
    cam_fov = AI->fov;
    cam_set(0);
    ground_build();
    int np = area_make(n, PCS, MAXPIECE, PRS, &nprop, MAXPROP);
    /* props: decals first (they lie on the ground), then everything else far to near */
    static Prop tmp[MAXPROP]; int nt = 0;
    for (int i = 0; i < nprop; i++) if (PRS[i].kind == PR_DECAL) tmp[nt++] = PRS[i];
    int s0 = nt;
    for (int i = 0; i < nprop; i++) if (PRS[i].kind != PR_DECAL) {
        int j = nt++;
        while (j > s0 && tmp[j - 1].z > PRS[i].z && PRS[i].kind != PR_STAR) { tmp[j] = tmp[j - 1]; j--; }
        tmp[j] = PRS[i];
    }
    memcpy(PRS, tmp, sizeof(Prop) * (size_t)nt);
    for (int k = 0; k < np; k++) spawn_piece(k, &PCS[k]);
    n_orig = 0;
    for (int i = 0; i < MAXB; i++) if (B[i].alive) { compute_supports(i); if (B[i].orig && !B[i].spin) n_orig++; }
    if (dev_wake) for (int i = 0; i < MAXB; i++) if (B[i].alive && !B[i].mount && !B[i].spin) { B[i].appear = 1; wake(i); }
    calm_t = 0; area_time = 0; hint_i = -1;
}

static void save_area(void) { int32_t a = area; pg_save("area", &a, sizeof a); }

static void next_area_now(void)
{
    if (trans) return;
    trans = 2; trans_t = 0; trans_to = area + 1;
    pg_sfx_whoosh(0.22f);
}

static void stab_report(void)
{
    int alive = 0, asleep = 0, moved = 0, nb = 0; float maxd = 0;
    for (int i = 0; i < MAXB; i++) {
        const Body *b = &B[i];
        if (!b->alive) continue;
        nb++;
        if (!b->orig || b->spin) continue;
        alive++; if (b->asleep) asleep++;
        float d = vlen(vsub(b->p, b->home));
        if (d > maxd) maxd = d;
        if (d > 4) moved++;
    }
    pg_log("stab area=%d (%s) bodies=%d pieces=%d asleep=%d maxmove=%.2f moved_over_4px=%d tris=%d", area + 1, AI->name, nb, alive, asleep, maxd, moved, pg3d_last_tris());
    if (dev_log_v) for (int i = 0; i < MAXB; i++) {
        const Body *b = &B[i];
        if (!b->alive || !b->orig || b->spin) continue;
        float d = vlen(vsub(b->p, b->home));
        if (d > (dev_log_v > 1 ? 20 : 4)) pg_log("  moved body %d mat=%d r=%.0f d=%.1f dy=%.1f asleep=%d home=(%.0f,%.0f,%.0f)", i, b->mat, b->r, d, b->p.y - b->home.y, b->asleep, b->home.x, b->home.y, b->home.z);
    }
}

static void area_update(void)
{
    area_time += PG_DT;
    if (dev_log && (int)pg_ticks() == dev_log) stab_report();
    if (trans == 1) {
        trans_t += PG_DT;
        if (pg_ticks() % 5 == 0) fx_add(FX_STAR, v3(pg_rand_range(-380, 380), 4, pg_rand_range(-260, 40)), v3(pg_rand_range(-30, 30), pg_rand_range(160, 300), 0), 1.4f, 24, 3, pg_rgba(255, (uint8_t)pg_rand_range(200, 240), 120, 255), 120, 0.6f);
        if (pg_ticks() % 60 == 0 && trans_t < 2.0f) pg_sfx_chime(pg_rand_int(3, 8), 0.2f);
        if (trans_t > 2.6f) { trans = 2; trans_t = 0; trans_to = area + 1; }
    } else if (trans == 2) {
        trans_t += PG_DT; fade = smooth01(trans_t / 0.7f);
        if (trans_t >= 0.7f) { load_area(trans_to); save_area(); pg_log("area -> %d (%s) (tick %d)", area + 1, AI->name, (int)pg_ticks()); trans = 3; trans_t = 0; fade = 1; }
    } else if (trans == 3) {
        trans_t += PG_DT; fade = 1.0f - smooth01(trans_t / 0.8f);
        if (trans_t >= 0.8f) { trans = 0; fade = 0; }
    }
    if (pg_ticks() % 30 == 0) {
        int un = 0; float best = 1e9f; hint_i = -1;
        for (int i = 0; i < MAXB; i++) {
            const Body *b = &B[i];
            if (!b->alive || b->die > 0 || !b->orig || b->spin) continue;
            if (vlen(vsub(b->p, b->home)) < 25) un++;
            float sx, sy, dep;
            if (b->asleep && b->r > 16 && project(b->p, &sx, &sy, &dep)) { float sc = hypotf(sx - 480, sy - 250) - b->r * 0.5f; if (sc < best) { best = sc; hint_i = i; } }
        }
        if (trans == 0 && n_orig > 0 && area_time > 6 && (float)un <= (float)n_orig * 0.25f) calm_t += 0.5f; else calm_t = 0;
        if (calm_t >= 3.0f && trans == 0) { calm_t = 0; trans = 1; trans_t = 0; }
    }
}

/* ------------------------------------------------------------------ input */
static inline bool in_disc(float x, float y, float cx) { float dx = x - cx, dy = y - BTN_Y; return dx * dx + dy * dy <= BTN_R * BTN_R; }
static inline bool near_disc(float x, float y, float cx) { float dx = x - cx, dy = y - BTN_Y; return dx * dx + dy * dy <= BTN_KEEP * BTN_KEEP; }


static void open_hole(int slot, float x, float y)
{
    int hi = -1;
    for (int i = 0; i < MAXHOLE; i++) if (!HO[i].on) { hi = i; break; }
    if (hi < 0) return;
    int bi; PG_V3 rd = ray_dir(x, y);
    PG_V3 q = aim_point(x, y, &bi);
    if (bi >= 0) q = vsub(q, vmul(rd, 40));
    q.y = clampf(q.y, 60, 300); q.x = clampf(q.x, -XB + 30, XB - 30); q.z = clampf(q.z, -ZBACK + 30, ZFRONT - 30);
    memset(&HO[hi], 0, sizeof HO[hi]);
    HO[hi].on = true; HO[hi].slot = slot; HO[hi].p = q; HO[hi].depth = vdot(vsub(q, C.eye), C.fwd); HO[hi].rh = hole_rh(0);
    SL[slot].hole = hi;
    staff_pulse = 1;
    pg_tone(PG_WAVE_SINE, 150, 62, 420, 0.28f);
}

static void switch_staff(void)
{
    staff_prev = staff; staff = (staff + 1) % ST_COUNT;
    swap_t = 1; btn_cool = STAFF_COOL; staff_pulse = 1;
    pg_sfx_chime(2 + staff * 2, 0.22f);
    pg_log("staff -> %d (tick %d)", staff, (int)pg_ticks());
    burst_sparks(vadd(C.eye, vmul(ray_dir(tip_x, tip_y), 215)), 8, 120, ACCENT[staff], 0);
}

static void input(void)
{
    const PG_Touch *t = pg_touches();
    bool any = false, pressS = false, pressA = false;
    float hold_vis = 0;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *p = &t[i];
        Slot *s = &SL[i];
        if (p->state == PG_TOUCH_NONE) { s->mode = 0; continue; }
        any = true;
        if (p->state == PG_TOUCH_DOWN) {
            idle_t = 0;
            s->sx = p->x; s->sy = p->y; s->lx = p->x; s->ly = p->y; s->hole = -1; s->mode = 0; s->hold = 0;
            if (p->y < 96 && (p->x < 96 || p->x > PG_W - 96)) { s->mode = -1; continue; }           /* the parent gate */
            if (in_disc(p->x, p->y, BTN_SX)) { s->mode = (btn_cool > 0 || trans) ? -1 : 1; continue; }
            if (in_disc(p->x, p->y, BTN_AX)) { s->mode = trans ? -1 : 6; continue; }
            if (trans >= 2) { s->mode = -1; continue; }
            if (staff == ST_ICE) { s->mode = 2; ice_touch(p->x, p->y, true, 0); }
            else if (staff == ST_FIRE) { s->mode = 3; fire_launch(p->x, p->y); }
            else if (staff == ST_CUT) s->mode = 4;
            else { s->mode = 5; open_hole(i, p->x, p->y); }
        }
        if (s->mode == 1) {                          /* staff button: the touch must START on it; it switches on release or after a short press */
            pressS = true;
            if (!near_disc(p->x, p->y, BTN_SX)) { s->mode = -1; continue; }
            if ((p->state == PG_TOUCH_UP || p->ticks >= 12) && btn_cool <= 0 && !trans) { switch_staff(); s->mode = -1; }
            continue;
        }
        if (s->mode == 6) {                          /* area button: a deliberate hold, cancelled by leaving the disc */
            if (p->state == PG_TOUCH_UP) continue;
            if (!near_disc(p->x, p->y, BTN_AX) || trans) { s->mode = -1; continue; }
            pressA = true;
            s->hold += PG_DT;
            if (s->hold / AREA_HOLD > hold_vis) hold_vis = s->hold / AREA_HOLD;
            if (s->hold >= AREA_HOLD) { s->mode = -1; next_area_now(); }
            continue;
        }
        if (s->mode == 2 && p->state == PG_TOUCH_HELD) {
            float mv = hypotf(p->x - p->px, p->y - p->py);
            int n = mv > 24 ? 3 : 1;
            for (int k = 1; k <= n; k++) ice_touch(lerpf(p->px, p->x, (float)k / (float)n), lerpf(p->py, p->y, (float)k / (float)n), false, p->ticks + k);
        }
        if (s->mode >= 2) { aim_x = p->x; aim_y = p->y; idle_t = 0; }
        if (s->mode == 4) {
            s->lx = p->x; s->ly = p->y;
            if (p->state == PG_TOUCH_UP) {
                float len = hypotf(s->lx - s->sx, s->ly - s->sy);
                if (len >= 50) {
                    for (int k = 0; k < 6; k++) if (SLASH[k].life <= 0) { SLASH[k] = (Slash){ s->sx, s->sy, s->lx, s->ly, 0.35f }; break; }
                    do_cut(s->sx, s->sy, s->lx, s->ly);
                    staff_pulse = 1;
                }
            }
        }
        if (s->mode == 5 && p->state == PG_TOUCH_UP && s->hole >= 0 && HO[s->hole].on) hole_explode(&HO[s->hole]);
    }
    btn_press_s = pressS; btn_press_a = pressA; area_hold_vis = hold_vis;
    if (any) idle_t = 0; else idle_t += PG_DT;
}

static void update(void)
{
    cam_set(pg_time());
    input();
    holes_update();
    for (int i = 0; i < MAXHOLE; i++) if (HO[i].on && HO[i].slot >= 0 && pg_touches()[HO[i].slot].state == PG_TOUCH_NONE) hole_explode(&HO[i]);
    fireballs_update();
    physics();
    shards_update();
    fx_update();
    for (int i = 0; i < 6; i++) if (SLASH[i].life > 0) SLASH[i].life -= PG_DT;
    if (staff_pulse > 0) staff_pulse -= PG_DT * 3;
    if (staff_pulse < 0) staff_pulse = 0;
    if (btn_cool > 0) btn_cool -= PG_DT;
    if (swap_t > 0) { swap_t -= PG_DT / 0.38f; if (swap_t < 0) swap_t = 0; }
    float tx, ty;
    float tm = pg_time();
    if (idle_t < 5) { tx = lerpf(790, aim_x, 0.55f); ty = lerpf(390, aim_y, 0.5f); }
    else { tx = 790 + sinf(tm * 0.6f) * 30; ty = 390 + sinf(tm * 0.9f) * 14; }
    tip_x += (tx - tip_x) * 0.18f; tip_y += (ty - tip_y) * 0.18f;
    area_update();
}

/* ------------------------------------------------------------------ rendering */
static PG_M4 frame_m4(PG_V3 x, PG_V3 y, PG_V3 z, PG_V3 p)
{
    PG_M4 m = pg_m4_identity();
    m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z; m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z; m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z;
    m.m[12] = p.x; m.m[13] = p.y; m.m[14] = p.z;
    return m;
}

static PG_Mesh *mesh_from_poly(const Poly *P)
{
    int nv = 0, ni = 0;
    for (int f = 0; f < P->nf; f++) { nv += P->f[f].n; ni += 3 * (P->f[f].n - 2); }
    PG_Mesh *m = pg_mesh_new(nv, ni);
    poly_to_mesh(P, m);
    return m;
}

/* the sky bends round a black hole: background things near its silhouette drift tangentially and are pushed outward;
 * returns 0 when the thing would be hidden behind the horizon */
static float warp_screen(float *sx, float *sy)
{
    float a = 1;
    for (int i = 0; i < MAXHOLE; i++) {
        const Hole *h = &HO[i];
        if (!h->on) continue;
        float hx, hy, dep;
        if (!project(h->p, &hx, &hy, &dep)) continue;
        float R = h->rh * C.focal / dep, dx = *sx - hx, dy = *sy - hy, d = sqrtf(dx * dx + dy * dy) + 1e-3f;
        if (d > R * 7.5f) continue;
        float k = R / d, fall = 1.0f - d / (R * 7.5f);
        if (d < R * 1.15f) a = 0;
        float ang = atan2f(dy, dx) + (0.9f * k + h->t * 0.45f * k) * fall * (1.0f - 0.0f);
        float dn = d + R * R * 0.8f / d * fall;
        *sx = hx + cosf(ang) * dn; *sy = hy + sinf(ang) * dn;
    }
    return a;
}
static PG_V3 warp_far(PG_V3 p, float *alpha)
{
    *alpha = 1;
    bool any = false;
    for (int i = 0; i < MAXHOLE; i++) if (HO[i].on) any = true;
    if (!any) return p;
    float sx, sy, dep;
    if (!project(p, &sx, &sy, &dep)) return p;
    float dist = vlen(vsub(p, C.eye));
    *alpha = warp_screen(&sx, &sy);
    return vadd(C.eye, vmul(ray_dir(sx, sy), dist));
}

static void draw_props(void)
{
    PG_M4 id = pg_m4_identity();
    float tm = pg_time();
    pg3d_mesh(m_far, T.t[AI->gtex[AI->gpat == GP_BANDZ ? 1 : 0]], &id, AI->gtint, PG3D_BG);
    for (int v = 0; v < 3; v++) if (m_ground[v]) pg3d_mesh(m_ground[v], T.t[AI->gtex[v]], &id, AI->gtint, PG3D_BG);
    for (int i = 0; i < nprop; i++) {
        const Prop *p = &PRS[i];
        PG_Tex tx = T.t[p->tex];
        unsigned fl = PG3D_BG | ((p->flags & PRF_UNLIT) ? PG3D_UNLIT : 0) | ((p->flags & PRF_NOFOG) ? PG3D_NOFOG : 0);
        float c = cosf(p->ry), s = sinf(p->ry);
        switch (p->kind) {
        case PR_BOX: { PG_M4 m = frame_m4(v3(c * p->sx, 0, -s * p->sx), v3(0, p->sy, 0), v3(s * p->sz, 0, c * p->sz), v3(p->x, p->y + p->sy, p->z)); pg3d_mesh(m_box, tx, &m, p->col, fl); break; }
        case PR_CYL: { PG_M4 m = frame_m4(v3(c * p->sx, 0, -s * p->sx), v3(0, p->sy, 0), v3(s * p->sz, 0, c * p->sz), v3(p->x, p->y + p->sy, p->z)); pg3d_mesh(m_cyl8, tx, &m, p->col, fl); break; }
        case PR_CONE: { PG_M4 m = frame_m4(v3(c * p->sx, 0, -s * p->sx), v3(0, p->sy, 0), v3(s * p->sz, 0, c * p->sz), v3(p->x, p->y + p->sy, p->z)); pg3d_mesh(m_cone8, tx, &m, p->col, fl); break; }
        case PR_GABLE: { PG_M4 m = frame_m4(v3(c * p->sx, 0, -s * p->sx), v3(0, p->sy, 0), v3(s * p->sz, 0, c * p->sz), v3(p->x, p->y + p->sy, p->z)); pg3d_mesh(m_gable, tx, &m, p->col, fl); break; }
        case PR_SPHERE: { PG_M4 m = frame_m4(v3(c * p->sx, 0, -s * p->sx), v3(0, p->sy, 0), v3(s * p->sz, 0, c * p->sz), v3(p->x, p->y, p->z)); pg3d_mesh(m_sph8, tx, &m, p->col, fl); break; }
        case PR_DECAL: {
            int nx = (int)(2 * p->sx / p->sy + 0.5f), nz = (int)(2 * p->sz / p->sy + 0.5f);
            if (nx < 1) nx = 1;
            if (nz < 1) nz = 1;
            float cw = 2 * p->sx / (float)nx, cd = 2 * p->sz / (float)nz;
            for (int zi = 0; zi < nz; zi++)
                for (int xi = 0; xi < nx; xi++) {
                    float u0 = -p->sx + cw * (float)xi, u1 = u0 + cw, w0 = -p->sz + cd * (float)zi, w1 = w0 + cd;
                    PG_Vertex q[4];
                    float uu[4] = { u0, u1, u1, u0 }, ww[4] = { w1, w1, w0, w0 }, tu[4] = { 0, 1, 1, 0 }, tv[4] = { 1, 1, 0, 0 };
                    for (int k = 0; k < 4; k++) q[k] = (PG_Vertex){ p->x + uu[k] * c + ww[k] * s, p->y, p->z - uu[k] * s + ww[k] * c, 0, 1, 0, tu[k], tv[k], p->col };
                    pg3d_tri(tx, &q[0], &q[1], &q[2], fl | PG3D_TWOSIDED); pg3d_tri(tx, &q[0], &q[2], &q[3], fl | PG3D_TWOSIDED);
                }
            break; }
        case PR_SPRITE: {
            static const int sp[4] = { PG3D_TEX_GLOW, PG3D_TEX_DISC, -1, PG3D_TEX_STAR };
            PG_Tex st = p->tex == 2 ? T.moonglow : pg3d_builtin(sp[p->tex & 3]);
            float al; PG_V3 q = warp_far(v3(p->x, p->y, p->z), &al);
            PG_Color col = p->col; col.a = (uint8_t)(col.a * al);
            if (al > 0.01f) pg3d_sprite(st, q, p->sx, p->sy, 0, col, PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
            break; }
        case PR_STAR: {
            float sx = p->x, sy = p->y, al = warp_screen(&sx, &sy);
            float tw = (p->flags & PRF_TWINK) ? 0.6f + 0.4f * sinf(tm * 0.8f + p->z) : 1.0f;
            PG_Color col = p->col; col.a = (uint8_t)(col.a * tw * al);
            if (al > 0.01f) pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), vadd(C.eye, vmul(ray_dir(sx, sy), 4200)), p->sx, p->sx, 0, col, PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
            break; }
        case PR_SHIMMER: {
            float a = 0.5f + 0.5f * sinf(tm * 0.9f + p->x * 0.13f + p->z * 0.07f);
            PG_Color col = p->col; col.a = (uint8_t)(col.a * a);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), v3(p->x, p->y + 1.5f, p->z), p->sx, p->sx * 0.45f, 0, col, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
            break; }
        case PR_GLOW: {
            float f = 1.0f + 0.1f * sinf(tm * 5.0f + p->x);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), v3(p->x, p->y, p->z), p->sx * f, p->sx * f, 0, p->col, PG3D_ADDITIVE);
            break; }
        default: break;
        }
    }
}

/* matter falling into a hole is stretched along the line to it (spaghettification) and glows hot */
static bool body_pull(PG_V3 pos, float r, PG_V3 *dir, float *q)
{
    float bq = 0;
    for (int i = 0; i < MAXHOLE; i++) {
        const Hole *h = &HO[i];
        if (!h->on) continue;
        PG_V3 dd = vsub(h->p, pos); float d = vlen(dd);
        float k = clampf(1.0f - d / (hole_rp(h->t) * 0.62f + r), 0, 1);
        if (k > bq) { bq = k; *dir = vmul(dd, 1.0f / (d + 1e-3f)); }
    }
    *q = bq;
    return bq > 0.03f;
}
static PG_V3 stretchv(PG_V3 v, PG_V3 u, float s)
{
    float k = 1.0f / sqrtf(s);
    return vadd(vmul(v, k), vmul(u, (s - k) * vdot(u, v)));
}

static void draw_body(const Body *b)
{
    if (b->appear <= 0) return;
    float e = clampf(b->appear, 0, 1);
    float s = e < 1 ? 0.35f + 0.65f * (1 - (1 - e) * (1 - e)) : 1;
    if (b->die > 0) s *= clampf(b->die / 0.3f, 0.05f, 1);
    PG_V3 ax = vmul(b->ax, s), ay = vmul(b->ay, s), az = vmul(b->az, s);
    PG_Tex tex = b->frozen > 0 ? T.t[M_ICE] : T.t[b->mat];
    float sc = 1.0f - 0.45f * b->scorch;
    PG_Color tint = pg_rgb((uint8_t)(b->tint.r * sc), (uint8_t)(b->tint.g * sc * (b->scorch > 0 ? 0.92f : 1)), (uint8_t)(b->tint.b * sc * (b->scorch > 0 ? 0.85f : 1)));
    if (b->frozen > 0) tint = pg_rgb(235, 245, 255);
    unsigned fl = 0;
    PG_V3 u; float q;
    if (body_pull(b->p, b->r, &u, &q)) {
        float st = 1.0f + 3.4f * q * q * clampf(55.0f / (b->r + 10.0f), 0.3f, 1.0f);
        ax = stretchv(ax, u, st); ay = stretchv(ay, u, st); az = stretchv(az, u, st);
        float heat = clampf(q * q * 1.3f, 0, 1);
        tint = pg_rgb((uint8_t)lerpf(tint.r, 255, heat), (uint8_t)lerpf(tint.g, 160, heat), (uint8_t)lerpf(tint.b, 80, heat));
        if (heat > 0.8f) fl |= PG3D_UNLIT;
    }
    PG_M4 m = frame_m4(ax, ay, az, vadd(b->p, v3(0, -(1 - e) * 30, 0)));
    pg3d_mesh(bmesh[b - B], tex, &m, tint, fl);
}

static void orbs_draw(void)
{
    for (int i = 0; i < MAXORB; i++) {
        const Orb *o = &ORB[i];
        if (!o->alive) continue;
        const Hole *h = &HO[o->hole];
        HoleView v; hole_view(h, &v);
        float fade_in = clampf((o->max - o->life) / 0.3f, 0, 1), fade_out = clampf(o->life / 0.35f, 0, 1);
        float rr = o->r / h->rh;
        float hx, hy, hd;
        bool have = project(h->p, &hx, &hy, &hd);
        float Rh = have ? h->rh * C.focal / hd : 0;
        for (int k = 0; k < 3; k++) {
            float th = o->th - (float)k * 0.10f * (o->kind ? 1.4f : 1.0f);
            PG_V3 q = vadd(h->p, vadd(vmul(v.X, cosf(th) * o->r), vadd(vmul(v.W, sinf(th) * o->r), vmul(v.N, o->y))));
            if (have && sinf(th) > 0) { float qx, qy, qd; if (project(q, &qx, &qy, &qd) && hypotf(qx - hx, qy - hy) < Rh * 1.04f) continue; }   /* behind the horizon */
            float dopp = 0.5f - 0.5f * cosf(th);
            float br = (0.55f + 0.5f * dopp) * (1.0f - (float)k * 0.3f);
            PG_Color c = rr < 1.9f ? pg_rgb(255, 238, 190) : rr < 3.0f ? pg_rgb(255, 170, 70) : pg_rgb(235, 90, 36);
            c.a = (uint8_t)(235 * br * fade_in * fade_out * (o->kind ? 1.0f : 0.7f));
            float sz = o->size * (1.0f - (float)k * 0.22f);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), q, sz, sz, 0, c, PG3D_ADDITIVE | PG3D_NOFOG);
        }
    }
}

static void render_staff(void)
{
    float tm = pg_time();
    int st = (swap_t > 0 && swap_t > 0.5f) ? staff_prev : staff;
    float dip = swap_t > 0 ? sinf((1.0f - swap_t) * PG_PI) : 0;
    PG_V3 base, tip; staff_geom(&base, &tip);
    PG_V3 Y = pg_v3_norm(vsub(tip, base));
    tip = vsub(tip, vadd(vmul(Y, staff_pulse * 12), vmul(C.up, dip * 34)));
    PG_V3 X = vcross(Y, C.fwd);
    if (vlen(X) < 0.05f) X = C.right;
    X = pg_v3_norm(X);
    PG_V3 Z = vcross(X, Y);
    PG_M4 F = frame_m4(X, Y, Z, base);
    float L = vlen(vsub(tip, base));
    PG_M4 m = pg_m4_mul(F, pg_m4_mul(pg_m4_translate(0, 38, 0), pg_m4_scale(15, 76, 15)));
    pg3d_mesh(m_cyl, T.cloth, &m, WHITE, 0);
    m = pg_m4_mul(F, pg_m4_mul(pg_m4_translate(0, 84, 0), pg_m4_scale(10, 9, 10)));
    pg3d_mesh(m_sph, T.cloth, &m, pg_rgb(200, 150, 110), 0);
    m = pg_m4_mul(F, pg_m4_mul(pg_m4_translate(0, L * 0.5f, 0), pg_m4_scale(4.4f, L, 4.4f)));
    pg3d_mesh(m_cyl, T.gold, &m, pg_rgb(170, 120, 80), 0);
    PG_M4 H = frame_m4(X, Y, Z, tip);
    PG_Color ac = ACCENT[st];
    float pop = swap_t > 0 ? 1.0f + 0.35f * sinf((1.0f - swap_t) * PG_PI) : 1.0f;
    if (st == ST_ICE) {
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 18, 0), pg_m4_mul(pg_m4_rot_y(tm * 1.2f), pg_m4_scale(pop, pop, pop))));
        pg3d_mesh(m_head_ice, T.t[M_CRYSTAL], &m, pg_rgb(150, 225, 255), 0);
    } else if (st == ST_FIRE) {
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 14, 0), pg_m4_scale(12 * pop, 12 * pop, 12 * pop)));
        pg3d_mesh(m_sph, T.lava, &m, WHITE, PG3D_UNLIT);
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 14, 0), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(18 * pop, 18 * pop, 18 * pop))));
        pg3d_mesh(m_tor, T.gold, &m, WHITE, 0);
    } else if (st == ST_CUT) {
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 18, 0), pg_m4_mul(pg_m4_rot_y(tm * 1.6f), pg_m4_scale(19 * pop, 19 * pop, 19 * pop))));
        pg3d_mesh(m_tor, T.steel, &m, pg_rgb(170, 250, 255), PG3D_UNLIT);
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 18, 0), pg_m4_scale(5, 5, 5)));
        pg3d_mesh(m_sph, T.steel, &m, WHITE, PG3D_UNLIT);
    } else {   /* black hole: a dark orb with a bright ring */
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 16, 0), pg_m4_scale(9 * pop, 9 * pop, 9 * pop)));
        pg3d_mesh(m_sph, T.swirl, &m, pg_rgb(0, 0, 0), PG3D_UNLIT);
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 16, 0), pg_m4_mul(pg_m4_rot_x(1.25f), pg_m4_mul(pg_m4_rot_y(tm * 2.0f), pg_m4_scale(18 * pop, 18 * pop, 18 * pop)))));
        pg3d_mesh(m_tor, T.lava, &m, pg_rgb(255, 220, 160), PG3D_UNLIT);
    }
    PG_V3 hp = vadd(tip, vmul(Y, 16));
    float gs = 70 + staff_pulse * 60 + 8 * sinf(tm * 4);
    if (st == ST_HOLE) ac = pg_rgb(255, 170, 90);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), hp, gs, gs, 0, pg_rgba(ac.r, ac.g, ac.b, st == ST_HOLE ? 120 : 200), PG3D_ADDITIVE);
    if (st == ST_FIRE) {
        for (int k = 0; k < 3; k++) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vadd(hp, v3(sinf(tm * 7 + (float)k) * 2, 8 + (float)k * 6, 0)), 30 - (float)k * 7, 36 - (float)k * 8, 0, pg_rgba(255, 220, 120, 230), PG3D_ADDITIVE);
    }
}

static void render_world(SDL_Renderer *r)
{
    float tm = pg_time();
    pg3d_begin(&C.cam);
    draw_props();
    /* ---- soft shadows */
    for (int i = 0; i < MAXB; i++) {
        const Body *b = &B[i];
        if (!b->alive || b->appear <= 0.2f || b->p.y > 380 || b->r < 14) continue;
        float h = clampf(1.0f - (b->p.y - fminf(b->r, 60) * 0.6f) / 340.0f, 0.1f, 1);
        float k = b->die > 0 ? clampf(b->die / 0.3f, 0, 1) : 1;
        float rr = fminf(b->r, 70);
        pg3d_blob_shadow(b->p.x + 6, 1.2f, b->p.z + 4, rr * 1.3f, 0.30f * h * k);
    }
    /* ---- the things */
    for (int i = 0; i < MAXB; i++) if (B[i].alive) draw_body(&B[i]);
    for (int i = 0; i < MAXB; i++) {
        const Body *b = &B[i];
        if (!b->alive || b->appear < 1) continue;
        float rr = fminf(b->r, 60);
        if (b->frozen > 0 && b->r < 70) pg3d_shine(b->p, rr * 0.9f, 0.5f);
        if (b->glow > 0 && b->die <= 0) { float f = 1.0f + 0.12f * sinf(tm * 6.0f + (float)i); pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), b->p, b->glow * f, b->glow * f, 0, pg_rgba(b->gcol.r, b->gcol.g, b->gcol.b, 150), PG3D_ADDITIVE); }
        if (b->mat == M_CRYSTAL && b->die <= 0) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), b->p, rr * 2.6f, rr * 2.6f, 0, pg_rgba(b->tint.r, b->tint.g, b->tint.b, (uint8_t)(70 + 25 * sinf(tm * 1.5f + (float)i))), PG3D_ADDITIVE);
        if (b->scorch > 0.4f && b->burn > 0) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), b->p, rr * 2.4f, rr * 2.4f, 0, pg_rgba(255, 100, 30, (uint8_t)(90 * clampf(b->burn, 0, 1))), PG3D_ADDITIVE);
    }
    for (int i = 0; i < MAXSH; i++) {
        const Shard *s = &SHD[i];
        if (!s->alive) continue;
        float k = s->life < 0.6f ? s->life / 0.6f : 1;
        float sz = s->size * k;
        PG_M4 m = pg_m4_mul(pg_m4_translate(s->p.x, s->p.y, s->p.z), pg_m4_mul(pg_m4_rot_x(s->a), pg_m4_mul(pg_m4_rot_y(s->b), pg_m4_scale(sz, sz * 0.8f, sz))));
        PG_V3 u; float q; PG_Color tint = s->tint; unsigned fl = 0;
        if (body_pull(s->p, 0, &u, &q)) {
            float st = 1.0f + 3.4f * q * q, kk = 1.0f / sqrtf(st);
            PG_M4 W = frame_m4(stretchv(v3(1, 0, 0), u, st), stretchv(v3(0, 1, 0), u, st), stretchv(v3(0, 0, 1), u, st), v3(0, 0, 0)); (void)kk;
            m = pg_m4_mul(pg_m4_translate(s->p.x, s->p.y, s->p.z), pg_m4_mul(W, pg_m4_mul(pg_m4_rot_x(s->a), pg_m4_mul(pg_m4_rot_y(s->b), pg_m4_scale(sz, sz * 0.8f, sz)))));
            float heat = clampf(q * q * 1.3f, 0, 1);
            tint = pg_rgb((uint8_t)lerpf(tint.r, 255, heat), (uint8_t)lerpf(tint.g, 196, heat), (uint8_t)lerpf(tint.b, 120, heat));
            if (heat > 0.45f) fl |= PG3D_UNLIT;
        }
        pg3d_mesh(m_shard, T.t[s->mat], &m, tint, fl);
    }
    for (int i = 0; i < MAXHOLE; i++) if (HO[i].on) { HoleView v; hole_view(&HO[i], &v); hole_draw(&v); }
    orbs_draw();
    for (int k = 0; k < 3; k++) if (SHK[k].on) hole_shock(SHK[k].p, SHK[k].X, SHK[k].W, SHK[k].t, 0.9f, SHK[k].radius);
    /* ---- fireballs and particles */
    for (int i = 0; i < MAXFB; i++) if (FB[i].on) {
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), FB[i].p, 150, 150, 0, pg_rgba(255, 110, 30, 220), PG3D_ADDITIVE);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), FB[i].p, 80, 80, 0, pg_rgba(255, 230, 140, 255), PG3D_ADDITIVE);
    }
    for (int i = 0; i < MAXFX; i++) {
        const Fx *f = &FX[i];
        if (!f->alive) continue;
        float u = f->life / f->max, age = 1 - u;
        float sz = lerpf(f->s0, f->s1, age);
        float a = f->kind == FX_SMOKE ? u : (u > 0.3f ? 1.0f : u / 0.3f);
        if (f->kind == FX_RING || f->kind == FX_BIG) a = u;
        PG_Color c = f->c; c.a = (uint8_t)(c.a * clampf(a, 0, 1));
        switch (f->kind) {
        case FX_STAR: pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), f->p, sz, sz, f->rot, c, PG3D_ADDITIVE); break;
        case FX_SMOKE: pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), f->p, sz, sz, 0, c, PG3D_NOFOG); break;
        case FX_RING: pg3d_sprite(T.ring, f->p, sz, sz, 0, c, PG3D_ADDITIVE); break;
        default: pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), f->p, sz, sz, 0, c, PG3D_ADDITIVE); break;
        }
    }
    /* drifting motes in the staff's colour */
    PG_Color ac = ACCENT[staff];
    for (int i = 0; i < 20; i++) {
        float fr = fmodf(tm * 0.04f + (float)i * 0.137f, 1.0f);
        PG_V3 mp = v3(-400 + fmodf((float)i * 83.0f, 800.0f), 30 + fr * 300, -250 + fmodf((float)i * 57.0f, 400.0f) + sinf(tm * 0.5f + (float)i) * 20);
        float a = sinf(fr * PG_PI);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), mp, 11, 11, 0, pg_rgba(ac.r, ac.g, ac.b, (uint8_t)(120 * a)), PG3D_ADDITIVE);
    }
    render_staff();
    pg3d_end(r);
}

static void draw_icon(SDL_Renderer *r, SDL_Texture *tex, float cx, float cy, float w, float h, int alpha)
{
    SDL_SetTextureAlphaMod(tex, (uint8_t)alpha);
    SDL_Rect di = { (int)(cx - w * 0.5f), (int)(cy - h * 0.5f), (int)w, (int)h };
    SDL_RenderCopy(r, tex, NULL, &di);
}

static void overlay(SDL_Renderer *r)
{
    float tm = pg_time();
    PG_Color ac = ACCENT[staff];
    /* cut trails and the finger effect: each staff has its own mark under the finger */
    const PG_Touch *tt = pg_touches();
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (SL[i].mode < 2 || SL[i].mode > 5 || tt[i].state == PG_TOUCH_NONE) continue;
        float fx = tt[i].x, fy = tt[i].y;
        if (SL[i].mode == 4) {
            float x0 = SL[i].sx, y0 = SL[i].sy, x1 = SL[i].lx, y1 = SL[i].ly;
            pg_line(r, x0, y0, x1, y1, 14, pg_rgba(120, 230, 255, 70));
            pg_line(r, x0, y0, x1, y1, 7, pg_rgba(200, 250, 255, 160));
            pg_line(r, x0, y0, x1, y1, 3, pg_rgba(255, 255, 255, 255));
        }
        if (staff != ST_HOLE) { pg_glow(r, fx, fy, 46, pg_rgba(ac.r, ac.g, ac.b, 200)); pg_ring(r, fx, fy, 26 + 3 * sinf(tm * 8 + (float)i), 2.5f, pg_rgba(ac.r, ac.g, ac.b, 220)); }
        if (staff != ST_HOLE) draw_icon(r, T.ico[staff], fx, fy - 54, 40, 40, 200);
    }
    for (int i = 0; i < 6; i++) {
        if (SLASH[i].life <= 0) continue;
        float k = SLASH[i].life / 0.35f;
        pg_line(r, SLASH[i].x0, SLASH[i].y0, SLASH[i].x1, SLASH[i].y1, 12 * k, pg_rgba(150, 240, 255, (uint8_t)(110 * k)));
        pg_line(r, SLASH[i].x0, SLASH[i].y0, SLASH[i].x1, SLASH[i].y1, 3 * k, pg_rgba(255, 255, 255, (uint8_t)(255 * k)));
    }
    /* hint: a pulsing ring over the most inviting thing */
    if (idle_t > 2.5f && hint_i >= 0 && B[hint_i].alive && trans == 0) {
        float sx, sy, dep;
        if (project(B[hint_i].p, &sx, &sy, &dep)) {
            float a = clampf((idle_t - 2.5f) * 0.8f, 0, 1);
            float ph = fmodf(tm, 1.6f) / 1.6f;
            if (staff == ST_CUT) {
                float p2 = fmodf(tm, 2.2f) / 1.4f;
                for (int k = 0; k < 6; k++) {
                    float q = clampf(p2 - (float)k * 0.05f, 0, 1);
                    pg_glow(r, sx - 140 + 280 * q, sy + 40 - 80 * q, 26 - (float)k * 3, pg_rgba(170, 245, 255, (uint8_t)(200 * a * (1 - (float)k / 6.0f) * (p2 < 1.0f ? 1 : 0))));
                }
            } else {
                pg_ring(r, sx, sy, 20 + 60 * (staff == ST_HOLE ? 1 - ph : ph), 3, pg_rgba(ac.r, ac.g, ac.b, (uint8_t)(200 * a * (1 - ph))));
                pg_glow(r, sx, sy + 4 * sinf(tm * 4), 34, pg_rgba(255, 255, 255, (uint8_t)(200 * a)));
            }
        }
    }
    /* calm fade between places */
    if (fade > 0.002f) pg_rect(r, 480, 270, 960, 540, 0, pg_rgba(8, 10, 28, (uint8_t)(235 * fade)));
    /* ---- the staff button: bottom left, the current staff head as a picture */
    {
        float cx = BTN_SX, cy = BTN_Y, press = btn_press_s ? 0.92f : 1.0f;
        float k = swap_t > 0 ? 1.0f - swap_t : 1.0f;
        int shown = (swap_t > 0 && k < 0.5f) ? staff_prev : staff;
        float wsc = swap_t > 0 ? fabsf(cosf(k * PG_PI)) : 1.0f;
        if (wsc < 0.1f) wsc = 0.1f;
        PG_Color bc = ACCENT[shown];
        pg_glow(r, cx, cy, 100 + 6 * sinf(tm * 3), pg_rgba(bc.r, bc.g, bc.b, btn_cool > 0 ? 120 : 190));
        draw_icon(r, T.ico[shown], cx, cy, 128 * press * wsc, 128 * press, btn_cool > 0 ? 200 : 255);
        if (swap_t > 0) pg_ring(r, cx, cy, 64 + 30 * k, 3, pg_rgba(bc.r, bc.g, bc.b, (uint8_t)(220 * (1 - k))));
    }
    /* ---- the place button: bottom right, hold to go on. Twelve pips round it show where we are; a ring fills while held. */
    {
        float cx = BTN_AX, cy = BTN_Y, press = btn_press_a ? 0.92f : 1.0f;
        pg_glow(r, cx, cy, 96, pg_rgba(120, 230, 130, 150));
        draw_icon(r, T.ico_area, cx, cy, 128 * press, 128 * press, 255);
        for (int i = 0; i < NAREA; i++) {
            float a = -PG_PI * 0.5f + (float)i / (float)NAREA * PG_TAU;
            bool cur = i == area;
            pg_disc(r, cx + cosf(a) * 74, cy + sinf(a) * 74, cur ? 5.0f : 3.2f, cur ? pg_rgba(255, 220, 110, 255) : pg_rgba(220, 230, 255, 150));
        }
        if (area_hold_vis > 0.01f) {
            int n = (int)(clampf(area_hold_vis, 0, 1) * 40.0f);
            for (int i = 0; i < n; i++) {
                float a = -PG_PI * 0.5f + (float)i / 40.0f * PG_TAU;
                pg_disc(r, cx + cosf(a) * 66, cy + sinf(a) * 66, 4.2f, pg_rgba(150, 255, 150, 255));
            }
        }
    }
}

static void render(SDL_Renderer *r)
{
    render_world(r);
    overlay(r);
}

static int init(SDL_Renderer *r)
{
    paint_all(r, &T);
    hole_init(&T);
    for (int i = 0; i < MAXB; i++) bmesh[i] = pg_mesh_new(MESH_NV, MESH_NI);
    m_sph = pg_mesh_sphere(1, 16, 12); m_cyl = pg_mesh_cylinder(1, 0.5f, 14);
    m_tor = pg_mesh_torus(1, 0.14f, 24, 8); m_swirl_tor = pg_mesh_torus(1, 0.17f, 30, 8);
    m_shard = pg_mesh_cone(1, 1, 5);
    m_box = pg_mesh_box(1, 1, 1); m_sph8 = pg_mesh_sphere(1, 9, 6); m_cone8 = pg_mesh_cone(1, 1, 8); m_cyl8 = pg_mesh_cylinder(1, 1, 8);
    {
        static const float ice[5][2] = { { 0, -16 }, { 9, -4 }, { 10, 6 }, { 6, 18 }, { 0, 28 } };
        static Poly P; poly_lathe(&P, 7, ice, 5, 1, 0); m_head_ice = mesh_from_poly(&P);
        static const float tri[3][2] = { { -1, -1 }, { 1, -1 }, { 0, 1 } };
        poly_prism(&P, tri, 3, 1, UV_WALL, 3); m_gable = mesh_from_poly(&P);
    }
    const char *e = getenv("WS_AREA"); int start = 0; bool forced = false;
    if (e && e[0]) { start = atoi(e) - 1; forced = true; }
    e = getenv("WS_WAKE"); dev_wake = e && e[0] == '1';
    e = getenv("WS_STAFF"); if (e && e[0] >= '0' && e[0] <= '3') staff = staff_prev = e[0] - '0';
    e = getenv("WS_LOG"); dev_log = e ? atoi(e) : 0;
    e = getenv("WS_LOGV"); dev_log_v = e ? atoi(e) : 0;
    if (!forced) { int32_t a = 0; if (pg_load("area", &a, sizeof a) && a >= 0 && a < NAREA) start = a; }
    load_area(start);
    return 0;
}

static void shutdown(void)
{
    for (int i = 0; i < MAXB; i++) pg_mesh_free(bmesh[i]);
    for (int i = 0; i < 3; i++) pg_mesh_free(m_ground[i]);
    pg_mesh_free(m_far);
    pg_mesh_free(m_sph); pg_mesh_free(m_cyl); pg_mesh_free(m_tor); pg_mesh_free(m_swirl_tor); pg_mesh_free(m_shard);
    pg_mesh_free(m_box); pg_mesh_free(m_sph8); pg_mesh_free(m_cone8); pg_mesh_free(m_cyl8); pg_mesh_free(m_gable);
    pg_mesh_free(m_head_ice);
    hole_shutdown();
    paint_free(&T);
}

static const PG_Game game = { "wizard-smash", "Wizard Smash", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
