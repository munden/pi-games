/* loc_stub_old_canal_town.c - placeholder for Old Canal Town (Sunward Coast).  The region builder DELETES this file when loc_old_canal_town.c exists.
 * The symbol is weak: a strong LOC_old_canal_town in loc_old_canal_town.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_old_canal_town __attribute__((weak)) = LOC_STUB("old-canal-town", "Old Canal Town", BR_REGION_COAST);
