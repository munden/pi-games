/* finger-paint - a 16-bit console paint program. Every finger paints; up to ten at once.
 *
 * Look (maintainer request): a retro pixel-art paint screen instead of the 3D easel. A steel palette bar of glossy
 * paint balls along the top, a framed sheet in the middle, and a magenta tool bar along the bottom.
 * Resolution (maintainer request): the game asks the SDK for its native 1920x1080 canvas (canvas_scale = 2), so on a
 * 1080p display nothing is stretched. Layout and touch stay in the usual 960x540 canvas units; render() switches the
 * render scale to 1 and draws native pixels. All art is painted once at init on a 480x270 grid of "art pixels" (4x4
 * native pixels each) and drawn with nearest scaling, so it stays crisp and chunky. The sheet is twice as fine:
 * 928x324 paint pixels of 2x2 native pixels, with hard-edged strokes.
 *
 * The paper is a CPU pixel buffer (plus a "wet" mask of where paint is). Strokes are capsules stamped into it, and
 * because the pixels are readable the paint can mix and be smudged. Only the rectangle that changed is uploaded.
 *
 * Top bar: eight paint balls (the 8th is a rainbow). The top corners only show things (current colour, a palette).
 * Bottom bar: three brush sizes, a bare finger that only smudges, the mixing switch (new paint blends with the wet
 * paint it crosses: blue over yellow turns green), a clean sheet, and a paint-drop buddy who hops when poked.
 * Sound only for events: choosing something, the clean sheet, poking the buddy. Painting itself is silent.
 */
#include "pg.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ layout (art px; 1 art px = PX canvas px) */
#define PX       2
#define ART_W    (PG_W / PX)          /* 480 */
#define ART_H    (PG_H / PX)          /* 270 */
#define BAR_H    48                   /* both bars: 96 canvas px */
#define BOT_Y    (ART_H - BAR_H)      /* 222 */
#define PAPER_AX 8
#define PAPER_AY 54
#define PAPER_AW 464                  /* the sheet, in art px */
#define PAPER_AH 162
#define PP       2                    /* paint pixels per art px: the sheet is twice as fine as the art */
#define PAPER_W  (PAPER_AW * PP)      /* paper buffer: 928x324 paint pixels */
#define PAPER_H  (PAPER_AH * PP)
#define CPP      ((float)PX / PP)     /* canvas px per paint pixel (1) */
#define PAPER_X  (PAPER_AX * PX)      /* canvas rect of the paper */
#define PAPER_Y  (PAPER_AY * PX)
#define PAPER_CW (PAPER_AW * PX)
#define PAPER_CH (PAPER_AH * PX)
#define PAPER_RGB 0xFFFAF8F2u

#define N_POTS      9                 /* 0..6 colours, 7 rainbow, 8 bare finger (smudge only) */
#define POT_RAINBOW 7
#define POT_FINGER  8
#define CELL        48                /* one control cell: 96x96 canvas px */
#define BALL_R      15.5f
#define BALL_TEX    36
#define TILE        40
#define WIPE_TICKS  24

enum { T_S0, T_S1, T_S2, T_SMUDGE, T_MIX, T_CLEAN, N_TOOLS };
static const int tool_ax[N_TOOLS] = { 52, 100, 148, 216, 284, 368 };    /* left edge of each 48-wide cell */
#define BUDDY_AX 432                                                      /* the paint-drop buddy's cell */

typedef struct { bool on; int pot; float r, g, b, hue, load, radius; } Brush;

static const uint32_t pot_rgb[7] = { 0xE8312F, 0xFF8A1E, 0xFFD21F, 0x35B84B, 0x2E7BEA, 0x8A4BD8, 0x6B4226 };
static const float size_r[3] = { 6.0f, 12.0f, 22.0f };       /* paint pixels */

#define RB_FRAMES 16
static SDL_Texture *paper, *t_chrome, *t_ball[7], *t_rainbow[RB_FRAMES], *t_tile, *t_tile_sel, *t_hand, *t_mix, *t_sheet;
static SDL_Texture *t_dot[3], *t_ring[3], *t_star, *t_glint, *t_bud_body, *t_bud_face[2];
static uint32_t *pix;             /* PAPER_W * PAPER_H, 0xFFRRGGBB */
static uint8_t  *wet;             /* how much paint is on each pixel */
static int dx0, dy0, dx1, dy1;    /* dirty rectangle (x1,y1 exclusive); empty when dx1 <= dx0 */
static Brush brush[PG_MAX_TOUCH];
static int cur_pot = 4, last_paint = 4, cur_size = 1, wipe, idle_ticks;
static bool mixing, painted;
static float pot_kick[N_POTS], tool_kick[N_TOOLS], bud_kick, bud_look_x, bud_look_y, rainbow_hue;

static int NS = 1;                /* native px per canvas px: 2 on the 1080p canvas */
static float U = PX;              /* native px per art px */

static float ball_cx(int i) { return (float)(CELL + CELL / 2 + CELL * i); }    /* art px */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static PG_Color pot_color(int i, float hue)
{
    if (i == POT_RAINBOW) return pg_hsv(hue, 0.85f, 1.0f);
    if (i == POT_FINGER) return pg_hex(0xF2C3A2);
    return pg_hex(pot_rgb[i]);
}

