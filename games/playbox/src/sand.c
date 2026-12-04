/* sand.c - falling-sand automaton (adapted from the Sand Pour rules: every grain only moves to a lower
 * row, 16x16 chunks sleep when nothing changed, the lit texture is refreshed per changed chunk). */
#include "sand.h"
#include "pg.h"

#include <math.h>
#include <string.h>

#define SH 10
#define PW (1 << SH)
#define PH 256
#define CHK 16
#define CW (PW / CHK)
#define CHN (PH / CHK)
#define FLOOR_ROW (SD_H + 1)       /* array row of the floor wall */
#define FALL_MAX 3
#define ACT_HOLD 4
#define N_SAND (SD_HUES * 4)
#define ID_RAMP 161
#define ID_WALL 255
#define ID_STATIC 160
#define ID_FIXED 162

static uint8_t g[PW * PH], v[PW * PH];
static uint32_t px[SD_W * SD_H];
static uint8_t act[CW * CHN], dirty[CW * CHN];
static uint32_t rng = 0x2545F491u, tick;
static int n_sand;
static uint32_t lut[N_SAND + 1][4];
static SDL_Texture *tex;

static inline uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

static inline void mark(int x, int y)
{
    int cx = x >> 4, cy = y >> 4;
    act[cy * CW + cx] = ACT_HOLD; dirty[cy * CW + cx] = 1;
    int lx = x & 15, ly = y & 15;
    if (lx == 0 || lx == 15 || ly == 0 || ly == 15)
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                int nx = cx + dx, ny = cy + dy;
                if (nx < 0 || nx >= CW || ny < 0 || ny >= CHN) continue;
                act[ny * CW + nx] = ACT_HOLD; dirty[ny * CW + nx] = 1;
            }
}

static void build_lut(void)
{
    /* deep, saturated hues (workshop palette), 4 shades each, [0 dark,1 normal,2 lit,3 moving] */
    static const uint32_t base[SD_HUES] = { 0xE8721C, 0x14B8A6, 0xD8284E, 0xF0B400, 0x8248E8, 0x2F86F0 };
    static const float vm[4] = { 0.82f, 0.94f, 1.04f, 1.12f };
    for (int h = 0; h < SD_HUES; h++)
        for (int s = 0; s < 4; s++) {
            float r0 = (float)((base[h] >> 16) & 255), g0 = (float)((base[h] >> 8) & 255), b0 = (float)(base[h] & 255);
            for (int k = 0; k < 4; k++) {
                static const float sm[4] = { 0.62f, 1.0f, 1.25f, 1.12f };
                float m = vm[s] * sm[k], mix = (k == 2) ? 0.22f : (k == 3) ? 0.10f : 0.0f;
                float r = r0 * m, gg = g0 * m, b = b0 * m;
                if (k == 0) b = b * 1.1f + 8.0f;
                r += (255 - r) * mix; gg += (255 - gg) * mix; b += (255 - b) * mix;
                lut[1 + h * 4 + s][k] = PG_ARGB(255, r > 255 ? 255 : (uint32_t)r, gg > 255 ? 255 : (uint32_t)gg, b > 255 ? 255 : (uint32_t)b);
            }
        }
}

void sand_clear(void)
{
    memset(g, 0, sizeof g); memset(v, 0, sizeof v);
    for (int y = 0; y < PH; y++)
        for (int x = 0; x < PW; x++)
            if (y == 0 || y >= FLOOR_ROW || x == 0 || x > SD_W) g[(y << SH) + x] = ID_WALL;
    memset(act, 0, sizeof act); memset(dirty, 1, sizeof dirty);
    n_sand = 0;
}

void sand_init(SDL_Renderer *r, uint32_t seed)
{
    rng = seed ? seed : 0x2545F491u;
    build_lut();
    sand_clear();
    tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SD_W, SD_H);
    if (!tex) pg_fatal("sand texture: %s", SDL_GetError());
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(tex, SDL_ScaleModeNearest);
    memset(px, 0, sizeof px);
    SDL_UpdateTexture(tex, NULL, px, SD_W * 4);
}

