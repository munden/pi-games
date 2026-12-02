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
static float kx(int i) { return -315.0f + 70.0f * (float)i; }

static struct {
    /* sax */  PG_Mesh *sax_tube, *key, *keyring, *cyl8, *flange;
    /* drums */ PG_Mesh *shell[2], *head[2], *rim[2], *rail;
    /* pan */  PG_Mesh *dome, *pan_shell, *leg;
    /* kalimba */ PG_Mesh *kbody, *tine[NN], *bridge;
    /* bars */ PG_Mesh *xbar[NN], *mbar[NN], *mtube[NN], *post, *crossbar, *railbox;
    /* piano */ PG_Mesh *wkey, *bkey, *pbody, *pfall;
    /* bells */ PG_Mesh *btube[NN], *brail;
    /* zither */ PG_Mesh *zbody, *zstring, *peg, *zfoot;
    PG_Tex panface;
} M;

static float xy_len(int i) { return 232.0f - 12.2f * (float)i; }
static float mar_len(int i) { return 240.0f - 12.5f * (float)i; }
static float bell_len(int i) { return 270.0f - 13.3f * (float)i; }
static float tine_len(int i) { return 235.0f - 10.0f * (float)i; }
static float str_len(int i) { return 255.0f - 11.0f * (float)i; }

static float pan_ang(int k) { return (200.0f - 40.0f * (float)(k - 1)) * PG_PI / 180.0f; }
#define PAN_CX 0.0f
#define PAN_CY 45.0f
#define PAN_R 205.0f
#define PAN_TILT 0.30f           /* radians the face leans back */

static PG_Tex paint_panface(void)
{
    PG_Image *im = pg_img_new(128, 128, 0xFF5A5A62u);
    pg_img_gradient_radial(im, 52, 48, 96, 0xFF9AA0AAu, 0xFF2E3038u);
    for (int i = 0; i < 700; i++) {                                            /* hammered dimples */
        uint32_t h = (uint32_t)i * 2654435761u; float x = (float)(h & 127), y = (float)((h >> 8) & 127), r = 1.0f + (float)((h >> 17) & 3) * 0.5f;
        pg_img_disc(im, x, y, r, (i & 1) ? 0x30FFE8C0u : 0x30201008u);
    }
    float s = 128.0f / (2.0f * PAN_R);
    for (int k = 1; k <= 9; k++) {
        float a = pan_ang(k), fx = 64 + cosf(a) * 140 * s, fy = 64 - sinf(a) * 140 * s;
        pg_img_disc(im, fx, fy, 16.0f, 0xFFE0BC84u);
        pg_img_disc(im, fx, fy, 14.0f, 0xFF6A5440u);
        pg_img_gradient_radial(im, fx - 3, fy - 3, 13, 0x66FFE8C0u, 0x00000000u);
        pg_img_ring(im, fx, fy, 10, 1.2f, 0x55E8C890u);
    }
    pg_img_disc(im, 64, 64, 22, 0xFFE0BC84u);
    pg_img_disc(im, 64, 64, 20, 0xFF74583Eu);
    pg_img_gradient_radial(im, 60, 60, 19, 0x88FFE8C0u, 0x00000000u);
    pg_img_ring(im, 64, 64, 8, 1.5f, 0x66E8C890u);
    pg_img_ring(im, 64, 64, 61, 3, 0xFF3A2A1Cu);
    PG_Tex t = pg3d_texture(im); pg_img_free(im); return t;
}

