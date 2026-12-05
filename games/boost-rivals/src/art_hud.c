/* art_hud.c - HUD art for T7: one painted 256x256 sheet (plates, boost bar, medals, stars, controller glyphs) and a stroke font
 * of digits and capitals (about 24 px high).  Both are painted on the CPU in init and uploaded to SDL textures on first use
 * (outside the pg3d atlas, so they cost no atlas space).  Draw only in BR_PH_OVERLAY.
 *
 * Sheet rectangles (x, y, w, h in sheet pixels; u = x / 256, v = y / 256):
 *   DIAL_PLATE   0,0,160,44        STAR_ON   160,0,24,24      STAR_OFF 184,0,24,24     BOOST_CAP 208,0,24,28
 *   BOOST_FRAME  0,44,200,28       BTN_LB    204,44,40,28
 *   BOOST_FILL   0,72,192,18       PLATE_POS 0,90,96,40       PLATE_LAP 96,90,96,40
 *   PLATE_WIDE   0,130,160,32      BTN_LT    160,130,40,28    BTN_RT   200,130,40,28
 *   medals       0,162 / 40,162 / 80,162 / 120,162 (bronze, silver, gold, none) 40x48
 *   BTN_RB       160,162,40,28     BTN_START 200,162,40,28
 *   BTN_A B X Y  0,218 / 28,218 / 56,218 / 84,218, 28x28     DPAD 112,218,28,28   STICK 140,218,28,28   BTN_BACK 168,218,40,28
 * Boost bar: draw BOOST_FILL (left fraction) at (frame.x + 4, frame.y + 5) at 1:1, then BOOST_FRAME over it.  The frame interior is
 * 192x18 (x 4..196, y 5..23) in four cells of 48 px; the dividers are at x = 52, 100, 148.
 */
#include "br.h"
#include "art.h"

#include <string.h>

#define SHEET 256
static const BR_ArtRect RECTS[BRA_COUNT] = {
    [BRA_DIAL_PLATE] = { 0, 0, 160, 44 },   [BRA_BOOST_FRAME] = { 0, 44, 200, 28 }, [BRA_BOOST_FILL] = { 0, 72, 192, 18 },
    [BRA_BOOST_CAP] = { 208, 0, 24, 28 },   [BRA_PLATE_POS] = { 0, 90, 96, 40 },    [BRA_PLATE_LAP] = { 96, 90, 96, 40 },
    [BRA_PLATE_WIDE] = { 0, 130, 160, 32 }, [BRA_MEDAL_BRONZE] = { 0, 162, 40, 48 }, [BRA_MEDAL_SILVER] = { 40, 162, 40, 48 },
    [BRA_MEDAL_GOLD] = { 80, 162, 40, 48 }, [BRA_MEDAL_NONE] = { 120, 162, 40, 48 }, [BRA_STAR_ON] = { 160, 0, 24, 24 },
    [BRA_STAR_OFF] = { 184, 0, 24, 24 },    [BRA_BTN_A] = { 0, 218, 28, 28 },       [BRA_BTN_B] = { 28, 218, 28, 28 },
    [BRA_BTN_X] = { 56, 218, 28, 28 },      [BRA_BTN_Y] = { 84, 218, 28, 28 },      [BRA_BTN_LT] = { 160, 130, 40, 28 },
    [BRA_BTN_RT] = { 200, 130, 40, 28 },    [BRA_BTN_LB] = { 204, 44, 40, 28 },     [BRA_BTN_RB] = { 160, 162, 40, 28 },
    [BRA_BTN_DPAD] = { 112, 218, 28, 28 },  [BRA_BTN_STICK] = { 140, 218, 28, 28 }, [BRA_BTN_START] = { 200, 162, 40, 28 },
    [BRA_BTN_BACK] = { 168, 218, 40, 28 },
};

static PG_Image *sheet_img, *font_img;
static SDL_Texture *sheet_tex, *font_tex;

