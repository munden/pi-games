/* art_tex.c - painters for the vehicle sheets: every island (flank, planform, front, rear) is painted by asking the vehicle
 * description what is at that point, so windows, arches, panel lines and lamps always line up with the geometry.
 * Init only.
 */
#include "art.h"

#include <stdlib.h>
#include <string.h>

static inline float fclampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float flerp(float a, float b, float t) { return a + (b - a) * t; }
static uint32_t RGB(uint32_t c) { return PG_RGB24(c); }
static uint32_t shade(uint32_t c, float k) { return pg_argb_scale(c, k); }
static uint32_t mix(uint32_t a, uint32_t b, float t) { return pg_argb_lerp(a, b, t); }

static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static float hf(uint32_t x) { return (float)(hsh(x) & 0xFFFF) / 65535.0f; }

typedef struct {
    const VDef *d; const VMesh *m; const APaint *p;
    float Lz, zc, zrf, zrr, zbt, zdoor0, zdoor1;
    uint32_t body, stripe, accent, roof, glass, dark;
} PC;

static void blit(PG_Image *dst, const PG_Image *src, int dx, int dy)
{
    for (int j = 0; j < src->h; j++)
        for (int i = 0; i < src->w; i++) {
            int x = dx + i, y = dy + j;
            if (x < 0 || y < 0 || x >= dst->w || y >= dst->h) continue;
            dst->px[y * dst->w + x] = src->px[j * src->w + i];
        }
}

static uint32_t glass_col(const PC *c, float z, float y, float vary)
{
    /* dark tinted glass with a sky reflection at the top and a diagonal streak: never see-through */
    float k = fclampf(vary, 0.0f, 1.0f);
    uint32_t base = c->d->glass_dark ? RGB(0x0d1913) : RGB(0x0e1824);
    uint32_t hi = c->d->glass_dark ? RGB(0x2b4a40) : RGB(0x35506a);
    uint32_t col = mix(base, hi, k * 0.55f);
    float st = fmodf(z * 3.1f + y * 4.2f, 1.7f);
    if (st < 0.16f) col = mix(col, hi, 0.55f);
    return col;
}

