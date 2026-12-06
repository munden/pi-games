/* booth_plinko.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_plinko = {
    "plinko",
    { { 200, 36, 60, 255 }, { 250, 220, 80, 255 }, { 50, 30, 90, 255 }, { 120, 30, 50, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