/* ------------------------------------------------------------------ pixel painter (hard edges, art px) */
static uint32_t A(uint32_t rgb) { return 0xFF000000u | rgb; }
static void P(PG_Image *m, int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < m->w && y < m->h) m->px[y * m->w + x] = c; }
static void R(PG_Image *m, int x, int y, int w, int h, uint32_t c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) P(m, i, j, c); }
static void D(PG_Image *m, float cx, float cy, float r, uint32_t c)
{
    for (int y = (int)floorf(cy - r); y <= (int)ceilf(cy + r); y++)
        for (int x = (int)floorf(cx - r); x <= (int)ceilf(cx + r); x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
            if (dx * dx + dy * dy < r * r) P(m, x, y, c);
        }
}
static void caps(PG_Image *m, float x0, float y0, float x1, float y1, float r, uint32_t c)
{
    float ex = x1 - x0, ey = y1 - y0, l2 = ex * ex + ey * ey;
    for (int y = (int)floorf(fminf(y0, y1) - r); y <= (int)ceilf(fmaxf(y0, y1) + r); y++)
        for (int x = (int)floorf(fminf(x0, x1) - r); x <= (int)ceilf(fmaxf(x0, x1) + r); x++) {
            float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0, t = l2 > 0 ? clampf((px * ex + py * ey) / l2, 0, 1) : 0;
            float qx = px - ex * t, qy = py - ey * t;
            if (qx * qx + qy * qy < r * r) P(m, x, y, c);
        }
}
static const uint8_t bayer4[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
static bool dith(int x, int y, float f) { return f * 16.0f > (float)bayer4[(y & 3) * 4 + (x & 3)] + 0.5f; }
/* Vertical gradient in a few flat bands with ordered dithering between them (the 16-bit way). */
static void grad(PG_Image *m, int x, int y, int w, int h, uint32_t top, uint32_t bot, int bands)
{
    for (int j = 0; j < h; j++) {
        float t = h > 1 ? (float)j / (float)(h - 1) * (float)(bands - 1) : 0;
        int b0 = (int)t;
        for (int i = 0; i < w; i++) {
            int b = b0 + (dith(x + i, y + j, t - (float)b0) ? 1 : 0);
            P(m, x + i, y + j, pg_argb_lerp(top, bot, (float)(b < bands ? b : bands - 1) / (float)(bands - 1)));
        }
    }
}
/* A 1 px line around everything opaque (4-neighbours). */
static void outline(PG_Image *m, uint32_t c)
{
    uint8_t *on = malloc((size_t)m->w * m->h);
    if (!on) pg_fatal("finger-paint: out of memory");
    for (int i = 0; i < m->w * m->h; i++) on[i] = (m->px[i] >> 24) > 0;
    for (int y = 0; y < m->h; y++)
        for (int x = 0; x < m->w; x++) {
            if (on[y * m->w + x]) continue;
            bool n = (x > 0 && on[y * m->w + x - 1]) || (x < m->w - 1 && on[y * m->w + x + 1]) ||
                     (y > 0 && on[(y - 1) * m->w + x]) || (y < m->h - 1 && on[(y + 1) * m->w + x]);
            if (n) m->px[y * m->w + x] = c;
        }
    free(on);
}
/* Bevelled box: light top/left, dark bottom/right, flat face. */
static void bevel(PG_Image *m, int x, int y, int w, int h, uint32_t face, uint32_t hi, uint32_t lo, int t)
{
    R(m, x, y, w, h, face);
    for (int k = 0; k < t; k++) {
        R(m, x + k, y + k, w - 2 * k, 1, hi); R(m, x + k, y + k, 1, h - 2 * k, hi);
        R(m, x + k, y + h - 1 - k, w - 2 * k, 1, lo); R(m, x + w - 1 - k, y + k, 1, h - 2 * k, lo);
    }
}
/* Four-point twinkle. */
static void twinkle(PG_Image *m, int cx, int cy, int r, uint32_t c, uint32_t core)
{
    R(m, cx - r, cy, 2 * r + 1, 1, c); R(m, cx, cy - r, 1, 2 * r + 1, c);
    R(m, cx - 1, cy - 1, 3, 3, c); P(m, cx, cy, core);
}

/* Glossy pixel sphere in four dithered tones. body: shaded colour; spec: white highlights. */
static void ball(PG_Image *m, float cx, float cy, float r, uint32_t base, bool body, bool spec)
{
    uint32_t ink = A(0x1C1430);
    uint32_t tone[4] = { pg_argb_lerp(base, ink, 0.55f), pg_argb_lerp(base, ink, 0.25f), base, pg_argb_lerp(base, A(0xFFFFFF), 0.35f) };
    for (int y = (int)floorf(cy - r); y <= (int)ceilf(cy + r); y++)
        for (int x = (int)floorf(cx - r); x <= (int)ceilf(cx + r); x++) {
            float dx = ((float)x + 0.5f - cx) / r, dy = ((float)y + 0.5f - cy) / r, d2 = dx * dx + dy * dy;
            if (d2 >= 1.0f || !body) continue;
            float nz = sqrtf(1.0f - d2), l = clampf(-0.45f * dx - 0.55f * dy + 0.70f * nz, 0, 1);
            float s = clampf(l * 1.3f - 0.05f, 0, 0.999f) * 3.0f;
            int k = (int)s;
            if (k < 3 && dith(x, y, s - (float)k)) k++;
            if (dy > 0.5f && d2 > 0.62f && d2 < 0.86f && fabsf(dx) < 0.6f) k = 1;         /* light bounced from below */
            P(m, x, y, tone[k]);
        }
    if (spec) {
        D(m, cx - 0.36f * r, cy - 0.40f * r, 0.26f * r, A(0xFFFFFF));
        P(m, (int)(cx - 0.05f * r), (int)(cy - 0.62f * r), A(0xFFFFFF));
        P(m, (int)(cx + 0.45f * r), (int)(cy + 0.42f * r), pg_argb_lerp(base, A(0xFFFFFF), 0.6f));
    }
}

static SDL_Texture *tex(SDL_Renderer *r, PG_Image *im)
{
    SDL_Texture *t = pg_texture_from_image(r, im, false);
    pg_img_free(im);
    return t;
}

/* ------------------------------------------------------------------ art, painted once */
static PG_Image *paint_chrome(void)
{
    PG_Image *m = pg_img_new(ART_W, ART_H, A(0x171922));
    /* --- top bar: brushed steel */
    grad(m, 0, 0, ART_W, BAR_H, A(0xD2D5DE), A(0x8A91A3), 5);
    R(m, 0, 0, ART_W, 1, A(0xF0F2F6)); R(m, 0, BAR_H - 2, ART_W, 1, A(0x5E6476)); R(m, 0, BAR_H - 1, ART_W, 1, A(0x0C0D12));
    for (int x = 0; x < ART_W; x += 3) P(m, x, 2 + (x * 7) % 3, A(0xDCDFE6));         /* a little brushed grain */
    for (int i = 0; i < 2; i++) {                                                     /* grooves beside the corners */
        int gx = i ? ART_W - CELL - 1 : CELL - 1;
        R(m, gx, 5, 1, BAR_H - 11, A(0x5E6476)); R(m, gx + 1, 5, 1, BAR_H - 11, A(0xEEF0F4));
    }
    for (int i = 0; i < 8; i++) {                                                     /* round sockets for the balls */
        float cx = ball_cx(i), cy = 24.5f;
        D(m, cx, cy, 19.5f, A(0x5A6072));
        D(m, cx, cy + 0.8f, 18.5f, A(0xE4E7EE));
        D(m, cx, cy - 0.6f, 18.0f, A(0x6E7487));
        D(m, cx, cy, 17.0f, A(0x7D8396));
    }
    /* top-left: the current colour shows in a recessed window (display only: the corner belongs to the parent gate) */
    bevel(m, 6, 6, 36, 36, A(0x30333F), A(0x5E6476), A(0xF0F2F6), 2);
    R(m, 9, 9, 30, 30, A(0x0C0D12));
    /* top-right: a painter's palette board (decoration) */
    {
        PG_Image *b = pg_img_new(36, 30, 0);
        D(b, 18, 15, 13, A(0xC98E48)); D(b, 26, 9, 8, A(0xC98E48)); D(b, 9, 20, 7, A(0xC98E48));
        D(b, 27, 21, 4.2f, 0); D(b, 31, 25, 3.2f, 0);                                  /* thumb hole and notch */
        for (int y = 0; y < 30; y++) for (int x = 0; x < 36; x++)                     /* wood shading */
            if (b->px[y * 36 + x] >> 24) b->px[y * 36 + x] = pg_argb_lerp(A(0xE0A85E), A(0x9A6230), clampf(((float)x + (float)y * 1.4f - 10) / 46.0f, 0, 1));
        const uint32_t dots[4] = { 0xE8312F, 0xFFD21F, 0x2E7BEA, 0x35B84B };
        const float dpx[4] = { 10, 17, 25, 12 }, dpy[4] = { 12, 7, 9, 21 };
        for (int k = 0; k < 4; k++) { D(b, dpx[k], dpy[k], 3.2f, A(dots[k])); P(b, (int)dpx[k] - 1, (int)dpy[k] - 1, A(0xFFFFFF)); }
        outline(b, A(0x2A1608));
        for (int y = 0; y < 30; y++) for (int x = 0; x < 36; x++) if (b->px[y * 36 + x] >> 24) P(m, ART_W - CELL + 6 + x, 9 + y, b->px[y * 36 + x]);
        pg_img_free(b);
    }

    /* --- middle: dark surround and a framed sheet */
    for (int y = BAR_H; y < BOT_Y; y++) for (int x = 0; x < ART_W; x++) if (((x + y) & 3) == 0 && (y & 1)) P(m, x, y, A(0x1D2029));
    int fx = PAPER_AX, fy = PAPER_AY;
    R(m, fx - 4 + 3, fy - 4 + 3, PAPER_AW + 8, PAPER_AH + 8, A(0x08090C));            /* drop shadow */
    R(m, fx - 4, fy - 4, PAPER_AW + 8, PAPER_AH + 8, A(0x0A0A10));
    bevel(m, fx - 3, fy - 3, PAPER_AW + 6, PAPER_AH + 6, A(0xB4B8C4), A(0xE6E8EE), A(0x7A8092), 1);
    R(m, fx - 1, fy - 1, PAPER_AW + 2, PAPER_AH + 2, A(0x0A0A10));

    /* --- bottom bar: raspberry enamel */
    grad(m, 0, BOT_Y, ART_W, BAR_H, A(0xE85AA6), A(0x9C1E62), 5);
    R(m, 0, BOT_Y, ART_W, 1, A(0x2A0A1C)); R(m, 0, BOT_Y + 1, ART_W, 1, A(0xFF9CCF)); R(m, 0, ART_H - 1, ART_W, 1, A(0x4E0A30));
    for (int k = 0; k < N_TOOLS; k++) {                                               /* a dark slot under each tile */
        int x = tool_ax[k] + 3, y = BOT_Y + 4;
        R(m, x, y, TILE + 2, TILE + 2, A(0x5C0C38));
        R(m, x + 1, y + TILE + 2, TILE + 1, 1, A(0xFF9CCF));
        R(m, x + TILE + 2, y + 1, 1, TILE + 2, A(0xFF9CCF));
    }
    for (int k = 0; k < 3; k++) {                                                     /* grooves between the tool groups */
        const int gx[3] = { 206, 274, 348 };
        R(m, gx[k], BOT_Y + 8, 1, BAR_H - 16, A(0x6E1244)); R(m, gx[k] + 1, BOT_Y + 8, 1, BAR_H - 16, A(0xFF8AC4));
    }
    for (int k = 0; k < 5; k++) {                                                     /* speaker grille, bottom-left */
        R(m, 10, BOT_Y + 11 + k * 6, 30, 3, A(0x6E1244)); R(m, 10, BOT_Y + 14 + k * 6, 30, 1, A(0xFF8AC4));
    }
    D(m, BUDDY_AX + 24, BOT_Y + 42, 13, A(0xB22A72));                                 /* where the buddy stands */
    D(m, BUDDY_AX + 24, BOT_Y + 41, 12, A(0x8A1656));
    return m;
}

static PG_Image *paint_tile(bool sel)
{
    PG_Image *m = pg_img_new(TILE, TILE, 0);
    if (sel) {
        R(m, 0, 0, TILE, TILE, A(0xFFD84A));
        bevel(m, 2, 2, TILE - 4, TILE - 4, A(0x34408A), A(0x6A7CD8), A(0x1A2050), 2);
        grad(m, 4, 4, TILE - 8, TILE - 8, A(0x3E4CA0), A(0x283270), 3);
        P(m, 1, 1, A(0xFFFFFF)); P(m, 2, 1, A(0xFFFFFF)); P(m, 1, 2, A(0xFFFFFF));
    } else {
        R(m, 0, 0, TILE, TILE, A(0x05060A));
        bevel(m, 1, 1, TILE - 2, TILE - 2, A(0x1E2236), A(0x4A5272), A(0x0C0E18), 2);
        grad(m, 3, 3, TILE - 6, TILE - 6, A(0x262B44), A(0x181B2C), 3);
    }
    return m;
}

static PG_Image *paint_hand(void)
{
    PG_Image *m = pg_img_new(TILE, TILE, 0);
    caps(m, 3, 35, 11, 30, 2.4f, A(0x2E7BEA)); caps(m, 5, 37, 12, 33, 1.5f, A(0xFFD21F)); caps(m, 7, 34, 11, 31.5f, 1.0f, A(0x35B84B));
    uint32_t sk = A(0xF2C3A2), sh = A(0xC98668), li = A(0xFFE2CE);
    caps(m, 33, 9, 42, 0, 6.5f, A(0x2E7BEA));                                         /* sleeve going off to the top-right */
    caps(m, 26.5f, 6.5f, 33.5f, 13.5f, 2.6f, A(0xF4F4F8));                             /* cuff */
    D(m, 24, 17, 7.5f, sk);                                                           /* back of the hand */
    D(m, 20, 23.5f, 3.3f, sk); D(m, 24.5f, 25, 3.3f, sk); D(m, 29, 23, 3.1f, sk);      /* curled fingers */
    caps(m, 19, 18, 9.5f, 29, 3.3f, sk);                                              /* the pointing finger */
    caps(m, 20, 11.5f, 15.5f, 16.5f, 2.5f, sk);                                       /* thumb lying along it */
    for (int y = 0; y < TILE; y++) for (int x = 0; x < TILE; x++)                     /* shade the lower-right side */
        if (m->px[y * TILE + x] == sk) {
            float f = clampf(((float)(x + 2 * y) - 52) / 14.0f, 0, 1);
            if (dith(x, y, f)) m->px[y * TILE + x] = sh;
        }
    caps(m, 16.5f, 18, 11, 24.5f, 0.8f, li); D(m, 22, 13, 1.6f, li);
    R(m, 21, 21, 3, 1, sh); R(m, 26, 22, 3, 1, sh);                                    /* knuckle creases */
    caps(m, 28, 8, 32, 12, 0.6f, A(0xB8BCD0));
    outline(m, A(0x2A140C));
    return m;
}

static PG_Image *paint_mix(void)
{
    PG_Image *m = pg_img_new(TILE, TILE, 0);
    for (int y = 0; y < TILE; y++)
        for (int x = 0; x < TILE; x++) {
            float a = hypotf((float)x + 0.5f - 15, (float)y + 0.5f - 21), b = hypotf((float)x + 0.5f - 25, (float)y + 0.5f - 21);
            if (a < 10 && b < 10) P(m, x, y, A(0x35B84B));
            else if (a < 10) P(m, x, y, A(0x2E7BEA));
            else if (b < 10) P(m, x, y, A(0xFFD21F));
        }
    D(m, 11, 16, 2.2f, A(0x9CC8FF)); D(m, 28, 16, 2.2f, A(0xFFF2A8)); P(m, 19, 15, A(0xB8F0C0)); P(m, 20, 16, A(0xB8F0C0));
    outline(m, A(0x0E1020));
    return m;
}

static PG_Image *paint_sheet(void)
{
    PG_Image *m = pg_img_new(TILE, TILE, 0);
    R(m, 11, 6, 19, 27, A(0xF8F8F4));
    for (int y = 0; y < 7; y++) for (int x = 0; x < 7; x++)                            /* dog-ear */
        P(m, 23 + x, 6 + y, x > y ? 0 : x == y ? A(0xA8B0C2) : A(0xD8DDE8));
    R(m, 28, 13, 2, 20, A(0xC8CEDC)); R(m, 12, 31, 18, 2, A(0xC8CEDC));
    outline(m, A(0x1A1C28));
    twinkle(m, 9, 9, 3, A(0xFFD84A), A(0xFFFFFF));
    twinkle(m, 33, 31, 3, A(0xFFD84A), A(0xFFFFFF));
    twinkle(m, 34, 20, 1, A(0xFFF2B0), A(0xFFFFFF));
    return m;
}

static PG_Image *paint_disc(float r, bool ring)
{
    int n = (int)ceilf(r * 2.0f) + 4;
    PG_Image *m = pg_img_new(n, n, 0);
    float c = (float)n * 0.5f;
    D(m, c, c, r, A(0xFFFFFF));
    if (ring) D(m, c, c, r - 1.5f, 0);
    outline(m, A(0x14141C));
    return m;
}

static PG_Image *paint_star(void)
{
    PG_Image *m = pg_img_new(20, 20, 0);
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 20; x++) {
            float dx = (float)x + 0.5f - 10, dy = (float)y + 0.5f - 10.5f, a = atan2f(dy, dx) + PG_PI / 2, d = hypotf(dx, dy);
            float k = cosf(2.5f * a), lim = 3.8f + 4.6f * k * k * k * k;                  /* five rounded points */
            if (d < lim + 1.2f) P(m, x, y, d < 3.5f ? A(0xFFF6C0) : (dx + dy < 0 ? A(0xFFE15A) : A(0xF2B020)));
        }
    outline(m, A(0x3A2408));
    P(m, 8, 8, A(0xFFFFFF)); P(m, 9, 8, A(0xFFFFFF));
    return m;
}

