/* loc.h - the LOCATION contract of the world pipeline.  A location is ONE source file, loc_<name>.c, that exports ONE descriptor
 *
 *     const WLoc LOC_marina_mile = { .id = "marina-mile", .name = "Marina Mile", ... };
 *
 * and nothing else.  The registry (world_loc.c) already lists all fifteen planned locations by extern descriptor; the ones that are not
 * built yet are WEAK stubs in loc_stub_<name>.c.  A region builder writes loc_<name>.c and deletes loc_stub_<name>.c (the strong
 * definition wins at link time even if the stub stays).  No shared file is edited.
 *
 * The descriptor holds, by value, everything the engine and the kit need:
 *   .track     the engine definition (track_def.h): turtle path, elevation knots, features, sides, profiles + sections, banks, forks,
 *              junctions, crossings, roadworks, routes, overheads, kit sections
 *   .theme     sky, fog, light, sun or moon, lamps, weather and wet look
 *   .pal       the palette every kit texture is painted with
 *   .rules     the roadside rule table: WHICH prop stands WHERE (range, side, spacing, setback, jitter, density)
 *   .landmarks tall things far from the road, drawn with the backdrop
 *   .paint     optional extra painter for textures of your own, inside the same budget
 * Everything is data; nothing runs per frame. */
#ifndef LOC_H
#define LOC_H

#include "world.h"

typedef uint32_t K_Col;       /* 0xRRGGBB */

/* ---------------------------------------------------------------- texture roles: every role is a fixed rectangle of one of six
 * 128 x 128 kit sheets (two per class: structure, nature, street).  The location's palette decides how each is painted.
 * Sheet index = category - SC_KA0; a prop quad goes into the mesh of the sheet that holds its role. */
enum {
    /* sheet 0 (structure A): four 64 x 64 facades: 4 bays x 4 floors, 14 m x 12 m */
    KR_FAC0, KR_FAC1, KR_FAC2, KR_FAC3,                       /* plaster+shutters, brick, glass curtain, concrete+balconies */
    /* sheet 1 (structure B) */
    KR_SHOP0, KR_SHOP1,                                       /* shop fronts 64 x 32, lit interiors, no words */
    KR_ROOF_TILE, KR_ROOF_FLAT, KR_ROOF_METAL, KR_WALL,       /* 32 x 32 */
    KR_STEEL, KR_CONC, KR_BRICK, KR_GLASS,
    KR_CONT0, KR_CONT1, KR_CONT2,
    /* sheet 2 (nature A): 64 x 64 tree cards with alpha */
    KR_T_BROAD, KR_T_PINE, KR_T_PALM, KR_T_CYPRESS,
    /* sheet 3 (nature B) */
    KR_BARK, KR_ROCK, KR_SAND, KR_BUSH, KR_REED, KR_CLIFF, KR_WATER,
    /* sheet 4 (street A) */
    KR_AWN0, KR_AWN1, KR_AWN2, KR_AWN3,                       /* 64 x 16 striped awnings */
    KR_SIGN0, KR_SIGN1, KR_SIGN2, KR_SIGN3,                   /* 64 x 32 hoarding art: abstract or invented pictures, never words */
    KR_NEON0, KR_NEON1, KR_NEON2, KR_NEON3,                   /* 64 x 16 */
    /* sheet 5 (street B) */
    KR_HAZARD, KR_POLE, KR_PLANK, KR_CARBODY, KR_LIVERY, KR_FLAG, KR_TRAMSIDE,
    /* sheet 6 (nature C): 64 x 64 alpha cards */
    KR_T_BIRCH, KR_T_JUNGLE, KR_T_DEAD, KR_CACTUS,
    /* sheet 7 (features): 32 x 32 unless noted */
    KR_SNOW, KR_ICE, KR_LAVA, KR_FALLS, KR_TANK, KR_ASPHALT, KR_FIELD, KR_SPARK,
    KR_CANYON, KR_HULL, KR_TRAIN, KR_BARN,                    /* 64 x 32 */
    KR_CARCAB,                                                /* 64 x 16 (sheet 5): car cabin glass band */
    KR_COUNT
};
#define KR_SHEET_N 8

