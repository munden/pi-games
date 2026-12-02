#include "paint.h"
#include <math.h>
#include <string.h>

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

/* ===================================================================== paths */
void path_begin(Path *p, float ox, float oy, float sx, float sy) { p->n = 0; p->ox = ox; p->oy = oy; p->sx = sx; p->sy = sy; }

void path_add(Path *p, float lx, float ly)
{
    if (p->n >= P_MAXP) return;
    p->x[p->n] = p->ox + lx * p->sx; p->y[p->n] = p->oy + ly * p->sy; p->n++;
}

void path_cr(Path *p, const float *c, int n, int closed, int sub)
{
    if (n < 2) return;
    int segs = closed ? n : n - 1;
    for (int i = 0; i < segs; i++) {
        int i0 = closed ? (i - 1 + n) % n : (i > 0 ? i - 1 : 0), i1 = i, i2 = (i + 1) % n;
        int i3 = closed ? (i + 2) % n : (i + 2 < n ? i + 2 : n - 1);
        for (int k = 0; k < sub; k++) {
            float t = (float)k / (float)sub, t2 = t * t, t3 = t2 * t, v[2];
            for (int a = 0; a < 2; a++) {
                float q0 = c[2 * i0 + a], q1 = c[2 * i1 + a], q2 = c[2 * i2 + a], q3 = c[2 * i3 + a];
                v[a] = 0.5f * (2 * q1 + (q2 - q0) * t + (2 * q0 - 5 * q1 + 4 * q2 - q3) * t2 + (3 * q1 - q0 - 3 * q2 + q3) * t3);
            }
            path_add(p, v[0], v[1]);
        }
    }
    if (!closed) path_add(p, c[2 * (n - 1)], c[2 * (n - 1) + 1]);
}

void path_ell(Path *p, float cx, float cy, float rx, float ry, int n)
{
    for (int i = 0; i < n; i++) { float a = PG_TAU * (float)i / (float)n; path_add(p, cx + cosf(a) * rx, cy + sinf(a) * ry); }
}

void path_bumpy(Path *p, float cx, float cy, float rx, float ry, int bumps, float amp, float phase, int n)
{
    for (int i = 0; i < n; i++) {
        float a = PG_TAU * (float)i / (float)n, k = 1.0f - amp + amp * fabsf(sinf(0.5f * (float)bumps * a + phase));
        path_add(p, cx + cosf(a) * rx * k, cy + sinf(a) * ry * k);
    }
}

void path_limb(Path *p, const float *q, const float *r, int np, int caps)
{
    float nx[8], ny[8], dx[8], dy[8];
    if (np < 2 || np > 6) return;
    for (int i = 0; i < np - 1; i++) {
        float ex = q[2 * i + 2] - q[2 * i], ey = q[2 * i + 3] - q[2 * i + 1], l = sqrtf(ex * ex + ey * ey);
        if (l < 1e-4f) { ex = 0; ey = 1; l = 1; }
        dx[i] = ex / l; dy[i] = ey / l;
    }
    for (int i = 0; i < np; i++) {      /* mitred joint normals */
        int a = i > 0 ? i - 1 : 0, b = i < np - 1 ? i : np - 2;
        float mx = -dy[a] - dy[b], my = dx[a] + dx[b], l = sqrtf(mx * mx + my * my);
        if (l < 1e-4f) { mx = -dy[b]; my = dx[b]; l = 1; }
        mx /= l; my /= l;
        float d = mx * -dy[b] + my * dx[b];
        if (d < 0.55f) d = 0.55f;
        nx[i] = mx / d; ny[i] = my / d;
    }
    for (int i = 0; i < np; i++) path_add(p, q[2 * i] + nx[i] * r[i], q[2 * i + 1] + ny[i] * r[i]);
    {   /* end */
        int e = np - 1; float tx = dx[np - 2], ty = dy[np - 2], px = -ty, py = tx;
        if (caps & 2) for (int k = 1; k < 4; k++) { float a = PG_PI * (float)k / 4.0f; path_add(p, q[2 * e] + r[e] * (px * cosf(a) + tx * sinf(a)), q[2 * e + 1] + r[e] * (py * cosf(a) + ty * sinf(a))); }
    }
    for (int i = np - 1; i >= 0; i--) path_add(p, q[2 * i] - nx[i] * r[i], q[2 * i + 1] - ny[i] * r[i]);
    if (caps & 1) {
        float tx = dx[0], ty = dy[0], px = -ty, py = tx;
        for (int k = 1; k < 4; k++) { float a = PG_PI * (float)k / 4.0f; path_add(p, q[0] - r[0] * (px * cosf(a) + tx * sinf(a)), q[1] - r[0] * (py * cosf(a) + ty * sinf(a))); }
    }
}

