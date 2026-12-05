/* loc_stub_refinery_mile.c - placeholder for Refinery Mile (Iron Basin).  The region builder DELETES this file when loc_refinery_mile.c exists.
 * The symbol is weak: a strong LOC_refinery_mile in loc_refinery_mile.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_refinery_mile __attribute__((weak)) = LOC_STUB("refinery-mile", "Refinery Mile", BR_REGION_CITY);
