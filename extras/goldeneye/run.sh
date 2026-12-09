#!/bin/sh
# Launcher for the native GoldenEye port built by GoldenPi (https://github.com/munden/GoldenPi). The game is not in this
# repository. On the Pi it lives in ~/goldeneye (another folder: PG_GE_DIR):
#   ge007.aarch64, prepare-assets/   downloaded by "pg update" (the UPDATE button): see update.sh and package
#   data/ge007.ntsc-final.z64         your own ROM: the one file you copy there yourself (a .z64 dropped anywhere in
#                                     ~/goldeneye is moved into place). The files the game needs from it are made on
#                                     the first start.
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
rom=$dir/data/ge007.ntsc-final.z64
if [ ! -f "$rom" ] && [ -d "$dir" ]; then            # a ROM dropped under another name
    for f in "$dir"/*.z64 "$dir"/data/*.z64; do
        [ -f "$f" ] || continue
        mkdir -p "$dir/data"; mv "$f" "$rom"; break
    done
fi
if [ ! -f "$bin" ] || [ ! -f "$rom" ]; then
    [ "${1:-}" = --check ] || echo "goldeneye: needs $bin (run: pg update) and your ROM at $rom" >&2
    exit 1
fi
[ "${1:-}" = --check ] && exit 0
# first start (or a new build): make the game's own files from the ROM. About a minute on the Pi; a message shows meanwhile.
if [ ! -f "$dir/data/.prepared" ] || [ ! -f "$dir/data/pcmodels-ntsc-final/pcmodels.bin" ] || [ ! -f "$dir/data/pccg-ntsc-final/pccg.bin" ]; then
    mpid=
    if [ -n "${PG_MENU_BIN:-}" ]; then
        PG_GATE=0 PG_MENU_MODE=msg PG_MENU_MSG="GETTING GOLDENEYE READY" "$PG_MENU_BIN" >/dev/null 2>&1 & mpid=$!
    fi
    ok=1
    ( cd "$dir/prepare-assets" && python3 -I prepare-assets.py --rom "$rom" --out "$dir" ) >"$dir/prepare.log" 2>&1 || ok=0
    if [ -n "$mpid" ]; then kill "$mpid" 2>/dev/null || true; wait "$mpid" 2>/dev/null || true; fi
    if [ "$ok" = 1 ]; then : > "$dir/data/.prepared"
    else
        echo "goldeneye: could not prepare the game files from the ROM, see $dir/prepare.log" >&2
        if [ -n "${PG_MENU_BIN:-}" ]; then
            PG_MENU_MODE=msg PG_MENU_MSG="THE GOLDENEYE ROM DID NOT WORK|IT NEEDS THE USA VERSION" "$PG_MENU_BIN" --frames 360 >/dev/null 2>&1 || true
        fi
        exit 1
    fi
fi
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
# What the game says goes to ~/goldeneye/ge007.log (the run before: ge007.log.1). Every 5 s a line with the free memory,
# the game's own memory and the load is added and written through to the card, so the file still tells what happened
# after a freeze that needed the power pulled. Nothing about the player is in it.
log=$dir/ge007.log
[ -f "$log" ] && mv -f "$log" "$log.1"
# shellcheck disable=SC2086
"$bin" $args "$@" >"$log" 2>&1 &
gp=$!
trap 'kill "$gp" 2>/dev/null' TERM INT HUP
(
    while kill -0 "$gp" 2>/dev/null; do
        m=$(sed -n 's/^MemAvailable: *//p;s/^CmaFree: */cma /p;s/^SwapFree: */swap /p' /proc/meminfo | tr '\n' ' ')
        r=$(sed -n 's/^VmRSS: *//p' "/proc/$gp/status" 2>/dev/null)
        t=$(sed -n 's/^Threads: *//p' "/proc/$gp/status" 2>/dev/null)
        temp=$(cat /sys/class/thermal/thermal_zone0/temp 2>/dev/null || echo 0)
        echo "[watch] $(date +%H:%M:%S) avail $m game $r threads $t load $(cut -d' ' -f1 /proc/loadavg) temp $((temp / 1000))C" >>"$log"
        sync "$log" 2>/dev/null || sync
        sleep 5
    done
) &
wp=$!
rc=0
wait "$gp" || rc=$?
kill "$wp" 2>/dev/null || true
exit "$rc"
