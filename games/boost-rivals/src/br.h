/* br.h - Boost Rivals: the ONE shared header.  Data model and every cross-module function.
 *
 * This file is the contract between the modules.  Phase-2 agents own whole .c files and must not edit this header
 * (ask for a change).  No module reads or writes another module's statics: everything crosses through the
 * functions and structs below.  Nothing here is allocated per frame.
 *
 * ---------------------------------------------------------------------------------------------------------------
 * CONVENTIONS
 *   World units are METRES, y is up, 1 s = 1 s.  Speeds are m/s (HUD km/h = m/s * 3.6).  Angles are radians.
 *   Yaw: forward = (sin yaw, 0, -cos yaw), yaw grows clockwise seen from above, so turning RIGHT = +yaw.
 *        right   = (cos yaw, 0,  sin yaw).   Steering: -1 = left, +1 = right.   Curvature: + = right bend.
 *   Track coordinates: s = metres along the centre line (0..L, wraps, direction of play = increasing s),
 *        d = lateral offset from the centre line in metres, + = to the RIGHT of the direction of play.
 *   Lanes (4): lane 0 d=+5.4 and lane 1 d=+1.8 run WITH the player (dir +1); lane 2 d=-1.8 and lane 3 d=-5.4 run
 *        AGAINST (oncoming, dir -1).  "Driving in the oncoming half" means d < -ONCOMING_D while going with +s.
 *   Draw order (see main.c): the world is painted with PG3D_BG in strict far-to-near SEGMENT order (no depth
 *        buffer), dynamic things (cars, debris, particles) go through the depth-sorted list, 2D overlays last.
 *   Time: use br_dt() (fixed 1/60 times the global time scale) in every update; T4 slows time through it.
 *   Randomness: pg_rand*() only (the SDK seeds it; headless runs are deterministic).
 * ---------------------------------------------------------------------------------------------------------------
 */
#ifndef BR_H
#define BR_H

#include "pg3d.h"

/* =============================================================== 1. shared tuning constants */
#define BR_G              9.81f
#define BR_KMH            3.6f                     /* m/s -> km/h */
#define BR_LANES          4
#define BR_LANE_W         3.6f
#define BR_ROAD_HALF      7.2f                     /* half width of the asphalt (4 lanes) */
#define BR_KERB_W         1.2f                     /* rumble kerb outside the asphalt */
#define BR_WALL_HALF      9.6f                     /* barrier inner face, open road (bridge/tunnel sections are narrower) */
#define BR_ONCOMING_D     0.6f                     /* d below -this counts as the oncoming half */
#define BR_SEG_LEN        24.0f                    /* track segment length (the unit of visibility and LOD) */
#define BR_MAX_SEGS       1400                     /* dense segments over all strands (16 km spine = 667; branches and cross streets add the rest) */
#define BR_MAX_VIS        96                       /* visible segments per frame, at most */
#define BR_DRAW_DIST      400.0f                   /* fog hides everything beyond this */
#define BR_MAX_CARS       24                       /* slot 0 = player, 1..7 rivals, 8..23 traffic (convention, see br_car_alloc) */
#define BR_PLAYER         0
#define BR_SEA_Y          0.0f                     /* water level; the road runs 8..32 m above it */
#define BR_LAPS           3

#define BR_VTOP           75.0f                    /* 270 km/h, normal top speed (boost: +25%) */
#define BR_BOOST_SPEED    1.25f                    /* boost top speed multiplier */
#define BR_BOOST_SECONDS  6.0f                     /* a standard full bar burns for this long */
#define BR_BOOST_CAP0     1.0f                     /* starting bar length (in standard bars) */
#define BR_BOOST_CAPMAX   2.0f                     /* longest bar after many takedowns */
#define BR_BOOST_CAPSTEP  0.15f                    /* bar growth per takedown */

/* =============================================================== 2. modules, hooks and render phases */
/* Every module (a .c file of the same name) provides all four hooks; a module with nothing to do leaves them empty.
 * init: allocate, paint, build meshes (called in the order of the list below); returns 0 or calls pg_fatal.
 * update: one fixed tick, called by main.c in the order listed in the "update order" comment below.
 * render: called once per phase (BR_PH_*) in this order; a module draws only in the phases it cares about.
 * shutdown: free everything allocated in init. */
#define BR_DECLARE_MODULE(m) \
    int  br_##m##_init(void); \
    void br_##m##_update(void); \
    void br_##m##_render(SDL_Renderer *r, int phase); \
    void br_##m##_shutdown(void);

BR_DECLARE_MODULE(paint)     /* textures, mesh builder                      (T5) */
BR_DECLARE_MODULE(track)     /* track data, queries, road/tunnel/bridge     (T2) */
BR_DECLARE_MODULE(scenery)   /* sky, sea, hills, roadside objects           (T2) */
BR_DECLARE_MODULE(cars)      /* vehicle meshes and drawing                  (T5) */
BR_DECLARE_MODULE(car)       /* vehicle model, player input, events, boost  (T1, shared) */
BR_DECLARE_MODULE(camera)    /* chase camera                                (T1) */
BR_DECLARE_MODULE(traffic)   /* lane traffic                                (T3) */
BR_DECLARE_MODULE(ai)        /* rival drivers                               (T3) */
BR_DECLARE_MODULE(crash)     /* wrecks, reactions to hits                   (T4) */
BR_DECLARE_MODULE(debris)    /* flying parts                                (T4) */
BR_DECLARE_MODULE(pileup)    /* Pile-Up mode                                (T4) */
BR_DECLARE_MODULE(fx)        /* particles, speed effects                    (T5) */
BR_DECLARE_MODULE(audio)     /* engine, effects                             (T6) */
BR_DECLARE_MODULE(music)     /* music tracks on PG_BUS_MUSIC                (T6) */
BR_DECLARE_MODULE(hud)       /* heads-up display                            (T7) */
BR_DECLARE_MODULE(flow)      /* menus, events, results                      (T7) */
BR_DECLARE_MODULE(save)      /* persistence                                 (T7) */
BR_DECLARE_MODULE(auto)      /* dev autopilot and handling tests (BR_AUTO, BR_TEST) */

/* init order:    paint, track, scenery, cars, car, camera, traffic, ai, crash, debris, pileup, fx, audio, music, hud, flow, save, auto
 * update order:  flow, auto (writes player controls when BR_AUTO), car (player input + all cars), ai, traffic, crash,
 *                debris, pileup, camera, fx, audio, music, hud, save   -- events raised by earlier modules in a tick are
 *                visible to later ones in the same tick.
 * shutdown order: reverse of init. */
enum {
    BR_PH_BACKDROP,    /* sky, sun, sea, far hills (BG, first)                                              */
    BR_PH_WORLD,       /* track segments far to near; track.c calls br_scenery_segment() per segment (BG)  */
    BR_PH_SHADOW,      /* blob shadows, skid marks and other decals lying on the road (BG, after the world) */
    BR_PH_OBJECTS,     /* cars, debris (depth sorted)                                                       */
    BR_PH_FX,          /* particles, flames, glows (sorted / additive)                                       */
    BR_PH_OVERLAY      /* after pg3d_end(): 2D speed lines, HUD, menus                                       */
};

/* =============================================================== 3. game state (owned by main.c, read by all) */
enum { BR_MODE_DRIVE, BR_MODE_PAUSED, BR_MODE_NOPAD };
typedef struct {
    int   mode;           /* BR_MODE_*                                                              */
    int   laps_total;     /* laps in this event                                                     */
    float race_time;      /* seconds since the start of the event (stops when paused/finished)       */
    int   finished;       /* 1 once the player crossed the line on the last lap                       */
    int   pad;            /* index of the controller in use (0..3), -1 = none                         */
    int   dev_auto;       /* 1 when the dev autopilot drives                                          */
} BR_Game;
const BR_Game *br_game(void);
void  br_set_mode(int mode);
float br_dt(void);                    /* PG_DT * time scale: the step every update() must use */
float br_timescale(void);
void  br_set_timescale(float k);      /* 1 = normal; T4 uses this for crash slow motion */

/* =============================================================== 4. events */
enum {
    EV_NONE = 0,
    EV_NEAR_MISS,     /* a = player car, b = the other car, value = gap in metres                              */
    EV_DRIFT,         /* a drift began.  a = car, value = entry speed m/s                                       */
    EV_DRIFT_END,     /* a = car, value = drift duration s                                                      */
    EV_AIR,           /* landed after air time > 0.35 s.  a = car, value = air time s                           */
    EV_LAND,          /* every touchdown.  a = car, value = vertical impact speed m/s (>= 0)                    */
    EV_ONCOMING,      /* once per second in the oncoming half at speed.  a = car, value = seconds so far         */
    EV_TAILGATE,      /* a = chaser, b = car ahead, value = seconds so far                                      */
    EV_BOOST_START,   /* a = car, value = bar level (standard bars)                                             */
    EV_BOOST_END,     /* a = car, value = burn duration s                                                       */
    EV_HIT_WALL,      /* first tick of a barrier contact.  a = car, value = impact speed along the wall normal m/s,
                         car->wall_angle holds the angle between travel and wall (rad)                          */
    EV_SCRAPE,        /* every tick while rubbing a barrier.  a = car, value = scrape speed (along wall) m/s     */
    EV_HIT_CAR,       /* a, b = cars, value = closing speed m/s                                                 */
    EV_WRECK,         /* a = victim, b = culprit (-1 = nobody/wall), value = reason (BR_WRECK_*)                 */
    EV_TAKEDOWN,      /* a = culprit, b = victim                                                                */
    EV_LAP,           /* a = car, value = lap time s (lap number is car->lap after the event)                   */
    EV_FINISH,        /* a = car, value = total time s                                                          */
    EV_REWARD,        /* the boost meter was fed.  a = car, b = BR_RW_* reason, value = bars added              */
    EV_CHAIN,         /* a full-bar burn that earned rewards refilled part of the bar.  a = car, value = bars    */
    EV_COUNT
};
enum { BR_WRECK_WALL, BR_WRECK_TRAFFIC, BR_WRECK_SHUNT, BR_WRECK_OFFROAD };
typedef struct { int kind, a, b; float value; } BR_Event;
void br_event(int kind, int car_a, int car_b, float value);   /* queue (silently dropped when 128 are pending) */
int  br_event_count(void);                                    /* events raised since the start of this tick     */
const BR_Event *br_events(void);                              /* array of br_event_count() entries              */
void br_events_clear(void);                                   /* main.c, once at the start of each tick         */

/* =============================================================== 5. the car */
typedef struct { float steer, throttle, brake, boost, handbrake; } BR_Controls;
/* steer -1..+1 (right +); throttle, brake, boost, handbrake 0..1.  The player, the rivals' AI and the dev autopilot all
 * drive through this struct (br_car_step() reads it); nothing else steers a car. */

typedef struct {                       /* handling of one car class; br_handling() returns the shared defaults */
    float top_speed;                   /* m/s, no boost                         */
    float accel;                       /* m/s^2 from standstill, full throttle   */
    float brake;                       /* m/s^2                                  */
    float grip;                        /* max lateral acceleration, grip mode    */
    float drift_grip;                  /* multiplier on grip while sliding       */
    float steer_low;                   /* max yaw rate at low speed, rad/s       */
    float boost_speed, boost_accel;    /* multipliers while boosting             */
} BR_Handling;
const BR_Handling *br_handling(int car_class);

