/* loc_old_canal_town.c - OLD CANAL TOWN, Sunward Coast.  Blue hour in a brick canal town: narrow one-lane streets between terraces, a canal on the
 * left for most of the lap, three humpback bridges, two brick gate tunnels, a covered arcade street, a market square with a junction, a mill quay
 * with an alley shortcut, a boatyard with a lock, a town wall and a plane-tree station avenue.  Windows glow, lamps are on, bunting hangs
 * across the streets.
 *
 * SHAPE: an irregular stair-step polygon, 6,548 m, nine right-angle corners (R60 to R90) linked by streets and canal walks, two small chicanes and
 * one S-bend.  It does not cross itself.  The closing straights were solved numerically (a random search over corner radii and street lengths;
 * two straights are solved exactly so that the loop closes).
 *
 *   s       set piece
 *   0       Station Square: a hotel, shop rows, trees; gantry at the start line
 *   626     Canal Street: the canal on the left, terraces right, a gate tunnel under a warehouse (s = 880 to 980), a footbridge
 *   1260    Humpback Walk: 690 m along the water with three humpback bridges (s = 1,500 to 1,565 and 1,700 to 1,765), boats, willows
 *   2044    Arcade Street: shop rows tight to a one-lane street, a canopy, parked cars, awnings and bunting
 *   2551    Market Square: stalls and umbrellas, junction (s = 2,700)
 *   3001    Weavers' Quay: mills and a chimney (the landmark), boats on the water, the alley fork (s = 3,050 to 3,500)
 *   3926    Boatyard and Lock: sheds, boats, cranes, two chicanes
 *   4938    Old Wall: the town wall, hedges, then the second gate tunnel (s = 5,700 to 5,790)
 *   5514    Station Avenue: plane trees, hotels and terraces, home to the start line */
#include "loc.h"
#include "kit_sunward.h"

static const TCmd path[] = {
    T_STRAIGHT(500.0f), T_ARC(80.0f, 90.0f), T_STRAIGHT(540.0f), T_ARC(60.0f, 90.0f), T_STRAIGHT(690.0f), T_ARC(60.0f, -90.0f),
    T_STRAIGHT(380.0f), T_ARC(90.0f, 45.0f), T_ARC(80.0f, -40.0f), T_STRAIGHT(340.0f), T_ARC(70.0f, 90.0f), T_STRAIGHT(800.0f),
    T_ARC(80.0f, 90.0f), T_STRAIGHT(450.2f), T_ARC(110.0f, 30.0f), T_ARC(110.0f, -30.0f), T_STRAIGHT(350.2f), T_ARC(110.0f, -25.0f),
    T_ARC(110.0f, 25.0f), T_STRAIGHT(450.2f), T_ARC(80.0f, 90.0f), T_STRAIGHT(466.1f), T_ARC(70.0f, -5.0f), T_STRAIGHT(562.1f),
    T_END
};

