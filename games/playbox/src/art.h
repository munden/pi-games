#ifndef ART_H
#define ART_H
#include "pg3d.h"
PG_Tex art_wall(void);
PG_Tex art_fan(void);
PG_Tex art_floor(void);
PG_Tex art_tray(void);
PG_Tex art_slab(void);
PG_Tex art_ramp(void);
PG_Tex art_balloon(void);
PG_Tex art_ball(int variant);   /* 0..4 */
PG_Tex art_block(int variant);  /* 0..3 */
PG_Tex art_icon(int tool);      /* 0 balls 1 blocks 2 sand 3 draw 4 balloons 5 grab 6 eraser 7 clear */
#endif