/* ---------------------------------------------------------------- side */
static void paint_side(const PC *c, PG_Image *im, int sd)
{
    const VDef *d = c->d; const VMesh *m = c->m;
    int W = im->w, H = im->h;
    float zmin = m->zmin, zmax = m->zmax, Lz = c->Lz;
    for (int j = 0; j < H; j++) {
        float y = m->hs * (1.0f - ((float)j + 0.5f) / (float)H);
        for (int i = 0; i < W; i++) {
            float u = ((float)i + 0.5f) / (float)W;
            float z = sd == 0 ? zmin + u * Lz : zmax - u * Lz;
            ASec s = art_prof(d, z);
            float ytop = fmaxf(s.yb, s.yr);
            uint32_t col;
            if (y > ytop + 0.01f) col = shade(c->body, 0.9f);
            else if (y < s.ys) col = c->dark;
            else if (y > s.yb + 0.004f && y <= s.yr + 0.01f) {
                int glass = 0;
                if (s.yr - s.yb > 0.14f && y > s.yb + 0.045f && y < s.yr - 0.035f) {
                    float ybc = d->sec[d->s_cowl].yb, yrf = d->sec[d->s_roof_f].yr;
                    float zfront = c->zc + fclampf((y - ybc) / (yrf - ybc + 1e-3f), 0, 1) * (c->zrf - c->zc) + 0.07f;
                    float zend = c->zrr + 0.55f * (c->zbt - c->zrr);
                    if (z > zfront && z < zend) glass = 1;
                    if (d->cab_pillar > 0 && d->door0 >= 0 && fabsf(z - 0.5f * (c->zdoor0 + c->zdoor1)) < d->cab_pillar * 0.5f) glass = 0;
                }
                if (glass) col = glass_col(c, z, y, (y - s.yb) / (s.yr - s.yb + 1e-3f));
                else col = shade(c->roof ? c->roof : c->body, 0.92f);
            } else {
                float t = fclampf((y - s.ys) / (s.yb - s.ys + 1e-3f), 0, 1);
                uint32_t base = c->body;
                if (c->p->mode == 3 && y < s.yf + 0.02f) base = c->accent;
                col = shade(base, 0.80f + 0.26f * t);
                if (y < s.ys + 0.07f) col = mix(col, RGB(0x25252b), 0.80f);                /* rocker panel */
                if (fabsf(y - (s.yb - 0.03f)) < 0.014f) col = shade(col, 1.18f);              /* shoulder highlight */
                if (fabsf(y - s.yf) < 0.012f) col = shade(col, 0.88f);                         /* body crease */
                /* flank livery */
                float yst = s.yf + 0.03f;
                if (c->p->mode == 2) {
                    if (y > yst - 0.04f && y < yst + 0.07f) col = shade(c->stripe, 0.85f + 0.2f * t);
                    else if (y > yst - 0.085f && y < yst - 0.055f) col = shade(c->stripe, 0.8f);
                } else if (c->p->mode == 5) {
                    if (y < s.ys + 0.25f && y >= s.ys + 0.11f) col = shade(c->stripe, 0.9f);
                } else if (c->p->mode == 4) {
                    float zr = d->sec[d->nsec - 2].z;
                    for (int k = 0; k < 3; k++) {
                        float zk = zr - 0.55f - 0.22f * (float)k - (y - s.ys) * 0.55f;
                        if (fabsf(z - zk) < 0.065f) col = shade(c->stripe, 0.95f);
                    }
                } else if (c->p->mode == 1) {
                    if (fabsf(y - (s.yb - 0.2f)) < 0.012f) col = mix(col, c->stripe, 0.8f);   /* pin stripe */
                }
            }
            /* wheel arches */
            if (y >= d->sec[0].ys - 0.01f && y < s.yb + 0.01f)
                for (int a = 0; a < d->nax; a++) {
                    float dx = (z - d->axz[a]) / (d->wheel_r + 0.075f), dy = (y - d->wheel_r) / (d->wheel_r + 0.07f);
                    float r2 = dx * dx + dy * dy;
                    if (r2 < 1.0f) col = RGB(0x0a0a0d);
                    else if (r2 < 1.18f && y > d->wheel_r - 0.05f) col = shade(col, 0.62f);
                }
            im->px[j * W + i] = col;
        }
    }
    /* details drawn with primitives */
#define SX(zz) ((sd == 0 ? ((zz) - zmin) / Lz : 1.0f - ((zz) - zmin) / Lz) * (float)W)
#define SY(yy) ((1.0f - (yy) / m->hs) * (float)H)
    if (d->door0 >= 0) {
        float z0 = c->zdoor0, z1 = c->zdoor1;
        ASec a = art_prof(d, z0), b = art_prof(d, z1);
        uint32_t seam = RGB(0x15151a);
        pg_img_line(im, SX(z0), SY(a.ys + 0.09f), SX(z0), SY(a.yb + (d->cab_pillar > 0 ? 0.0f : 0.0f)), 0.9f, seam);
        pg_img_line(im, SX(z1), SY(b.ys + 0.09f), SX(z1), SY(b.yb), 0.9f, seam);
        pg_img_line(im, SX(z0), SY(a.ys + 0.09f), SX(z1), SY(b.ys + 0.09f), 0.9f, seam);
        float zh = d->style == ASTYLE_BUS ? z0 + 0.3f : z1 - 0.28f;
        ASec h = art_prof(d, zh);
        pg_img_rect(im, (int)SX(zh - 0.06f), (int)SY(h.yb - 0.09f), 2, 1, shade(c->body, 1.35f));
        if (d->cls >= 1 && d->style == ASTYLE_CAR) {                /* sport: front fender vent behind the front arch, intake before the rear arch */
            float zv = d->axz[0] + d->wheel_r + 0.22f;
            ASec v = art_prof(d, zv);
            for (int k = 0; k < 3; k++) pg_img_line(im, SX(zv + 0.07f * (float)k), SY(v.yf - 0.07f), SX(zv + 0.07f * (float)k + 0.05f), SY(v.yf + 0.08f), 1.0f, RGB(0x0c0c10));
            if (d->cls == 2) {
                float zi = d->axz[d->nax - 1] - d->wheel_r - 0.62f;
                ASec v2 = art_prof(d, zi);
                pg_img_rect(im, (int)SX(sd == 0 ? zi : zi + 0.45f), (int)SY(v2.yf + 0.14f), (int)(0.45f * (float)W / Lz), (int)(0.2f * (float)H / m->hs) + 1, RGB(0x0b0b0f));
                for (int k = 1; k < 4; k++) pg_img_line(im, SX(zi + 0.11f * (float)k), SY(v2.yf + 0.14f), SX(zi + 0.11f * (float)k), SY(v2.yf - 0.06f), 0.8f, shade(c->body, 0.5f));
            }
        }
        if (d->num > 0 && d->style != ASTYLE_BUS) {                   /* number roundel */
            float zm = 0.5f * (z0 + z1) + (sd == 0 ? 0.0f : 0.0f);
            ASec mm = art_prof(d, zm);
            float cx = SX(zm), cy = SY(0.5f * (mm.ys + mm.yb) + 0.02f);
            pg_img_disc(im, cx, cy, 5.3f, c->p->mode == 3 ? RGB(0xf4f1e6) : RGB(0xf6f6f2));
            pg_img_ring(im, cx, cy, 5.0f, 1.0f, shade(c->accent, 0.85f));
            char nb[4]; nb[0] = (char)('0' + d->num % 10); nb[1] = 0;
            pg_img_text(im, (int)(cx - 2.0f), (int)(cy - 3.0f), 1, RGB(0x16161c), nb);
        }
    }
    if (d->style == ASTYLE_TAXI || d->style == ASTYLE_VAN || d->style == ASTYLE_BOX || d->style == ASTYLE_TRAILER) {
        /* utility livery: a band along the flank */
        float zs0 = d->style == ASTYLE_TRAILER ? m->zmin : c->zdoor1;
        if (d->style == ASTYLE_TAXI) {
            for (int k = 0; k < 8; k++) {                              /* chequer band on the door */
                float zk = c->zdoor0 + (c->zdoor1 - c->zdoor0) * (float)k / 8.0f;
                ASec kk = art_prof(d, zk);
                float yb = kk.yf + 0.06f;
                pg_img_rect(im, (int)SX(sd == 0 ? zk : zk + (c->zdoor1 - c->zdoor0) / 8.0f), (int)SY(yb + 0.06f), (int)(((c->zdoor1 - c->zdoor0) / 8.0f) * (float)W / Lz) + 1, 1 + (int)(0.06f * (float)H / m->hs), (k & 1) ? RGB(0x151519) : RGB(0xf0efe8));
            }
        } else {
            (void)zs0;
        }
    }
#undef SX
#undef SY
}

