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
PG_Tex art_ball(int variant);   /* 0 steel, 1 red, 2 teal, 3 orange, 4 violet, 5 beach */
PG_Tex art_block(int variant);  /* 0 crate, 1 domino, 2 tyre, 3 toy car */
PG_Tex art_beam(void);          /* catwalk / ramp piece */
PG_Tex art_belt(void);          /* conveyor slat */
PG_Tex art_steel(void);         /* pegs, pipes, hubs (horizontal rings) */
PG_Tex art_bumper(void);
PG_Tex art_pad(void);           /* trampoline top */
PG_Tex art_cog(void);
PG_Tex art_tank(void);
PG_Tex art_lift(void);          /* lift shaft back plate */
PG_Tex art_chime(void);         /* brass bar */
PG_Tex art_sub(PG_Tex sheet, int slot, int cols, int rows);

/* icons (tool buttons and gadget pictures), sheets painted once */
enum { IC_BALL0, IC_BALL1, IC_BALL2, IC_SAND, IC_BLOCK0, IC_BLOCK1, IC_BLOCK2, IC_BLOCK3,
       IC_FAN, IC_TRAMP, IC_BUMPER, IC_SPINNER, IC_MAGNET, IC_POPPER, IC_DRAW, IC_BALLOON,
       IC_HAND, IC_ERASE, IC_BIN, IC_ARROW, IC_COUNT };
void art_icons_init(void);
PG_Tex art_icon(int id);
void art_signs_init(void);      /* zone pictograms 0..5 */
PG_Tex art_sign(int i);
void art_mach_init(void);       /* 0 rocket body, 1 button top, 2 drum skin, 3 brass */
PG_Tex art_mach(int i);
#endif
