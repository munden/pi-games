/* pg_padinfo.c - pure helpers for controller detection and information (see pg_padinfo.h).
 * libc only. All paths can be redirected to a fake tree (the `sysroot` / `devroot` arguments; the runtime passes
 * $PG_SYSFS_ROOT and $PG_DEV_ROOT) so tests/padinfo_test.c runs anywhere. */
#include "pg_padinfo.h"

/* every snprintf here targets a bounded buffer and a truncated path simply does not exist; silence the (correct but harmless) warnings */
#pragma GCC diagnostic ignored "-Wformat-truncation"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>

/* ----------------------------------------------------------------------------------------------- small helpers */
static bool read_file(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "r");
    if (!f) return false;
    size_t n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = 0;
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = 0;
    return true;
}

static bool has_ci(const char *hay, const char *needle)
{
    size_t nl = strlen(needle);
    if (!nl) return true;
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < nl && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == nl) return true;
    }
    return false;
}

static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

/* ----------------------------------------------------------------------------------------------- GUID */
static int guid_byte(const char *g, int i) { int a = hexv(g[2 * i]), b = hexv(g[2 * i + 1]); return a < 0 || b < 0 ? -1 : a * 16 + b; }
static bool guid_ok(const char *g) { if (!g || strlen(g) < 32) return false; for (int i = 0; i < 32; i++) if (hexv(g[i]) < 0) return false; return true; }

int pgpi_guid_bus(const char *guid)
{
    if (!guid_ok(guid)) return -1;
    return guid_byte(guid, 0) | (guid_byte(guid, 1) << 8);
}

bool pgpi_guid_ids(const char *guid, uint16_t *vendor, uint16_t *product)
{
    if (!guid_ok(guid)) return false;
    /* bytes 6,7 and 10,11 are zero when vendor and product are real ids (otherwise the GUID carries a name instead) */
    if (guid_byte(guid, 6) || guid_byte(guid, 7) || guid_byte(guid, 10) || guid_byte(guid, 11)) return false;
    if (vendor) *vendor = (uint16_t)(guid_byte(guid, 4) | (guid_byte(guid, 5) << 8));
    if (product) *product = (uint16_t)(guid_byte(guid, 8) | (guid_byte(guid, 9) << 8));
    return true;
}

/* ----------------------------------------------------------------------------------------------- names */
bool pgpi_name_is_sensor(const char *n)
{
    static const char *const bad[] = { "motion sensor", "touchpad", "accelerometer", "gyro", "imu", "touch pad" };
    if (!n) return false;
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) if (has_ci(n, bad[i])) return true;
    return false;
}

/* a touch screen / touch frame ("SiS HID Touch Controller", "ILITEK Multi-Touch"): never a pad, whatever else its name says */
bool pgpi_name_is_touch(const char *n)
{
    static const char *const bad[] = { "touch", "digitizer", "stylus", "tablet" };
    if (!n) return false;
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) if (has_ci(n, bad[i])) return true;
    return false;
}

bool pgpi_name_is_padlike(const char *n)
{
    static const char *const good[] = { "controller", "gamepad", "game pad", "dualsense", "dualshock", "xbox", "8bitdo", "stadia", "joy-con",
                                        "playstation", "gamesir", "joystick", "nintendo", "xpadneo" };
    if (!n) return false;
    for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) if (has_ci(n, good[i])) return true;
    return false;
}

