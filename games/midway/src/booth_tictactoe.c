/* booth_tictactoe.c - TIC-TAC-TOE TOSS.
 *
 * The real game is an open black case: the lid stands up as a blue backboard with a white painted noughts-and-
 * crosses grid, the base is a 3 x 3 tray of nine square bins (blue floors, white dividers, red frame) and you toss
 * bean bags into the bins.  Here the unit stands on a black-draped table in front of a brick wall, built larger than
 * life and leaning back at 63 degrees so that every bin faces the child.
 *
 * Play: every throw is a bean bag (red, blue, alternating).  aim() snaps a ray that comes near a bin to a point inside
 * that bin; the bag flops in with a soft thud, slides down to the lower divider of its bin and stays (two per bin; a
 * third pushes the oldest one out).  A bin with a bag lights up.
 * Goal without reading: the wanted bins (a row, a column, a diagonal, later two lines, the four corners, all nine)
 * pulse with a gold frame.  Each wanted bin that gets a bag cheers; when all are full a gold bar sweeps along the line,
 * the prize ceremony runs, the tray tips forward so the bags slide out, tips back, and the next pattern appears.
 * Twists: every few rounds one wanted bin has a springy yellow flap (the first bag boings out, the second stays) or
 * the whole unit slowly rocks side to side.  After 40 s without progress the wanted bins catch bags from wider away.
 *
 * Tray frame: u right, v up the slope, w out of the floor towards the player.  Everything of the unit is modelled
 * in that frame and placed with the tray matrix, which keeps the front-bottom edge fixed when the tray tips.
 * Sorting (no depth buffer): all of the unit is PG3D_BG in this order: backboard, case, rails, bin floors, column
 * dividers, then row by row (divider above the row, flap, bags of the row), and the front rail last, so a bag lying
 * against a divider is correctly hidden a little by it.  Only the thrown / bouncing bags are depth sorted.
 */
#include "midway.h"

#include <math.h>
#include <string.h>

/* ------------------------------------------------------------------ geometry (cm) */
#define TB       40.0f                    /* bin, clear inside */
#define DV        5.0f                    /* divider thickness */
#define FR        8.0f                    /* frame thickness */
#define IN_W    (3.0f * TB + 2.0f * DV)   /* 130 */
#define HALF    (IN_W * 0.5f + FR)        /* 73: half size of the whole tray */
#define DIV_H     8.0f
#define FRM_H    11.0f
#define ALPHA    (63.0f * PG_PI / 180.0f)
#define TIP_MAX  (13.0f * PG_PI / 180.0f)
#define FRONT_Y  76.0f                    /* front-bottom edge of the tray */
#define FRONT_Z (-110.0f)
#define TABLE_Y  70.0f
#define LID_H    50.0f
#define LID_PSI  (72.0f * PG_PI / 180.0f)
#define BAG_S     1.26f
#define BAG_REST  6.2f
#define MAXBAG    3

enum { PH_BUILD, PH_PLAY, PH_SWEEP, PH_CLEAR };

typedef struct {
    bool  on, leaving;
    int   team;
    float u, v, w, ru, rv, rot, rrot, s, vv, wob;
} Bag;

typedef struct { Bag bag[MAXBAG]; bool wanted, filled, flap; float lit, flap_t; int row, col; } Bin;

typedef struct { PG_V3 p, v; float rot, age; int team; bool on; } Fly;

typedef struct { int n; int b[5]; } Poly;

static Bin   g_bin[9];
static Poly  g_poly[3];
static int   g_npoly;
static Fly   g_fly[4];
static int   g_round, g_phase, g_twist;       /* twist: 0 none, 1 flap, 2 rock */
static float g_t, g_clock, g_away, g_tip, g_rock, g_swayx;
static bool  g_widen, g_prized, g_flap_armed;
static int   g_flap_bin;
static int   g_last_mask;
static float g_ca, g_sa, g_cy, g_cz, g_a;     /* tray cache: cos a, sin a, centre y, centre z, tilt angle */

static PG_Mesh *g_hdiv, *g_vdiv, *g_rail_s, *g_rail_t, *g_rail_b, *g_binq, *g_lid, *g_quad, *g_bag3, *g_bag5, *g_flap, *g_tabletop, *g_tablefront, *g_qs;
static PG_Tex   g_tfl[2], g_tband, g_tlid, g_tbag, g_tbrick, g_tcloth, g_thaz;

static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float smooth(float t) { t = clampf(t, 0, 1); return t * t * (3.0f - 2.0f * t); }
static inline float bin_u(int col) { return ((float)col - 1.0f) * (TB + DV); }
static inline float bin_v(int row) { return (1.0f - (float)row) * (TB + DV); }

/* ------------------------------------------------------------------ the tray frame */
static void tray_cache(void)
{
    g_a = ALPHA + TIP_MAX * g_tip;
    g_ca = cosf(g_a); g_sa = sinf(g_a);
    g_cy = FRONT_Y + HALF * g_sa;
    g_cz = FRONT_Z - HALF * g_ca;
}

static PG_V3 lw(float u, float v, float w)
{
    return pg_v3(g_swayx + u, g_cy + v * g_sa + w * g_ca, g_cz - v * g_ca + w * g_sa);
}

static PG_V3 to_local(PG_V3 p)
{
    float dy = p.y - g_cy, dz = p.z - g_cz;
    return pg_v3(p.x - g_swayx, dy * g_sa - dz * g_ca, dy * g_ca + dz * g_sa);
}

static PG_V3 dir_local(PG_V3 d) { return pg_v3(d.x, d.y * g_sa - d.z * g_ca, d.y * g_ca + d.z * g_sa); }

static PG_M4 tray_m(void)
{
    return pg_m4_mul(pg_m4_translate(g_swayx, g_cy, g_cz), pg_m4_rot_x(-(PG_PI * 0.5f - g_a)));
}

static PG_M4 lm(float u, float v, float w) { return pg_m4_mul(tray_m(), pg_m4_translate(u, v, w)); }

/* the backboard hinges at the top rail and leans back at LID_PSI */
static PG_V3 lid_origin(void) { return lw(0, HALF, 5.5f); }
static PG_M4 lid_m(void)
{
    PG_V3 o = lid_origin();
    return pg_m4_mul(pg_m4_translate(o.x, o.y, o.z), pg_m4_rot_x(-(PG_PI * 0.5f - LID_PSI)));
}

/* ------------------------------------------------------------------ small mesh builder (bags) */
static PG_Vertex g_sv[400];
static uint16_t  g_si[1200];
static int       g_snv, g_sni;

static int bv(float x, float y, float z, float nx, float ny, float nz, float u, float v)
{
    PG_Vertex *p = &g_sv[g_snv];
    p->x = x; p->y = y; p->z = z; p->nx = nx; p->ny = ny; p->nz = nz; p->u = u; p->v = v; p->c = pg_rgb(255, 255, 255);
    return g_snv++;
}

static void bt(int a, int b, int c)
{
    PG_Vertex *A = &g_sv[a], *B = &g_sv[b], *C = &g_sv[c];
    PG_V3 e1 = pg_v3(B->x - A->x, B->y - A->y, B->z - A->z), e2 = pg_v3(C->x - A->x, C->y - A->y, C->z - A->z);
    PG_V3 n = pg_v3_cross(e1, e2);
    float d = n.x * (A->nx + B->nx + C->nx) + n.y * (A->ny + B->ny + C->ny) + n.z * (A->nz + B->nz + C->nz);
    if (d < 0) { int t = b; b = c; c = t; }
    g_si[g_sni++] = (uint16_t)a; g_si[g_sni++] = (uint16_t)b; g_si[g_sni++] = (uint16_t)c;
}

