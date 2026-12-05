/* art_tex.c - painters for the vehicle sheets.  Every pixel of every island asks "which point of the body is this"
 * (art_bake.c) and the painter colours that 3D point: glass with a reflection, pillars, lamps, plates, exhausts, seams, arches,
 * livery, so details sit exactly on the geometry from any view.  Init only.
 */
#include "art.h"
#include "art_priv.h"

#include <stdlib.h>
#include <string.h>

static inline float fclampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static inline float flerp(float a, float b, float t) { return a + (b - a) * t; }
uint32_t art_rgb(uint32_t c) { return PG_RGB24(c); }
uint32_t art_shade(uint32_t c, float k) { return pg_argb_scale(c, k); }
uint32_t art_mix(uint32_t a, uint32_t b, float t) { return pg_argb_lerp(a, b, fclampf(t, 0, 1)); }
#define RGB art_rgb
#define shade art_shade
#define mix art_mix

static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
float art_hf(uint32_t x) { return (float)(hsh(x) & 0xFFFF) / 65535.0f; }
#define hf art_hf

static void blit(PG_Image *dst, const PG_Image *src, int dx, int dy)
{
    for (int j = 0; j < src->h; j++)
        for (int i = 0; i < src->w; i++) {
            int x = dx + i, y = dy + j;
            if (x < 0 || y < 0 || x >= dst->w || y >= dst->h) continue;
            dst->px[y * dst->w + x] = src->px[j * src->w + i];
        }
}

/* ---------------------------------------------------------------- glass */
/* dark tinted glass with a sky reflection that fades down and two diagonal streaks: never see-through, nobody inside */
static uint32_t glass_col(const PC *c, float x, float y, float z, float v)
{
    float k = fclampf(v, 0.0f, 1.0f);                  /* 0 low edge .. 1 top edge of the pane */
    uint32_t base = c->d->glass_dark ? RGB(0x0b1612) : RGB(0x0a1420);
    uint32_t hi = c->d->glass_dark ? RGB(0x39625a) : RGB(0x4a6d8e);
    uint32_t col = mix(base, hi, k * k * 0.75f);
    float st = fmodf(x * 2.3f + z * 1.7f + y * 2.9f + 8.0f, 1.9f);
    if (st < 0.14f) col = mix(col, hi, 0.65f);
    else if (st > 0.36f && st < 0.43f) col = mix(col, hi, 0.35f);
    return col;
}

/* ---------------------------------------------------------------- lamps */
/* local lamp coordinates: u -1..1 inboard..outboard, v -1..1 bottom..top; returns 0 outside the lamp, else a colour */
static uint32_t tail_lamp(const PC *c, float u, float v, int tex_aa)
{
    (void)tex_aa;
    uint32_t housing = RGB(0x0e0709), red = RGB(0xe8222c), red2 = RGB(0xff5a4c), dim = RGB(0x9a1019), amber = RGB(0xff9a1c), white = RGB(0xf6f3ea);
    float au = fabsf(u), av = fabsf(v);
    switch (c->d->tl_style) {
        default:
        case 0: {                                                         /* bars: red lens, amber lower strip, white reverse inboard */
            if (au > 1.0f || av > 1.0f) return 0;
            if (au > 0.88f || av > 0.84f) return housing;
            if (u < -0.40f && v < -0.05f) return white;
            if (v < -0.30f) return amber;
            return v > 0.30f ? red2 : (u > 0.5f ? dim : red);
        }
        case 1: {                                                         /* round pair */
            float r = sqrtf(u * u * 0.7f + v * v);
            if (r > 1.0f) return 0;
            if (r > 0.84f) return housing;
            if (r < 0.30f) return u < 0 ? white : red2;
            if (r < 0.56f) return amber;
            return r > 0.72f ? dim : red;
        }
        case 2: {                                                         /* full-width strip: this is only the end block */
            if (au > 1.0f || av > 1.0f) return 0;
            if (au > 0.92f || av > 0.72f) return housing;
            return v > 0.0f ? red2 : red;
        }
        case 3: {                                                         /* wrap L: tall outer slab, wide lower arm */
            if (au > 1.0f || av > 1.0f) return 0;
            int slab = u > 0.10f, arm = v < -0.10f;
            if (!slab && !arm) return 0;
            if (au > 0.92f || av > 0.92f) return housing;
            if (arm && u < -0.55f) return white;
            return v > 0.2f ? red2 : red;
        }
        case 4: {                                                         /* vertical slabs: slim bars */
            if (au > 1.0f || av > 1.0f) return 0;
            float f = fmodf((u + 1.0f) * 1.5f, 1.0f);
            if (av > 0.90f) return housing;
            if (f < 0.20f) return housing;
            return v > 0.4f ? red2 : (v < -0.55f ? amber : red);
        }
        case 5: {                                                         /* triple rounds */
            if (au > 1.0f || av > 1.0f) return 0;
            float f = fmodf((u + 1.0f) * 1.5f, 1.0f) - 0.5f;
            float r = sqrtf(f * f * 4.0f + v * v * 1.1f);
            if (r > 1.0f) return housing;
            if (r > 0.78f) return dim;
            return r < 0.3f ? red2 : red;
        }
    }
}

