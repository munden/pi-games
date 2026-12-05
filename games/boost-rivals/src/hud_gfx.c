/* hud_gfx.c - T7 drawing kit: the display font (stroke glyphs painted into three outlined, bevelled atlases at init), slanted glass panels,
 * medals, pins, controller glyphs, the logo and the animated flame bar.  See hud_gfx.h. */
#include "hud_gfx.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ================================================================================================ small helpers */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
float gx_smooth(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
float gx_ease_out(float t) { t = clampf(t, 0, 1); return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); }
static SDL_Color sc(PG_Color c) { SDL_Color o = { c.r, c.g, c.b, c.a }; return o; }
static PG_Color mixc(PG_Color a, PG_Color b, float t)
{
    return (PG_Color){ (uint8_t)lerpf(a.r, b.r, t), (uint8_t)lerpf(a.g, b.g, t), (uint8_t)lerpf(a.b, b.b, t), (uint8_t)lerpf(a.a, b.a, t) };
}

static float clock_s;
float gx_clock(void) { return clock_s; }

/* ================================================================================================ the font */
typedef struct { char ch; float w; const char *st; } GDef;
/* x 0..w, y 0 (top) .. 10 (baseline); strokes separated by ';', points by ' ' */
static const GDef GD[] = {
    { 'A', 6.0f, "0,10 3,0 6,10;1.2,6.6 4.8,6.6" },
    { 'B', 6.0f, "0,0 0,10;0,0 4,0 5.5,1 5.5,4 4,5 0,5;4,5 5.8,6 5.8,9 4,10 0,10" },
    { 'C', 6.0f, "6,2 5,0.6 3,0 1.5,0.8 0.5,2.5 0.5,7.5 1.5,9.2 3,10 5,9.4 6,8" },
    { 'D', 6.0f, "0,0 0,10;0,0 3.5,0 5.4,1.6 6,5 5.4,8.4 3.5,10 0,10" },
    { 'E', 5.6f, "5.6,0 0,0 0,10 5.6,10;0,5 4.4,5" },
    { 'F', 5.4f, "5.4,0 0,0 0,10;0,5 4.4,5" },
    { 'G', 6.0f, "6,2 5,0.6 3,0 1.5,0.8 0.5,2.5 0.5,7.5 1.5,9.2 3,10 5,9.6 6,8 6,5.6 3.6,5.6" },
    { 'H', 6.0f, "0,0 0,10;6,0 6,10;0,5 6,5" },
    { 'I', 2.0f, "1,0 1,10" },
    { 'J', 5.0f, "5,0 5,7.4 4.2,9.3 2.8,10 1.3,9.4 0.4,7.8" },
    { 'K', 6.0f, "0,0 0,10;6,0 0,6.2;2.2,4.4 6,10" },
    { 'L', 5.2f, "0,0 0,10 5.2,10" },
    { 'M', 7.0f, "0,10 0,0 3.5,6.4 7,0 7,10" },
    { 'N', 6.0f, "0,10 0,0 6,10 6,0" },
    { 'O', 6.0f, "0.5,2.5 1.5,0.7 3,0 4.5,0.7 5.5,2.5 5.5,7.5 4.5,9.3 3,10 1.5,9.3 0.5,7.5 0.5,2.5" },
    { 'P', 6.0f, "0,10 0,0 4.2,0 5.7,1.3 5.7,4 4.2,5.3 0,5.3" },
    { 'Q', 6.0f, "0.5,2.5 1.5,0.7 3,0 4.5,0.7 5.5,2.5 5.5,7.5 4.5,9.3 3,10 1.5,9.3 0.5,7.5 0.5,2.5;3.4,7 6.2,10.4" },
    { 'R', 6.0f, "0,10 0,0 4.2,0 5.7,1.3 5.7,3.8 4.2,5.2 0,5.2;3.2,5.2 6,10" },
    { 'S', 6.0f, "5.8,2 4.8,0.6 3,0 1.2,0.7 0.4,2.4 1.2,4.2 3,5 4.8,5.8 5.7,7.6 4.8,9.3 3,10 1.2,9.4 0.2,8" },
    { 'T', 6.0f, "0,0 6,0;3,0 3,10" },
    { 'U', 6.0f, "0,0 0,7.5 0.8,9.3 3,10 5.2,9.3 6,7.5 6,0" },
    { 'V', 6.0f, "0,0 3,10 6,0" },
    { 'W', 7.4f, "0,0 1.9,10 3.7,3.6 5.5,10 7.4,0" },
    { 'X', 6.0f, "0,0 6,10;6,0 0,10" },
    { 'Y', 6.0f, "0,0 3,5.2 6,0;3,5.2 3,10" },
    { 'Z', 6.0f, "0,0 6,0 0,10 6,10" },
    { '0', 5.6f, "0.5,2.5 1.4,0.7 2.8,0 4.2,0.7 5.1,2.5 5.1,7.5 4.2,9.3 2.8,10 1.4,9.3 0.5,7.5 0.5,2.5;1.6,7.8 4,2.2" },
    { '1', 4.4f, "0.6,2.6 2.6,0 2.6,10;0.6,10 4.4,10" },
    { '2', 5.8f, "0.4,2.2 1.2,0.6 3,0 4.8,0.6 5.6,2.2 5,4.2 0,10 5.8,10" },
    { '3', 5.8f, "0.4,1.8 1.5,0.4 3,0 4.6,0.6 5.4,2.2 4.6,4 2.6,4.8;2.6,4.8 4.8,5.6 5.8,7.4 5,9.2 3,10 1.4,9.6 0.2,8.2" },
    { '4', 6.0f, "4.4,10 4.4,0 0,6.8 6,6.8" },
    { '5', 5.8f, "5.6,0 0.8,0 0.4,4.6 2.2,4 3.8,4.2 5.4,5.4 5.8,7.4 4.8,9.3 3,10 1.2,9.4 0.2,8" },
    { '6', 5.8f, "5.2,0.6 3.6,0 2,0.6 0.6,2.4 0.2,5.5 0.2,7.6 1,9.3 3,10 5,9.3 5.8,7.6 5.6,5.8 4.4,4.6 2.4,4.4 0.8,5.4" },
    { '7', 5.8f, "0,0 5.8,0 2.4,10" },
    { '8', 5.8f, "3,5 1.2,4.2 0.5,2.6 1.2,0.8 3,0 4.8,0.8 5.5,2.6 4.8,4.2 3,5 5,5.8 5.8,7.6 5,9.3 3,10 1,9.3 0.2,7.6 1,5.8 3,5" },
    { '9', 5.8f, "0.8,9.4 2.4,10 4,9.4 5.4,7.6 5.8,4.5 5.8,2.4 5,0.7 3,0 1,0.7 0.2,2.4 0.4,4.2 1.6,5.4 3.6,5.6 5.2,4.6" },
    { '.', 2.0f, "1,9.3 1,10" },
    { ',', 2.0f, "1,9 0.4,10.9" },
    { ':', 2.0f, "1,2.6 1,3.2;1,7.1 1,7.7" },
    { '/', 4.6f, "0,10.4 4.6,-0.4" },
    { '-', 4.6f, "0.2,5 4.4,5" },
    { '+', 6.0f, "3,2.4 3,7.6;0.4,5 5.6,5" },
    { 'x', 5.4f, "0.5,3.8 4.9,8.6;4.9,3.8 0.5,8.6" },
    { '%', 7.0f, "0.6,10 6.4,0;1.4,0.9 1.45,1.4;5.6,8.6 5.65,9.1" },
    { '!', 2.0f, "1,0 1,6.4;1,9.3 1,10" },
    { '?', 5.8f, "0.4,2 1,0.6 3,0 4.8,0.7 5.4,2.4 4.8,4 3,5 3,6.8;3,9.3 3,10" },
    { '\'', 2.0f, "1,0 1,3" },
    { '#', 6.4f, "1.8,1 1.2,9;4.8,1 4.2,9;0.4,3.6 6.2,3.6;0.2,6.8 6,6.8" },
    { '(', 3.4f, "3,0 1.2,3 1.2,7 3,10" },
    { ')', 3.4f, "0.4,0 2.2,3 2.2,7 0.4,10" },
    { '=', 6.0f, "0,3.6 6,3.6;0,6.6 6,6.6" },
    { '*', 6.0f, "3,2 3,8;0.4,3.2 5.6,6.8;5.6,3.2 0.4,6.8" },
    { '<', 5.0f, "5,1 0.5,5 5,9" },
    { '>', 5.0f, "0,1 4.5,5 0,9" },
    { '^', 6.0f, "0.4,6.4 3,1.6 5.6,6.4" },
    { ' ', 3.2f, "" },
};
#define NGLYPH ((int)(sizeof GD / sizeof GD[0]))
#define GAP_U 2.1f
#define STROKE_R 0.88f

