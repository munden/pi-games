# Setting up the Pi Zero 2 W

> **Not verified on hardware.** These steps are written from the documented behaviour of Raspberry Pi OS,
> SDL2 and KMS/DRM; nobody has run them on the actual Pi + touch frame yet. Treat each step as something to
> confirm, and fix this page when reality differs.

## 1. OS

Flash **Raspberry Pi OS Lite, 64-bit** (Raspberry Pi Imager; set hostname, user, 2.4 GHz Wi-Fi, enable SSH).
64-bit gives the compiler NEON by default; 32-bit also builds. Then:

```sh
sudo apt update && sudo apt full-upgrade -y
sudo apt install -y build-essential pkg-config git libsdl2-dev
sudo usermod -aG video,render,input,audio "$USER"     # DRM, input devices, ALSA; log out and in again
```
`libsdl2-dev` pulls in the KMS/DRM, GBM and GLES pieces SDL needs. No desktop, X11 or Wayland is installed or wanted.

## 2. Video (KMS/DRM)

`/boot/firmware/config.txt` should contain `dtoverlay=vc4-kms-v3d` (the default on current images). The old
`hdmi_group/hdmi_mode` options do not apply under KMS. The Zero 2 W has one mini-HDMI port; the Pi outputs up to
1080p60, so the frame's monitor should run 1920x1080. If the display picks a wrong mode, append to the single line in
`/boot/firmware/cmdline.txt` (check the connector name with `ls /sys/class/drm/`, usually `HDMI-A-1`):

```
video=HDMI-A-1:1920x1080@60
```
Check what the game sees: `build/games/<id>/<id> --info` (video driver must say `KMSDRM`).

## 3. Audio over HDMI

With KMS the HDMI audio shows up as an ALSA card (look at `aplay -l`, expect `vc4hdmi`). SDL2 uses ALSA's `default`
device. If HDMI is not card 0 (a USB sound card may be), set it in `/etc/asound.conf`:

```
defaults.pcm.card 1
defaults.ctl.card 1
```
`tools/pg` does this by itself for the games it starts: when card 0 is not HDMI (a PS5 controller on USB is a sound
card and can take number 0), there is a `vc4hdmi` card, and neither `$AUDIODEV` nor an `asound.conf` / `~/.asoundrc`
chooses a device, it sets `AUDIODEV=default:CARD=vc4hdmi` for the game. Untested on the device.
Test with `speaker-test -c 2 -t sine -f 440 -l 1`. Volume is set on the monitor/TV; the SDK already limits level.

## 4. The touch frame

Plug the frame's USB cable into the Zero's **data** port (the one labelled USB, not PWR) with an OTG adapter or a
powered hub. Verify: `dmesg | tail`, `ls /dev/input/by-id`, `sudo apt install evtest` then `evtest` (touching should
print `ABS_MT_POSITION_X/Y` events), and `build/games/<id>/<id> --info` should list a touch device. If it says none
are found, check the cable and group membership (`input`).

If SDL itself reports no touch device, the runtime automatically tries reading `/dev/input/event*` directly
(multitouch protocol B from `hid-multitouch`, or a plain single-touch digitiser) and logs
`evdev fallback: reading touch device ...`; it switches off again if SDL later finds one. `--info` shows both views.
Set `PG_NO_EVDEV=1` to disable the fallback. Both need read access to `/dev/input` (group `input`).

If the picture is cut off at the edges or touches land beside your finger, run the setup page once: `tools/pg setup`
(or any game with `--setup`). Step 1 moves each edge of the picture until the green border just touches the edge of the
screen (saved as `touch.cal.fit`); step 2 is the four touch targets (saved as `touch.cal`). Every game then uses both.

Calibrate once (the frame sits on top of the monitor and is rarely perfectly aligned):

```sh
build/games/ball-pit/ball-pit --calibrate        # touch the four circles; saved to ~/.config/pi-games/touch.cal
```
Delete that file to go back to the raw mapping. Calibration is a 2x3 affine fit, so it also fixes mirrored/rotated axes.

## 5. Running

From an SSH session (no desktop must own the display):

```sh
git clone <this repo> ~/pi-games && cd ~/pi-games
tools/pg subscribe @stable        # or individual ids
tools/pg sync
tools/pg run ball-pit             # hold both top corners for 2 s to leave
```
Run with `--fps` once to see CPU ms per frame; the budget is ~12 ms of `update + 3D` per 16.7 ms frame.
Keep the Zero cool (heatsink, airflow): `vcgencmd measure_temp`, `vcgencmd get_throttled`.

Starting a launcher at boot (a systemd service with `SupplementaryGroups=video render input audio` and
`Restart=on-failure`) is outside what this repository verified; get it working over SSH first.

## 6. Start at boot, and Wi-Fi from the screen