void sand_shutdown(void) { if (tex) SDL_DestroyTexture(tex); tex = NULL; }
int sand_count(void) { return n_sand; }

int sand_pour(float x0, float y0, float x1, float y1, int hue, int n)
{
    int made = 0;
    hue = ((hue % SD_HUES) + SD_HUES) % SD_HUES;
    for (int k = 0; k < n; k++) {
        float t = ((float)k + (float)(rnd() & 255) * (1.0f / 256.0f)) / (float)n;
        int cx = (int)(x0 + (x1 - x0) * t) + (int)(rnd() % 5u) - 2;
        int cy = (int)(y0 + (y1 - y0) * t) + (int)(rnd() % 3u);
        cx = cx < 0 ? 0 : cx >= SD_W ? SD_W - 1 : cx;
        cy = cy < 0 ? 0 : cy >= SD_H - 1 ? SD_H - 2 : cy;
        int id = 1 + hue * 4 + (int)(rnd() & 3u);
        for (int up = 0; up < 9 && cy - up >= 0; up++) {       /* buried finger: pour just above the surface */
            int i = ((cy - up + 1) << SH) + cx + 1;
            if (g[i]) continue;
            g[i] = (uint8_t)id; v[i] = 0; n_sand++; mark(cx + 1, cy - up + 1); made++;
            break;
        }
    }
    return made;
}

/* ------------------------------------------------------------ shapes, erasing */
static void cell_world(int c, int r, float *wx, float *wy)
{
    *wx = ((float)c + 0.5f) * SD_CELL;
    *wy = SD_TOP - ((float)r + 0.5f) * SD_CELL;
}

void sand_stamp_box(float wx, float wy, float hx, float hy, float angle, int on)
{
    float R = sqrtf(hx * hx + hy * hy) + SD_CELL, ca = cosf(angle), sa = sinf(angle);
    int c0 = (int)floorf((wx - R) / SD_CELL), c1 = (int)floorf((wx + R) / SD_CELL);
    int r0 = (int)floorf((SD_TOP - wy - R) / SD_CELL), r1 = (int)floorf((SD_TOP - wy + R) / SD_CELL);
    if (c0 < 0) c0 = 0;
    if (c1 >= SD_W) c1 = SD_W - 1;
    if (r0 < 0) r0 = 0;
    if (r1 >= SD_H) r1 = SD_H - 1;
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++) {
            float cx, cy; cell_world(c, r, &cx, &cy);
            float dx = cx - wx, dy = cy - wy;
            float lx = dx * ca + dy * sa, ly = -dx * sa + dy * ca;
            if (fabsf(lx) > hx || fabsf(ly) > hy) continue;
            int i = ((r + 1) << SH) + c + 1;
            if (on) {
                if (g[i] && g[i] != ID_RAMP) { if (g[i] < ID_STATIC) n_sand--; else continue; }
                g[i] = on == 2 ? ID_FIXED : ID_RAMP; v[i] = 0; mark(c + 1, r + 1);
            } else if (g[i] == ID_RAMP) { g[i] = 0; mark(c + 1, r + 1); }
        }
}

