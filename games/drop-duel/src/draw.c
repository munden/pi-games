/* draw.c - the picture: painted textures, bevelled tiles, capsules, germ sprites, the room behind the
 * wells, panels, the block-letter logo and sparks. Everything is drawn with pg3d at z ~ 0 so the canvas
 * maps 1:1 to the plane of the wells and the 2D text lines up with the 3D panels. */
#include "dd.h"

#define WX(cx) ((cx) - PG_W * 0.5f)                /* canvas x -> world x on the z=0 plane */
#define WY(cy) (PG_H * 0.5f - (cy))

static const uint32_t PIECE_RGB[8] = { 0xB04CE0, 0x3C6CF0, 0xF0443C, 0xF8C828, 0x4CD050, 0xF88C28, 0x30D0E8, 0x8C8C9C };
static const uint32_t GERM_RGB[3] = { 0xFF8A1E, 0x26C6F0, 0xE8409C };

static PG_Tex t_tile[8], t_pill[3], t_germ[3][2], t_wall, t_floor, t_grid_b, t_grid_g, t_metal, t_panel;
static PG_Mesh *m_tile, *m_pill, *m_ball, *m_wall, *m_floor, *m_cube;
static PG_Mesh *m_post_b, *m_base_b, *m_post_g, *m_base_g, *m_grid_b, *m_grid_g;

typedef struct { int w, h; PG_Mesh *m; } Plaque;
#define MAX_PLAQUES 32
static Plaque plaques[MAX_PLAQUES];

typedef struct { PG_V3 p, v; float life, max, size; PG_Color c; } Spark;
#define MAX_SPARKS 420
static Spark sparks[MAX_SPARKS];
static int spark_next;

PG_Color dd_piece_color(int piece) { return pg_hex(PIECE_RGB[piece < 0 ? 0 : piece > 7 ? 7 : piece]); }
PG_Color dd_germ_color(int c)      { return pg_hex(GERM_RGB[c < 0 ? 0 : c > 2 ? 2 : c]); }

