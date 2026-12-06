/* booth_wiffle.c - WIFFLE BALL TOSS (the hole tray).
 *
 * A big square tray on a dark stand: raised royal-blue sides with a white painted band and white rim dots, and a
 * glossy white board perforated by an 8 x 7 grid of round holes.  A thrown ball becomes a perforated wiffle ball:
 * it tocks about on the board with shrinking hops, shoved sideways by hole lips, and settles half-sunk into a hole
 * with a plop (one ball per hole).  Aim is honoured about 55 % of the time (more when nothing has been won for a
 * while): otherwise it rattles on into a hole one or two cells further along its bounce.
 * Goal without numbers: 6 holes are ringed in colour and glow.  A ball settling in one lights the ring, chimes
 * (its own note) and cheers; a ball of the ring's own colour makes a bigger burst.  All six lit: prize, then every
 * ball pops out of its hole like popcorn and rolls away, and a new pattern lights up (corners + centre, a row, a
 * diagonal, an X, a ring, random; mirrored on later laps).
 * Twists, every few rounds: a GOLD hole that hops to another cell every 6 s (confetti), a slowly TILTING tray
 * (balls roll further downhill), a slow SPINNER arm that bats landing balls onward.
 *
 * The tray is modelled in its own local space (x right, h up from the board, z toward the player) and carried
 * to booth space by a small tilt about its x axis.  No allocation after init; all state is static.
 */
#include "midway.h"
#include <string.h>
#include <stdint.h>

#define NX 8
#define NZ 7
#define NC (NX * NZ)
#define PITCH 24.0f
#define FLOOR_Y 78.0f
#define CZ (-165.0f)
#define IX 96.0f                          /* interior half extents of the board */
#define IZ 90.0f
#define VR 7.0f                           /* visual ball radius */
#define MAX_SETTLED 20
#define MAXLOOSE 28
#define MAXPRIZE 6

enum { PH_PLAY, PH_WIN, PH_CLEAR };
enum { TW_NONE, TW_GOLD, TW_TILT, TW_SPIN };

typedef struct {
    uint8_t  prize;                       /* 0 none, 1..4 ring colour + 1, 5 gold */
    bool     pdone, ball, reserved;
    uint8_t  bcol;
    float    flash, ring_t, spin, wob, pop_in;
    uint32_t order;
} Cell;

typedef struct {
    bool     live;
    uint32_t serial;
    float    x, h, z;
    int      n, k, tcell, col, phase;
    float    sx[6], sz[6], pk[5], T[5];
    float    t, st, bat;
} Sim;

typedef struct {
    bool     live;
    float    x, h, z, vx, vh, vz, t;
    int      col;
    PG_V3    spin, w;
} Loose;

static Cell  g_cell[NC];
static Sim   g_sim[MW_MAX_BALLS];
static Loose g_loose[MAXLOOSE];

static PG_Mesh *g_floor, *g_ringq, *g_slab_back, *g_slab_side, *g_slab_front, *g_ballm, *g_ballhi, *g_ballhemi;
static PG_Mesh *g_crate, *g_bucket, *g_beam_h, *g_beam_v, *g_arm, *g_hub, *g_backq;
static PG_Tex t_floor, t_ring, t_wall, t_front, t_back, t_ballm, t_ballspr;

static float g_clock, g_tilt, g_tc = 1.0f, g_ts, g_tilt_amp, g_arm_k, g_arm_ang, g_snd_bank = 3.0f;
static float g_since, g_wt, g_gold_t, g_gold_wait;
static bool  g_active;
static int   g_round, g_phase, g_twist, g_gold = -1;
static uint32_t g_order;

static const PG_Color RING_COL[6] = { { 0, 0, 0, 255 }, { 236, 48, 56, 255 }, { 54, 124, 255, 255 }, { 255, 214, 40, 255 }, { 52, 208, 98, 255 }, { 255, 196, 60, 255 } };
static const PG_Color BALL_COL[4] = { { 244, 70, 60, 255 }, { 80, 136, 255, 255 }, { 232, 255, 54, 255 }, { 92, 236, 104, 255 } };
static const int8_t PAT[5][6][2] = {
    { { 0, 0 }, { 7, 0 }, { 0, 6 }, { 7, 6 }, { 3, 3 }, { 4, 3 } },
    { { 1, 3 }, { 2, 3 }, { 3, 3 }, { 4, 3 }, { 5, 3 }, { 6, 3 } },
    { { 1, 0 }, { 2, 1 }, { 3, 2 }, { 4, 3 }, { 5, 4 }, { 6, 5 } },
    { { 1, 1 }, { 6, 1 }, { 3, 3 }, { 4, 3 }, { 1, 5 }, { 6, 5 } },
    { { 2, 1 }, { 5, 1 }, { 1, 3 }, { 6, 3 }, { 2, 5 }, { 5, 5 } },
};
static const int TW[8] = { TW_NONE, TW_NONE, TW_GOLD, TW_NONE, TW_TILT, TW_GOLD, TW_SPIN, TW_NONE };

