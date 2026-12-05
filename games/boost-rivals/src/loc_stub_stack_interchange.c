/* loc_stub_stack_interchange.c - placeholder for Stack Interchange (Iron Basin).  The region builder DELETES this file when loc_stack_interchange.c exists.
 * The symbol is weak: a strong LOC_stack_interchange in loc_stack_interchange.c replaces it at link time, so a forgotten stub is harmless.
 * While it stands, layout index for this location loads a legacy layout of the same region (see world_loc.c). */
#include "loc.h"

const WLoc LOC_stack_interchange __attribute__((weak)) = LOC_STUB("stack-interchange", "Stack Interchange", BR_REGION_CITY);