/* ---------------------------------------------------------------- textures */
static PG_Tex finish_tex(PG_Image *im)
{
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static PG_Tex paint_tile(uint32_t rgb, bool junk)
{
    uint32_t base = PG_RGB24(rgb);
    PG_Image *im = pg_img_new(32, 32, base);
    pg_img_gradient_v(im, 0, 0, 32, 32, pg_argb_scale(base, 1.25f), pg_argb_scale(base, 0.75f));
    pg_img_frame(im, 0, 0, 32, 32, 1, pg_argb_scale(base, 0.55f));
    pg_img_frame(im, 1, 1, 30, 30, 3, pg_argb_scale(base, 1.12f));
    if (junk) {
        pg_img_rect(im, 6, 6, 20, 20, pg_argb_scale(base, 0.85f));
        for (int i = 0; i < 4; i++) pg_img_disc(im, 9.0f + (float)(i % 2) * 14.0f, 9.0f + (float)(i / 2) * 14.0f, 2.2f, pg_argb_scale(base, 1.4f));
        pg_img_line(im, 9, 16, 23, 16, 1.5f, pg_argb_scale(base, 0.6f));
    } else {
        pg_img_gradient_v(im, 7, 7, 18, 18, pg_argb_scale(base, 1.45f), pg_argb_scale(base, 0.95f));
        pg_img_frame(im, 7, 7, 18, 18, 1, pg_argb_scale(base, 0.8f));
        pg_img_disc(im, 11.5f, 11.5f, 2.6f, PG_ARGB(220, 255, 255, 255));
    }
    pg_img_noise(im, 6, rgb);
    return finish_tex(im);
}

static PG_Tex paint_pill(uint32_t rgb)
{
    uint32_t base = PG_RGB24(rgb);
    PG_Image *im = pg_img_new(32, 32, pg_argb_scale(base, 0.7f));
    pg_img_gradient_radial(im, 16, 16, 17, pg_argb_scale(base, 1.5f), pg_argb_scale(base, 0.75f));
    pg_img_ring(im, 16, 16, 9.5f, 1.6f, PG_ARGB(110, 255, 255, 255));
    pg_img_disc(im, 16, 16, 3.0f, PG_ARGB(200, 255, 255, 255));
    return finish_tex(im);
}

/* a one-eyed germ: three body shapes so they read apart without the colour too */
static PG_Tex paint_germ(int type, int frame)
{
    uint32_t base = PG_RGB24(GERM_RGB[type]);
    uint32_t dark = pg_argb_scale(base, 0.45f), light = pg_argb_scale(base, 1.45f);
    PG_Image *im = pg_img_new(64, 64, 0x00000000u);
    if (type == 0) {
        pg_img_star(im, 32, 33, 30, 21, 11, frame ? 0.15f : 0.0f, dark);
        pg_img_star(im, 32, 33, 27, 19, 11, frame ? 0.15f : 0.0f, base);
    } else if (type == 1) {
        for (int i = 0; i < 7; i++) {
            float a = (float)i * PG_TAU / 7.0f + (frame ? 0.2f : 0.0f);
            pg_img_disc(im, 32 + cosf(a) * 21, 33 + sinf(a) * 21, 8.5f, dark);
            pg_img_disc(im, 32 + cosf(a) * 21, 33 + sinf(a) * 21, 7.0f, base);
        }
        pg_img_disc(im, 32, 33, 23, dark);
    } else {
        for (int i = 0; i < 3; i++) {                  /* three stubby horns */
            float hx = 18.0f + (float)i * 14.0f, hy = frame ? 9.0f : 11.0f;
            pg_img_disc(im, hx, hy, 6.0f, dark);
            pg_img_disc(im, hx, hy, 4.5f, light);
        }
        pg_img_disc(im, 32, 36, 26, dark);
    }
    pg_img_gradient_radial(im, 28, 28, 23, light, base);
    /* re-cut the body outline the radial fill painted over */
    if (type == 1 || type == 2) {
        for (int y = 0; y < 64; y++)
            for (int x = 0; x < 64; x++) {
                float dx = (float)x - 32.0f, dy = (float)y - (type == 2 ? 36.0f : 33.0f);
                float r = type == 2 ? 24.5f : 21.5f;
                uint32_t *p = &im->px[y * 64 + x];
                if (dx * dx + dy * dy > r * r && dx * dx + dy * dy < (r + 1.6f) * (r + 1.6f)) *p = dark;
            }
    }
    for (int y = 0; y < 64; y++)                       /* keep the outside transparent */
        for (int x = 0; x < 64; x++) {
            float dx = (float)x - 32.0f, dy = (float)y - 33.0f;
            if (dx * dx + dy * dy > 31.5f * 31.5f) im->px[y * 64 + x] = 0;
        }
    float ex = frame ? 34.0f : 30.0f;
    pg_img_disc(im, 32, 31, 11.5f, PG_RGB24(0x1A1020));
    pg_img_disc(im, 32, 31, 10.0f, PG_RGB24(0xFFFBEE));
    pg_img_disc(im, ex, 32, 5.5f, pg_argb_scale(base, 0.6f));
    pg_img_disc(im, ex, 32, 3.2f, PG_RGB24(0x140C18));
    pg_img_disc(im, ex - 2.0f, 29.5f, 1.6f, 0xFFFFFFFFu);
    pg_img_line(im, 26, 47, 38, 47, 2.2f, PG_RGB24(0x1A1020));
    pg_img_ps1(im);
    for (int i = 0; i < 64 * 64; i++) if ((im->px[i] >> 24) < 128) im->px[i] = 0;   /* crisp sprite edge */
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

static PG_Tex paint_wall(void)
{
    PG_Image *im = pg_img_new(64, 64, PG_RGB24(0x1C1A3A));
    pg_img_gradient_v(im, 0, 0, 64, 64, PG_RGB24(0x2A2654), PG_RGB24(0x17152E));
    pg_img_frame(im, 0, 0, 64, 64, 2, PG_RGB24(0x0E0C1E));
    pg_img_frame(im, 2, 2, 60, 60, 1, PG_RGB24(0x3A3570));
    pg_img_rect(im, 10, 10, 44, 44, PG_RGB24(0x221F46));
    pg_img_frame(im, 10, 10, 44, 44, 1, PG_RGB24(0x13112A));
    pg_img_disc(im, 32, 32, 6, PG_RGB24(0x2E2A60));
    pg_img_noise(im, 8, 5);
    return finish_tex(im);
}

static PG_Tex paint_floor(void)
{
    PG_Image *im = pg_img_new(64, 64, 0);
    pg_img_checker(im, 32, PG_RGB24(0x2B2448), PG_RGB24(0x221C3A));
    pg_img_frame(im, 0, 0, 64, 64, 1, PG_RGB24(0x3C3466));
    pg_img_noise(im, 6, 9);
    return finish_tex(im);
}

static PG_Tex paint_grid(uint32_t rgb)
{
    uint32_t base = PG_RGB24(rgb);
    PG_Image *im = pg_img_new(32, 32, base);
    pg_img_gradient_v(im, 0, 0, 32, 32, pg_argb_scale(base, 1.1f), pg_argb_scale(base, 0.9f));
    uint32_t line = pg_argb_scale(base, 1.6f);
    pg_img_rect(im, 0, 0, 32, 1, line); pg_img_rect(im, 0, 16, 32, 1, line);
    pg_img_rect(im, 0, 0, 1, 32, line); pg_img_rect(im, 16, 0, 1, 32, line);
    pg_img_noise(im, 4, rgb);
    return finish_tex(im);
}

static PG_Tex paint_metal(void)
{
    PG_Image *im = pg_img_new(32, 32, PG_RGB24(0x8A93B8));
    pg_img_gradient_v(im, 0, 0, 32, 32, PG_RGB24(0xC8D0EE), PG_RGB24(0x5C6488));
    for (int x = 0; x < 32; x += 3) pg_img_rect(im, x, 0, 1, 32, PG_ARGB(36, 255, 255, 255));
    pg_img_frame(im, 0, 0, 32, 32, 1, PG_RGB24(0x3A4060));
    pg_img_noise(im, 10, 21);
    return finish_tex(im);
}

static PG_Tex paint_panel(void)
{
    PG_Image *im = pg_img_new(64, 64, PG_RGB24(0x141830));
    pg_img_gradient_v(im, 0, 0, 64, 64, PG_RGB24(0x2C3366), PG_RGB24(0x10132A));
    pg_img_frame(im, 0, 0, 64, 64, 3, PG_RGB24(0x5A66B0));
    pg_img_frame(im, 3, 3, 58, 58, 1, PG_RGB24(0x0A0C1C));
    pg_img_noise(im, 4, 33);
    return finish_tex(im);
}

/* ---------------------------------------------------------------- meshes */
typedef struct { PG_Vertex v[64]; uint16_t idx[128]; int nv, ni; } Build;

static void quad(Build *b, PG_V3 a, PG_V3 c1, PG_V3 c2, PG_V3 d, float hx, float hy, bool edge_uv)
{
    PG_V3 n = pg_v3_norm(pg_v3_cross(pg_v3_sub(c1, a), pg_v3_sub(c2, a)));
    PG_V3 p[4] = { a, c1, c2, d };
    int base = b->nv;
    for (int i = 0; i < 4; i++) {
        float u = (p[i].x + hx) / (2 * hx), v = (hy - p[i].y) / (2 * hy);
        if (edge_uv) { u = u < 0.5f ? 0.02f : 0.98f; v = v < 0.5f ? 0.02f : 0.98f; }   /* sides take the rim colour */
        b->v[b->nv++] = (PG_Vertex){ p[i].x, p[i].y, p[i].z, n.x, n.y, n.z, u, v, pg_rgb(255, 255, 255) };
    }
    uint16_t q[6] = { 0, 1, 2, 0, 2, 3 };
    for (int i = 0; i < 6; i++) b->idx[b->ni++] = (uint16_t)(base + q[i]);
}

/* a raised panel: flat face at zf, chamfer down to the full rectangle at z=0, sides back to zb */
static PG_Mesh *build_frustum(float hx, float hy, float inset, float zf, float zb, bool sides)
{
    Build b; b.nv = b.ni = 0;
    float ix = hx - inset, iy = hy - inset;
    quad(&b, pg_v3(-ix, -iy, zf), pg_v3(ix, -iy, zf), pg_v3(ix, iy, zf), pg_v3(-ix, iy, zf), hx, hy, false);
    quad(&b, pg_v3(-hx, -hy, 0), pg_v3(hx, -hy, 0), pg_v3(ix, -iy, zf), pg_v3(-ix, -iy, zf), hx, hy, false);
    quad(&b, pg_v3(hx, -hy, 0), pg_v3(hx, hy, 0), pg_v3(ix, iy, zf), pg_v3(ix, -iy, zf), hx, hy, false);
    quad(&b, pg_v3(hx, hy, 0), pg_v3(-hx, hy, 0), pg_v3(-ix, iy, zf), pg_v3(ix, iy, zf), hx, hy, false);
    quad(&b, pg_v3(-hx, hy, 0), pg_v3(-hx, -hy, 0), pg_v3(-ix, -iy, zf), pg_v3(-ix, iy, zf), hx, hy, false);
    if (sides) {
        quad(&b, pg_v3(-hx, -hy, zb), pg_v3(hx, -hy, zb), pg_v3(hx, -hy, 0), pg_v3(-hx, -hy, 0), hx, hy, true);
        quad(&b, pg_v3(hx, -hy, zb), pg_v3(hx, hy, zb), pg_v3(hx, hy, 0), pg_v3(hx, -hy, 0), hx, hy, true);
        quad(&b, pg_v3(hx, hy, zb), pg_v3(-hx, hy, zb), pg_v3(-hx, hy, 0), pg_v3(hx, hy, 0), hx, hy, true);
        quad(&b, pg_v3(-hx, hy, zb), pg_v3(-hx, -hy, zb), pg_v3(-hx, -hy, 0), pg_v3(-hx, hy, 0), hx, hy, true);
    }
    return pg_mesh_build(b.v, b.nv, b.idx, b.ni);
}

/* a raised convex outline (CCW points), front face scaled in by k */
static PG_Mesh *build_outline(const float (*pt)[2], int n, float k, float zf)
{
    PG_Vertex v[96]; uint16_t idx[192]; int nv = 0, ni = 0;
    for (int i = 0; i < n; i++)
        v[nv++] = (PG_Vertex){ pt[i][0] * k, pt[i][1] * k, zf, 0, 0, 1, pt[i][0] * k + 0.5f, 0.5f - pt[i][1] * k, pg_rgb(255, 255, 255) };
    for (int i = 1; i + 1 < n; i++) { idx[ni++] = 0; idx[ni++] = (uint16_t)i; idx[ni++] = (uint16_t)(i + 1); }
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        PG_V3 a = pg_v3(pt[i][0], pt[i][1], 0), b = pg_v3(pt[j][0], pt[j][1], 0);
        PG_V3 c = pg_v3(pt[j][0] * k, pt[j][1] * k, zf), d = pg_v3(pt[i][0] * k, pt[i][1] * k, zf);
        PG_V3 nn = pg_v3_norm(pg_v3_cross(pg_v3_sub(b, a), pg_v3_sub(c, a)));
        PG_V3 q[4] = { a, b, c, d };
        int base = nv;
        for (int m = 0; m < 4; m++)
            v[nv++] = (PG_Vertex){ q[m].x, q[m].y, q[m].z, nn.x, nn.y, nn.z, q[m].x + 0.5f, 0.5f - q[m].y, pg_rgb(255, 255, 255) };
        uint16_t t[6] = { 0, 1, 2, 0, 2, 3 };
        for (int m = 0; m < 6; m++) idx[ni++] = (uint16_t)(base + t[m]);
    }
    return pg_mesh_build(v, nv, idx, ni);
}

static PG_Mesh *build_grid(float w, float h, int nx, int ny)
{
    int nq = nx * ny;
    PG_Mesh *m = pg_mesh_new(nq * 4, nq * 6);
    int nv = 0, ni = 0;
    float cw = w / (float)nx, ch = h / (float)ny;
    static const float uv[4][2] = { { 0, 1 }, { 1, 1 }, { 1, 0 }, { 0, 0 } };
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            float x0 = -w * 0.5f + (float)i * cw, y0 = -h * 0.5f + (float)j * ch;
            float px[4] = { x0, x0 + cw, x0 + cw, x0 }, py[4] = { y0, y0, y0 + ch, y0 + ch };
            for (int k = 0; k < 4; k++)
                m->v[nv + k] = (PG_Vertex){ px[k], py[k], 0, 0, 0, 1, uv[k][0], uv[k][1], pg_rgb(255, 255, 255) };
            uint16_t q[6] = { 0, 1, 2, 0, 2, 3 };
            for (int k = 0; k < 6; k++) m->idx[ni + k] = (uint16_t)(nv + q[k]);
            nv += 4; ni += 6;
        }
    m->nv = nv; m->ni = ni;
    return m;
}