/* ------------------------------------------------------------------ small helpers */
static inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float sstep(float e0, float e1, float x) { float t = clampf((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t); }
static inline uint32_t hsh(int x, int y, uint32_t s)
{
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline float rn(int x, int y, uint32_t s) { return (float)(hsh(x, y, s) & 0xFFFF) / 65535.0f; }
static uint32_t px3(float r, float g, float b) { return PG_ARGB(255, (uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255)); }
static uint32_t pxa(float a, float r, float g, float b) { return PG_ARGB((uint32_t)clampf(a * 255.0f, 0, 255), (uint32_t)clampf(r, 0, 255), (uint32_t)clampf(g, 0, 255), (uint32_t)clampf(b, 0, 255)); }
static PG_Tex finish(PG_Image *im) { pg_img_ps1(im); PG_Tex t = pg3d_texture(im); pg_img_free(im); return t; }
static PG_Color C(int r, int g, int b) { return pg_rgb((uint8_t)r, (uint8_t)g, (uint8_t)b); }
static float cov(float d) { return clampf(0.5f - d / 0.6f, 0, 1); }       /* coverage from a signed distance in cm (negative inside) */
static float cell_x(int c) { return ((float)(c % NX) - 3.5f) * PITCH; }
static float cell_z(int c) { return ((float)(c / NX) - 3.0f) * PITCH; }
static int   nearest_cell(float x, float z)
{
    int i = (int)floorf(x / PITCH + 4.0f), j = (int)floorf(z / PITCH + 3.5f);
    i = i < 0 ? 0 : i > NX - 1 ? NX - 1 : i; j = j < 0 ? 0 : j > NZ - 1 ? NZ - 1 : j;
    return j * NX + i;
}
static bool cell_free(int c) { return !g_cell[c].ball && !g_cell[c].reserved; }
static int nearest_free(float x, float z, int exclude, bool avoid_prize)
{
    int best = -1;
    float bd = 1e30f;
    for (int c = 0; c < NC; c++) {
        if (c == exclude || !cell_free(c)) continue;
        if (avoid_prize && g_cell[c].prize == 5) continue;
        float dx = cell_x(c) - x, dz = cell_z(c) - z, d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = c; }
    }
    return best;
}

/* tray local (x, h above the board, z toward the player) <-> booth space */
static void set_tilt(float a) { g_tilt = a; g_tc = cosf(a); g_ts = sinf(a); }
static PG_V3 L2B(float x, float h, float z) { return pg_v3(x, FLOOR_Y + g_tc * h - g_ts * z, CZ + g_ts * h + g_tc * z); }
static PG_V3 B2L(PG_V3 p)
{
    float y = p.y - FLOOR_Y, z = p.z - CZ;
    return pg_v3(p.x, g_tc * y + g_ts * z, -g_ts * y + g_tc * z);
}
static PG_V3 V2L(PG_V3 v) { return pg_v3(v.x, g_tc * v.y + g_ts * v.z, -g_ts * v.y + g_tc * v.z); }
static PG_M4 m_tray(void) { return pg_m4_mul(pg_m4_translate(0, FLOOR_Y, CZ), pg_m4_rot_x(g_tilt)); }

static bool snd_ok(void)
{
    if (!g_active || g_snd_bank < 1.0f) return false;
    g_snd_bank -= 1.0f;
    return true;
}
static void snd_tock(float vol, float pitch)
{
    if (!snd_ok()) return;
    float f = pg_rand_range(430.0f, 720.0f) * pitch;
    pg_tone(PG_WAVE_SINE, f * 1.18f, f * 0.82f, 55.0f, 0.15f * vol);
}
static void snd_plop(void)
{
    if (!g_active) return;
    pg_tone(PG_WAVE_SINE, 380.0f, 140.0f, 95.0f, 0.22f);
}

/* ------------------------------------------------------------------ textures */
static PG_Tex paint_floor(void)           /* white board, a round hole with a lit far wall, a dark bottom and a lip */
{
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float fx = (float)x + 0.5f - 32.0f, fy = (float)y + 0.5f - 32.0f, d = sqrtf(fx * fx + fy * fy);
            float n = 0.965f + 0.05f * rn(x, y, 3);
            float r = 242, g = 245, b = 252;
            int e = x < 63 - x ? x : 63 - x, e2 = y < 63 - y ? y : 63 - y;
            if (e2 < e) e = e2;
            if (e == 0) { r *= 0.82f; g *= 0.84f; b *= 0.90f; } else if (e == 1) { r *= 0.95f; g *= 0.96f; b *= 0.98f; }
            float ao = d > 24.0f ? 1.0f - 0.36f * expf(-(d - 24.0f) / 3.4f) : 1.0f;
            if (d > 24.0f && d < 27.0f && fy > 3.0f) { r += 10; g += 10; b += 6; }
            r *= ao * n; g *= ao * n; b *= ao * n;
            float cv = clampf(24.5f - d, 0, 1);
            if (cv > 0) {
                float hr, hg, hb, bdy = fy - 7.0f, db = sqrtf(fx * fx + bdy * bdy);
                if (db < 20.5f) { float lit = fy < 0 ? 14.0f : 0.0f; hr = 9 + lit * 0.5f; hg = 11 + lit * 0.7f; hb = 22 + lit; }
                else {
                    float s = sstep(0, 1, clampf((24.0f - d) / 11.0f, 0, 1)), sh = fy < 0 ? 1.0f : 0.5f;
                    hr = (156 + (30 - 156) * s) * sh; hg = (166 + (34 - 166) * s) * sh; hb = (204 + (58 - 204) * s) * sh;
                }
                r += (hr - r) * cv; g += (hg - g) * cv; b += (hb - b) * cv;
            }
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_ring(void)            /* a thick moulded collar, near white: tinted with the prize colour */
{
    PG_Image *im = pg_img_new(64, 64, 0x00FFFFFFu);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float fx = (float)x + 0.5f - 32.0f, fy = (float)y + 0.5f - 32.0f, d = sqrtf(fx * fx + fy * fy) + 1e-4f;
            const float r0 = 19.0f, r1 = 31.0f;
            float w = (d - r0) / (r1 - r0);
            float a = clampf((d - r0) * 1.2f + 0.5f, 0, 1) * clampf((r1 - d) * 1.2f + 0.5f, 0, 1);
            if (a <= 0) continue;
            float lg = -0.6f * fx / d - 0.8f * fy / d, slope = (w - 0.5f) * 2.0f;
            float sh = 0.66f + 0.34f * sinf(PG_PI * clampf(w, 0, 1)) + 0.30f * lg * slope;
            if (w < 0.10f) sh *= 0.62f;
            if (w > 0.92f) sh *= 0.82f;
            float c = 255.0f * clampf(sh, 0, 1.1f) * (0.97f + 0.03f * rn(x, y, 9));
            im->px[y * 64 + x] = pxa(a, c * 0.98f, c, c);
        }
    return finish(im);
}

static PG_Tex paint_ballm(void)           /* perforated plastic: u around, v pole to pole; near white (tinted by the ball) */
{
    static const struct { float phi; int n; float off; } ROWS[] = {
        { 0.0f, 10, 0.0f }, { 0.52f, 9, 0.5f }, { -0.52f, 9, 0.5f }, { 1.0f, 6, 0.0f }, { -1.0f, 6, 0.0f }, { 1.5708f, 1, 0.0f }, { -1.5708f, 1, 0.0f } };
    PG_Image *im = pg_img_new(64, 64, 0xFF000000u);
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++) {
            float lam = ((float)x + 0.5f) / 64.0f * PG_TAU, phi = (((float)y + 0.5f) / 64.0f - 0.5f) * PG_PI;
            float hole = 0.0f, rim = 0.0f;
            for (size_t k = 0; k < sizeof ROWS / sizeof ROWS[0]; k++) {
                float step = PG_TAU / (float)ROWS[k].n, off = ROWS[k].off * step;
                float t = (lam - off) / step, m = floorf(t + 0.5f);
                float dl = (lam - off - m * step) * cosf(ROWS[k].phi), dp = phi - ROWS[k].phi;
                float dist = sqrtf(dl * dl + dp * dp);
                if (dist < 0.150f) hole = fmaxf(hole, clampf((0.150f - dist) * 70.0f, 0, 1));
                if (dist < 0.200f && dist >= 0.135f) rim = fmaxf(rim, 1.0f);
            }
            float base = 244.0f * (0.96f + 0.04f * rn(x, y, 5));
            float r = base, g = base, b = base * 0.98f;
            if (rim > 0 && hole < 1.0f) { r *= 0.80f; g *= 0.80f; b *= 0.82f; }
            r += (58 - r) * hole; g += (62 - g) * hole; b += (80 - b) * hole;
            im->px[y * 64 + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_ballspr(void)         /* shaded perforated ball for the spare balls and the street */
{
    PG_Image *im = pg_img_new(32, 32, 0x00FFFFFFu);
    PG_V3 hp[22];
    for (int k = 0; k < 22; k++) {
        float yy = 1.0f - 2.0f * ((float)k + 0.5f) / 22.0f, rr = sqrtf(1.0f - yy * yy), th = (float)k * 2.39996f;
        hp[k] = pg_v3(rr * cosf(th), yy, rr * sinf(th));
    }
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            float nx = ((float)x + 0.5f - 16.0f) / 15.0f, ny = ((float)y + 0.5f - 16.0f) / 15.0f, q = nx * nx + ny * ny;
            if (q > 1.0f) continue;
            float nz = sqrtf(1.0f - q), a = clampf((1.0f - sqrtf(q)) * 14.0f, 0, 1);
            float l = fmaxf(0.0f, -0.5f * nx - 0.55f * ny + 0.67f * nz);
            float c = 118.0f + 132.0f * l, hole = 0.0f;
            for (int k = 0; k < 22; k++) {
                float dd = nx * hp[k].x - ny * hp[k].y + nz * hp[k].z;   /* sphere up is screen up */
                if (dd > 0.972f) hole = 1.0f;
            }
            if (hole > 0) c = 60.0f;
            im->px[y * 32 + x] = pxa(a, c, c, c * 0.97f);
        }
    return finish(im);
}

/* blue panel painted in cm space: dot row on the top edge, pinstripe, a white band of stars and ball icons */
static float star_cov(float dx, float dy, float R)
{
    float d = sqrtf(dx * dx + dy * dy), a = atan2f(dy, dx);
    float k = fabsf(cosf(2.5f * (a + PG_PI * 0.5f)));
    return cov(d - R * (0.42f + 0.58f * powf(k, 1.4f)));
}
static float icon_cov(float dx, float dy, float R)
{
    float d = sqrtf(dx * dx + dy * dy);
    float c = cov(fabsf(d - R) - 0.55f);
    for (int k = 0; k < 7; k++) {
        float hx = k == 0 ? 0.0f : cosf((float)k * 1.0472f) * R * 0.52f, hy = k == 0 ? 0.0f : sinf((float)k * 1.0472f) * R * 0.52f;
        float dd = sqrtf((dx - hx) * (dx - hx) + (dy - hy) * (dy - hy));
        c = fmaxf(c, cov(dd - R * 0.17f));
    }
    return c;
}
static PG_Tex paint_panel(int W, int H, float cmx, float cmy, bool front)
{
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    float TH = (float)H * cmy, TW_ = (float)W * cmx;
    float yb0 = front ? 9.5f : 8.0f, yb1 = front ? TH - 5.5f : TH - 4.5f, ym = 0.5f * (yb0 + yb1), R = 0.5f * (yb1 - yb0) - 1.6f;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float cx = ((float)x + 0.5f) * cmx, cy = ((float)y + 0.5f) * cmy, t = (float)y / (float)H;
            float r = 52 - 30 * t, g = 104 - 50 * t, b = 238 - 56 * t;
            float gl = expf(-powf((cy - 0.28f * TH) / 3.0f, 2.0f)) * 14.0f;
            r += gl; g += gl; b += gl * 0.8f;
            float n = 0.97f + 0.05f * rn(x, y, 17);
            r *= n; g *= n; b *= n;
            float wc = 0.0f;
            {   /* white dots along the top edge */
                float dx = fmodf(cx, 5.0f) - 2.5f, dd = sqrtf(dx * dx + (cy - 1.25f) * (cy - 1.25f));
                wc = fmaxf(wc, cov(dd - 0.95f));
            }
            if (fabsf(cy - 4.4f) < 0.5f) wc = fmaxf(wc, 0.8f);
            if (fabsf(cy - yb0) < 0.5f || fabsf(cy - yb1) < 0.5f) wc = fmaxf(wc, 0.9f);
            if (cy > yb0 && cy < yb1) {
                if (front) {
                    float dl = cx - 15.0f, dr = cx - (TW_ - 15.0f);
                    wc = fmaxf(wc, icon_cov(dl, cy - ym, R * 1.15f));
                    wc = fmaxf(wc, icon_cov(dr, cy - ym, R * 1.15f));
                    for (int k = 0; k < 4; k++) {
                        float sxc = 52.0f + (TW_ - 104.0f) * ((float)k + 0.5f) / 4.0f;
                        wc = fmaxf(wc, (k & 1) ? icon_cov(cx - sxc, cy - ym, R * 0.9f) : star_cov(cx - sxc, cy - ym, R * 1.1f));
                    }
                } else {
                    float k = floorf((cx - 8.0f + 8.0f) / 16.0f), sxc = 8.0f + 16.0f * k;
                    wc = fmaxf(wc, (((int)k) & 1) ? icon_cov(cx - sxc, cy - ym, R * 0.95f) : star_cov(cx - sxc, cy - ym, R * 1.1f));
                }
            }
            if (t > 0.88f) { float s = 1.0f - 0.18f * (t - 0.88f) / 0.12f; r *= s; g *= s; b *= s; }
            r += (246 - r) * wc; g += (249 - g) * wc; b += (255 - b) * wc;
            im->px[y * W + x] = px3(r, g, b);
        }
    return finish(im);
}

static PG_Tex paint_back(void)            /* painted backboard: star-burst rays, a ball medallion, gold frame and stars */
{
    const int W = 128, H = 64;
    const float cmx = 236.0f / 128.0f, cmy = 104.0f / 64.0f, CX = 118.0f, CY = 52.0f;
    PG_Image *im = pg_img_new(W, H, 0xFF000000u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float cx = ((float)x + 0.5f) * cmx, cy = ((float)y + 0.5f) * cmy;
            float dx = cx - CX, dy = cy - CY, d = sqrtf(dx * dx + dy * dy), a = atan2f(dy, dx);
            float k = expf(-d * d / 9000.0f);
            float r = 28 + 44 * k, g = 20 + 26 * k, b = 78 + 70 * k;
            int sec = (int)floorf((a + PG_PI) / (PG_PI / 12.0f));
            if (sec & 1) { float f = 0.62f * expf(-d / 120.0f) + 0.10f; r += (255 - r) * f; g += (176 - g) * f; b += (52 - b) * f; }
            float disc = cov(d - 33.0f);
            if (disc > 0) {
                float l = 0.94f - 0.18f * (dy / 33.0f) - 0.10f * (dx / 33.0f);
                float rr = 248 * l, gg = 246 * l, bb = 238 * l;
                float ic = icon_cov(dx, dy, 26.0f);
                rr += (36 - rr) * ic * 0.0f;
                float hole = 0.0f;
                for (int h = 0; h < 7; h++) {
                    float hx = h == 0 ? 0.0f : cosf((float)h * 1.0472f) * 15.0f, hy = h == 0 ? 0.0f : sinf((float)h * 1.0472f) * 15.0f;
                    hole = fmaxf(hole, cov(sqrtf((dx - hx) * (dx - hx) + (dy - hy) * (dy - hy)) - 5.6f));
                }
                rr += (34 - rr) * hole; gg += (46 - gg) * hole; bb += (120 - bb) * hole;
                r += (rr - r) * disc; g += (gg - g) * disc; b += (bb - b) * disc;
            }
            float ringc = cov(fabsf(d - 36.5f) - 2.6f);
            r += (246 - r) * ringc; g += (184 - g) * ringc; b += (48 - b) * ringc;
            for (int s = 0; s < 4; s++) {
                float sx = (s & 1) ? 88.0f : -88.0f, sy = (s & 2) ? 30.0f : -30.0f;
                float sc = star_cov(dx - sx, dy - sy, 17.0f);
                r += (255 - r) * sc; g += (214 - g) * sc; b += (70 - b) * sc;
            }
            float ed = fminf(fminf(cx, 236.0f - cx), fminf(cy, 104.0f - cy));
            if (ed < 5.0f) { float s = ed < 1.2f ? 0.55f : 1.0f; r = 238 * s; g = 176 * s; b = 50 * s; }
            im->px[y * W + x] = px3(r, g, b);
        }
    return finish(im);
}

/* ------------------------------------------------------------------ meshes */
static PG_Mesh *make_floor(void)
{
    PG_Mesh *m = pg_mesh_new(NC * 4, NC * 6);
    int vi = 0, ii = 0;
    for (int c = 0; c < NC; c++) {
        float cx = cell_x(c), cz = cell_z(c), hf = PITCH * 0.5f;
        for (int q = 0; q < 4; q++) {
            float x = cx + ((q & 1) ? hf : -hf), z = cz + ((q & 2) ? hf : -hf);
            float mx = fmaxf(fabsf(x) / IX, fabsf(z) / IZ), k = 1.0f - 0.30f * sstep(0.70f, 1.02f, mx);
            PG_Vertex *v = &m->v[vi++];
            v->x = x; v->y = 0; v->z = z; v->nx = 0; v->ny = 1; v->nz = 0;
            v->u = (q & 1) ? 1.0f : 0.0f; v->v = (q & 2) ? 1.0f : 0.0f;
            v->c = pg_rgb((uint8_t)(255 * k), (uint8_t)(255 * k), (uint8_t)(255 * k));
        }
        int a = vi - 4, b = a + 1, cc = a + 2, d = a + 3;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)cc; m->idx[ii++] = (uint16_t)d;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
    }
    m->nv = vi; m->ni = ii;
    return m;
}

