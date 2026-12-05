/* loc_redrock_canyon.c - REDROCK CANYON, Frost and Wild.  Midday glare over red sandstone: a canyon mouth with 50 m walls, a ghost town in a run of
 * S bends, a dam crest with the reservoir on the right, a long canyon straight with a natural arch, a wash bridge, a narrow slot canyon lobe with a
 * short rock tunnel and light shafts, a dry ford, a long mesa climb into a hairpin stack, an abandoned mine on the ridge and the run back to the mouth.
 *
 * SHAPE: a figure-eight of 9,287 m.  The canyon straight (s = 1,284 to 2,226) crosses over the mesa run at s = 4,431; the SLOT CANYON route is the lobe
 * between the two halves of that crossing (range loop, s = 2,061 to 4,211).
 *
 *   s       set piece
 *   0       Canyon Mouth: 2 + 2 road between 50 m walls, hoodoos, saguaro, start line
 *   361     Ghost Town: 1 + 1 main street through S bends, false fronts, water tower, tumbleweed
 *   891     Dam Crest: 2 + 2 on a concrete wall, the reservoir right, a 60 m drop left
 *   1284    Canyon Straight: 940 m between ledged walls, the natural arch at 1,390, wash bridge 1,780 to 1,950 (over the mesa run)
 *   2226    Slot Canyon: 1 + 1 between close walls, light shafts, a rock tunnel 2,330 to 2,480, three left-hand bends
 *   4137    Mesa Run: back under the wash bridge at 4,431, sparse desert, hoodoo fields
 *   5400    Dry Ford: the road dips into a sandy wash (s = 5,575 is the bottom)
 *   6517    Mesa Switchbacks: the long climb and the hairpin stack with the canyon in view (7,030 to 7,846)
 *   8146    Mine Ridge: rusted headframe, rail trucks, ruined fronts
 *   8582    Run to the Mouth: the walls close in again */
#include "loc.h"
#include "kit_frost.h"

static const TCmd path[] = {
    T_STRAIGHT(282.5f), T_ARC(180.0f, 25.00f), T_STRAIGHT(120.0f), T_ARC(120.0f, -55.00f), T_STRAIGHT(80.0f), T_ARC(120.0f, 55.00f),
    T_STRAIGHT(100.0f), T_ARC(300.0f, 75.00f), T_STRAIGHT(941.9f), T_ARC(260.0f, -90.00f), T_STRAIGHT(300.0f), T_ARC(260.0f, -90.00f),
    T_STRAIGHT(120.0f), T_ARC(260.0f, -90.00f), T_STRAIGHT(250.0f), T_ARC(300.0f, -3.00f), T_STRAIGHT(1015.6f), T_ARC(700.0f, 10.00f),
    T_STRAIGHT(300.0f), T_ARC(500.0f, -15.00f), T_STRAIGHT(200.0f), T_ARC(800.0f, 8.00f), T_STRAIGHT(100.0f), T_STRAIGHT(400.0f),
    T_ARC(260.0f, 80.00f), T_STRAIGHT(150.0f), T_ARC(90.0f, 180.00f), T_STRAIGHT(250.0f), T_ARC(90.0f, -180.00f), T_STRAIGHT(300.0f),
    T_ARC(250.0f, 100.00f), T_STRAIGHT(400.0f), T_ARC(500.0f, -10.00f), T_STRAIGHT(217.5f),
    T_END
};