static const WKnot c_kn[] = {
    { 0, 3.0f, 0 }, { 1450, 3.0f, 0 }, { 1500, 4.8f, 0 }, { 1532, 5.4f, 0 }, { 1565, 4.8f, 0 }, { 1610, 3.0f, 0 }, { 1650, 3.0f, 0 },
    { 1700, 4.8f, 0 }, { 1732, 5.4f, 0 }, { 1765, 4.8f, 0 }, { 1810, 3.0f, 0 }, { 3001, 3.0f, 0 }, { 3200, 5.0f, 0 }, { 3400, 8.0f, 0 },
    { 3600, 6.0f, 0 }, { 3801, 3.0f, 0 }, { 4938, 3.0f, 0 }, { 5200, 6.0f, 0 }, { 5388, 6.0f, 0 }, { 5514, 5.0f, 0 }, { 5790, 5.0f, 0 },
    { 5980, 3.0f, 0 }, { 6548, 3.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_TUNNEL, 880, 980 },
    { BR_TF_BRIDGE, 1500, 1565 }, { BR_TF_BRIDGE, 1700, 1765 },
    { BR_TF_TUNNEL, 5700, 5790 },
};
static const WSide sd[] = {
    { 0, 626, BR_SIDE_CITY, BR_SIDE_CITY },              /* station square */
    { 626, 870, BR_SIDE_WATER, BR_SIDE_CITY },           /* canal street: the canal on the left */
    { 870, 990, BR_SIDE_CITY, BR_SIDE_CITY },            /* gate tunnel */
    { 990, 1950, BR_SIDE_WATER, BR_SIDE_CITY },          /* canal street and humpback walk */
    { 1950, 2891, BR_SIDE_CITY, BR_SIDE_CITY },          /* arcade and market */
    { 2891, 4492, BR_SIDE_WATER, BR_SIDE_CITY },         /* weavers' quay and the boatyard */
    { 4492, 4938, BR_SIDE_WATER, BR_SIDE_CITY },
    { 4938, 6548, BR_SIDE_CITY, BR_SIDE_CITY },          /* wall, gate, station avenue */
};
static const WProfile prof[] = {
    /* 0 canal street: 1 + 1, quay wall on the water side */
    { 1, 1, 3.6f, 0, MED_DOUBLE, EDGE_WATER, EDGE_KERB, 4.0f, 3.0f, 0, 0, 0 },
    /* 1 narrow street: 1 + 1, parked cars both sides */
    { 1, 1, 3.3f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 2.3f, 2.3f, PF_PARKED },
    /* 2 humpback bridge deck */
    { 1, 1, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 3 gate tunnel */
    { 1, 1, 3.6f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 4 market square cross street */
    { 1, 1, 3.4f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, PF_NOARROWS },
    /* 5 the alley: one way */
    { 0, 2, 3.4f, 0, MED_NONE, EDGE_KERB, EDGE_KERB, 2.6f, 2.6f, 0, 0, PF_NOARROWS },
    /* 6 canal walk: 2 + 2 under a row of plane trees, quay on the water side */
    { 2, 2, 3.4f, 0, MED_DOUBLE, EDGE_WATER, EDGE_KERB, 4.0f, 3.0f, 0, 0, 0 },
    /* 7 station avenue: 2 + 2 with a tree median */
    { 2, 2, 3.6f, 4.0f, MED_TREES, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 7, 0 }, { 540, 0, 60 }, { 870, 3, 15 }, { 990, 0, 15 }, { 1166, 6, 60 }, { 1480, 2, 20 }, { 1570, 6, 20 }, { 1680, 2, 20 },
    { 1770, 6, 20 }, { 1950, 1, 60 }, { 2551, 4, 60 }, { 2891, 6, 60 }, { 3926, 0, 60 }, { 4950, 1, 60 }, { 5514, 7, 60 }, { 5695, 3, 15 },
    { 5795, 7, 15 }, { 6000, 7, 0 },
};
static const WKnotF fk_offs[] = { { 0.12f, 12.0f }, { 0.5f, 34.0f }, { 0.88f, 12.0f } };
static const WBranch br[] = { { 3050, 3500, 5, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WJunc c_jn[] = { { 2700, 90.0f, 4, 200.0f, 22.0f, 7.0f } };
static const WOver ov[] = {
    { 47, 50, OV_GANTRY }, { 1050, 1054, OV_FOOTBRIDGE }, { 2080, 2112, OV_CANOPY }, { 2600, 2604, OV_FOOTBRIDGE }, { 4150, 4154, OV_FOOTBRIDGE },
    { 6500, 6504, OV_GANTRY },
};

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 6548, KP_LAMP_GLOBE, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Station Square 0..626 */
    RULE(8, 626, KP_TERRACE, RS_BOTH, 28, 3.4f, 0, 0.3f, 0.05f, 3, 5, -1, 0),
    RULE(120, 280, KP_HOTEL, RS_RIGHT, 70, 16.0f, 0, 0, 0.0f, 6, 7, -1, 0),
    RULE(8, 626, KP_SHOPROW, RS_LEFT, 44, 3.2f, 0, 0.3f, 0.1f, 3, 4, -1, 0),
    RULE(8, 626, KP_BROAD, RS_BOTH, 24, -1.2f, 2, 0.4f, 0.2f, 0.9f, 1.2f, -1, 0),
    RULE(8, 626, KP_PLANTER, RS_BOTH, 18, -0.5f, 2, 0.1f, 0.3f, 0, 0, 0, 0),
    RULE(8, 626, KP_FLAGS, RS_BOTH, 22, 0.5f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(8, 626, KP_BENCH, RS_BOTH, 60, -1.6f, 3, 0.3f, 0.3f, 0, 0, 0, 0),
    RULE(8, 626, KP_BUSSTOP, RS_RIGHT, 220, -1.5f, 0, 0, 0.0f, 0, 0, 1, 0),
    RULE(8, 626, KP_HOARDING, RS_ALT, 90, 1.4f, 4, 0, 0.3f, 3.0f, 3.4f, -1, 0),
    RULE(8, 626, KP_BIN, RS_BOTH, 70, -1.0f, 4, 0, 0.3f, 0, 0, 0, 0),
    RULE(8, 626, KP_CHIMNEY, RS_RIGHT, 300, 38.0f, 8, 2.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Canal Street 626..1260 */
    RULE(626, 1260, KP_TERRACE, RS_RIGHT, 28, 3.4f, 0, 0.3f, 0.04f, 3, 5, -1, 0),
    RULE(626, 1260, KP_HOUSE, RS_RIGHT, 12, 3.2f, 1, 0.4f, 0.4f, 1, 3, -1, 0),
    RULE(626, 1260, KP_BOAT, RS_LEFT, 24, 11.0f, 5, 3.0f, 0.15f, 0.9f, 1.5f, -1, RF_WATER),
    RULE(626, 1260, KP_BOLLARDS, RS_LEFT, 18, -0.5f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(626, 1260, KP_BENCH, RS_LEFT, 50, -1.8f, 3, 0.3f, 0.2f, 0, 0, 0, 0),
    RULE(626, 1260, KP_BROAD, RS_LEFT, 22, -2.6f, 2, 0.4f, 0.1f, 1.0f, 1.3f, -1, 0),
    RULE(626, 1260, KP_PLANTER, RS_RIGHT, 20, -0.4f, 2, 0.1f, 0.3f, 0, 0, 0, 0),
    RULE(626, 1260, KP_FLAGS, RS_BOTH, 22, 0.5f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(626, 1260, KP_SHOPROW, RS_RIGHT, 70, 3.4f, 0, 0.3f, 0.3f, 2, 3, -1, 0),
    RULE(626, 1260, KP_PIER, RS_LEFT, 110, 4.6f, 8, 0, 0.1f, 18, 24, 0, RF_WATER),
    RULE(626, 1260, KP_WAREHOUSE, RS_LEFT, 120, 40.0f, 6, 2.0f, 0.0f, 8, 10, -1, RF_ANYSIDE),
    RULE(626, 1260, KP_CHIMNEY, RS_LEFT, 360, 70.0f, 10, 3.0f, 0.0f, 0, 0, 0, RF_ANYSIDE),
    RULE(875, 876, KP_PORTAL_BRICK, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(977, 978, KP_PORTAL_BRICK, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE | RF_FLIP),

    /* ---- Humpback Walk 1260..1950 */
    RULE(1260, 1950, KP_TERRACE, RS_RIGHT, 26, 3.6f, 0, 0.3f, 0.06f, 3, 5, -1, 0),
    RULE(1260, 1950, KP_HOUSE, RS_RIGHT, 12, 3.2f, 1, 0.4f, 0.4f, 1, 3, -1, 0),
    RULE(1260, 1950, KP_BOAT, RS_LEFT, 22, 11.0f, 5, 3.0f, 0.15f, 0.9f, 1.5f, -1, RF_WATER),
    RULE(1260, 1950, KP_BROAD, RS_LEFT, 18, -2.6f, 2, 0.4f, 0.1f, 1.1f, 1.5f, -1, 0),
    RULE(1260, 1950, KP_REEDS, RS_LEFT, 14, 2.4f, 3, 1.0f, 0.3f, 1.0f, 1.5f, 0, RF_WATER),
    RULE(1260, 1950, KP_BOLLARDS, RS_LEFT, 18, -0.5f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(1260, 1950, KP_BENCH, RS_LEFT, 60, -1.8f, 3, 0.3f, 0.3f, 0, 0, 0, 0),
    RULE(1260, 1950, KP_PLANTER, RS_RIGHT, 22, -0.4f, 2, 0.1f, 0.3f, 0, 0, 0, 0),
    RULE(1260, 1950, KP_FLAGS, RS_BOTH, 22, 0.5f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(1260, 1950, KP_HEDGE, RS_RIGHT, 16, 1.2f, 1, 0.2f, 0.5f, 8, 10, 0, 0),
    RULE(1260, 1950, KP_VILLA, RS_RIGHT, 70, 16.0f, 8, 3.0f, 0.1f, 0, 0, -1, 0),
    RULE(1260, 1950, KP_PIER, RS_LEFT, 90, 4.6f, 8, 0, 0.1f, 16, 22, 0, RF_WATER),
    RULE(1500, 1565, KP_FLAGS, RS_BOTH, 22, 0, 0, 0, 0.1f, 6, 6, -1, RF_DECK),
    RULE(1700, 1765, KP_FLAGS, RS_BOTH, 22, 0, 0, 0, 0.1f, 6, 6, -1, RF_DECK),

    /* ---- Arcade Street 1950..2551 */
    RULE(1950, 2551, KP_SHOPROW, RS_BOTH, 28, 1.2f, 0, 0.2f, 0.03f, 3, 5, -1, 0),
    RULE(1950, 2551, KP_HOARDING, RS_ALT, 54, -0.2f, 3, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(1950, 2551, KP_UMBRELLAS, RS_BOTH, 40, -1.0f, 3, 0.3f, 0.3f, 0, 0, -1, 0),
    RULE(1950, 2551, KP_FLAGS, RS_BOTH, 14, 0.5f, 1, 0, 0.0f, 6, 8, -1, 0),
    RULE(1950, 2551, KP_PLANTER, RS_BOTH, 22, -0.4f, 2, 0.1f, 0.3f, 0, 0, 0, 0),
    RULE(1950, 2551, KP_BIN, RS_BOTH, 60, -1.0f, 4, 0, 0.3f, 0, 0, 0, 0),
    RULE(1950, 2551, KP_KIOSK, RS_RIGHT, 160, -1.8f, 8, 0, 0.0f, 0, 0, -1, 0),
    RULE(1950, 2551, KP_TOWER, RS_BOTH, 80, 14.0f, 6, 2.0f, 0.1f, 8, 12, -1, 0),

    /* ---- Market Square 2551..2891 */
    RULE(2551, 2891, KP_UMBRELLAS, RS_BOTH, 20, -1.0f, 2, 0.4f, 0.1f, 0, 0, -1, 0),
    RULE(2551, 2891, KP_KIOSK, RS_BOTH, 60, -1.8f, 4, 0, 0.0f, 0, 0, -1, 0),
    RULE(2551, 2891, KP_SHOPROW, RS_BOTH, 30, 3.6f, 0, 0.3f, 0.06f, 2, 4, -1, 0),
    RULE(2551, 2891, KP_TERRACE, RS_BOTH, 28, 14.0f, 0, 0.3f, 0.06f, 4, 6, -1, 0),
    RULE(2551, 2891, KP_BROAD, RS_BOTH, 22, -1.4f, 2, 0.4f, 0.15f, 1.1f, 1.5f, -1, 0),
    RULE(2551, 2891, KP_PLANTER, RS_BOTH, 16, -0.4f, 2, 0.1f, 0.3f, 0, 0, 0, 0),
    RULE(2551, 2891, KP_BENCH, RS_BOTH, 40, -1.8f, 3, 0.3f, 0.3f, 0, 0, 0, 0),
    RULE(2551, 2891, KP_FLAGS, RS_BOTH, 14, 0.5f, 1, 0, 0.0f, 6, 8, -1, 0),
    RULE(2551, 2891, KP_HOARDING, RS_ALT, 70, 1.4f, 4, 0, 0.3f, 3.0f, 3.4f, -1, 0),
    RULE(2551, 2891, KP_BUSSTOP, RS_RIGHT, 200, -1.5f, 0, 0, 0.0f, 0, 0, 1, 0),

    /* ---- Weavers' Quay 2891..3926 */
    RULE(2891, 3926, KP_TERRACE, RS_RIGHT, 28, 3.4f, 0, 0.3f, 0.05f, 3, 5, -1, 0),
    RULE(2891, 3926, KP_HOUSE, RS_RIGHT, 14, 3.2f, 1, 0.4f, 0.4f, 1, 3, -1, 0),
    RULE(2891, 3926, KP_WAREHOUSE, RS_RIGHT, 150, 6.0f, 4, 1.0f, 0.0f, 8, 10, -1, 0),
    RULE(2891, 3926, KP_BOAT, RS_LEFT, 24, 11.0f, 5, 3.0f, 0.15f, 0.9f, 1.5f, -1, RF_WATER),
    RULE(2891, 3926, KP_BROAD, RS_LEFT, 22, -2.6f, 2, 0.4f, 0.1f, 1.1f, 1.5f, -1, 0),
    RULE(2891, 3926, KP_BOLLARDS, RS_LEFT, 18, -0.5f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(2891, 3926, KP_BENCH, RS_LEFT, 60, -1.8f, 3, 0.3f, 0.3f, 0, 0, 0, 0),
    RULE(2891, 3926, KP_FLAGS, RS_BOTH, 22, 0.5f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(2891, 3926, KP_PIER, RS_LEFT, 100, 4.6f, 8, 0, 0.1f, 18, 24, 0, RF_WATER),
    RULE(2891, 3926, KP_CRANE, RS_LEFT, 300, 8.0f, 20, 3.0f, 0.0f, 14, 16, 0, RF_WATER | RF_ANYSIDE),
    RULE(2891, 3926, KP_CHIMNEY, RS_RIGHT, 340, 40.0f, 10, 3.0f, 0.0f, 0, 0, 0, RF_ANYSIDE),
    RULE(2891, 3926, KP_PLANTER, RS_RIGHT, 24, -0.4f, 2, 0.1f, 0.4f, 0, 0, 0, 0),
    RULE(3050, 3500, KP_BROAD, RS_RIGHT, 18, 6.0f, 3, 2.0f, 0.1f, 1.1f, 1.5f, -1, RF_ANYSIDE),
    RULE(3050, 3500, KP_HEDGE, RS_RIGHT, 12, 2.4f, 1, 0.2f, 0.3f, 8, 10, 0, RF_ANYSIDE),
    RULE(3050, 3500, KP_BENCH, RS_RIGHT, 50, 3.2f, 3, 0.3f, 0.3f, 0, 0, 0, RF_ANYSIDE),
    RULE(3050, 3500, KP_KIOSK, RS_RIGHT, 150, 8.0f, 4, 0, 0.0f, 0, 0, -1, RF_ANYSIDE),
    RULE(3040, 3510, KP_TERRACE, RS_RIGHT, 28, 50.0f, 0, 0.5f, 0.08f, 3, 5, -1, 0),

    /* ---- Boatyard and Lock 3926..4938 */
    RULE(3926, 4938, KP_BOAT, RS_LEFT, 20, 10.0f, 4, 3.0f, 0.1f, 1.0f, 2.0f, -1, RF_WATER),
    RULE(3926, 4938, KP_PIER, RS_LEFT, 70, 4.6f, 8, 0, 0.1f, 18, 26, 0, RF_WATER),
    RULE(3926, 4938, KP_HANGAR, RS_RIGHT, 110, 12.0f, 6, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(3926, 4938, KP_WAREHOUSE, RS_RIGHT, 100, 4.0f, 4, 1.0f, 0.0f, 7, 9, -1, 0),
    RULE(3926, 4938, KP_TERRACE, RS_RIGHT, 28, 3.6f, 0, 0.3f, 0.2f, 3, 4, -1, 0),
    RULE(3926, 4938, KP_CRANE, RS_LEFT, 240, 8.0f, 16, 2.0f, 0.0f, 14, 18, 0, RF_WATER | RF_ANYSIDE),
    RULE(3926, 4938, KP_BOLLARDS, RS_LEFT, 16, -0.5f, 1, 0, 0.1f, 0, 0, 0, 0),
    RULE(3926, 4938, KP_REEDS, RS_LEFT, 12, 2.4f, 3, 1.0f, 0.3f, 1.0f, 1.5f, 0, RF_WATER),
    RULE(3926, 4938, KP_FENCE, RS_RIGHT, 16, 1.2f, 0, 0, 0.2f, 16, 16, 0, 0),
    RULE(3926, 4938, KP_BROAD, RS_BOTH, 26, -1.8f, 3, 0.4f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(3926, 4938, KP_FLAGS, RS_BOTH, 22, 0.5f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(3926, 4938, KP_CONTAINERS, RS_RIGHT, 60, 20.0f, 4, 2.0f, 0.1f, 0, 0, 0, 0),
    RULE(3926, 4938, KP_LIGHTTOWER, RS_RIGHT, 150, 6.0f, 6, 0.5f, 0.0f, 16, 20, 0, 0),
    RULE(3926, 4938, KP_BENCH, RS_LEFT, 70, -1.8f, 3, 0.3f, 0.3f, 0, 0, 0, 0),
    RULE(3926, 4938, KP_SHIP, RS_LEFT, 400, 34.0f, 20, 0, 0.0f, 55, 70, 0, RF_WATER),

    /* ---- Old Wall 4938..5514 and the gate */
    RULE(4938, 5514, KP_TERRACE, RS_BOTH, 28, 3.4f, 0, 0.3f, 0.04f, 3, 5, -1, 0),
    RULE(4938, 5514, KP_HOUSE, RS_BOTH, 14, 3.2f, 1, 0.4f, 0.4f, 1, 3, -1, 0),
    RULE(4938, 5514, KP_HEDGE, RS_BOTH, 14, 1.4f, 1, 0.2f, 0.4f, 8, 10, 0, 0),
    RULE(4938, 5514, KP_BROAD, RS_BOTH, 24, -1.4f, 2, 0.4f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(4938, 5514, KP_FLAGS, RS_BOTH, 22, 0.5f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(4938, 5514, KP_PLANTER, RS_BOTH, 22, -0.4f, 2, 0.1f, 0.4f, 0, 0, 0, 0),
    RULE(4938, 5514, KP_TOWER, RS_RIGHT, 160, 16.0f, 6, 2.0f, 0.0f, 8, 12, -1, 0),
    RULE(4938, 5514, KP_FENCE, RS_BOTH, 16, 0.6f, 0, 0, 0.2f, 16, 16, 0, 0),
    RULE(4938, 5514, KP_BENCH, RS_BOTH, 70, -1.8f, 3, 0.3f, 0.3f, 0, 0, 0, 0),

    /* ---- Station Avenue 5514..6548 (gate tunnel 5700..5790) */
    RULE(5514, 6548, KP_BROAD, RS_BOTH, 18, -1.6f, 2, 0.4f, 0.1f, 1.1f, 1.5f, -1, 0),
    RULE(5514, 6548, KP_TERRACE, RS_BOTH, 28, 4.0f, 0, 0.3f, 0.05f, 3, 5, -1, 0),
    RULE(5514, 6548, KP_HOTEL, RS_RIGHT, 90, 16.0f, 6, 2.0f, 0.2f, 6, 7, -1, 0),
    RULE(5514, 6548, KP_SHOPROW, RS_LEFT, 50, 3.4f, 0, 0.3f, 0.2f, 3, 4, -1, 0),
    RULE(5514, 6548, KP_FLAGS, RS_BOTH, 22, 0.6f, 2, 0, 0.1f, 6, 7, -1, 0),
    RULE(5514, 6548, KP_PLANTER, RS_BOTH, 20, -0.4f, 2, 0.1f, 0.4f, 0, 0, 0, 0),
    RULE(5514, 6548, KP_BENCH, RS_BOTH, 60, -1.8f, 3, 0.3f, 0.3f, 0, 0, 0, 0),
    RULE(5514, 6548, KP_HOARDING, RS_ALT, 90, 1.4f, 4, 0, 0.3f, 3.0f, 3.4f, -1, 0),
    RULE(5514, 6548, KP_BUSSTOP, RS_RIGHT, 240, -1.5f, 0, 0, 0.0f, 0, 0, 1, 0),
    RULE(5695, 5696, KP_PORTAL_BRICK, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(5787, 5788, KP_PORTAL_BRICK, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE | RF_FLIP),
    RULE(6000, 6548, KP_TOWER, RS_RIGHT, 80, 12.0f, 3, 1.0f, 0.1f, 8, 12, -1, 0),
};

static const WLandmark landmarks[] = {
    { KP_CHIMNEY, 3400.0f, 80.0f, 4.5f, 0.0f, 0.0f, 0.0f, 0 },
};

const WLoc LOC_old_canal_town = {
    .id = "old-canal-town", .name = "Old Canal Town", .region = BR_REGION_COAST, .built = 1,
    .track = {
        .id = "old-canal-town", .region = BR_REGION_COAST, .theme = 3, .traffic_class = 1,
        .nkn = (int)(sizeof c_kn / sizeof c_kn[0]), .kn = c_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_CITY, .side_r = BR_SIDE_CITY, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = c_jn, .njn = 1, .xg = NULL, .nxg = 0,
        .routes = NULL, .nroutes = 0, .kit = NULL, .nkit = 0,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.03f, .traffic_per_10s = 2.6f, .lap_estimate = 135.0f,
    },
    .theme = {
        .sky_zen = { 0x0E, 0x18, 0x42, 255 }, .sky_mid = { 0x3A, 0x3E, 0x84, 255 }, .sky_hor = { 0xE0, 0x82, 0x58, 255 },
        .fog = { 0x5A, 0x4E, 0x84, 255 }, .fog0 = 120, .fog1 = 460,
        .key_dir = { -0.40f, 0.30f, 0.60f }, .key = { 0x9C, 0xAC, 0xE0, 255 }, .amb_up = { 0x6A, 0x78, 0xC0, 255 }, .amb_dn = { 0x4A, 0x3A, 0x4E, 255 },
        .tun_key = { 0x46, 0x3A, 0x2C, 255 }, .tun_up = { 0x96, 0x78, 0x58, 255 }, .tun_dn = { 0x6E, 0x58, 0x40, 255 }, .tun_fog = { 0x28, 0x1C, 0x14, 255 },
        .base = 0.55f, .base_tint = { 0xC8, 0xD0, 0xFF, 255 }, .lamp_col = { 0xFF, 0xC0, 0x78, 255 }, .lamp_mode = 1, .lamp_sp = 26,
        .stars = 1, .orb_dir = { -0.40f, 0.30f, 0.60f }, .orb_col = { 0xF4, 0xF0, 0xE0, 255 }, .orb_glow = { 0xA8, 0xB4, 0xFF, 255 }, .orb_size = 200,
        .backdrop = 0, .ridge_tint = { 0x3A, 0x34, 0x6A, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 90,
        .tun_pitch = 9.0f, .tun_amp = 0.55f, .tun_wall = { 255, 200, 140, 255 }, .shimmer = 0.6f,
    },
    .pal = {
        .wall = { 0xB9694A, 0xD9B48A, 0x8E6A5A, 0xE8D8BC }, .roof = { 0x5A3A32, 0x6A5A58 }, .trim = 0xE8DCC4,
        .glass = { 0x2C3C5E, 0x18223A }, .lit = { 0xFFC070, 0xFFE0A0 },
        .neon = { 0xFF9A3C, 0x38D6C8, 0xFFC040, 0xFF5A70 }, .awning = { 0x2E7A6A, 0xB83A3A, 0xE0B040, 0x3A5AA0 },
        .paint = { 0x5E6C8C, 0xB83A3A, 0x2E7A6A, 0xE8E0CC }, .leaf = { 0x1F4A34, 0x3A7A4A, 0x7AAA58 },
        .bark = 0x5A4636, .rock = 0x8A7F78, .sand = 0xC8B890, .water0 = 0x10243A, .water1 = 0x2E5A78, .accent = 0xE8A030,
        .lit_frac = 0.85f, .dusk = 0.9f,
    },
    .paint = sw_paint_canal,
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 1,
    .link_out = { 5514, 6548 }, .link_in = { 0, 626 },
    .landmark_name = "the mill stack",
};
