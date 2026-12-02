/* ms.h - shared declarations of the music station. */
#ifndef MS_H
#define MS_H
#include "pg3d.h"
#include "synth.h"

#define FY        (-130.0f)       /* floor height in world units */
#define NK        8               /* key times of the baked day: dawn morning noon afternoon golden dusk night predawn */
#define N_VENUES  3
#define DAY_SECONDS 300.0f

/* ------------------------------------------------------------ textures */
enum {
    TX_OAK, TX_DECK, TX_WALNUT, TX_BRICK, TX_PLASTER, TX_STONE, TX_GRASS, TX_RUG, TX_BOOKS, TX_STEEL, TX_DARKWOOD,
    TX_LEAVES, TX_BARK, TX_AMP, TX_FABRIC, TX_BLDG0, TX_BLDG1, TX_WINLIGHT, TX_SHAFT, TX_FUR, TX_POT, TX_PLANT,
    TX_BRASS, TX_PEARL, TX_ROSEWOOD, TX_PADAUK, TX_KALIMBA, TX_IVORY, TX_EBONY, TX_CHROME, TX_PAN, TX_PANFACE,
    TX_ZITHER, TX_DRUMSHELL, TX_DRUMHEAD, TX_BAR_GLOW, TX_CURTAIN, TX_LAMPSHADE, TX_FIRE, TX_PIC0, TX_PIC1, TX_COUNT
};
extern PG_Tex g_tx[TX_COUNT];
void paint_all(void);

/* ------------------------------------------------------------ time of day */
typedef struct {
    PG_V3 sun;                     /* unit vector towards the sun (or moon) */
    PG_Color sun_col; float sun_i;
    PG_Color zen, hor;             /* sky colours */
    float amb, lamp, star, win;    /* ambient scale, practical lights, stars, city windows */
} Key;
extern Key g_keys[NK];
Key key_blend(float day);          /* day 0..1 around the clock */

/* ------------------------------------------------------------ scene (bake.c / venues.c) */
void  scene_init(void);            /* builds and bakes all venues */
void  scene_shutdown(void);
float scene_bake_ms(void);
void  scene_update(int venue, float day);                 /* slice of the per-vertex colour blend */
void  scene_render(int venue, float day, float t, bool refl_pass);   /* backdrop + room + props + life; refl_pass = false */
void  scene_floor(int venue, float day, float t);         /* the glossy floor overlay (after the reflection) */
float scene_reflect(int venue);                           /* floor reflectivity 0..1 */
int   scene_tris_est(int venue);
void  scene_light_instrument(int venue, float day);       /* pg3d_light for the instruments */
void  scene_shadow(int venue, float day, float x, float z, float rx, float rz, float height);   /* soft contact + cast shadow */
void  scene_sky(int venue, float day);
void  scene_props(int venue, float day, float t);        /* shafts, dust, life, bloom (sorted / additive) */

/* ------------------------------------------------------------ instruments (inst.c) */
typedef struct { float x, y, rx, ry; int shape; } Target;   /* world x,y on the z=0 plane; shape 0 = rect, 1 = ellipse */
typedef struct {
    const char *name;
    int  n;                          /* notes (8..10) */
    Target t[MS_NOTES];
    bool drag;                       /* dragging across targets plays them (bars, strings, keys) */
    bool held;                       /* sustained while touching (sax) */
} InstInfo;
extern InstInfo g_inst[I_COUNT];
void  inst_init(void);
void  inst_shutdown(void);
/* anim: hit[i] 0..1 bounce, glow[i] cue 0..1, down[i] currently held */
void  inst_render(int inst, float xoff, const float *hit, const float *glow, const bool *down, bool refl, float t);
int   inst_hit_test(int inst, float wx, float wy, bool glide);   /* note under a world point, or -1; glide = nearest one while dragging */
void  inst_audit(int level);                              /* logs target sizes and gaps (level 2 also logs every position) */
void  inst_footprint(int inst, float *x, float *z, float *rx, float *rz, float *h);
PG_V3 inst_note_pos(int inst, int note);                  /* where sparkles come from */
PG_Color inst_note_color(int inst, int note);

#endif
