/* tuning.h - every number you may want to change while playtesting: enemies, waves, throwing, wall. */
#ifndef CW_TUNING_H
#define CW_TUNING_H

enum { E_GOBLIN, E_SHIELD, E_TROLL, E_RAM, E_GIANT, E_TOWER, E_COUNT };

typedef struct {
    const char *name;
    float hp;           /* hit points at wave 1 (rocks do 1.0, a bomb up to BOMB_DMG) */
    float speed;        /* walking speed, world units / s */
    float radius;       /* ground footprint for hits and piling up */
    float height;       /* body height for hits and hp bars */
    float scale;        /* model scale (the models in main.c are drawn at 1.0) */
    float rockmul;      /* damage multiplier for rocks: shields and roofs soak them up */
    float wall_dps;     /* wall damage per second while at the wall */
    float period;       /* seconds between wall strikes */
    int   score;
    float cost;         /* price in the wave budget */
    int   intro;        /* first wave that may contain it */
    float weight;       /* how often it is picked among the affordable ones */
    float lod_dist;     /* beyond this camera depth the cheap model is drawn */
} EnemyDef;

static const EnemyDef ED[E_COUNT] = {
    /* name     hp    spd rad  hgt  scl  rock  dps   per  score cost intro wt   lod */
    { "goblin", 1.0f,  95, 24, 105, 1.0f, 1.0f, 1.6f, 1.0f,   10,  1.0f, 1, 10.0f, 1000 },
    { "shield", 3.0f,  72, 30, 125, 1.0f, 0.6f, 1.8f, 1.2f,   25,  2.5f, 3,  4.0f, 1000 },
    { "troll",  8.0f,  58, 48, 190, 1.0f, 1.0f, 4.5f, 1.6f,   70,  6.0f, 4,  3.0f, 1400 },
    { "ram",   12.0f,  52, 65, 140, 1.0f, 0.6f, 9.0f, 1.8f,  120,  9.0f, 6,  2.0f, 1300 },
    { "giant", 34.0f,  40, 95, 330, 1.75f, 1.0f, 14.0f, 2.2f, 400, 20.0f, 8,  1.2f, 4000 },
    { "tower", 55.0f,  33, 100, 410, 1.0f, 0.8f, 20.0f, 3.0f, 700, 30.0f, 11, 0.8f, 4000 },
};

/* wave budget = A + B*w + C*w^2 (price units); first waves are goblins only */
#define WAVE_BUDGET_A   2.5f
#define WAVE_BUDGET_B   1.2f
#define WAVE_BUDGET_C   0.22f
#define WAVE_HP_GROWTH  0.05f      /* every wave adds this fraction to enemy hit points */
#define WAVE_SPEED_GROWTH 0.012f   /* ... and to their walking speed (capped at x1.45) */
#define WAVE_SPAWN_SECS_A 6.0f     /* the spawning of a wave is spread over A + B*w seconds (capped at 45) */
#define WAVE_SPAWN_SECS_B 2.2f
#define BREATHER_SECS   3.6f
#define WALL_REPAIR     12.0f      /* wall health restored between waves */
#define WALL_EASY_START 0.35f      /* early waves hit the wall gently: multiplier = START + RAMP*(wave-1), at most 1 */
#define WALL_EASY_RAMP  0.07f

/* a boss every 5 waves, cycling through these (hp multiplier grows with each cycle) */
typedef struct { int type; float hp_mul; float scale_mul; } BossDef;
static const BossDef BOSS[3] = { { E_TROLL, 3.5f, 1.45f }, { E_GIANT, 1.6f, 1.3f }, { E_TOWER, 1.8f, 1.25f } };
#define BOSS_EVERY 5
#define BOSS_SCORE 1000

/* wall and ammo */
#define WALL_MAX_HP     100.0f
#define BOMBS_START     3
#define BOMBS_MAX       6
#define BOMB_REFILL_SECS 18.0f
#define COMBO_WINDOW    2.4f       /* seconds between kills that keep a chain alive */
#define COMBO_PER_BOMB  8          /* every 8th kill in a chain earns a bomb */

/* throwing: swipe length and speed -> power 0..1 -> landing distance from the player */
#define SWIPE_MIN_UP    40.0f      /* canvas px upward */
#define SWIPE_LEN_FULL  400.0f     /* px of swipe that give the length half of the power */
#define SWIPE_SPEED_MIN 300.0f
#define SWIPE_SPEED_FULL 2600.0f   /* px/s */
#define RANGE_MIN       500.0f     /* landing distance at power 0: the foot of the wall */
#define RANGE_MAX       2000.0f
#define ROCK_DMG        1.0f
#define ROCK_SPLASH     70.0f
#define BOMB_DMG        16.0f
#define BOMB_RADIUS     240.0f

#endif
