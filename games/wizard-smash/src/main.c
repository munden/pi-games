/* wizard-smash - a wizard's ruined courtyard full of things to ice, burn, slice and crush.
 * Touch: pick a staff on the rack (ice / fire / cut / black hole), then play. Everything is
 * convex polyhedra: drawn, collided and sliced with the same data. See README.md. */
#include "ws.h"
#include <string.h>

#define MAXB   96
#define MAXCV  100
#define MAXSH  90
#define MAXFX  280
#define MAXFB  5
#define MAXHOLE 3
#define MAXCON 1500
#define GRAV   1000.0f
#define XB     430.0f
#define ZBACK  330.0f
#define ZFRONT 130.0f
#define EPSN   1e-6f

enum { ST_ICE, ST_FIRE, ST_CUT, ST_HOLE, ST_COUNT };
enum { SH_CRATE, SH_CRATE_S, SH_BARREL, SH_PBASE, SH_SHAFT, SH_CAP, SH_LINTEL, SH_OBELISK, SH_URN, SH_CRYSTAL, SH_CRYSTAL_S,
       SH_BLOCK, SH_PUMPKIN, SH_POST, SH_DECK, SH_COUNT };

typedef struct { Poly poly; float by; int mat; } Shape;

typedef struct {
    bool alive, asleep;
    uint32_t gen, supgen;
    int mat, sup;
    PG_Color tint;
    PG_V3 p, v, w, ax, ay, az;
    float mass, im, iI, r, vol;
    int nf; PG_V3 pn[MAXF]; float pd[MAXF];
    int ncv; PG_V3 cv[MAXCV];
    float sleep_t, frozen, scorch, appear, die, age, impact, burn;
    bool gnd; int below;
    PG_V3 swallow;
    bool swallowing;
    Poly poly;
} Body;

typedef struct { PG_V3 p, v; float a, b, va, vb, size, life, maxlife; int mat; bool alive; PG_Color tint; } Shard;
enum { FX_GLOW, FX_STAR, FX_SMOKE, FX_RING, FX_BIG };
typedef struct { PG_V3 p, v; float life, max, s0, s1, rot, vrot, grav, drag; PG_Color c; int kind; bool alive; } Fx;
typedef struct { bool on; PG_V3 p, v; float t; } Fireball;
typedef struct { bool on; int slot; PG_V3 p; float depth, t, energy, swallowed; int mats[24], nmat; float spin; } Hole;
typedef struct { int mode; float sx, sy, lx, ly; int hole; } Slot;
typedef struct { float x0, y0, x1, y1, life; } Slash;
typedef struct { PG_V3 eye, fwd, right, up; float focal; PG_Camera cam; } Cam;
typedef struct { int a, b; PG_V3 pt, n; float depth, kinv, acc, bias; PG_V3 ra, rb; } Con;

static Tex T;
static Shape SHP[SH_COUNT];
static Body B[MAXB];
static PG_Mesh *bmesh[MAXB];
static Shard SHD[MAXSH];
static Fx FX[MAXFX];
static Fireball FB[MAXFB];
static Hole HO[MAXHOLE];
static Slot SL[PG_MAX_TOUCH];
static Slash SLASH[6];
static Con CON[MAXCON];
static int ncon;
static uint32_t gen_counter = 1;
static Cam C;
static int staff = ST_FIRE;
static float staff_pulse, idle_t, aim_x = 640, aim_y = 330, tip_x = 640, tip_y = 360;
static float snd_hit, snd_frz, snd_brk, snd_swl;
static int arrangement, n0_big, rebuild_state, fx_next, sh_next;
static float rebuild_t, low_t;
static int hint_i = -1;
static PG_Mesh *m_floor[3], *m_back, *m_arch, *m_sideL, *m_sideR, *m_tower, *m_ped, *m_bowl, *m_sph, *m_cyl, *m_tor, *m_head_ice, *m_shard, *m_swirl_tor;
static int ncut_last_a = -1, ncut_last_b = -1;
static PG_V3 g_lat;
static PG_Mesh *m_pil[3];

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

/* ------------------------------------------------------------------ camera */
static void cam_set(float t)
{
    PG_Camera c;
    c.eye = v3(sinf(t * 0.31f) * 26, 152 + sinf(t * 0.23f) * 6, 470);
    c.target = v3(sinf(t * 0.31f) * 8, 74, -120);
    c.up = v3(0, 1, 0); c.fov_deg = 52; c.near = 20; c.far = 5000;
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

static const float DENS[M_COUNT] = { 0.5f, 0.45f, 2.0f, 2.6f, 1.5f, 0.7f, 0.4f, 1.0f, 2.0f, 1.0f };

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
    for (int f = 0; f < b->poly.nf; f++)
        for (int k = 0; k < b->poly.f[f].n; k++) {
            PG_V3 p = b->poly.f[f].v[k].p; bool dup = false;
            for (int j = 0; j < b->ncv; j++) { PG_V3 d = vsub(b->cv[j], p); if (vdot(d, d) < 0.25f) { dup = true; break; } }
            if (!dup && b->ncv < MAXCV) { b->cv[b->ncv++] = p; float d2 = vdot(p, p); sum2 += d2; if (d2 > r2) r2 = d2; }
        }
    if (b->ncv < 4) return false;
    b->r = sqrtf(r2);
    b->mass = clampf(vol * DENS[b->mat] * 1e-6f, 0.01f, 50.0f);
    b->im = 1.0f / b->mass;
    b->iI = 1.0f / (0.24f * b->mass * (sum2 / (float)b->ncv));
    if (!poly_to_mesh(&b->poly, bmesh[idx])) return false;
    return true;
}

static void body_free(int i) { B[i].alive = false; B[i].gen = ++gen_counter; }
static void wake(int i) { if (B[i].alive) { B[i].asleep = false; B[i].sleep_t = 0; } }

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
        float score = B[i].r + (B[i].asleep ? 0.0f : 18.0f);
        if (score < br) { br = score; best = i; }
    }
    if (best >= 0) { crumble(best); return best; }
    return -1;
}

static void dust_burst(PG_V3 p, float r, int n)
{
    for (int i = 0; i < n; i++) {
        PG_V3 d = rnd_dir();
        fx_add(FX_SMOKE, vadd(p, vmul(d, r * 0.5f)), v3(d.x * 40, fabsf(d.y) * 50 + 20, d.z * 40), pg_rand_range(0.7f, 1.3f), r * 0.5f, r * 1.4f, pg_rgba(150, 140, 160, 120), 0, 1.5f);
    }
}

