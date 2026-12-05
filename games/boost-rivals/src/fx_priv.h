/* fx_priv.h - internals shared by fx.c, fx_blur.c, fx_light.c and fx_crash.c (effects polish).  Nothing outside these files includes it. */
#ifndef FX_PRIV_H
#define FX_PRIV_H

#include "br.h"

/* ---- fx_blur.c: radial edge blur by feedback.  The finished 3D scene is copied to a half-resolution texture; a ring of zoomed,
 * alpha-masked quads of that copy is drawn back over the outer part of the canvas (a handful of quads, no per-pixel work). */
void fxb_init(void);
void fxb_shutdown(void);
void fxb_draw(SDL_Renderer *r, float blur01, float boost01);   /* call after pg3d_end(), before the HUD; no-op below ~0.02 */
int  fxb_layers(void);                                         /* zoom layers drawn by the last call (0 = none)             */
float fxb_fill(void);                                          /* full-screen-equivalents of blended fill in the last call  */

/* ---- fx_tex.c-style painted sprites (made once in fxs_init, atlas rectangles) */
typedef struct { PG_Tex puff, puff2, dust, glass, streak, spark_core, ring, flame, haze; } FX_Tex;
void fxs_init(void);
const FX_Tex *fxs_tex(void);

/* ---- fx_crash.c: crash-scene extras (scrape decals and stains on the road, lingering haze) */
void fxc_init(void);
void fxc_clear(void);
void fxc_update(float dt);
void fxc_decal(PG_V3 a, PG_V3 b, float width, PG_Color col, float life, int kind);   /* a quad lying on the road from a to b */
void fxc_stain(PG_V3 pos, float radius, PG_Color col, float life);                   /* a soft blob lying on the road         */
void fxc_render_road(void);                                                         /* BR_PH_SHADOW: decals + stains                 */
int  fxc_tris(void);

#endif
