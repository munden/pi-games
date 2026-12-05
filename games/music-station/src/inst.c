/* inst.c - the nine instruments: models, playing surfaces (targets), animation.
 * Everything stands in the z=0 plane in front of the room; targets are world x,y on that plane (they also work with the
 * camera sway because touches are mapped back with pg3d_plane_z). */
#include "ms.h"
#include <stdlib.h>
#include <string.h>

InstInfo g_inst[I_COUNT];

#define WHITE pg_rgb(255, 255, 255)
#define NN MS_NOTES

static struct { PG_M4 pre; unsigned fl; bool refl; float t; } R;

static void put(const PG_Mesh *m, PG_Tex t, PG_M4 M, PG_Color tint, float ymin)
{
    if (R.refl && ymin > 25.0f) return;
    PG_M4 f = pg_m4_mul(R.pre, M);
    if (R.refl) tint = pg_rgb((uint8_t)(tint.r * 0.7f), (uint8_t)(tint.g * 0.7f), (uint8_t)(tint.b * 0.7f));
    pg3d_mesh(m, t, &f, tint, R.fl);
}
static PG_M4 T3(float x, float y, float z) { return pg_m4_translate(x, y, z); }
static PG_M4 MUL(PG_M4 a, PG_M4 b) { return pg_m4_mul(a, b); }
static PG_Color shade(float k) { float v = k < 0 ? 0 : k > 1 ? 1 : k; return pg_rgb((uint8_t)(255 * v), (uint8_t)(255 * v), (uint8_t)(255 * v)); }

static float lerpf(float a, float b, float t) { return a + (b - a) * t; }

/* ------------------------------------------------------------ custom meshes */
static PG_Mesh *mesh_tube(const float (*pt)[3], int np, int segs)       /* planar sweep: x, y, radius; v runs around */
{
    int nv = np * (segs + 1) + 2 * (segs + 2), ni = (np - 1) * segs * 6 + 2 * segs * 3;
    PG_Vertex *vx = malloc(sizeof(PG_Vertex) * (size_t)nv); uint16_t *ix = malloc(sizeof(uint16_t) * (size_t)ni);
    if (!vx || !ix) pg_fatal("out of memory");
    int n = 0, m = 0;
    for (int i = 0; i < np; i++) {
        int a = i > 0 ? i - 1 : 0, b = i < np - 1 ? i + 1 : np - 1;
        float tx = pt[b][0] - pt[a][0], ty = pt[b][1] - pt[a][1], l = sqrtf(tx * tx + ty * ty); tx /= l; ty /= l;
        float nx = -ty, ny = tx;
        for (int k = 0; k <= segs; k++) {
            float an = PG_TAU * (float)k / (float)segs, c = cosf(an), s = sinf(an);
            PG_V3 dir = pg_v3(nx * c, ny * c, s);
            vx[n++] = (PG_Vertex){ pt[i][0] + dir.x * pt[i][2], pt[i][1] + dir.y * pt[i][2], dir.z * pt[i][2], dir.x, dir.y, dir.z, (float)i / (float)(np - 1), (float)k / (float)segs, WHITE };
        }
    }
    for (int i = 0; i < np - 1; i++) for (int k = 0; k < segs; k++) {
        int a = i * (segs + 1) + k, b = a + 1, c = a + segs + 1, d = c + 1;
        ix[m++] = (uint16_t)a; ix[m++] = (uint16_t)c; ix[m++] = (uint16_t)d; ix[m++] = (uint16_t)a; ix[m++] = (uint16_t)d; ix[m++] = (uint16_t)b;
    }
    for (int cap = 0; cap < 2; cap++) {                                   /* dark caps: the inside of the bell, the mouthpiece */
        int i = cap ? np - 1 : 0, a = cap ? np - 2 : 1;
        float tx = pt[i][0] - pt[a][0], ty = pt[i][1] - pt[a][1], l = sqrtf(tx * tx + ty * ty); tx /= l; ty /= l;
        float nx = -ty, ny = tx;
        int ctr = n; PG_Color dark = pg_rgb(60, 40, 14);
        vx[n++] = (PG_Vertex){ pt[i][0], pt[i][1], 0, tx, ty, 0, 0.5f, 0.1f, dark };
        int first = n;
        for (int k = 0; k <= segs; k++) {
            float an = PG_TAU * (float)k / (float)segs, c = cosf(an), s = sinf(an);
            vx[n++] = (PG_Vertex){ pt[i][0] + nx * c * pt[i][2], pt[i][1] + ny * c * pt[i][2], s * pt[i][2], tx, ty, 0, 0.5f, 0.1f, dark };
        }
        for (int k = 0; k < segs; k++) {
            if (cap) { ix[m++] = (uint16_t)ctr; ix[m++] = (uint16_t)(first + k); ix[m++] = (uint16_t)(first + k + 1); }
            else { ix[m++] = (uint16_t)ctr; ix[m++] = (uint16_t)(first + k + 1); ix[m++] = (uint16_t)(first + k); }
        }
    }
    PG_Mesh *me = pg_mesh_build(vx, n, ix, m);
    free(vx); free(ix);
    return me;
}

static PG_Mesh *mesh_dome(float R, float depth, int rings, int segs)      /* the handpan's face, planar UV */
{
    int nv = 1 + rings * (segs + 1), ni = segs * 3 + (rings - 1) * segs * 6;
    PG_Vertex *vx = malloc(sizeof(PG_Vertex) * (size_t)nv); uint16_t *ix = malloc(sizeof(uint16_t) * (size_t)ni);
    if (!vx || !ix) pg_fatal("out of memory");
    int n = 0, m = 0;
    vx[n++] = (PG_Vertex){ 0, 0, depth, 0, 0, 1, 0.5f, 0.5f, WHITE };
    for (int r = 1; r <= rings; r++) {
        float rr = R * (float)r / (float)rings, q = rr / R, z = depth * (1.0f - powf(q, 2.4f));
        float dz = -depth * 2.4f * powf(q, 1.4f) / R;
        for (int k = 0; k <= segs; k++) {
            float a = PG_TAU * (float)k / (float)segs, c = cosf(a), s = sinf(a);
            PG_V3 nn = pg_v3_norm(pg_v3(-dz * c, -dz * s, 1));
            vx[n++] = (PG_Vertex){ rr * c, rr * s, z, nn.x, nn.y, nn.z, 0.5f + rr * c / (2 * R), 0.5f - rr * s / (2 * R), WHITE };
        }
    }
    for (int k = 0; k < segs; k++) { ix[m++] = 0; ix[m++] = (uint16_t)(1 + k); ix[m++] = (uint16_t)(2 + k); }
    for (int r = 1; r < rings; r++) for (int k = 0; k < segs; k++) {
        int a = 1 + (r - 1) * (segs + 1) + k, b = a + 1, c = a + segs + 1, d = c + 1;
        ix[m++] = (uint16_t)a; ix[m++] = (uint16_t)c; ix[m++] = (uint16_t)d; ix[m++] = (uint16_t)a; ix[m++] = (uint16_t)d; ix[m++] = (uint16_t)b;
    }
    PG_Mesh *me = pg_mesh_build(vx, n, ix, m);
    free(vx); free(ix);
    return me;
}