/* ----------------------------------------------------------------------------------------------- generic mapping */
int pgpi_make_mapping(char *out, size_t cap, const char *guid, const char *name, uint16_t vendor, int axes, int buttons, int hats, const char **layout)
{
    if (axes < 2 || buttons < 4 || !guid_ok(guid) || pgpi_name_is_sensor(name)) return -1;
    char nm[48]; size_t k = 0;
    for (const char *p = name ? name : "Gamepad"; *p && k + 1 < sizeof nm; p++) nm[k++] = (*p == ',' || (unsigned char)*p < 32) ? ' ' : *p;
    nm[k] = 0;
    char *o = out; size_t left = cap;
#define ADD(...) do { int w_ = snprintf(o, left, __VA_ARGS__); if (w_ < 0 || (size_t)w_ >= left) return -1; o += w_; left -= (size_t)w_; } while (0)
    ADD("%.32s,%s,platform:Linux", guid, nm);
    bool sony = vendor == 0x054c;
    if (buttons >= 15) {                 /* every BTN_SOUTH..BTN_THUMBR key present (incl. BTN_C and BTN_Z): evdev order of the PlayStation pads */
        if (layout) *layout = "15 buttons";
        ADD(",a:b0,b:b1,x:b3,y:b4,leftshoulder:b6,rightshoulder:b7,back:b10,start:b11,guide:b12,leftstick:b13,rightstick:b14");
        if (axes >= 6 && sony) ADD(",leftx:a0,lefty:a1,rightx:a2,righty:a5,lefttrigger:a3,righttrigger:a4");
        else if (axes >= 6) ADD(",leftx:a0,lefty:a1,rightx:a3,righty:a4,lefttrigger:a2,righttrigger:a5");
        else { ADD(",leftx:a0,lefty:a1,lefttrigger:b8,righttrigger:b9"); if (axes >= 4) ADD(",rightx:a2,righty:a3"); }
    } else {                             /* the common Linux layout (Xbox 360 / One, most clones, 8BitDo in X-input mode) */
        if (layout) *layout = buttons >= 11 ? "xbox-like" : "minimal";
        ADD(",a:b0,b:b1,x:b2,y:b3");
        if (buttons >= 6) ADD(",leftshoulder:b4,rightshoulder:b5");
        if (buttons >= 8) ADD(",back:b6,start:b7");
        if (buttons >= 9) ADD(",guide:b8");
        if (buttons >= 11) ADD(",leftstick:b9,rightstick:b10");
        ADD(",leftx:a0,lefty:a1");
        if (axes >= 6) ADD(",lefttrigger:a2,rightx:a3,righty:a4,righttrigger:a5");
        else if (axes >= 4) ADD(",rightx:a2,righty:a3");
    }
    if (hats >= 1) ADD(",dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2");
    ADD(",");
#undef ADD
    return 0;
}

/* ----------------------------------------------------------------------------------------------- batteries */
void pgpi_mac_norm(const char *s, char out[13])
{
    int n = 0;
    out[0] = 0;
    if (!s) return;
    for (; *s; s++) {
        if (hexv((unsigned char)*s) >= 0) { if (n < 12) out[n] = (char)tolower((unsigned char)*s); n++; }
        else if (*s == ':' || *s == '-' || *s == '_') continue;
        else { out[0] = 0; return; }          /* anything else: not a MAC */
    }
    if (n == 12) out[12] = 0; else out[0] = 0;
}

static void mac_from_uevent(const char *path, char mac[13])
{
    FILE *f = fopen(path, "r");
    char ln[160];
    if (!f) return;
    while (fgets(ln, sizeof ln, f)) {
        const char *p = strstr(ln, "HID_UNIQ=");
        if (p == ln) { char t[64]; snprintf(t, sizeof t, "%s", ln + 9); t[strcspn(t, "\r\n")] = 0; pgpi_mac_norm(t, mac); if (mac[0]) break; }
    }
    fclose(f);
}

static bool bat_name_is_pad(const char *name, const char *model)
{
    static const char *const nm[] = { "controller", "gamepad", "xpadneo", "dualsense", "dualshock", "joystick" };
    static const char *const notpad[] = { "keyboard", "mouse", "trackpad", "touchpad", "keys", "headset", "headphone", "earbud", "pen" };
    for (size_t i = 0; i < sizeof notpad / sizeof notpad[0]; i++) if (has_ci(model, notpad[i])) return false;
    for (size_t i = 0; i < sizeof nm / sizeof nm[0]; i++) if (has_ci(name, nm[i])) return true;
    return pgpi_name_is_padlike(model);        /* e.g. hid-<mac>-battery whose model_name says "Xbox Wireless Controller" */
}

