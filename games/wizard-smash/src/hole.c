/* hole.c - a "Gargantua" style black hole built from what pg3d has: no shaders, no screen distortion.
 *  - event horizon: a perfectly black unlit sphere
 *  - photon ring: a thin bright ring hugging the horizon
 *  - accretion disc: a flat annulus seen at a shallow angle, three concentric rings with a painted streaky texture
 *    (white-yellow inner edge -> orange -> deep red rim), each rotating at its own speed (inner faster), with the
 *    side moving toward the viewer brighter and bluer (Doppler beaming)
 *  - lensing: the far side of the disc is bent over the top and under the bottom of the horizon; drawn as a
 *    camera-facing arc of the same colours, bright above, fainter below, so the silhouette reads from any angle
 *  - ring-shaped glow (empty over the horizon, so the sphere stays black) and a faint dark halo behind everything.
 * Triangles go through the depth-sorted pass, so the near half of the disc passes in front of the sphere and the far
 * half is hidden behind it. */
#include "ws.h"

static const Tex *TT;
static PG_Mesh *m_sph;
#define DISC_FLAGS (PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG)

void hole_init(const Tex *t) { TT = t; m_sph = pg_mesh_sphere(1, 14, 10); }
void hole_shutdown(void) { pg_mesh_free(m_sph); m_sph = NULL; }

/* disc frame from the camera: the disc normal is tilted ~12 degrees off the view axis, so the disc is a thin ellipse
 * whose far half sits above the horizon and near half in front of it, wherever the hole is */
void hole_frame(PG_V3 eye, PG_V3 fwd, PG_V3 right, PG_V3 up, PG_V3 p, PG_V3 *X, PG_V3 *N, PG_V3 *W, PG_V3 *U, PG_V3 *F)
{
    (void)fwd; (void)right;
    const float a = 0.17f, ca = 0.98547f;
    PG_V3 d = pg_v3_norm(pg_v3_sub(p, eye));                    /* the actual line of sight to the hole (the view is wide) */
    PG_V3 r = pg_v3_norm(pg_v3_cross(d, up));
    PG_V3 u = pg_v3_cross(r, d);
    *X = r; *U = u; *F = d;
    *N = pg_v3_sub(pg_v3_scale(u, ca), pg_v3_scale(d, a));
    *W = pg_v3_add(pg_v3_scale(u, a), pg_v3_scale(d, ca));
}

static inline PG_V3 at(const HoleView *h, float r, float th)
{
    return pg_v3_add(h->p, pg_v3_add(pg_v3_scale(h->X, cosf(th) * r), pg_v3_scale(h->W, sinf(th) * r)));
}
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

/* Doppler: theta = pi is the left (approaching) side */
static inline float dop(float th) { return 0.5f - 0.5f * cosf(th); }      /* 0 on the right ... 1 on the left */
static inline PG_Color dopcol(float th, float bright, uint8_t a)
{
    float d = dop(th), k = clampf(bright * (0.5f + 0.5f * d), 0, 1);
    return pg_rgba((uint8_t)(255 * k), (uint8_t)(255 * k * (0.80f + 0.20f * d)), (uint8_t)(255 * k * (0.62f + 0.38f * d)), a);
}

static void vtx(PG_Vertex *o, PG_V3 p, float u, float v, PG_Color c) { *o = (PG_Vertex){ p.x, p.y, p.z, 0, 1, 0, u, v, c }; }

static void disc_quad(const HoleView *h, PG_Tex tex, float r0, float r1, float ta, float tb, float ua, float ub, float v0, float v1, float bright)
{
    PG_Vertex a, b, c, d;
    vtx(&a, at(h, r0, ta), ua, v0, dopcol(ta, bright, 255)); vtx(&b, at(h, r0, tb), ub, v0, dopcol(tb, bright, 255));
    vtx(&c, at(h, r1, tb), ub, v1, dopcol(tb, bright, 255)); vtx(&d, at(h, r1, ta), ua, v1, dopcol(ta, bright, 255));
    pg3d_tri(tex, &a, &b, &c, DISC_FLAGS); pg3d_tri(tex, &a, &c, &d, DISC_FLAGS);
}

