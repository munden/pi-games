/* venues.c - the three places the instrument can stand: a city loft, a park pavilion, a private music room.
 * All rooms are made of baked parts (scene.c); this file builds them and draws the living parts: sky, sun and moon,
 * stars, clouds, skyline, shafts of light, dust, curtains, birds, ducks, fireflies, a sleeping cat, a fire. */
#include "scene.h"
#include <stdlib.h>
#include <string.h>

void scene_init_keys(void);
static Venue V[N_VENUES];
static float bake_ms_v;
static PG_Mesh *m_quad, *m_hill, *m_sph, *m_cat_body, *m_curtain[2], *m_cone_s, *m_duck, *m_floorbase;
static bool inited;

#define WZ (-420.0f)
#define WHITE pg_rgb(255, 255, 255)

static uint8_t c8(float v) { return (uint8_t)(v < 0 ? 0 : v > 1 ? 255 : v * 255.0f); }
static PG_Color col3(float r, float g, float b) { return pg_rgb(c8(r), c8(g), c8(b)); }
static PG_V3 vec(float x, float y, float z) { return pg_v3(x, y, z); }

static void shell(Venue *v, int tex, float tileh, const int *holes, int nh, bool back, bool sides)
{
    (void)tileh;
    if (back) {
        Part *p = part_new(v, g_tx[tex], PG3D_BG);
        part_grid(p, vec(-640, FY, WZ), vec(1, 0, 0), vec(0, 1, 0), 20, 10, 64, 64, 2, holes, nh);
    }
    if (sides) {
        Part *l = part_new(v, g_tx[tex], PG3D_BG);
        part_grid(l, vec(-640, FY, 28), vec(0, 0, -1), vec(0, 1, 0), 7, 10, 64, 64, 2, NULL, 0);
        Part *r = part_new(v, g_tx[tex], PG3D_BG);
        part_grid(r, vec(640, FY, WZ), vec(0, 0, 1), vec(0, 1, 0), 7, 10, 64, 64, 2, NULL, 0);
    }
}

static Part *floor_part(Venue *v, int tex, float zfar, int nz, PG_Color alb, float tile)
{
    (void)tile;
    /* a fine 32 px grid in front (where the sun patches and the instrument's shadows fall), 64 px behind */
    Part *n = part_new(v, g_tx[tex], PG3D_BG);
    n->is_floor = true;
    v->floor_part = v->np - 1;
    part_grid(n, vec(-640, FY, 412), vec(1, 0, 0), vec(0, 0, -1), 40, 16, 32, 31.5f, 4, NULL, 0);
    Part *f = part_new(v, g_tx[tex], PG3D_BG);
    f->is_floor = true;
    part_grid(f, vec(-640, FY, -92), vec(1, 0, 0), vec(0, 0, -1), 20, nz, 64, (zfar - -92.0f) / -(float)nz, 2, NULL, 0);
    venue_occ_box(v, vec(-700, FY - 60, zfar - 40), vec(700, FY, 500), alb);
    return n;
}

static void room_occluders(Venue *v, bool ceiling, PG_Color wall_alb)
{
    venue_occ_box(v, vec(-700, FY - 60, 440), vec(700, 560, 520), pg_rgb(110, 90, 80));              /* the invisible wall behind the camera */
    if (ceiling) venue_occ_box(v, vec(-700, 470, -500), vec(700, 540, 520), pg_rgb(200, 190, 175));
    venue_occ_box(v, vec(-700, FY, -500), vec(-640, 520, 440), wall_alb);
    venue_occ_box(v, vec(640, FY, -500), vec(700, 520, 440), wall_alb);
}

static void lamp(Venue *v, float x, float y, float z, PG_Color c, float rad, float amount)
{
    if (v->nl >= MAXLAMP) return;
    Lamp *l = &v->lamp[v->nl++];
    l->pos = vec(x, y, z); l->col = c; l->rad = rad;
    for (int k = 0; k < NK; k++) l->k[k] = g_keys[k].lamp * amount;
}

static void cyl_part(Venue *v, Part *p, float x, float y, float z, float r, float hh, int segs)
{
    PG_Mesh *m = pg_mesh_cylinder(r, hh, segs);
    PG_M4 mm = pg_m4_translate(x, y, z);
    part_mesh(p, m, &mm, WHITE);
    pg_mesh_free(m);
    venue_occ_box(v, vec(x - r, y - hh, z - r), vec(x + r, y + hh, z + r), pg_rgb(120, 90, 70));
}

static PG_Color g_sph_tint = { 255, 255, 255, 255 };
static void sph_part(Venue *v, Part *p, float x, float y, float z, float sx, float sy, float sz, int segs, int rings, PG_Color alb, bool occ)
{
    PG_Mesh *m = pg_mesh_sphere(1.0f, segs, rings);
    PG_M4 mm = pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_scale(sx, sy, sz));
    part_mesh(p, m, &mm, g_sph_tint);
    pg_mesh_free(m);
    if (occ) venue_occ_sph(v, vec(x, y, z), (sx + sy + sz) / 3.0f * 0.9f, alb);
}