/* ------------------------------------------------------------ shared geometry */
static float kx(int i) { return -396.0f + 88.0f * (float)i; }

static struct {
    /* sax */  PG_Mesh *sax_tube, *sax_mouth, *key, *keyring, *cyl8, *flange, *band, *mouth_disc, *mouth_rim, *guard;
    /* drums */ PG_Mesh *shell[2], *head[2], *rim[2], *rail;
    /* pan */  PG_Mesh *dome, *pan_shell, *pan_rim, *pfield, *pding, *pring, *pdring, *leg;
    /* kalimba */ PG_Mesh *kbody, *tine[NN], *bridge;
    /* bars */ PG_Mesh *xbar[NN], *mbar[NN], *mtube[NN], *post, *crossbar, *railbox, *ball, *cord;
    /* piano */ PG_Mesh *wkey, *bkey, *pbody, *pfall;
    /* bells */ PG_Mesh *btube[NN], *brail;
    /* zither */ PG_Mesh *zbody, *zstring, *peg, *zfoot, *ktrim, *ztrim, *hole, *holering;
    PG_Tex panface, fieldtex;
} M;

/* every instrument is kept below y = +95 (canvas y 175) so the top third of the picture shows the venue */
static float xy_len(int i) { return 170.0f - 8.0f * (float)i; }
static float mar_len(int i) { return 150.0f - 7.0f * (float)i; }
static float bell_len(int i) { return 170.0f - 8.0f * (float)i; }
static float tine_len(int i) { return 150.0f - 6.0f * (float)i; }
static float str_len(int i) { return 150.0f - 6.0f * (float)i; }

/* ---- the alto sax: a "J" standing on a floor stand, leaning about 36 degrees to the right.
 * Body = straight cone from the bow E0 up the direction D; the bow is a U-turn on the upper-left side that returns as a short flared bell. */
#define SX_TH   0.5934f                 /* 34 degrees from horizontal */
#define SX_E0X  (-190.0f)
#define SX_E0Y  (-62.0f)
#define SX_L    350.0f
#define SX_S(i) (140.0f + 29.0f * (float)((i) - 2))
#define SX_RB   47.0f
#define SX_R0   36.0f
#define SX_R1   19.0f
static float sdx(void) { return cosf(SX_TH); }
static float sdy(void) { return sinf(SX_TH); }
static float sx_r(float s) { return SX_R0 + (SX_R1 - SX_R0) * s / SX_L; }
static float bell_r(float s) { static const float bs[5] = { 0, 30, 65, 95, 120 }, br[5] = { 30, 31, 35, 43, 54 };
    for (int i = 0; i < 4; i++) if (s <= bs[i + 1]) return br[i] + (br[i + 1] - br[i]) * (s - bs[i]) / (bs[i + 1] - bs[i]);
    return br[4]; }
static void sax_pad(int i, float *x, float *y, float *z)
{
    float dx = sdx(), dy = sdy(), nx = -dy, ny = dx;
    float qx = SX_E0X + 2 * SX_RB * nx, qy = SX_E0Y + 2 * SX_RB * ny;
    if (i < 2) { float s = i ? 104.0f : 18.0f; *x = qx + dx * s; *y = qy + dy * s; *z = bell_r(s) + 6.0f; }
    else {
        static const float col[3] = { -80.0f, 0.0f, 80.0f };           /* three columns across the body, on arms */
        float s = SX_S(i), off = col[(i - 2) % 3];
        *x = SX_E0X + dx * s + nx * off; *y = SX_E0Y + dy * s + ny * off; *z = sx_r(s) + 6.0f;
    }
}

#define PAN_R 152.0f
#define PAN_RR 104.0f
#define PAN_CY 12.0f
#define PAN_TILT 0.40f           /* radians the face leans back */
#define PAN_NF 7
static float pan_ang(int k) { return (210.0f - 360.0f / (float)PAN_NF * (float)(k - 1)) * PG_PI / 180.0f; }
static float pan_h(float r) { return 26.0f * (1.0f - powf(r / PAN_R, 2.4f)); }

static PG_Tex paint_panface(void)
{
    PG_Image *im = pg_img_new(32, 32, 0xFF8A6A44u);       /* a tone field: bronze with a soft sheen */
    pg_img_gradient_radial(im, 13, 11, 22, 0xFFE8C48Au, 0xFF6A4A2Au);
    pg_img_gradient_radial(im, 12, 10, 8, 0x88FFFFFFu, 0x00000000u);
    PG_Tex t = pg3d_texture(im); pg_img_free(im); return t;
}