static PG_Mesh *plaque_mesh(int w, int h)
{
    for (int i = 0; i < MAX_PLAQUES; i++) {
        if (plaques[i].m && plaques[i].w == w && plaques[i].h == h) return plaques[i].m;
        if (!plaques[i].m) {
            plaques[i] = (Plaque){ w, h, build_frustum((float)w * 0.5f, (float)h * 0.5f, 5, 5, -4, true) };
            return plaques[i].m;
        }
    }
    return plaques[MAX_PLAQUES - 1].m;
}

int draw_init(void)
{
    for (int i = 0; i < 8; i++) t_tile[i] = paint_tile(PIECE_RGB[i], i == 7);
    for (int i = 0; i < 3; i++) {
        t_pill[i] = paint_pill(GERM_RGB[i]);
        t_germ[i][0] = paint_germ(i, 0);
        t_germ[i][1] = paint_germ(i, 1);
    }
    t_wall = paint_wall(); t_floor = paint_floor(); t_metal = paint_metal(); t_panel = paint_panel();
    t_grid_b = paint_grid(0x101428); t_grid_g = paint_grid(0x0C1E26);

    m_tile = build_frustum(0.5f, 0.5f, 0.13f, 0.24f, -0.16f, true);
    {   /* half capsule: flat side toward -x (its partner), round end toward +x */
        float pt[9][2]; int n = 0;
        pt[n][0] = -0.47f; pt[n][1] = -0.40f; n++;
        for (int i = 0; i <= 6; i++) { float a = -PG_PI * 0.5f + (float)i * PG_PI / 6.0f; pt[n][0] = cosf(a) * 0.43f; pt[n][1] = sinf(a) * 0.40f; n++; }
        pt[n][0] = -0.47f; pt[n][1] = 0.40f; n++;
        m_pill = build_outline((const float (*)[2])pt, n, 0.72f, 0.26f);
    }
    {
        float pt[10][2];
        for (int i = 0; i < 10; i++) { float a = (float)i * PG_TAU / 10.0f; pt[i][0] = cosf(a) * 0.42f; pt[i][1] = sinf(a) * 0.42f; }
        m_ball = build_outline((const float (*)[2])pt, 10, 0.66f, 0.26f);
    }
    m_wall = build_grid(1500, 900, 12, 7);
    m_floor = pg_mesh_floor(760, 160, 10, 4);
    m_cube = pg_mesh_bevel_box(1, 1, 1, 0.28f);
    m_post_b = build_frustum(10, BH * 24 * 0.5f + 12, 4, 12, -14, true);
    m_base_b = build_frustum(BW * 24 * 0.5f + 20, 10, 4, 12, -14, true);
    m_post_g = build_frustum(10, GH * 28 * 0.5f + 12, 4, 12, -14, true);
    m_base_g = build_frustum(GW * 28 * 0.5f + 20, 10, 4, 12, -14, true);
    m_grid_b = build_grid(BW * 24, BH * 24, BW / 2, BH / 2);
    m_grid_g = build_grid(GW * 28, GH * 28, GW / 2, GH / 2);
    if (!m_tile || !m_pill || !m_ball || !m_wall || !m_floor || !m_cube || !m_grid_b || !m_grid_g) return -1;
    return 0;
}

