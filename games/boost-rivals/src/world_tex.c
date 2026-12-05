/* world_tex.c - the world's own texture sheets, all painted at init and 15-bit dithered:
 *   w1  road, markings, kerb, barriers, concrete, tunnel wall, lamp strip, gravel
 *   w2  ground materials (grass, rock, sand, snow, pavement, forest, dam, water, sea, valley ...)
 *   bld eight lit building facades (city), 32 x 64 each
 *   sgn neon panels (abstract colour art) and pictogram road signs (no words, no brands)
 *   sky star field, city skyline strip, mountain ridge strip (alpha cut-outs)
 * Nothing here runs per frame. */
#include "world.h"

static WTex tex;
static int  done;
static struct { int x, y, w, h; } r1[W1_COUNT], rs[WS_COUNT];

const WTex *w_tex(void) { return &tex; }

static BR_UV uv_of(int x, int y, int w, int h)
{
    BR_UV u = { ((float)x + 0.5f) / 128.0f, ((float)y + 0.5f) / 128.0f, ((float)(x + w) - 0.5f) / 128.0f, ((float)(y + h) - 0.5f) / 128.0f };
    return u;
}
BR_UV w1_uv(int id) { id = id < 0 || id >= W1_COUNT ? 0 : id; return uv_of(r1[id].x, r1[id].y, r1[id].w, r1[id].h); }
BR_UV ws_uv(int id) { id = id < 0 || id >= WS_COUNT ? 0 : id; return uv_of(rs[id].x, rs[id].y, rs[id].w, rs[id].h); }

/* ---------------------------------------------------------------- helpers */
static uint32_t rgb(uint32_t c) { return PG_RGB24(c); }
static uint32_t hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static float hf(uint32_t x) { return (float)(hsh(x) & 0xFFFF) / 65535.0f; }

static PG_Image *scratch(int w, int h, uint32_t fill) { return pg_img_new(w, h, fill); }
static void blit(PG_Image *dst, const PG_Image *src, int dx, int dy)
{
    for (int j = 0; j < src->h; j++)
        for (int i = 0; i < src->w; i++) {
            int x = dx + i, y = dy + j;
            if (x < 0 || y < 0 || x >= dst->w || y >= dst->h) continue;
            dst->px[y * dst->w + x] = src->px[j * src->w + i];
        }
}
static void blotch(PG_Image *im, uint32_t col, float amt, int count, int rmin, int rmax, uint32_t seed)
{
    for (int i = 0; i < count; i++) {
        float cx = hf(seed + (uint32_t)i * 7u) * (float)im->w, cy = hf(seed + (uint32_t)i * 7u + 3u) * (float)im->h;
        float r = (float)rmin + hf(seed + (uint32_t)i * 7u + 5u) * (float)(rmax - rmin);
        pg_img_disc(im, cx, cy, r, pg_argb_scale(col, 1.0f + (hf(seed + (uint32_t)i * 13u) - 0.5f) * 2.0f * amt));
    }
}
static void put(PG_Image *sheet, PG_Image *im, int x, int y, int *rx, int *ry, int *rw, int *rh)
{
    blit(sheet, im, x, y);
    *rx = x; *ry = y; *rw = im->w; *rh = im->h;
    pg_img_free(im);
}
#define P1(id_, px_, py_, im_) put(s1, im_, px_, py_, &r1[id_].x, &r1[id_].y, &r1[id_].w, &r1[id_].h)
#define PS(id_, px_, py_, im_) put(sg, im_, px_, py_, &rs[id_].x, &rs[id_].y, &rs[id_].w, &rs[id_].h)