typedef struct { int ix, iy, iw, ih; float u0, v0, u1, v1; } GRect;
typedef struct {
    int S;                     /* cap height in atlas pixels */
    int pad;
    PG_Image *img;
    SDL_Texture *tex;
    GRect g[NGLYPH];
} Atlas;
static Atlas atl[3];
static const int ATL_S[3] = { 22, 40, 84 };
static int glyph_of[256];

static int parse_strokes(const char *s, float (*pts)[2], int *brk, int max)
{
    int n = 0; const char *p = s;
    while (*p && n < max) {
        char *e;
        float x = strtof(p, &e); if (e == p) break; p = e;
        if (*p == ',') p++;
        float y = strtof(p, &e); p = e;
        pts[n][0] = x; pts[n][1] = y; brk[n] = 0;
        n++;
        if (*p == ' ') { p++; } else if (*p == ';') { p++; if (n < max) { /* next stroke starts */ } brk[n - 1] = 2; }
    }
    return n;
}

static void stamp(float *cov, int W, int H, float x0, float y0, float x1, float y1, float rad)
{
    int xa = (int)floorf(fminf(x0, x1) - rad - 1.5f), xb = (int)ceilf(fmaxf(x0, x1) + rad + 1.5f);
    int ya = (int)floorf(fminf(y0, y1) - rad - 1.5f), yb = (int)ceilf(fmaxf(y0, y1) + rad + 1.5f);
    if (xa < 0) xa = 0;
    if (ya < 0) ya = 0;
    if (xb > W - 1) xb = W - 1;
    if (yb > H - 1) yb = H - 1;
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    for (int y = ya; y <= yb; y++)
        for (int x = xa; x <= xb; x++) {
            float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0;
            float t = l2 > 1e-6f ? clampf((px * dx + py * dy) / l2, 0, 1) : 0;
            float ex = px - t * dx, ey = py - t * dy;
            float d = sqrtf(ex * ex + ey * ey);
            float c = clampf(rad + 0.5f - d, 0, 1);
            if (c > cov[y * W + x]) cov[y * W + x] = c;
        }
}

static void paint_atlas(Atlas *A, int S)
{
    float u = (float)S / 10.0f;                                   /* pixels per glyph unit */
    float rad = STROKE_R * u;
    float ol = S <= 24 ? 1.1f : S <= 44 ? 1.9f : 3.4f;            /* outline width in px */
    A->S = S;
    A->pad = (int)ceilf(rad + ol) + 2;
    int AW = 1024, x = 0, y = 0, rowh = 0;
    int cell_h = (int)ceilf(10.0f * u + 2.0f * (float)A->pad) + 4;
    /* first pass: size and place */
    for (int g = 0; g < NGLYPH; g++) {
        int w = (int)ceilf(GD[g].w * u + 2.0f * (float)A->pad) + 4;
        if (x + w > AW) { x = 0; y += rowh; rowh = 0; }
        A->g[g].ix = x; A->g[g].iy = y; A->g[g].iw = w; A->g[g].ih = cell_h;
        x += w; if (cell_h > rowh) rowh = cell_h;
    }
    int AH = y + rowh;
    A->img = pg_img_new(AW, AH, 0x00000000);
    if (!A->img) return;
    for (int g = 0; g < NGLYPH; g++) {
        const GRect *R = &A->g[g];
        float pts[48][2]; int brk[48];
        int n = parse_strokes(GD[g].st, pts, brk, 48);
        int cw = R->iw, ch = R->ih;
        float *lf = calloc((size_t)cw * (size_t)ch, sizeof(float)), *lo = calloc((size_t)cw * (size_t)ch, sizeof(float));
        if (!lf || !lo) { free(lf); free(lo); continue; }
        float lx = (float)A->pad + 2.0f, ly = (float)A->pad + 2.0f;
        for (int i = 0; i < n; i++) {
            float px = lx + pts[i][0] * u, py = ly + pts[i][1] * u;
            if (i + 1 < n && brk[i] != 2) {
                float qx = lx + pts[i + 1][0] * u, qy = ly + pts[i + 1][1] * u;
                stamp(lf, cw, ch, px, py, qx, qy, rad);
                stamp(lo, cw, ch, px, py, qx, qy, rad + ol);
            } else if (i == 0 || brk[i - 1] == 2) {              /* a single point stroke (dots) */
                stamp(lf, cw, ch, px, py, px + 0.01f, py, rad);
                stamp(lo, cw, ch, px, py, px + 0.01f, py, rad + ol);
            }
        }
        int bd = S <= 24 ? 1 : S <= 44 ? 2 : 3;                    /* bevel offset */
        for (int yy = 0; yy < ch; yy++)
            for (int xx = 0; xx < cw; xx++) {
                float f = lf[yy * cw + xx], o = lo[yy * cw + xx];
                if (o < 0.01f) continue;
                float ysh = clampf(((float)yy - ly) / (10.0f * u), 0, 1);
                float base = 255.0f - 62.0f * ysh;
                float f2 = (xx + bd < cw && yy + bd < ch) ? lf[(yy + bd) * cw + xx + bd] : 0;
                float f3 = (xx - bd >= 0 && yy - bd >= 0) ? lf[(yy - bd) * cw + xx - bd] : 0;
                float bev = (f - f2) * 38.0f - (f - f3) * 46.0f;      /* lit rim at the top left, dark at the bottom right */
                float lum = clampf(base + bev * f, 0, 255);
                /* the outline is a deep ink blue, the fill a grey ramp that vertex colours tint */
                float a = fmaxf(o, f);
                float fr = f / (a > 0.001f ? a : 1.0f);
                float rr = lerpf(16.0f, lum, fr), gg = lerpf(18.0f, lum, fr), bb = lerpf(44.0f, lum, fr);
                int px = R->ix + xx, py = R->iy + yy;
                A->img->px[py * AW + px] = PG_ARGB((int)(a * 255.0f + 0.5f), (int)rr, (int)gg, (int)bb);
            }
        free(lf); free(lo);
        A->g[g].u0 = (float)R->ix / (float)AW; A->g[g].v0 = (float)R->iy / (float)AH;
        A->g[g].u1 = (float)(R->ix + R->iw) / (float)AW; A->g[g].v1 = (float)(R->iy + R->ih) / (float)AH;
    }
}

