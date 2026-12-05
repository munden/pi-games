/* loc_stub_glacier_pass.c - placeholder for Glacier Pass (Frost and Wild).  The region builder DELETES this file when loc_glacier_pass.c exists.
 * The symbol is weak: a strong LOC_glacier_pass in loc_glacier_pass.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_glacier_pass __attribute__((weak)) = LOC_STUB("glacier-pass", "Glacier Pass", BR_REGION_MOUNTAIN);
