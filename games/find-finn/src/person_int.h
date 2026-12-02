/* person_int.h - shared by person.c (bodies, clothes) and face.c (heads, hair, hats). */
#ifndef FF_PERSON_INT_H
#define FF_PERSON_INT_H
#include "person.h"

typedef struct {
    float leg, torso, neck, hr, sh, ch, wa, hi, arm, limb, stoop;
} Body;

typedef struct {
    const Person *p;
    const Body *b;
    float ox, oy, sx, sy, s, olw;         /* local -> world: o + l * (sx, sy); s = scale, olw = outline width */
    float f;
    float hipy, hipx[2], kx[2], ky[2], ax[2], ay[2], aang[2];   /* hip joints, knees, ankles, shin angle (rad) */
    float lean, ys;                       /* shoulder line: x offset of the shoulders over the hips, and y */
    float jx[2], jy[2], ex[2], ey[2], wx[2], wy[2], hdx[2], hdy[2];   /* shoulder joints, elbows, wrists, hands */
    float neckx, necky;
    float hcx, hcy, hw, hh;               /* head centre, half width, half height */
    float tilt;                           /* >0: head tipped back (looking up) */
} Geo;

uint32_t skin_col(int i);
uint32_t hair_col(int i);
uint32_t eye_col(int i);
uint32_t olc_(uint32_t c);

/* face.c */
void face_back(Img *im, const Geo *g);          /* hair behind the head and body */
void face_front(Img *im, const Geo *g);         /* ears, head, face, hair in front, hat, neck ring */
void face_locks(Img *im, const Geo *g);         /* long hair / plaits that fall in front of the shoulders */

/* helpers living in person.c */
void pbegin(Path *P, const Geo *g);
#endif
