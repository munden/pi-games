/* loc_cinder_rim.c - CINDER RIM, Frost and Wild.  Night on a volcano: a visitor centre with a glass roof lit red, a 1.3 km crater-rim sweeper with a black
 * drop to the crater lake on the right and a glowing cinder cone in the middle, a cable-stayed gorge bridge, a lava-field lobe (a causeway with glowing
 * cracks both sides, an observatory on the hairpin), an ash-cloud cutting, a lava-tube tunnel and steam vents all round.  Lava and cone glow slowly, nothing flashes.
 *
 * SHAPE: a balloon: the rim loop (clockwise, 5 km, crater on the right) with a left-handed lobe (2.2 km) hung on it, crossing itself once at s = 2,267
 * (the gorge bridge, over) and s = 4,543 (the lobe's end, under).  The SHORT route skips the lobe (range loop 2,467 to 4,323).
 *
 *   s       set piece
 *   6887    Visitor Centre: the glass roof, a red-lit plaza, start line at s = 0
 *   175     Rim Sweeper: R550 / R350 round the crater, steam vents, the lake far below on the right, the cinder cone in the middle
 *   1750    Gorge Bridge: 600 m cable-stayed deck at 62 m, red light from below, passes over the lobe at 2,267
 *   2467    Lava Field (lobe): long left sweepers on a causeway, lava rocks with glowing cracks on both sides
 *   3584    Observatory Hairpin: R150 left, the dome on the inside, then the straight back
 *   4543    Under the bridge, then the Ash Cutting 4,911 to 5,854: low ash clouds in a rock cut
 *   5870    Lava Tube: 270 m tunnel, then the long sweeper back to the visitor centre */
#include "loc.h"
#include "kit_frost.h"

static const TCmd path[] = {
    T_STRAIGHT(175.5f), T_ARC(550.0f, 120.0f), T_ARC(350.0f, 30.0f), T_STRAIGHT(956.5f), T_ARC(400.0f, -40.0f), T_ARC(400.0f, -120.0f),
    T_ARC(150.0f, -90.0f), T_STRAIGHT(472.4f), T_ARC(300.0f, -80.0f), T_STRAIGHT(200.0f), T_ARC(450.0f, 120.0f), T_STRAIGHT(300.0f),
    T_ARC(700.0f, 60.0f), T_STRAIGHT(124.5f),
    T_END
};

static const WKnot c_kn[] = {
    { 0, 60.0f, -0.0033f }, { 175, 60.0f, 0.0067f }, { 600, 64.0f, 0.0097f }, { 1000, 68.0f, 0.0083f },
    { 1327, 70.0f, 0.0000f }, { 1511, 68.0f, -0.0142f }, { 1750, 64.0f, -0.0079f }, { 2267, 62.0f, -0.0056f },
    { 2467, 60.0f, -0.0167f }, { 2746, 54.0f, -0.0164f }, { 3200, 48.0f, -0.0143f }, { 3584, 42.0f, -0.0129f },
    { 3820, 40.0f, 0.0028f }, { 4292, 44.0f, 0.0083f }, { 4543, 46.0f, 0.0095f }, { 4711, 48.0f, 0.0163f },
    { 4911, 52.0f, 0.0145f }, { 5400, 58.0f, 0.0106f }, { 5854, 62.0f, 0.0066f }, { 6154, 63.0f, 0.0015f },
    { 6520, 63.0f, -0.0027f }, { 6887, 61.0f, -0.0061f },
};
static const WFeat ft[] = {
    { BR_TF_BRIDGE, 1750, 2350 }, { BR_TF_VIADUCT, 1750, 2350 }, { BR_TF_TUNNEL, 5880, 6140 },
};
static const WSide sd[] = {
    { 0, 200, BR_SIDE_FLAT, BR_SIDE_FLAT },              /* the visitor centre plaza */
    { 1700, 2400, BR_SIDE_WATER, BR_SIDE_WATER },        /* the gorge: a lava river under the bridge */
    { 2467, 4711, BR_SIDE_FLAT, BR_SIDE_WATER },         /* the lava field lobe: a lava river on the outside */
    { 6400, 6850, BR_SIDE_FLAT, BR_SIDE_DROP },          /* the geothermal plant */
    { 6850, 7011.1f, BR_SIDE_FLAT, BR_SIDE_FLAT },
};
static const WProfile prof[] = {
    /* 0 rim road: 2 + 2 with low concrete walls */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 },
    /* 1 causeway: 1 + 1 over the lava field, beam rails */
    { 1, 1, 3.9f, 0, MED_DOUBLE, EDGE_BEAM, EDGE_BEAM, 0, 0, 0, 0, 0 },
    /* 2 lava tube: 2 + 2 */
    { 2, 2, 3.6f, 0, MED_DASH, EDGE_WALL, EDGE_WALL, 0, 0, 0, 0, 0 },
};
static const WPSec ps[] = {
    { 0, 0, 0 }, { 2467, 1, 60 }, { 4711, 0, 60 }, { 5870, 2, 20 }, { 6150, 0, 20 },
};
static const WXing xc[] = { { 2267, 4543 } };
static const WOver ov[] = { { 60, 64, OV_GANTRY }, { 6960, 6964, OV_GANTRY } };
static const WRoute routes[] = { { "skip the lava field", ROUTE_RANGE_LOOP, 2467, 4323, 150.0f } };

