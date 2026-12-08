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

An optional executable `extras/<id>/update.sh` is run by `pg update` after the games are rebuilt, so an extra can fetch
its own program (see `extras/goldeneye/update.sh`). A failure there never fails the update.

The menu shows an extra only while `run.sh --check` succeeds, so a folder here costs nothing on a machine that does not
have the program. Ids must not clash with a game in `games/`.

## Render size

An outside game that can draw at a lower resolution and scale the picture up gets the menu's **PICTURE SIZE** screen
by sourcing `extras/lib/res-picker.sh` in its `run.sh` (see `extras/sm64/run.sh`). The screen comes up each time the
game is chosen; the choice is remembered in the game's own folder and handed to the game in environment variables.
The game's build has to honour them:

| Variable | Value | What the game must do |
|---|---|---|
| `PG_RENDER_RES` | unset | Draw straight to the screen at its own size. |
| | a number of lines: `240`, `360`, `480`, `540`, `720` | Draw that many lines, as wide as the screen's shape needs (427x240 on 16:9), into an off-screen picture; scale it up to fill the screen. |
| | an exact size: `320x240`, `640x480` | Draw exactly that size and frame the scene for that shape. Scale it up as far as it fits and centre it: a 4:3 size on a 16:9 screen gets black bars left and right. |
| `PG_RENDER_FILTER` | unset, or `nearest` | Smooth scaling, or hard pixels. |

`sm64` reads them as `PG_SM64_RES` / `PG_SM64_FILTER` (`pi/controller_pg.c` in SM64pi is the reference: one off-screen
framebuffer, one full-screen triangle, a depth buffer as deep as the screen's). `goldeneye` gets `PG_RENDER_RES` /
`PG_RENDER_FILTER` and the same values as `GE_RENDER_RES` / `GE_RENDER_FILTER`. The same bridge also gives a game the
corner-hold exit, every controller and the web remote; a new port should take all of it.

| Extra | What it is |
|---|---|
| `sm64` | The sm64ex port for the Pi Zero 2 W, built with [munden/SM64pi](https://github.com/munden/SM64pi) from your own ROM. Copy `dist/sm64.us.arm64` and `dist/sm64.us.armhf` to `~/sm64/` on the Pi. No ROM and nothing built from one is stored here. SM64pi's build adds a bridge so it behaves like the other games: hold both top corners (or Start + Back) for 2 s to leave, every USB / Bluetooth controller plays, and the web remote's controller, picture and "Exit game" work. Render size: picked on screen each time the game is chosen in the menu (touch or controller), or `extras/sm64/run.sh --res MODE` (`native`, lines such as `240` `480` `720` for widescreen, or `320x240` / `640x480` for 4:3 with side bars; add `nearest` for hard pixels). Untested on the device. |
| `goldeneye` | The native GoldenEye port for the Pi Zero 2 W from [munden/GoldenPi](https://github.com/munden/GoldenPi) (64-bit OS only). `pg update` (the UPDATE button) unpacks the prebuilt program and its prepare-assets tool into `~/goldeneye/` (`update.sh`; the package is `dist/goldeneye-pi-arm64.tar.gz`, built from GoldenPi and pinned by sha256 in `package`). The one thing you copy yourself is your own ROM (USA version), to `~/goldeneye/data/ge007.ntsc-final.z64`; the files the game needs from it are made on the first start. No ROM and nothing built from one is stored here or in the package. The port honours the size chosen on the PICTURE SIZE screen and takes the bridge (corner hold, Start + Back, phone remote, every controller); under emulation with a real ROM it loads a level and draws it at full size, 240 lines and 320x240; it has not been tested on a Pi yet. Extra arguments for the game can go in `~/goldeneye/args` (one line). |
| `pilotwings` | A native build of Pilotwings 64 for the Pi Zero 2 W (64-bit OS only): the community recompilation (N64Recomp) with a GLES 2.0 renderer in place of its Vulkan one. Nothing of it is stored here: the program is made from your own ROM. Copy `pilotwings-pi.arm64` and your ROM (USA version, as `pilotwings.us.z64`) to `~/pilotwings/` on the Pi; saves go to `~/pilotwings/saves`. It takes the PICTURE SIZE screen and the bridge (corner hold, Start + Back, phone remote, every controller). On a desktop build it plays from the title through the menus into flights; the Pi program has only been started under emulation without its renderer. Untested on the device. |
| `conker` | A native build of Conker's Bad Fur Day (a game for adults) for the Pi Zero 2 W (64-bit OS only): the community recompilation (N64Recomp) with a GLES 2.0 renderer in place of its Vulkan one. Nothing of it is stored here: the program is made from your own ROM. Copy `conker-pi.arm64` and your ROM (USA version, as `conker.us.z64`) to `~/conker/` on the Pi; saves go to `~/conker/saves`. It takes the PICTURE SIZE screen and the bridge (corner hold, Start + Back, phone remote, every controller). On a desktop build it plays from the logos into the first outdoor area; the Pi program has only been started under emulation without its renderer. Untested on the device. |
