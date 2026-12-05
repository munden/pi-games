/* fx.c - Boost Rivals effects: sparks, tyre smoke, dust, wreck clouds, glass glitter, debris bits, skid marks, boost jets, light glows and the
 * speed overlay (the radial edge blur lives in fx_blur.c, painted sprites in fx_tex.c, road decals in fx_crash.c).
 *
 * Every pool has a fixed size; nothing is allocated per frame.  Worst-case triangles (pg3d), all effect pools together:
 *     puffs 360 x 2 = 720     sparks 150 x 2 = 300     bits 72 x 2 = 144 (glass glitter is a sprite, the rest one triangle)
 *     skid marks 160 x 2 = 320     light glow + core + smear 52 x 6 = 312     boost jets 4 x 22 = 88    road decals 92 x 2 = 184
 * which is 2,068 if EVERY pool were full at once; that cannot happen (the pools compete for the same few seconds of a crash).
 * br_fx_tris_worst() reports the pool sum; the measured frame cost is in the smoke output.
 * The overlay: one half-resolution copy and 2..4 ring layers (fx_blur.c), a warm edge tint on boost, and 72 soft streak quads.
 *
 * Continuous effects follow the state of the cars (sliding, verge, kerb, landing, wall contact); one-shot effects can also be asked for by
 * other modules through br_fx_*.  When another module already reported an impact, scrape or landing in a tick, the automatic reaction to
 * the matching event is skipped so nothing is doubled.
 *
 * Safety: the blur and streak intensity are smoothed (about 0.2 s), the streaks scroll slowly and never form a large flashing area; the jets
 * change shape (not brightness) below 3 Hz; an impact flash is one small decaying glow (0.15 s), never full screen.
 */
#include "br.h"
#include "art.h"
#include "fx_priv.h"

#include <stdlib.h>
#include <string.h>

#define MAXP    360
#define MAXSP   150
#define MAXB     72
#define MAXSK   160
#define MAXL     52
#define MAXJET    4
#define NKEYS    128

#define TRIS_WORST (MAXP * 2 + MAXSP * 2 + MAXB * 2 + MAXSK * 2 + MAXL * 6 + MAXJET * 22 + 184)

enum { K_SMOKE, K_DUST, K_DARK, K_PUFF, K_HAZE, K_FLASH };

typedef struct { PG_V3 p, v; float life, max_life, size, grow, alpha, drag, roll, spin, rise; uint8_t kind, tex; PG_Color c0, c1; } Part;
typedef struct { PG_V3 p, v; float life, max_life, w, gy; int8_t bounces; uint8_t hot; } Spark;
typedef struct { PG_V3 p, v, axis; float life, max_life, size, ang, spin, gy; uint8_t kind; int8_t bounces; PG_Color c; } Bit;
typedef struct { PG_V3 a0, a1, b0, b1; float life, alpha; } Skid;
typedef struct { PG_V3 p; float size, inten; PG_Color col; } Light;

static Part  parts[MAXP];
static Spark sparks[MAXSP];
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
static PG_V3 sc_last; static int sc_tick = -10;      /* last ground scrape (for the gouge decal) */

static float dev_blur = -1.0f;
static int   dev_demo;
static float blur_cur, blur_set;
static int   blur_set_on;