int pgpi_scan_batteries(const char *sysroot, PGPI_Battery *out, int max)
{
    char base[256], p[320], v[96];
    int n = 0;
    snprintf(base, sizeof base, "%s/class/power_supply", sysroot ? sysroot : "/sys");
    DIR *d = opendir(base);
    if (!d) return 0;
    struct dirent *e;
    while (n < max && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        PGPI_Battery b; memset(&b, 0, sizeof b);
        snprintf(b.name, sizeof b.name, "%s", e->d_name);
        snprintf(p, sizeof p, "%s/%s/scope", base, e->d_name);
        if (read_file(p, v, sizeof v) && strcmp(v, "Device") != 0) continue;           /* the machine's own battery / mains: not a controller */
        snprintf(p, sizeof p, "%s/%s/type", base, e->d_name);
        if (read_file(p, v, sizeof v) && strcmp(v, "Battery") != 0) continue;
        snprintf(p, sizeof p, "%s/%s/model_name", base, e->d_name);
        if (!read_file(p, b.model, sizeof b.model)) b.model[0] = 0;
        if (!bat_name_is_pad(b.name, b.model)) continue;
        b.capacity = -1;
        snprintf(p, sizeof p, "%s/%s/capacity", base, e->d_name);
        if (read_file(p, v, sizeof v) && v[0] >= '0' && v[0] <= '9') { int c = atoi(v); b.capacity = c < 0 ? 0 : c > 100 ? 100 : c; }
        else {
            snprintf(p, sizeof p, "%s/%s/capacity_level", base, e->d_name);
            if (read_file(p, v, sizeof v)) {
                if (!strcmp(v, "Critical")) b.capacity = 5; else if (!strcmp(v, "Low")) b.capacity = 20; else if (!strcmp(v, "Normal")) b.capacity = 60;
                else if (!strcmp(v, "High")) b.capacity = 80; else if (!strcmp(v, "Full")) b.capacity = 100;
            }
        }
        snprintf(p, sizeof p, "%s/%s/status", base, e->d_name);
        b.status = PGPI_ST_UNKNOWN;
        if (read_file(p, v, sizeof v)) {
            b.status = !strcmp(v, "Charging") ? PGPI_ST_CHARGING : !strcmp(v, "Discharging") ? PGPI_ST_DISCHARGING
                     : !strcmp(v, "Full") ? PGPI_ST_FULL : !strcmp(v, "Not charging") ? PGPI_ST_NOTCHARGING : PGPI_ST_UNKNOWN;
        }
        b.mac[0] = 0;
        snprintf(p, sizeof p, "%s/%s/device/uniq", base, e->d_name);
        if (read_file(p, v, sizeof v)) pgpi_mac_norm(v, b.mac);
        if (!b.mac[0]) { snprintf(p, sizeof p, "%s/%s/device/uevent", base, e->d_name); mac_from_uevent(p, b.mac); }
        if (!b.mac[0]) {                         /* sony_controller_battery_<mac>, ps-controller-battery-<mac>, hid-<mac>-battery */
            const char *s = strrchr(b.name, '_'), *t = strrchr(b.name, '-');
            if (s && t) s = s > t ? s : t; else if (t) s = t;
            if (s) pgpi_mac_norm(s + 1, b.mac);
            if (!b.mac[0] && !strncmp(b.name, "hid-", 4)) { char t2[40]; snprintf(t2, sizeof t2, "%.17s", b.name + 4); pgpi_mac_norm(t2, b.mac); }
        }
        out[n++] = b;
    }
    closedir(d);
    return n;
}

