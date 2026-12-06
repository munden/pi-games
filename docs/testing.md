# Testing games without the hardware

Nobody working on this repo from a laptop or a cloud session can touch the real frame, so the SDK makes the
game testable headless and **deterministic**. Use it properly: it is also how you prove a game works.

## Command line (every game)

| flag | meaning |
|---|---|
| `--headless` | dummy audio/video, software renderer on a plain surface, exactly one tick per frame, no sleeping, RNG seeded to 1 |
| `--frames N` | stop after N update ticks (60 per second) |
| `--touch-script FILE` | inject fingers from a script (below) |
| `--screenshot P.png` | write the last frame (960x540, or 1920x1080 for a game with `canvas_scale = 2`; `.png` or `.bmp`) |
| `--icon P.bmp` | write the 256x256 launcher icon (centre of the last frame) |
| `--seed N` | seed `pg_rand` |
| `--windowed` / `--fullscreen` | desktop development; the mouse acts as one finger when there is no touch screen |
| `--fps` | log fps and CPU ms per frame every 2 s (use this on the Pi) |
| `--calibrate` | touch calibration for the grown-up; writes `~/.config/pi-games/touch.cal` (or `$PG_TOUCH_CAL`) |
| `--info` | print SDL version, video driver, displays, audio devices and **touch devices** (SDL's and the native fallback's) |

At the end of a `--frames` run the SDK prints
`[pg] done: ticks= avg_work= max_work= update= cpu3d= tris_avg= tris_max=`.
`update` is your `update()` ms per tick, `cpu3d` the CPU time spent in pg3d (transform, light, sort), `tris_*`
triangles per frame. `avg_work` in headless mode includes software rasterising and is **not** a Pi number; the Pi
runs `update + cpu3d` roughly 8x slower than a modern dev machine (an estimate, measure with `--fps` on the device).

## Touch scripts

One command per line, `#` comments. `T` is a tick (60/s), `SLOT` 0..15 names a virtual finger, `X,Y` are canvas
pixels (0..959, 0..539, y down).

```
tap   T SLOT X Y                          touch down at T, up at T+4
hold  T DUR SLOT X Y                      down at T, up at T+DUR
drag  T DUR SLOT X0 Y0 X1 Y1              straight drag over DUR ticks
wave  T DUR SLOT CX CY R TURNS            circle of radius R, TURNS revolutions
down  T SLOT X Y  /  move T SLOT X Y  /  up T SLOT X Y      raw events
fuzz  T DUR N                             N fingers making random drags for DUR ticks (10 = the whole frame)
```
Put your scenario in `games/<id>/test.touch`; it replaces `tools/smoke.touch` for your game in `make smoke`,
`make shot`, `make check`. End it with a `fuzz 10`-style stress. Optional `games/<id>/icon.touch` poses the
icon. Useful loop for screenshots at several moments:

```sh
for n in 60 300 900 1800; do
  build/games/ball-pit/ball-pit --headless --frames $n --touch-script games/ball-pit/test.touch --screenshot /tmp/s$n.png
done
```

## Gates

- `make check [GAME=id]` = lint + manifest + `-Werror` build + unit tests + tooling self-test + headless smoke.
  The smoke fails on a non-zero exit, a `FATAL`, an exceeded triangle budget or a sanitizer report.
- `make check SAN=1` does the same with AddressSanitizer + UBSan (own build dir `build/check-san`).
- `tests/phys_test.c` covers the physics engine (bounce, 8-box tower, pyramid, pile, ramp, kinematic push, grab, events).
- `tests/evdev_test.c` covers the native touch fallback with synthetic kernel multitouch events.
- `tests/padinfo_test.c` covers the controller helpers (battery from sysfs, GUID parsing, generic mapping, `/dev/input` diagnosis).
- `tools/selftest.sh` covers manifests, channels, the PR scope rule and the `pg` subscribe/sync/run/prune flow.

## What headless cannot tell you (check on the device)

Touch feel and latency, ghost touches from the IR frame, real frame time on the Pi, audio loudness through the
TV/monitor, heat, KMS mode selection. `docs/pi-setup.md` and `docs/maintainers.md` list the checks.

## Controllers in headless runs

A touch script can also drive controllers. A `pad` line makes slot IDX (0..3) report as connected from then on,
unless a real controller already sits in that slot.

```
pad T IDX axis NAME VALUE     # NAME: lx ly rx ry (-1..1, +y is down) or lt rt (0..1); the value holds until changed
pad T IDX down NAME           # NAME: a b x y lb rb back start up down left right ls rs
pad T IDX up NAME
pad T IDX press NAME          # down at T, up 4 ticks later
```

Example: `pad 30 0 axis rt 1` (full throttle from tick 30), `pad 200 0 axis lx -0.6`, `pad 260 0 press a`.

```
pad T IDX on | off            # plug / unplug the scripted pad (the slot reads connected or not)
pad T IDX battery N           # N = 0..100, or -1 unknown: changes what pg_pad_info() reports for the scripted pad
```

A scripted pad (and the web remote's pad) reports a fixed description through `pg_pad_info()`: name `SCRIPT PAD` (`WEB REMOTE`),
USB, battery unknown, rumble yes, mapped. To look at controller UI in screenshots, override it with environment variables:

| Variable | Effect |
|---|---|
| `PG_PAD_FAKE_NAME` | the pad's name, e.g. `Wireless Controller` |
| `PG_PAD_FAKE_BUS` | `bt` for Bluetooth, anything else USB |
| `PG_PAD_FAKE_BATTERY` | 0..100 (default: unknown) |
| `PG_PAD_FAKE_CHARGING` | `1`: charging |
| `PG_PAD_FAKE_DIAG` | `1` .. `4`: what `pg_pad_diag()` says while no pad is connected (see `sdk/pg.h`); headless otherwise reports code 1 |
| `PG_SYSFS_ROOT`, `PG_DEV_ROOT` | read `/sys` and `/dev` from another directory (used by `tests/padinfo_test.c`; also redirects the batteries and the `/dev/input` scan on a real run) |

Example: `PG_PAD_FAKE_NAME="Wireless Controller" PG_PAD_FAKE_BUS=bt PG_PAD_FAKE_BATTERY=62 BR_SCREEN=title <boost-rivals> --headless --frames 150
--touch-script t.touch --screenshot out.png` with `pad 20 0 axis lx 0` in `t.touch`.
`tests/padinfo_test.c` covers the controller helpers (`sdk/pg_padinfo.c`: GUID bus and ids, the generic mapping, the sysfs battery
reader and its matching, the `/dev/input` scan and its diagnosis) against a fake `/sys` and `/dev` tree.