/* ------------------------------------------------------------ init */
void inst_init(void)
{
    memset(&M, 0, sizeof M);
    {   /* one continuous tube: bell mouth, bow, body, neck (Catmull-Rom smoothed) */
        float dx = sdx(), dy = sdy(), nx = -dy, ny = dx, ctl[24][3]; int nc = 0;
        float qx = SX_E0X + 2 * SX_RB * nx, qy = SX_E0Y + 2 * SX_RB * ny;
        static const float bs[5] = { 120, 95, 65, 30, 0 };
        for (int i = 0; i < 5; i++) { ctl[nc][0] = qx + dx * bs[i]; ctl[nc][1] = qy + dy * bs[i]; ctl[nc][2] = bell_r(bs[i]); nc++; }
        float cx = SX_E0X + nx * SX_RB, cy = SX_E0Y + ny * SX_RB;
        for (int k = 1; k <= 5; k++) {                                    /* the 180 degree bow */
            float ph = PG_PI * (1.0f - (float)k / 6.0f);
            ctl[nc][0] = cx + SX_RB * (-nx * cosf(ph) - dx * sinf(ph)); ctl[nc][1] = cy + SX_RB * (-ny * cosf(ph) - dy * sinf(ph)); ctl[nc][2] = 30.0f + 6.0f * (float)k / 6.0f; nc++;
        }
        for (int i = 0; i < 5; i++) { float sb = SX_L * (float)i / 4.0f; ctl[nc][0] = SX_E0X + dx * sb; ctl[nc][1] = SX_E0Y + dy * sb; ctl[nc][2] = sx_r(sb); nc++; }
        float tx = SX_E0X + dx * SX_L, ty = SX_E0Y + dy * SX_L;
        static const float nk[5][3] = { { 14, 10, 17 }, { 32, 22, 15 }, { 56, 32, 13 }, { 86, 34, 12 }, { 114, 28, 11 } };
        for (int i = 0; i < 5; i++) { ctl[nc][0] = tx + nk[i][0]; ctl[nc][1] = ty + nk[i][1]; ctl[nc][2] = nk[i][2]; nc++; }
        float pathw[90][3]; int pn = 0;
        for (int i = 0; i < nc - 1; i++) {
            const float *p0 = ctl[i > 0 ? i - 1 : 0], *p1 = ctl[i], *p2 = ctl[i + 1], *p3 = ctl[i < nc - 2 ? i + 2 : nc - 1];
            for (int k = 0; k < 2; k++) {
                float u = (float)k / 2.0f, u2 = u * u, u3 = u2 * u;
                for (int c = 0; c < 3; c++) pathw[pn][c] = 0.5f * ((2 * p1[c]) + (-p0[c] + p2[c]) * u + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * u2 + (-p0[c] + 3 * p1[c] - 3 * p2[c] + p3[c]) * u3);
                pn++;
            }
        }
        for (int c = 0; c < 3; c++) pathw[pn][c] = ctl[nc - 1][c];
        pn++;
        M.sax_tube = mesh_tube((const float (*)[3])pathw, pn, 14);
        float mp[4][3] = { { tx + 114, ty + 28, 12.5f }, { tx + 132, ty + 23, 10.5f }, { tx + 150, ty + 18, 8 }, { tx + 160, ty + 15, 4.5f } };
        M.sax_mouth = mesh_tube((const float (*)[3])mp, 4, 10);
    }
    M.band = pg_mesh_torus(1.0f, 0.07f, 24, 6); M.guard = pg_mesh_torus(32, 2.4f, 18, 5);
    M.mouth_disc = pg_mesh_cylinder(50, 2, 24); M.mouth_rim = pg_mesh_torus(52, 4.5f, 24, 7);
    M.key = pg_mesh_cylinder(29, 6, 12); M.keyring = pg_mesh_cylinder(35, 5, 12); M.cyl8 = pg_mesh_cylinder(1, 1, 10); M.flange = pg_mesh_cylinder(34, 4, 16);
    /* ---- drums */
    static const float dr[2] = { 54, 50 };
    for (int i = 0; i < 2; i++) {
        M.shell[i] = pg_mesh_cylinder(dr[i], 30, 22); M.head[i] = pg_mesh_cylinder(dr[i] - 2, 3, 22); M.rim[i] = pg_mesh_cylinder(dr[i] + 5, 5, 22);
    }
    M.rail = pg_mesh_bevel_box(432, 8, 8, 4);
    /* ---- handpan: a shallow dome, a raised rim, and real raised tone fields with rims */
    M.dome = mesh_dome(PAN_R, 26, 10, 36); M.pan_shell = pg_mesh_cylinder(PAN_R, 24, 36); M.pan_rim = pg_mesh_torus(PAN_R, 5, 36, 7);
    M.pfield = mesh_dome(34, 7, 3, 16); M.pding = mesh_dome(42, 10, 3, 18); M.pring = pg_mesh_torus(34, 2.6f, 16, 6); M.pdring = pg_mesh_torus(42, 3.0f, 18, 6);
    M.leg = pg_mesh_cylinder(1, 1, 10);
    M.fieldtex = paint_panface();
    /* ---- kalimba */
    M.kbody = pg_mesh_bevel_box(440, 107, 24, 14); M.ktrim = pg_mesh_bevel_box(452, 117, 18, 8); M.ztrim = pg_mesh_bevel_box(464, 112, 18, 8);
    M.hole = pg_mesh_cylinder(20, 2, 24); M.holering = pg_mesh_torus(20, 3, 24, 6);
    for (int i = 0; i < NN; i++) M.tine[i] = pg_mesh_bevel_box(17, tine_len(i) * 0.5f, 3.5f, 3.0f);
    M.bridge = pg_mesh_cylinder(8, 430, 12);
    /* ---- xylophone / marimba / bells */
    for (int i = 0; i < NN; i++) {
        M.xbar[i] = pg_mesh_bevel_box(36, xy_len(i) * 0.5f, 10, 13);
        M.mbar[i] = pg_mesh_bevel_box(36, mar_len(i) * 0.5f, 11, 12);
        M.mtube[i] = pg_mesh_cylinder(28, mar_len(i) * 0.22f, 16);
        M.btube[i] = pg_mesh_cylinder(24, bell_len(i) * 0.5f, 18);
    }
    M.post = pg_mesh_bevel_box(14, 1, 14, 5); M.crossbar = pg_mesh_bevel_box(1, 7, 7, 3); M.railbox = pg_mesh_bevel_box(1, 8, 9, 4);
    M.brail = pg_mesh_bevel_box(456, 12, 14, 5);
    M.ball = pg_mesh_sphere(1.0f, 10, 7); M.cord = pg_mesh_cylinder(1, 1, 6);
    /* ---- piano */
    M.wkey = pg_mesh_bevel_box(43, 75, 9, 4); M.bkey = pg_mesh_bevel_box(22, 42, 13, 5);
    M.pbody = pg_mesh_bevel_box(456, 50, 24, 12); M.pfall = pg_mesh_bevel_box(464, 12, 20, 8);
    /* ---- zither */
    M.zbody = pg_mesh_bevel_box(452, 100, 22, 14); M.zstring = pg_mesh_quad(1, 1); M.peg = pg_mesh_cylinder(7, 12, 10); M.zfoot = pg_mesh_bevel_box(30, 14, 22, 8);

    /* ---- targets */
    InstInfo *I;
    I = &g_inst[I_SAX]; I->name = "Alto Sax"; I->n = NN; I->drag = true; I->held = true;
    for (int i = 0; i < NN; i++) { float x, y, z; sax_pad(i, &x, &y, &z); I->t[i] = (Target){ x, y, 36, 36, 1 }; }
    I = &g_inst[I_DRUMS]; I->name = "Tuned Drums"; I->n = NN;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ -340.0f + 170.0f * (float)(i % 5), i < 5 ? -72.0f : 46.0f, i < 5 ? 54.0f : 50.0f, i < 5 ? 54.0f : 50.0f, 1 };
    I = &g_inst[I_HANDPAN]; I->name = "Handpan"; I->n = PAN_NF + 1;
    I->t[0] = (Target){ 0, PAN_CY, 40, 38, 1 };
    for (int k = 1; k <= PAN_NF; k++) {
        float a = pan_ang(k);
        I->t[k] = (Target){ cosf(a) * PAN_RR, PAN_CY + sinf(a) * PAN_RR * cosf(PAN_TILT), 36, 36, 1 };
    }
    I = &g_inst[I_KALIMBA]; I->name = "Kalimba"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), -62.0f + tine_len(i) * 0.5f, 38, tine_len(i) * 0.5f, 0 };
    I = &g_inst[I_MARIMBA]; I->name = "Marimba"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), 18, 38, mar_len(i) * 0.5f, 0 };
    I = &g_inst[I_PIANO]; I->name = "Piano"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), -20, 38, 75, 0 };
    I = &g_inst[I_BELLS]; I->name = "Tubular Bells"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), 78 - bell_len(i) * 0.5f, 38, bell_len(i) * 0.5f, 0 };
    I = &g_inst[I_XYLO]; I->name = "Xylophone"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), -5, 38, xy_len(i) * 0.5f, 0 };
    I = &g_inst[I_ZITHER]; I->name = "Zither"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), -85.0f + str_len(i) * 0.5f, 38, str_len(i) * 0.5f, 0 };
}

