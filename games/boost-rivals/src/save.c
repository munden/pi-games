/* save.c - STUB (phase 2, T7): persistence.  Keeps the best lap in memory only; nothing is written to disk yet. */
#include "br.h"

static float best_lap;

int  br_save_init(void) { best_lap = 0; return 0; }
void br_save_update(void)
{
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->kind == EV_LAP && e->a == BR_PLAYER && (best_lap <= 0 || e->value < best_lap)) best_lap = e->value;
    }
}
void br_save_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_save_shutdown(void) {}