#define RULE(s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl) { s0, s1, prop, side, spc, setb, js, jo, skip, p0, p1, var, fl }
static const WRule rules[] = {
    RULE(0, 7011, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, 0),

    /* ---- Visitor Centre (6887..7011 and 0..175) */
    RULE(6890, 7010, KPX_VISITOR, RS_RIGHT, 100, 22.0f, 0, 0, 0, 1.0f, 1.0f, 0, 0),
    RULE(10, 170, KPX_VISITOR, RS_RIGHT, 100, 22.0f, 0, 0, 0, 1.0f, 1.0f, 0, 0),
    RULE(6890, 7010, KPX_LAVAROCK, RS_LEFT, 22, 12.0f, 4, 2.0f, 0.2f, 0.8f, 1.4f, -1, 0),
    RULE(10, 170, KPX_LAVAROCK, RS_LEFT, 22, 12.0f, 4, 2.0f, 0.2f, 0.8f, 1.4f, -1, 0),
    RULE(6890, 7010, KPX_STEAM, RS_LEFT, 60, 9.0f, 4, 2.0f, 0.1f, 1.0f, 1.3f, 0, 0),

    /* ---- Rim Sweeper 175..1750 */
    RULE(175, 1750, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 26.0f, 40.0f, 1, 0),
    RULE(175, 1750, KPX_LAVAROCK, RS_BOTH, 34, 5.0f, 5, 1.5f, 0.2f, 0.8f, 1.5f, -1, 0),
    RULE(175, 1750, KPX_STEAM, RS_LEFT, 70, 7.0f, 8, 2.0f, 0.1f, 1.0f, 1.5f, 0, 0),
    RULE(175, 1750, KP_SCREE, RS_LEFT, 60, 6.0f, 6, 2.0f, 0.2f, 0, 0, 0, 0),
    RULE(175, 1750, KPX_SNAG, RS_BOTH, 70, 12.0f, 12, 4.0f, 0.2f, 0, 0, 0, 0),
    RULE(175, 1750, KP_FENCE, RS_RIGHT, 30, 1.0f, 0, 0, 0.1f, 14, 14, 0, 0),

    RULE(175, 1700, KPX_DELIN, RS_BOTH, 60, 0.9f, 0, 0, 0.1f, 0, 0, 0, 0),
    RULE(6154, 6887, KPX_DELIN, RS_BOTH, 60, 0.9f, 0, 0, 0.1f, 0, 0, 0, 0),
    RULE(2467, 4490, KPX_DELIN, RS_BOTH, 50, 0.9f, 0, 0, 0.1f, 0, 0, 0, 0),

    /* ---- Gorge Bridge 1750..2350: cable-stayed pylons, lamps, red light below */
    RULE(1790, 2330, KPX_STAYPYLON, RS_BOTH, 270, 1.0f, 0, 0, 0, 270, 270, 0, RF_DECK),
    RULE(1750, 2350, KP_LAMP_COBRA, RS_BOTH, 40, 0.9f, 0, 0, 0, 9.0f, 9.0f, 0, RF_DECK),
    RULE(1750, 2350, KP_LAVA, RS_BOTH, 60, 20.0f, 10, 6.0f, 0.2f, 0, 0, 0, RF_ANYSIDE),

    RULE(2340, 2480, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 30.0f, 44.0f, 1, 0),
    RULE(2340, 2480, KPX_LAVAROCK, RS_BOTH, 34, 5.0f, 5, 1.5f, 0.2f, 0.8f, 1.5f, -1, 0),
    RULE(2340, 2480, KP_LAVA, RS_RIGHT, 40, 12.0f, 4, 2.0f, 0.1f, 0, 0, 0, RF_ANYSIDE),

    /* ---- Lava Field 2467..3584: causeway, lava rocks and glowing cracks on both sides */
    RULE(2467, 4490, KPX_LAVAROCK, RS_BOTH, 26, 6.0f, 5, 2.0f, 0.1f, 0.8f, 1.6f, -1, 0),
    RULE(2467, 4490, KP_LAVA, RS_BOTH, 40, 8.0f, 8, 3.0f, 0.1f, 0, 0, 0, 0),
    RULE(2467, 4490, KPX_STEAM, RS_BOTH, 90, 10.0f, 10, 3.0f, 0.2f, 1.0f, 1.5f, 0, 0),
    RULE(2467, 4490, KP_ROCK, RS_BOTH, 36, 3.0f, 5, 1.5f, 0.3f, 0.8f, 1.8f, 0, 0),

    RULE(4610, 4711, KPX_LAVAROCK, RS_BOTH, 26, 6.0f, 5, 2.0f, 0.1f, 0.8f, 1.6f, -1, 0),
    RULE(4610, 4711, KP_ROCK, RS_BOTH, 36, 3.0f, 5, 1.5f, 0.3f, 0.8f, 1.8f, 0, 0),

    /* ---- Observatory Hairpin 3584..3820 */
    RULE(3584, 3820, KPX_OBSERVATORY, RS_LEFT, 240, 30.0f, 0, 0, 0, 1.0f, 1.0f, 0, 0),
    RULE(3584, 3820, KP_FENCE, RS_BOTH, 18, 1.2f, 0, 0, 0.1f, 16, 16, 0, 0),

    /* ---- the bridge's far side and the Ash Cutting 4711..5854 */
    RULE(4711, 5854, KPX_MASS, RS_BOTH, 40, 3.0f, 0, 0, 0, 30.0f, 46.0f, 1, 0),
    RULE(4711, 5854, KPX_ASHCLOUD, RS_BOTH, 36, 10.0f, 6, 3.0f, 0.1f, 1.0f, 1.4f, 0, RF_ANYSIDE),
    RULE(4711, 5854, KPX_LAVAROCK, RS_BOTH, 40, 5.0f, 5, 1.5f, 0.3f, 0.8f, 1.4f, -1, 0),
    RULE(4711, 5854, KPX_SNAG, RS_BOTH, 90, 10.0f, 10, 3.0f, 0.3f, 0, 0, 0, 0),
    RULE(5870, 5871, KP_PORTAL_ROCK, RS_RIGHT, 3, 0, 0, 0, 0, 0, 0, 0, RF_ROAD),

    /* ---- Return Sweeper 6154..6887; the geothermal plant 6400..6850 on the left */
    RULE(6154, 6400, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 26.0f, 40.0f, 1, 0),
    RULE(6420, 6840, KP_TANK, RS_LEFT, 90, 16.0f, 4, 2.0f, 0.1f, 1.0f, 1.2f, 0, 0),
    RULE(6420, 6840, KP_PIPERACK, RS_LEFT, 70, 11.0f, 3, 1.0f, 0.1f, 0, 0, 0, 0),
    RULE(6440, 6840, KP_CHIMNEY, RS_LEFT, 130, 24.0f, 6, 2.0f, 0.1f, 0, 0, 0, 0),
    RULE(6420, 6840, KP_HANGAR, RS_LEFT, 110, 28.0f, 6, 2.0f, 0.1f, 0, 0, 0, 0),
    RULE(6420, 6840, KP_TURBINE, RS_LEFT, 80, 40.0f, 6, 2.0f, 0.1f, 0, 0, 0, 0),
    RULE(6154, 6887, KPX_LAVAROCK, RS_BOTH, 34, 5.0f, 5, 1.5f, 0.2f, 0.8f, 1.5f, -1, 0),
    RULE(6154, 6887, KPX_STEAM, RS_LEFT, 70, 7.0f, 8, 2.0f, 0.1f, 1.0f, 1.5f, 0, 0),
    RULE(6154, 6887, KP_FENCE, RS_RIGHT, 30, 1.0f, 0, 0, 0.1f, 14, 14, 0, 0),
    /* ---- the lava-field skip's connector (RF_CONN): cinder mass, lava rock, steam and delineators */
    RULE(0, 360, KPX_MASS, RS_LEFT, 40, 3.0f, 0, 0, 0, 26.0f, 40.0f, 1, RF_CONN),
    RULE(0, 360, KPX_LAVAROCK, RS_BOTH, 30, 5.0f, 5, 1.5f, 0.2f, 0.8f, 1.5f, -1, RF_CONN),
    RULE(0, 360, KPX_STEAM, RS_LEFT, 80, 7.0f, 8, 2.0f, 0.1f, 1.0f, 1.5f, 0, RF_CONN),
    RULE(0, 360, KP_SCREE, RS_BOTH, 60, 6.0f, 6, 2.0f, 0.2f, 0, 0, 0, RF_CONN),
    RULE(0, 360, KPX_DELIN, RS_BOTH, 60, 0.9f, 0, 0, 0.1f, 0, 0, 0, RF_CONN),
    RULE(0, 360, KP_FENCE, RS_RIGHT, 30, 1.0f, 0, 0, 0.1f, 14, 14, 0, RF_CONN),
};

