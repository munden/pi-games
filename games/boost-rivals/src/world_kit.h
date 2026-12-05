/* world_kit.h - internals of the prop kit (world_kit.c: placement + emission, world_kit_geo.c: geometry helpers,
 * world_kit_props.c / world_kit_nat.c: the builders).  A prop builder gets a KCtx, builds into the meshes of the sheets its
 * roles live on and never allocates: the mesh builders are the shared per-segment BR_MBs. */
#ifndef WORLD_KIT_H
#define WORLD_KIT_H

#include "loc.h"

typedef struct {
    BR_MB *mb[SC_N];          /* category meshes (only SC_KA0..SC_KD1 are used)                                                   */
    PG_V3 o;                  /* foot point on the ground                                                                         */
    PG_V3 U, W;               /* U: away from the road (horizontal unit), W: along the direction of the route (horizontal unit)   */
    float ylo;                /* lowest ground under the footprint (<= o.y)                                                       */
    float s, d;               /* where it stands (for the baked light)                                                            */
    int   side, lod, var;
    uint32_t seed;
    float p0, scale;          /* size parameter (floors, height ...) and a free scale                                              */
    PG_Color base;            /* baked light at the foot (theme + lamp pools)                                                      */
    const WPal *pal;
    float rd;                 /* half width of the road on this side (distance from the centre line to the barrier), for overheads */
    PG_V3 R;                  /* unit vector from the foot to the road centre line (horizontal), for RF_ROAD props                 */
    float lat;                /* distance of the foot from the centre line                                                         */
} KCtx;

typedef struct {
    const char *name;
    void (*build)(KCtx *c);
    float radius;             /* horizontal radius for the dry culling and the landmark scale (m)                                  */
    unsigned flags;
} KPropDef;
extern const KPropDef K_PROPS[KP_COUNT];

/* geometry (world_kit_geo.c) */
PG_V3 kp(const KCtx *c, float x, float y, float z);                       /* local: x away from the road, y up, z along the route */
float kr(const KCtx *c, int k);                                           /* deterministic random 0..1 of this instance, channel k */
PG_Color kcol(const KCtx *c, float mul);
BR_MB *kmb(const KCtx *c, int role);
void  kquad(KCtx *c, int role, PG_V3 a, PG_V3 b, PG_V3 cc, PG_V3 d, float mul, PG_V3 hint, int two);  /* a b c d: bottom-left, bottom-right, top-right, top-left */
void  kquad_crop(KCtx *c, int role, PG_V3 a, PG_V3 b, PG_V3 cc, PG_V3 d, float fu, float fv, float mul, PG_V3 hint, int two);
/* a vertical wall between two local plan points, tiled with the texture of `role` (tw x th metres per tile, 0 = one stretched tile) */
void  kwall(KCtx *c, int role, float x0, float z0, float x1, float z1, float y0, float y1, float tw, float th, float mul, int two);
void  kbox(KCtx *c, int role_side, int role_top, float cx, float cz, float hx, float hz, float y0, float y1, float tw, float th, float mul, int sides_mask);
void  kroof_flat(KCtx *c, int role, float cx, float cz, float hx, float hz, float y, float mul);
void  kroof_hip(KCtx *c, int role, float cx, float cz, float hx, float hz, float y, float h, float ridge, float mul);
void  kroof_gable(KCtx *c, int role, int wall_role, float cx, float cz, float hx, float hz, float y, float h, float mul);
void  kprismv(KCtx *c, int role, float x, float z, float y0, float y1, float ra, float rb, int n, float mul, int cap);
void  kprism_a(KCtx *c, int role, PG_V3 a, PG_V3 b, float ra, float rb, int n, float mul, int cap);
void  kcards(KCtx *c, int role, float cx, float cz, float y0, float w, float h, float yaw, float mul, int n);
void  kskirt(KCtx *c, float cx, float cz, float hx, float hz, float y_top);        /* concrete skirt from the lowest ground to y_top */

/* round two builders (world_kit_more.c) */
void kx_hangar(KCtx *c);
void kx_tank(KCtx *c);
void kx_piperack(KCtx *c);
void kx_column(KCtx *c);
void kx_flare(KCtx *c);
void kx_lighttower(KCtx *c);
void kx_reefers(KCtx *c);
void kx_grainelev(KCtx *c);
void kx_ctower(KCtx *c);
void kx_mast(KCtx *c);
void kx_ferris(KCtx *c);
void kx_toll(KCtx *c);
void kx_ship(KCtx *c);
void kx_damwall(KCtx *c);
void kx_susptower(KCtx *c);
void kx_interchange(KCtx *c);
void kx_aircraft(KCtx *c);
void kx_runwaylights(KCtx *c);
void kx_windsock(KCtx *c);
void kx_farmfence(KCtx *c);
void kx_field(KCtx *c);
void kx_railtrack(KCtx *c);
void kx_grandstand(KCtx *c);
void kx_petrol(KCtx *c);
void kx_chalet(KCtx *c);
void kx_barn(KCtx *c);
void kx_archrib(KCtx *c);
void kx_birch(KCtx *c);
void kx_jungle(KCtx *c);
void kx_dead(KCtx *c);
void kx_cactus(KCtx *c);
void kx_scree(KCtx *c);
void kx_canyonwall(KCtx *c);
void kx_snowbank(KCtx *c);
void kx_icewall(KCtx *c);
void kx_waterfall(KCtx *c);
void kx_lava(KCtx *c);
void kx_canopy(KCtx *c);
void kx_portal_rock(KCtx *c);
void kx_portal_conc(KCtx *c);
void kx_portal_brick(KCtx *c);
void kx_gallery(KCtx *c);
void kx_railbridge(KCtx *c);
void kx_train(KCtx *c);
void kx_turbine(KCtx *c);

#define KU(role)   lt_uv(role)

/* ---- the extension mechanism (one for every region kit).  A region file serves a block of prop ids above the shared catalogue:
 *       static const KPropDef *my_lookup(int id) { ... }                  (NULL for an id it does not own)
 *       KIT_EXT(my_kit, MY_FIRST_ID, MY_SPAN, my_lookup);
 * KIT_EXT puts a descriptor in the linker section "br_kit_ext"; world_kit.c walks that section (__start/__stop), so a region file needs no
 * hook, no weak symbol and no edit in world_kit.c, and a build without the file simply has no such props.  Ids stay below KP_ID_END. */
typedef struct { int id0, span; const KPropDef *(*lookup)(int id); } KitExt;
#define KIT_EXT(sym, id0_, span_, fn_) static const KitExt sym __attribute__((used, section("br_kit_ext"))) = { (id0_), (span_), (fn_) }
enum { KP_ID_END = 320 };
#endif
