/* menu_pad.c - controller information for the menus: the compact controller chip (name, USB / Bluetooth icon, battery), the full details page of
 * the pause menu, the "connect / disconnect / low battery" toasts, the USB and Bluetooth pictures and the friendly words for pg_pad_diag().
 * Everything reads pg_pad_info() (sdk/pg.h); nothing here touches the race.  No full-screen flashes: a toast is one small slab that fades. */
#include "flow.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static float clampf_(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ================================================================================================ pictures */
void br_pad_icon_bt(SDL_Renderer *r, float cx, float cy, float h, PG_Color c)          /* the Bluetooth rune */
{
    static const float P[6][2] = { { -0.5f, -0.5f }, { 0.5f, 0.5f }, { 0.0f, 1.0f }, { 0.0f, -1.0f }, { 0.5f, -0.5f }, { -0.5f, 0.5f } };
    float k = h * 0.5f, th = clampf_(h * 0.11f, 2.0f, 6.0f);
    for (int i = 0; i < 5; i++) gx_line(r, cx + P[i][0] * k, cy + P[i][1] * k, cx + P[i + 1][0] * k, cy + P[i + 1][1] * k, th, c);
}

void br_pad_icon_usb(SDL_Renderer *r, float cx, float cy, float h, PG_Color c)         /* a plug with its cable, pointing right */
{
    float w = h * 0.62f, th = clampf_(h * 0.12f, 2.0f, 6.0f), px = cx + h * 0.2f, pw = h * 0.74f;
    gx_line(r, cx - h * 0.7f, cy, px - pw * 0.5f, cy, th, c);                          /* cable */
    gx_rect(r, px - pw * 0.5f, cy - w * 0.5f, pw, w, c);                               /* plug body */
    gx_rect(r, px - pw * 0.5f + th, cy - w * 0.5f + th, pw - 2 * th, w - 2 * th, GXC(14, 18, 52));
    float s = clampf_(h * 0.1f, 2.0f, 5.0f);
    gx_rect(r, px - pw * 0.22f, cy - w * 0.2f - s * 0.5f, s, s, c); gx_rect(r, px + pw * 0.1f, cy - w * 0.2f - s * 0.5f, s, s, c);
    gx_rect(r, px - pw * 0.22f, cy + w * 0.2f - s * 0.5f, s, s, c); gx_rect(r, px + pw * 0.1f, cy + w * 0.2f - s * 0.5f, s, s, c);
}

/* battery: x is the left edge, cy the centre; pct < 0 = unknown (empty outline with "?"); wired / charging add a bolt */
float br_pad_icon_battery(SDL_Renderer *r, float x, float cy, float w, float h, int pct, int charging, int wired)
{
    PG_Color edge = GXC(210, 222, 250);
    float nub = h * 0.28f;
    gx_rect(r, x, cy - h * 0.5f, w, h, edge);
    gx_rect(r, x + 2, cy - h * 0.5f + 2, w - 4, h - 4, GXC(12, 16, 44));
    gx_rect(r, x + w, cy - h * 0.22f, nub, h * 0.44f, edge);
    if (pct >= 0) {
        PG_Color top = pct <= 15 ? GXC(255, 130, 120) : pct <= 40 ? GXC(255, 226, 110) : GXC(130, 240, 160);
        PG_Color bot = pct <= 15 ? GX_RED : pct <= 40 ? GX_ORANGE : GX_GREEN;
        float fw = (w - 8) * (float)pct / 100.0f;
        if (fw < 3) fw = 3;
        gx_rect_grad(r, x + 4, cy - h * 0.5f + 4, fw, h - 8, top, bot);
    } else {
        gx_text(r, x + w * 0.5f, cy - h * 0.3f, h * 0.6f, edge, edge, GXT_CENTER | GXT_NOSHADOW | GXT_UPRIGHT, "?");
    }
    if (charging || wired) {
        PG_Color b = GXC(255, 236, 120);
        float u = h * 0.5f, bx = x + w * 0.5f;
        gx_line(r, bx + u * 0.15f, cy - u * 0.9f, bx - u * 0.35f, cy + u * 0.1f, 2.5f, b);
        gx_line(r, bx - u * 0.35f, cy + u * 0.1f, bx + u * 0.3f, cy + u * 0.1f, 2.5f, b);
        gx_line(r, bx + u * 0.3f, cy + u * 0.1f, bx - u * 0.2f, cy + u * 0.95f, 2.5f, b);
    }
    return w + nub;
}

/* ================================================================================================ which pad, and its words */
static const PG_PadInfo *shown_pad(void)
{
    int i = br_nav_pad();
    if (i >= 0 && pg_pad_info(i)->connected) return pg_pad_info(i);
    for (i = 0; i < PG_MAX_PADS; i++) if (pg_pad_info(i)->connected) return pg_pad_info(i);
    return NULL;
}