bool pgpi_input_mac(const char *sysroot, const char *devpath, char mac[13])
{
    mac[0] = 0;
    if (!devpath) return false;
    const char *base = strrchr(devpath, '/');
    base = base ? base + 1 : devpath;
    const char *cls = !strncmp(base, "event", 5) ? "input" : !strncmp(base, "hidraw", 6) ? "hidraw" : NULL;
    if (!cls) return false;
    char p[320], v[96];
    snprintf(p, sizeof p, "%s/class/%s/%s/device/uniq", sysroot ? sysroot : "/sys", cls, base);
    if (read_file(p, v, sizeof v)) pgpi_mac_norm(v, mac);
    if (!mac[0]) { snprintf(p, sizeof p, "%s/class/%s/%s/device/uevent", sysroot ? sysroot : "/sys", cls, base); mac_from_uevent(p, mac); }
    return mac[0] != 0;
}

int pgpi_pick_battery(const PGPI_Battery *b, int nb, const char *mac, int npads_open)
{
    if (mac && mac[0]) for (int i = 0; i < nb; i++) if (!strcmp(b[i].mac, mac)) return i;
    if (nb == 1 && npads_open == 1 && (!mac || !mac[0] || !b[0].mac[0])) return 0;      /* one pad, one battery: they belong together */
    return -1;
}

/* ----------------------------------------------------------------------------------------------- /dev/input scan */
int pgpi_kernel_bits(void)
{
    struct utsname u;
    if (uname(&u) != 0) return (int)(sizeof(long) * 8);
    if (strstr(u.machine, "64") || !strcmp(u.machine, "armv8l")) return 64;      /* armv8l = 32-bit userland on a 64-bit kernel */
    return 32;
}

/* Test bit `bit` in a sysfs capability bitmap: space separated hex words, most significant first, `bits` per word. */
static bool cap_bit(const char *s, int bit, int bits)
{
    uint64_t w[96]; int n = 0;
    while (*s && n < 96) {
        while (*s == ' ') s++;
        if (!*s) break;
        char *end; w[n++] = strtoull(s, &end, 16);
        if (end == s) return false;
        s = end;
    }
    int idx = n - 1 - bit / bits;
    return idx >= 0 && idx < n && ((w[idx] >> (bit % bits)) & 1u);
}

/* Is /dev/input/eventN a touch screen? Its name says so, or it reports multi-touch positions (ABS_MT_POSITION_X) and has no
 * gamepad face button. Such a node must never be opened as a controller: it is the screen the child plays on. */
bool pgpi_node_is_touch(const char *sysroot, const char *devpath, int kernel_bits)
{
    if (!devpath) return false;
    const char *base = strrchr(devpath, '/');
    base = base ? base + 1 : devpath;
    if (strncmp(base, "event", 5)) return false;
    if (kernel_bits != 32 && kernel_bits != 64) kernel_bits = pgpi_kernel_bits();
    char p[320], v[1024];
    snprintf(p, sizeof p, "%s/class/input/%s/device/name", sysroot ? sysroot : "/sys", base);
    if (read_file(p, v, sizeof v) && pgpi_name_is_touch(v) && !pgpi_name_is_sensor(v)) return true;
    snprintf(p, sizeof p, "%s/class/input/%s/device/capabilities/abs", sysroot ? sysroot : "/sys", base);
    if (!read_file(p, v, sizeof v) || !cap_bit(v, 0x35, kernel_bits)) return false;
    snprintf(p, sizeof p, "%s/class/input/%s/device/capabilities/key", sysroot ? sysroot : "/sys", base);
    return !(read_file(p, v, sizeof v) && cap_bit(v, 0x130, kernel_bits));
}