const BR_ArtRect *br_art_rect(int which)
{
    static const BR_ArtRect none = { 0, 0, 0, 0 };
    return (which >= 0 && which < BRA_COUNT) ? &RECTS[which] : &none;
}

/* ---------------------------------------------------------------- painting helpers */
static float fclampf(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }

static int inside(int px, int py, int x, int y, int w, int h, int c, float inset)
{
    if (px < x + inset || px >= x + w - inset || py < y + inset || py >= y + h - inset) return 0;
    float k = (float)c + inset * 1.41f;
    if ((float)((px - x) + (py - y)) < k) return 0;                       /* top-left chamfer */
    if ((float)((x + w - 1 - px) + (y + h - 1 - py)) < k) return 0;       /* bottom-right chamfer */
    return 1;
}

/* a chamfered plate: vertical gradient body, lit border, soft sheen on the upper half */
static void plate(PG_Image *im, const BR_ArtRect *r, int chamfer, int thick, uint32_t top, uint32_t bot, uint32_t b_hi, uint32_t b_lo)
{
    for (int py = r->y; py < r->y + r->h; py++)
        for (int px = r->x; px < r->x + r->w; px++) {
            if (!inside(px, py, r->x, r->y, r->w, r->h, chamfer, 0)) continue;
            float t = (float)(py - r->y) / (float)(r->h - 1);
            uint32_t c;
            if (!inside(px, py, r->x, r->y, r->w, r->h, chamfer, (float)thick)) c = pg_argb_lerp(b_hi, b_lo, t);
            else { c = pg_argb_lerp(top, bot, t); if (t < 0.5f) c = pg_argb_scale(c, 1.0f + 0.5f * (0.5f - t)); }
            im->px[py * im->w + px] = c;
        }
}

static void put(PG_Image *im, int x, int y, uint32_t c)
{
    if (x >= 0 && y >= 0 && x < im->w && y < im->h) im->px[y * im->w + x] = c;
}

static void checker(PG_Image *im, int x, int y, int cells, int cs)
{
    for (int j = 0; j < cells; j++)
        for (int i = 0; i < cells; i++)
            for (int v = 0; v < cs; v++)
                for (int u = 0; u < cs; u++) put(im, x + i * cs + u, y + j * cs + v, ((i + j) & 1) ? PG_RGB24(0x101418) : PG_RGB24(0xF0F4F8));
}

static void medal(PG_Image *im, const BR_ArtRect *r, uint32_t hi, uint32_t lo, uint32_t rim, int none)
{
    float cx = (float)r->x + 20.0f, cy = (float)r->y + 30.0f;
    if (!none) {                                       /* ribbon */
        pg_img_line(im, (float)r->x + 12, (float)r->y + 1, cx - 3, cy - 8, 6.0f, PG_RGB24(0xC83030));
        pg_img_line(im, (float)r->x + 28, (float)r->y + 1, cx + 3, cy - 8, 6.0f, PG_RGB24(0x2850C0));
    }
    pg_img_disc(im, cx, cy, 17.0f, none ? PG_RGB24(0x20242E) : rim);
    if (none) {
        pg_img_ring(im, cx, cy, 14.0f, 2.0f, PG_RGB24(0x4A5164));
        return;
    }
    for (int k = 0; k < 14; k++) pg_img_disc(im, cx - 0.12f * (float)k * 0.5f, cy - 0.12f * (float)k * 0.5f, 15.0f - (float)k, pg_argb_lerp(lo, hi, (float)k / 13.0f));
    pg_img_star(im, cx, cy + 0.5f, 8.5f, 3.6f, 5, -1.5708f, pg_argb_scale(lo, 0.78f));
    pg_img_star(im, cx - 0.6f, cy - 0.4f, 7.6f, 3.2f, 5, -1.5708f, pg_argb_scale(hi, 1.12f));
    pg_img_ring(im, cx, cy, 15.0f, 1.2f, pg_argb_scale(rim, 0.8f));
}