static PG_Mesh *make_ringq(float hs)
{
    PG_Mesh *m = pg_mesh_new(4, 6);
    for (int q = 0; q < 4; q++) {
        PG_Vertex *v = &m->v[q];
        v->x = (q & 1) ? hs : -hs; v->y = 0; v->z = (q & 2) ? hs : -hs; v->nx = 0; v->ny = 1; v->nz = 0;
        v->u = (q & 1) ? 1.0f : 0.0f; v->v = (q & 2) ? 1.0f : 0.0f; v->c = pg_rgb(255, 255, 255);
    }
    static const uint16_t ix[6] = { 0, 2, 3, 0, 3, 1 };
    for (int i = 0; i < 6; i++) m->idx[i] = ix[i];
    m->nv = 4; m->ni = 6;
    return m;
}

/* a thin panel: +z face (u along x, v down), plus a top face that shows the dotted strip of the same texture */
static PG_Mesh *make_slab(float hx, float hy, float hz, int nx)
{
    PG_Mesh *m = pg_mesh_new((nx + 1) * 4, nx * 12);
    int vi = 0, ii = 0;
    for (int i = 0; i <= nx; i++) {
        float x = -hx + 2 * hx * (float)i / (float)nx, u = (float)i / (float)nx;
        PG_Vertex *a = &m->v[vi++], *b = &m->v[vi++];
        a->x = x; a->y = hy; a->z = hz; a->nx = 0; a->ny = 0; a->nz = 1; a->u = u; a->v = 0.0f; a->c = pg_rgb(255, 255, 255);
        b->x = x; b->y = -hy; b->z = hz; b->nx = 0; b->ny = 0; b->nz = 1; b->u = u; b->v = 1.0f; b->c = pg_rgb(255, 255, 255);
    }
    for (int i = 0; i < nx; i++) {
        int tl = 2 * i, bl = tl + 1, tr = tl + 2, br = tl + 3;
        m->idx[ii++] = (uint16_t)tl; m->idx[ii++] = (uint16_t)bl; m->idx[ii++] = (uint16_t)br;
        m->idx[ii++] = (uint16_t)tl; m->idx[ii++] = (uint16_t)br; m->idx[ii++] = (uint16_t)tr;
    }
    int base = vi;
    for (int i = 0; i <= nx; i++) {
        float x = -hx + 2 * hx * (float)i / (float)nx, u = (float)i / (float)nx;
        PG_Vertex *f = &m->v[vi++], *n = &m->v[vi++];
        f->x = x; f->y = hy; f->z = -hz; f->nx = 0; f->ny = 1; f->nz = 0; f->u = u; f->v = 0.012f; f->c = pg_rgb(255, 255, 255);
        n->x = x; n->y = hy; n->z = hz; n->nx = 0; n->ny = 1; n->nz = 0; n->u = u; n->v = 0.080f; n->c = pg_rgb(255, 255, 255);
    }
    for (int i = 0; i < nx; i++) {
        int a = base + 2 * i, c = a + 1, b = a + 2, d = a + 3;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)c; m->idx[ii++] = (uint16_t)d;
        m->idx[ii++] = (uint16_t)a; m->idx[ii++] = (uint16_t)d; m->idx[ii++] = (uint16_t)b;
    }
    m->nv = vi; m->ni = ii;
    return m;
}

