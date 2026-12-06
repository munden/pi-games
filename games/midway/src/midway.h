/* midway.h - the shared contract of the Midway carnival game.
 *
 * ONE game, MANY booths.  The core (main.c, ball.c, art.c, fx.c, prize.c, phys3.c) owns the street, the
 * camera, the thrown balls, the booth shell, prizes, particles and sounds.  Every carnival game is one
 * file, booth_<name>.c, that fills in a MwBooth and draws / simulates only what stands inside its booth.
 * A booth file never touches another booth's file and never changes this header.
 *
 * HOW IT IS PLAYED.  The touch frame stands free as a hoop and the child throws real play balls through
 * it.  A ball crossing the frame is seen as a very short touch somewhere on the canvas.  So:
 *   - every touch DOWN is a throw.  There is no drag, no swipe, no aiming gesture.
 *   - the virtual ball appears where the real one crossed and flies INTO the picture, to the thing
 *     drawn under that pixel.  What you throw at is what you hit.  (A finger tap does the same.)
 *   - the only non-throw control is hold-to-walk (a finger held on a big arrow sign), which is core-owned.
 * First person always: the camera is the child standing at the counter.
 *
 * BOOTH SPACE (all booth code works in this, in centimetres):
 *   origin = middle of the booth opening, on the ground, at the front face of the counter.
 *   +x right, +y up, -z into the booth (away from the player).
 *   The counter is a box x -160..160, y 0..MW_COUNTER_Y, z 0..-MW_COUNTER_D.  The player's eye is at about
 *   (0, 130, +260) looking in.  The booth interior is the PLAY VOLUME:
 *       x  -MW_HALF_W .. MW_HALF_W     (side walls)
 *       y   0 .. MW_CEIL_Y             (floor .. ceiling; MW_COUNTER_Y is the counter top)
 *       z  -MW_COUNTER_D .. MW_BACK_Z  (behind the counter .. back wall)
 *   Put targets between z = -110 and z = -340, y between 60 and 215, |x| < 140, so they sit well inside
 *   the frame made by posts, counter and awning valance, and clear of the prizes hanging from the awning.
 *   Booths stand in a row along the street; the core adds each booth's street offset when drawing, which
 *   is why booths draw through the mw_* wrappers below and never call pg3d_mesh / pg3d_sprite directly.
 */
#ifndef MIDWAY_H
#define MIDWAY_H

#include "pg3d.h"

#define MW_HALF_W     160.0f
#define MW_COUNTER_Y   88.0f
#define MW_COUNTER_D   36.0f
#define MW_CEIL_Y     262.0f
#define MW_BACK_Z   (-380.0f)
#define MW_BOOTH_PITCH 470.0f     /* street distance between neighbouring booth origins */
#define MW_GRAVITY  (-620.0f)     /* cm/s^2, used for balls, bodies and particles (a little floaty on purpose) */
#define MW_BALL_R       6.5f      /* a play ball */
#define MW_MAX_BALLS   12
#define MW_WHITE  pg_rgb(255, 255, 255)

/* ------------------------------------------------------------------ thrown balls (ball.c) */
/* The core creates a ball on every throw, flies it (gravity, 4 substeps per tick) and bounces it off the booth
 * shell (floor, walls, counter).  The booth collides it with its own things in MwBooth.ball().  A ball lives
 * about 4 s after its first impact, then shrinks away.  At most MW_MAX_BALLS exist (the oldest is recycled). */
typedef struct MwBall {
    bool   live;
    bool   held;        /* a booth may set this to take the ball over (a ring that settled on a peg): the core then
                           neither moves, collides nor expires it; the booth must clear `live` when it is finished */
    PG_V3  p, v;        /* booth space, cm and cm/s */
    float  r;           /* collision radius */
    float  age;         /* seconds since the throw */
    int    hits;        /* impacts so far (shell or booth things); 0 = still on its first flight */
    int    color;       /* 0..3 red blue yellow green */
    PG_V3  aim;         /* the point the throw was solved to land on */
    uint32_t serial;    /* unique per throw: lets a booth remember which ball it already scored */
    PG_V3  spin;        /* radians for drawing, advanced by the core */
    void  *user;        /* booth scratch, NULL at spawn */
} MwBall;