/* The paint-drop buddy: a body tinted with the current colour, and a face layer (outline, eyes, shine) on top. */
#define BUD_W 30
#define BUD_H 36
static void bud_shape(PG_Image *m, uint32_t c)
{
    D(m, 15, 23, 12.5f, c);
    for (int y = 2; y < 23; y++) {
        float half = 12.5f * powf((float)(y - 2) / 21.0f, 1.3f);
        for (int x = 0; x < BUD_W; x++) if (fabsf((float)x + 0.5f - 15) < half) P(m, x, y, c);
    }
}
static PG_Image *paint_bud_body(void)
{
    PG_Image *m = pg_img_new(BUD_W, BUD_H, 0);
    bud_shape(m, A(0xFFFFFF));
    for (int y = 0; y < BUD_H; y++)
        for (int x = 0; x < BUD_W; x++) {
            if (!(m->px[y * BUD_W + x] >> 24)) continue;
            float s = clampf(((float)x - 12) / 14.0f + ((float)y - 20) / 22.0f, 0, 1);
            int k = (int)(s * 2.99f);
            if (k < 2 && dith(x, y, s * 2.99f - (float)k)) k++;
            const uint32_t tones[3] = { A(0xFFFFFF), A(0xC8C8D0), A(0x8C8C9C) };
            m->px[y * BUD_W + x] = tones[k];
        }
    return m;
}
static PG_Image *paint_bud_face(bool blink)
{
    PG_Image *m = pg_img_new(BUD_W, BUD_H, 0), *s = pg_img_new(BUD_W, BUD_H, 0);
    bud_shape(s, A(0xFFFFFF));
    outline(s, A(0x14101C));
    for (int i = 0; i < BUD_W * BUD_H; i++) if (s->px[i] == A(0x14101C)) m->px[i] = s->px[i];
    pg_img_free(s);
    D(m, 8.5f, 17.5f, 2.2f, A(0xFFFFFF)); P(m, 10, 14, A(0xFFFFFF)); P(m, 11, 12, A(0xFFFFFF));      /* shine */
    for (int e = 0; e < 2; e++) {
        float ex = e ? 19.5f : 12.0f, ey = 24.0f;
        if (blink) R(m, (int)ex - 2, (int)ey, 5, 1, A(0x14101C));
        else { D(m, ex, ey, 4.2f, A(0x14101C)); D(m, ex, ey, 3.2f, A(0xFFFFFF)); }
    }
    return m;
}