static uint32_t head_lamp(const PC *c, float u, float v)
{
    uint32_t housing = RGB(0x131318), lens = RGB(0xf6f1d0), lens2 = RGB(0xc7d5e6), amber = RGB(0xff9a1c), chrome = RGB(0xb4b9c2);
    float au = fabsf(u), av = fabsf(v);
    switch (c->d->hl_style) {
        default:
        case 0: {                                                         /* wedge */
            if (au > 1.0f || av > 1.0f) return 0;
            float lim = 1.0f - 0.35f * fmaxf(0.0f, u) * (v > 0 ? 0.0f : 1.0f);
            if (av > lim) return 0;
            if (au > 0.9f || av > 0.85f) return housing;
            if (u > 0.55f && v < -0.2f) return amber;
            if (v < -0.1f) return lens2;
            return u < 0 ? RGB(0xffffff) : lens;
        }
        case 1: {                                                         /* round pair */
            float r = sqrtf(u * u * 0.7f + v * v);
            if (r > 1.0f) return 0;
            if (r > 0.82f) return chrome;
            if (r > 0.7f) return housing;
            if (r < 0.3f) return RGB(0xffffff);
            return lens;
        }
        case 2: {                                                         /* slim strip */
            if (au > 1.0f || av > 1.0f) return 0;
            if (av > 0.55f) return 0;
            if (au > 0.92f || av > 0.45f) return housing;
            return u < 0.6f ? RGB(0xffffff) : amber;
        }
        case 3: {                                                         /* quad: two rounds */
            float f = fmodf((u + 1.0f) * 1.0f, 1.0f) - 0.5f;
            float r = sqrtf(f * f * 4.0f + v * v);
            if (au > 1.0f || av > 1.0f) return 0;
            if (r > 1.0f) return 0;
            if (r > 0.78f) return housing;
            return r < 0.3f ? RGB(0xffffff) : lens;
        }
    }
}

/* ---------------------------------------------------------------- the car body */
static int in_arch(const PC *c, float z, float y, float *r2out)
{
    const VDef *d = c->d;
    for (int a = 0; a < d->nax; a++) {
        float dx = (z - d->axz[a]) / (d->wheel_r + 0.08f), dy = (y - d->wheel_r) / (d->wheel_r + 0.075f);
        float r2 = dx * dx + dy * dy;
        if (r2 < 1.25f) { *r2out = r2; return 1; }
    }
    return 0;
}

/* the colour of the livery at a point; returns 0 when the body colour shows */
static uint32_t livery(const PC *c, const ATexel *t, const ASec *s, int up, int top, uint32_t col)
{
    const VDef *d = c->d;
    float x = t->x, y = t->y, z = t->z, ax = fabsf(x);
    int mode = c->p->mode;
    int side = !up || t->quad == 1 || t->quad == 6;
    (void)side;
    int flank = t->quad == 0 || t->quad == 1 || t->quad == 6 || t->quad == 7;
    float zr = d->sec[d->nsec - 2].z;
    switch (mode) {
        case 1: case 4: {                                                       /* twin racing stripes over bonnet, roof, boot */
            if (top && s->wb > 0.35f && ax > 0.075f && ax < 0.235f) return shade(c->stripe, 1.05f - 0.15f * ax);
            if (mode == 4 && flank) {
                for (int k = 0; k < 3; k++) {
                    float zk = zr - 0.50f - 0.24f * (float)k - (y - s->ys) * 0.60f;
                    if (fabsf(z - zk) < 0.07f) return shade(c->stripe, 0.95f);
                }
            }
            if (mode == 1 && flank && fabsf(y - (s->yb - 0.22f)) < 0.012f) return mix(col, c->stripe, 0.85f);
            break; }
        case 2: {                                                               /* flank stripes (bold band and a thin line) */
            float yst = s->yf + 0.035f;
            if (flank || t->quad == 2 || t->quad == 5) {
                if (y > yst - 0.045f && y < yst + 0.075f && t->quad <= 1) return shade(c->stripe, 0.9f);
                if (y > yst - 0.10f && y < yst - 0.07f && (t->quad <= 1 || t->quad >= 6)) return shade(c->stripe, 0.8f);
            }
            if (top && ax < 0.045f) return shade(c->stripe, 1.0f);              /* single centre line */
            break; }
        case 3: {                                                               /* two tone: lower body in the accent colour */
            if (flank && y < s->yf + 0.03f) return shade(c->accent, 0.78f + 0.3f * fclampf((y - s->ys) / 0.3f, 0, 1));
            break; }
        case 5: {                                                               /* band along the sills */
            if (flank && y < s->ys + 0.27f && y >= s->ys + 0.115f) return shade(c->stripe, 0.9f);
            break; }
        case 6: {                                                               /* matte bonnet and roof, flank sash */
            if (top && (z < c->zc + 0.02f || (z > c->zrf && z < c->zrr))) return shade(c->accent, 0.9f + 0.1f * fclampf(1 - ax, 0, 1));
            if (flank) {
                float sash = (z - d->sec[d->door0 >= 0 ? d->door0 : 3].z) * 0.5f + (y - s->ys);
                if (sash > 0.34f && sash < 0.52f) return shade(c->stripe, 0.95f);
            }
            break; }
        case 7: {                                                               /* diagonal split: rear half in the accent colour */
            if (flank || top) { float f = z + (y - s->ys) * 0.9f - 0.15f; if (f > 0.0f) return shade(c->accent, top ? 1.0f : 0.78f + 0.3f * fclampf((y - s->ys) / 0.4f, 0, 1)); }
            break; }
        case 8: {                                                               /* wide centre stripe with pinstripes */
            if (top && s->wb > 0.35f) {
                if (ax < 0.17f) return shade(c->stripe, 1.05f);
                if (ax > 0.215f && ax < 0.245f) return shade(c->stripe, 0.9f);
            }
            break; }
        default: break;
    }
    return 0;
}

