/* loc_stub_silo_plains.c - placeholder for Silo Plains (Iron Basin).  The region builder DELETES this file when loc_silo_plains.c exists.
 * The symbol is weak: a strong LOC_silo_plains in loc_silo_plains.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_silo_plains __attribute__((weak)) = LOC_STUB("silo-plains", "Silo Plains", BR_REGION_CITY);
