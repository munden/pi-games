/* hud_route.c - the open-route progress plate, its "to go" cues, and the minimap.
 *
 * Open (point-to-point) route: the lap plate is replaced by a plate with the distance still to drive, a progress bar with the rivals' marks and the
 * percentage; cues "1 KM TO GO", "500 M TO GO", "250 M TO GO" and "HALF WAY" appear once each.
 * Minimap (every road with a race, not in a crash shot): the spine and its branches from br_track_polyline, the finish line of an open route, the rivals
 * (small red marks) and the player (gold mark with a glow).  North is up.  It sits right of centre below the lap plate: clear of the top corners
 * (the parent gate) and of the boost bar, the risk list and the speedometer. */
#include "flow.h"
#include "hud_gfx.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef BR_MAX_RACERS
#define BR_MAX_RACERS 8                  /* car slots 0..7: the player and up to seven rivals */
#endif
#define MAXS 8
#define MAXP 260
#define MAP_X 782.0f
#define MAP_Y 96.0f
#define MAP_W 138.0f
#define MAP_H 138.0f

static struct { int key; int ns; int n[MAXS]; int kind[MAXS]; float xy[MAXS][MAXP * 2]; float sc, ox, oz; } M;
static int cue_flags;
static float cue_total;

void hud_route_reset(void) { cue_flags = 0; cue_total = 0; M.key = -1; }

static float rem_m(void)
{
    const BR_Car *p = br_player();
    float r = br_track_finish_s() - br_track_progress(p->s);
    return r < 0 ? 0 : r;
}

void hud_route_update(void)
{
    if (!br_track_is_open() || br_flow_screen() != SC_RACE) return;
    const BR_Car *p = br_player();
    if (p->flags & BR_CF_WRECKED) return;
    if (cue_total <= 0) cue_total = br_track_finish_s() - br_track_start_s();
    float rem = rem_m();
    if (cue_total > 1500.0f && rem > cue_total * 0.46f && rem < cue_total * 0.5f && !(cue_flags & 8)) { cue_flags |= 8; hud_cue("HALF WAY", 1.8f); }
    if (cue_total > 2500.0f && rem < 1000.0f && rem > 900.0f && !(cue_flags & 1)) { cue_flags |= 1; hud_cue("1 KM TO GO", 2.0f); }
    if (cue_total > 1200.0f && rem < 500.0f && rem > 430.0f && !(cue_flags & 2)) { cue_flags |= 2; hud_cue("500 M TO GO", 2.0f); }
    if (cue_total > 600.0f && rem < 250.0f && rem > 190.0f && !(cue_flags & 4)) { cue_flags |= 4; hud_cue("250 M TO GO", 2.0f); }
}

/* ---- progress plate (open routes) */
void hud_draw_route_plate(SDL_Renderer *r, void (*plate_fn)(SDL_Renderer *, float, float, float, float, PG_Color))
{
    const BR_Car *p = br_player();
    float w = 236, x = 960 - 116 - w, y = 16;
    float total = br_track_finish_s() - br_track_start_s();
    if (total < 50.0f) total = 50.0f;
    float rem = rem_m();
    float frac = 1.0f - rem / total;
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    plate_fn(r, x, y, w, 66, GX_CYAN);
    char b[32];
    if (rem >= 1000.0f) snprintf(b, sizeof b, "%.1f", rem / 1000.0f); else snprintf(b, sizeof b, "%d", (int)(rem + 0.5f));
    float tw = gx_text(r, x + 26, y + 8, 30, GX_WHITE, GXC(150, 200, 255), GXT_LEFT, b);
    gx_text(r, x + 26 + tw + 6, y + 22, 16, GX_LAV, GX_LAV, GXT_NOSHADOW, rem >= 1000.0f ? "KM" : "M");
    gx_textf(r, x + w - 22, y + 12, 22, GXC(190, 208, 255), GXC(110, 140, 220), GXT_RIGHT, "%d%%", (int)(frac * 100.0f));
    /* the bar */
    float bx = x + 22, by = y + 48, bw = w - 44, bh = 8;
    gx_rect(r, bx, by, bw, bh, GXA(0, 0, 0, 170));
    gx_rect_gradh(r, bx, by, bw * frac, bh, GXC(60, 160, 255), GXC(120, 230, 255));
    const BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_RACERS; i++) {
        if (cs[i].role != BR_ROLE_RIVAL || (cs[i].flags & (BR_CF_WRECKED | BR_CF_GHOST))) continue;
        float f = 1.0f - (br_track_finish_s() - br_track_progress(cs[i].s)) / total;
        f = f < 0 ? 0 : f > 1 ? 1 : f;
        gx_rect(r, bx + bw * f - 2, by - 3, 4, bh + 6, GXC(255, 110, 80));
    }
    gx_rect(r, bx + bw * frac - 3, by - 5, 6, bh + 10, GX_GOLD);
    gx_rect(r, bx + bw - 2, by - 5, 4, bh + 10, GX_WHITE);
    (void)p;
}