enum { BR_ROLE_NONE = 0, BR_ROLE_PLAYER, BR_ROLE_RIVAL, BR_ROLE_TRAFFIC };
enum {
    BR_CF_WRECKED  = 1 << 0,    /* tumbling / out of the race (T4 owns the state; br_car_step() ignores the car)   */
    BR_CF_AIRBORNE = 1 << 1,
    BR_CF_DRIFTING = 1 << 2,
    BR_CF_BOOSTING = 1 << 3,
    BR_CF_ONCOMING = 1 << 4,    /* in the oncoming half of the road                                                 */
    BR_CF_ON_VERGE = 1 << 5,
    BR_CF_SCRAPING = 1 << 6,    /* touching a barrier this tick                                                      */
    BR_CF_GHOST    = 1 << 7,    /* no car-car collisions (respawn grace)                                             */
    BR_CF_BRAKING  = 1 << 8,    /* brake lights on                                                                   */
    BR_CF_REVERSE  = 1 << 9
};
enum { BR_MODEL_PLAYER = 0, BR_MODEL_COUNT };    /* cars.c: mesh set to draw, T5 adds more */

typedef struct BR_Car {
    int      role;                  /* BR_ROLE_*; NONE = free slot                                                  */
    int      index;                 /* slot in the car array                                                         */
    uint32_t flags;                 /* BR_CF_*                                                                       */
    int      model, paint;          /* which mesh set and colour variant cars.c draws                                */
    const BR_Handling *hd;
    float    half_len, half_wid;    /* collision box half extents, metres                                            */
    float    mass;                  /* relative mass for shoves (player 1.0, van 2.0, bus 6.0, ...)                  */
    BR_Controls ctl;                /* the ONLY input of the vehicle model                                           */

    /* track coordinates (refreshed by br_car_step / br_car_place) */
    float    s, d;                  /* position along / across the track                                             */
    float    s_total;               /* distance driven in the direction of play since the start, never wraps          */
    int      dir;                   /* +1 drives with increasing s, -1 against (oncoming traffic)                    */
    int      lap;                   /* 1-based, increments when crossing s = 0 going forward                         */
    float    lap_time;              /* seconds in the current lap                                                    */

    /* motion in the plan (the model is a 2D arcade model plus a vertical state; not pg_phys) */
    PG_V3    pos;                   /* centre of the car on the road surface (y = ground under the car)               */
    float    yaw;                   /* body heading                                                                  */
    float    heading;               /* direction of travel; yaw = heading + slip                                     */
    float    speed;                 /* signed m/s along `heading` (negative = reversing)                              */
    float    slip;                  /* slip angle, rad, + = body points right of the travel direction                */
    float    yaw_rate;              /* body yaw rate, rad/s                                                          */
    float    lat_g;                 /* lateral acceleration in g (camera roll, tyre sound), + = to the right          */
    float    vy;                    /* vertical speed m/s                                                            */
    float    air_time;              /* seconds airborne so far (0 on the ground)                                     */
    float    pitch, roll;           /* visual body attitude, rad                                                     */
    float    susp;                  /* suspension compression 0..1 (landing squash), visual                           */
    float    wheel_rot;             /* accumulated wheel rotation, rad                                               */
    float    steer_vis;             /* front wheel steer angle, rad                                                  */
    float    wall_angle;            /* angle of the last wall contact, rad                                           */

    /* boost (see br_boost_*) */
    float    boost;                 /* bar level, standard bars (1.0 = one full normal bar)                          */
    float    boost_cap;             /* bar length, standard bars; grows with takedowns                               */
    float    boost_fx;              /* 0..1 smoothed "boost is on" for flames / FOV / sound                           */
    float    burn_time;             /* seconds of the current burn                                                    */
    float    burn_start, burn_earned;

    /* drifting */
    int      drift_dir;             /* -1 left, +1 right, 0 none                                                      */
    float    drift_time;

    /* wreck / credit (T4) */
    float    wreck_t;               /* seconds since the wreck started                                                */
    int      last_hit_by;           /* car index that last shoved this car, -1 none                                   */
    float    last_hit_t;            /* seconds since that shove                                                       */

    /* scratch owned by one module each */
    float    sim[12];               /* car.c internal (do not touch elsewhere)                                        */
    float    ai[16];                /* ai.c / traffic.c                                                               */
    int      ai_i[8];
    float    fx_t[4];               /* fx.c / cars.c                                                                  */
} BR_Car;

BR_Car *br_cars(void);                              /* array of BR_MAX_CARS; role NONE = free                         */
BR_Car *br_player(void);                            /* = &br_cars()[BR_PLAYER]                                        */
int     br_car_alloc(int role);                     /* first free slot of the role's range (player 0, rivals 1..7, traffic 8..23), -1 if full */
void    br_car_free(int index);
void    br_car_place(BR_Car *c, float s, float d, float speed, int dir);   /* put a car on the track, facing along dir */
void    br_car_step(BR_Car *c, float dt);           /* the vehicle model for one car (reads c->ctl); also edges, jumps, boost, events */
void    br_car_matrix(const BR_Car *c, PG_M4 *out); /* model matrix: origin on the road under the car, -z forward, y up, with pitch/roll */
static inline float br_car_kmh(const BR_Car *c) { return fabsf(c->speed) * BR_KMH; }

/* ---- boost meter */
enum { BR_RW_DRIFT, BR_RW_AIR, BR_RW_ONCOMING, BR_RW_NEAR_MISS, BR_RW_TAILGATE, BR_RW_TAKEDOWN, BR_RW_COUNT };
void  br_boost_add(BR_Car *c, int reason, float bars);   /* feed the meter (clamped to the bar length); emits EV_REWARD; counts as "earned" for the chain */
float br_boost_frac(const BR_Car *c);                    /* level / length, 0..1 (the HUD draws the bar this full)           */
void  br_boost_grow(BR_Car *c);                          /* a takedown: the bar gets longer (BR_BOOST_CAPSTEP)                */
void  br_boost_lose(BR_Car *c);                          /* a crash: the bar empties                                          */
const char *br_reward_name(int reason);                  /* "DRIFT", "AIR", "ONCOMING", ... for pop-up text                   */

/* ---- player input (car.c).  One call per tick fills the controls from the pad (or the autopilot) */
typedef struct {
    int  connected;      /* a controller is present (or the autopilot is on)                                         */
    int  look_back;      /* X held                                                                                   */
    int  pause_pressed;  /* Start went down this tick                                                                */
    int  pad;            /* controller index in use                                                                   */
} BR_Input;
void br_input_read(BR_Input *in, BR_Controls *out);

/* =============================================================== 6. the track (track.c) */
enum { BR_TF_TUNNEL = 1, BR_TF_BRIDGE = 2, BR_TF_JUMP = 4, BR_TF_HAIRPIN = 8 };      /* BR_TrackPoint.flags */
enum { BR_SIDE_CLIFF, BR_SIDE_HILL, BR_SIDE_FLAT, BR_SIDE_NONE };                      /* what lies beside the barrier */
enum { BR_SURF_ROAD, BR_SURF_KERB, BR_SURF_VERGE, BR_SURF_WALL };                      /* br_track_surface() */

typedef struct {
    PG_V3 pos;        /* centre-line point on the road surface                                            */
    PG_V3 tan;        /* unit tangent, including the slope                                                 */
    PG_V3 right;      /* unit right vector lying in the road surface (includes banking)                    */
    PG_V3 up;         /* road surface normal                                                                */
    float yaw;        /* heading of the tangent in the plan                                                */
    float curv;       /* plan curvature 1/m, + = bends right                                               */
    float slope;      /* dy/ds                                                                              */
    float bank;       /* radians, + = right edge lower (banked into a right bend)                          */
    float wall;       /* half width to the barrier's inner face                                            */
    int   flags;      /* BR_TF_*                                                                            */
    int   side_l, side_r;   /* BR_SIDE_*                                                                    */
    /* track engine v2 (T8): road profile of this point.  `wall` = max(wall_l, wall_r) (the old symmetric value on all old roads) */
    float wall_l, wall_r;   /* distance from d = 0 to the barrier / wall inner face on each side (positive)       */
    float el, er;           /* asphalt edges: el <= 0 <= er (parking lanes included); a one-way road has el = 0   */
    float med_half;         /* half width of a solid median strip (0 = only painted)                              */
    int   strand;           /* 0 spine, 1.. branches and cross streets                                            */
    int   xflags;           /* BR_XF_* : barrier open here, inside a junction box, lane tapering ...              */
} BR_TrackPoint;

float br_track_length(void);                                  /* total length L in metres, a multiple of BR_SEG_LEN */
int   br_track_segments(void);                                /* L / BR_SEG_LEN                                     */
void  br_track_at(float s, BR_TrackPoint *out);               /* s wraps                                            */
PG_V3 br_track_world(float s, float d);                       /* point on the road surface at (s, d)                */
float br_track_height(float s, float d);                      /* surface height only (cheap)                        */
int   br_track_surface(float s, float d);                     /* BR_SURF_*                                          */
float br_track_wall(float s);                                 /* half width to the barrier at s                     */
/* terrain height beside the barrier: side = -1 left / +1 right, o = metres beyond the barrier's outer edge (0..).  BR_SEA_Y when
 * there is no ground (bridge).  Scenery uses it to stand things on the slope. */
float br_track_ground(float s, int side, float o);
/* nearest point on the centre line to a world position.  hint_s < 0 = search the whole track (slow, init/respawn);
 * otherwise a local search around the hint (cheap, each tick).  Returns s, writes the lateral offset to *d. */
float br_track_nearest(float x, float z, float hint_s, float *d);
float br_lane_centre(int lane);                               /* d of a lane centre (lane 0..3)                      */
int   br_lane_dir(int lane);                                  /* +1 with the player, -1 oncoming                      */
int   br_lane_at(float d);                                    /* lane index of an offset                              */
float br_track_wrap(float s);                                 /* wrap into 0..L                                      */
float br_track_delta(float from_s, float to_s);               /* signed shortest distance along the loop, -L/2..L/2    */
float br_track_tunnel(float s);                               /* 0..1 how "inside a tunnel" s is (soft edges), for light and sound */
int   br_track_feature(int flag, int nth, float *s0, float *s1);   /* range of the nth feature carrying a BR_TF_* flag (0 based); 0 if none. Dev tools and fx */

typedef struct { int n; int seg[BR_MAX_VIS]; float dist[BR_MAX_VIS]; } BR_Vis;
/* Segments that can be in view of a camera, sorted FAR to NEAR (the order to paint them in). */
void  br_track_visible(PG_V3 eye, float yaw, float fov_deg, float dist, BR_Vis *out);
float br_track_seg_mid(int seg);                              /* s at the middle of a segment */

/* scenery.c is asked for each visible segment by track.c while it paints the world (phase BR_PH_WORLD).
 * lod 0 = near (< 70 m), 1 = mid (< 200 m), 2 = far.  against = 1 when the camera is ahead of the segment and looks
 * against the direction of play (the segment's cells must then be painted in ascending s, otherwise descending). */
void  br_scenery_segment(int seg, int lod, int against);

