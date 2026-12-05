/* world.h - private header of the world modules (track.c, scenery.c, world_*.c).  Not part of the shared contract: nothing
 * outside the T2 files includes it.  The public API of the world lives in the T2 block at the end of br.h. */
#ifndef WORLD_H
#define WORLD_H

#include "br.h"

#include <stdlib.h>
#include <string.h>

#include "track_def.h"

/* ---------------------------------------------------------------- track tables (world_tracks.c, generated) */
typedef struct { float s, y, m; } WKnot;                    /* elevation knot: s (m), height above the sea (m), slope dy/ds    */
typedef struct { int flag; float s0, s1; } WFeat;           /* BR_TF_* range                                                   */
typedef struct { float s0, s1; int left, right; } WSide;    /* BR_SIDE_* override over a range                                  */
typedef struct WTrackDefS {
    const char *id;                                         /* "coast-a" ...                                                   */
    int region, theme, traffic_class;                       /* BR_REGION_*, index into the themes, 0 rural / 1 city             */
    int ncp; const float (*cp)[2];                          /* closed B-spline control polygon, map metres (x east, y north)    */
    int nkn; const WKnot *kn;                               /* periodic elevation knots                                         */
    int nft; const WFeat *ft;
    int nsd; const WSide *sd;
    int side_l, side_r;                                     /* default sides                                                    */
    float start_off;                                        /* s = 0 is this many metres along the polygon (start line)         */
    float snow_y;                                           /* snow above this height (0 = none)                                 */
    /* ---- track engine v2 (all optional; NULL / 0 = legacy behaviour) */
    const TCmd *path; int npath;                            /* turtle path of the closed spine instead of cp (start at the origin heading north) */
    const WProfile *prof; int nprof;                        /* road profiles (index 0 = the default road)                       */
    const WPSec *ps; int nps;                               /* profile sections along the spine                                 */
    const WBank *bk; int nbk;
    const WBranch *br; int nbr;
    const WJunc *jn; int njn;
    const WXing *xg; int nxg;
    const WWorks *wk; int nwk;
    const WRoute *routes; int nroutes;
    const WKitSec *kit; int nkit;                           /* scenery kit per section                                            */
    const WOver *ov; int nov;                               /* overhead structures                                                */
    const WLeg *legs; int nlegs;                            /* chained route (instead of a spine of its own)                      */
    float lead_in, run_out;                                 /* LINK routes: metres before the start line / after the finish line (0 = 60 and 120) */
    float bank_gain, bank_max;                              /* 0 = legacy 2.5 and 0.07 rad                                      */
    /* ---- world pipeline (locations): all optional */
    const struct WLoc *loc;                                 /* the location this definition belongs to (kit rules, textures, theme)  */
    float traffic_per_10s;                                  /* 0 = 2 rural / 4 city                                              */
    float lap_estimate;                                     /* seconds, 0 = length / 54.7                                         */
    int   inland;                                           /* 1: land to the horizon (no sea plane, no drop at the end of the ground profile) */
} WTrackDef;
extern const WTrackDef W_TRACKS[];
extern const int W_NTRACKS;

/* ---------------------------------------------------------------- textures (world_tex.c) */
enum { W1_ASPHALT, W1_WHITE, W1_YELLOW, W1_DBL, W1_KERB, W1_BARRIER, W1_JERSEY, W1_CONCRETE, W1_TUNNEL, W1_LAMP, W1_GRAVEL, W1_COUNT };
enum { W2_GRASS, W2_ROCK, W2_SAND, W2_CLIFF, W2_HILL, W2_PAVE, W2_SNOW, W2_GRAVEL, W2_FOREST, W2_DAM, W2_WATER, W2_CITY, W2_SEA,
       W2_VALLEY, W2_SNOWROCK, W2_CUT, W2_COUNT };
enum { WT_PINE, WT_BROAD, WT_HEDGE, WT_FENCE, WT_STONE, WT_RAIL, WT_COUNT };          /* tree walls (sheet 0) and low walls (sheet 1) */
enum { WS_NEON0, WS_NEON1, WS_NEON2, WS_NEON3, WS_NEON4, WS_NEON5, WS_NEON6, WS_NEON7,
       WS_PICT_RIGHT, WS_PICT_LEFT, WS_PICT_TUNNEL, WS_PICT_ESS, WS_PICT_DOWN, WS_PICT_BRIDGE, WS_PICT_WAVES, WS_PICT_PEAKS, WS_COUNT };