/* ------------------------------------------------------------ init */
void inst_init(void)
{
    memset(&M, 0, sizeof M);
    /* ---- sax: path x, y, radius */
    static const float path[][3] = {
        { -415, 100, 66 }, { -408, 70, 54 }, { -392, 38, 47 }, { -365, 8, 43 }, { -330, -14, 42 }, { -250, -22, 41 }, { -120, -22, 40 }, { 0, -22, 39 },
        { 120, -22, 38 }, { 250, -22, 37 }, { 330, -20, 36 }, { 372, -4, 33 }, { 398, 30, 29 }, { 406, 74, 25 }, { 398, 118, 21 }, { 372, 156, 18 },
        { 334, 182, 16 }, { 296, 198, 14 }, { 262, 206, 12 }, { 240, 210, 10 } };
    float ctl[20][3], pathw[60][3]; int pn = 0;                     /* widen the body, then Catmull-Rom smooth the path */
    for (int i = 0; i < 20; i++) { ctl[i][0] = path[i][0]; ctl[i][1] = path[i][1]; ctl[i][2] = path[i][2] * (i < 12 ? 1.2f : 1.0f) * (i < 4 ? 1.12f : 1.0f); }
    for (int i = 0; i < 19; i++) {
        const float *p0 = ctl[i > 0 ? i - 1 : 0], *p1 = ctl[i], *p2 = ctl[i + 1], *p3 = ctl[i < 18 ? i + 2 : 19];
        for (int k = 0; k < 2; k++) {
            float u = (float)k * 0.5f, u2 = u * u, u3 = u2 * u;
            for (int c = 0; c < 3; c++) pathw[pn][c] = 0.5f * ((2 * p1[c]) + (-p0[c] + p2[c]) * u + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * u2 + (-p0[c] + 3 * p1[c] - 3 * p2[c] + p3[c]) * u3);
            pn++;
        }
    }
    for (int c = 0; c < 3; c++) pathw[pn][c] = ctl[19][c];
    pn++;
    M.sax_tube = mesh_tube((const float (*)[3])pathw, pn, 16);
    M.key = pg_mesh_cylinder(25, 6, 14); M.keyring = pg_mesh_cylinder(31, 5, 14); M.cyl8 = pg_mesh_cylinder(1, 1, 10); M.flange = pg_mesh_cylinder(34, 4, 14);
    /* ---- drums */
    static const float dr[2] = { 64, 52 };
    for (int i = 0; i < 2; i++) {
        M.shell[i] = pg_mesh_cylinder(dr[i], 30, 16); M.head[i] = pg_mesh_cylinder(dr[i] - 2, 3, 16); M.rim[i] = pg_mesh_cylinder(dr[i] + 5, 5, 16);
    }
    M.rail = pg_mesh_bevel_box(345, 8, 8, 4);
    /* ---- handpan */
    M.dome = mesh_dome(PAN_R, 36, 8, 28); M.pan_shell = pg_mesh_cylinder(PAN_R, 38, 28); M.leg = pg_mesh_cylinder(1, 1, 10);
    M.panface = paint_panface();
    /* ---- kalimba */
    M.kbody = pg_mesh_bevel_box(388, 160, 24, 14);
    for (int i = 0; i < NN; i++) M.tine[i] = pg_mesh_bevel_box(12, tine_len(i) * 0.5f, 3.5f, 2.5f);
    M.bridge = pg_mesh_cylinder(8, 380, 10);
    /* ---- xylophone / marimba / bells */
    for (int i = 0; i < NN; i++) {
        M.xbar[i] = pg_mesh_bevel_box(31, xy_len(i) * 0.5f, 10, 6);
        M.mbar[i] = pg_mesh_bevel_box(31, mar_len(i) * 0.5f, 11, 7);
        M.mtube[i] = pg_mesh_cylinder(24, mar_len(i) * 0.26f + 6, 12);
        M.btube[i] = pg_mesh_cylinder(19, bell_len(i) * 0.5f, 14);
    }
    M.post = pg_mesh_bevel_box(14, 1, 14, 5); M.crossbar = pg_mesh_bevel_box(1, 7, 7, 3); M.railbox = pg_mesh_bevel_box(1, 8, 9, 4);
    M.brail = pg_mesh_bevel_box(395, 12, 14, 5);
    /* ---- piano */
    M.wkey = pg_mesh_bevel_box(33, 112, 9, 4); M.bkey = pg_mesh_bevel_box(20, 62, 13, 5);
    M.pbody = pg_mesh_bevel_box(398, 100, 24, 12); M.pfall = pg_mesh_bevel_box(405, 20, 20, 10);
    /* ---- zither */
    M.zbody = pg_mesh_bevel_box(398, 150, 22, 14); M.zstring = pg_mesh_quad(1, 1); M.peg = pg_mesh_cylinder(7, 12, 8); M.zfoot = pg_mesh_bevel_box(30, 14, 22, 8);

    /* ---- targets */
    InstInfo *I;
    I = &g_inst[I_SAX]; I->name = "Alto Sax"; I->n = NN; I->drag = true; I->held = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), -22, 36, 38, 1 };
    I = &g_inst[I_DRUMS]; I->name = "Tuned Drums"; I->n = NN;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ -280.0f + 140.0f * (float)(i % 5), i < 5 ? -50.0f : 98.0f, i < 5 ? 62.0f : 52.0f, i < 5 ? 62.0f : 52.0f, 1 };
    I = &g_inst[I_HANDPAN]; I->name = "Handpan"; I->n = NN;
    I->t[0] = (Target){ PAN_CX, PAN_CY, 58, 56, 1 };
    for (int k = 1; k < NN; k++) {
        float a = pan_ang(k);
        I->t[k] = (Target){ PAN_CX + cosf(a) * 140.0f, PAN_CY + sinf(a) * 140.0f * cosf(PAN_TILT), 47, 45, 1 };
    }
    I = &g_inst[I_KALIMBA]; I->name = "Kalimba"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), -52.0f + tine_len(i) * 0.5f, 35, tine_len(i) * 0.5f, 0 };
    I = &g_inst[I_MARIMBA]; I->name = "Marimba"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), 108, 35, mar_len(i) * 0.5f, 0 };
    I = &g_inst[I_PIANO]; I->name = "Piano"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), 20, 35, 112, 0 };
    I = &g_inst[I_BELLS]; I->name = "Tubular Bells"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), 160 - bell_len(i) * 0.5f, 35, bell_len(i) * 0.5f, 0 };
    I = &g_inst[I_XYLO]; I->name = "Xylophone"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), 30, 35, xy_len(i) * 0.5f, 0 };
    I = &g_inst[I_ZITHER]; I->name = "Zither"; I->n = NN; I->drag = true;
    for (int i = 0; i < NN; i++) I->t[i] = (Target){ kx(i), -78.0f + str_len(i) * 0.5f, 35, str_len(i) * 0.5f, 0 };
}