void draw_shutdown(void)
{
    PG_Mesh *all[] = { m_tile, m_pill, m_ball, m_wall, m_floor, m_cube, m_post_b, m_base_b, m_post_g, m_base_g, m_grid_b, m_grid_g };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) pg_mesh_free(all[i]);
    for (int i = 0; i < MAX_PLAQUES; i++) if (plaques[i].m) { pg_mesh_free(plaques[i].m); plaques[i].m = NULL; }
}

/* ---------------------------------------------------------------- sparks */
void fx_burst(float cx, float cy, PG_Color c, int n, float speed)
{
    for (int i = 0; i < n; i++) {
        Spark *s = &sparks[spark_next];
        spark_next = (spark_next + 1) % MAX_SPARKS;
        float a = pg_rand_range(0, PG_TAU), sp = pg_rand_range(0.35f, 1.0f) * speed;
        s->p = pg_v3(WX(cx), WY(cy), 10);
        s->v = pg_v3(cosf(a) * sp, sinf(a) * sp + speed * 0.35f, pg_rand_range(20, 90));
        s->max = s->life = pg_rand_range(0.45f, 0.85f);
        s->size = pg_rand_range(7, 13);
        s->c = pg_color_lerp(c, pg_rgb(255, 255, 255), 0.35f);
    }
}

