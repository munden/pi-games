/* booth_nest.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_nest = {
    "nest",
    { { 40, 130, 60, 255 }, { 250, 210, 60, 255 }, { 40, 70, 110, 255 }, { 30, 90, 200, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
