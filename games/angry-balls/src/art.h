/* art.h - painted sprite atlas + a tiny batched 2D renderer (one SDL_RenderGeometry call per layer). */
#ifndef AB_ART_H
#define AB_ART_H
#include "pg.h"

enum {
    C_WHITE, C_DISC, C_GLOW, C_RING, C_STAR, C_EYE,
    C_WOOD_H, C_WOOD_V, C_STONE, C_GLASS, C_ROCK, C_GROUND,
    C_HILL_FAR, C_HILL_MID, C_PINE, C_TREE, C_CLOUD0, C_CLOUD1,
    C_BALL0, C_BALL1, C_BALL2, C_BALL3, C_EN0, C_EN1, C_EN2,
    C_CRACK0, C_CRACK1, C_CRACK2, C_BARREL, C_WHEEL, C_BTN,
    C_I_RETRY, C_I_GRID, C_I_LOCK, C_HAND, C_BUSH, C_COUNT
};

int  art_init(SDL_Renderer *r);
void art_free(void);
float art_hill_mid(float x);
int  cell_w(int cell);
int  cell_h(int cell);

void b_begin(void);
void b_flush(SDL_Renderer *r, int additive);
/* positions are canvas px (y down); ang is clockwise-positive on screen */
void b_spr(int cell, float cx, float cy, float w, float h, float ang, PG_Color c);
void b_spr_part(int cell, float fx0, float fy0, float fx1, float fy1, float cx, float cy, float w, float h, float ang, PG_Color c);
void b_nine(int cell, float cx, float cy, float w, float h, float ang, float corner, PG_Color c);
void b_grad(float x0, float y0, float x1, float y1, PG_Color top, PG_Color bottom);
void b_line(float x0, float y0, float x1, float y1, float thick, PG_Color c);
#endif
