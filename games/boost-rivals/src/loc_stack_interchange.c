/* loc_stack_interchange.c - STACK INTERCHANGE, Iron Basin.  A wet sodium-lit night on a giant motorway interchange and the ring road round it:
 * ramps over ramps, sign gantries every few hundred metres, concrete decks stacked three high, a service station with fuel pumps, a long
 * glass-roofed noise tunnel beside housing blocks and, in the middle of the lap, a fork where a fast outer ramp swings round the loop
 * and rejoins the main carriageway 1 km later.
 *
 * SHAPE: a trefoil-like knot of 7,340 m (lap about 125 s) that crosses itself three times, each time one road flying over the other at 70
 * to 87 degrees: the plan is a smooth curve fitted with arcs (radii 240 m and up, so the whole lap is flat out for a good car).  The
 * decks alternate in height: the road is on the ground (4 m) at each lower crossing and on a 13 m viaduct at each upper one.
 *
 *   s       set piece
 *   0       merge ramp: the start line is on a 2 + 2 slip road that merges into the ring-road motorway at s = 320
 *   420     ring road: noise fences, housing blocks, a gantry every 200 m
 *   994     UNDER THREE DECKS: the 4,241 deck crosses overhead (the lower road is dark and lit by lamp strips), concrete columns both sides
 *   1100    sign gantry forest (s = 1,180 / 1,360 / 1,540), the road climbs on a long spiral past ramps on both sides
 *   1650    top deck: viaduct over the 5,754 ring road (s = 1,762), the lower decks visible below
 *   2000    service station: canopy over the road (s = 2,060), fuel pumps in white light, parked cars
 *   2300    the loop: a 270 degree swing (R 240 m) with the FORK: the outer ramp (to the right) is faster, the inner main road shorter; they
 *           rejoin at s = 3,300
 *   3472    under the second deck (the 6,516 viaduct overhead)
 *   3700    stack climb, then the third top deck (viaduct, s = 4,100 to 4,400) over the first crossing
 *   4880    NOISE TUNNEL (570 m, glass roof light), housing blocks and a toll plaza behind
 *   5450    ring road south, container yards, warehouses; under the deck again at s = 5,754
 *   6350    last top deck (viaduct over the middle crossing), then the toll plaza and the long run to the line
 * Routes: 0 full lap; 1 "short cut" (s = 6,772 over the start line to 3,330: leaves out the climb to the fourth deck and the loop's far
 * half).  The default full lap includes the whole knot, so route 0 is the long variant.  Reverse is built in. */
#include "loc.h"
#include "kit_land.h"
#include "kit_iron.h"

static const TCmd path[] = {
    T_ARC(351.8f, -35.9f), T_ARC(303.9f, -50.9f), T_ARC(481.7f, -21.4f), T_ARC(907.2f, -17.1f), T_ARC(1644.3f, -10.8f),
    T_ARC(2154.4f, -8.3f), T_ARC(1733.2f, -10.3f), T_ARC(876.2f, -15.1f), T_ARC(409.3f, -19.6f),
    T_ARC(238.3f, -36.1f), T_ARC(261.9f, -28.5f), T_ARC(420.1f, -24.6f), T_ARC(565.6f, -31.4f), T_ARC(579.9f, -30.7f),
    T_ARC(721.9f, -24.6f), T_ARC(982.2f, -18.1f), T_ARC(1038.3f, -17.1f), T_ARC(706.9f, -21.1f), T_ARC(396.9f, -24.6f),
    T_ARC(303.1f, -53.0f), T_ARC(431.0f, -41.2f), T_ARC(464.6f, -38.3f), T_ARC(650.7f, -26.4f), T_STRAIGHT(11.1f),
    T_ARC(924.7f, -19.2f), T_ARC(977.8f, -18.2f), T_ARC(805.1f, -22.1f), T_ARC(598.5f, -29.7f), T_ARC(464.2f, -25.9f),
    T_END
};