/* ================================================================================================ lifecycle */
static SDL_Texture *flame_tex, *glow_tex;
static PG_Image *flame_img;
#define FL_W 128
#define FL_H 20
static int made;

int gx_init(void)
{
    memset(glyph_of, -1, sizeof glyph_of);
    for (int g = 0; g < NGLYPH; g++) glyph_of[(unsigned char)GD[g].ch] = g;
    for (int c = 'a'; c <= 'z'; c++) if (c != 'x') glyph_of[c] = glyph_of[c - 32];
    for (int i = 0; i < 3; i++) paint_atlas(&atl[i], ATL_S[i]);
    flame_img = pg_img_new(FL_W, FL_H, 0);
    clock_s = 0; made = 0;
    return 0;
}

void gx_shutdown(void)
{
    for (int i = 0; i < 3; i++) {
        if (atl[i].tex) SDL_DestroyTexture(atl[i].tex);
        if (atl[i].img) pg_img_free(atl[i].img);
        memset(&atl[i], 0, sizeof atl[i]);
    }
    if (flame_tex) SDL_DestroyTexture(flame_tex);
    if (glow_tex) SDL_DestroyTexture(glow_tex);
    if (flame_img) pg_img_free(flame_img);
    flame_tex = glow_tex = NULL; flame_img = NULL; made = 0;
}

static float vnoise(float x, float y)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    uint32_t h[4];
    for (int k = 0; k < 4; k++) {
        uint32_t a = (uint32_t)(xi + (k & 1)) * 374761393u + (uint32_t)(yi + (k >> 1)) * 668265263u;
        a = (a ^ (a >> 13)) * 1274126177u; a ^= a >> 16;
        h[k] = a;
    }
    float v0 = lerpf((float)(h[0] & 1023) / 1023.0f, (float)(h[1] & 1023) / 1023.0f, fx);
    float v1 = lerpf((float)(h[2] & 1023) / 1023.0f, (float)(h[3] & 1023) / 1023.0f, fx);
    return lerpf(v0, v1, fy);
}

static void paint_flame(float t)
{
    if (!flame_img) return;
    for (int x = 0; x < FL_W; x++) {
        float tongue = 0.55f + 0.45f * (0.6f * vnoise((float)x * 0.11f - t * 2.4f, 3.7f) + 0.4f * vnoise((float)x * 0.27f - t * 4.1f, 9.1f));
        for (int y = 0; y < FL_H; y++) {
            float yb = (float)(FL_H - 1 - y) / (float)(FL_H - 1);          /* 0 at the bottom, 1 at the top */
            float tur = vnoise((float)x * 0.16f - t * 3.2f, yb * 2.2f + t * 0.9f);
            float i = clampf((tongue * (0.85f + 0.3f * tur) - yb * 0.92f) * 3.2f, 0, 1);
            float hot = clampf(i * 1.25f - 0.15f + 0.25f * (1.0f - yb), 0, 1);
            int r_ = (int)(255.0f * clampf(0.55f + hot * 0.9f, 0, 1)), g_ = (int)(255.0f * clampf(hot * 1.05f - 0.05f, 0, 1)), b_ = (int)(255.0f * clampf(hot * hot * 0.9f - 0.1f, 0, 1));
            int a_ = (int)(255.0f * clampf(i * 1.6f, 0, 1));
            flame_img->px[y * FL_W + x] = PG_ARGB(a_, r_, g_, b_);
        }
    }
    if (flame_tex) SDL_UpdateTexture(flame_tex, NULL, flame_img->px, FL_W * 4);
}

void gx_frame_begin(SDL_Renderer *r)
{
    clock_s += PG_DT;
    if (!made) {
        made = 1;
        for (int i = 0; i < 3; i++)
            if (atl[i].img) {
                atl[i].tex = pg_texture_from_image(r, atl[i].img, true);
                if (atl[i].tex) SDL_SetTextureBlendMode(atl[i].tex, SDL_BLENDMODE_BLEND);
            }
        flame_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, FL_W, FL_H);
        if (flame_tex) { SDL_SetTextureBlendMode(flame_tex, SDL_BLENDMODE_BLEND); SDL_SetTextureScaleMode(flame_tex, SDL_ScaleModeLinear); }
    }
    paint_flame(clock_s);
}

/* ================================================================================================ geometry primitives */
static void blend(SDL_Renderer *r, int additive) { SDL_SetRenderDrawBlendMode(r, additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND); }
static void geo(SDL_Renderer *r, const SDL_Vertex *v, int nv, const int *idx, int ni) { SDL_RenderGeometry(r, NULL, v, nv, idx, ni); }

