/* person.h - the little folk of the pictures, and Finn himself. */
#ifndef FF_PERSON_H
#define FF_PERSON_H
#include "paint.h"

#define C_TEAL   0xFF1FA7A0u      /* Finn's hoodie */
#define C_YEL    0xFFFFC83Du      /* Finn's scarf */
#define C_ORG    0xFFF2791Fu      /* Finn's beanie */
#define C_ORG2   0xFFD25A0Au
#define C_CREAM  0xFFFFF1CEu

enum { HAT_NONE, HAT_BEANIE, HAT_CAP, HAT_TOP, HAT_SUN, HAT_CONE, HAT_HELMET, HAT_CHEF, HAT_HARD, HAT_BERET, HAT_BAND, HAT_BUBBLE, HAT_COUNT };
enum { POSE_WALK, POSE_STAND, POSE_WAVE, POSE_UP, POSE_HOLD, POSE_POINT, POSE_COUNT };
enum { PROP_NONE, PROP_BALLOON, PROP_ICE, PROP_FLAG, PROP_BAG, PROP_POLES, PROP_COUNT };
enum { HAIR_BALD, HAIR_SHORT, HAIR_LONG, HAIR_CURLY, HAIR_PONY, HAIR_SPIKY, HAIR_COUNT };

typedef struct Person {
    uint32_t skin, hair, shirt, shirt2, pants, shoe, scarf, hatc, hatc2, hatc3, propc;
    uint8_t hat, hair_style, pattern, hood, glasses, pose, prop, pack, skis, shorts, beard, sunglasses;
    int8_t face;                 /* +1 looks right, -1 left */
    float ph;                    /* walk phase 0..1 */
} Person;

void person_finn(Person *p);
void person_draw(Img *im, float x, float y, float s, const Person *p);
#endif
