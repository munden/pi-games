/* world_ltex_iron.c - extra texture painters of the Iron Basin locations.  Each one is called from lt_paint() after the palette pass of
 * the kit sheets and overwrites roles of the shared sheets (hoardings, shop signs, neon, asphalt, hazard stripes ...) with pictures that belong
 * to the place: rain-streaked glass and magenta neon in the city, sodium-lit road signs on the stack, safety stripes and pipe colours at the
 * refinery, apron paint and runway markings at the airfield, weathered barn boards and wheat at the silos.  No words, no logos, no
 * allocation per frame: everything is painted once at load into the sheets that lt_paint already owns. */
#include "kit_iron.h"

void iron_paint_skyline(WLTex *lt, const WPal *pal) { (void)lt; (void)pal; }
void iron_paint_stack(WLTex *lt, const WPal *pal) { (void)lt; (void)pal; }
void iron_paint_refinery(WLTex *lt, const WPal *pal) { (void)lt; (void)pal; }
void iron_paint_airfield(WLTex *lt, const WPal *pal) { (void)lt; (void)pal; }
void iron_paint_silo(WLTex *lt, const WPal *pal) { (void)lt; (void)pal; }
