/* cars.c - vehicle meshes and drawing.  One original design for now: the "Wedge" coupe, ~240 triangles:
 * a lofted body (9 sections x 8 points, smooth normals, painted strips), a rear wing and four 8-sided wheels that spin and steer.
 * Local space: x right, y up (0 = road), -z forward.  Length 4.4 m, width 1.95 m, wheelbase 2.7 m.
 */
#include "br.h"

#include <stdlib.h>

#define NSEC 9
#define NPT  8

typedef struct { float z, w0, y0, w1, y1, w2, y2, w3, y3; } Sec;
static const Sec SECS[NSEC] = {
    { -2.20f, 0.55f, 0.24f, 0.58f, 0.32f, 0.55f, 0.36f, 0.40f, 0.38f },
    { -1.95f, 0.86f, 0.20f, 0.92f, 0.46f, 0.86f, 0.55f, 0.56f, 0.58f },
    { -1.35f, 0.95f, 0.20f, 0.98f, 0.56f, 0.90f, 0.66f, 0.62f, 0.72f },
    { -0.55f, 0.97f, 0.20f, 0.99f, 0.63f, 0.90f, 0.75f, 0.66f, 0.81f },
    {  0.05f, 0.96f, 0.22f, 0.99f, 0.66f, 0.84f, 1.02f, 0.52f, 1.16f },
    {  0.90f, 0.96f, 0.22f, 0.99f, 0.69f, 0.86f, 1.00f, 0.56f, 1.12f },
    {  1.45f, 0.97f, 0.22f, 0.99f, 0.73f, 0.90f, 0.81f, 0.68f, 0.86f },
    {  2.00f, 0.93f, 0.26f, 0.96f, 0.79f, 0.88f, 0.87f, 0.66f, 0.91f },
    {  2.20f, 0.80f, 0.30f, 0.86f, 0.79f, 0.80f, 0.83f, 0.60f, 0.85f } };

static PG_Mesh *m_body, *m_wing, *m_wheel_l, *m_wheel_r;
static int tris_car;

static PG_V3 sec_pt(const Sec *s, int i)
{
    switch (i) {
        case 0: return pg_v3(-s->w0, s->y0, s->z);
        case 1: return pg_v3(-s->w1, s->y1, s->z);
        case 2: return pg_v3(-s->w2, s->y2, s->z);
        case 3: return pg_v3(-s->w3, s->y3, s->z);
        case 4: return pg_v3( s->w3, s->y3, s->z);
        case 5: return pg_v3( s->w2, s->y2, s->z);
        case 6: return pg_v3( s->w1, s->y1, s->z);
        default: return pg_v3( s->w0, s->y0, s->z);
    }
}

static void tri_oriented(BR_MB *mb, int a, int b, int c, const PG_Vertex *v)
{
    PG_V3 pa = pg_v3(v[a].x, v[a].y, v[a].z), pb = pg_v3(v[b].x, v[b].y, v[b].z), pc = pg_v3(v[c].x, v[c].y, v[c].z);
    PG_V3 g = pg_v3_cross(pg_v3_sub(pb, pa), pg_v3_sub(pc, pa));
    PG_V3 n = pg_v3(v[a].nx + v[b].nx + v[c].nx, v[a].ny + v[b].ny + v[c].ny, v[a].nz + v[b].nz + v[c].nz);
    if (pg_v3_dot(g, g) < 1e-12f) return;
    if (pg_v3_dot(g, n) < 0) br_mb_index(mb, a, c, b); else br_mb_index(mb, a, b, c);
}