static PG_Mesh *bfin(void)
{
    PG_Mesh *m = pg_mesh_build(g_sv, g_snv, g_si, g_sni);
    g_snv = 0; g_sni = 0;
    return m;
}

/* the bean bag: a puffy pillow, thin along y, half size 7.6 */
static PG_Mesh *make_bag(int N)
{
    const float HS = 7.6f, T = 4.8f;
    int top[7][7], bot[7][7];
    for (int j = 0; j <= N; j++)
        for (int i = 0; i <= N; i++) {
            float fx = -1.0f + 2.0f * (float)i / (float)N, fz = -1.0f + 2.0f * (float)j / (float)N;
            float cx = cosf(fx * PG_PI * 0.5f), cz = cosf(fz * PG_PI * 0.5f);
            float h = T * cx * cz;
            float dhx = -T * sinf(fx * PG_PI * 0.5f) * (PG_PI * 0.5f) * cz / HS, dhz = -T * cx * sinf(fz * PG_PI * 0.5f) * (PG_PI * 0.5f) / HS;
            float nl = sqrtf(dhx * dhx + 1.0f + dhz * dhz);
            float u = (float)i / (float)N, v = (float)j / (float)N;
            float sx = fx * (1.0f - 0.10f * fz * fz), sz = fz * (1.0f - 0.10f * fx * fx);
            top[j][i] = bv(sx * HS, h, sz * HS, -dhx / nl, 1.0f / nl, -dhz / nl, u, v);
            bot[j][i] = bv(sx * HS, -h, sz * HS, -dhx / nl, -1.0f / nl, dhz / nl, u, v);
        }
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            bt(top[j][i], top[j + 1][i], top[j + 1][i + 1]); bt(top[j][i], top[j + 1][i + 1], top[j][i + 1]);
            bt(bot[j][i], bot[j + 1][i], bot[j + 1][i + 1]); bt(bot[j][i], bot[j + 1][i + 1], bot[j][i + 1]);
        }
    return bfin();
}

/* ------------------------------------------------------------------ painting */
static uint32_t rgb32(float r, float g, float b)
{
    int R = (int)r, G = (int)g, B = (int)b;
    R = R < 0 ? 0 : (R > 255 ? 255 : R); G = G < 0 ? 0 : (G > 255 ? 255 : G); B = B < 0 ? 0 : (B > 255 ? 255 : B);
    return PG_ARGB(255, R, G, B);
}

static PG_Tex finish_tex(PG_Image *im)
{
    pg_img_ps1(im);
    PG_Tex tx = pg3d_texture(im);
    pg_img_free(im);
    return tx;
}

static float seg_dist(float px, float py, float ax, float ay, float bx, float by)
{
    float dx = bx - ax, dy = by - ay, t = ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy);
    t = clampf(t, 0, 1);
    float qx = ax + dx * t - px, qy = ay + dy * t - py;
    return sqrtf(qx * qx + qy * qy);
}

/* coverage 0..1 of a shape from its signed distance (cm) */
static float cover(float d) { return clampf(0.5f - d / 1.1f, 0, 1); }

static float x_dist(float px, float py, float cx, float cy, float r) { return fminf(seg_dist(px, py, cx - r, cy - r, cx + r, cy + r), seg_dist(px, py, cx - r, cy + r, cx + r, cy - r)); }
static float o_dist(float px, float py, float cx, float cy, float r) { float dx = px - cx, dy = py - cy; return fabsf(sqrtf(dx * dx + dy * dy) - r); }

/* kind 0: faint X, 1: faint O; the floor of a bin (40 cm): deep blue enamel, lighter edge, darker corners */
static PG_Tex paint_floor(int kind)
{
    const int W = 64;
    PG_Image *im = pg_img_new(W, W, 0xFF000000u);
    for (int y = 0; y < W; y++)
        for (int x = 0; x < W; x++) {
            float cx = ((float)x + 0.5f) / (float)W * TB - TB * 0.5f, cy = TB * 0.5f - ((float)y + 0.5f) / (float)W * TB;
            float edge = fmaxf(fabsf(cx), fabsf(cy)) / (TB * 0.5f);
            float k = 1.0f - 0.34f * edge * edge;
            float r = 30.0f * k, g = 78.0f * k, b = 214.0f * k;
            float m = kind == 0 ? cover(x_dist(cx, cy, 0, 0, 10.0f) - 1.5f) : cover(o_dist(cx, cy, 0, 0, 10.5f) - 1.5f);
            r += (96.0f - r) * m * 0.55f; g += (150.0f - g) * m * 0.55f; b += (255.0f - b) * m * 0.45f;
            if (edge > 0.93f) { r *= 0.55f; g *= 0.6f; b *= 0.7f; }
            im->px[y * W + x] = rgb32(r, g, b);
        }
    pg_img_noise(im, 7, 41u + (uint32_t)kind);
    return finish_tex(im);
}

/* the front band: blue enamel with white pinstripes and a row of painted stars and diamonds */
static PG_Tex paint_band(void)
{
    const int W = 128, H = 16;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float f = (float)y / (float)(H - 1);
            float r = 40.0f - 14.0f * f, g = 96.0f - 28.0f * f, b = 232.0f - 52.0f * f;
            if (y == 1 || y == H - 2) { r = 238; g = 238; b = 244; }
            im->px[y * W + x] = rgb32(r, g, b);
        }
    for (int i = 0; i < 7; i++) {
        float cx = 12.0f + 17.0f * (float)i;
        if (i == 3) pg_img_star(im, cx, 8.0f, 6.0f, 2.6f, 5, -PG_PI * 0.5f, 0xFFFFD84Au);
        else if (i % 2 == 0) pg_img_star(im, cx, 8.0f, 4.0f, 1.8f, 4, 0.0f, 0xFFEFF2FFu);
        else pg_img_disc(im, cx, 8.0f, 2.6f, 0xFFEFF2FFu);
    }
    pg_img_noise(im, 5, 52u);
    return finish_tex(im);
}

/* the backboard 150 x 50 cm: blue enamel, navy frame, white grid, crosses (red) and noughts (cream) */
static PG_Tex paint_lid(void)
{
    const int W = 128, H = 64;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    static const int cell[9] = { 1, 0, 2, 0, 2, 1, 2, 0, 2 };         /* 0 empty 1 O 2 X (a game in progress) */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float cx = ((float)x + 0.5f) / (float)W * 150.0f - 75.0f, cy = 25.0f - ((float)y + 0.5f) / (float)H * 50.0f;
            float f = (float)y / (float)(H - 1);
            float r = 40.0f - 16.0f * f, g = 92.0f - 30.0f * f, b = 232.0f - 60.0f * f;
            float rim = fminf(75.0f - fabsf(cx), 25.0f - fabsf(cy));
            if (rim < 3.0f) { r = 14; g = 22; b = 70; }
            else if (rim < 4.6f) { r = 236; g = 238; b = 246; }
            /* the grid */
            float gd = fminf(fabsf(fabsf(cx) - 7.0f), fabsf(fabsf(cy) - 7.0f)) - 1.2f;
            bool in = fabsf(cx) < 21.5f && fabsf(cy) < 21.5f;
            float m = in ? cover(gd) : 0.0f;
            float R = r + (238.0f - r) * m, G = g + (240.0f - g) * m, B = b + (248.0f - b) * m;
            /* pieces */
            for (int k = 0; k < 9; k++) {
                if (!cell[k]) continue;
                float px = ((float)(k % 3) - 1.0f) * 14.0f, py = (1.0f - (float)(k / 3)) * 14.0f;
                if (cell[k] == 1) { float mm = cover(o_dist(cx, cy, px, py, 4.2f) - 1.0f); R += (252.0f - R) * mm; G += (228.0f - G) * mm; B += (150.0f - B) * mm; }
                else { float mm = cover(x_dist(cx, cy, px, py, 3.8f) - 1.0f); R += (232.0f - R) * mm; G += (54.0f - G) * mm; B += (54.0f - B) * mm; }
            }
            /* big painted pieces on both sides */
            float so[4][3] = { { -52, 9, 0 }, { 52, -9, 0 }, { -52, -13, 1 }, { 52, 13, 1 } };
            for (int k = 0; k < 4; k++) {
                float mm = so[k][2] < 0.5f ? cover(o_dist(cx, cy, so[k][0], so[k][1], 8.0f) - 1.7f) : cover(x_dist(cx, cy, so[k][0], so[k][1], 7.0f) - 1.7f);
                if (so[k][2] < 0.5f) { R += (252.0f - R) * mm; G += (228.0f - G) * mm; B += (150.0f - B) * mm; }
                else { R += (232.0f - R) * mm; G += (54.0f - G) * mm; B += (54.0f - B) * mm; }
            }
            im->px[y * W + x] = rgb32(R, G, B);
        }
    pg_img_noise(im, 6, 53u);
    return finish_tex(im);
}

