/* loc_quarry_run.c - QUARRY RUN, Sunward Coast.  Noon sun and chalk dust over a limestone quarry: a cement works at the rim, a long haul road down the
 * benches, a crusher tunnel, a spiral of three hairpins into the pit, the pit floor with a blast pond and a dozer track fork, a bench jump on the climb
 * out, spoil heaps and a weighbridge yard.
 *
 * SHAPE: a 6,921 m teardrop: two 1.5 km haul-road straights joined by the hairpin spiral at the far end, solved numerically so that the loop closes
 * (a random search over radii and angles; two straights are solved exactly).  It does not cross itself.
 *
 *   s       set piece
 *   0       Cement Works: silos, chimney, tanks, pipe racks and conveyors (overheads) around the gate; start line
 *   654     Upper Haul Road: bench faces on the left, the pit edge on the right, scree, cones, light towers; haul crossing junction (s = 1,000)
 *   1580    Crusher Tunnel (140 m) and the Crusher Ramp: plant, hoppers, pipe racks
 *   2218    Pit Spiral: three hairpins (R80: 155, -170, 150 degrees) down through rock cuts
 *   3311    Pit Floor: a blast pond, a water tower, scree, and the dozer track fork (s = 3,500 to 3,950)
 *   4763    Bench Climb: roller-coaster ramp with the bench JUMP (s = 4,990 to 5,045)
 *   5509    Spoil Heaps: rubble hills, rocks, a haul truck park
 *   5849    Weighbridge Yard: containers, sheds, the weighbridge gantry, home to the gate */
#include "loc.h"
#include "kit_sunward.h"

static const TCmd path[] = {
    T_STRAIGHT(280.0f), T_ARC(330.0f, 65.0f), T_STRAIGHT(1563.9f), T_ARC(80.0f, 155.0f), T_STRAIGHT(190.0f), T_ARC(80.0f, -170.0f),
    T_STRAIGHT(240.0f), T_ARC(80.0f, 150.0f), T_STRAIGHT(1451.9f), T_ARC(260.0f, 45.0f), T_STRAIGHT(240.0f), T_ARC(230.0f, 75.0f),
    T_STRAIGHT(170.0f), T_ARC(130.0f, -75.0f), T_STRAIGHT(180.0f), T_ARC(320.0f, 115.0f), T_STRAIGHT(250.0f),
    T_END
};

