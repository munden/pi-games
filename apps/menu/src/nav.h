/* nav.h - controller navigation shared by the menu's screens: a focus that the d-pad / left stick moves between the
 * things a finger could tap. The focus frame shows only after a controller was used, and hides again on a touch. */
#ifndef NAV_H
#define NAV_H

#include "pg.h"

/* Call once per tick. Gives a direction step (-1/0/1 each, with key repeat) and the buttons that went down, summed over
 * every controller. Returns true while a controller is being used (for idle timers). The first input after a touch only
 * shows the focus frame. */
bool nav_read(int *dx, int *dy, uint32_t *pressed);
bool nav_active(void);                                           /* draw the focus frame? */
/* the target that lies in direction (dx,dy) from target `cur`, or `cur` when there is none */
int  nav_move(const float *x, const float *y, int n, int cur, int dx, int dy);
void nav_frame(SDL_Renderer *r, float cx, float cy, float w, float h);   /* focus frame around a box */
void nav_circle(SDL_Renderer *r, float cx, float cy, float rad);         /* ... around something round */

#endif
