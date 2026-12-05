/* world_tex_road.c - road surface textures, painted once at init:
 *   rd0  two lane-wide asphalt tiles (128 x 64 each: one lane is 3.6 m, one near cell 3 m, so a texel is about 3 x 5 cm), with
 *        tyre-darkened wheel tracks, an oil line, aggregate grain, patches, cracks and tar seams
 *   rd1  the same two tiles box-filtered down (64x32, 32x16, 16x8) for the middle and far road, so distant asphalt never shimmers
 *   rdc  decals with alpha: manhole, drain, oil stain, patch, arrow, hatching, skid streaks
 *   wm   worn lane paint, rumble kerb, W-beam guard rail with posts, jersey barrier, gravel (all alpha cut-outs where paint is chipped)
 * Nothing here runs per frame. */
#include "world.h"

static struct { int x, y, w, h; } rr[4][2], rdc_r[WD_COUNT], wm_r[WM_COUNT];

static BR_UV uvr(int x, int y, int w, int h)
{
    BR_UV u = { ((float)x + 0.5f) / 128.0f, ((float)y + 0.5f) / 128.0f, ((float)(x + w) - 0.5f) / 128.0f, ((float)(y + h) - 0.5f) / 128.0f };
    return u;
}
BR_UV wr_uv(int lod, int var) { lod = lod < 0 ? 0 : lod > 3 ? 3 : lod; var &= 1; return uvr(rr[lod][var].x, rr[lod][var].y, rr[lod][var].w, rr[lod][var].h); }
BR_UV wd_uv(int id) { id = id < 0 || id >= WD_COUNT ? 0 : id; return uvr(rdc_r[id].x, rdc_r[id].y, rdc_r[id].w, rdc_r[id].h); }
BR_UV wm_uv(int id) { id = id < 0 || id >= WM_COUNT ? 0 : id; return uvr(wm_r[id].x, wm_r[id].y, wm_r[id].w, wm_r[id].h); }

/* ---------------------------------------------------------------- small painters */
static float smooth(float t) { return t * t * (3.0f - 2.0f * t); }

/* value noise that tiles over (w, h): lattice of `cell` pixels */
static float tnoise(uint32_t seed, int x, int y, int w, int h, int cell)
{
    int gw = w / cell, gh = h / cell;
    float fx = (float)x / (float)cell, fy = (float)y / (float)cell;
    int x0 = (int)fx, y0 = (int)fy;
    float tx = smooth(fx - (float)x0), ty = smooth(fy - (float)y0);
    int xa = x0 % gw, xb = (x0 + 1) % gw, ya = y0 % gh, yb = (y0 + 1) % gh;
    float a = w_hf(seed + (uint32_t)(xa * 977 + ya * 131)), b = w_hf(seed + (uint32_t)(xb * 977 + ya * 131));
    float c = w_hf(seed + (uint32_t)(xa * 977 + yb * 131)), d = w_hf(seed + (uint32_t)(xb * 977 + yb * 131));
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}

