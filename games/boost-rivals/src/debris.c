/* debris.c - the parts that fly off wrecks (T4): bonnet, boot lid, bumpers, doors, wheels and dark chunks.  Each piece is a small rigid
 * body (crash_body.c) that bounces on the road, slides, rolls and comes to rest; at most DEBRIS_MAX at once, the oldest is recycled.
 * Pieces lie on the road for a few seconds (they are obstacles for the eye), then fade out.  Three shared meshes, no per-frame allocation.
 */
#include "crash_priv.h"

#include <string.h>
#include <math.h>

#define DEBRIS_MAX   40
#define FADE_TIME    1.0f
#define REST_LIFE    3.5f           /* seconds a piece lies still before it fades */
#define MAX_LIFE     11.0f

typedef struct {
    int    active, kind, car;
    RBody  b;
    PG_V3  size;                    /* half extents for box pieces (draw scale), x = 0 for wheels */
    float  age, rest, fade;
    int    drawn;
    int    has_pan;                 /* 1: draw the car's own panel (br_cars_panel) instead of a stand-in box */
    BR_Panel pan;
} Piece;

static Piece pc[DEBRIS_MAX];
static PG_Mesh *m_panel, *m_dark, *m_wheel;
static int tris_last;

/* texture windows on the car sheet (see paint.c: body column on the roof strip, rubber and tread in the spare column) */
static const float PANEL_UV[4] = { 48.6f / 128.0f, 10.0f / 64.0f, 49.4f / 128.0f, 50.0f / 64.0f };
static const float DARK_UV[4]  = { 114.0f / 128.0f, 36.0f / 64.0f, 125.0f / 128.0f, 58.0f / 64.0f };
static const float TREAD_UV[4] = { 114.0f / 128.0f, 18.0f / 64.0f, 126.0f / 128.0f, 30.0f / 64.0f };

static void remap(PG_Mesh *m, const float uv[4])
{
    for (int i = 0; i < m->nv; i++) {
        m->v[i].u = uv[0] + m->v[i].u * (uv[2] - uv[0]);
        m->v[i].v = uv[1] + m->v[i].v * (uv[3] - uv[1]);
    }
}

int br_debris_init(void)
{
    memset(pc, 0, sizeof pc);
    m_panel = pg_mesh_bevel_box(1.0f, 1.0f, 1.0f, 0.18f);
    m_dark = pg_mesh_bevel_box(1.0f, 1.0f, 1.0f, 0.22f);
    m_wheel = pg_mesh_cylinder(0.34f, 0.13f, 8);
    if (!m_panel || !m_dark || !m_wheel) pg_fatal("boost-rivals: debris meshes");
    remap(m_panel, PANEL_UV); remap(m_dark, DARK_UV); remap(m_wheel, TREAD_UV);
    tris_last = 0;
    return 0;
}
void br_debris_shutdown(void)
{
    pg_mesh_free(m_panel); pg_mesh_free(m_dark); pg_mesh_free(m_wheel);
    m_panel = m_dark = m_wheel = NULL;
}

int br_debris_count(void) { int n = 0; for (int i = 0; i < DEBRIS_MAX; i++) n += pc[i].active; return n; }
int br_debris_tris(void) { return tris_last; }
void br_debris_clear(void) { memset(pc, 0, sizeof pc); }

static Piece *slot(void)
{
    int best = 0; float worst = -1e9f;
    for (int i = 0; i < DEBRIS_MAX; i++) {
        if (!pc[i].active) return &pc[i];
        float score = pc[i].age + (pc[i].kind == DB_CHUNK ? 6.0f : 0.0f) + pc[i].rest * 2.0f;     /* recycle old, resting, small pieces first */
        if (score > worst) { worst = score; best = i; }
    }
    return &pc[best];
}

void br_debris_spawn(int kind, int car, PG_V3 pos, PG_V3 vel, PG_V3 spin, const Mat3 *rot, float scale, int model, int paint, int part)
{
    Piece *q = slot();
    memset(q, 0, sizeof *q);
    q->active = 1; q->kind = kind; q->car = car;
    PG_V3 h;
    BR_Panel pan; int real = part >= 0 && br_cars_panel(model, paint, part, &pan) && pan.mesh && pan.mesh->nv > 0;
    float wr = 0.34f, ww = 0.13f;
    if (real) {                                                     /* the drawn car's own bonnet / door / wheel: size the body from its mesh */
        PG_V3 lo = pg_v3(1e9f, 1e9f, 1e9f), hi = pg_v3(-1e9f, -1e9f, -1e9f);
        for (int i = 0; i < pan.mesh->nv; i++) {
            const PG_Vertex *v = &pan.mesh->v[i];
            lo = pg_v3(fminf(lo.x, v->x), fminf(lo.y, v->y), fminf(lo.z, v->z));
            hi = pg_v3(fmaxf(hi.x, v->x), fmaxf(hi.y, v->y), fmaxf(hi.z, v->z));
        }
        h = pg_v3(fmaxf(0.5f * (hi.x - lo.x), 0.03f), fmaxf(0.5f * (hi.y - lo.y), 0.03f), fmaxf(0.5f * (hi.z - lo.z), 0.03f));
        wr = fmaxf(h.y, h.z); ww = h.x;
        q->has_pan = 1; q->pan = pan;
    }
    switch (kind) {
    case DB_BONNET:   h = pg_v3(0.80f, 0.045f, 0.58f); break;
    case DB_BOOT:     h = pg_v3(0.72f, 0.045f, 0.42f); break;
    case DB_BUMPER_F: h = pg_v3(0.88f, 0.11f, 0.14f); break;
    case DB_BUMPER_R: h = pg_v3(0.84f, 0.11f, 0.14f); break;
    case DB_DOOR_L: case DB_DOOR_R: h = pg_v3(0.045f, 0.30f, 0.52f); break;
    case DB_WHEEL: h = pg_v3(0, 0, 0); break;
    default: h = pg_v3(0.09f, 0.09f, 0.09f); break;
    }
    if (real && kind != DB_WHEEL) { h = pg_v3_scale(h, 1.0f); }
    else h = pg_v3_scale(h, scale);
    q->size = h;
    float mass = 1.0f;
    if (kind == DB_WHEEL) rb_prism(&q->b, wr * (real ? 1.0f : scale), ww * (real ? 1.0f : scale), 8, mass);
    else rb_box(&q->b, h, mass);
    q->b.p = pos; q->b.v = vel; q->b.w = spin;
    if (rot) q->b.R = *rot;
    q->b.s_hint = -1.0f;
    q->b.e_g = kind == DB_CHUNK ? 0.45f : 0.30f;
    q->b.mu_g = kind == DB_WHEEL ? 0.20f : 0.55f;
    q->fade = 1.0f;
}