/* ------------------------------------------------------------------ the game */
static void snd_chime_for(int prize)
{
    if (!g_active) return;
    static const int step[6] = { 0, 3, 5, 7, 9, 10 };
    pg_sfx_chime(step[prize], 0.34f);
}

static void spawn_loose(float x, float z, int col)
{
    for (int i = 0; i < MAXLOOSE; i++) {
        Loose *l = &g_loose[i];
        if (l->live) continue;
        l->live = true; l->x = x; l->z = z; l->h = VR; l->t = 0; l->col = col;
        l->vh = pg_rand_range(150.0f, 230.0f); l->vx = (x / IX) * 28.0f + pg_rand_range(-24.0f, 24.0f); l->vz = pg_rand_range(55.0f, 105.0f);
        l->spin = pg_v3(pg_rand_range(0, PG_TAU), pg_rand_range(0, PG_TAU), pg_rand_range(0, PG_TAU));
        l->w = pg_v3(pg_rand_range(-9, 9), pg_rand_range(-4, 4), pg_rand_range(-9, 9));
        return;
    }
}

static void pop_cell(int c)                         /* a ball hops out of its hole and rolls away */
{
    Cell *cl = &g_cell[c];
    if (!cl->ball) return;
    cl->ball = false; cl->pop_in = 0;
    spawn_loose(cell_x(c), cell_z(c), cl->bcol);
    if (g_active) {
        PG_V3 at = L2B(cell_x(c), 6.0f, cell_z(c));
        mw_fx_puff(at, 11.0f, C(255, 255, 255));
        if (snd_ok()) pg_tone(PG_WAVE_SINE, 300.0f, 520.0f, 60.0f, 0.12f);
    }
}

static int count_settled(void) { int n = 0; for (int c = 0; c < NC; c++) if (g_cell[c].ball) n++; return n; }

static void evict_if_needed(void)
{
    while (count_settled() > MAX_SETTLED) {
        int best = -1;
        for (int c = 0; c < NC; c++) {
            const Cell *cl = &g_cell[c];
            if (!cl->ball || cl->pop_in > 0 || (cl->prize >= 1 && cl->prize <= 4 && cl->pdone)) continue;
            if (best < 0 || cl->order < g_cell[best].order) best = c;
        }
        if (best < 0) break;
        pop_cell(best);
    }
}

static void start_round(void)
{
    int pat = g_round % 6, tw = TW[g_round % 8];
    for (int c = 0; c < NC; c++) { Cell *cl = &g_cell[c]; cl->prize = 0; cl->pdone = false; cl->ring_t = 0; cl->flash = 0; cl->reserved = false; }
    int cells[MAXPRIZE];
    bool mirror = ((g_round / 6) & 1) != 0;
    if (pat < 5) for (int k = 0; k < MAXPRIZE; k++) { int i = PAT[pat][k][0], j = PAT[pat][k][1]; if (mirror) i = NX - 1 - i; cells[k] = j * NX + i; }
    else for (int k = 0; k < MAXPRIZE; k++) {
        int c, tries = 0;
        do { c = pg_rand_int(0, NC - 1); bool dup = false; for (int q = 0; q < k; q++) if (cells[q] == c) dup = true; if (!dup) break; } while (++tries < 80);
        cells[k] = c;
    }
    for (int k = 0; k < MAXPRIZE; k++) {
        Cell *cl = &g_cell[cells[k]];
        cl->prize = (uint8_t)(1 + ((k + g_round) & 3));
        cl->ring_t = -0.12f * (float)k - 0.2f;
        cl->reserved = false;
    }
    g_twist = tw;
    g_gold = -1; g_gold_t = 0; g_gold_wait = 1.5f;
    g_since = 0; g_wt = 0; g_phase = PH_PLAY;
    if (g_active) pg_sfx_whoosh(0.12f);
}

static void gold_spawn(void)
{
    for (int tries = 0; tries < 60; tries++) {
        int c = pg_rand_int(0, NC - 1);
        if (g_cell[c].ball || g_cell[c].reserved || g_cell[c].prize || c == g_gold) continue;
        g_gold = c; g_cell[c].prize = 5; g_cell[c].ring_t = -0.1f; g_gold_t = 0;
        return;
    }
}

/* choose where a landing ball will end up */
static int pick_target(float px, float pz, float dx, float dz)
{
    int a = nearest_cell(px, pz);
    float capture = clampf((g_since - 40.0f) / 30.0f, 0, 1);
    if (capture > 0 && pg_randf() < 0.30f + 0.55f * capture) {
        int best = -1;
        float bd = 62.0f * 62.0f;
        for (int c = 0; c < NC; c++) {
            if (g_cell[c].prize < 1 || g_cell[c].prize > 4 || g_cell[c].pdone || !cell_free(c) || g_cell[c].ring_t < 0.5f) continue;
            float ddx = cell_x(c) - px, ddz = cell_z(c) - pz, d = ddx * ddx + ddz * ddz;
            if (d < bd) { bd = d; best = c; }
        }
        if (best >= 0) return best;
    }
    float paim = 0.55f + 0.30f * capture;
    if (cell_free(a) && pg_randf() < paim) return a;
    float dist = pg_rand_range(26.0f, 46.0f), lat = pg_rand_range(-10.0f, 10.0f);
    float tx = px + dx * dist - dz * lat, tz = pz + dz * dist + dx * lat;
    tz += g_ts * 250.0f;                                    /* a tilted tray: rolls a little further downhill */
    tx = clampf(tx, -IX + 12.0f, IX - 12.0f); tz = clampf(tz, -IZ + 12.0f, IZ - 12.0f);
    int c = nearest_free(tx, tz, cell_free(a) ? a : -1, true);
    if (c < 0) c = nearest_free(tx, tz, -1, false);
    return c;
}