static PG_Tex paint_bag(void)
{
    PG_Image *im = pg_img_new(64, 64, PG_ARGB(255, 238, 236, 230));
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float w = ((x ^ y) & 1) ? 0.95f : 1.0f;
            if (((x >> 1) + (y >> 1)) & 1) w *= 0.96f;
            int e = x < 63 - x ? x : 63 - x, ey = y < 63 - y ? y : 63 - y;
            if (ey < e) e = ey;
            if (e < 2) w *= 0.78f;
            im->px[y * 64 + x] = rgb32(238.0f * w, 236.0f * w, 230.0f * w);
        }
    for (int i = 6; i < 58; i++) {
        if ((i / 4) & 1) continue;
        uint32_t c = PG_ARGB(255, 92, 86, 88);
        for (int t = 0; t < 2; t++) {
            im->px[(5 + t) * 64 + i] = c; im->px[(57 + t) * 64 + i] = c; im->px[i * 64 + 5 + t] = c; im->px[i * 64 + 57 + t] = c;
        }
    }
    pg_img_noise(im, 7, 81u);
    return finish_tex(im);
}

static PG_Tex paint_brick(void)
{
    const int W = 128, H = 96;
    PG_Image *im = pg_img_new(W, H, PG_ARGB(255, 196, 184, 164));
    for (int row = 0; row < 12; row++)
        for (int k = 0; k < 5; k++) {
            int x0 = k * 32 - ((row & 1) ? 16 : 0), y0 = row * 8;
            float tone = pg_rand_range(0.82f, 1.14f), hue = pg_rand_range(-8.0f, 10.0f);
            for (int y = y0 + 1; y < y0 + 7; y++)
                for (int x = x0 + 1; x < x0 + 31; x++) {
                    int xx = ((x % W) + W) % W;
                    float edge = (y == y0 + 1 || x == x0 + 1) ? 1.10f : ((y == y0 + 6 || x == x0 + 30) ? 0.88f : 1.0f);
                    im->px[y * W + xx] = rgb32((176.0f + hue) * tone * edge, (78.0f + hue * 0.4f) * tone * edge, 52.0f * tone * edge);
                }
        }
    pg_img_noise(im, 9, 61u);
    return finish_tex(im);
}

/* the stretch cloth over the table: near black with soft vertical folds */
static PG_Tex paint_cloth(void)
{
    PG_Image *im = pg_img_new(64, 32, 0xFF000000u);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 64; x++) {
            float f = 0.5f + 0.5f * sinf((float)x * 0.62f + 1.3f * sinf((float)y * 0.15f));
            float k = 0.55f + 0.45f * f;
            im->px[y * 64 + x] = rgb32(34.0f * k, 34.0f * k, 40.0f * k);
        }
    pg_img_noise(im, 5, 71u);
    return finish_tex(im);
}

static PG_Tex paint_hazard(void)
{
    PG_Image *im = pg_img_new(32, 32, PG_ARGB(255, 250, 196, 30));
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++)
            if (((x + y) / 6) & 1) im->px[y * 32 + x] = PG_ARGB(255, 36, 30, 40);
    for (int i = 0; i < 32; i++) { im->px[i] = PG_ARGB(255, 255, 240, 170); im->px[31 * 32 + i] = PG_ARGB(255, 120, 80, 10); }
    pg_img_noise(im, 6, 91u);
    return finish_tex(im);
}

/* ------------------------------------------------------------------ rounds */
static const int LINES[8][3] = { { 0, 1, 2 }, { 3, 4, 5 }, { 6, 7, 8 }, { 0, 3, 6 }, { 1, 4, 7 }, { 2, 5, 8 }, { 0, 4, 8 }, { 2, 4, 6 } };

static void add_line(int li)
{
    if (g_npoly >= 3) return;
    Poly *p = &g_poly[g_npoly++];
    p->n = 3;
    for (int i = 0; i < 3; i++) p->b[i] = LINES[li][i];
}

/* a round: which bins are wanted */
static void pick_round(int r)
{
    g_npoly = 0;
    int k = r % 12;
    int alt = (r / 12) + (int)(pg_rand() % 3u);
    switch (k) {
    case 0: case 3: add_line((alt + (k ? 1 : 0)) % 3); break;                         /* a row */
    case 1: case 4: add_line(3 + (alt + k) % 3); break;                               /* a column */
    case 2: case 5: add_line(6 + (alt + (k == 5 ? 1 : 0)) % 2); break;                /* a diagonal */
    case 6: { int rw = (int)(pg_rand() % 3u), cl = (int)(pg_rand() % 3u); add_line(rw); add_line(3 + cl); break; }   /* an L / a T */
    case 7: add_line(1); add_line(4); break;                                          /* a plus */
    case 8: add_line(6); add_line(7); break;                                          /* a big X */
    case 9: g_poly[0].n = 5; { static const int c[5] = { 0, 2, 8, 6, 0 }; for (int i = 0; i < 5; i++) g_poly[0].b[i] = c[i]; } g_npoly = 1; break;   /* the corners */
    case 10: add_line(0); add_line(2); break;                                         /* two rows apart */
    default: add_line(0); add_line(1); add_line(2); break;                            /* blackout */
    }
    g_twist = 0;
    if (k == 3 || k == 7 || k == 10) g_twist = 1;
    else if (k == 5 || k == 8) g_twist = 2;
}

static void clear_bags(void)
{
    for (int i = 0; i < 9; i++) { memset(g_bin[i].bag, 0, sizeof g_bin[i].bag); g_bin[i].lit = 0; g_bin[i].filled = false; g_bin[i].wanted = false; g_bin[i].flap = false; }
}

static void build_round(int r)
{
    pick_round(r);
    int mask = 0;
    for (int tries = 0; tries < 4; tries++) {
        mask = 0;
        for (int p = 0; p < g_npoly; p++) for (int i = 0; i < g_poly[p].n; i++) mask |= 1 << g_poly[p].b[i];
        if (mask != g_last_mask) break;
        pick_round(r);
    }
    g_last_mask = mask;
    for (int i = 0; i < 9; i++) { g_bin[i].wanted = (mask >> i) & 1; g_bin[i].filled = false; g_bin[i].flap = false; }
    g_flap_bin = -1; g_flap_armed = false;
    if (g_twist == 1) {                                                        /* a wanted bin gets the springy flap */
        int n = 0, pick;
        for (int i = 0; i < 9; i++) if (g_bin[i].wanted) n++;
        pick = (int)(pg_rand() % (uint32_t)n);
        for (int i = 0; i < 9; i++) if (g_bin[i].wanted && pick-- == 0) { g_flap_bin = i; g_bin[i].flap = true; g_flap_armed = true; g_bin[i].flap_t = 0; }
    }
    g_widen = false; g_away = 0; g_prized = false;
}