/* Fit a name into maxw at height h: upper case (the font's lower case x is a multiply sign), then "WIRELESS " goes, then a trailing
 * "CONTROLLER" / "GAMEPAD", then characters. "XBOX WIRELESS CONTROLLER" -> "XBOX CONTROLLER" -> "XBOX". */
static void short_name(char *out, size_t n, const char *name, float h, float maxw)
{
    snprintf(out, n, "%s", name && name[0] ? name : "Controller");
    for (char *c = out; *c; c++) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
    if (gx_text_w(h, out) > maxw) {
        char *wl = strstr(out, "WIRELESS ");
        if (wl) memmove(wl, wl + 9, strlen(wl + 9) + 1);
    }
    static const char *const tails[] = { " CONTROLLER", " GAMEPAD", " PAD" };
    for (size_t i = 0; i < sizeof tails / sizeof tails[0] && gx_text_w(h, out) > maxw; i++) {
        size_t L = strlen(out), T = strlen(tails[i]);
        if (L > T + 2 && !strcmp(out + L - T, tails[i])) out[L - T] = 0;
    }
    while (strlen(out) > 3 && gx_text_w(h, out) > maxw) out[strlen(out) - 1] = 0;
}

int br_pad_diag_words(const char **l1, const char **l2)
{
    char dg[200];
    int code = pg_pad_diag(dg, sizeof dg);
    switch (code) {
    case 0: *l1 = "CONTROLLER READY"; *l2 = ""; break;
    case 2: *l1 = "CONTROLLER FOUND BUT NOT READABLE"; *l2 = "ADD USER TO GROUP INPUT, THEN LOG IN AGAIN"; break;
    case 3: *l1 = "ONLY A SENSOR OF A CONTROLLER IS SEEN"; *l2 = "SWITCH THE CONTROLLER OFF AND ON AGAIN"; break;
    case 4: *l1 = "CONTROLLER SEEN BUT NOT READY"; *l2 = "UNPLUG IT OR RECONNECT IT"; break;
    default: *l1 = "NO CONTROLLER FOUND"; *l2 = "PAIR IT IN THE MENU: GAMEPAD"; break;
    }
    return code;
}

/* ================================================================================================ the chip */
/* align: 0 left edge at x, 1 centred on x, 2 right edge at x.  y is the top; the chip is 34 px high.  Returns 0 when there is no controller to show. */
int br_pad_chip(SDL_Renderer *r, float x, float y, float maxw, int align)
{
    const PG_PadInfo *pi = shown_pad();
    if (!pi) return 0;
    const float H = 34.0f;
    float namew_max = maxw - 150.0f;
    if (namew_max < 60) namew_max = 60;
    char nm[48]; short_name(nm, sizeof nm, pi->name, 12.0f, namew_max);
    float nw = gx_text_w(12.0f, nm);
    char pct[16] = ""; if (pi->battery >= 0) snprintf(pct, sizeof pct, "%d%%", pi->battery);
    float pw = pct[0] ? gx_text_w(12.0f, pct) + 6.0f : 0.0f;
    float W = 12 + 24 + 8 + nw + 10 + 34 + 5 + pw + 12;
    float x0 = align == 1 ? x - W * 0.5f : align == 2 ? x - W : x;
    gx_slab(r, x0 - 2, y - 2, W + 4, H + 4, 8.0f, GXA(0, 0, 0, 150), GXA(0, 0, 0, 150));
    gx_slab(r, x0, y, W, H, 8.0f, GXA(34, 44, 110, 235), GXA(8, 10, 34, 235));
    gx_slab(r, x0, y, W, 2.0f, 8.0f, GX_CYAN, GX_CYAN);
    float cy = y + H * 0.5f + 1;
    if (pi->bus == PG_PAD_BUS_BLUETOOTH) br_pad_icon_bt(r, x0 + 12 + 10, cy, 20, GX_CYAN);
    else if (pi->bus == PG_PAD_BUS_USB) br_pad_icon_usb(r, x0 + 12 + 14, cy, 20, GX_CYAN);
    float tx = x0 + 12 + 24 + 8;
    gx_text(r, tx, cy - 6, 12.0f, GX_WHITE, GXC(190, 208, 255), GXT_NOSHADOW, nm);
    float bx = tx + nw + 10;
    bool low = pi->battery >= 0 && pi->battery <= 15 && !pi->charging && !pi->wired_power;
    br_pad_icon_battery(r, bx, cy, 34, 16, pi->battery, pi->charging, pi->wired_power);
    if (pct[0]) gx_text(r, bx + 34 + 5 + 3, cy - 6, 12.0f, low ? GXC(255, 140, 130) : GX_WHITE, low ? GX_RED : GXC(190, 208, 255), GXT_NOSHADOW, pct);
    return 1;
}

