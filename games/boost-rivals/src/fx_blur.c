/* fx_blur.c - the radial edge blur (feedback blur) of Boost Rivals.
 *
 * The reference smears the OUTER part of the frame radially at speed (much more on boost) while the car and the centre stay sharp.
 * Method, all GPU work, a few quads, no per-pixel CPU work.  Two half-resolution (480x270) textures A and B are ping-ponged:
 *   1. B = the finished 3D scene (the canvas, downsampled);
 *   2. B = B*(1-a) + zoom(A)*a : the previous accumulated frame, magnified a little about the focus point, is blended in.  Because the
 *      result is fed back every frame, the picture trails outward from the focus: long smooth radial smears from one layer;
 *   3. B is drawn back over the canvas as one ring whose alpha ramps from 0 (sharp centre) up to the edge, so there is no seam;
 *   4. A and B swap.
 * Boost tints the edges by modulating the ring colour warm (no extra blended layer).
 * Blended fill in full-screen equivalents (fxb_fill): copy 0.25 (opaque, quarter size) + feedback 0.25 (quarter size)
 * + ring (1 - 0.785 f0^2 of the screen: 0.80 at f0 = 0.5, the boost case, down to 0.58 for f0 = 0.74) -> at most about 1.3.
 * Strength is smoothed by the caller (no popping, nothing flickers).
 */
#include "fx_priv.h"

#include <string.h>

#define SEG     40
#define MAXL    4
#define HW      480
#define HH      270

static SDL_Texture *t_acc[2];
static int          acc_cur, acc_valid;
static int          layers_last;
static float        fill_last;
static int          failed;

static float clamp01f(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }

void fxb_init(void) { t_acc[0] = t_acc[1] = NULL; acc_cur = acc_valid = 0; layers_last = 0; fill_last = 0; failed = 0; }
void fxb_shutdown(void) { for (int i = 0; i < 2; i++) { if (t_acc[i]) SDL_DestroyTexture(t_acc[i]); t_acc[i] = NULL; } acc_valid = 0; }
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
            x = x < 0 ? 0 : (x > PG_W ? (float)PG_W : x); y = y < 0 ? 0 : (y > PG_H ? (float)PG_H : y);   /* uv must stay inside the texture */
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
    if (b < 0.02f || failed) { acc_valid = 0; return; }
    SDL_Texture *canvas = pg_canvas();
    if (!canvas) return;
    if (!t_acc[0]) {
        Uint32 fmt = SDL_PIXELFORMAT_ARGB8888;
        SDL_QueryTexture(canvas, &fmt, NULL, NULL, NULL);
        for (int i = 0; i < 2; i++) {
            t_acc[i] = SDL_CreateTexture(r, fmt, SDL_TEXTUREACCESS_TARGET, HW, HH);
            if (!t_acc[i]) { failed = 1; pg_log("fx: no half-size target for the edge blur (%s): blur off", SDL_GetError()); fxb_shutdown(); return; }
            SDL_SetTextureScaleMode(t_acc[i], SDL_ScaleModeLinear);
            SDL_SetTextureBlendMode(t_acc[i], SDL_BLENDMODE_BLEND);
        }
        acc_valid = 0;
    }
    SDL_Texture *A = t_acc[acc_cur], *B = t_acc[1 - acc_cur];
    const float cx = PG_W * 0.5f, cy = PG_H * 0.53f;

    /* 1. B = the scene */
    if (SDL_SetRenderTarget(r, B) != 0) { failed = 1; return; }
    SDL_SetTextureBlendMode(canvas, SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(canvas, SDL_ScaleModeLinear);
    SDL_RenderCopy(r, canvas, NULL, NULL);
    SDL_SetTextureBlendMode(canvas, SDL_BLENDMODE_BLEND);
    fill_last += 0.25f;

    /* 2. feed the previous result back, magnified about the focus */
    float zoom = 0.012f + 0.034f * b;                  /* per-frame magnification: 5 .. 17 px at the frame edge */
    float keep = 0.64f + 0.24f * b;                    /* how much of the previous frame survives             */
    if (acc_valid) {
        float k = 1.0f - zoom;
        float xs[4] = { 0, PG_W, PG_W, 0 }, ys[4] = { 0, 0, PG_H, PG_H };
        SDL_Vertex q[4];
        for (int i = 0; i < 4; i++) {
            q[i].position.x = xs[i] * 0.5f; q[i].position.y = ys[i] * 0.5f;      /* B is half size */
            q[i].color = (SDL_Color){ 255, 255, 255, (uint8_t)(255.0f * keep) };
            q[i].tex_coord.x = (cx + (xs[i] - cx) * k) / (float)PG_W;
            q[i].tex_coord.y = (cy + (ys[i] - cy) * k) / (float)PG_H;
        }
        int ix[6] = { 0, 1, 2, 0, 2, 3 };
        if (SDL_RenderGeometry(r, A, q, 4, ix, 6) != 0 && getenv("FXDBG")) pg_log("fb fail %s", SDL_GetError());
        fill_last += 0.25f;
    }
    SDL_SetRenderTarget(r, canvas);

    /* 3. B over the canvas as an alpha-ramped ring; boost warms it */
    float bo = clamp01f(boost01);
    float f0 = 0.74f - 0.24f * b;
    static SDL_Vertex v[(SEG + 1) * 3];
    static int idx[SEG * 12];
    SDL_Color col = { 255, (uint8_t)(255.0f - 22.0f * bo), (uint8_t)(255.0f - 70.0f * bo), 255 };
    int ni = ring(v, idx, cx, cy, f0, 1.55f, 0.55f + 0.42f * b, 1.0f, cx, cy, col, 1);
    for (int i = 0; i < (SEG + 1) * 3; i++) { v[i].tex_coord.x = v[i].position.x / (float)PG_W; v[i].tex_coord.y = v[i].position.y / (float)PG_H; }
    if (SDL_RenderGeometry(r, B, v, (SEG + 1) * 3, idx, ni) != 0 && getenv("FXDBG")) pg_log("ring fail %s", SDL_GetError());
    fill_last += 1.0f - 0.785f * f0 * f0;
    layers_last = 2; if (getenv("FXDBG")) pg_log("blur b=%.2f acc=%d", b, acc_valid);

    acc_cur = 1 - acc_cur;                             /* 4. B is the new A */
    acc_valid = 1;
}
