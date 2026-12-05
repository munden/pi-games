/* loc_stub_fjord_shelf.c - placeholder for Fjord Shelf (Frost and Wild).  The region builder DELETES this file when loc_fjord_shelf.c exists.
 * The symbol is weak: a strong LOC_fjord_shelf in loc_fjord_shelf.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_fjord_shelf __attribute__((weak)) = LOC_STUB("fjord-shelf", "Fjord Shelf", BR_REGION_MOUNTAIN);
