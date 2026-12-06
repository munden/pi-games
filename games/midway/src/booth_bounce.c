/* booth_bounce.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_bounce = {
    "bounce",
    { { 30, 60, 180, 255 }, { 250, 200, 40, 255 }, { 40, 30, 90, 255 }, { 240, 110, 30, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
