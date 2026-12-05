/* fx_blur.c - the radial edge blur (feedback blur) of Boost Rivals.
 *
 * The reference smears the OUTER part of the frame radially at speed (much more on boost) while the car and the centre stay sharp.
 * Method, all GPU work and a handful of quads:
 *   1. the finished 3D scene (the canvas) is copied once into a half-resolution texture (480x270, bilinear);
 *   2. that copy is drawn back over the canvas as N zoomed layers (N = 1..4 by strength).  Layer i samples the copy scaled about the
 *      focus point by k_i < 1, so the picture lands magnified by 1/k_i: the layers together average a short radial streak;
 *   3. every layer is a ring of 40 x 2 vertices whose alpha runs from 0 at the inner edge (the sharp centre) to the layer weight at
 *      the outer edge, so there is no visible seam; weights 1/(i+2) make the layers an even average.
 * Boost adds a warm additive tint on the same ring.  Strength is smoothed by the caller (no popping, nothing flickers).
 * Cost in blended fill: the copy is 0.25 of a screen, every layer about 0.25 x (ring share of the screen, 0.45..0.65) at the
 * half-res copy's cost... see fxb_fill() for the exact number of full-screen equivalents of the last call.
 */
#include "fx_priv.h"

#include <string.h>

#define SEG     40
#define MAXL    4
#define HW      480
#define HH      270

static SDL_Texture *t_half;
static int          layers_last;
static float        fill_last;
static int          failed;

static float clamp01f(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static float smooth01(float t) { t = clamp01f(t); return t * t * (3.0f - 2.0f * t); }

void fxb_init(void) { t_half = NULL; layers_last = 0; fill_last = 0; failed = 0; }
void fxb_shutdown(void) { if (t_half) SDL_DestroyTexture(t_half); t_half = NULL; }
int  fxb_layers(void) { return layers_last; }
float fxb_fill(void) { return fill_last; }

/* ring of SEG segments over three elliptical radii (f0 alpha 0, fm alpha 0.8a, f1 alpha a), centred on (cx, cy); the uv of a vertex is the focus
 * (fu, fv, canvas px) plus (pos - focus) * k.  Returns the index count. */
static int ring(SDL_Vertex *v, int *idx, float cx, float cy, float f0, float f1, float a, float k, float fu, float fv, SDL_Color col, int textured)
{
    const float rx = PG_W * 0.5f, ry = PG_H * 0.5f;
    float fm = f0 + (f1 - f0) * 0.45f;
    float fs[3] = { f0, fm, f1 }, as[3] = { 0.0f, 0.8f * a, a };
    int nv = 0, ni = 0;
    for (int j = 0; j <= SEG; j++) {
        float ang = PG_TAU * (float)j / (float)SEG, ca = cosf(ang), sa = sinf(ang);
        for (int s = 0; s < 3; s++) {
            float x = cx + ca * fs[s] * rx, y = cy + sa * fs[s] * ry;
            SDL_Vertex q;
            q.position.x = x; q.position.y = y;
            q.color = col; q.color.a = (uint8_t)(255.0f * clamp01f(as[s]));
            q.tex_coord.x = textured ? (fu + (x - fu) * k) / (float)PG_W : 0.0f;
            q.tex_coord.y = textured ? (fv + (y - fv) * k) / (float)PG_H : 0.0f;
            v[nv++] = q;
        }
    }
    for (int j = 0; j < SEG; j++)
        for (int s = 0; s < 2; s++) {
            int b = j * 3 + s;
            idx[ni++] = b; idx[ni++] = b + 1; idx[ni++] = b + 4;
            idx[ni++] = b; idx[ni++] = b + 4; idx[ni++] = b + 3;
        }
    return ni;
}

void fxb_draw(SDL_Renderer *r, float blur01, float boost01)
{
    layers_last = 0; fill_last = 0;
    float b = clamp01f(blur01);
    if (b < 0.02f || failed) return;
    SDL_Texture *canvas = pg_canvas();
    if (!canvas) return;
    if (!t_half) {
        Uint32 fmt = SDL_PIXELFORMAT_ARGB8888;
        SDL_QueryTexture(canvas, &fmt, NULL, NULL, NULL);
        t_half = SDL_CreateTexture(r, fmt, SDL_TEXTUREACCESS_TARGET, HW, HH);
        if (!t_half) { failed = 1; pg_log("fx: no half-size target for the edge blur (%s): blur off", SDL_GetError()); return; }
        SDL_SetTextureScaleMode(t_half, SDL_ScaleModeLinear);
        SDL_SetTextureBlendMode(t_half, SDL_BLENDMODE_BLEND);
    }
    /* 1. copy the scene down */
    if (SDL_SetRenderTarget(r, t_half) != 0) { failed = 1; return; }
    SDL_SetTextureBlendMode(canvas, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(canvas, SDL_ScaleModeLinear);
    SDL_RenderCopy(r, canvas, NULL, NULL);
    SDL_SetTextureBlendMode(canvas, SDL_BLENDMODE_BLEND);
    SDL_SetRenderTarget(r, canvas);

    /* 2. the layers */
    int n = b < 0.25f ? 2 : b < 0.55f ? 3 : 4;
    float zoom = 0.10f + 0.30f * b + 0.08f * clamp01f(boost01);          /* total zoom of the last layer at the very edge */
    float f0 = 0.60f - 0.16f * smooth01((b - 0.2f) / 0.8f);               /* the sharp centre shrinks with strength */
    float cx = PG_W * 0.5f, cy = PG_H * 0.53f;
    static SDL_Vertex v[(SEG + 1) * 3];
    static int idx[SEG * 12];
    float ring_share = 1.0f - 0.785f * f0 * f0;
    for (int i = 0; i < n; i++) {
        float k = 1.0f - zoom * (float)(i + 1) / (float)n;
        float w = (1.0f / ((float)i + 1.6f)) * (0.70f + 0.30f * b);
        int ni = ring(v, idx, cx, cy, f0, 1.55f, clamp01f(w), k, cx, cy, (SDL_Color){ 255, 255, 255, 255 }, 1);
        SDL_RenderGeometry(r, t_half, v, (SEG + 1) * 3, idx, ni);
        fill_last += ring_share;
    }
    layers_last = n;
    fill_last += 0.25f;                                                    /* the copy (quarter-size target) */

    /* 3. warm tint at the edges on boost (additive, steady) */
    float bo = clamp01f(boost01);
    if (bo > 0.03f) {
        int ni = ring(v, idx, cx, cy, f0 + 0.05f, 1.55f, 0.30f * bo, 1.0f, cx, cy, (SDL_Color){ 255, 118, 36, 255 }, 0);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_ADD);
        SDL_RenderGeometry(r, NULL, v, (SEG + 1) * 3, idx, ni);
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        fill_last += ring_share;
    }
}
