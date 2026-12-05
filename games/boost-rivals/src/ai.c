/* ai.c - STUB: rival drivers (phase 2, T3).  The four hooks exist and are wired into main.c; fill them in.  See br.h for the contract. */
#include "br.h"

int  br_ai_init(void) { return 0; }
void br_ai_update(void) {}
void br_ai_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_ai_shutdown(void) {}
