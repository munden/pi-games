/* fx.c - particles (sparks, tyre smoke, dust), skid marks and the speed sensation overlay (radial streaks).
 * Pools are fixed size; nothing is allocated per frame.  Continuous effects follow the player car's state; one-shot effects
 * are requested through br_fx_* by crash.c and others.
 */
#include "br.h"

#include <string.h>

#define MAXP   200
#define MAXSK  72
#define NSTREAK 64

enum { K_SPARK, K_SMOKE };
typedef struct { PG_V3 p, v; float life, max_life, size, grow, alpha; uint8_t kind, tint; } Part;
static Part parts[MAXP];
static int  tris_last;

typedef struct { PG_V3 a0, a1, b0, b1; float life; } Skid;      /* quad: left edge a0->a1, right edge b0->b1 */
static Skid skids[MAXSK];
static int  skid_head;
static PG_V3 last_w[2]; static int last_ok[2], skid_phase;

static struct { float ang, r, spd, w; } streak[NSTREAK];

static Part *spawn(void)
{
    for (int i = 0; i < MAXP; i++) if (parts[i].life <= 0) return &parts[i];
    return NULL;                               /* pool full: drop (never allocate) */
}

void br_fx_sparks(PG_V3 pos, PG_V3 dir, int n, float speed)
{
    for (int i = 0; i < n; i++) {
        Part *q = spawn(); if (!q) return;
        float sp = speed * (0.35f + 0.9f * pg_randf());
        PG_V3 rnd = pg_v3(pg_rand_range(-1, 1), pg_rand_range(0.2f, 1.4f), pg_rand_range(-1, 1));
        q->p = pos; q->v = pg_v3_add(pg_v3_scale(dir, sp), pg_v3_scale(rnd, speed * 0.25f));
        q->max_life = q->life = pg_rand_range(0.22f, 0.55f); q->size = pg_rand_range(0.28f, 0.55f); q->grow = 0; q->alpha = 1; q->kind = K_SPARK; q->tint = 0;
    }
}
void br_fx_smoke(PG_V3 pos, PG_V3 vel, float size, float life, float alpha)
{
    Part *q = spawn(); if (!q) return;
    q->p = pos; q->v = vel; q->max_life = q->life = life; q->size = size; q->grow = size * 2.2f; q->alpha = alpha; q->kind = K_SMOKE; q->tint = 0;
}
void br_fx_burst(PG_V3 pos, float size)
{
    for (int i = 0; i < 6; i++) {
        float a = PG_TAU * (float)i / 6.0f + pg_randf();
        br_fx_smoke(pos, pg_v3(cosf(a) * size * 2.2f, 0.6f, sinf(a) * size * 2.2f), size * 0.8f, 0.7f, 0.35f);
    }
}
int br_fx_tris(void) { return tris_last; }

int br_fx_init(void)
{
    memset(parts, 0, sizeof parts); memset(skids, 0, sizeof skids);
    skid_head = 0; last_ok[0] = last_ok[1] = 0;
    for (int i = 0; i < NSTREAK; i++) { streak[i].ang = pg_rand_range(0, PG_TAU); streak[i].r = pg_randf(); streak[i].spd = pg_rand_range(0.7f, 1.3f); streak[i].w = pg_rand_range(1.0f, 2.2f); }
    return 0;
}

static void skid_add(int wheel_idx, PG_V3 cur, const BR_Car *c, float alpha_life)
{
    if (!last_ok[wheel_idx]) { last_w[wheel_idx] = cur; last_ok[wheel_idx] = 1; return; }
    PG_V3 a = last_w[wheel_idx];
    PG_V3 d = pg_v3_sub(cur, a);
    float l = sqrtf(d.x * d.x + d.z * d.z);
    if (l < 0.3f || l > 8.0f) { last_w[wheel_idx] = cur; if (l > 8.0f) last_ok[wheel_idx] = 0; return; }
    PG_V3 side = pg_v3_scale(pg_v3_norm(pg_v3(-d.z, 0, d.x)), 0.15f);
    Skid *k = &skids[skid_head]; skid_head = (skid_head + 1) % MAXSK;
    float lift = 0.035f;
    k->a0 = pg_v3_add(a, pg_v3(-side.x, lift, -side.z)); k->a1 = pg_v3_add(cur, pg_v3(-side.x, lift, -side.z));
    k->b0 = pg_v3_add(a, pg_v3(side.x, lift, side.z)); k->b1 = pg_v3_add(cur, pg_v3(side.x, lift, side.z));
    k->life = alpha_life;
    last_w[wheel_idx] = cur;
    (void)c;
}