void br_debris_burst(int car, PG_V3 at, PG_V3 vel, int chunks, float speed)
{
    for (int i = 0; i < chunks; i++) {
        PG_V3 dir = pg_v3(pg_rand_range(-1, 1), pg_rand_range(0.2f, 1.3f), pg_rand_range(-1, 1));
        PG_V3 v = pg_v3_add(pg_v3_scale(vel, 0.6f), pg_v3_scale(dir, speed * pg_rand_range(0.3f, 1.0f)));
        PG_V3 sp = pg_v3(pg_rand_range(-14, 14), pg_rand_range(-14, 14), pg_rand_range(-14, 14));
        Mat3 r = m3_axis_angle(pg_v3(pg_rand_range(-1, 1), pg_rand_range(-1, 1), pg_rand_range(-1, 1)), pg_rand_range(0, 6.28f));
        br_debris_spawn(DB_CHUNK, car, at, v, sp, &r, pg_rand_range(0.55f, 1.5f), 0, 0, -1);
    }
}

void br_debris_update(void)
{
    if (br_game()->mode != BR_MODE_DRIVE) return;
    float dt = br_dt();
    const PG_V3 cam = br_view()->eye;
    for (int i = 0; i < DEBRIS_MAX; i++) {
        Piece *q = &pc[i];
        if (!q->active) continue;
        q->age += dt;
        float dx = q->b.p.x - cam.x, dz = q->b.p.z - cam.z;
        if (dx * dx + dz * dz > 320.0f * 320.0f && q->age > 1.0f) { q->active = 0; continue; }   /* left far behind */
        if (!(q->b.state & RB_ASLEEP) || q->rest < 0.01f) rb_step(&q->b, dt);
        if (q->b.state & RB_SPLASH) { q->active = 0; continue; }
        if (q->b.state & RB_ASLEEP) q->rest += dt; else q->rest = 0;
        if (q->rest > REST_LIFE || q->age > MAX_LIFE) {
            q->fade -= dt / FADE_TIME;
            if (q->fade <= 0) q->active = 0;
        }
        if (q->b.p.y < BR_SEA_Y - 20.0f) q->active = 0;
    }
}

void br_debris_render(SDL_Renderer *r, int phase)
{
    (void)r;
    if (phase != BR_PH_OBJECTS) return;
    const BR_Tex *tx = br_tex();
    const PG_V3 cam = br_view()->eye;
    int n = 0;
    for (int i = 0; i < DEBRIS_MAX; i++) {
        const Piece *q = &pc[i];
        if (!q->active) continue;
        float dx = q->b.p.x - cam.x, dz = q->b.p.z - cam.z;
        if (dx * dx + dz * dz > 260.0f * 260.0f) continue;
        PG_M4 m = m3_to_m4(&q->b.R, q->b.p);
        PG_Color tint = pg_rgba(255, 255, 255, (uint8_t)(255.0f * (q->fade < 0 ? 0 : q->fade)));
        if (q->has_pan) {                                           /* the panel's mesh is centred on its own centroid: the body is too */
            pg3d_mesh(q->pan.mesh, q->pan.tex, &m, tint, 0);
            n += q->pan.tris;
        } else if (q->kind == DB_WHEEL) {
            m = pg_m4_mul(m, pg_m4_rot_z(PG_PI * 0.5f));
            float sc = q->b.half.y / 0.34f;
            if (sc != 1.0f) m = pg_m4_mul(m, pg_m4_scale(sc, sc, sc));
            pg3d_mesh(m_wheel, tx->car, &m, tint, 0);
            n += m_wheel->ni / 3;
        } else {
            m = pg_m4_mul(m, pg_m4_scale(q->size.x, q->size.y, q->size.z));
            PG_Mesh *mesh = (q->kind == DB_BUMPER_F || q->kind == DB_BUMPER_R || q->kind == DB_CHUNK) ? m_dark : m_panel;
            pg3d_mesh(mesh, tx->car, &m, tint, 0);
            n += mesh->ni / 3;
        }
    }
    tris_last = n;
}
