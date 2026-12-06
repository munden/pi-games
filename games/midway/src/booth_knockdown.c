/* booth_knockdown.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_knockdown = {
    "knockdown",
    { { 250, 200, 40, 255 }, { 30, 30, 40, 255 }, { 110, 24, 36, 255 }, { 220, 40, 60, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