static void star(PG_Image *im, const BR_ArtRect *r, int on)
{
    float cx = (float)r->x + 12.0f, cy = (float)r->y + 12.5f;
    pg_img_star(im, cx, cy, 11.6f, 5.0f, 5, -1.5708f, on ? PG_RGB24(0x8A4A00) : PG_RGB24(0x151821));
    pg_img_star(im, cx, cy, 10.0f, 4.2f, 5, -1.5708f, on ? PG_RGB24(0xFFC832) : PG_RGB24(0x363C4C));
    if (on) pg_img_star(im, cx - 0.8f, cy - 1.0f, 6.0f, 2.6f, 5, -1.5708f, PG_RGB24(0xFFEE90));
}

static void disc_btn(PG_Image *im, const BR_ArtRect *r, uint32_t col, uint32_t letter, const char *s)
{
    float cx = (float)r->x + 14.0f, cy = (float)r->y + 14.0f;
    pg_img_disc(im, cx, cy, 13.5f, PG_RGB24(0x10131A));
    pg_img_disc(im, cx, cy, 12.0f, pg_argb_scale(col, 0.72f));
    pg_img_disc(im, cx, cy - 0.8f, 10.6f, col);
    pg_img_ring(im, cx, cy - 1.5f, 8.0f, 1.0f, pg_argb_scale(col, 1.25f));
    pg_img_text(im, r->x + 9, r->y + 7, 2, letter, s);
}

static void pill(PG_Image *im, const BR_ArtRect *r, uint32_t hi, uint32_t lo, int rad)
{
    for (int py = r->y; py < r->y + r->h; py++)
        for (int px = r->x; px < r->x + r->w; px++) {
            int lx = px - r->x, ly = py - r->y;
            float dx = 0, dy = 0;
            if (lx < rad) dx = (float)(rad - lx); else if (lx >= r->w - rad) dx = (float)(lx - (r->w - rad - 1));
            if (ly < rad) dy = (float)(rad - ly); else if (ly >= r->h - rad) dy = (float)(ly - (r->h - rad - 1));
            float d = sqrtf(dx * dx + dy * dy);
            if (d > (float)rad) continue;
            float t = (float)ly / (float)(r->h - 1);
            uint32_t c = d > (float)rad - 1.6f ? PG_RGB24(0x0E1016) : pg_argb_lerp(hi, lo, t);
            put(im, px, py, c);
        }
}

