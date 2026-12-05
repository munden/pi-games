/* crash_ui.c - what the crash system draws itself (T4, restyled in the effects polish): the 12 % letterbox with its glow strip, the "crashed"
 * banner with its warning icon, the live description line in the bottom bar, the steer-the-wreck button glyph with its budget indicator, the
 * rival-wreck banner, and the crash-type pop-up with the consolation points.  Everything is 2D overlay drawn in BR_PH_OVERLAY.
 * No flashing: bars cut in at once and stay, text slides / scales in once.
 *
 * Lettering: the HUD sheet font (art_hud.c) is rendered once per string into a small texture (cached), then drawn SLANTED with a vertical colour
 * gradient fill and a dark edge made of eight offset copies.  Panels are vertex-coloured gradient quads.  Everything is own artwork.
 */
#include "crash_priv.h"

#include <string.h>
#include <ctype.h>

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float smooth01(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }

/* ---------------------------------------------------------------- gradient quads (one SDL_RenderGeometry call each) */
static void quad4(SDL_Renderer *r, SDL_Texture *tex, const float px[8], const float uv[8], PG_Color c0, PG_Color c1, PG_Color c2, PG_Color c3)
{
    PG_Color cc[4] = { c0, c1, c2, c3 };
    SDL_Vertex v[4];
    for (int i = 0; i < 4; i++) {
        v[i].position.x = px[i * 2]; v[i].position.y = px[i * 2 + 1];
        v[i].color = (SDL_Color){ cc[i].r, cc[i].g, cc[i].b, cc[i].a };
        v[i].tex_coord.x = uv ? uv[i * 2] : 0; v[i].tex_coord.y = uv ? uv[i * 2 + 1] : 0;
    }
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    SDL_RenderGeometry(r, tex, v, 4, idx, 6);
}
/* axis aligned rectangle with a vertical gradient (top colour to bottom colour) */
static void vgrad(SDL_Renderer *r, float x, float y, float w, float h, PG_Color top, PG_Color bot)
{
    float p[8] = { x, y, x + w, y, x + w, y + h, x, y + h };
    quad4(r, NULL, p, NULL, top, top, bot, bot);
}
/* axis aligned rectangle with a horizontal gradient (left, centre, right alpha made from one colour) */
static void hband(SDL_Renderer *r, float x, float y, float w, float h, PG_Color edge, PG_Color mid)
{
    float p1[8] = { x, y, x + w * 0.5f, y, x + w * 0.5f, y + h, x, y + h };
    float p2[8] = { x + w * 0.5f, y, x + w, y, x + w, y + h, x + w * 0.5f, y + h };
    quad4(r, NULL, p1, NULL, edge, mid, mid, edge);
    quad4(r, NULL, p2, NULL, mid, edge, edge, mid);
}

/* ---------------------------------------------------------------- lettering */
#define TC_N 20
#define TC_H 48
typedef struct { char s[56]; SDL_Texture *t; int w; unsigned used; } TCache;
static TCache tc[TC_N];
static unsigned tc_clock;

static SDL_Texture *text_tex(SDL_Renderer *r, const char *str, int *w)
{
    char s[56];
    size_t n = strlen(str);
    if (n > sizeof s - 1) n = sizeof s - 1;
    for (size_t i = 0; i < n; i++) s[i] = (char)toupper((unsigned char)str[i]);
    s[n] = 0;
    TCache *best = &tc[0];
    for (int i = 0; i < TC_N; i++) {
        if (tc[i].t && !strcmp(tc[i].s, s)) { tc[i].used = ++tc_clock; *w = tc[i].w; return tc[i].t; }
        if (!tc[i].t || tc[i].used < best->used) best = &tc[i];
    }
    int tw = (int)br_art_text_width((float)TC_H, s) + 4;
    if (tw < 8) tw = 8;
    if (tw > 2000) tw = 2000;
    if (best->t) { SDL_DestroyTexture(best->t); best->t = NULL; }
    SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, tw, TC_H + 4);
    if (!t) return NULL;
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    SDL_SetRenderTarget(r, t);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 255, 255, 255, 0);
    SDL_RenderClear(r);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    br_art_text(r, 2, 2, (float)TC_H, pg_rgb(255, 255, 255), s);
    SDL_SetRenderTarget(r, pg_canvas());
    snprintf(best->s, sizeof best->s, "%s", s);
    best->t = t; best->w = tw; best->used = ++tc_clock;
    *w = tw;
    return t;
}