static float clamp01f(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static PG_Color lerpc(PG_Color a, PG_Color b, float t, float al)
{
    return pg_rgba((uint8_t)lerpf(a.r, b.r, t), (uint8_t)lerpf(a.g, b.g, t), (uint8_t)lerpf(a.b, b.b, t), (uint8_t)(255.0f * clamp01f(al)));
}
static PG_V3 rnd3(float k) { return pg_v3(pg_rand_range(-k, k), pg_rand_range(-k, k), pg_rand_range(-k, k)); }
static PG_Color shade(PG_Color c, float k) { return pg_rgba((uint8_t)(c.r * k), (uint8_t)(c.g * k), (uint8_t)(c.b * k), c.a); }

/* road height under a point (for spark and shard bounces); falls back to `fallback` when the point is not near the road */
static float ground_y(PG_V3 p, float fallback)
{
    float d, s = br_track_nearest(p.x, p.z, br_player()->s, &d);
    if (fabsf(d) > 12.0f) return fallback;
    PG_V3 w = br_track_world(s, d);
    float dx = w.x - p.x, dz = w.z - p.z;
    if (dx * dx + dz * dz > 4.0f || fabsf(w.y - p.y) > 8.0f) return fallback;
    return w.y;
}

/* ---------------------------------------------------------------- spawning */
static int load_ok(void) { return pg_frame_ms() < 12.0f; }

static Part *spawn(void)
{
    int best = 0; float bl = 1e9f;
    for (int i = 0; i < MAXP; i++) {
        if (parts[i].life <= 0) return &parts[i];
        float f = parts[i].life;
        if (f < bl) { bl = f; best = i; }
    }
    return &parts[best];                          /* pool full: recycle the puff closest to its end, never allocate */
}
static Spark *spawn_spark(void)
{
    int best = 0; float bl = 1e9f;
    for (int i = 0; i < MAXSP; i++) {
        if (sparks[i].life <= 0) return &sparks[i];
        if (sparks[i].life < bl) { bl = sparks[i].life; best = i; }
    }
    return &sparks[best];
}
static Bit *spawn_bit(void)
{
    int best = 0; float bl = 1e9f;
    for (int i = 0; i < MAXB; i++) {
        if (bits[i].life <= 0) return &bits[i];
        if (bits[i].life < bl) { bl = bits[i].life; best = i; }
    }
    return &bits[best];
}

static void spark_n(PG_V3 pos, PG_V3 dir, int n, float speed)
{
    float gy = ground_y(pos, pos.y - 0.4f);
    for (int i = 0; i < n; i++) {
        Spark *q = spawn_spark();
        float sp = speed * (0.35f + 0.9f * pg_randf());
        PG_V3 rnd = pg_v3(pg_rand_range(-1, 1), pg_rand_range(0.1f, 1.3f), pg_rand_range(-1, 1));
        memset(q, 0, sizeof *q);
        q->p = pos; q->v = pg_v3_add(pg_v3_scale(dir, sp), pg_v3_scale(rnd, speed * 0.30f));
        q->max_life = q->life = pg_rand_range(0.35f, 0.95f); q->w = pg_rand_range(0.035f, 0.075f); q->gy = gy; q->hot = (uint8_t)(pg_randf() < 0.35f);
    }
}
void br_fx_sparks(PG_V3 pos, PG_V3 dir, int n, float speed) { spark_n(pos, dir, n, speed); }

static Part *puff(PG_V3 pos, PG_V3 vel, float size, float life, float alpha, int kind, PG_Color c0, PG_Color c1, float grow_k, float rise)
{
    Part *q = spawn();
    memset(q, 0, sizeof *q);
    q->p = pos; q->v = vel; q->max_life = q->life = life; q->size = size; q->grow = size * grow_k; q->alpha = alpha; q->kind = (uint8_t)kind;
    q->c0 = c0; q->c1 = c1; q->drag = 1.5f; q->roll = pg_rand_range(0, PG_TAU); q->spin = pg_rand_range(-0.6f, 0.6f); q->rise = rise;
    q->tex = (uint8_t)(pg_rand() % 3u);
    return q;
}

static float day_k(void) { return 1.0f - 0.55f * br_cars_night(); }       /* smoke is lit by the sky: darker at night */

void br_fx_smoke(PG_V3 pos, PG_V3 vel, float size, float life, float alpha)
{
    float k = day_k();
    puff(pos, vel, size, life, alpha, K_SMOKE, shade(pg_rgb(240, 238, 234), k), shade(pg_rgb(160, 160, 168), k), 2.0f, 0.9f);
}
void br_fx_burst(PG_V3 pos, float size)
{
    float k = day_k();
    for (int i = 0; i < 8; i++) {
        float a = PG_TAU * (float)i / 8.0f + pg_randf();
        puff(pg_v3_add(pos, pg_v3(0, 0.1f, 0)), pg_v3(cosf(a) * size * 2.6f, 0.5f + pg_randf() * 0.8f, sinf(a) * size * 2.6f), size * pg_rand_range(0.6f, 1.0f), pg_rand_range(0.9f, 1.5f), 0.34f,
             K_DUST, shade(pg_rgb(214, 200, 176), k), shade(pg_rgb(150, 142, 132), k), 2.0f, 0.5f);
    }
    puff(pg_v3_add(pos, pg_v3(0, 0.3f, 0)), pg_v3(0, 1.0f, 0), size * 1.5f, 1.4f, 0.30f, K_PUFF, shade(pg_rgb(228, 224, 218), k), shade(pg_rgb(150, 150, 156), k), 1.6f, 0.6f);
}
void br_fx_dust(PG_V3 pos, PG_V3 vel, float size)
{
    float k = day_k();
    puff(pos, vel, size, pg_rand_range(0.8f, 1.4f), 0.5f, K_DUST, shade(pg_rgb(204, 178, 134), k), shade(pg_rgb(140, 120, 90), k), 2.0f, 0.6f);
}
void br_fx_smoke_dark(PG_V3 pos, float strength01)
{
    float s = clamp01f(strength01);
    if (s < 0.05f || (tick & 1)) return;
    puff(pg_v3(pos.x + pg_rand_range(-0.3f, 0.3f), pos.y, pos.z + pg_rand_range(-0.3f, 0.3f)),
         pg_v3(pg_rand_range(-0.5f, 0.5f), 2.0f + 2.0f * s, pg_rand_range(-0.5f, 0.5f)), 0.8f + 0.9f * s, 2.2f + 0.9f * s, 0.50f + 0.25f * s, K_DARK,
         pg_rgb(74, 72, 74), pg_rgb(30, 30, 32), 2.0f, 1.3f);
}

/* the layered cloud that trails a tumbling wreck: a big pale dust body, a warmer inner puff, dark smoke with damage and, now and then, long haze */
void br_fx_wreck_cloud(PG_V3 pos, PG_V3 vel, float size, float level)
{
    float k = day_k();
    PG_V3 v = pg_v3_scale(vel, 0.20f);
    v.y = pg_rand_range(0.4f, 1.3f);
    puff(pg_v3_add(pos, rnd3(0.35f)), v, size * pg_rand_range(3.0f, 4.4f), pg_rand_range(2.8f, 4.0f), 0.60f, K_PUFF, shade(pg_rgb(232, 226, 216), k), shade(pg_rgb(158, 154, 150), k), 1.1f, 0.5f);
    puff(pg_v3_add(pos, rnd3(0.30f)), pg_v3_scale(v, 0.7f), size * pg_rand_range(2.0f, 3.0f), pg_rand_range(2.2f, 3.0f), 0.64f, K_DUST, shade(pg_rgb(206, 186, 152), k), shade(pg_rgb(144, 130, 108), k), 1.4f, 0.7f);
    puff(pg_v3_sub(pg_v3_add(pos, rnd3(0.4f)), pg_v3_scale(vel, 0.10f)), pg_v3_scale(v, 0.5f), size * pg_rand_range(2.2f, 3.2f), pg_rand_range(2.6f, 3.6f), 0.42f, K_PUFF, shade(pg_rgb(226, 220, 210), k), shade(pg_rgb(156, 152, 148), k), 1.0f, 0.5f);
    if (level > 0.45f) br_fx_smoke_dark(pos, level);
    if (((tick + (int)(pos.x * 3.0f)) & 3) == 0)
        puff(pg_v3_add(pos, rnd3(0.8f)), pg_v3(pg_rand_range(-0.3f, 0.3f), 0.5f, pg_rand_range(-0.3f, 0.3f)), size * pg_rand_range(2.4f, 3.4f), pg_rand_range(3.0f, 4.2f), 0.16f, K_HAZE,
             shade(pg_rgb(224, 220, 214), k), shade(pg_rgb(170, 168, 168), k), 0.6f, 0.2f);
}

void br_fx_land(PG_V3 pos, float strength01)
{
    float s = clamp01f(strength01), k = day_k();
    ext_land = 1;
    int n = 6 + (int)(6.0f * s);
    for (int i = 0; i < n; i++) {
        float a = PG_TAU * (float)i / (float)n + pg_randf() * 0.5f, sp = 2.5f + 6.0f * s;
        puff(pg_v3(pos.x, pos.y + 0.15f, pos.z), pg_v3(cosf(a) * sp, 0.4f + s, sinf(a) * sp), 0.55f + 0.8f * s, 0.9f + 0.5f * s, 0.42f, K_DUST,
             shade(pg_rgb(214, 204, 188), k), shade(pg_rgb(150, 146, 140), k), 2.0f, 0.5f);
    }
    spark_n(pos, pg_v3(0, 0.8f, 0), 3 + (int)(8.0f * s), 3.0f + 5.0f * s);
}

void br_fx_bits(PG_V3 pos, PG_V3 vel, int n, int kind, PG_Color col)
{
    float gy = ground_y(pos, pos.y - 0.4f);
    for (int i = 0; i < n; i++) {
        Bit *b = spawn_bit();
        b->p = pg_v3_add(pos, rnd3(0.15f)); b->v = pg_v3_add(vel, rnd3(2.6f)); b->v.y += pg_rand_range(0.5f, 3.0f);
        b->axis = pg_v3_norm(rnd3(1.0f)); b->ang = pg_rand_range(0, PG_TAU); b->spin = pg_rand_range(-14.0f, 14.0f);
        b->max_life = b->life = kind == BR_BIT_GLASS ? pg_rand_range(1.2f, 2.4f) : pg_rand_range(0.8f, 1.6f); b->kind = (uint8_t)kind; b->gy = gy; b->bounces = 0;
        b->size = (kind == BR_BIT_METAL ? 0.09f : kind == BR_BIT_GLASS ? 0.07f : 0.11f) * pg_rand_range(0.7f, 1.4f);
        switch (kind) {
        case BR_BIT_GLASS:   b->c = pg_rgba(214, 238, 255, 255); break;
        case BR_BIT_METAL:   b->c = pg_rgb(156, 162, 172); break;
        case BR_BIT_DIRT:    b->c = pg_rgb(124, 100, 72); break;
        default:             b->c = col; break;
        }
    }
}
void br_fx_glitter(PG_V3 pos, PG_V3 vel, int n) { br_fx_bits(pos, vel, n, BR_BIT_GLASS, pg_rgb(255, 255, 255)); }

static void flash(PG_V3 pos, float size)
{
    puff(pos, pg_v3(0, 0, 0), size, 0.15f, 0.9f, K_FLASH, pg_rgb(255, 240, 200), pg_rgb(255, 150, 60), 0.5f, 0);
}

void br_fx_impact(PG_V3 pos, PG_V3 normal, float strength01)
{
    float s = clamp01f(strength01);
    ext_impact = 1;
    PG_V3 n = pg_v3_norm(normal);
    spark_n(pos, pg_v3_norm(pg_v3_add(n, pg_v3(0, 0.45f, 0))), 8 + (int)(26.0f * s), 5.0f + 10.0f * s);
    PG_V3 v = pg_v3_scale(n, 2.0f + 6.0f * s);
    br_fx_bits(pos, v, 1 + (int)(5.0f * s), BR_BIT_PLASTIC, pg_rgb(40, 44, 54));
    if (s > 0.25f) br_fx_glitter(pos, v, 3 + (int)(10.0f * s));
    br_fx_bits(pos, v, 1 + (int)(3.0f * s), BR_BIT_METAL, pg_rgb(255, 255, 255));
    flash(pos, 0.7f + 1.0f * s);
    float k = day_k();
    int nd = 3 + (int)(5.0f * s);
    for (int i = 0; i < nd; i++) {
        float a = PG_TAU * (float)i / (float)nd + pg_randf();
        puff(pg_v3_add(pos, pg_v3(0, 0.05f, 0)), pg_v3(cosf(a) * (1.5f + 3.0f * s) + n.x * 2.0f, 0.4f + pg_randf(), sinf(a) * (1.5f + 3.0f * s) + n.z * 2.0f), 1.3f + 1.4f * s,
             pg_rand_range(1.2f, 2.0f), 0.50f, K_DUST, shade(pg_rgb(206, 194, 172), k), shade(pg_rgb(146, 138, 128), k), 1.8f, 0.5f);
    }
    if (s > 0.35f) br_fx_wreck_cloud(pos, pg_v3_scale(n, 3.0f), 0.8f + s, 0.0f);
    float gy = ground_y(pos, pos.y - 0.4f);
    if (pos.y - gy < 1.0f) fxc_stain(pg_v3(pos.x, gy + 0.045f, pos.z), 0.7f + 0.9f * s, pg_rgba(16, 14, 14, 120), 14.0f);       /* a scorch smudge */
}

static void scrape_n(PG_V3 pos, PG_V3 along, float speed)
{
    int n = 4 + 2 * (speed > 15.0f) + 2 * (speed > 30.0f) + 2 * (speed > 45.0f);
    br_fx_light(pos, 1.5f + 0.02f * speed, pg_rgb(255, 170, 60), 0.9f);
    PG_V3 dir = pg_v3_scale(pg_v3_norm(along), -0.35f);
    dir.y = 0.35f;
    spark_n(pos, dir, n, 6.0f + speed * 0.18f);
    float k = day_k();
    if (((tick + (int)(pos.x * 7.0f)) & 3) == 0)
        puff(pos, pg_v3(0, 0.8f, 0), 0.5f, 0.9f, 0.30f, K_DUST, shade(pg_rgb(196, 190, 182), k), shade(pg_rgb(136, 134, 134), k), 2.0f, 0.7f);
    float gy = ground_y(pos, pos.y - 0.45f);
    if (pos.y - gy < 0.5f) {                             /* a ground scrape: leave a gouge */
        PG_V3 g = pg_v3(pos.x, gy + 0.045f, pos.z);
        if (tick - sc_tick <= 3) fxc_decal(sc_last, g, 0.07f + 0.04f * pg_randf(), pg_rgba(26, 24, 26, 170), 12.0f, 0);
        sc_last = g; sc_tick = tick;
    }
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
    if (l < 3.5f) return;                                    /* long chords keep the pool at about 10 s of marks */
    PG_V3 side = pg_v3_scale(pg_v3_norm(pg_v3(-d.z, 0, d.x)), 0.17f);
    Skid *k = &skids[skid_head]; skid_head = (skid_head + 1) % MAXSK;
    float lift = 0.045f;
    k->a0 = pg_v3_add(a, pg_v3(-side.x, lift, -side.z)); k->a1 = pg_v3_add(cur, pg_v3(-side.x, lift, -side.z));
    k->b0 = pg_v3_add(a, pg_v3(side.x, lift, side.z));   k->b1 = pg_v3_add(cur, pg_v3(side.x, lift, side.z));
    k->life = 12.0f; k->alpha = clamp01f(skid_strength);
    sk_last[key] = cur;
}

/* a soft lit patch lying on the road (head lamp pools ahead of a car, red wash behind its tail lamps at night); drawn at once, alpha blended in the background layer */
void br_fx_roadglow(PG_V3 pos, PG_V3 dir, float len, float wid, PG_Color col, float inten)
{
    inten = clamp01f(inten);
    if (inten < 0.04f) return;
    PG_V3 f = pg_v3_norm(pg_v3(dir.x, 0, dir.z));
    PG_V3 sd = pg_v3(-f.z, 0, f.x);
    float gy = ground_y(pos, pos.y - 0.45f) + 0.035f;
    PG_V3 c = pg_v3_add(pos, pg_v3_scale(f, len * 0.5f));
    float hl = len * 0.5f;
    PG_Color cc = pg_rgba(col.r, col.g, col.b, (uint8_t)(235.0f * inten));
    PG_V3 p0 = pg_v3(c.x - sd.x * wid - f.x * hl, gy, c.z - sd.z * wid - f.z * hl), p1 = pg_v3(c.x + sd.x * wid - f.x * hl, gy, c.z + sd.z * wid - f.z * hl);
    PG_V3 p2 = pg_v3(c.x + sd.x * wid + f.x * hl, gy, c.z + sd.z * wid + f.z * hl), p3 = pg_v3(c.x - sd.x * wid + f.x * hl, gy, c.z - sd.z * wid + f.z * hl);
    PG_Vertex v[4] = { { p0.x, p0.y, p0.z, 0, 1, 0, 0, 1, cc }, { p1.x, p1.y, p1.z, 0, 1, 0, 1, 1, cc }, { p2.x, p2.y, p2.z, 0, 1, 0, 1, 0, cc }, { p3.x, p3.y, p3.z, 0, 1, 0, 0, 0, cc } };
    unsigned fb = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
    pg3d_tri(pg3d_builtin(PG3D_TEX_GLOW), &v[0], &v[1], &v[2], fb);
    pg3d_tri(pg3d_builtin(PG3D_TEX_GLOW), &v[0], &v[2], &v[3], fb);
    tris_cnt += 2;
}

/* ---------------------------------------------------------------- light smear */
void br_fx_light(PG_V3 pos, float size, PG_Color col, float intensity)
{
    if (intensity < 0.10f || nlights >= MAXL) return;
    lights[nlights++] = (Light){ pos, size, intensity, col };
}

/* ---------------------------------------------------------------- billboards */
static void bb_quad(PG_Tex tex, PG_V3 p0, PG_V3 p1, float w0, float w1, PG_Color c0, PG_Color c1, unsigned flags, PG_V3 eye)
{
    PG_V3 d = pg_v3_sub(p1, p0), vd = pg_v3_sub(p0, eye);
    PG_V3 side = pg_v3_cross(d, vd);
    float sl = pg_v3_len(side);
    if (sl < 1e-6f) return;
    side = pg_v3_scale(side, 1.0f / sl);
    PG_V3 a = pg_v3_sub(p0, pg_v3_scale(side, w0)), b = pg_v3_add(p0, pg_v3_scale(side, w0)), c = pg_v3_add(p1, pg_v3_scale(side, w1)), e = pg_v3_sub(p1, pg_v3_scale(side, w1));
    PG_Vertex v[4] = { { a.x, a.y, a.z, 0, 1, 0, 0, 1, c0 }, { b.x, b.y, b.z, 0, 1, 0, 1, 1, c0 }, { c.x, c.y, c.z, 0, 1, 0, 1, 0, c1 }, { e.x, e.y, e.z, 0, 1, 0, 0, 0, c1 } };
    pg3d_tri(tex, &v[0], &v[1], &v[2], flags);
    pg3d_tri(tex, &v[0], &v[2], &v[3], flags);
    tris_cnt += 2;
}

/* ---------------------------------------------------------------- boost jets */
void br_fx_flames(const PG_M4 *car, const PG_V3 *ex, int n, float s)
{
    s = clamp01f(s);
    if (s < 0.03f) return;
    PG_V3 eye = br_view()->eye;
    unsigned fa = PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED;
    for (int i = 0; i < n && jets_frame < MAXJET; i++) {
        jets_frame++;
        PG_V3 root = pg_m4_apply(car, ex[i]);
        PG_V3 dir = pg_v3_norm(pg_v3_sub(pg_m4_apply(car, pg_v3(ex[i].x, ex[i].y, ex[i].z + 1.0f)), root));
        float ph = ex[i].x * 3.1f + (float)i * 1.7f;
        /* the flame changes SHAPE (length, width) a little, slowly; its brightness is steady */
        float fl = 1.0f + 0.13f * sinf(PG_TAU * 2.3f * ftime + ph) + 0.07f * sinf(PG_TAU * 1.1f * ftime + ph * 1.7f);
        float L = (1.6f + 6.4f * s) * fl, W = (0.11f + 0.13f * s) * (2.0f - fl);       /* length follows the boost: an afterburner, 8 m at full burn */
        PG_V3 tip = pg_v3_add(root, pg_v3_scale(dir, L));
        PG_V3 mid = pg_v3_add(root, pg_v3_scale(dir, L * 0.50f));
        const FX_Tex *tx = fxs_tex();
        /* wide blue-violet halo, orange falloff, yellow-orange body, white-hot core: a blue/orange jet like the reference */
        bb_quad(tx->streak, root, pg_v3_add(root, pg_v3_scale(dir, L * 0.72f)), W * 2.6f, W * 0.30f, pg_rgba(60, 110, 255, (uint8_t)(170.0f * s)), pg_rgba(40, 70, 255, 0), fa, eye);
        bb_quad(tx->streak, root, tip, W * 1.9f, W * 0.10f, pg_rgba(255, 96, 20, (uint8_t)(210.0f * s)), pg_rgba(255, 60, 10, 0), fa, eye);
        bb_quad(tx->streak, root, mid, W * 1.35f, W * 0.30f, pg_rgba(255, 150, 50, (uint8_t)(225.0f * s)), pg_rgba(255, 120, 40, 0), fa, eye);
        bb_quad(tx->streak, root, pg_v3_add(root, pg_v3_scale(dir, L * 0.34f)), W * 0.62f, W * 0.12f, pg_rgba(215, 232, 255, (uint8_t)(255.0f * s)), pg_rgba(120, 170, 255, 0), fa, eye);
        pg3d_sprite(tx->spark_core, root, 0.42f + 0.36f * s, 0.42f + 0.36f * s, 0, pg_rgba(235, 244, 255, (uint8_t)(240.0f * s)), fa);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), root, 0.8f + 0.8f * s, 0.8f + 0.8f * s, 0, pg_rgba(110, 150, 255, (uint8_t)(140.0f * s)), fa);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3_add(root, pg_v3_scale(dir, L * 0.35f)), 1.0f + 1.4f * s, 1.0f + 1.4f * s, 0, pg_rgba(255, 130, 50, (uint8_t)(120.0f * s)), fa);
        /* a soft warm bloom lying on the road behind the car (alpha blended in the background layer, steady) */
        {
            float gy = ground_y(root, root.y - 0.5f) + 0.03f;
            PG_V3 bc = pg_v3_add(root, pg_v3_scale(dir, 0.35f * L + 0.8f));
            PG_V3 sd = pg_v3_cross(pg_v3(0, 1, 0), dir);
            float hr = 0.9f + 1.4f * s, hl2 = 1.6f + 3.0f * s;
            PG_Color bcol = pg_rgba(255, 140, 60, (uint8_t)(105.0f * s));
            PG_V3 p0 = pg_v3(bc.x - sd.x * hr - dir.x * hl2, gy, bc.z - sd.z * hr - dir.z * hl2), p1 = pg_v3(bc.x + sd.x * hr - dir.x * hl2, gy, bc.z + sd.z * hr - dir.z * hl2);
            PG_V3 p2 = pg_v3(bc.x + sd.x * hr + dir.x * hl2, gy, bc.z + sd.z * hr + dir.z * hl2), p3 = pg_v3(bc.x - sd.x * hr + dir.x * hl2, gy, bc.z - sd.z * hr + dir.z * hl2);
            PG_Vertex v[4] = { { p0.x, p0.y, p0.z, 0, 1, 0, 0, 1, bcol }, { p1.x, p1.y, p1.z, 0, 1, 0, 1, 1, bcol }, { p2.x, p2.y, p2.z, 0, 1, 0, 1, 0, bcol }, { p3.x, p3.y, p3.z, 0, 1, 0, 0, 0, bcol } };
            unsigned fb = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
            pg3d_tri(pg3d_builtin(PG3D_TEX_GLOW), &v[0], &v[1], &v[2], fb);
            pg3d_tri(pg3d_builtin(PG3D_TEX_GLOW), &v[0], &v[2], &v[3], fb);
            tris_cnt += 2;
        }
        tris_cnt += 6;
    }
}

