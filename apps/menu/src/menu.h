/* menu.h - what the files of the menu's main screen share: main.c (games list, backdrop, rescue reset), bubbles.c (the
 * bubbles and the cards inside them) and settings.c (the grown-up settings and their saved state). */
#ifndef MENU_H
#define MENU_H

#include "pg.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ITEMS 18
#define CORNER 96.0f                     /* the 96 px corners: the top two are the parent gate, the bottom two the grown-up hold */

enum { KIND_PAD, KIND_TOUCH, KINDS };    /* left bubble: games tagged `controller` in game.ini; right bubble: all the others */

typedef struct {
    char id[48], name[44];
    SDL_Texture *tex;                    /* the game's icon as a rounded cover */
    PG_Color tint;                       /* its average colour, lightened: the edge of the card */
    int kind;
    bool hidden;                         /* unticked in the settings */
    float phase;                         /* so the cards do not all wobble together */
    float gx, gy, gsize;                 /* card in the opened bubble */
    float br, ba, bsize;                 /* cover floating in the closed bubble: distance and angle from its centre, size */
} Item;

extern Item items[MAX_ITEMS];
extern int n_items;
extern SDL_Texture *t_mask;              /* white rounded square */

/* main.c */
void backdrop(SDL_Renderer *r, float tm, PG_Color tint, float k);       /* evening sky, pulled towards tint by k (0..1) */
void panel(SDL_Renderer *r, float cx, float cy, float w, float h, float rad, PG_Color c);   /* rounded box, opaque colours */
void text_c(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *s);
void menu_finish(const char *out);       /* print the choice for tools/pg and quit */

/* bubbles.c: the main screen */
int  bubbles_init(SDL_Renderer *r);
void bubbles_layout(void);               /* call after the ticked games changed */
void bubbles_home(void);                 /* close any opened bubble at once */
void bubbles_update(void);
void bubbles_render(SDL_Renderer *r);
void bubbles_shutdown(void);
bool bubbles_launching(void);            /* a game was chosen and is about to start */
void bubble_draw(SDL_Renderer *r, float cx, float cy, float rad, PG_Color tint, float body_a, float glass_a);
void kind_icon(SDL_Renderer *r, int kind, float cx, float cy, float size, float alpha);   /* a hand, or a controller */
void gear_icon(SDL_Renderer *r, float cx, float cy, float size, float angle_deg, float alpha);

/* settings.c: the grown-up settings */
void settings_load(void);                /* read the saved settings and apply the ticks to items[] */
void settings_defaults(void);            /* every game ticked, gear shown; saved; settings closed */
bool settings_gear_shown(void);
void settings_open(void);
bool settings_is_open(void);
void settings_update(void);
void settings_render(SDL_Renderer *r);
void settings_flush(void);               /* save now if anything changed */

/* wifi.c, pads.c: the other grown-up screens */
extern const PG_Game wifi_game, padmenu_game, padmap_game, padresult_game, choose_game;
void pad_art(SDL_Renderer *r, float cx, float cy, float s, int style, uint32_t hl);

#endif