static void spawn_shards(const Body *b, int n, float spd, bool ice)
{
    for (int k = 0; k < n; k++) {
        PG_V3 d = rnd_dir();
        PG_V3 lp = v3(pg_rand_range(-b->r, b->r) * 0.5f, pg_rand_range(-b->r, b->r) * 0.5f, pg_rand_range(-b->r, b->r) * 0.5f);
        PG_V3 p = b_world(b, lp);
        PG_V3 v = vadd(vmul(b->v, 0.6f), vmul(d, pg_rand_range(spd * 0.3f, spd)));
        v.y += 80;
        shard_add(p, v, ice ? M_ICE : b->mat, pg_rand_range(5, 9) + b->r * 0.07f, b->tint);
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
    PG_V3 p = b->p; float r = b->r;
    spawn_shards(b, clampf(8 + r / 6, 8, 20), 420, icy || b->frozen > 0);
    for (int k = 0; k < 6; k++) fx_add(FX_STAR, vadd(p, vmul(rnd_dir(), r * 0.6f)), vmul(rnd_dir(), 160), 0.9f, 22, 3, pg_rgba(190, 235, 255, 255), 80, 1.2f);
    fx_add(FX_GLOW, p, v3(0, 0, 0), 0.4f, r * 1.2f, r * 3.2f, pg_rgba(120, 190, 255, 200), 0, 0);
    dust_burst(p, r, 3);
    if (snd_ok(&snd_brk, 0.09f)) {
        pg_tone(PG_WAVE_NOISE, 5200, 1400, 170, 0.28f);
        pg_tone(PG_WAVE_BELL, pg_note_hz(pg_rand_int(6, 8)), pg_note_hz(pg_rand_int(4, 6)), 380, 0.22f);
    }
    body_free(i);
}

/* place a copy of a template; returns the slot */
static int spawn_shape(int sh, float x, float base_y, float z, float yaw, int sup, PG_Color tint, float delay)
{
    int i = body_alloc();
    if (i < 0) return -1;
    Body *b = &B[i];
    memset(b, 0, sizeof *b);
    memcpy(&b->poly, &SHP[sh].poly, sizeof(Poly));
    b->mat = SHP[sh].mat; b->tint = tint;
    b->ax = v3(cosf(yaw), 0, -sinf(yaw)); b->ay = v3(0, 1, 0); b->az = v3(sinf(yaw), 0, cosf(yaw));
    b->p = v3(x, base_y + SHP[sh].by, z);
    if (!body_setup(b, i)) { b->alive = false; return -1; }
    b->alive = true; b->gen = ++gen_counter; b->asleep = true;
    b->sup = sup; b->supgen = sup >= 0 ? B[sup].gen : 0;
    b->appear = -delay;
    b->below = -1;
    return i;
}

/* ------------------------------------------------------------------ arrangements */
static PG_Color tc(uint8_t r, uint8_t g, uint8_t b) { return pg_rgb(r, g, b); }

static int pillar(float x, float z, int *cap_out)
{
    int a = spawn_shape(SH_PBASE, x, 0, z, 0, -2, WHITE, 0);
    int s = spawn_shape(SH_SHAFT, x, 24, z, 0.3f, a, WHITE, 0.08f);
    int c = spawn_shape(SH_CAP, x, 164, z, 0, s, WHITE, 0.16f);
    if (cap_out) *cap_out = c;
    return s;
}

static void build_arrangement(int n)
{
    float zc = -70;
    switch (n % 6) {
    case 0: {   /* crate fort */
        int row0[3], row1[2], top;
        for (int i = 0; i < 3; i++) row0[i] = spawn_shape(SH_CRATE, -90 + 90.0f * (float)i, 0, zc, 0.05f * (float)(i - 1), -2, WHITE, 0.05f * (float)i);
        for (int i = 0; i < 2; i++) row1[i] = spawn_shape(SH_CRATE, -45 + 90.0f * (float)i, 84, zc, -0.04f, row0[i], WHITE, 0.2f + 0.05f * (float)i);
        top = spawn_shape(SH_CRATE_S, 0, 168, zc, 0.2f, row1[0], WHITE, 0.35f);
        spawn_shape(SH_PUMPKIN, 0, 224, zc, 0.3f, top, WHITE, 0.45f);
        int b1 = spawn_shape(SH_BARREL, 250, 0, zc + 10, 0, -2, WHITE, 0.1f);
        int b2 = spawn_shape(SH_BARREL, 330, 0, zc + 30, 0, -2, WHITE, 0.15f);
        spawn_shape(SH_BARREL, 290, 92, zc + 20, 0, b1, WHITE, 0.3f); (void)b2;
        int p = pillar(-300, zc - 40, NULL); (void)p;
        spawn_shape(SH_CRYSTAL, -180, 0, zc + 100, 0, -2, tc(120, 220, 255), 0.2f);
        spawn_shape(SH_CRYSTAL_S, -130, 0, zc + 130, 1, -2, tc(255, 120, 220), 0.25f);
        spawn_shape(SH_URN, 160, 0, zc + 130, 0, -2, WHITE, 0.3f);
        spawn_shape(SH_URN, -330, 0, zc + 90, 0, -2, WHITE, 0.3f);
        break; }
    case 1: {   /* colonnade */
        int cap[5];
        for (int i = 0; i < 5; i++) pillar(-300 + 150.0f * (float)i, zc - 60, &cap[i]);
        for (int i = 0; i < 4; i++) spawn_shape(SH_LINTEL, -225 + 150.0f * (float)i, 184, zc - 60, 0, cap[i], WHITE, 0.4f + 0.05f * (float)i);
        spawn_shape(SH_OBELISK, 0, 0, zc + 80, 0.1f, -2, WHITE, 0.3f);
        spawn_shape(SH_URN, -150, 0, zc + 40, 0, -2, WHITE, 0.35f);
        spawn_shape(SH_URN, 150, 0, zc + 40, 0, -2, WHITE, 0.35f);
        spawn_shape(SH_CRYSTAL, -330, 0, zc + 100, 0, -2, tc(255, 190, 90), 0.4f);
        spawn_shape(SH_CRYSTAL, 330, 0, zc + 100, 0, -2, tc(130, 255, 160), 0.4f);
        spawn_shape(SH_PUMPKIN, 0, 0, zc + 170, 0.5f, -2, WHITE, 0.45f);
        break; }
    case 2: {   /* rickety towers */
        float cx[2] = { -150, 190 };
        for (int t = 0; t < 2; t++) {
            int lv = t == 0 ? 2 : 1; int sup[4] = { -2, -2, -2, -2 };
            float base = 0;
            for (int l = 0; l < lv; l++) {
                int post[4]; int k = 0;
                for (int sx = -1; sx <= 1; sx += 2) for (int sz = -1; sz <= 1; sz += 2) {
                    post[k] = spawn_shape(SH_POST, cx[t] + 46.0f * (float)sx, base, zc + 46.0f * (float)sz, 0.1f * (float)k, sup[k], WHITE, 0.08f * (float)l + 0.03f * (float)k); k++;
                }
                int deck = spawn_shape(SH_DECK, cx[t], base + 110, zc, 0.04f * (float)l, post[0], WHITE, 0.2f + 0.1f * (float)l);
                for (int q = 0; q < 4; q++) sup[q] = deck;
                base += 120;
            }
            if (t == 0) { int c = spawn_shape(SH_CRATE_S, cx[t], base, zc, 0.3f, sup[0], WHITE, 0.5f); spawn_shape(SH_PUMPKIN, cx[t], base + 56, zc, 0, c, WHITE, 0.6f); }
            else spawn_shape(SH_BARREL, cx[t], base, zc, 0, sup[0], WHITE, 0.5f);
        }
        spawn_shape(SH_BARREL, 20, 0, zc + 60, 0, -2, WHITE, 0.3f);
        spawn_shape(SH_CRATE, 60, 0, zc + 120, 0.3f, -2, WHITE, 0.35f);
        spawn_shape(SH_CRYSTAL, -300, 0, zc + 70, 0, -2, tc(255, 120, 220), 0.4f);
        spawn_shape(SH_CRYSTAL_S, 340, 0, zc + 70, 0, -2, tc(120, 220, 255), 0.4f);
        break; }
    case 3: {   /* crystal garden */
        int blk[2];
        blk[0] = spawn_shape(SH_BLOCK, -210, 0, zc, 0.2f, -2, WHITE, 0.0f);
        blk[1] = spawn_shape(SH_BLOCK, 210, 0, zc, -0.2f, -2, WHITE, 0.0f);
        spawn_shape(SH_CRYSTAL, -210, 40, zc, 0.5f, blk[0], tc(255, 120, 220), 0.3f);
        spawn_shape(SH_CRYSTAL, 210, 40, zc, 0.5f, blk[1], tc(255, 190, 90), 0.3f);
        spawn_shape(SH_CRYSTAL, 0, 0, zc - 20, 0, -2, tc(120, 220, 255), 0.15f);
        static const PG_Color cols[5] = { { 130, 255, 160, 255 }, { 255, 120, 220, 255 }, { 255, 190, 90, 255 }, { 120, 220, 255, 255 }, { 190, 150, 255, 255 } };
        for (int i = 0; i < 6; i++) {
            float a = (float)i / 6.0f * PG_TAU + 0.3f;
            spawn_shape(i & 1 ? SH_CRYSTAL_S : SH_CRYSTAL, cosf(a) * 105, 0, zc - 20 + sinf(a) * 80, a, -2, cols[i % 5], 0.2f + 0.05f * (float)i);
        }
        spawn_shape(SH_URN, -330, 0, zc + 70, 0, -2, WHITE, 0.4f);
        spawn_shape(SH_URN, 330, 0, zc + 70, 0, -2, WHITE, 0.4f);
        spawn_shape(SH_OBELISK, 0, 0, zc - 150, 0.15f, -2, WHITE, 0.3f);
        break; }
    case 4: {   /* barrels and pumpkins */
        static const int hts[3] = { 3, 2, 3 };
        for (int c = 0; c < 3; c++) {
            int below = -2;
            for (int l = 0; l < hts[c]; l++) below = spawn_shape(SH_BARREL, -170 + 170.0f * (float)c, 92.0f * (float)l, zc, 0.2f * (float)l, below, WHITE, 0.1f * (float)l + 0.05f * (float)c);
            spawn_shape(SH_PUMPKIN, -170 + 170.0f * (float)c, 92.0f * (float)hts[c], zc, 0.4f, below, WHITE, 0.5f);
        }
        for (int i = 0; i < 4; i++) spawn_shape(SH_PUMPKIN, -250 + 160.0f * (float)i, 0, zc + 100 + 20.0f * (float)(i & 1), 0.5f * (float)i, -2, WHITE, 0.3f + 0.05f * (float)i);
        spawn_shape(SH_URN, -330, 0, zc - 20, 0, -2, WHITE, 0.4f);
        spawn_shape(SH_URN, 340, 0, zc - 10, 0, -2, WHITE, 0.4f);
        spawn_shape(SH_CRATE_S, 0, 0, zc + 40, 0.2f, -2, WHITE, 0.35f);
        break; }
    default: {  /* brick wall */
        int prev[6] = { -2, -2, -2, -2, -2, -2 };
        for (int row = 0; row < 6; row++) {
            int cur[6];
            for (int i = 0; i < 5; i++) {
                float x = -184 + 92.0f * (float)i + ((row & 1) ? 46.0f : 0.0f);
                cur[i] = spawn_shape(SH_BLOCK, x, 40.0f * (float)row, zc - 40, 0, row == 0 ? -2 : prev[i], WHITE, 0.06f * (float)row + 0.02f * (float)i);
            }
            for (int i = 0; i < 5; i++) prev[i] = cur[i];
        }
        spawn_shape(SH_OBELISK, -330, 0, zc - 30, 0.1f, -2, WHITE, 0.3f);
        spawn_shape(SH_OBELISK, 330, 0, zc - 30, -0.1f, -2, WHITE, 0.3f);
        spawn_shape(SH_PUMPKIN, 0, 240, zc - 40, 0.2f, prev[2], WHITE, 0.6f);
        spawn_shape(SH_URN, -120, 240, zc - 40, 0, prev[1], WHITE, 0.65f);
        spawn_shape(SH_CRATE, 0, 0, zc + 100, 0.2f, -2, WHITE, 0.4f);
        spawn_shape(SH_BARREL, -230, 0, zc + 110, 0, -2, WHITE, 0.4f);
        spawn_shape(SH_CRYSTAL, 230, 0, zc + 110, 0, -2, tc(120, 220, 255), 0.45f);
        break; }
    }
    int big = 0;
    for (int i = 0; i < MAXB; i++) if (B[i].alive && B[i].r >= 26) big++;
    n0_big = big;
}

static int count_big(void)
{
    int big = 0;
    for (int i = 0; i < MAXB; i++) if (B[i].alive && B[i].die <= 0 && B[i].r >= 26) big++;
    return big;
}

static void start_rebuild(void)
{
    if (rebuild_state) return;
    rebuild_state = 1; rebuild_t = 0;
    for (int i = 0; i < MAXB; i++) if (B[i].alive && B[i].die <= 0) { B[i].die = 0.35f + pg_randf() * 0.35f; B[i].swallowing = false; }
    pg_sfx_whoosh(0.3f);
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
    int mat = b->mat; PG_Color tint = b->tint; float fr = b->frozen, sc = b->scorch, app = b->appear;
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
        q->alive = true; q->gen = ++gen_counter; q->asleep = false; q->sup = -1;
        if (!okh[h]) q->alive = false;
    }
    ncut_last_a = okh[0] ? i : -1; ncut_last_b = okh[1] ? j : -1;
    for (int h = 0; h < 2; h++) {
        if (okh[h] && B[slot[h]].r < 14.0f) { crumble(slot[h]); if (h == 0) ncut_last_a = -1; else ncut_last_b = -1; }
    }
    for (int k = 0; k < ncp; k++) {
        fx_add(FX_STAR, cp[k], vmul(rnd_dir(), 70), 0.8f, 18, 2, tc(210, 250, 255), 40, 1.5f);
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
        int a, c;
        if (cut_body(i, n, d, 300, 140, 70)) { cuts++; a = ncut_last_a; c = ncut_last_b; (void)a; (void)c; }
    }
    if (cuts) {
        pg_tone(PG_WAVE_NOISE, 4200, 900, 150, 0.22f);
        pg_sfx_whoosh(0.25f);
        pg_tone(PG_WAVE_BELL, pg_note_hz(7), pg_note_hz(7) * 0.99f, 420, 0.16f);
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
    int ia = ncut_last_a, ib = ncut_last_b;
    int arr[2] = { ia, ib };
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
    b->frozen = 1;
    for (int k = 0; k < 9; k++) fx_add(FX_STAR, vadd(b->p, vmul(rnd_dir(), b->r * 0.7f)), vmul(rnd_dir(), 90), 1.0f, 22, 4, pg_rgba(200, 240, 255, 255), 40, 1.2f);
    fx_add(FX_GLOW, b->p, v3(0, 0, 0), 0.6f, b->r * 1.3f, b->r * 3.0f, pg_rgba(90, 170, 255, 210), 0, 0);
    fx_add(FX_RING, b->p, v3(0, 0, 0), 0.6f, b->r * 0.8f, b->r * 3.0f, pg_rgba(170, 225, 255, 255), 0, 0);
    if (snd_ok(&snd_frz, 0.14f)) {
        pg_tone(PG_WAVE_BELL, pg_note_hz(8), pg_note_hz(9), 320, 0.2f);
        pg_sfx_sparkle(0.2f);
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
    const float R = 190;
    int budget = 3;
    for (int i = 0; i < MAXB; i++) {
        if (!B[i].alive || B[i].die > 0) continue;
        Body *b = &B[i];
        float d = vlen(vsub(b->p, p)) - b->r * 0.5f;
        if (d >= R) continue;
        float f = clampf(1.0f - (d < 0 ? 0 : d) / R, 0, 1);
        PG_V3 dir = pg_v3_norm(vadd(vsub(b->p, p), v3(0, 35, 0)));
        float sz = 70.0f / (b->r + 30.0f);
        b->scorch = clampf(b->scorch + f * 1.4f, 0, 1);
        b->burn = 1.6f;
        if (b->frozen > 0 && f > 0.3f) { shatter(i, true); continue; }
        if (f > 0.82f && b->r < 34) { crumble(i); continue; }
        impulse(i, vmul(dir, 640 * f * sz), 7 * f);
        if (f > 0.55f && b->r > 22 && budget > 0) { budget--; blast_cut(i, p, 190 * f); }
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
    for (int k = 0; k < 7; k++) fx_add(FX_SMOKE, vadd(p, vmul(rnd_dir(), 40)), v3(pg_rand_range(-30, 30), pg_rand_range(40, 120), pg_rand_range(-30, 30)), pg_rand_range(1.0f, 1.8f), 50, 130, pg_rgba(60, 50, 60, 150), 0, 1.0f);
    pg_tone(PG_WAVE_NOISE, 1600, 160, 420, 0.4f);
    pg_tone(PG_WAVE_SINE, 120, 42, 520, 0.5f);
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

/* ---- black hole */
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
        int mat = h->nmat > 0 ? h->mats[pg_rand() % (uint32_t)h->nmat] : pg_rand_int(0, M_COUNT - 2);
        shard_add(p, vmul(rnd_dir(), pg_rand_range(300, 800)), mat, pg_rand_range(6, 12), WHITE);
    }
    fx_add(FX_BIG, p, v3(0, 0, 0), 0.5f, 50, 300, pg_rgba(200, 140, 255, 220), 0, 0);
    fx_add(FX_RING, p, v3(0, 0, 0), 0.7f, 30, 520, pg_rgba(220, 170, 255, 255), 0, 0);
    fx_add(FX_RING, p, v3(0, 0, 0), 0.9f, 20, 380, pg_rgba(255, 190, 120, 255), 0, 0);
    for (int k = 0; k < 28; k++) fx_add(pg_rand() & 1 ? FX_GLOW : FX_STAR, p, vmul(rnd_dir(), pg_rand_range(150, 600)), pg_rand_range(0.7f, 1.4f), pg_rand_range(10, 22), 2, pg_rgba(200, 140, 255, 255), 100, 1.3f);
    pg_tone(PG_WAVE_SINE, 150, 38, 600, 0.55f);
    pg_tone(PG_WAVE_NOISE, 900, 120, 450, 0.3f);
    h->on = false;
}

static void holes_update(void)
{
    for (int hi = 0; hi < MAXHOLE; hi++) {
        Hole *h = &HO[hi];
        if (!h->on) continue;
        h->t += PG_DT; h->spin += PG_DT * 4;
        float tt = clampf(h->t / 2.5f, 0, 1);
        float core = 12 + 26 * tt, Rp = 150 + 190 * tt;
        if (h->t > 6.5f) { hole_explode(h); continue; }
        /* follow the finger */
        const PG_Touch *t = pg_touches();
        if (h->slot >= 0 && t[h->slot].state != PG_TOUCH_NONE) {
            PG_V3 rd = ray_dir(t[h->slot].x, t[h->slot].y);
            float den = vdot(rd, C.fwd);
            PG_V3 target = vadd(C.eye, vmul(rd, h->depth / (den > 0.2f ? den : 0.2f)));
            target.y = clampf(target.y, 40, 330); target.x = clampf(target.x, -XB + 30, XB - 30); target.z = clampf(target.z, -ZBACK + 30, ZFRONT - 30);
            h->p = pg_v3_lerp(h->p, target, 0.2f);
        }
        for (int i = 0; i < MAXB; i++) {
            Body *b = &B[i];
            if (!b->alive || b->die > 0) continue;
            PG_V3 dd = vsub(h->p, b->p); float d = vlen(dd);
            if (d > Rp + b->r) continue;
            float s = clampf(1.0f - d / (Rp + b->r), 0, 1);
            wake(i);
            PG_V3 dir = vmul(dd, 1.0f / (d + 1.0f));
            PG_V3 tang = pg_v3_norm(vcross(v3(0, 1, 0), dir));
            float a = 2800 * s * s + 260 * s;
            b->v = vadd(b->v, vmul(dir, a * PG_DT));
            b->v = vadd(b->v, vmul(tang, a * 0.55f * PG_DT));
            b->v.y += 700 * s * PG_DT;
            b->v = vmul(b->v, 1.0f - 2.5f * s * PG_DT);
            if (d < core + b->r * 0.35f + 8) {
                b->die = 0.3f; b->swallowing = true; b->swallow = h->p;
                h->energy += b->r; h->swallowed += b->r;
                if (h->nmat < 24) h->mats[h->nmat++] = b->mat;
                if (snd_ok(&snd_swl, 0.16f)) pg_tone(PG_WAVE_SINE, 260, 90, 200, 0.18f);
            }
        }
        for (int k = 0; k < MAXSH; k++) {
            Shard *s = &SHD[k];
            if (!s->alive) continue;
            PG_V3 dd = vsub(h->p, s->p); float d = vlen(dd);
            if (d > Rp) continue;
            float sc = 1.0f - d / Rp;
            PG_V3 dir = vmul(dd, 1.0f / (d + 1.0f));
            s->v = vadd(s->v, vadd(vmul(dir, 3600 * sc * sc * PG_DT), vmul(pg_v3_norm(vcross(v3(0, 1, 0), dir)), 1500 * sc * PG_DT)));
            s->v = vmul(s->v, 1.0f - 3.0f * sc * PG_DT);
            if (d < core + 8) { s->alive = false; h->swallowed += 1; if (h->nmat < 24) h->mats[h->nmat++] = s->mat; }
        }
    }
}

/* ------------------------------------------------------------------ physics */
static const float PLN[5][4] = { { 0, 1, 0, 0 }, { 1, 0, 0, -XB }, { -1, 0, 0, -XB }, { 0, 0, 1, -ZBACK }, { 0, 0, -1, -ZFRONT } };

static void add_con(int a, int b, PG_V3 pt, PG_V3 n, float depth)
{
    if (ncon >= MAXCON) return;
    Con *c = &CON[ncon++];
    memset(c, 0, sizeof *c);
    c->a = a; c->b = b; c->pt = pt; c->n = n; c->depth = depth;
}

static void pair_verts(int x, int y)
{
    Body *X = &B[x], *Y = &B[y];
    int found = 0;
    float R2 = Y->r * Y->r;
    for (int k = 0; k < X->ncv; k++) {
        PG_V3 w = b_world(X, X->cv[k]);
        PG_V3 dd = vsub(w, Y->p);
        if (vdot(dd, dd) > R2) continue;
        PG_V3 l = b_local(Y, w);
        float best = -1e9f; int bf = -1; bool out = false;
        for (int f = 0; f < Y->nf; f++) {
            float s = vdot(Y->pn[f], l) - Y->pd[f];
            if (s > 0) { out = true; break; }
            if (s > best) { best = s; bf = f; }
        }
        if (!out && bf >= 0) { add_con(x, y, w, b_wdir(Y, Y->pn[bf]), -best); if (++found >= 6) break; }
    }
}

static void integrate(Body *b)
{
    b->v.y -= GRAV * PG_DT;
    float damp = 1.0f - 0.12f * PG_DT;
    b->v = vmul(b->v, damp);
    b->w = vmul(b->w, 1.0f - 0.35f * PG_DT);
    float sp = vlen(b->v); if (sp > 1500) b->v = vmul(b->v, 1500 / sp);
    float ws = vlen(b->w); if (ws > 16) b->w = vmul(b->w, 16 / ws);
    b->p = vadd(b->p, vmul(b->v, PG_DT));
    PG_V3 *ax[3] = { &b->ax, &b->ay, &b->az };
    for (int k = 0; k < 3; k++) *ax[k] = vadd(*ax[k], vmul(vcross(b->w, *ax[k]), PG_DT));
    b->ax = pg_v3_norm(b->ax);
    b->az = pg_v3_norm(vsub(b->az, vmul(b->ax, vdot(b->ax, b->az))));
    b->ay = vcross(b->az, b->ax);
}

static void physics(void)
{
    for (int i = 0; i < MAXB; i++) {
        Body *b = &B[i];
        if (!b->alive) continue;
        b->age += PG_DT;
        if (b->appear < 1) { b->appear += PG_DT / 0.7f; if (b->appear > 1) b->appear = 1; }
        if (b->die > 0) {
            b->die -= PG_DT;
            if (b->swallowing) b->p = pg_v3_lerp(b->p, b->swallow, 0.3f);
            if (b->die <= 0) { if (!b->swallowing) burst_sparks(b->p, 3, 90, pg_rgba(180, 160, 255, 255), 0); body_free(i); }
            continue;
        }
        if (b->burn > 0) {
            b->burn -= PG_DT;
            if ((pg_ticks() + (uint64_t)i) % 6 == 0) fx_add(FX_GLOW, vadd(b->p, vmul(rnd_dir(), b->r * 0.6f)), v3(pg_rand_range(-12, 12), pg_rand_range(30, 80), pg_rand_range(-12, 12)), 0.8f, 16, 4, pg_rgba(255, 130, 40, 220), -60, 0.5f);
        }
        if (b->asleep) {
            if (b->sup >= 0) { Body *s = &B[b->sup]; if (!s->alive || s->gen != b->supgen || !s->asleep || s->die > 0) wake(i); }
            continue;
        }
        if (!v3ok(b->p) || !v3ok(b->v) || !v3ok(b->w)) { body_free(i); continue; }
        integrate(b);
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
                if (s < 0) add_con(i, -1, w, v3(PLN[p][0], PLN[p][1], PLN[p][2]), -s);
            }
        }
    }
    int pairs = 0;
    for (int i = 0; i < MAXB; i++) {
        Body *a = &B[i];
        if (!a->alive || a->die > 0) continue;
        for (int j = i + 1; j < MAXB; j++) {
            Body *b = &B[j];
            if (!b->alive || b->die > 0) continue;
            if (a->asleep && b->asleep) continue;
            PG_V3 dd = vsub(a->p, b->p);
            float rr = a->r + b->r;
            if (vdot(dd, dd) > rr * rr) continue;
            if (a->asleep || b->asleep) {
                int sl = a->asleep ? i : j;
                float sp = vlen(a->asleep ? b->v : a->v);
                if (sp > 140) wake(sl);
            }
            if (++pairs > 260) break;
            pair_verts(i, j); pair_verts(j, i);
        }
    }
    /* solver */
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
        float e = a->frozen > 0 ? 0.05f : a->mat == M_PUMPKIN ? 0.3f : 0.18f;
        k->bias = vn < -150 ? -e * vn : 0;
        if (vn < -90) { if (-vn > a->impact) a->impact = -vn; if (b && -vn > b->impact) b->impact = -vn; }
    }
    for (int it = 0; it < 6; it++)
        for (int c = 0; c < ncon; c++) {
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
                    float jt = -vtl / kt, mu = 0.6f * k->acc;
                    jt = clampf(jt, -mu, mu);
                    PG_V3 Pt = vmul(tdir, jt);
                    if (!sa) { a->v = vadd(a->v, vmul(Pt, ima)); a->w = vadd(a->w, vmul(vcross(k->ra, Pt), iia)); }
                    if (!sb) { b->v = vsub(b->v, vmul(Pt, imb)); b->w = vsub(b->w, vmul(vcross(k->rb, Pt), iib)); }
                }
            }
        }
    /* position correction (averaged per body so many contact points do not add up) */
    static PG_V3 corr[MAXB]; static int cnt[MAXB];
    memset(corr, 0, sizeof corr); memset(cnt, 0, sizeof cnt);
    for (int c = 0; c < ncon; c++) {
        Con *k = &CON[c];
        Body *a = &B[k->a], *b = k->b >= 0 ? &B[k->b] : NULL;
        float pen = clampf(k->depth - 0.5f, 0, 14) * 0.45f;
        if (pen <= 0) continue;
        bool sa = a->asleep, sb = !b || b->asleep;
        float ia = sa ? 0 : a->im, ib = sb ? 0 : b->im;
        float tot = ia + ib; if (tot <= 0) continue;
        if (!sa) { corr[k->a] = vadd(corr[k->a], vmul(k->n, pen * ia / tot)); cnt[k->a]++; }
        if (!sb) { corr[k->b] = vsub(corr[k->b], vmul(k->n, pen * ib / tot)); cnt[k->b]++; }
        if (!sa && k->n.y > 0.6f) { if (k->b < 0) a->gnd = true; else a->below = k->b; }
        if (!sb && k->n.y < -0.6f && b) b->below = k->a;
    }
    for (int i = 0; i < MAXB; i++) if (cnt[i] > 0 && B[i].alive) B[i].p = vadd(B[i].p, vmul(corr[i], 1.0f / (float)cnt[i]));

    for (int i = 0; i < MAXB; i++) {
        Body *b = &B[i];
        if (!b->alive || b->die > 0 || b->asleep) continue;
        for (int c = 0; c < ncon && b->impact < 0; c++) (void)c;
        if (b->frozen > 0 && b->impact > 360) { shatter(i, true); continue; }
        if (b->impact > 170 && snd_ok(&snd_hit, 0.085f)) {
            float vol = clampf(0.15f + b->impact / 2400.0f, 0.15f, 0.45f);
            if (b->mat == M_CRYSTAL || b->frozen > 0) pg_tone(PG_WAVE_BELL, pg_note_hz(pg_rand_int(4, 9)), pg_note_hz(pg_rand_int(4, 9)), 300, vol * 0.7f);
            else if (b->mat == M_CRATE || b->mat == M_PLANK || b->mat == M_BARREL) pg_sfx_tap(vol);
            else pg_sfx_thud(vol);
            if (b->impact > 420) dust_burst(b->p, b->r * 0.5f, 1);
        }
        /* sleep */
        float sp = vlen(b->v), ws = vlen(b->w);
        bool support = b->gnd || (b->below >= 0 && B[b->below].asleep);
        if (support && sp < 14 && ws < 0.5f) b->sleep_t += PG_DT; else b->sleep_t = 0;
        if (b->sleep_t > 0.45f) {
            b->asleep = true; b->v = v3(0, 0, 0); b->w = v3(0, 0, 0);
            if (b->gnd || b->below < 0) { b->sup = -2; } else { b->sup = b->below; b->supgen = B[b->below].gen; }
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
static const PG_Color ACCENT[ST_COUNT] = { { 130, 215, 255, 255 }, { 255, 140, 50, 255 }, { 150, 240, 255, 255 }, { 190, 120, 255, 255 } };

static void staff_geom(PG_V3 *base, PG_V3 *tip)
{
    PG_V3 d = ray_dir(tip_x, tip_y);
    *tip = vadd(C.eye, vmul(d, 215));
    *base = vadd(C.eye, vadd(vmul(C.right, 84), vadd(vmul(C.up, -138), vmul(C.fwd, 170))));
}
static void staff_tip_world(PG_V3 *tip) { PG_V3 b; staff_geom(&b, tip); }

/* ------------------------------------------------------------------ input */
#define NBTN 5
static const float BTN_X[NBTN] = { 96, 220, 344, 468, 876 };
#define BTN_Y 474.0f

static int ui_hit(float x, float y)
{
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < NBTN; i++) {
        float dx = x - BTN_X[i], dy = y - BTN_Y;
        if (fabsf(dx) < 64 && dy > -66 && dy < 80) { float d = dx * dx + dy * dy; if (d < bd) { bd = d; best = i; } }
    }
    return best;
}

static void open_hole(int slot, float x, float y)
{
    int hi = -1;
    for (int i = 0; i < MAXHOLE; i++) if (!HO[i].on) { hi = i; break; }
    if (hi < 0) return;
    int bi; PG_V3 rd = ray_dir(x, y);
    PG_V3 q = aim_point(x, y, &bi);
    if (bi >= 0) q = vsub(q, vmul(rd, 40));
    q.y = clampf(q.y, 55, 300); q.x = clampf(q.x, -XB + 30, XB - 30); q.z = clampf(q.z, -ZBACK + 30, ZFRONT - 30);
    HO[hi] = (Hole){ true, slot, q, vdot(vsub(q, C.eye), C.fwd), 0, 0, 0, { 0 }, 0, 0 };
    SL[slot].hole = hi;
    staff_pulse = 1;
    pg_tone(PG_WAVE_SINE, 150, 62, 420, 0.3f);
}

static void input(void)
{
    const PG_Touch *t = pg_touches();
    bool any = false;
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *p = &t[i];
        Slot *s = &SL[i];
        if (p->state == PG_TOUCH_NONE) { s->mode = 0; continue; }
        any = true;
        if (p->state == PG_TOUCH_DOWN) {
            idle_t = 0;
            s->sx = p->x; s->sy = p->y; s->lx = p->x; s->ly = p->y; s->hole = -1; s->mode = 0;
            if (p->y < 96 && (p->x < 96 || p->x > PG_W - 96)) { s->mode = -1; continue; }
            int u = ui_hit(p->x, p->y);
            if (u >= 0) {
                s->mode = 1;
                if (u < ST_COUNT) { if (staff != u) { staff = u; staff_pulse = 1; pg_sfx_chime(2 + u * 2, 0.3f); burst_sparks(vadd(C.eye, vmul(ray_dir(tip_x, tip_y), 215)), 8, 120, ACCENT[u], 0); } }
                else start_rebuild();
                continue;
            }
            if (staff == ST_ICE) { s->mode = 2; ice_touch(p->x, p->y, true, 0); }
            else if (staff == ST_FIRE) { s->mode = 3; fire_launch(p->x, p->y); }
            else if (staff == ST_CUT) s->mode = 4;
            else { s->mode = 5; open_hole(i, p->x, p->y); }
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
    float tx, ty;
    float tm = pg_time();
    if (idle_t < 5) { tx = lerpf(720, aim_x, 0.55f); ty = lerpf(380, aim_y, 0.5f); }
    else { tx = 720 + sinf(tm * 0.6f) * 40; ty = 380 + sinf(tm * 0.9f) * 14; }
    tip_x += (tx - tip_x) * 0.18f; tip_y += (ty - tip_y) * 0.18f;

    if (pg_ticks() % 30 == 0) {
        int big = count_big(); float br = 0; hint_i = -1;
        for (int i = 0; i < MAXB; i++) if (B[i].alive && B[i].die <= 0 && B[i].asleep && B[i].r > br) { br = B[i].r; hint_i = i; }
        if (!rebuild_state && n0_big > 0 && (float)big <= fmaxf(2.0f, (float)n0_big * 0.15f)) low_t += 0.5f; else low_t = 0;
        if (low_t >= 3.0f) { low_t = 0; start_rebuild(); }
    }
    if (rebuild_state) {
        bool any = false;
        for (int i = 0; i < MAXB; i++) if (B[i].alive) any = true;
        rebuild_t += PG_DT;
        if (!any || rebuild_t > 2.5f) {
            for (int i = 0; i < MAXB; i++) if (B[i].alive) body_free(i);
            arrangement = (arrangement + pg_rand_int(1, 5)) % 6;
            build_arrangement(arrangement);
            rebuild_state = 0;
            for (int k = 0; k < 30; k++) fx_add(FX_STAR, v3(pg_rand_range(-300, 300), 4, pg_rand_range(-200, 60)), v3(0, pg_rand_range(80, 220), 0), 1.2f, 20, 3, pg_rgba(200, 160, 255, 255), -20, 0.5f);
            pg_tone(PG_WAVE_BELL, pg_note_hz(3), pg_note_hz(8), 700, 0.25f);
        }
    }
}

/* ------------------------------------------------------------------ rendering */
static PG_M4 frame_m4(PG_V3 x, PG_V3 y, PG_V3 z, PG_V3 p)
{
    PG_M4 m = pg_m4_identity();
    m.m[0] = x.x; m.m[1] = x.y; m.m[2] = x.z; m.m[4] = y.x; m.m[5] = y.y; m.m[6] = y.z; m.m[8] = z.x; m.m[9] = z.y; m.m[10] = z.z;
    m.m[12] = p.x; m.m[13] = p.y; m.m[14] = p.z;
    return m;
}

static void tex_quad(PG_Tex tex, PG_V3 c, float half, float rot, PG_Color col, unsigned fl)
{
    PG_Vertex v[4];
    static const float ox[4] = { -1, 1, 1, -1 }, oz[4] = { 1, 1, -1, -1 }, uu[4] = { 0, 1, 1, 0 }, vv[4] = { 1, 1, 0, 0 };
    float cs = cosf(rot), sn = sinf(rot);
    for (int i = 0; i < 4; i++) {
        float x = ox[i] * half, z = oz[i] * half;
        v[i] = (PG_Vertex){ c.x + x * cs - z * sn, c.y, c.z + x * sn + z * cs, 0, 1, 0, uu[i], vv[i], col };
    }
    pg3d_tri(tex, &v[0], &v[1], &v[2], fl); pg3d_tri(tex, &v[0], &v[2], &v[3], fl);
}

static PG_Mesh *mesh_from_poly(const Poly *P)
{
    int nv = 0, ni = 0;
    for (int f = 0; f < P->nf; f++) { nv += P->f[f].n; ni += 3 * (P->f[f].n - 2); }
    PG_Mesh *m = pg_mesh_new(nv, ni);
    poly_to_mesh(P, m);
    return m;
}

typedef struct { PG_Vertex *v; uint16_t *i; int nv, ni; } MB;
static void mb_quad(MB *m, PG_V3 p0, PG_V3 p1, PG_V3 p2, PG_V3 p3, PG_V3 n)
{
    PG_V3 p[4] = { p0, p1, p2, p3 }; static const float u[4] = { 0, 1, 1, 0 }, w[4] = { 1, 1, 0, 0 };
    int b = m->nv;
    for (int k = 0; k < 4; k++) m->v[m->nv++] = (PG_Vertex){ p[k].x, p[k].y, p[k].z, n.x, n.y, n.z, u[k], w[k], WHITE };
    uint16_t id[6] = { (uint16_t)b, (uint16_t)(b + 1), (uint16_t)(b + 2), (uint16_t)b, (uint16_t)(b + 2), (uint16_t)(b + 3) };
    for (int k = 0; k < 6; k++) m->i[m->ni++] = id[k];
}
static PG_Mesh *mb_done(MB *m) { PG_Mesh *r = pg_mesh_build(m->v, m->nv, m->i, m->ni); free(m->v); free(m->i); return r; }
static MB mb_new(int quads) { MB m = { malloc(sizeof(PG_Vertex) * 4 * (size_t)quads), malloc(sizeof(uint16_t) * 6 * (size_t)quads), 0, 0 }; if (!m.v || !m.i) pg_fatal("out of memory"); return m; }

#define WALL_H 120.0f
#define WALL_ROWS 2
#define WALL_BACK_Z (-390.0f)
#define WALL_SIDE_X 470.0f

static void build_env(void)
{
    for (int variant = 0; variant < 3; variant++) {
        MB m = mb_new(200);
        for (int zi = 0; zi < 10; zi++)
            for (int xi = 0; xi < 14; xi++) {
                if ((int)((uint32_t)(xi * 7 + zi * 13 + 3) % 3u) != variant) continue;
                float x0 = -700 + 100.0f * (float)xi, z0 = -480 + 100.0f * (float)zi;
                mb_quad(&m, v3(x0, 0, z0 + 100), v3(x0 + 100, 0, z0 + 100), v3(x0 + 100, 0, z0), v3(x0, 0, z0), v3(0, 1, 0));
            }
        m_floor[variant] = mb_done(&m);
    }
    MB mbk = mb_new(40), mar = mb_new(10);
    for (int c = 0; c < 8; c++)
        for (int r = 0; r < WALL_ROWS; r++) {
            float x0 = -480 + 120.0f * (float)c, y0 = WALL_H * (float)r;
            MB *dst = (r == 0 && (c == 2 || c == 5)) ? &mar : &mbk;
            mb_quad(dst, v3(x0, y0, WALL_BACK_Z), v3(x0 + 120, y0, WALL_BACK_Z), v3(x0 + 120, y0 + WALL_H, WALL_BACK_Z), v3(x0, y0 + WALL_H, WALL_BACK_Z), v3(0, 0, 1));
        }
    m_back = mb_done(&mbk); m_arch = mb_done(&mar);
    MB ml = mb_new(40), mr = mb_new(40);
    for (int c = 0; c < 7; c++)
        for (int r = 0; r < WALL_ROWS; r++) {
            float zn = 270 - 100.0f * (float)c, zf = zn - 100, y0 = WALL_H * (float)r;
            mb_quad(&ml, v3(-WALL_SIDE_X, y0, zn), v3(-WALL_SIDE_X, y0, zf), v3(-WALL_SIDE_X, y0 + WALL_H, zf), v3(-WALL_SIDE_X, y0 + WALL_H, zn), v3(1, 0, 0));
            mb_quad(&mr, v3(WALL_SIDE_X, y0, zf), v3(WALL_SIDE_X, y0, zn), v3(WALL_SIDE_X, y0 + WALL_H, zn), v3(WALL_SIDE_X, y0 + WALL_H, zf), v3(-1, 0, 0));
        }
    m_sideL = mb_done(&ml); m_sideR = mb_done(&mr);
    m_tower = pg_mesh_box(1, 1, 1);
    m_pil[0] = mesh_from_poly(&SHP[SH_PBASE].poly); m_pil[1] = mesh_from_poly(&SHP[SH_SHAFT].poly); m_pil[2] = mesh_from_poly(&SHP[SH_CAP].poly);
}

static void make_shapes(void)
{
    static const float barrel[6][2] = { { 26, -46 }, { 33, -34 }, { 36, -12 }, { 36, 12 }, { 33, 34 }, { 26, 46 } };
    static const float shaft[5][2] = { { 22, -70 }, { 24, -34 }, { 24.8f, 0 }, { 24, 34 }, { 22, 70 } };
    static const float obel[3][2] = { { 30, -80 }, { 20, 48 }, { 0, 86 } };
    static const float urn[7][2] = { { 15, -36 }, { 26, -24 }, { 32, -6 }, { 32, 10 }, { 26, 24 }, { 18, 32 }, { 14, 36 } };
    static const float cry[4][2] = { { 13, -50 }, { 17, -40 }, { 17, 25 }, { 0, 62 } };
    static const float crys[4][2] = { { 8.5f, -33 }, { 11, -26 }, { 11, 16 }, { 0, 40 } };
    static const float pump[7][2] = { { 14, -26 }, { 28, -20 }, { 36, -9 }, { 38, 0 }, { 36, 9 }, { 28, 20 }, { 14, 26 } };
#define BOX(id, mat_, hx, hy, hz, b) do { poly_box(&SHP[id].poly, hx, hy, hz, b); SHP[id].by = hy; SHP[id].mat = mat_; } while (0)
#define LATHE(id, mat_, n, prof, np, flat, rot) do { poly_lathe(&SHP[id].poly, n, prof, np, flat, rot); SHP[id].by = -(prof)[0][1]; SHP[id].mat = mat_; } while (0)
    BOX(SH_CRATE, M_CRATE, 42, 42, 42, 8);   BOX(SH_CRATE_S, M_CRATE, 28, 28, 28, 6);
    LATHE(SH_BARREL, M_BARREL, 16, barrel, 6, 0, 0);
    BOX(SH_PBASE, M_STONE, 44, 12, 44, 5);   LATHE(SH_SHAFT, M_STONE, 16, shaft, 5, 0, 0);
    BOX(SH_CAP, M_STONE, 40, 10, 40, 4);     BOX(SH_LINTEL, M_STONE, 72, 12, 32, 5);
    LATHE(SH_OBELISK, M_OBELISK, 4, obel, 3, 1, 0.125f);
    LATHE(SH_URN, M_URN, 16, urn, 7, 0, 0);
    LATHE(SH_CRYSTAL, M_CRYSTAL, 6, cry, 4, 1, 0);  LATHE(SH_CRYSTAL_S, M_CRYSTAL, 6, crys, 4, 1, 0);
    BOX(SH_BLOCK, M_BRICK, 46, 20, 26, 4);
    LATHE(SH_PUMPKIN, M_PUMPKIN, 16, pump, 7, 0, 0);
    BOX(SH_POST, M_PLANK, 7, 55, 7, 0);      BOX(SH_DECK, M_PLANK, 62, 5, 62, 0);
#undef BOX
#undef LATHE
}

static void draw_body(const Body *b)
{
    if (b->appear <= 0) return;
    float e = clampf(b->appear, 0, 1);
    float s = e < 1 ? 0.35f + 0.65f * (1 - (1 - e) * (1 - e)) : 1;
    if (b->die > 0) s *= clampf(b->die / 0.3f, 0.05f, 1);
    PG_M4 m = frame_m4(vmul(b->ax, s), vmul(b->ay, s), vmul(b->az, s), vadd(b->p, v3(0, -(1 - e) * 30, 0)));
    PG_Tex tex = b->frozen > 0 ? T.mat[M_ICE] : T.mat[b->mat];
    float sc = 1.0f - 0.62f * b->scorch;
    PG_Color tint = pg_rgb((uint8_t)(b->tint.r * sc), (uint8_t)(b->tint.g * sc * (b->scorch > 0 ? 0.92f : 1)), (uint8_t)(b->tint.b * sc * (b->scorch > 0 ? 0.85f : 1)));
    if (b->frozen > 0) tint = pg_rgb(235, 245, 255);
    pg3d_mesh(bmesh[b - B], tex, &m, tint, 0);
}

static void render_hole(const Hole *h)
{
    float tt = clampf(h->t / 2.5f, 0, 1);
    float core = 12 + 26 * tt, Rp = 150 + 190 * tt;
    float pulse = 1.0f + 0.05f * sinf(h->t * 5);
    PG_V3 p = h->p;
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, core * 6.5f * pulse, core * 6.5f * pulse, 0, pg_rgba(150, 70, 255, 150), PG3D_ADDITIVE);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), p, core * 2.4f, core * 2.4f, 0, pg_rgba(4, 0, 10, 255), 0);
    PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_x(1.05f), pg_m4_mul(pg_m4_rot_y(h->spin), pg_m4_scale(core * 2.1f, core * 2.1f, core * 2.1f))));
    pg3d_mesh(m_swirl_tor, T.swirl, &m, pg_rgba(255, 255, 255, 230), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    PG_M4 m2 = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_x(0.55f), pg_m4_mul(pg_m4_rot_z(-h->spin * 0.7f), pg_m4_scale(core * 2.9f, core * 2.9f, core * 2.9f))));
    pg3d_mesh(m_swirl_tor, T.swirl, &m2, pg_rgba(255, 255, 255, 120), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    for (int k = 0; k < 18; k++) {
        float fr = fmodf(h->t * 0.55f + (float)k / 18.0f, 1.0f);
        float ang = h->spin * (1.0f + 0.3f * (float)(k % 3)) + (float)k * PG_TAU / 18.0f + fr * 3.0f;
        float rr = lerpf(Rp * 0.85f, core * 1.3f, fr * fr);
        PG_V3 q = v3(p.x + cosf(ang) * rr, p.y + sinf(ang) * rr * 0.32f, p.z + sinf(ang) * rr * 0.85f);
        PG_Color c = fr < 0.5f ? pg_rgba(190, 120, 255, 230) : pg_rgba(255, 170, 70, 240);
        float sz = 7 + 12 * (1 - fr);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), q, sz, sz, 0, c, PG3D_ADDITIVE);
    }
}