/* ------------------------------------------------------------------ venue 0: city loft */
static void build_loft(Venue *v)
{
    static const int hole[4] = { 2, 1, 18, 7 };
    shell(v, TX_BRICK, 0, hole, 1, true, true);
    Part *fl = floor_part(v, TX_OAK, WZ, 5, col3(0.62f, 0.45f, 0.28f), 2);
    (void)fl;
    room_occluders(v, true, pg_rgb(150, 100, 85));
    /* wall around the window */
    PG_Color wa = pg_rgb(150, 100, 85);
    venue_occ_box(v, vec(-640, FY, WZ - 50), vec(-512, 510, WZ), wa);
    venue_occ_box(v, vec(512, FY, WZ - 50), vec(640, 510, WZ), wa);
    venue_occ_box(v, vec(-512, FY, WZ - 50), vec(512, -66, WZ), wa);
    venue_occ_box(v, vec(-512, 318, WZ - 50), vec(512, 510, WZ), wa);
    /* steel mullions */
    for (int i = 0; i < 3; i++) {
        float x = -256.0f + 256.0f * (float)i;
        venue_box(v, vec(x - 8, -66, WZ - 26), vec(x + 8, 318, WZ - 6), g_tx[TX_STEEL], 64, 0, pg_rgb(60, 60, 66), true, false);
    }
    venue_box(v, vec(-512, 118, WZ - 26), vec(512, 134, WZ - 6), g_tx[TX_STEEL], 64, 0, pg_rgb(60, 60, 66), true, false);
    venue_box(v, vec(-520, -74, WZ - 30), vec(520, -62, WZ - 2), g_tx[TX_STEEL], 64, 0, pg_rgb(60, 60, 66), false, false);   /* sill */
    /* panes for the light shafts */
    for (int r = 0; r < 2; r++) for (int c = 0; c < 4; c++)
        v->pane[v->npane++] = (Pane){ vec(-384.0f + 256.0f * (float)c, 30.0f + 192.0f * (float)r, WZ - 4), 118, r ? 90 : 90 };
    /* plant */
    Part *pot = part_new(v, g_tx[TX_POT], 0);
    cyl_part(v, pot, -545, FY + 40, -250, 40, 40, 14);
    Part *lf = part_new(v, g_tx[TX_PLANT], 0);
    sph_part(v, lf, -545, FY + 140, -250, 62, 70, 62, 12, 8, pg_rgb(60, 110, 50), true);
    sph_part(v, lf, -500, FY + 200, -240, 40, 46, 40, 10, 7, pg_rgb(60, 110, 50), false);
    sph_part(v, lf, -590, FY + 190, -262, 36, 42, 36, 10, 7, pg_rgb(60, 110, 50), false);
    /* amplifier stack */
    venue_box(v, vec(470, FY, -300), vec(610, FY + 150, -170), g_tx[TX_AMP], 38, 0, pg_rgb(30, 30, 34), true, false);
    venue_box(v, vec(490, FY + 150, -290), vec(600, FY + 240, -190), g_tx[TX_AMP], 38, 0, pg_rgb(30, 30, 34), true, false);
    /* floor lamp (left) */
    Part *pole = part_new(v, g_tx[TX_STEEL], 0);
    cyl_part(v, pole, -420, FY + 120, -170, 5, 120, 8);
    Part *shade = part_new(v, g_tx[TX_LAMPSHADE], 0);
    cyl_part(v, shade, -420, FY + 270, -170, 38, 34, 14);
    lamp(v, -420, FY + 270, -150, col3(1.0f, 0.78f, 0.52f), 620, 1.0f);
    lamp(v, 540, FY + 300, -120, col3(1.0f, 0.74f, 0.48f), 380, 0.6f);
    v->reflect = 0.30f; v->shaft_scale = 1.0f;
}

/* ------------------------------------------------------------------ venue 1: park pavilion */
static void build_park(Venue *v)
{
    Part *fl = floor_part(v, TX_DECK, -292, 3, col3(0.5f, 0.42f, 0.32f), 2);
    (void)fl;
    Part *lawn = part_new(v, g_tx[TX_GRASS], PG3D_BG);
    part_grid(lawn, vec(-2400, FY - 8, -292), vec(1, 0, 0), vec(0, 0, -1), 30, 6, 160, 135, 2, NULL, 0);
    venue_occ_box(v, vec(-2500, FY - 80, -1200), vec(2500, FY - 8, -292), pg_rgb(60, 110, 40));
    venue_occ_box(v, vec(-700, FY - 60, 440), vec(700, 560, 520), pg_rgb(110, 100, 90));
    /* pavilion posts + roof beam */
    for (int s = -1; s <= 1; s += 2) {
        Part *post = part_new(v, g_tx[TX_DARKWOOD], 0);
        cyl_part(v, post, 470.0f * (float)s, FY + 330, -60, 26, 330, 12);
    }
    venue_box(v, vec(-760, 205, -150), vec(760, 285, 30), g_tx[TX_DARKWOOD], 64, 0, pg_rgb(90, 60, 40), true, true);
    /* trees */
    static const float tx[3] = { -430, 170, 600 }, tz[3] = { -520, -680, -470 };
    for (int i = 0; i < 3; i++) {
        Part *trunk = part_new(v, g_tx[TX_BARK], 0);
        cyl_part(v, trunk, tx[i], FY + 180, tz[i], 34, 180, 9);
        Part *can = part_new(v, g_tx[TX_LEAVES], 0);
        float s = 1.0f + 0.12f * (float)i;
        static const float ox[7] = { 0, 110, -110, 40, -60, 150, -150 }, oy[7] = { 420, 360, 380, 500, 470, 440, 450 }, os[7] = { 150, 100, 95, 85, 80, 70, 72 };
        static const uint32_t tint[7] = { 0xFFFFFF, 0xD8F0C0, 0xB8D8A0, 0xF0FFD0, 0xC8E8B0, 0xE0F4C8, 0xA8D090 };
        for (int k = 0; k < 7; k++) {                                         /* layered clumps of leaves in different greens */
            g_sph_tint = pg_hex(tint[k]);
            sph_part(v, can, tx[i] + ox[k] * s, FY + oy[k] * (0.95f + 0.05f * s), tz[i] + (float)((k * 37) % 50) - 20, os[k] * s * 1.05f, os[k] * s * 0.82f, os[k] * s * 0.9f, k < 3 ? 10 : 9, k < 3 ? 7 : 6, pg_rgb(50, 100, 40), k < 3);
        }
        g_sph_tint = WHITE;
    }
    for (int b = 0; b < 7; b++) {                                             /* bushes along the lawn edge */
        Part *bp = part_new(v, g_tx[TX_LEAVES], 0);
        g_sph_tint = pg_hex(b & 1 ? 0xC8E0A8 : 0xA0C888);
        sph_part(v, bp, -620.0f + 205.0f * (float)b, FY + 8, -300 - 40.0f * (float)(b % 3), 70, 42, 50, 10, 6, pg_rgb(50, 100, 40), false);
        g_sph_tint = WHITE;
    }
    /* lamp posts */
    for (int s = -1; s <= 1; s += 2) {
        Part *p = part_new(v, g_tx[TX_STEEL], 0);
        cyl_part(v, p, 330.0f * (float)s, FY + 120, -230, 6, 120, 8);
        Part *lan = part_new(v, g_tx[TX_LAMPSHADE], 0);
        sph_part(v, lan, 330.0f * (float)s, FY + 255, -230, 20, 24, 20, 9, 6, pg_rgb(200, 190, 150), false);
        lamp(v, 330.0f * (float)s, FY + 250, -210, col3(1.0f, 0.82f, 0.55f), 520, 0.8f);
    }
    /* shafts through the canopy */
    v->pane[v->npane++] = (Pane){ vec(-300, 270, -300), 90, 130 };
    v->pane[v->npane++] = (Pane){ vec(-60, 330, -330), 80, 150 };
    v->pane[v->npane++] = (Pane){ vec(230, 280, -300), 90, 130 };
    v->pane[v->npane++] = (Pane){ vec(480, 300, -280), 70, 120 };
    v->reflect = 0.16f; v->shaft_scale = 0.85f;
}