void fx_tick(void)
{
    for (int i = 0; i < MAX_SPARKS; i++) {
        Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        s->life -= PG_DT;
        s->v.y -= 520.0f * PG_DT;
        s->v.x *= 0.985f;
        s->p = pg_v3_add(s->p, pg_v3_scale(s->v, PG_DT));
    }
}

void fx_clear(void) { memset(sparks, 0, sizeof sparks); }

static void draw_sparks(void)
{
    for (int i = 0; i < MAX_SPARKS; i++) {
        const Spark *s = &sparks[i];
        if (s->life <= 0) continue;
        float k = s->life / s->max;
        pg3d_sprite(pg3d_builtin(PG3D_TEX_STAR), s->p, s->size * (0.5f + 0.5f * k), s->size * (0.5f + 0.5f * k), s->life * 5.0f,
                    pg_alpha(s->c, k), PG3D_ADDITIVE | PG3D_NOFOG);
    }
}

/* ---------------------------------------------------------------- primitives */
static PG_M4 at(float cx, float cy, float z, float s) { return pg_m4_mul(pg_m4_translate(WX(cx), WY(cy), z), pg_m4_scale(s, s, s)); }

void draw_tile(float cx, float cy, float size, int piece, float z, PG_Color tint)
{
    PG_M4 m = at(cx, cy, z, size);
    pg3d_mesh(m_tile, t_tile[piece < 0 ? 0 : piece > 7 ? 7 : piece], &m, tint, 0);
}

void draw_pill(float cx, float cy, float size, int color, int link, float z)
{
    PG_Tex t = t_pill[color % 3];
    if (link == GL_NONE) { PG_M4 m = at(cx, cy, z, size); pg3d_mesh(m_ball, t, &m, pg_rgb(255, 255, 255), 0); return; }
    float ang = link == GL_LEFT ? 0 : link == GL_RIGHT ? PG_PI : link == GL_UP ? -PG_PI * 0.5f : PG_PI * 0.5f;
    PG_M4 m = pg_m4_mul(pg_m4_translate(WX(cx), WY(cy), z), pg_m4_mul(pg_m4_rot_z(ang), pg_m4_scale(size, size, size)));
    pg3d_mesh(m_pill, t, &m, pg_rgb(255, 255, 255), 0);
}

void draw_germ(float cx, float cy, float size, int color, float t, float z)
{
    int frame = ((int)(t * 2.5f + (float)color * 0.7f)) & 1;
    float bob = sinf(t * 4.0f + cx * 0.05f + cy * 0.031f);
    float w = size * (1.0f + 0.05f * bob), h = size * (1.0f - 0.05f * bob);
    pg3d_sprite(t_germ[color % 3][frame], pg_v3(WX(cx), WY(cy) + bob * 0.8f, z), w, h, 0, pg_rgb(255, 255, 255), 0);
}

/* a panel whose face lines up with the canvas rect even though it sits off the z=0 plane */
void draw_plaque_z(float x, float y, float w, float h, PG_Color tint, float z)
{
    static float dist;
    if (dist <= 0) dist = pg3d_camera_2d().eye.z;
    float k = (dist - (z + 5.0f)) / dist;          /* +5: the panel's face is 5 px in front of its centre */
    PG_Mesh *m = plaque_mesh((int)(w + 0.5f), (int)(h + 0.5f));
    PG_M4 mm = pg_m4_mul(pg_m4_translate(WX(x + w * 0.5f) * k, WY(y + h * 0.5f) * k, z), pg_m4_scale(k, k, 1));
    pg3d_mesh(m, t_panel, &mm, tint, 0);
}

