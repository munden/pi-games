/* booth_gallery.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_gallery = {
    "gallery",
    { { 200, 36, 40, 255 }, { 245, 240, 225, 255 }, { 40, 44, 60, 255 }, { 250, 200, 40, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
