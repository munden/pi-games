/* loc_airfield_run.c - AIRFIELD RUN, Iron Basin.  A regional airport at first light: pale mist lying on the apron, a low sun, runway lights in white,
 * green and blue, glazed terminals, airliners parked close enough to tower over the road, hangars with big dark doors, a control tower, a fuel farm and,
 * at the end, a spiral ramp round a car park that drops under a runway.
 *
 * SHAPE: a rounded rectangle of 7,513 m (lap about 130 s) with a hairpin and a spiral:
 *   - the long edge is the runway straight (1,590 m, then the tower bend);
 *   - the west end has the fire-station hairpin (R 38) and the hangar S-bends;
 *   - the south edge is the fuel run (1,750 m);
 *   - the east end is the car-park spiral (R 33 m), which crosses itself once at 67 degrees: the runway viaduct (s = 6,400, 13.5 m up, carrying a
 *     row of runway lights) passes over the runway underpass tunnel (s = 6,985, 4 m).
 * Route 1 "apron cut" skips the spiral and the tunnel: 7,102 over the line and round to 6,103, closed by a 150 m connector.
 *
 *   s       set piece
 *   0       terminal forecourt: 3 + 3 approach, a canopy and a jet-bridge footbridge over the road, glazed terminal, car-park deck, start
 *   300     terminal bend (R 90) and the perimeter fence along the runway
 *   691     runway straight (to 2,280): runway lights on the inside, approach-light gantries over the road, cargo sheds, parked airliners, radar tower
 *   2280    control tower bend (R 170): the tower (landmark), terminal two on a rise
 *   2546    taxiway crossing: a signalled junction at 2,800, airliners held on both sides, blue taxiway lights
 *   3146    fire-station hairpin (R 38) with the station, foam tanks and a gate
 *   3455    hangar S-bends: huge doors both sides, jets nosing out, light spill; apron road 1 + 1
 *   4120    fuel run: tanks and pipe racks, fuel trucks, cargo sheds and jets on the far apron; fork 4,400 to 5,000 (the right branch is a service road)
 *   6042    the car-park spiral: ramp up to the runway viaduct (6,300 to 6,510), round the car park, down under the runway
 *   6945    runway underpass: a 300 m tunnel, then the run back to the forecourt */
#include "loc.h"
#include "kit_iron.h"

static const TCmd path[] = {
    T_STRAIGHT(300.0f), T_ARC(90.0f, -90.0f), T_STRAIGHT(250.0f), T_STRAIGHT(1588.3f), T_ARC(170.0f, -90.0f), T_STRAIGHT(600.0f),
    T_ARC(38.0f, -180.0f), T_STRAIGHT(70.0f), T_ARC(38.0f, 180.0f), T_STRAIGHT(60.0f), T_ARC(280.0f, 32.0f), T_ARC(280.0f, -32.0f),
    T_STRAIGHT(87.4f), T_ARC(130.0f, -90.0f), T_STRAIGHT(1750.0f), T_ARC(110.0f, -90.0f), T_ARC(400.0f, -41.5f),
    T_ARC(325.0f, -37.0f), T_ARC(183.0f, -25.0f), T_ARC(83.0f, -27.8f), T_ARC(41.0f, -27.7f), T_ARC(33.0f, -52.1f),
    T_ARC(60.0f, -28.7f), T_ARC(127.0f, -22.5f), T_ARC(240.0f, -23.8f), T_ARC(362.0f, -45.9f), T_ARC(433.0f, -28.0f),
    T_STRAIGHT(120.0f),
    T_END
};