void gx_quad(SDL_Renderer *r, const float *xy, PG_Color c0, PG_Color c1, PG_Color c2, PG_Color c3)
{
    SDL_Vertex v[4] = { { { xy[0], xy[1] }, sc(c0), { 0, 0 } }, { { xy[2], xy[3] }, sc(c1), { 0, 0 } }, { { xy[4], xy[5] }, sc(c2), { 0, 0 } }, { { xy[6], xy[7] }, sc(c3), { 0, 0 } } };
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    blend(r, 0);
    geo(r, v, 4, idx, 6);
}
void gx_rect_grad(SDL_Renderer *r, float x, float y, float w, float h, PG_Color top, PG_Color bot)
{
    float xy[8] = { x, y, x + w, y, x + w, y + h, x, y + h };
    gx_quad(r, xy, top, top, bot, bot);
}
void gx_rect_gradh(SDL_Renderer *r, float x, float y, float w, float h, PG_Color left, PG_Color right)
{
    float xy[8] = { x, y, x + w, y, x + w, y + h, x, y + h };
    gx_quad(r, xy, left, right, right, left);
}
void gx_rect(SDL_Renderer *r, float x, float y, float w, float h, PG_Color c) { gx_rect_grad(r, x, y, w, h, c, c); }
void gx_slab(SDL_Renderer *r, float x, float y, float w, float h, float slant, PG_Color top, PG_Color bot)
{
    float xy[8] = { x + slant, y, x + w + slant, y, x + w, y + h, x, y + h };
    gx_quad(r, xy, top, top, bot, bot);
}
void gx_poly(SDL_Renderer *r, const float *xy, int n, PG_Color c)
{
    SDL_Vertex v[40]; int idx[38 * 3];
    if (n < 3 || n > 40) return;
    for (int i = 0; i < n; i++) { v[i].position.x = xy[i * 2]; v[i].position.y = xy[i * 2 + 1]; v[i].color = sc(c); v[i].tex_coord.x = v[i].tex_coord.y = 0; }
    for (int i = 0; i < n - 2; i++) { idx[i * 3] = 0; idx[i * 3 + 1] = i + 1; idx[i * 3 + 2] = i + 2; }
    blend(r, 0);
    geo(r, v, n, idx, (n - 2) * 3);
}
void gx_line(SDL_Renderer *r, float x0, float y0, float x1, float y1, float thick, PG_Color c)
{
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
    if (l < 1e-4f) return;
    float nx = -dy / l * thick * 0.5f, ny = dx / l * thick * 0.5f;
    float xy[8] = { x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny };
    gx_quad(r, xy, c, c, c, c);
}
void gx_slab_edge(SDL_Renderer *r, float x, float y, float w, float h, float slant, float thick, PG_Color c)
{
    gx_line(r, x + slant, y, x + w + slant, y, thick, c);
    gx_line(r, x + w + slant, y, x + w, y + h, thick, c);
    gx_line(r, x + w, y + h, x, y + h, thick, c);
    gx_line(r, x, y + h, x + slant, y, thick, c);
}
void gx_circle(SDL_Renderer *r, float cx, float cy, float rad, PG_Color centre, PG_Color edge)
{
    enum { N = 28 };
    SDL_Vertex v[N + 2]; int idx[N * 3];
    v[0].position.x = cx; v[0].position.y = cy; v[0].color = sc(centre); v[0].tex_coord.x = v[0].tex_coord.y = 0;
    for (int i = 0; i <= N; i++) {
        float a = (float)i / (float)N * PG_TAU;
        v[i + 1].position.x = cx + cosf(a) * rad; v[i + 1].position.y = cy + sinf(a) * rad; v[i + 1].color = sc(edge); v[i + 1].tex_coord.x = v[i + 1].tex_coord.y = 0;
    }
    for (int i = 0; i < N; i++) { idx[i * 3] = 0; idx[i * 3 + 1] = i + 1; idx[i * 3 + 2] = i + 2; }
    blend(r, 0);
    geo(r, v, N + 2, idx, N * 3);
}
void gx_ring(SDL_Renderer *r, float cx, float cy, float rad, float thick, PG_Color c)
{
    enum { N = 32 };
    SDL_Vertex v[(N + 1) * 2]; int idx[N * 6];
    for (int i = 0; i <= N; i++) {
        float a = (float)i / (float)N * PG_TAU, co = cosf(a), si = sinf(a);
        v[i * 2].position.x = cx + co * (rad + thick * 0.5f); v[i * 2].position.y = cy + si * (rad + thick * 0.5f);
        v[i * 2 + 1].position.x = cx + co * (rad - thick * 0.5f); v[i * 2 + 1].position.y = cy + si * (rad - thick * 0.5f);
        v[i * 2].color = v[i * 2 + 1].color = sc(c); v[i * 2].tex_coord.x = v[i * 2].tex_coord.y = v[i * 2 + 1].tex_coord.x = v[i * 2 + 1].tex_coord.y = 0;
    }
    for (int i = 0; i < N; i++) {
        int a = i * 2, b = i * 2 + 1, c2 = i * 2 + 2, d = i * 2 + 3;
        idx[i * 6] = a; idx[i * 6 + 1] = b; idx[i * 6 + 2] = c2; idx[i * 6 + 3] = b; idx[i * 6 + 4] = d; idx[i * 6 + 5] = c2;
    }
    blend(r, 0);
    geo(r, v, (N + 1) * 2, idx, N * 6);
}
void gx_glow(SDL_Renderer *r, float cx, float cy, float rad, PG_Color c) { pg_glow(r, cx, cy, rad, c); }
void gx_add_rect(SDL_Renderer *r, float x, float y, float w, float h, PG_Color a, PG_Color b)
{
    SDL_Vertex v[4] = { { { x, y }, sc(a), { 0, 0 } }, { { x + w, y }, sc(b), { 0, 0 } }, { { x + w, y + h }, sc(b), { 0, 0 } }, { { x, y + h }, sc(a), { 0, 0 } } };
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    blend(r, 1);
    geo(r, v, 4, idx, 6);
    blend(r, 0);
}
void gx_star(SDL_Renderer *r, float cx, float cy, float rad, PG_Color c)
{
    float xy[20];
    for (int i = 0; i < 10; i++) {
        float a = -PG_PI * 0.5f + (float)i * PG_PI / 5.0f, rr = (i & 1) ? rad * 0.42f : rad;
        xy[i * 2] = cx + cosf(a) * rr; xy[i * 2 + 1] = cy + sinf(a) * rr;
    }
    /* a concave polygon: draw as five triangles from the centre */
    SDL_Vertex v[11]; int idx[30];
    v[0].position.x = cx; v[0].position.y = cy; v[0].color = sc(mixc(c, GX_WHITE, 0.55f)); v[0].tex_coord.x = v[0].tex_coord.y = 0;
    for (int i = 0; i < 10; i++) { v[i + 1].position.x = xy[i * 2]; v[i + 1].position.y = xy[i * 2 + 1]; v[i + 1].color = sc(c); v[i + 1].tex_coord.x = v[i + 1].tex_coord.y = 0; }
    for (int i = 0; i < 10; i++) { idx[i * 3] = 0; idx[i * 3 + 1] = 1 + i; idx[i * 3 + 2] = 1 + (i + 1) % 10; }
    blend(r, 0);
    geo(r, v, 11, idx, 30);
}
void gx_diamond(SDL_Renderer *r, float cx, float cy, float rad, PG_Color fill, PG_Color edge)
{
    float o[8] = { cx, cy - rad, cx + rad, cy, cx, cy + rad, cx - rad, cy };
    gx_poly(r, o, 4, edge);
    float k = 0.78f;
    float in[8] = { cx, cy - rad * k, cx + rad * k, cy, cx, cy + rad * k, cx - rad * k, cy };
    gx_quad(r, in, mixc(fill, GX_WHITE, 0.35f), fill, mixc(fill, GX_INK, 0.35f), fill);
}