void inst_shutdown(void)
{
    PG_Mesh **p = (PG_Mesh **)&M;
    size_t n = (offsetof(__typeof__(M), panface)) / sizeof(PG_Mesh *);
    for (size_t i = 0; i < n; i++) if (p[i]) pg_mesh_free(p[i]);
    memset(&M, 0, sizeof M);
}

int inst_hit_test(int inst, float wx, float wy)
{
    const InstInfo *I = &g_inst[inst];
    int best = -1; float bs = 1.0f;
    for (int i = 0; i < I->n; i++) {
        const Target *t = &I->t[i];
        float dx = fabsf(wx - t->x) / (t->rx + 10.0f), dy = fabsf(wy - t->y) / (t->ry + 10.0f), s;
        if (t->shape == 1) s = sqrtf(dx * dx + dy * dy); else s = dx > dy ? dx : dy;
        if (inst == I_PIANO || inst == I_XYLO || inst == I_MARIMBA) s = dx > dy * 0.0f ? dx : dy;
        if (s <= bs) { bs = s; best = i; }
    }
    return best;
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
        { 340, 36, 160, 0 }, { 330, 70, 260, -10 }, { 150, 70, 300, 0 }, { 300, 40, 250, 0 }, { 360, 40, 280, 0 },
        { 340, 50, 200, 0 }, { 360, 40, 300, 0 }, { 340, 40, 250, 0 }, { 340, 50, 220, 0 } };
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
    put(M.sax_tube, g_tx[TX_BRASS], T3(0, 0, 0), WHITE, -70);
    for (int s = -1; s <= 1; s += 2) {                                       /* cradle stands */
        float x = s < 0 ? -220.0f : 215.0f;
        put(M.cyl8, g_tx[TX_STEEL], MUL(T3(x, FY + 40, 0), pg_m4_scale(6, 44, 6)), WHITE, FY);
        put(M.flange, g_tx[TX_STEEL], T3(x, FY + 3, 0), WHITE, FY);
        put(M.cyl8, g_tx[TX_BRASS], MUL(T3(x, -62, 0), MUL(pg_m4_rot_z(PG_PI * 0.5f), pg_m4_scale(5, 26, 5))), WHITE, -70);
    }
    if (R.refl) return;
    for (int i = 0; i < NN; i++) {
        float rad = 40.0f;
        for (int k = 0; k < 3; k++) { (void)k; }
        float z = 49.0f - 7.0f * hit[i] + bobv(glow[i], t) * 5.0f;
        float press = down[i] ? 1.0f : hit[i];
        PG_M4 up = pg_m4_rot_x(PG_PI * 0.5f);
        put(M.keyring, g_tx[TX_BRASS], MUL(T3(kx(i), -22, z - 4), up), WHITE, 0);
        put(M.key, g_tx[TX_PEARL], MUL(T3(kx(i), -22, z), up), shade(1.0f - 0.25f * press), 0);
        pg3d_shine(pg_v3(kx(i), -22, z + 2), 22, 0.35f * (1.0f - press));
        (void)rad;
    }
}

