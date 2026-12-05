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
Check what the game sees: `build/games/<id>/<id> --info` (video driver must say `kmsdrm`).

## 3. Audio over HDMI

With KMS the HDMI audio shows up as an ALSA card (look at `aplay -l`, expect `vc4hdmi`). SDL2 uses ALSA's `default`
device. If HDMI is not card 0 (a USB sound card may be), set it in `/etc/asound.conf`:

```
defaults.pcm.card 1
defaults.ctl.card 1
```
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
on the on-screen keyboard, press JOIN (or SKIP). Later, hold **both bottom corners** of the menu for 1.5 s: three hidden buttons appear for 10 s
(**WI-FI**, **SCREEN** for the screen-fit and touch setup, **UPDATE** to pull and rebuild); tap one. Connecting uses `nmcli` (with
`sudo -n` when available). Not yet verified on the device.

## 7. Game controllers (PS5, Xbox) over Bluetooth

The Zero 2 W has Bluetooth 4.2. In the menu, hold both bottom corners and tap **GAMEPAD** (or `tools/pg gamepad`):
- **PS5** / **XBOX**: shows the controller with the buttons to hold lit up, searches for 20 s and pairs what it finds.
- **OTHER**: a blank controller you teach. Connect any pad (USB or already paired), then press each control as it lights
  up; the result is saved to `~/.config/pi-games/gamecontrollerdb.txt` and loaded by every game.
A paired controller reconnects by itself when you press its PS / Xbox button.

There is no on-screen cursor: the device is touch only. Games that support controllers read them directly (`pg_pad()`
in `sdk/pg.h`: sticks, triggers, buttons, up to four pads), and START + BACK/SHARE held for 2 s leaves a game. Wired USB
controllers work the same way with no pairing. Not yet verified with real controllers; Xbox pads over Bluetooth are
known to need current controller firmware on Linux.

For testing only, `PG_PAD_POINTER=1` in the environment makes each controller drive a pointer that acts as one finger
(left stick or d-pad moves it, A / Cross or a trigger presses). It is off by default.

## Web remote (see and touch the screen from a browser)

While the menu runs (`pg menu`, or the autostart service) a small web server runs beside it. Open
`http://<the Pi's address>:8080` on a phone or computer on the same network. The address is shown on the menu when
you hold both bottom corners (the grown-up buttons), and by `tools/pg remote status`.

- **Touch**: the page shows the screen (a small picture, a few times a second) and passes your taps and drags on,
  up to ten fingers. It works in the menu and in every game.
- **Controller**: an on-screen stick and buttons that act as controller 1 (keyboard on a computer: arrow keys steer
  and accelerate/brake, space = A, x, b, y, Enter = Start, Backspace = Back).
- **Exit game** leaves the running game and returns to the menu.
- The picture costs the Pi a little time per frame; choose "No picture" on the page if a game stutters.

There is no password: anyone on your network can open the page. `tools/pg remote off` switches it off for good
(`on` to bring it back), `PG_REMOTE_PORT` changes the port. How it is built: the games never use the network; the
server (`tools/pgweb.c`) passes commands to the running program through a local pipe (`sdk/pg_remote.c`).
Not yet verified on the device.
