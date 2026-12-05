/* fx.c - Boost Rivals effects (T5): sparks, tyre smoke, dust, landing puffs, debris bits, skid marks, boost jets, light smear,
 * and the speed overlay (edge vignette + radial streaks).
 *
 * Every pool has a fixed size; nothing is allocated per frame.  Worst-case triangles (pg3d) per effect, all together under 900:
 *     particles 130 x 2  = 260      bits 72 x 1 = 72      skid marks 100 quads x 2 = 200
 *     light glow + smear 52 x 4 = 208      boost jets 6 x 24 = 144      total 884   (br_fx_tris_worst)
 * The overlay is drawn with one SDL_RenderGeometry call each for the streaks (72 quads) and the vignette (1 quad).
 *
 * Continuous effects follow the state of the cars (sliding, verge, landing, wall contact); one-shot effects can also be
 * asked for by other modules through br_fx_*.  When another module already reported an impact, scrape or landing in a tick,
 * the automatic reaction to the matching event is skipped so nothing is doubled.
 *
 * Safety: the blur and streak intensity are smoothed (about 0.2 s), the streaks scroll outward at about 1 Hz per streak and
 * never form a large flashing area; jets flicker below 3 Hz.
 */
#include "br.h"
#include "art.h"

#include <stdlib.h>
#include <string.h>

#define MAXP    130
#define MAXB     72
#define MAXSK    100
#define MAXL     52
#define MAXJET   6
#define NSTREAK  72
#define NKEYS    128

#define TRIS_WORST (MAXP * 2 + MAXB + MAXSK * 2 + MAXL * 4 + MAXJET * 24)

enum { K_SPARK, K_SMOKE, K_DUST, K_DARK, K_PUFF };

typedef struct { PG_V3 p, v; float life, max_life, size, grow, alpha, drag, roll, spin; uint8_t kind; PG_Color c0, c1; } Part;
typedef struct { PG_V3 p, v, axis; float life, max_life, size, ang, spin; uint8_t kind; PG_Color c; } Bit;
typedef struct { PG_V3 a0, a1, b0, b1; float life, alpha; } Skid;
typedef struct { PG_V3 p; float size, inten; PG_Color col; } Light;

static Part  parts[MAXP];
static Bit   bits[MAXB];
static Skid  skids[MAXSK];
static int   skid_head;
static PG_V3 sk_last[NKEYS];
static uint8_t sk_ok[NKEYS];
static float skid_strength = 1.0f;
static Light lights[MAXL];
static int   nlights, jets_frame, tris_cnt, tris_last;
static float ftime;
static int   tick;
static int   ext_impact, ext_scrape, ext_land;

static float dev_blur = -1.0f;
static int   dev_demo;
static float blur_cur, blur_set;
static int   blur_set_on;
static struct { float ang, r, spd, w; } streak[NSTREAK];
static SDL_Texture *t_streak, *t_vig;

