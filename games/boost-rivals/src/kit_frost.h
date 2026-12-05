/* kit_frost.h - the extension kit of region C, "Frost and Wild" (world_kit_frost.c, world_kit_frost2.c) and the painters of its five
 * locations (world_ltex_frost.c).  Prop ids live above the shared catalogue (KPX_FROST0 and up) and are served to world_kit.c through the KIT_EXT
 * descriptor of world_kit_frost.c; a build without these files simply has no such props.
 *
 * Volumetric builders: every tree is a stack of cones or lobes (no flat cards), every rock mass is a stepped, ledged wall.  Textures are the
 * shared kit roles repainted by each location's paint hook (world_ltex_frost.c): for the five locations the roles that a wilderness does
 * not need (awnings, neon, signs, shop fronts, tram side ...) hold strata, snow needles, bark and so on, see the alias list below. */
#ifndef KIT_FROST_H
#define KIT_FROST_H

#include "world_kit.h"

enum { KPX_FROST0 = 200, KPX_SPAN = 56 };
enum {
    KPX_SPRUCE = KPX_FROST0,   /* volumetric conifer, 4 cone tiers (snow laden in Glacier Pass, dark fir elsewhere)       */
    KPX_PEAK,                  /* mountain: var 0 alpine, 1 volcano (glowing crown), 2 mesa / butte, 3 ice peak           */
    KPX_MASS,                  /* stepped, ledged wall of rock / ice / slate; var picks the texture pair                  */
    KPX_LODGE,                 /* ski lodge: stone base, timber upper floor, gable roof, balcony, chimney                  */
    KPX_GONDOLA,               /* cable car span across the road: two pylons, cable and a cabin (RF_ROAD)                  */
    KPX_LIFTSTATION,           /* lift station building with a wheel                                                       */
    KPX_DELIN,                 /* red-white delineator posts (a short row)                                                */
    KPX_SNOWFENCE,             /* avalanche / snow fence lattice                                                          */
    KPX_PLOUGH,                /* parked snow plough / gritter truck                                                      */
    KPX_STILT,                 /* stilt house over water (fjord fish farm)                                                */
    KPX_TRUCK,                 /* box truck with trailer, parked                                                          */
    KPX_SUSPTOWER2,            /* suspension bridge tower pair with cables toward the next tower (p0 = span, var 0 / 1 = direction) */
    KPX_ROCKNET,               /* rock-fall net gallery over the road (RF_ROAD)                                           */
    KPX_PORTAL_ARCH,           /* round stone tunnel mouth                                                                */
    KPX_PORTAL_TIMBER,         /* timber / steel framed mouth                                                              */
    KPX_ARCHROCK,              /* natural rock arch across the road (RF_ROAD)                                              */
    KPX_HOODOO,                /* sandstone pillars                                                                       */
    KPX_SAGUARO,               /* branched cactus                                                                         */
    KPX_SCRUB,                 /* dry brush, sage                                                                         */
    KPX_JUNIPER,               /* twisted dark conifer                                                                    */
    KPX_WESTFRONT,             /* ghost-town false-front timber building                                                   */
    KPX_HEADFRAME,             /* mine headframe with rail trucks                                                          */
    KPX_LIGHTSHAFT,            /* beams of light in the slot canyon (cut-out cards)                                        */
    KPX_JTREE,                 /* rainforest tree: buttress trunk, three crown lobes, vines                                */
    KPX_FERN,                  /* tree fern / big fern                                                                    */
    KPX_CABIN,                 /* log cabin / camp hut                                                                    */
    KPX_LOGS,                  /* stacked log pile                                                                        */
    KPX_STATION,               /* research station: lit windows, radio mast                                                 */
    KPX_TIMBERRAIL,            /* timber bridge rails and posts (RF_DECK)                                                  */
    KPX_ROPEBRIDGE,            /* a rope bridge across the gorge, beside the road                                          */
    KPX_LAVAROCK,              /* black lava boulders with glowing seams                                                    */
    KPX_STEAM,                 /* steam vent plume (cut-out cards)                                                         */
    KPX_VISITOR,               /* visitor centre with a glass roof                                                          */
    KPX_OBSERVATORY,           /* dome on a drum                                                                          */
    KPX_STAYPYLON,             /* cable-stayed pylon (p0 = span, var 0 / 1 = direction)                                     */
    KPX_SNAG,                  /* burnt dead tree                                                                         */
    KPX_ASHCLOUD,              /* low ash cloud cards                                                                     */
    KPX_CHURCH,                /* village church: stone nave, front tower and a tall spire                                    */
    KPX_FISHRACK,              /* A-frame racks hung with drying fish                                                        */
    KPX_FALLEN,                /* fallen mossy trunk with a root plate                                                     */
    KPX_BUSH,                  /* broad flowering shrub                                                                   */
    KPX_STREAM,                /* a stream glimpse: winding water strip with mossy boulders                                  */
    KPX_FROST_END
};

/* registered with KIT_EXT in world_kit_frost.c (see world_kit.h) */
const KPropDef *kitx_frost(int id);
const KPropDef *kitx_frost2(int id);

/* painters (world_ltex_frost.c): installed as WLoc.paint */
void lf_paint_glacier(struct WLTex *lt, const WPal *p);
void lf_paint_fjord(struct WLTex *lt, const WPal *p);
void lf_paint_redrock(struct WLTex *lt, const WPal *p);
void lf_paint_rainforest(struct WLTex *lt, const WPal *p);
void lf_paint_cinder(struct WLTex *lt, const WPal *p);

/* texture role aliases: the shared roles a wilderness location repaints.  Every painter fills them (same role, different picture) */
#define KRF_NEEDLE   KR_T_CYPRESS    /* 64 x 64 opaque: conifer needles, snow at the top of the tile (cone sides)                  */
#define KRF_LEAF     KR_T_BROAD      /* 64 x 64 opaque: broadleaf / jungle foliage tile                                           */
#define KRF_BARK     KR_BARK
#define KRF_STRATA   KR_CANYON       /* 64 x 32 cliff face with strata                                                            */
#define KRF_STRATA2  KR_CLIFF        /* 64 x 32 second face (darker, wet, mossy)                                                  */
#define KRF_TOP      KR_SAND         /* 32 x 32 ledge top (sand, snow, moss, ash)                                                 */
#define KRF_ROCK     KR_ROCK
#define KRF_WOOD     KR_PLANK        /* 32 x 32 timber planks                                                                     */
#define KRF_LOGWALL  KR_BARN         /* 64 x 32 timber wall (log or board)                                                        */
#define KRF_ROOF     KR_ROOF_METAL   /* 32 x 32 roof: snow / slate / tin                                                          */
#define KRF_WIN      KR_SHOP0        /* 64 x 32: windows row, warm light, shutters (the village front)                            */
#define KRF_WIN2     KR_SHOP1
#define KRF_MIST     KR_T_PALM       /* 64 x 64 alpha: steam, ash and mist plumes, a soft cut-out blob                            */
#define KRF_BEAM     KR_T_BIRCH      /* 64 x 64 alpha: light shafts / net mesh                                                    */

void w2_override(int sheet, PG_Tex t);   /* world_tex_env.c: replace a ground sheet for this location (see lf_ground in world_ltex_frost.c) */

#endif