static void px_mul(PG_Image *im, int x, int y, float k)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
    uint32_t c = im->px[y * im->w + x];
    int r = (int)(((c >> 16) & 255) * k), g = (int)(((c >> 8) & 255) * k), b = (int)((c & 255) * k);
    im->px[y * im->w + x] = (c & 0xFF000000u) | ((uint32_t)(r > 255 ? 255 : r) << 16) | ((uint32_t)(g > 255 ? 255 : g) << 8) | (uint32_t)(b > 255 ? 255 : b);
}
static void px_add(PG_Image *im, int x, int y, int k)
{
    if (x < 0 || y < 0 || x >= im->w || y >= im->h) return;
    uint32_t c = im->px[y * im->w + x];
    int r = (int)((c >> 16) & 255) + k, g = (int)((c >> 8) & 255) + k, b = (int)(c & 255) + k;
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    im->px[y * im->w + x] = (c & 0xFF000000u) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

/* a wandering crack: dark core, light lip on one side */
static void crack(PG_Image *im, int x, int y, int steps, int dx, int dy, uint32_t seed, float dark)
{
    float fx = (float)x, fy = (float)y;
    for (int i = 0; i < steps; i++) {
        int ix = (int)fx, iy = (int)fy;
        if (ix < 3 || iy < 2 || ix > im->w - 4 || iy > im->h - 3) break;
        px_mul(im, ix, iy, dark); px_mul(im, ix + (dx == 0), iy + (dy == 0), dark + 0.18f);
        px_add(im, ix - (dx == 0), iy - (dy == 0), 9);
        float j = w_hf(seed + (uint32_t)i * 17u) - 0.5f;
        fx += (float)dx * (0.7f + 0.5f * w_hf(seed + (uint32_t)i * 5u)) + (dy != 0 ? j * 1.8f : 0.0f);
        fy += (float)dy * (0.7f + 0.5f * w_hf(seed + (uint32_t)i * 5u)) + (dx != 0 ? j * 1.8f : 0.0f);
        if (w_hf(seed + (uint32_t)i * 29u) < 0.06f) {          /* a branch */
            crack(im, (int)fx, (int)fy, 6 + (int)(w_hf(seed + (uint32_t)i) * 8.0f), dy != 0 ? (w_hf(seed + (uint32_t)i * 3u) < 0.5f ? -1 : 1) : dx, dx != 0 ? (w_hf(seed + (uint32_t)i * 3u) < 0.5f ? -1 : 1) : dy, seed + 91u + (uint32_t)i, dark + 0.1f);
        }
    }
}

/* one lane of asphalt, 128 x 64; var 0 = worn but clean, var 1 = patched and cracked */
static PG_Image *paint_lane(int var, uint32_t seed)
{
    const int W = 128, H = 64;
    PG_Image *im = pg_img_new(W, H, 0xFF7C7C78u);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float xm = ((float)x + 0.5f - 0.5f * (float)W) / 35.6f;                         /* metres from the lane centre */
            float L = 126.0f;
            L += (tnoise(seed, x, y, W, H, 32) - 0.5f) * 20.0f + (tnoise(seed + 7u, x, y, W, H, 16) - 0.5f) * 14.0f + (tnoise(seed + 13u, x, y, W, H, 4) - 0.5f) * 8.0f;
            float tr = fabsf(xm) - 0.85f;
            L -= 34.0f * expf(-tr * tr / 0.06f);                                           /* tyre-darkened wheel tracks */
            L += 8.0f * expf(-xm * xm / 0.12f);                                             /* lighter between them */
            L -= 14.0f * expf(-xm * xm / 0.004f) * (0.35f + tnoise(seed + 3u, x, y, W, H, 16));    /* oil drip line */
            if (fabsf(xm) > 1.5f) L += 7.0f;                                                /* untravelled lane edge */
            uint32_t h = w_hsh(seed * 7919u + (uint32_t)(y * W + x));
            float g = (float)(h & 255u) / 255.0f;
            if (g < 0.075f) L += 18.0f + 22.0f * ((float)((h >> 8) & 255u) / 255.0f);        /* pale aggregate */
            else if (g > 0.90f) L -= 20.0f + 24.0f * ((float)((h >> 8) & 255u) / 255.0f);    /* tar pits */
            L += ((float)((h >> 16) & 15u) - 7.5f) * 1.1f;
            if (L < 20) L = 20;
            if (L > 235) L = 235;
            im->px[y * W + x] = PG_ARGB(255, (int)(L * 1.02f), (int)(L * 0.99f), (int)(L * 0.94f));
        }
    if (var == 0) {
        crack(im, 30 + (int)(w_hf(seed + 41u) * 40.0f), 6, 52, 0, 1, seed + 2u, 0.62f);
        crack(im, 96, 40, 30, 1, 0, seed + 9u, 0.7f);
    } else {
        /* a rectangular patch of newer, darker tarmac with a seam line round it */
        int px0 = 10, py0 = 12, pw = 62, ph = 30;
        for (int y = py0; y < py0 + ph; y++)
            for (int x = px0; x < px0 + pw; x++) {
                px_mul(im, x, y, 0.88f);
                if (x == px0 || x == px0 + pw - 1 || y == py0 || y == py0 + ph - 1) px_mul(im, x, y, 0.80f);
            }
        for (int x = 4; x < W - 4; x++) { int yy = 52 + (int)(2.5f * sinf((float)x * 0.21f) + 1.5f * sinf((float)x * 0.57f)); px_mul(im, x, yy, 0.42f); px_mul(im, x, yy + 1, 0.62f); }   /* tar snake */
        crack(im, 88, 8, 46, 0, 1, seed + 5u, 0.58f);
        crack(im, 108, 30, 26, -1, 0, seed + 21u, 0.62f);
        crack(im, 20, 50, 20, 0, -1, seed + 31u, 0.62f);
        for (int k = 0; k < 6; k++) {                                                        /* tiny potholes and stains */
            int cx = 8 + (int)(w_hf(seed + 61u + (uint32_t)k) * 112.0f), cy = 6 + (int)(w_hf(seed + 71u + (uint32_t)k) * 52.0f);
            for (int j = -2; j <= 2; j++) for (int i = -3; i <= 3; i++) if (i * i + j * j * 2 < 8) px_mul(im, cx + i, cy + j, 0.58f);
        }
    }
    return im;
}