MwBall *mw_balls(void);                       /* array of MW_MAX_BALLS; check .live */
/* Bounce a ball off a sphere / an axis-aligned box in booth space. Push the ball out of the shape, reflect its
 * velocity with the given restitution (0..1) and count the impact.  Return true on contact; `impulse` (may be
 * NULL) gets the velocity change of the ball, i.e. minus what the thing it hit should feel. */
bool mw_ball_vs_sphere(MwBall *b, PG_V3 c, float r, float restitution, PG_V3 *impulse);
bool mw_ball_vs_box(MwBall *b, PG_V3 lo, PG_V3 hi, float restitution, PG_V3 *impulse);
bool mw_ray_sphere(PG_V3 ro, PG_V3 rd, PG_V3 c, float r, float *t);          /* rd normalised; nearest t >= 0 */
bool mw_ray_box(PG_V3 ro, PG_V3 rd, PG_V3 lo, PG_V3 hi, float *t);
bool mw_ray_plane_y(PG_V3 ro, PG_V3 rd, float y, float *t);
bool mw_ray_plane_z(PG_V3 ro, PG_V3 rd, float z, float *t);

/* ------------------------------------------------------------------ booths */
typedef struct MwTheme {
    PG_Color awning_a, awning_b;      /* the two awning / valance stripe colours */
    PG_Color wall;                    /* tint of the back and side walls (canvas) */
    PG_Color trim;                    /* posts, counter skirt */
} MwTheme;

/* The PLAY VIEW of a booth: once the player has arrived, the camera calmly leans in over the counter to this view,
 * so that the targets are BIG on screen (the child throws a real ball through a 27" frame: a target under ~90 px
 * is too small).  Leave fov_deg 0 for the default: eye (0,128,150), target (0,135,-380), fov 50.  With the default
 * a 40 cm thing at z=-150 is about 80 px tall and the visible width there is about +-250 cm... so in practice the
 * side walls bound it: design for x -150..150.  The counter top front edge stays near 80% down the screen. */
typedef struct MwView { PG_V3 eye, target; float fov_deg; } MwView;

typedef struct MwBooth {
    const char *id;                   /* "bottles" */
    MwTheme theme;
    void (*init)(void);               /* once, at game init: paint textures, build meshes, set up the first round */
    void (*shutdown)(void);           /* free them */
    void (*enter)(void);              /* the player has just arrived (may be NULL). Do not reset progress here */
    void (*update)(bool active);      /* every tick. active = the player stands here.  Inactive booths must stay
                                         cheap and silent (idle animation only, no sounds, no prizes) */
    /* Per ball, per SUBSTEP (dt = PG_DT/4), only while active: collide this ball with your things. */
    void (*ball)(MwBall *b, float dt);
    /* Where does a throw along this ray (booth space, rd normalised) land?  Return true and the point on the
     * target that the ray meets.  Return false to let the core use the shell (back wall, floor, side walls).
     * Be generous: this is where "what you throw at is what you hit" is decided.  May be NULL. */
    bool (*aim)(PG_V3 ro, PG_V3 rd, PG_V3 *hit);
    /* A good place to throw at right now (booth space), for the idle "throw here" cue. May be NULL. */
    PG_V3 (*hint)(void);
    /* Draw the booth's contents (not the shell: the core draws counter, posts, awning, walls, floor, bulbs).
     * active == false: the booth is seen from the street while walking - draw a cheap, still version. */
    void (*draw)(bool active);
    /* Draw one thrown ball yourself (rings, bean bags, darts).  NULL = the core draws a glossy play ball. */
    void (*draw_ball)(const MwBall *b);
    MwView view;                      /* the play view (see MwView); fov_deg 0 = default */
} MwBooth;

/* One of these per booth file; main.c lists them in the street order. */
extern const MwBooth mw_booth_bottles, mw_booth_balloons, mw_booth_rings, mw_booth_frogs, mw_booth_fuzzy, mw_booth_ducks, mw_booth_fishbowl, mw_booth_skeeball, mw_booth_plinko, mw_booth_baskets, mw_booth_cans, mw_booth_striker, mw_booth_plates, mw_booth_holes, mw_booth_hoops, mw_booth_wiffle,
    mw_booth_tictactoe, mw_booth_knockdown, mw_booth_gallery, mw_booth_nest, mw_booth_bounce;