/* ================================================================================================ the details page (pause menu) */
void br_pad_page_render(SDL_Renderer *r, float y0)
{
    const PG_PadInfo *pi = shown_pad();
    float w = 560, x = PG_W * 0.5f - w * 0.5f, h = 292;
    gx_slab(r, x - 6, y0 - 3, w + 12, h + 6, 14.0f, GX_CYAN, GX_CYAN_D);
    gx_slab(r, x, y0, w, h, 14.0f, GXC(30, 40, 112), GXC(10, 14, 52));
    if (!pi) {
        const char *a, *b;
        br_pad_diag_words(&a, &b);
        gx_text(r, PG_W * 0.5f, y0 + 100, 26, GX_WHITE, GXC(190, 208, 255), GXT_CENTER, a);
        gx_text(r, PG_W * 0.5f, y0 + 146, 16, GX_GOLD, GX_ORANGE, GXT_CENTER, b);
        return;
    }
    char nm[48]; short_name(nm, sizeof nm, pi->name, 28.0f, w - 80);
    gx_text(r, x + 34, y0 + 40, 28, GX_WHITE, GXC(190, 208, 255), GXT_LEFT, nm);
    float ly = y0 + 96;
    if (pi->bus == PG_PAD_BUS_BLUETOOTH) br_pad_icon_bt(r, x + 50, ly + 12, 28, GX_CYAN); else if (pi->bus == PG_PAD_BUS_USB) br_pad_icon_usb(r, x + 56, ly + 12, 28, GX_CYAN);
    gx_text(r, x + 100, ly, 22, GX_WHITE, GXC(190, 208, 255), GXT_LEFT, pi->bus == PG_PAD_BUS_BLUETOOTH ? "BLUETOOTH" : pi->bus == PG_PAD_BUS_USB ? "USB CABLE" : "CONNECTED");
    float by = y0 + 150;
    br_pad_icon_battery(r, x + 34, by + 12, 78, 30, pi->battery, pi->charging, pi->wired_power);
    char b[48];
    if (pi->battery >= 0) snprintf(b, sizeof b, "%d%%%s", pi->battery, pi->charging ? "  CHARGING" : pi->wired_power ? "  ON THE CABLE" : "");
    else snprintf(b, sizeof b, "%s", pi->wired_power ? "ON THE CABLE" : "BATTERY UNKNOWN");
    gx_text(r, x + 138, by, 22, GX_WHITE, GXC(190, 208, 255), GXT_LEFT, b);
    gx_text(r, x + 34, y0 + 204, 18, GX_LAV, GX_LAV, GXT_NOSHADOW, pi->rumble ? "RUMBLE  YES" : "RUMBLE  NO");
    gx_text(r, x + 34, y0 + 236, 18, pi->mapped ? GX_LAV : GX_GOLD, pi->mapped ? GX_LAV : GX_ORANGE, GXT_NOSHADOW, pi->mapped ? "BUTTONS  STANDARD LAYOUT" : "BUTTONS  GENERIC LAYOUT, SOME MAY DIFFER");
    if (pi->vendor || pi->product) gx_textf(r, x + w - 30, y0 + 14, 14, GX_GREY, GX_GREY, GXT_RIGHT | GXT_NOSHADOW, "%04X:%04X", pi->vendor, pi->product);
}

/* ================================================================================================ toasts */
enum { TK_CONNECT, TK_DISCONNECT, TK_LOW };
typedef struct { int kind; char text[48]; int bus; int pct; } Toast;
static struct {
    int  ready;
    int  was[PG_MAX_PADS], warned[PG_MAX_PADS];
    char name[PG_MAX_PADS][48];
    Toast cur, next; int have_cur, have_next; float t;
} T;
#define TOAST_SECS 3.2f

void br_pad_ui_reset(void) { memset(&T, 0, sizeof T); }

static void toast_push(int kind, const char *name, int bus, int pct)
{
    Toast n; memset(&n, 0, sizeof n);
    n.kind = kind; n.bus = bus; n.pct = pct;
    snprintf(n.text, sizeof n.text, "%s", name);
    if (!T.have_cur) { T.cur = n; T.have_cur = 1; T.t = 0; }
    else { T.next = n; T.have_next = 1; }                         /* one waiting at most: the newest news wins */
}

