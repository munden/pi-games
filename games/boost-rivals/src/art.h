/* art.h - internal header of the T5 art modules (art_veh.c, art_car.c, art_traffic.c, art_hud.c, cars.c, paint.c, fx.c).
 * Nothing here is part of the cross-module contract: other modules use the "T5 additions" block at the end of br.h.
 *
 * A vehicle is described by a table of cross sections (ASec).  Every section is a ring of 8 points around the body:
 *      sill L, flank L, belt L, roof edge L, roof edge R, belt R, flank R, sill R
 * (the roof edge is the edge of the roof in the cabin, the edge of the bonnet / boot deck elsewhere).  Consecutive sections
 * form strips of 7 quads; the quads and strips are assigned to panels (bonnet, boot, bumpers, doors) so they can be hidden
 * and drawn as debris.  All meshes are built once in init; nothing here allocates per frame.
 */
#ifndef ART_H
#define ART_H

#include "br.h"

/* ---------------------------------------------------------------- sheet layout */
typedef struct { int x, y, w, h; } ARect;
typedef struct {
    int w, h;                         /* sheet size in pixels */
    ARect side[2];                    /* left, right flank (viewed from outside, nose at the left on the left flank) */
    ARect top, front, rear;           /* planform (nose at the top), front view, rear view                          */
    ARect rim, tread, dark, floor;    /* 1:1 tiles: wheel face, tyre tread, dark interior (exposed structure), underbody */
    ARect swatch;                     /* a flat patch of the body colour (spoilers, mirrors, trim)                   */
    ARect chrome;                     /* a silver / dark-chrome gradient (exhaust tips, bars, hoops)                 */
} ALayout;
extern const ALayout ART_LAY_CAR;     /* 126x88: race cars (rear 64x36 is the most important island)  */
extern const ALayout ART_LAY_SMALL;   /* 96x64: small traffic (cars, vans, pickup)                    */
extern const ALayout ART_LAY_BIG;     /* 128x64: coach and trucks (long flanks); damage uses the SMALL overlay */

/* ---------------------------------------------------------------- vehicle description */
#define ART_MAXSEC 12
#define ART_NR 9
#define ART_SS 2                           /* the bake and the painters run at ART_SS x ART_SS samples per texel (anti-aliasing) */                      /* ring points: sill L, flank L, belt L, roof edge L, roof centre, roof edge R, belt R, flank R, sill R */
#define ART_MAXAXLE 5
typedef struct { float z, ws, ys, wf, yf, wb, yb, wr, yr; int hard; } ASec;   /* z, then (half width, height) of sill, flank, belt, roof edge */

enum { AP_BONNET, AP_BOOT, AP_FBUMP, AP_RBUMP, AP_DOOR_L, AP_DOOR_R, AP_PANELS };
enum { AW_FL, AW_FR, AW_RL, AW_RR, AW_MAX = 12 };

typedef struct { int r, g, b; } ARGB3;
typedef struct {                       /* one paint scheme */
    uint32_t body, stripe, accent, roof;     /* 0xRRGGBB ; roof 0 = same as body */
    int      mode;                           /* livery: 0 plain, 1 centre stripes, 2 flank stripes, 3 two tone, 4 chevrons, 5 band */
} APaint;

enum { ASTYLE_CAR, ASTYLE_VAN, ASTYLE_PICKUP, ASTYLE_BUS, ASTYLE_BOX, ASTYLE_TRAILER, ASTYLE_TAXI };