/* ------------------------------------------------------------------ drawing in booth space (art.c) */
/* Same meaning as the pg3d_* calls, but in the space of the booth being drawn. */
void  mw_mesh(const PG_Mesh *m, PG_Tex tex, const PG_M4 *model, PG_Color tint, unsigned flags);
void  mw_sprite(PG_Tex tex, PG_V3 pos, float w, float h, float roll, PG_Color tint, unsigned flags);
void  mw_shadow(float x, float floor_y, float z, float radius, float alpha);      /* soft blob on a horizontal surface */
void  mw_shine(PG_V3 center, float radius, float strength);                        /* glossy highlight on a ball */
void  mw_tri(PG_Tex tex, const PG_Vertex *a, const PG_Vertex *b, const PG_Vertex *c, unsigned flags);
PG_V3 mw_to_world(PG_V3 booth_point);
void  mw_draw_ball(const MwBall *b);          /* the standard play ball with shadow and shine (for draw_ball fallbacks) */

/* Shared textures (white-ish where a tint is expected). */
enum {
    MW_TEX_WOOD,          /* warm planks */
    MW_TEX_WOOD_DARK,     /* stained planks: shelves, crates */
    MW_TEX_PAINT,         /* glossy painted wood, near white with wear: tint it any colour */
    MW_TEX_CANVAS,        /* woven tent canvas, near white: tint it */
    MW_TEX_STRIPES,       /* white / light-grey vertical tent stripes: tint it */
    MW_TEX_FELT,          /* fuzzy cloth, near white: tint it (plush, table felt) */
    MW_TEX_METAL,         /* brushed tin with a soft horizon reflection */
    MW_TEX_GLASS,         /* glossy bottle glass with a vertical highlight streak, near white: tint it */
    MW_TEX_RUBBER,        /* smooth rubber / plastic with a soft highlight band, near white: tint it (balls, balloons) */
    MW_TEX_STRAW,         /* hay / wicker */
    MW_TEX_ROPE,
    MW_TEX_STARS,         /* scattered stars on near white: carnival panel, tint it */
    MW_TEX_COUNT
};
PG_Tex mw_tex(int which);

/* Surface of revolution about the y axis: `prof` holds n (radius, y) pairs from the bottom up.  Smooth normals,
 * u runs around, v up the profile.  Caps close a non-zero end radius.  This is how bottles, pins, balloons, vases,
 * buckets and bells are made: use 14..18 segments for hero objects, 8..10 for small or distant ones. */
PG_Mesh *mw_mesh_lathe(const float *prof, int n, int segments, bool cap_bottom, bool cap_top);
PG_Mesh *mw_ball_mesh(void);                  /* unit-radius sphere 16x12, shared: scale it */

/* ------------------------------------------------------------------ juice (fx.c) */
/* Particles live in booth space of the active booth, are drawn by the core and cost nothing to the booth. */
void mw_fx_confetti(PG_V3 at, int n);                       /* paper squares, tumbling, all colours */
void mw_fx_stars(PG_V3 at, int n, PG_Color c);              /* star sprites bursting outwards with an additive glow */
void mw_fx_puff(PG_V3 at, float size, PG_Color c);          /* a soft dust / chalk puff that swells and fades */
void mw_fx_shards(PG_V3 at, int n, PG_Color c);             /* small flat scraps flung outwards (balloon skin, straw) */
void mw_fx_ring(PG_V3 at, float size, PG_Color c);          /* one expanding additive ring: "that counted" */

/* ------------------------------------------------------------------ winning (prize.c) */
/* A small success: one target down.  Stars, a rising chime, a point on the booth's win meter. */
void mw_cheer(PG_V3 at);
/* The round is won (all bottles down, ...).  The core throws confetti, plays the fanfare and hands over a
 * plush prize, which then hangs from the awning with the others.  Takes about 2.5 s; the booth should wait
 * for mw_prize_busy() to become false, then set up its next round with a little animation. */
void mw_prize(PG_V3 at);
bool mw_prize_busy(void);
int  mw_prizes_won(void);                     /* total so far (saved across runs) */