void inst_shutdown(void)
{
    PG_Mesh **p = (PG_Mesh **)&M;
    size_t n = (offsetof(__typeof__(M), panface)) / sizeof(PG_Mesh *);
    for (size_t i = 0; i < n; i++) if (p[i]) pg_mesh_free(p[i]);
    memset(&M, 0, sizeof M);
}

int inst_hit_test(int inst, float wx, float wy, bool glide)
{
    const InstInfo *I = &g_inst[inst];
    if (!glide) {                                   /* a tap: strictly inside a hit area, the gaps between them pick nothing */
        if (inst == I_PIANO && wy > -29.0f && wy < 55.0f) {         /* the black keys are dead: they never play a wrong white note */
            static const int blk[7] = { 0, 1, 3, 4, 5, 7, 8 };
            for (int b = 0; b < 7; b++) if (fabsf(wx - (kx(blk[b]) + 44.0f)) <= 22.0f) return -1;
        }
        for (int i = 0; i < I->n; i++) {
            const Target *t = &I->t[i];
            float dx = (wx - t->x) / t->rx, dy = (wy - t->y) / t->ry;
            if (t->shape == 1 ? dx * dx + dy * dy <= 1.0f : (fabsf(dx) <= 1.0f && fabsf(dy) <= 1.0f)) return i;
        }
        return -1;
    }
    int best = -1; float bs = 1.0f;                 /* gliding over bars / strings / keys: the nearest one keeps the glissando smooth */
    for (int i = 0; i < I->n; i++) {
        const Target *t = &I->t[i];
        float dx = fabsf(wx - t->x) / (t->rx + 14.0f), dy = fabsf(wy - t->y) / (t->ry + 14.0f), s;
        if (t->shape == 1) s = sqrtf(dx * dx + dy * dy); else s = dx > dy ? dx : dy;
        if (inst == I_PIANO || inst == I_XYLO || inst == I_MARIMBA) s = dx;
        if (s <= bs) { bs = s; best = i; }
    }
    return best;
}

/* signed distance from a point to a hit area (negative inside), used by the audit */
static float area_sd(const Target *t, float px, float py)
{
    float dx = fabsf(px - t->x), dy = fabsf(py - t->y);
    if (t->shape == 1) { float k = sqrtf((dx / t->rx) * (dx / t->rx) + (dy / t->ry) * (dy / t->ry)); return (k - 1.0f) * (t->rx < t->ry ? t->rx : t->ry); }
    float ox = dx - t->rx, oy = dy - t->ry;
    if (ox > 0 && oy > 0) return sqrtf(ox * ox + oy * oy);
    return ox > oy ? ox : oy;
}
static float area_gap(const Target *a, const Target *b)
{
    float g = 1e9f;
    for (int k = 0; k < 96; k++) {
        float an = PG_TAU * (float)k / 96.0f, c = cosf(an), sn = sinf(an), pa[2], pb[2];
        if (a->shape == 1) { pa[0] = a->x + a->rx * c; pa[1] = a->y + a->ry * sn; }
        else { float m = fmaxf(fabsf(c), fabsf(sn)); pa[0] = a->x + a->rx * c / m; pa[1] = a->y + a->ry * sn / m; }
        if (b->shape == 1) { pb[0] = b->x + b->rx * c; pb[1] = b->y + b->ry * sn; }
        else { float m = fmaxf(fabsf(c), fabsf(sn)); pb[0] = b->x + b->rx * c / m; pb[1] = b->y + b->ry * sn / m; }
        float d1 = area_sd(b, pa[0], pa[1]), d2 = area_sd(a, pb[0], pb[1]);
        if (d1 < g) g = d1;
        if (d2 < g) g = d2;
    }
    return g;
}

void inst_audit(int level)
{
    for (int in = 0; in < I_COUNT; in++) {
        const InstInfo *I = &g_inst[in];
        float narrow = 1e9f, mind = 1e9f, mingap = 1e9f;
        for (int i = 0; i < I->n; i++) {
            const Target *a = &I->t[i];
            float nw = 2.0f * (a->rx < a->ry ? a->rx : a->ry);
            if (nw < narrow) narrow = nw;
            for (int j = i + 1; j < I->n; j++) {
                const Target *b = &I->t[j];
                float d = hypotf(a->x - b->x, a->y - b->y), g = area_gap(a, b);
                if (d < mind) mind = d;
                if (g < mingap) mingap = g;
            }
            if (level > 1) pg_log("pos %d %d %.1f %.1f", in, i, (double)a->x, (double)a->y);
        }
        pg_log("audit %-14s n=%d narrow hit area %.0f px, min centre distance %.0f px, min edge gap %.1f px", I->name, I->n, (double)narrow, (double)mind, (double)mingap);
    }
}