static void paint_sheet(PG_Image *im)
{
    const uint32_t STEEL_HI = PG_RGB24(0xA8BEDC), STEEL_LO = PG_RGB24(0x3C4C68), GLASS_T = PG_RGB24(0x1A2440), GLASS_B = PG_RGB24(0x070A16);
    /* speed read-out: dark glass, steel rim, a row of ticks along the bottom, a cyan lip under the top edge */
    const BR_ArtRect *d = &RECTS[BRA_DIAL_PLATE];
    plate(im, d, 8, 3, GLASS_T, GLASS_B, STEEL_HI, STEEL_LO);
    for (int k = 0; k < 20; k++) {
        int x = d->x + 14 + k * 7, hh = (k % 5 == 0) ? 4 : 2;
        for (int j = 0; j < hh; j++) put(im, x, d->y + d->h - 6 - j, k > 13 ? PG_RGB24(0xFF6A30) : PG_RGB24(0x58B8FF));
    }
    for (int x = d->x + 12; x < d->x + d->w - 4; x++) put(im, x, d->y + 4, PG_RGB24(0x2C6CA8));

    /* boost bar frame: lit steel outline, translucent dark interior, three notched dividers */
    const BR_ArtRect *f = &RECTS[BRA_BOOST_FRAME];
    plate(im, f, 5, 4, PG_ARGB(70, 6, 8, 16), PG_ARGB(110, 2, 3, 8), STEEL_HI, STEEL_LO);
    for (int k = 1; k < 4; k++)
        for (int y = f->y + 3; y < f->y + f->h - 3; y++) {
            put(im, f->x + 4 + 48 * k - 1, y, PG_RGB24(0x6C7F9E)); put(im, f->x + 4 + 48 * k, y, PG_RGB24(0xB8CCE8));
        }
    for (int k = 1; k < 4; k++) for (int j = 0; j < 3; j++) for (int i = -2 + j; i <= 1 - j; i++) { put(im, f->x + 4 + 48 * k + i, f->y + 3 + j, PG_RGB24(0xB8CCE8)); put(im, f->x + 4 + 48 * k + i, f->y + f->h - 4 - j, PG_RGB24(0x6C7F9E)); }
    const BR_ArtRect *cp = &RECTS[BRA_BOOST_CAP];
    plate(im, cp, 5, 4, PG_ARGB(70, 6, 8, 16), PG_ARGB(110, 2, 3, 8), STEEL_HI, STEEL_LO);

    /* boost fill: cool blue to white, lighter upper half, faint cell seams.  No flame colours on purpose. */
    const BR_ArtRect *fl = &RECTS[BRA_BOOST_FILL];
    for (int y = 0; y < fl->h; y++)
        for (int x = 0; x < fl->w; x++) {
            float u = (float)x / (float)(fl->w - 1), t = (float)y / (float)(fl->h - 1);
            uint32_t c = pg_argb_lerp(PG_RGB24(0x1C58E8), PG_RGB24(0xCFF0FF), u * u);
            c = pg_argb_scale(c, t < 0.45f ? 1.18f : (t > 0.8f ? 0.78f : 1.0f));
            if (x % 48 == 47 || x % 48 == 0) c = pg_argb_scale(c, 0.55f);
            put(im, fl->x + x, fl->y + y, c);
        }

    /* position / lap / banner plates */
    const BR_ArtRect *pp = &RECTS[BRA_PLATE_POS], *pl = &RECTS[BRA_PLATE_LAP], *pw = &RECTS[BRA_PLATE_WIDE];
    plate(im, pp, 7, 3, GLASS_T, GLASS_B, STEEL_HI, STEEL_LO);
    for (int y = pp->y + 5; y < pp->y + pp->h - 5; y++) for (int x = pp->x + 6; x < pp->x + 11; x++) put(im, x, y, PG_RGB24(0xFFC832));
    plate(im, pl, 7, 3, GLASS_T, GLASS_B, STEEL_HI, STEEL_LO);
    for (int y = pl->y + 5; y < pl->y + pl->h - 5; y++) for (int x = pl->x + 6; x < pl->x + 11; x++) put(im, x, y, PG_RGB24(0x38C0FF));
    checker(im, pl->x + 14, pl->y + 5, 3, 4);
    plate(im, pw, 8, 3, GLASS_T, GLASS_B, STEEL_HI, STEEL_LO);
    for (int x = pw->x + 14; x < pw->x + pw->w - 14; x++) { put(im, x, pw->y + pw->h - 6, PG_RGB24(0xFF7A28)); put(im, x, pw->y + pw->h - 5, PG_RGB24(0xFFB050)); }

    medal(im, &RECTS[BRA_MEDAL_BRONZE], PG_RGB24(0xE29458), PG_RGB24(0x8A4A1C), PG_RGB24(0x5A2E10), 0);
    medal(im, &RECTS[BRA_MEDAL_SILVER], PG_RGB24(0xF0F4FC), PG_RGB24(0x8890A4), PG_RGB24(0x50586C), 0);
    medal(im, &RECTS[BRA_MEDAL_GOLD], PG_RGB24(0xFFE268), PG_RGB24(0xC07A10), PG_RGB24(0x7A4800), 0);
    medal(im, &RECTS[BRA_MEDAL_NONE], 0, 0, 0, 1);
    star(im, &RECTS[BRA_STAR_ON], 1);
    star(im, &RECTS[BRA_STAR_OFF], 0);

    disc_btn(im, &RECTS[BRA_BTN_A], PG_RGB24(0x3CBE5A), PG_RGB24(0xFFFFFF), "A");
    disc_btn(im, &RECTS[BRA_BTN_B], PG_RGB24(0xDC3C38), PG_RGB24(0xFFFFFF), "B");
    disc_btn(im, &RECTS[BRA_BTN_X], PG_RGB24(0x3C78E6), PG_RGB24(0xFFFFFF), "X");
    disc_btn(im, &RECTS[BRA_BTN_Y], PG_RGB24(0xF0BE28), PG_RGB24(0x201400), "Y");

    static const int shoulder[4] = { BRA_BTN_LT, BRA_BTN_RT, BRA_BTN_LB, BRA_BTN_RB };
    static const char *const sname[4] = { "LT", "RT", "LB", "RB" };
    for (int i = 0; i < 4; i++) {
        const BR_ArtRect *r = &RECTS[shoulder[i]];
        pill(im, r, i < 2 ? PG_RGB24(0x7A8296) : PG_RGB24(0x5C6478), i < 2 ? PG_RGB24(0x363C4C) : PG_RGB24(0x2A303E), i < 2 ? 10 : 6);
        pg_img_text(im, r->x + 9, r->y + 7, 2, PG_RGB24(0xFFFFFF), sname[i]);
    }

    const BR_ArtRect *dp = &RECTS[BRA_BTN_DPAD];                 /* cross */
    for (int y = 0; y < 28; y++) for (int x = 0; x < 28; x++)
        if ((x >= 9 && x < 19) || (y >= 9 && y < 19)) put(im, dp->x + x, dp->y + y, (x == 9 || x == 18 || y == 9 || y == 18) ? PG_RGB24(0x20242E) : PG_RGB24(0x7C849A));
    pg_img_disc(im, (float)dp->x + 14, (float)dp->y + 14, 3.0f, PG_RGB24(0x363C4C));
    const BR_ArtRect *st = &RECTS[BRA_BTN_STICK];
    pg_img_disc(im, (float)st->x + 14, (float)st->y + 14, 13.0f, PG_RGB24(0x10131A));
    pg_img_disc(im, (float)st->x + 14, (float)st->y + 14, 11.0f, PG_RGB24(0x4A5268));
    pg_img_disc(im, (float)st->x + 14, (float)st->y + 13, 7.5f, PG_RGB24(0x8C96AE));
    pg_img_ring(im, (float)st->x + 14, (float)st->y + 13, 5.0f, 1.2f, PG_RGB24(0x4A5268));
    const BR_ArtRect *sb = &RECTS[BRA_BTN_START], *bb = &RECTS[BRA_BTN_BACK];
    pill(im, sb, PG_RGB24(0x7A8296), PG_RGB24(0x363C4C), 12);
    for (int k = 0; k < 3; k++) for (int x = 13; x < 27; x++) put(im, sb->x + x, sb->y + 9 + k * 4, PG_RGB24(0xFFFFFF));
    pill(im, bb, PG_RGB24(0x7A8296), PG_RGB24(0x363C4C), 12);
    for (int k = 0; k < 6; k++) { put(im, bb->x + 12 + k, bb->y + 14 - k, PG_RGB24(0xFFFFFF)); put(im, bb->x + 12 + k, bb->y + 14 + k, PG_RGB24(0xFFFFFF)); put(im, bb->x + 13 + k, bb->y + 14 - k, PG_RGB24(0xFFFFFF)); put(im, bb->x + 13 + k, bb->y + 14 + k, PG_RGB24(0xFFFFFF)); }
    for (int x = 12; x < 28; x++) { put(im, bb->x + x, bb->y + 14, PG_RGB24(0xFFFFFF)); put(im, bb->x + x, bb->y + 13, PG_RGB24(0xFFFFFF)); }
}