void br_fx_update(void)
{
    float dt = br_dt();
    BR_Car *p = br_player();
    /* particles */
    for (int i = 0; i < MAXP; i++) {
        Part *q = &parts[i];
        if (q->life <= 0) continue;
        q->life -= dt;
        if (q->kind == K_SPARK) q->v.y -= 22.0f * dt;
        else { float k = expf(-1.8f * dt); q->v = pg_v3_scale(q->v, k); q->size += q->grow * dt; }
        q->p = pg_v3_add(q->p, pg_v3_scale(q->v, dt));
    }
    for (int i = 0; i < MAXSK; i++) if (skids[i].life > 0) skids[i].life -= dt * 0.25f;

    /* tyre smoke and skid marks while sliding, dust on the verge, a puff when landing */
    int sliding = (p->flags & BR_CF_DRIFTING) && fabsf(p->slip) > 0.10f && fabsf(p->speed) > 14.0f && !(p->flags & BR_CF_AIRBORNE);
    skid_phase++;
    if (br_dev_log() >= 3 && (skid_phase % 30) == 0) { int n = 0; for (int i = 0; i < MAXP; i++) n += parts[i].life > 0; pg_log("fx: %d particles, sliding=%d slip=%.2f", n, sliding, p->slip); }
    if (sliding) {
        for (int w = 0; w < 2; w++) {
            PG_V3 wp; br_cars_wheel(p, 2 + w, &wp);
            if ((skid_phase & 1) == 0) {
                PG_V3 back = pg_v3(-sinf(p->heading), 0, cosf(p->heading));
                PG_V3 v = pg_v3_add(pg_v3_scale(back, 2.0f), pg_v3(pg_rand_range(-0.8f, 0.8f), pg_rand_range(0.8f, 1.8f), pg_rand_range(-0.8f, 0.8f)));
                br_fx_smoke(pg_v3(wp.x, wp.y + 0.3f, wp.z), v, 1.7f + 0.9f * pg_randf(), 1.0f + 0.5f * pg_randf(), 0.9f);
            }
            if ((skid_phase & 3) == 0) skid_add(w, wp, p, 1.0f);
        }
    } else { last_ok[0] = last_ok[1] = 0; }
    if ((p->flags & BR_CF_ON_VERGE) && fabsf(p->speed) > 12.0f && (skid_phase & 3) == 0) {
        PG_V3 wp; br_cars_wheel(p, 2 + (skid_phase >> 2 & 1), &wp);
        br_fx_smoke(pg_v3(wp.x, wp.y + 0.2f, wp.z), pg_v3(pg_rand_range(-1, 1), 1.5f, pg_rand_range(-1, 1)), 0.9f, 0.8f, 0.4f);
    }
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->kind == EV_LAND && e->a == BR_PLAYER && e->value > 4.0f) {
            for (int w = 0; w < 4; w++) { PG_V3 wp; br_cars_wheel(p, w, &wp); br_fx_burst(pg_v3(wp.x, wp.y + 0.15f, wp.z), 0.6f + e->value * 0.04f); }
        }
    }

    /* speed streaks: they only exist at speed, brighter and more numerous on boost */
    float v = br_view()->speed01, b = br_view()->boost01;
    float intensity = fmaxf((v - 0.50f) / 0.50f, 0.0f);
    intensity = fminf(1.0f, intensity) * 0.7f + 0.45f * b;
    for (int i = 0; i < NSTREAK; i++) {
        streak[i].r += dt * (0.55f + 1.6f * intensity) * streak[i].spd;
        if (streak[i].r > 1.0f) { streak[i].r -= 1.0f; streak[i].ang = pg_rand_range(0, PG_TAU); streak[i].spd = pg_rand_range(0.7f, 1.3f); }
    }
}