static void plan_hops(Sim *s, float px, float pz, int tc, int n)
{
    if (s->tcell >= 0 && s->tcell < NC) g_cell[s->tcell].reserved = false;
    g_cell[tc].reserved = true;
    s->tcell = tc; s->n = n; s->k = 0; s->t = 0;
    float ex = cell_x(tc), ez = cell_z(tc), ddx = ex - px, ddz = ez - pz, dl = sqrtf(ddx * ddx + ddz * ddz);
    float perx = dl > 1.0f ? -ddz / dl : 0.0f, perz = dl > 1.0f ? ddx / dl : 0.0f;
    s->sx[0] = px; s->sz[0] = pz;
    for (int k = 1; k < n; k++) {
        float f = (float)k / (float)n, jit = pg_rand_range(-1.0f, 1.0f) * fminf(7.0f, 2.5f + dl * 0.12f) * (1.0f - f);
        s->sx[k] = clampf(px + ddx * f + perx * jit, -IX + 8.0f, IX - 8.0f);
        s->sz[k] = clampf(pz + ddz * f + perz * jit, -IZ + 8.0f, IZ - 8.0f);
    }
    s->sx[n] = ex; s->sz[n] = ez;
    float p0 = pg_rand_range(11.0f, 17.0f) * (n >= 4 ? 1.25f : 1.0f);
    for (int k = 0; k < n; k++) {
        float pk = p0 * powf(0.5f, (float)k);
        s->pk[k] = pk < 2.4f ? 2.4f : pk;
        s->T[k] = 2.0f * sqrtf(2.0f * s->pk[k] / -MW_GRAVITY);
    }
}

static void settle(int c, int col, bool fx)
{
    Cell *cl = &g_cell[c];
    cl->reserved = false; cl->ball = true; cl->bcol = (uint8_t)col; cl->spin = pg_rand_range(0, PG_TAU); cl->wob = 0; cl->pop_in = 0; cl->order = ++g_order;
    if (!fx || !g_active) return;
    PG_V3 at = L2B(cell_x(c), 8.0f, cell_z(c));
    snd_plop();
    mw_fx_stars(at, 2, C(255, 255, 210));
    if (cl->prize >= 1 && cl->prize <= 4 && !cl->pdone) {
        cl->pdone = true; cl->flash = 1.0f; g_since = 0;
        PG_Color rc = RING_COL[cl->prize];
        bool match = (col == cl->prize - 1) || (cl->prize == 1 && col == 0);
        mw_fx_ring(at, 70.0f, rc);
        mw_fx_stars(at, match ? 16 : 8, rc);
        if (match) { mw_fx_confetti(at, 22); snd_chime_for(cl->prize == 4 ? 1 : cl->prize + 1); }
        snd_chime_for(cl->prize);
        mw_cheer(at);
        int need = 0, done = 0;
        for (int q = 0; q < NC; q++) if (g_cell[q].prize >= 1 && g_cell[q].prize <= 4) { need++; if (g_cell[q].pdone) done++; }
        if (need > 0 && done == need && g_phase == PH_PLAY) { g_phase = PH_WIN; g_wt = 0; mw_prize(L2B(0, 22.0f, 0)); }
    } else if (cl->prize == 5) {
        mw_fx_confetti(at, 46); mw_fx_stars(at, 18, RING_COL[5]); mw_fx_ring(at, 90.0f, RING_COL[5]);
        pg_sfx_sparkle(0.35f); mw_cheer(at); mw_cheer(L2B(cell_x(c), 24.0f, cell_z(c)));
        cl->prize = 0; g_gold = -1; g_gold_wait = 6.0f;
    }
    evict_if_needed();
}

static void sim_finish(int idx, bool fx)
{
    Sim *s = &g_sim[idx];
    MwBall *b = &mw_balls()[idx];
    int c = s->tcell;
    bool mine = b->live && b->serial == s->serial;
    int col = s->col;
    s->live = false;
    if (mine) { b->live = false; b->held = false; }
    if (c >= 0 && c < NC) settle(c, col, fx);
}

static void take_over(int idx, MwBall *b)
{
    PG_V3 pl = B2L(b->p), vl = V2L(b->v);
    Sim *s = &g_sim[idx];
    memset(s, 0, sizeof *s);
    s->live = true; s->serial = b->serial; s->col = b->color & 3; s->tcell = -1;
    float l = sqrtf(vl.x * vl.x + vl.z * vl.z), dx = l > 30.0f ? vl.x / l : 0.0f, dz = l > 30.0f ? vl.z / l : -1.0f;
    float px = clampf(pl.x, -IX + 8.0f, IX - 8.0f), pz = clampf(pl.z, -IZ + 8.0f, IZ - 8.0f);
    int tc = pick_target(px, pz, dx, dz);
    if (tc < 0) {                                           /* a full tray: the oldest plain ball pops out first */
        int best = -1;
        for (int c = 0; c < NC; c++) if (g_cell[c].ball && (best < 0 || g_cell[c].order < g_cell[best].order)) best = c;
        if (best >= 0) pop_cell(best);
        tc = pick_target(px, pz, dx, dz);
    }
    if (tc < 0) { s->live = false; return; }                /* cannot happen; the core ball just flies on */
    float dd = sqrtf((cell_x(tc) - px) * (cell_x(tc) - px) + (cell_z(tc) - pz) * (cell_z(tc) - pz));
    plan_hops(s, px, pz, tc, dd > 38.0f ? 4 : pg_rand_int(2, 3));
    s->x = px; s->z = pz; s->h = VR; s->phase = 0;
    b->held = true; b->v = pg_v3(0, 0, 0); b->p = L2B(px, VR, pz);
    snd_tock(1.0f, 1.0f);
}

static void arm_dir(float *dx, float *dz) { *dx = cosf(g_arm_ang); *dz = sinf(g_arm_ang); }

static void sim_step(int idx)
{
    Sim *s = &g_sim[idx];
    MwBall *b = &mw_balls()[idx];
    if (!b->live || b->serial != s->serial) { sim_finish(idx, false); return; }
    const float dt = PG_DT;
    if (s->phase == 0) {
        s->t += dt; s->bat -= dt;
        while (s->k < s->n && s->t >= s->T[s->k]) {
            s->t -= s->T[s->k]; s->k++;
            if (s->k < s->n) snd_tock(0.5f + 0.5f / (float)(s->k + 1), 1.0f + 0.12f * (float)s->k);
        }
        if (s->k >= s->n) { s->phase = 1; s->st = 0; s->x = s->sx[s->n]; s->z = s->sz[s->n]; s->h = VR; }
        else {
            float u = s->t / s->T[s->k], vx = (s->sx[s->k + 1] - s->sx[s->k]) / s->T[s->k], vz = (s->sz[s->k + 1] - s->sz[s->k]) / s->T[s->k];
            s->x = s->sx[s->k] + (s->sx[s->k + 1] - s->sx[s->k]) * u;
            s->z = s->sz[s->k] + (s->sz[s->k + 1] - s->sz[s->k]) * u;
            s->h = VR + s->pk[s->k] * 4.0f * u * (1.0f - u);
            b->spin.z -= 0.8f * vx / VR * dt; b->spin.x += 0.8f * vz / VR * dt; b->spin.y += 1.5f * dt;
            if (g_twist == TW_SPIN && g_arm_k > 0.8f && s->bat <= 0 && s->h < 13.0f) {      /* the arm bats a low ball onward */
                float ax, az; arm_dir(&ax, &az);
                float along = s->x * ax + s->z * az, perp = fabsf(s->x * az - s->z * ax);
                if (perp < 10.0f && fabsf(along) < 76.0f) {
                    float sg = along >= 0 ? 1.0f : -1.0f, nx = -az * sg, nz = ax * sg;
                    int c = nearest_free(s->x + nx * 34.0f, s->z + nz * 34.0f, -1, true);
                    if (c >= 0) {
                        plan_hops(s, s->x, s->z, c, 2);
                        s->bat = 0.7f;
                        if (g_active) { snd_tock(1.0f, 1.3f); mw_fx_stars(L2B(s->x, 9.0f, s->z), 3, C(255, 220, 120)); }
                    }
                }
            }
        }
    }
    if (s->phase == 1) {
        s->st += dt;
        float u = s->st / 0.22f;
        if (u >= 1.0f) { sim_finish(idx, true); return; }
        s->h = VR * (1.0f - u * u);
    }
    b->p = L2B(s->x, s->h, s->z);
}

