/* drive_geo.c - strand-aware geometry for the race code (engine adoption).
 *
 * The track engine describes a position as one float extended s (strand * 32768 + local metres) plus a lateral offset d.  Raw
 * arithmetic on s is only valid inside one strand, so everything in the racing code that compared or advanced positions goes through here:
 *
 *   geo_rel(me, o, ...)   where another car is in my road frame (distance along, lateral), and whether it is on my level at all.
 *                         Same strand: the metres along the strand.  Different strands (a fork branch next to the spine, a cross street):
 *                         the world projection into my frame when it is near, the progress difference when it is far.  Cars on another
 *                         level (a deck over a road, a ramp over a street) are not related: returns 0.
 *   geo_advance(s, ds)    move a road position along its own strand (a branch continues onto the spine at its end, the spine wraps on a
 *                         loop and stops at the end of an open route).  Never teleports a car from a branch to the spine.
 *   geo_total_delta(a, b) race progress gained between two positions (strand aware, lap safe).
 *   geo_lap_len()         metres of one lap (closed) or of the whole route from the start line to the finish line (open).
 *   geo_to_go(c)          metres to the end of the race for a car (open route) / of the lap (closed).
 *
 * All of it is O(1) and allocation free. */
#include "drive_priv.h"

#include <math.h>

#define NEAR_M 140.0f

static inline float absf(float x) { return x < 0 ? -x : x; }

int geo_open(void) { return br_track_is_open(); }

float geo_lap_len(void)
{
    if (br_track_is_open()) {
        float f = br_track_finish_s(), s = br_track_start_s();
        return f > s ? f - s : br_track_length();
    }
    return br_track_length();
}

float geo_advance(float s, float ds) { return br_track_norm(s + ds); }

float geo_total_delta(float from_s, float to_s) { return br_track_pdelta(from_s, to_s); }

/* the lateral position of a car in the SPINE frame at its progress (for a car on a branch: how far it is from the spine's centre line) */
static float spine_d(const BR_Car *c, float prog)
{
    if (br_track_strand(c->s) == 0) return c->d;
    BR_TrackPoint sp; br_track_at(prog, &sp);
    float dx = c->pos.x - sp.pos.x, dz = c->pos.z - sp.pos.z;
    PG_V3 r = pg_v3_norm(pg_v3(sp.right.x, 0, sp.right.z));
    return dx * r.x + dz * r.z;
}

int geo_rel(const BR_Car *me, const BR_Car *o, float *rel_s, float *rel_d)
{
    int km = br_track_strand(me->s), ko = br_track_strand(o->s);
    if (km == ko) {
        *rel_s = br_track_delta(me->s, o->s);
        *rel_d = o->d - me->d;
        if (absf(*rel_s) < 40.0f) {                       /* the same strand but another part of it (a figure eight): the other level */
            float dx = o->pos.x - me->pos.x, dz = o->pos.z - me->pos.z;
            if (dx * dx + dz * dz < 900.0f && absf(o->pos.y - me->pos.y) > 3.2f) return 0;
        }
        return 1;
    }
    float dx = o->pos.x - me->pos.x, dz = o->pos.z - me->pos.z;
    float h2 = dx * dx + dz * dz;
    if (h2 < 1600.0f && absf(o->pos.y - me->pos.y) > 3.2f) return 0;     /* a road passing over or under mine */
    int cross = br_track_strand_kind(km) == BR_STRAND_CROSS || br_track_strand_kind(ko) == BR_STRAND_CROSS;
    if (h2 < NEAR_M * NEAR_M || cross) {
        /* near: the world projection into the frame of a road that is not the cross street (mine when it is not one) */
        BR_TrackPoint tp;
        int flip = 0;
        if (br_track_strand_kind(km) == BR_STRAND_CROSS && br_track_strand_kind(ko) != BR_STRAND_CROSS) { br_track_at(o->s, &tp); flip = 1; }
        else br_track_at(me->s, &tp);
        PG_V3 t = pg_v3_norm(pg_v3(tp.tan.x, 0, tp.tan.z)), r = pg_v3_norm(pg_v3(tp.right.x, 0, tp.right.z));
        float a = dx * t.x + dz * t.z, l = dx * r.x + dz * r.z;
        if (flip) { a = -a; l = -l; }
        *rel_s = a; *rel_d = l;
        return 1;
    }
    float pm = br_track_progress(me->s), po = br_track_progress(o->s);
    *rel_s = br_track_pdelta(pm, po);
    *rel_d = spine_d(o, po) - spine_d(me, pm);
    return 1;
}

/* metres of race left for a car: to the finish line of an open route, to the lap line of a closed one */
float geo_to_go(const BR_Car *c)
{
    float lap = geo_lap_len();
    if (br_track_is_open()) return lap - c->s_total;
    float done = c->s_total - (float)(c->lap - 1) * lap;
    return lap - done;
}

/* s on a strand the race uses: a cross street maps to its junction's spine position, a branch that is closed to racing (the wrong-way ramp of a
 * reversed route) to the spine at its gore.  Anything else is returned unchanged. */
float geo_race_s(float s)
{
    int k = br_track_strand(s);
    if (k == 0) return s;
    int kind = br_track_strand_kind(k);
    if (kind == BR_STRAND_CROSS) {
        BR_Junction J;
        for (int i = 0, n = br_junction_count(); i < n; i++) if (br_junction(i, &J) && J.strand == k) return J.s;
    } else if (kind == BR_STRAND_BRANCH) {
        BR_Branch b;
        for (int i = 0, n = br_track_branch_count(); i < n; i++) if (br_track_branch(i, &b) && b.strand == k) return b.closed_race ? b.s_from : s;
    }
    return s;
}

/* A computer driver whose car sits on a cross street (shoved or respawned at a junction mouth) is put back into the spine's frame: a cross street
 * is not part of any race path, and a driver that believed it was on one would follow it out of the world.  The car does not move, only its
 * (s, d) reference changes (a linear projection around the junction centre, good over the junction's few tens of metres). */
int geo_reseat_spine(BR_Car *c)
{
    int k = br_track_strand(c->s);
    if (k == 0 || br_track_strand_kind(k) != BR_STRAND_CROSS) return 0;
    BR_Junction J;
    int n = br_junction_count(), found = 0;
    for (int i = 0; i < n; i++) if (br_junction(i, &J) && J.strand == k) { found = 1; break; }
    if (!found) return 0;
    BR_TrackPoint tp;
    br_track_at(J.s, &tp);
    float dx = c->pos.x - tp.pos.x, dz = c->pos.z - tp.pos.z;
    float ds = dx * tp.tan.x + dz * tp.tan.z, dd = dx * tp.right.x + dz * tp.right.z;
    if (absf(ds) > 60.0f || absf(dd) > 40.0f) return 0;                  /* far from the spine: on the cross street proper, leave it */
    c->s = br_track_norm(J.s + ds); c->d = dd;
    return 1;
}