static PG_Mesh *build_body(void)
{
    BR_MB *mb = br_mb_new();
    /* vertices per section and strip boundary; strip i uses texture columns [i*16, i*16+16) of the 128 px sheet */
    PG_V3 P[NSEC][NPT];
    for (int j = 0; j < NSEC; j++) for (int i = 0; i < NPT; i++) P[j][i] = sec_pt(&SECS[j], i);
    PG_V3 N[NSEC][NPT];
    for (int j = 0; j < NSEC; j++)
        for (int i = 0; i < NPT; i++) {
            PG_V3 along = pg_v3_sub(P[j < NSEC - 1 ? j + 1 : j][i], P[j > 0 ? j - 1 : j][i]);
            PG_V3 ring = pg_v3_sub(P[j][i < NPT - 1 ? i + 1 : i], P[j][i > 0 ? i - 1 : i]);
            PG_V3 n = pg_v3_norm(pg_v3_cross(ring, along));
            if (n.y < 0 && i >= 2 && i <= 5) n = pg_v3_scale(n, -1.0f);
            N[j][i] = n;
        }
    /* orient: make the outward direction explicit per point (flank points face sideways, roof points up) */
    for (int j = 0; j < NSEC; j++)
        for (int i = 0; i < NPT; i++) {
            PG_V3 out = pg_v3(i < 4 ? -1.0f : 1.0f, i == 3 || i == 4 ? 1.5f : i == 2 || i == 5 ? 0.6f : 0.1f, 0);
            if (pg_v3_dot(N[j][i], out) < 0) N[j][i] = pg_v3_scale(N[j][i], -1.0f);
        }
    for (int j = 0; j + 1 < NSEC; j++)
        for (int i = 0; i + 1 < NPT; i++) {
            float u0 = ((float)(i * 16) + 0.5f) / 128.0f, u1 = ((float)(i * 16 + 16) - 0.5f) / 128.0f;
            float v0 = (SECS[j].z + 2.2f) / 4.4f, v1 = (SECS[j + 1].z + 2.2f) / 4.4f;
            v0 = (v0 * 63.0f + 0.5f) / 64.0f; v1 = (v1 * 63.0f + 0.5f) / 64.0f;
            int a = br_mb_vertex(mb, P[j][i], N[j][i], u0, v0, pg_rgb(255, 255, 255));
            int b = br_mb_vertex(mb, P[j][i + 1], N[j][i + 1], u1, v0, pg_rgb(255, 255, 255));
            int c = br_mb_vertex(mb, P[j + 1][i + 1], N[j + 1][i + 1], u1, v1, pg_rgb(255, 255, 255));
            int d = br_mb_vertex(mb, P[j + 1][i], N[j + 1][i], u0, v1, pg_rgb(255, 255, 255));
            /* fetch the vertices back for orientation tests */
            const PG_Vertex *vd = br_mb_data(mb);
            tri_oriented(mb, a, b, c, vd);
            tri_oriented(mb, a, c, d, vd);
        }
    /* nose and tail caps (flat) */
    PG_V3 hf = pg_v3(0, 0, -1), hb = pg_v3(0, 0, 1);
    for (int cap = 0; cap < 2; cap++) {
        int j = cap ? NSEC - 1 : 0;
        PG_V3 cen = pg_v3(0, 0.5f * (SECS[j].y0 + SECS[j].y3), SECS[j].z);
        for (int i = 0; i + 1 < NPT; i++) {
            float vv = cap ? 0.60f : 0.44f;                 /* tail: body red above the lamp band; nose: body red */
            float uv[6] = { 0.03f, vv, 0.03f, vv, 0.03f, vv };
            br_mb_tri(mb, cen, P[j][i], P[j][i + 1], uv, pg_rgb(235, 235, 240), cap ? &hb : &hf, 0);
        }
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

static PG_Mesh *build_wing(void)
{
    BR_MB *mb = br_mb_new();
    BR_UV dark = { 0.0f, 0.0f, 0.001f, 0.001f };
    dark.u0 = 113.0f / 128.0f; dark.u1 = 126.0f / 128.0f; dark.v0 = 34.0f / 64.0f; dark.v1 = 60.0f / 64.0f;     /* dark rubber/plastic in the spare column */
    PG_V3 x = pg_v3(1, 0, 0), y = pg_v3(0, 1, 0), z = pg_v3(0, 0, 1);
    br_mb_box(mb, pg_v3(0, 1.08f, 2.12f), x, y, z, 0.88f, 0.035f, 0.17f, dark, pg_rgb(235, 235, 240), 0);
    for (int sd = -1; sd <= 1; sd += 2) {
        PG_V3 p[4] = { pg_v3(sd * 0.52f, 0.78f, 2.08f), pg_v3(sd * 0.52f, 0.78f, 2.16f), pg_v3(sd * 0.52f, 1.06f, 2.16f), pg_v3(sd * 0.52f, 1.06f, 2.08f) };
        PG_V3 hint = pg_v3((float)sd, 0, 0);
        br_mb_quad_uv(mb, p, dark, NULL, &hint, 1);
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

static PG_Mesh *build_wheel(int side)       /* axis = x, outer cap on side (-1 left, +1 right) */
{
    BR_MB *mb = br_mb_new();
    const float R = 0.34f, hw = 0.13f;
    const int n = 8;
    float tu0 = 113.0f / 128.0f, tu1 = 127.0f / 128.0f, tv0 = 17.0f / 64.0f, tv1 = 31.0f / 64.0f;
    for (int i = 0; i < n; i++) {
        float a0 = PG_TAU * (float)i / (float)n, a1 = PG_TAU * (float)(i + 1) / (float)n, am = 0.5f * (a0 + a1);
        PG_V3 p[4] = { pg_v3(-hw, cosf(a0) * R, sinf(a0) * R), pg_v3(hw, cosf(a0) * R, sinf(a0) * R), pg_v3(hw, cosf(a1) * R, sinf(a1) * R), pg_v3(-hw, cosf(a1) * R, sinf(a1) * R) };
        PG_V3 hint = pg_v3(0, cosf(am), sinf(am));
        float uv[8] = { tu0, tv1, tu1, tv1, tu1, tv0, tu0, tv0 };
        br_mb_quad(mb, p, uv, NULL, &hint, 0);
        float xo = side * hw;
        float cx = (112.0f + 8.0f) / 128.0f, cy = 8.0f / 64.0f, rx = 7.5f / 128.0f, ry = 7.5f / 64.0f;
        float t[6] = { cx, cy, cx + cosf(a0) * rx, cy + sinf(a0) * ry, cx + cosf(a1) * rx, cy + sinf(a1) * ry };
        PG_V3 nrm = pg_v3((float)side, 0, 0);
        br_mb_tri(mb, pg_v3(xo, 0, 0), pg_v3(xo, cosf(a0) * R, sinf(a0) * R), pg_v3(xo, cosf(a1) * R, sinf(a1) * R), t, pg_rgb(255, 255, 255), &nrm, 0);
    }
    PG_Mesh *m = br_mb_finish(mb, pg_v3(0, 0, 0), 0);
    br_mb_free(mb);
    return m;
}

int br_cars_init(void)
{
    m_body = build_body();
    m_wing = build_wing();
    m_wheel_l = build_wheel(-1);
    m_wheel_r = build_wheel(1);
    tris_car = m_body->ni / 3 + m_wing->ni / 3 + 2 * (m_wheel_l->ni / 3) + 2 * (m_wheel_r->ni / 3);
    pg_log("cars: player model %d triangles", tris_car);
    return 0;
}
void br_cars_update(void) {}
int br_cars_tris(void) { return tris_car; }

PG_V3 br_cars_point(const BR_Car *c, float lx, float ly, float lz)
{
    PG_M4 m;
    br_car_matrix(c, &m);
    return pg_m4_apply(&m, pg_v3(lx, ly, lz));
}
void br_cars_exhaust(const BR_Car *c, PG_V3 out[2]) { out[0] = br_cars_point(c, -0.45f, 0.38f, 2.25f); out[1] = br_cars_point(c, 0.45f, 0.38f, 2.25f); }
void br_cars_wheel(const BR_Car *c, int wheel, PG_V3 *pos)
{
    static const float wx[4] = { -0.86f, 0.86f, -0.88f, 0.88f }, wz[4] = { -1.35f, -1.35f, 1.35f, 1.35f };
    *pos = br_cars_point(c, wx[wheel & 3], 0.0f, wz[wheel & 3]);
}

void br_cars_draw(const BR_Car *c)
{
    if (c->role == BR_ROLE_NONE) return;
    const BR_Tex *tx = br_tex();
    PG_Color white = pg_rgb(255, 255, 255);
    PG_M4 m;
    br_car_matrix(c, &m);
    pg3d_mesh(m_body, tx->car, &m, white, 0);
    pg3d_mesh(m_wing, tx->car, &m, white, 0);
    static const float wx[4] = { -0.86f, 0.86f, -0.88f, 0.88f }, wz[4] = { -1.35f, -1.35f, 1.35f, 1.35f };
    for (int w = 0; w < 4; w++) {
        float steer = w < 2 ? c->steer_vis : 0.0f;
        PG_M4 wm = pg_m4_mul(m, pg_m4_mul(pg_m4_translate(wx[w], 0.34f, wz[w]), pg_m4_mul(pg_m4_rot_y(-steer), pg_m4_rot_x(-c->wheel_rot))));
        pg3d_mesh((w & 1) ? m_wheel_r : m_wheel_l, tx->car, &wm, white, 0);
    }
    /* lights: tail lamps glow brighter on the brakes, headlights a little warm */
    float br = (c->flags & BR_CF_BRAKING) ? 1.0f : 0.35f;
    for (int s = -1; s <= 1; s += 2) {
        PG_V3 t = br_cars_point(c, s * 0.62f, 0.78f, 2.2f);
        pg3d_sprite(tx->flame, t, 0.9f, 0.9f, 0, pg_rgba(255, 30, 25, (uint8_t)(255.0f * br)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        PG_V3 h = br_cars_point(c, s * 0.62f, 0.5f, -2.0f);
        pg3d_sprite(tx->flame, h, 0.6f, 0.6f, 0, pg_rgba(255, 244, 210, 110), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
    }
    /* boost flames out of both exhausts, flickering fast but small (no large flashing) */
    if (c->boost_fx > 0.02f) {
        PG_V3 ex[2];
        br_cars_exhaust(c, ex);
        PG_M4 mm = m;
        PG_V3 back = pg_v3(mm.m[8], mm.m[9], mm.m[10]);           /* local +z axis in the world = backwards */
        float t = pg_time();
        for (int e = 0; e < 2; e++)
            for (int k = 0; k < 5; k++) {
                float f = (float)k / 4.0f;
                float flick = 0.85f + 0.15f * sinf(t * 70.0f + (float)(k * 2 + e) * 1.7f);
                float len = (0.45f + 2.8f * c->boost_fx) * f * flick;
                PG_V3 p = pg_v3_add(ex[e], pg_v3_scale(back, len));
                float sz = (0.55f - 0.32f * f) * (0.6f + 0.6f * c->boost_fx) * flick;
                PG_Color col = k < 2 ? pg_rgba(255, 245, 215, 230) : k < 4 ? pg_rgba(255, 150, 40, 200) : pg_rgba(255, 70, 20, 150);
                col.a = (uint8_t)(col.a * c->boost_fx);
                pg3d_sprite(tx->flame, p, sz * 1.6f, sz * 1.6f, 0, col, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
            }
    }
}

void br_cars_shadow(const BR_Car *c)
{
    if (c->role == BR_ROLE_NONE) return;
    float fy = c->pos.y + 0.03f;
    float sy = sinf(c->yaw), cy = cosf(c->yaw);
    float air = c->air_time > 0 ? 1.0f : 0.0f;
    float a = 0.60f - 0.25f * air;
    for (int k = -1; k <= 1; k += 2) {
        float off = 1.15f * (float)k;
        pg3d_blob_shadow(c->pos.x + sy * off, fy, c->pos.z - cy * off, 1.55f, a);
    }
    pg3d_blob_shadow(c->pos.x, fy, c->pos.z, 1.7f, a * 0.8f);
}

void br_cars_render(SDL_Renderer *r, int phase)
{
    (void)r;
    BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_CARS; i++) {
        if (cs[i].role == BR_ROLE_NONE) continue;
        if (phase == BR_PH_SHADOW) br_cars_shadow(&cs[i]);
        else if (phase == BR_PH_OBJECTS) br_cars_draw(&cs[i]);
    }
}

void br_cars_shutdown(void)
{
    pg_mesh_free(m_body); pg_mesh_free(m_wing); pg_mesh_free(m_wheel_l); pg_mesh_free(m_wheel_r);
    m_body = m_wing = m_wheel_l = m_wheel_r = NULL;
}
