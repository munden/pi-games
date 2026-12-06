/* booth_cans.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_cans = {
    "cans",
    { { 40, 90, 200, 255 }, { 240, 240, 235, 255 }, { 120, 50, 40, 255 }, { 30, 60, 140, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
