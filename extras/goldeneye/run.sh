#!/bin/sh
# Launcher for the native GoldenEye port built by GoldenPi (https://github.com/munden/GoldenPi). The game is not in this
# repository. On the Pi it lives in ~/goldeneye (another folder: PG_GE_DIR):
#   ge007.aarch64                     from GoldenPi's build-pi.sh (64-bit OS only)
#   data/ge007.ntsc-final.z64         your own ROM, plus the files GoldenPi's prepare-assets makes from it
#
#   run.sh --check      exit 0 when the game and its ROM are there (the menu shows it only then)
#   run.sh              play. From the menu, a PICTURE SIZE screen comes first.
#   run.sh --res MODE   render size, remembered in ~/goldeneye/resolution: native, lines (240 360 480 540 720: widescreen,
#                       fills the screen) or a size (320x240, 640x480: 4:3 with bars); add `nearest` for hard pixels
#   run.sh --res        show the current mode
# The choice reaches the game as PG_RENDER_RES / PG_RENDER_FILTER (and GE_RENDER_RES / GE_RENDER_FILTER). GoldenPi's
# renderer has to honour them: see extras/README.md, "Render size".
set -eu
dir=${PG_GE_DIR:-$HOME/goldeneye}
. "$(dirname "$0")/../lib/res-picker.sh"
if [ "${1:-}" = --res ]; then shift; pg_set_res "$dir" "$@"; exit $?; fi
bin=$dir/ge007.aarch64
if [ ! -f "$bin" ] || [ ! -f "$dir/data/ge007.ntsc-final.z64" ]; then
    [ "${1:-}" = --check ] || echo "goldeneye: needs $bin and $dir/data/ge007.ntsc-final.z64 (see GoldenPi's PI-BUILD.md)" >&2
    exit 1
fi
[ "${1:-}" = --check ] && exit 0
[ -x "$bin" ] || chmod +x "$bin" 2>/dev/null || true
if [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-kmsdrm}; export SDL_VIDEODRIVER; fi
map=${XDG_CONFIG_HOME:-$HOME/.config}/pi-games/gamecontrollerdb.txt
if [ -f "$map" ] && [ -z "${SDL_GAMECONTROLLERCONFIG_FILE:-}" ]; then SDL_GAMECONTROLLERCONFIG_FILE=$map; export SDL_GAMECONTROLLERCONFIG_FILE; fi
if [ -z "${PG_RENDER_RES:-}" ]; then
    pg_pick_res "$dir" || exit 0
    if [ -n "$PG_RES" ]; then PG_RENDER_RES=$PG_RES; GE_RENDER_RES=$PG_RES; export PG_RENDER_RES GE_RENDER_RES; fi
    if [ -n "$PG_FILTER" ]; then PG_RENDER_FILTER=$PG_FILTER; GE_RENDER_FILTER=$PG_FILTER; export PG_RENDER_FILTER GE_RENDER_FILTER; fi
fi
cd "$dir"
# extra arguments for the game, one line (for example: --gl-version 2.0es), while the port is being finished
args=
[ -s "$dir/args" ] && read -r args < "$dir/args"
# shellcheck disable=SC2086
exec "$bin" $args "$@"
