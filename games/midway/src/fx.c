/* fx.c - particles (fixed pool, booth space) and the gentle, rate-limited sound helpers. */
#include "core.h"
#include <string.h>

enum { FX_CONFETTI, FX_STAR, FX_PUFF, FX_SHARD, FX_RING };
typedef struct {
    int type;
    PG_V3 p, v;
    float life, max, size, ang, spin, ph, tum;
    PG_Color c;
} Fx;

#define NFX 240
static Fx g_fx[NFX];

static Fx *fx_alloc(int type)
{
    Fx *best = &g_fx[0];
    float bf = 1e9f;
    for (int i = 0; i < NFX; i++) {
        if (g_fx[i].life <= 0) { best = &g_fx[i]; bf = -1; break; }
        float f = g_fx[i].life / g_fx[i].max;
        if (f < bf) { bf = f; best = &g_fx[i]; }
    }
    memset(best, 0, sizeof *best);
    best->type = type;
    return best;
}

static PG_V3 rand_dir(void)
{
    float a = pg_rand_range(0, PG_TAU), y = pg_rand_range(-0.6f, 1.0f), r = sqrtf(1 - y * y);
    return pg_v3(cosf(a) * r, y, sinf(a) * r);
}

void mwi_fx_init(void) { memset(g_fx, 0, sizeof g_fx); }
void mwi_fx_clear(void) { memset(g_fx, 0, sizeof g_fx); }

void mw_fx_confetti(PG_V3 at, int n)
{
    static const float hue[8] = { 0, 28, 48, 120, 175, 215, 285, 330 };
    for (int i = 0; i < n; i++) {
        Fx *f = fx_alloc(FX_CONFETTI);
        PG_V3 d = rand_dir();
        float sp = pg_rand_range(140, 330);
        f->p = pg_v3_add(at, pg_v3(pg_rand_range(-6, 6), pg_rand_range(-4, 4), pg_rand_range(-6, 6)));
        f->v = pg_v3(d.x * sp, fabsf(d.y) * sp * 0.8f + 70, d.z * sp);
        f->max = f->life = pg_rand_range(2.2f, 3.2f);
        f->size = pg_rand_range(3.0f, 4.6f);
        f->tum = pg_rand_range(0, PG_TAU); f->spin = pg_rand_range(-6, 6); f->ph = pg_rand_range(0, PG_TAU);
        f->c = pg_hsv(hue[pg_rand_int(0, 7)] + pg_rand_range(-8, 8), pg_rand_range(0.72f, 0.95f), 1.0f);
    }
}

void mw_fx_stars(PG_V3 at, int n, PG_Color c)
{
    for (int i = 0; i < n; i++) {
        Fx *f = fx_alloc(FX_STAR);
        PG_V3 d = rand_dir();
        float sp = pg_rand_range(90, 230);
        f->p = at; f->v = pg_v3_scale(d, sp);
        f->max = f->life = pg_rand_range(0.7f, 1.05f);
        f->size = pg_rand_range(9, 15); f->ang = pg_rand_range(0, PG_TAU); f->spin = pg_rand_range(-3, 3);
        f->c = pg_color_lerp(c, pg_rgb(255, 255, 255), pg_rand_range(0.1f, 0.5f));
    }
}

void mw_fx_puff(PG_V3 at, float size, PG_Color c)
{
    for (int i = 0; i < 3; i++) {
        Fx *f = fx_alloc(FX_PUFF);
        f->p = pg_v3_add(at, pg_v3(pg_rand_range(-size, size) * 0.3f, pg_rand_range(-size, size) * 0.2f, pg_rand_range(-size, size) * 0.3f));
        f->v = pg_v3(pg_rand_range(-14, 14), pg_rand_range(8, 26), pg_rand_range(-14, 14));
        f->max = f->life = pg_rand_range(0.7f, 1.1f);
        f->size = size * pg_rand_range(0.8f, 1.2f); f->c = c;
    }
}

void mw_fx_shards(PG_V3 at, int n, PG_Color c)
{
    for (int i = 0; i < n; i++) {
        Fx *f = fx_alloc(FX_SHARD);
        PG_V3 d = rand_dir();
        float sp = pg_rand_range(110, 280);
        f->p = at; f->v = pg_v3(d.x * sp, d.y * sp * 0.8f + 40, d.z * sp);
        f->max = f->life = pg_rand_range(0.9f, 1.4f);
        f->size = pg_rand_range(2.2f, 4.2f);
        f->tum = pg_rand_range(0, PG_TAU); f->spin = pg_rand_range(-14, 14); f->ph = pg_rand_range(0, PG_TAU);
        f->c = pg_color_lerp(c, pg_rgb(255, 255, 255), pg_rand_range(0.0f, 0.3f));
    }
}

void mw_fx_ring(PG_V3 at, float size, PG_Color c)
{
    Fx *f = fx_alloc(FX_RING);
    f->p = at; f->max = f->life = 0.55f; f->size = size; f->c = c;
}

/* ------------------------------------------------------------------ sounds: a queue for fanfares, rate limits for knocks */
typedef struct { int wait, kind, step; float vol; } Q;
static Q g_q[24];