static void draw_drums(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2) {                                       /* stand: two rails and legs */
        put(M.cyl8, g_tx[TX_CHROME], MUL(T3(345.0f * (float)s, FY + 120, -44), pg_m4_scale(8, 120, 8)), WHITE, FY);
    }
    put(M.rail, g_tx[TX_CHROME], T3(0, 20, -44), WHITE, 20);
    put(M.rail, g_tx[TX_CHROME], T3(0, 175, -44), WHITE, 150);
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
        if (!R.refl) pg3d_shine(pg_v3(cx - 18, cy + 20, z + 50), 22, 0.18f);
    }
}

static void draw_pan(const float *hit, const float *glow, const bool *down, float t)
{
    (void)glow; (void)t; (void)down;
    PG_M4 tilt = MUL(T3(PAN_CX, PAN_CY, -10), pg_m4_rot_x(-PAN_TILT));
    for (int k = -1; k <= 1; k++) {                                          /* tripod stand */
        float x = (float)k * 120.0f;
        put(M.cyl8, g_tx[TX_STEEL], MUL(T3(x, FY + 60, -30 - (k == 0 ? 40.0f : 0.0f)), MUL(pg_m4_rot_z(-(float)k * 0.22f), pg_m4_scale(7, 100, 7))), WHITE, FY);
    }
    put(M.pan_shell, g_tx[TX_PAN], MUL(tilt, MUL(T3(0, 0, -40), pg_m4_rot_x(PG_PI * 0.5f))), WHITE, -100);
    put(M.dome, M.panface, tilt, WHITE, -100);
    if (!R.refl) pg3d_shine(pg_v3(-60, PAN_CY + 80, 40), 70, 0.22f);
    for (int i = 0; i < NN; i++) hit_glow(I_HANDPAN, i, hit[i]);
}

