/* roll-up: shared declarations. See README.md. */
#ifndef ROLLUP_H
#define ROLLUP_H

#include "pg3d.h"

/* ---- world layout (world units; the ball starts with radius 1) ---- */
#define WORLD_HALF   1280.0f      /* playfield is +-WORLD_HALF in x and z */
#define NZONES       5
#define MAX_TYPES    64
#define MAX_OBJS     12000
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
    PG_Mesh *mid[3];              /* the same object built from coarser spheres/cylinders/rings: older things on the clump */
    int   tris[3], lodtris[3], midtris[3];
    float halfh;                  /* half height / size (object rests on the ground) */
    float foot;                   /* footprint radius / size */
    float tallness;
    int   anim;                   /* 0 = stays put; otherwise a CR_* animal that walks about (see main.c) */
} TypeInfo;

/* animals: they walk about, hurry away once the ball can roll them up, and wiggle on the ball */
enum { CR_NONE, CR_MOUSE, CR_CHICK, CR_PUPPY, CR_SHEEP, CR_COW, CR_ELEPHANT, CR_COUNT };

extern TypeInfo g_types[MAX_TYPES];
extern int      g_ntypes;
extern PG_Tex   g_sheet[3];
extern PG_Tex   g_ground[NZONES];
extern PG_Tex   g_tex_ball, g_tex_junk, g_tex_arrow, g_tex_ring;
extern PG_Mesh *g_mesh_ball, *g_mesh_ball_lo, *g_mesh_cell, *g_mesh_hill, *g_mesh_torus_ring;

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
bool world_blocked(float x, float z, float foot, float s);   /* would a walker of size s overlap a much bigger thing? */

/* things that move: walking animals, and items that popped off the ball after a hard bump */
#define MAX_MOVERS 260
#define MAX_LOOSE   24
enum { MV_CRITTER, MV_LOOSE };
typedef struct {
    float x, y, z, vx, vy, vz, s;
    float yaw, tyaw, spd, want, gait, timer, age;
    float m[9];                   /* loose items: orientation (row-major, local -> world) */
    float ax, ay, az, w;          /* loose items: spin axis and rate */
    uint16_t type;
    uint8_t  var, kind, alive, rest, flee;
} Mover;
extern Mover g_movers[MAX_MOVERS];
extern int   g_nmovers;

/* ---- sound (sound.c) ---- */
void snd_init(void);
void snd_pickup(int size_class);             /* a short bright chirp; small things high, big things low */
void snd_animal(int cr);                     /* each animal's own little voice */
void snd_later(int ticks, PG_Wave w, float f0, float f1, float ms, float vol);
void snd_tick(float roll, bool finale);      /* music: plays while the ball rolls (0..1), fades out when it rests */

#endif