typedef struct {
    const char *name;
    int   cls;                         /* 0 compact, 1 sport, 2 super (cars); traffic size class 0.. */
    int   style;                       /* ASTYLE_*: decides painted details */
    const ALayout *lay;
    int   nsec;
    ASec  sec[ART_MAXSEC];
    int   s_cowl, s_roof_f, s_roof_r, s_boot;   /* section indices: windscreen base, roof front, roof rear, rear glass base */
    int   bonnet0, bonnet1, boot0, boot1, door0, door1;   /* strip ranges [a,b); bumpers are strip 0 and the last strip; -1 = none */
    float wheel_r, wheel_w;
    int   nax;                         /* axles */
    float axz[ART_MAXAXLE], axx[ART_MAXAXLE];   /* axle z and wheel centre x (half track) */
    int   wseg;                        /* sides of the wheel at LOD 0 */
    PG_V3 hl, tl;                      /* head lamp and tail lamp centre (x > 0 is the right one) */
    float lamp_w, lamp_h;
    int   wing;                        /* 0 none, 1 low lip, 2 big wing, 3 twin fins */
    int   num;                         /* roundel number */
    int   nvar;                        /* paint variants */
    APaint var[4];
    int   rim_style;
    float roof_scoop;                  /* 0 or z of a roof/bonnet vent */
    float exh_x;                       /* exhaust half spacing (cars) */
    int   lod1_sec[ART_MAXSEC];        /* section indices kept in LOD 1 (-1 terminated) */
    int   glass_dark;                  /* 0 blue-black, 1 green-black */
    float cab_pillar;                  /* metres of pillar margin in the painter */
    int   crisp;                       /* 1 = hard edges at the roof edge (boxy vehicles) */
    int   mirrors;                     /* 1 = door mirrors */
    float glass_end;                   /* z where the side glass ends (0 = default: just behind the roof) */
    /* ---- v2 additions (zero = default) */
    int   tl_style;                    /* tail lamp design: 0 bars, 1 round pair, 2 full-width strip, 3 wrap L, 4 vertical slabs, 5 triple rounds */
    int   hl_style;                    /* head lamp design: 0 wedge, 1 round pair, 2 slim strip, 3 quad */
    float crown;                       /* roof / bonnet / boot crown in metres (0 = 0.035) */
    float plate_y;                     /* number plate centre height (0 = default) */
    int   exh_style;                   /* 0 round pair, 1 oval pair, 2 fat round pair */
    float exh_r;                       /* exhaust tip radius (0 = 0.045) */
    int   grille;                      /* front grille: 0 mesh, 1 slats, 2 big mouth, 3 slim bar */
    int   rear_glass;                  /* 0 = painted (cars); 1 = none (vans, trucks: painted rear doors) */
    float tail_dark;                   /* height of the dark rear valance above the bottom edge (0 = default) */
    int   hoops;                       /* 1 = roll hoops and a dark cockpit instead of a roof (roadster) */
    int   fenders;                     /* 1 = wide shoulder flares */
    int   wing_sec;                    /* section the spoiler / wing stands on (0 = the tail section) */
    int   hmsl;                        /* 1 = high-mounted brake lamp at the top of the rear glass */
} VDef;

typedef struct {
    PG_Mesh *full;                     /* hull + all panels + extras: the normal draw */
    PG_Mesh *hull;                     /* the part that is always there                  */
    PG_Mesh *panel[AP_PANELS];         /* centred on their own centroid (NULL when the vehicle has none) */
    PG_V3    pcentre[AP_PANELS];
    PG_Mesh *inner;                    /* dark filler seen through a missing panel         */
    PG_Mesh *wheel[2];                 /* left, right (outer face first)                   */
    PG_Mesh *lod1;                     /* cheap body                                       */
    PG_Mesh *wheel1[2];                /* cheap wheels                                      */
    struct ATexel *bake[5];            /* surface point behind every texel of every island (painters; freed with the mesh) */
    int      tris_full, tris_wheel, tris_lod1, tris_wheel1, tris_total, tris_total1;
    float    zmin, zmax, hs, wm, hf;   /* projection ranges used for UVs (also by the painter) */
} VMesh;

typedef struct ATexel { float x, y, z; int8_t strip, quad; uint8_t ok, pad; } ATexel;

/* art_veh.c */
void  art_veh_build(const VDef *d, VMesh *out);
void  art_veh_free(VMesh *m);
void  art_veh_bake(const VDef *d, VMesh *m);          /* fills m->bake[] (art_bake.c) */
ARect art_rect(const ALayout *L, int kind);            /* kind: 0 side L, 1 side R, 2 top, 3 front, 4 rear */
int   art_ring_pt(const ASec *s, int i, float crown, float *x, float *y);
float art_crown(const VDef *d, const ASec *s);
ASec art_prof(const VDef *d, float z);
PG_Image *art_veh_paint(const VDef *d, const VMesh *m, int variant);
PG_Image *art_veh_damage_overlay(const ALayout *lay);

/* art_car.c, art_traffic.c: vehicle tables */
int   art_car_count(void);
const VDef *art_car_def(int i);
int   art_traffic_count(void);
const VDef *art_traffic_def(int i);

/* paint.c / cars.c: sheets */
void  art_cars_paint(void);            /* paints every vehicle sheet into the atlas, builds the meshes (init order: after paint_*)   */
void  art_cars_free(void);
const VMesh *art_vmesh(int model);
const VDef *art_vdef(int model);
PG_Tex art_vtex(int model, int paint);
PG_Tex art_damage_tex(int model);

/* art_hud.c */
int   art_hud_init(void);
void  art_hud_shutdown(void);

#endif