static PG_Image *halve(const PG_Image *s)
{
    PG_Image *d = pg_img_new(s->w / 2, s->h / 2, 0xFF000000u);
    for (int y = 0; y < d->h; y++)
        for (int x = 0; x < d->w; x++) {
            int r = 0, g = 0, b = 0;
            for (int k = 0; k < 4; k++) { uint32_t c = s->px[(y * 2 + (k >> 1)) * s->w + x * 2 + (k & 1)]; r += (c >> 16) & 255; g += (c >> 8) & 255; b += c & 255; }
            d->px[y * d->w + x] = PG_ARGB(255, r / 4, g / 4, b / 4);
        }
    return d;
}

static void blit(PG_Image *dst, const PG_Image *src, int dx, int dy)
{
    for (int j = 0; j < src->h; j++)
        for (int i = 0; i < src->w; i++) dst->px[(dy + j) * dst->w + dx + i] = src->px[j * src->w + i];
}

static PG_Tex finish(PG_Image *im)
{
    pg_img_ps1(im);
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

/* ---------------------------------------------------------------- decals */
static void worn(PG_Image *im, uint32_t seed, float amount)          /* knock alpha out of painted pixels */
{
    for (int y = 0; y < im->h; y++)
        for (int x = 0; x < im->w; x++) {
            uint32_t c = im->px[y * im->w + x];
            if ((c >> 24) == 0) continue;
            float n = tnoise(seed, x, y, im->w, im->h, 4) * 0.6f + w_hf(seed + (uint32_t)(y * 131 + x)) * 0.4f;
            if (n < amount) im->px[y * im->w + x] = c & 0x00FFFFFFu;
            else if (n < amount + 0.12f) im->px[y * im->w + x] = (c & 0x00FFFFFFu) | (140u << 24);
        }
}

static PG_Tex paint_rdc(void)
{
    PG_Image *s = pg_img_new(128, 128, 0x00000000u), *im;
    static const int pos[WD_COUNT][4] = { { 0, 0, 32, 32 }, { 32, 0, 32, 32 }, { 64, 0, 32, 32 }, { 96, 0, 32, 32 },
                                          { 0, 32, 32, 64 }, { 32, 32, 32, 64 }, { 64, 32, 16, 64 }, { 80, 32, 16, 64 } };
    for (int i = 0; i < WD_COUNT; i++) { rdc_r[i].x = pos[i][0]; rdc_r[i].y = pos[i][1]; rdc_r[i].w = pos[i][2]; rdc_r[i].h = pos[i][3]; }
    im = pg_img_new(32, 32, 0);                                                           /* manhole */
    pg_img_disc(im, 16, 16, 15.0f, PG_ARGB(110, 10, 10, 12));
    pg_img_disc(im, 16, 16, 13.0f, PG_ARGB(255, 58, 58, 62));
    pg_img_ring(im, 16, 16, 12.0f, 1.6f, PG_ARGB(255, 108, 108, 112));
    for (int k = -12; k <= 12; k += 4) { pg_img_rect(im, 16 + k, 5, 1, 22, PG_ARGB(110, 20, 20, 24)); pg_img_rect(im, 5, 16 + k, 22, 1, PG_ARGB(110, 20, 20, 24)); }
    pg_img_disc(im, 16, 16, 3.0f, PG_ARGB(255, 78, 78, 82));
    blit(s, im, 0, 0); pg_img_free(im);
    im = pg_img_new(32, 32, 0);                                                           /* drain grating */
    pg_img_rect(im, 3, 6, 26, 20, PG_ARGB(255, 28, 28, 32));
    pg_img_frame(im, 2, 5, 28, 22, 2, PG_ARGB(255, 92, 92, 96));
    for (int k = 0; k < 6; k++) pg_img_rect(im, 5, 8 + k * 3, 22, 1, PG_ARGB(255, 82, 82, 86));
    blit(s, im, 32, 0); pg_img_free(im);
    im = pg_img_new(32, 32, 0);                                                           /* oil stain */
    for (int k = 0; k < 9; k++) pg_img_disc(im, 10.0f + 12.0f * w_hf(300u + (uint32_t)k), 10.0f + 12.0f * w_hf(310u + (uint32_t)k), 4.0f + 6.0f * w_hf(320u + (uint32_t)k), PG_ARGB(46, 6, 6, 8));
    blit(s, im, 64, 0); pg_img_free(im);
    im = pg_img_new(32, 32, 0);                                                           /* patch */
    pg_img_rect(im, 2, 3, 28, 26, PG_ARGB(70, 20, 20, 24));
    pg_img_frame(im, 2, 3, 28, 26, 1, PG_ARGB(120, 12, 12, 14));
    blit(s, im, 96, 0); pg_img_free(im);
    im = pg_img_new(32, 64, 0);                                                           /* straight-on arrow */
    pg_img_rect(im, 12, 26, 8, 38, PG_ARGB(255, 238, 238, 230));
    for (int j = 0; j < 26; j++) pg_img_rect(im, 16 - (j + 2) * 15 / 28, j, 2 * ((j + 2) * 15 / 28) + 1, 1, PG_ARGB(255, 238, 238, 230));
    worn(im, 4141u, 0.14f);
    blit(s, im, 0, 32); pg_img_free(im);
    im = pg_img_new(32, 64, 0);                                                           /* hatching */
    pg_img_stripes(im, 5, 1, PG_ARGB(255, 236, 236, 226), PG_ARGB(0, 0, 0, 0));
    pg_img_frame(im, 0, 0, 32, 64, 2, PG_ARGB(255, 236, 236, 226));
    worn(im, 5151u, 0.12f);
    blit(s, im, 32, 32); pg_img_free(im);
    for (int v = 0; v < 2; v++) {                                                         /* skid streaks */
        im = pg_img_new(16, 64, 0);
        for (int y = 0; y < 64; y++) {
            float fade = y < 10 ? (float)y / 10.0f : y > 50 ? (float)(63 - y) / 13.0f : 1.0f;
            for (int x = 3; x < 13; x++) {
                float e = x < 5 ? (float)(x - 2) / 3.0f : x > 10 ? (float)(13 - x) / 3.0f : 1.0f;
                float st = 0.6f + 0.4f * w_hf((uint32_t)(v * 977 + x * 31 + (y >> 2)));
                int a = (int)(150.0f * fade * e * st);
                if (a > 0) pg_img_rect(im, x, y, 1, 1, PG_ARGB(a, 8, 8, 10));
            }
        }
        blit(s, im, 64 + 16 * v, 32); pg_img_free(im);
    }
    return finish(s);
}

/* ---------------------------------------------------------------- markings, kerb, barriers */
static void paint_stripe(PG_Image *im, uint32_t col, uint32_t seed, int x0, int x1)
{
    for (int y = 0; y < im->h; y++)
        for (int x = x0; x < x1; x++) {
            float n = tnoise(seed, x, y, im->w, im->h, 4) * 0.55f + w_hf(seed + (uint32_t)(y * 61 + x)) * 0.45f;
            float edge = (x == x0 || x == x1 - 1) ? 0.18f : 0.0f;
            uint32_t c = col;
            if (n < 0.12f + edge) c = 0;                                                   /* chipped away */
            else if (n < 0.26f) c = pg_argb_scale(col, 0.78f);                              /* dirty */
            else if (n > 0.9f) c = pg_argb_scale(col, 1.06f);
            im->px[y * im->w + x] = c;
        }
}

static PG_Tex paint_wm(void)
{
    PG_Image *s = pg_img_new(128, 128, 0x00000000u), *im;
    static const int pos[WM_COUNT][4] = { { 0, 0, 16, 32 }, { 16, 0, 16, 32 }, { 32, 0, 16, 32 }, { 48, 0, 48, 32 }, { 96, 0, 16, 8 },
                                          { 0, 32, 32, 32 }, { 32, 32, 8, 8 }, { 64, 32, 32, 32 }, { 96, 32, 32, 32 } };
    for (int i = 0; i < WM_COUNT; i++) { wm_r[i].x = pos[i][0]; wm_r[i].y = pos[i][1]; wm_r[i].w = pos[i][2]; wm_r[i].h = pos[i][3]; }
    im = pg_img_new(16, 32, 0); paint_stripe(im, PG_ARGB(255, 236, 236, 228), 17u, 0, 16); blit(s, im, 0, 0); pg_img_free(im);
    im = pg_img_new(16, 32, 0); paint_stripe(im, PG_ARGB(255, 240, 184, 32), 19u, 0, 16); blit(s, im, 16, 0); pg_img_free(im);
    im = pg_img_new(16, 32, 0); paint_stripe(im, PG_ARGB(255, 240, 184, 32), 23u, 1, 5); paint_stripe(im, PG_ARGB(255, 240, 184, 32), 29u, 11, 15); blit(s, im, 32, 0); pg_img_free(im);
    im = pg_img_new(48, 32, PG_ARGB(255, 84, 84, 88));                                      /* kerb: 24 px of rumble stripes, 24 px of shoulder */
    for (int j = 0; j < 32; j++) pg_img_rect(im, 0, j, 24, 1, ((j / 8) & 1) ? PG_ARGB(255, 232, 232, 224) : PG_ARGB(255, 206, 40, 28));
    for (int y = 0; y < 32; y++) for (int x = 0; x < 48; x++) {
        uint32_t h = w_hsh(901u + (uint32_t)(y * 48 + x));
        if ((h & 7u) == 0u) px_add(im, x, y, (x < 24 ? -34 : -16)); else if ((h & 15u) == 1u) px_add(im, x, y, 22);
        if (x >= 24) { px_add(im, x, y, (int)(tnoise(77u, x, y, 48, 32, 8) * 16.0f) - 8); }
    }
    pg_img_rect(im, 23, 0, 1, 32, PG_ARGB(110, 0, 0, 0));
    blit(s, im, 48, 0); pg_img_free(im);
    im = pg_img_new(16, 8, PG_ARGB(255, 84, 84, 88)); pg_img_rect(im, 0, 0, 8, 8, PG_ARGB(255, 214, 120, 110)); blit(s, im, 96, 0); pg_img_free(im);
    im = pg_img_new(32, 32, PG_ARGB(255, 168, 176, 182));                                   /* W-beam: u = height (32 px = 0.9 m), v = along (32 px = 3 m) */
    pg_img_gradient_v(im, 0, 0, 32, 32, PG_ARGB(255, 168, 176, 182), PG_ARGB(255, 168, 176, 182));
    for (int x = 0; x < 32; x++) {
        float k = x < 3 ? 0.42f : x < 9 ? 0.74f + 0.04f * (float)(x - 3) : x < 11 ? 1.12f : x < 15 ? 0.9f : x < 17 ? 0.5f : x < 21 ? 0.8f : x < 24 ? 1.16f : x < 29 ? 0.9f : 0.55f;
        for (int y = 0; y < 32; y++) px_mul(im, x, y, k);
    }
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        uint32_t h = w_hsh(1301u + (uint32_t)(y * 32 + x));
        px_add(im, x, y, (int)(h & 15u) - 8 - (x < 6 ? 12 : 0) + (int)(tnoise(55u, x, y, 32, 32, 8) * 14.0f));
    }
    pg_img_rect(im, 0, 0, 32, 3, PG_ARGB(255, 26, 28, 30));                                 /* the post, behind the beam, at the start of every 3 m */
    pg_img_rect(im, 0, 0, 32, 1, PG_ARGB(255, 70, 74, 78));
    pg_img_rect(im, 10, 14, 5, 2, PG_ARGB(255, 255, 138, 30));                              /* reflector */
    pg_img_rect(im, 13, 4, 3, 2, PG_ARGB(255, 70, 74, 78)); pg_img_rect(im, 25, 4, 3, 2, PG_ARGB(255, 70, 74, 78));   /* bolts */
    blit(s, im, 0, 32); pg_img_free(im);
    im = pg_img_new(8, 8, PG_ARGB(255, 150, 158, 164)); blit(s, im, 32, 32); pg_img_free(im);
    im = pg_img_new(32, 32, PG_ARGB(255, 188, 184, 174));                                   /* jersey barrier */
    pg_img_gradient_v(im, 0, 0, 32, 32, PG_ARGB(255, 112, 108, 100), PG_ARGB(255, 214, 210, 198));
    pg_img_rect(im, 6, 0, 1, 32, PG_ARGB(70, 255, 255, 255)); pg_img_rect(im, 22, 0, 6, 32, PG_ARGB(255, 222, 218, 206));
    pg_img_rect(im, 0, 0, 32, 1, PG_ARGB(130, 20, 20, 20));
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        uint32_t h = w_hsh(1401u + (uint32_t)(y * 32 + x));
        px_add(im, x, y, (int)(h & 15u) - 8 - (x < 8 ? (int)(14 * tnoise(61u, x, y, 32, 32, 4)) : 0) + (int)(tnoise(65u, x, y, 32, 32, 8) * 16.0f) - 8);
    }
    for (int k = 0; k < 4; k++) pg_img_rect(im, 3 + (int)(w_hf(1501u + (uint32_t)k) * 20.0f), 8 + k * 5, 6, 1, PG_ARGB(60, 20, 20, 20));   /* tyre scuffs */
    blit(s, im, 64, 32); pg_img_free(im);
    im = pg_img_new(32, 32, PG_ARGB(255, 138, 130, 116));                                   /* gravel */
    for (int y = 0; y < 32; y++) for (int x = 0; x < 32; x++) {
        uint32_t h = w_hsh(1601u + (uint32_t)(y * 32 + x));
        int k = (int)(h & 63u) - 32 + (int)(tnoise(67u, x, y, 32, 32, 4) * 40.0f) - 20;
        px_add(im, x, y, k);
        if ((h & 31u) == 5u) px_add(im, x, y, 40);
    }
    blit(s, im, 96, 32); pg_img_free(im);
    return finish(s);
}

