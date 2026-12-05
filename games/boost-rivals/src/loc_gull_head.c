/* loc_gull_head.c - GULL HEAD, Sunward Coast.  Golden hour on a lighthouse headland: a fishing harbour, a cove bridge, a cliff shelf above
 * the surf, a climb round the lighthouse hill, a wind-bent pine ridge with a jump, a beach car park, a headland tunnel, a sea-spray
 * hairpin and a palm avenue home.  Original layout (an irregular figure eight, 7.8 km); every name here is ours.
 *
 * SHAPE: two lobes that cross once at about 70 degrees: the COVE BRIDGE (s = 1,558, arch over the inlet) passes over the BEACH ROAD
 * (s = 4,257).  Lobe one (clockwise, s 1,558 to 4,257) is the headland with the lighthouse climb, lobe two (counter-clockwise) is the
 * beach, the tunnel and the village.  Route 1 "Village short" (s 4,330 to 1,500, closed by a connector) leaves the headland out;
 * route 2 "Headland loop" is the headland lobe alone.  A fork on the cliff shelf (s 1,830 to 2,330): the one-way "Quarry cut" under
 * the hill is the quick line.
 *
 *   s      set piece
 *   0      start line, Harbour Row: 1 + 1 street, harbour left, white houses right, quay, boats, a tiny square
 *   700    the road leaves the village, rises
 *   1,558  Cove Bridge (arch, spray below), the cove on the left
 *   1,700  Cliff Shelf: low stone wall over the surf on the left, rock face right (the fork 1,830 to 2,330)
 *   2,435  Lighthouse Climb: a tightening right-hander round the headland, the lighthouse on its hilltop (landmark, s = 3,000)
 *   3,030  the top hairpin and the Pine Ridge: wind-bent pines, a crest jump at s = 3,300, then a long descent
 *   4,257  under the bridge; Beach Road: sand and sea left, the car park right, the car park crossing (s = 4,720)
 *   5,489  Neck Cut: rock cutting, then the Headland Tunnel (s = 5,850 to 6,350, amber lamps)
 *   6,744  Sea-Spray Hairpin: lifeboat house, rocks, the surf
 *   7,290  Palm Avenue: palms both sides, villas, bunting, back to the harbour */
#include "loc.h"
#include "kit_land.h"
#include "kit_sunward.h"

static const TCmd path[] = {
    T_STRAIGHT(560.0f), T_ARC(300.0f, 14.0f), T_ARC(300.0f, -14.0f), T_STRAIGHT(150.0f), T_STRAIGHT(160.0f), T_ARC(320.0f, 40.0f),
    T_STRAIGHT(345.7f), T_ARC(260.0f, 55.0f), T_STRAIGHT(599.6f), T_ARC(420.0f, -18.0f), T_ARC(300.0f, 18.0f), T_ARC(130.0f, 100.0f),
    T_STRAIGHT(140.0f), T_ARC(110.0f, 95.0f), T_STRAIGHT(551.1f), T_ARC(230.0f, -30.0f), T_ARC(230.0f, 30.0f), T_STRAIGHT(260.0f),
    T_ARC(260.0f, -50.0f), T_STRAIGHT(555.5f), T_ARC(700.0f, 10.0f), T_ARC(700.0f, -10.0f), T_STRAIGHT(200.0f), T_ARC(200.0f, -80.0f),
    T_STRAIGHT(724.1f), T_ARC(600.0f, -12.0f), T_ARC(600.0f, 12.0f), T_STRAIGHT(200.0f), T_ARC(120.0f, -70.0f), T_STRAIGHT(200.0f),
    T_ARC(150.0f, -90.0f), T_STRAIGHT(298.6f),
    T_END
};