/* ---------------------------------------------------------------- top */
static void paint_top(const PC *c, PG_Image *im)
{
    const VDef *d = c->d; const VMesh *m = c->m;
    int W = im->w, H = im->h;
    float wm = m->wm;
    const ASec *sc = &d->sec[d->s_cowl], *srf = &d->sec[d->s_roof_f], *srr = &d->sec[d->s_roof_r], *sbt = &d->sec[d->s_boot];
    for (int j = 0; j < H; j++) {
        float z = m->zmin + ((float)j + 0.5f) / (float)H * c->Lz;
        ASec s = art_prof(d, z);
        for (int i = 0; i < W; i++) {
            float x = -wm + ((float)i + 0.5f) / (float)W * 2.0f * wm, ax = fabsf(x);
            float edge = fclampf(ax / (s.wb + 1e-3f), 0, 1.3f);
            uint32_t col = shade(c->body, 1.06f - 0.22f * edge * edge);
            int inroof = z >= c->zrf && z <= c->zrr;
            if (inroof && c->roof) col = shade(c->roof, 1.06f - 0.18f * edge * edge);
            if (ax > s.wf + 0.02f) col = shade(c->body, 0.55f);
            if (z >= c->zc && z <= c->zrf && c->zrf > c->zc) {                     /* windscreen */
                float t = (z - c->zc) / (c->zrf - c->zc);
                float hw = flerp(sc->wb, srf->wr, t) - 0.08f;
                if (ax < hw && t > 0.05f && t < 0.96f) col = glass_col(c, z, x, 0.35f + 0.5f * t);
            }
            if (z >= c->zrr && z <= c->zbt && c->zbt > c->zrr) {                    /* rear glass */
                float t = (z - c->zrr) / (c->zbt - c->zrr);
                float hw = flerp(srr->wr, sbt->wb, t) - 0.08f;
                if (ax < hw && t > 0.06f && t < 0.93f) col = glass_col(c, z, x, 0.8f - 0.5f * t);
            }
            im->px[j * W + i] = col;
        }
    }
#define TX(xx) (((xx) + wm) / (2.0f * wm) * (float)W)
#define TZ(zz) (((zz) - m->zmin) / c->Lz * (float)H)
    /* livery stripes over the paint (not over glass) */
    int mode = c->p->mode;
    if (mode == 1 || mode == 4 || mode == 2) {
        float sw = mode == 2 ? 0.07f : 0.095f, off = mode == 2 ? 0.20f : 0.15f;
        for (int j = 0; j < H; j++) {
            float z = m->zmin + ((float)j + 0.5f) / (float)H * c->Lz;
            int glass = (z >= c->zc && z <= c->zrf) || (z >= c->zrr && z <= c->zbt);
            if (glass) continue;
            ASec s = art_prof(d, z);
            if (s.wb < off + 0.1f) continue;
            for (int k = -1; k <= 1; k += 2)
                for (int i = 0; i < W; i++) {
                    float x = -wm + ((float)i + 0.5f) / (float)W * 2.0f * wm;
                    if (fabsf(x - (float)k * off) < sw) im->px[j * W + i] = shade(c->stripe, 1.05f - 0.15f * fabsf(x) / wm);
                }
        }
    }
    uint32_t seam = RGB(0x17171c);
    if (d->bonnet0 >= 0) {
        float z0 = d->sec[d->bonnet0].z, z1 = d->sec[d->bonnet1].z;
        ASec a = art_prof(d, z0 + 0.02f), b = art_prof(d, z1);
        pg_img_line(im, TX(-a.wb), TZ(z0), TX(a.wb), TZ(z0), 0.8f, seam);
        pg_img_line(im, TX(-b.wb), TZ(z1), TX(b.wb), TZ(z1), 0.8f, seam);
        pg_img_line(im, TX(-a.wb), TZ(z0), TX(-b.wb), TZ(z1), 0.8f, seam);
        pg_img_line(im, TX(a.wb), TZ(z0), TX(b.wb), TZ(z1), 0.8f, seam);
        if (d->cls >= 1 && d->style == ASTYLE_CAR) {                          /* louvres */
            float zl = flerp(z0, z1, 0.62f);
            for (int k = 0; k < 3; k++)
                for (int sd = -1; sd <= 1; sd += 2)
                    pg_img_line(im, TX(sd * 0.30f), TZ(zl + 0.07f * (float)k), TX(sd * 0.50f), TZ(zl + 0.07f * (float)k), 1.0f, RGB(0x0d0d11));
        }
    }
    if (d->boot0 >= 0) {
        float z0 = d->sec[d->boot0].z, z1 = d->sec[d->boot1].z;
        ASec a = art_prof(d, z0), b = art_prof(d, z1 - 0.02f);
        pg_img_line(im, TX(-a.wb), TZ(z0), TX(a.wb), TZ(z0), 0.8f, seam);
        pg_img_line(im, TX(-b.wb), TZ(z1), TX(b.wb), TZ(z1), 0.8f, seam);
        pg_img_line(im, TX(-a.wb), TZ(z0), TX(-b.wb), TZ(z1), 0.8f, seam);
        pg_img_line(im, TX(a.wb), TZ(z0), TX(b.wb), TZ(z1), 0.8f, seam);
    }
    if (d->roof_scoop != 0.0f) {                                              /* roof / bonnet air intake */
        float zs = d->roof_scoop;
        pg_img_rect(im, (int)TX(-0.17f), (int)TZ(zs), (int)(0.34f * (float)W / (2.0f * wm)) + 1, (int)(0.30f * (float)H / c->Lz) + 1, RGB(0x0b0b0f));
        pg_img_rect(im, (int)TX(-0.17f), (int)TZ(zs), (int)(0.34f * (float)W / (2.0f * wm)) + 1, 1, shade(c->body, 0.5f));
    }
    if (d->num > 0 && d->style == ASTYLE_CAR) {                              /* roundel on the bonnet (or the roof when it is short) */
        float zb = d->bonnet0 >= 0 ? 0.5f * (d->sec[d->bonnet0].z + d->sec[d->bonnet1].z) : flerp(c->zrf, c->zrr, 0.5f);
        if (d->bonnet0 >= 0 && d->sec[d->bonnet1].z - d->sec[d->bonnet0].z < 0.9f) zb = flerp(c->zrf, c->zrr, 0.5f);
        float cx = TX(0), cy = TZ(zb);
        pg_img_disc(im, cx, cy, 4.7f, RGB(0xf6f6f2));
        pg_img_ring(im, cx, cy, 4.4f, 1.0f, shade(c->accent, 0.85f));
        char nb[2] = { (char)('0' + d->num % 10), 0 };
        pg_img_text(im, (int)(cx - 2.0f), (int)(cy - 3.0f), 1, RGB(0x16161c), nb);
    }
    if (d->style == ASTYLE_TAXI) {
        pg_img_rect(im, (int)TX(-0.30f), (int)TZ(flerp(c->zrf, c->zrr, 0.45f) - 0.12f), (int)(0.6f * (float)W / (2.0f * wm)) + 1, (int)(0.24f * (float)H / c->Lz) + 1, RGB(0xf4efd2));
    }
#undef TX
#undef TZ
}