/* ---------------------------------------------------------------- entry */
void w_tex_road_init(WTex *t)
{
    static const uint32_t seeds[2] = { 1234u, 9876u };
    PG_Image *s0 = pg_img_new(128, 128, 0xFF000000u), *s1 = pg_img_new(128, 128, 0xFF4C4C48u);
    for (int v = 0; v < 2; v++) {
        PG_Image *a = paint_lane(v, seeds[v]);
        blit(s0, a, 0, 64 * v);
        rr[0][v].x = 0; rr[0][v].y = 64 * v; rr[0][v].w = 128; rr[0][v].h = 64;
        PG_Image *b = halve(a);
        static const int bx[3][2] = { { 0, 64 }, { 0, 32 }, { 0, 16 } }, by[3] = { 0, 40, 64 };
        blit(s1, b, bx[0][v], by[0]);
        rr[1][v].x = bx[0][v]; rr[1][v].y = by[0]; rr[1][v].w = b->w; rr[1][v].h = b->h;
        PG_Image *c = halve(b);
        blit(s1, c, bx[1][v], by[1]);
        rr[2][v].x = bx[1][v]; rr[2][v].y = by[1]; rr[2][v].w = c->w; rr[2][v].h = c->h;
        PG_Image *d = halve(c);
        blit(s1, d, bx[2][v], by[2]);
        rr[3][v].x = bx[2][v]; rr[3][v].y = by[2]; rr[3][v].w = d->w; rr[3][v].h = d->h;
        pg_img_free(a); pg_img_free(b); pg_img_free(c); pg_img_free(d);
    }
    t->rd0 = finish(s0);
    t->rd1 = finish(s1);
    t->rdc = paint_rdc();
    t->wm = paint_wm();
}