/* ------------------------------------------------------------------ paper */
static void dirty(int x0, int y0, int x1, int y1)
{
    if (dx1 <= dx0) { dx0 = x0; dy0 = y0; dx1 = x1; dy1 = y1; return; }
    if (x0 < dx0) dx0 = x0;
    if (y0 < dy0) dy0 = y0;
    if (x1 > dx1) dx1 = x1;
    if (y1 > dy1) dy1 = y1;
}

static void clear_columns(int x0, int x1)
{
    x0 = x0 < 0 ? 0 : x0; x1 = x1 > PAPER_W ? PAPER_W : x1;
    if (x1 <= x0) return;
    for (int y = 0; y < PAPER_H; y++)
        for (int x = x0; x < x1; x++) { pix[y * PAPER_W + x] = PAPER_RGB; wet[y * PAPER_W + x] = 0; }
    dirty(x0, 0, x1, PAPER_H);
}

/* Hard-edged capsule from (x0,y0) to (x1,y1) in paper pixels, blended toward (r,g,b) by `strength`: chunky pixel
 * strokes like an old console paint program. skip_start: leave out the round cap at the start point, so see-through
 * strokes do not double up where pieces join. */
static void stamp(float x0, float y0, float x1, float y1, float rad, float r, float g, float b, float strength, bool skip_start)
{
    int bx0 = (int)floorf(fminf(x0, x1) - rad - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + rad + 1);
    int by0 = (int)floorf(fminf(y0, y1) - rad - 1), by1 = (int)ceilf(fmaxf(y0, y1) + rad + 1);
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > PAPER_W) bx1 = PAPER_W;
    if (by1 > PAPER_H) by1 = PAPER_H;
    if (bx1 <= bx0 || by1 <= by0) return;
    float ex = x1 - x0, ey = y1 - y0, len2 = ex * ex + ey * ey, inv = len2 > 1e-6f ? 1.0f / len2 : 0.0f;
    float lim = rad * rad;
    uint32_t sr = (uint32_t)(r + 0.5f), sg = (uint32_t)(g + 0.5f), sb = (uint32_t)(b + 0.5f);
    for (int y = by0; y < by1; y++) {
        uint32_t *row = pix + y * PAPER_W;
        uint8_t *wr = wet + y * PAPER_W;
        float py = (float)y + 0.5f - y0;
        for (int x = bx0; x < bx1; x++) {
            float px = (float)x + 0.5f - x0;
            float tr = (px * ex + py * ey) * inv;
            if (skip_start && tr <= 0.0f) continue;
            float t = clampf(tr, 0.0f, 1.0f);
            float qx = px - ex * t, qy = py - ey * t;
            if (qx * qx + qy * qy >= lim) continue;
            /* see-through paint (the smudge) is an ordered dither, not an alpha blend: stamping the same spot twice gives
               the same pixels, so overlapping pieces of a stroke do not build up rings */
            if (strength < 0.999f && !dith(x, y, strength)) continue;
            row[x] = 0xFF000000u | (sr << 16) | (sg << 8) | sb;
            wr[x] = 255;
        }
    }
    dirty(bx0, by0, bx1, by1);
}