static int wanted_left(void)
{
    int n = 0;
    for (int i = 0; i < 9; i++) if (g_bin[i].wanted && !g_bin[i].filled) n++;
    return n;
}

/* ------------------------------------------------------------------ bags in the tray */
static void spawn_fly(PG_V3 p, PG_V3 v, int team)
{
    for (int i = 0; i < 4; i++)
        if (!g_fly[i].on) { g_fly[i].on = true; g_fly[i].p = p; g_fly[i].v = v; g_fly[i].team = team; g_fly[i].age = 0; g_fly[i].rot = 0; return; }
}

static void bag_targets(Bin *bn, int row, int col)
{
    float uc = bin_u(col), vc = bin_v(row);
    int act[MAXBAG], n = 0;
    for (int i = 0; i < MAXBAG; i++) if (bn->bag[i].on && !bn->bag[i].leaving) act[n++] = i;
    float vrest = vc - TB * 0.5f + 16.5f;
    if (n == 1) { Bag *b = &bn->bag[act[0]]; b->ru = uc + clampf(b->rrot * 6.0f, -3.0f, 3.0f); b->rv = vrest + 0.6f; }
    else if (n >= 2) {
        Bag *a = &bn->bag[act[0]], *c = &bn->bag[act[1]];
        float left = c->u < a->u ? 1.0f : 0.0f;                               /* the newer bag keeps the side it landed on */
        c->ru = uc + (left ? -9.2f : 9.2f); a->ru = uc + (left ? 9.2f : -9.2f);
        a->rv = vrest + 0.3f; c->rv = vrest - 0.4f;
    }
}

static void land(int idx, int team, float u, float v, float speed)
{
    Bin *bn = &g_bin[idx];
    int row = idx / 3, col = idx % 3;
    PG_V3 at = lw(bin_u(col), bin_v(row), 12.0f);
    if (bn->flap && g_flap_armed) {                                            /* the springy flap throws the first bag back out */
        g_flap_armed = false; bn->flap_t = 0.0001f;
        PG_V3 n = pg_v3(0, g_ca, g_sa), ey = pg_v3(0, g_sa, -g_ca);
        PG_V3 vel = pg_v3_add(pg_v3_scale(n, 260.0f), pg_v3_add(pg_v3_scale(ey, -50.0f), pg_v3((u - bin_u(col)) * 4.0f, 0, 0)));
        spawn_fly(lw(u, v, 9.0f), vel, team);
        pg_sfx_boing(0.45f, 1.15f);
        mw_fx_puff(at, 14.0f, pg_rgb(255, 224, 120));
        return;
    }
    int slot = -1;
    for (int i = 0; i < MAXBAG; i++) if (!bn->bag[i].on) { slot = i; break; }
    int act = 0;
    for (int i = 0; i < MAXBAG; i++) if (bn->bag[i].on && !bn->bag[i].leaving) act++;
    if (act >= 2) {                                                            /* push the oldest one out */
        int oldest = -1;
        for (int i = 0; i < MAXBAG; i++) if (bn->bag[i].on && !bn->bag[i].leaving) { oldest = i; break; }   /* slots fill in order: the lowest is oldest */
        if (oldest >= 0) { bn->bag[oldest].leaving = true; bn->bag[oldest].vv = 0; }
    }
    if (slot < 0) for (int i = 0; i < MAXBAG; i++) if (bn->bag[i].leaving) { slot = i; break; }
    if (slot < 0) slot = 0;
    /* keep slot order = age order: shift the active bags down */
    Bag nb;
    memset(&nb, 0, sizeof nb);
    nb.on = true; nb.team = team; nb.u = u; nb.v = v; nb.w = 12.0f; nb.s = 1.0f;
    nb.rot = pg_rand_range(-0.5f, 0.5f); nb.rrot = pg_rand_range(-0.22f, 0.22f); nb.wob = 0.02f * speed;
    Bag keep[MAXBAG]; int nk = 0;
    for (int i = 0; i < MAXBAG; i++) if (bn->bag[i].on && !bn->bag[i].leaving) keep[nk++] = bn->bag[i];
    Bag lv[MAXBAG]; int nl = 0;
    for (int i = 0; i < MAXBAG; i++) if (bn->bag[i].on && bn->bag[i].leaving) lv[nl++] = bn->bag[i];
    memset(bn->bag, 0, sizeof bn->bag);
    int o = 0;
    for (int i = 0; i < nk && o < MAXBAG; i++) bn->bag[o++] = keep[i];
    if (o < MAXBAG) bn->bag[o++] = nb;
    for (int i = 0; i < nl && o < MAXBAG; i++) bn->bag[o++] = lv[i];
    bag_targets(bn, row, col);
    bn->lit = 1.0f;
    mw_snd_soft(speed);
    mw_fx_puff(at, 9.0f, team ? pg_rgb(255, 230, 150) : pg_rgb(255, 170, 160));
    if (bn->wanted && !bn->filled) {
        bn->filled = true;
        g_away = 0; g_widen = false;
        mw_cheer(lw(bin_u(col), bin_v(row), 16.0f));
        if (wanted_left() == 0 && g_phase == PH_PLAY) { g_phase = PH_SWEEP; g_t = 0; g_prized = false; }
    }
}

static void bags_update(void)
{
    for (int i = 0; i < 9; i++) {
        Bin *bn = &g_bin[i];
        int row = i / 3, col = i % 3;
        float vc = bin_v(row);
        int act = 0;
        for (int k = 0; k < MAXBAG; k++) if (bn->bag[k].on) act++;
        bn->lit += ((act ? 1.0f : 0.0f) - bn->lit) * (1.0f - expf(-4.0f * PG_DT));
        if (bn->flap_t > 0) { bn->flap_t += PG_DT; if (bn->flap_t > 1.6f) bn->flap_t = 0; }
        for (int k = 0; k < MAXBAG; k++) {
            Bag *b = &bn->bag[k];
            if (!b->on) continue;
            if (b->leaving) {
                b->vv -= (330.0f + 380.0f * g_tip) * PG_DT;
                b->v += b->vv * PG_DT;
                if (b->v < vc - TB * 0.5f - 14.0f) b->s = fmaxf(0.0f, b->s - 3.0f * PG_DT);
                if (b->s <= 0.02f || b->v < -HALF - 22.0f) b->on = false;
                continue;
            }
            float ku = 1.0f - expf(-9.0f * PG_DT);
            b->u += (b->ru - b->u) * ku;
            b->v += (b->rv - b->v) * ku;
            b->rot += (b->rrot - b->rot) * ku;
            b->w += (BAG_REST - b->w) * (1.0f - expf(-16.0f * PG_DT));
        }
        bag_targets(bn, row, col);
    }
}

