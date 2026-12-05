/* loc_stub_airfield_run.c - placeholder for Airfield Run (Iron Basin).  The region builder DELETES this file when loc_airfield_run.c exists.
 * The symbol is weak: a strong LOC_airfield_run in loc_airfield_run.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_airfield_run __attribute__((weak)) = LOC_STUB("airfield-run", "Airfield Run", BR_REGION_CITY);
