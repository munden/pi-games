#include "paint.h"
#include <math.h>

uint32_t p_ol = 0xFF2B2030u;

static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

void p_px(Img *im, int x, int y, uint32_t c, float a)
{
    if ((unsigned)x >= (unsigned)im->w || (unsigned)y >= (unsigned)im->h) return;
    a *= (float)(c >> 24) * (1.0f / 255.0f);
    if (a <= 0.004f) return;
    uint32_t *d = &im->px[y * im->w + x];
    uint32_t dv = *d, da = dv >> 24;
    if (da == 255) {
        if (a >= 0.996f) { *d = c | 0xFF000000u; return; }
        uint32_t ia = (uint32_t)(a * 256.0f), ib = 256 - ia;
        uint32_t r = (((dv >> 16) & 255) * ib + ((c >> 16) & 255) * ia) >> 8;
        uint32_t g = (((dv >> 8) & 255) * ib + ((c >> 8) & 255) * ia) >> 8;
        uint32_t b = ((dv & 255) * ib + (c & 255) * ia) >> 8;
        *d = 0xFF000000u | (r << 16) | (g << 8) | b;
    } else {
        float dA = (float)da * (1.0f / 255.0f), oa = a + dA * (1.0f - a);
        if (oa <= 0.0f) return;
        float kd = dA * (1.0f - a);
        float r = ((float)((c >> 16) & 255) * a + (float)((dv >> 16) & 255) * kd) / oa;
        float g = ((float)((c >> 8) & 255) * a + (float)((dv >> 8) & 255) * kd) / oa;
        float b = ((float)(c & 255) * a + (float)(dv & 255) * kd) / oa;
        *d = ((uint32_t)(oa * 255.0f + 0.5f) << 24) | ((uint32_t)(r + 0.5f) << 16) | ((uint32_t)(g + 0.5f) << 8) | (uint32_t)(b + 0.5f);
    }
}

void p_rect(Img *im, int x0, int y0, int x1, int y1, uint32_t c)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > im->w) x1 = im->w;
    if (y1 > im->h) y1 = im->h;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) p_px(im, x, y, c, 1.0f);
}

void p_vgrad(Img *im, int y0, int y1, uint32_t c0, uint32_t c1)
{
    if (y0 < 0) y0 = 0;
    if (y1 > im->h) y1 = im->h;
    for (int y = y0; y < y1; y++) {
        uint32_t c = pg_argb_lerp(c0, c1, (float)(y - y0) / (float)(y1 - y0 > 1 ? y1 - y0 - 1 : 1)) | 0xFF000000u;
        uint32_t *row = im->px + y * im->w;
        for (int x = 0; x < im->w; x++) row[x] = c;
    }
}

void p_ell(Img *im, float cx, float cy, float rx, float ry, float g, uint32_t c)
{
    rx += g; ry += g;
    if (rx <= 0 || ry <= 0) return;
    float m = rx < ry ? rx : ry;
    int x0 = (int)floorf(cx - rx - 1), x1 = (int)ceilf(cx + rx + 1), y0 = (int)floorf(cy - ry - 1), y1 = (int)ceilf(cy + ry + 1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > im->w - 1) x1 = im->w - 1;
    if (y1 > im->h - 1) y1 = im->h - 1;
    float irx = 1.0f / rx, iry = 1.0f / ry;
    for (int y = y0; y <= y1; y++) {
        float dy = ((float)y + 0.5f - cy) * iry;
        for (int x = x0; x <= x1; x++) {
            float dx = ((float)x + 0.5f - cx) * irx;
            float dd = dx * dx + dy * dy;
            if (dd > 1.0f + 3.0f / m + 1.0f / (m * m)) continue;
            float a = 0.5f - (sqrtf(dd) - 1.0f) * m;
            if (a > 0.0f) p_px(im, x, y, c, clamp01(a));
        }
    }
}

void p_rrect(Img *im, float cx, float cy, float w, float h, float r, float g, uint32_t c)
{
    float hw = w * 0.5f + g, hh = h * 0.5f + g, rad = r + g;
    if (rad > hw) rad = hw;
    if (rad > hh) rad = hh;
    int x0 = (int)floorf(cx - hw - 1), x1 = (int)ceilf(cx + hw + 1), y0 = (int)floorf(cy - hh - 1), y1 = (int)ceilf(cy + hh + 1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > im->w - 1) x1 = im->w - 1;
    if (y1 > im->h - 1) y1 = im->h - 1;
    for (int y = y0; y <= y1; y++) {
        float qy = fabsf((float)y + 0.5f - cy) - (hh - rad);
        for (int x = x0; x <= x1; x++) {
            float qx = fabsf((float)x + 0.5f - cx) - (hw - rad);
            float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
            float d = sqrtf(ox * ox + oy * oy) + (qx > qy ? (qx < 0 ? qx : 0) : (qy < 0 ? qy : 0)) - rad;
            float a = 0.5f - d;
            if (a > 0.0f) p_px(im, x, y, c, clamp01(a));
        }
    }
}