static const WKnot kn[] = {
    { 0, 5.0f, 0 }, { 700, 4.0f, 0 }, { 994, 3.5f, 0 }, { 1150, 3.5f, 0 }, { 1650, 13.5f, 0 }, { 1880, 13.5f, 0 },
    { 2400, 5.0f, 0 }, { 3300, 4.5f, 0 }, { 3560, 4.0f, 0 }, { 3650, 4.0f, 0 }, { 4100, 13.0f, 0 }, { 4400, 13.0f, 0 },
    { 4880, 5.0f, 0 }, { 5500, 5.0f, 0 }, { 5600, 4.0f, 0 }, { 5850, 4.0f, 0 }, { 6350, 13.0f, 0 }, { 6700, 13.0f, 0 },
    { 7100, 5.5f, 0 }, { 7342, 5.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 1650, 1880 }, { BR_TF_VIADUCT, 1650, 1880 },
    { BR_TF_BRIDGE, 4100, 4400 }, { BR_TF_VIADUCT, 4100, 4400 },
    { BR_TF_TUNNEL, 4880, 5450 },
    { BR_TF_BRIDGE, 6350, 6700 }, { BR_TF_VIADUCT, 6350, 6700 },
};
static const WSide sd[] = {
    { 1600, 1930, BR_SIDE_DROP, BR_SIDE_DROP }, { 4050, 4450, BR_SIDE_DROP, BR_SIDE_DROP }, { 6300, 6760, BR_SIDE_DROP, BR_SIDE_DROP },
};
static const WProfile prof[] = {
    /* 0 motorway: barrier-divided 3 + 3 with hard shoulders */
    { 3, 3, 3.6f, 3.0f, MED_BARRIER, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 1 the slip road at the start: 2 + 2 under walls */
    { 2, 2, 3.5f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 2 service station stretch: 2 + 2 with a wide pavement on the right for the pumps */
    { 2, 2, 3.5f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 3.0f, 7.0f, 0, 0, 0 },
    /* 3 noise tunnel */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 4 the outer ramp (one way, two lanes, banked) */
    { 0, 2, 3.5f, 0, MED_NONE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, PF_NOARROWS },
    /* 5 ring road with a verge median */
    { 3, 3, 3.5f, 5.0f, MED_KERB, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 1, 0 }, { 330, 0, 80 }, { 1980, 2, 40 }, { 2230, 5, 50 }, { 3340, 0, 60 }, { 4880, 3, 40 }, { 5460, 5, 60 }, { 6320, 0, 50 },
};
static const WKnotF fk_offs[] = { { 0.1f, 8.0f }, { 0.35f, 30.0f }, { 0.65f, 30.0f }, { 0.9f, 8.0f } };
static const WBranch br[] = { { 2300, 3300, 4, fk_offs, 4, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WXing xg[] = { { 4241, 994 }, { 1762, 5754 }, { 6516, 3472 } };
static const WKitSec kit[] = {
    { 420, 960, KIT_MOTORWAY }, { 5700, 6340, KIT_MOTORWAY },
};
static const WOver ov[] = {
    { 160, 164, OV_GANTRY }, { 600, 604, OV_GANTRY }, { 820, 824, OV_GANTRY },
    { 1180, 1184, OV_GANTRY }, 
    { 2060, 2100, OV_CANOPY },
    { 3640, 3644, OV_GANTRY }, { 3800, 3804, OV_GANTRY },
    { 4600, 4604, OV_GANTRY }, { 5560, 5564, OV_GANTRY },
    { 5930, 5934, OV_GANTRY }, { 6140, 6144, OV_GANTRY }, { 6800, 6804, OV_GANTRY }, { 7000, 7004, OV_GANTRY },
};
static const WRoute routes[] = { { "short cut", ROUTE_RANGE_LOOP, 6772, 3330, 150.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 7342, KP_LAMP_DOUBLE, RS_BOTH, 36, 0.9f, 0, 0, 0, 10.0f, 10.0f, 0, 0),

    /* ---- Merge ramp 0..420: slip-road walls, a warehouse yard right, flats left, cones at the merge */
    RULE(10, 420, KP_TERRACE, RS_LEFT, 26, 12.0f, 0, 0.5f, 0.05f, 5, 8, 1, 0),
    RULE(10, 420, KP_WAREHOUSE, RS_RIGHT, 70, 14.0f, 3, 1.0f, 0.0f, 8, 12, -1, 0),
    RULE(10, 420, KP_FENCE, RS_BOTH, 32, 1.4f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(10, 420, KP_CONES, RS_RIGHT, 22, 0.6f, 2, 0.2f, 0.1f, 0, 0, 0, 0),
    RULE(10, 420, KP_HOARDING, RS_RIGHT, 80, 2.5f, 4, 0, 0.2f, 3.6f, 3.6f, -1, 0),
    RULE(10, 420, KP_TOWER, RS_LEFT, 120, 40.0f, 3, 3.0f, 0.0f, 20, 34, -1, 0),
    RULE(10, 420, KP_BUSH, RS_BOTH, 14, 3.0f, 2, 1.0f, 0.2f, 1.0f, 1.3f, 0, 0),

    /* ---- Ring road 420..960: noise fences, tall housing blocks, trees on the verge, hoardings */
    RULE(420, 960, KP_TERRACE, RS_BOTH, 46, 14.0f, 0, 0.6f, 0.0f, 5, 8, 1, 0),
    RULE(420, 960, KP_TOWER, RS_BOTH, 100, 36.0f, 3, 3.0f, 0.0f, 16, 30, -1, 0),
    RULE(420, 960, KP_FENCE, RS_BOTH, 32, 1.4f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(420, 960, KP_BROAD, RS_BOTH, 28, 5.0f, 2, 1.5f, 0.15f, 1.0f, 1.4f, -1, 0),
    RULE(420, 960, KP_HOARDING, RS_BOTH, 120, 3.0f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(420, 960, KP_LIGHTTOWER, RS_BOTH, 150, 3.5f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(420, 960, KP_PYLON, RS_RIGHT, 210, 24.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Under three decks 960..1130: columns, ramp decks overhead, the lower road lit only by lamps */
//    RULE(930, 1070, KP_COLUMN, RS_BOTH, 36, 6.0f, 0, 0, 0.0f, 0, 0, 0, 0),
//    RULE(950, 1140, KP_INTERCHANGE, RS_BOTH, 100, 10.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(950, 1140, KP_CONES, RS_RIGHT, 30, 0.6f, 3, 0.2f, 0.2f, 0, 0, 0, 0),

    /* ---- Gantry forest 1140..1650: ramp decks on both sides climbing with the road, towers and pylons behind */
//    RULE(1140, 1650, KP_INTERCHANGE, RS_BOTH, 255, 12.0f, 3, 0, 0.0f, 0, 0, 0, 0),
    RULE(1140, 1650, KP_TOWER, RS_BOTH, 135, 34.0f, 3, 3.0f, 0.0f, 18, 36, -1, 0),
//    RULE(1140, 1650, KP_PYLON, RS_BOTH, 285, 20.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(1140, 1650, KP_HOARDING, RS_BOTH, 135, 3.0f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(1140, 1650, KP_CONES, RS_RIGHT, 105, 0.6f, 6, 0.2f, 0.3f, 0, 0, 0, 0),

    /* ---- Top deck 1650..1900: the city below the viaduct, light towers on the deck */
    RULE(1650, 1900, KP_LIGHTTOWER, RS_BOTH, 120, 1.0f, 4, 0, 0.0f, 24, 30, 0, RF_DECK),
    RULE(1650, 1900, KP_FLAGS, RS_BOTH, 60, 0.2f, 0, 0, 0.0f, 2.5f, 3, -1, RF_DECK),

    /* ---- Descent and service station 1900..2300 */
    RULE(1900, 1980, KP_TOWER, RS_BOTH, 66, 14.0f, 3, 2.0f, 0.0f, 10, 22, -1, 0),
    RULE(1980, 2250, KP_PETROL, RS_RIGHT, 70, 10.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(1980, 2250, KP_PARKED, RS_RIGHT, 12, 6.0f, 2, 1.0f, 0.1f, 0, 0, 0, 0),
    RULE(1980, 2250, KP_TERRACE, RS_LEFT, 42, 12.0f, 0, 0.6f, 0.0f, 5, 8, 1, 0),
    RULE(1980, 2250, KP_LIGHTTOWER, RS_RIGHT, 60, 6.0f, 3, 0, 0.0f, 22, 26, 0, 0),
    RULE(1980, 2250, KP_BUSH, RS_RIGHT, 14, 18.0f, 2, 1.0f, 0.2f, 1.0f, 1.3f, 0, 0),
    RULE(2250, 2320, KP_WAREHOUSE, RS_BOTH, 50, 18.0f, 3, 2.0f, 0.0f, 8, 12, -1, 0),

    /* ---- The loop 2300..3300: ramp decks, car decks and a warehouse belt round the 270 degree swing */
    RULE(2320, 3300, KP_INTERCHANGE, RS_BOTH, 110, 10.0f, 3, 0, 0.0f, 0, 0, 0, 0),
    RULE(2320, 3300, KP_PARKDECK, RS_LEFT, 170, 36.0f, 6, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(2320, 3300, KP_WAREHOUSE, RS_LEFT, 96, 18.0f, 3, 2.0f, 0.0f, 8, 12, -1, 0),
    RULE(2320, 3300, KP_TOWER, RS_LEFT, 110, 58.0f, 3, 3.0f, 0.0f, 20, 40, -1, 0),
    RULE(2320, 3300, KP_LIGHTTOWER, RS_BOTH, 130, 3.5f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(2320, 3300, KP_HOARDING, RS_BOTH, 110, 3.0f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(2320, 3300, KP_CHIMNEY, RS_LEFT, 280, 80.0f, 12, 6.0f, 0.0f, 0, 0, 0, 0),
    RULE(2320, 3300, KP_BROAD, RS_BOTH, 34, 6.0f, 2, 2.0f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(2320, 3300, KP_TOWER, RS_BOTH, 58, 16.0f, 3, 2.0f, 0.0f, 10, 24, -1, 0),
    RULE(2320, 3300, KP_TERRACE, RS_RIGHT, 40, 14.0f, 0, 0.6f, 0.0f, 5, 8, 1, 0),
    RULE(2320, 3300, KP_INTERCHANGE, RS_BOTH, 130, 22.0f, 3, 0, 0.0f, 14, 14, 0, 0),
    RULE(2320, 3300, KP_SHOPROW, RS_BOTH, 90, 12.0f, 3, 2.0f, 0.3f, 2, 3, -1, 0),
    RULE(2320, 3300, KP_CONES, RS_RIGHT, 70, 0.6f, 6, 0.2f, 0.3f, 0, 0, 0, 0),

    /* ---- Under the second deck 3300..3700 and the stack climb */
//    RULE(3400, 3550, KP_COLUMN, RS_BOTH, 36, 6.0f, 0, 0, 0.0f, 0, 0, 0, 0),
//    RULE(3380, 3640, KP_INTERCHANGE, RS_BOTH, 100, 10.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(3300, 3700, KP_TOWER, RS_BOTH, 180, 36.0f, 3, 3.0f, 0.0f, 18, 34, -1, 0),
    RULE(3700, 4100, KP_INTERCHANGE, RS_BOTH, 150, 12.0f, 3, 0, 0.0f, 0, 0, 0, 0),
    RULE(3700, 4100, KP_TOWER, RS_BOTH, 90, 32.0f, 3, 3.0f, 0.0f, 18, 38, -1, 0),
    RULE(3700, 4100, KP_HOARDING, RS_BOTH, 90, 3.0f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(3700, 4100, KP_PYLON, RS_BOTH, 200, 20.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(3300, 4100, KP_CONES, RS_RIGHT, 80, 0.6f, 6, 0.2f, 0.3f, 0, 0, 0, 0),

    /* ---- Third top deck 4100..4400 */
    RULE(4100, 4420, KP_LIGHTTOWER, RS_BOTH, 120, 1.0f, 4, 0, 0.0f, 24, 30, 0, RF_DECK),
    RULE(4100, 4420, KP_FLAGS, RS_BOTH, 60, 0.2f, 0, 0, 0.0f, 2.5f, 3, -1, RF_DECK),

    /* ---- Descent 4400..4880: towers and car decks, then the tunnel mouth */
    RULE(4420, 4880, KP_TOWER, RS_BOTH, 50, 24.0f, 3, 3.0f, 0.0f, 14, 30, -1, 0),
    RULE(4420, 4880, KP_PARKDECK, RS_LEFT, 150, 28.0f, 6, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(4420, 4880, KP_BROAD, RS_BOTH, 20, 5.0f, 2, 2.0f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(4420, 4880, KP_HOARDING, RS_BOTH, 110, 3.0f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),

    /* ---- After the noise tunnel 5450..5700: housing blocks very close, a toll gantry */
    RULE(5450, 5700, KP_TERRACE, RS_LEFT, 40, 12.0f, 0, 0.5f, 0.0f, 5, 8, 1, 0),
    RULE(5450, 5700, KP_TOWER, RS_BOTH, 200, 30.0f, 3, 3.0f, 0.0f, 16, 30, -1, 0),
    RULE(5450, 5700, KP_TOLL, RS_RIGHT, 300, 7.0f, 0, 0, 0.0f, 0, 0, -1, 0),

    /* ---- Under the deck at 5754, ring road south 5700..6350: container yards, warehouses, hoardings */
//    RULE(5690, 5830, KP_COLUMN, RS_BOTH, 36, 6.0f, 0, 0, 0.0f, 0, 0, 0, 0),
//    RULE(5700, 5850, KP_INTERCHANGE, RS_BOTH, 100, 10.0f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(5850, 6340, KP_CONTAINERS, RS_BOTH, 60, 14.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(5850, 6340, KP_WAREHOUSE, RS_BOTH, 190, 26.0f, 3, 2.0f, 0.0f, 8, 12, -1, 0),
    RULE(5850, 6340, KP_CRANE, RS_RIGHT, 260, 30.0f, 12, 6.0f, 0.0f, 24, 30, 0, 0),
    RULE(5850, 6340, KP_HOARDING, RS_BOTH, 100, 3.0f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(5700, 6340, KP_LIGHTTOWER, RS_BOTH, 130, 3.5f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(5700, 6340, KP_PYLON, RS_LEFT, 220, 24.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Last top deck 6350..6700 */
    RULE(6350, 6720, KP_LIGHTTOWER, RS_BOTH, 120, 1.0f, 4, 0, 0.0f, 24, 30, 0, RF_DECK),
    RULE(6350, 6720, KP_FLAGS, RS_BOTH, 60, 0.2f, 0, 0, 0.0f, 2.5f, 3, -1, RF_DECK),

    /* ---- The run home 6720..7342: toll plaza, housing, towers, a petrol forecourt */
    RULE(6720, 7342, KP_TERRACE, RS_BOTH, 26, 12.0f, 0, 0.5f, 0.0f, 5, 8, 1, 0),
    RULE(6720, 7342, KP_TOWER, RS_BOTH, 56, 30.0f, 3, 3.0f, 0.0f, 16, 32, -1, 0),
    RULE(6720, 7342, KP_BROAD, RS_BOTH, 22, 6.0f, 2, 2.0f, 0.2f, 1.0f, 1.4f, -1, 0),
    RULE(6720, 7342, KP_HOARDING, RS_BOTH, 90, 3.0f, 4, 0, 0.3f, 3.6f, 3.6f, -1, 0),
    RULE(7060, 7140, KP_TOLL, RS_RIGHT, 80, 7.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(6720, 7342, KP_PARKDECK, RS_LEFT, 170, 36.0f, 6, 2.0f, 0.0f, 0, 0, 0, 0),
    /* round 3: the elevated and link stretches the kit audit found bare: towers and blocks rising beside the deck, hoardings, light towers, pylons */
    RULE(950, 1200, KP_TOWER, RS_BOTH, 75, 26.0f, 3, 3.0f, 0.0f, 18, 36, -1, 0),
    RULE(950, 1200, KP_TERRACE, RS_BOTH, 40, 16.0f, 0, 0.6f, 0.0f, 5, 8, 1, 0),
    RULE(950, 1200, KP_HOARDING, RS_BOTH, 100, 3.0f, 4, 0, 0.0f, 3.6f, 3.6f, -1, 0),
    RULE(1625, 1925, KP_TOWER, RS_BOTH, 80, 30.0f, 3, 3.0f, 0.0f, 20, 40, -1, 0),
    RULE(1625, 1925, KP_HOARDING, RS_BOTH, 90, 2.0f, 4, 0, 0.0f, 3.6f, 3.6f, -1, RF_DECK),
    RULE(1625, 1925, KP_PYLON, RS_BOTH, 110, 14.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(3300, 3725, KP_TOWER, RS_BOTH, 85, 26.0f, 3, 3.0f, 0.0f, 20, 40, -1, 0),
    RULE(3300, 3725, KP_TERRACE, RS_BOTH, 44, 16.0f, 0, 0.6f, 0.0f, 5, 8, 1, 0),
    RULE(3300, 3725, KP_HOARDING, RS_BOTH, 100, 3.0f, 4, 0, 0.0f, 3.6f, 3.6f, -1, 0),
    RULE(3300, 3725, KP_LIGHTTOWER, RS_BOTH, 140, 3.5f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(4025, 4425, KP_TOWER, RS_BOTH, 80, 30.0f, 3, 3.0f, 0.0f, 20, 40, -1, 0),
    RULE(4025, 4425, KP_HOARDING, RS_BOTH, 90, 2.0f, 4, 0, 0.0f, 3.6f, 3.6f, -1, RF_DECK),
    RULE(4025, 4425, KP_PYLON, RS_BOTH, 110, 14.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),
    RULE(5675, 5875, KP_TOWER, RS_BOTH, 70, 26.0f, 3, 3.0f, 0.0f, 18, 36, -1, 0),
    RULE(5675, 5875, KP_TERRACE, RS_BOTH, 40, 16.0f, 0, 0.6f, 0.0f, 5, 8, 1, 0),
    RULE(5675, 5875, KP_HOARDING, RS_BOTH, 90, 3.0f, 4, 0, 0.0f, 3.6f, 3.6f, -1, 0),
    RULE(6350, 6725, KP_TOWER, RS_BOTH, 80, 30.0f, 3, 3.0f, 0.0f, 20, 40, -1, 0),
    RULE(6350, 6725, KP_HOARDING, RS_BOTH, 90, 2.0f, 4, 0, 0.0f, 3.6f, 3.6f, -1, RF_DECK),
    RULE(6350, 6725, KP_PYLON, RS_BOTH, 110, 14.0f, 6, 3.0f, 0.0f, 0, 0, 0, 0),
};

/* the red mast: a tall lattice mast with warning lights beside the loop, seen from the whole interchange */
static const WLandmark landmarks[] = {
    { KP_MAST, 2800.0f, -230.0f, 1.0f, 0.0f, 150.0f, 0, 0 },
    { KP_TOWER, 2900.0f, -300.0f, 1.0f, 20.0f, 60.0f, 0, 0 },
    /* the stack itself: four crossing decks on piers, seen from the approach roads and the whole lap */
    { KPL_STACK, 2450.0f, 230.0f, 1.45f, 0.0f, 0.0f, 0.0f, 0 },
};

const WLoc LOC_stack_interchange = {
    .id = "stack-interchange", .name = "Stack Interchange", .region = BR_REGION_CITY, .built = 1,
    .track = {
        .id = "stack-interchange", .region = BR_REGION_CITY, .theme = 2, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof kn / sizeof kn[0]), .kn = kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_CITY, .side_r = BR_SIDE_CITY, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = NULL, .njn = 0, .xg = xg, .nxg = 3,
        .routes = routes, .nroutes = 1, .kit = kit, .nkit = (int)(sizeof kit / sizeof kit[0]),
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.2f, .bank_max = 0.05f, .traffic_per_10s = 5.0f, .lap_estimate = 125.0f,
    },
    .theme = {
        .sky_zen = { 0x08, 0x0A, 0x16, 255 }, .sky_mid = { 0x2A, 0x20, 0x2C, 255 }, .sky_hor = { 0xA8, 0x5A, 0x28, 255 },
        .fog = { 0x3A, 0x26, 0x20, 255 }, .fog0 = 60, .fog1 = 330,
        .key_dir = { 0.45f, 0.55f, -0.70f }, .key = { 0x90, 0x80, 0x78, 255 }, .amb_up = { 0x60, 0x58, 0x70, 255 }, .amb_dn = { 0x3A, 0x2C, 0x30, 255 },
        .tun_key = { 0x80, 0x78, 0x70, 255 }, .tun_up = { 0xC8, 0xD4, 0xE8, 255 }, .tun_dn = { 0x80, 0x88, 0x98, 255 }, .tun_fog = { 0x18, 0x1A, 0x24, 255 },
        .base = 0.50f, .base_tint = { 0xFF, 0xD0, 0xA0, 255 }, .lamp_col = { 0xFF, 0xA8, 0x40, 255 }, .lamp_mode = 1, .lamp_sp = 28,
        .stars = 0, .orb_dir = { 0.45f, 0.55f, -0.70f }, .orb_col = { 0xF0, 0xD8, 0xC0, 255 }, .orb_glow = { 0xA0, 0x70, 0x50, 255 }, .orb_size = 0,
        .backdrop = 1, .ridge_tint = { 0x5A, 0x44, 0x48, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 150,
        .wet = 1.0f, .weather = WW_RAIN, .weather_amt = 0.85f,
        .tun_pitch = 9.0f, .tun_amp = 0.5f, .tun_wall = { 220, 230, 245, 255 },
        .haze = { 0x6A, 0x40, 0x28, 255 },
    },
    .pal = {
        .wall = { 0x8A8C94, 0x6E7078, 0x7A6E62, 0x9AA0A8 }, .roof = { 0x4A4A56, 0x5C6068 }, .trim = 0xD8DCE4,
        .glass = { 0x3A6A8A, 0x182A44 }, .lit = { 0xFFC860, 0xFFF0C8 },
        .neon = { 0x30D868, 0xFF4030, 0xFFE0A0, 0x40B8FF }, .awning = { 0x1E7A4A, 0xC83A2A, 0x30343E, 0xE8A020 },
        .paint = { 0x4A7A5A, 0xC03A32, 0x30343E, 0xE8E4D8 }, .leaf = { 0x143C2A, 0x1F5A3C, 0x3C8A56 },
        .bark = 0x4A3A2E, .rock = 0x6A6C72, .sand = 0x8A8478, .water0 = 0x0C2040, .water1 = 0x24587A, .accent = 0x28C060,
        .lit_frac = 0.60f, .dusk = 0.95f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = (int)(sizeof landmarks / sizeof landmarks[0]),
    .paint = iron_paint_stack,
    .link_out = { 5460, 6300 }, .link_in = { 0, 1000 },
    .landmark_name = "the red mast",
};
