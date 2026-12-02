/* scene.h - private to scene.c / venues.c: occluders, baked parts and the ray caster. */
#ifndef MS_SCENE_H
#define MS_SCENE_H
#include "ms.h"

typedef struct { PG_V3 lo, hi; PG_Color alb; } Occ;
typedef struct { PG_V3 c; float r; PG_Color alb; } OccS;
typedef struct { PG_V3 pos; PG_Color col; float rad; float k[NK]; } Lamp;
typedef struct { PG_V3 c; float hw, hh; } Pane;

typedef struct Part {
    PG_Mesh *m;
    PG_Tex tex; unsigned flags; PG_Color tint;
    int nn, cap_n; PG_V3 *pos, *nrm;       /* light nodes */
    PG_Vertex *bv; uint16_t *bi; int nv, ni, cap_v, cap_i;
    uint16_t *vnode;
    uint8_t *lit;                          /* nn * NK * 3 */
    bool after_floor;                      /* drawn with the floor overlay (rugs, decals) */
    bool is_floor;
} Part;

#define MAXPARTS 48
#define MAXOCC   64
#define MAXSPH   24
#define MAXLAMP  6
#define MAXPANE  16
typedef struct Venue {
    Part *parts[MAXPARTS]; int np;
    Occ occ[MAXOCC]; int no;
    OccS sph[MAXSPH]; int ns;
    Lamp lamp[MAXLAMP]; int nl;
    Pane pane[MAXPANE]; int npane;
    PG_Mesh *floor_base;
    int floor_part;
    float reflect;
    int cursor, total_v;
    float shaft_scale;
} Venue;

Part *part_new(Venue *v, PG_Tex tex, unsigned flags);
/* grid of nu x nv cells on the plane through O spanned by unit vectors U,V; tile = cells per texture repeat (0: stretch over the grid).
 * holes = quads of cell ranges {i0,j0,i1,j1} that are left open. */
void part_grid(Part *p, PG_V3 O, PG_V3 U, PG_V3 V, int nu, int nv, float du, float dv, int tile, const int *holes, int nh);
void part_box(Part *p, PG_V3 lo, PG_V3 hi, float cell, bool bottom);
void part_mesh(Part *p, const PG_Mesh *m, const PG_M4 *mm, PG_Color tint);   /* every vertex becomes a light node */
void part_finish(Part *p);
void venue_occ_box(Venue *v, PG_V3 lo, PG_V3 hi, PG_Color alb);
void venue_occ_sph(Venue *v, PG_V3 c, float r, PG_Color alb);
void venue_bake(Venue *v);
void venue_blend(Venue *v, float day, bool all);
Part *venue_box(Venue *v, PG_V3 lo, PG_V3 hi, PG_Tex tex, float cell, unsigned flags, PG_Color alb, bool occ, bool bottom);
PG_V3 sun_from(float az_deg, float el_deg);

#endif
