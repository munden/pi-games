/* paint.h - tiny anti-aliased CPU painter used to draw the picture-book scenes. */
#ifndef FF_PAINT_H
#define FF_PAINT_H
#include "pg.h"

typedef PG_Image Img;
typedef struct { uint32_t s; } Rng;

static inline uint32_t rn(Rng *r) { uint32_t x = r->s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return r->s = x; }
static inline float rf(Rng *r) { return (float)(rn(r) >> 8) * (1.0f / 16777216.0f); }
static inline float rr(Rng *r, float lo, float hi) { return lo + (hi - lo) * rf(r); }
static inline int ri(Rng *r, int lo, int hi) { return lo + (int)(rn(r) % (uint32_t)(hi - lo + 1)); }
static inline uint32_t hsh(uint32_t x, uint32_t y, uint32_t s)
{
    uint32_t h = x * 374761393u + y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static inline uint32_t shade(uint32_t c, float k) { return pg_argb_scale(c, k); }
static inline uint32_t mix(uint32_t a, uint32_t b, float t) { return pg_argb_lerp(a, b, t); }
static inline uint32_t with_alpha(uint32_t c, int a) { return (c & 0xFFFFFFu) | ((uint32_t)a << 24); }

extern uint32_t p_ol;                  /* outline colour */

void p_px(Img *im, int x, int y, uint32_t c, float a);
void p_rect(Img *im, int x0, int y0, int x1, int y1, uint32_t c);          /* x1,y1 exclusive, blended */
void p_vgrad(Img *im, int y0, int y1, uint32_t c0, uint32_t c1);
void p_ell(Img *im, float cx, float cy, float rx, float ry, float g, uint32_t c);
void p_rrect(Img *im, float cx, float cy, float w, float h, float r, float g, uint32_t c);
void p_poly(Img *im, const float *xy, int n, float g, uint32_t c);          /* convex */
void p_cap(Img *im, float x0, float y0, float x1, float y1, float thick, float g, uint32_t c);
void p_noise(Img *im, int x0, int y0, int x1, int y1, int amount, uint32_t seed);

void p_ell_o(Img *im, float cx, float cy, float rx, float ry, uint32_t c);
void p_rrect_o(Img *im, float cx, float cy, float w, float h, float r, uint32_t c);
void p_poly_o(Img *im, const float *xy, int n, uint32_t c);
void p_cap_o(Img *im, float x0, float y0, float x1, float y1, float thick, uint32_t c);
void p_tri(Img *im, float x0, float y0, float x1, float y1, float x2, float y2, float g, uint32_t c);
void p_tri_o(Img *im, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c);

/* ---- paths, shaded/patterned concave fills (used by the people) ---- */
#define P_MAXP 256
typedef struct { float x[P_MAXP], y[P_MAXP]; int n; float ox, oy, sx, sy; } Path;   /* local -> world: o + l*s */
enum { PAT_SOLID, PAT_HSTRIPE, PAT_VSTRIPE, PAT_DIAG, PAT_DOTS, PAT_CHECK, PAT_PLAID, PAT_ZIGZAG, PAT_FLORAL, PAT_STARS,
       PAT_BLOCK, PAT_ARGYLE, PAT_SWIRL, PAT_WAVES, PAT_COUNT };
typedef struct {
    uint32_t c1, c2, c3;
    int pat, var;
    float per, frac;                   /* period in px; share of c1 inside a stripe period */
    float ox, oy, ax, ay;              /* pattern origin and unit axis (u runs along the axis) */
    float lit;                         /* light side / shadow side strength (0 = flat) */
    float x0, y0, x1, y1;              /* bbox, set by p_fill */
} Shd;

void path_begin(Path *p, float ox, float oy, float sx, float sy);
void path_add(Path *p, float lx, float ly);
void path_cr(Path *p, const float *c, int n, int closed, int sub);               /* Catmull-Rom through local points */
void path_ell(Path *p, float cx, float cy, float rx, float ry, int n);
void path_bumpy(Path *p, float cx, float cy, float rx, float ry, int bumps, float amp, float phase, int n);
void path_limb(Path *p, const float *q, const float *r, int np, int caps);       /* stroke polygon: caps bit0 start, bit1 end round */
void shd_flat(Shd *s, uint32_t c, float lit);
void shd_pat(Shd *s, int pat, uint32_t c1, uint32_t c2, uint32_t c3, float per, float lit);
void shd_frame(Shd *s, float ox, float oy, float ax, float ay);
void p_fill(Img *im, const Path *p, Shd *s);
void p_stroke(Img *im, const Path *p, float w, uint32_t c);                      /* outline only */
void p_shape(Img *im, const Path *p, uint32_t ol, float olw, Shd *s);            /* outline (ol != 0) then fill */
uint32_t p_olc(uint32_t c);                                                      /* coloured outline for a fill colour */
#endif
