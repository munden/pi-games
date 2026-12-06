/* booth_plates.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_plates = {
    "plates",
    { { 200, 40, 44, 255 }, { 250, 246, 236, 255 }, { 36, 40, 60, 255 }, { 140, 30, 34, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