/* ---------------------------------------------------------------- front / rear */
static void paint_front(const PC *c, PG_Image *im)
{
    const VDef *d = c->d; const VMesh *m = c->m;
    int W = im->w, H = im->h;
    float wm = m->wm;
    const ASec *s1 = &d->sec[1], *sc = &d->sec[d->s_cowl];
    for (int j = 0; j < H; j++) {
        float y = m->hs * (1.0f - ((float)j + 0.5f) / (float)H);
        for (int i = 0; i < W; i++) {
            float x = wm - ((float)i + 0.5f) / (float)W * 2.0f * wm, ax = fabsf(x);
            float t = fclampf(y / (s1->yb + 0.01f), 0, 1);
            uint32_t col = shade(c->body, 0.74f + 0.30f * t);
            if (y < s1->ys + 0.02f) col = shade(c->dark, 1.4f);
            if (y > sc->yb + 0.03f && ax < sc->wb - 0.08f) col = glass_col(c, x, y, 0.5f);
            im->px[j * W + i] = col;
        }
    }
#define FX(xx) ((1.0f - ((xx) + wm) / (2.0f * wm)) * (float)W)
#define FY(yy) ((1.0f - (yy) / m->hs) * (float)H)
    float lw = d->lamp_w, lh = d->lamp_h;
    /* lower intake and grille */
    float gy = s1->ys + 0.04f;
    pg_img_rect(im, (int)FX(s1->wf * 0.58f), (int)FY(gy + 0.15f), (int)(s1->wf * 1.16f * (float)W / (2.0f * wm)) + 1, (int)(0.15f * (float)H / m->hs) + 1, RGB(0x0b0b0e));
    pg_img_rect(im, (int)FX(s1->wf * 0.35f), (int)FY(s1->yf + 0.10f), (int)(s1->wf * 0.70f * (float)W / (2.0f * wm)) + 1, (int)(0.11f * (float)H / m->hs) + 1, RGB(0x131317));
    pg_img_line(im, FX(s1->wf * 0.35f), FY(s1->yf + 0.045f), FX(-s1->wf * 0.35f), FY(s1->yf + 0.045f), 0.7f, shade(c->body, 0.5f));
    /* plate: blank */
    pg_img_rect(im, (int)FX(0.17f), (int)FY(gy + 0.14f), (int)(0.34f * (float)W / (2.0f * wm)) + 1, (int)(0.10f * (float)H / m->hs) + 1, RGB(0xdedbd0));
    /* head lamps */
    for (int sd = -1; sd <= 1; sd += 2) {
        float cx = FX(sd * d->hl.x), cy = FY(d->hl.y);
        float pw = lw * (float)W / (2.0f * wm), ph = lh * (float)H / m->hs;
        pg_img_rect(im, (int)(cx - pw * 0.5f - 0.6f), (int)(cy - ph * 0.5f - 0.6f), (int)pw + 2, (int)ph + 2, RGB(0x18181d));
        pg_img_rect(im, (int)(cx - pw * 0.5f), (int)(cy - ph * 0.5f), (int)pw + 1, (int)ph + 1, RGB(0xf4efc8));
        pg_img_rect(im, (int)(cx - pw * 0.5f), (int)(cy + ph * 0.1f), (int)pw + 1, (int)(ph * 0.4f) + 1, RGB(0xb9cde0));
    }
    /* fog lamps on sport and super */
    if (d->cls >= 1 && d->style == ASTYLE_CAR)
        for (int sd = -1; sd <= 1; sd += 2) pg_img_disc(im, FX(sd * s1->wf * 0.78f), FY(gy + 0.09f), 1.3f, RGB(0xe9e4c0));
#undef FX
#undef FY
}

