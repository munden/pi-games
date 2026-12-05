/* loc_stub_terracotta_hills.c - placeholder for Terracotta Hills (Sunward Coast).  The region builder DELETES this file when loc_terracotta_hills.c exists.
 * The symbol is weak: a strong LOC_terracotta_hills in loc_terracotta_hills.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_terracotta_hills __attribute__((weak)) = LOC_STUB("terracotta-hills", "Terracotta Hills", BR_REGION_COAST);