void draw_plaque(float x, float y, float w, float h, PG_Color tint) { draw_plaque_z(x, y, w, h, tint, -10); }

/* ---------------------------------------------------------------- the room */
typedef struct { float x, y, z, s, rx, ry, spin; int tex; } Drift;
static Drift drifts[12];
static bool drifts_ready;

void draw_backdrop(float t, int mode)
{
    if (mode == 1) pg3d_sky(pg_hex(0x061C2A), pg_hex(0x14365A));
    else if (mode == 0) pg3d_sky(pg_hex(0x0E0A2A), pg_hex(0x3A1E5E));
    else pg3d_sky(pg_hex(0x0A0820), pg_hex(0x2C1A50));
    pg3d_light(pg_v3_norm(pg_v3(-0.35f, 0.55f, 0.75f)), pg_rgb(255, 246, 232), pg_rgb(104, 110, 150), pg_rgb(60, 48, 72));
    pg3d_fog(mode == 1 ? pg_hex(0x0E2A44) : pg_hex(0x221640), 880, 1280);

    PG_M4 m = pg_m4_translate(0, 40, -300);
    pg3d_mesh(m_wall, t_wall, &m, mode == 1 ? pg_rgb(150, 220, 230) : pg_rgb(255, 255, 255), PG3D_BG);
    m = pg_m4_translate(0, -272, -140);
    pg3d_mesh(m_floor, t_floor, &m, pg_rgb(255, 255, 255), PG3D_BG);

    if (!drifts_ready) {
        for (int i = 0; i < 12; i++)
            drifts[i] = (Drift){ pg_rand_range(-620, 620), pg_rand_range(-320, 360), pg_rand_range(-250, -130), pg_rand_range(12, 26),
                                 pg_rand_range(0, PG_TAU), pg_rand_range(0, PG_TAU), pg_rand_range(-0.5f, 0.5f), i % 7 };
        drifts_ready = true;
    }
    /* drifting blocks behind the wells: drawn with the background (convex + culled, so far-to-near order is enough)
       so they can never cover a well's back panel */
    int order[12];
    for (int i = 0; i < 12; i++) order[i] = i;
    for (int i = 1; i < 12; i++)
        for (int j = i; j > 0 && drifts[order[j]].z < drifts[order[j - 1]].z; j--) { int tmp = order[j]; order[j] = order[j - 1]; order[j - 1] = tmp; }
    for (int k = 0; k < 12; k++) {
        int i = order[k];
        Drift *d = &drifts[i];
        float y = d->y + fmodf(t * (10.0f + (float)i * 1.3f), 720.0f);
        if (y > 400) y -= 720.0f;
        PG_M4 r = pg_m4_mul(pg_m4_rot_y(d->ry + t * d->spin), pg_m4_rot_x(d->rx + t * d->spin * 0.7f));
        PG_M4 mm = pg_m4_mul(pg_m4_translate(d->x, y, d->z), pg_m4_mul(r, pg_m4_scale(d->s, d->s, d->s)));
        pg3d_mesh(m_cube, t_tile[mode == 1 ? 7 - 1 - (i % 3) * 2 : d->tex], &mm, pg_rgb(150, 150, 170), PG3D_BG);
    }
}

static void well_frame(const DD_View *v, int cols, int rows, PG_Mesh *post, PG_Mesh *base, PG_Mesh *grid, PG_Tex gtex, PG_Color tint, float shake)
{
    float w = (float)cols * v->cell, h = (float)rows * v->cell;
    float cx = v->x + w * 0.5f + shake, cy = v->y + h * 0.5f;
    PG_M4 m = pg_m4_translate(WX(cx), WY(cy), -8);
    pg3d_mesh(grid, gtex, &m, pg_rgb(255, 255, 255), PG3D_BG);
    m = pg_m4_translate(WX(v->x - 10 + shake), WY(cy - 2), 0);
    pg3d_mesh(post, t_metal, &m, tint, 0);
    m = pg_m4_translate(WX(v->x + w + 10 + shake), WY(cy - 2), 0);
    pg3d_mesh(post, t_metal, &m, tint, 0);
    m = pg_m4_translate(WX(cx), WY(v->y + h + 10), 0);
    pg3d_mesh(base, t_metal, &m, tint, 0);
}

static PG_Color frame_tint(bool danger, int hit, float t)
{
    if (hit > 0) return pg_rgb(255, 150, 150);
    if (danger) { float k = 0.5f + 0.5f * sinf(t * 5.0f); return pg_rgb(255, (uint8_t)(150 + 80 * k), (uint8_t)(150 + 80 * k)); }
    return pg_rgb(255, 255, 255);
}

