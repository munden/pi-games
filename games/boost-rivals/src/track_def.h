/* track_def.h - the AUTHORING format of a location (track engine v2).  Included by world.h; content builders write C tables with
 * these types (see the README section "Track engine" and track_data.c for a complete example).
 *
 * A location is one closed loop, the SPINE, plus optional extras that all refer to the spine by its own metres `s`:
 *   - the spine geometry: a closed B-spline control polygon `cp` (legacy tracks) OR a turtle path `path` (new tracks);
 *   - elevation knots, BR_TF_* features, terrain sides (as before);
 *   - road profiles + sections: lane counts 2..6, directions, widths, median, edges, parking, bus lane, tram inlay ...;
 *   - bank overrides, branches (fork + rejoin), junctions (cross streets), declared over/under crossings, set pieces;
 *   - routes: forward / reverse and sub-loops or links cut out of the same data.
 * Everything is optional: a track that only fills the first fields (the six legacy tracks) gets the default 2 + 2 road. */
#ifndef TRACK_DEF_H
#define TRACK_DEF_H

#include "br.h"

#include <stdint.h>

/* ---------------------------------------------------------------- road cross-section */
#define MED_DOUBLE   BR_MED_DOUBLE      /* painted double line, no median strip (the old road)       */
#define MED_DASH     BR_MED_DASH        /* a single dashed line                                       */
#define MED_NONE     BR_MED_NONE        /* no centre marking (one-way roads)                          */
#define MED_KERB     BR_MED_KERB        /* raised kerb strip, paved                                   */
#define MED_BARRIER  BR_MED_BARRIER     /* barrier-divided carriageways (a barrier on each side of the gap, grass between) */
#define MED_TREES    BR_MED_TREES       /* grass strip with trees                                     */
/* what stands at the outer edge of the road.  EDGE_AUTO is the legacy rule (guard rail, jersey barrier in the city / on structures) */
#define EDGE_AUTO    BR_EDGE_AUTO
#define EDGE_BEAM    BR_EDGE_BEAM       /* W-beam rail on posts, rumble kerb                           */
#define EDGE_JERSEY  BR_EDGE_JERSEY     /* concrete barrier                                            */
#define EDGE_KERB    BR_EDGE_KERB       /* kerb + pavement (shoulder = pavement width)                 */
#define EDGE_WALL    BR_EDGE_WALL       /* tall wall straight up from the road                         */
#define EDGE_CLIFF   BR_EDGE_CLIFF      /* rock face (cutting) or low parapet over a drop              */
#define EDGE_OPEN    BR_EDGE_OPEN       /* open verge / run-off: gravel, no barrier                    */
#define EDGE_WATER   BR_EDGE_WATER      /* low quay wall, water beyond                                 */
/* profile flags */
enum { PF_BUS = 1,         /* the outermost right lane is a bus lane (red surface)                                              */
       PF_TRAM = 2,        /* tram rails inlaid in the innermost right lane                                                     */
       PF_KEEPDIR = 4,     /* lane directions are kept when the route is reversed (a road with no traffic semantics)            */
       PF_ARROWS = 8,      /* painted arrows on every lane every 130 m (default on for roads without PF_NOARROWS)               */
       PF_NOARROWS = 16,
       PF_WORKS = 32,      /* road works: the outer right lane is closed with cones and barriers                                */
       PF_PARKED = 64      /* parked vehicles are expected in the parking lanes (traffic.c asks br_track_parking())             */
};

typedef struct {
    uint8_t nl, nr;         /* driving lanes left (d < 0, oncoming) and right (d > 0, with the player) of the median; nl + nr = 2..6.
                               nl = 0: one-way, all lanes right of the reference line (and the reference line is the left edge) */
    float   lane_w;         /* 0 = 3.6 m                                                                                        */
    float   med_w;          /* width of the median strip between the two halves (0 for MED_DOUBLE / MED_DASH / MED_NONE)         */
    uint8_t med;            /* MED_*                                                                                            */
    uint8_t edge_l, edge_r; /* EDGE_*                                                                                           */
    float   sh_l, sh_r;     /* paved shoulder / pavement between the lanes (and parking) and the edge object; 0 = default of the edge */
    float   park_l, park_r; /* parking lane width outside the driving lanes (0 none, 2.4 typical)                                */
    uint16_t flags;         /* PF_*                                                                                             */
} WProfile;

/* from s0 on the road has profile `prof`; lanes, widths and the median change smoothly over `taper` metres starting at s0
 * (0 = 70 m; a lane that disappears gets diagonal taper markings).  The first entry must have s0 = 0. */
