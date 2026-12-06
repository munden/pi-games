/* dd.h - Drop Duel: shared types between the rules (blocks.c, germs.c), the computer player (ai.c),
 * the picture (draw.c), the sound (sound.c) and the menus/match flow (main.c).
 *
 * Two falling-piece puzzles with NES-era timing, controller only, one player or two side by side:
 *   BLOCKS  10x20 well, four-cell pieces, clear full rows. 2P: clears push rows of junk to the other side.
 *   GERMS   8x16 tank seeded with germs, two-colour capsules, line up 4 of a colour. 2P: chains send halves across.
 */
#ifndef DD_H
#define DD_H

#include "pg3d.h"
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------ input */
enum { VB_LEFT = 1, VB_RIGHT = 2, VB_UP = 4, VB_DOWN = 8, VB_CW = 16, VB_CCW = 32, VB_START = 64, VB_OK = 128, VB_BACK = 256 };
typedef struct { uint32_t held, pressed; } DD_Input;

/* NES-style auto-repeat: 16 frames before the first repeat, then one every 6 */
#define DAS_DELAY 16
#define DAS_REPEAT 6

uint32_t dd_rng(uint32_t *s);                      /* xorshift32; never returns 0 for a non-zero state */

/* where a board sits on the 960x540 canvas (y down) */
typedef struct { float x, y, cell; } DD_View;

/* ------------------------------------------------------------ BLOCKS */
#define BW 10
#define BH 20
#define SEQ_LEN 2048
enum { BS_FALL, BS_CLEAR, BS_ARE, BS_DEAD };
enum { PIECE_T, PIECE_J, PIECE_Z, PIECE_O, PIECE_S, PIECE_L, PIECE_I, PIECE_COUNT };
#define CELL_JUNK 8                                /* garbage rows; 1..7 = piece + 1 */

typedef struct Blocks {
    uint8_t cell[BH][BW];
    int state, timer, are;
    int piece, rot, px, py, next;
    int das, fall, soft_rows;
    bool soft_ok;                                  /* down must be pressed after the piece appears */
    int level, start_level, lines, score, pieces;
    int clear_rows[4], nclear, clear_step;
    const uint8_t *seq; int seq_pos;
    int garbage_in, garbage_out;
    int quad_t, levelup_t, hit_t;                  /* banner / effect timers (ticks left) */
    int last_clear;
    uint32_t rng;
    DD_View view;
} Blocks;

void blocks_make_sequence(uint8_t *seq, int n, uint32_t seed);     /* NES randomizer: reroll once on a repeat */
void blocks_reset(Blocks *b, int start_level, const uint8_t *seq, uint32_t seed, DD_View view);
void blocks_update(Blocks *b, DD_Input in);
void blocks_cells(int piece, int rot, int out[4][2]);              /* offsets (dx,dy), y down */
int  blocks_rotations(int piece);
bool blocks_fits(const Blocks *b, int piece, int rot, int px, int py);
int  blocks_gravity(int level);                                    /* frames per row */
bool blocks_danger(const Blocks *b);

/* ------------------------------------------------------------ GERMS */
#define GW 8
#define GH 16
#define CAPSEQ_LEN 128
enum { GK_EMPTY, GK_GERM, GK_PILL };
enum { GL_NONE, GL_LEFT, GL_RIGHT, GL_UP, GL_DOWN };   /* which side the other half of the capsule is on */
enum { GS_FALL, GS_POP, GS_CASCADE, GS_NEXT, GS_CLEAR, GS_DEAD };
enum { SPEED_LOW, SPEED_MED, SPEED_HI };

typedef struct { uint8_t kind, color, link; } GCell;