PG_V3 inst_note_pos(int inst, int note)
{
    const Target *t = &g_inst[inst].t[note];
    return pg_v3(t->x, t->y, 30);
}

PG_Color inst_note_color(int inst, int note)
{
    (void)inst;
    static const float hue[NN] = { 0, 28, 52, 120, 175, 215, 265, 330, 12, 45 };
    return pg_hsv(hue[note], 0.55f, 1.0f);
}

void inst_footprint(int inst, float *x, float *z, float *rx, float *rz, float *h)
{
    static const float f[I_COUNT][4] = {      /* rx rz height z */
        { 300, 40, 160, 0 }, { 400, 70, 200, -10 }, { 150, 70, 220, 0 }, { 420, 40, 170, 0 }, { 440, 40, 200, 0 },
        { 420, 50, 150, 0 }, { 440, 40, 220, 0 }, { 430, 40, 170, 0 }, { 430, 50, 150, 0 } };
    *x = 0; *rx = f[inst][0]; *rz = f[inst][1]; *h = f[inst][2]; *z = f[inst][3];
}

/* ------------------------------------------------------------ rendering */
static void glow_cue(int inst, int i, float g, float t)
{
    if (g <= 0.01f || R.refl) return;
    const Target *tg = &g_inst[inst].t[i];
    float pulse = 0.5f + 0.5f * sinf(t * PG_TAU * 1.3f);
    float sz = fmaxf(tg->rx, fminf(tg->ry, 120.0f)) * 2.7f;
    PG_V3 p = pg_v3(tg->x, tg->y, 34);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, sz * (0.95f + 0.1f * pulse), sz * (0.95f + 0.1f * pulse) * (tg->shape ? 1.0f : 1.0f), 0, pg_rgba(255, 230, 140, (uint8_t)(210 * g * (0.65f + 0.35f * pulse))), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, sz * 0.5f, sz * 0.5f, 0, pg_rgba(255, 250, 215, (uint8_t)(190 * g * (0.55f + 0.45f * pulse))), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
    if (g > 0.6f) {                                                   /* a little bobbing star shows where to touch */
        float top = tg->shape ? tg->y + tg->ry + 4 : tg->y + fminf(tg->ry, 60.0f) * 0.2f;
        PG_V3 sp = pg_v3(tg->x, tg->shape ? top + 20 + 8 * pulse : top + 8 * pulse, 40);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), sp, 38, 38, 0.3f * sinf(t * 1.5f), pg_rgba(255, 245, 190, (uint8_t)(255 * g)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
    }
}

