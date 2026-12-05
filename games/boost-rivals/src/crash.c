/* crash.c - reactions to hits (minimal, T1): sparks, camera shake, rumble.  Phase 2 (T4) owns wrecks, tumbling and
 * takedowns here: react to EV_HIT_CAR / EV_WRECK, set BR_CF_WRECKED, etc.  Everything arrives through br_events(). */
#include "br.h"

static int rumble_pad(void) { return br_game()->pad >= 0 ? br_game()->pad : 0; }

int br_crash_init(void) { return 0; }

void br_crash_update(void)
{
    BR_Car *p = br_player();
    for (int i = 0; i < br_event_count(); i++) {
        const BR_Event *e = &br_events()[i];
        if (e->a != BR_PLAYER) continue;
        switch (e->kind) {
        case EV_HIT_WALL: {
            float v = e->value, sev = fminf(1.0f, v / 14.0f);
            BR_TrackPoint tp; br_track_at(p->s, &tp);
            float side = p->d >= 0 ? 1.0f : -1.0f;
            PG_V3 hr = pg_v3_norm(pg_v3(tp.right.x, 0, tp.right.z));
            PG_V3 at = pg_v3_add(p->pos, pg_v3_add(pg_v3_scale(hr, side * (p->half_wid + 0.1f)), pg_v3(0, 0.5f, 0)));
            PG_V3 tg = pg_v3_norm(pg_v3(sinf(p->heading), 0.15f, -cosf(p->heading)));
            br_fx_sparks(at, tg, 10 + (int)(24 * sev), 8.0f + 0.4f * fabsf(p->speed));
            br_fx_burst(at, 0.7f + sev);
            br_camera_shake(0.25f + 0.75f * sev);
            pg_pad_rumble(rumble_pad(), 0.4f + 0.6f * sev, 0.5f * sev, 120 + (int)(260 * sev));
            break; }
        case EV_SCRAPE:
            if (((int)(p->lap_time * 60.0f) & 3) == 0) {
                BR_TrackPoint tp; br_track_at(p->s, &tp);
                float side = p->d >= 0 ? 1.0f : -1.0f;
                PG_V3 hr = pg_v3_norm(pg_v3(tp.right.x, 0, tp.right.z));
                PG_V3 at = pg_v3_add(p->pos, pg_v3_add(pg_v3_scale(hr, side * (p->half_wid + 0.1f)), pg_v3(0, 0.4f, 0)));
                PG_V3 back = pg_v3(-sinf(p->heading) * 0.6f, 0.25f, cosf(p->heading) * 0.6f);
                br_fx_sparks(at, back, 2, 5.0f + 0.25f * e->value);
            }
            br_camera_shake(0.10f);
            break;
        case EV_BOOST_START:
            br_camera_shake(0.25f);
            pg_pad_rumble(rumble_pad(), 0.0f, 0.7f, 220);
            break;
        case EV_LAND:
            if (e->value > 5.0f) {
                float sev = fminf(1.0f, e->value / 12.0f);
                br_camera_shake(0.2f + 0.5f * sev);
                pg_pad_rumble(rumble_pad(), 0.3f + 0.5f * sev, 0.2f, 160);
            }
            break;
        default: break;
        }
    }
}
void br_crash_render(SDL_Renderer *r, int phase) { (void)r; (void)phase; }
void br_crash_shutdown(void) {}