/* ------------------------------------------------------------------ venue 2: private music room */
static void build_home(Venue *v)
{
    static const int hole[4] = { 7, 3, 13, 7 };
    shell(v, TX_PLASTER, 0, hole, 1, true, true);
    floor_part(v, TX_WALNUT, WZ, 5, col3(0.45f, 0.28f, 0.16f), 2);
    room_occluders(v, true, pg_rgb(200, 170, 130));
    PG_Color wa = pg_rgb(200, 170, 130);
    venue_occ_box(v, vec(-640, FY, WZ - 50), vec(-192, 510, WZ), wa);
    venue_occ_box(v, vec(192, FY, WZ - 50), vec(640, 510, WZ), wa);
    venue_occ_box(v, vec(-192, FY, WZ - 50), vec(192, 62, WZ), wa);
    venue_occ_box(v, vec(-192, 318, WZ - 50), vec(192, 510, WZ), wa);
    venue_box(v, vec(-6, 62, WZ - 22), vec(6, 318, WZ - 8), g_tx[TX_DARKWOOD], 64, 0, pg_rgb(80, 50, 30), true, false);
    venue_box(v, vec(-192, 184, WZ - 22), vec(192, 196, WZ - 8), g_tx[TX_DARKWOOD], 64, 0, pg_rgb(80, 50, 30), true, false);
    venue_box(v, vec(-214, 46, WZ - 40), vec(214, 62, WZ + 6), g_tx[TX_DARKWOOD], 64, 0, pg_rgb(80, 50, 30), true, true);
    for (int r = 0; r < 2; r++) for (int c = 0; c < 2; c++)
        v->pane[v->npane++] = (Pane){ vec(-96.0f + 192.0f * (float)c, 123.0f + 128.0f * (float)r, WZ - 4), 90, 60 };
    /* rug (decal after the floor) */
    Part *rug = part_new(v, g_tx[TX_RUG], PG3D_BG);
    rug->after_floor = true;
    part_grid(rug, vec(-420, FY + 1.5f, -40), vec(1, 0, 0), vec(0, 0, -1), 13, 5, 64.6f, 60, 0, NULL, 0);
    /* bookcase (left) */
    venue_box(v, vec(-640, FY, -400), vec(-580, 280, -190), g_tx[TX_DARKWOOD], 70, 0, pg_rgb(80, 50, 30), true, false);
    Part *bk = part_new(v, g_tx[TX_BOOKS], 0);
    part_grid(bk, vec(-579, FY + 12, -190), vec(0, 0, -1), vec(0, 1, 0), 3, 4, 70, 94, 0, NULL, 0);
    /* fireplace (right) */
    venue_box(v, vec(560, FY, -340), vec(640, FY + 230, -170), g_tx[TX_STONE], 42, 0, pg_rgb(140, 135, 125), true, false);
    Part *fb = part_new(v, g_tx[TX_EBONY], 0);
    part_grid(fb, vec(559, FY + 10, -330), vec(0, 0, 1), vec(0, 1, 0), 2, 2, 70, 55, 0, NULL, 0);
    venue_box(v, vec(548, FY + 230, -350), vec(640, FY + 248, -160), g_tx[TX_DARKWOOD], 46, 0, pg_rgb(80, 50, 30), false, true);
    /* picture frames and a shelf with things on it */
    for (int f = 0; f < 2; f++) {
        float fx = f ? 470.0f : -470.0f, fy = f ? 190.0f : 160.0f;
        venue_box(v, vec(fx - 62, fy - 50, WZ + 1), vec(fx + 62, fy + 50, WZ + 9), g_tx[TX_DARKWOOD], 32, 0, pg_rgb(80, 50, 30), false, false);
        Part *pic = part_new(v, g_tx[f ? TX_PIC1 : TX_PIC0], 0);
        part_grid(pic, vec(fx - 50, fy - 38, WZ + 10), vec(1, 0, 0), vec(0, 1, 0), 2, 2, 50, 38, 0, NULL, 0);
    }
    venue_box(v, vec(300, 232, WZ + 1), vec(610, 242, WZ + 46), g_tx[TX_DARKWOOD], 40, 0, pg_rgb(80, 50, 30), true, true);
    { Part *ob = part_new(v, g_tx[TX_POT], 0);
      cyl_part(v, ob, 340, 232 + 10 + 22, WZ + 24, 14, 22, 10);                          /* a vase */
      Part *gl = part_new(v, g_tx[TX_PIC1], 0);
      sph_part(v, gl, 440, 242 + 16, WZ + 24, 16, 16, 16, 12, 8, pg_rgb(60, 100, 160), false);  /* a globe */
      Part *bo = part_new(v, g_tx[TX_BOOKS], 0);
      part_grid(bo, vec(500, 242, WZ + 47), vec(1, 0, 0), vec(0, 1, 0), 2, 1, 40, 36, 0, NULL, 0);
      venue_box(v, vec(500, 242, WZ + 4), vec(580, 276, WZ + 40), g_tx[TX_DARKWOOD], 30, 0, pg_rgb(80, 50, 30), false, false); }
    /* armchair */
    venue_box(v, vec(300, FY, -330), vec(470, FY + 100, -190), g_tx[TX_FABRIC], 40, 0, pg_rgb(70, 90, 120), true, false);
    venue_box(v, vec(300, FY + 100, -340), vec(470, FY + 220, -300), g_tx[TX_FABRIC], 40, 0, pg_rgb(70, 90, 120), true, false);
    /* floor lamp */
    Part *pole = part_new(v, g_tx[TX_STEEL], 0);
    cyl_part(v, pole, -440, FY + 110, -230, 5, 110, 8);
    Part *shade = part_new(v, g_tx[TX_LAMPSHADE], 0);
    cyl_part(v, shade, -440, FY + 255, -230, 40, 36, 14);
    lamp(v, -440, FY + 255, -205, col3(1.0f, 0.76f, 0.5f), 700, 1.0f);
    lamp(v, 545, FY + 60, -250, col3(1.0f, 0.5f, 0.2f), 300, 0.9f);
    v->reflect = 0.22f; v->shaft_scale = 0.9f;
}