/* =============================================================== 7. camera (camera.c) */
typedef struct {
    PG_Camera cam;       /* what pg3d_begin() gets                                       */
    PG_V3 eye, fwd;      /* world                                                        */
    float yaw;           /* camera heading (forward = sin, -cos)                         */
    float fov;           /* vertical degrees                                             */
    float roll;          /* radians                                                       */
    float speed01;       /* 0..1 how fast the player is going (fx intensity)             */
    float boost01;       /* 0..1                                                         */
    int   look_back;
} BR_View;
const BR_View *br_view(void);
void  br_camera_shake(float amount);       /* amount ~ 0.0..1.0; decays by itself  */
void  br_camera_snap(void);                /* jump to the ideal position (respawn, start) */
void  br_camera_look_back(int on);         /* main.c passes the look-back button each tick */

/* =============================================================== 8. art (paint.c, cars.c, fx.c) */
typedef struct { float u0, v0, u1, v1; } BR_UV;        /* sub-rectangle of a sheet, sheet-relative 0..1, inset half a texel */
enum { BRW_ROAD, BRW_EDGE, BRW_BARRIER, BRW_BARRIER_TOP, BRW_CONCRETE, BRW_TUNNEL, BRW_GRASS, BRW_ROCK, BRW_SAND, BRW_CLIFF,
       BRW_HILL, BRW_LIGHT, BRW_COUNT };               /* world sheet 128x128 */
enum { BRS_PALM_TRUNK, BRS_FROND, BRS_PINE, BRS_BUSH, BRS_POLE, BRS_CHEVRON, BRS_SIGN, BRS_VILLA_WALL, BRS_VILLA_ROOF, BRS_POST,
       BRS_FENCE, BRS_BOULDER, BRS_LAMP, BRS_STEEL, BRS_COUNT };   /* scenery sheet 128x128 */
typedef struct {
    PG_Tex world, scenery, car, sky, hills, sea;       /* atlas rectangles (pass to pg3d_mesh) */
    PG_Tex smoke, spark, flame;                        /* soft particle sprites (white-ish, tinted when drawn) */
} BR_Tex;
const BR_Tex *br_tex(void);
BR_UV br_uv_world(int which);
BR_UV br_uv_scn(int which);

/* mesh builder helpers (paint.c): init-time only, never per frame */
typedef struct BR_MB BR_MB;
BR_MB   *br_mb_new(void);
void     br_mb_free(BR_MB *mb);
void     br_mb_reset(BR_MB *mb);
int      br_mb_tris(const BR_MB *mb);
int      br_mb_verts(const BR_MB *mb);
int      br_mb_mark(const BR_MB *mb);                        /* current triangle count, used as a block boundary          */
/* quad p0 p1 p2 p3, CCW seen from the visible side.  uv = {u,v} of p0..p3.  col per corner (NULL = white).  `hint`
 * is a direction the face should look toward: the winding is flipped if the geometric normal disagrees (NULL = trust
 * the winding).  two_sided adds the back face as well. */
void     br_mb_quad(BR_MB *mb, const PG_V3 p[4], const float uv[8], const PG_Color col[4], const PG_V3 *hint, int two_sided);
void     br_mb_quad_uv(BR_MB *mb, const PG_V3 p[4], BR_UV uv, const PG_Color col[4], const PG_V3 *hint, int two_sided);   /* uv: p0 = (u0,v1) p1 = (u1,v1) p2 = (u1,v0) p3 = (u0,v0) */
void     br_mb_tri(BR_MB *mb, PG_V3 a, PG_V3 b, PG_V3 c, const float uv[6], PG_Color col, const PG_V3 *hint, int two_sided);
/* oriented box: centre c, axes (unit) ax/ay/az scaled by half extents; skips the bottom face when open_bottom */
void     br_mb_box(BR_MB *mb, PG_V3 c, PG_V3 ax, PG_V3 ay, PG_V3 az, float hx, float hy, float hz, BR_UV uv, PG_Color col, int open_bottom);
/* prism with n sides along `axis` from a to b (radius ra at a, rb at b), side faces only (+ optional cap at b) */
void     br_mb_prism(BR_MB *mb, PG_V3 a, PG_V3 b, float ra, float rb, int n, BR_UV uv, PG_Color col, int cap_b);
/* copy the builder into a mesh whose vertices are translated by -origin (so the mesh is centred and culls well; draw it with
 * a translate(origin) matrix).  Blocks are delimited by br_mb_block(). */
void     br_mb_block(BR_MB *mb);                             /* close a block of triangles (a "cell"); triangles after the last block are dropped by the *_pair/reverse variants */
int      br_mb_vertex(BR_MB *mb, PG_V3 p, PG_V3 n, float u, float v, PG_Color c);   /* low level: add a vertex (smooth normals, lofts)   */
void     br_mb_index(BR_MB *mb, int a, int b, int c);
const PG_Vertex *br_mb_data(const BR_MB *mb);                               /* the vertices added so far (valid until the next add) */                                /* low level: add a triangle, CCW seen from outside   */
PG_Mesh *br_mb_finish(const BR_MB *mb, PG_V3 origin, int reverse_blocks);
/* returns the mesh with blocks as built and, in *second, the mesh with the block order reversed; both share one vertex array
 * (free them together with br_mesh_free_pair).  Used by the track: far-to-near painter order for either look direction. */
PG_Mesh *br_mb_finish_pair(const BR_MB *mb, PG_V3 origin, PG_Mesh **second);
void     br_mesh_free_pair(PG_Mesh *fwd, PG_Mesh *rev);

/* cars.c: vehicle drawing.  Everything for one car: body, wheels (turning and steered), brake lights, boost flames, shadow */
void     br_cars_draw(const BR_Car *c);                        /* BR_PH_OBJECTS: body, wheels, lights                      */
void     br_cars_shadow(const BR_Car *c);                      /* BR_PH_SHADOW: soft shadow on the road                    */
PG_V3    br_cars_point(const BR_Car *c, float lx, float ly, float lz);   /* local (x right, y up, -z forward) -> world; exhausts, wheels */
void     br_cars_exhaust(const BR_Car *c, PG_V3 out[2]);       /* world positions of the two exhaust tips                  */
void     br_cars_wheel(const BR_Car *c, int wheel, PG_V3 *pos);/* contact point of wheel 0..3 (FL FR RL RR) in the world   */
int      br_cars_tris(void);                                   /* triangles one car costs (for the budget log)             */

/* fx.c: particles and effects.  Safe to call from any update(). */
void     br_fx_sparks(PG_V3 pos, PG_V3 dir, int n, float speed);         /* metal sparks, additive                          */
void     br_fx_smoke(PG_V3 pos, PG_V3 vel, float size, float life, float alpha);   /* tyre smoke / dust                     */
void     br_fx_burst(PG_V3 pos, float size);                             /* a soft flash-free puff for landings and impacts  */
int      br_fx_tris(void);                                               /* triangles the particles cost this frame           */

/* =============================================================== 9. dev tools (auto.c) */
int      br_dev_auto(void);                       /* BR_AUTO env: 1 = autopilot (drives player controls), 2 = also scripted oncoming-lane runs */
float    br_dev_start_s(void);                    /* BR_START env (s in metres), < 0 when unset                               */
int      br_dev_camera(float *angle_deg, float *dist, float *height);   /* BR_CAMANG / BR_CAMDIST / BR_CAMH: orbit camera for screenshots, 0 when unset */
float    br_dev_start_speed(void);                /* BR_SPEED env (km/h), < 0 when unset                                      */
int      br_dev_log(void);                        /* BR_LOG env: 0 off, 1 lap summaries, 2 per-second telemetry                */
void     br_auto_controls(BR_Car *c, BR_Controls *out);   /* what the autopilot would do now (also usable as a driver)       */

/* =============================================================== T2 additions (world: track.c scenery.c)
 * Phase 2: this block belongs to T2. Append new shared declarations HERE and nowhere else in this file.
 * Everything above the phase-2 blocks is frozen. */

/* ---- tracks.  Six layouts (two per region), selected at start by the dev env var BR_TRACK=n (0..5) or by br_track_load().
 * Every query above (br_track_at, br_track_nearest, br_track_feature ...) answers for the LOADED track.  All layouts keep the
 * 4-lane model (BR_LANES, BR_ROAD_HALF), are closed loops with no junctions and no crossings at road level, and stay below
 * BR_MAX_SEGS * BR_SEG_LEN = 6144 m. */
enum { BR_REGION_COAST, BR_REGION_CITY, BR_REGION_MOUNTAIN };
enum { BR_TF_UNDERPASS = 16, BR_TF_DAM = 32, BR_TF_VIADUCT = 64, BR_TF_WIDE = 128 };        /* more BR_TrackPoint.flags (a viaduct also has BR_TF_BRIDGE) */
enum { BR_SIDE_CITY = 4, BR_SIDE_ROCKCUT, BR_SIDE_FOREST, BR_SIDE_DROP, BR_SIDE_WATER, BR_SIDE_DAMFACE };   /* more BR_SIDE_* */

int         br_track_count(void);                    /* 6 */
int         br_track_load(int index);                /* rebuild track + scenery for another layout (not per frame: ~0.5 s); 0 on success */
int         br_track_index(void);                    /* the loaded layout */
const char *br_track_id(int index);                  /* "coast-a" "coast-b" "city-a" "city-b" "mountain-a" "mountain-b"; no display names */
int         br_track_region(int index);              /* BR_REGION_* */

typedef struct {
    int   traffic_class;       /* 0 rural, 1 city                                                                         */
    float traffic_per_10s;     /* target vehicles passed per 10 s at cruising speed: 2 rural, 4 city                       */
    int   lanes;               /* 4 (2 each way); city layouts are also 4: see the report on three-lane / divided sections */
    float start_speed;         /* rolling start speed, m/s (about 80 km/h)                                                 */
    float lap_estimate;        /* seconds for a mid-class car at cruise with some boost                                    */
    float length;              /* m                                                                                         */
    int   region;
    int   junction_free;       /* 1 when there are no junctions and no branches (the six old layouts); 0 otherwise                       */
    /* T8 */
    int   lanes_min, lanes_max;/* fewest / most driving lanes anywhere on the spine                                          */
    int   branches, junctions, crossings;
    int   reversed;            /* the route is driven backwards                                                              */
    int   route;               /* index of the route variant that is loaded                                                  */
    int   open_route;          /* 1: a link (point to point): s does not wrap, the race ends at `length`                    */
} BR_TrackRules;
const BR_TrackRules *br_track_rules(void);
int  br_track_traffic_ok(float s);                   /* 0 where traffic must not spawn (jump landing, underpass, tunnel mouths) */

typedef struct { float s, d; int lane, row; } BR_GridSlot;   /* a rolling-start slot: s is wrapped, behind the line; row 0 = front */
int  br_track_grid(int n, BR_GridSlot *out);         /* up to 6 slots, slot 3 is the player's (4th); returns the count          */

typedef struct { float s, d, yaw; PG_V3 pos; int safe; } BR_Respawn;
void br_track_respawn(float s, BR_Respawn *out);     /* road centre of the player's half (d = 3.6), heading along the track, never inside a jump */

