/* fx_tex.c - painted sprites of the effects (smoke puffs with volume, dust, skid stripe, shadow, ring), made once at init.
 * All smooth (no PS1 dither: soft particles must not show chunky texels), 32..64 px, six rectangles of the shared atlas.
 */
#include "fx_priv.h"

#include <string.h>

static FX_Tex tex;

const FX_Tex *fxs_tex(void) { return &tex; }

static unsigned hash2(int x, int y, unsigned seed)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
static float vnoise(float x, float y, unsigned seed, int period)
{
    int xi = (int)floorf(x), yi = (int)floorf(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
    float v[4];
    for (int k = 0; k < 4; k++) {
        int px = (xi + (k & 1)) % period, py = (yi + (k >> 1)) % period;
        v[k] = (float)(hash2(px, py, seed) & 0xffff) / 65535.0f;
    }
    return (v[0] + (v[1] - v[0]) * fx) * (1.0f - fy) + (v[2] + (v[3] - v[2]) * fx) * fy;
}
static float fbm(float x, float y, unsigned seed)
{
    return 0.50f * vnoise(x * 4.0f, y * 4.0f, seed, 4) + 0.30f * vnoise(x * 8.0f, y * 8.0f, seed + 7, 8) + 0.20f * vnoise(x * 16.0f, y * 16.0f, seed + 13, 16);
}
static float clamp01f(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static float smoothstepf(float a, float b, float x) { float t = clamp01f((x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }

/* a lumpy puff, lit from the upper left: bright top, soft grey belly, alpha falls off through a noisy edge.  hard = how solid the core is */
static PG_Tex paint_puff(int n, unsigned seed, float hard, float warm)
{
    PG_Image *im = pg_img_new(n, n, 0);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float u = ((float)x + 0.5f) / (float)n * 2.0f - 1.0f, v = ((float)y + 0.5f) / (float)n * 2.0f - 1.0f;
            float r = sqrtf(u * u + v * v);
            float nz = fbm(((float)x + 0.5f) / (float)n, ((float)y + 0.5f) / (float)n, seed);
            float a = clamp01f((1.0f - r) * (1.0f + hard) - (nz - 0.35f) * 0.9f * r);
            a = smoothstepf(0.0f, 1.0f, a);
            float lit = clamp01f(0.80f - 0.26f * (u * 0.55f + v * 0.85f) + (nz - 0.5f) * 0.30f);     /* light from the top left, noise gives lumps */
            float rr = lit * 255.0f, gg = lit * (255.0f - 4.0f * warm), bb = lit * (255.0f - 22.0f * warm);
            im->px[y * n + x] = PG_ARGB((int)(a * 255.0f), (int)rr, (int)gg, (int)bb);
        }
    PG_Tex t = pg3d_texture(im);
    pg_img_free(im);
    return t;
}

void fxs_init(void)
{
    memset(&tex, 0, sizeof tex);
    tex.puff = paint_puff(64, 11u, 0.55f, 0.0f);
    tex.puff2 = paint_puff(64, 29u, 0.85f, 0.0f);
    tex.dust = paint_puff(64, 53u, 0.70f, 1.0f);
    /* skid stripe: soft across (u), uniform along (v) */
    {
        PG_Image *im = pg_img_new(16, 16, 0);
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) {
                float u = fabsf(((float)x + 0.5f) / 16.0f * 2.0f - 1.0f);
                float a = smoothstepf(1.0f, 0.15f, u) * (0.80f + 0.20f * vnoise((float)x * 0.5f, (float)y * 0.8f, 3u, 8));
                im->px[y * 16 + x] = PG_ARGB((int)(clamp01f(a) * 255.0f), 255, 255, 255);
            }
        tex.streak = pg3d_texture(im);
        pg_img_free(im);
    }
    /* sharp white core (sparks, glints): a tiny very bright dot with a fast falloff */
    {
        PG_Image *im = pg_img_new(16, 16, 0);
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 16; x++) {
                float u = ((float)x + 0.5f) / 16.0f * 2.0f - 1.0f, v = ((float)y + 0.5f) / 16.0f * 2.0f - 1.0f;
                float r = sqrtf(u * u + v * v), a = clamp01f(1.0f - r);
                a = a * a * (1.0f + 1.2f * a);
                im->px[y * 16 + x] = PG_ARGB((int)(clamp01f(a) * 255.0f), 255, 255, 255);
            }
        tex.spark_core = pg3d_texture(im);
        pg_img_free(im);
    }
    /* ring-ish shockwave of dust (a soft annulus), used flat on the road for impacts */
    {
        PG_Image *im = pg_img_new(32, 32, 0);
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                float u = ((float)x + 0.5f) / 32.0f * 2.0f - 1.0f, v = ((float)y + 0.5f) / 32.0f * 2.0f - 1.0f;
                float r = sqrtf(u * u + v * v);
                float a = smoothstepf(0.35f, 0.78f, r) * smoothstepf(1.0f, 0.80f, r);
                im->px[y * 32 + x] = PG_ARGB((int)(clamp01f(a) * 255.0f), 255, 255, 255);
            }
        tex.ring = pg3d_texture(im);
        pg_img_free(im);
    }
    tex.glass = pg3d_builtin(PG3D_TEX_STAR);
    tex.flame = pg3d_builtin(PG3D_TEX_GLOW);
    tex.haze = pg3d_builtin(PG3D_TEX_GLOW);
}
