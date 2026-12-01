/* wizard-smash shared declarations. Everything is a convex polyhedron (Poly): it can be drawn,
 * collided and sliced by a plane with the same data. */
#ifndef WS_H
#define WS_H
#include "pg3d.h"

#define MAXF   112         /* faces per polyhedron */
#define MAXFV  20          /* vertices per face */
#define MESH_NV 760
#define MESH_NI 1900

typedef struct { PG_V3 p, n; float u, v; } FV;
typedef struct { int n; FV v[MAXFV]; } Face;
typedef struct { int nf; Face f[MAXF]; } Poly;

enum { M_CRATE, M_BARREL, M_STONE, M_OBELISK, M_CRYSTAL, M_PUMPKIN, M_PLANK, M_URN, M_BRICK, M_ICE, M_COUNT };

/* geom.c */
void poly_box(Poly *P, float hx, float hy, float hz, float bevel);
void poly_lathe(Poly *P, int n, const float (*prof)[2], int np, int flat, float rot);   /* profile (r,y) bottom to top; r=0 allowed at ends */
int  poly_split(const Poly *src, PG_V3 n, float d, Poly *pos, Poly *neg);              /* n.x = d plane; pos = n.x > d side */
void poly_props(const Poly *P, float *vol, PG_V3 *centroid);
void poly_shift(Poly *P, PG_V3 by);
int  poly_to_mesh(const Poly *P, PG_Mesh *m);                                          /* 0 if it does not fit */
extern PG_V3 g_cutpts[64];
extern int   g_ncut;

/* paint.c */
typedef struct {
    PG_Tex mat[M_COUNT];
    PG_Tex floor[3], brick, arch, rune, pool, ring, swirl, cloth, gold, lava, steel, moonglow;
    SDL_Texture *ico_ice, *ico_fire, *ico_cut, *ico_hole, *ico_build;
} Tex;
void paint_all(SDL_Renderer *r, Tex *t);
void paint_free(Tex *t);
#endif