static void hit_glow(int inst, int i, float h)
{
    if (h <= 0.02f || R.refl) return;
    const Target *tg = &g_inst[inst].t[i];
    float sz = fmaxf(tg->rx, fminf(tg->ry, 90.0f)) * 2.2f;
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(tg->x, tg->y, 30), sz, sz, 0, pg_rgba(255, 255, 255, (uint8_t)(110 * h)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
}

static float bobv(float g, float t) { return g * (0.5f + 0.5f * sinf(t * PG_TAU * 1.3f)); }

static void draw_sax(const float *hit, const float *glow, const bool *down, float t)
{
    const float dx = sdx(), dy = sdy(), nx = -dy, ny = dx, th = SX_TH;
    const float tx = SX_E0X + dx * SX_L, ty = SX_E0Y + dy * SX_L;
    put(M.sax_tube, g_tx[TX_BRASS], T3(0, 0, 0), WHITE, -140);
    put(M.sax_mouth, g_tx[TX_EBONY], T3(0, 0, 0), WHITE, 100);
    /* floor stand: tripod hub, U cradle under the bow, a peg up toward the body */
    float px = SX_E0X - 28, hub = -104;
    for (int k = -1; k <= 1; k++) {
        put(M.cyl8, g_tx[TX_CHROME], MUL(T3(px + (float)k * 26.0f, (FY + hub) * 0.5f, (k == 0 ? -26.0f : 14.0f)), MUL(pg_m4_rot_z(-(float)k * 0.42f), pg_m4_scale(4, (hub - FY) * 0.5f + 6, 4))), WHITE, FY);
        put(M.ball, g_tx[TX_CHROME], MUL(T3(px + (float)k * 52.0f * 0.9f, FY + 3, (k == 0 ? -40.0f : 24.0f)), pg_m4_scale(6, 4, 6)), WHITE, FY);
    }
    put(M.cyl8, g_tx[TX_CHROME], MUL(T3(px, hub + 2, 0), pg_m4_scale(8, 10, 8)), WHITE, hub - 10);
    put(M.pan_rim, g_tx[TX_CHROME], MUL(T3(px, -96, 0), pg_m4_scale(0.20f, 0.5f, 0.2f)), WHITE, -100);             /* the U cradle: a small ring seen edge on */
    put(M.cyl8, g_tx[TX_CHROME], MUL(T3(px + 20, -88, 0), MUL(pg_m4_rot_z(-0.8f), pg_m4_scale(3, 24, 3))), WHITE, -110);   /* the peg toward the body */
    if (R.refl) return;
    /* engraved band and the rolled rim of the bell */
    PG_M4 axis = pg_m4_rot_z(th - PG_PI * 0.5f);
    float qx = SX_E0X + 2 * SX_RB * nx, qy = SX_E0Y + 2 * SX_RB * ny;
    put(M.band, g_tx[TX_BRASS], MUL(T3(qx + dx * 62, qy + dy * 62, 0), MUL(axis, pg_m4_scale(bell_r(62) + 1.5f, 5, bell_r(62) + 1.5f))), pg_rgb(150, 100, 50), 0);
    put(M.band, g_tx[TX_BRASS], MUL(T3(qx + dx * 70, qy + dy * 70, 0), MUL(axis, pg_m4_scale(bell_r(70) + 1.5f, 3, bell_r(70) + 1.5f))), pg_rgb(150, 100, 50), 0);
    PG_M4 mouth = MUL(T3(qx + dx * 120, qy + dy * 120, 8), MUL(axis, pg_m4_rot_x(0.75f)));                             /* mouth tilted toward the viewer */
    put(M.mouth_disc, g_tx[TX_EBONY], MUL(mouth, T3(0, -3, 0)), pg_rgb(150, 110, 70), 0);
    put(M.mouth_rim, g_tx[TX_BRASS], mouth, WHITE, 0);
    /* rods along the body, thumb hook, neck strap ring, ligature */
    for (int sd = -1; sd <= 1; sd += 2) {
        float mx = SX_E0X + dx * SX_L * 0.5f + nx * 10.0f * (float)sd, my = SX_E0Y + dy * SX_L * 0.5f + ny * 10.0f * (float)sd;
        put(M.cyl8, g_tx[TX_BRASS], MUL(T3(mx, my, sx_r(SX_L * 0.5f) + 2), MUL(axis, pg_m4_scale(2.4f, SX_L * 0.5f, 2.4f))), WHITE, 0);
    }
    put(M.guard, g_tx[TX_BRASS], MUL(T3(SX_E0X + dx * 150 - nx * 55, SX_E0Y + dy * 150 - ny * 55, -6), MUL(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(0.3f, 1, 0.3f))), WHITE, 0);   /* thumb hook */
    put(M.guard, g_tx[TX_STEEL], MUL(T3(SX_E0X + dx * 255 + nx * 30, SX_E0Y + dy * 255 + ny * 30, sx_r(255) + 4), MUL(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(0.3f, 1, 0.3f))), WHITE, 0);   /* strap ring */
    put(M.keyring, g_tx[TX_STEEL], MUL(T3(tx + 124, ty + 26, 0), MUL(pg_m4_rot_z(-0.3f - PG_PI * 0.5f + PG_PI * 0.5f), pg_m4_scale(0.55f, 0.9f, 0.55f))), WHITE, 100);   /* silver ligature */
    for (int i = 0; i < NN; i++) {
        float x, y, zb; sax_pad(i, &x, &y, &zb);
        float press = down[i] ? 1.0f : hit[i];
        float z = zb - 7.0f * press + bobv(glow[i], t) * 5.0f;
        PG_M4 up = pg_m4_rot_x(PG_PI * 0.5f);
        put(M.cyl8, g_tx[TX_BRASS], MUL(T3(x, y, zb * 0.5f), MUL(up, pg_m4_scale(5, zb * 0.5f, 5))), WHITE, 0);      /* the post on the body */
        if (i >= 2) {                                                                                                 /* the arm across to a pad that sits beside the body */
            float s = SX_S(i), ax = SX_E0X + dx * s, ay = SX_E0Y + dy * s, vx = x - ax, vy = y - ay, len = sqrtf(vx * vx + vy * vy);
            if (len > 4.0f) put(M.cyl8, g_tx[TX_BRASS], MUL(T3((x + ax) * 0.5f, (y + ay) * 0.5f, zb - 3), MUL(pg_m4_rot_z(atan2f(vy, vx) - PG_PI * 0.5f), pg_m4_scale(4.5f, len * 0.5f, 4.5f))), WHITE, 0);
        }
        put(M.keyring, g_tx[TX_BRASS], MUL(T3(x, y, z - 4), up), WHITE, 0);
        put(M.key, g_tx[TX_PEARL], MUL(T3(x, y, z), up), shade(1.0f - 0.25f * press), 0);
        pg3d_shine(pg_v3(x, y, z + 2), 22, 0.35f * (1.0f - press));
        if (i < 2) put(M.guard, g_tx[TX_BRASS], MUL(T3(x, y, z + 6), up), WHITE, 0);                              /* key guards over the bell */
    }
}

static void draw_drums(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2)
        put(M.cyl8, g_tx[TX_CHROME], MUL(T3(432.0f * (float)s, (FY + 112) * 0.5f, -44), pg_m4_scale(8, (112 - FY) * 0.5f, 8)), WHITE, FY);
    put(M.rail, g_tx[TX_CHROME], T3(0, -4, -44), WHITE, -4);
    put(M.rail, g_tx[TX_CHROME], T3(0, 110, -44), WHITE, 100);
    put(M.rail, g_tx[TX_CHROME], T3(0, FY + 30, -44), WHITE, FY);
    for (int i = 0; i < NN; i++) {
        int sz = i < 5 ? 0 : 1;
        const Target *tg = &g_inst[I_DRUMS].t[i];
        float press = down[i] ? 1.0f : hit[i];
        float z = bobv(glow[i], t) * 6.0f;
        float sc = 1.0f + 0.045f * press;
        PG_M4 ax = pg_m4_rot_x(PG_PI * 0.5f), S = pg_m4_scale(sc, 1, sc);
        float cx = tg->x, cy = tg->y;
        put(M.shell[sz], g_tx[TX_DRUMSHELL], MUL(T3(cx, cy, z - 6), MUL(ax, S)), WHITE, cy - 70);
        put(M.rim[sz], g_tx[TX_CHROME], MUL(T3(cx, cy, z + 20), MUL(ax, S)), WHITE, cy - 70);
        put(M.head[sz], g_tx[TX_DRUMHEAD], MUL(T3(cx, cy, z + 25 - 2.5f * press), MUL(ax, S)), shade(0.82f - 0.12f * press), cy - 70);
        if (!R.refl) pg3d_shine(pg_v3(cx - 15, cy + 16, z + 50), 20, 0.18f);
    }
}

static void draw_pan(const float *hit, const float *glow, const bool *down, float t)
{
    (void)glow; (void)t;
    PG_M4 tilt = MUL(T3(0, PAN_CY, -10), pg_m4_rot_x(-PAN_TILT));
    for (int k = -1; k <= 1; k++) {                                          /* tripod stand under the pan */
        float x = (float)k * 70.0f;
        put(M.cyl8, g_tx[TX_STEEL], MUL(T3(x, (FY - 70) * 0.5f, -30 - (k == 0 ? 30.0f : 0.0f)), MUL(pg_m4_rot_z(-(float)k * 0.18f), pg_m4_scale(6, (-70 - FY) * 0.5f + 12, 6))), WHITE, FY);
    }
    put(M.cyl8, g_tx[TX_STEEL], MUL(T3(0, -88, -42), MUL(pg_m4_rot_z(PG_PI * 0.5f), pg_m4_scale(5, 95, 5))), WHITE, -95);
    put(M.pan_shell, g_tx[TX_PAN], MUL(tilt, MUL(T3(0, 0, -22), pg_m4_rot_x(PG_PI * 0.5f))), WHITE, -120);
    put(M.dome, g_tx[TX_PAN], tilt, WHITE, -120);
    put(M.pan_rim, g_tx[TX_CHROME], MUL(tilt, MUL(T3(0, 0, 1), pg_m4_rot_x(PG_PI * 0.5f))), WHITE, -120);
    for (int k = 0; k <= PAN_NF; k++) {                                      /* the ding and the tone fields: real raised discs with a rim */
        float lx = 0, ly = 0, r0 = 0;
        if (k > 0) { float a = pan_ang(k); lx = cosf(a) * PAN_RR; ly = sinf(a) * PAN_RR; r0 = PAN_RR; }
        float press = down[k] ? 1.0f : hit[k];
        float h = pan_h(r0) + 1.0f - 2.5f * press;
        PG_M4 mm = MUL(tilt, T3(lx, ly, h));
        put(k ? M.pfield : M.pding, M.fieldtex, mm, shade(1.0f + 0.25f * press > 1 ? 1 : 1.0f), -120);
        put(k ? M.pring : M.pdring, g_tx[TX_BRASS], MUL(mm, MUL(T3(0, 0, 5), pg_m4_rot_x(PG_PI * 0.5f))), WHITE, -120);
        if (!R.refl) {
            PG_V3 p = pg_m4_apply(&tilt, pg_v3(lx - (k ? 8.0f : 12.0f), ly + (k ? 9.0f : 13.0f), h + 8));
            pg3d_shine(p, k ? 15.0f : 20.0f, 0.34f);
        }
    }
    for (int i = 0; i <= PAN_NF; i++) hit_glow(I_HANDPAN, i, hit[i]);
}