/* ---------------------------------------------------------------- stroke font: segments "x0y0x1y1" on a 4 x 6 grid, y down */
#define FCELL_W 24
#define FCELL_H 30
#define FCOLS   10
#define FUNIT   3.6f
#define FSTROKE 3.2f
static const char FCHARS[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ:./-+x%!?'";
static const char *const FSEG[] = {
    "1030 3041 4145 4536 3616 1605 0501 0110",                                   /* 0 */
    "1020 2026 0646",                                                            /* 1 */
    "0110 1030 3041 4142 4206 0646",                                             /* 2 */
    "0110 1030 3041 4142 4233 3313 3344 4445 4536 3616 1605",                    /* 3 */
    "3004 0444 3036",                                                            /* 4 */
    "4000 0003 0333 3344 4445 4536 3606",                                        /* 5 */
    "3010 1001 0105 0516 1636 3645 4544 4433 3303",                              /* 6 */
    "0040 4016",                                                                 /* 7 */
    "1030 3041 4142 4233 3313 1302 0201 0110 3344 4445 4536 3616 1605 0504 0413",/* 8 */
    "1030 3041 4142 4233 3313 1302 0201 0110 4245 4536 3616 1605",               /* 9 */
    "0601 0110 1030 3041 4146 0343",                                             /* A */
    "0006 0030 3041 4142 4233 3303 3344 4445 4536 3606",                         /* B */
    "4130 3010 1001 0105 0516 1636 3645",                                        /* C */
    "0006 0030 3041 4145 4536 3606",                                             /* D */
    "4000 0006 0646 0333",                                                       /* E */
    "4000 0006 0333",                                                            /* F */
    "4130 3010 1001 0105 0516 1636 3645 4543 4323",                              /* G */
    "0006 4046 0343",                                                            /* H */
    "1030 2026 1636",                                                            /* I */
    "4045 4536 3616 1605",                                                       /* J */
    "0006 4003 0346",                                                            /* K */
    "0006 0646",                                                                 /* L */
    "0600 0023 2340 4046",                                                       /* M */
    "0600 0046 4640",                                                            /* N */
    "1030 3041 4145 4536 3616 1605 0501 0110",                                   /* O */
    "0006 0030 3041 4142 4233 3303",                                             /* P */
    "1030 3041 4145 4536 3616 1605 0501 0110 2446",                              /* Q */
    "0006 0030 3041 4142 4233 3303 2346",                                        /* R */
    "4130 3010 1001 0102 0213 1333 3344 4445 4536 3616 1605",                    /* S */
    "0040 2026",                                                                 /* T */
    "0005 0516 1636 3645 4540",                                                  /* U */
    "0026 2640",                                                                 /* V */
    "0016 1623 2336 3640",                                                       /* W */
    "0046 0640",                                                                 /* X */
    "0023 4023 2326",                                                            /* Y */
    "0040 4006 0646",                                                            /* Z */
    "2122 2526",                                                                 /* : */
    "2526",                                                                      /* . */
    "4006",                                                                      /* / */
    "0343",                                                                      /* - */
    "0343 2125",                                                                 /* + */
    "1234 1432",                                                                 /* x */
    "4006 0001 4546",                                                            /* % */
    "2024 2526",                                                                 /* ! */
    "0110 1030 3041 4142 4233 3323 2324 2526",                                   /* ? */
    "2022",                                                                      /* ' */
};

static int glyph_index(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    const char *p = ch ? strchr(FCHARS, ch) : NULL;
    return p ? (int)(p - FCHARS) : -1;
}
static int narrow(int g) { char c = FCHARS[g]; return c == ':' || c == '.' || c == '!' || c == '\''; }

static void paint_font(PG_Image *im)
{
    int n = (int)(sizeof FCHARS - 1);
    for (int g = 0; g < n; g++) {
        float ox = (float)((g % FCOLS) * FCELL_W) + 3.0f, oy = (float)((g / FCOLS) * FCELL_H) + 3.0f;
        const char *s = FSEG[g];
        while (*s) {
            while (*s == ' ') s++;
            if (!s[0] || !s[1] || !s[2] || !s[3]) break;
            float x0 = ox + (float)(s[0] - '0') * FUNIT, y0 = oy + (float)(s[1] - '0') * FUNIT;
            float x1 = ox + (float)(s[2] - '0') * FUNIT, y1 = oy + (float)(s[3] - '0') * FUNIT;
            pg_img_line(im, x0, y0, x1, y1, FSTROKE, PG_RGB24(0xFFFFFF));
            pg_img_disc(im, x0, y0, FSTROKE * 0.5f, PG_RGB24(0xFFFFFF));
            pg_img_disc(im, x1, y1, FSTROKE * 0.5f, PG_RGB24(0xFFFFFF));
            s += 4;
        }
    }
}

/* ---------------------------------------------------------------- module */
int art_hud_init(void)
{
    sheet_img = pg_img_new(SHEET, SHEET, 0);
    font_img = pg_img_new(FCOLS * FCELL_W, 5 * FCELL_H, 0);
    if (!sheet_img || !font_img) pg_fatal("art_hud: out of memory");
    paint_sheet(sheet_img);
    paint_font(font_img);
    return 0;
}

void art_hud_shutdown(void)
{
    if (sheet_tex) SDL_DestroyTexture(sheet_tex);
    if (font_tex) SDL_DestroyTexture(font_tex);
    sheet_tex = font_tex = NULL;
    if (sheet_img) pg_img_free(sheet_img);
    if (font_img) pg_img_free(font_img);
    sheet_img = font_img = NULL;
}

SDL_Texture *br_art_sheet(SDL_Renderer *r)
{
    if (!sheet_tex && sheet_img) {
        sheet_tex = pg_texture_from_image(r, sheet_img, true);
        if (sheet_tex) SDL_SetTextureBlendMode(sheet_tex, SDL_BLENDMODE_BLEND);
    }
    return sheet_tex;
}
static SDL_Texture *font_texture(SDL_Renderer *r)
{
    if (!font_tex && font_img) {
        font_tex = pg_texture_from_image(r, font_img, true);
        if (font_tex) SDL_SetTextureBlendMode(font_tex, SDL_BLENDMODE_BLEND);
    }
    return font_tex;
}

void br_art_draw_frac(SDL_Renderer *r, int which, float x, float y, float w, float h, float frac, PG_Color tint)
{
    SDL_Texture *t = br_art_sheet(r);
    if (!t || which < 0 || which >= BRA_COUNT) return;
    frac = fclampf(frac);
    if (frac <= 0.0f) return;
    const BR_ArtRect *a = &RECTS[which];
    SDL_Rect src = { a->x, a->y, (int)((float)a->w * frac + 0.5f), a->h };
    if (src.w < 1) src.w = 1;
    SDL_FRect dst = { x, y, w * (float)src.w / (float)a->w, h };
    SDL_SetTextureColorMod(t, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(t, tint.a);
    SDL_RenderCopyF(r, t, &src, &dst);
}
void br_art_draw(SDL_Renderer *r, int which, float x, float y, float w, float h, PG_Color tint)
{
    br_art_draw_frac(r, which, x, y, w, h, 1.0f, tint);
}

float br_art_text_width(float height_px, const char *s)
{
    float k = height_px / 24.0f, w = 0;
    for (; s && *s; s++) {
        int g = glyph_index(*s);
        w += (g < 0 ? 12.0f : (narrow(g) ? 10.0f : 20.0f)) * k;
    }
    return w;
}

void br_art_text(SDL_Renderer *r, float x, float y, float height_px, PG_Color c, const char *s)
{
    SDL_Texture *t = font_texture(r);
    if (!t || !s) return;
    float k = height_px / 24.0f;
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    for (; *s; s++) {
        int g = glyph_index(*s);
        if (g < 0) { x += 12.0f * k; continue; }
        int nr = narrow(g);
        SDL_Rect src = { (g % FCOLS) * FCELL_W, (g / FCOLS) * FCELL_H, FCELL_W, FCELL_H };
        SDL_FRect dst = { x - (1.4f + (nr ? 5.2f : 0.0f)) * k, y - 1.4f * k, (float)FCELL_W * k, (float)FCELL_H * k };
        SDL_RenderCopyF(r, t, &src, &dst);
        x += (nr ? 10.0f : 20.0f) * k;
    }
}
