/* world_loc.c - the location registry: all fifteen planned locations by extern descriptor (unbuilt ones are weak stubs, see
 * loc_stub_*.c), the ten link routes between them, the layout index space and the map polylines.  NOTHING here is edited by a builder.
 *
 * Layout indices (br_track_load): 0..5 the six legacy tracks, 6 engine test, 7 long synthetic loop, 8 chain test, 9 the kit showroom,
 * 10..24 the locations in registry order, 25..34 the link routes.  An index whose location is not built loads a legacy layout of the
 * same region instead (and logs it), so every index is playable at every stage of the project. */
#include "loc.h"
#include "track_priv.h"

const WLoc LOC_kitshow __attribute__((weak)) = LOC_STUB("kit-showroom", "Kit Showroom", BR_REGION_COAST);

static const WLoc *const W_LOCS[BR_LOC_COUNT] = {
    &LOC_gull_head, &LOC_terracotta_hills, &LOC_marina_mile, &LOC_quarry_run, &LOC_old_canal_town,
    &LOC_skyline_loop, &LOC_stack_interchange, &LOC_refinery_mile, &LOC_airfield_run, &LOC_silo_plains,
    &LOC_glacier_pass, &LOC_fjord_shelf, &LOC_redrock_canyon, &LOC_rainforest_spur, &LOC_cinder_rim,
};
/* link routes: the end of one location's loop (link_out) into the start of the next one's (link_in), by registry index */
static const int W_LINKS[BR_LINK_COUNT][2] = {
    { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 4 }, { 5, 6 }, { 6, 7 }, { 7, 8 }, { 8, 9 }, { 10, 11 }, { 12, 13 },
};

const WLoc *w_loc(int k) { return k >= 0 && k < BR_LOC_COUNT ? W_LOCS[k] : NULL; }
int w_loc_index_of(const char *id)
{
    for (int i = 0; i < BR_LOC_COUNT; i++) if (W_LOCS[i]->id && strcmp(W_LOCS[i]->id, id) == 0) return 10 + i;
    return -1;
}
const WLoc *w_loc_of_def(const WTrackDef *d)
{
    if (!d) return NULL;
    if (d->nlegs > 0 && d->legs) d = d->legs[0].def;
    for (int i = 0; i < BR_LOC_COUNT; i++) if (W_LOCS[i]->built && d == &W_LOCS[i]->track) return W_LOCS[i];
    if (LOC_kitshow.built && d == &LOC_kitshow.track) return &LOC_kitshow;
    return NULL;
}
const WTrackDef *w_link_def(int k)
{
    if (k < 0 || k >= BR_LINK_COUNT) return NULL;
    const WLoc *a = W_LOCS[W_LINKS[k][0]], *b = W_LOCS[W_LINKS[k][1]];
    if (!a->built || a->link_out.s1 <= a->link_out.s0) return NULL;
    static WLeg legs[2];
    legs[0] = (WLeg){ &a->track, a->link_out.s0, a->link_out.s1 };
    if (b->built) {
        if (b->link_in.s1 <= b->link_in.s0) return NULL;
        legs[1] = (WLeg){ &b->track, b->link_in.s0, b->link_in.s1 };
    } else if (b->region == BR_REGION_COAST) {
        legs[1] = (WLeg){ &W_TRACKS[0], 3900.0f, 5400.0f };        /* the neighbour is not built: a stretch of the legacy coast track stands in */
    } else {
        return NULL;
    }
    return trk_compose(legs, 2, 72.0f, 120.0f);
}