void sand_stamp_circle(float wx, float wy, float rad, int on)
{
    int c0 = (int)floorf((wx - rad) / SD_CELL), c1 = (int)floorf((wx + rad) / SD_CELL);
    int r0 = (int)floorf((SD_TOP - wy - rad) / SD_CELL), r1 = (int)floorf((SD_TOP - wy + rad) / SD_CELL);
    if (c0 < 0) c0 = 0;
    if (c1 >= SD_W) c1 = SD_W - 1;
    if (r0 < 0) r0 = 0;
    if (r1 >= SD_H) r1 = SD_H - 1;
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++) {
            float cx, cy; cell_world(c, r, &cx, &cy);
            if ((cx - wx) * (cx - wx) + (cy - wy) * (cy - wy) > rad * rad) continue;
            int i = ((r + 1) << SH) + c + 1;
            if (on) {
                if (g[i] && g[i] != ID_RAMP) { if (g[i] < ID_STATIC) n_sand--; else continue; }
                g[i] = on == 2 ? ID_FIXED : ID_RAMP; v[i] = 0; mark(c + 1, r + 1);
            } else if (g[i] == ID_RAMP) { g[i] = 0; mark(c + 1, r + 1); }
        }
}

void sand_erase(float wx, float wy, float radius)
{
    int c0 = (int)floorf((wx - radius) / SD_CELL), c1 = (int)floorf((wx + radius) / SD_CELL);
    int r0 = (int)floorf((SD_TOP - wy - radius) / SD_CELL), r1 = (int)floorf((SD_TOP - wy + radius) / SD_CELL);
    if (c0 < 0) c0 = 0;
    if (c1 >= SD_W) c1 = SD_W - 1;
    if (r0 < 0) r0 = 0;
    if (r1 >= SD_H) r1 = SD_H - 1;
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++) {
            float cx, cy; cell_world(c, r, &cx, &cy);
            if ((cx - wx) * (cx - wx) + (cy - wy) * (cy - wy) > radius * radius) continue;
            int i = ((r + 1) << SH) + c + 1;
            if (g[i] && g[i] < ID_STATIC) { g[i] = 0; v[i] = 0; n_sand--; mark(c + 1, r + 1); }
        }
}

void sand_trim(int n)
{
    for (int k = 0; k < n; k++) {
        int x = 1 + (int)(rnd() % (uint32_t)SD_W);
        for (int y = 1; y <= SD_H; y++) {
            int i = (y << SH) + x;
            if (!g[i]) continue;
            if (g[i] < ID_STATIC) { g[i] = 0; v[i] = 0; n_sand--; mark(x, y); }
            break;
        }
    }
}

/* ------------------------------------------------------------------ rules */
static void row_segment(int y, int x0, int x1, int dir)
{
    const int step = dir ? -1 : 1;
    int x = dir ? x1 : x0;
    const int end = dir ? x0 - 1 : x1 + 1;
    for (; x != end; x += step) {
        const int i = (y << SH) + x;
        const uint8_t c = g[i];
        if (c == 0 || c >= ID_STATIC) continue;
        int sp = v[i] < FALL_MAX ? v[i] + 1 : FALL_MAX;
        int cur = i, moved = 0;
        const uint32_t r = rnd();
        const int d = (r & 1) ? 1 : -1;
        for (int n = 0; n < sp; n++) {
            if (g[cur + PW] == 0) cur += PW;
            else if (!g[cur + d] && !g[cur + PW + d]) cur += PW + d;
            else if (!g[cur - d] && !g[cur + PW - d]) cur += PW - d;
            else if (n == 0 && ((r >> 1) & 3) == 0 && !g[cur + d] && g[cur + PW + d] && !g[cur + 2 * d] && !g[cur + PW + 2 * d]) cur += PW + 2 * d;
            else break;
            moved++;
        }
        if (moved) { g[cur] = c; v[cur] = (uint8_t)sp; g[i] = 0; v[i] = 0; mark(x, y); mark(cur & (PW - 1), cur >> SH); }
        else v[i] = 0;
    }
}