/* ------------------------------------------------------------------ init / shutdown */
static void init(void)
{
    g_hdiv = pg_mesh_bevel_box(IN_W * 0.5f + 1.0f, DV * 0.5f, DIV_H * 0.5f, 0.9f);
    g_vdiv = pg_mesh_bevel_box(DV * 0.5f, IN_W * 0.5f + 1.0f, DIV_H * 0.5f, 0.9f);
    g_rail_s = pg_mesh_bevel_box(FR * 0.5f, HALF, FRM_H * 0.5f, 1.4f);
    g_rail_t = pg_mesh_bevel_box(HALF, FR * 0.5f, FRM_H * 0.5f, 1.4f);
    g_rail_b = pg_mesh_bevel_box(HALF, FR * 0.5f + 1.5f, FRM_H * 0.5f + 1.0f, 1.6f);
    g_binq = pg_mesh_quad(TB * 0.5f, TB * 0.5f);
    g_lid = pg_mesh_bevel_box(75.0f, LID_H * 0.5f, 1.6f, 1.2f);
    g_quad = pg_mesh_quad(50.0f, 37.5f);
    g_qs = pg_mesh_quad(1.0f, 1.0f);
    g_bag3 = make_bag(3);
    g_bag5 = make_bag(5);
    g_flap = pg_mesh_bevel_box(14.5f, 8.0f, 1.0f, 0.6f);
    g_tabletop = pg_mesh_floor(150.0f, 95.0f, 6, 4);
    g_tablefront = pg_mesh_quad(150.0f, TABLE_Y * 0.5f);
    g_tfl[0] = paint_floor(0); g_tfl[1] = paint_floor(1);
    g_tband = paint_band(); g_tlid = paint_lid(); g_tbag = paint_bag(); g_tbrick = paint_brick(); g_tcloth = paint_cloth(); g_thaz = paint_hazard();
    memset(g_bin, 0, sizeof g_bin);
    memset(g_fly, 0, sizeof g_fly);
    g_round = 0; g_clock = 0; g_tip = 0; g_rock = 0; g_swayx = 0; g_last_mask = -1;
    for (int i = 0; i < 9; i++) { g_bin[i].row = i / 3; g_bin[i].col = i % 3; }
    build_round(g_round);
    g_phase = PH_BUILD; g_t = 0;
    tray_cache();
}

static void shutdown(void)
{
    pg_mesh_free(g_hdiv); pg_mesh_free(g_vdiv); pg_mesh_free(g_rail_s); pg_mesh_free(g_rail_t); pg_mesh_free(g_rail_b);
    pg_mesh_free(g_binq); pg_mesh_free(g_lid); pg_mesh_free(g_quad); pg_mesh_free(g_qs); pg_mesh_free(g_bag3); pg_mesh_free(g_bag5);
    pg_mesh_free(g_flap); pg_mesh_free(g_tabletop); pg_mesh_free(g_tablefront);
}

static void enter(void) {}

/* ------------------------------------------------------------------ play */
static void next_round(void)
{
    g_round++;
    clear_bags();
    build_round(g_round);
    g_phase = PH_BUILD; g_t = 0;
}

static void sweep_stars(float t)
{
    /* sparkles travel along the polyline while the bar is drawn */
    if (g_npoly <= 0) return;
    for (int p = 0; p < g_npoly; p++) {
        const Poly *po = &g_poly[p];
        float u = clampf(t / 1.0f, 0, 1) * (float)(po->n - 1);
        int s = (int)u; if (s > po->n - 2) s = po->n - 2;
        float f = u - (float)s;
        int b0 = po->b[s], b1 = po->b[s + 1];
        float pu = bin_u(b0 % 3) + (bin_u(b1 % 3) - bin_u(b0 % 3)) * f, pv = bin_v(b0 / 3) + (bin_v(b1 / 3) - bin_v(b0 / 3)) * f;
        if (((int)(t * 60.0f)) % 4 == 0) mw_fx_stars(lw(pu, pv, 14.0f), 2, pg_rgb(255, 214, 80));
    }
}

static void update(bool active)
{
    g_clock += PG_DT;
    if (!active) {
        if (g_phase == PH_SWEEP && !mw_prize_busy()) next_round();
        else if (g_phase == PH_SWEEP) { /* wait for the ceremony */ }
        else if (g_phase == PH_CLEAR) next_round();
        if (g_phase == PH_BUILD) { g_phase = PH_PLAY; g_tip = 0; }
        g_rock += (0.0f - g_rock) * 0.05f;
        g_swayx = 6.0f * sinf(g_clock * 0.7f) * 0.0f;
        tray_cache();
        return;
    }
    switch (g_phase) {
    case PH_BUILD:
        g_t += PG_DT;
        g_tip = 1.0f - smooth(g_t / 0.9f);
        if (g_t >= 0.9f) { g_tip = 0; g_phase = PH_PLAY; g_away = 0; }
        break;
    case PH_PLAY:
        g_away += PG_DT;
        if (g_away > 40.0f && !g_widen && wanted_left() > 0) g_widen = true;
        break;
    case PH_SWEEP:
        g_t += PG_DT;
        sweep_stars(g_t);
        if (!g_prized && g_t > 1.25f) { g_prized = true; mw_prize(lw(0, 0, 40.0f)); mw_fx_confetti(lw(0, 0, 40.0f), g_npoly >= 3 ? 40 : 14); }
        if (g_prized && g_t > 1.6f && !mw_prize_busy()) { g_phase = PH_CLEAR; g_t = 0; for (int i = 0; i < 9; i++) for (int k = 0; k < MAXBAG; k++) g_bin[i].bag[k].vv = 0; }
        break;
    case PH_CLEAR:
        g_t += PG_DT;
        g_tip = smooth(g_t / 0.55f) * (1.0f - smooth((g_t - 1.35f) / 0.6f));
        for (int i = 0; i < 9; i++)
            for (int k = 0; k < MAXBAG; k++) {
                Bag *b = &g_bin[i].bag[k];
                float delay = 0.45f + 0.1f * (float)(i / 3);
                if (b->on && !b->leaving && g_t > delay) { b->leaving = true; b->vv = 0; }
            }
        if (g_t > 0.45f && g_t < 0.5f) pg_sfx_thud(0.3f);
        if (g_t >= 2.0f) next_round();
        break;
    }
    /* the rocking twist: the whole unit sways slowly */
    float rock_to = (g_twist == 2 && g_phase == PH_PLAY) ? 1.0f : 0.0f;
    g_rock += (rock_to - g_rock) * (1.0f - expf(-1.5f * PG_DT));
    g_swayx = 15.0f * g_rock * sinf(g_clock * 0.95f);
    tray_cache();
    bags_update();
    for (int i = 0; i < 4; i++) {
        Fly *f = &g_fly[i];
        if (!f->on) continue;
        f->age += PG_DT;
        f->v.y += MW_GRAVITY * PG_DT;
        f->p = pg_v3_add(f->p, pg_v3_scale(f->v, PG_DT));
        f->rot += 9.0f * PG_DT;
        if (f->p.y < TABLE_Y + 4.0f && f->p.z < -50.0f) { f->p.y = TABLE_Y + 4.0f; f->v.y = fabsf(f->v.y) * 0.3f; f->v.x *= 0.6f; f->v.z *= 0.6f; }
        if (f->p.z > -34.0f && f->p.y < MW_COUNTER_Y + 5.0f) f->on = false;
        if (f->age > 1.5f || f->p.y < 20.0f) f->on = false;
    }
}

/* ------------------------------------------------------------------ the thrown bag */
typedef struct { uint32_t serial; int hits; float t_hit, off; } BagSt;
static BagSt g_bagst[MW_MAX_BALLS];

static BagSt *bag_of(const MwBall *b)
{
    int i = (int)(b - mw_balls());
    if (i < 0 || i >= MW_MAX_BALLS) return NULL;
    BagSt *g = &g_bagst[i];
    if (g->serial != b->serial) { g->serial = b->serial; g->hits = 0; g->t_hit = 0; g->off = (float)(b->serial % 97u) * 2.399f; }
    return g;
}

static bool in_tray_footprint(PG_V3 l, float margin) { return fabsf(l.x) < HALF + margin && fabsf(l.y) < HALF + margin; }

static int nearest_bin(float u, float v)
{
    int col = (int)floorf((u + (TB + DV) * 1.5f) / (TB + DV)), row = 2 - (int)floorf((v + (TB + DV) * 1.5f) / (TB + DV));
    col = col < 0 ? 0 : (col > 2 ? 2 : col); row = row < 0 ? 0 : (row > 2 ? 2 : row);
    return row * 3 + col;
}