/* ================================================================================================ text */
static const Atlas *pick_atlas(float h) { return &atl[h <= 17.0f ? 0 : h <= 36.0f ? 1 : 2]; }

float gx_text_w(float h, const char *s)
{
    float u = h / 10.0f, w = 0;
    for (; *s; s++) {
        int g = glyph_of[(unsigned char)*s]; if (g < 0) g = glyph_of['?'];
        w += (GD[g].w + GAP_U) * u;
    }
    return w > 0 ? w - GAP_U * u : 0;
}

#define TXT_MAX 120
float gx_text(SDL_Renderer *r, float x, float y, float h, PG_Color top, PG_Color bot, int flags, const char *s)
{
    const Atlas *A = pick_atlas(h);
    float w = gx_text_w(h, s);
    if (!A->tex || h < 4.0f) return w;
    float u = h / 10.0f, k = h / (float)A->S;
    float x0 = (flags & GXT_CENTER) ? x - w * 0.5f : (flags & GXT_RIGHT) ? x - w : x;
    float shear = (flags & GXT_UPRIGHT) ? 0.0f : h * 0.20f;
    static SDL_Vertex vb[TXT_MAX * 4]; static int ib[TXT_MAX * 6];
    for (int pass = (flags & GXT_NOSHADOW) ? 1 : 0; pass < 2; pass++) {
        float ox = pass == 0 ? h * 0.07f : 0, oy = pass == 0 ? h * 0.09f : 0;
        SDL_Color ct = pass == 0 ? sc(GXA(0, 0, 10, (uint8_t)(top.a * 0.62f))) : sc(top), cb = pass == 0 ? sc(GXA(0, 0, 10, (uint8_t)(bot.a * 0.62f))) : sc(bot);
        int nv = 0, ni = 0; float cx = x0;
        for (const char *p = s; *p && nv + 4 <= TXT_MAX * 4; p++) {
            int g = glyph_of[(unsigned char)*p]; if (g < 0) g = glyph_of['?'];
            const GRect *R = &A->g[g];
            if (GD[g].st[0]) {
                float gx0 = cx - (float)(A->pad + 2) * k + ox, gy0 = y - (float)(A->pad + 2) * k + oy;
                float gw = (float)R->iw * k, gh = (float)R->ih * k;
                /* the shear pivots at the baseline: the top of the cell leans right */
                float sh_top = shear * (y + oy + h - gy0) / h, sh_bot = shear * (y + oy + h - (gy0 + gh)) / h;
                SDL_Vertex a = { { gx0 + sh_top, gy0 }, ct, { A->g[g].u0, A->g[g].v0 } };
                SDL_Vertex b = { { gx0 + gw + sh_top, gy0 }, ct, { A->g[g].u1, A->g[g].v0 } };
                SDL_Vertex c = { { gx0 + gw + sh_bot, gy0 + gh }, cb, { A->g[g].u1, A->g[g].v1 } };
                SDL_Vertex d = { { gx0 + sh_bot, gy0 + gh }, cb, { A->g[g].u0, A->g[g].v1 } };
                vb[nv] = a; vb[nv + 1] = b; vb[nv + 2] = c; vb[nv + 3] = d;
                ib[ni++] = nv; ib[ni++] = nv + 1; ib[ni++] = nv + 2; ib[ni++] = nv; ib[ni++] = nv + 2; ib[ni++] = nv + 3;
                nv += 4;
            }
            cx += (GD[g].w + GAP_U) * u;
        }
        if (nv) SDL_RenderGeometry(r, A->tex, vb, nv, ib, ni);
    }
    return w;
}

float gx_textf(SDL_Renderer *r, float x, float y, float h, PG_Color top, PG_Color bot, int flags, const char *fmt, ...)
{
    char buf[160];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    return gx_text(r, x, y, h, top, bot, flags, buf);
}

void gx_fmt_int(char *buf, int n, int v)
{
    char t[24]; int neg = v < 0; if (neg) v = -v;
    snprintf(t, sizeof t, "%d", v);
    int l = (int)strlen(t), o = 0;
    if (neg && o < n - 1) buf[o++] = '-';
    for (int i = 0; i < l && o < n - 1; i++) {
        buf[o++] = t[i];
        int rem = l - 1 - i;
        if (rem > 0 && rem % 3 == 0 && o < n - 1) buf[o++] = ',';
    }
    buf[o] = 0;
}
void gx_fmt_time(char *buf, int n, float t, int hundredths)
{
    if (t < 0) t = 0;
    int m = (int)(t / 60.0f); float s = t - (float)m * 60.0f;
    if (hundredths) snprintf(buf, (size_t)n, "%d:%05.2f", m, s);
    else snprintf(buf, (size_t)n, "%d:%02d", m, (int)s);
}

/* ================================================================================================ composite pieces */
void gx_dim(SDL_Renderer *r, float alpha) { gx_rect(r, 0, 0, PG_W, PG_H, GXA(4, 6, 20, (uint8_t)(255.0f * clampf(alpha, 0, 1)))); }