/* ------------------------------------------------------------------ small 3D rigid bodies (phys3.c) */
/* Enough physics for bottles, cans, pins, blocks, ducks and plush targets.  A body is a rigid cluster of up to
 * four spheres.  Bodies collide with each other, with static boxes and with thrown balls.
 *
 * Stacking is made stable the cheap way: a body starts ASLEEP and is then immovable, exactly where it was put.
 * It wakes when something hits it hard enough, or when a body it rests on wakes or moves.  A body that has been
 * almost still for half a second does NOT go back to sleep on its own (it may lie anywhere); the booth resets
 * the round instead. */
#define MW_RB_MAX      48
#define MW_RB_SPHERES   4
#define MW_RB_BOXES    12

typedef struct { float x, y, z, w; } MwQuat;

typedef struct MwBody {
    bool   live, asleep;
    PG_V3  p, v, w;                    /* centre of mass, velocity, angular velocity (booth space) */
    MwQuat q;                          /* orientation */
    float  mass;
    PG_V3  inertia;                    /* body-frame diagonal, filled by mw_body_done() */
    int    ns;
    PG_V3  sc[MW_RB_SPHERES];          /* sphere centres in the body frame, relative to the centre of mass */
    float  sr[MW_RB_SPHERES];
    float  restitution, friction;      /* defaults 0.35, 0.6 */
    int    rest_on[2];                 /* indices of supporting bodies, -1 = none */
    float  still;                      /* seconds it has been nearly at rest while awake */
    float  knock;                      /* strongest impact speed felt this tick, cm/s (for sounds; reset every step) */
    int    user;
    PG_V3  com;                        /* private to phys3.c: centre of mass relative to the body origin, body frame */
} MwBody;

typedef struct MwWorld {
    MwBody b[MW_RB_MAX];
    int    nb;
    PG_V3  box_lo[MW_RB_BOXES], box_hi[MW_RB_BOXES];
    int    nbox;
    float  wake_speed;                 /* an impact slower than this does not wake a sleeper (default 25 cm/s) */
} MwWorld;

MwQuat mw_quat_identity(void);
MwQuat mw_quat_axis(PG_V3 axis, float rad);
PG_V3  mw_quat_rotate(MwQuat q, PG_V3 v);
PG_M4  mw_quat_m4(MwQuat q);

void    mw_world_init(MwWorld *w);                                   /* empty, no bodies, no boxes */
int     mw_world_box(MwWorld *w, PG_V3 lo, PG_V3 hi);                /* a static box (shelf, floor, wall); returns its index */
MwBody *mw_body_add(MwWorld *w, PG_V3 origin, float mass);           /* asleep, upright, no spheres yet; NULL when full */
void    mw_body_sphere(MwBody *b, PG_V3 local, float radius);        /* local = relative to the origin given to mw_body_add */
void    mw_body_done(MwBody *b);                                     /* moves p to the centre of mass, computes the inertia */
void    mw_body_rests_on(MwWorld *w, MwBody *b, const MwBody *support);
void    mw_body_wake(MwBody *b);
void    mw_body_impulse(MwBody *b, PG_V3 at_world, PG_V3 impulse);   /* wakes it; impulse = mass * velocity change */
PG_M4   mw_body_matrix(const MwBody *b);                             /* model matrix for a mesh modelled around the ORIGIN
                                                                        given to mw_body_add (not around the centre of mass) */
bool    mw_body_upright(const MwBody *b, float max_tilt_rad);        /* is its local +y still within this angle of world up? */
void    mw_world_step(MwWorld *w);                                   /* one 60 Hz tick (substeps inside) */
/* Collide one thrown ball with every body and static box of the world; call it from MwBooth.ball().  The ball
 * weighs `ball_mass` in the exchange (a play ball against a 1.0 bottle: about 0.6).  Returns the body it hit
 * this substep, or NULL. */
MwBody *mw_world_ball(MwWorld *w, MwBall *b, float ball_mass);

/* ------------------------------------------------------------------ sound helpers (fx.c) */
/* Thin, rate-limited wrappers so that twenty bottles falling at once stay gentle.  `speed` is the impact
 * speed in cm/s; quiet below ~40, full at ~500. */
void mw_snd_knock_wood(float speed);
void mw_snd_knock_tin(float speed);
void mw_snd_clink_glass(float speed);
void mw_snd_soft(float speed);                /* plush, felt, canvas */

#endif /* MIDWAY_H */