#define BR_MAX_LANES 8
typedef struct {
    int   n;                              /* driving lanes at s (2..6; a lane that is tapering in or out is listed while it is wider than 1 m) */
    float d[BR_MAX_LANES];                /* lane centre offsets, RIGHTMOST first (largest d first): the old four are 5.4, 1.8, -1.8, -5.4      */
    int   dir[BR_MAX_LANES];              /* +1 drives with the route, -1 oncoming                                                               */
    float w[BR_MAX_LANES];                /* width now (less than the lane width while the lane tapers)                                            */
    float ends[BR_MAX_LANES];             /* metres ahead (in the direction of the route) until this lane ends; 999 if it lasts 200 m              */
    unsigned char kind[BR_MAX_LANES];     /* BR_LANE_* bits                                                                                      */
} BR_Lanes;
enum { BR_LANE_BUS = 1, BR_LANE_TAPER = 2, BR_LANE_WORKS = 4, BR_LANE_TRAM = 8 };
void br_track_lanes(float s, BR_Lanes *out);         /* the lanes at s.  Ask here, not the constants: counts, widths and directions vary along the road  */

enum { BR_LIGHT_LAMP, BR_LIGHT_TUNNEL, BR_LIGHT_NEON, BR_LIGHT_REFLECTOR, BR_LIGHT_SIGN, BR_LIGHT_CHEVRON };
typedef struct { PG_V3 pos; PG_Color col; float size; int kind; float s; } BR_Light;
/* the glow sprites the world draws (roadside lamps, tunnel strips, neon, reflectors, signs) near an eye point and in front of it,
 * for effects that want to react to them (lens streaks, bloom).  Returns the count written (<= max). */
int  br_world_lights(PG_V3 eye, PG_V3 fwd, float max_dist, BR_Light *out, int max);
void br_scenery_rebuild(void);                       /* called by br_track_load */

/* end of T2 additions */



/* =============================================================== T3 additions (traffic, rivals, car model: traffic.c ai.c car.c auto.c)
 * Phase 2: this block belongs to T3. Append new shared declarations HERE and nowhere else in this file.
 * Everything above the phase-2 blocks is frozen. */

/* ---- car classes and vehicle sizes (car.c holds the one tuning table for each) */
enum { BR_CLASS_COMPACT = 0, BR_CLASS_SPORT, BR_CLASS_SUPER, BR_CLASS_COUNT };
void        br_car_set_class(BR_Car *c, int car_class);     /* handling, box size and mass of a class (the player's car, rivals) */
int         br_car_class(const BR_Car *c);
const char *br_class_name(int car_class);
enum { BR_VEH_SMALL, BR_VEH_ESTATE, BR_VEH_VAN, BR_VEH_PICKUP, BR_VEH_BUS, BR_VEH_TRUCK, BR_VEH_LONG, BR_VEH_COUNT };   /* traffic size classes */
typedef struct {
    const char *name;
    float half_len, half_wid, height;      /* collision box half extents and body height, m   */
    float mass;                            /* relative to the player's car (1.0)              */
    float v_min, v_max;                    /* cruising speed range, m/s                       */
    float weight;                          /* share of the traffic mix                         */
} BR_VehicleInfo;
const BR_VehicleInfo *br_vehicle_info(int vclass);
int         br_traffic_vehicle(const BR_Car *c);            /* size class (BR_VEH_*) of a traffic car; cars.c picks the model from it */

/* ---- event kinds added by T3 (values are above anything in the frozen enum; other blocks must not reuse 300..329) */
enum {
    EV_RISK_STAGE = 300,   /* an ongoing risk changed grade.  a = car, b = BR_RISK_*, value = stars now (0 = it ended).  Drives the
                              two-line "ongoing risk" labels above the bar                                                          */
    EV_RISK_AWARD,         /* a pop-up award.  a = car, b = BR_RISK_B(type, stars) (see macros), value = points of this award       */
    EV_HORN,               /* a traffic car warns a car that is about to brush it.  a = traffic car, b = the car, value = gap m       */
    EV_FLASH,              /* an oncoming car flashes its lights.  a = traffic car, b = the car, value = gap m                         */
    EV_OVERTAKE,           /* a racer passed another on the road.  a = the one that gained, b = the one passed, value = new place     */
    EV_GAP,                /* at the lap line.  a = car crossing (player), b = the other car, value = seconds, + = other is ahead,
                              - = other is behind.  Two events per crossing (one for the car ahead, one for the car behind)           */
    EV_CAR_RUB,            /* every 3rd tick of car-to-car contact.  a, b = cars, value = relative sliding speed m/s                    */
    EV_ELIMINATED          /* elimination race: a = the car removed                                                                     */
};
/* risk types (b of EV_RISK_STAGE; low byte of b in EV_RISK_AWARD, the grade in bits 8..9) */
enum { BR_RISK_DRIFT, BR_RISK_ONCOMING, BR_RISK_NEAR_MISS, BR_RISK_AIR, BR_RISK_TAILGATE, BR_RISK_RAM, BR_RISK_RUB, BR_RISK_OVERTAKE, BR_RISK_COUNT };
#define BR_RISK_B(type, stars)   ((type) | ((stars) << 8))
#define BR_RISK_B_TYPE(b)        ((b) & 0xff)
#define BR_RISK_B_STARS(b)       (((b) >> 8) & 3)
const char *br_risk_name(int risk);                       /* "DRIFT", "ONCOMING", "NEAR MISS", ... plain words of our own              */
int   br_risk_stars(int car, int risk);                    /* grade now lit (0 = not active) for the ongoing-risk labels                */
float br_risk_metric(int car, int risk);                   /* running measure: metres (drift, oncoming), seconds (tailgate, rub), count */
/* extra reward reasons for br_boost_add (beyond the frozen BR_RW_*) */
enum { BR_RW_RAM = BR_RW_COUNT, BR_RW_RUB, BR_RW_OVERTAKE, BR_RW_ALL };

/* ---- the boost bar (units: 1.0 = one unit of length; the bar is 1..4 units long) */
#define BR_BAR_MAX_UNITS   4.0f
#define BR_BURN_SECONDS    7.0f                            /* one unit burns in this long (reference: 6 to 8 s)                         */
void  br_boost_wreck_reward(BR_Car *c);                    /* car wrecked a rival: bar full and one unit longer (max 4).  T3's wreck bookkeeping already calls it  */
void  br_boost_crash_penalty(BR_Car *c);                   /* car crashed: one unit shorter (min 1), content halved.  The old content is remembered for the cancel */
void  br_boost_penalty_cancel(BR_Car *c);                  /* the wreck was steered into a rival: undo the last crash penalty            */
void  br_boost_unlimited(BR_Car *c, int on);               /* hot-lap loan: the bar stays full and 4 units long                           */

/* ---- last contact (for wreck decisions, camera, audio) */
enum { BR_AGAINST_WALL, BR_AGAINST_TRAFFIC, BR_AGAINST_RIVAL, BR_AGAINST_WRECK };      /* what the car hit (a rival or the player counts as RIVAL; a wrecked car as WRECK) */
enum { BR_HIT_FRONT, BR_HIT_REAR, BR_HIT_LEFT, BR_HIT_RIGHT };                         /* where on the car, in its own frame */
typedef struct {
    int   valid;
    int   car;         /* the car this record is about                                                            */
    int   other;       /* the other car, -1 = wall                                                                 */
    int   against;     /* BR_AGAINST_*                                                                             */
    int   where;       /* BR_HIT_* on `car`                                                                        */
    int   oncoming;    /* 1 when the other car was driving against `car` (head-on traffic)                         */
    float rel_speed;   /* closing speed along the contact normal, m/s (>= 0)                                       */
    float rel_total;   /* total relative speed, m/s                                                                */
    float angle;       /* angle between `car`'s travel and the surface, rad: 0 = grazing, pi/2 = square on          */
    int   wreck;       /* 1 = judged a wreck candidate (EV_WRECK was raised)                                       */
    int   culprit;     /* car credited when it is a wreck (-1 none)                                                */
    int   reason;      /* BR_WRECK_* when wreck                                                                    */
    PG_V3 point;       /* world position of the contact                                                            */
    float age;         /* seconds since                                                                            */
} BR_Contact;
int  br_contact_last(int car, BR_Contact *out);            /* last contact of a car (any kind), 0 if none yet. Age grows each tick     */

/* ---- wreck bookkeeping.  EV_WRECK (a = victim, b = culprit or -1, value = BR_WRECK_*) is raised once per wreck, by the
 * contact code (cars, traffic, walls) or by br_drive_wreck().  At that moment T3 already did: crash penalty to the victim's bar,
 * wreck reward to the culprit (bar full + one unit), counters, escalating value, EV_TAKEDOWN (a = culprit, b = victim,
 * value = points).  T4 only has to show it, set BR_CF_WRECKED, and call br_drive_respawn() when the wreck is over.  If nobody
 * sets BR_CF_WRECKED within a tick T3 stands in (rivals sit still for 2.4 s then respawn; the player just loses speed). */
enum { BR_WT_PLAIN, BR_WT_WALL, BR_WT_TRAFFIC, BR_WT_PRESSURE, BR_WT_STREAK, BR_WT_REVENGE, BR_WT_DOUBLE, BR_WT_STEERED, BR_WT_SELF };
typedef struct {
    int victim, culprit, reason, type;
    int number;         /* the culprit's wreck count after this one */
    int streak;         /* wrecks in a row (each within 12 s of the last) */
    int value;          /* points awarded to the culprit (0 when there is none) */
    float rel_speed;
} BR_WreckInfo;
int  br_wreck_last(BR_WreckInfo *out);                     /* the latest wreck registered, 0 before the first                        */
void br_drive_wreck(int victim, int culprit, int reason, float rel_speed);   /* register a wreck (idempotent per victim until respawn)  */
void br_drive_wreck_steered(int wreck_car, int rival);     /* T4: a wreck (the player's) touched a rival: wrecks the rival for it and cancels its crash penalty */
void br_drive_respawn_ahead(BR_Car *c, float speed, float ahead);   /* the same, `ahead` metres further along the road (a stuck racer) */
void br_drive_respawn(BR_Car *c, float speed);            /* put a wrecked car back on the road near where it is, rolling at `speed` m/s, with 2 s of ghost */
int  br_drive_is_down(int car);                            /* 1 while the car is wrecked (flag or T3 stand-in)                        */
int  br_wreck_value(int n);                                /* escalating value of the n-th wreck (1-based): 150, 250, 350 ... max 1500 */

/* ---- statistics for the results screen */
typedef struct {
    float best_lap;                    /* s, 0 = none                                  */
    float longest_drift, longest_oncoming;   /* metres                                  */
    float drift_total, oncoming_total; /* metres                                        */
    float air_total, tailgate_total, rub_total;   /* seconds                            */
    int   near_misses, airs, rams, rubs, overtakes, crashes;
    int   wrecks;                      /* rivals this car wrecked                         */
    int   wrecks_by[4];                /* by BR_WRECK_* of the victim's wreck              */
    int   wrecks_steered, wrecks_pressure, wrecks_revenge, best_streak;
    int   pts_wreck, pts_aggressive, pts_crash, pts_skill;    /* the four lines of the points breakdown */
    float boost_burned;                /* seconds of boost                                */
    float boost_earned[BR_RW_ALL];     /* units earned per reason                         */
} BR_Stats;
const BR_Stats *br_stats(int car);
int   br_stats_points(int car);        /* total of the four lines                        */