```sh
tools/pg autostart on      # installs a systemd service that runs the touch menu on the first console at every boot
tools/pg autostart off     # removes it
```
If no Wi-Fi network is saved when the menu starts, it opens a Wi-Fi screen first: pick the network, type the password
on the on-screen keyboard, press JOIN (or SKIP). Connecting uses `nmcli` (with `sudo -n` when available). Not yet
verified on the device.

The menu's main screen has two glass bubbles: the **left** one holds the controller games (games tagged `controller`
in their `game.ini`), the **right** one every touch game. Tap a bubble to open it, tap a game to play, tap the back
bubble to close it. A bubble whose games are all unticked is left out, and the other moves to the middle.

**Settings** (the small gear bubble, shown by default):
- Tap a game's tile to tick it on or off. Unticked games are not shown in the bubbles.
- **GEAR ON / GEAR OFF** shows or hides the gear bubble. With it hidden, hold **both bottom corners** of the menu for
  1.5 s to open the settings (that hold works with the gear shown too).
- **WI-FI**, **SCREEN** (screen fit and touch setup), **UPDATE** (pull and rebuild), **GAMEPAD** (section 7).
- **DONE** goes back to the bubbles. The settings also close by themselves after 90 s untouched.

The settings are saved in `~/.local/share/pi-games/saves/menu/settings.sav`, only when they change. New games start
ticked.

## 7. Game controllers (PS5, Xbox, others): USB first, then Bluetooth

Games that use a controller read it through the SDK (`pg_pad()`, `pg_pad_info()` in `sdk/pg.h`). Nothing is written about the
child; the controller only has to show up as a Linux input device that this user may read. Everything below is untested on the
real device (nobody has had a controller on it yet), so each layer says what it sees; start with those messages.

**Where the story is told**
- On screen: the "connect a controller" picture of Boost Rivals shows one line from the SDK ("NO CONTROLLER FOUND",
  "CONTROLLER FOUND BUT NOT READABLE", ...). The menu's GAMEPAD screen ends with a result screen: what failed, or the
  controller's name, USB / Bluetooth and battery.
- In the log: every game prints lines starting `[pg] controllers:` and `[pg] controller 0 connected:` (name, bus, ids, mapping,
  rumble, battery) to stderr. Run a game from SSH, or read the journal of the autostart service (`journalctl -u pi-games -b`).
- On the command line: `tools/pg gamepad-doctor` (below) and `<game> --info`, which lists the joysticks SDL sees and the same
  scan of `/dev/input`.

### 7.1 USB: plug it in, it should just work

1. Plug the controller in. PS4 / PS5 (DualShock 4 / DualSense), Xbox 360 / One / Series, Switch Pro and most clones are
   supported by the kernel (`hid-playstation`, `hid-sony`, `xpad`, `hid-nintendo`, generic HID) and by SDL's controller database.
2. Check the kernel saw it: `ls /dev/input/event* /dev/input/js*` and `cat /sys/class/input/event*/device/name`.
3. Check this user may read it: `id` must list `input`. If not (`pg gamepad-doctor` says FAIL):
   `sudo usermod -aG input $USER`, then log out and in again (or `sudo reboot`). The autostart service already runs with the
   group `input` (see `pg autostart on`).
4. Start a game that uses controllers. With the controller connected the log shows `controller 0 connected: ...`.

A USB controller SDL has no mapping for (unusual clones, arcade sticks) is still used when it has at least 2 axes and 4
buttons: the SDK builds a generic Xbox-like (or PlayStation-like, for Sony ids) mapping for it at runtime and logs
`is not in SDL's controller database: generic ... mapping`. The face buttons and sticks are then usually right; shoulder and trigger
buttons may be swapped. In that case teach it once: menu, hold both bottom corners, GAMEPAD, **OTHER** (the mapping is saved to
`~/.config/pi-games/gamecontrollerdb.txt` and wins over the generic one).

### 7.2 Bluetooth: pair it from the menu

In the menu, hold both bottom corners and tap **GAMEPAD** (or run `tools/pg gamepad` over SSH), then pick the picture:
- **PS5** (also PS4): hold CREATE (SHARE on a PS4) and the PS button until the light bar flashes fast.
- **XBOX**: hold the pair button on top until the Xbox logo flashes fast.
- **OTHER**: teach the buttons of any pad that is already connected (USB or paired).

The tool then works through these steps and the screen names the first one that fails: Bluetooth tools present, rfkill, the
`bluetooth` service, the adapter, power, a pairing agent, a scan, pairing, trusting, connecting, and finally that a gamepad
input device appears and is readable. It already knows paired controllers: those are reconnected first. Pairing is tried 3 times;
a controller that is paired but will not connect is removed and paired once more. Every controller is **trusted**, so it reconnects
by itself later when you press its PS / Xbox button. `tools/pg` also reaches out to every paired controller in the background
whenever the menu or a game starts (set `PG_NO_BT_RECONNECT=1` to switch that off; `tools/pg gamepad-reconnect` does it on demand).
The detailed transcript is in `~/.local/share/pi-games/bluetooth.log`.