static void draw_kalimba(const float *hit, const float *glow, const bool *down, float t)
{
    put(M.ktrim, g_tx[TX_DARKWOOD], T3(0, -20, -20), WHITE, -140);
    put(M.kbody, g_tx[TX_KALIMBA], T3(0, -20, -14), WHITE, -140);
    put(M.hole, g_tx[TX_EBONY], MUL(T3(0, -100, 10), pg_m4_rot_x(PG_PI * 0.5f)), WHITE, -130);
    put(M.holering, g_tx[TX_BRASS], MUL(T3(0, -100, 11), pg_m4_rot_x(PG_PI * 0.5f)), WHITE, -130);
    put(M.bridge, g_tx[TX_CHROME], MUL(T3(0, -62, 13), pg_m4_rot_z(PG_PI * 0.5f)), WHITE, -70);
    put(M.bridge, g_tx[TX_CHROME], MUL(T3(0, -74, 17), pg_m4_rot_z(PG_PI * 0.5f)), WHITE, -82);
    for (int i = 0; i < NN; i++) {
        float press = down[i] ? 1.0f : hit[i];
        float ang = 0.05f * hit[i] * sinf(t * 70.0f) * hit[i] + bobv(glow[i], t) * 0.02f;
        float half = tine_len(i) * 0.5f;
        PG_M4 piv = T3(kx(i), -62, 21);
        PG_M4 m = MUL(piv, MUL(pg_m4_rot_z(ang), T3(0, half, 0)));
        put(M.tine[i], g_tx[TX_STEEL], m, shade(1.0f - 0.1f * press), -70);
        if (!R.refl) pg3d_shine(pg_v3(kx(i), -62 + 2 * half - 8, 28), 12, 0.3f);
    }
}

static void draw_marimba(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2)
        put(M.post, g_tx[TX_DARKWOOD], MUL(T3(454.0f * (float)s, (FY + 80) * 0.5f, -22), pg_m4_scale(1, (80 - FY) * 0.5f, 1)), WHITE, FY);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, 70, -22), pg_m4_scale(456, 1, 1)), WHITE, 50);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, -12, -22), pg_m4_scale(456, 1, 1)), WHITE, -20);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, FY + 40, -22), pg_m4_scale(456, 1, 1)), WHITE, FY);
    for (int i = 0; i < NN; i++) {
        float len = mar_len(i), press = down[i] ? 1.0f : hit[i];
        float bt = 18 - len * 0.5f - 4, th = len * 0.22f;
        put(M.mtube[i], g_tx[TX_CHROME], T3(kx(i), bt - th, -6), WHITE, bt - 2 * th);
        put(M.mbar[i], g_tx[TX_PADAUK], T3(kx(i), 18 + bobv(glow[i], t) * 5.0f, -10.0f * press), shade(1.0f - 0.18f * press), 0);
    }
    for (int i = 0; i < NN; i++) hit_glow(I_MARIMBA, i, hit[i]);
}

static void draw_piano(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2) {
        put(M.cyl8, g_tx[TX_CHROME], MUL(T3(410.0f * (float)s, FY + 18, -10), pg_m4_scale(8, 18, 8)), WHITE, FY);
        put(M.zfoot, g_tx[TX_EBONY], T3(410.0f * (float)s, FY + 8, -10), WHITE, FY);
    }
    put(M.pbody, g_tx[TX_EBONY], T3(0, 40, -30), WHITE, -30);
    put(M.pfall, g_tx[TX_EBONY], T3(0, 92, -26), WHITE, 80);
    for (int i = 0; i < NN; i++) {
        float press = down[i] ? 1.0f : hit[i];
        put(M.wkey, g_tx[TX_IVORY], T3(kx(i), -20 + bobv(glow[i], t) * 5.0f, 4 - 9.0f * press), shade(1.0f - 0.16f * press), -100);
    }
    static const int blk[7] = { 0, 1, 3, 4, 5, 7, 8 };
    for (int b = 0; b < 7; b++) {
        int i = blk[b];
        float press = (down[i] || down[i + 1]) ? 0.5f : 0.0f;
        put(M.bkey, g_tx[TX_EBONY], T3(kx(i) + 35, 13, 14 - 5.0f * press), WHITE, 0);
    }
    for (int i = 0; i < NN; i++) hit_glow(I_PIANO, i, hit[i]);
}

static void draw_bells(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2)
        put(M.post, g_tx[TX_DARKWOOD], MUL(T3(458.0f * (float)s, (FY + 100) * 0.5f, -20), pg_m4_scale(1.2f, (100 - FY) * 0.5f, 1.2f)), WHITE, FY);
    put(M.brail, g_tx[TX_DARKWOOD], T3(0, 92, -20), WHITE, 60);
    for (int i = 0; i < NN; i++) {
        float len = bell_len(i), press = down[i] ? 1.0f : hit[i];
        float ang = 0.14f * hit[i] * sinf(t * 7.0f + (float)i) + bobv(glow[i], t) * 0.03f;
        PG_M4 piv = T3(kx(i), 78, 0);
        put(M.btube[i], g_tx[TX_CHROME], MUL(piv, MUL(pg_m4_rot_z(ang), T3(0, -len * 0.5f, 0))), shade(1.0f - 0.12f * press), 78 - len);
        if (!R.refl) put(M.cyl8, g_tx[TX_STEEL], MUL(T3(kx(i), 86, -10), pg_m4_scale(1.6f, 10, 1.6f)), WHITE, 60);
    }
    for (int i = 0; i < NN; i++) hit_glow(I_BELLS, i, hit[i]);
}