typedef struct Germs {
    GCell c[GH][GW];
    uint8_t pop[GH][GW];                           /* >0 while a cleared cell bursts */
    uint8_t popc[GH][GW];                          /* colour and kind of the bursting cell */
    int state, timer;
    int x, y, o;                                   /* capsule: bottom-left cell (x,y), orientation 0..3 */
    uint8_t col[2], next[2];
    int level, speed, speedups, caps, score, germs, germs_start;
    int fall, das;
    bool soft_ok;
    const uint8_t *seq; int seq_pos;
    int turn_germs, turn_groups;
    uint8_t turn_colors[4];
    int out_n; uint8_t out_colors[4];
    int in_n;  uint8_t in_colors[4];
    int speedup_t, chain_t, hit_t, chain_n;
    uint32_t rng;
    DD_View view;
} Germs;

void germs_make_sequence(uint8_t *seq, int n, uint32_t seed);      /* 9 colour pairs, uniform, loops at 128 */
void germs_reset(Germs *g, int level, int speed, const uint8_t *seq, uint32_t seed, DD_View view);
void germs_update(Germs *g, DD_Input in);
void germs_capsule_cells(int x, int y, int o, const uint8_t col[2], int out[2][2], uint8_t oc[2], uint8_t link[2]);
bool germs_capsule_fits(const Germs *g, int x, int y, int o);
int  germs_gravity(const Germs *g);
bool germs_danger(const Germs *g);
int  germs_max_level(void);

/* ------------------------------------------------------------ computer player (title-screen demo) */
typedef struct { int target_rot, target_x, piece_id, wait; bool planned; uint32_t prev, rng; } DD_Bot;
DD_Input bot_blocks(DD_Bot *bot, const Blocks *b);
DD_Input bot_germs(DD_Bot *bot, const Germs *g);

/* ------------------------------------------------------------ effects (draw.c) */
void fx_burst(float cx, float cy, PG_Color c, int n, float speed);   /* canvas px */
void fx_tick(void);
void fx_clear(void);
PG_Color dd_piece_color(int piece);                /* 0..6, CELL_JUNK-1 for junk */
PG_Color dd_germ_color(int c);

/* ------------------------------------------------------------ drawing (draw.c) */
int  draw_init(void);
void draw_shutdown(void);
void draw_backdrop(float t, int mode);             /* sky, wall, drifting shapes */
void draw_blocks_board(const Blocks *b, float t, bool hidden);
void draw_germs_board(const Germs *g, float t, bool hidden);
void draw_piece_preview(int piece, float cx, float cy, float cell);
void draw_capsule_preview(const uint8_t col[2], float cx, float cy, float cell);
void draw_plaque(float x, float y, float w, float h, PG_Color tint);  /* canvas rect, a 3D bevelled panel */
void draw_plaque_z(float x, float y, float w, float h, PG_Color tint, float z);
void draw_tile(float cx, float cy, float size, int piece, float z, PG_Color tint);
void draw_germ(float cx, float cy, float size, int color, float t, float z);
void draw_pill(float cx, float cy, float size, int color, int link, float z);
void draw_logo(float cx, float cy, float t);
void draw_pad_picture(float cx, float cy, float t);
void text_shadow(SDL_Renderer *r, float x, float y, int scale, PG_Color c, const char *s);
void text_center(SDL_Renderer *r, float cx, float y, int scale, PG_Color c, const char *s);

/* ------------------------------------------------------------ sound (sound.c) */
enum { SFX_MOVE, SFX_ROTATE, SFX_LOCK, SFX_CLEAR, SFX_QUAD, SFX_LEVEL, SFX_TOPOUT, SFX_POP, SFX_CHAIN,
       SFX_SPEEDUP, SFX_JUNK, SFX_MENU, SFX_SELECT, SFX_BACK, SFX_PAUSE, SFX_WIN, SFX_STAGE, SFX_LAND };
void sfx(int id, int arg);
void sfx_mute(bool on);                            /* demo mode plays quietly */
enum { TUNE_NONE, TUNE_MENU, TUNE_BLOCKS, TUNE_GERMS };
void music_play(int tune);
void music_tick(bool on, bool danger);

#endif