static PG_Color tintc(uint8_t k, float a) { (void)k; return pg_rgba(236, 232, 226, (uint8_t)(a * 255.0f)); }

void br_fx_render(SDL_Renderer *r, int phase)
{
    const BR_Tex *tx = br_tex();
    if (phase == BR_PH_SHADOW) {                    /* skid marks lie on the road (BG, after the world) */
        PG_Vertex va[4];
        static const float uv[4][2] = { { 0.5f, 0.5f }, { 0.5f, 0.5f }, { 0.5f, 0.5f }, { 0.5f, 0.5f } };
        for (int i = 0; i < MAXSK; i++) {
            const Skid *k = &skids[i];
            if (k->life <= 0) continue;
            float al = k->life > 1.0f ? 1.0f : k->life;
            PG_V3 pts[4] = { k->a0, k->a1, k->b1, k->b0 };
            for (int j = 0; j < 4; j++) { va[j] = (PG_Vertex){ pts[j].x, pts[j].y, pts[j].z, 0, 1, 0, uv[j][0], uv[j][1], pg_rgba(8, 8, 10, (uint8_t)(210.0f * al)) }; }
            pg3d_tri(pg3d_white(), &va[0], &va[1], &va[2], PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
            pg3d_tri(pg3d_white(), &va[0], &va[2], &va[3], PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
        }
    } else if (phase == BR_PH_FX) {
        int n = 0;
        for (int i = 0; i < MAXP; i++) {
            const Part *q = &parts[i];
            if (q->life <= 0) continue;
            float f = q->life / q->max_life;
            if (q->kind == K_SPARK) {
                PG_Color c = pg_rgba(255, (uint8_t)(170 + 80 * f), (uint8_t)(60 + 120 * f), (uint8_t)(255.0f * (0.4f + 0.6f * f)));
                pg3d_sprite(tx->flame, q->p, q->size, q->size, f * 5.0f, c, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
            } else {
                float a = q->alpha * f * (f < 0.85f ? 1.0f : (1.0f - f) / 0.15f);
                pg3d_sprite(tx->smoke, q->p, q->size, q->size, (float)i, tintc(q->tint, a), PG3D_UNLIT);
            }
            n += 2;
        }
        tris_last = n;
    } else if (phase == BR_PH_OVERLAY) {
        const BR_View *v = br_view();
        float intensity = fmaxf((v->speed01 - 0.50f) / 0.50f, 0.0f);
        intensity = fminf(1.0f, intensity) * 0.7f + 0.45f * v->boost01;
        if (intensity < 0.02f) return;
        float cx = PG_W * 0.5f, cy = PG_H * 0.46f;
        int count = (int)((float)NSTREAK * fminf(1.0f, 0.4f + intensity));
        float f0 = 0.85f - 0.27f * fminf(1.0f, v->boost01 * 1.2f);      /* streaks live in the outer 15% (outer 40% on boost) */
        for (int i = 0; i < count; i++) {
            float rr = streak[i].r;
            float R = 270.0f, r0 = R * (f0 + rr * (1.25f - f0)), len = (14.0f + 210.0f * intensity) * (0.3f + rr);
            float ca = cosf(streak[i].ang), sa = sinf(streak[i].ang);
            float x0 = cx + ca * r0 * 1.78f, y0 = cy + sa * r0, x1 = cx + ca * (r0 + len) * 1.78f, y1 = cy + sa * (r0 + len);
            float al = intensity * 0.80f * (rr < 0.15f ? rr / 0.15f : 1.0f) * (rr > 0.9f ? (1.0f - rr) / 0.1f : 1.0f);
            PG_Color c = v->boost01 > 0.3f ? pg_rgba(190, 220, 255, (uint8_t)(al * 255.0f)) : pg_rgba(255, 244, 228, (uint8_t)(al * 255.0f));
            pg_line(r, x0, y0, x1, y1, streak[i].w * (0.6f + rr), c);
        }
    }
}

void br_fx_shutdown(void) {}
