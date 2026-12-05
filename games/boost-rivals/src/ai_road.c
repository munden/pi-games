/* ai_road.c - the road as the computer drivers see it.  This is the one place in the AI that knows how the track engine describes lanes:
 * everything else asks ai_road_at() / ai_extent() at the s it is interested in and never assumes a lane count, a lane centre or a
 * carriageway layout (2 to 6 lanes, one-way sections, divided carriageways, later junctions).
 *
 * Today the track engine answers br_track_lanes() with BR_LANES (4) entries, lane 0 at the right, the first half with the play direction.
 * When it grows a lane count per position, only the "adapter" block below changes (marked ADAPTER). */
#include "ai_priv.h"

/* ---- ADAPTER: lanes at s from the track engine -------------------------------------------------------------------------------- */
static int lanes_from_track(float s, float *d, int *dir, float *wall)
{
    BR_Lanes L;
    br_track_lanes(s, &L);
    int n = BR_LANES;
    if (n > AI_MAX_LANES) n = AI_MAX_LANES;
    for (int i = 0; i < n; i++) { d[i] = L.d[i]; dir[i] = L.dir[i]; }
    *wall = br_track_wall(s);
    return n;
}
/* a divided carriageway (a median the oncoming lanes cannot be entered across) is not described by the engine yet: 0 everywhere */
static int divided_at(float s) { (void)s; return 0; }
/* ---- end of the adapter ------------------------------------------------------------------------------------------------------- */

void ai_road_at(float s, AiRoad *r)
{
    r->n = lanes_from_track(s, r->d, r->dir, &r->wall);
    r->n_with = r->n_onc = 0;
    for (int i = 0; i < r->n; i++) { if (r->dir[i] > 0) r->n_with++; else r->n_onc++; }
    r->lane_w = r->n > 1 ? fabsf(r->d[0] - r->d[1]) : BR_LANE_W;
    if (r->lane_w < 2.0f || r->lane_w > 6.0f) r->lane_w = BR_LANE_W;
    r->oneway = r->n_onc == 0;
    r->divided = !r->oneway && divided_at(s);
}

void ai_extent(float s, float hw, AiExtent *e)
{
    AiRoad r;
    ai_road_at(s, &r);
    float wlo = 1e9f, whi = -1e9f, alo = 1e9f, ahi = -1e9f;
    for (int i = 0; i < r.n; i++) {
        float lo = r.d[i] - 0.5f * r.lane_w, hi = r.d[i] + 0.5f * r.lane_w;
        if (lo < alo) alo = lo;
        if (hi > ahi) ahi = hi;
        if (r.dir[i] > 0) { if (lo < wlo) wlo = lo; if (hi > whi) whi = hi; }
    }
    if (whi < wlo) { wlo = alo; whi = ahi; }                       /* no lane with the play direction (should not happen): use it all */
    float lim = r.wall - hw - 0.6f;
    float m = hw + 0.10f;                                           /* the car's flank stays 0.1 m inside the edge line */
    e->w_lo = ai_clampf(wlo + m, -lim, lim); e->w_hi = ai_clampf(whi - m, -lim, lim);
    if (e->w_hi < e->w_lo) e->w_hi = e->w_lo = 0.5f * (e->w_lo + e->w_hi);
    e->can_cross = r.n_onc > 0 && !r.divided;
    if (e->can_cross) { e->a_lo = ai_clampf(alo + m, -lim, lim); e->a_hi = ai_clampf(ahi - m, -lim, lim); }
    else { e->a_lo = e->w_lo; e->a_hi = e->w_hi; }
}

int ai_lane_nearest(const AiRoad *r, float d, int dir)
{
    int best = -1; float bd = 1e9f;
    for (int i = 0; i < r->n; i++) {
        if (dir != 0 && r->dir[i] != dir) continue;
        float x = fabsf(r->d[i] - d);
        if (x < bd) { bd = x; best = i; }
    }
    return best;
}