/* Average colour of the paint under a point; returns how much paint is there (0..1). */
static float sample(float x, float y, float *r, float *g, float *b)
{
    int cx = (int)x, cy = (int)y, n = 0;
    float sr = 0, sg = 0, sb = 0, sw = 0;
    for (int j = -3; j <= 3; j += 3)
        for (int i = -3; i <= 3; i += 3) {
            int px = cx + i, py = cy + j;
            if (px < 0 || py < 0 || px >= PAPER_W || py >= PAPER_H) continue;
            float w = (float)wet[py * PAPER_W + px] * (1.0f / 255.0f);
            uint32_t c = pix[py * PAPER_W + px];
            sr += (float)((c >> 16) & 255) * w; sg += (float)((c >> 8) & 255) * w; sb += (float)(c & 255) * w; sw += w; n++;
        }
    if (sw < 0.05f || n == 0) return 0.0f;
    *r = sr / sw; *g = sg / sw; *b = sb / sw;
    return sw / (float)n;
}

/* Pigment-like mixing (geometric mean): blue + yellow gives green, not grey. */
static float pmix(float a, float b, float t) { return powf(fmaxf(a, 2.0f), 1.0f - t) * powf(fmaxf(b, 2.0f), t); }

/* ------------------------------------------------------------------ game */
static int init(SDL_Renderer *r)
{
    paper = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, PAPER_W, PAPER_H);
    pix = malloc((size_t)PAPER_W * PAPER_H * sizeof *pix);
    wet = malloc((size_t)PAPER_W * PAPER_H);
    if (!paper || !pix || !wet) pg_fatal("finger-paint: cannot allocate the paper");
    SDL_SetTextureScaleMode(paper, SDL_ScaleModeNearest);
    SDL_SetTextureBlendMode(paper, SDL_BLENDMODE_NONE);
    clear_columns(0, PAPER_W);

    t_chrome = tex(r, paint_chrome());
    SDL_SetTextureBlendMode(t_chrome, SDL_BLENDMODE_NONE);
    for (int i = 0; i < 7; i++) {
        PG_Image *m = pg_img_new(BALL_TEX, BALL_TEX, 0);
        ball(m, BALL_TEX * 0.5f, BALL_TEX * 0.5f, BALL_R, A(pot_rgb[i]), true, true);
        outline(m, pg_argb_lerp(A(pot_rgb[i]), A(0x05040A), 0.8f));
        t_ball[i] = tex(r, m);
    }
    PG_Image *m, *w = pg_img_new(BALL_TEX, BALL_TEX, 0);                              /* rainbow: bands of colour drift across */
    ball(w, BALL_TEX * 0.5f, BALL_TEX * 0.5f, BALL_R, A(0xFFFFFF), true, false);
    for (int f = 0; f < RB_FRAMES; f++) {
        m = pg_img_new(BALL_TEX, BALL_TEX, 0);
        for (int y = 0; y < BALL_TEX; y++)
            for (int x = 0; x < BALL_TEX; x++) {
                uint32_t g = w->px[y * BALL_TEX + x];
                if (!(g >> 24)) continue;
                float hue = (float)f * (360.0f / RB_FRAMES) + (float)((x + y) / 4) * 4.0f * (360.0f / 36.0f);
                PG_Color c = pg_hsv(fmodf(hue, 360.0f), 0.85f, 1.0f);
                float k = (float)(g & 255) / 255.0f;                                  /* the white ball's shading */
                m->px[y * BALL_TEX + x] = PG_ARGB(255, (uint32_t)(c.r * k), (uint32_t)(c.g * k), (uint32_t)(c.b * k));
            }
        ball(m, BALL_TEX * 0.5f, BALL_TEX * 0.5f, BALL_R, A(0xFFFFFF), false, true);
        outline(m, A(0x24202C));
        t_rainbow[f] = tex(r, m);
    }
    pg_img_free(w);
    t_tile = tex(r, paint_tile(false));
    t_tile_sel = tex(r, paint_tile(true));
    t_hand = tex(r, paint_hand());
    t_mix = tex(r, paint_mix());
    t_sheet = tex(r, paint_sheet());
    for (int k = 0; k < 3; k++) {                         /* art px: a brush dot of the real size, and the finger ring */
        float ar = size_r[k] / PP;
        t_dot[k] = tex(r, paint_disc(ar + (k == 0 ? 0.5f : 0.0f), false));
        t_ring[k] = tex(r, paint_disc(ar + 3.0f, true));
    }
    t_star = tex(r, paint_star());
    m = pg_img_new(30, 30, 0);                                                        /* shine on the colour window */
    R(m, 2, 2, 7, 2, A(0xFFFFFF)); R(m, 2, 2, 2, 7, A(0xFFFFFF)); P(m, 5, 5, A(0xFFFFFF)); R(m, 24, 26, 3, 1, 0x80FFFFFF);
    t_glint = tex(r, m);
    t_bud_body = tex(r, paint_bud_body());
    t_bud_face[0] = tex(r, paint_bud_face(false));
    t_bud_face[1] = tex(r, paint_bud_face(true));
    return 0;
}

