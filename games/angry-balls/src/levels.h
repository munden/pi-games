/* levels.h - hand-designed levels as data tables. Add a level: write a Def array, add a row to LEVELS.
 *
 * Coordinates: x is the world x of the piece centre (0 = screen centre, launcher is at x=-385),
 * y is the height of the piece BOTTOM above the ground top, w/h the size in px.
 * Pieces must rest exactly on what is below them (bottom y = top of the supporting piece). */
#ifndef AB_LEVELS_H
#define AB_LEVELS_H
#include <stdint.h>

enum { M_WOOD, M_STONE, M_GLASS, M_COUNT };
enum { D_BOX, D_ROCK, D_ENEMY };
enum { E_BOLT, E_BLOB, E_BOSS };
enum { BT_RED, BT_TRIO, BT_CHUNK, BT_BOOM, BT_COUNT };

typedef struct { uint8_t t, m; int16_t x, y, w, h; } Def;
typedef struct { const Def *d; int nd; uint8_t nb; uint8_t balls[5]; uint8_t s3, s2; } Level;

#define WD(x, y, w, h) { D_BOX, M_WOOD, x, y, w, h }
#define ST(x, y, w, h) { D_BOX, M_STONE, x, y, w, h }
#define GL(x, y, w, h) { D_BOX, M_GLASS, x, y, w, h }
#define RK(x, y, w, h) { D_ROCK, 0, x, y, w, h }
#define EN(k, x, y)    { D_ENEMY, k, x, y, 0, 0 }
#define R_ BT_RED
#define T_ BT_TRIO
#define C_ BT_CHUNK
#define B_ BT_BOOM