uint32_t art_car_col(const PC *c, const ATexel *t, int kind)
{
    const VDef *d = c->d;
    float x = t->x, y = t->y, z = t->z, ax = fabsf(x);
    int q = t->quad;
    ASec s = art_prof(d, z);
    int up = (q >= 2 && q <= 5), top = (q == 3 || q == 4);
    int flank = (q == 0 || q == 1 || q == 6 || q == 7);
    float tz = c->tz[kind], ty = c->ty[kind], tx = c->tx[kind];
    int lastsec = d->nsec - 1;
    float zn = d->sec[1].z, zt = d->sec[lastsec - 1].z;       /* end of the nose strip, start of the tail strip */
    int nose = z < zn + 0.02f, tail = z > zt - 0.02f;
    uint32_t bodyc = c->body;
    uint32_t col;

    if (q == 8 || y < s.ys + 0.012f) return c->floorc;

    /* ---- base paint with painted light and shade */
    int cabin = z >= c->zc && z <= c->zbt;
    uint32_t base = (c->roof && up && z >= c->zrf - 0.02f && z <= c->zrr + 0.02f && cabin) ? c->roof : bodyc;
    if (top) {
        float edge = fclampf(ax / (s.wb + 1e-3f), 0, 1.3f);
        col = shade(base, 1.10f - 0.30f * edge * edge);
    } else if (up) {
        col = shade(base, 0.92f);                                           /* tumblehome / shoulder facing out and up */
    } else {
        float h = fclampf((y - s.ys) / (s.yb - s.ys + 1e-3f), 0, 1);
        col = shade(base, 0.70f + 0.36f * h);
    }
    /* front and rear faces: a gentle vertical gradient */
    if (kind >= 3 && (q <= 1 || q >= 6 || tail || nose)) {
        float h = fclampf((y - s.ys) / (s.yb - s.ys + 1e-3f), 0, 1);
        col = shade(base, 0.74f + 0.30f * h);
    }

    /* ---- livery */
    uint32_t lv = livery(c, t, &s, up, top, col);
    if (lv) col = lv;

    /* ---- belt highlight and body crease: a believable shoulder line */
    if (q == 1 || q == 2 || q == 5 || q == 6) {
        if (fabsf(y - (s.yb - 0.025f)) <= 0.5f * ty * 1.0f) col = shade(col, 1.22f);
        else if (fabsf(y - s.yf) <= 0.5f * ty && !up) col = shade(col, 0.86f);
    }

    /* ---- panel seams */
    uint32_t seam = RGB(0x17171c);
    if (d->door0 >= 0 && (q == 1 || q == 2 || q == 5 || q == 6) && z >= c->zd0 - 0.5f * tz && z <= c->zd1 + 0.5f * tz) {
        int ok = y > s.ys + 0.09f && y < s.yb + 0.01f;
        if (ok && (fabsf(z - c->zd0) <= 0.5f * tz || fabsf(z - c->zd1) <= 0.5f * tz)) col = mix(col, seam, 0.75f);
        if (fabsf(y - (s.ys + 0.095f)) <= 0.5f * ty) col = mix(col, seam, 0.6f);
        float zh = d->style == ASTYLE_BUS ? c->zd0 + 0.3f : c->zd1 - 0.30f;                 /* door handle */
        if (fabsf(z - zh) < 0.07f && fabsf(y - (s.yb - 0.10f)) <= 0.5f * ty + 0.005f) col = shade(col, 1.45f);
    }
    if (d->bonnet0 >= 0 && up) {
        float z0 = d->sec[d->bonnet0].z, z1 = d->sec[d->bonnet1].z;
        ASec a = art_prof(d, z0), b = art_prof(d, z1);
        if (z >= z0 - tz && z <= z1 + tz) {
            if (fabsf(z - z1) <= 0.5f * tz && ax < b.wb - 0.02f) col = mix(col, seam, 0.7f);
            if (fabsf(z - z0) <= 0.5f * tz && ax < a.wb - 0.02f) col = mix(col, seam, 0.5f);
            float wlim = flerp(a.wr, b.wr, (z - z0) / (z1 - z0 + 1e-3f));
            if (fabsf(ax - wlim) <= 0.5f * tx + 0.006f && z > z0 && z < z1) col = mix(col, seam, 0.55f);
        }
    }
    if (d->boot0 >= 0 && up) {
        float z0 = d->sec[d->boot0].z, z1 = d->sec[d->boot1].z;
        if (z >= z0 - tz && z <= z1 + tz) {
            ASec a = art_prof(d, z0);
            if (fabsf(z - z0) <= 0.5f * tz && ax < a.wb - 0.02f) col = mix(col, seam, 0.65f);
            float wlim = art_prof(d, z).wr;
            if (fabsf(ax - wlim) <= 0.5f * tx + 0.006f && z > z0) col = mix(col, seam, 0.5f);
        }
    }
    if (d->cls >= 1 && d->style == ASTYLE_CAR && d->bonnet0 >= 0 && top && z > d->sec[d->bonnet0].z && z < c->zc) {   /* bonnet louvres */
        float zl = flerp(d->sec[d->bonnet0].z, d->sec[d->bonnet1].z, 0.62f);
        if (ax > 0.22f && ax < 0.52f && z > zl && z < zl + 0.30f && fmodf((z - zl) * 14.0f, 1.0f) < 0.45f) col = RGB(0x0d0d11);
    }
    if (d->roof_scoop != 0.0f && top && fabsf(z - (d->roof_scoop + 0.15f)) < 0.15f && ax < 0.17f) {
        col = (z < d->roof_scoop + 0.03f) ? shade(bodyc, 0.5f) : RGB(0x0b0b0f);
    }

    /* ---- the glass house */
    int glass = 0; float gv = 0.5f;
    if (d->style != ASTYLE_BUS && cabin && up) {
        /* windscreen */
        if (z < c->zrf && c->zrf > c->zc) {
            float tt = (z - c->zc) / (c->zrf - c->zc);
            float hw = flerp(d->sec[d->s_cowl].wb, d->sec[d->s_roof_f].wr, tt) - 0.075f;
            if (tt > 0.05f && tt < 0.96f && ax < hw) { glass = 1; gv = 0.25f + 0.7f * tt; }
        }
        /* rear glass */
        if (!glass && z > c->zrr && c->zbt > c->zrr && !d->rear_glass) {
            float tt = (z - c->zrr) / (c->zbt - c->zrr);
            float hw = flerp(d->sec[d->s_roof_r].wr, d->sec[d->s_boot].wb, tt) - 0.075f;
            if (tt > 0.05f && tt < 0.94f && ax < hw) { glass = 1; gv = 0.9f - 0.65f * tt; }
        }
        /* side windows on the tumblehome */
        if (!glass && (q == 2 || q == 5)) {
            float yb = s.yb, yr = s.yr;
            float yy = fclampf((y - yb) / (yr - yb + 1e-3f), 0, 1);
            if (yr - yb > 0.12f && yy > 0.10f && yy < 0.90f) {
                float zA = flerp(c->zc, c->zrf, yy) + 0.045f;
                float zC = flerp(c->zbt, c->zrr, yy) - 0.05f;
                float zE = d->glass_end != 0.0f ? d->glass_end : zC;
                if (zE > zC) zE = zC;
                int win = z > zA && z < zE;
                if (win && d->cab_pillar > 0 && d->door0 >= 0 && fabsf(z - 0.5f * (c->zd0 + c->zd1)) < d->cab_pillar * 0.5f) win = 0;
                if (win) { glass = 1; gv = yy; }
            }
        }
        if (glass) {
            col = glass_col(c, x, y, z, gv);
            if (d->hmsl && z > c->zrr && c->zbt > c->zrr) {                              /* high-mounted brake lamp along the top of the rear glass */
                float tt = (z - c->zrr) / (c->zbt - c->zrr);
                if (tt > 0.05f && tt < 0.20f && ax < 0.24f) col = tt > 0.09f && tt < 0.17f && ax < 0.22f ? RGB(0xff4038) : RGB(0x300808);
            }
        } else if (up && (q == 2 || q == 5 || top) && !(top && z >= c->zrf && z <= c->zrr)) {
            /* pillars and the black surround of the windows */
            col = mix(RGB(0x181a1f), bodyc, 0.18f);
        }
    }
    if (d->hoops && cabin && top && z > c->zc + 0.35f && z < c->zrr + 0.2f && ax < s.wr - 0.05f) {        /* roadster: open cockpit */
        col = mix(RGB(0x15151a), RGB(0x3a2a22), fclampf(fmodf(z * 6.0f, 1.0f) * 0.4f, 0, 1));
        for (int sd = -1; sd <= 1; sd += 2) {                                                              /* seats and head rests */
            float sx = sd * 0.30f, sz = flerp(c->zc + 0.45f, c->zrr, 0.55f);
            if (fabsf(x - sx) < 0.16f && fabsf(z - sz) < 0.22f) col = RGB(0x58423a);
            if (fabsf(x - sx) < 0.11f && fabsf(z - (sz + 0.28f)) < 0.07f) col = RGB(0x6a4e44);
        }
    }

    /* ---- front end */
    if (nose && kind != 2) {
        float u = (ax - d->hl.x) / (0.5f * d->lamp_w * 1.15f), v = (y - d->hl.y) / (0.5f * d->lamp_h * 1.25f);
        uint32_t hc = head_lamp(c, u, v);
        float gy = s.ys + 0.04f;
        if (hc) col = hc;
        else {
            float tdk = d->tail_dark > 0 ? d->tail_dark : (d->cls == 0 ? 0.10f : 0.14f);
            if (y < d->sec[0].ys + tdk + 0.05f && y > d->sec[0].ys - 0.02f) {                         /* lower intake */
                float ix = ax / (d->sec[1].wf * 0.62f);
                col = ix < 1.0f ? RGB(0x0b0b0e) : RGB(0x16161a);
                if (ix < 1.0f && fmodf(y * 40.0f, 1.0f) < 0.3f) col = RGB(0x24242a);
                if (d->cls >= 1 && fabsf(ax - d->sec[1].wf * 0.80f) < 0.07f && y > gy + 0.02f) col = RGB(0xe9e4c0);   /* fog lamps */
            } else if (y < d->hl.y + 0.02f && y > d->sec[0].ys + tdk + 0.04f && ax < d->sec[1].wf * 0.5f) {  /* grille */
                float gx = d->grille;
                col = RGB(0x101014);
                if (gx == 1.0f && fmodf(y * 38.0f, 1.0f) < 0.35f) col = RGB(0x40454e);
                if (gx == 0.0f && (fmodf(y * 30.0f, 1.0f) < 0.4f) != (fmodf(ax * 30.0f, 1.0f) < 0.4f)) col = RGB(0x353a42);
                if (gx == 2.0f) col = RGB(0x08080a);
                if (gx == 3.0f && fabsf(y - (d->hl.y - 0.04f)) < 0.025f) col = RGB(0xc7ccd3);
                if (fabsf(ax) < 0.03f && y > d->hl.y - 0.14f && y < d->hl.y - 0.06f && gx != 2.0f) col = RGB(0xb9bec6);   /* badge */
            }
            if (ax < 0.26f && fabsf(y - (d->plate_y > 0 ? d->plate_y : d->sec[0].ys + 0.20f)) < 0.065f && d->cls < 1) col = RGB(0xdedbd0);
        }
    }
    /* ---- rear end */
    if (tail && kind != 2) {
        const ASec *ls = &d->sec[lastsec];
        float u = (ax - d->tl.x) / (0.5f * d->lamp_w), v = (y - d->tl.y) / (0.5f * d->lamp_h);
        float tdk = d->tail_dark > 0 ? d->tail_dark : (d->cls == 0 ? 0.12f : d->cls == 1 ? 0.16f : 0.20f);
        float yv = ls->ys + tdk;                                                               /* top of the dark valance */
        uint32_t lc = tail_lamp(c, u, v, 0);
        if (d->tl_style == 2 && fabsf(y - d->tl.y) < 0.5f * d->lamp_h * 0.55f && ax < d->tl.x + 0.5f * d->lamp_w) {      /* full-width strip */
            lc = (ax < 0.07f) ? RGB(0x16090c) : (y > d->tl.y ? RGB(0xff4a44) : RGB(0xe4202a));
            if (ax > d->tl.x - 0.5f * d->lamp_w) lc = tail_lamp(c, u, v, 0) ? tail_lamp(c, u, v, 0) : lc;
        }
        if (lc) col = lc;
        else if (y < yv && y >= ls->ys - 0.01f) {                                              /* valance / diffuser */
            col = RGB(0x1a1a1f);
            if (d->cls >= 1 && ax < s.wb * 0.65f && fmodf(ax * 26.0f, 1.0f) < 0.30f) col = RGB(0x2a2a31);
            if (fabsf(y - yv) <= 0.5f * ty) col = RGB(0x8b9098);                               /* bumper lip highlight */
        } else {
            float py = d->plate_y > 0 ? d->plate_y : ls->ys + tdk + 0.12f;
            float pw = 0.27f, ph = 0.075f;
            if (ax < pw + 0.02f && fabsf(y - py) < ph + 0.02f) {                              /* number plate: frame, tinted panel, blocks */
                col = RGB(0x1c1c20);
                if (ax < pw && fabsf(y - py) < ph) {
                    col = RGB(0xe8e4d4);
                    if (x < -pw + 0.07f) col = RGB(0x2b4ea0);
                    else if (fabsf(y - py) < ph * 0.55f && fmodf((x + pw) * 11.0f, 1.0f) < 0.62f) col = RGB(0x1b1b20);
                }
            }
        }
        if (!lc && fabsf(y - (ls->yb - 0.07f)) <= 0.5f * ty && ax < 0.70f) col = mix(col, seam, 0.55f);       /* tailgate shut line */
        if (!lc && fabsf(y - (ls->ys + tdk + 0.34f)) <= 0.5f * ty * 0.9f && ax < 0.62f) col = shade(col, 0.82f);   /* body crease */
        /* exhaust tips: dark opening on the valance behind each pipe */
        for (int sd = -1; sd <= 1; sd += 2) {
            float ex = sd * d->exh_x, ey = ls->ys + 0.12f, er = (d->exh_r > 0 ? d->exh_r : 0.045f) * (d->exh_style == 2 ? 1.35f : 1.0f);
            float dx = (x - ex) / (er * (d->exh_style == 1 ? 1.6f : 1.0f)), dy = (y - ey) / er;
            if (d->exh_x > 0 && dx * dx + dy * dy < 1.7f && z > ls->z - 0.25f) col = (dx * dx + dy * dy < 0.8f) ? RGB(0x050506) : RGB(0xaeb3bb);
        }
    }

    /* ---- sides: sills, arches and trim */
    if (flank || q == 0 || q == 7) {
        float r2;
        if (in_arch(c, z, y, &r2) && ax > 0.4f * s.wf) {
            if (r2 < 1.0f) col = RGB(0x08080b);
            else col = shade(col, 0.55f);
        }
        if (y < s.ys + 0.075f && !(tail || nose)) col = mix(col, RGB(0x24252a), 0.82f);       /* sill */
        if (d->cls >= 1 && d->style == ASTYLE_CAR && d->door0 >= 0) {                          /* fender vent + rear intake */
            float zv = d->axz[0] + d->wheel_r + 0.20f;
            if (q == 1 && z > zv && z < zv + 0.22f && y > s.yf - 0.09f && y < s.yf + 0.09f && fmodf((z - zv) * 17.0f, 1.0f) < 0.45f) col = RGB(0x0c0c10);
            if (d->cls == 2 && q == 1 && z > c->zd1 + 0.02f && z < c->zd1 + 0.40f && y > s.yf - 0.04f && y < s.yf + 0.18f)
                col = fmodf((z - c->zd1) * 16.0f, 1.0f) < 0.4f ? shade(bodyc, 0.5f) : RGB(0x0b0b0f);
        }
    }
    /* ---- number roundel on the doors (and the bonnet of short-nosed cars) */
    if (d->num > 0 && d->style != ASTYLE_BUS) {
        if ((q == 1 || q == 6) && d->door0 >= 0) {
            float zm = 0.5f * (c->zd0 + c->zd1), ym = 0.5f * (s.ys + s.yb) + 0.02f;
            float dz = (z - zm) / 0.25f, dy = (y - ym) / 0.25f, r2 = dz * dz + dy * dy;
            if (r2 < 1.0f) { col = (c->p->mode == 3 ? RGB(0xf4f1e6) : RGB(0xf6f6f2)); if (r2 > 0.70f) col = shade(c->accent, 0.85f); }
        }
    }
    return col;
}

