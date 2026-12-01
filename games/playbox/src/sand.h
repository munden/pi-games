/* sand.h - falling-sand automaton for Playbox (cells of 4 canvas px covering the play area).
 * Grid coordinates: column 0..SD_W-1 left to right, row 0..SD_H-1 top to bottom.
 * World coordinates (x right, y up, px) are used for stamping static shapes and erasing. */
#ifndef SAND_H
#define SAND_H

#include <SDL.h>
#include <stdint.h>

#define SD_W    240
#define SD_H    110
#define SD_CELL 4
#define SD_HUES 6

void sand_init(SDL_Renderer *r, uint32_t seed);
void sand_shutdown(void);
void sand_clear(void);                                   /* wipes grains AND stamped shapes */
void sand_step(void);                                    /* one 60 Hz tick */
int  sand_count(void);                                   /* grains alive */
/* up to n grains of colour hue along the segment (cells) */
int  sand_pour(float x0, float y0, float x1, float y1, int hue, int n);
void sand_stamp_box(float wx, float wy, float hx, float hy, float angle, int on);   /* solid rotated box (a ramp piece) */
void sand_erase(float wx, float wy, float radius);       /* removes grains inside a circle */
void sand_trim(int n);                                   /* removes n random surface grains (gentle cap) */
void sand_draw(SDL_Renderer *r, float dx, float dy);     /* top-left of the grid in canvas px */

#endif