static void paint_rear(const PC *c, PG_Image *im)
{
    const VDef *d = c->d; const VMesh *m = c->m;
    int W = im->w, H = im->h;
    float wm = m->wm;
    const ASec *st = &d->sec[d->nsec - 2], *sb = &d->sec[d->s_boot], *srr = &d->sec[d->s_roof_r];
    for (int j = 0; j < H; j++) {
        float y = m->hs * (1.0f - ((float)j + 0.5f) / (float)H);
        for (int i = 0; i < W; i++) {
            float x = -wm + ((float)i + 0.5f) / (float)W * 2.0f * wm, ax = fabsf(x);
            float t = fclampf(y / (st->yb + 0.01f), 0, 1);
            uint32_t col = shade(c->body, 0.74f + 0.30f * t);
            if (y < st->ys + 0.02f) col = shade(c->dark, 1.4f);
            if (y > sb->yb + 0.03f && y < srr->yr - 0.02f && ax < srr->wr - 0.05f + (y - sb->yb) * 0.1f) col = glass_col(c, x, y, 0.5f);
            im->px[j * W + i] = col;
        }
    }
#define RX(xx) (((xx) + wm) / (2.0f * wm) * (float)W)
#define RY(yy) ((1.0f - (yy) / m->hs) * (float)H)
    float pw = d->lamp_w * (float)W / (2.0f * wm), ph = d->lamp_h * (float)H / m->hs;
    for (int sd = -1; sd <= 1; sd += 2) {
        float cx = RX(sd * d->tl.x), cy = RY(d->tl.y);
        pg_img_rect(im, (int)(cx - pw * 0.5f - 0.6f), (int)(cy - ph * 0.5f - 0.6f), (int)pw + 2, (int)ph + 2, RGB(0x1a1114));
        pg_img_rect(im, (int)(cx - pw * 0.5f), (int)(cy - ph * 0.5f), (int)pw + 1, (int)ph + 1, RGB(0x9c1219));
        pg_img_rect(im, (int)(cx - pw * 0.5f), (int)(cy - ph * 0.5f), (int)pw + 1, (int)(ph * 0.55f) + 1, RGB(0xd5222b));
        pg_img_rect(im, (int)(cx - sd * pw * 0.5f - (sd > 0 ? 1 : 0)), (int)(cy + ph * 0.1f), 2, (int)(ph * 0.4f) + 1, RGB(0xf2efe6));   /* reverse lamp, inboard */
    }
    pg_img_rect(im, (int)RX(-0.17f), (int)RY(st->ys + 0.20f), (int)(0.34f * (float)W / (2.0f * wm)) + 1, (int)(0.10f * (float)H / m->hs) + 1, RGB(0xdedbd0));
    if (d->style == ASTYLE_CAR) {
        for (int sd = -1; sd <= 1; sd += 2) {
            pg_img_disc(im, RX(sd * d->exh_x), RY(st->ys + 0.07f), 1.7f, RGB(0x0c0c0f));
            pg_img_ring(im, RX(sd * d->exh_x), RY(st->ys + 0.07f), 1.5f, 0.8f, RGB(0xb9bdc4));
        }
        if (d->cls == 2) {                                                      /* diffuser */
            pg_img_rect(im, (int)RX(-st->ws * 0.8f), (int)RY(st->ys + 0.16f), (int)(st->ws * 1.6f * (float)W / (2.0f * wm)) + 1, (int)(0.13f * (float)H / m->hs) + 1, RGB(0x0d0d10));
            for (int k = -3; k <= 3; k++) pg_img_line(im, RX(k * st->ws * 0.22f), RY(st->ys + 0.04f), RX(k * st->ws * 0.22f), RY(st->ys + 0.16f), 0.7f, shade(c->body, 0.5f));
        }
    }
#undef RX
#undef RY
}