/* ------------------------------------------------------------------ init */
static Uint64 now_us(void) { return SDL_GetPerformanceCounter() * 1000000ull / SDL_GetPerformanceFrequency(); }

void scene_init(void)
{
    Uint64 t0 = now_us();
    scene_init_keys();
    memset(V, 0, sizeof V);
    build_loft(&V[0]); build_park(&V[1]); build_home(&V[2]);
    for (int i = 0; i < N_VENUES; i++) {
        for (int p = 0; p < V[i].np; p++) part_finish(V[i].parts[p]);
        venue_bake(&V[i]);
        venue_blend(&V[i], 0.1f, true);
    }
    m_quad = pg_mesh_quad(1, 1);
    m_hill = pg_mesh_sphere(1.0f, 14, 6);
    m_sph = pg_mesh_sphere(1.0f, 12, 8);
    m_cone_s = pg_mesh_cone(1.0f, 1.0f, 8);
    m_cat_body = pg_mesh_sphere(1.0f, 12, 8);
    m_duck = pg_mesh_sphere(1.0f, 8, 6);
    for (int i = 0; i < 2; i++) {         /* curtains: a 5 x 8 vertex sheet, swayed every frame */
        PG_Vertex vx[40]; uint16_t ix[4 * 7 * 6]; int n = 0;
        for (int j = 0; j < 8; j++) for (int c = 0; c < 5; c++) {
            vx[j * 5 + c] = (PG_Vertex){ 0, 0, 0, 0, 0, 1, (float)c / 4.0f, (float)j / 7.0f, WHITE };
        }
        for (int j = 0; j < 7; j++) for (int c = 0; c < 4; c++) {
            int a = j * 5 + c, b = a + 1, cc = a + 5, d = cc + 1;
            ix[n++] = (uint16_t)a; ix[n++] = (uint16_t)b; ix[n++] = (uint16_t)d; ix[n++] = (uint16_t)a; ix[n++] = (uint16_t)d; ix[n++] = (uint16_t)cc;
        }
        m_curtain[i] = pg_mesh_build(vx, 40, ix, n);
    }
    m_floorbase = pg_mesh_quad(1, 1);
    bake_ms_v = (float)(now_us() - t0) / 1000.0f;
    inited = true;
}

void scene_shutdown(void)
{
    if (!inited) return;
    for (int i = 0; i < N_VENUES; i++) {
        for (int p = 0; p < V[i].np; p++) {
            Part *pt = V[i].parts[p];
            pg_mesh_free(pt->m); free(pt->pos); free(pt->nrm); free(pt->vnode); free(pt->lit); free(pt->bv); free(pt->bi); free(pt);
        }
    }
    pg_mesh_free(m_quad); pg_mesh_free(m_hill); pg_mesh_free(m_sph); pg_mesh_free(m_cone_s); pg_mesh_free(m_cat_body);
    pg_mesh_free(m_duck); pg_mesh_free(m_curtain[0]); pg_mesh_free(m_curtain[1]); pg_mesh_free(m_floorbase);
    inited = false;
}

float scene_bake_ms(void) { return bake_ms_v; }
float scene_reflect(int venue) { return V[venue].reflect; }
void scene_update(int venue, float day) { venue_blend(&V[venue], day, false); }
int scene_tris_est(int venue) { int n = 0; for (int p = 0; p < V[venue].np; p++) n += V[venue].parts[p]->m->ni / 3; return n; }

/* ------------------------------------------------------------------ per-frame helpers */
static float fract(float x) { return x - floorf(x); }
static float hash1(int i) { uint32_t h = (uint32_t)i * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return (float)(h & 0xFFFF) / 65536.0f; }
static PG_Color scale_col(PG_Color c, float k, float a) { return pg_rgba((uint8_t)fminf(255, c.r * k), (uint8_t)fminf(255, c.g * k), (uint8_t)fminf(255, c.b * k), (uint8_t)(a < 0 ? 0 : a > 1 ? 255 : a * 255)); }

void scene_sky(int venue, float day)
{
    Key k = key_blend(day);
    pg3d_sky(k.zen, k.hor);
    PG_Color fog = pg_color_lerp(k.hor, k.zen, 0.2f);
    if (venue == 1) pg3d_fog(fog, 900, 4200); else pg3d_fog(fog, 1100, 7000);
}

void scene_light_instrument(int venue, float day)
{
    Key k = key_blend(day);
    float lamp_k = k.lamp, sun = k.sun_i;
    float kr = (k.sun_col.r / 255.0f) * sun * 0.40f + 1.0f * lamp_k * 0.42f + 0.30f;
    float kg = (k.sun_col.g / 255.0f) * sun * 0.40f + 0.80f * lamp_k * 0.42f + 0.29f;
    float kb = (k.sun_col.b / 255.0f) * sun * 0.40f + 0.55f * lamp_k * 0.42f + 0.28f;
    float hr = (k.hor.r + k.zen.r) / 510.0f, hg = (k.hor.g + k.zen.g) / 510.0f, hb = (k.hor.b + k.zen.b) / 510.0f;
    float am = 0.30f + 0.28f * k.amb;
    PG_Color key = col3(kr, kg, kb);
    PG_Color up = col3(hr * am + 0.20f + 0.10f * lamp_k, hg * am + 0.19f + 0.07f * lamp_k, hb * am + 0.20f);
    static const float fl[3][3] = { { 0.50f, 0.38f, 0.28f }, { 0.34f, 0.40f, 0.24f }, { 0.42f, 0.28f, 0.18f } };
    PG_Color dn = col3(fl[venue][0] * (0.35f + 0.4f * k.amb) + 0.08f, fl[venue][1] * (0.35f + 0.4f * k.amb) + 0.07f, fl[venue][2] * (0.35f + 0.4f * k.amb) + 0.07f);
    pg3d_light(vec(0.38f, 0.78f, 0.62f), key, up, dn);
}

static void sprite_bg(PG_Tex t, PG_V3 p, float w, float h, PG_Color c) { pg3d_sprite(t, p, w, h, 0, c, PG3D_BG | PG3D_UNLIT | PG3D_NOFOG); }
static void quad_bg(PG_Tex t, float x, float y, float z, float w, float h, PG_Color tint)
{
    PG_M4 m = pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_scale(w * 0.5f, h * 0.5f, 1));
    pg3d_mesh(m_quad, t, &m, tint, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
}