/* ---------------------------------------------------------------- palette (0xRRGGBB) */
typedef struct {
    K_Col wall[4];     /* plaster A, plaster B, brick / stone, concrete                          */
    K_Col roof[2];     /* pitched tile, flat / metal roof                                        */
    K_Col trim;        /* window frames, rails, poles                                            */
    K_Col glass[2];    /* tower glass, dark glass                                                */
    K_Col lit[2];      /* lit window: warm, cool                                                 */
    K_Col neon[4];
    K_Col awning[4];
    K_Col paint[4];    /* steel, containers, vehicle body, tram livery                            */
    K_Col leaf[3];     /* foliage: dark, mid, light                                               */
    K_Col bark, rock, sand, water0, water1, accent;
    float lit_frac;    /* share of lit windows 0..1                                              */
    float dusk;        /* 0 bright day ... 1 night: unlit surfaces are painted darker             */
} WPal;

/* ---------------------------------------------------------------- props (the catalogue is in the README; costs: BR_KITCOST=1) */
enum {
    KP_NONE,
    /* buildings */
    KP_TERRACE, KP_SHOPROW, KP_TOWER, KP_HOTEL, KP_WAREHOUSE, KP_HOUSE, KP_VILLA, KP_LIGHTHOUSE, KP_CONTAINERS, KP_CRANE, KP_PARKDECK,
    KP_SILO, KP_CHIMNEY, KP_PYLON, KP_WATERTOWER,
    /* street furniture */
    KP_LAMP_COBRA, KP_LAMP_DOUBLE, KP_LAMP_GLOBE, KP_TRAFFICLIGHT, KP_BUSSTOP, KP_TRAMSTOP, KP_BOLLARDS, KP_BENCH, KP_BIN, KP_KIOSK,
    KP_HOARDING, KP_PARKED, KP_CONES, KP_FENCE, KP_HEDGE, KP_PLANTER, KP_FLAGS, KP_CATENARY, KP_UMBRELLAS,
    /* nature */
    KP_PALM, KP_PINE, KP_BROAD, KP_CYPRESS, KP_BUSH, KP_ROCK, KP_ROCKFACE, KP_REEDS, KP_BOAT, KP_PIER, KP_BUOY,
    /* round two: industry, airfield, farm, leisure */
    KP_HANGAR, KP_TANK, KP_PIPERACK, KP_COLUMN, KP_FLARE, KP_GRANDSTAND, KP_PETROL, KP_CHALET, KP_BARN, KP_GRAINELEV, KP_CTOWER,
    KP_MAST, KP_FERRIS, KP_TOLL, KP_SHIP, KP_DAMWALL, KP_SUSPTOWER, KP_INTERCHANGE, KP_AIRCRAFT, KP_RUNWAYLIGHTS, KP_WINDSOCK,
    KP_LIGHTTOWER, KP_REEFERS, KP_ARCHRIB, KP_FARMFENCE, KP_FIELD, KP_RAILTRACK,
    /* round two: nature */
    KP_TURBINE, KP_BIRCH, KP_JUNGLE, KP_DEAD, KP_CACTUS, KP_SCREE, KP_CANYONWALL, KP_SNOWBANK, KP_ICEWALL, KP_WATERFALL, KP_LAVA, KP_CANOPY,
    /* round two: tunnel portals, galleries, rail */
    KP_PORTAL_ROCK, KP_PORTAL_CONC, KP_PORTAL_BRICK, KP_GALLERY, KP_RAILBRIDGE, KP_TRAIN,
    KP_COUNT
};
enum { RS_BOTH = 0, RS_LEFT = -1, RS_RIGHT = 1, RS_ALT = 2, RS_MEDIAN = 3 };      /* rule.side */
enum { RF_DECK = 1,       /* stands on the road deck at the barrier line (bridges) instead of on the terrain                              */
       RF_INTUNNEL = 2,   /* allowed inside tunnels                                                                                        */
       RF_ANYSIDE = 4,    /* ignore the terrain side type: stand even where the engine has no ground                                       */
       RF_FLIP = 8,       /* face away from the road                                                                                       */
       RF_ROAD = 16,      /* centred on the road (overheads): setback ignored                                                              */
       RF_WATER = 32,     /* stands in water (setback is measured from the quay): boats, buoys, piers                                      */
       RF_CONN = 64 };    /* CONNECTOR rule: s0..s1 are metres along the route connector (0 = where the range ends), only on routes that have one */

