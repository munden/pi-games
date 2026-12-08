#!/bin/sh
# Launcher for the sm64ex port built by the SM64pi scripts (https://github.com/munden/SM64pi). The game itself is not
# in this repository: build it from your own ROM and copy dist/sm64.us.arm64 / sm64.us.armhf to ~/sm64 on the Pi
# (another folder: PG_SM64_DIR).
#   run.sh --check    exit 0 when the game is there (the menu shows it only then)
#   run.sh            play; leave by holding both top corners of the screen, or Start + Back, for 2 s
set -eu
dir=${PG_SM64_DIR:-$HOME/sm64}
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
cd "$dir"
exec "$bin" --fullscreen "$@"