static void draw_xylo(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2) {                                       /* chrome frame on four legs with wheels */
        for (int f = 0; f < 2; f++) {
            float z = f ? 22.0f : -26.0f;
            put(M.cyl8, g_tx[TX_CHROME], MUL(T3(450.0f * (float)s, (FY - 62) * 0.5f, z), MUL(pg_m4_rot_z(-0.06f * (float)s), pg_m4_scale(6, (62 + 130) * 0.5f, 6))), WHITE, FY);
            put(M.ball, g_tx[TX_CHROME], MUL(T3(458.0f * (float)s, FY + 7, z), pg_m4_scale(9, 9, 9)), WHITE, FY);
        }
        put(M.ball, g_tx[TX_CHROME], MUL(T3(450.0f * (float)s, 66, 0), pg_m4_scale(11, 11, 22)), WHITE, 60);
    }
    put(M.railbox, g_tx[TX_CHROME], MUL(T3(0, FY + 26, 22), pg_m4_scale(452, 0.8f, 0.8f)), WHITE, FY);
    put(M.railbox, g_tx[TX_CHROME], MUL(T3(0, 66, 22), pg_m4_scale(452, 0.7f, 0.7f)), WHITE, 60);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, 50, -16), pg_m4_scale(456, 1.3f, 1)), WHITE, 40);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, -62, -16), pg_m4_scale(456, 1.3f, 1)), WHITE, -70);
    for (int i = 0; i < NN; i++) {
        float press = down[i] ? 1.0f : hit[i];
        put(M.xbar[i], g_tx[TX_ROSEWOOD], T3(kx(i), -5 + bobv(glow[i], t) * 5.0f, -10.0f * press), shade(1.0f - 0.18f * press), -90);
    }
    if (!R.refl) {                                                           /* the cord that threads the bars */
        for (int c = 0; c < 2; c++) {
            float y0 = -5 + (c ? -1.0f : 1.0f) * 0.33f * xy_len(0), y1 = -5 + (c ? -1.0f : 1.0f) * 0.33f * xy_len(9);
            float x0 = kx(0) - 30, x1 = kx(9) + 30, ang = atan2f(y1 - y0, x1 - x0), len = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0));
            put(M.cord, g_tx[TX_DARKWOOD], MUL(T3((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 11.5f), MUL(pg_m4_rot_z(ang + PG_PI * 0.5f), pg_m4_scale(2.0f, len * 0.5f, 2.0f))), pg_rgb(230, 70, 60), 0);
        }
    }
    for (int i = 0; i < NN; i++) hit_glow(I_XYLO, i, hit[i]);
}

static void draw_zither(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2) put(M.zfoot, g_tx[TX_DARKWOOD], T3(410.0f * (float)s, FY + 14, -4), WHITE, FY);
    put(M.ztrim, g_tx[TX_DARKWOOD], T3(0, -12, -10), WHITE, -110);
    put(M.zbody, g_tx[TX_ZITHER], T3(0, -12, -4), WHITE, -110);
    put(M.hole, g_tx[TX_EBONY], MUL(T3(0, -100, 19), pg_m4_rot_x(PG_PI * 0.5f)), WHITE, -110);
    put(M.holering, g_tx[TX_BRASS], MUL(T3(0, -100, 20), pg_m4_rot_x(PG_PI * 0.5f)), WHITE, -110);
    if (R.refl) return;
    for (int i = 0; i < NN; i++) {
        float len = str_len(i), press = down[i] ? 1.0f : hit[i];
        float top = -85 + len;
        put(M.peg, g_tx[TX_BRASS], MUL(T3(kx(i), top + 12, 24), pg_m4_rot_x(PG_PI * 0.5f)), WHITE, 0);
        for (int k = 0; k < 3; k++) {                                        /* a vibrating string, drawn as a blur of three */
            float amp = 7.0f * hit[i] * hit[i] * sinf(t * 90.0f + (float)k * 2.1f), a = k == 0 ? 1.0f : 0.55f;
            float bob = bobv(glow[i], t) * 3.0f;
            PG_M4 m = MUL(T3(kx(i) + amp + (k == 1 ? 1.5f : 0.0f), -85 + len * 0.5f + bob, 25 + (float)k * 0.2f), pg_m4_scale(1.8f + press * 0.8f, len * 0.5f, 1));
            put(M.zstring, g_tx[TX_STEEL], m, shade(a * (0.85f + 0.15f * press)), 0);
        }
    }
    for (int i = 0; i < NN; i++) hit_glow(I_ZITHER, i, hit[i]);
}

void inst_render(int inst, float xoff, const float *hit, const float *glow, const bool *down, bool refl, float t)
{
    R.refl = refl; R.t = t;
    if (refl) {
        PG_M4 mir = MUL(T3(0, FY, 0), MUL(pg_m4_scale(1, -1, 1), T3(0, -FY, 0)));
        R.pre = MUL(T3(xoff, 0, 0), mir);
        R.fl = PG3D_BG | PG3D_TWOSIDED;
    } else { R.pre = T3(xoff, 0, 0); R.fl = 0; }
    switch (inst) {
    case I_SAX: draw_sax(hit, glow, down, t); break;
    case I_DRUMS: draw_drums(hit, glow, down, t); break;
    case I_HANDPAN: draw_pan(hit, glow, down, t); break;
    case I_KALIMBA: draw_kalimba(hit, glow, down, t); break;
    case I_MARIMBA: draw_marimba(hit, glow, down, t); break;
    case I_PIANO: draw_piano(hit, glow, down, t); break;
    case I_BELLS: draw_bells(hit, glow, down, t); break;
    case I_XYLO: draw_xylo(hit, glow, down, t); break;
    default: draw_zither(hit, glow, down, t); break;
    }
    if (!refl) {
        for (int i = 0; i < g_inst[inst].n; i++) {
            if (xoff != 0) break;
            glow_cue(inst, i, glow[i], t);
            if (inst == I_SAX || inst == I_DRUMS) hit_glow(inst, i, hit[i]);
        }
    }
    (void)lerpf;
}