/* sun / moon, stars, drifting clouds: BG sprites at the far plane, drawn before everything else */
static void sky_objects(const Key *k, float t, int venue)
{
    PG_Tex glow = pg3d_builtin(PG3D_TEX_GLOW), disc = pg3d_builtin(PG3D_TEX_DISC), star = pg3d_builtin(PG3D_TEX_STAR);
    if (k->star > 0.02f) {
        for (int i = 0; i < 90; i++) {
            float a = hash1(i * 3 + 1) * 3.14159f * 0.9f + 0.1f, b = (hash1(i * 3 + 2) - 0.5f) * 2.8f;
            float x = sinf(b) * 5000.0f, y = 400.0f + cosf(a) * 3600.0f, tw = 0.55f + 0.45f * sinf(t * (0.6f + hash1(i) * 1.5f) + (float)i);
            if (y < 200) continue;
            sprite_bg(star, vec(x, y, -5200), 26, 26, scale_col(pg_rgb(230, 235, 255), 1, k->star * tw * (0.5f + 0.5f * hash1(i + 400))));
        }
    }
    PG_V3 sp = pg_v3_scale(k->sun, 5200.0f);
    sp.y += 0; 
    float vis = fminf(1.0f, k->sun_i * 2.5f);
    bool moon = k->star > 0.5f;
    if (vis > 0.02f) {
        PG_Color c = k->sun_col;
        sprite_bg(glow, sp, moon ? 520 : 1500, moon ? 520 : 1500, scale_col(c, 1.0f, vis * (moon ? 0.35f : 0.55f)));
        sprite_bg(disc, sp, moon ? 210 : 300, moon ? 210 : 300, scale_col(moon ? pg_rgb(235, 240, 255) : pg_rgb(255, 245, 220), 1.0f, vis));
    }
    float cloud = 1.0f - k->star * 0.8f;
    for (int i = 0; i < 6; i++) {
        float x = fmodf(hash1(i * 7) * 12000.0f + t * (8.0f + 4.0f * hash1(i)) - 6000.0f + 60000.0f, 12000.0f) - 6000.0f;
        PG_Color cc = pg_color_lerp(pg_rgb(255, 255, 255), k->hor, 0.45f);
        cc = scale_col(cc, 0.35f + 0.65f * (k->amb + 0.3f), 0.28f * cloud);
        sprite_bg(glow, vec(x, 500.0f + hash1(i + 9) * 1100.0f, -5400), 2400, 520, cc);
        sprite_bg(glow, vec(x + 500, 420.0f + hash1(i + 9) * 1100.0f, -5400), 1700, 380, cc);
    }
    (void)venue;
}