static void snd_play(int kind, int step, float vol)
{
    if (vol > 0.8f) vol = 0.8f;
    switch (kind) {
    case 0: pg_sfx_chime(step, vol); break;
    case 1: pg_sfx_sparkle(vol); break;
    case 2: pg_sfx_thud(vol); break;
    default: { float f = pg_note_hz(step); pg_tone(PG_WAVE_BELL, f, f * 0.997f, 650.0f, vol); } break;
    }
}

void mwi_snd_after(int ticks, int kind, int step, float vol)
{
    if (ticks <= 0) { snd_play(kind, step, vol); return; }
    for (int i = 0; i < 24; i++)
        if (g_q[i].wait <= 0) { g_q[i].wait = ticks; g_q[i].kind = kind; g_q[i].step = step; g_q[i].vol = vol; return; }
}

static uint64_t g_last[8], g_win_t;
static int g_win_n;
static bool allow(int kind, int gap)
{
    uint64_t now = pg_ticks() + 1;
    if (now - g_last[kind] < (uint64_t)gap) return false;
    if (now - g_win_t > 20) { g_win_t = now; g_win_n = 0; }
    if (g_win_n >= 5) return false;
    g_win_n++; g_last[kind] = now;
    return true;
}
static float speed_vol(float speed)
{
    if (speed < 40.0f) return 0.0f;
    float k = (speed - 40.0f) / 460.0f;
    return 0.10f + 0.50f * (k > 1 ? 1.0f : k);
}

void mw_snd_knock_wood(float speed)
{
    float v = speed_vol(speed);
    if (v <= 0 || !allow(0, 4)) return;
    float f = 200.0f * pg_rand_range(0.9f, 1.15f);
    pg_tone(PG_WAVE_TRI, f * 1.7f, f, 80.0f, v * 0.8f);
    pg_tone(PG_WAVE_NOISE, 2400.0f, 600.0f, 30.0f, v * 0.35f);
}
void mw_snd_knock_tin(float speed)
{
    float v = speed_vol(speed);
    if (v <= 0 || !allow(1, 4)) return;
    float f = 760.0f * pg_rand_range(0.93f, 1.1f);
    pg_tone(PG_WAVE_BELL, f, f * 0.94f, 150.0f, v * 0.55f);
    pg_tone(PG_WAVE_NOISE, 3000.0f, 1400.0f, 35.0f, v * 0.25f);
}
void mw_snd_clink_glass(float speed)
{
    float v = speed_vol(speed);
    if (v <= 0 || !allow(2, 3)) return;
    float f = 1700.0f * pg_rand_range(0.9f, 1.12f);
    pg_tone(PG_WAVE_BELL, f, f * 0.99f, 230.0f, v * 0.42f);
    pg_tone(PG_WAVE_BELL, f * 1.46f, f * 1.45f, 150.0f, v * 0.2f);
}
void mw_snd_soft(float speed)
{
    float v = speed_vol(speed);
    if (v <= 0 || !allow(3, 4)) return;
    pg_tone(PG_WAVE_SINE, 150.0f, 80.0f, 110.0f, v * 0.9f);
    pg_tone(PG_WAVE_NOISE, 500.0f, 200.0f, 60.0f, v * 0.25f);
}

void mwi_snd_ball(float speed, int surface)
{
    if (surface == 2) mw_snd_soft(speed);
    else if (surface == 1) mw_snd_knock_wood(speed * 1.1f);
    else { if (speed > 90.0f) mw_snd_knock_wood(speed * 0.8f); else mw_snd_soft(speed); }
}

void mwi_snd_whoosh(void)
{
    if (allow(4, 6)) pg_sfx_whoosh(0.2f);
}

/* ------------------------------------------------------------------ update */
void mwi_fx_update(void)
{
    for (int i = 0; i < 24; i++)
        if (g_q[i].wait > 0 && --g_q[i].wait == 0) snd_play(g_q[i].kind, g_q[i].step, g_q[i].vol);
    const float dt = PG_DT;
    for (int i = 0; i < NFX; i++) {
        Fx *f = &g_fx[i];
        if (f->life <= 0) continue;
        f->life -= dt;
        switch (f->type) {
        case FX_CONFETTI:
            f->v.y += MW_GRAVITY * 0.20f * dt;
            if (f->v.y < -95.0f) f->v.y = -95.0f;
            f->v.x *= 1.0f - 1.7f * dt; f->v.z *= 1.0f - 1.7f * dt;
            f->ph += dt * 0.5f;
            f->p.x += sinf(f->tum * 0.8f) * 18.0f * dt;
            f->tum += f->spin * dt;
            f->p = pg_v3_add(f->p, pg_v3_scale(f->v, dt));
            if (f->p.y < 1.0f && f->p.z < -MW_COUNTER_D) { f->p.y = 1.0f; f->v = pg_v3(0, 0, 0); f->spin = 0; }
            break;
        case FX_STAR:
            f->v.y += MW_GRAVITY * 0.25f * dt;
            f->v = pg_v3_scale(f->v, 1.0f - 1.2f * dt);
            f->ang += f->spin * dt;
            f->p = pg_v3_add(f->p, pg_v3_scale(f->v, dt));
            break;
        case FX_SHARD:
            f->v.y += MW_GRAVITY * 0.7f * dt;
            f->tum += f->spin * dt;
            f->p = pg_v3_add(f->p, pg_v3_scale(f->v, dt));
            if (f->p.y < 1.0f && f->p.z < -MW_COUNTER_D) { f->p.y = 1.0f; f->v = pg_v3(0, 0, 0); f->spin = 0; }
            break;
        default:
            f->p = pg_v3_add(f->p, pg_v3_scale(f->v, dt));
            break;
        }
    }
}