/* ---------------------------------------------------------------- utility vehicles: vans, trucks, coach */
uint32_t art_util_col(const PC *c, const ATexel *t, int kind)
{
    const VDef *d = c->d;
    /* the cab front and the glass house share the car logic; the box / coach body is painted here */
    float x = t->x, y = t->y, z = t->z, ax = fabsf(x);
    int q = t->quad;
    ASec s = art_prof(d, z);
    int up = (q >= 2 && q <= 5), top = (q == 3 || q == 4);
    float tz = c->tz[kind], ty = c->ty[kind];
    int lastsec = d->nsec - 1;
    int box = d->style == ASTYLE_BOX || d->style == ASTYLE_TRAILER;
    float zbox = box ? d->sec[d->s_boot].z : -1e9f;
    uint32_t col = art_car_col(c, t, kind);
    if (q == 8) return col;
    int inbox = box && z > zbox + 0.02f;
    if (inbox) {
        /* cargo box: panel colour, ribs, a livery band, rear doors */
        col = shade(c->body, top ? 1.02f : 0.80f + 0.22f * fclampf((y - s.ys) / (s.yr - s.ys), 0, 1));
        if (d->style == ASTYLE_TRAILER && y < s.ys + 0.10f) return RGB(0x1b1b20);
        int sideq = (q == 1 || q == 2 || q == 5 || q == 6);
        if (sideq) {
            float h = (y - s.ys) / (s.yr - s.ys);
            if (fmodf((z + 40.0f) * 1.25f, 1.0f) < 0.5f * tz * 1.25f + 0.012f) col = shade(col, 0.82f);          /* vertical ribs */
            if (h > 0.30f && h < 0.55f) col = shade(c->stripe, 0.95f);                                           /* livery band */
            if (h > 0.60f && h < 0.64f) col = shade(c->accent, 0.95f);
            if (d->style == ASTYLE_BOX && ax > 0.0f && z > zbox + 1.0f && z < zbox + 3.4f && h > 0.66f && h < 0.92f) {   /* a painted emblem: two bars and a disc */
                float zc2 = zbox + 2.2f;
                if (fabsf(z - zc2) < 0.55f && fabsf(h - 0.79f) < 0.07f) col = shade(c->accent, 1.0f);
                if ((z - zc2) * (z - zc2) + (h - 0.79f) * (h - 0.79f) * 4.0f < 0.20f) col = shade(c->stripe, 1.05f);
            }
        }
        if (top) { if (fmodf((z + 40.0f) * 2.0f, 1.0f) < 0.15f) col = shade(col, 0.88f); }
        /* rear doors */
        if (z > d->sec[lastsec - 1].z - 0.03f) {
            col = shade(c->body, 0.88f);
            if (fabsf(x) <= 0.5f * tz + 0.008f || fabsf(x) <= 0.5f * ty * 0.0f) col = RGB(0x1c1c20);                  /* door gap */
            if (ax > 0.06f && ax < 0.12f && y > s.ys + 0.9f && y < s.ys + 1.5f) col = RGB(0xb9bec6);                   /* handles */
            for (int sd = -1; sd <= 1; sd += 2) { if (fabsf(ax - 0.95f) < 0.04f) col = RGB(0x22232a); }
            if (y < s.ys + 0.55f) col = RGB(0x2a2b31);                                                           /* bumper beam */
            if (fabsf(y - (s.ys + 0.58f)) <= 0.5f * ty) col = RGB(0xc8ccd2);
            if (fabsf(y - (s.ys + 1.25f)) < 0.04f) col = shade(c->stripe, 0.95f);
            float u = (ax - d->tl.x) / (0.5f * d->lamp_w), v = (y - d->tl.y) / (0.5f * d->lamp_h);
            uint32_t lc = tail_lamp(c, u, v, 0);
            if (lc) col = lc;
        }
    }
    if (d->style == ASTYLE_BUS) {
        /* the coach: a window band, a roof hatch, a big rear window and a destination board in front */
        int sideq = (q == 1 || q == 2 || q == 5 || q == 6);
        if (!(z < d->sec[1].z + 0.02f) && !(z > d->sec[lastsec - 1].z - 0.02f)) {
            if (sideq) {
                float yw0 = s.ys + 1.10f, yw1 = s.ys + 2.10f;
                if (y > yw0 && y < yw1) {
                    col = glass_col(c, x, y, z, (y - yw0) / (yw1 - yw0));
                    if (fmodf((z + 40.0f) * 1.1f, 1.0f) < 0.10f + 0.5f * tz) col = shade(c->body, 0.78f);      /* window pillars */
                }
                if (y > yw1 && y < yw1 + 0.35f) col = shade(c->stripe, 0.95f);
                if (y > s.ys + 0.45f && y < s.ys + 0.62f) col = shade(c->stripe, 0.9f);
                if (z > c->zd0 && z < c->zd1 + 1.4f && y > s.ys + 0.25f && y < yw1) {                            /* the door */
                    col = shade(c->body, 0.7f);
                    if (y > s.ys + 0.9f) col = glass_col(c, x, y, z, 0.5f);
                    if (fabsf(z - (c->zd0 + 0.65f)) < 0.04f) col = RGB(0x15151a);
                }
                float r2;
                if (in_arch(c, z, y, &r2) && ax > 0.4f * s.wf) col = r2 < 1.0f ? RGB(0x08080b) : shade(col, 0.55f);
            }
            if (top && fabsf(z - 0.5f * (d->sec[1].z + d->sec[lastsec - 1].z)) < 0.9f && ax < 0.45f) col = shade(c->body, 1.15f);
        }
    }
    (void)up; (void)ty;
    return col;
}