/* ---- minimap */
static void build_map(void)
{
    M.ns = 0;
    float mnx, mnz, mxx, mxz;
    br_track_bounds(&mnx, &mnz, &mxx, &mxz);
    float ex = mxx - mnx, ez = mxz - mnz;
    if (ex < 50) ex = 50;
    if (ez < 50) ez = 50;
    float sc = fminf((MAP_W - 16.0f) / ex, (MAP_H - 16.0f) / ez);
    M.sc = sc; M.ox = MAP_X + MAP_W * 0.5f - (mnx + mxx) * 0.5f * sc; M.oz = MAP_Y + MAP_H * 0.5f - (mnz + mxz) * 0.5f * sc;
    int ns = br_track_strand_count();
    for (int k = 0; k < ns && M.ns < MAXS; k++) {
        int kind = br_track_strand_kind(k);
        if (kind == BR_STRAND_CROSS) continue;
        float len = br_track_strand_len(k);
        float step = fmaxf(8.0f, len / (float)(MAXP - 2));
        static float tmp[MAXP * 2];
        int n = br_track_polyline(k, step, tmp, MAXP);
        if (n < 2) continue;
        for (int i = 0; i < n; i++) { M.xy[M.ns][i * 2] = M.ox + tmp[i * 2] * sc; M.xy[M.ns][i * 2 + 1] = M.oz + tmp[i * 2 + 1] * sc; }
        M.n[M.ns] = n; M.kind[M.ns] = kind; M.ns++;
    }
}

static void mark(SDL_Renderer *r, const BR_Car *c, float rad, PG_Color col)
{
    float x = M.ox + c->pos.x * M.sc, y = M.oz + c->pos.z * M.sc;
    if (x < MAP_X || x > MAP_X + MAP_W || y < MAP_Y || y > MAP_Y + MAP_H) return;
    gx_circle(r, x, y, rad, col, col);
}

void hud_draw_minimap(SDL_Renderer *r)
{
    int key = br_track_index() * 64 + br_track_route_index() * 2 + br_track_reversed();
    if (M.key != key) { build_map(); M.key = key; }
    if (M.ns == 0) return;
    gx_slab(r, MAP_X, MAP_Y, MAP_W, MAP_H, 10.0f, GXA(8, 10, 34, 150), GXA(8, 10, 34, 150));
    for (int pass = 0; pass < 2; pass++)
        for (int k = 0; k < M.ns; k++) {
            float th = pass == 0 ? (M.kind[k] == BR_STRAND_MAIN ? 5.0f : 4.0f) : (M.kind[k] == BR_STRAND_MAIN ? 3.0f : 2.0f);
            PG_Color c = pass == 0 ? GXA(0, 0, 0, 200) : (M.kind[k] == BR_STRAND_MAIN ? GXC(190, 205, 255) : GXC(120, 200, 230));
            for (int i = 0; i + 1 < M.n[k]; i++) gx_line(r, M.xy[k][i * 2], M.xy[k][i * 2 + 1], M.xy[k][i * 2 + 2], M.xy[k][i * 2 + 3], th, c);
        }
    if (br_track_is_open()) {
        PG_V3 f = br_track_world(br_track_finish_s(), 0.0f), st = br_track_world(br_track_start_s(), 0.0f);
        gx_diamond(r, M.ox + f.x * M.sc, M.oz + f.z * M.sc, 6.0f, GX_WHITE, GXC(30, 30, 40));
        gx_circle(r, M.ox + st.x * M.sc, M.oz + st.z * M.sc, 3.5f, GX_GREEN, GX_GREEN);
    }
    const BR_Car *cs = br_cars();
    for (int i = 0; i < BR_MAX_RACERS; i++)
        if (cs[i].role == BR_ROLE_RIVAL && !(cs[i].flags & (BR_CF_WRECKED | BR_CF_GHOST))) mark(r, &cs[i], 3.5f, GXC(255, 110, 80));
    const BR_Car *p = br_player();
    mark(r, p, 5.5f, GX_GOLD);
}