typedef struct { float s0; int prof; float taper; } WPSec;

/* ---------------------------------------------------------------- geometry commands (turtle path) */
typedef struct { int op; float a, b; } TCmd;
enum { TC_END = 0, TC_STRAIGHT, TC_ARC };
#define T_STRAIGHT(len)       { TC_STRAIGHT, (len), 0.0f }
#define T_ARC(radius, deg)    { TC_ARC, (radius), (deg) }       /* deg > 0 turns right (clockwise seen from above), < 0 left */
#define T_END                 { TC_END, 0.0f, 0.0f }

/* ---------------------------------------------------------------- extras along the spine */
typedef struct { float s0, s1, deg; } WBank;     /* explicit banking (degrees, + = right edge lower) over a range, blended in and out over 40 m */

/* a branch: leaves the spine on the RIGHT at s_from (the gore), rejoins at s_to.  The branch is a one-way road (profile nl = 0, nr = 1..3)
 * whose centre line is the spine's right road edge plus an offset curve: offs[] = { t (0..1 along the branch), extra offset in m },
 * linear in between and smoothed (zero at both ends so it leaves and joins tangentially).  `dy` = elevation offsets (m) relative to the
 * straight blend of the two joint heights (zero at both ends), so a branch can go over or under the spine. */
typedef struct { float t, v; } WKnotF;
typedef struct {
    float s_from, s_to;
    int   prof;                          /* profile index of the branch road (nl = 0)                                    */
    const WKnotF *offs; int noffs;
    const WKnotF *dy;   int ndy;
    int   side_l, side_r;                /* terrain sides of the branch (BR_SIDE_*)                                      */
    uint32_t flags;                      /* BR_TF_* applied to the whole branch                                          */
    int   open_traffic;                  /* 1: traffic may use it                                                        */
    int   closed_race;                   /* 1: AI should not pick it                                                     */
} WBranch;

/* an at-grade crossroads: a cross street through the spine at s.  The spine must be flat and unbanked there (the builder flattens
 * bank; the validator checks the slope). */
typedef struct {
    float s;
    float angle;                         /* degrees between the spine and the cross street, 90 = square (60..120)        */
    int   prof;                          /* cross street profile                                                         */
    float half_len;                      /* length of the drawn cross street on each side, m (0 = 240)                   */
    float cycle, cross_green;            /* signal: cycle length in s (0 = 20) and seconds of green for the cross street  */
} WJunc;

/* a declared over/under crossing: the spine passes over itself (or over a branch).  s_over is the upper road, s_under the lower one.
 * The builder marks a deck on the upper road; the validator then accepts the plan intersection and checks the clearance. */
typedef struct { float s_over, s_under; } WXing;

/* roadworks: lane closure with cones from s0 to s1 (the outer right lane is taken out of use) */
typedef struct { float s0, s1; } WWorks;

/* a route variant cut out of the same data: the whole spine, or the range [s0, s1] of it; `connect` closes a range into a loop with
 * an automatic connector road, otherwise it is an open link (point to point). */
enum { ROUTE_FULL, ROUTE_RANGE_LOOP, ROUTE_LINK };
typedef struct { const char *name; int kind; float s0, s1; float connector_len; } WRoute;

/* a LINK route is point to point: start line after a short lead-in, a separate finish line before a run-out, no laps, s never wraps. */

/* scenery kit per section: which props and which kind of roadside this stretch gets (a lap can pass through several settings) */
enum { KIT_DEFAULT, KIT_TOWN, KIT_FOREST, KIT_ROCK, KIT_BOULEVARD, KIT_MOTORWAY, KIT_PORT, KIT_COAST, KIT_COUNT };
typedef struct { float s0, s1; int kit; } WKitSec;

/* overhead structures over the road: first-class section tags with collision-free clearance (>= 6 m over the road surface).  Columns
 * stand outside the barriers (or in a solid median), never on the carriageway. */
enum { OV_GANTRY, OV_FOOTBRIDGE, OV_RAIL, OV_TRUSS, OV_PIPE, OV_CANOPY, OV_COUNT };
typedef struct { float s0, s1; int kind; } WOver;       /* the structure spans s0..s1 (a gantry or footbridge: use the same s0 and s1 + 4) */

/* chained routes: a route made of ranges of the spines of several locations (a LINK of 10 to 14 km, or a long loop).  Every leg must
 * come from a definition with a turtle path.  Leg k+1 starts where leg k ends, with the heading and the height of the end of leg k. */
typedef struct { const struct WTrackDefS *def; float s0, s1; } WLeg;

#endif