static void ball(MwBall *b, float dt)
{
    (void)dt;
    BagSt *g = bag_of(b);
    /* the backboard */
    {
        PG_V3 o = lid_origin();
        float sp = sinf(LID_PSI), cp = cosf(LID_PSI);
        float dy = b->p.y - o.y, dz = b->p.z - o.z;
        float v = dy * sp - dz * cp, w = dy * cp + dz * sp, u = b->p.x - o.x;
        float vw = b->v.y * cp + b->v.z * sp;
        if (fabsf(u) < 77.0f && v > -3.0f && v < LID_H + 3.0f && w < b->r + 1.6f && w > -b->r - 4.0f && vw < 0) {
            float k = -(1.0f + 0.22f) * vw;
            b->v.y += k * cp; b->v.z += k * sp;
            float pw = b->r + 1.6f - w;
            b->p.y += pw * cp; b->p.z += pw * sp;
            b->hits++;
            mw_snd_knock_wood(-vw);
        }
    }
    /* the table top */
    mw_ball_vs_box(b, pg_v3(-150, 0, -240), pg_v3(150, TABLE_Y, -50), 0.25f, NULL);
    /* into a bin */
    if (b->live) {
        PG_V3 l = to_local(b->p);
        PG_V3 lv = dir_local(b->v);
        if (in_tray_footprint(l, -2.0f) && l.z < 11.0f && lv.z < 0 && g_phase != PH_SWEEP) {
            int idx = nearest_bin(l.x, l.y);
            float sp = sqrtf(lv.x * lv.x + lv.y * lv.y + lv.z * lv.z);
            float cu = bin_u(idx % 3), cv = bin_v(idx / 3);
            land(idx, (int)(b->serial & 1u), clampf(l.x, cu - 11.0f, cu + 11.0f), clampf(l.y, cv - 11.0f, cv + 11.0f), sp);
            b->live = false;
            return;
        }
        if (in_tray_footprint(l, -2.0f) && l.z < 11.0f && lv.z < 0 && g_phase == PH_SWEEP) {   /* during the ceremony the bag just drops */
            b->v = pg_v3(0, -60, 20); b->hits++;
        }
    }
    if (g && b->live && b->hits > g->hits) {
        g->hits = b->hits;
        if (g->hits == 1) g->t_hit = b->age;
        b->v.x *= 0.30f; b->v.z *= 0.30f; b->v.y *= 0.28f;
    }
}

static void draw_ball(const MwBall *b)
{
    BagSt *g = bag_of(b);
    float s = b->r / MW_BALL_R * 1.15f, tilt, spin, off = g ? g->off : 0.0f;
    float t = b->age;
    if (!g || g->hits == 0) { tilt = 1.15f + 0.35f * sinf(t * 6.0f + off); spin = off + t * 9.0f; }
    else {
        float k = expf(-7.0f * (t - g->t_hit));
        float th = 1.15f + 0.35f * sinf(g->t_hit * 6.0f + off), sh = fmodf(off + g->t_hit * 9.0f, PG_TAU);
        tilt = th * k; spin = sh * k + off * (1.0f - k);
    }
    static const uint8_t col[2][3] = { { 226, 44, 44 }, { 250, 196, 28 } };
    const uint8_t *c = col[b->serial & 1u];
    PG_V3 p = pg_v3(b->p.x, b->p.y - 2.2f * s, b->p.z);
    PG_M4 m = pg_m4_mul(pg_m4_translate(p.x, p.y, p.z),
              pg_m4_mul(pg_m4_rot_x(tilt), pg_m4_mul(pg_m4_rot_y(spin), pg_m4_scale(s, s, s))));
    mw_mesh(g_bag5, g_tbag, &m, pg_rgb(c[0], c[1], c[2]), 0);
    float fy = -1;
    if (p.z > -MW_COUNTER_D && p.z < 0 && p.y > MW_COUNTER_Y) fy = MW_COUNTER_Y;
    else if (p.z <= -50.0f && fabsf(p.x) < 150.0f && p.z > -240.0f && p.y > TABLE_Y) fy = TABLE_Y;
    else if (p.z <= -MW_COUNTER_D) fy = 0.0f;
    if (fy >= 0) {
        float h = p.y - fy;
        if (h > -2.0f) mw_shadow(p.x, fy + 0.4f, p.z, 14.0f * s * (1.0f + h * 0.004f), 0.55f / (1.0f + h / 80.0f));
    }
}

/* generous: a ray that passes near a bin snaps into it; a ray at the backboard hits the backboard */
static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    tray_cache();
    PG_V3 lo = to_local(ro), ld = dir_local(rd);
    if (ld.z < -1e-4f) {
        float t = (6.0f - lo.z) / ld.z;
        if (t > 0) {
            float u = lo.x + ld.x * t, v = lo.y + ld.y * t;
            int best = -1; float bs = 1e30f;
            for (int i = 0; i < 9; i++) {
                float du = fabsf(u - bin_u(i % 3)), dv = fabsf(v - bin_v(i / 3));
                float need = TB * 0.5f * 1.55f, sc = 1.0f;
                if (g_bin[i].wanted && !g_bin[i].filled) { sc = g_widen ? 0.62f : 0.9f; }
                float d = fmaxf(du, dv) * sc;
                if (d < need && d < bs) { bs = d; best = i; }
            }
            if (best >= 0) {
                float cu = bin_u(best % 3), cv = bin_v(best / 3);
                float pu = cu + clampf(u - cu, -10.0f, 10.0f), pv = cv + clampf(v - cv, -10.0f, 10.0f);
                *hit = lw(pu, pv, 6.0f);
                return true;
            }
        }
    }
    /* the backboard */
    PG_V3 o = lid_origin();
    float sp = sinf(LID_PSI), cp = cosf(LID_PSI);
    float oy = ro.y - o.y, oz = ro.z - o.z;
    float ov = oy * sp - oz * cp, ow = oy * cp + oz * sp;
    float dvv = rd.y * sp - rd.z * cp, dww = rd.y * cp + rd.z * sp;
    if (dww < -1e-4f) {
        float t = (0.0f - ow) / dww;
        if (t > 0) {
            float u = ro.x - o.x + rd.x * t, v = ov + dvv * t;
            if (fabsf(u) < 80.0f && v > -2.0f && v < LID_H + 4.0f) {
                float vc = clampf(v, 1.0f, LID_H - 1.0f), uc = clampf(u, -73.0f, 73.0f);
                *hit = pg_v3(o.x + uc, o.y + vc * sp + 1.6f * cp, o.z - vc * cp + 1.6f * sp);
                return true;
            }
        }
    }
    return false;
}

static PG_V3 hint(void)
{
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < 9; i++) {
            int bi = pass == 0 ? (i + (int)(g_clock / 2.0f)) % 9 : i;
            if (g_bin[bi].wanted && !g_bin[bi].filled) return lw(bin_u(bi % 3), bin_v(bi / 3), 8.0f);
        }
    return lw(0, 0, 8.0f);
}

/* ------------------------------------------------------------------ drawing */
static void draw_brick_wall(void)
{
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++) {
            PG_M4 m = pg_m4_translate(-100.0f + 100.0f * (float)i, 118.0f + 75.0f * (float)j, MW_BACK_Z + 2.0f);
            mw_mesh(g_quad, g_tbrick, &m, pg_rgb(255, 232, 210), PG3D_BG);
        }
}

