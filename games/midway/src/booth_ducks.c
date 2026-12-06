/* booth_ducks.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_ducks = {
    "ducks",
    { { 36, 170, 190, 255 }, { 250, 244, 224, 255 }, { 150, 44, 50, 255 }, { 20, 110, 130, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