void draw_blocks_board(const Blocks *b, float t, bool hidden)
{
    const DD_View *v = &b->view;
    float shake = b->hit_t > 0 ? sinf((float)b->hit_t * 2.1f) * (float)b->hit_t * 0.25f : 0.0f;
    well_frame(v, BW, BH, m_post_b, m_base_b, m_grid_b, t_grid_b, frame_tint(blocks_danger(b), b->hit_t, t), shake);
    if (hidden) { draw_plaque(v->x + 4, v->y + 4, BW * v->cell - 8, BH * v->cell - 8, pg_rgb(200, 200, 230)); return; }
    bool dead = b->state == BS_DEAD;
    PG_Color tint = dead ? pg_rgb(110, 110, 120) : pg_rgb(255, 255, 255);
    for (int y = 0; y < BH; y++) {
        bool clearing = false;
        for (int k = 0; k < b->nclear; k++) if (b->state == BS_CLEAR && b->clear_rows[k] == y) clearing = true;
        for (int x = 0; x < BW; x++) {
            int c = b->cell[y][x];
            if (!c) continue;
            float s = v->cell;
            PG_Color tc = tint;
            if (clearing) {
                int d = x < 5 ? 4 - x : x - 5;
                if (d < b->clear_step) continue;
                if (d == b->clear_step) { float k = (float)((18 - b->timer) % 4) / 4.0f; s *= 1.0f - 0.6f * k; tc = pg_rgb(255, 255, 255); }
                else tc = pg_rgb(255, 255, 230);
            }
            draw_tile(v->x + (x + 0.5f) * v->cell + shake, v->y + (y + 0.5f) * v->cell, s, c - 1, 0, tc);
        }
    }
    if (b->state == BS_FALL || dead) {
        int c[4][2];
        blocks_cells(b->piece, b->rot, c);
        for (int i = 0; i < 4; i++) {
            int x = b->px + c[i][0], y = b->py + c[i][1];
            if (y < 0) continue;
            draw_tile(v->x + (x + 0.5f) * v->cell + shake, v->y + (y + 0.5f) * v->cell, v->cell, b->piece, 2, dead ? pg_rgb(200, 90, 90) : pg_rgb(255, 255, 255));
        }
    }
    draw_sparks();
}

void draw_germs_board(const Germs *g, float t, bool hidden)
{
    const DD_View *v = &g->view;
    float shake = g->hit_t > 0 ? sinf((float)g->hit_t * 2.1f) * (float)g->hit_t * 0.25f : 0.0f;
    well_frame(v, GW, GH, m_post_g, m_base_g, m_grid_g, t_grid_g, frame_tint(germs_danger(g), g->hit_t, t), shake);
    if (hidden) { draw_plaque(v->x + 4, v->y + 4, GW * v->cell - 8, GH * v->cell - 8, pg_rgb(200, 220, 230)); return; }
    bool dead = g->state == GS_DEAD;
    for (int y = 0; y < GH; y++)
        for (int x = 0; x < GW; x++) {
            float cx = v->x + (x + 0.5f) * v->cell + shake, cy = v->y + (y + 0.5f) * v->cell;
            const GCell *c = &g->c[y][x];
            if (c->kind == GK_GERM) draw_germ(cx, cy, v->cell * 1.02f, c->color, t, 4);
            else if (c->kind == GK_PILL) draw_pill(cx, cy, v->cell, c->color, c->link, 0);
            if (g->pop[y][x]) {
                float k = 1.0f - (float)g->pop[y][x] / 20.0f;
                PG_Color col = dd_germ_color(g->popc[y][x] & 15);
                pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(WX(cx), WY(cy), 12), v->cell * (1.0f + 1.6f * k), v->cell * (1.0f + 1.6f * k), 0,
                            pg_alpha(col, 1.0f - k), PG3D_ADDITIVE | PG3D_NOFOG);
                if (k < 0.5f) {
                    if ((g->popc[y][x] >> 4) == GK_GERM) draw_germ(cx, cy, v->cell * (1.0f + k), g->popc[y][x] & 15, t, 6);
                    else { PG_M4 m = at(cx, cy, 2, v->cell * (1.0f - k)); pg3d_mesh(m_ball, t_pill[(g->popc[y][x] & 15) % 3], &m, pg_rgb(255, 255, 255), 0); }
                }
            }
        }
    if (g->state == GS_FALL || dead) {
        int p[2][2]; uint8_t oc[2], lk[2];
        germs_capsule_cells(g->x, g->y, g->o, g->col, p, oc, lk);
        for (int i = 0; i < 2; i++) {
            if (p[i][1] < 0) continue;
            draw_pill(v->x + (p[i][0] + 0.5f) * v->cell + shake, v->y + (p[i][1] + 0.5f) * v->cell, v->cell, oc[i], lk[i], 2);
        }
    }
    if (dead) draw_plaque(v->x + 10, v->y + GH * v->cell * 0.42f, GW * v->cell - 20, 56, pg_rgb(255, 140, 140));
    draw_sparks();
}

void draw_piece_preview(int piece, float cx, float cy, float cell)
{
    int c[4][2];
    blocks_cells(piece, 0, c);
    float minx = 9, maxx = -9, miny = 9, maxy = -9;
    for (int i = 0; i < 4; i++) {
        minx = fminf(minx, (float)c[i][0]); maxx = fmaxf(maxx, (float)c[i][0]);
        miny = fminf(miny, (float)c[i][1]); maxy = fmaxf(maxy, (float)c[i][1]);
    }
    float ox = cx - (minx + maxx) * 0.5f * cell, oy = cy - (miny + maxy) * 0.5f * cell;
    for (int i = 0; i < 4; i++) draw_tile(ox + (float)c[i][0] * cell, oy + (float)c[i][1] * cell, cell, piece, 0, pg_rgb(255, 255, 255));
}

