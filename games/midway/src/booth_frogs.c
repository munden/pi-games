/* booth_frogs.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_frogs = {
    "frogs",
    { { 38, 150, 96, 255 }, { 250, 214, 70, 255 }, { 28, 78, 96, 255 }, { 24, 96, 70, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
