/* world.h - private header of the world modules (track.c, scenery.c, world_*.c).  Not part of the shared contract: nothing
 * outside the T2 files includes it.  The public API of the world lives in the T2 block at the end of br.h. */
#ifndef WORLD_H
#define WORLD_H

#include "br.h"

#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- track tables (world_tracks.c, generated) */
typedef struct { float s, y, m; } WKnot;                    /* elevation knot: s (m), height above the sea (m), slope dy/ds    */
typedef struct { int flag; float s0, s1; } WFeat;           /* BR_TF_* range                                                   */
typedef struct { float s0, s1; int left, right; } WSide;    /* BR_SIDE_* override over a range                                  */
typedef struct {
    const char *id;                                         /* "coast-a" ...                                                   */
    int region, theme, traffic_class;                       /* BR_REGION_*, index into the themes, 0 rural / 1 city             */
    int ncp; const float (*cp)[2];                          /* closed B-spline control polygon, map metres (x east, y north)    */
    int nkn; const WKnot *kn;                               /* periodic elevation knots                                         */
    int nft; const WFeat *ft;
    int nsd; const WSide *sd;
    int side_l, side_r;                                     /* default sides                                                    */
    float start_off;                                        /* s = 0 is this many metres along the polygon (start line)         */
    float snow_y;                                           /* snow above this height (0 = none)                                 */
} WTrackDef;
extern const WTrackDef W_TRACKS[];
extern const int W_NTRACKS;

/* ---------------------------------------------------------------- textures (world_tex.c) */
enum { W1_ASPHALT, W1_WHITE, W1_YELLOW, W1_DBL, W1_KERB, W1_BARRIER, W1_JERSEY, W1_CONCRETE, W1_TUNNEL, W1_LAMP, W1_GRAVEL, W1_COUNT };
enum { W2_GRASS, W2_ROCK, W2_SAND, W2_CLIFF, W2_HILL, W2_PAVE, W2_SNOW, W2_GRAVEL, W2_FOREST, W2_DAM, W2_WATER, W2_CITY, W2_SEA,
       W2_VALLEY, W2_SNOWROCK, W2_CUT, W2_COUNT };
enum { WS_NEON0, WS_NEON1, WS_NEON2, WS_NEON3, WS_NEON4, WS_NEON5, WS_NEON6, WS_NEON7,
       WS_PICT_RIGHT, WS_PICT_LEFT, WS_PICT_TUNNEL, WS_PICT_ESS, WS_PICT_DOWN, WS_PICT_BRIDGE, WS_PICT_WAVES, WS_PICT_PEAKS, WS_COUNT };
enum { WB_COUNT = 8 };                                       /* facade variants */
enum { WK_STARS, WK_SKYLINE, WK_RIDGE, WK_COUNT };           /* backdrop strips */
typedef struct { PG_Tex w1, w2, bld, sgn, sky; } WTex;
int         w_tex_init(void);                                /* idempotent */
const WTex *w_tex(void);
BR_UV w1_uv(int id);
BR_UV w2_uv(int id);
BR_UV wb_uv(int variant);
BR_UV ws_uv(int id);
BR_UV wk_uv(int id);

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
} WTheme;
const WTheme *w_theme(void);
void  w_theme_set(int index);
void  w_world_prepare(void);                                 /* after the track data exist: lamp table                         */
int   w_lamp_count(void);
float w_lamp_s(int k);
int   w_lamp_on(int k);
float w_pool(float s, float d);                              /* lamp pool 0..1 at a road position                               */
PG_Color w_shade(float s, float d, float mul);               /* baked vertex colour = base + pools, times mul                    */

/* ---------------------------------------------------------------- track helpers shared with scenery.c (track.c) */
int  w_track_theme(void);
int  w_track_region(void);
float w_track_snow(void);
int  w_track_ground_mat(int side_type, float y_avg, int base_mat);   /* snow substitution */

#endif