static void draw_kalimba(const float *hit, const float *glow, const bool *down, float t)
{
    put(M.kbody, g_tx[TX_KALIMBA], T3(0, 20, -14), WHITE, -140);
    put(M.bridge, g_tx[TX_STEEL], MUL(T3(0, -58, 13), pg_m4_rot_z(PG_PI * 0.5f)), WHITE, -66);
    put(M.bridge, g_tx[TX_STEEL], MUL(T3(0, -68, 17), pg_m4_rot_z(PG_PI * 0.5f)), WHITE, -76);
    for (int s = -1; s <= 1; s += 2) put(M.zfoot, g_tx[TX_DARKWOOD], T3(300.0f * (float)s, FY + 12, -10), WHITE, FY);
    for (int i = 0; i < NN; i++) {
        float press = down[i] ? 1.0f : hit[i];
        float ang = 0.05f * hit[i] * sinf(t * 70.0f) * hit[i] + bobv(glow[i], t) * 0.02f;
        float half = tine_len(i) * 0.5f;
        PG_M4 piv = T3(kx(i), -52, 21);
        PG_M4 m = MUL(piv, MUL(pg_m4_rot_z(ang), T3(0, half, 0)));
        put(M.tine[i], g_tx[TX_STEEL], m, shade(1.0f - 0.1f * press), -60);
        if (!R.refl) pg3d_shine(pg_v3(kx(i), -52 + 2 * half - 8, 28), 12, 0.3f);
    }
}

static void draw_marimba(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2) {
        put(M.post, g_tx[TX_DARKWOOD], MUL(T3(388.0f * (float)s, (FY + 190) * 0.5f, -22), pg_m4_scale(1, (190 - FY) * 0.5f, 1)), WHITE, FY);
    }
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, 178, -22), pg_m4_scale(390, 1, 1)), WHITE, 150);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, 44, -22), pg_m4_scale(390, 1, 1)), WHITE, 30);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, FY + 40, -22), pg_m4_scale(390, 1, 1)), WHITE, FY);
    for (int i = 0; i < NN; i++) {
        float len = mar_len(i), press = down[i] ? 1.0f : hit[i];
        float bt = 108 - len * 0.5f - 6;
        float th = len * 0.26f + 6;
        put(M.mtube[i], g_tx[TX_CHROME], T3(kx(i), bt - th, -6), WHITE, bt - 2 * th);
        put(M.mbar[i], g_tx[TX_PADAUK], T3(kx(i), 108 + bobv(glow[i], t) * 5.0f, -10.0f * press), shade(1.0f - 0.18f * press), 50);
    }
    for (int i = 0; i < NN; i++) hit_glow(I_MARIMBA, i, hit[i]);
}

static void draw_piano(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2) {
        put(M.cyl8, g_tx[TX_CHROME], MUL(T3(340.0f * (float)s, FY + 30, -10), pg_m4_scale(8, 30, 8)), WHITE, FY);
        put(M.zfoot, g_tx[TX_EBONY], T3(340.0f * (float)s, FY + 8, -10), WHITE, FY);
    }
    put(M.pbody, g_tx[TX_EBONY], T3(0, 70, -30), WHITE, -30);
    put(M.pfall, g_tx[TX_EBONY], T3(0, 168, -26), WHITE, 140);
    for (int i = 0; i < NN; i++) {
        float press = down[i] ? 1.0f : hit[i];
        put(M.wkey, g_tx[TX_IVORY], T3(kx(i), 20 + bobv(glow[i], t) * 5.0f, 4 - 9.0f * press), shade(1.0f - 0.16f * press), -100);
    }
    static const int blk[7] = { 0, 1, 3, 4, 5, 7, 8 };
    for (int b = 0; b < 7; b++) {
        int i = blk[b];
        float press = (down[i] || down[i + 1]) ? 0.5f : 0.0f;
        put(M.bkey, g_tx[TX_EBONY], T3(kx(i) + 35, 70, 14 - 5.0f * press), WHITE, 0);
    }
    for (int i = 0; i < NN; i++) hit_glow(I_PIANO, i, hit[i]);
}

