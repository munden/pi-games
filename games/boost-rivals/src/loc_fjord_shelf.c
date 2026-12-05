/* loc_fjord_shelf.c - FJORD SHELF, Frost and Wild.  An overcast run round the head of a fjord: a ferry terminal, a 1 + 1 shelf cut into the slate
 * wall with the water 50 m below on the right, a chain of six short tunnels (a different mouth for each), a rock-fall net, a fish-farm village on
 * stilts at sea level with a jetty fork, the fog-banked shelf, a long suspension bridge over the narrows and a hairpin descent to the ferry again.
 *
 * SHAPE: an irregular kidney loop of 7,912 m, the water on the inside (the right of the road all the way round).  No straight longer than 880 m.
 *
 *   s       set piece
 *   0       Ferry Terminal: 2 + 2 quay road, the ferry on the right, queuing trucks and containers on the left, start line
 *   430     Shelf Bends: 1 + 1 road cut into the slate, a waterfall under the road
 *   1190    Tunnel Chain: six tunnels of 130 to 160 m (arch, timber, rock, concrete, brick, rock), shelf between
 *   3600    Rock-fall Net: a steel gallery over the road
 *   4150    Fish-farm Village at sea level: stilt houses, pontoons, a jetty fork (s = 5,100 to 5,400 is the fork, see below)
 *   5102    Fog Shelf: fog banks over the road, the far shelf appears and disappears
 *   5780    Narrows Bridge: 580 m suspension bridge, towers every 140 m
 *   6821    Hairpin Descent: two R60 switchbacks down to the terminal */
#include "loc.h"
#include "kit_land.h"
#include "kit_frost.h"

static const TCmd path[] = {
    T_STRAIGHT(300.0f), T_ARC(300.0f, 25.0f), T_STRAIGHT(200.0f), T_ARC(250.0f, -30.0f), T_STRAIGHT(400.0f), T_ARC(400.0f, 40.0f),
    T_STRAIGHT(300.0f), T_ARC(300.0f, -30.0f), T_STRAIGHT(350.0f), T_ARC(260.0f, 45.0f), T_ARC(200.0f, 45.0f), T_STRAIGHT(150.0f),
    T_STRAIGHT(140.7f), T_ARC(300.0f, 60.0f), T_STRAIGHT(250.0f), T_ARC(200.0f, -45.0f), T_STRAIGHT(300.0f), T_ARC(300.0f, 70.0f),
    T_STRAIGHT(300.0f), T_ARC(180.0f, 50.0f), T_STRAIGHT(200.0f), T_ARC(180.0f, -50.0f), T_STRAIGHT(300.0f), T_ARC(220.0f, 60.0f),
    T_STRAIGHT(883.1f), T_ARC(250.0f, 70.0f), T_STRAIGHT(300.0f), T_ARC(60.0f, -180.0f), T_STRAIGHT(120.0f), T_ARC(60.0f, 180.0f),
    T_STRAIGHT(120.0f), T_ARC(200.0f, 50.0f),
    T_END
};