/* ---------------------------------------------------------------- tiles */
static void paint_rim(const VDef *d, PG_Image *im)
{
    int n = im->w;
    float R = (float)n * 0.5f, cx = R, cy = R;
    int style = d->rim_style;
    uint32_t sil = RGB(0xe9ecf0), sil2 = RGB(0xb4bac4), lip = RGB(0xd6dae0);
    if (style == 1) { sil = RGB(0x7d848f); sil2 = RGB(0x555b66); lip = RGB(0x9aa1ac); }          /* gunmetal */
    if (style == 3) { sil = RGB(0xe6c25a); sil2 = RGB(0xb08a2a); lip = RGB(0xf0d98a); }          /* gold mesh */
    if (style == 4) { sil = RGB(0x2e3036); sil2 = RGB(0x1e2024); lip = RGB(0x8f959f); }          /* black with a polished lip */
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++) {
            float dx = ((float)i + 0.5f - cx) / R, dy = ((float)j + 0.5f - cy) / R, r = sqrtf(dx * dx + dy * dy);
            uint32_t col = RGB(0x101013);
            if (r < 1.0f && r >= 0.86f) col = mix(RGB(0x0d0d10), RGB(0x24242a), (1.0f - r) * 3.0f + (dy < 0 ? 0.25f : 0));   /* sidewall */
            else if (r < 0.86f && r >= 0.80f) col = RGB(0x2e3036);                                                           /* tyre bead */
            else if (r < 0.80f && r >= 0.66f) col = mix(lip, sil2, (dy + 1.0f) * 0.5f);                                       /* rim lip */
            else if (r < 0.66f) col = mix(RGB(0x2b2e35), RGB(0x14161a), r);                                                  /* dish: brake disc */
            im->px[j * n + i] = col;
        }
    if (n >= 12) {                                                                                   /* brake caliper behind the spokes */
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) {
                float dx = ((float)i + 0.5f - cx) / R, dy = ((float)j + 0.5f - cy) / R, r = sqrtf(dx * dx + dy * dy);
                float a = atan2f(dy, dx);
                if (r > 0.30f && r < 0.62f && a > 0.15f && a < 1.05f) im->px[j * n + i] = RGB(0xc2202a);
            }
    }
    int spokes = style == 0 ? 5 : style == 1 ? 6 : style == 2 ? 3 : style == 3 ? 10 : 0;
    float th = style == 2 ? 2.8f : style == 3 ? 1.1f : style == 1 ? 1.5f : 2.0f;
    th *= (float)n / 16.0f;
    for (int k = 0; k < spokes; k++) {
        float a = (float)k * PG_TAU / (float)spokes + 0.3f;
        pg_img_line(im, cx, cy, cx + cosf(a) * R * 0.74f, cy + sinf(a) * R * 0.74f, th, k & 1 ? sil2 : sil);
    }
    if (style == 4) {
        pg_img_disc(im, cx, cy, R * 0.66f, sil);
        for (int k = 0; k < 5; k++) { float a = (float)k * PG_TAU / 5.0f; pg_img_disc(im, cx + cosf(a) * R * 0.42f, cy + sinf(a) * R * 0.42f, R * 0.12f, RGB(0x090a0c)); }
        pg_img_ring(im, cx, cy, R * 0.66f, 1.0f, lip);
    }
    pg_img_disc(im, cx, cy, R * 0.20f, lip);
    pg_img_disc(im, cx, cy, R * 0.09f, RGB(0x2a2c33));
}