static void render_staff(void)
{
    float tm = pg_time();
    PG_V3 base, tip; staff_geom(&base, &tip);
    PG_V3 Y = pg_v3_norm(vsub(tip, base));
    tip = vsub(tip, vmul(Y, staff_pulse * 12));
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
    PG_Color ac = ACCENT[staff];
    if (staff == ST_ICE) {
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 18, 0), pg_m4_rot_y(tm * 1.2f)));
        pg3d_mesh(m_head_ice, T.mat[M_CRYSTAL], &m, pg_rgb(150, 225, 255), 0);
    } else if (staff == ST_FIRE) {
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 14, 0), pg_m4_scale(12, 12, 12)));
        pg3d_mesh(m_sph, T.lava, &m, WHITE, PG3D_UNLIT);
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 14, 0), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(18, 18, 18))));
        pg3d_mesh(m_tor, T.gold, &m, WHITE, 0);
    } else if (staff == ST_CUT) {
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 18, 0), pg_m4_mul(pg_m4_rot_y(tm * 1.6f), pg_m4_scale(19, 19, 19))));
        pg3d_mesh(m_tor, T.steel, &m, pg_rgb(170, 250, 255), PG3D_UNLIT);
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 18, 0), pg_m4_scale(5, 5, 5)));
        pg3d_mesh(m_sph, T.steel, &m, WHITE, PG3D_UNLIT);
    } else {
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 16, 0), pg_m4_scale(9, 9, 9)));
        pg3d_mesh(m_sph, T.swirl, &m, pg_rgb(40, 20, 70), 0);
        m = pg_m4_mul(H, pg_m4_mul(pg_m4_translate(0, 16, 0), pg_m4_mul(pg_m4_rot_x(1.0f), pg_m4_mul(pg_m4_rot_y(tm * 2.0f), pg_m4_scale(19, 19, 19)))));
        pg3d_mesh(m_tor, T.swirl, &m, WHITE, PG3D_UNLIT);
    }
    PG_V3 hp = vadd(tip, vmul(Y, 16));
    float gs = 70 + staff_pulse * 60 + 8 * sinf(tm * 4);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), hp, gs, gs, 0, pg_rgba(ac.r, ac.g, ac.b, 200), PG3D_ADDITIVE);
    if (staff == ST_FIRE) {
        for (int k = 0; k < 3; k++) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vadd(hp, v3(sinf(tm * 7 + (float)k) * 2, 8 + (float)k * 6, 0)), 30 - (float)k * 7, 36 - (float)k * 8, 0, pg_rgba(255, 220, 120, 230), PG3D_ADDITIVE);
    }
}