/* width in canvas px of a string drawn with letter height hpx */
static float text_w(SDL_Renderer *r, const char *s, float hpx)
{
    int w = 0;
    if (!text_tex(r, s, &w)) return 0;
    return (float)(w - 4) * hpx / (float)TC_H;
}

/* slanted lettering: dark edge (8 offset copies), then the gradient fill.  x is the left of the text, y the top of the letters. */
static void ftext(SDL_Renderer *r, float x, float y, float hpx, const char *s, PG_Color top, PG_Color bot, PG_Color edge, float slant, float alpha)
{
    int w = 0;
    SDL_Texture *t = text_tex(r, s, &w);
    if (!t || alpha <= 0.003f) return;
    float sc = hpx / (float)TC_H, tw = (float)w * sc, th = (float)(TC_H + 4) * sc, sh = slant * hpx;
    float o = clampf(hpx * 0.07f, 1.5f, 4.0f);
    static const float ox[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, oy[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
    float uv[8] = { 0, 0, 1, 0, 1, 1, 0, 1 };
    PG_Color ec = edge; ec.a = (uint8_t)((float)edge.a * alpha);
    for (int k = 0; k < 8; k++) {
        float X = x - 2.0f * sc + ox[k] * o, Y = y - 2.0f * sc + oy[k] * o + o * 0.6f;
        float p[8] = { X + sh, Y, X + tw + sh, Y, X + tw, Y + th, X, Y + th };
        quad4(r, t, p, uv, ec, ec, ec, ec);
    }
    PG_Color a = top, b = bot; a.a = (uint8_t)((float)top.a * alpha); b.a = (uint8_t)((float)bot.a * alpha);
    float X = x - 2.0f * sc, Y = y - 2.0f * sc;
    for (int k = 0; k < 3; k++) {                                       /* three fill passes 1 px apart make the thin sheet font heavy */
        float dx = ((float)k - 1.0f) * clampf(hpx * 0.03f, 0.5f, 1.2f);
        float p[8] = { X + sh + dx, Y, X + tw + sh + dx, Y, X + tw + dx, Y + th, X + dx, Y + th };
        quad4(r, t, p, uv, a, a, b, b);
    }
}

/* ---------------------------------------------------------------- the warning icon: a diamond with a burst, own design */
static void diamond(SDL_Renderer *r, float cx, float cy, float rad, PG_Color c)
{
    float p[8] = { cx, cy - rad, cx + rad, cy, cx, cy + rad, cx - rad, cy };
    quad4(r, NULL, p, NULL, c, c, c, c);
}
static void warn_icon(SDL_Renderer *r, float cx, float cy, float rad, float alpha)
{
    if (alpha <= 0.01f) return;
    uint8_t A = (uint8_t)(255.0f * alpha);
    pg_glow(r, cx, cy, rad * 1.7f, pg_rgba(255, 140, 30, (uint8_t)(110.0f * alpha)));
    diamond(r, cx, cy + 1.5f, rad + 3.0f, pg_rgba(0, 0, 0, (uint8_t)(120.0f * alpha)));                  /* soft drop shadow */
    diamond(r, cx, cy, rad + 2.0f, pg_rgba(36, 18, 8, A));                                               /* dark edge */
    float p[8] = { cx, cy - rad, cx + rad, cy, cx, cy + rad, cx - rad, cy };
    quad4(r, NULL, p, NULL, pg_rgba(255, 214, 90, A), pg_rgba(255, 170, 50, A), pg_rgba(232, 110, 20, A), pg_rgba(255, 170, 50, A));   /* gradient fill */
    float ri = rad * 0.80f;
    float q[8] = { cx, cy - ri, cx + ri, cy, cx, cy + ri, cx - ri, cy };
    quad4(r, NULL, q, NULL, pg_rgba(120, 50, 10, (uint8_t)(150.0f * alpha)), pg_rgba(120, 50, 10, (uint8_t)(150.0f * alpha)), pg_rgba(120, 50, 10, (uint8_t)(150.0f * alpha)), pg_rgba(120, 50, 10, (uint8_t)(150.0f * alpha)));
    diamond(r, cx, cy, rad * 0.74f, pg_rgba(255, 190, 70, A));
    /* the burst: eight tapered rays and a hot centre */
    for (int i = 0; i < 8; i++) {
        float a = PG_TAU * (float)i / 8.0f + 0.2f, L = rad * (i & 1 ? 0.42f : 0.58f);
        pg_line(r, cx + cosf(a) * rad * 0.10f, cy + sinf(a) * rad * 0.10f, cx + cosf(a) * L, cy + sinf(a) * L, rad * 0.14f, pg_rgba(44, 20, 8, A));
    }
    pg_disc(r, cx, cy, rad * 0.20f, pg_rgba(44, 20, 8, A));
    pg_disc(r, cx - rad * 0.04f, cy - rad * 0.04f, rad * 0.09f, pg_rgba(255, 244, 210, A));
}

/* ---------------------------------------------------------------- one-line helpers */
static void bars(SDL_Renderer *r, const CrashView *v, float top, float bot)
{
    const float W = (float)PG_W, H = (float)PG_H;
    if (v->bar_translucent) {                                           /* cutaway: blue-grey glass bars */
        vgrad(r, 0, 0, W, top, pg_rgba(14, 24, 44, 215), pg_rgba(26, 42, 70, 190));
        vgrad(r, 0, H - bot, W, bot, pg_rgba(26, 42, 70, 190), pg_rgba(14, 24, 44, 215));
    } else {
        vgrad(r, 0, 0, W, top, pg_rgb(0, 0, 0), pg_rgb(6, 9, 15));
        vgrad(r, 0, H - bot, W, bot, pg_rgb(6, 9, 15), pg_rgb(0, 0, 0));
    }
    /* glow strips along the inner edges: a soft cyan-blue band that fades toward the picture, with a brighter 2 px core */
    vgrad(r, 0, top, W, 6.0f, pg_rgba(80, 160, 230, 90), pg_rgba(80, 160, 230, 0));
    vgrad(r, 0, H - bot - 6.0f, W, 6.0f, pg_rgba(80, 160, 230, 0), pg_rgba(80, 160, 230, 90));
    vgrad(r, 0, top - 2.0f, W, 2.0f, pg_rgba(120, 200, 255, 200), pg_rgba(120, 200, 255, 230));
    vgrad(r, 0, H - bot, W, 2.0f, pg_rgba(120, 200, 255, 230), pg_rgba(120, 200, 255, 200));
}

void crash_ui_overlay(SDL_Renderer *r)
{
    const CrashView *v = crash_view();
    const float W = (float)PG_W, H = (float)PG_H;
    char buf[160];
    int show_bars = v->bar > 0.5f;
    const PG_Color gold_top = pg_rgb(255, 238, 120), gold_bot = pg_rgb(255, 150, 28), dark = pg_rgba(30, 14, 6, 255);
    const PG_Color white_top = pg_rgb(255, 255, 255), white_bot = pg_rgb(196, 214, 240), blue_edge = pg_rgba(8, 18, 40, 255);

    if (show_bars) {
        float top = H * 0.12f, bot = H * 0.125f;
        bars(r, v, top, bot);
        float ty = top * 0.5f;                                           /* vertical middle of the top bar */
        /* ---- top-left: the banner.  Clean entry: slide in from the left over 0.22 s while the lettering settles from 125 % to 100 %; the last 0.3 s fade. */
        if (v->banner[0]) {
            float age = v->banner_age, life = v->banner_life;
            float in = smooth01(age / 0.22f), out = smooth01((life - age) / 0.30f);
            float alpha = in * out;
            float slide = (1.0f - in) * 70.0f, grow = 1.0f + 0.25f * (1.0f - in) * (1.0f - in);
            float hpx = (v->state == BR_CS_CRASH ? 33.0f : 26.0f) * grow;
            float ix = 64.0f - slide, iy = ty;
            warn_icon(r, ix, iy, 27.0f, alpha);
            if (v->state == BR_CS_CRASH) {
                ftext(r, 108.0f - slide, ty - hpx * 0.5f, hpx, v->banner, gold_top, gold_bot, dark, 0.22f, alpha);
            } else {
                float tx = 108.0f - slide;
                ftext(r, tx, ty - hpx * 0.5f - 1.0f, hpx, v->banner, gold_top, gold_bot, dark, 0.22f, alpha);
                snprintf(buf, sizeof buf, "%d", v->banner_pts);
                float bw = text_w(r, v->banner, hpx);
                ftext(r, tx + bw + 22.0f, ty - hpx * 0.5f - 1.0f, hpx, buf, white_top, white_bot, blue_edge, 0.22f, alpha);
            }
        }
        /* ---- top-right: the boost button glyph and what it does (own design: a round button, two words, a budget bar) */
        if (v->state == BR_CS_CRASH && v->steer_on) {
            float gx = 702.0f, gy = ty;
            int held = v->steer_held;
            pg_glow(r, gx, gy, 30.0f, held ? pg_rgba(120, 255, 170, 120) : pg_rgba(60, 200, 110, 70));
            pg_disc(r, gx, gy, 18.0f, pg_rgb(8, 30, 18));
            pg_disc(r, gx, gy, 16.0f, held ? pg_rgb(235, 255, 240) : pg_rgb(70, 210, 120));
            pg_disc(r, gx, gy, held ? 12.0f : 14.0f, held ? pg_rgb(70, 210, 120) : pg_rgb(30, 130, 70));
            float aw = text_w(r, "A", 18.0f);
            ftext(r, gx - aw * 0.5f, gy - 9.0f, 18.0f, "A", white_top, white_bot, pg_rgba(8, 40, 20, 255), 0.0f, 1.0f);
            ftext(r, gx + 28.0f, gy - 17.0f, 15.0f, "STEER", white_top, white_bot, blue_edge, 0.2f, 1.0f);
            ftext(r, gx + 28.0f, gy - 1.0f, 15.0f, "WRECK", white_top, white_bot, blue_edge, 0.2f, 1.0f);
            float bw = 74.0f, bx = gx + 126.0f;
            vgrad(r, bx - 2.0f, gy - 12.0f, bw + 4.0f, 16.0f, pg_rgba(30, 40, 64, 255), pg_rgba(14, 20, 34, 255));
            if (v->steer_left > 0.01f)
                vgrad(r, bx, gy - 10.0f, bw * v->steer_left, 12.0f, held ? pg_rgb(170, 236, 255) : pg_rgb(110, 180, 232), held ? pg_rgb(70, 160, 230) : pg_rgb(50, 110, 180));
            if (held && (v->steer_x != 0 || v->steer_y != 0)) {
                float ax = bx + bw * 0.5f, ay = gy + 22.0f;
                pg_line(r, ax, ay, ax + v->steer_x * 18.0f, ay - v->steer_y * 10.0f, 3.0f, pg_rgb(120, 220, 255));
                pg_disc(r, ax + v->steer_x * 18.0f, ay - v->steer_y * 10.0f, 4.0f, pg_rgb(255, 255, 255));
            }
        }
        /* ---- bottom bar: the description line, right-aligned, newest item bigger (shrinks as the next arrives) */
        if (v->state == BR_CS_CRASH && v->line.n > 0) {
            float right = 930.0f, left_lim = 40.0f, y_mid = H - H * 0.125f * 0.5f;
            const CrashLine *ln = &v->line;
            int newest = 0; float nb = -1.0f;
            for (int i = 0; i < ln->n; i++) if (ln->it[i].born > nb) { nb = ln->it[i].born; newest = i; }
            float x = right;
            for (int i = ln->n - 1; i >= 0; i--) {
                float age = v->now - ln->it[i].born;
                float hpx = (i == newest && age < 0.25f) ? 25.0f - 5.0f * smooth01(age / 0.25f) : (i == newest ? 20.0f : 16.0f);
                float w = text_w(r, ln->it[i].text, hpx);
                if (i < ln->n - 1) { float pw = text_w(r, "+", 14.0f); x -= 10.0f + pw; ftext(r, x, y_mid - 7.0f, 14.0f, "+", pg_rgb(255, 210, 100), pg_rgb(255, 150, 40), dark, 0.2f, 1.0f); x -= 10.0f; }
                x -= w;
                if (x < left_lim) break;                                       /* it scrolls: older items fall off the left end */
                float al = i == newest ? smooth01(age / 0.12f) : 1.0f;
                if (i == newest) ftext(r, x, y_mid - hpx * 0.5f, hpx, ln->it[i].text, white_top, pg_rgb(176, 210, 255), blue_edge, 0.2f, al);
                else ftext(r, x, y_mid - hpx * 0.5f, hpx, ln->it[i].text, pg_rgb(210, 226, 250), pg_rgb(150, 176, 220), blue_edge, 0.2f, 1.0f);
            }
        }
        /* ---- cutaway: the boost bar reward stamp in the bottom bar from 1.6 s */
        if (v->cutaway && v->state != BR_CS_CRASH && v->banner_age > 1.6f) {
            float k = smooth01((v->banner_age - 1.6f) / 0.2f);
            ftext(r, 104.0f - (1.0f - k) * 40.0f, H - H * 0.125f * 0.5f - 9.0f, 18.0f, "BOOST BAR FULL AND LONGER", pg_rgb(200, 244, 255), pg_rgb(90, 200, 255), blue_edge, 0.22f, k);
        }
    }

    /* ---- the crash-type pop-up, centre: scales in from 160 % over 0.35 s (ease-out, no overshoot), leaves after 1.4 s */
    if (v->popup.active) {
        float a = v->popup.age;
        float k = smooth01(a / 0.35f);
        float fade = a > 1.4f ? clampf(1.0f - (a - 1.4f) / 0.4f, 0, 1) : 1.0f;
        float hpx = 54.0f * (1.0f + 0.6f * (1.0f - k) * (1.0f - k));
        float y = H * 0.27f;
        float w = text_w(r, v->popup.title, hpx);
        hband(r, W * 0.5f - w * 0.5f - 120.0f, y - 22.0f, w + 240.0f, hpx + 104.0f, pg_rgba(6, 10, 20, 0), pg_rgba(6, 10, 20, (uint8_t)(150.0f * fade * k)));   /* readable on any background */
        ftext(r, W * 0.5f - w * 0.5f, y, hpx, v->popup.title, gold_top, gold_bot, dark, 0.22f, fade * smooth01(a / 0.12f));
        snprintf(buf, sizeof buf, "+%d", v->popup.points);
        float w2 = text_w(r, buf, 36.0f);
        ftext(r, W * 0.5f - w2 * 0.5f, y + 54.0f + 20.0f, 36.0f, buf, white_top, pg_rgb(255, 200, 90), pg_rgba(40, 20, 6, 255), 0.22f, fade * smooth01((a - 0.3f) / 0.3f));
    }
}
