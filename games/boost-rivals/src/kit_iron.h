/* kit_iron.h - the Iron Basin additions: per-location texture painters (world_ltex_iron.c).  The five Iron Basin locations
 * (loc_skyline_loop.c, loc_stack_interchange.c, loc_refinery_mile.c, loc_airfield_run.c, loc_silo_plains.c) hand these to
 * WLoc.paint; they repaint roles of the shared sheets after the palette pass, inside the same texture budget (no new sheets). */
#ifndef KIT_IRON_H
#define KIT_IRON_H

#include "loc.h"

void iron_paint_skyline(WLTex *lt, const WPal *pal);
void iron_paint_stack(WLTex *lt, const WPal *pal);
void iron_paint_refinery(WLTex *lt, const WPal *pal);
void iron_paint_airfield(WLTex *lt, const WPal *pal);
void iron_paint_silo(WLTex *lt, const WPal *pal);

#endif