static void render_world(SDL_Renderer *r)
{
    float tm = pg_time();
    pg3d_begin(&C.cam);
    /* ---- backdrop (BG: drawn in submission order) */
    {
        PG_V3 mp = vadd(C.eye, vmul(ray_dir(760, 92), 3200));
        pg3d_sprite(T.moonglow, mp, 760, 760, 0, pg_rgba(255, 255, 255, 140), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_DISC), mp, 250, 250, 0, pg_rgba(255, 244, 214, 255), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
        for (int i = 0; i < 46; i++) {
            uint32_t h = (uint32_t)i * 2654435761u;
            float sx = (float)((h >> 8) % 960), sy = 4 + (float)((h >> 20) % 150);
            float a = 0.5f + 0.5f * sinf(tm * 0.8f + (float)i);
            PG_V3 sp = vadd(C.eye, vmul(ray_dir(sx, sy), 3300));
            pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), sp, 22, 22, 0, pg_rgba(255, 255, 255, (uint8_t)(110 + 120 * a)), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
        }
        static const float tx[6] = { -1500, -820, -300, 420, 980, 1600 }, th[6] = { 700, 520, 860, 600, 780, 560 }, tw[6] = { 160, 120, 170, 140, 150, 110 };
        for (int i = 0; i < 6; i++) {
            PG_M4 m = pg_m4_mul(pg_m4_translate(tx[i], th[i] * 0.5f - 80, -2400), pg_m4_scale(tw[i], th[i] * 0.5f, tw[i]));
            pg3d_mesh(m_tower, T.brick, &m, pg_rgb(70, 54, 120), PG3D_BG | PG3D_UNLIT);
            m = pg_m4_mul(pg_m4_translate(tx[i], th[i] - 40, -2400), pg_m4_scale(tw[i] * 1.2f, 40, tw[i] * 1.2f));
            pg3d_mesh(m_tower, T.brick, &m, pg_rgb(70, 54, 120), PG3D_BG | PG3D_UNLIT);
        }
    }
    PG_M4 id = pg_m4_identity();
    pg3d_mesh(m_back, T.brick, &id, WHITE, PG3D_BG);
    pg3d_mesh(m_arch, T.arch, &id, WHITE, PG3D_BG);
    pg3d_mesh(m_sideL, T.brick, &id, WHITE, PG3D_BG);
    pg3d_mesh(m_sideR, T.brick, &id, WHITE, PG3D_BG);
    for (int i = 0; i < 3; i++) pg3d_mesh(m_floor[i], T.floor[i], &id, WHITE, PG3D_BG);
    PG_Color ac = ACCENT[staff];
    float rp = 0.5f + 0.25f * sinf(tm * 1.1f);
    tex_quad(T.rune, v3(0, 0.6f, -70), 235, tm * 0.12f, pg_rgba(ac.r, ac.g, ac.b, (uint8_t)(255 * rp * 0.7f)), PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    static const float tpx[4] = { -300, 300, -438, 438 }, tpz[4] = { -340, -340, -120, -120 };
    for (int i = 0; i < 4; i++) {
        float fl = 0.85f + 0.15f * sinf(tm * 5.3f + (float)i * 1.7f) * sinf(tm * 3.1f + (float)i);
        tex_quad(T.pool, v3(tpx[i], 0.5f, tpz[i]), 190, 0, pg_rgba(255, 255, 255, (uint8_t)(150 * fl)), PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    }
    /* ---- soft shadows */
    for (int i = 0; i < MAXB; i++) {
        const Body *b = &B[i];
        if (!b->alive || b->appear <= 0.2f || b->p.y > 380) continue;
        float h = clampf(1.0f - (b->p.y - b->r * 0.6f) / 340.0f, 0.1f, 1);
        float k = b->die > 0 ? clampf(b->die / 0.3f, 0, 1) : 1;
        pg3d_blob_shadow(b->p.x + 6, 1.2f, b->p.z + 4, b->r * 1.35f, 0.34f * h * k);
        pg3d_blob_shadow(b->p.x + 4, 1.4f, b->p.z + 3, b->r * 0.85f, 0.38f * h * k);
    }
    for (int i = 0; i < 4; i++) pg3d_blob_shadow(tpx[i] + 8, 1.2f, tpz[i] + 6, 42, 0.5f);
    /* ---- wall pilasters and torches */
    {
        static const float px[4] = { -400, -120, 120, 400 };
        for (int i = 0; i < 4; i++) {
            PG_M4 pm = pg_m4_translate(px[i], 12, -362);
            pg3d_mesh(m_pil[0], T.mat[M_STONE], &pm, WHITE, 0);
            pm = pg_m4_translate(px[i], 94, -362); pg3d_mesh(m_pil[1], T.mat[M_STONE], &pm, WHITE, 0);
            pm = pg_m4_translate(px[i], 174, -362); pg3d_mesh(m_pil[2], T.mat[M_STONE], &pm, WHITE, 0);
        }
    }
    for (int i = 0; i < 4; i++) {
        PG_M4 m = pg_m4_translate(tpx[i], 52, tpz[i]);
        pg3d_mesh(m_ped, T.mat[M_STONE], &m, WHITE, 0);
        m = pg_m4_translate(tpx[i], 112, tpz[i]);
        pg3d_mesh(m_bowl, T.mat[M_URN], &m, pg_rgb(255, 210, 150), 0);
        float f1 = 1.0f + 0.12f * sinf(tm * 7.0f + (float)i * 2.0f) + 0.08f * sinf(tm * 4.3f + (float)i);
        PG_V3 fp = v3(tpx[i], 138, tpz[i] + 6);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), fp, 190 * f1, 190 * f1, 0, pg_rgba(255, 120, 40, 120), PG3D_ADDITIVE);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vadd(fp, v3(0, 14, 0)), 54 * f1, 78 * f1, 0, pg_rgba(255, 170, 60, 230), PG3D_ADDITIVE);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vadd(fp, v3(0, 10, 0)), 28 * f1, 46 * f1, 0, pg_rgba(255, 240, 170, 255), PG3D_ADDITIVE);
    }
    /* ---- the things */
    for (int i = 0; i < MAXB; i++) if (B[i].alive) draw_body(&B[i]);
    for (int i = 0; i < MAXB; i++) {
        const Body *b = &B[i];
        if (!b->alive || b->appear < 1) continue;
        if (b->frozen > 0) pg3d_shine(b->p, b->r * 0.9f, 0.5f);
        if (b->mat == M_CRYSTAL && b->die <= 0) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), b->p, b->r * 2.6f, b->r * 2.6f, 0, pg_rgba(b->tint.r, b->tint.g, b->tint.b, (uint8_t)(70 + 25 * sinf(tm * 1.5f + (float)i))), PG3D_ADDITIVE);
        if (b->mat == M_OBELISK && b->die <= 0) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), b->p, b->r * 2.2f, b->r * 2.2f, 0, pg_rgba(60, 200, 255, (uint8_t)(40 + 20 * sinf(tm * 1.2f + (float)i))), PG3D_ADDITIVE);
        if (b->scorch > 0.4f && b->burn > 0) pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), b->p, b->r * 2.4f, b->r * 2.4f, 0, pg_rgba(255, 100, 30, (uint8_t)(90 * clampf(b->burn, 0, 1))), PG3D_ADDITIVE);
    }
    for (int i = 0; i < MAXSH; i++) {
        const Shard *s = &SHD[i];
        if (!s->alive) continue;
        float k = s->life < 0.6f ? s->life / 0.6f : 1;
        float sz = s->size * k;
        PG_M4 m = pg_m4_mul(pg_m4_translate(s->p.x, s->p.y, s->p.z), pg_m4_mul(pg_m4_rot_x(s->a), pg_m4_mul(pg_m4_rot_y(s->b), pg_m4_scale(sz, sz * 0.8f, sz))));
        pg3d_mesh(m_shard, T.mat[s->mat], &m, s->tint, 0);
    }
    for (int i = 0; i < MAXHOLE; i++) if (HO[i].on) render_hole(&HO[i]);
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
    for (int i = 0; i < 24; i++) {
        float fr = fmodf(tm * 0.04f + (float)i * 0.137f, 1.0f);
        PG_V3 mp = v3(-400 + fmodf((float)i * 83.0f, 800.0f), 30 + fr * 330, -300 + fmodf((float)i * 57.0f, 520.0f) + sinf(tm * 0.5f + (float)i) * 20);
        float a = sinf(fr * PG_PI);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), mp, 12, 12, 0, pg_rgba(ac.r, ac.g, ac.b, (uint8_t)(150 * a)), PG3D_ADDITIVE);
    }
    render_staff();
    pg3d_end(r);
}

