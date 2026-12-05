/* traffic.c - STUB: lane traffic (phase 2, T3).  The four hooks exist and are wired into main.c; fill them in.  See br.h for the contract. */
#include "br.h"

int  br_traffic_init(void) { return 0; }
void br_traffic_update(void) {}
void br_traffic_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_traffic_shutdown(void) {}