/* Which control is under a canvas point: 0..7 ball, 100+k tool, 200 buddy, -1 none. */
static int hit(float x, float y)
{
    if (y < PAPER_Y && x >= CELL * PX && x < (ART_W - CELL) * PX) return (int)(x / (CELL * PX)) - 1;
    if (y >= PAPER_Y + PAPER_CH) {
        int best = -1;
        float bd = 1e9f;
        for (int k = 0; k < N_TOOLS; k++) {
            float d = fabsf(x - (float)(tool_ax[k] + CELL / 2) * PX);
            if (d < bd) { bd = d; best = k; }
        }
        if (bd <= CELL * PX * 0.5f + 12) return 100 + best;
        if (x >= (BUDDY_AX - 6) * PX) return 200;
    }
    return -1;
}

static void update(void)
{
    const PG_Touch *t = pg_touches();
    bool any = false;
    rainbow_hue = fmodf(rainbow_hue + 1.2f, 360.0f);
    for (int i = 0; i < N_POTS; i++) pot_kick[i] *= 0.88f;
    for (int i = 0; i < N_TOOLS; i++) tool_kick[i] *= 0.88f;
    bud_kick *= 0.93f;
    if (wipe > 0) {                                        /* a clean sheet sweeps across; pixels are really reset, no ghost */
        int a = (WIPE_TICKS - wipe) * PAPER_W / WIPE_TICKS, b = (WIPE_TICKS - wipe + 1) * PAPER_W / WIPE_TICKS;
        clear_columns(a, b);
        wipe--;
    }

    for (int i = 0; i < PG_MAX_TOUCH; i++) {
        const PG_Touch *f = &t[i];
        Brush *b = &brush[i];
        if (f->state == PG_TOUCH_NONE) { b->on = false; continue; }
        any = true;
        float x = (f->x - PAPER_X) / CPP, y = (f->y - PAPER_Y) / CPP;
        if (f->state == PG_TOUCH_DOWN) {
            b->on = false;
            int h = hit(f->x, f->y);
            if (h >= 0 && h < 8) { cur_pot = last_paint = h; pot_kick[h] = 1; bud_kick = 0.6f; pg_sfx_tap(0.5f); continue; }
            if (h >= 100 && h < 100 + N_TOOLS) {
                int k = h - 100;
                tool_kick[k] = 1;
                if (k <= T_S2) { cur_size = k; pg_sfx_tap(0.5f); }
                else if (k == T_SMUDGE) { cur_pot = POT_FINGER; pg_sfx_tap(0.5f); }
                else if (k == T_MIX) { mixing = !mixing; pg_sfx_tap(0.5f); }
                else { wipe = WIPE_TICKS; painted = false; pg_sfx_whoosh(0.45f); }
                continue;
            }
            if (h == 200) { bud_kick = 1; pg_sfx_boing(0.4f, 1.1f); continue; }
            if (wipe > 0 || x < 0 || y < 0 || x >= PAPER_W || y >= PAPER_H) continue;
            b->on = true; b->pot = cur_pot; b->radius = size_r[cur_size]; b->hue = rainbow_hue + 40.0f * (float)i;
            PG_Color c = pot_color(b->pot, b->hue);
            b->r = c.r; b->g = c.g; b->b = c.b; b->load = 0;
            if (b->pot == POT_FINGER) { float sr, sg, sb, w = sample(x, y, &sr, &sg, &sb); if (w > 0) { b->r = sr; b->g = sg; b->b = sb; b->load = w; } }
            else { stamp(x, y, x, y, b->radius, b->r, b->g, b->b, 1.0f, false); painted = true; }
            bud_look_x = x / PAPER_W; bud_look_y = y / PAPER_H;
        } else if (b->on) {
            float ox = (f->px - PAPER_X) / CPP, oy = (f->py - PAPER_Y) / CPP, d = hypotf(x - ox, y - oy);
            if (d > 0.3f) {
                /* look just ahead of the brush, otherwise it only ever finds the paint it laid down a moment ago */
                float ahead = (b->radius + 5.0f) / d, sr = 0, sg = 0, sb = 0;
                float w = sample(x + (x - ox) * ahead, y + (y - oy) * ahead, &sr, &sg, &sb);
                if (b->pot == POT_FINGER) {                /* smudge: carry what is under the finger and drag it along */
                    if (w > 0) {
                        float k = b->load < 0.05f ? 1.0f : 0.35f * w;
                        b->r += (sr - b->r) * k; b->g += (sg - b->g) * k; b->b += (sb - b->b) * k;
                        if (w > b->load) b->load = w;
                    }
                    b->load *= 0.985f;
                    if (b->load > 0.04f) stamp(ox, oy, x, y, b->radius + 4, b->r, b->g, b->b, clampf(0.7f * b->load, 0, 0.7f), true);
                } else {
                    if (b->pot == POT_RAINBOW) { b->hue = fmodf(b->hue + d * 0.35f, 360.0f); PG_Color c = pot_color(POT_RAINBOW, b->hue); if (!mixing) { b->r = c.r; b->g = c.g; b->b = c.b; } }
                    if (mixing) {                          /* the brush picks up wet paint and slowly returns to its own colour */
                        PG_Color c = pot_color(b->pot, b->hue);
                        if (w > 0) { float k = 0.6f * w; b->r = pmix(b->r, sr, k); b->g = pmix(b->g, sg, k); b->b = pmix(b->b, sb, k); }
                        b->r += ((float)c.r - b->r) * 0.012f; b->g += ((float)c.g - b->g) * 0.012f; b->b += ((float)c.b - b->b) * 0.012f;
                    }
                    stamp(ox, oy, x, y, b->radius, b->r, b->g, b->b, 1.0f, false);
                    painted = true;
                }
                bud_look_x = clampf(x / PAPER_W, 0, 1); bud_look_y = clampf(y / PAPER_H, 0, 1);
            }
            if (f->state == PG_TOUCH_UP) b->on = false;
        }
    }
    idle_ticks = any ? 0 : idle_ticks + 1;
}

