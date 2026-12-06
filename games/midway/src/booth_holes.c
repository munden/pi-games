/* booth_holes.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_holes = {
    "holes",
    { { 40, 150, 220, 255 }, { 250, 230, 90, 255 }, { 40, 90, 70, 255 }, { 30, 100, 160, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
