/* ai_road.c - the road as the computer drivers see it.  This is the one place in the AI that knows how the track engine describes lanes:
 * everything else asks ai_road_at() / ai_extent() at the s it is interested in and never assumes a lane count, a lane centre or a
 * carriageway layout (2 to 6 lanes, one-way sections, divided carriageways, later junctions).
 *
 * Today the track engine answers br_track_lanes() with BR_LANES (4) entries, lane 0 at the right, the first half with the play direction.
 * When it grows a lane count per position, only the "adapter" block below changes (marked ADAPTER). */
#include "ai_priv.h"

/* ---- ADAPTER: lanes at s from the track engine -------------------------------------------------------------------------------- */
static int lanes_from_track(float s, AiRoad *r)
{
    BR_Lanes L;
    br_track_lanes(s, &L);
    BR_RoadXS x;
    br_track_xs(s, &x);
    int n = L.n;
    if (n > AI_MAX_LANES) n = AI_MAX_LANES;
    if (n < 1) { n = 1; L.d[0] = 0.5f * (x.el + x.er); L.dir[0] = 1; L.w[0] = x.lane_w; L.ends[0] = 999.0f; L.kind[0] = 0; }
    for (int i = 0; i < n; i++) {
        r->d[i] = L.d[i]; r->dir[i] = L.dir[i]; r->w[i] = L.w[i] > 0.5f ? L.w[i] : x.lane_w;
        r->ends[i] = L.ends[i]; r->kind[i] = L.kind[i];
    }
    r->wall_l = x.open_l ? x.wl + 6.0f : x.wl; r->wall_r = x.open_r ? x.wr + 6.0f : x.wr;
    r->wall = r->wall_l > r->wall_r ? r->wall_l : r->wall_r;
    r->el = x.el; r->er = x.er;
    r->lane_w = x.lane_w > 2.0f && x.lane_w < 6.0f ? x.lane_w : BR_LANE_W;
    r->divided = x.divided;
    r->park_l = x.park_l; r->park_r = x.park_r;
    return n;
}
/* ---- end of the adapter ------------------------------------------------------------------------------------------------------- */

void ai_road_at(float s, AiRoad *r)
{
    r->n = lanes_from_track(s, r);
    r->n_with = r->n_onc = 0;
    for (int i = 0; i < r->n; i++) { if (r->dir[i] > 0) r->n_with++; else r->n_onc++; }
    r->oneway = r->n_onc == 0;
    if (r->oneway) r->divided = 0;
}

void ai_extent(float s, float hw, AiExtent *e)
{
    AiRoad r;
    ai_road_at(s, &r);
    float wlo = 1e9f, whi = -1e9f, alo = 1e9f, ahi = -1e9f;
    for (int i = 0; i < r.n; i++) {
        float lo = r.d[i] - 0.5f * r.w[i], hi = r.d[i] + 0.5f * r.w[i];
        if (r.w[i] < r.lane_w) { if (r.d[i] > 0) lo = hi - r.lane_w; else hi = lo + r.lane_w; }   /* a tapering lane: its full edge is wherever the asphalt still is */
        if (lo < alo) alo = lo;
        if (hi > ahi) ahi = hi;
        if (r.dir[i] > 0) {
            if ((r.kind[i] & BR_LANE_TAPER) && r.ends[i] < 160.0f && r.n_with > 1) continue;   /* a lane that is about to end: merge early, do not plan on it */
            if (lo < wlo) wlo = lo;
            if (hi > whi) whi = hi;
        }
    }
    if (whi < wlo) { wlo = alo; whi = ahi; }                       /* no lane with the play direction (should not happen): use it all */
    float lim_l = r.wall_l - hw - 0.6f, lim_r = r.wall_r - hw - 0.6f;      /* the barriers need not be symmetric */
    if (lim_l < 0.2f) lim_l = 0.2f;
    if (lim_r < 0.2f) lim_r = 0.2f;
    float m = hw + 0.10f;                                           /* the car's flank stays 0.1 m inside the edge line */
    e->w_lo = ai_clampf(wlo + m, -lim_l, lim_r); e->w_hi = ai_clampf(whi - m, -lim_l, lim_r);
    if (e->w_hi < e->w_lo) e->w_hi = e->w_lo = 0.5f * (e->w_lo + e->w_hi);
    e->can_cross = r.n_onc > 0 && !r.divided;
    if (e->can_cross) { e->a_lo = ai_clampf(alo + m, -lim_l, lim_r); e->a_hi = ai_clampf(ahi - m, -lim_l, lim_r); }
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