/* ---- race bookkeeping (T7 builds the modes on these) */
void  br_race_setup(int rivals, int laps, int player_place, float start_kmh);   /* clear everything and place a rolling grid: `rivals` AI cars, the player in `player_place` (1-based) */
int   br_race_count(void);                                 /* racers in the race (player + rivals still in it)                          */
int   br_race_place(int car);                              /* 1-based current place, 0 if not in the race                                */
int   br_race_car_at(int place);                           /* car index at a place (1-based), -1 none                                     */
float br_race_gap_ahead(int car);                          /* seconds to the car in front (distance / own speed), -1 if leading          */
float br_race_gap_behind(int car);                         /* seconds to the car behind, -1 if last                                      */
int   br_race_finished(int car);                           /* finish place (1-based) once the car crossed the line, else 0              */
float br_race_finish_time(int car);                        /* s since the start, 0 if not finished                                        */
float br_race_clock(void);                                 /* s since br_race_setup, advances with br_dt()                                */
int   br_race_eliminate_last(void);                        /* elimination: remove the car in last place from the race (rivals leave the road); returns its index, -1 none */
int   br_race_eliminated(int car);
int   br_race_lap_count(void);                             /* laps of this race                                                           */
int   br_race_wrecks(int car);                             /* rampage counter: rivals wrecked by this car                                  */
int   br_race_next_wreck_value(int car);                   /* what its next wreck pays                                                    */

/* ---- traffic */
void  br_traffic_set_density(float passes_per_10s);        /* vehicles passed per 10 s (2 rural, 4 city; default 3; 0 = none)            */
float br_traffic_density(void);
int   br_traffic_live(void);                               /* live traffic vehicles (max 12)                                              */
float br_traffic_measured(void);                           /* passes per 10 s measured over the last 30 s                                  */
int   br_traffic_passed(void);                             /* vehicles passed by the player since the start                                */

/* ---- tuning knobs a mode may need */
void  br_ai_set_aggression(float k);                       /* 0..1 multiplier on the rivals' shove, block and grudge rates (default 0.6)    */
void  br_ai_set_skill(float k);                            /* 0.9..1.1 multiplier on rival pace (default 1.0)                               */
void  br_ai_freeze(int on);                                /* rivals hold still / drive on (intro cards)                                     */
float br_ai_gap_to_player(int rival);                      /* signed seconds, + = rival is ahead of the player                              */

/* ---- dev */
int   br_dev_simx(void);                                   /* BR_SIMX=n: run n simulation steps per rendered tick (headless measurements)   */

/* end of T3 additions */



/* =============================================================== T4 additions (crashes: crash.c debris.c camera.c)
 * Phase 2: this block belongs to T4. Append new shared declarations HERE and nowhere else in this file.
 * Everything above the phase-2 blocks is frozen. */

/* ---- camera (camera.c) -------------------------------------------------------------------------------------------------
 * The chase camera follows the reference (car 25..30 % of the width, centred at ~66 % of the height, constant size at any speed).
 * T5's effects read these instead of br_view()->speed01 (which is kept too). All are 0..1. */
float br_camera_edge_blur(void);     /* strength of the radial blur on the outer third of the frame: speed above ~60 % of the boosted top, plus boost */
float br_camera_streaks(void);       /* strength of light streaks and speed lines: mostly boost                                                  */
float br_camera_whip(void);          /* 0..1 peak mid-way through the whip pan into and out of a rival-wreck cutaway: smear the whole frame        */
/* A camera pose for THIS TICK only (crash.c uses it every tick of a crash shot).  blend 0 = chase camera, 1 = this pose.  Call before
 * br_camera_update() runs (i.e. from an update that runs earlier in the tick); the view fields br_view() returns follow the result. */
void br_camera_override(PG_V3 eye, PG_V3 target, float fov_deg, float roll, float blend);

/* ---- events T4 raises (kinds start at 64 so they cannot collide with the frozen enum or other tasks' additions; a consumer
 * that indexes an array by event kind must bound-check against EV_COUNT first) --------------------------------------------- */
enum {
    EV_CRASH_START = 64,   /* the PLAYER's wreck began.  a = player, b = culprit car (-1 none), value = cause (BR_WRECK_*)                   */
    EV_CRASH_IMPACT,       /* a wreck hit something.  a = car, b = BR_HIT_* what, value = strength 0..1 (rate-limited, <= ~6 per second)      */
    EV_CRASH_SLOWMO,       /* slow motion changed.  a = 1 start / 0 end, value = time scale now                                             */
    EV_CRASH_CUT,          /* the camera cut.  a = shot (BR_SHOT_*)                                                                         */
    EV_CRASH_END,          /* the player respawned.  a = player, value = consolation points paid                                            */
    EV_CUTAWAY_START,      /* a rival-wreck cutaway began.  a = victim rival, b = player                                                    */
    EV_CUTAWAY_END,
    EV_CRASH_BONUS,        /* points the crash system awards.  a = player, b = BR_BONUS_*, value = points                                     */
    EV_WRECK_GONE          /* a wreck was retired (traffic freed / rival handed back).  a = car                                             */
};
enum { BR_WRECK_LANDING = 4, BR_WRECK_HIT_WRECK = 5 };              /* causes beyond the frozen BR_WRECK_* (EV_WRECK value, EV_CRASH_START value) */
enum { BR_HIT_NONE, BR_HIT_GROUND, BR_HIT_BARRIER, BR_HIT_CAR_BODY };
enum { BR_SHOT_NONE, BR_SHOT_CLOSE_A, BR_SHOT_CLOSE_B, BR_SHOT_WIDE, BR_SHOT_CUTAWAY, BR_SHOT_BACK_TO_CHASE };
enum { BR_BONUS_CRASH, BR_BONUS_TAKEDOWN, BR_BONUS_DOUBLE };

/* ---- wrecks (crash.c) -------------------------------------------------------------------------------------------------- */
enum { BR_CRASHMODE_RACE = 0, BR_CRASHMODE_RAMPAGE = 1 };
void  br_crash_set_mode(int mode);          /* flow: the player's crash camera lasts 5.0 s in races (default) and 3.0 s in rampage          */
int   br_crash_mode(void);
void  br_crash_reset(void);                 /* flow: a new event starts (clears wreck counters and every wreck)                              */
/* Make a car a wreck NOW (anyone may call: contact code, the dev trigger).  cause = BR_WRECK_*, credit = the car that gets the takedown
 * (-1 none).  A car that already is a wreck, or the player during its respawn grace, is ignored. */
void  br_crash_begin(int car, int cause, int credit);
int   br_crash_is_wreck(int car);
/* T3 -> T4: report every car-to-car contact (once per contact is enough; repeats within 0.25 s are merged).  `a` and `b` are the two cars,
 * `normal` points from b to a, `closing` is the closing speed along it (m/s).  Contacts at >= ~6 m/s remember who shoved whom, so a wall
 * or traffic wreck within 1.5 s credits the shover.  Called by T3's contact code for every car pair (racers and traffic); T3 decides the wrecks. */
void  br_crash_report_contact(int a, int b, float closing, PG_V3 normal, PG_V3 point);
/* Hooks, so T2/T3 can plug in their own versions without T4 knowing their names.  Every field has a working default; a NULL field keeps it.
 * Crash init fills all of them with T2/T3 functions (the three bar hooks are NOT called by crash.c any more: T3's br_drive_wreck() books the bar once). */
typedef struct {
    void  (*boost_penalty)(BR_Car *player);                      /* the player's wreck is over: bar penalty (default br_boost_lose)                    */
    void  (*boost_cancel_penalty)(BR_Car *player);               /* the wreck took out a rival: no penalty (default: skips the penalty)                  */
    void  (*boost_reward)(BR_Car *player, int victim);           /* the player wrecked a rival (default: bar full and one length step longer)          */
    int   (*respawn_pose)(float near_s, float *s, float *d, float *speed_frac);   /* return 1 and fill: where the player comes back (T2); default computed here */
    void  (*respawn_car)(int car);                               /* a rival wreck is over: roll it back onto the road (T3); default places it 50 m ahead of the wreck */
    void  (*retire_car)(int car);                                /* a traffic wreck is over (default br_car_free)                                       */
} BR_CrashHooks;
BR_CrashHooks *br_crash_hooks(void);
/* T3: br_car_update() should call this once per tick for the player BEFORE br_car_step: while a rival-wreck cutaway runs the player's
 * car drives itself at the speed it had (steering from br_auto_controls).  Returns 1 and fills *out when the autopilot has the car.
 * Called from br_car_update(); there is no replay fallback any more. */
int   br_crash_autopilot(BR_Car *player, BR_Controls *out);
/* Flags other modules read */
int   br_crash_clock_paused(void);          /* 1 during a rival-wreck cutaway: the event clock (rampage) must stop                         */
int   br_crash_hud_hidden(void);            /* 1 during crash shots and cutaways: the HUD should not draw (the letterbox and text are ours) */
enum { BR_CS_NONE, BR_CS_CRASH, BR_CS_RESPAWN };
int   br_crash_state(void);                 /* the player's state: BR_CS_*                                                                 */
int   br_crash_cutaway(void);               /* 1 while a rival-wreck cutaway runs                                                          */
float br_crash_ghost_alpha(int car);        /* < 1 while a car is in its respawn grace (steady, never flickers): cars.c should draw it with this alpha */
/* Damage for T5's meshes: 0..1 crush per side after impacts (front/rear: nose and tail pushed in, left/right: flanks, roof: pressed down) */
typedef struct { float front, rear, left, right, roof, level; } BR_Damage;
void  br_crash_damage(int car, BR_Damage *out);
enum { BR_PART_BONNET = 1, BR_PART_BOOT = 2, BR_PART_BUMPER_F = 4, BR_PART_BUMPER_R = 8, BR_PART_DOOR_L = 16, BR_PART_DOOR_R = 32,
       BR_PART_WHEEL0 = 64, BR_PART_WHEEL1 = 128, BR_PART_WHEEL2 = 256, BR_PART_WHEEL3 = 512 };
int   br_crash_part_mask(int car);          /* bits of the parts that have flown off (cars.c: leave them out)                               */
/* The full model matrix of a wreck: exact rotation plus the non-uniform squash from the damage.  Returns 0 (and leaves *m) when the car is
 * not a wreck: cars.c should then use br_car_matrix().  Until cars.c calls it, br_car_matrix() sees the same rotation through yaw, pitch and
 * roll (set every tick by crash.c) and a vertical squash through c->susp. */
int   br_crash_matrix(const BR_Car *c, PG_M4 *m);
float br_crash_ground_y(const BR_Car *c);   /* road or ground height under a wreck (cars.c: put the blob shadow there, not under the tumbling hull) */
/* What the HUD may draw itself (crash.c draws all of this in its own overlay for now) */
typedef struct { char title[28]; int points; float age; int active; } BR_CrashPopup;
const BR_CrashPopup *br_crash_popup(void);
int   br_crash_description(char *buf, int n);   /* the live one-line description of the player's wreck ("WALL + AIR 1.2 S + ROLL 2 ..."), 0 when none */
float br_crash_letterbox(void);             /* 0..1 how far the 12 % bars are closed (they cut in at once: 0 or 1)                          */
/* Counters for the results screen */
typedef struct { int wrecks_caused, double_wrecks, own_crashes; int bonus_points; } BR_CrashStats;
const BR_CrashStats *br_crash_stats(void);

/* end of T4 additions */



/* =============================================================== T5 additions (art and effects: cars.c paint.c fx.c)
 * Phase 2: this block belongs to T5. Append new shared declarations HERE and nowhere else in this file.
 * Everything above the phase-2 blocks is frozen. */

