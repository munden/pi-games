/* person.h - the little folk of the pictures, and Finn himself.
 *
 * A Person is a bundle of small discrete choices (body type, pose, head, hair, hat, garment, pattern, palette ...). They are
 * drawn as real silhouettes (curved heads with ears and necks, tapered limbs with elbows and knees, garments with
 * patterns that follow the cloth). person_sig() folds every choice into one 64-bit signature so the scene can make
 * sure no two people in a picture are the same. */
#ifndef FF_PERSON_H
#define FF_PERSON_H
#include "paint.h"

enum { TH_BEACH, TH_MARKET, TH_SKI, TH_SPACE };
enum { BODY_AVERAGE, BODY_TALL, BODY_BROAD, BODY_STOCKY, BODY_ROUND, BODY_CHILD, BODY_ELDER, BODY_ATHLETE, BODY_CURVY, BODY_TODDLER, BODY_COUNT };
enum { POSE_STAND, POSE_WALK, POSE_WAVE, POSE_SIT, POSE_CARRY, POSE_POINT, POSE_RUN, POSE_DANCE, POSE_CROSS, POSE_LOOKUP, POSE_CHEER, POSE_HIPS, POSE_COUNT };
enum { HEAD_OVAL, HEAD_ROUND, HEAD_SQUARE, HEAD_HEART, HEAD_LONG, HEAD_CHUBBY, HEAD_COUNT };
enum { NOSE_BUTTON, NOSE_POINTY, NOSE_WIDE, NOSE_LONG, NOSE_COUNT };
enum { EYES_ROUND, EYES_ALMOND, EYES_DOT, EYES_LASH, EYES_COUNT };
enum { EX_NEUTRAL, EX_HAPPY, EX_SURPRISE, EX_SLEEPY, EX_WINK, EX_GRUMPY, EX_LAUGH, EX_CHEEKY, EX_COUNT };
enum { BROW_THIN, BROW_THICK, BROW_ARCH, BROW_COUNT };
enum { HAIR_BALD, HAIR_CROP, HAIR_SIDEPART, HAIR_FRINGE, HAIR_BOB, HAIR_LONG, HAIR_PONY, HAIR_PIGS, HAIR_BUN, HAIR_BRAIDS, HAIR_AFRO,
       HAIR_MOHAWK, HAIR_CURLS, HAIR_SPIKY, HAIR_TUFTS, HAIR_CENTER, HAIR_BUZZ, HAIR_COUNT };
enum { HAT_NONE, HAT_BEANIE, HAT_BOBBLE, HAT_CAP, HAT_SUN, HAT_TOP, HAT_CONE, HAT_SKIHELM, HAT_CHEF, HAT_HARD, HAT_BERET, HAT_BAND, HAT_BUBBLE,
       HAT_BUCKET, HAT_MUFFS, HAT_COUNT };
enum { GL_NONE, GL_ROUND, GL_SQUARE, GL_HALF, GL_SHADES, GL_COUNT };
enum { BEARD_NONE, BEARD_FULL, BEARD_GOATEE, BEARD_STUBBLE, BEARD_COUNT };
enum { STACHE_NONE, STACHE_HANDLE, STACHE_THICK, STACHE_THIN, STACHE_COUNT };
enum { GAR_TSHIRT, GAR_SHIRT, GAR_HOODIE, GAR_DRESS, GAR_SKIRTTOP, GAR_DUNGAREES, GAR_COAT, GAR_JUMPER, GAR_SUNDRESS, GAR_SWIM, GAR_SKISUIT,
       GAR_SPACESUIT, GAR_APRON, GAR_COVERALL, GAR_COUNT };
enum { BT_TROUSERS, BT_SHORTS, BT_BARE, BT_TIGHTS, BT_COUNT };
enum { SHOE_SNEAKER, SHOE_BOOT, SHOE_SANDAL, SHOE_LOAFER, SHOE_SKIBOOT, SHOE_COUNT };
enum { PROP_NONE, PROP_BALLOON, PROP_ICE, PROP_FLAG, PROP_BAG, PROP_POLES, PROP_BOX, PROP_COUNT };

/* palette indices (colours live in people.c) */
enum { PC_RED, PC_CRIMSON, PC_PINK, PC_PURPLE, PC_NAVY, PC_SKY, PC_GREEN, PC_LIME, PC_GOLD, PC_BROWN, PC_WHITE, PC_GREY, PC_CHARCOAL, PC_CORAL,
       PC_DEEPTEAL, PC_FOREST, PC_LAVENDER, PC_ROSE, PC_ORANGE, PC_DORANGE, PC_TEAL, PC_YELLOW, PC_MINT, PC_DENIM, PC_MUSTARD, PC_BLUE, PC_MAGENTA,
       PC_SAND, PC_OLIVE, PC_BURGUNDY, PC_AQUA, PC_CREAM, PC_LIME2, PC_COUNT };

typedef struct Person {
    uint8_t body, pose, pv, head, nose, eyes, expr, mouth, brows, eyec;
    uint8_t hair, hair_c, skin, hat, hat_c, hat_c2, hat_pat, glasses, glass_c, beard, stache, freckles, earring;
    uint8_t garment, pat, patscale, patvar, c1, c2, c3, sleeve, len;
    uint8_t bottom, bot_c, bpat, shoe, shoe_c, prop, prop_c, pack, pack_c, scarf, scarf_c, gloves, skis, finn, theme;
    int8_t face;                 /* +1 looks right, -1 left */
} Person;

uint32_t pal(int i);
void person_finn(Person *p);
void person_draw(Img *im, float x, float y, float s, const Person *p);    /* x,y: between the feet, on the ground */
void person_bounds(float *x0, float *y0, float *x1, float *y1);           /* of the person drawn last */

void person_random(Rng *R, int theme, Person *p);
void person_decoy(Rng *R, Person *p, int mode);                           /* shares one or two of Finn's features, never all */
enum { N_DECOY = 8 };
uint64_t person_sig(const Person *p);                                      /* every visible choice */
uint32_t person_outfit(const Person *p);                                   /* garment x pattern x palette (+ hat, bottoms) */
#endif