/* ------------------------------------------------------------------ init */
static void init(void)
{
    t_floor = paint_floor(); t_ring = paint_ring(); t_ballm = paint_ballm(); t_ballspr = paint_ballspr();
    t_wall = paint_panel(128, 32, 204.0f / 128.0f, 26.0f / 32.0f, false);
    t_front = paint_panel(128, 48, 204.0f / 128.0f, 34.0f / 48.0f, true);
    t_back = paint_back();
    g_floor = make_floor();
    g_ringq = make_ringq(11.0f);
    g_slab_back = make_slab(IX + 8.0f, 13.0f, 1.6f, 5);
    g_slab_side = make_slab(IZ + 8.0f, 13.0f, 1.6f, 8);
    g_slab_front = make_slab(IX + 8.0f, 17.0f, 2.0f, 5);
    static const float pf[] = { 0.01f, -7.0f, 3.2f, -6.2f, 5.4f, -4.4f, 6.7f, -2.2f, 7.0f, 0.0f, 6.7f, 2.2f, 5.4f, 4.4f, 3.2f, 6.2f, 0.01f, 7.0f };
    static const float pl[] = { 0.01f, -7.0f, 4.6f, -5.4f, 6.9f, -1.8f, 6.9f, 1.8f, 4.6f, 5.4f, 0.01f, 7.0f };
    static const float ph[] = { 7.0f, 0.0f, 6.7f, 2.2f, 5.4f, 4.4f, 3.2f, 6.2f, 0.01f, 7.0f };
    g_ballhi = mw_mesh_lathe(pf, 9, 10, false, false);
    g_ballm = mw_mesh_lathe(pl, 6, 8, false, false);
    g_ballhemi = mw_mesh_lathe(ph, 5, 9, false, false);
    for (int i = 0; i < g_ballhemi->nv; i++) g_ballhemi->v[i].v = 0.5f + 0.5f * g_ballhemi->v[i].v;
    static const float pb[] = { 9.0f, 0.0f, 12.0f, 1.5f, 14.5f, 22.0f, 15.2f, 23.5f, 13.8f, 23.5f };
    g_bucket = mw_mesh_lathe(pb, 5, 12, true, true);
    g_crate = pg_mesh_bevel_box(17.0f, 31.0f, 17.0f, 1.6f);
    g_beam_h = pg_mesh_bevel_box(122.0f, 3.5f, 3.0f, 1.2f);
    g_beam_v = pg_mesh_bevel_box(3.5f, 52.0f, 3.0f, 1.2f);
    g_arm = pg_mesh_bevel_box(74.0f, 2.6f, 3.0f, 1.0f);
    g_hub = pg_mesh_cylinder(5.5f, 7.0f, 10);
    g_backq = pg_mesh_quad(118.0f, 52.0f);
    memset(g_cell, 0, sizeof g_cell); memset(g_sim, 0, sizeof g_sim); memset(g_loose, 0, sizeof g_loose);
    g_clock = 0; g_round = 0; g_active = false; g_order = 0; g_arm_k = 0; g_arm_ang = 0; g_tilt_amp = 0;
    set_tilt(0);
    start_round();
    for (int c = 0; c < NC; c++) if (g_cell[c].prize) g_cell[c].ring_t = 1.0f;
}

static void shutdown(void)
{
    PG_Mesh **all[] = { &g_floor, &g_ringq, &g_slab_back, &g_slab_side, &g_slab_front, &g_ballm, &g_ballhi, &g_ballhemi, &g_crate, &g_bucket, &g_beam_h, &g_beam_v, &g_arm, &g_hub, &g_backq };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) { if (*all[i]) pg_mesh_free(*all[i]); *all[i] = NULL; }
}

/* ------------------------------------------------------------------ update */
static void update(bool active)
{
    const float dt = PG_DT;
    g_clock += dt; g_active = active;
    g_snd_bank = fminf(3.0f, g_snd_bank + dt * 14.0f);

    g_tilt_amp += ((g_twist == TW_TILT && active ? 0.05f : 0.0f) - g_tilt_amp) * dt * 0.8f;
    set_tilt(g_tilt_amp * sinf(g_clock * 0.45f));
    g_arm_k += ((g_twist == TW_SPIN && active && g_phase == PH_PLAY ? 1.0f : 0.0f) - g_arm_k) * dt * 1.5f;
    if (g_arm_k > 0.03f) g_arm_ang += 0.55f * dt;

    for (int i = 0; i < MW_MAX_BALLS; i++) {
        if (!g_sim[i].live) continue;
        if (!active) sim_finish(i, false);
        else sim_step(i);
    }
    for (int i = 0; i < MAXLOOSE; i++) {
        Loose *l = &g_loose[i];
        if (!l->live) continue;
        l->t += dt;
        l->vh += MW_GRAVITY * dt; l->h += l->vh * dt; l->x += l->vx * dt; l->z += l->vz * dt;
        bool in_tray = fabsf(l->x) < IX && l->z < IZ + 4.0f;
        if (in_tray && l->h < VR && l->vh < 0) { l->h = VR; l->vh = -l->vh * 0.5f; if (l->vh < 30.0f) l->vh = 0; if (active && l->vh > 40.0f) snd_tock(0.5f, 0.9f); }
        l->spin = pg_v3_add(l->spin, pg_v3_scale(l->w, dt));
        if (l->t > 1.7f || l->h < -60.0f) l->live = false;
    }
    for (int c = 0; c < NC; c++) {
        Cell *cl = &g_cell[c];
        if (cl->prize && g_phase != PH_CLEAR && cl->ring_t < 1.0f) cl->ring_t = fminf(1.0f, cl->ring_t + dt * 2.2f);
        if (g_phase == PH_CLEAR && cl->ring_t > 0) cl->ring_t = fmaxf(0.0f, cl->ring_t - dt * 2.0f);
        if (cl->flash > 0) cl->flash = fmaxf(0.0f, cl->flash - dt * 1.4f);
        if (cl->ball && cl->wob < 3.0f) cl->wob += dt;
        if (cl->pop_in > 0) { cl->pop_in -= dt; if (cl->pop_in <= 0) pop_cell(c); }
    }
    if (!active) return;

    switch (g_phase) {
    case PH_PLAY:
        g_since += dt;
        if (g_twist == TW_GOLD) {
            if (g_gold < 0) { g_gold_wait -= dt; if (g_gold_wait <= 0) gold_spawn(); }
            else {
                g_gold_t += dt;
                if (g_gold_t > 6.0f) {
                    mw_fx_puff(L2B(cell_x(g_gold), 6.0f, cell_z(g_gold)), 14.0f, C(255, 214, 90));
                    g_cell[g_gold].prize = 0; g_gold = -1; gold_spawn();
                }
            }
        }
        break;
    case PH_WIN:
        g_wt += dt;
        if ((g_wt > 1.2f && !mw_prize_busy()) || g_wt > 9.0f) {
            g_phase = PH_CLEAR; g_wt = 0;
            for (int c = 0; c < NC; c++) if (g_cell[c].ball) g_cell[c].pop_in = pg_rand_range(0.03f, 0.75f);
            if (g_gold >= 0) { g_cell[g_gold].prize = 0; g_gold = -1; }
        }
        break;
    default:
        g_wt += dt;
        if (g_wt > 2.0f) { g_round++; start_round(); }
        break;
    }
}

