/* music.c - STUB: music on PG_BUS_MUSIC (phase 2, T6).  The four hooks exist and are wired into main.c; fill them in.  See br.h for the contract. */
#include "br.h"

int  br_music_init(void) { return 0; }
void br_music_update(void) {}
void br_music_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_music_shutdown(void) {}