static void draw_bells(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2)
        put(M.post, g_tx[TX_DARKWOOD], MUL(T3(400.0f * (float)s, (FY + 205) * 0.5f, -20), pg_m4_scale(1.2f, (205 - FY) * 0.5f, 1.2f)), WHITE, FY);
    put(M.brail, g_tx[TX_DARKWOOD], T3(0, 192, -20), WHITE, 150);
    for (int i = 0; i < NN; i++) {
        float len = bell_len(i), press = down[i] ? 1.0f : hit[i];
        float ang = 0.14f * hit[i] * sinf(t * 7.0f + (float)i) + bobv(glow[i], t) * 0.03f;
        PG_M4 piv = T3(kx(i), 168, 0);
        put(M.btube[i], g_tx[TX_CHROME], MUL(piv, MUL(pg_m4_rot_z(ang), T3(0, -len * 0.5f, 0))), shade(1.0f - 0.12f * press), 168 - len);
        if (!R.refl) put(M.cyl8, g_tx[TX_STEEL], MUL(T3(kx(i), 180, -10), pg_m4_scale(1.6f, 14, 1.6f)), WHITE, 150);
    }
    for (int i = 0; i < NN; i++) hit_glow(I_BELLS, i, hit[i]);
}

static void draw_xylo(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2) {                                       /* chrome frame on four legs */
        for (int f = 0; f < 2; f++) {
            float z = f ? 22.0f : -26.0f;
            put(M.cyl8, g_tx[TX_CHROME], MUL(T3(372.0f * (float)s, (FY - 70) * 0.5f + 20, z), MUL(pg_m4_rot_z(-0.07f * (float)s), pg_m4_scale(7, (70 + 100) * 0.5f, 7))), WHITE, FY);
        }
    }
    put(M.railbox, g_tx[TX_CHROME], MUL(T3(0, FY + 24, 22), pg_m4_scale(374, 0.8f, 0.8f)), WHITE, FY);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, 100, -16), pg_m4_scale(388, 1.3f, 1)), WHITE, 90);
    put(M.railbox, g_tx[TX_DARKWOOD], MUL(T3(0, -48, -16), pg_m4_scale(388, 1.3f, 1)), WHITE, -60);
    put(M.railbox, g_tx[TX_STEEL], MUL(T3(0, 150, -16), pg_m4_scale(388, 0.5f, 0.6f)), WHITE, 140);
    for (int i = 0; i < NN; i++) {
        float press = down[i] ? 1.0f : hit[i];
        put(M.xbar[i], g_tx[TX_ROSEWOOD], T3(kx(i), 30 + bobv(glow[i], t) * 5.0f, -10.0f * press), shade(1.0f - 0.18f * press), -90);
    }
    for (int i = 0; i < NN; i++) hit_glow(I_XYLO, i, hit[i]);
}

static void draw_zither(const float *hit, const float *glow, const bool *down, float t)
{
    for (int s = -1; s <= 1; s += 2) put(M.zfoot, g_tx[TX_DARKWOOD], T3(320.0f * (float)s, FY + 18, -4), WHITE, FY);
    put(M.zbody, g_tx[TX_ZITHER], T3(0, 35, -4), WHITE, -90);
    if (R.refl) return;
    for (int i = 0; i < NN; i++) {
        float len = str_len(i), press = down[i] ? 1.0f : hit[i];
        float top = -78 + len;
        put(M.peg, g_tx[TX_BRASS], MUL(T3(kx(i), top + 12, 24), pg_m4_rot_x(PG_PI * 0.5f)), WHITE, 0);
        for (int k = 0; k < 3; k++) {                                        /* a vibrating string, drawn as a blur of three */
            float amp = 7.0f * hit[i] * hit[i] * sinf(t * 90.0f + (float)k * 2.1f), a = k == 0 ? 1.0f : 0.55f;
            float bob = bobv(glow[i], t) * 3.0f;
            PG_M4 m = MUL(T3(kx(i) + amp + (k == 1 ? 1.5f : 0.0f), -78 + len * 0.5f + bob, 25 + (float)k * 0.2f), pg_m4_scale(1.8f + press * 0.8f, len * 0.5f, 1));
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