void sand_step(void)
{
    tick++;
    const int dir = (int)(tick & 1u);
    { int c = (int)(tick % (uint32_t)(CW * CHN)); if (!act[c]) act[c] = 1; }   /* slow wake: nothing hangs forever */
    for (int cy = CHN - 1; cy >= 0; cy--) {
        const uint8_t *arow = &act[cy * CW];
        unsigned any = 0;
        for (int k = 0; k < CW; k++) any |= arow[k];
        if (!any) continue;
        int ylo = cy * CHK, yhi = ylo + CHK - 1;
        if (yhi > SD_H) yhi = SD_H;
        if (ylo < 1) ylo = 1;
        for (int y = yhi; y >= ylo; y--)
            for (int k = 0; k < CW; k++) {
                const int cx = dir ? CW - 1 - k : k;
                if (!arow[cx]) continue;
                int x0 = cx * CHK, x1 = x0 + CHK - 1;
                if (x0 < 1) x0 = 1;
                if (x1 > SD_W) x1 = SD_W;
                if (x0 <= x1) row_segment(y, x0, x1, dir);
            }
    }
    for (int c = 0; c < CW * CHN; c++) if (act[c]) act[c]--;
}

/* ---------------------------------------------------------------- drawing */
static inline uint32_t cell_px(int i)
{
    const uint8_t c = g[i];
    if (c == 0 || c >= ID_STATIC) return 0;
    return lut[c][v[i] ? 3 : 1 + (g[i - PW - 1] == 0) - (g[i + PW + 1] == 0)];
}

void sand_draw(SDL_Renderer *r, float dx, float dy)
{
    /* upload only what changed: per chunk row, the span of dirty chunks */
    for (int cy = 0; cy < CHN; cy++) {
        int cmin = CW, cmax = -1;
        for (int cx = 0; cx < CW; cx++) {
            if (!dirty[cy * CW + cx]) continue;
            dirty[cy * CW + cx] = 0;
            int x0 = cx * CHK, x1 = x0 + CHK - 1, y0 = cy * CHK, y1 = y0 + CHK - 1;
            if (x0 < 1) x0 = 1;
            if (x1 > SD_W) x1 = SD_W;
            if (y0 < 1) y0 = 1;
            if (y1 > SD_H) y1 = SD_H;
            if (y0 > y1 || x0 > x1) continue;
            for (int y = y0; y <= y1; y++) {
                uint32_t *out = &px[(y - 1) * SD_W];
                for (int x = x0; x <= x1; x++) out[x - 1] = cell_px((y << SH) + x);
            }
            if (cx < cmin) cmin = cx;
            if (cx > cmax) cmax = cx;
        }
        if (cmax < cmin) continue;
        int ya = cy * CHK - 1, yb = ya + CHK - 1, xa = cmin * CHK - 1, xb = cmax * CHK + CHK - 2;
        if (ya < 0) ya = 0;
        if (yb >= SD_H) yb = SD_H - 1;
        if (xa < 0) xa = 0;
        if (xb >= SD_W) xb = SD_W - 1;
        if (yb < ya || xb < xa) continue;
        SDL_Rect rc = { xa, ya, xb - xa + 1, yb - ya + 1 };
        SDL_UpdateTexture(tex, &rc, &px[ya * SD_W + xa], SD_W * 4);
    }
    /* draw only the cells that can be on screen */
    int c0 = (int)floorf(-dx / SD_CELL), c1 = (int)ceilf((PG_W - dx) / SD_CELL);
    int r0 = (int)floorf(-dy / SD_CELL), r1 = (int)ceilf((PG_H - dy) / SD_CELL);
    if (c0 < 0) c0 = 0;
    if (r0 < 0) r0 = 0;
    if (c1 > SD_W) c1 = SD_W;
    if (r1 > SD_H) r1 = SD_H;
    if (c1 <= c0 || r1 <= r0) return;
    SDL_Rect src = { c0, r0, c1 - c0, r1 - r0 };
    SDL_FRect d = { dx + (float)(c0 * SD_CELL), dy + (float)(r0 * SD_CELL), (float)((c1 - c0) * SD_CELL), (float)((r1 - r0) * SD_CELL) };
    SDL_RenderCopyF(r, tex, &src, &d);
}