static void overlay(SDL_Renderer *r)
{
    float tm = pg_time();
    PG_Color ac = ACCENT[staff];
    /* cut trails */
    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        if (SL[i].mode != 4 || pg_touches()[i].state == PG_TOUCH_NONE) continue;
        float x0 = SL[i].sx, y0 = SL[i].sy, x1 = SL[i].lx, y1 = SL[i].ly;
        pg_line(r, x0, y0, x1, y1, 14, pg_rgba(120, 230, 255, 70));
        pg_line(r, x0, y0, x1, y1, 7, pg_rgba(200, 250, 255, 160));
        pg_line(r, x0, y0, x1, y1, 3, pg_rgba(255, 255, 255, 255));
        pg_glow(r, x1, y1, 46, pg_rgba(150, 240, 255, 255));
    }
    for (int i = 0; i < 6; i++) {
        if (SLASH[i].life <= 0) continue;
        float k = SLASH[i].life / 0.35f;
        pg_line(r, SLASH[i].x0, SLASH[i].y0, SLASH[i].x1, SLASH[i].y1, 12 * k, pg_rgba(150, 240, 255, (uint8_t)(110 * k)));
        pg_line(r, SLASH[i].x0, SLASH[i].y0, SLASH[i].x1, SLASH[i].y1, 3 * k, pg_rgba(255, 255, 255, (uint8_t)(255 * k)));
    }
    /* black hole lensing rings */
    for (int i = 0; i < MAXHOLE; i++) {
        if (!HO[i].on) continue;
        float sx, sy, dep;
        if (!project(HO[i].p, &sx, &sy, &dep)) continue;
        float tt = clampf(HO[i].t / 2.5f, 0, 1), pr = (12 + 26 * tt) * C.focal / dep;
        for (int k = 0; k < 3; k++) {
            float ph = fmodf(tm * 0.7f + (float)k / 3.0f, 1.0f);
            pg_ring(r, sx, sy, pr * (4.5f - 3.0f * ph), 2.0f, pg_rgba(200, 150, 255, (uint8_t)(90 * sinf(ph * PG_PI))));
        }
        pg_ring(r, sx, sy, pr * 1.45f, 3.0f, pg_rgba(255, 220, 190, 150));
    }
    /* hint */
    if (idle_t > 2.5f && hint_i >= 0 && B[hint_i].alive) {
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
    /* staff rack */
    pg_rect(r, 480, 510, 960, 120, 0, pg_rgba(10, 8, 24, 170));
    pg_rect(r, 480, 450, 960, 3, 0, pg_rgba(200, 160, 80, 190));
    SDL_Texture *ico[NBTN] = { T.ico_ice, T.ico_fire, T.ico_cut, T.ico_hole, T.ico_build };
    bool low = n0_big > 0 && (float)count_big() <= (float)n0_big * 0.3f;
    for (int i = 0; i < NBTN; i++) {
        bool sel = i < ST_COUNT && i == staff;
        float sz = sel ? 118 : 104, cy = BTN_Y - (sel ? 6.0f : 0.0f);
        if (sel) {
            pg_glow(r, BTN_X[i], cy, 96, pg_rgba(ACCENT[i].r, ACCENT[i].g, ACCENT[i].b, 220));
            pg_ring(r, BTN_X[i], cy, 62 + 4 * sinf(tm * 3), 2.5f, pg_rgba(ACCENT[i].r, ACCENT[i].g, ACCENT[i].b, 230));
        }
        if (i == 4 && low) pg_glow(r, BTN_X[i], cy, 70 + 14 * sinf(tm * 3), pg_rgba(120, 255, 130, 200));
        SDL_SetTextureAlphaMod(ico[i], sel ? 255 : 205);
        SDL_FRect dst = { BTN_X[i] - sz * 0.5f, cy - sz * 0.5f, sz, sz };
        SDL_Rect di = { (int)dst.x, (int)dst.y, (int)dst.w, (int)dst.h };
        SDL_RenderCopy(r, ico[i], NULL, &di);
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
    make_shapes();
    build_env();
    for (int i = 0; i < MAXB; i++) bmesh[i] = pg_mesh_new(MESH_NV, MESH_NI);
    m_sph = pg_mesh_sphere(1, 16, 12); m_cyl = pg_mesh_cylinder(1, 0.5f, 14);
    m_tor = pg_mesh_torus(1, 0.14f, 24, 8); m_swirl_tor = pg_mesh_torus(1, 0.17f, 30, 8);
    m_shard = pg_mesh_cone(1, 1, 5);
    {
        static const float ice[5][2] = { { 0, -16 }, { 9, -4 }, { 10, 6 }, { 6, 18 }, { 0, 28 } };
        static Poly P; poly_lathe(&P, 7, ice, 5, 1, 0); m_head_ice = mesh_from_poly(&P);
    }
    {
        static Poly P; poly_box(&P, 20, 52, 20, 5); m_ped = mesh_from_poly(&P);
        static const float bowl[3][2] = { { 10, -10 }, { 24, 8 }, { 26, 12 } };
        poly_lathe(&P, 14, bowl, 3, 0, 0); m_bowl = mesh_from_poly(&P);
    }
    pg3d_sky(pg_hex(0x161250), pg_hex(0xd8587a));
    pg3d_light(pg_v3(-0.45f, 0.8f, 0.55f), pg_rgb(214, 190, 170), pg_rgb(118, 112, 160), pg_rgb(84, 66, 80));
    pg3d_fog(pg_hex(0x2a2050), 520, 1900);
    arrangement = 0;
    cam_set(0);
    build_arrangement(arrangement);
    return 0;
}

static void shutdown(void)
{
    for (int i = 0; i < MAXB; i++) pg_mesh_free(bmesh[i]);
    for (int i = 0; i < 3; i++) pg_mesh_free(m_floor[i]);
    pg_mesh_free(m_back); pg_mesh_free(m_arch); pg_mesh_free(m_sideL); pg_mesh_free(m_sideR); pg_mesh_free(m_tower);
    pg_mesh_free(m_ped); pg_mesh_free(m_bowl); pg_mesh_free(m_sph); pg_mesh_free(m_cyl); pg_mesh_free(m_tor);
    for (int i = 0; i < 3; i++) pg_mesh_free(m_pil[i]);
    pg_mesh_free(m_head_ice); pg_mesh_free(m_shard); pg_mesh_free(m_swirl_tor);
    paint_free(&T);
}

static const PG_Game game = { "wizard-smash", "Wizard Smash", init, update, render, shutdown };
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
