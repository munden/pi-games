/* booth_skeeball.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_skeeball = {
    "skeeball",
    { { 230, 60, 40, 255 }, { 250, 200, 50, 255 }, { 40, 36, 80, 255 }, { 30, 120, 150, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