/* one placement rule: from s0 to s1 (metres on the SPINE of this definition) one instance every `spacing` metres.
 * p0..p1: size parameter (floors, height or scale; see the catalogue).  var: variant / palette (-1 = random per instance) */
typedef struct {
    float s0, s1;
    int   prop;
    int   side;
    float spacing;
    float setback;        /* metres beyond the barrier's outer face (median: lateral offset from the centre line)                           */
    float jit_s, jit_o;   /* random +- along the road / across it                                                                           */
    float skip;           /* probability an instance is left out (0..1)                                                                      */
    float p0, p1;
    int   var;
    unsigned flags;
} WRule;

/* a landmark: a prop built big and placed beside spine point s at lateral offset off (right > 0), drawn with the backdrop */
typedef struct { int prop; float s, off, scale, yaw_deg, p0, p1; int var; } WLandmark;

/* a part of the spine used when this location is one end of a link route */
typedef struct { float s0, s1; } WLinkLeg;

struct WLTex;
typedef void (*WPaintFn)(struct WLTex *lt, const WPal *pal);

/* ---------------------------------------------------------------- the descriptor */
typedef struct WLoc {
    const char *id;               /* "marina-mile": the file name loc_marina_mile.c without loc_ and .c, with - for _                          */
    const char *name;             /* "Marina Mile"                                                                                              */
    int region;                   /* BR_REGION_COAST = Sunward Coast, BR_REGION_CITY = Iron Basin, BR_REGION_MOUNTAIN = Frost and Wild           */
    int built;                    /* 1 = a real location (stubs have 0)                                                                         */
    WTrackDef track;
    WTheme    theme;
    WPal      pal;
    const WRule *rules; int nrules;
    const WLandmark *landmarks; int nlandmarks;
    WPaintFn  paint;              /* optional extra textures                                                                                    */
    WLinkLeg  link_out, link_in;  /* spine ranges used when the location is the START / the END of a link route (s1 = 0: not available)          */
    const char *landmark_name;    /* what a player would call the landmark ("the lighthouse")                                                   */
    const float (*map)[2]; int nmap;   /* optional hand-drawn map polyline (x east, y north, metres); default: derived from the path           */
} WLoc;

/* ---------------------------------------------------------------- the registry (world_loc.c) */
#define BR_LOC_COUNT 15
#define BR_LINK_COUNT 10
extern const WLoc LOC_gull_head, LOC_terracotta_hills, LOC_marina_mile, LOC_quarry_run, LOC_old_canal_town,
                  LOC_skyline_loop, LOC_stack_interchange, LOC_refinery_mile, LOC_airfield_run, LOC_silo_plains,
                  LOC_glacier_pass, LOC_fjord_shelf, LOC_redrock_canyon, LOC_rainforest_spur, LOC_cinder_rim;
extern const WLoc LOC_kitshow;                                     /* the dev showroom */

/* a stub: `const WLoc LOC_xxx __attribute__((weak)) = LOC_STUB("xxx-id", "Name", BR_REGION_COAST);`  (loc_stub_<name>.c) */
#define LOC_STUB(id_, name_, region_) { .id = id_, .name = name_, .region = region_, .built = 0 }

