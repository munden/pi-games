/* loc_stub_redrock_canyon.c - placeholder for Redrock Canyon (Frost and Wild).  The region builder DELETES this file when loc_redrock_canyon.c exists.
 * The symbol is weak: a strong LOC_redrock_canyon in loc_redrock_canyon.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_redrock_canyon __attribute__((weak)) = LOC_STUB("redrock-canyon", "Redrock Canyon", BR_REGION_MOUNTAIN);
