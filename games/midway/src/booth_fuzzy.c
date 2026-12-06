/* booth_fuzzy.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_fuzzy = {
    "fuzzy",
    { { 226, 96, 30, 255 }, { 250, 236, 200, 255 }, { 86, 40, 96, 255 }, { 150, 52, 24, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