static float clamp01f(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static PG_Color lerpc(PG_Color a, PG_Color b, float t, float al)
{
    return pg_rgba((uint8_t)lerpf(a.r, b.r, t), (uint8_t)lerpf(a.g, b.g, t), (uint8_t)lerpf(a.b, b.b, t), (uint8_t)(255.0f * clamp01f(al)));
}
static PG_V3 rnd3(float k) { return pg_v3(pg_rand_range(-k, k), pg_rand_range(-k, k), pg_rand_range(-k, k)); }

/* ---------------------------------------------------------------- spawning */
static int load_ok(void) { return pg_frame_ms() < 12.0f; }

static Part *spawn(void)
{
    for (int i = 0; i < MAXP; i++) if (parts[i].life <= 0) return &parts[i];
    return NULL;                                   /* pool full: drop, never allocate */
}
static Bit *spawn_bit(void)
{
    for (int i = 0; i < MAXB; i++) if (bits[i].life <= 0) return &bits[i];
    return NULL;
}

static void spark_n(PG_V3 pos, PG_V3 dir, int n, float speed)
{
    for (int i = 0; i < n; i++) {
        Part *q = spawn(); if (!q) return;
        float sp = speed * (0.35f + 0.9f * pg_randf());
        PG_V3 rnd = pg_v3(pg_rand_range(-1, 1), pg_rand_range(0.2f, 1.4f), pg_rand_range(-1, 1));
        memset(q, 0, sizeof *q);
        q->p = pos; q->v = pg_v3_add(pg_v3_scale(dir, sp), pg_v3_scale(rnd, speed * 0.25f));
        q->max_life = q->life = pg_rand_range(0.25f, 0.6f); q->size = pg_rand_range(0.05f, 0.10f); q->alpha = 1; q->kind = K_SPARK;
    }
}
void br_fx_sparks(PG_V3 pos, PG_V3 dir, int n, float speed) { spark_n(pos, dir, n, speed); }

static void puff(PG_V3 pos, PG_V3 vel, float size, float life, float alpha, int kind, PG_Color c0, PG_Color c1, float grow_k)
{
    Part *q = spawn(); if (!q) return;
    memset(q, 0, sizeof *q);
    q->p = pos; q->v = vel; q->max_life = q->life = life; q->size = size; q->grow = size * grow_k; q->alpha = alpha; q->kind = (uint8_t)kind;
    q->c0 = c0; q->c1 = c1; q->drag = 1.8f; q->roll = pg_rand_range(0, PG_TAU); q->spin = pg_rand_range(-0.8f, 0.8f);
}

void br_fx_smoke(PG_V3 pos, PG_V3 vel, float size, float life, float alpha)
{
    puff(pos, vel, size, life, alpha, K_SMOKE, pg_rgb(238, 236, 232), pg_rgb(150, 150, 158), 2.2f);
}
void br_fx_burst(PG_V3 pos, float size)
{
    for (int i = 0; i < 6; i++) {
        float a = PG_TAU * (float)i / 6.0f + pg_randf();
        br_fx_smoke(pos, pg_v3(cosf(a) * size * 2.2f, 0.6f, sinf(a) * size * 2.2f), size * 0.8f, 0.7f, 0.35f);
    }
}
void br_fx_dust(PG_V3 pos, PG_V3 vel, float size)
{
    puff(pos, vel, size, pg_rand_range(0.7f, 1.1f), 0.5f, K_DUST, pg_rgb(196, 170, 128), pg_rgb(132, 112, 84), 1.8f);
}
void br_fx_smoke_dark(PG_V3 pos, float strength01)
{
    float s = clamp01f(strength01);
    if (s < 0.05f || (tick & 1)) return;
    puff(pg_v3(pos.x + pg_rand_range(-0.3f, 0.3f), pos.y, pos.z + pg_rand_range(-0.3f, 0.3f)),
         pg_v3(pg_rand_range(-0.5f, 0.5f), 2.2f + 2.0f * s, pg_rand_range(-0.5f, 0.5f)), 0.7f + 0.8f * s, 1.8f + 0.8f * s, 0.55f + 0.3f * s, K_DARK,
         pg_rgb(70, 68, 70), pg_rgb(22, 22, 24), 1.9f);
}
void br_fx_land(PG_V3 pos, float strength01)
{
    float s = clamp01f(strength01);
    ext_land = 1;
    int n = 5 + (int)(5.0f * s);
    for (int i = 0; i < n; i++) {
        float a = PG_TAU * (float)i / (float)n + pg_randf() * 0.5f, sp = 2.5f + 6.0f * s;
        puff(pg_v3(pos.x, pos.y + 0.15f, pos.z), pg_v3(cosf(a) * sp, 0.5f + s, sinf(a) * sp), 0.6f + 0.9f * s, 0.8f + 0.5f * s, 0.45f, K_PUFF,
             pg_rgb(214, 204, 188), pg_rgb(150, 146, 140), 2.0f);
    }
}

void br_fx_bits(PG_V3 pos, PG_V3 vel, int n, int kind, PG_Color col)
{
    for (int i = 0; i < n; i++) {
        Bit *b = spawn_bit(); if (!b) return;
        b->p = pg_v3_add(pos, rnd3(0.15f)); b->v = pg_v3_add(vel, rnd3(2.6f)); b->v.y += pg_rand_range(0.5f, 3.0f);
        b->axis = pg_v3_norm(rnd3(1.0f)); b->ang = pg_rand_range(0, PG_TAU); b->spin = pg_rand_range(-14.0f, 14.0f);
        b->max_life = b->life = pg_rand_range(0.7f, 1.3f); b->kind = (uint8_t)kind;
        b->size = (kind == BR_BIT_METAL ? 0.09f : kind == BR_BIT_GLASS ? 0.07f : 0.11f) * pg_rand_range(0.7f, 1.4f);
        switch (kind) {
        case BR_BIT_GLASS:   b->c = pg_rgba(206, 232, 246, 200); break;
        case BR_BIT_METAL:   b->c = pg_rgb(150, 156, 166); break;
        case BR_BIT_DIRT:    b->c = pg_rgb(124, 100, 72); break;
        default:             b->c = col; break;
        }
    }
}

void br_fx_impact(PG_V3 pos, PG_V3 normal, float strength01)
{
    float s = clamp01f(strength01);
    ext_impact = 1;
    PG_V3 n = pg_v3_norm(normal);
    spark_n(pos, n, 4 + (int)(12.0f * s), 5.0f + 9.0f * s);
    PG_V3 v = pg_v3_scale(n, 2.0f + 6.0f * s);
    br_fx_bits(pos, v, 1 + (int)(5.0f * s), BR_BIT_PLASTIC, pg_rgb(40, 44, 54));
    if (s > 0.3f) br_fx_bits(pos, v, 1 + (int)(5.0f * s), BR_BIT_GLASS, pg_rgb(255, 255, 255));
    br_fx_bits(pos, v, 1 + (int)(3.0f * s), BR_BIT_METAL, pg_rgb(255, 255, 255));
    puff(pos, pg_v3_scale(n, 1.5f), 0.7f + s, 0.8f, 0.4f, K_PUFF, pg_rgb(200, 196, 190), pg_rgb(130, 128, 130), 2.0f);
}

static void scrape_n(PG_V3 pos, PG_V3 along, float speed)
{
    int n = 2 + (speed > 20.0f) + (speed > 40.0f);
    PG_V3 dir = pg_v3_scale(pg_v3_norm(along), 0.35f);
    dir.y = 0.35f;
    spark_n(pos, dir, n, 6.0f + speed * 0.15f);
    if (((tick + (int)(pos.x * 7.0f)) & 7) == 0)
        puff(pos, pg_v3(0, 0.8f, 0), 0.4f, 0.6f, 0.25f, K_PUFF, pg_rgb(190, 186, 180), pg_rgb(130, 128, 128), 2.0f);
}
void br_fx_scrape(PG_V3 pos, PG_V3 along, float speed) { ext_scrape = 1; scrape_n(pos, along, speed); }

/* ---------------------------------------------------------------- skid marks */
void br_fx_skid(int key, PG_V3 cur, int on)
{
    if (key < 0 || key >= NKEYS) return;
    if (!on) { sk_ok[key] = 0; return; }
    if (!sk_ok[key]) { sk_last[key] = cur; sk_ok[key] = 1; return; }
    PG_V3 a = sk_last[key], d = pg_v3_sub(cur, a);
    float l = sqrtf(d.x * d.x + d.z * d.z);
    if (l > 14.0f) { sk_last[key] = cur; return; }          /* teleport: start a new line */
    if (l < 3.0f) return;                                    /* long chords keep the pool at about 5 s of marks */
    PG_V3 side = pg_v3_scale(pg_v3_norm(pg_v3(-d.z, 0, d.x)), 0.14f);
    Skid *k = &skids[skid_head]; skid_head = (skid_head + 1) % MAXSK;
    float lift = 0.04f;
    k->a0 = pg_v3_add(a, pg_v3(-side.x, lift, -side.z)); k->a1 = pg_v3_add(cur, pg_v3(-side.x, lift, -side.z));
    k->b0 = pg_v3_add(a, pg_v3(side.x, lift, side.z));   k->b1 = pg_v3_add(cur, pg_v3(side.x, lift, side.z));
    k->life = 5.5f; k->alpha = clamp01f(skid_strength);
    sk_last[key] = cur;
}

/* ---------------------------------------------------------------- light smear */
void br_fx_light(PG_V3 pos, float size, PG_Color col, float intensity)
{
    if (intensity < 0.10f || nlights >= MAXL) return;
    lights[nlights++] = (Light){ pos, size, intensity, col };
}

/* ---------------------------------------------------------------- boost jets */
static void ribbon(PG_V3 root, PG_V3 dir, PG_V3 axis, float L, float W, int r, int g, int b, float aroot)
{
    PG_V3 m = pg_v3_add(root, pg_v3_scale(dir, L * 0.38f)), t = pg_v3_add(root, pg_v3_scale(dir, L));
    PG_V3 wr = pg_v3_scale(axis, W), wm = pg_v3_scale(axis, W * 1.1f);
    PG_Vertex v[5];
    PG_V3 pts[5] = { pg_v3_sub(root, wr), pg_v3_add(root, wr), pg_v3_add(m, wm), pg_v3_sub(m, wm), t };
    float al[5] = { aroot, aroot, aroot * 0.62f, aroot * 0.62f, 0.0f };
    for (int i = 0; i < 5; i++) v[i] = (PG_Vertex){ pts[i].x, pts[i].y, pts[i].z, 0, 1, 0, 0.5f, 0.5f, pg_rgba((uint8_t)r, (uint8_t)g, (uint8_t)b, (uint8_t)al[i]) };
    unsigned f = PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED;
    pg3d_tri(pg3d_white(), &v[0], &v[1], &v[2], f);
    pg3d_tri(pg3d_white(), &v[0], &v[2], &v[3], f);
    pg3d_tri(pg3d_white(), &v[3], &v[2], &v[4], f);
    tris_cnt += 3;
}

void br_fx_flames(const PG_M4 *car, const PG_V3 *ex, int n, float s)
{
    s = clamp01f(s);
    if (s < 0.03f) return;
    const BR_Tex *tx = br_tex();
    for (int i = 0; i < n && jets_frame < MAXJET; i++) {
        jets_frame++;
        PG_V3 root = pg_m4_apply(car, ex[i]);
        PG_V3 dir = pg_v3_norm(pg_v3_sub(pg_m4_apply(car, pg_v3(ex[i].x, ex[i].y, ex[i].z + 1.0f)), root));
        PG_V3 upv = pg_v3_norm(pg_v3_sub(pg_m4_apply(car, pg_v3(ex[i].x, ex[i].y + 1.0f, ex[i].z)), root));
        PG_V3 side = pg_v3_norm(pg_v3_cross(dir, upv));
        float ph = ex[i].x * 3.1f + (float)i * 1.7f;
        float fl = 1.0f + 0.14f * sinf(PG_TAU * 2.3f * ftime + ph) + 0.08f * sinf(PG_TAU * 1.1f * ftime + ph * 1.7f);   /* heat flicker < 3 Hz */
        float L = (0.9f + 2.7f * s) * fl, W = (0.07f + 0.10f * s) * (2.0f - fl);
        for (int p = 0; p < 2; p++) {
            PG_V3 ax = p ? upv : side;
            ribbon(root, dir, ax, L, W, 255, 112, 30, 150.0f * s);
            ribbon(root, dir, ax, L * 0.72f, W * 0.62f, 255, 196, 92, 175.0f * s);
        }
        ribbon(root, dir, side, L * 0.46f, W * 0.34f, 150, 192, 255, 215.0f * s);       /* blue-white core */
        ribbon(root, dir, upv, L * 0.46f, W * 0.34f, 150, 192, 255, 215.0f * s);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), root, 0.5f + 0.7f * s, 0.5f + 0.7f * s, 0, pg_rgba(140, 180, 255, (uint8_t)(170.0f * s)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        pg3d_sprite(tx->flame, pg_v3_add(root, pg_v3_scale(dir, L * 0.30f)), (0.35f + 0.5f * s) * fl, (0.35f + 0.5f * s) * fl, 0,
                    pg_rgba(255, 170, 70, (uint8_t)(150.0f * s)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        pg3d_sprite(tx->flame, pg_v3_add(root, pg_v3_scale(dir, L * 0.62f)), (0.28f + 0.4f * s) * fl, (0.28f + 0.4f * s) * fl, 0,
                    pg_rgba(255, 120, 40, (uint8_t)(110.0f * s)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        tris_cnt += 6;
    }
}

/* ---------------------------------------------------------------- blur control */
void  br_fx_set_blur(float s) { blur_set = clamp01f(s); blur_set_on = 1; }
float br_fx_blur(void) { return blur_cur; }

void br_fx_clear(void)
{
    memset(parts, 0, sizeof parts); memset(bits, 0, sizeof bits); memset(skids, 0, sizeof skids);
    memset(sk_ok, 0, sizeof sk_ok);
    skid_head = 0; nlights = 0;
}
int br_fx_tris(void) { return tris_last; }
int br_fx_tris_worst(void) { return TRIS_WORST; }

/* ---------------------------------------------------------------- module */
int br_fx_init(void)
{
    br_fx_clear();
    art_hud_init();
    ftime = 0; tick = 0; blur_cur = 0; blur_set_on = 0;
    {   /* dev switches for screenshots: BR_FX_BLUR=0..1 forces the blur level, BR_FX_DEMO=smoke|scrape|land|impact */
        const char *b = getenv("BR_FX_BLUR"), *d = getenv("BR_FX_DEMO");
        dev_blur = b ? (float)atof(b) : -1.0f;
        dev_demo = !d ? 0 : !strcmp(d, "smoke") ? 1 : !strcmp(d, "scrape") ? 2 : !strcmp(d, "land") ? 3 : !strcmp(d, "impact") ? 4 : 0;
    }
    for (int i = 0; i < NSTREAK; i++) {
        streak[i].ang = pg_rand_range(0, PG_TAU); streak[i].r = pg_randf(); streak[i].spd = pg_rand_range(0.7f, 1.3f); streak[i].w = pg_rand_range(0.7f, 1.4f);
    }
    pg_log("fx: worst-case triangles: particles %d, bits %d, skid marks %d, light glow+smear %d, boost jets %d, total %d",
           MAXP * 2, MAXB, MAXSK * 2, MAXL * 4, MAXJET * 24, TRIS_WORST);
    return 0;
}

static void wall_contact(const BR_Car *c, PG_V3 *pos, PG_V3 *normal)
{
    BR_TrackPoint tp;
    br_track_at(c->s, &tp);
    float sg = c->d >= 0 ? 1.0f : -1.0f;
    PG_V3 side = pg_v3_scale(tp.right, sg);
    *pos = pg_v3_add(c->pos, pg_v3_add(pg_v3_scale(side, c->half_wid), pg_v3(0, 0.45f, 0)));
    *normal = pg_v3_scale(side, -1.0f);
}

void br_fx_update(void)
{
    float dt = br_dt();
    tick++;
    ftime += dt;
    BR_Car *cars = br_cars();
    BR_Car *p = br_player();

    /* integrate */
    for (int i = 0; i < MAXP; i++) {
        Part *q = &parts[i];
        if (q->life <= 0) continue;
        q->life -= dt;
        if (q->kind == K_SPARK) { q->v.y -= 20.0f * dt; q->v = pg_v3_scale(q->v, expf(-0.6f * dt)); }
        else {
            q->v = pg_v3_scale(q->v, expf(-q->drag * dt)); q->size += q->grow * dt; q->roll += q->spin * dt;
            if (q->kind == K_DARK || q->kind == K_SMOKE) q->v.y += 0.9f * dt;
        }
        q->p = pg_v3_add(q->p, pg_v3_scale(q->v, dt));
    }
    for (int i = 0; i < MAXB; i++) {
        Bit *b = &bits[i];
        if (b->life <= 0) continue;
        b->life -= dt; b->v.y -= 16.0f * dt; b->p = pg_v3_add(b->p, pg_v3_scale(b->v, dt)); b->ang += b->spin * dt;
    }
    for (int i = 0; i < MAXSK; i++) if (skids[i].life > 0) skids[i].life -= dt;

    /* dev only (BR_FX_DEMO=smoke|scrape|land|impact): fake the situation around the player so the effect can be screenshotted */
    if (dev_demo) {
        PG_V3 w0, w1; br_cars_wheel(p, 2, &w0); br_cars_wheel(p, 3, &w1);
        PG_V3 fwd = pg_v3(sinf(p->yaw), 0, -cosf(p->yaw));
        if (dev_demo == 1) {
            for (int w = 0; w < 2; w++) {
                PG_V3 wp = w ? w1 : w0;
                for (int k = 0; k < 2; k++)
                    puff(pg_v3(wp.x, wp.y + 0.25f, wp.z), pg_v3(-fwd.x * 2 + pg_rand_range(-0.8f, 0.8f), pg_rand_range(0.8f, 2.0f), -fwd.z * 2 + pg_rand_range(-0.8f, 0.8f)),
                         1.1f + 0.7f * pg_randf(), 1.1f + 0.5f * pg_randf(), 0.58f, K_SMOKE, pg_rgb(240, 238, 234), pg_rgb(150, 150, 158), 2.2f);
                br_fx_skid(60 + w, wp, 1);
            }
        } else if (dev_demo == 2) {
            PG_V3 side = pg_v3(cosf(p->yaw), 0, sinf(p->yaw));
            scrape_n(pg_v3_add(p->pos, pg_v3_add(pg_v3_scale(side, p->half_wid), pg_v3(0, 0.45f, 0))), fwd, 45.0f);
        } else if (dev_demo == 3 && (tick % 45) == 5) {
            for (int w = 0; w < 2; w++) br_fx_land(w ? w1 : w0, 0.8f);
        } else if (dev_demo == 4 && (tick % 45) == 5) {
            br_fx_impact(pg_v3_add(p->pos, pg_v3(0, 0.6f, 0)), pg_v3(1, 0.4f, 0), 0.9f);
        }
    }

    /* per-car continuous effects */
    int ok = load_ok();
    for (int ci = 0; ci < BR_MAX_CARS; ci++) {
        BR_Car *c = &cars[ci];
        if (c->role == BR_ROLE_NONE || c->role == BR_ROLE_TRAFFIC) continue;
        PG_V3 dv = pg_v3_sub(c->pos, p->pos);
        if (dv.x * dv.x + dv.z * dv.z > 140.0f * 140.0f) { for (int w = 0; w < 4; w++) sk_ok[(ci * 4 + w) & (NKEYS - 1)] = 0; continue; }
        int slid = (c->flags & BR_CF_DRIFTING) && fabsf(c->slip) > 0.10f && fabsf(c->speed) > 14.0f && !(c->flags & (BR_CF_AIRBORNE | BR_CF_WRECKED));
        int brk_lock = (c->flags & BR_CF_BRAKING) && fabsf(c->speed) > 30.0f && c->ctl.brake > 0.95f && !(c->flags & BR_CF_AIRBORNE);
        for (int w = 0; w < 2; w++) {
            PG_V3 wp; br_cars_wheel(c, 2 + w, &wp);
            int key = (ci * 4 + 2 + w) & (NKEYS - 1);
            if (slid) {
                skid_strength = clamp01f(0.45f + fabsf(c->slip) * 2.0f);
                br_fx_skid(key, wp, 1);
                skid_strength = 1.0f;
                if (ok && ((tick + w) & 1) == 0) {
                    PG_V3 back = pg_v3(-sinf(c->heading), 0, cosf(c->heading));
                    PG_V3 v = pg_v3_add(pg_v3_scale(back, 2.0f), pg_v3(pg_rand_range(-0.8f, 0.8f), pg_rand_range(0.8f, 2.0f), pg_rand_range(-0.8f, 0.8f)));
                    puff(pg_v3(wp.x, wp.y + 0.25f, wp.z), v, 1.1f + 0.7f * pg_randf(), 1.1f + 0.5f * pg_randf(), 0.58f, K_SMOKE,
                         pg_rgb(240, 238, 234), pg_rgb(150, 150, 158), 2.2f);
                    if (pg_randf() < 0.5f)       /* a second, smaller puff gives the cloud depth */
                        puff(pg_v3(wp.x + pg_rand_range(-0.3f, 0.3f), wp.y + 0.5f, wp.z), pg_v3_scale(v, 0.6f), 0.7f + 0.5f * pg_randf(), 1.4f, 0.42f, K_SMOKE,
                             pg_rgb(226, 224, 222), pg_rgb(140, 140, 148), 2.6f);
                }
            } else if (brk_lock) {
                skid_strength = 0.7f; br_fx_skid(key, wp, 1); skid_strength = 1.0f;
            } else sk_ok[key] = 0;
            if ((c->flags & BR_CF_ON_VERGE) && fabsf(c->speed) > 12.0f && ok && ((tick + w * 2) & 3) == 0)
                br_fx_dust(pg_v3(wp.x, wp.y + 0.2f, wp.z), pg_v3(pg_rand_range(-1, 1), 1.6f, pg_rand_range(-1, 1)), 0.8f + 0.5f * pg_randf());
        }
    }

    /* reactions to events (unless somebody already did it in this tick) */
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->a < 0 || e->a >= BR_MAX_CARS) continue;
        BR_Car *c = &cars[e->a];
        if (c->role == BR_ROLE_NONE || c->role == BR_ROLE_TRAFFIC) continue;
        PG_V3 dv = pg_v3_sub(c->pos, p->pos);
        if (dv.x * dv.x + dv.z * dv.z > 120.0f * 120.0f) continue;
        if (e->kind == EV_LAND && e->value > 3.0f && !ext_land) {
            for (int w = 0; w < 4; w++) { PG_V3 wp; br_cars_wheel(c, w, &wp); br_fx_land(wp, e->value / 14.0f); }
        } else if (e->kind == EV_HIT_WALL && !ext_impact) {
            PG_V3 pos, n; wall_contact(c, &pos, &n);
            br_fx_impact(pos, n, clamp01f(e->value / 22.0f));
        } else if (e->kind == EV_SCRAPE && !ext_scrape) {
            PG_V3 pos, n; wall_contact(c, &pos, &n);
            PG_V3 along = pg_v3(sinf(c->heading) * (c->speed < 0 ? -1.0f : 1.0f), 0, -cosf(c->heading) * (c->speed < 0 ? -1.0f : 1.0f));
            scrape_n(pos, along, e->value);
        }
    }
    ext_impact = ext_scrape = ext_land = 0;

    /* blur target: speed default unless a module set it this tick; smoothed so it never pops */
    const BR_View *vw = br_view();
    float tgt = clamp01f((vw->speed01 - 0.50f) / 0.50f) * 0.35f + 0.65f * clamp01f(vw->boost01);
    /* the camera's own blur / streaks / whip (crash shots, cutaway whip, respawn): br_fx_set_blur() semantics, taken from the camera each tick */
    tgt = fmaxf(tgt, fmaxf(br_camera_edge_blur(), fmaxf(0.8f * br_camera_streaks(), br_camera_whip())));
    if (dev_blur >= 0) tgt = dev_blur;
    if (blur_set_on) tgt = blur_set;
    blur_set_on = 0;
    blur_cur += (tgt - blur_cur) * (1.0f - expf(-6.0f * dt));
    for (int i = 0; i < NSTREAK; i++) {
        streak[i].r += dt * (0.45f + 1.3f * blur_cur) * streak[i].spd;
        if (streak[i].r > 1.0f) { streak[i].r -= 1.0f; streak[i].ang = pg_rand_range(0, PG_TAU); streak[i].spd = pg_rand_range(0.7f, 1.3f); streak[i].w = pg_rand_range(0.7f, 1.4f); }
    }
    nlights = 0;                                    /* lights are queued again during the next draw */
}

/* ---------------------------------------------------------------- drawing */
static void quad_add(PG_V3 a, PG_V3 b, PG_V3 c, PG_V3 d, PG_Color ca, PG_Color cb, PG_Color cc, PG_Color cd, unsigned flags)
{
    PG_Vertex v[4] = { { a.x, a.y, a.z, 0, 1, 0, 0.5f, 0.5f, ca }, { b.x, b.y, b.z, 0, 1, 0, 0.5f, 0.5f, cb },
                       { c.x, c.y, c.z, 0, 1, 0, 0.5f, 0.5f, cc }, { d.x, d.y, d.z, 0, 1, 0, 0.5f, 0.5f, cd } };
    pg3d_tri(pg3d_white(), &v[0], &v[1], &v[2], flags);
    pg3d_tri(pg3d_white(), &v[0], &v[2], &v[3], flags);
}

static void draw_lights(const BR_View *vw)
{
    float speed = fabsf(br_player()->speed);
    PG_V3 fh = pg_v3_norm(pg_v3(vw->fwd.x, 0, vw->fwd.z));
    float boost = vw->boost01;
    for (int i = 0; i < nlights; i++) {
        const Light *l = &lights[i];
        PG_V3 rel = pg_v3_sub(l->p, vw->eye);
        float dist = pg_v3_len(rel);
        if (pg_v3_dot(rel, vw->fwd) < 0.5f || dist > BR_DRAW_DIST * 0.95f) continue;
        float fade = dist > 250.0f ? clamp01f((BR_DRAW_DIST * 0.95f - dist) / 130.0f) : 1.0f;
        float gs = l->size * 0.6f + dist * 0.010f;
        float a = clamp01f(l->inten) * fade;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), l->p, gs * 1.6f, gs * 1.6f, 0, pg_rgba(l->col.r, l->col.g, l->col.b, (uint8_t)(235.0f * a)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        tris_cnt += 2;
        float len = clamp01f(speed / 60.0f) * (1.2f + 1.4f * boost) * (1.0f + dist / 50.0f);   /* metres, along the road away from the camera */
        if (dist > 9.0f && len > 0.5f && a > 0.15f) {
            len = len > 16.0f ? 16.0f : len;
            PG_V3 dirv = pg_v3_norm(rel);
            PG_V3 side = pg_v3_norm(pg_v3_cross(fh, dirv));
            float w = gs * 0.28f;
            PG_V3 p1 = pg_v3_add(l->p, pg_v3_scale(fh, len));
            PG_Color c0 = pg_rgba(l->col.r, l->col.g, l->col.b, (uint8_t)(200.0f * a)), c1 = pg_rgba(l->col.r, l->col.g, l->col.b, 0);
            quad_add(pg_v3_sub(l->p, pg_v3_scale(side, w)), pg_v3_add(l->p, pg_v3_scale(side, w)), pg_v3_add(p1, pg_v3_scale(side, w * 0.15f)),
                     pg_v3_sub(p1, pg_v3_scale(side, w * 0.15f)), c0, c0, c1, c1, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
            tris_cnt += 2;
        }
    }
}

static void make_overlay_tex(SDL_Renderer *r)
{
    PG_Image *s = pg_img_new(8, 64, 0);
    PG_Image *v = pg_img_new(64, 36, 0);
    if (!s || !v) { if (s) pg_img_free(s); if (v) pg_img_free(v); return; }
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 8; x++) {
            float u = ((float)x + 0.5f) / 8.0f, vv = ((float)y + 0.5f) / 64.0f;
            float prof = 1.0f - fabsf(2.0f * u - 1.0f);
            float a = prof * prof * powf(vv, 1.5f);
            s->px[y * 8 + x] = PG_ARGB((int)(255.0f * a), 255, 255, 255);
        }
    for (int y = 0; y < 36; y++)
        for (int x = 0; x < 64; x++) {
            float nx = ((float)x + 0.5f) / 64.0f * 2.0f - 1.0f, ny = ((float)y + 0.5f) / 36.0f * 2.0f - 1.0f;
            float rr = sqrtf(nx * nx + ny * ny) / 1.25f, t = clamp01f((rr - 0.50f) / 0.50f);
            float a = t * t * (3.0f - 2.0f * t);
            v->px[y * 64 + x] = PG_ARGB((int)(255.0f * a), 8, 12, 26);
        }
    t_streak = pg_texture_from_image(r, s, true);
    t_vig = pg_texture_from_image(r, v, true);
    if (t_streak) SDL_SetTextureBlendMode(t_streak, SDL_BLENDMODE_ADD);
    if (t_vig) SDL_SetTextureBlendMode(t_vig, SDL_BLENDMODE_BLEND);
    pg_img_free(s); pg_img_free(v);
}

static void draw_overlay(SDL_Renderer *r)
{
    float b = blur_cur;
    if (b < 0.02f) return;
    if (!t_streak && !t_vig) make_overlay_tex(r);
    const BR_View *vw = br_view();
    float boost = clamp01f(vw->boost01);
    if (t_vig) {                                      /* soft darkened, blurred-looking rim */
        uint8_t al = (uint8_t)(255.0f * clamp01f(b) * 0.42f);
        SDL_Color c = { 255, 255, 255, al };
        SDL_Vertex v[4] = { { { 0, 0 }, c, { 0, 0 } }, { { PG_W, 0 }, c, { 1, 0 } }, { { PG_W, PG_H }, c, { 1, 1 } }, { { 0, PG_H }, c, { 0, 1 } } };
        int idx[6] = { 0, 1, 2, 0, 2, 3 };
        SDL_RenderGeometry(r, t_vig, v, 4, idx, 6);
    }
    if (t_streak) {
        static SDL_Vertex sv[NSTREAK * 6];
        float rin = 0.86f - 0.46f * clamp01f((b - 0.25f) / 0.75f);     /* outer 15% normally, outer 40% on boost (fraction of the half screen) */
        int n = (int)((float)NSTREAK * fminf(1.0f, 0.25f + b)), nv = 0;
        float cx = PG_W * 0.5f, cy = PG_H * 0.5f, Rx = PG_W * 0.5f * 1.04f, Ry = PG_H * 0.5f * 1.04f;
        for (int i = 0; i < n; i++) {
            float rr = streak[i].r;
            float f0 = rin + rr * (1.28f - rin), f1 = f0 + (0.05f + 0.18f * b) * (0.4f + rr);
            float ca = cosf(streak[i].ang), sa = sinf(streak[i].ang);
            float x0 = cx + ca * f0 * Rx, y0 = cy + sa * f0 * Ry, x1 = cx + ca * f1 * Rx, y1 = cy + sa * f1 * Ry;
            float dx = x1 - x0, dy = y1 - y0, dl = sqrtf(dx * dx + dy * dy);
            if (dl < 1.0f) continue;
            float w = (1.0f + 2.4f * b) * streak[i].w * (0.6f + rr) * 0.5f;
            float px = -dy / dl * w, py = dx / dl * w;
            float env = (rr < 0.2f ? rr / 0.2f : 1.0f) * (rr > 0.85f ? (1.0f - rr) / 0.15f : 1.0f);
            float al = clamp01f(b * 0.75f * env);
            SDL_Color c = { (uint8_t)lerpf(255, 170, boost), (uint8_t)lerpf(246, 208, boost), (uint8_t)lerpf(232, 255, boost), (uint8_t)(255.0f * al) };
            SDL_Vertex a0 = { { x0 - px, y0 - py }, c, { 0, 0 } }, a1 = { { x0 + px, y0 + py }, c, { 1, 0 } };
            SDL_Vertex h0 = { { x1 - px, y1 - py }, c, { 0, 1 } }, h1 = { { x1 + px, y1 + py }, c, { 1, 1 } };
            sv[nv++] = a0; sv[nv++] = a1; sv[nv++] = h0; sv[nv++] = a1; sv[nv++] = h1; sv[nv++] = h0;
        }
        if (nv) SDL_RenderGeometry(r, t_streak, sv, nv, NULL, 0);
    }
}

void br_fx_render(SDL_Renderer *r, int phase)
{
    const BR_Tex *tx = br_tex();
    if (phase == BR_PH_BACKDROP) { tris_cnt = 0; jets_frame = 0; return; }
    if (phase == BR_PH_SHADOW) {                     /* skid marks lie on the road (BG, after the world) */
        for (int i = 0; i < MAXSK; i++) {
            const Skid *k = &skids[i];
            if (k->life <= 0) continue;
            float al = clamp01f(k->life / 1.8f) * k->alpha;
            PG_Color c = pg_rgba(6, 6, 8, (uint8_t)(215.0f * al));
            quad_add(k->a0, k->a1, k->b1, k->b0, c, c, c, c, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
            tris_cnt += 2;
        }
    } else if (phase == BR_PH_FX) {
        PG_V3 eye = br_view()->eye;
        for (int i = 0; i < MAXP; i++) {
            const Part *q = &parts[i];
            if (q->life <= 0) continue;
            float f = q->life / q->max_life;
            if (q->kind == K_SPARK) {
                PG_V3 vd = pg_v3_sub(q->p, eye);
                PG_V3 dir = pg_v3_norm(q->v);
                PG_V3 side = pg_v3_norm(pg_v3_cross(dir, pg_v3_norm(vd)));
                float sp = pg_v3_len(q->v), L = fminf(0.06f * sp * 0.5f + 0.08f, 0.9f), w = q->size * 0.5f;
                PG_V3 tail = pg_v3_sub(q->p, pg_v3_scale(dir, L));
                PG_Color ch = pg_rgba(255, (uint8_t)(150 + 100 * f), (uint8_t)(50 + 150 * f), (uint8_t)(255.0f * (0.45f + 0.55f * f)));
                PG_Color ct = pg_rgba(255, 110, 30, 0);
                quad_add(pg_v3_sub(q->p, pg_v3_scale(side, w)), pg_v3_add(q->p, pg_v3_scale(side, w)), pg_v3_add(tail, pg_v3_scale(side, w * 0.2f)),
                         pg_v3_sub(tail, pg_v3_scale(side, w * 0.2f)), ch, ch, ct, ct, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
                tris_cnt += 2;
            } else {
                float age = 1.0f - f;
                float a = q->alpha * (age < 0.1f ? age / 0.1f : 1.0f) * (f < 0.6f ? f / 0.6f : 1.0f);
                PG_Color c = lerpc(q->c0, q->c1, age, a);
                pg3d_sprite(tx->smoke, q->p, q->size, q->size, q->roll, c, PG3D_UNLIT);
                tris_cnt += 2;
            }
        }
        for (int i = 0; i < MAXB; i++) {                 /* tumbling shards: one triangle each */
            const Bit *b = &bits[i];
            if (b->life <= 0) continue;
            float f = b->life / b->max_life, s = b->size * (f < 0.25f ? f / 0.25f : 1.0f);
            float cs = cosf(b->ang), sn = sinf(b->ang);
            PG_V3 off[3] = { pg_v3(0, s, 0), pg_v3(-s * 0.9f, -s * 0.6f, 0), pg_v3(s * 0.9f, -s * 0.6f, 0) };
            PG_Vertex v[3];
            for (int j = 0; j < 3; j++) {                /* Rodrigues rotation about b->axis */
                PG_V3 o = off[j], k = b->axis;
                PG_V3 rot = pg_v3_add(pg_v3_add(pg_v3_scale(o, cs), pg_v3_scale(pg_v3_cross(k, o), sn)), pg_v3_scale(k, pg_v3_dot(k, o) * (1.0f - cs)));
                PG_V3 w = pg_v3_add(b->p, rot);
                v[j] = (PG_Vertex){ w.x, w.y, w.z, 0, 1, 0, 0.5f, 0.5f, b->c };
            }
            pg3d_tri(pg3d_white(), &v[0], &v[1], &v[2], PG3D_UNLIT | PG3D_TWOSIDED);
            tris_cnt += 1;
        }
        draw_lights(br_view());
    } else if (phase == BR_PH_OVERLAY) {
        tris_last = tris_cnt;
        draw_overlay(r);
    }
}

void br_fx_shutdown(void)
{
    if (t_streak) SDL_DestroyTexture(t_streak);
    if (t_vig) SDL_DestroyTexture(t_vig);
    t_streak = t_vig = NULL;
    art_hud_shutdown();
}