/* ------------------------------------------------------------------ draw (booth space of the current offset) */
static void flat_quad(PG_V3 p, PG_V3 t1, PG_V3 t2, PG_Color c, PG_V3 n)
{
    PG_Vertex v[4];
    PG_V3 q[4] = { pg_v3_add(p, pg_v3_add(pg_v3_scale(t1, -1), pg_v3_scale(t2, -1))), pg_v3_add(p, pg_v3_add(t1, pg_v3_scale(t2, -1))),
                   pg_v3_add(p, pg_v3_add(t1, t2)), pg_v3_add(p, pg_v3_add(pg_v3_scale(t1, -1), t2)) };
    for (int i = 0; i < 4; i++) { PG_Vertex w = { q[i].x, q[i].y, q[i].z, n.x, n.y, n.z, 0.5f, 0.5f, c }; v[i] = w; }
    PG_Tex w = mwi_tex_flat();
    mw_tri(w, &v[0], &v[1], &v[2], PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    mw_tri(w, &v[0], &v[2], &v[3], PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
}

static void frame_of(float tum, float ph, PG_V3 *n, PG_V3 *t1, PG_V3 *t2)
{
    *n = pg_v3(sinf(tum) * cosf(ph), cosf(tum), sinf(tum) * sinf(ph));
    PG_V3 a = pg_v3_cross(*n, pg_v3(0, 0, 1));
    if (pg_v3_dot(a, a) < 1e-4f) a = pg_v3(1, 0, 0);
    *t1 = pg_v3_norm(a);
    *t2 = pg_v3_cross(*n, *t1);
}

void mwi_fx_draw(void)
{
    const PG_V3 L = { -0.42f, 0.62f, 0.66f };
    for (int i = 0; i < NFX; i++) {
        const Fx *f = &g_fx[i];
        if (f->life <= 0) continue;
        float k = f->life / f->max;                       /* 1 -> 0 */
        float fade = f->life < 0.4f ? f->life / 0.4f : 1.0f;
        switch (f->type) {
        case FX_CONFETTI: case FX_SHARD: {
            PG_V3 n, t1, t2;
            frame_of(f->tum, f->ph, &n, &t1, &t2);
            float sh = 0.55f + 0.45f * fabsf(pg_v3_dot(n, L));
            PG_Color c = pg_rgba((uint8_t)(f->c.r * sh), (uint8_t)(f->c.g * sh), (uint8_t)(f->c.b * sh), (uint8_t)(255 * fade));
            if (f->type == FX_CONFETTI) flat_quad(f->p, pg_v3_scale(t1, f->size), pg_v3_scale(t2, f->size * 0.55f), c, n);
            else {
                PG_Vertex v[3];
                PG_V3 q[3] = { pg_v3_add(f->p, pg_v3_scale(t1, f->size)), pg_v3_add(f->p, pg_v3_add(pg_v3_scale(t1, -f->size * 0.6f), pg_v3_scale(t2, f->size * 0.8f))), pg_v3_add(f->p, pg_v3_add(pg_v3_scale(t1, -f->size * 0.5f), pg_v3_scale(t2, -f->size * 0.7f))) };
                for (int j = 0; j < 3; j++) { PG_Vertex w = { q[j].x, q[j].y, q[j].z, n.x, n.y, n.z, 0.5f, 0.5f, c }; v[j] = w; }
                mw_tri(mwi_tex_flat(), &v[0], &v[1], &v[2], PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
            }
            break;
        }
        case FX_STAR: {
            float s = f->size * (0.4f + 0.6f * sqrtf(k)) * (f->life < 0.25f ? f->life / 0.25f : 1.0f);
            PG_Color c = f->c;
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), f->p, s, s, f->ang, c, PG3D_NOFOG);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), f->p, s * 2.4f, s * 2.4f, 0, pg_alpha(c, 0.55f * k + 0.1f), PG3D_ADDITIVE);
            break;
        }
        case FX_PUFF: {
            float s = f->size * (0.55f + 0.95f * (1.0f - k));
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), f->p, s, s, 0, pg_alpha(f->c, 0.55f * k), PG3D_NOFOG);
            break;
        }
        default: {
            float s = f->size * (0.25f + 0.85f * (1.0f - k));
            mw_sprite(mwi_tex_ring(), f->p, s, s, 0, pg_alpha(f->c, 0.9f * k), PG3D_ADDITIVE);
            break;
        }
        }
    }
}