/* ===================================================================== shaders */
void shd_frame(Shd *s, float ox, float oy, float ax, float ay) { s->ox = ox; s->oy = oy; s->ax = ax; s->ay = ay; }

void shd_flat(Shd *s, uint32_t c, float lit)
{
    s->c1 = s->c2 = s->c3 = c; s->pat = PAT_SOLID; s->var = 0; s->per = 6; s->frac = 0.5f; s->lit = lit;
    s->ox = s->oy = 0; s->ax = 0; s->ay = 1;
}

void shd_pat(Shd *s, int pat, uint32_t c1, uint32_t c2, uint32_t c3, float per, float lit)
{
    shd_flat(s, c1, lit); s->pat = pat; s->c2 = c2; s->c3 = c3; s->per = per;
}

static inline uint32_t lerp8(uint32_t a, uint32_t b, float t)
{
    if (t <= 0.003f) return a;
    if (t >= 0.997f) return b;
    uint32_t it = (uint32_t)(t * 256.0f), ij = 256 - it;
    return 0xFF000000u | ((((a >> 16 & 255) * ij + (b >> 16 & 255) * it) >> 8) << 16) | ((((a >> 8 & 255) * ij + (b >> 8 & 255) * it) >> 8) << 8) | (((a & 255) * ij + (b & 255) * it) >> 8);
}

static inline float fract_(float x) { return x - floorf(x); }

/* stripes of c1 (share frac of the period) over c2, anti-aliased */
static uint32_t stripes(float u, float per, float frac, uint32_t c1, uint32_t c2)
{
    float ph = fract_(u / per) * per, w1 = per * frac, d;
    bool in1 = ph < w1;
    d = in1 ? fminf(ph, w1 - ph) : fminf(ph - w1, per - ph);
    float a = clamp01(0.5f - d);
    return lerp8(in1 ? c1 : c2, in1 ? c2 : c1, a);
}

static uint32_t pat_eval(const Shd *s, float u, float v, float px, float py)
{
    float per = s->per;
    switch (s->pat) {
    case PAT_HSTRIPE: return stripes(u, per, s->frac, s->c1, s->c2);
    case PAT_VSTRIPE: return stripes(v, per, s->frac, s->c1, s->c2);
    case PAT_DIAG: return stripes((u + v) * 0.7071f, per, s->frac, s->c1, s->c2);
    case PAT_WAVES: return stripes(u + sinf(v * (6.2832f / (per * 2.4f))) * per * 0.3f, per, s->frac, s->c1, s->c2);
    case PAT_ZIGZAG: { float t = fabsf(fract_(v / (per * 1.7f)) * 2.0f - 1.0f); return stripes(u + (t - 0.5f) * per * 1.1f, per, s->frac, s->c1, s->c2); }
    case PAT_DOTS: {
        float row = floorf(u / per), off = ((int)row & 1) ? per * 0.5f : 0.0f;
        float cx = (floorf((v + off) / per) + 0.5f) * per - off, cy = (row + 0.5f) * per;
        float r = sqrtf((v - cx) * (v - cx) + (u - cy) * (u - cy));
        return lerp8(s->c1, s->c2, clamp01(0.5f - (r - per * 0.3f)));
    }
    case PAT_CHECK: {
        float fu = fract_(u / per) * per, fv = fract_(v / per) * per;
        int par = ((int)floorf(u / per) + (int)floorf(v / per)) & 1;
        float d = fminf(fminf(fu, per - fu), fminf(fv, per - fv));
        return lerp8(par ? s->c2 : s->c1, par ? s->c1 : s->c2, clamp01(0.5f - d));
    }
    case PAT_PLAID: {
        uint32_t c = s->c1;
        float fu = fract_(u / (per * 2.0f)), fv = fract_(v / (per * 2.0f));
        float a = ((fu < 0.3f) ? 0.55f : 0.0f) + ((fv < 0.3f) ? 0.55f : 0.0f);
        c = lerp8(c, s->c2, a > 1 ? 1 : a);
        if (fabsf(fu - 0.62f) < 0.04f || fabsf(fv - 0.62f) < 0.04f) c = lerp8(c, s->c3, 0.85f);
        return c;
    }
    case PAT_FLORAL: {
        float cell = per * 1.7f, row = floorf(u / cell), off = ((int)row & 1) ? cell * 0.5f : 0.0f;
        float cx = (floorf((v + off) / cell) + 0.5f) * cell - off, cy = (row + 0.5f) * cell;
        float dx = v - cx, dy = u - cy, r = sqrtf(dx * dx + dy * dy), R = per * 0.62f;
        float rr_ = R * (0.58f + 0.42f * cosf(5.0f * atan2f(dy, dx)));
        uint32_t c = lerp8(s->c1, s->c2, clamp01(0.5f - (r - rr_)));
        return lerp8(c, s->c3, clamp01(0.5f - (r - R * 0.28f)));
    }
    case PAT_STARS: {
        float cell = per * 1.5f, row = floorf(u / cell), off = ((int)row & 1) ? cell * 0.5f : 0.0f;
        float cx = (floorf((v + off) / cell) + 0.5f) * cell - off, cy = (row + 0.5f) * cell;
        float dx = v - cx, dy = u - cy, r = sqrtf(dx * dx + dy * dy), R = per * 0.62f;
        float rr_ = R * (0.36f + 0.64f * powf(fabsf(cosf(2.5f * atan2f(dy, dx))), 1.4f));
        return lerp8(s->c1, s->c2, clamp01(0.5f - (r - rr_)));
    }
    case PAT_BLOCK: {
        float h = s->y1 - s->y0 + 1e-3f, w = s->x1 - s->x0 + 1e-3f, d;
        switch (s->var & 3) {
        case 0: d = (py - (s->y0 + h * 0.52f)); break;
        case 1: d = (px - (s->x0 + w * 0.5f)); break;
        case 2: d = (py - (s->y0 + h * 0.30f)); break;
        default: d = ((px - s->x0) / w - (py - s->y0) / h) * 7.0f; break;
        }
        return lerp8(s->c1, s->c2, clamp01(0.5f + d));
    }
    case PAT_ARGYLE: {
        float fu = fract_(u / per), fv = fract_(v / per);
        int par = ((int)floorf(u / per) + (int)floorf(v / per)) & 1;
        float dd = fabsf(fu - 0.5f) + fabsf(fv - 0.5f);
        uint32_t c = (dd < 0.5f) == (par != 0) ? s->c2 : s->c1;
        if (fabsf(fu - fv) < 0.07f || fabsf(fu + fv - 1.0f) < 0.07f) c = lerp8(c, s->c3, 0.8f);
        return c;
    }
    case PAT_SWIRL: {
        float cx = (s->x0 + s->x1) * 0.5f, cy = (s->y0 + s->y1) * 0.5f, dx = px - cx, dy = py - cy;
        float t = sinf(atan2f(dy, dx) * 3.0f + sqrtf(dx * dx + dy * dy) * 0.42f + (float)s->var);
        return t < 0 ? lerp8(s->c1, s->c2, clamp01(0.5f + t * 2.5f + 0.8f)) : lerp8(s->c2, s->c3, clamp01(t * 2.0f));
    }
    default: return s->c1;
    }
}