static void paint_tiles(const PC *c, PG_Image *sheet)
{
    const ALayout *L = c->d->lay;
    PG_Image *im = pg_img_new(L->rim.w, L->rim.h, RGB(0x16161a));
    paint_rim(c->d, im); blit(sheet, im, L->rim.x, L->rim.y); pg_img_free(im);
    im = pg_img_new(L->tread.w, L->tread.h, RGB(0x151518));                    /* tread: transverse blocks and a centre rib */
    for (int i = 0; i < L->tread.w; i++)
        for (int j = 0; j < L->tread.h; j++) {
            uint32_t col = RGB(0x17171b);
            if ((j & 3) == 1) col = RGB(0x09090b);
            if (i > L->tread.w / 2 - 2 && i < L->tread.w / 2 + 1) col = RGB(0x222227);
            if (((i + (j >> 2) * 3) % 5) == 0) col = shade(col, 0.7f);
            im->px[j * L->tread.w + i] = col;
        }
    blit(sheet, im, L->tread.x, L->tread.y); pg_img_free(im);
    /* dark tile: exposed structure: steel with ribs and a little rust (and carbon weave for wings) */
    im = pg_img_new(L->dark.w, L->dark.h, RGB(0x1a1c22));
    for (int j = 0; j < L->dark.h; j++)
        for (int i = 0; i < L->dark.w; i++) {
            uint32_t col = ((i + j) & 1) ? RGB(0x1d1f26) : RGB(0x14151a);
            if ((i % 6) == 0) col = RGB(0x2c2f38);
            if (hf((uint32_t)(i * 31 + j * 17 + 5)) > 0.93f) col = RGB(0x4a3426);
            im->px[j * L->dark.w + i] = col;
        }
    blit(sheet, im, L->dark.x, L->dark.y); pg_img_free(im);
    im = pg_img_new(L->floor.w, L->floor.h, RGB(0x1d1d22));
    for (int j = 0; j < L->floor.h; j++)
        for (int i = 0; i < L->floor.w; i++) {
            uint32_t col = RGB(0x1d1d22);
            if (j == L->floor.h / 2) col = RGB(0x121215);
            if ((i % 7) == 3) col = RGB(0x2a2a31);
            if (hf((uint32_t)(i * 13 + j * 71 + 9)) > 0.9f) col = RGB(0x33302c);
            im->px[j * L->floor.w + i] = col;
        }
    blit(sheet, im, L->floor.x, L->floor.y); pg_img_free(im);
    im = pg_img_new(L->swatch.w, L->swatch.h, c->body);
    pg_img_gradient_v(im, 0, 0, L->swatch.w, L->swatch.h, shade(c->body, 1.15f), shade(c->body, 0.80f));
    blit(sheet, im, L->swatch.x, L->swatch.y); pg_img_free(im);
    im = pg_img_new(L->chrome.w, L->chrome.h, RGB(0xc0c4cc));                  /* chrome: bright top, dark horizon, light bottom */
    for (int j = 0; j < L->chrome.h; j++) {
        float t = (float)j / (float)(L->chrome.h - 1);
        uint32_t col = t < 0.35f ? mix(RGB(0xf4f6f8), RGB(0x9aa0aa), t / 0.35f) : t < 0.55f ? RGB(0x2a2d33) : mix(RGB(0x70767f), RGB(0xd2d6dc), (t - 0.55f) / 0.45f);
        for (int i = 0; i < L->chrome.w; i++) im->px[j * L->chrome.w + i] = col;
    }
    blit(sheet, im, L->chrome.x, L->chrome.y); pg_img_free(im);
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
    c.zd0 = d->door0 >= 0 ? d->sec[d->door0].z : 0; c.zd1 = d->door0 >= 0 ? d->sec[d->door1].z : 0;
    c.body = RGB(ap->body); c.stripe = RGB(ap->stripe); c.accent = RGB(ap->accent); c.roof = ap->roof ? RGB(ap->roof) : 0;
    c.floorc = RGB(0x17171b);
    for (int k = 0; k < 5; k++) {                                         /* world size of one texel along the island axes */
        ARect r = art_rect(L, k);
        c.tz[k] = k <= 1 ? c.Lz / (float)r.w : k == 2 ? c.Lz / (float)r.h : 0.02f;
        c.tx[k] = k == 2 || k >= 3 ? 2.0f * m->wm / (float)r.w : 0.02f;
        c.ty[k] = m->hs / (float)r.h;
        if (k == 2) c.ty[k] = 0.02f;
        if (k >= 3) c.tz[k] = 0.02f;
    }
    PG_Image *sheet = pg_img_new(L->w, L->h, shade(c.body, 0.8f));
    for (int k = 0; k < 5; k++) {
        ARect r = art_rect(L, k);
        PG_Image *im = pg_img_new(r.w, r.h, c.body);
        for (int j = 0; j < r.h; j++)
            for (int i = 0; i < r.w; i++) {
                const ATexel *t = &m->bake[k][j * r.w + i];
                uint32_t col;
                if (!t->ok) col = shade(c.body, 0.55f);
                else if (d->style == ASTYLE_CAR || d->style == ASTYLE_TAXI || d->style == ASTYLE_PICKUP) col = art_car_col(&c, t, k);
                else col = art_util_col(&c, t, k);
                im->px[j * r.w + i] = col;
            }
        if (k <= 1 && d->num > 0 && d->door0 >= 0 && d->style != ASTYLE_BUS) {             /* the number in the door roundel */
            float zm = 0.5f * (c.zd0 + c.zd1);
            ASec mm = art_prof(d, zm);
            float u = (zm - m->zmin) / c.Lz;
            if (k == 1) u = 1.0f - u;
            int px = (int)(u * (float)r.w) - 2, py = (int)((1.0f - (0.5f * (mm.ys + mm.yb) + 0.02f) / m->hs) * (float)r.h) - 3;
            char nb[2] = { (char)('0' + d->num % 10), 0 };
            pg_img_text(im, px, py, 1, RGB(0x16161c), nb);
        }
        blit(sheet, im, r.x, r.y);
        pg_img_free(im);
    }
    paint_tiles(&c, sheet);
    pg_img_noise(sheet, 3, (uint32_t)(d->num * 31 + variant * 7 + 3));
    return sheet;
}