static const WKnot g_kn[] = {
    { 0, 4.0f, 0 }, { 700, 4.0f, 0 }, { 1000, 6.0f, 0 }, { 1300, 9.5f, 0 }, { 1558, 12.5f, 0 }, { 1800, 15.0f, 0 }, { 2100, 18.0f, 0 },
    { 2434, 21.0f, 0 }, { 2750, 31.0f, 0 }, { 3010, 40.0f, 0 }, { 3150, 41.5f, 0 }, { 3290, 42.5f, 0 }, { 3390, 38.0f, 0 },
    { 3560, 30.0f, 0 }, { 3760, 21.0f, 0 }, { 4000, 11.0f, 0 }, { 4257, 3.6f, 0 }, { 4700, 3.6f, 0 }, { 5044, 3.6f, 0 },
    { 5489, 6.0f, 0 }, { 5780, 14.0f, 0 }, { 5950, 21.0f, 0 }, { 6250, 21.0f, 0 }, { 6420, 14.0f, 0 }, { 6600, 9.0f, 0 },
    { 6944, 7.0f, 0 }, { 7090, 6.5f, 0 }, { 7290, 5.5f, 0 }, { 7525, 4.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 1500, 1625 }, { BR_TF_VIADUCT, 1500, 1625 },
    { BR_TF_JUMP, 3290, 3345 },
    { BR_TF_TUNNEL, 5850, 6350 },
    { BR_TF_HAIRPIN, 3028, 3210 }, { BR_TF_HAIRPIN, 6944, 7090 },
};
static const WSide sd[] = {
    { 0, 760, BR_SIDE_WATER, BR_SIDE_CITY },             /* the harbour: quay and water left, the village right */
    { 760, 1700, BR_SIDE_CLIFF, BR_SIDE_HILL },          /* cove and shelf: the sea left, the hill right */
    { 1700, 3250, BR_SIDE_CLIFF, BR_SIDE_HILL },
    { 3250, 4257, BR_SIDE_CLIFF, BR_SIDE_HILL },
    { 4257, 5044, BR_SIDE_CLIFF, BR_SIDE_FLAT },         /* the beach left, dunes and car park right */
    { 5044, 5489, BR_SIDE_CLIFF, BR_SIDE_HILL },
    { 5489, 5850, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },    /* neck cut */
    { 6350, 6600, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },
    { 6600, 7290, BR_SIDE_HILL, BR_SIDE_CLIFF },         /* sea-spray hairpin: the sea on the outside (right) */
    { 7290, 7825, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* palm avenue */
};
static const WProfile prof[] = {
    /* 0 harbour row: 1 + 1, quay wall and paving on the harbour side */
    { 1, 1, 3.8f, 0, MED_DOUBLE, EDGE_WATER, EDGE_KERB, 5.0f, 3.0f, 0, 0, 0 },
    /* 1 coast road 2 + 2, low stone parapet on both sides */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_CLIFF, EDGE_CLIFF, 0, 0, 0, 0, 0 },
    /* 2 climb: 1 + 1 under a rail */
    { 1, 1, 4.0f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 3 beach road: 2 + 2, kerb, parking bays on the car park side */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 2.4f, PF_PARKED },
    /* 4 tunnel */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 5 cove bridge deck */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 6 car park street */
    { 1, 1, 3.4f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, PF_NOARROWS },
    /* 7 the fork's one-way road */
    { 0, 2, 3.6f, 0, MED_NONE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, PF_NOARROWS },
    /* 8 palm avenue: 2 + 2 with a tree median */
    { 2, 2, 3.6f, 4.0f, MED_TREES, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 9 neck cut */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 700, 1, 90 }, { 1480, 5, 40 }, { 1650, 1, 40 }, { 2434, 2, 80 }, { 3240, 1, 70 }, { 4257, 3, 90 }, { 5044, 1, 80 },
    { 5489, 9, 70 }, { 5850, 4, 40 }, { 6350, 9, 40 }, { 6600, 1, 70 }, { 7290, 8, 90 }, { 7700, 0, 90 },
};
static const WKnotF fk_offs[] = { { 0.12f, 10.0f }, { 0.5f, 34.0f }, { 0.88f, 10.0f } };
static const WBranch br[] = { { 1830, 2330, 7, fk_offs, 3, NULL, 0, BR_SIDE_HILL, BR_SIDE_HILL, 0, 1, 0 } };
static const WJunc g_jn[] = { { 4720, 90.0f, 6, 200.0f, 22.0f, 7.0f } };
static const WXing xg[] = { { 1558, 4257 } };
static const WOver ov[] = {
    { 47, 50, OV_GANTRY }, { 340, 344, OV_FOOTBRIDGE }, { 4560, 4564, OV_GANTRY }, { 7500, 7504, OV_GANTRY },
};
static const WRoute routes[] = {
    { "village short", ROUTE_RANGE_LOOP, 4330, 1500, 160.0f },
    { "headland loop", ROUTE_RANGE_LOOP, 1700, 4180, 160.0f },
};

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 7825, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Harbour Row 0..760: white houses right, boats and piers left */
    RULE(8, 300, KP_TERRACE, RS_RIGHT, 30, 3.5f, 0, 0.3f, 0.05f, 2, 3, -1, 0),
    RULE(300, 620, KP_HOUSE, RS_RIGHT, 12, 3.2f, 1, 0.5f, 0.1f, 1, 2, -1, 0),
    RULE(620, 760, KP_TERRACE, RS_RIGHT, 30, 3.5f, 0, 0.3f, 0.05f, 2, 3, -1, 0),
    RULE(60, 330, KP_SHOPROW, RS_RIGHT, 56, 3.5f, 0, 0.3f, 0.1f, 2, 2, -1, 0),
    RULE(8, 760, KP_BOAT, RS_LEFT, 24, 11.0f, 5, 4.0f, 0.15f, 0.9f, 1.5f, -1, RF_WATER),
    RULE(30, 760, KP_PIER, RS_LEFT, 100, 4.6f, 8, 0, 0.1f, 22, 30, 0, RF_WATER),
    RULE(8, 760, KP_BOLLARDS, RS_LEFT, 20, -0.5f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(20, 760, KP_BENCH, RS_LEFT, 46, -1.8f, 3, 0.3f, 0.2f, 0, 0, 0, 0),
    RULE(90, 760, KP_UMBRELLAS, RS_RIGHT, 80, -0.2f, 3, 0.2f, 0.2f, 0, 0, -1, 0),
    RULE(50, 760, KP_KIOSK, RS_LEFT, 150, -2.0f, 8, 0, 0.0f, 0, 0, -1, 0),
    RULE(8, 760, KP_PLANTER, RS_RIGHT, 22, -0.3f, 2, 0.1f, 0.4f, 0, 0, 0, 0),
    RULE(8, 760, KP_FLAGS, RS_LEFT, 40, -0.3f, 2, 0.1f, 0.2f, 6, 7, -1, 0),
    RULE(8, 760, KP_CRANE, RS_LEFT, 360, 8.0f, 20, 3.0f, 0.0f, 16, 18, 0, RF_WATER | RF_ANYSIDE),

    /* ---- Cove and bridge 760..1700 */
    RULE(770, 1500, KP_VILLA, RS_RIGHT, 40, 7.0f, 8, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(770, 1700, KP_PINE, RS_RIGHT, 14, 4.0f, 3, 2.0f, 0.25f, 1.0f, 1.4f, -1, 0),
    RULE(770, 1500, KP_CYPRESS, RS_RIGHT, 20, 2.4f, 3, 1.0f, 0.3f, 1.0f, 1.4f, -1, 0),
    RULE(770, 1500, KP_ROCK, RS_LEFT, 18, 3.0f, 3, 1.5f, 0.2f, 0.8f, 1.6f, 0, RF_ANYSIDE),
    RULE(770, 1500, KP_BOAT, RS_LEFT, 40, 14.0f, 6, 5.0f, 0.25f, 0.9f, 1.4f, -1, RF_WATER),
    RULE(770, 1500, KP_BUOY, RS_LEFT, 50, 20.0f, 6, 6.0f, 0.3f, 1.0f, 1.4f, 0, RF_WATER),
    RULE(1500, 1625, KP_ARCHRIB, RS_ALT, 44, 0, 0, 0, 0.0f, 0, 0, 0, RF_DECK),
    RULE(1500, 1625, KP_FLAGS, RS_BOTH, 30, 0, 0, 0, 0.2f, 6, 6, -1, RF_DECK),
    RULE(1625, 1700, KP_ROCK, RS_BOTH, 16, 3.0f, 3, 1.5f, 0.2f, 0.8f, 1.6f, 0, 0),

    /* ---- Cliff Shelf 1700..2434 */
    RULE(1700, 2434, KP_ROCKFACE, RS_RIGHT, 24, 1.6f, 4, 0.4f, 0.1f, 1.0f, 1.5f, 0, 0),
    RULE(1700, 2434, KP_PINE, RS_RIGHT, 16, 6.0f, 3, 3.0f, 0.2f, 1.0f, 1.5f, -1, 0),
    RULE(1700, 2434, KP_BUSH, RS_BOTH, 11, 3.2f, 2, 1.5f, 0.3f, 0.8f, 1.3f, 0, 0),
    RULE(1700, 2434, KP_ROCK, RS_LEFT, 20, 2.5f, 3, 1.0f, 0.3f, 0.8f, 1.6f, 0, 0),
    RULE(1700, 2434, KP_BOAT, RS_LEFT, 90, 30.0f, 6, 8.0f, 0.3f, 1.0f, 1.8f, -1, RF_WATER),
    RULE(1740, 2434, KP_FENCE, RS_LEFT, 16, 0.4f, 0, 0, 0.1f, 16, 16, 0, 0),

    /* ---- Lighthouse Climb 2434..3210 */
    RULE(2434, 3250, KP_PINE, RS_RIGHT, 12, 4.0f, 3, 4.0f, 0.15f, 1.0f, 1.6f, -1, 0),
    RULE(2434, 3250, KP_BUSH, RS_BOTH, 9, 3.0f, 2, 2.0f, 0.3f, 0.8f, 1.3f, 0, 0),
    RULE(2434, 3250, KP_ROCK, RS_LEFT, 16, 2.5f, 3, 1.0f, 0.3f, 0.8f, 1.8f, 0, 0),
    RULE(2434, 3250, KP_FENCE, RS_RIGHT, 16, 0.4f, 0, 0, 0.0f, 16, 16, 0, 0),
    RULE(2440, 3250, KP_ROCKFACE, RS_RIGHT, 44, 3.0f, 4, 0.5f, 0.2f, 0.9f, 1.3f, 0, 0),
    RULE(2800, 3030, KP_CHALET, RS_RIGHT, 70, 12.0f, 6, 2.0f, 0.1f, 0, 0, -1, 0),
    RULE(2500, 3200, KP_BENCH, RS_RIGHT, 80, 1.5f, 6, 0.3f, 0.3f, 0, 0, 0, 0),

    /* ---- Pine Ridge 3250..4000 and the run down */
    RULE(3250, 4257, KP_PINE, RS_BOTH, 11, 4.0f, 3, 4.0f, 0.1f, 1.0f, 1.7f, -1, 0),
    RULE(3250, 4257, KP_BUSH, RS_BOTH, 9, 3.0f, 2, 2.0f, 0.3f, 0.8f, 1.3f, 0, 0),
    RULE(3250, 4257, KP_ROCK, RS_BOTH, 18, 2.5f, 3, 1.5f, 0.3f, 0.8f, 1.8f, 0, 0),
    RULE(3250, 3900, KP_ROCKFACE, RS_RIGHT, 34, 2.0f, 4, 0.5f, 0.2f, 1.0f, 1.4f, 0, 0),
    RULE(3900, 4257, KP_VILLA, RS_RIGHT, 52, 9.0f, 8, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(3250, 4257, KP_FENCE, RS_LEFT, 16, 0.4f, 0, 0, 0.1f, 16, 16, 0, 0),

    /* ---- Beach Road 4257..5044 (car park crossing at 4720) */
    RULE(4290, 5044, KP_PALM, RS_RIGHT, 16, 4.5f, 3, 1.5f, 0.15f, 1.0f, 1.4f, -1, 0),
    RULE(4290, 5044, KP_UMBRELLAS, RS_LEFT, 26, 9.0f, 4, 2.0f, 0.1f, 0, 0, -1, RF_ANYSIDE),
    RULE(4290, 5044, KP_CHALET, RS_RIGHT, 52, 10.0f, 6, 3.0f, 0.15f, 0, 0, -1, 0),
    RULE(4290, 5044, KP_KIOSK, RS_LEFT, 120, 5.0f, 10, 1.0f, 0.0f, 0, 0, -1, RF_ANYSIDE),
    RULE(4290, 5044, KP_BIN, RS_BOTH, 50, 0.5f, 6, 0, 0.2f, 0, 0, 0, 0),
    RULE(4290, 5044, KP_BOLLARDS, RS_LEFT, 18, 0.5f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(4290, 5044, KP_REEDS, RS_RIGHT, 12, 2.5f, 3, 1.0f, 0.2f, 1.0f, 1.5f, 0, 0),
    RULE(4290, 5044, KP_BUSH, RS_RIGHT, 10, 3.0f, 3, 1.0f, 0.3f, 0.8f, 1.3f, 0, 0),
    RULE(4500, 4660, KP_PARKDECK, RS_RIGHT, 300, 24.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(4290, 5044, KP_BOAT, RS_LEFT, 70, 34.0f, 8, 8.0f, 0.3f, 1.0f, 1.6f, -1, RF_WATER),

    /* ---- Neck Cut and tunnel mouths 5044..6600 */
    RULE(5044, 5489, KP_PINE, RS_BOTH, 12, 4.0f, 3, 3.0f, 0.2f, 1.0f, 1.5f, -1, 0),
    RULE(5044, 5489, KP_ROCK, RS_BOTH, 18, 2.5f, 3, 1.5f, 0.3f, 0.8f, 1.6f, 0, 0),
    RULE(5489, 5850, KP_ROCKFACE, RS_BOTH, 20, 1.5f, 4, 0.5f, 0.1f, 1.2f, 1.7f, 0, 0),
    RULE(5489, 5850, KP_ROCK, RS_BOTH, 22, 5.0f, 3, 1.5f, 0.3f, 1.0f, 2.0f, 0, 0),
    RULE(5845, 5846, KP_PORTAL_ROCK, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(6347, 6348, KP_PORTAL_ROCK, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE | RF_FLIP),
    RULE(6350, 6600, KP_ROCKFACE, RS_BOTH, 20, 1.5f, 4, 0.5f, 0.1f, 1.2f, 1.7f, 0, 0),
    RULE(6350, 6600, KP_PINE, RS_BOTH, 14, 6.0f, 3, 3.0f, 0.2f, 1.0f, 1.5f, -1, 0),

    /* ---- Sea-Spray Hairpin 6600..7290 */
    RULE(6600, 7290, KP_ROCK, RS_RIGHT, 14, 3.0f, 3, 1.5f, 0.15f, 1.0f, 2.2f, 0, 0),
    RULE(6600, 7290, KP_BUSH, RS_BOTH, 10, 3.0f, 2, 1.5f, 0.3f, 0.8f, 1.3f, 0, 0),
    RULE(6600, 7290, KP_PINE, RS_LEFT, 12, 4.0f, 3, 3.0f, 0.2f, 1.0f, 1.6f, -1, 0),
    RULE(6680, 7000, KP_HANGAR, RS_RIGHT, 180, 14.0f, 6, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(6680, 7290, KP_FENCE, RS_RIGHT, 16, 0.4f, 0, 0, 0.1f, 16, 16, 0, 0),
    RULE(6600, 7290, KP_ROCKFACE, RS_LEFT, 30, 2.0f, 4, 0.5f, 0.2f, 1.0f, 1.5f, 0, 0),
    RULE(6680, 7290, KP_FLAGS, RS_RIGHT, 40, 0.5f, 2, 0, 0.2f, 7, 8, -1, 0),

    /* ---- Palm Avenue 7290..7825 */
    RULE(7290, 7825, KP_PALM, RS_BOTH, 14, 1.5f, 2, 0.8f, 0.05f, 1.1f, 1.5f, -1, 0),
    RULE(7290, 7825, KP_VILLA, RS_BOTH, 40, 9.0f, 6, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(7350, 7825, KP_HEDGE, RS_BOTH, 14, 3.0f, 1, 0.2f, 0.3f, 12, 14, 0, 0),
    RULE(7290, 7825, KP_FLAGS, RS_BOTH, 28, 0.6f, 1, 0, 0.1f, 7, 8, -1, 0),
    RULE(7500, 7825, KP_TERRACE, RS_RIGHT, 30, 4.0f, 0, 0.3f, 0.05f, 2, 3, -1, 0),
    /* ---- the route connectors (RF_CONN, metres along the connector): rock, pines, gorse and a fence on the shelf */
    RULE(0, 200, KP_PINE, RS_RIGHT, 12, 4.0f, 3, 3.0f, 0.15f, 1.0f, 1.6f, -1, RF_CONN),
    RULE(0, 200, KP_BUSH, RS_BOTH, 9, 3.0f, 2, 2.0f, 0.3f, 0.8f, 1.3f, 0, RF_CONN),
    RULE(0, 200, KP_ROCK, RS_LEFT, 16, 2.5f, 3, 1.0f, 0.3f, 0.8f, 1.8f, 0, RF_CONN),
    RULE(0, 200, KP_ROCKFACE, RS_RIGHT, 28, 2.0f, 4, 0.5f, 0.2f, 1.0f, 1.4f, 0, RF_CONN),
    RULE(0, 200, KP_FENCE, RS_LEFT, 16, 0.4f, 0, 0, 0.1f, 16, 16, 0, RF_CONN),
};

static const WLandmark landmarks[] = {
    { KPL_LIGHTHOUSE, 3060.0f, -85.0f, 1.0f, 0.0f, 84.0f, -4.0f, 0 },
};

const WLoc LOC_gull_head = {
    .id = "gull-head", .name = "Gull Head", .region = BR_REGION_COAST, .built = 1,
    .track = {
        .id = "gull-head", .region = BR_REGION_COAST, .theme = 3, .traffic_class = 0,
        .nkn = (int)(sizeof g_kn / sizeof g_kn[0]), .kn = g_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_CLIFF, .side_r = BR_SIDE_HILL, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = g_jn, .njn = 1, .xg = xg, .nxg = 1,
        .routes = routes, .nroutes = 2, .kit = NULL, .nkit = 0,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.04f, .traffic_per_10s = 2.0f, .lap_estimate = 145.0f,
    },
    .theme = {
        .sky_zen = { 0x2E, 0x5E, 0xA8, 255 }, .sky_mid = { 0xF0, 0x9C, 0x78, 255 }, .sky_hor = { 0xFF, 0xD8, 0x98, 255 },
        .fog = { 0xF2, 0xC8, 0x98, 255 }, .fog0 = 220, .fog1 = 760,
        .key_dir = { -0.78f, 0.28f, 0.50f }, .key = { 0xFF, 0xC8, 0x8C, 255 }, .amb_up = { 0xA8, 0xB4, 0xDC, 255 }, .amb_dn = { 0x78, 0x62, 0x50, 255 },
        .tun_key = { 0x4A, 0x3C, 0x2A, 255 }, .tun_up = { 0x9A, 0x7A, 0x50, 255 }, .tun_dn = { 0x6E, 0x58, 0x3A, 255 }, .tun_fog = { 0x2A, 0x1C, 0x10, 255 },
        .base = 0.86f, .base_tint = { 0xFF, 0xE8, 0xCC, 255 }, .lamp_col = { 0xFF, 0xC8, 0x86, 255 }, .lamp_mode = 0, .lamp_sp = 44,
        .stars = 0, .orb_dir = { -0.78f, 0.28f, 0.50f }, .orb_col = { 0xFF, 0xE8, 0xB8, 255 }, .orb_glow = { 0xFF, 0xB0, 0x68, 255 }, .orb_size = 340,
        .backdrop = 0, .ridge_tint = { 0xA0, 0x7C, 0x86, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 110,
        .tun_pitch = 10.0f, .tun_amp = 0.55f, .tun_wall = { 255, 205, 150, 255 }, .shimmer = 1.0f,
    },
    .pal = {
        .wall = { 0xF4EEE0, 0xE8D4B0, 0xB4AEA2, 0xD8D2C4 }, .roof = { 0xC8553A, 0x68788A }, .trim = 0xFFF8EC,
        .glass = { 0x2F6F98, 0x1B3550 }, .lit = { 0xFFD58A, 0xCFEAFF },
        .neon = { 0xFF7A3C, 0x38D6C8, 0xFFC040, 0xFF5A70 }, .awning = { 0x2A8FA8, 0xE8503A, 0xF4EAD0, 0xF2A21E },
        .paint = { 0x6E8EA4, 0xD94B3A, 0x2B6F9E, 0xF2F0E8 }, .leaf = { 0x2A5A34, 0x4E8C3E, 0x9CC454 },
        .bark = 0x6B4C34, .rock = 0xC4B8A2, .sand = 0xEAD9AC, .water0 = 0x0E5A78, .water1 = 0x2AA6B6, .accent = 0x2A7FB8,
        .lit_frac = 0.3f, .dusk = 0.1f,
    },
    .paint = sw_paint_gull,
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 1,
    .link_out = { 6744, 7825 }, .link_in = { 0, 1016 },
    .landmark_name = "the lighthouse",
};