/* Draw a texture at art coordinates (top-left), scaled by s around its centre. render() draws in native pixels. */
static void blit(SDL_Renderer *r, SDL_Texture *t, float ax, float ay, float s)
{
    int w, h;
    SDL_QueryTexture(t, NULL, NULL, &w, &h);
    float cw = (float)w * U * s, ch = (float)h * U * s;
    SDL_Rect d = { (int)lroundf(ax * U + (float)w * U * 0.5f - cw * 0.5f), (int)lroundf(ay * U + (float)h * U * 0.5f - ch * 0.5f), (int)lroundf(cw), (int)lroundf(ch) };
    SDL_RenderCopy(r, t, NULL, &d);
}
/* A rectangle in art px. */
static void box(SDL_Renderer *r, float ax, float ay, float aw, float ah)
{
    SDL_Rect d = { (int)lroundf(ax * U), (int)lroundf(ay * U), (int)lroundf(aw * U), (int)lroundf(ah * U) };
    SDL_RenderFillRect(r, &d);
}
static void tint(SDL_Texture *t, PG_Color c) { SDL_SetTextureColorMod(t, c.r, c.g, c.b); }
/* Snap to whole art pixels so nothing drifts half a pixel. */
static float snap(float v) { return floorf(v + 0.5f); }