static void shafts(Venue *v, const Key *k, float t)
{
    if (k->sun_i < 0.05f || v->npane == 0) return;
    PG_V3 r = pg_v3_scale(k->sun, -1.0f);
    if (r.z < 0.08f || r.y > -0.02f) return;
    PG_Tex sh = g_tx[TX_SHAFT], glow = pg3d_builtin(PG3D_TEX_GLOW);
    float strength = k->sun_i * v->shaft_scale;
    const int S = 6;
    for (int i = 0; i < v->npane; i++) {
        const Pane *p = &v->pane[i];
        float L = fminf(1100.0f, (p->c.y - (FY + 10)) / -r.y * 0.9f), Lz = fminf(L, 900.0f / r.z);
        L = Lz;
        for (int s = 0; s < S; s++) {
            float u = (float)s / (float)(S - 1);
            PG_V3 pos = pg_v3_add(p->c, pg_v3_scale(r, L * u));
            float grow = 1.0f + 0.12f * u;
            float a = 0.085f * strength * (1.0f - 0.75f * u);
            pg3d_sprite(sh, pos, p->hw * 2.0f * grow, p->hh * 2.0f * grow, 0, pg_rgba((uint8_t)(k->sun_col.r), (uint8_t)(k->sun_col.g * 0.97f), (uint8_t)(k->sun_col.b * 0.9f), (uint8_t)(a * 255)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        }
        /* dust motes drifting in this beam */
        for (int m = 0; m < 5; m++) {
            int id = i * 5 + m;
            float u = fract(hash1(id) + t * (0.012f + 0.01f * hash1(id + 77)));
            PG_V3 pos = pg_v3_add(p->c, pg_v3_scale(r, L * u));
            pos.x += (hash1(id + 5) - 0.5f) * p->hw * 1.7f + sinf(t * 0.5f + (float)id) * 14.0f;
            pos.y += (hash1(id + 6) - 0.5f) * p->hh * 1.7f + cosf(t * 0.41f + (float)id * 1.7f) * 10.0f;
            float tw = 0.5f + 0.5f * sinf(t * 1.3f + (float)id * 2.1f);
            pg3d_sprite(glow, pos, 9, 9, 0, pg_rgba(255, 240, 210, (uint8_t)(150 * strength * tw)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        }
    }
    (void)glow;
}

/* ---- loft backdrop: two layers of skyline, windows lighting up at dusk, a train crawling on the far viaduct */
static void skyline(const Key *k, float t)
{
    PG_Color haze = pg_color_lerp(k->hor, k->zen, 0.15f);
    static const float w[10] = { 210, 160, 250, 180, 230, 150, 260, 190, 220, 170 }, h[10] = { 480, 360, 540, 430, 600, 380, 520, 450, 560, 400 };
    for (int layer = 0; layer < 2; layer++) {
        float z = layer ? -2700.0f : -1500.0f, hz = layer ? 0.78f : 1.0f;
        float day_k = 0.25f + 0.55f * k->amb;
        for (int i = 0; i < 12; i++) {
            int id = i % 10;
            float x = ((float)i - 5.5f) * (layer ? 400.0f : 330.0f) + (layer ? 90.0f : 0.0f);
            float bh = h[(id + layer * 3) % 10] * hz, bw = w[(id + layer * 5) % 10] * (layer ? 1.4f : 1.0f);
            PG_Color body = pg_color_lerp(pg_rgb(70, 82, 118), haze, layer ? 0.62f : 0.38f);
            body = scale_col(body, day_k * (layer ? 1.15f : 0.95f), 1.0f);
            quad_bg(g_tx[layer ? TX_BLDG1 : TX_BLDG0], x, -300 + bh * 0.5f, z, bw, bh, body);
            if (k->win > 0.03f)
                quad_bg(g_tx[TX_WINLIGHT], x, -300 + bh * 0.5f, z + 4, bw, bh, pg_rgba(255, 220, 140, (uint8_t)(255 * k->win * (layer ? 0.7f : 1.0f))));
        }
    }
    /* landmarks: a spired tower with a slow red beacon, a domed hall, a far pale layer */
    {
        PG_Color pale = scale_col(pg_color_lerp(pg_rgb(80, 92, 128), haze, 0.8f), 0.3f + 0.6f * k->amb, 1.0f);
        for (int i = 0; i < 9; i++) quad_bg(g_tx[TX_BLDG1], -1700.0f + 440.0f * (float)i, -300 + 300 + 90.0f * (float)(i % 4), -3900, 330, 600 + 180.0f * (float)(i % 3), pale);
        PG_Color tw = scale_col(pg_color_lerp(pg_rgb(96, 108, 150), haze, 0.5f), 0.3f + 0.65f * k->amb, 1.0f);
        quad_bg(g_tx[TX_BLDG0], 560, -300 + 400, -2300, 130, 800, tw);
        quad_bg(g_tx[TX_BLDG0], 560, 500 + 40, -2300, 80, 120, tw);
        quad_bg(g_tx[TX_STEEL], 560, 620 + 100, -2300, 7, 260, scale_col(pg_rgb(150, 160, 190), 0.4f + 0.5f * k->amb, 1.0f));
        if (k->win > 0.03f) quad_bg(g_tx[TX_WINLIGHT], 560, -300 + 400, -2296, 130, 800, pg_rgba(255, 220, 140, (uint8_t)(255 * k->win)));
        float bl = 0.5f + 0.5f * sinf(t * 1.9f);
        sprite_bg(pg3d_builtin(PG3D_TEX_GLOW), vec(560, 880, -2290), 70, 70, pg_rgba(255, 60, 40, (uint8_t)(200 * (0.35 + 0.65 * bl) * (0.5f + 0.5f * k->star))));
        PG_M4 dm = pg_m4_mul(pg_m4_translate(-760, -330, -2500), pg_m4_scale(300, 260, 140));
        pg3d_mesh(m_hill, g_tx[TX_STEEL], &dm, scale_col(pg_color_lerp(pg_rgb(110, 125, 160), haze, 0.5f), 0.35f + 0.6f * k->amb, 1.0f), PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
        if (k->win > 0.03f) sprite_bg(pg3d_builtin(PG3D_TEX_GLOW), vec(-760, -40, -2490), 300, 90, pg_rgba(255, 210, 140, (uint8_t)(110 * k->win)));
    }
    /* distant train: a row of lit carriage windows sliding along a viaduct */
    float tx = fmodf(t * 26.0f, 5200.0f) - 2600.0f;
    for (int c = 0; c < 6; c++) {
        PG_V3 p = vec(tx - (float)c * 70.0f, 20, -2000);
        sprite_bg(pg3d_builtin(PG3D_TEX_GLOW), p, 54, 22, pg_rgba(255, 230, 170, (uint8_t)(70 + 160 * k->win)));
    }
}

static void park_backdrop(const Key *k, float t)
{
    PG_Color haze = pg_color_lerp(k->hor, k->zen, 0.15f);
    float day_k = 0.2f + 0.6f * k->amb;
    for (int i = 0; i < 3; i++) {                                       /* far hills */
        PG_Color c = scale_col(pg_color_lerp(pg_rgb(70, 110, 80), haze, 0.55f + 0.12f * (float)i), day_k * (1.0f - 0.1f * (float)i), 1.0f);
        PG_M4 m = pg_m4_mul(pg_m4_translate(-1400.0f + 1400.0f * (float)i, FY - 40, -3600.0f - 300.0f * (float)i), pg_m4_scale(1500, 330 - 40.0f * (float)i, 400));
        pg3d_mesh(m_hill, g_tx[TX_GRASS], &m, c, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
    }
    /* the lake: sky colour with a sun glitter path */
    PG_Color lake = scale_col(pg_color_lerp(k->zen, k->hor, 0.55f), 0.75f, 1.0f);
    PG_M4 lm = pg_m4_mul(pg_m4_translate(0, FY - 14, -1500), pg_m4_mul(pg_m4_rot_x(-PG_PI * 0.5f), pg_m4_scale(5000, 1300, 1)));
    pg3d_mesh(m_quad, pg3d_white(), &lm, lake, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
    if (k->sun_i > 0.05f) for (int i = 0; i < 18; i++) {
        float x = k->sun.x * 1500.0f + (hash1(i) - 0.5f) * 260.0f, z = -900.0f - hash1(i + 30) * 1100.0f;
        float tw = 0.5f + 0.5f * sinf(t * (1.0f + hash1(i + 3)) + (float)i * 3.0f);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vec(x, FY - 10, z), 60, 12, 0, pg_rgba(k->sun_col.r, k->sun_col.g, k->sun_col.b, (uint8_t)(120 * tw * fminf(1.0f, k->sun_i))), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
    }
}

static void home_backdrop(const Key *k, float t)
{
    PG_Color haze = pg_color_lerp(k->hor, k->zen, 0.15f);
    float day_k = 0.2f + 0.6f * k->amb;
    for (int i = 0; i < 2; i++) {
        PG_Color c = scale_col(pg_color_lerp(pg_rgb(60, 105, 60), haze, 0.25f + 0.25f * (float)i), day_k, 1.0f);
        PG_M4 m = pg_m4_mul(pg_m4_translate(-480.0f + 960.0f * (float)i, -40, -1500.0f - 400.0f * (float)i), pg_m4_scale(700, 380, 300));
        pg3d_mesh(m_hill, g_tx[TX_LEAVES], &m, c, PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED);
    }
    PG_Color hedge = scale_col(pg_rgb(70, 130, 60), day_k * 0.9f, 1.0f);
    quad_bg(g_tx[TX_LEAVES], 0, -80, -900, 2600, 260, hedge);
    (void)t;
}

/* ---- life: birds, ducks, fireflies, curtains, cat, fire */
static void wing_tri(PG_V3 c, float span, float flap, PG_Color col)
{
    PG_Vertex a = { c.x, c.y, c.z, 0, 0, 1, 0.5f, 0.5f, col }, b = a, d = a;
    b.x = c.x - span; b.y = c.y + flap * span * 0.6f; b.z = c.z; d.x = c.x + span; d.y = b.y;
    PG_Vertex m = a; m.y = c.y - span * 0.18f; m.x = c.x - span * 0.2f;
    pg3d_tri(pg3d_white(), &a, &b, &m, PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    m.x = c.x + span * 0.2f;
    pg3d_tri(pg3d_white(), &a, &m, &d, PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
}

static void park_life(const Key *k, float t)
{
    PG_Color dark = scale_col(pg_rgb(40, 44, 60), 0.4f + 0.6f * k->amb, 1.0f);
    for (int i = 0; i < 4; i++) {            /* birds crossing the sky */
        float x = fmodf(t * (22.0f + 6.0f * (float)i) + (float)i * 700.0f, 3200.0f) - 1600.0f;
        PG_V3 p = vec(x, 330 + 70 * sinf(t * 0.2f + (float)i) + (float)i * 50, -1400);
        float fl = sinf(t * 5.0f + (float)i * 2.0f);
        wing_tri(p, 26, fl, scale_col(dark, 1, 1.0f - k->star * 0.8f));
    }
    for (int i = 0; i < 3; i++) {            /* ducks */
        float x = -700.0f + fmodf(t * (9.0f + 3.0f * (float)i) + (float)i * 500.0f, 1700.0f), z = -1000 - 220.0f * (float)i;
        PG_M4 mb = pg_m4_mul(pg_m4_translate(x, FY - 4, z), pg_m4_scale(34, 16, 20));
        PG_M4 mh = pg_m4_mul(pg_m4_translate(x + 30, FY + 18, z), pg_m4_scale(12, 12, 12));
        PG_Color c = scale_col(pg_rgb(150, 110, 70), 0.4f + 0.6f * k->amb, 1.0f);
        pg3d_mesh(m_duck, g_tx[TX_FUR], &mb, c, PG3D_UNLIT);
        pg3d_mesh(m_duck, g_tx[TX_PLANT], &mh, scale_col(pg_rgb(60, 140, 70), 0.4f + 0.6f * k->amb, 1.0f), PG3D_UNLIT);
        pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vec(x, FY - 12, z), 120, 14, 0, pg_rgba(255, 255, 255, (uint8_t)(40 * k->amb)), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
    }
    if (k->star > 0.2f)                       /* fireflies */
        for (int i = 0; i < 18; i++) {
            float x = -520 + hash1(i) * 1040 + sinf(t * 0.4f + (float)i) * 40, y = FY + 30 + hash1(i + 50) * 260 + sinf(t * 0.6f + (float)i * 1.3f) * 25, z = -380 + hash1(i + 90) * 300;
            float tw = 0.5f + 0.5f * sinf(t * (1.2f + hash1(i + 7)) + (float)i * 5.0f);
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vec(x, y, z), 20, 20, 0, pg_rgba(210, 255, 120, (uint8_t)(200 * k->star * tw)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        }
}

static void home_life(const Key *k, float t)
{
    /* curtains swaying */
    for (int side = 0; side < 2; side++) {
        PG_Mesh *m = m_curtain[side];
        float x0 = side ? 205.0f : -325.0f, wid = 120.0f, top = 330.0f, bot = FY + 8.0f;
        for (int j = 0; j < 8; j++) for (int c = 0; c < 5; c++) {
            float u = (float)c / 4.0f, vv = (float)j / 7.0f;
            float sway = sinf(t * 0.55f + vv * 2.0f + (float)side * 1.7f) * 9.0f * vv + sinf(t * 1.3f + u * 6.0f) * 2.0f * vv;
            float fold = sinf(u * 6.28f * 2.0f) * 7.0f;
            PG_Vertex *vx = &m->v[j * 5 + c];
            vx->x = x0 + u * wid + sway * (side ? -1.0f : 1.0f); vx->y = top - (top - bot) * vv; vx->z = WZ + 14 + fold;
            vx->nx = 0; vx->ny = 0; vx->nz = 1;
            float lt = 0.78f + 0.22f * cosf(u * 6.28f * 2.0f);
            vx->c = col3(lt, lt, lt);
        }
        PG_M4 id = pg_m4_identity();
        pg3d_mesh(m, g_tx[TX_CURTAIN], &id, WHITE, PG3D_TWOSIDED);
    }
    /* sleeping cat on the sill */
    float br = 1.0f + 0.045f * sinf(t * 1.9f);
    PG_Color fur = pg_color_lerp(pg_rgb(150, 120, 100), pg_rgb(255, 235, 215), 0.2f + 0.5f * k->amb);
    PG_M4 mb = pg_m4_mul(pg_m4_translate(110, 62 + 24, WZ - 8), pg_m4_scale(38, 22 * br, 24));
    PG_M4 mh = pg_m4_mul(pg_m4_translate(66, 62 + 20, WZ - 4), pg_m4_scale(17, 15, 15));
    PG_M4 mt = pg_m4_mul(pg_m4_translate(150, 62 + 12, WZ - 2), pg_m4_scale(24, 8, 8));
    pg3d_mesh(m_cat_body, g_tx[TX_FUR], &mb, fur, 0);
    pg3d_mesh(m_cat_body, g_tx[TX_FUR], &mh, fur, 0);
    pg3d_mesh(m_cat_body, g_tx[TX_FUR], &mt, fur, 0);
    for (int e = 0; e < 2; e++) {
        PG_M4 me = pg_m4_mul(pg_m4_translate(58.0f + 14.0f * (float)e, 62 + 36, WZ - 4), pg_m4_mul(pg_m4_rot_z((e ? -0.2f : 0.2f)), pg_m4_scale(6, 8, 4)));
        pg3d_mesh(m_cone_s, g_tx[TX_FUR], &me, fur, 0);
    }
    /* fire glow */
    float fl = 0.8f + 0.2f * sinf(t * 2.3f) * sinf(t * 1.1f + 1.0f);
    float inten = 0.35f + 0.65f * k->lamp;
    PG_V3 fp = vec(556, FY + 52, -262);
    for (int i = 0; i < 3; i++) {
        float sc = 1.0f + 0.15f * sinf(t * (1.7f + (float)i * 0.4f) + (float)i);
        pg3d_sprite(g_tx[TX_FIRE], pg_v3(fp.x - 2, fp.y - 6 + (float)i * 3, fp.z + (float)i * 4 - 6), 42 * sc, 62 * sc * fl, 0, pg_rgba(255, 255, 255, (uint8_t)(210 * inten)), PG3D_UNLIT | PG3D_NOFOG | PG3D_TWOSIDED);
    }
    pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vec(540, FY + 55, -260), 280, 200, 0, pg_rgba(255, 140, 60, (uint8_t)(90 * inten * fl)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
}

static void bloom(int venue, const Key *k, float t)
{
    PG_Tex glow = pg3d_builtin(PG3D_TEX_GLOW);
    float fl = 0.92f + 0.08f * sinf(t * 1.7f);
    if (k->lamp > 0.02f) {
        for (int i = 0; i < V[venue].nl; i++) {
            const Lamp *l = &V[venue].lamp[i];
            if (venue == 2 && i == 1) continue;
            pg3d_sprite(glow, l->pos, 230, 230, 0, pg_rgba(l->col.r, l->col.g, l->col.b, (uint8_t)(150 * k->lamp * fl)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
            pg3d_sprite(glow, l->pos, 80, 80, 0, pg_rgba(255, 245, 220, (uint8_t)(190 * k->lamp * fl)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
        }
    }
    if (k->sun_i > 0.05f && k->star < 0.5f && k->sun.z < -0.3f) {      /* sun bloom through the window / trees */
        float x, y, d;
        if (pg3d_project(pg_v3_scale(k->sun, 5200.0f), &x, &y, &d))
            if (y > 0 && y < PG_H) pg3d_sprite(glow, pg_v3_scale(k->sun, 3000.0f), 900, 900, 0, pg_rgba(k->sun_col.r, k->sun_col.g, k->sun_col.b, (uint8_t)(50 * k->sun_i)), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_NOFOG);
    }
}

void scene_render(int venue, float day, float t, bool unused)
{
    (void)unused;
    Venue *v = &V[venue];
    Key k = key_blend(day);
    sky_objects(&k, t, venue);
    if (venue == 0) skyline(&k, t); else if (venue == 1) park_backdrop(&k, t); else home_backdrop(&k, t);
    PG_M4 id = pg_m4_identity();
    for (int i = 0; i < v->np; i++) {
        Part *p = v->parts[i];
        if (p->is_floor || p->after_floor) continue;
        pg3d_mesh(p->m, p->tex, &id, p->tint, p->flags | PG3D_UNLIT);
    }
    /* opaque base under the (semi-transparent, reflective) floor */
    const Part *fp = v->parts[v->floor_part];
    float rr = 0, gg = 0, bb = 0; int n = 0;
    for (int i = 0; i < fp->m->nv; i += 37) { rr += fp->m->v[i].c.r; gg += fp->m->v[i].c.g; bb += fp->m->v[i].c.b; n++; }
    float s = n ? 0.45f / (float)n : 0;
    PG_M4 fm = pg_m4_mul(pg_m4_translate(0, FY - 0.5f, -4), pg_m4_mul(pg_m4_rot_x(-PG_PI * 0.5f), pg_m4_scale(640, 416, 1)));
    pg3d_mesh(m_floorbase, pg3d_white(), &fm, pg_rgb((uint8_t)fminf(255, rr * s), (uint8_t)fminf(255, gg * s), (uint8_t)fminf(255, bb * s)), PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    (void)fp;
}

/* after the reflection has been submitted: the glossy floor itself, rugs, window sheen */
void scene_floor(int venue, float day, float t)
{
    Venue *v = &V[venue];
    Key k = key_blend(day);
    PG_M4 id = pg_m4_identity();
    const Part *fp = v->parts[v->floor_part];
    for (int i = 0; i < v->np; i++) if (v->parts[i]->is_floor) pg3d_mesh(v->parts[i]->m, v->parts[i]->tex, &id, pg_rgba(255, 255, 255, (uint8_t)(255.0f * (1.0f - v->reflect))), v->parts[i]->flags | PG3D_UNLIT);
    (void)fp;
    for (int i = 0; i < v->np; i++) if (v->parts[i]->after_floor) pg3d_mesh(v->parts[i]->m, v->parts[i]->tex, &id, v->parts[i]->tint, v->parts[i]->flags | PG3D_UNLIT);
    /* sheen of the window on the polished floor */
    if (venue != 1 && k.sun_i > 0.05f) {
        PG_V3 r = pg_v3_scale(k.sun, -1.0f);
        if (r.z > 0.08f) for (int i = 0; i < v->npane; i += (venue == 0 ? 1 : 1)) {
            const Pane *p = &v->pane[i];
            float tt = (p->c.y - FY) / -r.y;
            float zc = p->c.z + r.z * tt, xc = p->c.x + r.x * tt;
            if (zc > 380) continue;
            pg3d_sprite(pg3d_builtin(PG3D_TEX_GLOW), vec(xc, FY + 0.6f, zc), p->hw * 1.6f, 90, 0, pg_rgba(k.sun_col.r, k.sun_col.g, k.sun_col.b, (uint8_t)(70 * k.sun_i * v->reflect * 2.0f)), PG3D_BG | PG3D_UNLIT | PG3D_NOFOG);
        }
    }
    (void)t;
}

/* drawn with the instrument: everything that is sorted with it */
void scene_props(int venue, float day, float t)
{
    Venue *v = &V[venue];
    Key k = key_blend(day);
    shafts(v, &k, t);
    if (venue == 1) park_life(&k, t); else if (venue == 2) home_life(&k, t);
    bloom(venue, &k, t);
}

void scene_shadow(int venue, float day, float x, float z, float rx, float rz, float height)
{
    Key k = key_blend(day);
    int n = (int)ceilf(rx / fmaxf(rz, 20.0f)) + 1; if (n > 12) n = 12;
    float lit = 0.5f + 0.5f * (venue == 1 ? 1.0f : 0.8f);
    for (int i = 0; i < n; i++) {
        float f = n > 1 ? (float)i / (float)(n - 1) * 2.0f - 1.0f : 0.0f;
        pg3d_blob_shadow(x + f * rx, FY + 0.7f, z, rz * 1.15f, 0.55f * lit);
    }
    if (k.sun_i > 0.04f && k.sun.y > 0.05f && k.sun.z < 0.2f) {          /* cast shadow, stretched away from the sun */
        float dx = -k.sun.x / k.sun.y * height * 0.5f, dz = -k.sun.z / k.sun.y * height * 0.5f;
        float L = sqrtf(dx * dx + dz * dz); if (L > 520) { dx *= 520 / L; dz *= 520 / L; }
        for (int i = 0; i < n; i++) {
            float f = n > 1 ? (float)i / (float)(n - 1) * 2.0f - 1.0f : 0.0f;
            pg3d_blob_shadow(x + f * rx + dx, FY + 0.5f, z + dz, rz * 1.5f, 0.38f * fminf(1.0f, k.sun_i));
        }
    }
}