static void draw_table(bool hi)
{
    PG_M4 m = pg_m4_translate(0, TABLE_Y, -145.0f);
    mw_mesh(g_tabletop, g_tcloth, &m, MW_WHITE, PG3D_BG);
    m = pg_m4_translate(0, TABLE_Y * 0.5f, -50.0f);
    mw_mesh(g_tablefront, g_tcloth, &m, pg_rgb(210, 210, 220), PG3D_BG);
    (void)hi;
}

/* the sides of the case that closes the wedge under the tray */
static void draw_case(void)
{
    const PG_Color K = { 34, 34, 42, 255 };
    PG_V3 ft = lw(0, -HALF, 0), bt = lw(0, HALF, 0);
    float yb = TABLE_Y;
    for (int s = 0; s < 2; s++) {
        float x = g_swayx + (s ? 1.0f : -1.0f) * (HALF + 2.0f), nx = s ? 1.0f : -1.0f;
        PG_Vertex a = { x, yb, ft.z, nx, 0, 0, 0, 1, K }, b = { x, yb, bt.z, nx, 0, 0, 1, 1, K };
        PG_Vertex c = { x, bt.y, bt.z, nx, 0, 0, 1, 0, K }, d = { x, ft.y, ft.z, nx, 0, 0, 0, 0, K };
        if (s) { mw_tri(mw_tex(MW_TEX_PAINT), &a, &c, &b, PG3D_BG); mw_tri(mw_tex(MW_TEX_PAINT), &a, &d, &c, PG3D_BG); }
        else   { mw_tri(mw_tex(MW_TEX_PAINT), &a, &b, &c, PG3D_BG); mw_tri(mw_tex(MW_TEX_PAINT), &a, &c, &d, PG3D_BG); }
    }
    /* the front of the case below the tray */
    PG_Vertex a = { g_swayx - HALF - 2.0f, yb, ft.z + 0.2f, 0, 0, 1, 0, 1, K }, b = { g_swayx + HALF + 2.0f, yb, ft.z + 0.2f, 0, 0, 1, 1, 1, K };
    PG_Vertex c = { g_swayx + HALF + 2.0f, ft.y, ft.z + 0.2f, 0, 0, 1, 1, 0, K }, d = { g_swayx - HALF - 2.0f, ft.y, ft.z + 0.2f, 0, 0, 1, 0, 0, K };
    mw_tri(mw_tex(MW_TEX_PAINT), &a, &b, &c, PG3D_BG); mw_tri(mw_tex(MW_TEX_PAINT), &a, &c, &d, PG3D_BG);
}

static void draw_bag_in_tray(const Bag *b, bool shadow)
{
    static const uint8_t col[2][3] = { { 226, 44, 44 }, { 250, 196, 28 } };
    const uint8_t *c = col[b->team & 1];
    float s = BAG_S * b->s;
    if (shadow) {
        PG_M4 sm = pg_m4_mul(lm(b->u + 1.2f, b->v - 1.5f, 0.5f), pg_m4_scale(10.5f * b->s, 10.5f * b->s, 1.0f));
        mw_mesh(g_qs, pg3d_builtin(PG3D_TEX_SHADOW), &sm, pg_rgba(255, 255, 255, 190), PG3D_BG | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
    }
    PG_M4 m = pg_m4_mul(lm(b->u, b->v, b->w), pg_m4_mul(pg_m4_rot_z(b->rot), pg_m4_mul(pg_m4_rot_x(PG_PI * 0.5f), pg_m4_scale(s, s, s))));
    mw_mesh(g_bag3, g_tbag, &m, pg_rgb(c[0], c[1], c[2]), PG3D_BG);
}

static void draw_unit(bool active)
{
    PG_M4 m;
    float pulse = 0.5f + 0.5f * sinf(g_clock * 5.0f);
    /* backboard, case, frame */
    m = pg_m4_mul(lid_m(), pg_m4_translate(0, LID_H * 0.5f, 1.6f));
    mw_mesh(g_lid, g_tlid, &m, MW_WHITE, PG3D_BG);
    draw_case();
    m = lm(-(IN_W * 0.5f + FR * 0.5f), 0, FRM_H * 0.5f); mw_mesh(g_rail_s, mw_tex(MW_TEX_PAINT), &m, pg_rgb(214, 36, 40), PG3D_BG);
    m = lm((IN_W * 0.5f + FR * 0.5f), 0, FRM_H * 0.5f);  mw_mesh(g_rail_s, mw_tex(MW_TEX_PAINT), &m, pg_rgb(214, 36, 40), PG3D_BG);
    m = lm(0, IN_W * 0.5f + FR * 0.5f, FRM_H * 0.5f);    mw_mesh(g_rail_t, mw_tex(MW_TEX_PAINT), &m, pg_rgb(40, 40, 48), PG3D_BG);
    /* bin floors */
    for (int i = 0; i < 9; i++) {
        const Bin *bn = &g_bin[i];
        float lit = bn->lit;
        float r = 150.0f + 105.0f * lit, g = 156.0f + 99.0f * lit, b = 196.0f + 59.0f * lit;
        if (bn->wanted && !bn->filled && active && g_phase != PH_CLEAR) {
            float k = 0.3f + 0.7f * pulse;
            r = 190.0f + 65.0f * k; g = 186.0f + 50.0f * k; b = 190.0f - 50.0f * k;
        }
        m = lm(bin_u(i % 3), bin_v(i / 3), 0.2f);
        mw_mesh(g_binq, g_tfl[((i % 3) + (i / 3)) & 1], &m, pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b), PG3D_BG);
    }
    /* column dividers */
    for (int k = 0; k < 2; k++) {
        m = lm((k ? 1.0f : -1.0f) * (TB + DV) * 0.5f, 0, DIV_H * 0.5f);
        mw_mesh(g_vdiv, mw_tex(MW_TEX_PAINT), &m, pg_rgb(236, 236, 244), PG3D_BG);
    }
    /* rows: the divider above, the flap and the bags */
    for (int row = 0; row < 3; row++) {
        if (row > 0) {
            m = lm(0, bin_v(row) + (TB + DV) * 0.5f, DIV_H * 0.5f);
            mw_mesh(g_hdiv, mw_tex(MW_TEX_PAINT), &m, pg_rgb(236, 236, 244), PG3D_BG);
        }
        if (!active) continue;
        for (int col = 0; col < 3; col++) {
            const Bin *bn = &g_bin[row * 3 + col];
            if (bn->flap) {
                float wob = bn->flap_t > 0 ? sinf(bn->flap_t * 24.0f) * expf(-bn->flap_t * 4.0f) : 0.0f;
                float up = bn->flap_t > 0 ? fmaxf(0.0f, 1.0f - bn->flap_t * 6.0f) : 0.0f;
                m = pg_m4_mul(lm(bin_u(col), bin_v(row) - 13.0f, 1.4f + 4.0f * up), pg_m4_rot_x(0.5f * wob + 0.35f * up));
                mw_mesh(g_flap, g_thaz, &m, MW_WHITE, PG3D_BG);
            }
            for (int k = 0; k < MAXBAG; k++) {
                const Bag *b = &bn->bag[k];
                if (b->on) draw_bag_in_tray(b, true);
            }
        }
    }
    /* front rail: the blue band */
    m = lm(0, -(IN_W * 0.5f + FR * 0.5f), FRM_H * 0.5f);
    mw_mesh(g_rail_b, g_tband, &m, MW_WHITE, PG3D_BG);
    if (!active) return;
    /* the wanted bins: a pulsing gold frame (additive, so it also sits over the bags) */
    if (g_phase == PH_PLAY || g_phase == PH_BUILD) {
        float grow = g_phase == PH_BUILD ? smooth(g_t / 0.6f) : 1.0f;
        for (int i = 0; i < 9; i++) {
            const Bin *bn = &g_bin[i];
            if (!bn->wanted) continue;
            float k = bn->filled ? 0.45f : (0.45f + 0.55f * pulse);
            k *= grow;
            PG_Color gold = pg_rgb((uint8_t)(255.0f * k), (uint8_t)(200.0f * k), (uint8_t)(50.0f * k));
            float uc = bin_u(i % 3), vc = bin_v(i / 3);
            for (int e = 0; e < 4; e++) {
                float eu = e == 0 ? -1.0f : (e == 1 ? 1.0f : 0.0f), ev = e == 2 ? -1.0f : (e == 3 ? 1.0f : 0.0f);
                float len = (e < 2) ? TB * 0.5f : TB * 0.5f;
                PG_M4 sm = pg_m4_mul(lm(uc + eu * (TB * 0.5f - 1.8f), vc + ev * (TB * 0.5f - 1.8f), DIV_H + 0.6f),
                           pg_m4_scale(e < 2 ? 2.4f : len, e < 2 ? len : 2.4f, 1.0f));
                mw_mesh(g_qs, mw_tex(MW_TEX_PAINT), &sm, gold, PG3D_ADDITIVE | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
            }
            if (!bn->filled) {
                float bob = 3.0f * sinf(g_clock * 3.0f + (float)i);
                float sz = (11.0f + 3.0f * pulse) * grow;
                mw_sprite(pg3d_builtin(PG3D_TEX_STAR), lw(uc, vc + 5.0f, 22.0f + bob), sz, sz, g_clock * 0.8f, pg_rgb(255, 214, 90), PG3D_ADDITIVE);
            }
        }
    }
    /* the gold bar sweeping along the finished pattern */
    if (g_phase == PH_SWEEP) {
        float t = clampf(g_t / 1.0f, 0, 1);
        for (int p = 0; p < g_npoly; p++) {
            const Poly *po = &g_poly[p];
            float total = (float)(po->n - 1) * t;
            for (int s = 0; s < po->n - 1; s++) {
                float f = clampf(total - (float)s, 0, 1);
                if (f <= 0) break;
                int b0 = po->b[s], b1 = po->b[s + 1];
                float u0 = bin_u(b0 % 3), v0 = bin_v(b0 / 3), u1 = bin_u(b1 % 3), v1 = bin_v(b1 / 3);
                float ue = u0 + (u1 - u0) * f, ve = v0 + (v1 - v0) * f;
                float du = ue - u0, dvv = ve - v0, len = sqrtf(du * du + dvv * dvv);
                if (len < 0.5f) continue;
                float ang = atan2f(dvv, du);
                PG_M4 bm = pg_m4_mul(lm((u0 + ue) * 0.5f, (v0 + ve) * 0.5f, DIV_H + 2.5f), pg_m4_mul(pg_m4_rot_z(ang), pg_m4_scale(len * 0.5f + 5.0f, 4.0f, 1.0f)));
                mw_mesh(g_qs, mw_tex(MW_TEX_PAINT), &bm, pg_rgb(200, 140, 24), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
                bm = pg_m4_mul(lm((u0 + ue) * 0.5f, (v0 + ve) * 0.5f, DIV_H + 2.4f), pg_m4_mul(pg_m4_rot_z(ang), pg_m4_scale(len * 0.5f + 5.0f, 8.0f, 1.0f)));
                mw_mesh(g_qs, pg3d_builtin(PG3D_TEX_GLOW), &bm, pg_rgb(255, 170, 40), PG3D_ADDITIVE | PG3D_UNLIT | PG3D_TWOSIDED | PG3D_NOFOG);
            }
        }
    }
    /* idle life: bulbs chase around the backboard */
    {
        PG_V3 o = lid_origin();
        float sp = sinf(LID_PSI), cp = cosf(LID_PSI);
        for (int i = 0; i < 14; i++) {
            float f = (float)i / 13.0f;
            float u = -72.0f + 144.0f * f, v = LID_H + 3.0f;
            float br = 0.5f + 0.5f * sinf(g_clock * 2.6f - (float)i * 0.8f);
            mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(o.x + u, o.y + v * sp + 3.0f * cp, o.z - v * cp + 3.0f * sp), 9.0f + 6.0f * br, 9.0f + 6.0f * br, 0,
                      pg_rgb((uint8_t)(130 + 120 * br), (uint8_t)(100 + 90 * br), (uint8_t)(40 + 30 * br)), PG3D_ADDITIVE);
        }
    }
    /* a soft warm spot on each side of the brick, like the photo */
    mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(-128.0f, 150.0f, MW_BACK_Z + 6.0f), 150.0f, 190.0f, 0, pg_rgb(150, 86, 36), PG3D_ADDITIVE);
    mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), pg_v3(128.0f, 150.0f, MW_BACK_Z + 6.0f), 150.0f, 190.0f, 0, pg_rgb(150, 86, 36), PG3D_ADDITIVE);
}