/* ---------------------------------------------------------------- blur control */
void  br_fx_set_blur(float s) { blur_set = clamp01f(s); blur_set_on = 1; }
float br_fx_blur(void) { return blur_cur; }

void br_fx_clear(void)
{
    memset(parts, 0, sizeof parts); memset(sparks, 0, sizeof sparks); memset(bits, 0, sizeof bits); memset(skids, 0, sizeof skids);
    memset(sk_ok, 0, sizeof sk_ok);
    skid_head = 0; nlights = 0; sc_tick = -10;
    fxc_clear();
}
int br_fx_tris(void) { return tris_last; }
int br_fx_tris_worst(void) { return TRIS_WORST; }

/* ---------------------------------------------------------------- module */
int br_fx_init(void)
{
    br_fx_clear();
    art_hud_init();
    fxs_init();
    fxc_init();
    fxb_init();
    ftime = 0; tick = 0; blur_cur = 0; blur_set_on = 0;
    {   /* dev switches for screenshots: BR_FX_BLUR=0..1 forces the blur level, BR_FX_DEMO=smoke|scrape|land|impact */
        const char *b = getenv("BR_FX_BLUR"), *d = getenv("BR_FX_DEMO");
        dev_blur = b ? (float)atof(b) : -1.0f;
        dev_demo = !d ? 0 : !strcmp(d, "smoke") ? 1 : !strcmp(d, "scrape") ? 2 : !strcmp(d, "land") ? 3 : !strcmp(d, "impact") ? 4 : !strcmp(d, "boost") ? 5 : 0;
    }
    pg_log("fx: pool triangles: puffs %d, sparks %d, bits %d, skid marks %d, lights %d, jets %d, road decals 184, total %d (never all at once)",
           MAXP * 2, MAXSP * 2, MAXB * 2, MAXSK * 2, MAXL * 6, MAXJET * 22, TRIS_WORST);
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
        q->v = pg_v3_scale(q->v, expf(-q->drag * dt)); q->size += q->grow * dt * expf(-0.6f * (q->max_life - q->life)); q->roll += q->spin * dt;
        q->v.y += q->rise * dt * (q->kind == K_FLASH ? 0.0f : 1.0f);
        q->p = pg_v3_add(q->p, pg_v3_scale(q->v, dt));
    }
    for (int i = 0; i < MAXSP; i++) {
        Spark *q = &sparks[i];
        if (q->life <= 0) continue;
        q->life -= dt;
        q->v.y -= 18.0f * dt; q->v = pg_v3_scale(q->v, expf(-0.8f * dt));
        q->p = pg_v3_add(q->p, pg_v3_scale(q->v, dt));
        if (q->p.y < q->gy + 0.03f && q->v.y < 0) {          /* bounce on the road, losing most of the energy */
            q->p.y = q->gy + 0.03f; q->v.y = -q->v.y * 0.36f; q->v.x *= 0.65f; q->v.z *= 0.65f;
            if (++q->bounces > 2) q->life = fminf(q->life, 0.12f);
        }
    }
    for (int i = 0; i < MAXB; i++) {
        Bit *b = &bits[i];
        if (b->life <= 0) continue;
        b->life -= dt; b->v.y -= 16.0f * dt; b->p = pg_v3_add(b->p, pg_v3_scale(b->v, dt)); b->ang += b->spin * dt;
        if (b->p.y < b->gy + 0.03f && b->v.y < 0) {
            b->p.y = b->gy + 0.03f; b->v.y = -b->v.y * 0.35f; b->v.x *= 0.6f; b->v.z *= 0.6f; b->spin *= 0.5f;
            if (++b->bounces > 3) { b->v = pg_v3(0, 0, 0); b->spin = 0; }
        }
    }
    for (int i = 0; i < MAXSK; i++) if (skids[i].life > 0) skids[i].life -= dt;
    fxc_update(dt);

    /* dev only (BR_FX_DEMO=smoke|scrape|land|impact): fake the situation around the player so the effect can be screenshotted */
    if (dev_demo == 5) p->boost = p->boost_cap;      /* dev: keep the bar full so the autopilot burns on every straight */
    if (dev_demo && dev_demo != 5) {
        PG_V3 w0, w1; br_cars_wheel(p, 2, &w0); br_cars_wheel(p, 3, &w1);
        PG_V3 fwd = pg_v3(sinf(p->yaw), 0, -cosf(p->yaw));
        if (dev_demo == 1) {
            for (int w = 0; w < 2; w++) {
                PG_V3 wp = w ? w1 : w0;
                if (tick & 1) {
                    PG_V3 pv = pg_v3(fwd.x * p->speed * 0.90f + pg_rand_range(-2.6f, 2.6f), pg_rand_range(0.6f, 1.6f), fwd.z * p->speed * 0.90f + pg_rand_range(-2.6f, 2.6f));
                    Part *sq = puff(pg_v3(wp.x, wp.y + 0.2f, wp.z), pv, 1.2f + 0.9f * pg_randf(), 1.7f + 1.0f * pg_randf(), 0.80f, K_SMOKE, pg_rgb(242, 240, 236), pg_rgb(168, 168, 176), 2.4f, 0.9f);
                    sq->drag = 2.2f;
                }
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
    float dk = day_k();
    for (int ci = 0; ci < BR_MAX_CARS; ci++) {
        BR_Car *c = &cars[ci];
        if (c->role == BR_ROLE_NONE || c->role == BR_ROLE_TRAFFIC) continue;
        PG_V3 dv = pg_v3_sub(c->pos, p->pos);
        float dist2 = dv.x * dv.x + dv.z * dv.z;
        if (dist2 > 140.0f * 140.0f) { for (int w = 0; w < 4; w++) sk_ok[(ci * 4 + w) & (NKEYS - 1)] = 0; continue; }
        int near = dist2 < 100.0f * 100.0f;
        int slid = (c->flags & BR_CF_DRIFTING) && fabsf(c->slip) > 0.10f && fabsf(c->speed) > 14.0f && !(c->flags & (BR_CF_AIRBORNE | BR_CF_WRECKED));
        int brk_lock = (c->flags & BR_CF_BRAKING) && fabsf(c->speed) > 30.0f && c->ctl.brake > 0.95f && !(c->flags & BR_CF_AIRBORNE);
        PG_V3 cv = pg_v3(sinf(c->heading) * c->speed, 0, -cosf(c->heading) * c->speed);
        for (int w = 0; w < 2; w++) {
            PG_V3 wp; br_cars_wheel(c, 2 + w, &wp);
            int key = (ci * 4 + 2 + w) & (NKEYS - 1);
            if (slid) {
                float inten = clamp01f(0.35f + fabsf(c->slip) * 2.2f);
                skid_strength = clamp01f(0.45f + fabsf(c->slip) * 2.0f);
                br_fx_skid(key, wp, 1);
                skid_strength = 1.0f;
                /* many small, lit puffs that stay where they were made: the car drives out of them, they billow and linger */
                if (ok && near && pg_randf() < 0.80f + 0.2f * inten) {
                    PG_V3 v = pg_v3_add(pg_v3_scale(cv, 0.90f), pg_v3(pg_rand_range(-2.6f, 2.6f), pg_rand_range(0.9f, 2.2f), pg_rand_range(-2.6f, 2.6f)));
                    Part *sq = puff(pg_v3(wp.x + pg_rand_range(-0.15f, 0.15f), wp.y + 0.18f, wp.z + pg_rand_range(-0.15f, 0.15f)), v, 1.8f + 1.3f * pg_randf(), 2.6f + 1.4f * pg_randf(), 0.78f * inten + 0.24f,
                         K_SMOKE, shade(pg_rgb(242, 240, 236), dk), shade(pg_rgb(168, 168, 176), dk), 2.4f, 0.9f);
                    sq->drag = 2.2f;
                }
            } else if (brk_lock) {
                skid_strength = 0.7f; br_fx_skid(key, wp, 1); skid_strength = 1.0f;
                if (ok && near && ((tick + w) & 3) == 0)
                    puff(pg_v3(wp.x, wp.y + 0.15f, wp.z), pg_v3_scale(cv, 0.05f), 0.5f, 1.2f, 0.28f, K_SMOKE, shade(pg_rgb(238, 236, 232), dk), shade(pg_rgb(170, 170, 176), dk), 2.0f, 0.7f);
            } else sk_ok[key] = 0;
            if ((c->flags & BR_CF_ON_VERGE) && fabsf(c->speed) > 12.0f && ok && near && ((tick + w) & 1) == 0) {      /* gravel plume */
                br_fx_dust(pg_v3(wp.x, wp.y + 0.2f, wp.z), pg_v3_add(pg_v3_scale(cv, 0.08f), pg_v3(pg_rand_range(-1, 1), 1.4f, pg_rand_range(-1, 1))), 0.7f + 0.6f * pg_randf());
                if (pg_randf() < 0.3f) br_fx_bits(pg_v3(wp.x, wp.y + 0.2f, wp.z), pg_v3(0, 1.5f, 0), 1, BR_BIT_DIRT, pg_rgb(124, 100, 72));
            }
        }
        if (ok && near && !(c->flags & (BR_CF_AIRBORNE | BR_CF_WRECKED)) && fabsf(c->speed) > 25.0f && ((tick + ci) % 3) == 0 && br_track_surface(c->s, c->d) == BR_SURF_KERB) {   /* kerb puffs */
            PG_V3 wp; br_cars_wheel(c, 2 + (tick & 1), &wp);
            puff(pg_v3(wp.x, wp.y + 0.1f, wp.z), pg_v3(pg_rand_range(-0.6f, 0.6f), 1.0f, pg_rand_range(-0.6f, 0.6f)), 0.35f, 0.8f, 0.30f, K_DUST,
                 shade(pg_rgb(214, 204, 188), dk), shade(pg_rgb(150, 146, 140), dk), 2.0f, 0.5f);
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
    const BR_Car *pc = br_player();
    float kmh = pc ? 3.6f * fabsf(pc->speed) : 0.0f;
    /* none below 120 km/h, about half strength at the no-boost top speed, full on boost */
    float tgt = 0.5f * clamp01f((kmh - 120.0f) / 70.0f) + 0.5f * clamp01f(vw->boost01);
    if (vw->boost01 > 0.02f) tgt = fmaxf(tgt, clamp01f(vw->boost01));
    /* the camera's own blur / streaks / whip (crash shots, cutaway whip, respawn): br_fx_set_blur() semantics, taken from the camera each tick */
    tgt = fmaxf(tgt, fmaxf(br_camera_edge_blur(), br_camera_whip()));
    if (dev_blur >= 0) tgt = dev_blur;
    if (blur_set_on) tgt = blur_set;
    blur_set_on = 0;
    blur_cur += (tgt - blur_cur) * (1.0f - expf(-6.0f * dt));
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
    float boost = vw->boost01, night = br_cars_night();
    const FX_Tex *tx = fxs_tex();
    for (int i = 0; i < nlights; i++) {
        const Light *l = &lights[i];
        PG_V3 rel = pg_v3_sub(l->p, vw->eye);
        float dist = pg_v3_len(rel);
        if (pg_v3_dot(rel, vw->fwd) < 0.5f || dist > BR_DRAW_DIST * 0.95f) continue;
        float fade = dist > 250.0f ? clamp01f((BR_DRAW_DIST * 0.95f - dist) / 130.0f) : 1.0f;
        /* readable from 200 m: the halo grows with distance (a lamp is always at least a few pixels), brighter at night */
        float gs = l->size * 0.6f + dist * (0.011f + 0.006f * night);
        float a = clamp01f(l->inten) * fade;
        float near_k = 0.40f + 0.60f * clamp01f((dist - 5.0f) / 25.0f);      /* close to the lens a lamp is a soft red glow, far away it is a hot dot */
        PG_Color hc = pg_rgba(l->col.r, l->col.g, l->col.b, (uint8_t)(215.0f * a * near_k));
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), l->p, gs * 1.7f, gs * 1.7f, 0, hc, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        float ck = clamp01f((dist - 9.0f) / 45.0f);
        if (ck > 0.02f) {
            PG_Color cc = pg_rgba((uint8_t)(l->col.r * 0.75f + 64), (uint8_t)(l->col.g * 0.75f + 52), (uint8_t)(l->col.b * 0.75f + 44), (uint8_t)(210.0f * a * ck));
            pg3d_sprite(tx->spark_core, l->p, gs * 0.65f, gs * 0.65f, 0, cc, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        }
        tris_cnt += 4;
        float len = clamp01f(speed / 60.0f) * (1.2f + 1.4f * boost) * (1.0f + dist / 50.0f);   /* metres, along the road away from the camera */
        if (dist > 9.0f && len > 0.5f && a > 0.15f) {
            len = len > 16.0f ? 16.0f : len;
            PG_V3 dirv = pg_v3_norm(rel);
            PG_V3 side = pg_v3_norm(pg_v3_cross(fh, dirv));
            float w = gs * 0.30f;
            PG_V3 p1 = pg_v3_add(l->p, pg_v3_scale(fh, len));
            PG_Color c0 = pg_rgba(l->col.r, l->col.g, l->col.b, (uint8_t)(190.0f * a)), c1 = pg_rgba(l->col.r, l->col.g, l->col.b, 0);
            quad_add(pg_v3_sub(l->p, pg_v3_scale(side, w)), pg_v3_add(l->p, pg_v3_scale(side, w)), pg_v3_add(p1, pg_v3_scale(side, w * 0.15f)),
                     pg_v3_sub(p1, pg_v3_scale(side, w * 0.15f)), c0, c0, c1, c1, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
            tris_cnt += 2;
        }
    }
}

static void draw_overlay(SDL_Renderer *r)
{
    float b = blur_cur;
    if (b < 0.02f) return;
    const BR_View *vw = br_view();
    float boost = clamp01f(vw->boost01);
    fxb_draw(r, b, boost);
}

void br_fx_render(SDL_Renderer *r, int phase)
{
    const FX_Tex *tx = fxs_tex();
    if (phase == BR_PH_BACKDROP) { tris_cnt = 0; jets_frame = 0; return; }
    if (phase == BR_PH_SHADOW) {                     /* skid marks and crash decals lie on the road (BG, after the world) */
        for (int i = 0; i < MAXSK; i++) {
            const Skid *k = &skids[i];
            if (k->life <= 0) continue;
            float al = clamp01f(k->life / 2.0f) * k->alpha;
            PG_Color c = pg_rgba(8, 8, 10, (uint8_t)(190.0f * al));
            PG_Vertex v[4] = { { k->a0.x, k->a0.y, k->a0.z, 0, 1, 0, 0, 0, c }, { k->b0.x, k->b0.y, k->b0.z, 0, 1, 0, 1, 0, c },
                               { k->b1.x, k->b1.y, k->b1.z, 0, 1, 0, 1, 1, c }, { k->a1.x, k->a1.y, k->a1.z, 0, 1, 0, 0, 1, c } };
            unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
            pg3d_tri(tx->streak, &v[0], &v[1], &v[2], fl);
            pg3d_tri(tx->streak, &v[0], &v[2], &v[3], fl);
            tris_cnt += 2;
        }
        fxc_render_road();
        tris_cnt += fxc_tris();
    } else if (phase == BR_PH_FX) {
        PG_V3 eye = br_view()->eye;
        unsigned fa = PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED;
        for (int i = 0; i < MAXP; i++) {
            const Part *q = &parts[i];
            if (q->life <= 0) continue;
            float f = q->life / q->max_life, age = 1.0f - f;
            PG_V3 vd = pg_v3_sub(q->p, eye);
            float dist = pg_v3_len(vd);
            if (q->kind == K_FLASH) {                      /* one small decaying glow, never full-screen */
                float a = q->alpha * f * f;
                pg3d_sprite(tx->spark_core, q->p, q->size * (1.5f - f), q->size * (1.5f - f), 0, pg_rgba(255, (uint8_t)(190 + 50 * f), (uint8_t)(110 + 90 * f), (uint8_t)(255.0f * a)), fa);
                tris_cnt += 2;
                continue;
            }
            float a = q->alpha * (age < 0.12f ? age / 0.12f : 1.0f) * (f < 0.7f ? f / 0.7f : 1.0f) * (q->kind == K_SMOKE ? clamp01f((dist - 0.8f) / 1.8f) : clamp01f((dist - 0.8f) / (2.5f + 1.3f * q->size)) * clamp01f((0.55f - q->size / fmaxf(dist, 0.5f)) / 0.25f));   /* soft in, long soft out; wreck dust (not tyre smoke) fades earlier by its apparent size so a cloud never walls off the wreck */
            if (a < 0.01f) continue;
            PG_Color c = lerpc(q->c0, q->c1, age, a);
            PG_Tex t = q->kind == K_DUST ? tx->dust : q->tex == 0 ? tx->puff : q->tex == 1 ? tx->puff2 : tx->puff;
            pg3d_sprite(t, q->p, q->size, q->size, q->roll, c, PG3D_UNLIT);
            tris_cnt += 2;
        }
        for (int i = 0; i < MAXSP; i++) {                 /* sparks: tapered streaks, white-hot head to orange tail, bounce on the road */
            const Spark *q = &sparks[i];
            if (q->life <= 0) continue;
            float f = q->life / q->max_life;
            float sp = pg_v3_len(q->v);
            if (sp < 0.01f) continue;
            PG_V3 dir = pg_v3_scale(q->v, 1.0f / sp);
            float L = fminf(0.100f * sp + 0.35f, 3.6f);
            float dist = pg_v3_len(pg_v3_sub(q->p, eye));
            float w = q->w * 0.85f * (1.0f + dist * 0.016f);
            PG_V3 tail = pg_v3_sub(q->p, pg_v3_scale(dir, L));
            float al = clamp01f(f * 3.0f);
            PG_Color ch = q->hot ? pg_rgba(255, 252, 235, (uint8_t)(255.0f * al)) : pg_rgba(255, (uint8_t)(170 + 80 * f), (uint8_t)(70 + 120 * f), (uint8_t)(255.0f * al));
            PG_Color ct = pg_rgba(255, 110, 30, 0);
            bb_quad(tx->streak, q->p, tail, w, w * 0.15f, ch, ct, fa, eye);
        }
        for (int i = 0; i < MAXB; i++) {                 /* shards: one triangle each (plastic, metal, dirt); glass is a slowly twinkling glint */
            const Bit *b = &bits[i];
            if (b->life <= 0) continue;
            float f = b->life / b->max_life, s = b->size * (f < 0.25f ? f / 0.25f : 1.0f);
            if (b->kind == BR_BIT_GLASS) {
                float tw = 0.65f + 0.35f * sinf(b->ang * 0.35f + ftime * 9.0f);       /* about 1.4 Hz, small area */
                pg3d_sprite(tx->spark_core, b->p, s * 2.6f, s * 2.6f, 0, pg_rgba(214, 236, 255, (uint8_t)(255.0f * tw * clamp01f(f * 2.5f))), fa);
                tris_cnt += 2;
                continue;
            }
            float cs = cosf(b->ang), sn = sinf(b->ang);
            PG_V3 off[3] = { pg_v3(0, s, 0), pg_v3(-s * 0.9f, -s * 0.6f, 0), pg_v3(s * 0.9f, -s * 0.6f, 0) };
            PG_Vertex v[3];
            for (int j = 0; j < 3; j++) {                /* Rodrigues rotation about b->axis */
                PG_V3 o = off[j], k = b->axis;
                PG_V3 rot = pg_v3_add(pg_v3_add(pg_v3_scale(o, cs), pg_v3_scale(pg_v3_cross(k, o), sn)), pg_v3_scale(k, pg_v3_dot(k, o) * (1.0f - cs)));
                PG_V3 w = pg_v3_add(b->p, rot);
                PG_Color cc = shade(b->c, 0.7f + 0.3f * (float)j / 2.0f);
                v[j] = (PG_Vertex){ w.x, w.y, w.z, 0, 1, 0, 0.5f, 0.5f, cc };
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
    fxb_shutdown();
    art_hud_shutdown();
}