static void disc_ring(const HoleView *h, float r0, float r1, float v0, float v1, float scroll, int nseg, float bright)
{
    float du = 1.0f / (float)nseg;
    for (int j = 0; j < nseg; j++) {
        float ta = (float)j * du * PG_TAU, tb = (float)(j + 1) * du * PG_TAU;
        float ua = (float)j * du + scroll; ua -= floorf(ua);
        float ub = ua + du;
        if (ub <= 1.0f) disc_quad(h, TT->disc, r0, r1, ta, tb, ua, ub, v0, v1, bright);
        else {
            float f = (1.0f - ua) / du, tm = ta + (tb - ta) * f;
            disc_quad(h, TT->disc, r0, r1, ta, tm, ua, 1.0f, v0, v1, bright);
            disc_quad(h, TT->disc, r0, r1, tm, tb, 0.0f, ub - 1.0f, v0, v1, bright);
        }
    }
}

/* camera-facing strip in the X/U plane: radius per angle given by the profile */
static inline PG_V3 at_screen(const HoleView *h, PG_V3 c, float r, float ph)
{
    return pg_v3_add(c, pg_v3_add(pg_v3_scale(h->X, cosf(ph) * r), pg_v3_scale(h->U, sinf(ph) * r)));
}

void hole_draw(const HoleView *h)
{
    const float rh = h->rh, t = h->t;
    PG_Tex white = pg3d_white();
    float grow = clampf(t * 2.2f, 0, 1);

    /* faint dark halo far behind everything of the hole: reads as the lensed sky darkening */
    pg3d_sprite(pg3d_builtin(PG3D_TEX_SHADOW), pg_v3_add(h->p, pg_v3_scale(h->F, rh * 5.0f)), rh * 11.0f, rh * 11.0f, 0, pg_rgba(0, 0, 0, (uint8_t)(120 * grow)), PG3D_NOFOG);

    /* event horizon: black, unlit, no texture highlights */
    PG_M4 m = pg_m4_mul(pg_m4_translate(h->p.x, h->p.y, h->p.z), pg_m4_scale(rh, rh, rh));
    pg3d_mesh(m_sph, white, &m, pg_rgb(0, 0, 0), PG3D_UNLIT | PG3D_NOFOG);

    /* accretion disc: three rings, inner fastest (rev/s), Doppler baked into the vertex colours */
    float br = 0.55f + 0.45f * grow;
    disc_ring(h, rh * 1.22f, rh * 1.95f, 0.00f, 0.34f, t * 0.62f, 48, br);
    disc_ring(h, rh * 1.95f, rh * 2.85f, 0.34f, 0.68f, t * 0.34f, 48, br);
    disc_ring(h, rh * 2.85f, rh * 3.70f, 0.68f, 1.00f, t * 0.17f, 48, br);

    /* lensed far side: an arch over the top, a thinner one underneath, hugging the horizon */
    {
        PG_V3 c = pg_v3_add(h->p, pg_v3_scale(h->F, rh * 0.6f)), cr = pg_v3_sub(h->p, pg_v3_scale(h->F, rh * 0.25f));
        const int ns = 56;
        for (int j = 0; j < ns; j++) {
            PG_Vertex v[2][3];
            float ph[2] = { (float)j / (float)ns * PG_TAU, (float)(j + 1) / (float)ns * PG_TAU };
            for (int e = 0; e < 2; e++) {
                float s = sinf(ph[e]), B = 0.18f + 0.82f * powf(fabsf(s), 1.15f);
                if (s < 0) B *= 0.55f;                                        /* the under-arc is fainter */
                float ro = rh * (1.10f + 1.00f * B * grow), rm = rh * (1.06f + 0.30f * B * grow);
                float d = dop(ph[e]);
                float k = clampf(B * (0.55f + 0.5f * d), 0, 1);
                PG_Color c0 = pg_rgba((uint8_t)(255 * k), (uint8_t)(244 * k), (uint8_t)(205 * k), (uint8_t)(255 * clampf(B * 1.2f, 0, 1)));
                PG_Color c1 = pg_rgba((uint8_t)(255 * k), (uint8_t)(176 * k), (uint8_t)(80 * k), (uint8_t)(235 * B));
                PG_Color c2 = pg_rgba((uint8_t)(220 * k), (uint8_t)(70 * k), (uint8_t)(24 * k), 0);
                vtx(&v[e][0], at_screen(h, c, rh * 1.04f, ph[e]), 0.5f, 0.5f, c0);
                vtx(&v[e][1], at_screen(h, c, rm, ph[e]), 0.5f, 0.5f, c1);
                vtx(&v[e][2], at_screen(h, c, ro, ph[e]), 0.5f, 0.5f, c2);
            }
            for (int q = 0; q < 2; q++) {
                pg3d_tri(white, &v[0][q], &v[1][q], &v[1][q + 1], DISC_FLAGS); pg3d_tri(white, &v[0][q], &v[1][q + 1], &v[0][q + 1], DISC_FLAGS);
            }
        }
        /* photon ring: thin, bright, right at the horizon */
        float tk = fmaxf(rh * 0.045f, 1.8f);
        for (int j = 0; j < 48; j++) {
            float p0 = (float)j / 48.0f * PG_TAU, p1 = (float)(j + 1) / 48.0f * PG_TAU;
            PG_Vertex a, b, cc, d;
            PG_Color wc = pg_rgba(255, 250, 232, 255);
            vtx(&a, at_screen(h, cr, rh * 1.0f, p0), 0.5f, 0.5f, wc); vtx(&b, at_screen(h, cr, rh * 1.0f, p1), 0.5f, 0.5f, wc);
            vtx(&cc, at_screen(h, cr, rh * 1.0f + tk, p1), 0.5f, 0.5f, wc); vtx(&d, at_screen(h, cr, rh * 1.0f + tk, p0), 0.5f, 0.5f, wc);
            pg3d_tri(white, &a, &b, &cc, DISC_FLAGS); pg3d_tri(white, &a, &cc, &d, DISC_FLAGS);
        }
    }
    /* ring-shaped bloom: nothing over the horizon, warm falloff outside (additive: drawn last) */
    pg3d_sprite(TT->halo, h->p, rh * 7.7f * (0.7f + 0.3f * grow), rh * 7.7f * (0.7f + 0.3f * grow), 0, pg_rgba(255, 255, 255, (uint8_t)(110 * grow)), PG3D_ADDITIVE | PG3D_NOFOG);
}

