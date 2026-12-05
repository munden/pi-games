/* loc_stub_cinder_rim.c - placeholder for Cinder Rim (Frost and Wild).  The region builder DELETES this file when loc_cinder_rim.c exists.
 * The symbol is weak: a strong LOC_cinder_rim in loc_cinder_rim.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_cinder_rim __attribute__((weak)) = LOC_STUB("cinder-rim", "Cinder Rim", BR_REGION_MOUNTAIN);
