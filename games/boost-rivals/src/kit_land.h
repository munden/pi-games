/* kit_land.h - the landmark kit (world_kit_land.c): the big, bespoke silhouettes that tell one location from another from far away.
 * Prop ids live in their own block above the shared catalogue and the frost kit (KPX_LAND0 and up) and reach world_kit.c through KIT_EXT
 * (world_kit.h).  They are meant for WLandmark entries (baked into the backdrop mesh, seen from the whole lap) but work as rule props too.
 * Parameters: p0 = height / size in metres (0 = the prop's default), scale = free multiplier, var = variant, see each id. */
#ifndef KIT_LAND_H
#define KIT_LAND_H

#include "world_kit.h"

enum { KPX_LAND0 = 256, KPX_LAND_SPAN = 32 };
enum {
    KPL_LIGHTHOUSE = KPX_LAND0, /* striped tapering tower, gallery, lantern, keeper's house on a rock plinth (var 0 red bands, 1 white and blue bands) */
    KPL_WINDMILL,               /* stone tower mill with a tiled cap and four lattice sails facing the road                                          */
    KPL_BELLTOWER,              /* campanile: brick shaft, arched belfry, tiled pyramid roof, and a small chapel at its foot                         */
    KPL_CEMENTWORKS,            /* tall striped stack, rotary kiln on piers, cyclone tower, silos and a conveyor gallery                              */
    KPL_EXCAVATOR,              /* a giant mining excavator, boom raised, bucket over the pit edge                                                   */
    KPL_LOCK,                   /* canal lock: stone chamber with water, mitre gates, balance beams and a lock keeper's cottage                      */
    KPL_MILL,                   /* canal mill: brick mill house, hoist gable, chimney and a big water wheel                                          */
    KPL_STACK,                  /* the four-level stack interchange: four crossing decks on piers, loop ramps between them                           */
    KPL_END
};

#endif
