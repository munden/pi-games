/* hud_gfx.h - T7 drawing kit for menus and the HUD (internal to the T7 files: hud*.c, menu_*.c, flow*.c).
 * Own display font (painted at init from stroke glyphs: italic, outlined, gradient filled), slanted panels, medals, stars, pins, controller glyphs
 * and the animated flame bar texture.  Everything draws in BR_PH_OVERLAY (2D, canvas pixels). */
#ifndef HUD_GFX_H
#define HUD_GFX_H

#include "br.h"

/* ---- palette (own identity: ink blue, electric cyan, hot orange / gold) */
#define GXC(r, g, b)       ((PG_Color){ (r), (g), (b), 255 })
#define GXA(r, g, b, a)    ((PG_Color){ (r), (g), (b), (a) })
#define GX_WHITE   GXC(255, 255, 255)
#define GX_INK     GXC(8, 10, 28)
#define GX_NAVY    GXC(18, 22, 58)
#define GX_NAVY2   GXC(30, 38, 92)
#define GX_CYAN    GXC(70, 214, 255)
#define GX_CYAN_D  GXC(30, 120, 190)
#define GX_GOLD    GXC(255, 204, 48)
#define GX_ORANGE  GXC(255, 120, 36)
#define GX_RED     GXC(236, 54, 60)
#define GX_GREEN   GXC(70, 214, 110)
#define GX_LAV     GXC(168, 190, 255)
#define GX_GREY    GXC(150, 158, 190)

/* ---- setup (the textures are made on the first render call) */
int  gx_init(void);                       /* paints the font atlases (CPU) */
void gx_shutdown(void);
void gx_frame_begin(SDL_Renderer *r);     /* makes the textures on first use, sets the clock used by the animations */

/* ---- primitives (blend mode is set here; callers need not care) */
void gx_rect(SDL_Renderer *r, float x, float y, float w, float h, PG_Color c);
void gx_rect_grad(SDL_Renderer *r, float x, float y, float w, float h, PG_Color top, PG_Color bot);
void gx_rect_gradh(SDL_Renderer *r, float x, float y, float w, float h, PG_Color left, PG_Color right);
void gx_quad(SDL_Renderer *r, const float *xy, PG_Color c0, PG_Color c1, PG_Color c2, PG_Color c3);   /* xy = 4 points, convex */
void gx_poly(SDL_Renderer *r, const float *xy, int n, PG_Color c);                                   /* convex fan */
/* slanted slab: a parallelogram whose left/right edges lean by `slant` px (positive = top edge shifted right) */
void gx_slab(SDL_Renderer *r, float x, float y, float w, float h, float slant, PG_Color top, PG_Color bot);
void gx_slab_edge(SDL_Renderer *r, float x, float y, float w, float h, float slant, float thick, PG_Color c);   /* outline of a slab */
void gx_line(SDL_Renderer *r, float x0, float y0, float x1, float y1, float thick, PG_Color c);
void gx_circle(SDL_Renderer *r, float cx, float cy, float rad, PG_Color centre, PG_Color edge);
void gx_ring(SDL_Renderer *r, float cx, float cy, float rad, float thick, PG_Color c);
void gx_glow(SDL_Renderer *r, float cx, float cy, float rad, PG_Color c);                            /* additive */
void gx_add_rect(SDL_Renderer *r, float x, float y, float w, float h, PG_Color left_or_all, PG_Color right);  /* additive gradient quad */
void gx_star(SDL_Renderer *r, float cx, float cy, float rad, PG_Color c);                            /* five-point star */
void gx_diamond(SDL_Renderer *r, float cx, float cy, float rad, PG_Color fill, PG_Color edge);

/* ---- text.  y is the top of the capitals, h the cap height in px.  Returns the width.  Case is folded (capitals only); 'x' is a multiply sign.
 * Flags: right / centre alignment, no shadow, no outline, upright (default is italic). */
enum { GXT_LEFT = 0, GXT_CENTER = 1, GXT_RIGHT = 2, GXT_NOSHADOW = 4, GXT_NOOUTLINE = 8, GXT_UPRIGHT = 16, GXT_SOFT = 32 };
float gx_text_w(float h, const char *s);
float gx_text(SDL_Renderer *r, float x, float y, float h, PG_Color top, PG_Color bot, int flags, const char *s);
float gx_textf(SDL_Renderer *r, float x, float y, float h, PG_Color top, PG_Color bot, int flags, const char *fmt, ...) __attribute__((format(printf, 8, 9)));
/* a number with thousands separators */
void  gx_fmt_int(char *buf, int n, int v);
void  gx_fmt_time(char *buf, int n, float t, int hundredths);       /* m:ss or m:ss.cc */

/* ---- composite pieces */
/* the standard menu frame: dark top band with the slanted title tab, bottom prompt band with rules; `title` is right aligned in the top band */
void gx_frame(SDL_Renderer *r, const char *title, const char *subtitle, float alpha);
enum { GXB_A, GXB_B, GXB_X, GXB_Y, GXB_LT, GXB_RT, GXB_LB, GXB_RB, GXB_DPAD, GXB_STICK, GXB_START, GXB_BACK, GXB_COUNT };
float gx_button(SDL_Renderer *r, int which, float cx, float cy, float size);          /* returns the width used */
float gx_prompt(SDL_Renderer *r, float x, float cy, int which, const char *label);    /* a button and its word, returns the x after it */
void gx_medal(SDL_Renderer *r, int level, float cx, float cy, float size, float shine);   /* level 0 none (empty socket), 1 bronze, 2 silver, 3 gold */
void gx_lock(SDL_Renderer *r, float cx, float cy, float size, PG_Color c);
void gx_check(SDL_Renderer *r, float cx, float cy, float size, PG_Color c);
void gx_pin(SDL_Renderer *r, float cx, float cy, float size, int number, int state, float pulse);   /* state 0 locked 1 open 2 done 3 selected */
void gx_panel(SDL_Renderer *r, float x, float y, float w, float h, float slant, float alpha);          /* layered glass panel */
void gx_bar_stat(SDL_Renderer *r, float x, float y, float w, float v01, PG_Color c);                   /* segmented stat bar */
void gx_dim(SDL_Renderer *r, float alpha);                                                              /* dark veil over the whole canvas */
void gx_grid(SDL_Renderer *r, float alpha);                                                             /* faint blueprint grid */
void gx_logo(SDL_Renderer *r, float cx, float cy, float scale, float t);                               /* the game logo */
void gx_flame_bar(SDL_Renderer *r, float x, float y, float w, float h, float frac, float heat);         /* animated flame fill (0..1 of w) */

float gx_clock(void);                     /* seconds, advances with frames (for animation, independent of the pause) */
float gx_smooth(float t);
float gx_ease_out(float t);

#endif
