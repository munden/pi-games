/* SDK-private (games must not include this): pure helpers behind pg_pad_info() / pg_pad_diag().
 * Everything here is libc only (no SDL, no ioctl) so tests/padinfo_test.c can feed it a fake /sys and /dev tree.
 * The only filesystem access is reading small files under /sys/class/{power_supply,input,hidraw} and listing /dev/input. */
#ifndef PG_PADINFO_H
#define PG_PADINFO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* --- GUID --- SDL2 on Linux: bytes 0..1 = bus (little endian), 4..5 = vendor, 8..9 = product; hex string of 32 chars */
int  pgpi_guid_bus(const char *guid);                                  /* 3 USB, 5 Bluetooth, ...; -1 if not a GUID string */
bool pgpi_guid_ids(const char *guid, uint16_t *vendor, uint16_t *product);

/* --- names --- */
bool pgpi_name_is_sensor(const char *name);        /* "... Motion Sensors", "... Touchpad", "Accelerometer": never a pad */
bool pgpi_name_is_padlike(const char *name);       /* "Wireless Controller", "DualSense", "Xbox ...", "8BitDo ...", ... */

/* --- generic mapping for a joystick SDL has no database entry for --- */
int  pgpi_make_mapping(char *out, size_t cap, const char *guid, const char *name, uint16_t vendor,
                       int axes, int buttons, int hats, const char **layout);   /* 0 ok, -1 not gamepad-like */

/* --- batteries (sysfs) --- */
enum { PGPI_ST_UNKNOWN, PGPI_ST_CHARGING, PGPI_ST_DISCHARGING, PGPI_ST_FULL, PGPI_ST_NOTCHARGING };
#define PGPI_MAX_BATT 8
typedef struct { char name[64], model[64]; char mac[13]; int capacity; int status; } PGPI_Battery;   /* mac: 12 lowercase hex or "" */
void pgpi_mac_norm(const char *s, char out[13]);                       /* "AA:bb-cc..." -> "aabbcc..."; "" if not 12 hex digits */
int  pgpi_scan_batteries(const char *sysroot, PGPI_Battery *out, int max);   /* controller batteries only; sysroot NULL = "/sys" */
bool pgpi_name_is_touch(const char *name);         /* "... Touch Controller", "Multi-Touch", "Digitizer": the screen, never a pad */
bool pgpi_node_is_touch(const char *sysroot, const char *devpath, int kernel_bits);   /* /dev/input/eventN is a touch screen */
bool pgpi_input_mac(const char *sysroot, const char *devpath, char mac[13]); /* uniq of /dev/input/eventN or /dev/hidrawN */
/* index into b[] of the battery that belongs to a pad, -1 if none. npads_open = how many pads are open in total. */
int  pgpi_pick_battery(const PGPI_Battery *b, int nb, const char *mac, int npads_open);

/* --- /dev/input scan: what the kernel offers, whether this user can read it --- */
typedef struct {
    int nodes;                 /* event* nodes in /sys/class/input */
    int readable;              /* of those, readable by this user */
    int js_nodes;              /* legacy /dev/input/js* nodes */
    int pads, pads_readable;   /* nodes that look like a gamepad */
    int padlike_names;         /* nodes whose name sounds like a controller although the capabilities do not say gamepad */
    char pad_name[48], pad_node[16];       /* first gamepad-like node */
    char pad_bad_name[48], pad_bad_node[16];   /* first gamepad-like node that is not readable */
    char readable_pad_path[48];            /* "/dev/input/eventN" of the first readable gamepad node, or "" */
} PGPI_Scan;
void pgpi_scan_input(const char *sysroot, const char *devroot, int kernel_bits, PGPI_Scan *s);
int  pgpi_kernel_bits(void);                                           /* 32 or 64 (word size of /sys capability bitmaps) */
/* One line + a code: 0 a pad is open, 1 none seen, 2 seen but not readable, 3 seen but not a gamepad,
 * 4 readable gamepad node exists but SDL did not list it. */
int  pgpi_diag(const PGPI_Scan *s, int pads_open, char *out, size_t cap);
#endif