void gx_grid(SDL_Renderer *r, float alpha)
{
    SDL_Vertex v[(48 + 28) * 4]; int idx[(48 + 28) * 6]; int nv = 0, ni = 0;
    SDL_Color c = sc(GXA(120, 190, 255, (uint8_t)(255.0f * clampf(alpha, 0, 1))));
    float off = fmodf(clock_s * 4.0f, 24.0f);
    for (int i = 0; i < 48; i++) {
        float x = (float)i * 24.0f + off - 24.0f;
        SDL_Vertex q[4] = { { { x, 0 }, c, { 0, 0 } }, { { x + 1, 0 }, c, { 0, 0 } }, { { x + 1, PG_H }, c, { 0, 0 } }, { { x, PG_H }, c, { 0, 0 } } };
        for (int k = 0; k < 4; k++) v[nv + k] = q[k];
        idx[ni++] = nv; idx[ni++] = nv + 1; idx[ni++] = nv + 2; idx[ni++] = nv; idx[ni++] = nv + 2; idx[ni++] = nv + 3; nv += 4;
    }
    for (int i = 0; i < 28; i++) {
        float y = (float)i * 24.0f;
        SDL_Vertex q[4] = { { { 0, y }, c, { 0, 0 } }, { { PG_W, y }, c, { 0, 0 } }, { { PG_W, y + 1 }, c, { 0, 0 } }, { { 0, y + 1 }, c, { 0, 0 } } };
        for (int k = 0; k < 4; k++) v[nv + k] = q[k];
        idx[ni++] = nv; idx[ni++] = nv + 1; idx[ni++] = nv + 2; idx[ni++] = nv; idx[ni++] = nv + 2; idx[ni++] = nv + 3; nv += 4;
    }
    blend(r, 0);
    geo(r, v, nv, idx, ni);
}

void gx_panel(SDL_Renderer *r, float x, float y, float w, float h, float slant, float alpha)
{
    uint8_t a = (uint8_t)(255.0f * clampf(alpha, 0, 1));
    gx_slab(r, x, y, w, h, slant, GXA(34, 44, 112, (uint8_t)(a * 0.92f)), GXA(10, 12, 36, a));
    gx_slab(r, x, y, w, h * 0.42f, slant * 0.58f + slant * 0.0f, GXA(120, 160, 255, (uint8_t)(a * 0.20f)), GXA(120, 160, 255, 0));
    gx_slab_edge(r, x, y, w, h, slant, 2.0f, GXA(70, 214, 255, (uint8_t)(a * 0.85f)));
}

void gx_frame(SDL_Renderer *r, const char *title, const char *subtitle, float alpha)
{
    uint8_t a = (uint8_t)(255.0f * clampf(alpha, 0, 1));
    /* top band */
    gx_rect_grad(r, 0, 0, PG_W, 66, GXA(6, 8, 26, (uint8_t)(a * 0.94f)), GXA(18, 24, 64, (uint8_t)(a * 0.88f)));
    gx_add_rect(r, 0, 64, PG_W, 6, GXA(70, 214, 255, 0), GXA(70, 214, 255, 0));
    gx_rect(r, 0, 66, PG_W, 2, GXA(70, 214, 255, (uint8_t)(a * 0.9f)));
    gx_rect_gradh(r, 0, 68, PG_W, 4, GXA(255, 140, 40, (uint8_t)(a * 0.9f)), GXA(255, 140, 40, 0));
    /* the swoosh at the left: a slanted tab for the game mark and a long arc */
    gx_slab(r, 0, 0, 190, 66, 24, GXA(255, 150, 40, a), GXA(220, 60, 30, a));
    gx_slab(r, 190, 0, 10, 66, 24, GXA(255, 220, 90, a), GXA(255, 150, 40, a));
    gx_text(r, 18, 17, 26, GXC(255, 255, 255), GXC(255, 230, 190), 0, "BOOST");
    gx_text(r, 18 + 0, 44, 11, GXC(255, 255, 255), GXC(255, 220, 160), GXT_NOSHADOW, "RIVALS");
    for (int i = 0; i < 40; i++) {
        float a0 = PG_PI * (1.50f + 0.46f * (float)i / 40.0f), a1 = PG_PI * (1.50f + 0.46f * (float)(i + 1) / 40.0f);
        float cx = 380.0f, cy = 520.0f, rr = 560.0f;
        gx_line(r, cx + cosf(a0) * rr, cy + sinf(a0) * rr, cx + cosf(a1) * rr, cy + sinf(a1) * rr, 3.0f, GXA(70, 150, 255, (uint8_t)(a * 0.55f)));
    }
    if (title && title[0]) {
        float h = 34.0f, w = gx_text_w(h, title);
        float maxw = 640.0f;
        if (w > maxw) { h = h * maxw / w; }
        gx_text(r, PG_W - 34.0f, 16.0f + (34.0f - h) * 0.5f, h, GXC(255, 255, 255), GXC(150, 190, 255), GXT_RIGHT, title);
    }
    if (subtitle && subtitle[0]) gx_text(r, PG_W - 34.0f, 76.0f, 14.0f, GX_CYAN, GXC(110, 170, 255), GXT_RIGHT, subtitle);
    /* bottom prompt band */
    gx_rect_grad(r, 0, 470, PG_W, 70, GXA(14, 18, 52, (uint8_t)(a * 0.9f)), GXA(4, 5, 18, (uint8_t)(a * 0.97f)));
    gx_rect(r, 0, 468, PG_W, 2, GXA(70, 214, 255, (uint8_t)(a * 0.9f)));
    gx_rect_gradh(r, 0, 464, PG_W, 4, GXA(255, 140, 40, 0), GXA(255, 140, 40, (uint8_t)(a * 0.7f)));
}

