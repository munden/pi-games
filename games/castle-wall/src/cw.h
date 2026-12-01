/* castle-wall shared declarations: painted textures and icons (paint.c). */
#ifndef CW_H
#define CW_H
#include "pg3d.h"

typedef struct {
    PG_Tex stone, glacis, walk, grass[3], farfield, mount, hills, treeline, cloud[2], tree, ring, rock, bomb, leather, banner, metal,
           shield, plank, roof, log, torchpost;
    PG_Tex skin[4], head[4], cloth[4];           /* per family: goblin, armoured goblin, troll, giant */
    SDL_Texture *ico_rock, *ico_bomb, *ico_wall, *ico_play, *ico_star, *ico_flag, *ico_hand, *ico_crack;
} Tex;

void paint_all(SDL_Renderer *r, Tex *t);
void paint_free(Tex *t);
#endif