static const WLandmark landmarks[] = {
    { KPX_PEAK, 700.0f, 540.0f, 1.0f, 0.0f, 230.0f, -58.0f, 1 },
    { KPX_PEAK, 3200.0f, -500.0f, 1.0f, 0.0f, 150.0f, -30.0f, 1 },
    { KPX_PEAK, 5300.0f, 520.0f, 1.0f, 0.0f, 200.0f, -50.0f, 1 },
};

const WLoc LOC_cinder_rim = {
    .id = "cinder-rim", .name = "Cinder Rim", .region = BR_REGION_MOUNTAIN, .built = 1,
    .track = {
        .id = "cinder-rim", .region = BR_REGION_MOUNTAIN, .theme = 4, .traffic_class = 1, .inland = 1,
        .nkn = (int)(sizeof c_kn / sizeof c_kn[0]), .kn = c_kn, .nft = (int)(sizeof ft / sizeof ft[0]), .ft = ft,
        .nsd = (int)(sizeof sd / sizeof sd[0]), .sd = sd, .side_l = BR_SIDE_ROCKCUT, .side_r = BR_SIDE_DROP, .start_off = 0, .snow_y = 0,
        .path = path, .npath = (int)(sizeof path / sizeof path[0]),
        .prof = prof, .nprof = (int)(sizeof prof / sizeof prof[0]), .ps = ps, .nps = (int)(sizeof ps / sizeof ps[0]),
        .xg = xc, .nxg = 1,
        .routes = routes, .nroutes = 1,
        .ov = ov, .nov = (int)(sizeof ov / sizeof ov[0]),
        .bank_gain = 1.0f, .bank_max = 0.05f, .traffic_per_10s = 2.4f, .lap_estimate = 155.0f,
    },
    .theme = {
        .sky_zen = { 0x06, 0x08, 0x18, 255 }, .sky_mid = { 0x34, 0x16, 0x24, 255 }, .sky_hor = { 0xC8, 0x42, 0x1C, 255 },
        .fog = { 0x70, 0x2C, 0x24, 255 }, .fog0 = 90, .fog1 = 560,
        .key_dir = { -0.35f, 0.45f, -0.55f }, .key = { 0xFF, 0x98, 0x68, 255 }, .amb_up = { 0xB4, 0x98, 0xB8, 255 }, .amb_dn = { 0x98, 0x58, 0x44, 255 },
        .tun_key = { 0x90, 0x48, 0x28, 255 }, .tun_up = { 0x78, 0x40, 0x30, 255 }, .tun_dn = { 0x50, 0x24, 0x18, 255 }, .tun_fog = { 0x30, 0x10, 0x08, 255 },
        .base = 1.0f, .base_tint = { 0xF0, 0xB8, 0xA8, 255 }, .lamp_col = { 0xFF, 0x9A, 0x58, 255 }, .lamp_mode = 2, .lamp_sp = 44,
        .stars = 1, .orb_dir = { -0.35f, 0.45f, -0.55f }, .orb_col = { 0xFF, 0x70, 0x40, 255 }, .orb_glow = { 0xC0, 0x30, 0x18, 255 }, .orb_size = 120,
        .backdrop = 2, .ridge_tint = { 0x70, 0x30, 0x2C, 255 }, .floor_tint = { 255, 255, 255, 255 }, .ridge_h = 230,
        .tun_pitch = 10.0f, .tun_amp = 0.4f, .tun_wall = { 120, 70, 50, 255 }, .weather = WW_DUST, .weather_amt = 0.40f, .wet = 0.15f, .shimmer = 0.0f,
    },
    .pal = {
        .wall = { 0x2C2C38, 0x4A4A58, 0x3A2C2C, 0x5A5A68 }, .roof = { 0x24242C, 0x3C3C48 }, .trim = 0xB8C4D8,
        .glass = { 0x5C2C34, 0x38181C }, .lit = { 0xFF7A48, 0xFFB070 },
        .neon = { 0xFF6F4A, 0x6FA8FF, 0xFFB020, 0xFF4A6A }, .awning = { 0x8A2C20, 0x2F4A80, 0xC8A070, 0xC85A1E },
        .paint = { 0x4A5A78, 0xFF5A1E, 0xC8501E, 0xC8D0E0 }, .leaf = { 0x1C1816, 0x2C2420, 0x44342C },
        .bark = 0x2A2220, .rock = 0x2C2C34, .sand = 0x5A5652, .water0 = 0x182A44, .water1 = 0x3C5C80, .accent = 0xFF6A2A,
        .lit_frac = 0.9f, .dusk = 1.0f,
    },
    .rules = rules, .nrules = (int)(sizeof rules / sizeof rules[0]),
    .landmarks = landmarks, .nlandmarks = 3,
    .paint = lf_paint_cinder,
    .landmark_name = "the glowing cone",
};
