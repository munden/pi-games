/* rail-rush: shared declarations. Level data lives in levels.c as plain tables; art.c paints textures and builds meshes. */
#ifndef RR_GAME_H
#define RR_GAME_H

#include "pg3d.h"

/* ---------------------------------------------------------------- art ids */
enum {
    TX_BOT, TX_BOARD, TX_BLOB, TX_RING, TX_WARN, TX_CRATE, TX_BARREL, TX_BARRIER, TX_VENT, TX_CONSOLE, TX_BOXCOV,
    TX_GOLD, TX_BOSS, TX_METAL,
    TX_PLANK, TX_WATER, TX_CONTAINER, TX_WAREHOUSE, TX_CRANE, TX_SKYL1,
    TX_ROOF, TX_BLDG, TX_TANK, TX_BILL, TX_SKYL2,
    TX_LABFLOOR, TX_LABWALL, TX_CEIL, TX_PIPE, TX_GLASS, TX_DOOR,
    TX_COUNT
};
enum {
    M_BOX, M_CYL, M_SPH, M_CONE, M_TORUS, M_QUAD, M_FLOOR, M_CYL10,         /* unit primitives, scaled by the prop */
    M_CRANE, M_LAMP, M_TANKLEG, M_BILLPOST, M_MAST,                   /* composite scenery */
    M_BOT, M_BOTARM, M_DRONE, M_ROTOR, M_BOARD, M_POD, M_LID, M_BOSS, M_GEAR, M_SHARD_BOX, M_SHARD_SPH,
    M_COUNT
};
enum { COV_NONE, COV_CRATE, COV_BARREL, COV_BARRIER, COV_VENT, COV_CONSOLE, COV_BOX, COV_COUNT };

typedef struct { PG_Mesh *mesh; int tex; float h; } CoverArt;     /* h = height of the cover (top, from the floor) */

extern PG_Tex tx[TX_COUNT];
extern PG_Mesh *mesh[M_COUNT];
extern CoverArt cover_art[COV_COUNT];

int  art_init(SDL_Renderer *r);
void art_free(void);

/* 2D overlay textures (painted, linear filtered) */
enum { UI_LOGO, UI_SPLAT, UI_STAR, UI_STAR_OFF, UI_ACTION, UI_GO, UI_CLEAR, UI_AGAIN, UI_STAGE1, UI_STAGE2, UI_STAGE3, UI_WAIT, UI_EXTEND, UI_CLR1, UI_CLR2, UI_CLR3, UI_COUNT };
extern SDL_Texture *ui_tex[UI_COUNT];
extern int ui_w[UI_COUNT], ui_h[UI_COUNT];

/* --------------------------------------------------------------- level data */
typedef enum { K_BOARD, K_BOT, K_DRONE } Kind;

/* One target of a camera stop. t = seconds after the camera arrives. dx = sideways, dd = distance ahead of the
 * camera (both relative to the stop's view direction), dy = hover height (drones). life = seconds it stays up (0 = default).
 * wind = seconds between popping up and starting its wind-up (bots, drones). vx = sideways speed (boards, drones). */
typedef struct {
    float t;
    uint8_t kind, cover, tint, pad;
    int16_t dx, dy, dd, vx;
    float life, wind;
} TargetDef;

typedef struct {
    float ex, ez, yaw, pitch;            /* camera position (eye height is fixed) and where it looks (radians, +yaw = right) */
    float travel;                        /* seconds to get here from the previous stop */
    float tmax;                          /* longest the stop lasts */
    const TargetDef *defs; int ndefs;
    int boss;                            /* 1: the finale machine stands ahead of this stop */
} StopDef;

enum { TH_HARBOUR, TH_ROOF, TH_LAB };
typedef struct {
    const char *name; int theme;
    PG_Color sky_top, sky_bot, fog; float fog_s, fog_e;
    PG_V3 ldir; PG_Color key, amb_up, amb_dn;
    const StopDef *stops; int nstops;
} LevelDef;

#define LEVEL_COUNT 3
extern const LevelDef LEVELS[LEVEL_COUNT];

typedef struct { uint8_t mesh, tex; uint16_t flags; float x, y, z, yaw, sx, sy, sz; PG_Color tint; float radius; } Prop;
typedef struct { float x, y, z, size; PG_Color c; float pulse; } Glow;
#define MAX_PROPS 900
#define MAX_GLOWS 48
typedef struct { Prop props[MAX_PROPS]; int nprops; Glow glows[MAX_GLOWS]; int nglows; } Scene;

void level_build(int lv, Scene *s);
float level_eye_height(void);

#define EYE_H 150.0f

#endif
