/* menu_nav.c - T7: controller input for the menus.  Edges for the buttons, d-pad and left stick with repeat, the controller in use, and the
 * dev auto player (BR_AUTO: confirms every screen after a short dwell so a headless run walks the whole flow). */
#include "flow.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int pad_idx = -1;
static int active = -1;          /* the pad the player picked by pressing a button, -1 until one is connected */
static float rep_t[4];
static int   held_dir[4];
static uint32_t prev_held;
static int auto_hint;

static int dev_present(void)
{
    static int v = -1;
    if (v < 0) v = (getenv("BR_SCREEN") && strcmp(getenv("BR_SCREEN"), "nopad") != 0) || getenv("BR_EVENT") ? 1 : 0;   /* dev: look at a screen without a pad */
    return v;
}

int br_nav_connected(void)
{
    if (br_dev_auto_env() || dev_present()) return 1;
    for (int i = 0; i < PG_MAX_PADS; i++) if (pg_pad(i)->connected) return 1;
    return 0;
}
int br_nav_pad(void) { return pad_idx; }
void br_nav_auto_hint(int want_a) { auto_hint = want_a; }

void br_nav_poll(BR_Nav *n)
{
    memset(n, 0, sizeof *n);
    /* Any connected pad works. The one in use is the first that presses something; until then the lowest slot (the race reads that one). A pad
     * that vanishes hands over to the next; a Bluetooth pad that lands in another slot than a USB pad seen before is simply the new one. */
    if (active >= 0 && !pg_pad(active)->connected) active = -1;
    int pick = active;
    for (int i = 0; i < PG_MAX_PADS; i++) {
        const PG_Pad *q = pg_pad(i);
        if (!q->connected || i == active) continue;
        bool acts = q->pressed != 0 || fabsf(q->lx) > 0.55f || fabsf(q->ly) > 0.55f;
        if (pick < 0) pick = i;                        /* nothing in use yet: the lowest slot */
        else if (acts) { pick = i; break; }            /* another pad was used: it takes over */
    }
    active = pick;
    pad_idx = active;
    const PG_Pad *p = active >= 0 ? pg_pad(active) : NULL;
    if (br_dev_auto_env() && !p) {
        n->a = auto_hint; auto_hint = 0; n->any = n->a;
        return;
    }
    if (!p) { memset(held_dir, 0, sizeof held_dir); return; }
    uint32_t pr = p->pressed;
    n->a = (pr & PG_PAD_A) != 0; n->b = (pr & PG_PAD_B) != 0; n->x = (pr & PG_PAD_X) != 0; n->y = (pr & PG_PAD_Y) != 0;
    n->start = (pr & PG_PAD_START) != 0;
    n->lb = (pr & PG_PAD_LB) != 0; n->rb = (pr & PG_PAD_RB) != 0;
    n->a_held = (p->held & PG_PAD_A) != 0;
    n->sx = p->lx; n->sy = p->ly;
    int d[4] = { (p->held & PG_PAD_UP) || p->ly < -0.55f, (p->held & PG_PAD_DOWN) || p->ly > 0.55f, (p->held & PG_PAD_LEFT) || p->lx < -0.55f, (p->held & PG_PAD_RIGHT) || p->lx > 0.55f };
    int *out[4] = { &n->up, &n->down, &n->left, &n->right };
    for (int k = 0; k < 4; k++) {
        if (d[k]) {
            if (!held_dir[k]) { *out[k] = 1; rep_t[k] = 0.42f; }
            else { rep_t[k] -= PG_DT; if (rep_t[k] <= 0) { *out[k] = 1; rep_t[k] = 0.11f; } }
        }
        held_dir[k] = d[k];
    }
    (void)prev_held; prev_held = p->held;
    n->any = n->up | n->down | n->left | n->right | n->a | n->b | n->x | n->y | n->start | n->lb | n->rb;
    if (auto_hint) { n->a = 1; n->any = 1; auto_hint = 0; }
}