static const WKnot f_kn[] = {
    { 0, 4.0f, 0 }, { 300, 4.0f, 0.004f }, { 760, 14.0f, 0.0200f }, { 1160, 26.0f, 0.0250f }, { 1441, 34.0f, 0.0250f }, { 1898, 44.0f, 0.0200f },
    { 2248, 50.0f, 0.0120f }, { 2900, 56.0f, 0.0060f }, { 3214, 56.0f, 0.0 }, { 3464, 54.0f, -0.0060f }, { 3921, 40.0f, -0.0300f },
    { 4287, 14.0f, -0.0500f }, { 4587, 8.0f, -0.0100f }, { 4745, 8.0f, 0.0 }, { 5102, 14.0f, 0.0250f }, { 5402, 30.0f, 0.0450f },
    { 5632, 52.0f, 0.0500f }, { 5780, 55.0f, 0.0050f }, { 6360, 55.0f, 0.0 }, { 6515, 56.0f, 0.0 }, { 6821, 50.0f, -0.0150f },
    { 7121, 44.0f, -0.0250f }, { 7309, 36.0f, -0.0350f }, { 7429, 28.0f, -0.0450f }, { 7618, 20.0f, -0.0350f }, { 7738, 12.0f, -0.0400f },
    { 7912, 4.0f, 0.0 },
};
static const WFeat ft[] = {
    { BR_TF_TUNNEL, 1200, 1350 }, { BR_TF_TUNNEL, 1560, 1700 }, { BR_TF_TUNNEL, 1950, 2090 }, { BR_TF_TUNNEL, 2300, 2450 },
    { BR_TF_TUNNEL, 2640, 2780 }, { BR_TF_TUNNEL, 3000, 3150 }, { BR_TF_BRIDGE, 5780, 6360 },
};
static const WSide sd[] = {
    { 0, 700, BR_SIDE_FLAT, BR_SIDE_WATER },             /* the terminal quay */
    { 4150, 4900, BR_SIDE_FLAT, BR_SIDE_WATER },         /* the village at sea level */
    { 5700, 6440, BR_SIDE_WATER, BR_SIDE_WATER },        /* the narrows */
    { 7121, 7738, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* the hairpins */
    { 7738, 7912, BR_SIDE_FLAT, BR_SIDE_WATER },
};
static const WProfile prof[] = {
    /* 0 terminal: 2 + 2 quay road, ferry side on the right */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_KERB, EDGE_WATER, 2.4f, 2.4f, 0, 0, 0 },
    /* 1 the shelf: 1 + 1, rock face on the left, beam rail over the drop on the right */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_CLIFF, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 2 narrows bridge: 2 + 2 */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 3 the jetty fork road: one way */
    { 0, 1, 3.8f, 0, MED_NONE, EDGE_BEAM, EDGE_WATER, 2.0f, 2.0f, 0, 0, PF_NOARROWS },
    /* 4 the village: 1 + 1 with kerbs and the harbour on the right */
    { 1, 1, 3.7f, 0, MED_DOUBLE, EDGE_KERB, EDGE_WATER, 2.6f, 2.6f, 0, 0, 0 },
    /* 5 hairpins: 1 + 1 with beam rails on both sides */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 450, 1, 60 }, { 4150, 4, 40 }, { 4800, 1, 50 }, { 5750, 2, 30 }, { 6400, 1, 40 }, { 7090, 5, 40 }, { 7738, 0, 50 },
};
static const WKnotF fk_offs[] = { { 0.12f, 9.0f }, { 0.5f, 30.0f }, { 0.88f, 9.0f } };
static const WBranch br[] = { { 5110, 5400, 3, fk_offs, 3, NULL, 0, BR_SIDE_FLAT, BR_SIDE_WATER, 0, 1, 0 } };
static const WOver ov[] = { { 60, 64, OV_GANTRY }, { 7850, 7854, OV_GANTRY } };
/* the two sides of the kidney are 1.5 km apart, so there is no cut-through: a short race is a sprint over the second half, rock-fall net to the foot of the hairpin descent (4.1 km, with the jetty fork, the bridge and the hairpins) */
static const WRoute routes[] = { { "ferry sprint", ROUTE_LINK, 3600, 7738, 0 } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 7912, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Ferry Terminal 0..450: the ferry, queued trucks, containers, the terminal building */
    RULE(10, 440, KP_SHIP, RS_RIGHT, 300, 20.0f, 0, 0, 0, 90, 100, 0, RF_WATER),
    RULE(10, 430, KPX_TRUCK, RS_LEFT, 15, 4.5f, 2, 0.4f, 0.1f, 0, 0, 0, 0),
    RULE(10, 430, KP_CONTAINERS, RS_LEFT, 46, 26.0f, 3, 2.0f, 0.1f, 0, 0, 0, 0),
    RULE(30, 440, KP_WAREHOUSE, RS_LEFT, 120, 18.0f, 4, 1.0f, 0.0f, 7, 8, -1, 0),
    RULE(10, 440, KP_BOLLARDS, RS_RIGHT, 20, -0.4f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(10, 440, KP_LIGHTTOWER, RS_BOTH, 90, 6.0f, 6, 0.5f, 0.0f, 20, 24, 0, 0),
    RULE(40, 440, KP_BOAT, RS_RIGHT, 40, 18.0f, 5, 6.0f, 0.3f, 1.4f, 2.0f, -1, RF_WATER),
    RULE(10, 440, KPX_SPRUCE, RS_LEFT, 14, 36.0f, 4, 4.0f, 0.1f, 1.2f, 1.8f, -1, 0),

    /* ---- Shelf Bends 440..1190 and the shelf between the tunnels */
    RULE(700, 1190, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 26.0f, 36.0f, -1, 0),
    RULE(440, 1190, KPX_SPRUCE, RS_RIGHT, 14, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(440, 1190, KPX_SPRUCE, RS_LEFT, 14, 16.0f, 3, 2.0f, 0.1f, 1.3f, 1.8f, -1, 0),
    RULE(440, 1190, KP_ROCK, RS_BOTH, 30, 2.0f, 5, 1.5f, 0.2f, 0.8f, 1.8f, 0, 0),
    RULE(660, 760, KP_WATERFALL, RS_LEFT, 120, 2.0f, 0, 0, 0, 26, 26, 0, 0),
    RULE(440, 3150, KP_BOAT, RS_RIGHT, 70, 60.0f, 8, 10.0f, 0.4f, 1.4f, 2.2f, -1, RF_WATER | RF_ANYSIDE),

    RULE(1350, 1560, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 28.0f, 38.0f, -1, 0),
    RULE(1350, 1560, KPX_SPRUCE, RS_BOTH, 15, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(1700, 1950, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 28.0f, 38.0f, -1, 0),
    RULE(1700, 1950, KPX_SPRUCE, RS_BOTH, 15, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(2090, 2300, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 28.0f, 38.0f, -1, 0),
    RULE(2090, 2300, KPX_SPRUCE, RS_BOTH, 15, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(2450, 2640, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 28.0f, 38.0f, -1, 0),
    RULE(2450, 2640, KPX_SPRUCE, RS_BOTH, 15, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(2780, 3000, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 28.0f, 38.0f, -1, 0),
    RULE(2780, 3000, KPX_SPRUCE, RS_BOTH, 15, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(3150, 3600, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 28.0f, 38.0f, -1, 0),
    RULE(3150, 3600, KPX_SPRUCE, RS_BOTH, 15, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(3150, 3600, KP_ROCK, RS_BOTH, 28, 2.0f, 5, 1.5f, 0.2f, 0.8f, 1.8f, 0, 0),

    /* ---- the six mouths (RF_ROAD, one instance a little before each tunnel) */
    RULE(1191, 1194, KPX_PORTAL_ARCH, RS_RIGHT, 3, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),
    RULE(1551, 1554, KPX_PORTAL_TIMBER, RS_RIGHT, 3, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),
    RULE(1941, 1944, KP_PORTAL_ROCK, RS_RIGHT, 3, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),
    RULE(2291, 2294, KP_PORTAL_CONC, RS_RIGHT, 3, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),
    RULE(2631, 2634, KP_PORTAL_BRICK, RS_RIGHT, 3, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),
    RULE(2991, 2994, KPX_PORTAL_ARCH, RS_RIGHT, 3, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),

    /* ---- Rock-fall Net 3600..3900 */
    RULE(3600, 3760, KPX_ROCKNET, RS_RIGHT, 40, 0, 0, 0, 0, 40.0f, 40.0f, 0, RF_ROAD),
    RULE(3600, 3921, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 30.0f, 40.0f, -1, 0),
    RULE(3600, 3921, KPX_SPRUCE, RS_RIGHT, 14, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(3760, 4150, KPX_SPRUCE, RS_BOTH, 14, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.4f, -1, 0),
    RULE(3921, 4150, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 22.0f, 30.0f, -1, 0),

    /* ---- Fish-farm Village 4150..4800 */
    RULE(4150, 4800, KPX_STILT, RS_RIGHT, 36, 16.0f, 4, 2.0f, 0.1f, 1.0f, 1.3f, -1, RF_WATER),
    RULE(4150, 4800, KP_PIER, RS_RIGHT, 90, 3.9f, 6, 0, 0.1f, 22, 30, 0, RF_WATER),
    RULE(4150, 4800, KP_BOAT, RS_RIGHT, 28, 26.0f, 5, 6.0f, 0.2f, 1.4f, 2.2f, -1, RF_WATER),
    RULE(4150, 4800, KP_BUOY, RS_RIGHT, 22, 10.0f, 4, 2.0f, 0.2f, 1.1f, 1.5f, 0, RF_WATER),
    RULE(4150, 4800, KP_CHALET, RS_LEFT, 28, 6.0f, 2, 1.0f, 0.1f, 0, 0, -1, 0),
    RULE(4150, 4800, KP_HOUSE, RS_LEFT, 22, 24.0f, 3, 2.0f, 0.2f, 2, 3, -1, 0),
    RULE(4150, 4800, KPX_SPRUCE, RS_LEFT, 12, 38.0f, 4, 4.0f, 0.1f, 1.2f, 1.8f, -1, 0),
    RULE(4150, 4800, KP_BOLLARDS, RS_RIGHT, 20, -0.4f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(4200, 4600, KP_ROCK, RS_LEFT, 40, 2.0f, 5, 1.5f, 0.3f, 0.8f, 1.6f, 0, 0),
    RULE(4900, 5102, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 22.0f, 30.0f, -1, 0),
    RULE(4800, 5102, KPX_SPRUCE, RS_RIGHT, 14, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),

    /* ---- the jetty fork's island and the fog shelf 5102..5780 */
    RULE(5110, 5400, KP_BOAT, RS_RIGHT, 30, 40.0f, 5, 6.0f, 0.2f, 1.4f, 2.2f, -1, RF_WATER | RF_ANYSIDE),
    RULE(5110, 5400, KP_BUOY, RS_RIGHT, 24, 10.0f, 4, 2.0f, 0.2f, 1.1f, 1.5f, 0, RF_WATER | RF_ANYSIDE),
    RULE(5400, 5780, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 30.0f, 40.0f, -1, 0),
    RULE(5400, 5780, KPX_SPRUCE, RS_RIGHT, 14, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(5102, 5400, KPX_SPRUCE, RS_LEFT, 14, 6.0f, 3, 1.0f, 0.1f, 1.0f, 1.5f, -1, 0),
    RULE(5102, 5400, KP_ROCK, RS_LEFT, 30, 2.0f, 5, 1.5f, 0.2f, 0.8f, 1.6f, 0, 0),

    /* ---- Narrows Bridge 5780..6360 */
    RULE(5790, 6350, KP_SUSPTOWER, RS_BOTH, 140, 0.8f, 0, 0, 0, 42, 42, 0, RF_DECK),
    RULE(5780, 6360, KP_FLAGS, RS_BOTH, 28, 0, 0, 0, 0.2f, 6, 6, -1, RF_DECK),
    RULE(5780, 6360, KP_BOAT, RS_BOTH, 60, 40.0f, 8, 10.0f, 0.3f, 1.6f, 2.4f, -1, RF_WATER | RF_ANYSIDE),
    RULE(6460, 6821, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 30.0f, 40.0f, -1, 0),
    RULE(6360, 6821, KPX_SPRUCE, RS_BOTH, 14, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(6360, 6821, KP_ROCK, RS_BOTH, 30, 2.0f, 5, 1.5f, 0.2f, 0.8f, 1.8f, 0, 0),

    /* ---- Hairpin Descent 6821..7912, the ferry in view */
    RULE(6821, 7738, KPX_SPRUCE, RS_BOTH, 14, 4.0f, 3, 1.5f, 0.1f, 0.9f, 1.4f, -1, 0),
    RULE(6821, 7738, KPX_SPRUCE, RS_BOTH, 22, 16.0f, 4, 3.0f, 0.1f, 1.3f, 1.9f, -1, 0),
    RULE(6821, 7738, KP_ROCK, RS_BOTH, 30, 2.0f, 5, 1.5f, 0.3f, 0.8f, 1.8f, 0, 0),
    RULE(6821, 7738, KP_FENCE, RS_BOTH, 18, 1.2f, 0, 0, 0.1f, 16, 16, 0, 0),
    RULE(7738, 7912, KP_SHIP, RS_RIGHT, 300, 20.0f, 0, 0, 0, 90, 100, 0, RF_WATER),
    RULE(7738, 7912, KPX_TRUCK, RS_LEFT, 15, 4.5f, 2, 0.4f, 0.1f, 0, 0, 0, 0),
    RULE(7738, 7912, KP_CONTAINERS, RS_LEFT, 46, 26.0f, 3, 2.0f, 0.1f, 0, 0, 0, 0),
    /* ---- the second round: more of the lap is a village or has a view */
    RULE(4150, 4800, KPX_CHURCH, RS_LEFT, 300, 12.0f, 0, 0, 0, 1.0f, 1.0f, 0, 0),
    RULE(4180, 4780, KPX_FISHRACK, RS_LEFT, 80, 5.0f, 4, 1.0f, 0.1f, 0, 0, 0, 0),
    RULE(4150, 4800, KP_TERRACE, RS_LEFT, 70, 34.0f, 4, 2.0f, 0.1f, 3, 4, -1, RF_ANYSIDE),
    RULE(3780, 4150, KP_CHALET, RS_LEFT, 40, 30.0f, 4, 2.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(3780, 4150, KP_HOUSE, RS_LEFT, 34, 40.0f, 4, 2.0f, 0.1f, 2, 3, -1, RF_ANYSIDE),
    RULE(3150, 3600, KP_CHALET, RS_LEFT, 90, 22.0f, 6, 2.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(2780, 3000, KP_HOUSE, RS_LEFT, 70, 22.0f, 6, 2.0f, 0.2f, 2, 3, -1, RF_ANYSIDE),
    RULE(4800, 5100, KP_HOUSE, RS_LEFT, 60, 24.0f, 4, 2.0f, 0.1f, 2, 3, -1, RF_ANYSIDE),
    RULE(4800, 5100, KP_BOAT, RS_RIGHT, 30, 24.0f, 5, 6.0f, 0.2f, 1.4f, 2.2f, -1, RF_WATER | RF_ANYSIDE),
    RULE(450, 1190, KP_WATERFALL, RS_LEFT, 220, 2.0f, 6, 0, 0.1f, 26, 26, 0, 0),
    RULE(1360, 1550, KP_WATERFALL, RS_LEFT, 180, 2.0f, 0, 0, 0, 26, 26, 0, 0),
    RULE(2100, 2290, KP_WATERFALL, RS_LEFT, 180, 2.0f, 0, 0, 0, 26, 26, 0, 0),
    RULE(3160, 3590, KP_WATERFALL, RS_LEFT, 200, 2.0f, 6, 0, 0.1f, 26, 26, 0, 0),
    RULE(5410, 5770, KP_WATERFALL, RS_LEFT, 190, 2.0f, 0, 0, 0, 26, 26, 0, 0),
    RULE(3150, 3600, KP_SNOWBANK, RS_LEFT, 70, 8.0f, 6, 2.0f, 0.2f, 0, 0, 0, RF_ANYSIDE),
    RULE(5400, 5780, KP_SNOWBANK, RS_LEFT, 70, 8.0f, 6, 2.0f, 0.2f, 0, 0, 0, RF_ANYSIDE),
    RULE(6360, 6821, KP_SNOWBANK, RS_BOTH, 80, 10.0f, 6, 2.0f, 0.2f, 0, 0, 0, RF_ANYSIDE),
};

static const WLandmark landmarks[] = {
    { KPX_PEAK, 3500.0f, 760.0f, 1.0f, 0.0f, 210.0f, -48.0f, 0 },
    { KPX_PEAK, 2250.0f, -380.0f, 1.0f, 0.0f, 55.0f, -62.0f, 0 },
    { KPL_LIGHTHOUSE, 5500.0f, 260.0f, 1.0f, 0.0f, 150.0f, -56.0f, 1 },
    { KPX_PEAK, 6900.0f, 800.0f, 1.0f, 0.0f, 180.0f, -48.0f, 3 },
};

const WLoc LOC_fjord_shelf = {
    .id = "fjord-shelf", .name = "Fjord Shelf", .region = BR_REGION_MOUNTAIN, .built = 1,
    .track = {
        .id = "fjord-shelf", .region = BR_REGION_MOUNTAIN, .theme = 4, .traffic_class = 1,
        .nkn = (int)(sizeof f_kn / sizeof f_kn[0]), .kn = f_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_HILL, .side_r = BR_SIDE_CLIFF, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .routes = routes, .nroutes = 1,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.05f, .traffic_per_10s = 2.8f, .lap_estimate = 175.0f,
    },
    .theme = {
        .sky_zen = { 0x56, 0x68, 0x7C, 255 }, .sky_mid = { 0x8C, 0x9A, 0xA8, 255 }, .sky_hor = { 0xC4, 0xCC, 0xD0, 255 },
        .fog = { 0xA6, 0xB2, 0xBA, 255 }, .fog0 = 70, .fog1 = 380,
        .key_dir = { -0.40f, 0.62f, -0.50f }, .key = { 0xD8, 0xDE, 0xE0, 255 }, .amb_up = { 0xA0, 0xB0, 0xC0, 255 }, .amb_dn = { 0x60, 0x70, 0x78, 255 },
        .tun_key = { 0x58, 0x58, 0x5C, 255 }, .tun_up = { 0xA0, 0x9C, 0x98, 255 }, .tun_dn = { 0x70, 0x6C, 0x6A, 255 }, .tun_fog = { 0x30, 0x2C, 0x28, 255 },
        .base = 0.78f, .base_tint = { 0xDC, 0xE8, 0xEE, 255 }, .lamp_col = { 0xFF, 0xD0, 0x98, 255 }, .lamp_mode = 2, .lamp_sp = 48,
        .stars = 0, .orb_dir = { -0.40f, 0.62f, -0.50f }, .orb_col = { 0xDC, 0xE4, 0xE8, 255 }, .orb_glow = { 0xB4, 0xC0, 0xC8, 255 }, .orb_size = 150,
        .backdrop = 0, .ridge_tint = { 0x56, 0x6A, 0x7A, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 170,
        .tun_pitch = 10.0f, .tun_amp = 0.5f, .tun_wall = { 226, 224, 218, 255 }, .weather = WW_FOG, .weather_amt = 0.5f, .wet = 0.3f, .shimmer = 0.2f,
    },
    .pal = {
        .wall = { 0xA23A2C, 0xD8D0C0, 0x6C7480, 0x8A6A4A }, .roof = { 0x3C464E, 0x6A7480 }, .trim = 0xEEE4D0,
        .glass = { 0x2C4C60, 0x1A2E3E }, .lit = { 0xFFC670, 0xBFE0FF },
        .neon = { 0xFF6FA8, 0x6FD8FF, 0xFFB020, 0x9CFF9A }, .awning = { 0xC0392B, 0x2F6FA8, 0xF2E4C0, 0xF28A1E },
        .paint = { 0x6C7C8C, 0xE86A1E, 0xC8501E, 0xF0F0F0 }, .leaf = { 0x10281C, 0x1A3F2C, 0x2A5C3C },
        .bark = 0x4A3A30, .rock = 0x56626C, .sand = 0x8C9AA4, .water0 = 0x1C4A5C, .water1 = 0x3E7C8C, .accent = 0xE86A1E,
        .lit_frac = 0.5f, .dusk = 0.4f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 4,
    .paint = lf_paint_fjord,
    .link_in = { 0, 1190 },
    .landmark_name = "the needle across the fjord",
};
