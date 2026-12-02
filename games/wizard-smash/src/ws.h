/* wizard-smash shared declarations. Everything physical is a convex polyhedron (Poly): it can be drawn,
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

/* physical materials first (they index DENS[] and the material textures), then environment textures */
enum {
    M_CRATE, M_BARREL, M_STONE, M_CRYSTAL, M_PUMPKIN, M_PLANK, M_URN, M_BRICK, M_ICE,
    M_LOGWALL, M_LOG, M_PLASTER, M_TIMBER, M_SHINGLE, M_THATCH, M_TILE, M_SLATE, M_WINDOW, M_DOOR, M_IRON, M_GRATE,
    M_HAY, M_AWNING, M_BOOKS, M_SACK, M_SNOW, M_BANNER, M_GOLD, M_LEAF,
    M_COUNT,
    E_GRASS = M_COUNT, E_COBBLE, E_DIRT, E_FLAG, E_DOCK, E_SNOW, E_WATER, E_WHEAT, E_ROCK, E_FLOORW, E_PINE, E_WIN,
    TX_COUNT
};

/* uv modes for Poly texturing (geom.c): which way the texture runs over each face */
enum { UV_WALL, UV_LONGV, UV_LONGU, UV_FIT_Q, UV_FIT_HALF };

/* geom.c */
void poly_box(Poly *P, float hx, float hy, float hz, float bevel, int uvmode, uint32_t seed);
void poly_prism(Poly *P, const float (*pts)[2], int n, float hz, int uvmode, uint32_t seed);   /* convex polygon in XY, extruded +-hz */
void poly_lathe(Poly *P, int n, const float (*prof)[2], int np, int flat, float rot);   /* profile (r,y) bottom to top; r=0 allowed at ends */
int  poly_split(const Poly *src, PG_V3 n, float d, Poly *pos, Poly *neg);              /* n.x = d plane; pos = n.x > d side */
void poly_props(const Poly *P, float *vol, PG_V3 *centroid);
void poly_shift(Poly *P, PG_V3 by);
int  poly_to_mesh(const Poly *P, PG_Mesh *m);                                          /* 0 if it does not fit */
extern PG_V3 g_cutpts[64];
extern int   g_ncut;

/* ------------------------------------------------------------------ areas (areas.c) */
enum { K_BOX, K_PRISM, K_LATHE };
enum { LV_CYL, LV_BARREL, LV_URN, LV_POT, LV_PUMPKIN, LV_BALL, LV_CONE, LV_FRUSTUM, LV_BOTTLE, LV_BOWL, LV_CRYSTAL, LV_DOME, LV_COUNT };

/* one physical piece of an area: shape, material and world pose (centre + orientation axes) */
typedef struct {
    uint8_t kind, mat, uvmode, lv, nside, spin, mount, rsv;
    PG_Color tint;
    PG_V3 p, ax, ay, az;
    float a, b, c, d, bev;          /* box: half extents a,b,c.  lathe: radius a, half height b, top radius d.  prism: half depth c */
    float pt[6][2]; int npt;        /* prism polygon (CCW) */
    float glow; PG_Color gcol;      /* optional outdoor lamp glow (sprite size, colour) */
    PG_V3 sc, sax;                  /* spin centre / axis (windmill sails) */
} Piece;

/* a static (non-physical) scenery prop: far houses, trees, hills, water, sun... drawn in the background pass */
enum { PR_BOX, PR_SPHERE, PR_CONE, PR_CYL, PR_GABLE, PR_DECAL, PR_SPRITE, PR_GLOW, PR_SHIMMER, PR_STAR };
typedef struct { uint8_t kind, tex, flags; PG_Color col; float x, y, z, sx, sy, sz, ry; } Prop;
#define PRF_UNLIT 1
#define PRF_NOFOG 2
#define PRF_TWINK 4

enum { GP_SPLOTCH, GP_PATH, GP_BANDZ, GP_BANDX, GP_RING };
typedef struct {
    const char *name;
    PG_Color sky_top, sky_bot, fog; float fog0, fog1;
    PG_V3 ldir; PG_Color lkey, lamb, lgnd;
    float eye[3], tgt[3], fov;
    uint8_t gtex[3], gpat; PG_Color gtint;
    float gx, gz;                   /* ground pattern centre */
} AreaInfo;

#define MAXPIECE 128
#define MAXPROP  160
int  area_count(void);
const AreaInfo *area_info(int n);
int  area_make(int n, Piece *pc, int maxp, Prop *pr, int *npr, int maxpr);              /* returns the piece count */

/* ------------------------------------------------------------------ textures (paint.c) */
typedef struct {
    PG_Tex t[TX_COUNT];
    PG_Tex rune, pool, ring, swirl, cloth, gold, lava, steel, moonglow;
    PG_Tex disc, halo;                           /* black hole: accretion disc streaks, ring-shaped bloom */
    SDL_Texture *ico[4], *ico_area;
} Tex;
void paint_all(SDL_Renderer *r, Tex *t);
void paint_free(Tex *t);

/* ------------------------------------------------------------------ black hole drawing (hole.c) */
typedef struct {
    PG_V3 p;                 /* centre */
    float rh;                /* event-horizon radius (world px) */
    float t;                 /* age, seconds */
    PG_V3 X, N, W;           /* disc frame: X = screen right, N = disc normal, W = in-plane toward the far side */
    PG_V3 U, F;              /* camera up and view direction */
} HoleView;
void hole_frame(PG_V3 eye, PG_V3 fwd, PG_V3 right, PG_V3 up, PG_V3 p, PG_V3 *X, PG_V3 *N, PG_V3 *W, PG_V3 *U, PG_V3 *F);
void hole_init(const Tex *t);
void hole_shutdown(void);
void hole_draw(const HoleView *h);                              /* horizon sphere + disc + lensed halo + photon ring */
void hole_shock(PG_V3 p, PG_V3 X, PG_V3 W, float age, float life, float radius);
#endif
