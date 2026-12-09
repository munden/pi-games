#!/bin/sh
# Launcher for the native Pilotwings 64 build (the community recompilation with a GLES 2 renderer). Nothing of the game
# is in this repository: the program is made from your own ROM. On the Pi it lives in ~/pilotwings (another folder:
# PG_PILOTWINGS_DIR), both files copied there by you:
#   pilotwings-pi.arm64    the program (64-bit Raspberry Pi OS only)
#   pilotwings.us.z64      your ROM, Pilotwings 64 (USA). A .z64 dropped there under another name is renamed.
# Saves go to ~/pilotwings/saves.
#
#   run.sh --check      exit 0 when the program and the ROM are there (the menu shows the game only then)
#   run.sh              play. From the menu, a PICTURE SIZE screen comes first.
#   run.sh --res MODE   render size, remembered in ~/pilotwings/resolution: native, lines (240 360 480 540 720) or a
#                       size (320x240, 640x480); add `nearest` for hard pixels. `run.sh --res` shows the current mode.
# The choice reaches the game as PG_RENDER_RES / PG_RENDER_FILTER (extras/README.md, "Render size").
set -eu
dir=${PG_PILOTWINGS_DIR:-$HOME/pilotwings}
. "$(dirname "$0")/../lib/res-picker.sh"
if [ "${1:-}" = --res ]; then shift; pg_set_res "$dir" "$@"; exit $?; fi
bin=$dir/pilotwings-pi.arm64
rom=$dir/pilotwings.us.z64
if [ ! -f "$rom" ] && [ -d "$dir" ]; then
    for f in "$dir"/*.z64; do
        [ -f "$f" ] || continue
        mv "$f" "$rom"; break
    done
fi
if [ ! -f "$bin" ] || [ ! -f "$rom" ]; then
    [ "${1:-}" = --check ] || echo "pilotwings: needs $bin and your ROM at $rom" >&2
    exit 1
fi
case $(uname -m) in aarch64|arm64) ;; *) [ "${1:-}" = --check ] || echo "pilotwings: needs the 64-bit Raspberry Pi OS" >&2; exit 1;; esac
[ "${1:-}" = --check ] && exit 0
[ -x "$bin" ] || chmod +x "$bin" 2>/dev/null || true
if [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-kmsdrm}; export SDL_VIDEODRIVER; fi
map=${XDG_CONFIG_HOME:-$HOME/.config}/pi-games/gamecontrollerdb.txt
if [ -f "$map" ] && [ -z "${SDL_GAMECONTROLLERCONFIG_FILE:-}" ]; then SDL_GAMECONTROLLERCONFIG_FILE=$map; export SDL_GAMECONTROLLERCONFIG_FILE; fi
# until a size has been chosen: 240 lines. The screen's own size is far too much for the Pi's GPU with this renderer.
[ -s "$dir/resolution" ] || pg_write_res "$dir" 240 ""
if [ -z "${PG_RENDER_RES:-}" ]; then
    pg_pick_res "$dir" || exit 0
    if [ -n "$PG_RES" ]; then PG_RENDER_RES=$PG_RES; export PG_RENDER_RES; fi
    if [ -n "$PG_FILTER" ]; then PG_RENDER_FILTER=$PG_FILTER; export PG_RENDER_FILTER; fi
fi
cd "$dir"
# what the game prints (start-up, a timing line every 10 s, errors) is kept in run.log, the run before it in run.log.1
[ -f "$dir/run.log" ] && mv -f "$dir/run.log" "$dir/run.log.1"
# A file named "nothread" in the game folder switches the renderer back to one thread (if the picture misbehaves).
[ -e "$dir/nothread" ] && export PGR_GFX_THREADEDVIDEO=0
# A file named "nativemode" keeps the display at its own resolution instead of switching it to 1280x720 for the game.
[ -e "$dir/nativemode" ] && export PGR_VIDEO_MODE=native
PGR_ROM=$rom PGR_SAVE_DIR=$dir/saves exec "$bin" "$@" > "$dir/run.log" 2>&1