enum { WF_COUNT = 6, WSF_COUNT = 4 };                        /* facade variants (64 x 128), shop fronts (128 x 32) */
enum { WP_AWN0, WP_AWN1, WP_AWN2, WP_AWN3, WP_HAZARD, WP_GANTRY, WP_GLASS, WP_TRUSS, WP_PIER, WP_PINE0, WP_PINE1, WP_BUSH, WP_COUNT };
enum { WK_STARS, WK_SKYLINE, WK_RIDGE, WK_CLOUD, WK_SKYLINE2, WK_RIDGE2, WK_RIDGE3, WK_COUNT };           /* backdrop strips */
typedef struct { PG_Tex w1, sgn;
                 PG_Tex rd0, rd1, rdc, wm;                  /* road: lane asphalt (near / mip chain), decals, markings+kerb+barriers */
               } WTex;
/* road sheets (world_tex_road.c) */
enum { WD_MANHOLE, WD_GRATE, WD_OIL, WD_PATCH, WD_ARROW, WD_HATCH, WD_SKID, WD_SKID2, WD_COUNT };
enum { WM_WHITE, WM_YELLOW, WM_DBL, WM_KERB, WM_KERBFAR, WM_BEAM, WM_BEAMFAR, WM_JERSEY, WM_GRAVEL, WM_COUNT };
BR_UV wr_uv(int lod, int var);                               /* one lane of asphalt: lod 0 = 128x64 (sheet rd0), 1..3 = mips (sheet rd1); var 0 or 1 */
BR_UV wd_uv(int id);
BR_UV wm_uv(int id);
void  w_tex_road_init(WTex *t);

/* road meshes (world_road.c) */
extern const float W_RCELL[4];
void w_road_asphalt(BR_MB *mb, float s_a, float cell, int lod);
void w_road_marks(BR_MB *mb, float s_a, float cell, int lod);
void w_road_decals(BR_MB *mb, float s0, float s1);

static inline uint32_t w_hsh(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }
static inline float    w_hf(uint32_t x) { return (float)(w_hsh(x) & 0xFFFFu) / 65535.0f; }

int         w_tex_init(void);                                /* idempotent */
const WTex *w_tex(void);
BR_UV w1_uv(int id);
BR_UV ws_uv(int id);
PG_Tex w2_sheet_tex(int k);
BR_UV w2_uv(int id);  PG_Tex w2_tex(int id);  int w2_sheet(int id);     /* ground material: rect in its sheet, the sheet, the sheet index 0..3 */
BR_UV wt_uv(int id);  PG_Tex wt_tex(int id);
BR_UV wf_uv(int v);   PG_Tex wf_tex(int v);   int wf_sheet(int v);       /* facades */
BR_UV wsf_uv(int v);  PG_Tex wsf_tex(void);
BR_UV wp_uv(int id);  PG_Tex wp_tex(void);
BR_UV wk_uv(int id);  PG_Tex wk_tex(int id);
float w_tnoise(uint32_t seed, int x, int y, int w, int h, int cell);
void  w_tex_env_init(void);

/* ---------------------------------------------------------------- roadside walls, city canyon, gantries (world_walls.c) */
enum { SC_KA0, SC_KA1, SC_KB0, SC_KB1, SC_KC0, SC_KC1, SC_KD0, SC_KD1,                                                 /* location kit sheets: structure, nature, street (world_kit.c) */
       SC_FA0, SC_FA1, SC_FA2, SC_SHOP, SC_TREE, SC_LOW, SC_OBJ, SC_PROP, SC_SGN, SC_POOL, SC_N };      /* scenery mesh categories, in paint order (far to near) */
#define SC_K_COUNT 8
typedef struct { float s, o; int nf, var, shop, neon, tower, lot; } WBld;
int  w_bld_get(int seg, int side, WBld *b);
void w_bld_neon(int seg, int side, PG_V3 *centre, float *w, float *pw, PG_V3 *toroad, PG_V3 *across);
void w_walls_segment(BR_MB *mbs[SC_N], int seg, int lod);
void w_gantry_gen(void);
int  w_gantry_count(void);
float w_gantry_s(int i);