### 7.3 The doctor

```sh
tools/pg gamepad-doctor          # also: tools/pg doctor
tools/pg gamepad-doctor --sdl    # additionally what SDL sees (stop the menu first: it needs the display)
```
It prints `[ OK ]`, `[FAIL]` or `[ -- ]` for: bluez installed, `bluetooth.service` running and enabled, rfkill, `dtoverlay=disable-bt`,
`pi-bluetooth`, the adapter, power, `main.conf`, `input.conf`, ERTM, the group `input`, every paired / connected gaming device (with
battery when reported), every `/dev/input` node that looks like a gamepad and whether you can read it, controller batteries
from `/sys/class/power_supply`. Every FAIL has its fix on the next line. A missing tool is reported, never an error; it always exits 0.

### 7.4 Each failure and its fix

| What the screen / doctor says | Cause | Fix |
|---|---|---|
| BLUETOOTH TOOLS ARE NOT INSTALLED | no BlueZ (Pi OS Lite may omit it) | `sudo apt install bluez` |
| BLUETOOTH IS SWITCHED OFF BY A SWITCH | rfkill hard block (or a block the tool could not lift) | `sudo rfkill unblock bluetooth`; `rfkill list` |
| THE BLUETOOTH SERVICE WOULD NOT START | service stopped / disabled | `sudo systemctl enable --now bluetooth`; `journalctl -u bluetooth -n 30` |
| NO BLUETOOTH ADAPTER FOUND | Zero 2 W: `pi-bluetooth` (firmware loader, `hciuart`) missing, or `dtoverlay=disable-bt` in `/boot/firmware/config.txt` | `sudo apt install pi-bluetooth bluez-firmware`; remove the `disable-bt` line; `sudo reboot` |
| THE ADAPTER WOULD NOT SWITCH ON | blocked or wedged adapter | `sudo rfkill unblock all; sudo systemctl restart bluetooth; bluetoothctl power on` |
| NO CONTROLLER FOUND | not in pairing mode, too far away (the Zero's antenna is weak: stay within a metre), or already paired to another device | switch it off, hold the pairing buttons again; a PS5 pad paired to a console must be re-paired from the pad (CREATE + PS) |
| PAIRING FAILED | stale pairing on one side | forget it on the pad side too; `bluetoothctl remove <mac>`; try again |
| PAIRED BUT IT WOULD NOT CONNECT | Xbox pads: ERTM (below). Others: `ClassicBondedOnly` (below) | see below |
| CONNECTED, BUT NO INPUT DEVICE APPEARED | pad in the wrong mode (8BitDo: use X-input or Switch mode, not keyboard mode), missing kernel driver (`hid-playstation` needs kernel 5.12 or newer; Bookworm has 6.x) | `cat /sys/class/input/event*/device/name` shows what the kernel made of it |
| CONTROLLER CONNECTED BUT NOT READABLE | user not in group `input` | `sudo usermod -aG input $USER`; log in again |

**Permanent fixes** (the doctor checks each; all need a restart of the service or a reboot):

```sh
# Xbox Wireless Controller: Linux often cannot connect while ERTM is on. The pairing tool tries 'echo 1' on every pairing when it
# may use sudo without a password; make it permanent:
echo 'options bluetooth disable_ertm=1' | sudo tee /etc/modprobe.d/bluetooth.conf
# controllers that wake the Pi or reconnect on their own: reconnect fast, adapter on at boot
sudo sed -i 's/^#\?FastConnectable *=.*/FastConnectable = true/' /etc/bluetooth/main.conf
sudo sed -i 's/^#\?AutoEnable *=.*/AutoEnable=true/' /etc/bluetooth/main.conf
# some pads (recent BlueZ) cannot reconnect with the default; this needs the line to exist in [General]
sudo sed -i 's/^#\?ClassicBondedOnly *=.*/ClassicBondedOnly=false/' /etc/bluetooth/input.conf
sudo systemctl restart bluetooth
# permission to read /dev/input
sudo usermod -aG input $USER
```
The `sed` lines only change a line that already exists (possibly commented); if `grep -n FastConnectable /etc/bluetooth/main.conf`
shows nothing, add the line under `[General]` (`AutoEnable` goes under `[Policy]`) by hand. Xbox pads also need current controller
firmware (update it once with a Windows PC or the Xbox Accessories app) to be stable over Bluetooth on Linux.

### 7.5 How the SDK finds a pad (for the maintainer)

- SDK start: it lists `/dev/input` itself (capability bits read from `/sys/class/input`, which every user may read), logs one
  line (`controllers: ...`: nodes, readable, which look like gamepads) and keeps that line for `pg_pad_diag()`. A readable gamepad node
  that udev did not tag as a joystick is handed to SDL through `SDL_JOYSTICK_DEVICE`.
- Every joystick SDL announces (`SDL_CONTROLLERDEVICEADDED` and `SDL_JOYDEVICEADDED`) goes through one routine. Sensor and
  touchpad parts of a controller (`... Motion Sensors`, `... Touchpad`) are ignored. A joystick without an SDL mapping gets a generic
  one when it has >= 2 axes and >= 4 buttons. The whole joystick list is rescanned every 2 s while fewer than four pads are open
  and a pad whose remove event was missed is dropped; a pad that returns takes its old index back.
- HIDAPI is left at SDL's default. It only takes a device when it can open its `hidraw` node, which on Pi OS Lite usually needs
  udev rules the user does not have; then SDL falls back to the kernel (evdev) driver, which is what is expected to work here.
  `PG_PAD_HIDAPI=0` or `=1` overrides it (logged); try `0` if a pad shows in `pg gamepad-doctor` but not in a game.
- Battery: SDL's coarse level (empty / low / medium / full / wired), replaced every 5 s by the exact `capacity` of the kernel's
  `power_supply` entry for the controller (`ps-controller-battery-*`, `sony_controller_battery_*`, `xpadneo_*`,
  `nintendo_switch_controller_battery_*`, `hid-*-battery` with a controller model name), matched by Bluetooth address, or paired
  with the single open pad when there is exactly one battery.
- Test overrides (headless, deterministic): `PG_PAD_FAKE_NAME`, `PG_PAD_FAKE_BUS=bt|usb`, `PG_PAD_FAKE_BATTERY=0..100`,
  `PG_PAD_FAKE_CHARGING=1`, `PG_PAD_FAKE_DIAG=1..4` (see `docs/testing.md`); `PG_SYSFS_ROOT` / `PG_DEV_ROOT` point the scans at a fake tree.

There is no on-screen cursor: the device is touch only. `START` + `BACK`/`SHARE` held for 2 s leaves a game. For testing only,
`PG_PAD_POINTER=1` makes each controller drive a pointer that acts as one finger (left stick or d-pad moves it, A / Cross or a
trigger presses). It is off by default.

## Web remote (see and touch the screen from a browser)

While the menu runs (`pg menu`, or the autostart service) a small web server runs beside it. Open
`http://<the Pi's address>:8080` on a phone or computer on the same network. The address is shown at the top of the
menu's settings, and by `tools/pg remote status`.

- **Touch**: the page shows the screen (a picture 1 to 30 times a second, 3 by default; Small 320, Medium 480, Sharp 640 or Full 960 pixels wide, Sharp by default) and passes your taps and drags on,
  up to ten fingers. It works in the menu and in every game.
- **Controller**: an on-screen stick and buttons that act as controller 1 (keyboard on a computer: arrow keys steer
  and accelerate/brake, space = A, x, b, y, Enter = Start, Backspace = Back).
- **Exit game** leaves the running game and returns to the menu.
- The picture costs the Pi a little time per frame; choose a smaller picture, fewer per second, or "No picture" on the page if a game stutters.

There is no password: anyone on your network can open the page. `tools/pg remote off` switches it off for good
(`on` to bring it back), `PG_REMOTE_PORT` changes the port. How it is built: the games never use the network; the
server (`tools/pgweb.c`) passes commands to the running program through a local pipe (`sdk/pg_remote.c`).
Not yet verified on the device.

## FPS readout and overclock

Both are in the menu's settings (the gear): **FPS** and **TURBO**. From SSH: `pg fps on|off|status` and
`pg overclock on|off|status`.

- **FPS**: a small frames-per-second number in the top left corner of every game built with the SDK, and of Conker and
  Pilotwings. It is a marker file, `~/.config/pi-games/fps`; a game reads it when it starts. When the Pi is overclocked
  the CPU temperature is shown next to it (it turns red from 75 C; the firmware slows the CPU down by itself at 80 C).
- **TURBO** (overclock): adds a marked block to the end of `/boot/firmware/config.txt` (`arm_freq=1200`,
  `over_voltage=4`; stock is 1000 MHz) and restarts the Pi; pressing it again removes the block and restarts. It needs
  `sudo` without a password, which the default Raspberry Pi OS user has. Other values: `PG_OC_MHZ=1300 PG_OC_VOLT=6
  pg overclock on`. Use a heat sink. If the Pi ever fails to start, put the SD card in a computer and delete the lines
  between `# pi-games overclock begin` and `# pi-games overclock end` in `config.txt`. Untested on the device.