/* ---- vehicle models (cars.c).  Model ids go in BR_Car.model, paint ids in BR_Car.paint.
 *  Race cars (class 0 compact, 1 sport, 2 super) have 4 paint schemes; traffic vehicles 2 or 3 (paint is taken modulo the count).
 *  BR_MODEL_PLAYER (0) is the Rook.  The old BR_MODEL_COUNT (1) is not the number of models: use br_cars_model_count(). */
enum {
    BR_CAR_ROOK, BR_CAR_PICO, BR_CAR_WASP,             /* class 0: compact  */
    BR_CAR_VESPER, BR_CAR_ARGO, BR_CAR_TALON,          /* class 1: sport    */
    BR_CAR_HALCYON, BR_CAR_NIMBUS,                     /* class 2: super    */
    BR_NUM_RACE_MODELS,
    BR_TRAF_SMALL = BR_NUM_RACE_MODELS, BR_TRAF_ESTATE, BR_TRAF_VAN, BR_TRAF_PICKUP, BR_TRAF_COACH, BR_TRAF_BOX, BR_TRAF_ARTIC, BR_TRAF_TAXI,
    BR_NUM_MODELS_ALL
};
int         br_cars_model_count(void);                          /* 16                                                       */
const char *br_cars_model_name(int model);
int         br_cars_model_class(int model);                     /* race cars 0..2, traffic -1                                */
int         br_cars_paints(int model);                          /* paint schemes                                             */
void        br_cars_dims(int model, float *half_len, float *half_wid, float *height);   /* visual size in metres (for collision boxes) */
int         br_cars_lod_tris(int model, int lod);               /* triangles of the whole vehicle (body + wheels) at LOD 0 / 1 */

/* Detachable parts.  A bit set in BR_CarDraw.missing hides that part; br_cars_panel() returns the mesh to draw it as debris. */
enum { BR_PANEL_BONNET = 1, BR_PANEL_BOOT = 2, BR_PANEL_FBUMP = 4, BR_PANEL_RBUMP = 8, BR_PANEL_DOOR_L = 16, BR_PANEL_DOOR_R = 32,
       BR_PANEL_WHEEL_FL = 64, BR_PANEL_WHEEL_FR = 128, BR_PANEL_WHEEL_RL = 256, BR_PANEL_WHEEL_RR = 512 };
typedef struct BR_CarDraw {
    int      model, paint;
    float    damage;           /* 0..1: darkening and a scuffed/dented overlay                                     */
    unsigned missing;          /* BR_PANEL_* bits that are gone                                                    */
    float    brake, reverse;   /* lamp state 0..1                                                                  */
    float    headlight;        /* 0..1 night level for the head lamps and road pools (default: br_cars_night())      */
    float    boost_fx;         /* 0..1: exhaust jets (race cars)                                                   */
    float    wheel_rot, steer; /* radians                                                                          */
    int      lod;              /* -1 automatic (by distance), 0 or 1                                               */
    PG_Color tint;             /* multiplies the paint (white = none)                                              */
    const PG_M4 *matrix;       /* model matrix: origin on the road under the car, -z forward, y up.  Squash and tumble go here;
                                  every mesh is closed and shares vertices, so a non-uniform scale never opens a crack. */
    int      signal;           /* indicator: -1 left, +1 right, 0 off (br_cars_draw_init fills it from br_traffic_signal) */
} BR_CarDraw;
void  br_cars_draw_init(BR_CarDraw *cd, const BR_Car *c, const PG_M4 *m);   /* fill from a car (flags, damage table, night)  */
void  br_cars_draw_ex(const BR_CarDraw *cd);                        /* call inside BR_PH_OBJECTS                              */
void  br_cars_set_damage(int car_index, float damage01, unsigned missing_mask);   /* T4: per car, each tick; defaults 0, 0    */
float br_cars_damage(int car_index);
unsigned br_cars_missing(int car_index);
void  br_cars_set_night(float night01);                             /* T2/T7: 0 day .. 1 night; head lamps and pools follow  */
float br_cars_night(void);
int   br_cars_tris_frame(void);                                     /* triangles the vehicles cost in the last frame           */
int   br_cars_drawn_frame(void);                                    /* vehicles drawn in the last frame                        */
typedef struct { const PG_Mesh *mesh; PG_Tex tex; PG_V3 centre; float radius; int tris; } BR_Panel;
/* part: 0 bonnet, 1 boot, 2 front bumper, 3 rear bumper, 4 door L, 5 door R, 6..9 wheel FL FR RL RR.  Returns 0 when the model has no such part.
 * The mesh is centred on its own centroid; `centre` is that point in car space.  Draw it with  M_world * translate(centre)  at rest and
 * any matrix of your own once it flies (tint the texture with your fade).  Meshes are shared: never modify or free them. */
int   br_cars_panel(int model, int paint, int part, BR_Panel *out);

/* ---- effects (fx.c) */
enum { BR_BIT_GLASS, BR_BIT_PLASTIC, BR_BIT_METAL, BR_BIT_DIRT };
void  br_fx_bits(PG_V3 pos, PG_V3 vel, int n, int kind, PG_Color col);   /* small tumbling shards (glass / plastic / metal / dirt)   */
void  br_fx_impact(PG_V3 pos, PG_V3 normal, float strength01);           /* sparks + bits + puff for a hit; pos ~0.4 m above the road */
void  br_fx_scrape(PG_V3 pos, PG_V3 along, float speed);                 /* one tick of wall-scrape sparks; along = travel direction   */
void  br_fx_dust(PG_V3 pos, PG_V3 vel, float size);
void  br_fx_land(PG_V3 pos, float strength01);                           /* landing puff                                               */
void  br_fx_smoke_dark(PG_V3 pos, float strength01);                     /* a wreck's smoke trail: call once a tick while it burns out */
void  br_fx_skid(int key, PG_V3 contact, int on);                        /* manual skid marks; key 0..127 names one wheel of one car   */
void  br_fx_flames(const PG_M4 *car, const PG_V3 *exhaust_local, int n, float strength01);   /* boost jets; cars.c calls it                */
void  br_fx_light(PG_V3 pos, float size, PG_Color col, float intensity); /* a glow sprite that smears into a line at speed: call per light */
void  br_fx_set_blur(float strength01);                                  /* T4: edge blur / radial streaks for THIS tick (0..1); unset ticks use the speed default */
float br_fx_blur(void);
void  br_fx_clear(void);                                                 /* drop every particle and skid mark (respawn, new event)     */
int   br_fx_tris_worst(void);                                            /* worst-case triangles of all pools (budget log)             */

/* ---- HUD art (art_hud.c): a painted 256x256 sheet (SDL texture, made on first use), a 24 px capital/digit font, plates, medals,
 *      stars, the four-step boost bar and controller glyphs.  Draw only in BR_PH_OVERLAY.  Rectangles are in sheet pixels. */
enum {
    BRA_DIAL_PLATE,     /* 160x44  speed read-out plate (dark glass, slanted corners); draw the digits over it                      */
    BRA_BOOST_FRAME,    /* 200x28  four-step bar frame (4 equal cells, notches); interior x 4..196, y 5..23 (cells of 48, dividers at x = 52, 100, 148) */
    BRA_BOOST_FILL,     /* 192x18  the fill (cool blue to white, no flame), draw a left fraction of it inside the frame             */
    BRA_BOOST_CAP,      /* 24x28   end piece for a longer bar                                                                       */
    BRA_PLATE_POS,      /* 96x40   position plate ("3/6") */
    BRA_PLATE_LAP,      /* 96x40   lap plate */
    BRA_PLATE_WIDE,     /* 160x32  generic banner plate (rewards, messages) */
    BRA_MEDAL_BRONZE, BRA_MEDAL_SILVER, BRA_MEDAL_GOLD,       /* 40x48 each */
    BRA_MEDAL_NONE,     /* 40x48   empty slot */
    BRA_STAR_ON, BRA_STAR_OFF,                                /* 24x24 */
    BRA_BTN_A, BRA_BTN_B, BRA_BTN_X, BRA_BTN_Y,               /* 28x28 */
    BRA_BTN_LT, BRA_BTN_RT, BRA_BTN_LB, BRA_BTN_RB,           /* 40x28 (triggers and bumpers) */
    BRA_BTN_DPAD, BRA_BTN_STICK, BRA_BTN_START, BRA_BTN_BACK, /* 28x28 / 40x28 */
    BRA_COUNT
};
typedef struct { int x, y, w, h; } BR_ArtRect;
const BR_ArtRect *br_art_rect(int which);                                /* the rectangle of a piece in the sheet                      */
SDL_Texture *br_art_sheet(SDL_Renderer *r);                              /* the 256x256 sheet (created on first call)                  */
void  br_art_draw(SDL_Renderer *r, int which, float x, float y, float w, float h, PG_Color tint);   /* a whole piece, stretched to w x h   */
void  br_art_draw_frac(SDL_Renderer *r, int which, float x, float y, float w, float h, float frac, PG_Color tint);   /* left `frac` of a piece (bars) */
float br_art_text_width(float height_px, const char *s);
void  br_art_text(SDL_Renderer *r, float x, float y, float height_px, PG_Color c, const char *s);   /* digits, capitals and : . / - + x % ! ? ' ; height 24 is 1:1 */

/* end of T5 additions */



/* =============================================================== T6 additions (audio: audio.c music.c)
 * Phase 2: this block belongs to T6. Append new shared declarations HERE and nowhere else in this file.
 * Everything above the phase-2 blocks is frozen. */

/* ---- AUDIO ENTRY POINTS (audio.c, music.c).  Everything is also driven from the event queue and the car state, so the game
 * sounds right without any call below; these let other modules say what the queue cannot (crash camera, slow motion, impacts with
 * a strength) and are all safe to call from any update(), any number of times (each is rate limited or idempotent).
 * Who calls what:
 *   T4 crash.c/camera.c : br_audio_crashcam(1) when the crash camera cuts in and (0) when control returns (the respawn), br_audio_wreck()
 *                         when a wreck starts (EV_WRECK already does it), br_audio_impact()/br_audio_debris() for each tumble impact,
 *                         br_audio_rivalcam(1/0) around the rival wreck cutaway, br_audio_slowmo(k) when the time scale changes
 *                         (the audio also follows br_timescale() by itself), br_audio_respawn() at the respawn.
 *   T3 car.c/ai.c/traffic.c : br_audio_shunt() for car to car contact with a strength (EV_HIT_CAR is handled), br_audio_boom() when
 *                         the bar grows after a takedown (EV_TAKEDOWN schedules it by itself 1.9 s later), br_audio_reward(grade),
 *                         br_audio_set_class() when a rival gets a car.
 *   T7 flow/hud/save : br_music_play() on the title (BR_TRK_MENU), at event start (the region's track), br_music_stop() on leaving, the
 *                         pause menu option calls br_music_set_enabled(), br_music_results() on the results screen, br_audio_sting()
 *                         for medals, unlocks and the start; br_audio_set_class() at car select. */
enum { BR_ENG_COMPACT, BR_ENG_SPORT, BR_ENG_SUPER, BR_ENG_COUNT };
enum { BR_STING_LAP, BR_STING_FINISH, BR_STING_MEDAL_BRONZE, BR_STING_MEDAL_SILVER, BR_STING_MEDAL_GOLD, BR_STING_START,
       BR_STING_TAKEDOWN, BR_STING_RESPAWN, BR_STING_UNLOCK, BR_STING_COUNT };
enum { BR_TRK_COAST, BR_TRK_CITY, BR_TRK_MOUNTAIN, BR_TRK_MENU, BR_TRK_COUNT };       /* music tracks: one per region, and the menu loop */