/* ---------------------------------------------------------------- w1: road, kerb, barrier ... */
static PG_Tex paint_w1(void)
{
    PG_Image *s1 = pg_img_new(128, 128, rgb(0x808080)), *im;
    im = scratch(64, 32, rgb(0x55565D));                                   /* asphalt: fine grain, no painted lines */
    pg_img_gradient_v(im, 0, 0, 64, 32, rgb(0x57585F), rgb(0x505158));
    blotch(im, rgb(0x55565D), 0.07f, 24, 2, 6, 11);
    pg_img_noise(im, 11, 3);
    for (int j = 0; j < 32; j += 11) pg_img_rect(im, 1 + (int)(hsh((uint32_t)j) % 60u), j, 3, 1, PG_ARGB(36, 0, 0, 0));
    P1(W1_ASPHALT, 0, 0, im);
    im = scratch(8, 8, rgb(0xEDEDE6)); P1(W1_WHITE, 64, 0, im);
    im = scratch(8, 8, rgb(0xF0B820)); P1(W1_YELLOW, 72, 0, im);
    im = scratch(8, 8, rgb(0x55565D));                                      /* double centre line */
    pg_img_rect(im, 0, 0, 2, 8, rgb(0xF0B820)); pg_img_rect(im, 6, 0, 2, 8, rgb(0xF0B820));
    P1(W1_DBL, 80, 0, im);
    im = scratch(24, 32, rgb(0x4A4B50));                                    /* kerb: 12 px of red/white rumble stripe, 12 px shoulder */
    for (int j = 0; j < 32; j++) pg_img_rect(im, 0, j, 12, 1, ((j / 8) & 1) ? rgb(0xEFEFE8) : rgb(0xD0301F));
    pg_img_rect(im, 11, 0, 1, 32, PG_ARGB(90, 0, 0, 0));
    blotch(im, rgb(0x4A4B50), 0.1f, 8, 2, 4, 21);
    pg_img_noise(im, 8, 5);
    P1(W1_KERB, 88, 0, im);
    im = scratch(16, 32, rgb(0xB5BEC4));                                    /* W-beam: u = height */
    pg_img_rect(im, 0, 0, 4, 32, rgb(0x6C7378)); pg_img_rect(im, 4, 0, 9, 32, rgb(0xBCC5CB));
    pg_img_rect(im, 6, 0, 1, 32, rgb(0xE2E8EC)); pg_img_rect(im, 10, 0, 1, 32, rgb(0x8A949A)); pg_img_rect(im, 13, 0, 3, 32, rgb(0x8E979D));
    for (int p = 0; p < 2; p++) { pg_img_rect(im, 0, p * 16 + 1, 16, 2, rgb(0x4D5358)); pg_img_rect(im, 7, p * 16 + 5, 3, 2, rgb(0xFF8A1E)); }
    pg_img_noise(im, 7, 9);
    P1(W1_BARRIER, 0, 32, im);
    im = scratch(16, 32, rgb(0xB9B5AB));                                    /* jersey barrier: sloped shoulder */
    pg_img_gradient_v(im, 0, 0, 16, 32, rgb(0x8F8B82), rgb(0xCBC7BC));
    pg_img_rect(im, 3, 0, 1, 32, PG_ARGB(70, 255, 255, 255));
    for (int j = 0; j < 32; j += 16) pg_img_rect(im, 0, j, 16, 1, PG_ARGB(90, 20, 20, 20));
    pg_img_rect(im, 11, 0, 4, 32, rgb(0xD8D2C0));
    pg_img_noise(im, 8, 7);
    P1(W1_JERSEY, 16, 32, im);
    im = scratch(32, 32, rgb(0xB8B3A8));                                    /* concrete */
    blotch(im, rgb(0xB8B3A8), 0.1f, 14, 3, 7, 31);
    for (int j = 7; j < 32; j += 8) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(70, 40, 40, 40));
    pg_img_rect(im, 15, 0, 1, 32, PG_ARGB(50, 40, 40, 40));
    pg_img_noise(im, 9, 4);
    P1(W1_CONCRETE, 32, 32, im);
    im = scratch(32, 32, rgb(0xA79B7A));                                    /* tunnel wall: tiles, soot, amber guide stripe */
    pg_img_gradient_v(im, 0, 0, 32, 32, rgb(0xC2B58E), rgb(0x7A7056));
    for (int j = 0; j < 32; j += 8) pg_img_rect(im, 0, j, 32, 1, PG_ARGB(70, 30, 25, 15));
    for (int i = 0; i < 32; i += 8) pg_img_rect(im, i, 0, 1, 32, PG_ARGB(60, 30, 25, 15));
    pg_img_rect(im, 0, 26, 32, 2, rgb(0xE0A030));
    pg_img_noise(im, 9, 6);
    P1(W1_TUNNEL, 64, 32, im);
    im = scratch(16, 16, rgb(0xFFE9A8));
    pg_img_gradient_v(im, 0, 0, 16, 16, rgb(0xFFF6D6), rgb(0xFFD27A));
    P1(W1_LAMP, 96, 32, im);
    im = scratch(32, 32, rgb(0x8A8174));                                    /* gravel run-off */
    blotch(im, rgb(0x8A8174), 0.22f, 44, 1, 3, 91);
    blotch(im, rgb(0xB8AE98), 0.12f, 20, 1, 2, 93);
    pg_img_noise(im, 14, 8);
    P1(W1_GRAVEL, 0, 64, im);
    pg_img_ps1(s1);
    PG_Tex t = pg3d_texture(s1);
    pg_img_free(s1);
    return t;
}