void br_pad_ui_tick(void)
{
    if (!T.ready) {                                               /* what is already there at the start is not news */
        T.ready = 1;
        for (int i = 0; i < PG_MAX_PADS; i++) { const PG_PadInfo *p = pg_pad_info(i); T.was[i] = p->connected; snprintf(T.name[i], sizeof T.name[i], "%s", p->name); }
    }
    for (int i = 0; i < PG_MAX_PADS; i++) {
        const PG_PadInfo *p = pg_pad_info(i);
        if (p->connected && !T.was[i]) {
            T.warned[i] = 0;
            toast_push(TK_CONNECT, p->name, p->bus, p->battery);
        } else if (!p->connected && T.was[i]) {
            toast_push(TK_DISCONNECT, T.name[i], 0, -1);
        }
        T.was[i] = p->connected;
        if (p->connected) {
            snprintf(T.name[i], sizeof T.name[i], "%s", p->name);
            if (p->battery >= 0 && p->battery <= 15 && !p->charging && !p->wired_power && !T.warned[i]) { T.warned[i] = 1; toast_push(TK_LOW, p->name, p->bus, p->battery); }
            if (p->battery > 25 || p->charging || p->wired_power) T.warned[i] = 0;      /* charged again: it may warn again next time */
        }
    }
    if (T.have_cur) {
        T.t += PG_DT;
        if (T.t >= TOAST_SECS) { T.have_cur = 0; if (T.have_next) { T.cur = T.next; T.have_next = 0; T.have_cur = 1; T.t = 0; } }
    }
}

/* top, x 315..585: the race HUD leaves x 300..600 free there (position plate ends at 284, lap plate starts at 608); the top corners are never touched */
void br_pad_toast_render(SDL_Renderer *r)
{
    if (!T.have_cur) return;
    const Toast *k = &T.cur;
    float a = clampf_(T.t / 0.25f, 0, 1) * clampf_((TOAST_SECS - T.t) / 0.4f, 0, 1);
    float slide = (1.0f - gx_ease_out(clampf_(T.t / 0.3f, 0, 1))) * 14.0f;
    float W = 270, H = 52, x = 450.0f - W * 0.5f, y = 14 - slide;
    PG_Color acc = k->kind == TK_CONNECT ? GX_GREEN : k->kind == TK_LOW ? GX_ORANGE : GX_GREY;
    uint8_t A = (uint8_t)(235 * a);
    gx_slab(r, x - 2, y - 2, W + 4, H + 4, 10.0f, GXA(0, 0, 0, (uint8_t)(150 * a)), GXA(0, 0, 0, (uint8_t)(150 * a)));
    gx_slab(r, x, y, W, H, 10.0f, GXA(34, 44, 110, A), GXA(8, 10, 34, A));
    gx_slab(r, x, y, W, 3.0f, 10.0f, GXA(acc.r, acc.g, acc.b, (uint8_t)(255 * a)), GXA(acc.r, acc.g, acc.b, (uint8_t)(255 * a)));
    char nm[48]; short_name(nm, sizeof nm, k->text, 12.0f, 180.0f);
    PG_Color w = GXA(255, 255, 255, (uint8_t)(255 * a)), w2 = GXA(190, 208, 255, (uint8_t)(255 * a));
    float cy = y + H * 0.5f + 2;
    if (k->kind == TK_LOW) {
        br_pad_icon_battery(r, x + 18, cy, 34, 16, k->pct, 0, 0);
        gx_text(r, x + 66, y + 10, 15, GXA(255, 150, 120, (uint8_t)(255 * a)), GXA(255, 110, 60, (uint8_t)(255 * a)), GXT_NOSHADOW, "LOW BATTERY");
        gx_textf(r, x + 66, y + 31, 12, w, w2, GXT_NOSHADOW, "%s  %d%%", nm, k->pct);
    } else {
        if (k->kind == TK_CONNECT) { if (k->bus == PG_PAD_BUS_BLUETOOTH) br_pad_icon_bt(r, x + 30, cy, 24, GXA(70, 214, 255, (uint8_t)(255 * a))); else br_pad_icon_usb(r, x + 34, cy, 24, GXA(70, 214, 255, (uint8_t)(255 * a))); }
        else { br_pad_icon_bt(r, x + 30, cy, 24, GXA(150, 158, 190, (uint8_t)(255 * a))); gx_line(r, x + 18, cy + 11, x + 42, cy - 11, 3, GXA(236, 54, 60, (uint8_t)(255 * a))); }
        gx_text(r, x + 66, y + 10, 15, w, w2, GXT_NOSHADOW, k->kind == TK_CONNECT ? "CONNECTED" : "DISCONNECTED");
        gx_text(r, x + 66, y + 31, 12, w2, w2, GXT_NOSHADOW, nm);
    }
}