static void render(SDL_Renderer *r)
{
    float tm = pg_time();
    NS = pg_canvas_scale();                                /* draw native pixels: 1920x1080 when the SDK gave us 2x */
    U = (float)(PX * NS);
    SDL_RenderSetScale(r, 1.0f, 1.0f);
    if (dx1 > dx0) {
        SDL_Rect rc = { dx0, dy0, dx1 - dx0, dy1 - dy0 };
        SDL_UpdateTexture(paper, &rc, pix + dy0 * PAPER_W + dx0, PAPER_W * 4);
        dx0 = dx1 = dy0 = dy1 = 0;
    }
    SDL_RenderCopy(r, t_chrome, NULL, NULL);
    SDL_Rect pd = { PAPER_X * NS, PAPER_Y * NS, PAPER_CW * NS, PAPER_CH * NS };
    SDL_RenderCopy(r, paper, NULL, &pd);

    PG_Color paint = pot_color(last_paint, rainbow_hue);
    /* current colour window (top-left) */
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, paint.r, paint.g, paint.b, 255);
    box(r, 9, 9, 30, 30);
    if (cur_pot == POT_FINGER) blit(r, t_hand, 4, 4, 0.8f);
    blit(r, t_glint, 9, 9, 1.0f);

    /* palette: the chosen ball floats up out of its socket and bobs; small brackets mark it */
    for (int i = 0; i < 8; i++) {
        bool sel = i == cur_pot;
        float lift = (sel ? 3.0f + snap(1.5f + 1.5f * sinf(tm * 3.0f)) : 0.0f) + snap(5.0f * pot_kick[i]);
        float s = 1.0f + 0.15f * pot_kick[i];
        float bx = ball_cx(i) - BALL_TEX * 0.5f, by = 24.5f - BALL_TEX * 0.5f - lift;
        blit(r, i == POT_RAINBOW ? t_rainbow[(pg_ticks() / 5) % RB_FRAMES] : t_ball[i], bx, by, s);
        if (sel) {                                          /* corner brackets that breathe in and out */
            int e = 21 + (int)snap(0.6f + 0.6f * sinf(tm * 3.0f)), cx = (int)ball_cx(i), cy = 24;
            for (int k = 0; k < 4; k++) {
                int sx = k & 1 ? 1 : -1, sy = k & 2 ? 1 : -1, x0 = cx + sx * e, y0 = cy + sy * e;
                int hx = sx > 0 ? x0 - 4 : x0, vy = sy > 0 ? y0 - 4 : y0;
                SDL_SetRenderDrawColor(r, 20, 22, 32, 255);
                box(r, (float)hx + 1, (float)y0 + 1, 5, 1); box(r, (float)x0 + 1, (float)vy + 1, 1, 5);
                SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
                box(r, (float)hx, (float)y0, 5, 1); box(r, (float)x0, (float)vy, 1, 5);
            }
        }
    }

    /* tool bar */
    for (int k = 0; k < N_TOOLS; k++) {
        bool sel = (k <= T_S2 && k == cur_size) || (k == T_SMUDGE && cur_pot == POT_FINGER) || (k == T_MIX && mixing);
        float s = 1.0f + 0.12f * tool_kick[k];
        float tx = (float)tool_ax[k] + 4, ty = (float)BOT_Y + 5 - (sel ? 2.0f : 0.0f) + snap(2.0f * tool_kick[k]);
        blit(r, sel ? t_tile_sel : t_tile, tx, ty, s);
        if (k <= T_S2) {
            int w, h;
            SDL_QueryTexture(t_dot[k], NULL, NULL, &w, &h);
            tint(t_dot[k], paint);
            blit(r, t_dot[k], tx + (TILE - w) * 0.5f, ty + (TILE - h) * 0.5f, s);
        } else if (k == T_SMUDGE) blit(r, t_hand, tx, ty, s);
        else if (k == T_MIX) blit(r, t_mix, tx, ty, s);
        else blit(r, t_sheet, tx, ty, s);
        if (sel && k == T_MIX) blit(r, t_star, tx + 26, ty - 8 + snap(sinf(tm * 3.0f)), 0.8f);
    }

    /* the paint-drop buddy: wears the current colour, watches the brush, hops when poked or a colour is chosen */
    {
        float hop = 10.0f * bud_kick * fabsf(sinf((1.0f - bud_kick) * 9.0f)), bob = snap(1.0f * sinf(tm * 2.0f));
        float sq = 1.0f + 0.12f * bud_kick * sinf((1.0f - bud_kick) * 18.0f);
        float bx = (float)BUDDY_AX + 9, by = (float)BOT_Y + 6 + bob - snap(hop);
        int w = (int)lroundf(BUD_W * U / sq), h = (int)lroundf(BUD_H * U * sq);
        SDL_Rect d = { (int)lroundf((bx + BUD_W * 0.5f) * U) - w / 2, (int)lroundf((by + BUD_H) * U) - h, w, h };
        tint(t_bud_body, paint);
        SDL_RenderCopy(r, t_bud_body, NULL, &d);
        bool blink = fmodf(tm, 4.3f) < 0.12f;
        SDL_RenderCopy(r, t_bud_face[blink ? 1 : 0], NULL, &d);
        if (!blink) {                                       /* pupils follow the last stroke */
            float ex[2] = { 12.0f, 19.5f };
            SDL_SetRenderDrawColor(r, 20, 16, 28, 255);
            for (int e = 0; e < 2; e++) {
                float pxx = ex[e] - 1.0f + snap(bud_look_x * 2.0f - 0.5f), pyy = 23.0f + snap(bud_look_y * 1.5f - 0.5f);
                SDL_Rect pr = { d.x + (int)lroundf(pxx * w / BUD_W), d.y + (int)lroundf(pyy * h / BUD_H), (int)lroundf(2.0f * w / BUD_W), (int)lroundf(2.0f * h / BUD_H) };
                SDL_RenderFillRect(r, &pr);
            }
        }
    }

    /* clean sheet: a bright wiper sweeps across */
    if (wipe > 0) {
        int col = (WIPE_TICKS - wipe) * PAPER_AW / WIPE_TICKS;   /* art px */
        const uint8_t band[6][3] = { { 205, 235, 255 }, { 90, 180, 255 }, { 90, 180, 255 }, { 60, 140, 230 }, { 60, 140, 230 }, { 20, 50, 100 } };
        for (int k = 0; k < 6; k++) {                       /* a blue squeegee blade, light edge first */
            SDL_SetRenderDrawColor(r, band[k][0], band[k][1], band[k][2], 255);
            box(r, (float)(PAPER_AX + col - 6 + k), PAPER_AY, 1, PAPER_AH);
        }
        for (int k = 0; k < 3; k++) blit(r, t_star, PAPER_AX + col - 10, PAPER_AY + 20 + 55 * k + snap(6 * sinf(tm * 5 + k)), 0.6f);
    }

    /* a ring of the brush's colour under each painting finger */
    const PG_Touch *t = pg_touches();
    SDL_Rect clip = pd;
    SDL_RenderSetClipRect(r, &clip);
    for (int i = 0; i < PG_MAX_TOUCH; i++)
        if (brush[i].on && t[i].state != PG_TOUCH_NONE) {
            int k = cur_size, w, h;
            for (int j = 0; j < 3; j++) if (fabsf(brush[i].radius - size_r[j]) < 0.5f) k = j;
            SDL_QueryTexture(t_ring[k], NULL, NULL, &w, &h);
            SDL_SetTextureColorMod(t_ring[k], (uint8_t)brush[i].r, (uint8_t)brush[i].g, (uint8_t)brush[i].b);
            float ax = floorf(t[i].x / PX), ay = floorf(t[i].y / PX);           /* on the art grid */
            SDL_Rect d = { (int)lroundf((ax - (float)w * 0.5f) * U), (int)lroundf((ay - (float)h * 0.5f) * U), (int)lroundf((float)w * U), (int)lroundf((float)h * U) };
            SDL_RenderCopy(r, t_ring[k], NULL, &d);
        }
    if (!painted && idle_ticks > 120) {                    /* a star scribbles where to paint */
        float a = tm * 1.6f, hx = PAPER_AX + PAPER_AW * 0.5f + 150.0f * sinf(a), hy = PAPER_AY + PAPER_AH * 0.5f + 45.0f * sinf(a * 2.0f);
        blit(r, t_star, snap(hx) - 10, snap(hy) - 10, 1.4f);
    }
    SDL_RenderSetClipRect(r, NULL);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
}

static void shutdown(void)
{
    for (int f = 0; f < RB_FRAMES; f++) if (t_rainbow[f]) { SDL_DestroyTexture(t_rainbow[f]); t_rainbow[f] = NULL; }
    SDL_Texture **all[] = { &paper, &t_chrome, &t_tile, &t_tile_sel, &t_hand, &t_mix, &t_sheet, &t_star, &t_glint,
                            &t_bud_body, &t_bud_face[0], &t_bud_face[1], &t_ball[0], &t_ball[1], &t_ball[2], &t_ball[3], &t_ball[4],
                            &t_ball[5], &t_ball[6], &t_dot[0], &t_dot[1], &t_dot[2], &t_ring[0], &t_ring[1], &t_ring[2] };
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) if (*all[i]) { SDL_DestroyTexture(*all[i]); *all[i] = NULL; }
    free(pix); free(wet);
    pix = NULL; wet = NULL;
}

static const PG_Game game = { "finger-paint", "Finger Paint", init, update, render, shutdown, 2 };   /* native 1080p canvas */
int main(int argc, char **argv) { return pg_run(&game, argc, argv); }