static const WKnot kn[] = {
    { 0, 5.0f, 0 }, { 2150, 5.0f, 0 }, { 2420, 9.0f, 0 }, { 2900, 9.0f, 0 }, { 3150, 5.0f, 0 }, { 6000, 5.0f, 0 },
    { 6300, 13.5f, 0 }, { 6510, 13.5f, 0 }, { 6910, 4.0f, 0 }, { 7245, 4.0f, 0 }, { 7400, 5.0f, 0 }, { 7512, 5.0f, 0 },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 6300, 6510 }, { BR_TF_VIADUCT, 6300, 6510 },
    { BR_TF_TUNNEL, 6945, 7245 },
};
static const WProfile prof[] = {
    /* 0 terminal approach: 3 + 3 with a kerbed verge */
    { 3, 3, 3.6f, 3.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.5f, 3.5f, 0, 0, 0 },
    /* 1 perimeter road: 2 + 2 */
    { 2, 2, 3.6f, 2.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, 0 },
    /* 2 apron road: 1 + 1 with painted lines and a kerbed verge */
    { 1, 1, 4.4f, 1.0f, MED_KERB, EDGE_KERB, EDGE_KERB, 3.0f, 3.0f, 0, 0, PF_NOARROWS },
    /* 3 viaduct deck */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 4 runway underpass */
    { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
    /* 5 service road bypass (one way, two lanes) */
    { 0, 2, 3.5f, 0, MED_NONE, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, PF_NOARROWS },
    /* 6 the taxiway street */
    { 1, 1, 3.3f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.0f, 2.0f, 0, 0, PF_NOARROWS },
    /* 7 fuel run: 2 + 2 with a kerbed median (fork zone) */
    { 2, 2, 3.5f, 1.5f, MED_KERB, EDGE_KERB, EDGE_KERB, 2.5f, 2.5f, 0, 0, 0 },
    /* 8 the car-park spiral: 1 + 1 */
    { 1, 1, 4.0f, 0, MED_DOUBLE, EDGE_KERB, EDGE_KERB, 2.0f, 2.0f, 0, 0, PF_NOARROWS },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 330, 1, 80 }, { 3060, 2, 40 }, { 3930, 1, 60 }, { 4120, 7, 60 }, { 5900, 1, 60 },
    { 6290, 3, 20 }, { 6520, 8, 40 }, { 6930, 4, 20 }, { 7260, 1, 50 }, { 7380, 0, 60 },
};
static const WKnotF fk_offs[] = { { 0.12f, 10.0f }, { 0.5f, 38.0f }, { 0.88f, 10.0f } };
static const WBranch br[] = { { 4400, 5000, 5, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WJunc af_jn[] = { { 2800, 90.0f, 6, 200.0f, 22.0f, 7.0f } };
static const WXing xg[] = { { 6400, 6985 } };
static const WKitSec kit[] = { { 0, 330, KIT_BOULEVARD } };
static const WOver ov[] = {
    { 40, 110, OV_CANOPY }, { 180, 184, OV_FOOTBRIDGE }, { 20, 24, OV_GANTRY }, { 800, 804, OV_GANTRY }, { 1050, 1054, OV_GANTRY },
    { 1300, 1304, OV_GANTRY }, { 1550, 1554, OV_GANTRY }, { 1800, 1804, OV_GANTRY }, { 2050, 2054, OV_GANTRY },
    { 3500, 3504, OV_GANTRY }, { 4200, 4204, OV_GANTRY }, { 5300, 5304, OV_GANTRY }, { 7440, 7444, OV_GANTRY },
};
static const WRoute routes[] = { { "apron cut", ROUTE_RANGE_LOOP, 7102, 6103, 150.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 7512, KP_LAMP_DOUBLE, RS_BOTH, 42, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Terminal forecourt and bend 0..441: glazed terminal right, car-park deck left, airliners at the gates */
    RULE(10, 441, KP_HOTEL, RS_RIGHT, 58, 13.0f, 2, 0.5f, 0.0f, 4, 6, -1, 0),
    RULE(10, 441, KP_PARKDECK, RS_LEFT, 90, 22.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(10, 441, KP_FLAGS, RS_BOTH, 30, 4.2f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(10, 441, KP_PLANTER, RS_BOTH, 26, 3.0f, 2, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(10, 441, KP_BUSSTOP, RS_RIGHT, 80, 5.0f, 4, 0, 0.2f, 0, 0, 0, 0),
    RULE(10, 441, KP_KIOSK, RS_LEFT, 100, 7.0f, 4, 0, 0.3f, 0, 0, 0, 0),
    RULE(10, 441, KP_AIRCRAFT, RS_RIGHT, 150, 40.0f, 4, 2.0f, 0.0f, 1.7f, 1.7f, -1, 0),
    RULE(10, 441, KP_BUSH, RS_LEFT, 24, 6.0f, 3, 1.0f, 0.3f, 1.0f, 1.2f, 0, 0),

    /* ---- Runway straight 441..2280: runway on the left, cargo sheds and airliners on the right */
    RULE(441, 2280, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(441, 2280, KP_RUNWAYLIGHTS, RS_LEFT, 36, 11.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(441, 2280, KP_AIRCRAFT, RS_LEFT, 300, 26.0f, 8, 4.0f, 0.0f, 1.5f, 1.5f, -1, 0),
    RULE(441, 2280, KP_WAREHOUSE, RS_RIGHT, 64, 12.0f, 3, 1.0f, 0.0f, 8, 12, -1, 0),
    RULE(441, 2280, KP_AIRCRAFT, RS_RIGHT, 210, 36.0f, 8, 3.0f, 0.2f, 1.6f, 1.6f, -1, 0),
    RULE(441, 2280, KP_REEFERS, RS_RIGHT, 70, 24.0f, 4, 2.0f, 0.2f, 0, 0, -1, 0),
    RULE(441, 2280, KP_HANGAR, RS_RIGHT, 110, 30.0f, 4, 2.0f, 0.2f, 0, 0, -1, 0),
    RULE(441, 2280, KP_WATERTOWER, RS_RIGHT, 480, 28.0f, 20, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(441, 2280, KP_WINDSOCK, RS_BOTH, 170, 9.0f, 20, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(441, 2280, KP_MAST, RS_LEFT, 140, 8.0f, 12, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(441, 2280, KP_LIGHTTOWER, RS_RIGHT, 130, 5.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(441, 2280, KP_HANGAR, RS_LEFT, 120, 62.0f, 10, 3.0f, 0.0f, 0, 0, -1, 0),
    RULE(441, 2280, KP_LIGHTTOWER, RS_LEFT, 130, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(441, 2280, KP_TANK, RS_LEFT, 240, 90.0f, 12, 3.0f, 0.0f, 0, 0, -1, 0),

    /* ---- Control tower bend 2280..2546 */
    RULE(2280, 2546, KP_HOTEL, RS_RIGHT, 70, 14.0f, 3, 1.0f, 0.0f, 3, 5, -1, 0),
    RULE(2280, 2546, KP_AIRCRAFT, RS_LEFT, 120, 22.0f, 6, 3.0f, 0.0f, 1.5f, 1.5f, -1, 0),
    RULE(2280, 2546, KP_RUNWAYLIGHTS, RS_LEFT, 36, 10.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(2280, 2546, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(2280, 2546, KP_LIGHTTOWER, RS_BOTH, 110, 6.0f, 4, 0, 0.0f, 24, 28, 0, 0),

    /* ---- Taxiway crossing 2546..3146: airliners held on both sides, taxi lights */
    RULE(2546, 3146, KP_AIRCRAFT, RS_BOTH, 110, 10.0f, 6, 3.0f, 0.1f, 1.8f, 1.8f, -1, 0),
    RULE(2546, 3146, KP_RUNWAYLIGHTS, RS_BOTH, 36, 7.0f, 0, 0, 0.0f, 0, 0, -1, 0),
    RULE(2546, 3146, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(2546, 3146, KP_HANGAR, RS_RIGHT, 80, 46.0f, 4, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(2546, 3146, KP_LIGHTTOWER, RS_BOTH, 110, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(2546, 3146, KP_CONES, RS_BOTH, 90, 0.7f, 4, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(2546, 3146, KP_WINDSOCK, RS_LEFT, 300, 10.0f, 20, 2.0f, 0.0f, 0, 0, 0, 0),

    /* ---- Fire-station hairpin 3146..3455 */
    RULE(3146, 3455, KP_WAREHOUSE, RS_BOTH, 58, 10.0f, 2, 1.0f, 0.0f, 5, 7, -1, 0),
    RULE(3146, 3455, KP_TANK, RS_BOTH, 74, 22.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(3146, 3455, KP_CONES, RS_BOTH, 40, 0.7f, 3, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(3146, 3455, KP_BOLLARDS, RS_BOTH, 30, 2.2f, 0, 0, 0.2f, 0, 0, 0, 0),
    RULE(3146, 3455, KP_FLAGS, RS_BOTH, 90, 4.2f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(3146, 3455, KP_LIGHTTOWER, RS_BOTH, 90, 5.0f, 4, 0, 0.0f, 22, 26, 0, 0),

    /* ---- Hangar S-bends 3455..3930: doors both sides, jets nosing out */
    RULE(3455, 3930, KP_HANGAR, RS_BOTH, 36, 11.0f, 2, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(3455, 3930, KP_AIRCRAFT, RS_BOTH, 150, 40.0f, 4, 2.0f, 0.2f, 1.4f, 1.4f, -1, 0),
    RULE(3455, 3930, KP_LIGHTTOWER, RS_BOTH, 90, 6.0f, 4, 0, 0.0f, 24, 28, 0, 0),
    RULE(3455, 3930, KP_CONES, RS_BOTH, 60, 0.7f, 4, 0.2f, 0.3f, 0, 0, 0, 0),

    /* ---- Fuel run 3930..5900: tanks, racks, trucks, sheds and jets (the fork at 4,400 to 5,000 keeps the right side clear of props near the road) */
    RULE(3930, 5900, KP_TANK, RS_LEFT, 44, 14.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(3930, 4400, KP_TANK, RS_RIGHT, 44, 14.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(5000, 5900, KP_TANK, RS_RIGHT, 44, 14.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(3930, 5900, KP_PIPERACK, RS_LEFT, 100, 8.0f, 4, 0, 0.0f, 30, 30, -1, 0),
    RULE(3930, 5900, KP_REEFERS, RS_LEFT, 60, 24.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(3930, 4400, KP_PETROL, RS_RIGHT, 190, 12.0f, 10, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(5000, 5900, KP_PETROL, RS_RIGHT, 190, 12.0f, 10, 2.0f, 0.0f, 0, 0, 0, 0),
    RULE(4400, 5000, KP_AIRCRAFT, RS_RIGHT, 160, 64.0f, 8, 3.0f, 0.0f, 1.7f, 1.7f, -1, 0),
    RULE(3930, 5900, KP_WAREHOUSE, RS_LEFT, 120, 40.0f, 4, 2.0f, 0.0f, 8, 12, -1, 0),
    RULE(3930, 5900, KP_FENCE, RS_BOTH, 32, 3.0f, 0, 0, 0.0f, 32, 32, 0, 0),
    RULE(3930, 5900, KP_LIGHTTOWER, RS_LEFT, 100, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(3930, 4400, KP_CONES, RS_RIGHT, 90, 0.7f, 6, 0.2f, 0.3f, 0, 0, 0, 0),
    RULE(3930, 5900, KP_CRANE, RS_LEFT, 360, 34.0f, 10, 4.0f, 0.0f, 24, 30, 0, 0),

    /* ---- Ramp to the viaduct 5900..6300 and the deck 6300..6510 */
    RULE(5900, 6290, KP_TANK, RS_RIGHT, 80, 18.0f, 3, 2.0f, 0.0f, 0, 0, -1, 0),
    RULE(5900, 6290, KP_AIRCRAFT, RS_LEFT, 200, 30.0f, 6, 3.0f, 0.0f, 1.5f, 1.5f, -1, 0),
    RULE(5900, 6290, KP_LIGHTTOWER, RS_BOTH, 120, 6.0f, 4, 0, 0.0f, 22, 26, 0, 0),
    RULE(6300, 6510, KP_RUNWAYLIGHTS, RS_BOTH, 36, 2.0f, 0, 0, 0.0f, 0, 0, -1, RF_DECK),

    /* ---- The car-park spiral 6520..6930 */
    RULE(6520, 6930, KP_PARKDECK, RS_RIGHT, 110, 20.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(6520, 6930, KP_PLANTER, RS_LEFT, 26, 2.5f, 2, 0.2f, 0.2f, 0, 0, 0, 0),
    RULE(6520, 6930, KP_BOLLARDS, RS_RIGHT, 24, 2.2f, 0, 0, 0.1f, 0, 0, 0, 0),
    RULE(6520, 6930, KP_LIGHTTOWER, RS_RIGHT, 90, 5.0f, 4, 0, 0.0f, 22, 26, 0, 0),

    /* ---- Run back to the forecourt 7260..7512 */
    RULE(7260, 7512, KP_HOTEL, RS_RIGHT, 58, 14.0f, 2, 0.5f, 0.0f, 4, 6, -1, 0),
    RULE(7260, 7512, KP_PARKDECK, RS_LEFT, 100, 24.0f, 3, 1.0f, 0.0f, 0, 0, -1, 0),
    RULE(7260, 7512, KP_FLAGS, RS_BOTH, 36, 4.2f, 0, 0, 0.0f, 0, 0, 0, 0),
    RULE(7260, 7512, KP_PLANTER, RS_BOTH, 30, 3.0f, 2, 0.2f, 0.2f, 0, 0, 0, 0),
    /* ---- the apron cut's connector (RF_CONN): apron hangars, tanks, cones and light towers */
    RULE(0, 360, KP_HANGAR, RS_BOTH, 90, 18.0f, 4, 2.0f, 0.1f, 0, 0, -1, RF_CONN),
    RULE(0, 360, KP_AIRCRAFT, RS_BOTH, 140, 34.0f, 4, 2.0f, 0.2f, 1.5f, 1.7f, -1, RF_CONN),
    RULE(0, 360, KP_LIGHTTOWER, RS_BOTH, 110, 6.0f, 4, 0, 0.0f, 22, 26, 0, RF_CONN),
    RULE(0, 360, KP_FENCE, RS_BOTH, 32, 3.5f, 0, 0, 0.0f, 32, 32, 0, RF_CONN),
    RULE(0, 360, KP_CONES, RS_BOTH, 50, 0.7f, 4, 0.2f, 0.3f, 0, 0, 0, RF_CONN),
    RULE(0, 360, KP_TANK, RS_BOTH, 80, 22.0f, 3, 2.0f, 0.1f, 0, 0, -1, RF_CONN),
    RULE(0, 360, KP_WINDSOCK, RS_LEFT, 180, 9.0f, 20, 2.0f, 0.0f, 0, 0, 0, RF_CONN),
};

/* the control tower, tall and white with a beacon: visible from the far end of the runway straight */
static const WLandmark landmarks[] = {
    { KP_LIGHTHOUSE, 2420.0f, -58.0f, 3.2f, 0.0f, 0, 0, 0 },
    { KP_LIGHTHOUSE, 1700.0f, -170.0f, 1.8f, 30.0f, 0, 0, 0 },
};

const WLoc LOC_airfield_run = {
    .id = "airfield-run", .name = "Airfield Run", .region = BR_REGION_CITY, .built = 1,
    .track = {
        .id = "airfield-run", .region = BR_REGION_CITY, .theme = 3, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof kn / sizeof kn[0]), .kn = kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = 0, .sd = NULL, .side_l = BR_SIDE_CITY, .side_r = BR_SIDE_CITY, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .br = br, .nbr = 1, .jn = af_jn, .njn = 1, .xg = xg, .nxg = 1,
        .routes = routes, .nroutes = 1, .kit = kit, .nkit = (int)(sizeof kit / sizeof kit[0]),
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.035f, .traffic_per_10s = 3.0f, .lap_estimate = 130.0f,
    },
    .theme = {
        .sky_zen = { 0x58, 0x7E, 0xC0, 255 }, .sky_mid = { 0xC4, 0xB8, 0xD4, 255 }, .sky_hor = { 0xFF, 0xDC, 0xBC, 255 },
        .fog = { 0xD8, 0xD6, 0xE0, 255 }, .fog0 = 40, .fog1 = 340,
        .key_dir = { -0.75f, 0.22f, 0.50f }, .key = { 0xFF, 0xD8, 0xB0, 255 }, .amb_up = { 0xB8, 0xC4, 0xE0, 255 }, .amb_dn = { 0x90, 0x88, 0x90, 255 },
        .tun_key = { 0x90, 0x98, 0xA0, 255 }, .tun_up = { 0xC8, 0xD0, 0xD8, 255 }, .tun_dn = { 0x88, 0x90, 0x98, 255 }, .tun_fog = { 0x30, 0x34, 0x3C, 255 },
        .base = 0.80f, .base_tint = { 0xF4, 0xF0, 0xF4, 255 }, .lamp_col = { 0xFF, 0xE8, 0xC0, 255 }, .lamp_mode = 1, .lamp_sp = 42,
        .stars = 0, .orb_dir = { -0.75f, 0.12f, 0.50f }, .orb_col = { 0xFF, 0xF0, 0xD0, 255 }, .orb_glow = { 0xFF, 0xC8, 0x98, 255 }, .orb_size = 360,
        .backdrop = 2, .ridge_tint = { 0xA8, 0xA8, 0xC0, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 90,
        .wet = 0.10f, .weather = WW_FOG, .weather_amt = 0.60f,
        .tun_pitch = 8.0f, .tun_amp = 0.4f, .tun_wall = { 200, 204, 208, 255 },
        .haze = { 0xE0, 0xDC, 0xE4, 255 },
    },
    .pal = {
        .wall = { 0xC8CCD0, 0xB0B4B8, 0xE8E8EA, 0x9CA4AC }, .roof = { 0x70767E, 0xA8ACB0 }, .trim = 0xF0F0F0,
        .glass = { 0x5A7E96, 0x2A3A48 }, .lit = { 0xFFE4A8, 0xE8F4FF },
        .neon = { 0xE83030, 0xF4F4F4, 0x30D870, 0x3890FF }, .awning = { 0xE83030, 0xF0F0F0, 0x3A4A5E, 0xE8B020 },
        .paint = { 0xF0F0F0, 0x30343E, 0xE83030, 0xF0C020 }, .leaf = { 0x3C5A30, 0x5E7C3C, 0x8CA050 },
        .bark = 0x4E4034, .rock = 0x8A8A88, .sand = 0xB8AC94, .water0 = 0x3A506A, .water1 = 0x7C98B0, .accent = 0xE83030,
        .lit_frac = 0.25f, .dusk = 0.12f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = (int)(sizeof landmarks / sizeof landmarks[0]),
    .paint = iron_paint_airfield,
    .link_out = { 4300, 5800 }, .link_in = { 0, 900 },
    .landmark_name = "the control tower",
};