static const WKnot r_kn[] = {
    { 0, 20.0f, 0.0000f }, { 400, 20.0f, 0.0057f }, { 700, 24.0f, 0.0285f }, { 891, 34.0f, 0.0274f },
    { 1284, 40.0f, 0.0099f }, { 1500, 40.0f, 0.0017f }, { 1861, 41.0f, -0.0028f }, { 2226, 38.0f, -0.0142f },
    { 2634, 30.0f, -0.0108f }, { 3342, 26.0f, -0.0049f }, { 3871, 24.0f, -0.0025f }, { 4137, 24.0f, 0.0036f },
    { 4431, 26.0f, 0.0000f }, { 5152, 24.0f, -0.0105f }, { 5575, 14.0f, -0.0053f }, { 5900, 20.0f, 0.0148f },
    { 6117, 22.0f, 0.0162f }, { 6517, 30.0f, 0.0236f }, { 6880, 40.0f, 0.0273f }, { 7030, 44.0f, 0.0277f },
    { 7313, 52.0f, 0.0225f }, { 7563, 56.0f, 0.0188f }, { 7846, 62.0f, 0.0172f }, { 8146, 66.0f, -0.0082f },
    { 8582, 52.0f, -0.0300f }, { 8982, 36.0f, -0.0400f }, { 9287.5f, 20.0f, 0.0f },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 1780, 1950 }, { BR_TF_VIADUCT, 1780, 1950 }, { BR_TF_TUNNEL, 2330, 2480 },
};
static const WSide sd[] = {
    { 0, 361, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },        /* the canyon mouth */
    { 361, 891, BR_SIDE_FLAT, BR_SIDE_FLAT },            /* the ghost town */
    { 891, 1284, BR_SIDE_DAMFACE, BR_SIDE_WATER },       /* the dam: drop on the left, reservoir on the right */
    { 1284, 1700, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },    /* canyon straight */
    { 1700, 2060, BR_SIDE_DROP, BR_SIDE_DROP },          /* the wash under the bridge */
    { 2060, 4137, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT },    /* the slot canyon lobe */
    { 4330, 4540, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* under the wash bridge */
    { 4540, 5150, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* desert junction: motel, diner, gas station, the rail trestle */
    { 5400, 5760, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* the dry ford */
    { 7030, 7890, BR_SIDE_FLAT, BR_SIDE_FLAT },          /* the hairpin stack */
    { 8800, 9287.5f, BR_SIDE_ROCKCUT, BR_SIDE_ROCKCUT }, /* back into the mouth */
};
static const WProfile prof[] = {
    /* 0 canyon road: 2 + 2 between rock faces */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_CLIFF, EDGE_CLIFF, 0, 0, 0, 0, 0 },
    /* 1 slot canyon: 1 + 1, walls close on both sides */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_CLIFF, EDGE_CLIFF, 0, 0, 0, 0, 0 },
    /* 2 ghost-town street: 1 + 1 with dusty verges */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_OPEN, EDGE_OPEN, 3.0f, 3.0f, 0, 0, 0 },
    /* 3 wash bridge: 2 + 2 */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 4 dam crest: 2 + 2, concrete parapets */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 5 dry ford: 2 + 2, sand on both sides */
    { 2, 2, 3.7f, 0, MED_DASH, EDGE_OPEN, EDGE_OPEN, 2.5f, 2.5f, 0, 0, 0 },
    /* 6 mesa switchbacks: 1 + 1, beam rails */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 7 rock tunnel: 1 + 1 */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 361, 2, 50 }, { 891, 4, 40 }, { 1284, 0, 60 }, { 1700, 3, 30 }, { 2060, 0, 40 }, { 2226, 1, 60 }, { 2320, 7, 15 },
    { 2490, 1, 20 }, { 4137, 0, 60 }, { 5400, 5, 40 }, { 5760, 0, 40 }, { 6880, 6, 60 }, { 7890, 0, 60 },
};
static const WXing xr[] = { { 1861, 4431 } };
static const WOver ov[] = { { 60, 64, OV_GANTRY }, { 9220, 9224, OV_GANTRY } };
static const WRoute routes[] = { { "slot canyon", ROUTE_RANGE_LOOP, 2061, 4211, 150.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    /* ---- Canyon Mouth 0..361 and the run back 8800..9287: ledged walls, hoodoos, saguaro */
    RULE(8, 361, KPX_MASS, RS_BOTH, 40, 12.0f, 0, 0, 0, 34.0f, 50.0f, -1, 0),
    RULE(8, 361, KP_CANYONWALL, RS_BOTH, 80, 8.0f, 2, 0, 0.1f, 0, 0, 0, 0),
    RULE(8, 361, KPX_HOODOO, RS_RIGHT, 120, 24.0f, 8, 6.0f, 0.1f, 0.9f, 1.3f, -1, RF_ANYSIDE),
    RULE(8, 361, KPX_SAGUARO, RS_BOTH, 46, 5.0f, 5, 1.5f, 0.2f, 0.9f, 1.3f, -1, 0),
    RULE(8, 361, KPX_SCRUB, RS_BOTH, 28, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),
    RULE(8800, 9280, KPX_MASS, RS_BOTH, 40, 12.0f, 0, 0, 0, 34.0f, 50.0f, -1, 0),
    RULE(8800, 9280, KP_CANYONWALL, RS_BOTH, 80, 8.0f, 2, 0, 0.1f, 0, 0, 0, 0),
    RULE(8800, 9280, KPX_SAGUARO, RS_BOTH, 46, 5.0f, 5, 1.5f, 0.2f, 0.9f, 1.3f, -1, 0),
    RULE(8800, 9280, KPX_SCRUB, RS_BOTH, 28, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, 0),

    /* ---- Ghost Town 361..891: false fronts, a water tower, dead trees */
    RULE(380, 880, KPX_WESTFRONT, RS_LEFT, 26, 7.0f, 3, 0.5f, 0.12f, 1.0f, 1.1f, -1, 0),
    RULE(380, 880, KPX_WESTFRONT, RS_RIGHT, 30, 8.0f, 3, 0.5f, 0.15f, 1.0f, 1.1f, -1, 0),
    RULE(440, 700, KP_WATERTOWER, RS_LEFT, 200, 24.0f, 0, 0, 0, 0, 0, 0, 0),
    RULE(380, 880, KP_DEAD, RS_BOTH, 36, 14.0f, 6, 3.0f, 0.2f, 0, 0, 0, 0),
    RULE(380, 880, KP_FENCE, RS_BOTH, 40, 16.0f, 6, 0, 0.2f, 10, 10, 0, 0),
    RULE(380, 880, KPX_SCRUB, RS_BOTH, 28, 5.0f, 4, 1.5f, 0.1f, 0.9f, 1.4f, -1, 0),
    RULE(380, 880, KPX_MASS, RS_BOTH, 60, 40.0f, 0, 0, 0, 26.0f, 38.0f, -1, RF_ANYSIDE),

    /* ---- Dam Crest 891..1284: the dam face on the left, a spillway, the reservoir right */
    RULE(900, 1280, KP_DAMWALL, RS_LEFT, 120, 16.0f, 0, 0, 0, 0, 0, 0, 0),
    RULE(900, 1280, KP_LIGHTTOWER, RS_LEFT, 90, 0.8f, 0, 0, 0, 18, 18, 0, RF_DECK),
    RULE(900, 1280, KPX_MASS, RS_RIGHT, 40, 30.0f, 0, 0, 0, 30.0f, 44.0f, -1, RF_ANYSIDE),
    RULE(900, 1280, KP_BOAT, RS_RIGHT, 80, 36.0f, 8, 8.0f, 0.3f, 1.2f, 1.8f, -1, RF_WATER | RF_ANYSIDE),

    /* ---- Canyon Straight 1284..2226 (the wash under 1780..1950 has no scenery) */
    RULE(1284, 1800, KPX_MASS, RS_BOTH, 40, 12.0f, 0, 0, 0, 36.0f, 52.0f, -1, 0),
    RULE(1284, 1800, KP_CANYONWALL, RS_BOTH, 80, 8.0f, 2, 0, 0.1f, 0, 0, 0, 0),
    RULE(1284, 1800, KPX_HOODOO, RS_BOTH, 150, 26.0f, 10, 6.0f, 0.1f, 0.9f, 1.4f, -1, RF_ANYSIDE),
    RULE(1284, 1800, KPX_JUNIPER, RS_BOTH, 54, 9.0f, 5, 2.0f, 0.2f, 0.55f, 0.9f, -1, 0),
    RULE(1284, 1800, KPX_SAGUARO, RS_BOTH, 54, 6.0f, 5, 1.5f, 0.25f, 0.9f, 1.4f, -1, 0),
    RULE(1284, 1800, KPX_SCRUB, RS_BOTH, 28, 4.5f, 3, 1.0f, 0.15f, 0.9f, 1.4f, -1, 0),
    RULE(1388, 1391, KPX_ARCHROCK, RS_RIGHT, 3, 0, 0, 0, 0, 22.0f, 0, 0, RF_ROAD),
    RULE(1700, 1975, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, RF_DECK),
    RULE(1780, 1950, KP_FLAGS, RS_BOTH, 26, 0, 0, 0, 0.2f, 6, 6, -1, RF_DECK),
    RULE(1700, 1780, KP_ROCK, RS_BOTH, 24, 3.0f, 4, 1.0f, 0.2f, 1.2f, 2.0f, 0, 0),
    RULE(1950, 1975, KP_ROCK, RS_BOTH, 24, 3.0f, 4, 1.0f, 0.2f, 1.2f, 2.0f, 0, 0),
    RULE(1700, 1975, KPX_HOODOO, RS_BOTH, 50, 20.0f, 8, 3.0f, 0.1f, 2.2f, 2.8f, -1, RF_ANYSIDE),
    RULE(1700, 1975, KP_ROCK, RS_BOTH, 48, 12.0f, 6, 4.0f, 0.2f, 1.5f, 3.0f, 0, RF_ANYSIDE),
    RULE(1900, 2226, KPX_MASS, RS_BOTH, 40, 12.0f, 0, 0, 0, 36.0f, 52.0f, -1, 0),
    RULE(1900, 2226, KP_CANYONWALL, RS_BOTH, 80, 8.0f, 2, 0, 0.1f, 0, 0, 0, 0),
    RULE(1900, 2226, KPX_JUNIPER, RS_BOTH, 60, 9.0f, 5, 2.0f, 0.2f, 0.55f, 0.9f, -1, 0),
    RULE(1900, 2226, KPX_SCRUB, RS_BOTH, 28, 4.5f, 3, 1.0f, 0.15f, 0.9f, 1.4f, -1, 0),

    /* ---- Slot Canyon 2226..4137: tall close walls, light shafts, the rock tunnel */
    RULE(2226, 2330, KPX_MASS, RS_BOTH, 36, 12.0f, 0, 0, 0, 44.0f, 62.0f, -1, 0),
    RULE(2480, 4137, KPX_MASS, RS_BOTH, 36, 12.0f, 0, 0, 0, 44.0f, 62.0f, -1, 0),
    RULE(2226, 4137, KPX_LIGHTSHAFT, RS_BOTH, 80, 10.0f, 12, 3.0f, 0.25f, 0, 0, -1, RF_ANYSIDE),
    RULE(2480, 4137, KP_SCREE, RS_BOTH, 80, 5.0f, 5, 1.5f, 0.3f, 0, 0, 0, 0),
    RULE(2226, 4137, KPX_SCRUB, RS_BOTH, 28, 4.0f, 4, 1.0f, 0.3f, 0.8f, 1.2f, -1, 0),
    RULE(2226, 4137, KP_ROCK, RS_BOTH, 48, 2.0f, 5, 1.5f, 0.3f, 0.8f, 1.8f, 0, 0),
    RULE(2321, 2324, KP_PORTAL_ROCK, RS_RIGHT, 3, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),

    /* ---- Mesa Run 4137..5400: open desert, hoodoo fields, no scenery under the bridge (4330..4540) */
    RULE(4137, 4330, KPX_MASS, RS_BOTH, 40, 12.0f, 0, 0, 0, 30.0f, 44.0f, -1, 0),
    RULE(5150, 5400, KPX_MASS, RS_LEFT, 40, 12.0f, 0, 0, 0, 24.0f, 40.0f, -1, 0),
    RULE(4540, 5150, KPX_MASS, RS_BOTH, 60, 70.0f, 0, 0, 0, 24.0f, 36.0f, -1, RF_ANYSIDE),
    RULE(4137, 5400, KPX_HOODOO, RS_BOTH, 120, 24.0f, 10, 6.0f, 0.1f, 0.9f, 1.5f, -1, RF_ANYSIDE),
    RULE(4137, 5400, KPX_SAGUARO, RS_BOTH, 46, 6.0f, 5, 1.5f, 0.2f, 0.9f, 1.4f, -1, 0),
    RULE(4137, 5400, KPX_SCRUB, RS_BOTH, 28, 4.5f, 3, 1.0f, 0.1f, 0.9f, 1.4f, -1, 0),
    RULE(4137, 5400, KP_CACTUS, RS_BOTH, 70, 12.0f, 6, 3.0f, 0.2f, 0, 0, 0, 0),

    /* ---- Desert Junction 4560..5100: a motel, a diner, a gas station, a barn, a water tower and a rail trestle with a train over the road */
    RULE(4560, 5100, KP_HOTEL, RS_LEFT, 90, 17.0f, 0, 0, 0.1f, 2, 2, 1, 0),
    RULE(4560, 5100, KP_PETROL, RS_RIGHT, 150, 10.0f, 0, 0, 0, 0, 0, -1, 0),
    RULE(4600, 5100, KP_KIOSK, RS_RIGHT, 100, 8.0f, 4, 0, 0.1f, 0, 0, -1, 0),
    RULE(4560, 5100, KP_BARN, RS_LEFT, 170, 40.0f, 0, 0, 0.2f, 0, 0, 0, 0),
    RULE(4560, 5100, KP_WATERTOWER, RS_RIGHT, 260, 30.0f, 0, 0, 0, 0, 0, 0, 0),
    RULE(4560, 5100, KP_CONES, RS_BOTH, 60, 3.0f, 6, 1.0f, 0.5f, 0, 0, 0, 0),
    RULE(4960, 4999, KP_RAILBRIDGE, RS_MEDIAN, 70, 6.0f, 0, 0, 0, 0, 0, -1, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),
    RULE(4960, 4999, KP_TRAIN, RS_MEDIAN, 70, 6.0f, 0, 0, 0, 0, 0, -1, RF_ROAD | RF_INTUNNEL | RF_ANYSIDE),

    /* ---- Dry Ford 5400..5760 and the climb 5760..6517 */
    RULE(5400, 5760, KP_SCREE, RS_BOTH, 60, 6.0f, 5, 1.5f, 0.2f, 0, 0, 0, 0),
    RULE(5400, 5760, KPX_SCRUB, RS_BOTH, 28, 5.0f, 3, 1.0f, 0.1f, 0.9f, 1.4f, -1, 0),
    RULE(5400, 5760, KP_DEAD, RS_BOTH, 50, 10.0f, 6, 2.0f, 0.2f, 0, 0, 0, 0),
    RULE(5400, 5760, KPX_HOODOO, RS_BOTH, 150, 30.0f, 10, 6.0f, 0.2f, 0.9f, 1.3f, -1, RF_ANYSIDE),
    RULE(5760, 6517, KPX_MASS, RS_LEFT, 40, 12.0f, 0, 0, 0, 24.0f, 40.0f, -1, 0),
    RULE(5760, 6517, KPX_JUNIPER, RS_BOTH, 46, 8.0f, 5, 2.0f, 0.2f, 0.55f, 0.9f, -1, 0),
    RULE(5760, 6517, KPX_SAGUARO, RS_RIGHT, 54, 6.0f, 5, 1.5f, 0.2f, 0.9f, 1.4f, -1, 0),
    RULE(5760, 6517, KPX_SCRUB, RS_BOTH, 28, 4.5f, 3, 1.0f, 0.1f, 0.9f, 1.4f, -1, 0),
    RULE(5760, 6517, KPX_HOODOO, RS_RIGHT, 130, 26.0f, 8, 6.0f, 0.1f, 0.9f, 1.4f, -1, RF_ANYSIDE),

    /* ---- Mesa Switchbacks 6517..8146 */
    RULE(6517, 7030, KPX_MASS, RS_LEFT, 40, 12.0f, 0, 0, 0, 30.0f, 44.0f, -1, 0),
    RULE(6517, 8146, KPX_JUNIPER, RS_BOTH, 46, 6.0f, 5, 2.0f, 0.2f, 0.55f, 0.9f, -1, 0),
    RULE(6517, 8146, KPX_SCRUB, RS_BOTH, 28, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.4f, -1, 0),
    RULE(6517, 8146, KP_ROCK, RS_BOTH, 48, 2.0f, 5, 1.5f, 0.2f, 0.8f, 1.8f, 0, 0),
    RULE(7030, 7890, KP_FENCE, RS_BOTH, 34, 1.2f, 0, 0, 0.1f, 16, 16, 0, 0),
    RULE(7030, 7890, KPX_HOODOO, RS_BOTH, 150, 14.0f, 8, 4.0f, 0.2f, 0.7f, 1.0f, -1, 0),
    RULE(7030, 7890, KP_SCREE, RS_BOTH, 80, 9.0f, 5, 2.0f, 0.2f, 0, 0, 0, 0),

    /* ---- Mine Ridge 7890..8800 */
    RULE(7890, 8800, KPX_MASS, RS_BOTH, 40, 12.0f, 0, 0, 0, 26.0f, 42.0f, -1, 0),
    RULE(8150, 8580, KPX_HEADFRAME, RS_RIGHT, 150, 20.0f, 0, 0, 0, 0, 0, 0, 0),
    RULE(8150, 8580, KPX_WESTFRONT, RS_LEFT, 60, 12.0f, 4, 1.0f, 0.3f, 0.9f, 1.0f, -1, 0),
    RULE(7890, 8800, KPX_JUNIPER, RS_BOTH, 54, 8.0f, 5, 2.0f, 0.2f, 0.55f, 0.9f, -1, 0),
    RULE(7890, 8800, KPX_SCRUB, RS_BOTH, 28, 4.5f, 3, 1.0f, 0.1f, 0.9f, 1.4f, -1, 0),
    RULE(7890, 8800, KPX_SAGUARO, RS_BOTH, 60, 7.0f, 5, 1.5f, 0.2f, 0.9f, 1.4f, -1, 0),
    RULE(7890, 8800, KPX_HOODOO, RS_RIGHT, 130, 26.0f, 8, 6.0f, 0.1f, 0.9f, 1.4f, -1, RF_ANYSIDE),
    /* ---- the slot canyon's connector (RF_CONN): canyon masses, hoodoos, saguaros and scrub */
    RULE(0, 360, KPX_MASS, RS_BOTH, 40, 12.0f, 0, 0, 0, 34.0f, 50.0f, -1, RF_CONN),
    RULE(0, 360, KP_CANYONWALL, RS_BOTH, 80, 8.0f, 2, 0, 0.1f, 0, 0, 0, RF_CONN),
    RULE(0, 360, KPX_HOODOO, RS_BOTH, 120, 24.0f, 8, 6.0f, 0.1f, 0.9f, 1.3f, -1, RF_CONN | RF_ANYSIDE),
    RULE(0, 360, KPX_SAGUARO, RS_BOTH, 46, 5.0f, 5, 1.5f, 0.2f, 0.9f, 1.3f, -1, RF_CONN),
    RULE(0, 360, KPX_SCRUB, RS_BOTH, 28, 4.0f, 3, 1.0f, 0.1f, 0.9f, 1.3f, -1, RF_CONN),
    RULE(0, 360, KP_ROCK, RS_BOTH, 34, 3.0f, 4, 1.0f, 0.2f, 1.0f, 2.0f, 0, RF_CONN),
};

static const WLandmark landmarks[] = {
    { KPX_PEAK, 5300.0f, 400.0f, 1.0f, 0.0f, 190.0f, -22.0f, 2 },
    { KPX_PEAK, 3000.0f, 800.0f, 1.0f, 0.0f, 150.0f, -22.0f, 2 },
    { KPX_PEAK, 4800.0f, -520.0f, 1.0f, 0.0f, 170.0f, -22.0f, 2 },
    { KPX_PEAK, 6200.0f, 560.0f, 1.0f, 0.0f, 210.0f, -22.0f, 2 },
    { KPX_PEAK, 8300.0f, -480.0f, 1.0f, 0.0f, 180.0f, -22.0f, 2 },
};

const WLoc LOC_redrock_canyon = {
    .id = "redrock-canyon", .name = "Redrock Canyon", .region = BR_REGION_MOUNTAIN, .built = 1,
    .track = {
        .id = "redrock-canyon", .region = BR_REGION_MOUNTAIN, .theme = 3, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof r_kn / sizeof r_kn[0]), .kn = r_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_HILL, .side_r = BR_SIDE_HILL, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .xg = xr, .nxg = 1,
        .routes = routes, .nroutes = 1,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.05f, .traffic_per_10s = 2.6f, .lap_estimate = 205.0f,
    },
    .theme = {
        .sky_zen = { 0x22, 0x62, 0xC0, 255 }, .sky_mid = { 0x66, 0xA2, 0xE2, 255 }, .sky_hor = { 0xF0, 0xE2, 0xC4, 255 },
        .fog = { 0xE8, 0xD2, 0xAE, 255 }, .fog0 = 150, .fog1 = 720,
        .key_dir = { 0.30f, 0.86f, -0.40f }, .key = { 0xFF, 0xF2, 0xD6, 255 }, .amb_up = { 0xA6, 0xC0, 0xEA, 255 }, .amb_dn = { 0xC0, 0x86, 0x58, 255 },
        .tun_key = { 0x70, 0x58, 0x48, 255 }, .tun_up = { 0xB0, 0x88, 0x6C, 255 }, .tun_dn = { 0x80, 0x5C, 0x48, 255 }, .tun_fog = { 0x40, 0x2C, 0x20, 255 },
        .base = 0.92f, .base_tint = { 0xFF, 0xEE, 0xD8, 255 }, .lamp_col = { 0xFF, 0xD0, 0x98, 255 }, .lamp_mode = 0, .lamp_sp = 60,
        .stars = 0, .orb_dir = { 0.30f, 0.86f, -0.40f }, .orb_col = { 0xFF, 0xFA, 0xE6, 255 }, .orb_glow = { 0xFF, 0xE4, 0xA8, 255 }, .orb_size = 220,
        .backdrop = 2, .ridge_tint = { 0xE8, 0x9C, 0x70, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 200,
        .tun_pitch = 9.0f, .tun_amp = 0.4f, .tun_wall = { 220, 170, 130, 255 }, .weather = WW_DUST, .weather_amt = 0.22f, .wet = 0.0f, .shimmer = 0.6f,
    },
    .pal = {
        .wall = { 0xC88A5A, 0xE4D0AC, 0x9A5A3C, 0x7A6A58 }, .roof = { 0x8A4A30, 0x6A5848 }, .trim = 0xF0E4C8,
        .glass = { 0x3C5C70, 0x22384A }, .lit = { 0xFFC670, 0xBFE0FF },
        .neon = { 0xFF6FA8, 0x6FD8FF, 0xFFB020, 0x9CFF9A }, .awning = { 0xC0392B, 0x2F6FA8, 0xF2E4C0, 0xF28A1E },
        .paint = { 0xC8501E, 0xE8B040, 0x3C78B4, 0xF0E8D8 }, .leaf = { 0x4A5A2C, 0x6E7E3E, 0x98A45A },
        .bark = 0x5A4030, .rock = 0xB4502E, .sand = 0xE4B87C, .water0 = 0x2A6A8A, .water1 = 0x5CA4C0, .accent = 0xE8742A,
        .lit_frac = 0.3f, .dusk = 0.0f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 5,
    .paint = lf_paint_redrock,
    .link_out = { 8800, 9280 },
    .landmark_name = "the red butte",
};