/* ---------------------------------------------------------------- texture sets (world_ltex.c) */
typedef struct WLTex {
    PG_Image *img[KR_SHEET_N];                 /* the sheets while they are being painted                                                 */
} WLTex;
BR_UV  lt_uv(int role);                                           /* sheet-relative rectangle of a role (valid after lt_paint)            */
int    lt_cat(int role);                                          /* mesh category SC_K* of a role                                         */
PG_Tex lt_tex(int cat);                                           /* atlas texture of a kit category                                       */
void   lt_paint(const WLoc *loc);                                 /* paint this location's sheets (after pg3d_atlas_restore)               */
int    lt_texels(void);                                           /* texels used by the current set                                        */
void   w_dev_loaded(const char *id);                                /* BR_TRACKSWAP report (world_dev.c) */
void   w_atmo_draw(void);                                         /* rain, snow, glitter, turbine blades, waterfalls (FX phase)  */
float  w_atmo_fog_k(float s);                                     /* 0..1 fog bank / dust density at s                          */
void   w_atmo_wet_glow(const BR_Light *l, float d, float fade);   /* wet-road reflection of a light                             */
int    w_kit_near(int prop, float s, float range, PG_V3 *pos, PG_V3 *U, PG_V3 *W, float *p0, int max);   /* placements near s (for the animated props) */
void   w_dev_frame(void);                                         /* BR_SWEEP developer sweep (world_dev.c) */
int    lt_ms_x10(void);                                           /* paint time of the last lt_paint, 0.1 ms                                */
void   lt_request(const WLoc *l);                                 /* ask for this location's sheets (NULL = none); painted by lt_service  */
void   lt_service(void);                                          /* called every frame in the backdrop phase: paints a pending request     */
int    lt_atlas_checkpointed(void);
void   lt_rect(int role, int *x, int *y, int *w, int *h);         /* where a role sits in its sheet (for custom painters)                  */
uint32_t lt_mix(uint32_t a, uint32_t b, float t);                 /* helpers for custom painters                                           */

/* ---------------------------------------------------------------- the kit (world_kit.c) */
void  w_kit_load(const WLoc *loc);                                /* generate the placements of the loaded route (after trk_build_all)    */
void  w_kit_free(void);
int   w_kit_active(void);
int   w_kit_active_at(float s);                                    /* kit mode at route s (a link route has the kit on its first leg only) */
void  w_kit_load_leg(const WLoc *loc, float src_a, float src_b, float route_s0);   /* the kit of the first leg of a link route */
void  w_kit_segment(BR_MB *mbs[SC_N], int seg, int lod);          /* emit the props of one dense segment                                    */
void  w_kit_backdrop(void);                                       /* landmarks                                                              */
int   w_kit_lamp(BR_MB *mbs[SC_N], float s, int side, int deck, int lod);   /* the style of the spine's lamps (1 = built)           */
int   w_kit_lights(int seg, PG_V3 *pos, int max);                 /* glow positions of lamps on branches / cross streets                    */
const char *w_kit_prop_name(int prop);
int   w_kit_cost(int prop, int lod);                              /* triangles of one instance (dry run, BR_KITCOST)                         */
const WLoc *w_loc_current(void);                                  /* the location of the loaded track or NULL                               */
const WLoc *w_loc_of_def(const WTrackDef *d);                     /* the location a definition belongs to (chains: the first leg's)         */

/* ---------------------------------------------------------------- the registry API (world_loc.c) */
#define BR_LAYOUT_LEGACY 6
#define BR_LAYOUT_KITSHOW 9
#define BR_LAYOUT_LOC0 10
#define BR_LAYOUT_LINK0 (BR_LAYOUT_LOC0 + BR_LOC_COUNT)
#define BR_LAYOUT_COUNT (BR_LAYOUT_LINK0 + BR_LINK_COUNT)
const WLoc *w_loc(int k);                                         /* 0..BR_LOC_COUNT-1 in menu order                                         */
const WTrackDef *w_link_def(int k);                               /* a composed link route, or NULL when an end is not built                 */
int  w_loc_index_of(const char *id);                              /* layout index (br_track_load) of a location id, -1 if none               */

#endif