/* release: a bright expanding ring in the disc plane (the camera-facing one is a normal FX ring) */
void hole_shock(PG_V3 p, PG_V3 X, PG_V3 W, float age, float life, float radius)
{
    float k = clampf(age / life, 0, 1), e = 1.0f - (1.0f - k) * (1.0f - k);
    float rr = radius * e, a = (1.0f - k) * (1.0f - k);
    if (rr < 2) return;
    PG_Vertex v[4]; static const float ox[4] = { -1, 1, 1, -1 }, oz[4] = { 1, 1, -1, -1 }, uu[4] = { 0, 1, 1, 0 }, vv[4] = { 1, 1, 0, 0 };
    float half = rr / 0.8f;
    for (int i = 0; i < 4; i++) {
        PG_V3 q = pg_v3_add(p, pg_v3_add(pg_v3_scale(X, ox[i] * half), pg_v3_scale(W, oz[i] * half)));
        v[i] = (PG_Vertex){ q.x, q.y, q.z, 0, 1, 0, uu[i], vv[i], pg_rgba(255, 236, 190, (uint8_t)(255 * a)) };
    }
    pg3d_tri(TT->ring, &v[0], &v[1], &v[2], PG3D_ADDITIVE | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    pg3d_tri(TT->ring, &v[0], &v[2], &v[3], PG3D_ADDITIVE | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
}