void  br_audio_set_class(int car_index, int engine_class);       /* BR_ENG_*: which engine a car sounds like (player default sport; rivals index % 3) */
void  br_audio_impact(float strength, PG_V3 pos);                /* 0..1: < 0.2 tap, < 0.5 thud, < 0.8 crunch, above that a big crunch; pos zero = at the player */
void  br_audio_shunt(float strength, PG_V3 pos);                 /* car to car metal, 0..1                                                      */
void  br_audio_debris(float strength, PG_V3 pos);                /* parts clattering                                                            */
void  br_audio_wreck(int victim_car, int reason);                /* the big layered wreck (about 4.6 s); reason = BR_WRECK_*; 3 s lockout per car */
void  br_audio_duck(float db, float attack_ms, float hold_ms, float release_ms);   /* duck music and engine by db (negative or magnitude) */
void  br_audio_crashcam(int on);                                 /* player crash camera: -11.5 dB, low-passed feel, back in 0.5 s after off      */
void  br_audio_rivalcam(int on);                                 /* rival wreck cutaway: -7.5 dB                                                */
void  br_audio_slowmo(float factor);                             /* 0 < factor < 1 pitches sustained sounds down; 1 or 0 = follow br_timescale() */
void  br_audio_reward(int grade);                                /* 0 tick, 1 near miss, 2 big, 3 takedown                                      */
void  br_audio_boom(void);                                       /* the low boom when the boost bar grows                                       */
void  br_audio_sting(int kind);                                  /* BR_STING_*                                                                  */
void  br_audio_respawn(void);                                    /* revs restart low, ducks release                                             */

void  br_music_play(int track);                                  /* BR_TRK_*; the same track again keeps playing                                 */
void  br_music_stop(void);                                       /* fade out (0.6 s)                                                           */
void  br_music_set_enabled(int on);                              /* the pause menu switch: off silences and stops scheduling                     */
int   br_music_enabled(void);
int   br_music_playing(void);                                    /* current BR_TRK_* or -1                                                      */
void  br_music_results(int then_track);                          /* results sting on the music bus, then then_track (or silence for -1)          */
int   br_music_key(void);                                        /* tonic pitch class (0..11) of the current track, -1 when none                  */
void  br_music_volume(float v);                                  /* 0..1 user level, default 1                                                  */

/* end of T6 additions */

/* ===== Integration additions ============================================================================================== */
#define BR_DEV_DUMMY 0x44554D4D          /* BR_Car.ai_i[7] of crash_dev's kinematic stand-ins: drivers' perception, the AI and traffic code leave them alone */
int  br_car_finite(const BR_Car *c);     /* 1 when every number a track query or the renderer reads is finite                */
void br_car_recover(BR_Car *c);
void br_sim_tick(void);                  /* main.c: one whole tick of every module but flow/auto (BR_SIMX repeats it)                  */
void br_race_start(void);                /* main.c: a race on the loaded track (rules, density, grid, night, music, engines, camera); T7's flow calls it */          /* re-place a car with a non-finite state on the road at its last good place (logs once) */



/* ===== T7 additions (flow, menus, hud, save) ============================================================================= */
int  br_flow_scene(void);                /* 0 flat menu backdrop, 1 the world (track scene), 2 the garage (turntable)                       */
int  br_flow_hud_on(void);               /* 1 while the race HUD should draw                                                              */
int  br_flow_race_active(void);          /* 1 while an event is being driven (not finish camera, results or menus)                         */
int  br_flow_pause_active(void);         /* 1 while the pause menu is up                                                                   */
int  br_flow_lost_pad(void);             /* 1 while the controller is missing during a race                                                */
int  br_flow_screen(void);               /* flow.h SC_*                                                                                    */
int  br_flow_in_race(void);            /* 1 on the race screen (driving, finish camera, pause)                                           */
int  br_flow_pad(void);                  /* index of the controller in use, -1                                                              */
void br_flow_start(void);                /* after every module init: routes to the first screen (dev switches included)                    */
void br_flow_tick(void);                 /* end of every simulation tick: lap / finish / wreck / clock rules of the event modes            */
void br_flow_render_scene(SDL_Renderer *r);   /* the garage scene when scene == 2                                                          */
int  br_dev_auto_env(void);              /* 1 only when the developer set BR_AUTO (not the attract override)                                */
void br_auto_pilot(int on);             /* flow: switch the dev autopilot override on / off (title attract flyby)                         */
/* end of T7 additions */
/* ===== FX polish additions ================================================================================================ */
void br_fx_wreck_cloud(PG_V3 pos, PG_V3 vel, float size, float level);   /* layered dust / smoke that trails a tumbling wreck (call every ~0.1 s) */
void br_fx_glitter(PG_V3 pos, PG_V3 vel, int n);                         /* glass glitter: small bright bits that twinkle slowly                  */

/* =============================================================== T8 additions: track engine v2 (track*.c, world_*.c)
 * Strands, extended s.  The track is a set of STRANDS: strand 0 is the SPINE (the lap, closed, s = 0..L); every branch (a fork that
 * rejoins) and every cross street of a junction is another strand.  A position on the road is still ONE float `s` plus the lateral
 * offset d: strand k lives at s = k * 32768 + local.  Every old query (br_track_at, br_track_world, br_track_height, br_track_nearest,
 * br_track_surface ...) therefore works for a car on a branch without change; br_track_nearest() moves a car from one strand to the
 * next by itself where they join.  What changes for code that did arithmetic on s:
 *   br_track_wrap(s)  = the RACE coordinate: the spine s that is equivalent to s (a branch maps linearly between its two joints), 0..L.
 *                       Use it to index tables built on the spine (curvature plans).  It never moves a car.
 *   br_track_norm(s)  = s normalised inside its own strand (wraps on the spine, clamps on a branch or cross street).
 *   br_track_delta(a, b) = metres along the strand when a and b are on the same strand, else the difference of the race coordinates.
 *   br_track_pdelta(a, b) = difference of the race coordinates always (lap and position logic: s_total grows by this).
 * Lookahead past the end of a strand continues onto the strand it joins (br_track_world(c->s + 40, d) just works), and past a fork
 * onto the branch if br_track_route_prefer() asked for it. */
enum { BR_TF_OVER = 256, BR_TF_UNDER = 512, BR_TF_JUNCTION = 1024, BR_TF_WORKS = 2048, BR_TF_FORK = 4096 };      /* more BR_TrackPoint.flags */
enum { BR_XF_OPEN_L = 1, BR_XF_OPEN_R = 2, BR_XF_JUNC = 4, BR_XF_TAPER_L = 128, BR_XF_TAPER_R = 256 };           /* BR_TrackPoint.xflags */
enum { BR_MED_DOUBLE, BR_MED_DASH, BR_MED_NONE, BR_MED_KERB, BR_MED_BARRIER, BR_MED_TREES };
enum { BR_EDGE_AUTO, BR_EDGE_BEAM, BR_EDGE_JERSEY, BR_EDGE_KERB, BR_EDGE_WALL, BR_EDGE_CLIFF, BR_EDGE_OPEN, BR_EDGE_WATER };
enum { BR_STRAND_MAIN, BR_STRAND_BRANCH, BR_STRAND_CROSS };

typedef struct {
    float el, er;          /* asphalt edges (parking lanes included)                                                        */
    float wl, wr;          /* barrier / wall inner faces, positive                                                          */
    float med_half;        /* half width of the median strip (0: only painted)                                              */
    int   med;             /* BR_MED_*                                                                                      */
    int   edge_l, edge_r;  /* BR_EDGE_*                                                                                     */
    float lane_w;
    int   lanes_left, lanes_right;   /* lanes (whole or tapering) left / right of the median                                */
    int   open_l, open_r;  /* 1: no barrier on that side here (fork, merge, junction opening)                              */
    int   divided;         /* 1: a solid median (kerb strip, barrier, trees) separates the directions at s                  */
    float park_l, park_r;  /* parking lane widths                                                                           */
    int   flags;           /* PF_* bits of the profile (bus lane, tram, works ...)                                          */
    float nl_f, nr_f;      /* fractional lane counts (a lane that is appearing / vanishing counts less than 1)               */
} BR_RoadXS;
void  br_track_xs(float s, BR_RoadXS *out);                       /* the whole cross-section at s                           */
float br_track_wall_side(float s, int side);                      /* barrier distance on one side (-1 left, +1 right)       */
int   br_track_lanes_for(float s, int dir, int *idx, int max);    /* indices into br_track_lanes() that are legal for traffic direction dir (+1 / -1) */
float br_track_snap_lane(float s, float d, int dir);              /* centre of the nearest driving lane that is legal for dir (d is returned unchanged if none) */
int   br_track_oncoming(float s, float d);                        /* 1 if d lies on the surface of a lane that comes towards the route */
int   br_track_parking(float s, int side, float *d_centre, float *width);   /* parking lane on that side at s: 1 and its centre / width; traffic.c parks cars there (PF_PARKED) */
int   br_track_barrier_between(float s);                          /* 1 if a median barrier separates the directions at s    */

int   br_track_strand_count(void);
int   br_track_strand(float s);                                   /* strand index of an extended s                           */
int   br_track_strand_kind(int strand);                           /* BR_STRAND_*                                             */
float br_track_strand_len(int strand);
float br_track_strand_base(int strand);                           /* extended s of local 0                                   */
float br_track_norm(float s);
float br_track_progress(float s);                                 /* race coordinate 0..L (see above)                         */
float br_track_pdelta(float from_s, float to_s);
int   br_track_seg_count(void);                                   /* dense segments over all strands (br_track_segments() is the same) */
float br_track_seg_s0(int seg);                                   /* extended s of the start of a dense segment              */
int   br_track_seg_strand(int seg);

typedef struct {
    int   strand;          /* the branch's strand index                                                                       */
    float s_from, s_to;    /* spine s of the diverging gore and of the merge                                                  */
    float len;             /* metres of the branch                                                                            */
    int   side;            /* +1 leaves to the right of the direction of play, -1 to the left (a reversed route)              */
    int   lanes;           /* lanes of the branch                                                                              */
    int   open_traffic, closed_race;
    float s_enter, s_exit; /* extended s of local 0 and of the end                                                            */
    float d_enter;         /* spine lateral offset of the branch's first lane centre at the gore                              */
} BR_Branch;
int   br_track_branch_count(void);
int   br_track_branch(int i, BR_Branch *out);
int   br_track_fork_ahead(float s, float max_dist, BR_Branch *out);   /* the next fork on the spine within max_dist ahead of s (s on the spine or a branch) */
void  br_track_route_prefer(int branch_strand, int take);          /* lookahead past that fork follows the branch (1) or the spine (0, default) */
int   br_track_route_taken(int branch_strand);
int   br_track_on_branch(float s);                                 /* strand of s if it is a branch, else 0                    */