/* ------------------------------------------------------------------ throwing */
static void ball(MwBall *b, float dt)
{
    (void)dt;
    if (b->held || b->p.y > FLOOR_Y + 30.0f || b->p.z > CZ + IZ + 8.0f || b->p.z < CZ - IZ - 8.0f || fabsf(b->p.x) > IX + 8.0f) return;
    PG_V3 pl = B2L(b->p), vl = V2L(b->v);
    if (fabsf(pl.x) > IX + 3.0f || fabsf(pl.z) > IZ + 3.0f || pl.y > VR + 1.5f || vl.y > 0) return;
    int idx = (int)(b - mw_balls());
    if (idx < 0 || idx >= MW_MAX_BALLS) return;
    take_over(idx, b);
}

static bool aim(PG_V3 ro, PG_V3 rd, PG_V3 *hit)
{
    PG_V3 ol = B2L(ro), dl = V2L(rd);
    if (dl.y > -0.02f) return false;
    float t = (VR - ol.y) / dl.y;
    if (t < 0) return false;
    float x = ol.x + dl.x * t, z = ol.z + dl.z * t;
    if (fabsf(x) > IX + 22.0f || fabsf(z) > IZ + 22.0f) return false;
    x = clampf(x, -IX + 9.0f, IX - 9.0f); z = clampf(z, -IZ + 9.0f, IZ - 9.0f);
    for (int c = 0; c < NC; c++) {                           /* a ray that passes near an open prize ring snaps toward it */
        const Cell *cl = &g_cell[c];
        if (cl->prize == 0 || cl->pdone || cl->ball || cl->ring_t < 0.5f) continue;
        float dx = x - cell_x(c), dz = z - cell_z(c);
        if (dx * dx + dz * dz < 15.5f * 15.5f) { x = cell_x(c) + dx * 0.35f; z = cell_z(c) + dz * 0.35f; break; }
    }
    *hit = L2B(x, VR, z);
    return true;
}

static PG_V3 hint(void)
{
    int best = -1;
    float bd = 1e30f;
    for (int c = 0; c < NC; c++) {
        const Cell *cl = &g_cell[c];
        if (cl->prize < 1 || cl->prize > 4 || cl->pdone || cl->ball) continue;
        float d = fabsf(cell_x(c)) + 0.5f * fabsf(cell_z(c) - 20.0f);
        if (d < bd) { bd = d; best = c; }
    }
    if (best < 0) return L2B(0, VR + 3.0f, 10.0f);
    return L2B(cell_x(best), VR + 3.0f, cell_z(best));
}

/* ------------------------------------------------------------------ drawing */
static PG_M4 m_trs(PG_V3 p, PG_V3 rot, float s)
{
    return pg_m4_mul(pg_m4_translate(p.x, p.y, p.z), pg_m4_mul(pg_m4_rot_x(rot.x), pg_m4_mul(pg_m4_rot_y(rot.y), pg_m4_mul(pg_m4_rot_z(rot.z), pg_m4_scale(s, s, s)))));
}

static void ball_shadow(PG_V3 p, float r)
{
    PG_V3 pl = B2L(p);
    if (fabsf(pl.x) < IX && fabsf(pl.z) < IZ) {
        float fy = L2B(pl.x, 0, pl.z).y + 0.4f, h = pl.y - r;
        if (h > -2.0f) mw_shadow(p.x, fy, p.z, r * (1.5f + h * 0.01f), 0.62f / (1.0f + h / 45.0f));
        return;
    }
    float fy = -1;
    if (p.z < 0) fy = (p.z > -MW_COUNTER_D && p.y > MW_COUNTER_Y) ? MW_COUNTER_Y : (p.z <= -MW_COUNTER_D ? 0.0f : -1.0f);
    if (fy >= 0) {
        float h = p.y - r - fy;
        if (h > -2.0f) mw_shadow(p.x, fy + 0.4f, p.z, r * (1.5f + h * 0.006f), 0.6f / (1.0f + h / 70.0f));
    }
}

static void draw_ball_w(const MwBall *b)
{
    float sc = b->r / MW_BALL_R;
    PG_M4 m = m_trs(b->p, b->spin, sc);
    mw_mesh(g_ballhi, t_ballm, &m, BALL_COL[b->color & 3], 0);
    mw_shine(b->p, VR * sc, 0.62f);
    ball_shadow(b->p, VR * sc);
}

static void draw_frame_bg(bool detail)    /* the painted backboard with its gold frame and bulbs */
{
    PG_M4 m = pg_m4_translate(0, 152.0f, -292.0f);
    mw_mesh(g_backq, t_back, &m, pg_rgb(255, 255, 255), PG3D_BG);
    if (!detail) return;
    const PG_Tex paint = mw_tex(MW_TEX_PAINT);
    m = pg_m4_translate(0, 152.0f + 52.0f, -290.0f);  mw_mesh(g_beam_h, paint, &m, C(240, 180, 60), PG3D_BG);
    m = pg_m4_translate(0, 152.0f - 52.0f, -290.0f);  mw_mesh(g_beam_h, paint, &m, C(240, 180, 60), PG3D_BG);
    m = pg_m4_translate(-118.0f, 152.0f, -290.0f);    mw_mesh(g_beam_v, paint, &m, C(240, 180, 60), PG3D_BG);
    m = pg_m4_translate(118.0f, 152.0f, -290.0f);     mw_mesh(g_beam_v, paint, &m, C(240, 180, 60), PG3D_BG);
}

static void draw_bulbs(bool detail)
{
    int n = 0;
    for (int side = 0; side < 2; side++)
        for (int i = 0; i < 11; i++) {
            PG_V3 p = pg_v3(-110.0f + 22.0f * (float)i, 152.0f + (side ? 52.0f : -52.0f), -285.0f);
            float k = 0.80f + 0.20f * sinf(g_clock * 1.6f + (float)(n++) * 0.6f);
            mw_sprite(pg3d_builtin(PG3D_TEX_DISC), p, 5.0f, 5.0f, 0, pg_rgba((uint8_t)(255 * k), (uint8_t)(220 * k), (uint8_t)(130 * k), 255), PG3D_UNLIT);
            if (detail) mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), p, 15.0f, 15.0f, 0, pg_rgba(255, 200, 100, (uint8_t)(110 * k)), PG3D_ADDITIVE);
        }
}

static float ease_back(float t)
{
    t = clampf(t, 0, 1);
    float u = t - 1.0f;
    return 1.0f + 2.7f * u * u * u + 1.7f * u * u;
}

static void draw_tray_bg(bool active)
{
    PG_M4 M = m_tray(), m;
    const PG_Color W = pg_rgb(255, 255, 255);
    const float tz = 0.14f;
    m = pg_m4_mul(M, pg_m4_mul(pg_m4_translate(0, 0, -IZ - 1.6f), pg_m4_mul(pg_m4_rot_x(-tz), pg_m4_translate(0, 13.0f, 0))));
    mw_mesh(g_slab_back, t_wall, &m, W, PG3D_BG);
    m = pg_m4_mul(M, pg_m4_mul(pg_m4_translate(-IX - 1.6f, 0, 0), pg_m4_mul(pg_m4_rot_z(tz), pg_m4_mul(pg_m4_translate(0, 13.0f, 0), pg_m4_rot_y(PG_PI * 0.5f)))));
    mw_mesh(g_slab_side, t_wall, &m, W, PG3D_BG);
    m = pg_m4_mul(M, pg_m4_mul(pg_m4_translate(IX + 1.6f, 0, 0), pg_m4_mul(pg_m4_rot_z(-tz), pg_m4_mul(pg_m4_translate(0, 13.0f, 0), pg_m4_rot_y(-PG_PI * 0.5f)))));
    mw_mesh(g_slab_side, t_wall, &m, W, PG3D_BG);
    mw_mesh(g_floor, t_floor, &M, W, PG3D_BG);
    for (int c = 0; c < NC; c++) {
        const Cell *cl = &g_cell[c];
        if (!cl->prize || cl->ring_t <= 0.0f) continue;
        float e = ease_back(cl->ring_t), pulse = active ? 0.5f + 0.5f * sinf(g_clock * 4.4f + (float)c * 0.9f) : 0.6f;
        PG_Color rc = RING_COL[cl->prize];
        float bright = cl->pdone ? 1.0f : 0.80f + 0.20f * pulse;
        float wmix = cl->flash * 0.75f;
        PG_Color tc = pg_rgb((uint8_t)clampf((rc.r * bright) + (255 - rc.r) * wmix, 0, 255), (uint8_t)clampf((rc.g * bright) + (255 - rc.g) * wmix, 0, 255), (uint8_t)clampf((rc.b * bright) + (255 - rc.b) * wmix, 0, 255));
        float s = e * (1.0f + 0.35f * cl->flash);
        m = pg_m4_mul(M, pg_m4_mul(pg_m4_translate(cell_x(c), 0.25f, cell_z(c)), pg_m4_scale(s, 1, s)));
        mw_mesh(g_ringq, t_ring, &m, tc, PG3D_BG | PG3D_UNLIT);
    }
    /* the front panel last: it overlaps the nearest row seen from above */
    m = pg_m4_mul(M, pg_m4_translate(0, -11.0f, IZ + 6.0f));
    mw_mesh(g_slab_front, t_front, &m, W, PG3D_BG);
}