float gx_button(SDL_Renderer *r, int which, float cx, float cy, float size)
{
    float k = size / 28.0f;
    switch (which) {
    case GXB_A: case GXB_B: case GXB_X: case GXB_Y: {
        static const PG_Color col[4] = { { 60, 200, 100, 255 }, { 232, 70, 70, 255 }, { 70, 130, 240, 255 }, { 240, 200, 60, 255 } };
        static const char *lt[4] = { "A", "B", "X", "Y" };
        PG_Color c = col[which];
        gx_circle(r, cx, cy, 14.0f * k + 2.0f, GXA(0, 0, 0, 120), GXA(0, 0, 0, 120));
        gx_circle(r, cx, cy, 13.0f * k, mixc(c, GX_WHITE, 0.35f), mixc(c, GX_INK, 0.25f));
        gx_text(r, cx - 4.4f * k, cy - 6.0f * k, 12.0f * k, GX_WHITE, GXC(230, 240, 255), GXT_NOSHADOW | GXT_UPRIGHT, lt[which]);
        return 28.0f * k;
    }
    case GXB_LT: case GXB_RT: case GXB_LB: case GXB_RB: {
        const char *t = which == GXB_LT ? "LT" : which == GXB_RT ? "RT" : which == GXB_LB ? "LB" : "RB";
        int trig = which == GXB_LT || which == GXB_RT;
        float w = 38.0f * k, h = (trig ? 24.0f : 18.0f) * k;
        gx_slab(r, cx - w * 0.5f - 1, cy - h * 0.5f - 1, w + 2, h + 2, 0, GXA(0, 0, 0, 130), GXA(0, 0, 0, 130));
        gx_slab(r, cx - w * 0.5f, cy - h * 0.5f, w, h, 0, GXC(210, 220, 245), GXC(110, 120, 160));
        gx_text(r, cx, cy - 5.2f * k, 10.4f * k, GXC(20, 26, 60), GXC(20, 26, 60), GXT_CENTER | GXT_NOSHADOW | GXT_UPRIGHT, t);
        return w;
    }
    case GXB_DPAD: {
        float a = 5.0f * k, l = 14.0f * k;
        gx_rect(r, cx - l - 1, cy - a - 1, 2 * l + 2, 2 * a + 2, GXA(0, 0, 0, 130)); gx_rect(r, cx - a - 1, cy - l - 1, 2 * a + 2, 2 * l + 2, GXA(0, 0, 0, 130));
        gx_rect_grad(r, cx - l, cy - a, 2 * l, 2 * a, GXC(210, 220, 245), GXC(130, 140, 180)); gx_rect_grad(r, cx - a, cy - l, 2 * a, 2 * l, GXC(210, 220, 245), GXC(130, 140, 180));
        return 30.0f * k;
    }
    case GXB_STICK:
        gx_circle(r, cx, cy, 14.0f * k, GXC(40, 46, 80), GXC(14, 16, 36));
        gx_ring(r, cx, cy, 13.0f * k, 2.0f, GXC(160, 176, 220));
        gx_circle(r, cx, cy, 8.0f * k, GXC(220, 228, 250), GXC(120, 130, 170));
        return 30.0f * k;
    case GXB_START: case GXB_BACK: {
        float w = 40.0f * k, h = 18.0f * k;
        gx_slab(r, cx - w * 0.5f - 1, cy - h * 0.5f - 1, w + 2, h + 2, 0, GXA(0, 0, 0, 130), GXA(0, 0, 0, 130));
        gx_slab(r, cx - w * 0.5f, cy - h * 0.5f, w, h, 0, GXC(210, 220, 245), GXC(120, 130, 170));
        gx_text(r, cx, cy - 4.0f * k, 8.0f * k, GXC(20, 26, 60), GXC(20, 26, 60), GXT_CENTER | GXT_NOSHADOW | GXT_UPRIGHT, which == GXB_START ? "START" : "BACK");
        return w;
    }
    }
    return 28.0f * k;
}

float gx_prompt(SDL_Renderer *r, float x, float cy, int which, const char *label)
{
    float w = gx_button(r, which, x + 16.0f, cy, 26.0f);
    float tw = gx_text(r, x + w + 10.0f, cy - 8.0f, 16.0f, GXC(220, 232, 255), GXC(150, 180, 255), 0, label);
    return x + w + 10.0f + tw + 26.0f;
}

void gx_check(SDL_Renderer *r, float cx, float cy, float size, PG_Color c)
{
    gx_line(r, cx - size * 0.5f, cy, cx - size * 0.12f, cy + size * 0.42f, size * 0.22f, c);
    gx_line(r, cx - size * 0.12f, cy + size * 0.42f, cx + size * 0.52f, cy - size * 0.42f, size * 0.22f, c);
}

void gx_lock(SDL_Renderer *r, float cx, float cy, float size, PG_Color c)
{
    float s = size;
    gx_ring(r, cx, cy - s * 0.18f, s * 0.26f, s * 0.12f, c);
    gx_rect_grad(r, cx - s * 0.36f, cy - s * 0.06f, s * 0.72f, s * 0.54f, mixc(c, GX_WHITE, 0.3f), mixc(c, GX_INK, 0.35f));
    gx_circle(r, cx, cy + s * 0.2f, s * 0.07f, GX_INK, GX_INK);
}

void gx_medal(SDL_Renderer *r, int level, float cx, float cy, float size, float shine)
{
    float R = size * 0.5f;
    if (level <= 0) {
        gx_circle(r, cx, cy, R, GXA(10, 14, 40, 200), GXA(26, 34, 80, 200));
        gx_ring(r, cx, cy, R * 0.92f, 2.5f, GXA(110, 130, 190, 160));
        gx_ring(r, cx, cy, R * 0.5f, 1.5f, GXA(110, 130, 190, 90));
        return;
    }
    PG_Color hi, mid, lo, rib;
    if (level == 1) { hi = GXC(246, 176, 112); mid = GXC(205, 120, 52); lo = GXC(120, 62, 28); }
    else if (level == 2) { hi = GXC(246, 250, 255); mid = GXC(186, 196, 214); lo = GXC(100, 110, 138); }
    else { hi = GXC(255, 246, 170); mid = GXC(255, 200, 40); lo = GXC(170, 100, 10); }
    rib = level == 3 ? GXC(220, 50, 70) : level == 2 ? GXC(60, 130, 235) : GXC(60, 170, 110);
    /* ribbon tails */
    float rw = R * 0.5f;
    float t1[8] = { cx - rw * 1.1f, cy + R * 0.4f, cx - rw * 0.1f, cy + R * 0.5f, cx - rw * 0.35f, cy + R * 1.45f, cx - rw * 0.95f, cy + R * 1.2f };
    float t2[8] = { cx + rw * 0.1f, cy + R * 0.5f, cx + rw * 1.1f, cy + R * 0.4f, cx + rw * 0.95f, cy + R * 1.2f, cx + rw * 0.35f, cy + R * 1.45f };
    gx_quad(r, t1, rib, rib, mixc(rib, GX_INK, 0.4f), mixc(rib, GX_INK, 0.4f));
    gx_quad(r, t2, rib, rib, mixc(rib, GX_INK, 0.4f), mixc(rib, GX_INK, 0.4f));
    if (shine > 0) gx_glow(r, cx, cy, R * (1.7f + 0.2f * sinf(clock_s * 3.0f)), GXA(mid.r, mid.g, mid.b, (uint8_t)(110.0f * clampf(shine, 0, 1))));
    gx_circle(r, cx, cy, R + 2.0f, GXA(0, 0, 0, 150), GXA(0, 0, 0, 150));
    gx_circle(r, cx, cy, R, hi, lo);
    gx_circle(r, cx, cy, R * 0.82f, mixc(mid, hi, 0.5f), mid);
    gx_ring(r, cx, cy, R * 0.86f, 2.0f, mixc(lo, mid, 0.4f));
    gx_circle(r, cx - R * 0.12f, cy - R * 0.14f, R * 0.52f, mixc(hi, GX_WHITE, 0.4f), mid);
    gx_star(r, cx, cy + R * 0.02f, R * 0.46f, mixc(lo, mid, 0.25f));
    if (shine > 0) {
        float sw = fmodf(clock_s * 0.7f, 1.6f) - 0.3f;
        if (sw > 0 && sw < 1) gx_add_rect(r, cx - R + sw * 2.0f * R, cy - R * 0.7f, R * 0.18f, R * 1.4f, GXA(255, 255, 255, 60), GXA(255, 255, 255, 0));
    }
}

