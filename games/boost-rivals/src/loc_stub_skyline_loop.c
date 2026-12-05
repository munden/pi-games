/* loc_stub_skyline_loop.c - placeholder for Skyline Loop (Iron Basin).  The region builder DELETES this file when loc_skyline_loop.c exists.
 * The symbol is weak: a strong LOC_skyline_loop in loc_skyline_loop.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_skyline_loop __attribute__((weak)) = LOC_STUB("skyline-loop", "Skyline Loop", BR_REGION_CITY);
