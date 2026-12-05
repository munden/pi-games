/* loc_stub_rainforest_spur.c - placeholder for Rainforest Spur (Frost and Wild).  The region builder DELETES this file when loc_rainforest_spur.c exists.
 * The symbol is weak: a strong LOC_rainforest_spur in loc_rainforest_spur.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_rainforest_spur __attribute__((weak)) = LOC_STUB("rainforest-spur", "Rainforest Spur", BR_REGION_MOUNTAIN);