/* ---------------------------------------------------------------- tiles */
static void paint_rim(const VDef *d, PG_Image *im)
{
    int n = im->w;
    float R = (float)n * 0.5f, cx = R, cy = R;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float dx = ((float)i + 0.5f - cx) / R, dy = ((float)j + 0.5f - cy) / R, r = sqrtf(dx * dx + dy * dy);
            uint32_t col = RGB(0x16161a);
            if (r < 0.98f && r >= 0.80f) col = RGB(0x1a1a1f);
            else if (r < 0.80f && r >= 0.62f) col = RGB(0xe8ebf0);
            else if (r < 0.62f) col = RGB(0x4a4f5c);
            im->px[j * n + i] = col;
        }
    int style = d->rim_style;
    uint32_t sil = RGB(0xe4e7eb), sil2 = RGB(0xb5bac2);
    int spokes = style == 0 ? 5 : style == 1 ? 6 : style == 2 ? 3 : style == 3 ? 10 : 0;
    float th = style == 2 ? 2.6f : style == 3 ? 1.3f : style == 1 ? 1.5f : 2.2f;
    th *= (float)n / 16.0f;
    for (int k = 0; k < spokes; k++) {
        float a = (float)k * PG_TAU / (float)spokes + 0.3f;
        pg_img_line(im, cx, cy, cx + cosf(a) * R * 0.70f, cy + sinf(a) * R * 0.70f, th, k & 1 ? sil2 : sil);
    }
    if (style == 4) {
        pg_img_disc(im, cx, cy, R * 0.64f, sil2);
        for (int k = 0; k < 5; k++) { float a = (float)k * PG_TAU / 5.0f; pg_img_disc(im, cx + cosf(a) * R * 0.38f, cy + sinf(a) * R * 0.38f, R * 0.11f, RGB(0x2b2d33)); }
    }
    pg_img_disc(im, cx, cy, R * 0.17f, sil);
    pg_img_disc(im, cx, cy, R * 0.07f, RGB(0x2a2c33));
}

