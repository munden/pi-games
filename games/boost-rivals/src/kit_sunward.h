/* kit_sunward.h - extra texture painters of the Sunward Coast locations (world_ltex_sunward.c).  Each `.paint` hook of a descriptor repaints a few
 * roles of the shared kit sheets AFTER the stock painters, so the existing props (warehouse walls, roller doors, cliff slabs, fields,
 * canyon walls, tanks, barns) read as this location's own architecture and ground.  No prop geometry lives here: the stock kit is used as is.
 * Everything runs once at load; nothing per frame; all art is procedural and original, no words. */
#ifndef KIT_SUNWARD_H
#define KIT_SUNWARD_H

#include "loc.h"

void sw_paint_gull(struct WLTex *lt, const WPal *pal);        /* whitewashed stone, harbour doors, pale limestone cliff           */
void sw_paint_terracotta(struct WLTex *lt, const WPal *pal);  /* vineyard rows, ochre terraces, farm stone                         */
void sw_paint_quarry(struct WLTex *lt, const WPal *pal);      /* limestone benches, cement panels, orange machine paint          */
void sw_paint_canal(struct WLTex *lt, const WPal *pal);       /* old stone blocks, plaster, timber doors                         */
void sw_paint_marina(struct WLTex *lt, const WPal *pal);      /* dockside warehouses: ribbon windows, roller doors              */

#endif
