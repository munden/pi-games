/* loc_stub_gull_head.c - placeholder for Gull Head (Sunward Coast).  The region builder DELETES this file when loc_gull_head.c exists.
 * The symbol is weak: a strong LOC_gull_head in loc_gull_head.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_gull_head __attribute__((weak)) = LOC_STUB("gull-head", "Gull Head", BR_REGION_COAST);