static void paint_tiles(const PC *c, PG_Image *sheet)
{
    const ALayout *L = c->d->lay;
    PG_Image *im = pg_img_new(L->rim.w, L->rim.h, RGB(0x16161a));
    paint_rim(c->d, im); blit(sheet, im, L->rim.x, L->rim.y); pg_img_free(im);
    im = pg_img_new(L->tread.w, L->tread.h, RGB(0x17171b));
    for (int i = 2; i < L->tread.w; i += 5) pg_img_rect(im, i, 0, 1, L->tread.h, RGB(0x0a0a0c));
    for (int i = 0; i < 6; i++) pg_img_rect(im, (int)(hf((uint32_t)i + 77u) * (float)L->tread.w), (int)(hf((uint32_t)i + 99u) * (float)L->tread.h), 1, 1, RGB(0x2a2a30));
    blit(sheet, im, L->tread.x, L->tread.y); pg_img_free(im);
    im = pg_img_new(L->dark.w, L->dark.h, RGB(0x20232b));
    pg_img_rect(im, 0, 0, L->dark.w, 1, RGB(0x3a3f4a)); pg_img_rect(im, L->dark.w / 2, 0, 1, L->dark.h, RGB(0x2e323c));
    blit(sheet, im, L->dark.x, L->dark.y); pg_img_free(im);
    im = pg_img_new(L->floor.w, L->floor.h, RGB(0x26262b));
    pg_img_rect(im, 0, L->floor.h / 2, L->floor.w, 1, RGB(0x131316));
    pg_img_rect(im, L->floor.w / 3, 0, 1, L->floor.h, RGB(0x32323a));
    blit(sheet, im, L->floor.x, L->floor.y); pg_img_free(im);
    im = pg_img_new(L->swatch.w, L->swatch.h, c->body);
    pg_img_gradient_v(im, 0, 0, L->swatch.w, L->swatch.h, shade(c->body, 1.15f), shade(c->body, 0.80f));
    blit(sheet, im, L->swatch.x, L->swatch.y); pg_img_free(im);
}