/* ---------------------------------------------------------------- public API (br.h, "World pipeline additions") */
int br_loc_count(void) { return BR_LOC_COUNT; }
const char *br_loc_id(int k) { const WLoc *l = w_loc(k); return l ? l->id : ""; }
const char *br_loc_name(int k) { const WLoc *l = w_loc(k); return l ? l->name : ""; }
const char *br_loc_region_name(int region) { return region == BR_REGION_COAST ? "Sunward Coast" : region == BR_REGION_CITY ? "Iron Basin" : "Frost and Wild"; }
int br_loc_region(int k) { const WLoc *l = w_loc(k); return l ? l->region : 0; }
int br_loc_built(int k) { const WLoc *l = w_loc(k); return l && l->built; }
int br_loc_layout(int k) { return k >= 0 && k < BR_LOC_COUNT ? BR_LAYOUT_LOC0 + k : 0; }
const char *br_loc_landmark(int k) { const WLoc *l = w_loc(k); return l && l->landmark_name ? l->landmark_name : ""; }
float br_loc_lap_estimate(int k) { const WLoc *l = w_loc(k); return l && l->built ? (l->track.lap_estimate > 0 ? l->track.lap_estimate : 0.0f) : 0.0f; }

static float path_len(const TCmd *p, int n)
{
    float L = 0;
    for (int i = 0; i < n && p[i].op != TC_END; i++) L += p[i].op == TC_STRAIGHT ? p[i].a : p[i].a * fabsf(p[i].b) * PG_PI / 180.0f;
    return L;
}
float br_loc_length(int k) { const WLoc *l = w_loc(k); return l && l->built && l->track.path ? path_len(l->track.path, l->track.npath) : 0.0f; }

/* the map polyline: the hand-drawn one of the descriptor, else the turtle path integrated every ~25 m (x east, y north) */
int br_loc_map(int k, float *xy, int max_pts)
{
    const WLoc *l = w_loc(k);
    if (!l || !l->built || max_pts < 2) return 0;
    if (l->map && l->nmap > 0) { int n = l->nmap < max_pts ? l->nmap : max_pts; for (int i = 0; i < n; i++) { xy[2 * i] = l->map[i][0]; xy[2 * i + 1] = l->map[i][1]; } return n; }
    if (!l->track.path) return 0;
    float x = 0, y = 0, h = 0;                      /* heading 0 = north, + turns right */
    int n = 0;
    xy[0] = x; xy[1] = y; n = 1;
    float tot = path_len(l->track.path, l->track.npath), step = fmaxf(25.0f, tot / (float)(max_pts - 2));   /* long laps: coarser steps, never truncated */
    for (int i = 0; i < l->track.npath && l->track.path[i].op != TC_END; i++) {
        const TCmd *c = &l->track.path[i];
        float len = c->op == TC_STRAIGHT ? c->a : c->a * fabsf(c->b) * PG_PI / 180.0f;
        int steps = (int)ceilf(len / step);
        if (steps < 1) steps = 1;
        float ds = len / (float)steps;
        for (int q = 0; q < steps && n < max_pts; q++) {
            if (c->op == TC_STRAIGHT) { x += sinf(h) * ds; y += cosf(h) * ds; }
            else {
                float dh = (c->b < 0 ? -1.0f : 1.0f) * ds / c->a;
                float hm = h + 0.5f * dh;
                x += sinf(hm) * ds; y += cosf(hm) * ds; h += dh;
            }
            xy[2 * n] = x; xy[2 * n + 1] = y; n++;
        }
    }
    return n;
}
int br_loc_link_count(void) { return BR_LINK_COUNT; }
int br_loc_link_layout(int k) { return k >= 0 && k < BR_LINK_COUNT ? BR_LAYOUT_LINK0 + k : 0; }
int br_loc_link_ends(int k, int *a, int *b)
{
    if (k < 0 || k >= BR_LINK_COUNT) return 0;
    if (a) *a = W_LINKS[k][0];
    if (b) *b = W_LINKS[k][1];
    const WLoc *la = W_LOCS[W_LINKS[k][0]], *lb = W_LOCS[W_LINKS[k][1]];
    return la->built && lb->built && la->link_out.s1 > la->link_out.s0 && lb->link_in.s1 > lb->link_in.s0;
}
int br_track_loc(void)
{
    for (int i = 0; i < BR_LOC_COUNT; i++) if (W_LOCS[i]->built && TD == &W_LOCS[i]->track) return i;
    return -1;
}