void gx_pin(SDL_Renderer *r, float cx, float cy, float size, int number, int state, float pulse)
{
    PG_Color fill, edge = GX_INK;
    switch (state) {
    case 0: fill = GXC(70, 76, 110); break;
    case 1: fill = GXC(255, 150, 40); break;
    case 2: fill = GXC(80, 214, 120); break;
    default: fill = GXC(255, 214, 60); break;
    }
    if (state == 3) { gx_glow(r, cx, cy, size * (1.5f + 0.25f * pulse), GXA(255, 220, 90, 150)); gx_ring(r, cx, cy, size * (1.15f + 0.12f * pulse), 2.5f, GXA(255, 240, 160, 220)); }
    gx_circle(r, cx + 2.0f, cy + size * 0.95f, size * 0.55f, GXA(0, 0, 0, 90), GXA(0, 0, 0, 0));
    gx_diamond(r, cx, cy, size, fill, edge);
    char b[8]; snprintf(b, sizeof b, "%d", number);
    if (state == 0) gx_lock(r, cx, cy - 1.0f, size * 0.95f, GXC(210, 216, 240));
    else gx_text(r, cx, cy - size * 0.36f, size * 0.72f, GX_WHITE, GXC(255, 235, 200), GXT_CENTER | GXT_UPRIGHT, b);
}

void gx_bar_stat(SDL_Renderer *r, float x, float y, float w, float v, PG_Color c)
{
    const int N = 14; float cw = (w - (float)(N - 1) * 2.0f) / (float)N;
    for (int i = 0; i < N; i++) {
        int on = (float)(i + 1) / (float)N <= v + 0.001f;
        float cx = x + (float)i * (cw + 2.0f);
        gx_slab(r, cx, y, cw, 9.0f, 3.0f, on ? mixc(c, GX_WHITE, 0.45f) : GXA(40, 48, 100, 220), on ? c : GXA(18, 22, 56, 220));
    }
}

/* ================================================================================================ logo and flame bar */
void gx_logo(SDL_Renderer *r, float cx, float cy, float scale, float t)
{
    float hb = 108.0f * scale, hr = 58.0f * scale;
    float wb = gx_text_w(hb, "BOOST"), wr = gx_text_w(hr, "RIVALS");
    float xb = cx - wb * 0.5f, yb = cy - hb * 0.62f, xr = cx - wr * 0.5f + 70.0f * scale, yr = cy + hb * 0.5f;
    float pulse = 0.5f + 0.5f * sinf(t * 2.0f);
    gx_glow(r, cx, cy, 330.0f * scale, GXA(255, 110, 30, (uint8_t)(70 + 30 * pulse)));
    /* a slash of speed behind the lettering */
    gx_rect_gradh(r, cx - 330.0f * scale, cy + hb * 0.42f, 330.0f * scale, 4.0f * scale, GXA(70, 214, 255, 0), GXA(70, 214, 255, 200));
    gx_rect_gradh(r, cx, cy + hb * 0.42f, 330.0f * scale, 4.0f * scale, GXA(70, 214, 255, 200), GXA(70, 214, 255, 0));
    /* extrusion: the same text stepped down and to the right in darker and darker tones */
    for (int i = 12; i >= 1; i--) {
        float f = (float)i / 12.0f; float o = (float)i * 1.35f * scale;
        PG_Color c = mixc(GXC(150, 40, 20), GXC(40, 8, 30), f);
        gx_text(r, xb + o, yb + o * 0.9f, hb, c, c, GXT_NOSHADOW, "BOOST");
        PG_Color c2 = mixc(GXC(20, 90, 150), GXC(6, 16, 50), f);
        gx_text(r, xr + o * 0.6f, yr + o * 0.55f, hr, c2, c2, GXT_NOSHADOW, "RIVALS");
    }
    gx_text(r, xb, yb, hb, GXC(255, 250, 200), GXC(255, 86, 30), GXT_NOSHADOW, "BOOST");
    gx_text(r, xr, yr, hr, GXC(235, 250, 255), GXC(70, 190, 255), GXT_NOSHADOW, "RIVALS");
    /* a moving glint across the face */
    float gl = fmodf(t * 0.45f, 2.2f) - 0.6f;
    if (gl > 0 && gl < 1.0f) gx_add_rect(r, xb + gl * wb, yb, 22.0f * scale, hb, GXA(255, 255, 255, 70), GXA(255, 255, 255, 0));
}

void gx_flame_bar(SDL_Renderer *r, float x, float y, float w, float h, float frac, float heat)
{
    frac = clampf(frac, 0, 1);
    if (frac <= 0.002f || !flame_tex) return;
    float fw = w * frac;
    float lick = h * 0.55f;                              /* tongues rise above the bar body */
    float u1 = frac;
    SDL_Color c0 = sc(mixc(GXC(255, 255, 255), GXC(190, 230, 255), heat));
    SDL_Color c1 = sc(mixc(GXC(255, 255, 255), GXC(210, 240, 255), heat));
    SDL_Vertex v[4] = { { { x, y - lick }, c0, { 0, 0 } }, { { x + fw, y - lick }, c1, { u1, 0 } }, { { x + fw, y + h }, c1, { u1, 1 } }, { { x, y + h }, c0, { 0, 1 } } };
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    SDL_SetTextureBlendMode(flame_tex, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, flame_tex, v, 4, idx, 6);
    SDL_SetTextureBlendMode(flame_tex, SDL_BLENDMODE_ADD);
    SDL_Vertex a[4] = { { { x, y }, sc(GXA(255, 160, 60, 90)), { 0, 0.4f } }, { { x + fw, y }, sc(GXA(255, 160, 60, 90)), { u1, 0.4f } }, { { x + fw, y + h }, sc(GXA(255, 160, 60, 90)), { u1, 1 } }, { { x, y + h }, sc(GXA(255, 160, 60, 90)), { 0, 1 } } };
    SDL_RenderGeometry(r, flame_tex, a, 4, idx, 6);
    SDL_SetTextureBlendMode(flame_tex, SDL_BLENDMODE_BLEND);
}