static inline uint32_t shd_eval(const Shd *s, float px, float py, float ihw, float cx, float cy)
{
    uint32_t c;
    if (s->pat == PAT_SOLID) c = s->c1;
    else {
        float dx = px - s->ox, dy = py - s->oy;
        c = pat_eval(s, dx * s->ax + dy * s->ay, -dx * s->ay + dy * s->ax, px, py);
    }
    if (s->lit > 0.0f) {
        float t = 0.5f + ((px - cx) * 0.94f + (py - cy) * 0.34f) * ihw;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        float k = 1.0f + s->lit * (0.42f - t) * 2.0f;
        if (k >= 1.0f) c = lerp8(c, 0xFFFFFFFFu, (k - 1.0f) * 1.1f);
        else {
            uint32_t r = (uint32_t)((float)(c >> 16 & 255) * k), g = (uint32_t)((float)(c >> 8 & 255) * k), b = (uint32_t)((float)(c & 255) * k * 1.04f);
            if (b > 255) b = 255;
            c = 0xFF000000u | (r << 16) | (g << 8) | b;
        }
    }
    return c;
}

uint32_t p_olc(uint32_t c) { return mix(shade(c, 0.36f), p_ol, 0.5f); }

/* concave polygon fill, non-zero winding, 4 sub-scanlines with exact horizontal coverage */
#define SUBS 4
#define MAXROWS 256
#define MAXX 20
void p_fill(Img *im, const Path *p, Shd *s)
{
    static float cxs[MAXROWS * SUBS][MAXX];
    static int8_t cdr[MAXROWS * SUBS][MAXX];
    static uint8_t ccn[MAXROWS * SUBS];
    static float cov[2048];
    int n = p->n;
    if (n < 3) return;
    float minx = p->x[0], maxx = minx, miny = p->y[0], maxy = miny;
    for (int i = 1; i < n; i++) {
        if (p->x[i] < minx) minx = p->x[i];
        if (p->x[i] > maxx) maxx = p->x[i];
        if (p->y[i] < miny) miny = p->y[i];
        if (p->y[i] > maxy) maxy = p->y[i];
    }
    s->x0 = minx; s->x1 = maxx; s->y0 = miny; s->y1 = maxy;
    int ix0 = (int)floorf(minx), ix1 = (int)ceilf(maxx), iy0 = (int)floorf(miny), iy1 = (int)ceilf(maxy);
    if (ix0 < 0) ix0 = 0;
    if (iy0 < 0) iy0 = 0;
    if (ix1 > im->w - 1) ix1 = im->w - 1;
    if (iy1 > im->h - 1) iy1 = im->h - 1;
    if (ix1 < ix0 || iy1 < iy0 || iy1 - iy0 + 1 > MAXROWS || ix1 - ix0 + 1 > 2040) return;
    int rows = iy1 - iy0 + 1;
    memset(ccn, 0, (size_t)(rows * SUBS));
    for (int i = 0; i < n; i++) {
        int j = i + 1 == n ? 0 : i + 1;
        float xa = p->x[i], ya = p->y[i], xb = p->x[j], yb = p->y[j];
        if (ya == yb) continue;
        int8_t dir = 1;
        if (ya > yb) { float t = xa; xa = xb; xb = t; t = ya; ya = yb; yb = t; dir = -1; }
        /* sub-scanline k samples at y = iy0 + (k + 0.5) / SUBS */
        int k0 = (int)ceilf((ya - (float)iy0) * SUBS - 0.5f), k1 = (int)ceilf((yb - (float)iy0) * SUBS - 0.5f) - 1;
        if (k0 < 0) k0 = 0;
        if (k1 > rows * SUBS - 1) k1 = rows * SUBS - 1;
        float slope = (xb - xa) / (yb - ya);
        for (int k = k0; k <= k1; k++) {
            float sy = (float)iy0 + ((float)k + 0.5f) * (1.0f / SUBS);
            if (ccn[k] < MAXX) { cxs[k][ccn[k]] = xa + (sy - ya) * slope; cdr[k][ccn[k]] = dir; ccn[k]++; }
        }
    }
    float hw = 0.5f * (0.94f * (maxx - minx) + 0.34f * (maxy - miny)) + 0.5f, ihw = 0.5f / hw, ccx = 0.5f * (minx + maxx), ccy = 0.5f * (miny + maxy);
    int w = ix1 - ix0 + 1;
    for (int y = 0; y < rows; y++) {
        memset(cov, 0, (size_t)w * sizeof(float));
        bool any = false;
        for (int ss = 0; ss < SUBS; ss++) {
            int k = y * SUBS + ss, cn = ccn[k];
            if (cn < 2) continue;
            float *xs = cxs[k]; int8_t *ds = cdr[k];
            for (int a = 1; a < cn; a++) {          /* insertion sort */
                float xv = xs[a]; int8_t dv = ds[a]; int b = a - 1;
                while (b >= 0 && xs[b] > xv) { xs[b + 1] = xs[b]; ds[b + 1] = ds[b]; b--; }
                xs[b + 1] = xv; ds[b + 1] = dv;
            }
            int wind = 0;
            for (int a = 0; a < cn - 1; a++) {
                wind += ds[a];
                if (!wind) continue;
                float xa = xs[a] - (float)ix0, xb = xs[a + 1] - (float)ix0;
                if (xa < 0) xa = 0;
                if (xb > (float)w) xb = (float)w;
                if (xb <= xa) continue;
                int ia = (int)xa, ib = (int)xb;
                any = true;
                if (ia == ib) cov[ia] += (xb - xa) * (1.0f / SUBS);
                else {
                    cov[ia] += ((float)(ia + 1) - xa) * (1.0f / SUBS);
                    for (int x = ia + 1; x < ib; x++) cov[x] += 1.0f / SUBS;
                    if (ib < w) cov[ib] += (xb - (float)ib) * (1.0f / SUBS);
                }
            }
        }
        if (!any) continue;
        int py = iy0 + y;
        for (int x = 0; x < w; x++) {
            float c = cov[x];
            if (c < 0.02f) continue;
            if (c > 1.0f) c = 1.0f;
            float fx = (float)(ix0 + x) + 0.5f, fy = (float)py + 0.5f;
            p_px(im, ix0 + x, py, shd_eval(s, fx, fy, ihw, ccx, ccy), c);
        }
    }
}

void p_stroke(Img *im, const Path *p, float w, uint32_t c)
{
    for (int i = 0; i < p->n; i++) {
        int j = i + 1 == p->n ? 0 : i + 1;
        p_cap(im, p->x[i], p->y[i], p->x[j], p->y[j], w, 0, c);
    }
}

void p_shape(Img *im, const Path *p, uint32_t ol, float olw, Shd *s)
{
    if (ol) p_stroke(im, p, olw, ol);
    p_fill(im, p, s);
}