static void draw_counter_bags(void)
{
    static const uint8_t bc[4][3] = { { 226, 44, 44 }, { 250, 196, 28 }, { 226, 44, 44 }, { 250, 196, 28 } };
    for (int i = 0; i < 4; i++) {
        float x = -50.0f + 33.0f * (float)i, y = MW_COUNTER_Y + 4.8f + 2.5f * (float)(i == 1 || i == 2);
        float z = -17.0f - 4.0f * (float)(i == 1) + 3.0f * (float)(i == 3);
        PG_M4 m = pg_m4_mul(pg_m4_translate(x, y, z), pg_m4_mul(pg_m4_rot_y(0.4f + 0.9f * (float)i), pg_m4_mul(pg_m4_rot_z(0.06f * (float)(i - 1)), pg_m4_scale(1.15f, 1.15f, 1.15f))));
        mw_mesh(g_bag5, g_tbag, &m, pg_rgb(bc[i][0], bc[i][1], bc[i][2]), 0);
        mw_shadow(x, MW_COUNTER_Y + 0.3f, z, 15.0f, 0.5f);
    }
}

static void draw(bool active)
{
    draw_brick_wall();
    draw_table(active);
    draw_unit(active);
    /* soft shadow of the case on the table */
    mw_shadow(g_swayx, TABLE_Y + 0.3f, FRONT_Z - 38.0f, 92.0f, 0.55f);
    if (!active) return;
    draw_counter_bags();
    for (int i = 0; i < 4; i++) {
        const Fly *f = &g_fly[i];
        if (!f->on) continue;
        float sc = BAG_S * (f->age > 1.2f ? 1.0f - (f->age - 1.2f) / 0.3f : 1.0f);
        if (sc < 0.05f) continue;
        static const uint8_t col[2][3] = { { 226, 44, 44 }, { 250, 196, 28 } };
        const uint8_t *c = col[f->team & 1];
        PG_M4 m = pg_m4_mul(pg_m4_translate(f->p.x, f->p.y, f->p.z), pg_m4_mul(pg_m4_rot_x(f->rot), pg_m4_mul(pg_m4_rot_z(f->rot * 0.6f), pg_m4_scale(sc, sc, sc))));
        mw_mesh(g_bag5, g_tbag, &m, pg_rgb(c[0], c[1], c[2]), 0);
        if (f->p.y > TABLE_Y) mw_shadow(f->p.x, TABLE_Y + 0.4f, f->p.z, 11.0f, 0.4f);
    }
}

const MwBooth mw_booth_tictactoe = {
    "tictactoe",
    { { 30, 70, 170, 255 }, { 240, 236, 220, 255 }, { 110, 40, 36, 255 }, { 200, 40, 40, 255 } },
    init, shutdown, enter, update, ball, aim, hint, draw, draw_ball,
    { { 0, 166, 112 }, { 0, 140, -160 }, 50 }
};
