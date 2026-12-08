#!/bin/sh
# Launcher for the sm64ex port built by the SM64pi scripts (https://github.com/munden/SM64pi). The game itself is not
# in this repository: build it from your own ROM and copy dist/sm64.us.arm64 / sm64.us.armhf to ~/sm64 on the Pi
# (another folder: PG_SM64_DIR).
#   run.sh --check    exit 0 when the game is there (the menu shows it only then)
#   run.sh            play; leave by holding both top corners of the screen, or Start + Back, for 2 s
#   run.sh --res MODE render size, remembered in ~/sm64/resolution. MODE is one of:
#                       native            the screen's own size (1920x1080 on a 1080p screen); the default
#                       240 360 480 540 720   that many lines, wide like the screen (240 = 427x240 on 16:9), fills the screen
#                       320x240 640x480   an exact size; 4:3 sizes keep their shape, with black bars left and right
#                     add the word `nearest` for hard pixels: run.sh --res 320x240 nearest
#   run.sh --res      show the current mode
set -eu
dir=${PG_SM64_DIR:-$HOME/sm64}
if [ "${1:-}" = --res ]; then
    if [ $# -lt 2 ]; then
        if [ -s "$dir/resolution" ]; then cat "$dir/resolution"; else echo native; fi
        exit 0
    fi
    case $2 in
        native) rm -f "$dir/resolution"; echo "sm64: native resolution"; exit 0;;
        [1-9]*x[1-9]*|[1-9]*) ;;
        *) echo "sm64: use native, a number of lines (240 360 480 540 720) or a size (320x240 640x480)" >&2; exit 1;;
    esac
    case ${3:-} in ""|nearest|smooth) ;; *) echo "sm64: the second word can only be nearest or smooth" >&2; exit 1;; esac
    mkdir -p "$dir" && echo "$2 ${3:-}" > "$dir/resolution" && echo "sm64: render size $2 ${3:-}"
    exit 0
fi
case $(uname -m) in
    aarch64) bin=$dir/sm64.us.arm64;;
    arm*)    bin=$dir/sm64.us.armhf;;
    *)       bin=$dir/sm64.us.$(uname -m);;
esac
# a 64-bit kernel under a 32-bit OS reports aarch64: fall back to the other binary
[ -f "$bin" ] || { for b in "$dir/sm64.us.arm64" "$dir/sm64.us.armhf"; do [ -f "$b" ] && bin=$b; done; }
if command -v dpkg >/dev/null 2>&1; then
    case $(dpkg --print-architecture 2>/dev/null) in
        arm64) [ -f "$dir/sm64.us.arm64" ] && bin=$dir/sm64.us.arm64;;
        armhf) [ -f "$dir/sm64.us.armhf" ] && bin=$dir/sm64.us.armhf;;
    esac
fi
[ -f "$bin" ] || { [ "${1:-}" = --check ] || echo "sm64: no game in $dir (build it with the SM64pi scripts)" >&2; exit 1; }
[ "${1:-}" = --check ] && exit 0
[ -x "$bin" ] || chmod +x "$bin" 2>/dev/null || true
if [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-kmsdrm}; export SDL_VIDEODRIVER; fi
# controllers taught on the menu's GAMEPAD > OTHER screen
map=${XDG_CONFIG_HOME:-$HOME/.config}/pi-games/gamecontrollerdb.txt
if [ -f "$map" ] && [ -z "${SDL_GAMECONTROLLERCONFIG_FILE:-}" ]; then SDL_GAMECONTROLLERCONFIG_FILE=$map; export SDL_GAMECONTROLLERCONFIG_FILE; fi
# started from the menu: ask for the render size on screen first (BACK returns to the menu without playing)
if [ -n "${PG_MENU_BIN:-}" ] && [ -x "$PG_MENU_BIN" ] && [ -z "${PG_SM64_RES:-}" ]; then
    cur=native; filt=
    if [ -s "$dir/resolution" ]; then read -r cur filt < "$dir/resolution" || true; fi
    sw=0; [ "${filt:-}" = nearest ] && sw=1
    pick=$(PG_MENU_MODE=choose PG_MENU_TITLE="PICTURE SIZE" PG_MENU_CURRENT="${cur:-native}" PG_MENU_SWITCH="SMOOTH|SHARP PIXELS" PG_MENU_SWITCH_ON=$sw \
        PG_MENU_CHOICES="native|FULL|SCREEN SIZE;720|WIDE 720|1280 X 720;540|WIDE 540|960 X 540;480|WIDE 480|853 X 480;360|WIDE 360|640 X 360;240|WIDE 240|427 X 240;640x480|640 X 480|4:3 WITH BARS;320x240|320 X 240|4:3 LIKE THE N64" \
        "$PG_MENU_BIN" 2>/dev/null) || pick=
    [ -n "$pick" ] || exit 0
    mode=${pick%%"$(printf '\t')"*}
    case $pick in *"$(printf '\t')1") f=nearest;; *) f=;; esac
    if [ "$mode" = native ] && [ -z "$f" ]; then rm -f "$dir/resolution"; else echo "$mode $f" > "$dir/resolution"; fi
fi
# render size chosen with `run.sh --res` (the game's bridge reads these; see pi/controller_pg.c in SM64pi)
if [ -s "$dir/resolution" ] && [ -z "${PG_SM64_RES:-}" ]; then
    read -r res filt < "$dir/resolution" || true
    case ${res:-} in [1-9]*) PG_SM64_RES=$res; export PG_SM64_RES;; esac
    if [ "${filt:-}" = nearest ]; then PG_SM64_FILTER=nearest; export PG_SM64_FILTER; fi
fi
cd "$dir"
exec "$bin" --fullscreen "$@"
