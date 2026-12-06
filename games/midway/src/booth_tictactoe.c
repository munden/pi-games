/* booth_tictactoe.c - PLACEHOLDER: an empty booth (replaced by the real one). */
#include "midway.h"

static void update(bool active) { (void)active; }
static void draw(bool active) { (void)active; }

const MwBooth mw_booth_tictactoe = {
    "tictactoe",
    { { 30, 70, 170, 255 }, { 240, 236, 220, 255 }, { 110, 40, 36, 255 }, { 200, 40, 40, 255 } },
    NULL, NULL, NULL, update, NULL, NULL, NULL, draw, NULL,
    { { 0, 128, 150 }, { 0, 135, -380 }, 0 }
};