/* ---------------------------------------------------------------- neon panels and pictogram signs */
static PG_Image *neon(int v)
{
    static const uint32_t a[8] = { 0xFF3FA8, 0x2FD8FF, 0xFFB020, 0x6CFF7A, 0xB46CFF, 0xFF5A3C, 0x3FFFD0, 0xFFE63C };
    static const uint32_t b[8] = { 0x2FD8FF, 0xFF3FA8, 0xB46CFF, 0xFFB020, 0x2FD8FF, 0xFFE63C, 0xFF3FA8, 0xFF5A3C };
    PG_Image *im = scratch(32, 32, rgb(0x0C0A18));
    uint32_t ca = rgb(a[v]), cb = rgb(b[v]);
    switch (v & 3) {
    case 0: for (int k = 0; k < 4; k++) pg_img_ring(im, 16, 16, 4.0f + 3.4f * (float)k, 1.6f, k & 1 ? cb : ca); break;
    case 1: for (int k = 0; k < 6; k++) pg_img_rect(im, 3 + k * 5, 4 + (k & 1) * 4, 3, 24 - (k & 1) * 8, k & 1 ? cb : ca); break;
    case 2: pg_img_star(im, 16, 16, 13, 5, 6, 0.3f, ca); pg_img_disc(im, 16, 16, 4, cb); break;
    default: for (int k = 0; k < 5; k++) pg_img_line(im, 2, 6 + (float)k * 5, 30, 26 - (float)k * 4, 1.8f, k & 1 ? cb : ca); break;
    }
    pg_img_frame(im, 0, 0, 32, 32, 2, v & 1 ? ca : cb);
    return im;
}

static PG_Image *picto(int v)
{
    PG_Image *im = scratch(32, 32, rgb(v == WS_PICT_WAVES - WS_PICT_RIGHT ? 0x0F5A7A : v == WS_PICT_PEAKS - WS_PICT_RIGHT ? 0x2A5A34 : 0x1B4F9E));
    uint32_t w = rgb(0xF4F4F0), y = rgb(0xFFC81E);
    pg_img_frame(im, 0, 0, 32, 32, 2, w);
    switch (v) {
    case 0: pg_img_line(im, 9, 26, 9, 14, 3.2f, w); pg_img_line(im, 9, 14, 22, 8, 3.2f, w); pg_img_star(im, 24, 7, 6, 2.5f, 3, 0.5f, w); break;      /* right bend */
    case 1: pg_img_line(im, 23, 26, 23, 14, 3.2f, w); pg_img_line(im, 23, 14, 10, 8, 3.2f, w); pg_img_star(im, 8, 7, 6, 2.5f, 3, 0.5f, w); break;      /* left bend  */
    case 2: pg_img_rect(im, 6, 12, 20, 14, rgb(0x0A1830)); pg_img_disc(im, 16, 14, 10, rgb(0x0A1830)); pg_img_ring(im, 16, 14, 11, 2.2f, w); pg_img_rect(im, 3, 25, 26, 2, w); break;   /* tunnel arch */
    case 3: pg_img_line(im, 10, 27, 10, 18, 3, w); pg_img_line(im, 10, 18, 22, 13, 3, w); pg_img_line(im, 22, 13, 22, 5, 3, w); pg_img_star(im, 22, 4, 5, 2, 3, 0.5f, w); break;           /* S bend */
    case 4: pg_img_line(im, 5, 8, 27, 24, 3, w); pg_img_rect(im, 4, 25, 24, 2, w); pg_img_disc(im, 24, 10, 3, y); break;                         /* downhill */
    case 5: pg_img_rect(im, 3, 20, 26, 3, w); for (int k = 0; k < 3; k++) pg_img_ring(im, 8.0f + (float)k * 8.0f, 24, 7, 1.6f, w); pg_img_rect(im, 7, 8, 2, 12, w); pg_img_rect(im, 23, 8, 2, 12, w); break;   /* bridge */
    case 6: for (int k = 0; k < 3; k++) { for (int i = 3; i < 29; i += 6) pg_img_line(im, (float)i, 9 + (float)k * 7, (float)i + 3, 6 + (float)k * 7, 1.8f, w); } break;       /* waves */
    default: pg_img_star(im, 11, 22, 12, 4, 3, 0.0f, w); pg_img_star(im, 21, 24, 9, 3, 3, 0.0f, rgb(0xDDE6F0)); pg_img_disc(im, 25, 7, 3, y); break;                             /* peaks */
    }
    return im;
}

static PG_Tex paint_sgn(void)
{
    PG_Image *sg = pg_img_new(128, 128, rgb(0x101018)), *im;
    for (int v = 0; v < 8; v++) { im = neon(v); PS(WS_NEON0 + v, (v & 3) * 32, (v >> 2) * 32, im); }
    for (int v = 0; v < 8; v++) { im = picto(v); PS(WS_PICT_RIGHT + v, (v & 3) * 32, 64 + (v >> 2) * 32, im); }
    pg_img_ps1(sg);
    PG_Tex t = pg3d_texture(sg);
    pg_img_free(sg);
    return t;
}

int w_tex_init(void)
{
    if (done) return 0;
    tex.w1 = paint_w1();
    tex.sgn = paint_sgn();
    w_tex_env_init();
    w_tex_road_init(&tex);
    done = 1;
    return 0;
}
