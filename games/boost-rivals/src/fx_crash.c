/* fx_crash.c - things a crash leaves ON the road: scrape trails (dark gouges), fluid stains and scorch smudges.  They are quads painted
 * with PG3D_BG right after the world (BR_PH_SHADOW), so they lie under cars and particles, follow the road height they were given,
 * fade in over 0.15 s and out over the last 2 s, and never pop.  Fixed pools; the oldest decal is recycled.
 */
#include "fx_priv.h"

#include <string.h>

#define MAXD 72
#define MAXS 20

typedef struct { PG_V3 a, b; float w, life, max_life; PG_Color col; } Decal;
typedef struct { PG_V3 p; float r, life, max_life; PG_Color col; float rot; } Stain;

static Decal dec[MAXD];
static Stain stn[MAXS];
static int   dec_head, stn_head, tris_last;

static float clamp01f(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }

void fxc_init(void) { fxc_clear(); }
void fxc_clear(void) { memset(dec, 0, sizeof dec); memset(stn, 0, sizeof stn); dec_head = stn_head = 0; tris_last = 0; }
int  fxc_tris(void) { return tris_last; }

void fxc_decal(PG_V3 a, PG_V3 b, float width, PG_Color col, float life, int kind)
{
    (void)kind;
    float dx = b.x - a.x, dz = b.z - a.z;
    if (dx * dx + dz * dz < 0.0004f) return;
    Decal *d = &dec[dec_head]; dec_head = (dec_head + 1) % MAXD;
    d->a = a; d->b = b; d->w = width; d->life = d->max_life = life; d->col = col;
}

void fxc_stain(PG_V3 pos, float radius, PG_Color col, float life)
{
    Stain *s = &stn[stn_head]; stn_head = (stn_head + 1) % MAXS;
    s->p = pos; s->r = radius; s->life = s->max_life = life; s->col = col; s->rot = pg_rand_range(0, PG_TAU);
}

void fxc_update(float dt)
{
    for (int i = 0; i < MAXD; i++) if (dec[i].life > 0) dec[i].life -= dt;
    for (int i = 0; i < MAXS; i++) {
        Stain *s = &stn[i];
        if (s->life <= 0) continue;
        s->life -= dt;
        s->r *= 1.0f + 0.06f * dt;                              /* a stain creeps outward a little */
    }
}

static float env(float life, float max_life)
{
    float age = max_life - life;
    return clamp01f(age / 0.15f) * clamp01f(life / 2.0f);
}

void fxc_render_road(void)
{
    const FX_Tex *tx = fxs_tex();
    int tris = 0;
    for (int i = 0; i < MAXD; i++) {
        const Decal *d = &dec[i];
        if (d->life <= 0) continue;
        PG_V3 dir = pg_v3(d->b.x - d->a.x, 0, d->b.z - d->a.z);
        float l = sqrtf(dir.x * dir.x + dir.z * dir.z);
        PG_V3 side = pg_v3(-dir.z / l * d->w, 0, dir.x / l * d->w);
        PG_Color c = d->col; c.a = (uint8_t)((float)d->col.a * env(d->life, d->max_life));
        PG_V3 ov = pg_v3_scale(pg_v3(dir.x / l, 0, dir.z / l), 0.12f);                    /* overlap the next piece so the trail has no gaps */
        PG_V3 a = pg_v3_sub(d->a, ov), b = pg_v3_add(d->b, ov);
        PG_Vertex v[4] = {
            { a.x - side.x, a.y, a.z - side.z, 0, 1, 0, 0, 0, c }, { a.x + side.x, a.y, a.z + side.z, 0, 1, 0, 1, 0, c },
            { b.x + side.x, b.y, b.z + side.z, 0, 1, 0, 1, 1, c }, { b.x - side.x, b.y, b.z - side.z, 0, 1, 0, 0, 1, c } };
        unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
        pg3d_tri(tx->streak, &v[0], &v[1], &v[2], fl);
        pg3d_tri(tx->streak, &v[0], &v[2], &v[3], fl);
        tris += 2;
    }
    for (int i = 0; i < MAXS; i++) {
        const Stain *s = &stn[i];
        if (s->life <= 0) continue;
        PG_Color c = s->col; c.a = (uint8_t)((float)s->col.a * env(s->life, s->max_life));
        float cs = cosf(s->rot) * s->r, sn = sinf(s->rot) * s->r;
        PG_V3 p = s->p;
        PG_Vertex v[4] = {
            { p.x - cs + sn, p.y, p.z - sn - cs, 0, 1, 0, 0, 1, c }, { p.x + cs + sn, p.y, p.z + sn - cs, 0, 1, 0, 1, 1, c },
            { p.x + cs - sn, p.y, p.z + sn + cs, 0, 1, 0, 1, 0, c }, { p.x - cs - sn, p.y, p.z - sn + cs, 0, 1, 0, 0, 0, c } };
        unsigned fl = PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG;
        pg3d_tri(pg3d_builtin(PG3D_TEX_GLOW), &v[0], &v[1], &v[2], fl);
        pg3d_tri(pg3d_builtin(PG3D_TEX_GLOW), &v[0], &v[2], &v[3], fl);
        tris += 2;
    }
    tris_last = tris;
}
