/* booth_hoops.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_hoops = {
    "hoops",
    { { 240, 130, 30, 255 }, { 40, 40, 50, 255 }, { 40, 50, 100, 255 }, { 170, 80, 20, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
