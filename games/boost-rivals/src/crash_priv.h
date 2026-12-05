/* crash_priv.h - internals shared by crash.c, crash_body.c, crash_ui.c, crash_dev.c and debris.c (T4).  Nothing outside T4's
 * files includes this; everything other modules may use is in the "T4 additions" block of br.h. */
#ifndef CRASH_PRIV_H
#define CRASH_PRIV_H

#include "br.h"

/* ---------------------------------------------------------------- 3x3 rotations (row-major, body -> world) */
typedef struct { float r[9]; } Mat3;
Mat3  m3_identity(void);
Mat3  m3_euler(float yaw, float pitch, float roll);          /* the product br_car_matrix() builds: Ry(-yaw) Rx(pitch) Rz(roll) */
void  m3_to_euler(const Mat3 *m, float *yaw, float *pitch, float *roll);   /* inverse of m3_euler (roll = 0 at the gimbal) */
PG_V3 m3_mul(const Mat3 *m, PG_V3 v);                        /* m * v   */
PG_V3 m3_mul_t(const Mat3 *m, PG_V3 v);                      /* m^T * v */
PG_V3 m3_col(const Mat3 *m, int c);                          /* body axis c (0 right, 1 up, 2 back) in the world */
PG_M4 m3_to_m4(const Mat3 *m, PG_V3 pos);
void  m3_integrate(Mat3 *m, PG_V3 w, float dt);              /* R += [w]x R dt, re-orthonormalised */
Mat3  m3_axis_angle(PG_V3 axis, float angle);

/* ---------------------------------------------------------------- a rigid body that collides with the road, the barriers and the ground beside it */
#define RB_MAXPTS 16
enum { RB_ON_GROUND = 1, RB_ON_WALL = 2, RB_OFF_ROAD = 4, RB_SPLASH = 8, RB_ASLEEP = 16 };
typedef struct RBody {
    PG_V3 p, v, w;                  /* centre of mass, velocity, angular velocity (world)                          */
    Mat3  R;                        /* body -> world                                                                */
    PG_V3 half;                     /* box half extents (x right, y up, z back); informational for the owner         */
    float inv_m; PG_V3 inv_I;       /* inverse mass, inverse principal inertia in the body frame                    */
    int   npts; PG_V3 pt[RB_MAXPTS];/* contact points (body frame)                                                   */
    float e_g, mu_g, e_w, mu_w;     /* restitution and friction against the ground and against the barrier            */
    float radius;                   /* bounding radius                                                                */
    float s_hint;                   /* nearest-point search hint (track s, < 0 = search everything)                   */
    /* results of the last rb_step */
    float s, d, ground_y;
    PG_V3 gn;                       /* ground normal under the body                                                    */
    int   state;                    /* RB_*                                                                            */
    float imp_ground, imp_wall;     /* strongest normal impact speed of the last step, m/s                            */
    float scrape; PG_V3 scrape_at;  /* sliding speed of the hardest ground contact and where it is                    */
    float rest_t, air_t;
    float wall_scrape; PG_V3 wall_at;
} RBody;

void  rb_box(RBody *b, PG_V3 half, float mass);                    /* 8 corners, box inertia */
void  rb_prism(RBody *b, float radius, float half_len, int sides, float mass);   /* wheel / drum, axis = body x */
void  rb_step(RBody *b, float dt);                                  /* dt in simulated seconds (br_dt()) */
void  rb_impulse(RBody *b, PG_V3 J, PG_V3 at);                      /* J in N s world, applied at a world point */
PG_V3 rb_vel_at(const RBody *b, PG_V3 at);

/* ---------------------------------------------------------------- debris (debris.c) */
enum { DB_BONNET, DB_BOOT, DB_BUMPER_F, DB_BUMPER_R, DB_DOOR_L, DB_DOOR_R, DB_WHEEL, DB_CHUNK, DB_KINDS };
/* part: index for br_cars_panel() (0 bonnet .. 9 wheel RR) so the real panel of `model`/`paint` flies; -1 = a dark chunk or a stand-in */
void br_debris_spawn(int kind, int car, PG_V3 pos, PG_V3 vel, PG_V3 spin, const Mat3 *rot, float scale, int model, int paint, int part);
void br_debris_burst(int car, PG_V3 at, PG_V3 vel, int chunks, float speed);   /* dark chunks */
int  br_debris_count(void);
int  br_debris_tris(void);
void br_debris_clear(void);

/* ---------------------------------------------------------------- the live description line */
enum { LK_CAUSE, LK_WALL, LK_TRAFFIC, LK_RIVAL, LK_AIR, LK_ROLL, LK_FLIP, LK_SLIDE, LK_EDGE, LK_LAND, LK_KINDS };
typedef struct { char text[28]; float born; int kind; } CrashItem;
#define CRASH_ITEMS 12
typedef struct { CrashItem it[CRASH_ITEMS]; int n; } CrashLine;

/* ---------------------------------------------------------------- what crash_ui.c draws (filled by crash.c each tick) */
typedef struct {
    int   state;                         /* BR_CS_*                                        */
    int   cutaway;                       /* a rival-wreck cutaway is running                */
    float clock, total;                  /* player crash seconds (real) / length of this crash camera */
    int   shot;                          /* BR_SHOT_*                                      */
    float bar;                           /* letterbox 0 or 1                               */
    int   bar_translucent;               /* cutaway bars are blue-grey and see-through     */
    CrashLine line;                      /* the description                                */
    int   steer_on, steer_held;          /* indicator visible / boost button held          */
    float steer_left, steer_x, steer_y;  /* budget left 0..1, current push direction       */
    char  banner[32]; int banner_pts; float banner_age, banner_life;
    float now;                           /* real seconds, for animations                   */
    BR_CrashPopup popup;
} CrashView;
const CrashView *crash_view(void);
void  crash_ui_overlay(SDL_Renderer *r);

/* ---------------------------------------------------------------- dev trigger (crash_dev.c) */
void  crash_dev_init(void);
void  crash_dev_update(void);            /* BR_CRASH forcing; spawns and drives its dummy cars */
void  crash_dev_shutdown(void);

#endif