typedef struct {
    int   index, strand;   /* junction index, strand of the cross street                                                     */
    float s;               /* spine s of the crossing                                                                          */
    PG_V3 pos;             /* world position of the centre                                                                     */
    float angle;           /* degrees between the spine and the cross street                                                   */
    float cross_s;         /* extended s of the crossing point on the cross street                                              */
    float cross_s0, cross_s1;   /* extended s of both ends of the cross street                                                 */
    float conflict_a, conflict_b;   /* extended s on the cross street between which a car is on the route's asphalt            */
    float stop_a, stop_b;  /* stop lines on the cross street (extended s), approach from the s0 end / from the s1 end         */
    int   lanes_a, lanes_b;/* lanes of the cross street that travel in the direction of increasing / decreasing s            */
    float cycle, cross_green;   /* signal timing: cycle (s), seconds of green for the cross street                             */
    float half_width;      /* half width of the cross street's asphalt                                                         */
} BR_Junction;
int   br_junction_count(void);
int   br_junction(int i, BR_Junction *out);
int   br_junction_ahead(float s, float max_dist);                  /* index of the next junction within max_dist ahead of s on the spine, or -1 */
int   br_junction_signal(int i, float t);                          /* 0 route green, cross red; 1 route amber; 2 cross green, route red; 3 cross amber (t = seconds) */
typedef struct { float s_enter, s_exit; int dir; float d; float width; int strand; } BR_XPath;
int   br_junction_paths(int i, BR_XPath *out, int max);            /* every lane of the cross street: a car at s_enter drives dir * speed until s_exit, on lateral offset d */

/* routes: forward / reverse / sub-loops / links of the same location */
int   br_track_route_count(int track);
const char *br_track_route_name(int track, int route);
int   br_track_load_route(int track, int route, int reverse);      /* like br_track_load; returns 0 on success */
int   br_track_reversed(void);
int   br_track_route_index(void);
int   br_track_is_open(void);                                      /* 1 for a link route: s does not wrap and the race ends at br_track_length() */

/* the map: polylines for a minimap or a course preview */
int   br_track_polyline(int strand, float step, float *xz, int max_pts);   /* x, z pairs (world metres), returns the point count */
void  br_track_bounds(float *minx, float *minz, float *maxx, float *maxz);
float br_track_start_s(void);                                      /* spine s of the start line (0 on a loop, after the lead-in on a link route) */
float br_track_finish_s(void);                                     /* spine s of the finish line of a link route, -1 on a loop (the lap line is the start line) */
int   br_track_kit(float s);                                       /* scenery kit (KIT_* of track_def.h) at s                    */
int   br_track_overhead(float s, float *clearance);                /* 1 and the clear height over the road if a structure spans s */
int   br_track_valid(void);                                        /* 1 if the validator found no error in the loaded track */
void  br_track_dump(void);                                         /* the lap as a table in the log (also BR_TRACKDUMP=1 at load) */

/* end of T8 additions */
/* ===== AI additions (rivals, traffic, autopilot: ai*.c traffic*.c drive_line.c drive_race.c auto.c) ===================== */
/* Modes: flow should call br_ai_set_mode() and br_ai_set_difficulty() BEFORE br_race_setup().  Without them the AI infers the mode from
 * what it can see (crash mode = rampage, one rival = duel, no rival = hot lap, the first elimination = elimination) and the difficulty
 * from the class and the track (compact on the first tracks about 0.25, super on the last about 0.85). */
enum { BR_AIMODE_RACE, BR_AIMODE_RAMPAGE, BR_AIMODE_DUEL, BR_AIMODE_ELIM, BR_AIMODE_SERIES, BR_AIMODE_HOTLAP, BR_AIMODE_COUNT };
void  br_ai_set_mode(int mode);                  /* BR_AIMODE_*, applies to the next br_race_setup() */
int   br_ai_mode(void);                          /* the mode of the race in progress */
void  br_ai_set_difficulty(float k);             /* 0..1 for the next br_race_setup(): scales pace, aggression, mistakes (default inferred) */
float br_ai_difficulty(void);                    /* the value in use */
int   br_ai_character(int car);                  /* the rival's driver, 0..7, -1 for anyone else */
const char *br_ai_name(int car);                 /* "MARA VOSS": for the HUD's rival tags ("" when not a rival) */
const char *br_ai_character_name(int idx);       /* the eight characters, idx 0..7 */
enum { BR_AIINT_DRIVE, BR_AIINT_FOLLOW, BR_AIINT_PASS, BR_AIINT_DEFEND, BR_AIINT_SHOVE, BR_AIINT_REVENGE, BR_AIINT_RECOVER, BR_AIINT_WRONG, BR_AIINT_COUNT };
int   br_ai_intent(int car);                     /* what a rival is doing now (BR_AIINT_*): the HUD may tag SHOVE / REVENGE, audio may react */
int   br_traffic_signal(int car);                /* a traffic car about to change lane: -1 left, +1 right, 0 none (cars.c: indicator) */
int   br_traffic_free_parked_near(const BR_Car *c, float r);   /* frees parked wrecks near a stuck racer */
int   br_traffic_pileups(void);                  /* traffic cars wrecked by a wreck in their lane so far (stats) */
/* the dev autopilot's skill: 0 novice, 1 average, 2 expert (BR_AUTO_SKILL, default 1) */
void  br_auto_set_skill(int level);
int   br_auto_skill(void);
void  br_ai_stats_run(void);                     /* BR_AISTATS=1: the headless measurement batch (auto.c init calls it) */
/* the takedown funnel (dev stats): how far attacks get */
typedef struct { int attempts, alongside, hard, rear, ooc, ooc_wreck, pins, pin_wreck, spun; } BR_ContactFunnel;
float br_contact_ooc(int car);                   /* 0 in control; else the share of the out-of-control time still to run (the AI steers by 1 - this) */
const BR_ContactFunnel *br_contact_funnel(void);
void  br_contact_funnel_reset(void);
void  br_ai_funnel_attempt(int alongside);       /* ai_race.c: a shove intent began / its target was reached alongside */
float br_contact_side_push_t(int car);          /* seconds since the car was shoved sideways by another racer (9 = long ago) */
/* end of AI additions */

/* ===== Adoption additions (the race code on the track engine: strands, open routes, forks, junctions) ================================ */
/* Forks.  A driver on the spine decides once per fork whether to take the branch (by character and the speed profile of both ways).  Branches closed to
 * racing (a reversed route) are never taken.  The policy forces it for tests and events: -1 by character (default), 0 never, 1 always. */
void  br_ai_set_fork_policy(int p);
int   br_ai_fork_policy(void);
int   br_ai_forks_taken(void);                   /* branches entered by racers since the stats were reset (dev stats) */
/* Cross traffic at junctions (traffic_cross.c): cars on the cross street released in bursts when the signal gives the cross street green and no racer is
 * too close to the junction to see them.  `unfair` counts cross cars that were in the conflict zone while a racer was closer than it could avoid. */
typedef struct { int spawned, unfair, racer_hits, passed; } BR_CrossStats;
void  br_traffic_cross_stats(BR_CrossStats *out);
void  br_traffic_cross_stats_reset(void);
/* Route and direction of an event (flow_route.c).  An open (link) route allows race, duel and series legs only. */
void     br_flow_set_event_route(int ev, int route, int reverse);
void     br_flow_event_route(int ev, int *route, int *reverse);
int      br_flow_mode_allowed(int mode, int open_route);
int      br_flow_load_for_event(int ev, int layout, int mode);     /* 0 on success; safe fallbacks */
uint32_t br_route_best_ms(int layout, int route, int rev);
int      br_route_record(int layout, int route, int rev, float seconds);
/* HUD pieces of hud_route.c (open-route plate, cues, minimap) */
void hud_route_reset(void);
void hud_route_update(void);
void hud_draw_minimap(SDL_Renderer *r);
void hud_draw_route_plate(SDL_Renderer *r, void (*plate_fn)(SDL_Renderer *, float, float, float, float, PG_Color));
/* end of Adoption additions */
/* ======================================================================== World pipeline additions (locations; world_loc.c)
 * Fifteen planned locations in three regions (Sunward Coast, Iron Basin, Frost and Wild) plus ten link routes.  Every location has a
 * LAYOUT INDEX for br_track_load(); 0..5 are the six legacy tracks (unchanged), 6..9 are dev layouts (engine test, long loop, chain
 * test, kit showroom), the locations follow from BR_LOC_FIRST in registry order, then the link routes from BR_LINK_FIRST.  A location
 * that is not built yet loads a legacy layout of its region, so every index is playable.  Routes (forward, reverse, short loop ...) are
 * the ordinary br_track_route_*() calls on the layout index. */
#define BR_LOC_FIRST   10
#define BR_LOC_N       15
#define BR_LINK_FIRST  25
#define BR_LINK_N      10
int         br_loc_count(void);                                    /* 15 */
const char *br_loc_id(int k);                                      /* "marina-mile" */
const char *br_loc_name(int k);                                    /* "Marina Mile" */
const char *br_loc_region_name(int region);                        /* "Sunward Coast" ... */
int         br_loc_region(int k);                                  /* BR_REGION_* */
int         br_loc_built(int k);                                   /* 1 = a real location, 0 = still a stand-in */
int         br_loc_layout(int k);                                  /* layout index for br_track_load */
const char *br_loc_landmark(int k);                                /* what the landmark is called, "" when none */
float       br_loc_lap_estimate(int k);                            /* seconds, 0 when not built */
float       br_loc_length(int k);                                  /* spine length in metres, 0 when not built */
int         br_loc_map(int k, float *xy, int max_pts);             /* map polyline (x east, y north, metres) of the spine, 0 when not built */
int         br_loc_link_count(void);                               /* 10 */
int         br_loc_link_layout(int k);                             /* layout index of link route k */
int         br_loc_link_ends(int k, int *from_loc, int *to_loc);   /* the two locations it joins; returns 1 when both are built (the route exists) */
int         br_track_loc(void);                                    /* registry index of the loaded location, -1 when none (legacy / dev / link) */

/* ---- engine API requests (world engine fixes) ---- */
/* the nearest point on a strand a RACE car can be on: the spine or an open branch, never a junction cross street or a closed ramp.  Same arguments and
 * result as br_track_nearest (a hint that lies on a cross street starts a global search of the race strands). */
float br_track_nearest_race(float x, float z, float hint_s, float *d);
/* which fork branches a lookahead follows is a property of the QUERY: bit k of a BR_RoutePref = take the branch of strand k (BR_Branch.strand).  The
 * _pref queries answer under that mask whatever br_track_route_prefer() last set (that call only edits the default mask of plain queries). */
typedef unsigned BR_RoutePref;
void         br_track_at_pref(float s, BR_RoutePref prefer, BR_TrackPoint *out);
float        br_track_norm_pref(float s, BR_RoutePref prefer);            /* br_track_norm under the mask: the s a lookahead lands on */
BR_RoutePref br_track_route_mask(void);                                   /* the default mask (what br_track_route_prefer built) */

/* ---- world culling (the SDK keeps 8000 BG triangles and drops what is submitted after that, i.e. the NEAR segments of a far-to-near draw) ---- */
int  br_scenery_segment_tris(int seg, int lod, int against);              /* BG triangles of the roadside objects of a segment at a detail level */
void br_scenery_segment_ex(int seg, int object_lod, int against);         /* object_lod < 0 draws only the glows (objects culled), else the objects at that level */
int  br_scenery_bg_front(void);                                           /* BG triangles the backdrop phase (sky, floor, ridges, landmarks) used this frame */
int  br_track_cull_dropped(void);                                         /* dev: far segments the last frame dropped to fit the BG triangle budget (0 normally) */

void  br_fx_roadglow(PG_V3 pos, PG_V3 dir, float len, float wid, PG_Color col, float inten);   /* a soft lit patch on the road: head lamp pools and tail washes at night */

/* end of world pipeline additions */

#endif /* BR_H */
