/* Unit test of the controller helpers (sdk/pg_padinfo.c): GUID parsing, generic mappings, the sysfs battery reader,
 * the MAC match and the /dev/input scan, all against a fake /sys and /dev tree in a temp directory. Run by make test. */
#include "../sdk/pg_padinfo.c"
#include <assert.h>
#include <stdio.h>
#include <sys/stat.h>

static char root[128];
static void mk(const char *rel, const char *content)      /* create root/rel with content (directories as needed) */
{
    char p[512]; snprintf(p, sizeof p, "%s/%s", root, rel);
    for (char *s = p + strlen(root) + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(p, 0755); *s = '/'; }
    FILE *f = fopen(p, "w"); assert(f); fputs(content, f); fclose(f);
}

int main(void)
{
    /* GUID: USB Xbox 360 pad 045e:028e and a Bluetooth DualSense 054c:0ce6 */
    const char *usb = "030000005e0400008e02000014010000", *bt = "050000004c050000e60c000000010000";
    assert(pgpi_guid_bus(usb) == 3 && pgpi_guid_bus(bt) == 5 && pgpi_guid_bus("nonsense") == -1 && pgpi_guid_bus(NULL) == -1);
    uint16_t v = 0, p = 0;
    assert(pgpi_guid_ids(usb, &v, &p) && v == 0x045e && p == 0x028e);
    assert(pgpi_guid_ids(bt, &v, &p) && v == 0x054c && p == 0x0ce6);

    /* names */
    assert(pgpi_name_is_sensor("Wireless Controller Motion Sensors") && pgpi_name_is_sensor("Wireless Controller Touchpad") && !pgpi_name_is_sensor("Wireless Controller"));
    assert(pgpi_name_is_padlike("Xbox Wireless Controller") && pgpi_name_is_padlike("8BitDo Pro 2") && pgpi_name_is_padlike("DualSense Wireless Controller") && !pgpi_name_is_padlike("Logitech K400"));

    /* generic mapping */
    char map[640]; const char *layout = "";
    assert(pgpi_make_mapping(map, sizeof map, usb, "Some, Pad", 0x1234, 6, 11, 1, &layout) == 0);
    assert(!strncmp(map, usb, 32) && strstr(map, "Some  Pad") && strstr(map, "a:b0,b:b1,x:b2,y:b3") && strstr(map, "lefttrigger:a2") && strstr(map, "dpup:h0.1") && !strcmp(layout, "xbox-like"));
    assert(pgpi_make_mapping(map, sizeof map, bt, "Odd Sony", 0x054c, 8, 15, 1, &layout) == 0 && strstr(map, "righty:a5") && strstr(map, "lefttrigger:a3") && !strcmp(layout, "15 buttons"));
    assert(pgpi_make_mapping(map, sizeof map, usb, "Tiny", 0, 2, 4, 0, &layout) == 0 && !strstr(map, "dpup") && !strstr(map, "rightx"));
    assert(pgpi_make_mapping(map, sizeof map, usb, "Mouse-ish", 0, 2, 3, 0, &layout) == -1);                 /* too few buttons */
    assert(pgpi_make_mapping(map, sizeof map, usb, "Wireless Controller Motion Sensors", 0, 6, 8, 0, &layout) == -1);
    assert(pgpi_make_mapping(map, 40, usb, "Pad", 0, 6, 11, 1, &layout) == -1);                              /* does not fit */

    /* MAC normalisation */
    char m1[13], m2[13];
    pgpi_mac_norm("AA:BB:CC:dd:ee:01", m1); assert(!strcmp(m1, "aabbccddee01"));
    pgpi_mac_norm("aa-bb-cc-dd-ee-01", m2); assert(!strcmp(m1, m2));
    pgpi_mac_norm("battery", m2); assert(!m2[0]);
    pgpi_mac_norm("aabbccddee", m2); assert(!m2[0]);

    snprintf(root, sizeof root, "/tmp/pg_padinfo_test_%d", (int)getpid());
    mkdir(root, 0755);
    char cmd[200];

    /* batteries: a DualSense (matched by name suffix), an Xbox pad (uniq file), the machine's own battery, a keyboard, a mouse */
    mk("class/power_supply/ps-controller-battery-aa:bb:cc:dd:ee:01/scope", "Device\n");
    mk("class/power_supply/ps-controller-battery-aa:bb:cc:dd:ee:01/capacity", "62\n");
    mk("class/power_supply/ps-controller-battery-aa:bb:cc:dd:ee:01/status", "Discharging\n");
    mk("class/power_supply/ps-controller-battery-aa:bb:cc:dd:ee:01/type", "Battery\n");
    mk("class/power_supply/xpadneo_battery_0/scope", "Device\n");
    mk("class/power_supply/xpadneo_battery_0/capacity_level", "Low\n");
    mk("class/power_supply/xpadneo_battery_0/status", "Charging\n");
    mk("class/power_supply/xpadneo_battery_0/device/uniq", "11:22:33:44:55:66\n");
    mk("class/power_supply/BAT0/capacity", "88\n");
    mk("class/power_supply/BAT0/scope", "System\n");
    mk("class/power_supply/hid-aa:bb:cc:00:00:09-battery/scope", "Device\n");
    mk("class/power_supply/hid-aa:bb:cc:00:00:09-battery/model_name", "Logitech MX Keys\n");
    mk("class/power_supply/hid-aa:bb:cc:00:00:09-battery/capacity", "40\n");
    mk("class/power_supply/hid-aa:bb:cc:00:00:07-battery/scope", "Device\n");
    mk("class/power_supply/hid-aa:bb:cc:00:00:07-battery/model_name", "Pro Controller\n");
    mk("class/power_supply/hid-aa:bb:cc:00:00:07-battery/capacity", "100\n");
    mk("class/power_supply/hid-aa:bb:cc:00:00:07-battery/status", "Full\n");
    PGPI_Battery b[PGPI_MAX_BATT];
    int n = pgpi_scan_batteries(root, b, PGPI_MAX_BATT);
    assert(n == 3);
    int ps = -1, xp = -1, pro = -1;
    for (int i = 0; i < n; i++) { if (strstr(b[i].name, "ps-controller")) ps = i; else if (strstr(b[i].name, "xpadneo")) xp = i; else if (strstr(b[i].name, "00:07")) pro = i; }
    assert(ps >= 0 && xp >= 0 && pro >= 0);
    assert(b[ps].capacity == 62 && b[ps].status == PGPI_ST_DISCHARGING && !strcmp(b[ps].mac, "aabbccddee01"));
    assert(b[xp].capacity == 20 && b[xp].status == PGPI_ST_CHARGING && !strcmp(b[xp].mac, "112233445566"));
    assert(b[pro].capacity == 100 && b[pro].status == PGPI_ST_FULL && !strcmp(b[pro].mac, "aabbcc000007"));
    assert(pgpi_pick_battery(b, n, "aabbccddee01", 2) == ps);
    assert(pgpi_pick_battery(b, n, "ffffffffffff", 1) == -1);                 /* several batteries, no match: do not guess */
    assert(pgpi_pick_battery(b, 1, "", 1) == 0);                              /* one pad, one battery, no MAC: pair them */
    assert(pgpi_pick_battery(b, 1, "", 2) == -1);
    assert(pgpi_scan_batteries("/nonexistent-root", b, PGPI_MAX_BATT) == 0);

    /* the MAC of an input node */
    mk("class/input/event7/device/uniq", "AA:BB:CC:DD:EE:01\n");
    char mac[13];
    assert(pgpi_input_mac(root, "/dev/input/event7", mac) && !strcmp(mac, "aabbccddee01"));
    mk("class/hidraw/hidraw2/device/uevent", "DRIVER=sony\nHID_ID=0005:0000054C:00000CE6\nHID_UNIQ=11:22:33:44:55:66\n");
    assert(pgpi_input_mac(root, "/dev/hidraw2", mac) && !strcmp(mac, "112233445566"));
    assert(!pgpi_input_mac(root, "/dev/input/event99", mac) && !pgpi_input_mac(root, "/dev/video0", mac));

    /* /dev/input scan. 64-bit bitmaps: key bit 0x130 = word 4 (from the right) bit 48; abs bits 0 and 1 = word 0 = 3 */
    mk("class/input/event0/device/name", "Power Button\n");
    mk("class/input/event0/device/capabilities/key", "10000000000000\n");
    mk("class/input/event0/device/capabilities/abs", "0\n");
    mk("class/input/event5/device/name", "Wireless Controller\n");
    mk("class/input/event5/device/capabilities/key", "1000000000000 0 0 0 0\n");       /* 5 words: leftmost holds bits 256..319; bit 48 of it = 304 = BTN_SOUTH */
    mk("class/input/event5/device/capabilities/abs", "3003f\n");
    mk("class/input/event6/device/name", "Wireless Controller Motion Sensors\n");
    mk("class/input/event6/device/capabilities/key", "0\n");
    mk("class/input/event6/device/capabilities/abs", "3f\n");
    mk("class/input/event8/device/name", "Wireless Controller Touchpad\n");
    mk("class/input/event8/device/capabilities/key", "0\n");
    mk("class/input/event8/device/capabilities/abs", "2650000 0\n");
    mk("dev/input/event0", ""); mk("dev/input/event5", ""); mk("dev/input/event6", ""); mk("dev/input/js0", "");
    char devroot[160]; snprintf(devroot, sizeof devroot, "%s/dev", root);
    PGPI_Scan sc; char line[300];
    pgpi_scan_input(root, devroot, 64, &sc);
    assert(sc.nodes == 5 && sc.js_nodes == 1 && sc.pads == 1 && !strcmp(sc.pad_node, "event5") && !strcmp(sc.pad_name, "Wireless Controller"));
    int nread = sc.readable;
    assert(sc.pads_readable == 1 && nread == 3 && strstr(sc.readable_pad_path, "event5"));       /* event0, 5, 6 have a dev node; 7 and 8 do not */
    assert(pgpi_diag(&sc, 0, line, sizeof line) == 4 && strstr(line, "SDL did not list it"));
    assert(pgpi_diag(&sc, 1, line, sizeof line) == 0);
    /* the node exists but this user cannot read it (root can read anything, so only check when not root) */
    snprintf(cmd, sizeof cmd, "%s/dev/input/event5", root);
    if (geteuid() != 0) {
        chmod(cmd, 0000);
        pgpi_scan_input(root, devroot, 64, &sc);
        assert(sc.pads == 1 && sc.pads_readable == 0 && pgpi_diag(&sc, 0, line, sizeof line) == 2 && strstr(line, "group input") && strstr(line, "event5"));
        chmod(cmd, 0644);
    }
    /* only sensor/touchpad parts: code 3. none at all: code 1 */
    unlink(cmd);
    mk("class/input/event5/device/name", "Keyboard\n");
    mk("class/input/event5/device/capabilities/key", "0\n");
    pgpi_scan_input(root, devroot, 64, &sc);
    assert(sc.pads == 0 && sc.padlike_names == 2 && pgpi_diag(&sc, 0, line, sizeof line) == 3);
    mk("class/input/event6/device/name", "Mouse\n");
    mk("class/input/event8/device/name", "Mouse\n");
    pgpi_scan_input(root, devroot, 64, &sc);
    assert(sc.pads == 0 && sc.padlike_names == 0 && pgpi_diag(&sc, 0, line, sizeof line) == 1);
    /* a touch frame whose name says "Controller", and one with multi-touch axes: never pads, never handed to SDL as a joystick */
    mk("class/input/event6/device/name", "SiS HID Touch Controller\n");
    mk("class/input/event6/device/capabilities/key", "400 0 0 0 0 0\n");            /* BTN_TOUCH (330) */
    mk("class/input/event6/device/capabilities/abs", "260800000000003\n");          /* X, Y, MT slot / position / tracking id */
    mk("class/input/event8/device/name", "USB IR Frame Joystick\n");
    mk("class/input/event8/device/capabilities/key", "400 0 0 0 0 0\n");
    mk("class/input/event8/device/capabilities/abs", "260800000000003\n");
    pgpi_scan_input(root, devroot, 64, &sc);
    assert(sc.pads == 0 && !sc.readable_pad_path[0]);
    assert(pgpi_node_is_touch(root, "/dev/input/event6", 64) && pgpi_node_is_touch(root, "/dev/input/event8", 64));
    assert(!pgpi_node_is_touch(root, "/dev/input/event0", 64) && pgpi_name_is_touch("ILITEK Multi-Touch-V5000") && !pgpi_name_is_touch("Xbox Wireless Controller"));
    pgpi_scan_input("/nonexistent-root", "/nonexistent-dev", 64, &sc);
    assert(sc.nodes == 0 && pgpi_diag(&sc, 0, line, sizeof line) == 1 && strstr(line, "no input devices"));
    /* 32-bit words: BTN_SOUTH (304) = word 9 from the right, bit 16 */
    mk("class/input/event5/device/name", "Pad X\n");
    mk("class/input/event5/device/capabilities/key", "10000 0 0 0 0 0 0 0 0 0\n");
    mk("class/input/event5/device/capabilities/abs", "3\n");
    mk("class/input/event6/device/name", "x\n"); mk("class/input/event8/device/name", "x\n");
    pgpi_scan_input(root, devroot, 32, &sc);
    assert(sc.pads == 1);

    snprintf(cmd, sizeof cmd, "rm -rf %s", root);
    int rc = system(cmd); (void)rc;
    printf("padinfo_test: OK\n");
    return 0;
}