/* 1: one wooden tower, a blob on top and a robot on the ground */
static const Def L1[] = {
    WD(230, 0, 16, 70), WD(290, 0, 16, 70), WD(260, 70, 100, 14), EN(E_BLOB, 260, 84),
    EN(E_BOLT, 380, 0),
};
/* 2: bridge on stone pillars */
static const Def L2[] = {
    ST(190, 0, 32, 64), ST(370, 0, 32, 64), WD(280, 64, 224, 14),
    WD(280, 78, 36, 36), EN(E_BLOB, 230, 78), EN(E_BOLT, 335, 78), EN(E_BOLT, 280, 0),
};
/* 3: two-storey wooden house (trio ball unlocked) */
static const Def L3[] = {
    WD(200, 0, 16, 76), WD(300, 0, 16, 76), WD(400, 0, 16, 76),
    WD(300, 76, 224, 14),
    WD(230, 90, 16, 66), WD(370, 90, 16, 66), WD(300, 156, 190, 14),
    EN(E_BOLT, 250, 0), EN(E_BLOB, 350, 0), EN(E_BLOB, 300, 170),
};
/* 4: stone fort (heavy chunk ball unlocked) */
static const Def L4[] = {
    ST(260, 0, 40, 40), ST(260, 40, 40, 40), ST(260, 80, 40, 40),
    ST(380, 0, 40, 40), ST(380, 40, 40, 40), ST(380, 80, 40, 40),
    WD(320, 120, 180, 14),
    EN(E_BLOB, 320, 0), EN(E_BOLT, 285, 134), EN(E_BOLT, 355, 134),
};
/* 5: glass house */
static const Def L5[] = {
    GL(220, 0, 14, 80), GL(300, 0, 14, 80), GL(380, 0, 14, 80),
    GL(300, 80, 200, 12),
    GL(240, 92, 14, 60), GL(360, 92, 14, 60), GL(300, 152, 160, 12),
    WD(345, 164, 34, 34),
    EN(E_BOLT, 260, 0), EN(E_BLOB, 340, 0), EN(E_BLOB, 300, 164),
    ST(440, 0, 40, 40), EN(E_BOLT, 440, 40),
};
/* 6: three towers of different height (blast ball unlocked) */
static const Def L6[] = {
    WD(190, 0, 14, 60), WD(230, 0, 14, 60), WD(210, 60, 64, 12), EN(E_BOLT, 210, 72),
    WD(290, 0, 14, 110), WD(330, 0, 14, 110), WD(310, 110, 64, 12), EN(E_BLOB, 310, 122),
    WD(400, 0, 14, 70), WD(440, 0, 14, 70), WD(420, 70, 64, 12), EN(E_BOLT, 420, 82),
    WD(260, 0, 26, 26), WD(260, 26, 26, 26), ST(365, 0, 26, 26),
};
/* 7: rocky hill with a tower on top and a robot hiding behind it */
static const Def L7[] = {
    RK(330, 0, 120, 80),
    WD(300, 80, 14, 60), WD(360, 80, 14, 60), WD(330, 140, 80, 12), EN(E_BOLT, 330, 152),
    EN(E_BLOB, 425, 0), ST(250, 0, 40, 40), EN(E_BOLT, 250, 40),
};
/* 8: big fort, stone / wood / glass, with the big boss on top */
static const Def L8[] = {
    ST(230, 0, 40, 60), ST(310, 0, 40, 60), ST(390, 0, 40, 60), WD(310, 60, 200, 14),
    GL(260, 74, 14, 70), GL(360, 74, 14, 70), WD(310, 144, 140, 14),
    EN(E_BLOB, 310, 74), EN(E_BOSS, 310, 158), EN(E_BOLT, 450, 0),
    ST(130, 0, 40, 40), ST(130, 40, 40, 40), WD(130, 80, 64, 12), EN(E_BOLT, 130, 92),
};
/* 9: wooden dominoes and a tall tower */
static const Def L9[] = {
    WD(150, 0, 14, 90), WD(190, 0, 14, 90), WD(230, 0, 14, 90), WD(270, 0, 14, 90), WD(310, 0, 14, 90),
    WD(370, 0, 14, 100), WD(410, 0, 14, 100), WD(390, 100, 70, 12), EN(E_BLOB, 390, 112),
    EN(E_BOLT, 445, 0), EN(E_BOLT, 345, 0),
};
/* 10: castle: stone walls, wooden floor, glass hut, boss on the roof */
static const Def L10[] = {
    ST(250, 0, 40, 40), ST(250, 40, 40, 40), ST(250, 80, 40, 40),
    ST(390, 0, 40, 40), ST(390, 40, 40, 40), ST(390, 80, 40, 40),
    WD(320, 120, 200, 14),
    GL(270, 134, 12, 60), GL(370, 134, 12, 60), GL(320, 194, 140, 12),
    EN(E_BLOB, 320, 134), EN(E_BOSS, 320, 206), EN(E_BOLT, 320, 0),
    WD(140, 0, 14, 70), WD(190, 0, 14, 70), WD(165, 70, 76, 12), EN(E_BOLT, 165, 82),
    WD(450, 0, 30, 30), WD(450, 30, 30, 30),
};

#define N_(a) (int)(sizeof(a) / sizeof(a[0]))
/* nb, balls, s3 (three stars if at most this many balls used), s2 */
static const Level LEVELS[] = {
    { L1,  N_(L1),  3, { R_, R_, R_ },          1, 2 },
    { L2,  N_(L2),  4, { R_, R_, R_, R_ },      2, 3 },
    { L3,  N_(L3),  4, { R_, T_, R_, T_ },      2, 3 },
    { L4,  N_(L4),  4, { C_, R_, T_, C_ },      2, 3 },
    { L5,  N_(L5),  5, { R_, T_, T_, R_, T_ },  3, 4 },
    { L6,  N_(L6),  5, { R_, T_, B_, C_, R_ },  3, 4 },
    { L7,  N_(L7),  5, { T_, B_, C_, R_, B_ },  3, 4 },
    { L8,  N_(L8),  5, { R_, C_, B_, T_, C_ },  3, 4 },
    { L9,  N_(L9),  4, { R_, R_, T_, C_ },      2, 3 },
    { L10, N_(L10), 5, { R_, T_, C_, B_, B_ },  3, 4 },
};
#define N_LEVELS N_(LEVELS)

#endif
