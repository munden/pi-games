/* roll-up: shared declarations. See README.md. */
#ifndef ROLLUP_H
#define ROLLUP_H

#include "pg3d.h"

/* ---- world layout (world units; the ball starts with radius 1) ---- */
#define WORLD_HALF   1280.0f      /* playfield is +-WORLD_HALF in x and z */
#define NZONES       5
#define MAX_TYPES    64
#define MAX_OBJS     9000
#define GRID_CELL    40.0f
#define GRID_N       64           /* 2*WORLD_HALF / GRID_CELL */
#define PICK_RATIO   0.45f        /* an object sticks if its radius <= PICK_RATIO * ball radius */

/* ---- object types (art.c) ---- */
typedef struct {
    const char *name;
    float size;                   /* bounding radius in world units */
    int   zone, count, variants;  /* home zone, number of instances in it, mesh variants */
    int   sheet;                  /* which painted texture sheet */
    /* filled by art_init */
    PG_Mesh *mesh[3], *lod[3];
    int   tris[3], lodtris[3];
    float halfh;                  /* half height / size (object rests on the ground) */
    float foot;                   /* footprint radius / size */
    float tallness;
} TypeInfo;

extern TypeInfo g_types[MAX_TYPES];
extern int      g_ntypes;
extern PG_Tex   g_sheet[3];
extern PG_Tex   g_ground[NZONES];
extern PG_Tex   g_tex_ball, g_tex_arrow, g_tex_ring;
extern PG_Mesh *g_mesh_ball, *g_mesh_cell, *g_mesh_hill, *g_mesh_torus_ring;

void art_init(SDL_Renderer *r);
void art_shutdown(void);
SDL_Texture *art_icon(int i);     /* HUD pictograms 0..7 (goal unlocks), 8 = restart arrow */
int  art_type_by_name(const char *n);

/* ---- world (world.c) ---- */
typedef struct {
    float x, z, s;                /* position, radius */
    float cs, sn;                 /* yaw */
    uint16_t type;
    uint8_t  var, alive;
} Obj;

extern Obj  g_objs[MAX_OBJS];
extern int  g_nobjs;

void world_generate(void);
const uint16_t *world_cell(int cx, int cz, int *count);   /* objects (indices) of a grid cell */
static inline int world_cell_of(float v)
{
    int c = (int)floorf((v + WORLD_HALF) * (1.0f / GRID_CELL));
    return c < 0 ? 0 : c >= GRID_N ? GRID_N - 1 : c;
}
int  world_zone(float x, float z);

#endif