static void draw_props(bool detail)
{
    const PG_Tex wood = mw_tex(MW_TEX_WOOD_DARK);
    PG_M4 m = pg_m4_translate(-136.0f, 31.0f, -150.0f);
    mw_mesh(g_crate, wood, &m, C(255, 226, 205), 0);
    m = pg_m4_translate(136.0f, 31.0f, -150.0f);
    mw_mesh(g_crate, wood, &m, C(255, 226, 205), 0);
    mw_shadow(-136.0f, 0.4f, -150.0f, 26.0f, 0.5f);
    mw_shadow(136.0f, 0.4f, -150.0f, 26.0f, 0.5f);
    m = pg_m4_translate(-136.0f, 62.0f, -150.0f);
    mw_mesh(g_bucket, mw_tex(MW_TEX_PAINT), &m, C(214, 60, 70), 0);
    for (int i = 0; i < (detail ? 5 : 3); i++) {
        static const float bx[5] = { -6.0f, 5.0f, 0.0f, -10.0f, 9.0f }, by[5] = { 22.0f, 23.0f, 30.0f, 29.0f, 29.0f }, bz[5] = { 3.0f, 2.0f, -2.0f, -4.0f, -5.0f };
        float bob = 0.6f * sinf(g_clock * 1.1f + (float)i);
        mw_sprite(t_ballspr, pg_v3(-136.0f + bx[i], 62.0f + by[i] + bob, -150.0f + bz[i]), 16.0f, 16.0f, 0.4f * (float)i, BALL_COL[(i + 2) & 3], 0);
    }
    static const float px[6] = { -9.0f, 7.0f, 23.0f, -1.0f, 15.0f, 7.0f }, py[6] = { 8.0f, 8.0f, 8.0f, 20.0f, 20.0f, 31.0f };
    for (int i = 0; i < (detail ? 6 : 4); i++)
        mw_sprite(t_ballspr, pg_v3(129.0f + px[i], 62.0f + py[i] - 0.0f, -150.0f), 16.5f, 16.5f, 0.7f * (float)i, BALL_COL[(i + 1) & 3], 0);
}

static void draw_settled(void)
{
    PG_M4 M = m_tray();
    for (int c = 0; c < NC; c++) {
        const Cell *cl = &g_cell[c];
        if (!cl->ball) continue;
        float sq = 1.0f + 0.10f * sinf(cl->wob * 22.0f) * expf(-cl->wob * 7.0f);
        PG_M4 m = pg_m4_mul(M, pg_m4_mul(pg_m4_translate(cell_x(c), 0.2f, cell_z(c)), pg_m4_mul(pg_m4_rot_y(cl->spin), pg_m4_scale(1.0f / sq, sq, 1.0f / sq))));
        mw_mesh(g_ballhemi, t_ballm, &m, BALL_COL[cl->bcol & 3], 0);
        mw_shine(L2B(cell_x(c) - 1.5f, 3.4f, cell_z(c) - 1.5f), 5.5f, 0.5f);
    }
}

static void draw_loose(void)
{
    for (int i = 0; i < MAXLOOSE; i++) {
        const Loose *l = &g_loose[i];
        if (!l->live) continue;
        float sc = 1.0f - sstep(1.0f, 1.65f, l->t);
        if (sc < 0.03f) continue;
        PG_V3 p = L2B(l->x, l->h, l->z);
        PG_M4 m = m_trs(p, l->spin, sc);
        mw_mesh(g_ballm, t_ballm, &m, BALL_COL[l->col & 3], 0);
        mw_shine(p, VR * sc, 0.55f);
        if (l->h < 40.0f && fabsf(l->x) < IX) ball_shadow(p, VR * sc);
    }
}

static void draw_glows(void)
{
    for (int c = 0; c < NC; c++) {
        const Cell *cl = &g_cell[c];
        if (!cl->prize || cl->ring_t < 0.2f) continue;
        float pulse = 0.5f + 0.5f * sinf(g_clock * 4.4f + (float)c * 0.9f);
        PG_Color rc = RING_COL[cl->prize];
        float a = (cl->pdone ? 0.55f : 0.45f + 0.35f * pulse) * clampf(cl->ring_t, 0, 1) + cl->flash * 0.5f;
        float sz = 44.0f + 8.0f * pulse + 26.0f * cl->flash;
        mw_sprite(pg3d_builtin(PG3D_TEX_GLOW), L2B(cell_x(c), 3.5f, cell_z(c)), sz, sz, 0, pg_rgba(rc.r, rc.g, rc.b, (uint8_t)clampf(a * 200.0f, 0, 255)), PG3D_ADDITIVE);
        if (cl->prize == 5)
            mw_sprite(pg3d_builtin(PG3D_TEX_STAR), L2B(cell_x(c), 12.0f, cell_z(c)), 14.0f + 4.0f * pulse, 14.0f + 4.0f * pulse, g_clock * 0.5f, pg_rgba(255, 240, 170, 220), PG3D_ADDITIVE);
    }
}

static void draw_arm(void)
{
    if (g_arm_k < 0.03f) return;
    PG_M4 M = m_tray(), m;
    m = pg_m4_mul(M, pg_m4_translate(0, 7.0f, 0));
    mw_mesh(g_hub, mw_tex(MW_TEX_PAINT), &m, C(250, 250, 255), 0);
    m = pg_m4_mul(M, pg_m4_mul(pg_m4_translate(0, 12.0f, 0), pg_m4_mul(pg_m4_rot_y(-g_arm_ang), pg_m4_scale(g_arm_k, 1.0f, 1.0f))));
    mw_mesh(g_arm, mw_tex(MW_TEX_PAINT), &m, C(246, 96, 40), 0);
}

static void draw(bool active)
{
    draw_frame_bg(active);
    draw_bulbs(active);
    draw_tray_bg(active);
    draw_props(active);
    if (!active) {                           /* the street version: still, cheap balls */
        for (int c = 0; c < NC; c++) {
            if (!g_cell[c].ball) continue;
            mw_sprite(t_ballspr, L2B(cell_x(c), 4.0f, cell_z(c)), 16.0f, 16.0f, 0, BALL_COL[g_cell[c].bcol & 3], 0);
        }
        return;
    }
    draw_settled();
    draw_loose();
    draw_arm();
    draw_glows();
}

const MwBooth mw_booth_wiffle = {
    "wiffle",
    { { 40, 80, 200, 255 }, { 250, 250, 250, 255 }, { 90, 40, 90, 255 }, { 30, 60, 150, 255 } },
    init, shutdown, NULL, update, ball, aim, hint, draw, draw_ball_w,
    { { 0, 188, 132 }, { 0, 72, -178 }, 43.0f }
};