void pgpi_scan_input(const char *sysroot, const char *devroot, int kernel_bits, PGPI_Scan *s)
{
    char base[256], p[400], name[96], caps[1024];
    memset(s, 0, sizeof *s);
    if (!sysroot) sysroot = "/sys";
    if (!devroot) devroot = "/dev";
    if (kernel_bits != 32 && kernel_bits != 64) kernel_bits = pgpi_kernel_bits();
    snprintf(base, sizeof base, "%s/input", devroot);
    DIR *dd = opendir(base);
    if (dd) {
        struct dirent *e;
        while ((e = readdir(dd))) if (e->d_name[0] == 'j' && e->d_name[1] == 's' && isdigit((unsigned char)e->d_name[2])) s->js_nodes++;
        closedir(dd);
    }
    snprintf(base, sizeof base, "%s/class/input", sysroot);
    DIR *d = opendir(base);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, "event", 5) || !isdigit((unsigned char)e->d_name[5])) continue;
        s->nodes++;
        snprintf(p, sizeof p, "%s/input/%s", devroot, e->d_name);
        bool readable = access(p, R_OK) == 0;
        if (readable) s->readable++;
        snprintf(p, sizeof p, "%s/%s/device/name", base, e->d_name);
        if (!read_file(p, name, sizeof name)) snprintf(name, sizeof name, "?");
        bool pad = false;
        snprintf(p, sizeof p, "%s/%s/device/capabilities/key", base, e->d_name);
        if (read_file(p, caps, sizeof caps)) {
            bool key_pad = cap_bit(caps, 0x130, kernel_bits) || cap_bit(caps, 0x120, kernel_bits);      /* BTN_SOUTH / BTN_TRIGGER */
            snprintf(p, sizeof p, "%s/%s/device/capabilities/abs", base, e->d_name);
            bool abs_xy = read_file(p, caps, sizeof caps) && cap_bit(caps, 0, kernel_bits) && cap_bit(caps, 1, kernel_bits);
            pad = key_pad && abs_xy;
        }
        bool sensor = pgpi_name_is_sensor(name);
        if (!sensor) {                                                           /* the touch frame is never a pad */
            char ev[300]; snprintf(ev, sizeof ev, "/dev/input/%s", e->d_name);
            if (pgpi_node_is_touch(sysroot, ev, kernel_bits)) continue;
        }
        if (!pad && !sensor && pgpi_name_is_padlike(name)) pad = true;          /* capabilities unreadable or unusual: trust the name */
        if (sensor) { if (pgpi_name_is_padlike(name)) s->padlike_names++; continue; }
        if (!pad) continue;
        s->pads++;
        if (readable) {
            s->pads_readable++;
            if (!s->readable_pad_path[0]) snprintf(s->readable_pad_path, sizeof s->readable_pad_path, "%s/input/%s", devroot, e->d_name);
        } else if (!s->pad_bad_node[0]) {
            snprintf(s->pad_bad_name, sizeof s->pad_bad_name, "%s", name);
            snprintf(s->pad_bad_node, sizeof s->pad_bad_node, "%s", e->d_name);
        }
        if (!s->pad_node[0]) { snprintf(s->pad_name, sizeof s->pad_name, "%s", name); snprintf(s->pad_node, sizeof s->pad_node, "%s", e->d_name); }
    }
    closedir(d);
}

int pgpi_diag(const PGPI_Scan *s, int pads_open, char *out, size_t cap)
{
    if (pads_open > 0) { snprintf(out, cap, "%d controller%s open", pads_open, pads_open == 1 ? "" : "s"); return 0; }
    if (s->pads > 0 && s->pads_readable == 0) {
        snprintf(out, cap, "controller found but not readable: %s '%s' (%d of %d input nodes readable); add the user to group input: sudo usermod -aG input $USER, then log in again",
                 s->pad_bad_node, s->pad_bad_name, s->readable, s->nodes);
        return 2;
    }
    if (s->pads > 0) {
        snprintf(out, cap, "gamepad node %s '%s' is readable but SDL did not list it (%d input nodes, %d readable)", s->pad_node, s->pad_name, s->nodes, s->readable);
        return 4;
    }
    if (s->padlike_names > 0) {
        snprintf(out, cap, "a controller-like device is present but only as sensor/touchpad, not as a gamepad (%d input nodes, %d readable)", s->nodes, s->readable);
        return 3;
    }
    if (s->nodes == 0) snprintf(out, cap, "no controller seen: the kernel lists no input devices at all (%d js nodes)", s->js_nodes);
    else snprintf(out, cap, "no controller seen: %d input nodes (%d readable), %d js nodes, no gamepad among them", s->nodes, s->readable, s->js_nodes);
    return 1;
}
