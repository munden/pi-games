/* loc_stub_quarry_run.c - placeholder for Quarry Run (Sunward Coast).  The region builder DELETES this file when loc_quarry_run.c exists.
 * The symbol is weak: a strong LOC_quarry_run in loc_quarry_run.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_quarry_run __attribute__((weak)) = LOC_STUB("quarry-run", "Quarry Run", BR_REGION_COAST);
