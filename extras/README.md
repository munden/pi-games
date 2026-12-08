# extras: outside games in the menu

A folder here adds a program that is **not** built from this repository to the on-screen menu (`tools/pg menu`).
Nothing in `extras/` is compiled, linted or installed by `pg sync`; the SDK's parent gate, web remote and controller
handling do not apply inside such a program unless it implements them itself (the `sm64` build does).

```
extras/<id>/game.ini   name = ... and tags = ... (the word `controller` puts it in the controller bubble)
extras/<id>/icon.bmp   256x256 cover
extras/<id>/run.sh     POSIX sh. `run.sh --check` exits 0 when the program is present on this machine;
                       `run.sh` plays it and returns when the player leaves. The menu passes its own program in `$PG_MENU_BIN`, so a launcher can show a picker first (`PG_MENU_MODE=choose`, see `apps/menu/src/choose.c`)
```

The menu shows an extra only while `run.sh --check` succeeds, so a folder here costs nothing on a machine that does not
have the program. Ids must not clash with a game in `games/`.

| Extra | What it is |
|---|---|
| `sm64` | The sm64ex port for the Pi Zero 2 W, built with [munden/SM64pi](https://github.com/munden/SM64pi) from your own ROM. Copy `dist/sm64.us.arm64` and `dist/sm64.us.armhf` to `~/sm64/` on the Pi. No ROM and nothing built from one is stored here. SM64pi's build adds a bridge so it behaves like the other games: hold both top corners (or Start + Back) for 2 s to leave, every USB / Bluetooth controller plays, and the web remote's controller, picture and "Exit game" work. Render size: picked on screen each time the game is chosen in the menu (touch or controller), or `extras/sm64/run.sh --res MODE` (`native`, lines such as `240` `480` `720` for widescreen, or `320x240` / `640x480` for 4:3 with side bars; add `nearest` for hard pixels). Untested on the device. |