void draw_capsule_preview(const uint8_t col[2], float cx, float cy, float cell)
{
    draw_pill(cx - cell * 0.5f, cy, cell, col[0], GL_RIGHT, 0);
    draw_pill(cx + cell * 0.5f, cy, cell, col[1], GL_LEFT, 0);
}

/* ---------------------------------------------------------------- logo */
static const char *const GLYPH[7][5] = {
    { "11110", "10001", "10001", "10001", "11110" },   /* D */
    { "11110", "10001", "11110", "10100", "10011" },   /* R */
    { "01110", "10001", "10001", "10001", "01110" },   /* O */
    { "11110", "10001", "11110", "10000", "10000" },   /* P */
    { "10001", "10001", "10001", "10001", "01110" },   /* U */
    { "11111", "10000", "11110", "10000", "11111" },   /* E */
    { "10000", "10000", "10000", "10000", "11111" },   /* L */
};

void draw_logo(float cx, float cy, float t)
{
    static const int word[2][4] = { { 0, 1, 2, 3 }, { 0, 4, 5, 6 } };
    static const int colour[8] = { PIECE_Z, PIECE_L, PIECE_O, PIECE_S, PIECE_I, PIECE_J, PIECE_T, PIECE_Z };
    const float cell = 17.0f;
    for (int row = 0; row < 2; row++)
        for (int l = 0; l < 4; l++) {
            int n = row * 4 + l;
            float delay = (float)n * 0.12f;
            float k = (t - delay) / 0.55f;
            if (k <= 0) continue;
            float drop = k >= 1 ? 0 : (1 - k) * (1 - k) * -420.0f;
            float bob = sinf(t * 2.2f + (float)n * 0.6f) * 3.0f;
            float lx = cx + ((float)l - 1.5f) * cell * 6.2f + (row ? cell * 1.6f : -cell * 1.6f);
            float ly = cy + ((float)row - 0.5f) * cell * 6.4f + drop + bob;
            for (int gy = 0; gy < 5; gy++)
                for (int gx = 0; gx < 5; gx++)
                    if (GLYPH[word[row][l]][gy][gx] == '1')
                        draw_tile(lx + ((float)gx - 2.0f) * cell, ly + ((float)gy - 2.0f) * cell, cell, colour[n], 6, pg_rgb(255, 255, 255));
        }
}

/* a game controller built from the same parts: body, grips, d-pad and four buttons */
void draw_pad_picture(float cx, float cy, float t)
{
    PG_M4 m;
    draw_plaque(cx - 130, cy - 55, 260, 110, pg_rgb(170, 180, 220));
    for (int s = -1; s <= 1; s += 2) {
        m = pg_m4_mul(pg_m4_translate(WX(cx + (float)s * 105), WY(cy + 55), 0), pg_m4_mul(pg_m4_rot_z((float)s * 0.45f), pg_m4_scale(34, 52, 16)));
        pg3d_mesh(m_cube, t_panel, &m, pg_rgb(170, 180, 220), 0);
    }
    float px = cx - 70, py = cy;
    draw_tile(px, py, 22, PIECE_J, 8, pg_rgb(200, 200, 210));
    draw_tile(px - 22, py, 22, PIECE_J, 8, pg_rgb(200, 200, 210));
    draw_tile(px + 22, py, 22, PIECE_J, 8, pg_rgb(200, 200, 210));
    draw_tile(px, py - 22, 22, PIECE_J, 8, pg_rgb(200, 200, 210));
    draw_tile(px, py + 22, 22, PIECE_J, 8, pg_rgb(200, 200, 210));
    static const int bc[4] = { 0, 1, 2, 0 };
    float bx = cx + 70;
    float pulse = 1.0f + 0.08f * sinf(t * 4.0f);
    draw_pill(bx, py + 24, 26 * pulse, bc[0], GL_NONE, 8);
    draw_pill(bx + 24, py, 26, bc[1], GL_NONE, 8);
    draw_pill(bx - 24, py, 26, bc[2], GL_NONE, 8);
    draw_pill(bx, py - 24, 26, bc[3], GL_NONE, 8);
}

/* ---------------------------------------------------------------- 2D text (after pg3d_end) */
void text_shadow(SDL_Renderer *r, float x, float y, int scale, PG_Color c, const char *s)
{
    pg_text(r, x + (float)scale, y + (float)scale, scale, pg_rgba(0, 0, 0, (uint8_t)(c.a * 0.7f)), "%s", s);
    pg_text(r, x, y, scale, c, "%s", s);
}

void text_center(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *s)
{
    float w = (float)strlen(s) * 6.0f * (float)scale - (float)scale;
    text_shadow(r, cx - w * 0.5f, y, scale, c, s);
}
