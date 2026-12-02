/* scene.h - procedural picture-book scenes (1920x1080 CPU image). */
#ifndef FF_SCENE_H
#define FF_SCENE_H
#include "person.h"

#define SC_W 1920
#define SC_H 1080
#define N_THEMES 4

typedef struct { float fx, fy;          /* middle of Finn, scene px */
                 float feet_x, feet_y;
                 float bx0, by0, bx1, by1; /* his bounding box, scene px (the hit area) */ } SceneInfo;

void scene_paint(Img *im, int theme, uint32_t seed, SceneInfo *out);

/* ---- internals shared by scenes.c and props.c ---- */
enum { K_PERSON, K_PROP };
typedef struct Ent {
    float x, y, sy, s;                  /* base position, sort key, scale */
    uint8_t kind, type, th;
    uint32_t c1, c2, c3;
    float bw, bh, fw;                   /* half width / height (keep Finn clear), footprint half width (keep people out) */
    Person p;
} Ent;

enum { B_PALM, B_UMB, B_TOWEL, B_CASTLE, B_BALL, B_BOARD, B_HUT, B_CHAIR, B_CRAB, B_DOG, B_GULL, B_CART };
enum { M_STALL, M_CRATE, M_BARREL, M_LAMP, M_FOUNT, M_TREE, M_CARTM, M_PIGEON, M_CAT, M_SACK, M_FLOWERS };
enum { S_PINE, S_SNOWMAN, S_IGLOO, S_SLED, S_MOUND, S_GATE, S_CHALET, S_PENGUIN, S_SKIS, S_DOG };
enum { X_CONSOLE, X_CRATE, X_PIPE, X_DOME, X_ROBOT, X_POD, X_ROCKET, X_ALIEN, X_DRONE, X_DOG };

void prop_render(Img *im, const Ent *e);
void dog_draw(Img *im, float x, float y, float s, uint32_t c1, uint32_t c2, int face);
#endif
