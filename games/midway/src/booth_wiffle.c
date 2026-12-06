/* booth_wiffle.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_wiffle = {
    "wiffle",
    { { 40, 80, 200, 255 }, { 250, 250, 250, 255 }, { 90, 40, 90, 255 }, { 30, 60, 150, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