static const WKnot q_kn[] = {
    { 0, 40.0f, 0 }, { 654, 40.0f, 0 }, { 1000, 38.0f, 0 }, { 1500, 34.0f, 0 }, { 1800, 32.0f, 0 }, { 2218, 28.0f, 0 }, { 2434, 24.0f, 0 },
    { 2624, 18.0f, 0 }, { 2862, 14.0f, 0 }, { 3102, 9.0f, 0 }, { 3311, 5.0f, 0 }, { 4300, 5.0f, 0 }, { 4763, 11.0f, 0 }, { 4900, 16.0f, 0 },
    { 5000, 21.0f, 0 }, { 5045, 21.5f, 0 }, { 5130, 19.0f, 0 }, { 5300, 17.0f, 0 }, { 5509, 22.0f, 0 }, { 5849, 30.0f, 0 }, { 6029, 34.0f, 0 },
    { 6671, 40.0f, 0 }, { 6921, 40.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_TUNNEL, 1580, 1720 },
    { BR_TF_JUMP, 4990, 5045 },
    { BR_TF_HAIRPIN, 2218, 2434 }, { BR_TF_HAIRPIN, 2625, 2862 }, { BR_TF_HAIRPIN, 3102, 3311 },
};
static const WSide sd[] = {
    { 0, 654, BR_SIDE_CITY, BR_SIDE_CITY },              /* the works: concrete yards both sides */
    { 654, 1580, BR_SIDE_ROCKCUT, BR_SIDE_FLAT },        /* upper haul road: a cut on the left, the open pit edge on the right */
    { 1720, 2218, BR_SIDE_ROCKCUT, BR_SIDE_FLAT },
    { 2218, 3311, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },    /* spiral */
    { 3311, 4000, BR_SIDE_FLAT, BR_SIDE_ROCKCUT },       /* pit floor */
    { 4000, 4763, BR_SIDE_ROCKCUT, BR_SIDE_HILL },
    { 4763, 5849, BR_SIDE_HILL, BR_SIDE_HILL },          /* climb and spoil */
    { 5849, 6921, BR_SIDE_CITY, BR_SIDE_CITY },          /* weighbridge yard */
};
static const WProfile prof[] = {
    /* 0 works street: 2 + 2, kerbs */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 1 haul road: 2 + 2, beams */
    { 2, 2, 3.8f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 2 spiral ramp: 1 + 1 */
    { 1, 1, 4.2f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 3 tunnel */
    { 2, 2, 3.8f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 4 haul crossing (cross road of the junction) */
    { 1, 1, 3.8f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, PF_NOARROWS },
    /* 5 the dozer track: one way */
    { 0, 2, 3.8f, 0, MED_NONE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, PF_NOARROWS },
    /* 6 yard road with a kerbed side and parked trucks */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 2.4f, PF_PARKED },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 654, 1, 70 }, { 1570, 3, 30 }, { 1720, 1, 30 }, { 2218, 2, 50 }, { 3311, 1, 60 }, { 5849, 6, 70 }, { 6600, 0, 60 },
};
static const WKnotF fk_offs[] = { { 0.12f, 14.0f }, { 0.5f, 40.0f }, { 0.88f, 14.0f } };
static const WBranch br[] = { { 3500, 3950, 5, fk_offs, 3, NULL, 0, BR_SIDE_FLAT, BR_SIDE_FLAT, 0, 1, 0 } };
static const WJunc q_jn[] = { { 1000, 90.0f, 4, 200.0f, 22.0f, 7.0f } };
static const WOver ov[] = {
    { 47, 50, OV_GANTRY }, { 150, 154, OV_PIPE }, { 330, 334, OV_PIPE }, { 560, 564, OV_PIPE }, { 1300, 1304, OV_PIPE }, { 6420, 6424, OV_GANTRY },
    { 6700, 6704, OV_GANTRY },
};

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 6921, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Cement Works 0..654 */
    RULE(8, 654, KP_SILO, RS_RIGHT, 70, 12.0f, 4, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(8, 654, KP_TANK, RS_LEFT, 80, 12.0f, 4, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(40, 654, KP_WAREHOUSE, RS_RIGHT, 70, 26.0f, 4, 2.0f, 0.0f, 8, 10, -1, 0),
    RULE(40, 654, KP_WAREHOUSE, RS_LEFT, 90, 26.0f, 4, 2.0f, 0.0f, 8, 10, -1, 0),
    RULE(8, 654, KP_PIPERACK, RS_BOTH, 90, 6.0f, 4, 0.5f, 0.0f, 30, 30, 0, 0),
    RULE(8, 654, KP_CHIMNEY, RS_RIGHT, 260, 40.0f, 10, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(8, 654, KP_LIGHTTOWER, RS_BOTH, 110, 6.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),
    RULE(8, 654, KP_FENCE, RS_BOTH, 16, 1.2f, 0, 0, 0.05f, 16, 16, 0, 0),
    RULE(8, 654, KP_CONTAINERS, RS_BOTH, 60, 18.0f, 4, 3.0f, 0.1f, 0, 0, 0, 0),
    RULE(8, 654, KP_HOARDING, RS_LEFT, 90, 1.6f, 4, 0, 0.2f, 3.0f, 3.4f, -1, 0),
    RULE(8, 654, KP_CONES, RS_BOTH, 40, 0.6f, 2, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(8, 654, KP_FLAGS, RS_BOTH, 40, 0.5f, 2, 0, 0.3f, 6, 7, -1, 0),
    RULE(8, 654, KP_PETROL, RS_RIGHT, 700, 12.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(300, 654, KP_ROCK, RS_BOTH, 22, 8.0f, 4, 2.0f, 0.3f, 1.0f, 2.2f, 0, 0),

    /* ---- Upper Haul Road 654..1580 */
    RULE(654, 1580, KP_ROCKFACE, RS_LEFT, 20, 1.6f, 4, 0.4f, 0.05f, 1.2f, 1.8f, 0, 0),
    RULE(654, 1580, KP_ROCKFACE, RS_LEFT, 34, 9.0f, 4, 2.0f, 0.1f, 1.4f, 2.0f, 0, 0),
    RULE(654, 1580, KP_SCREE, RS_BOTH, 22, 3.4f, 4, 1.0f, 0.2f, 1.0f, 1.6f, 0, 0),
    RULE(654, 1580, KP_ROCK, RS_BOTH, 14, 3.0f, 3, 1.5f, 0.2f, 1.0f, 2.2f, 0, 0),
    RULE(654, 1580, KP_CONES, RS_BOTH, 36, 0.6f, 2, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(654, 1580, KP_FENCE, RS_RIGHT, 16, 0.4f, 0, 0, 0.0f, 16, 16, 0, 0),
    RULE(654, 1580, KP_LIGHTTOWER, RS_RIGHT, 150, 4.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),
    RULE(654, 1580, KP_PIPERACK, RS_LEFT, 200, 14.0f, 4, 0.5f, 0.0f, 30, 30, 0, 0),
    RULE(654, 1580, KP_TANK, RS_LEFT, 240, 34.0f, 4, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(654, 1580, KP_WAREHOUSE, RS_LEFT, 300, 22.0f, 6, 2.0f, 0.0f, 8, 9, -1, 0),
    RULE(654, 1580, KP_HOARDING, RS_RIGHT, 180, 1.8f, 6, 0, 0.2f, 3.0f, 3.4f, -1, 0),

    /* ---- Crusher Ramp 1580..2218 */
    RULE(1720, 2218, KP_ROCKFACE, RS_LEFT, 22, 1.6f, 4, 0.4f, 0.05f, 1.2f, 1.8f, 0, 0),
    RULE(1720, 2218, KP_SCREE, RS_BOTH, 22, 3.4f, 4, 1.0f, 0.2f, 1.0f, 1.6f, 0, 0),
    RULE(1720, 2218, KP_ROCK, RS_BOTH, 14, 3.0f, 3, 1.5f, 0.2f, 1.0f, 2.2f, 0, 0),
    RULE(1590, 2218, KP_WAREHOUSE, RS_RIGHT, 110, 26.0f, 6, 2.0f, 0.0f, 9, 11, -1, RF_ANYSIDE),
    RULE(1590, 2218, KP_SILO, RS_RIGHT, 120, 34.0f, 6, 2.0f, 0.0f, 0, 0, 0, RF_ANYSIDE),
    RULE(1590, 2218, KP_PIPERACK, RS_RIGHT, 100, 18.0f, 4, 0.5f, 0.0f, 30, 30, 0, RF_ANYSIDE),
    RULE(1590, 2218, KP_CONES, RS_BOTH, 36, 0.6f, 2, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(1720, 2218, KP_FENCE, RS_RIGHT, 16, 0.4f, 0, 0, 0.0f, 16, 16, 0, 0),
    RULE(1590, 2218, KP_LIGHTTOWER, RS_BOTH, 130, 4.0f, 6, 0.5f, 0.0f, 20, 26, 0, RF_ANYSIDE),
    RULE(1575, 1576, KP_PORTAL_CONC, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(1723, 1724, KP_PORTAL_CONC, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE | RF_FLIP),

    /* ---- Pit Spiral 2218..3311 */
    RULE(2218, 3311, KP_ROCKFACE, RS_BOTH, 18, 1.6f, 4, 0.4f, 0.05f, 1.3f, 1.9f, 0, 0),
    RULE(2218, 3311, KP_ROCKFACE, RS_BOTH, 30, 8.0f, 4, 2.0f, 0.1f, 1.5f, 2.2f, 0, 0),
    RULE(2218, 3311, KP_SCREE, RS_BOTH, 18, 3.4f, 4, 1.0f, 0.2f, 1.0f, 1.7f, 0, 0),
    RULE(2218, 3311, KP_ROCK, RS_BOTH, 12, 3.0f, 3, 1.5f, 0.2f, 1.0f, 2.4f, 0, 0),
    RULE(2218, 3311, KP_CONES, RS_BOTH, 30, 0.6f, 2, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(2218, 3311, KP_FENCE, RS_BOTH, 16, 0.4f, 0, 0, 0.1f, 16, 16, 0, 0),
    RULE(2218, 3311, KP_LIGHTTOWER, RS_BOTH, 120, 4.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),
    RULE(2400, 3300, KP_HOARDING, RS_ALT, 150, 1.8f, 6, 0, 0.2f, 3.0f, 3.4f, -1, 0),

    /* ---- Pit Floor 3311..4000 and the climb out 4000..4763 */
    RULE(3311, 4763, KP_ROCKFACE, RS_RIGHT, 22, 1.8f, 4, 0.5f, 0.1f, 1.3f, 1.9f, 0, 0),
    RULE(3311, 4763, KP_SCREE, RS_BOTH, 18, 3.4f, 4, 1.0f, 0.2f, 1.0f, 1.8f, 0, 0),
    RULE(3311, 4763, KP_ROCK, RS_BOTH, 12, 3.0f, 3, 1.5f, 0.2f, 1.0f, 2.4f, 0, 0),
    RULE(3311, 4763, KP_REEDS, RS_LEFT, 14, 2.6f, 3, 1.0f, 0.2f, 1.0f, 1.5f, 0, 0),
    RULE(3311, 4763, KP_CONES, RS_BOTH, 32, 0.6f, 2, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(3311, 4763, KP_FENCE, RS_LEFT, 16, 0.4f, 0, 0, 0.1f, 16, 16, 0, 0),
    RULE(3311, 4763, KP_LIGHTTOWER, RS_BOTH, 110, 4.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),
    RULE(3340, 3480, KP_WATERTOWER, RS_LEFT, 400, 22.0f, 4, 0, 0.0f, 0, 0, 0, 0),
    RULE(3340, 4000, KP_PIPERACK, RS_LEFT, 120, 16.0f, 4, 0.5f, 0.0f, 30, 30, 0, 0),
    RULE(3500, 3950, KP_SCREE, RS_RIGHT, 18, 5.0f, 4, 2.0f, 0.1f, 1.3f, 2.0f, 0, RF_ANYSIDE),
    RULE(3500, 3950, KP_ROCK, RS_RIGHT, 14, 4.0f, 3, 2.0f, 0.2f, 1.0f, 2.2f, 0, RF_ANYSIDE),
    RULE(3500, 3950, KP_CONES, RS_RIGHT, 30, 3.0f, 3, 0.3f, 0.3f, 0, 0, 0, RF_ANYSIDE),
    RULE(4000, 4700, KP_WAREHOUSE, RS_LEFT, 260, 24.0f, 6, 2.0f, 0.0f, 8, 10, -1, 0),
    RULE(4000, 4700, KP_SILO, RS_LEFT, 180, 30.0f, 6, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(4300, 4700, KP_HOARDING, RS_LEFT, 150, 1.8f, 6, 0, 0.2f, 3.0f, 3.4f, -1, 0),

    /* ---- Bench Climb 4763..5509 and the jump */
    RULE(4763, 5509, KP_ROCKFACE, RS_LEFT, 22, 1.8f, 4, 0.5f, 0.1f, 1.3f, 1.9f, 0, 0),
    RULE(4763, 5509, KP_SCREE, RS_BOTH, 18, 3.4f, 4, 1.0f, 0.2f, 1.0f, 1.8f, 0, 0),
    RULE(4763, 5509, KP_ROCK, RS_BOTH, 12, 3.0f, 3, 1.5f, 0.2f, 1.0f, 2.4f, 0, 0),
    RULE(4763, 5509, KP_CONES, RS_BOTH, 30, 0.6f, 2, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(4763, 5509, KP_FENCE, RS_RIGHT, 16, 0.4f, 0, 0, 0.1f, 16, 16, 0, 0),
    RULE(4763, 5509, KP_LIGHTTOWER, RS_RIGHT, 100, 4.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),
    RULE(4763, 5509, KP_HOARDING, RS_RIGHT, 120, 1.8f, 6, 0, 0.2f, 3.0f, 3.4f, -1, 0),

    /* ---- Spoil Heaps 5509..5849 */
    RULE(5509, 5849, KP_SCREE, RS_BOTH, 14, 3.4f, 4, 1.0f, 0.1f, 1.4f, 2.2f, 0, 0),
    RULE(5509, 5849, KP_ROCK, RS_BOTH, 10, 3.0f, 3, 1.5f, 0.1f, 1.0f, 2.6f, 0, 0),
    RULE(5509, 5849, KP_ROCKFACE, RS_BOTH, 26, 6.0f, 4, 1.0f, 0.1f, 1.4f, 2.0f, 0, 0),
    RULE(5509, 5849, KP_CONES, RS_BOTH, 30, 0.6f, 2, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(5509, 5849, KP_PARKED, RS_RIGHT, 40, 8.0f, 4, 2.0f, 0.2f, 0, 0, -1, 0),
    RULE(5509, 5849, KP_LIGHTTOWER, RS_BOTH, 100, 4.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),

    /* ---- Weighbridge Yard 5849..6921 */
    RULE(5849, 6921, KP_CONTAINERS, RS_BOTH, 40, 14.0f, 3, 3.0f, 0.05f, 0, 0, 0, 0),
    RULE(5849, 6921, KP_WAREHOUSE, RS_LEFT, 70, 26.0f, 4, 2.0f, 0.0f, 8, 10, -1, 0),
    RULE(5849, 6921, KP_WAREHOUSE, RS_RIGHT, 80, 8.0f, 4, 2.0f, 0.0f, 7, 9, -1, 0),
    RULE(5849, 6921, KP_REEFERS, RS_RIGHT, 70, 3.0f, 1, 0.4f, 0.1f, 3, 5, -1, 0),
    RULE(5849, 6921, KP_SILO, RS_LEFT, 120, 30.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(5849, 6921, KP_TANK, RS_RIGHT, 140, 40.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(5849, 6921, KP_PIPERACK, RS_BOTH, 120, 10.0f, 4, 0.5f, 0.0f, 30, 30, 0, 0),
    RULE(5849, 6921, KP_LIGHTTOWER, RS_BOTH, 100, 6.0f, 6, 0.5f, 0.0f, 20, 26, 0, 0),
    RULE(5849, 6921, KP_FENCE, RS_BOTH, 16, 1.2f, 0, 0, 0.05f, 16, 16, 0, 0),
    RULE(5849, 6921, KP_HOARDING, RS_RIGHT, 70, 1.6f, 4, 0, 0.2f, 3.0f, 3.4f, -1, 0),
    RULE(5849, 6921, KP_TOLL, RS_MEDIAN, 20, 0, 0, 0, 0, 0, 0, 0, 0),
    RULE(5849, 6921, KP_FLAGS, RS_BOTH, 36, 0.5f, 2, 0, 0.3f, 6, 7, -1, 0),
    RULE(5849, 6921, KP_CONES, RS_BOTH, 40, 0.6f, 2, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(5849, 6921, KP_BIN, RS_BOTH, 90, 0.6f, 6, 0, 0.3f, 0, 0, 0, 0),
};

static const WLandmark landmarks[] = {
    { KP_CHIMNEY, 330.0f, 150.0f, 5.0f, 0.0f, 0.0f, 0.0f, 0 },
};

const WLoc LOC_quarry_run = {
    .id = "quarry-run", .name = "Quarry Run", .region = BR_REGION_COAST, .built = 1,
    .track = {
        .id = "quarry-run", .region = BR_REGION_COAST, .theme = 3, .traffic_class = 2,
        .nkn = (int)(sizeof q_kn / sizeof q_kn[0]), .kn = q_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_ROCKCUT, .side_r = BR_SIDE_FLAT, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = q_jn, .njn = 1, .xg = NULL, .nxg = 0,
        .routes = NULL, .nroutes = 0, .kit = NULL, .nkit = 0,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.04f, .traffic_per_10s = 1.2f, .lap_estimate = 135.0f,
    },
    .theme = {
        .sky_zen = { 0x2A, 0x6E, 0xC8, 255 }, .sky_mid = { 0x8A, 0xB8, 0xE0, 255 }, .sky_hor = { 0xEE, 0xEA, 0xD8, 255 },
        .fog = { 0xE4, 0xDC, 0xC8, 255 }, .fog0 = 180, .fog1 = 700,
        .key_dir = { 0.25f, 0.85f, 0.35f }, .key = { 0xFF, 0xF4, 0xDC, 255 }, .amb_up = { 0xB8, 0xCC, 0xE8, 255 }, .amb_dn = { 0x9A, 0x8C, 0x78, 255 },
        .tun_key = { 0x4A, 0x44, 0x38, 255 }, .tun_up = { 0x9A, 0x8A, 0x70, 255 }, .tun_dn = { 0x6E, 0x62, 0x4C, 255 }, .tun_fog = { 0x2A, 0x24, 0x1A, 255 },
        .base = 1.0f, .base_tint = { 0xFF, 0xF8, 0xEC, 255 }, .lamp_col = { 0xFF, 0xE0, 0xA0, 255 }, .lamp_mode = 0, .lamp_sp = 44,
        .stars = 0, .orb_dir = { 0.25f, 0.85f, 0.35f }, .orb_col = { 0xFF, 0xFC, 0xE8, 255 }, .orb_glow = { 0xFF, 0xF0, 0xC0, 255 }, .orb_size = 260,
        .backdrop = 0, .ridge_tint = { 0xB4, 0xA8, 0x94, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 120,
        .tun_pitch = 10.0f, .tun_amp = 0.5f, .tun_wall = { 255, 225, 180, 255 }, .shimmer = 0.0f,
    },
    .pal = {
        .wall = { 0xD8D2C4, 0xB8B0A0, 0xE8C28A, 0x9A9486 }, .roof = { 0x7A8088, 0xB4503A }, .trim = 0xF4F0E4,
        .glass = { 0x4A6A88, 0x24384E }, .lit = { 0xFFD58A, 0xCFEAFF },
        .neon = { 0xFF9A30, 0x38D6C8, 0xFFC040, 0xFF5A40 }, .awning = { 0xF08A20, 0xD8D2C4, 0x3C6A8C, 0xF2C830 },
        .paint = { 0xF28A1E, 0x5A6A7A, 0xE8C230, 0xF0EDE4 }, .leaf = { 0x6A7A3C, 0x8A9A4C, 0xB4B468 },
        .bark = 0x6B5A44, .rock = 0xD6CCB4, .sand = 0xE8DCB8, .water0 = 0x2A8A8A, .water1 = 0x6AD0C0, .accent = 0xF28A1E,
        .lit_frac = 0.0f, .dusk = 0.0f,
    },
    .paint = sw_paint_quarry,
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 1,
    .link_out = { 5509, 6921 }, .link_in = { 0, 654 },
    .landmark_name = "the cement stack",
};