void p_poly(Img *im, const float *xy, int n, float g, uint32_t c)
{
    if (n < 3 || n > 12) return;
    float nx[12], ny[12], nc[12], area = 0;
    float minx = xy[0], maxx = xy[0], miny = xy[1], maxy = xy[1];
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        area += xy[2 * i] * xy[2 * j + 1] - xy[2 * j] * xy[2 * i + 1];
        if (xy[2 * i] < minx) minx = xy[2 * i];
        if (xy[2 * i] > maxx) maxx = xy[2 * i];
        if (xy[2 * i + 1] < miny) miny = xy[2 * i + 1];
        if (xy[2 * i + 1] > maxy) maxy = xy[2 * i + 1];
    }
    float sgn = area >= 0 ? 1.0f : -1.0f;
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float ex = xy[2 * j] - xy[2 * i], ey = xy[2 * j + 1] - xy[2 * i + 1];
        float l = sqrtf(ex * ex + ey * ey);
        if (l < 1e-5f) l = 1e-5f;
        nx[i] = -ey / l * sgn; ny[i] = ex / l * sgn;
        nc[i] = -(nx[i] * xy[2 * i] + ny[i] * xy[2 * i + 1]) + g + 0.5f;
    }
    int x0 = (int)floorf(minx - g - 1), x1 = (int)ceilf(maxx + g + 1), y0 = (int)floorf(miny - g - 1), y1 = (int)ceilf(maxy + g + 1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > im->w - 1) x1 = im->w - 1;
    if (y1 > im->h - 1) y1 = im->h - 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f, a = 1.0f;
            for (int i = 0; i < n; i++) {
                float d = nx[i] * px + ny[i] * py + nc[i];
                if (d < a) a = d;
                if (a <= 0.0f) break;
            }
            if (a > 0.0f) p_px(im, x, y, c, clamp01(a));
        }
}

void p_tri(Img *im, float x0, float y0, float x1, float y1, float x2, float y2, float g, uint32_t c)
{
    float v[6] = { x0, y0, x1, y1, x2, y2 };
    p_poly(im, v, 3, g, c);
}

void p_cap(Img *im, float x0, float y0, float x1, float y1, float thick, float g, uint32_t c)
{
    float r = thick * 0.5f + g, dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
    int ix0 = (int)floorf((x0 < x1 ? x0 : x1) - r - 1), ix1 = (int)ceilf((x0 > x1 ? x0 : x1) + r + 1);
    int iy0 = (int)floorf((y0 < y1 ? y0 : y1) - r - 1), iy1 = (int)ceilf((y0 > y1 ? y0 : y1) + r + 1);
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > im->w - 1) ix1 = im->w - 1;
    if (iy1 > im->h - 1) iy1 = im->h - 1;
    for (int y = iy0; y <= iy1; y++)
        for (int x = ix0; x <= ix1; x++) {
            float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0;
            float t = len2 > 0 ? clamp01((px * dx + py * dy) / len2) : 0;
            float ex = px - dx * t, ey = py - dy * t;
            float a = r + 0.5f - sqrtf(ex * ex + ey * ey);
            if (a > 0.0f) p_px(im, x, y, c, clamp01(a));
        }
}

void p_noise(Img *im, int x0, int y0, int x1, int y1, int amount, uint32_t seed)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > im->w) x1 = im->w;
    if (y1 > im->h) y1 = im->h;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            int n = (int)(hsh((uint32_t)x, (uint32_t)y, seed) & 255u) * 2 * amount / 255 - amount;
            uint32_t *p = &im->px[y * im->w + x];
            int r = (int)((*p >> 16) & 255) + n, g = (int)((*p >> 8) & 255) + n, b = (int)(*p & 255) + n;
            r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
            *p = (*p & 0xFF000000u) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
}

void p_ell_o(Img *im, float cx, float cy, float rx, float ry, uint32_t c) { p_ell(im, cx, cy, rx, ry, 1.15f, p_ol); p_ell(im, cx, cy, rx, ry, 0, c); }
void p_rrect_o(Img *im, float cx, float cy, float w, float h, float r, uint32_t c) { p_rrect(im, cx, cy, w, h, r, 1.15f, p_ol); p_rrect(im, cx, cy, w, h, r, 0, c); }
void p_poly_o(Img *im, const float *xy, int n, uint32_t c) { p_poly(im, xy, n, 1.15f, p_ol); p_poly(im, xy, n, 0, c); }
void p_cap_o(Img *im, float x0, float y0, float x1, float y1, float t, uint32_t c) { p_cap(im, x0, y0, x1, y1, t, 1.15f, p_ol); p_cap(im, x0, y0, x1, y1, t, 0, c); }
void p_tri_o(Img *im, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c) { p_tri(im, x0, y0, x1, y1, x2, y2, 1.15f, p_ol); p_tri(im, x0, y0, x1, y1, x2, y2, 0, c); }