PG_Image *art_veh_paint(const VDef *d, const VMesh *m, int variant)
{
    const ALayout *L = d->lay;
    const APaint *ap = &d->var[variant % (d->nvar > 0 ? d->nvar : 1)];
    PC c;
    memset(&c, 0, sizeof c);
    c.d = d; c.m = m; c.p = ap;
    c.Lz = m->zmax - m->zmin;
    c.zc = d->sec[d->s_cowl].z; c.zrf = d->sec[d->s_roof_f].z; c.zrr = d->sec[d->s_roof_r].z; c.zbt = d->sec[d->s_boot].z;
    c.zdoor0 = d->door0 >= 0 ? d->sec[d->door0].z : 0; c.zdoor1 = d->door0 >= 0 ? d->sec[d->door1].z : 0;
    c.body = RGB(ap->body); c.stripe = RGB(ap->stripe); c.accent = RGB(ap->accent); c.roof = ap->roof ? RGB(ap->roof) : 0;
    c.dark = RGB(0x101015);
    PG_Image *sheet = pg_img_new(L->w, L->h, shade(c.body, 0.8f));
    ARect rs[5] = { L->side[0], L->side[1], L->top, L->front, L->rear };
    for (int k = 0; k < 5; k++) {
        PG_Image *im = pg_img_new(rs[k].w, rs[k].h, c.body);
        if (k < 2) paint_side(&c, im, k);
        else if (k == 2) paint_top(&c, im);
        else if (k == 3) paint_front(&c, im);
        else paint_rear(&c, im);
        blit(sheet, im, rs[k].x, rs[k].y);
        pg_img_free(im);
    }
    paint_tiles(&c, sheet);
    pg_img_noise(sheet, 5, (uint32_t)(d->num * 31 + variant * 7 + 3));
    return sheet;
}

/* ---------------------------------------------------------------- damage overlay: scratches, soot, bare metal, dents (alpha) */
PG_Image *art_veh_damage_overlay(const ALayout *L)
{
    PG_Image *im = pg_img_new(L->w, L->h, 0x00000000u);
    ARect rs[5] = { L->side[0], L->side[1], L->top, L->front, L->rear };
    uint32_t seed = 4242u;
    for (int k = 0; k < 5; k++) {
        ARect r = rs[k];
        int area = r.w * r.h;
        int nsoot = area / 30, nscr = area / 22, nmet = area / 90, ndent = area / 140;
        for (int i = 0; i < nsoot; i++) {                                           /* soot and dirt, heavier low on the flanks */
            float x = (float)r.x + hf(seed++) * (float)r.w, y = (float)r.y + hf(seed++) * (float)r.h;
            float low = k < 2 ? 0.35f + 0.65f * ((y - (float)r.y) / (float)r.h) : 0.5f;
            pg_img_disc(im, x, y, 1.5f + 3.0f * hf(seed++), PG_ARGB((uint32_t)(60.0f * low + 25.0f), 30, 24, 18));
        }
        for (int i = 0; i < ndent; i++) {
            float x = (float)r.x + hf(seed++) * (float)r.w, y = (float)r.y + hf(seed++) * (float)r.h;
            pg_img_disc(im, x, y, 3.0f + 3.5f * hf(seed++), PG_ARGB(70, 10, 10, 14));
            pg_img_disc(im, x - 1.0f, y - 1.0f, 1.8f, PG_ARGB(45, 255, 255, 255));
        }
        for (int i = 0; i < nmet; i++) {
            float x = (float)r.x + hf(seed++) * (float)(r.w - 4), y = (float)r.y + hf(seed++) * (float)(r.h - 3);
            int rw = 2 + (int)(hf(seed++) * 3.0f), rh = 1 + (int)(hf(seed++) * 2.0f);
            pg_img_rect(im, (int)x, (int)y, rw, rh, PG_ARGB(210, 182, 186, 192));
        }
        for (int i = 0; i < nscr; i++) {
            float x = (float)r.x + hf(seed++) * (float)r.w, y = (float)r.y + hf(seed++) * (float)r.h;
            float a = hf(seed++) * PG_TAU, l = 3.0f + 8.0f * hf(seed++);
            uint32_t col = (i & 1) ? PG_ARGB(170, 214, 216, 220) : PG_ARGB(190, 20, 16, 14);
            pg_img_line(im, x, y, x + cosf(a) * l, y + sinf(a) * l * 0.6f, 0.9f, col);
        }
    }
    return im;
}