/* ---------------------------------------------------------------- themes and light pools (world_theme.c) */
typedef struct {
    PG_Color sky_zen, sky_mid, sky_hor;                      /* dome gradient                                                  */
    PG_Color fog; float fog0, fog1;
    PG_V3 key_dir; PG_Color key, amb_up, amb_dn;             /* pg3d_light                                                     */
    PG_Color tun_key, tun_up, tun_dn, tun_fog;               /* inside a tunnel                                                */
    float base;                                              /* baked brightness away from lamps, 0..1                          */
    PG_Color base_tint, lamp_col;                            /* tint of the unlit world, colour of lamp pools                   */
    int lamp_mode;                                           /* 0 none, 1 everywhere, 2 only on structures                       */
    float lamp_sp;                                           /* metres between lamp posts (rounded to divide the lap)           */
    int stars;                                               /* 0/1                                                            */
    PG_Color orb_col, orb_glow; float orb_size; PG_V3 orb_dir;   /* sun or moon                                                  */
    int backdrop;                                            /* 0 sea + hills, 1 city + water, 2 mountains + valley            */
    PG_Color ridge_tint, floor_tint;
    float ridge_h;                                           /* ridge height at the horizon, m                                   */
    /* ---- world pipeline additions (zero = off) */
    float wet;                                               /* 0..1 wet road: stronger lamp pools and sheen                      */
    int   weather;                                           /* WW_* (world_weather.c)                                            */
    float weather_amt;                                       /* 0..1 density                                                      */
    float tun_pitch, tun_amp;                                /* tunnel lamp rhythm: metres between lamps (0 = 12), brightness swing (0 = 0.5) */
    PG_Color tun_wall;                                       /* tunnel wall tint (0,0,0 = none)                                   */
    float shimmer;                                           /* 0..1 sun glitter on the water beside the road (world_atmo.c)      */
    PG_Color haze;                                           /* colour of far layers, 0 = fog colour                              */
    int   grade;                                             /* WG_*: a time-of-day preset that fills every field left at zero       */
} WTheme;
enum { WG_NONE, WG_DAY, WG_DUSK, WG_NIGHT, WG_DAWN };
enum { WW_CLEAR, WW_RAIN, WW_SNOW, WW_DUST, WW_FOG };
const WTheme *w_theme(void);
const WTheme *w_theme_now(void);                             /* the theme at the player (a blend on a link route); render-time uses */
void  w_theme_grade(WTheme *out, int grade);                     /* the complete preset of a time of day (day, dusk, night, dawn) */
void  w_theme_of_index(WTheme *out, int index);              /* a legacy theme as a WTheme */
void  w_theme_link(const WTheme *b, float s_join, float half, int reversed);   /* link route: blend from the first leg's theme to b around s_join */
int   w_theme_follow(float s);                               /* per frame; 1 = the blend moved (recolour the sky) */
void  w_theme_set(int index);
void  w_theme_use(const WTheme *t);                         /* a location brings its own theme */
void  w_world_prepare(void);                                 /* after the track data exist: lamp table                         */
int   w_lamp_count(void);
float w_lamp_s(int k);
int   w_lamp_on(int k);
float w_pool(float s, float d);                              /* lamp pool 0..1 at a road position                               */
PG_Color w_shade(float s, float d, float mul);               /* baked vertex colour = base + pools, times mul                    */
PG_Color w_shade_paint(float s, float d, float mul);

/* scenery segments are built / freed with the track's lazy segment cache (scenery.c) */
void br_scenery_build_seg(int seg);
void br_scenery_free_seg(int seg);

/* ---------------------------------------------------------------- track helpers shared with scenery.c (track.c) */
int  w_track_theme(void);
int  w_track_region(void);
float w_track_snow(void);
int   w_track_inland(void);                                   /* the loaded definition is an inland location (track.c) */
int  w_track_ground_mat(int side_type, float y_avg, int base_mat);   /* snow substitution */

#endif
