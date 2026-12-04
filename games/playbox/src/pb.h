/* pb.h - shared declarations of Playbox 2.0 (main.c = game, tools, camera; world.c = the machine room). */
#ifndef PB_H
#define PB_H

#include "pg3d.h"
#include "pg_phys.h"
#include "art.h"
#include "sand.h"

#include <string.h>

/* The machine room: x 0..2880 (three zones of 960), y 0..890 (two levels). Physics y is up, 1 world px = 1 canvas px at z=0. */
#define WORLD_W   2880.0f
#define WORLD_H   890.0f
#define L_CEIL    380.0f          /* underside of the deck: ceiling of the lower level */
#define DECK_TOP  500.0f          /* floor of the upper level */
#define WALL_Z    (-230.0f)
#define CAM_XMIN  480.0f
#define CAM_XMAX  2400.0f
#define CAM_YMIN  120.0f          /* lower level: floor 50 px above the tray */
#define CAM_YMAX  625.0f          /* upper level */
#define MAXB      PG_PHYS_MAX_BODIES

enum { K_NONE = 0, K_FIXED, K_BALL, K_BLOCK, K_BALLOON, K_PIECE, K_GADGET };
enum { O_USER = 0, O_MACHINE = 1 };
enum { BT_STEEL = 0, BT_RUBBER, BT_BEACH, BT_COUNT };
enum { KB_CRATE = 0, KB_DOMINO, KB_WHEEL, KB_CAR, KB_COUNT };
enum { GD_FAN = 0, GD_TRAMP, GD_BUMPER, GD_SPIN, GD_MAGNET, GD_POPPER, GD_COUNT };

typedef struct {
    uint32_t serial;
    int      birth;              /* tick of creation */
    uint8_t  origin, type, var;  /* O_*, BT_* / KB_* / ramp hue, colour variant */
    uint8_t  held;               /* a finger holds it this tick */
    int      aux;                /* K_FIXED / K_GADGET: machine index + 1 */
    int      still;              /* ticks spent almost motionless */
    float    roll;               /* wheel spin for the toy car */
} Meta;

extern PG_World *W;
extern Meta meta[MAXB];
extern float view_x, view_y;     /* world point under the screen centre this frame (camera incl. sway) */
extern float view_d;             /* camera distance to the z=0 plane */

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline int   bidx(const PG_Body *b) { return (int)(b - pg_world_body(W, 0)); }
static inline int   kind_of(const PG_Body *b) { return b->tag & 15; }

/* ---- main.c, used by the machines */
PG_Body *reg_body(PG_Body *b, int kind, int origin, int type, int var);
PG_Body *spawn_ball(float x, float y, float vx, float vy, int type, int origin);
PG_Body *spawn_balloon(float x, float y, int origin);
void     fx_burst(float x, float y, int n, PG_Color c, float speed);
int      frame_slow(void);                                  /* pg_frame_ms() > 12: stop spawning */
void     evict_oldest(int kind, int origin);
int      count_of(int kind, int origin);
int      sfx_ok(int *last, int min_ticks);                  /* tick based gate */
int      near_view(float x, float y, float margin);         /* inside (or near) what is on screen */
void     scr_to_world(float sx, float sy, float z, float *wx, float *wy);   /* screen px -> a world point on the plane z (camera relative) */
void     world_to_scr(float x, float y, float *sx, float *sy);

/* ---- world.c */
void world_init(SDL_Renderer *r);                            /* textures + meshes (once) */
void world_shutdown(void);
void world_build(void);                                      /* fixed bodies + machines; world must hold only the boundary */
void world_reset(void);                                      /* default lively state: machine timers, circulating balls */
void world_clear_user(void);                                 /* gadgets */
void world_pre_step(void);                                   /* kinematics, belts, fans, lift, dispensers */
int  world_contact(PG_Body *a, PG_Body *b, float speed);     /* 1 = handled (no generic sound) */
void world_draw_back(float tm);                              /* room: BG geometry */
void world_draw_front(float tm, int lod);                    /* machines, toys' neighbours */
void world_restamp(void);                                    /* put fixed solids back into the sand grid */
int  world_trigger_at(float x, float y);                     /* -1 or trigger id */
void world_trigger_fire(int id);
int  world_trigger_near(float x, float y, float *tx, float *ty);   /* nearest trigger to a point: its id and position */
int  gadget_add(int type, float x, float y);                 /* -1 when refused */
int  gadget_erase(float x, float y, float r);                /* erases gadgets in a circle, returns count */
int  gadget_type_count(void);
int  world_lift_passes(void);                                /* machine balls carried through the lift (soak statistic) */
int  world_mach_bodies(void);
void world_minimap(SDL_Renderer *r, float x, float y, float w, float h);   /* tiny pictorial map overlay */

#endif
