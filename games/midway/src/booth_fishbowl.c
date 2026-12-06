/* booth_fishbowl.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_fishbowl = {
    "fishbowl",
    { { 28, 120, 210, 255 }, { 250, 214, 60, 255 }, { 24, 60, 110, 255 }, { 20, 80, 150, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
