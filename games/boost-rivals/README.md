# Boost Rivals

Original arcade racer for adults (controller only): a coastal circuit of about 4.3 km with bends, a hairpin, a tunnel, a
bridge, a crest jump and a long straight. Two lanes each way. Boost is fed by risk: drifting, air time and driving in the
oncoming half of the road. This is phase 1 ("T1 Drive"): one car, one track, the whole driving model. Other modules are stubs.

Controls: left stick or d-pad steer, RT gas, LT brake/reverse (a quick tap while steering at speed starts a drift, B or RB too),
A boost, X look back, Start pause. With no controller connected the game shows a drawn controller and an idling car.

## Layout (`src/`)

`br.h` is the one shared header (the contract; changes need the maintainer). No module touches another module's statics.

| file | owns | phase 2 |
|---|---|---|
| `main.c` | SDK glue, `BR_Game`, mode, time scale, module order, render phases | |
| `car.c` | vehicle model, event queue, boost meter, player input, car array | rivals reuse `br_car_step` |
| `camera.c` | chase camera, FOV, shake, roll, look back | |
| `track.c` | track data, queries, road/tunnel/bridge meshes | world |
| `scenery.c` | sky, sea, hills, roadside objects, light and fog | world |
| `cars.c` | car meshes and drawing | art |
| `paint.c` | procedural textures and the mesh builder | art |
| `fx.c` | particles, skid marks, speed streaks | art+effects |
| `crash.c` | wall hit reactions (sparks, shake, rumble) | crashes |
| `audio.c` | synthesised engine, wind, squeal, scrape, thump, whoosh | audio |
| `hud.c` | speed, boost bar, lap, reward pop-ups, pause, no-pad screen | |
| `traffic.c` `ai.c` `debris.c` `pileup.c` `music.c` `flow.c` `save.c` | stubs with all four hooks | each its own agent |
| `auto.c` | dev autopilot, handling tests, telemetry | |

Init order: paint, track, scenery, cars, car, camera, traffic, ai, crash, debris, pileup, fx, audio, music, hud, flow, save, auto.
Update order: flow, auto, car, ai, traffic, crash, debris, pileup, camera, fx, audio, music, hud, save (events are cleared once per tick
by `main.c`; events raised earlier in a tick are visible to later modules). Render phases: backdrop, world, shadow, objects, fx
(inside `pg3d_begin/end`), then overlay (2D).

## Developer switches (environment variables, ignored by the game when unset)

| variable | effect |
|---|---|
| `BR_AUTO=1` | the autopilot drives the player through the normal controls struct (racing line, brake-tap drifts, boost on straights) |
| `BR_AUTO=2` | same, and takes the long straight in the oncoming half |
| `BR_TEST=accel` | 0-100/0-200 km/h times, top speed without and with boost (logged as `TEST accel: ...`) |
| `BR_TEST=corner` | max clean cornering speed in the hairpin and the fastest sweeper, 4 km/h steps (`TEST corner ...`) |
| `BR_TEST=fill` | autopilot without boost; logs when the bar is full from drifting and air alone |
| `BR_START=m` | start at s = m metres (screenshots) |
| `BR_SPEED=kmh` | start speed |
| `BR_LOG=1\|2` | lap summaries and drift lines / per-second telemetry |
| `BR_CAMANG=deg BR_CAMDIST=m BR_CAMH=m` | orbit camera around the player car (0 deg = in front of the car, 180 = behind) |

Headless runs are software rendered (about 30 ms a frame on a laptop), so a 3-lap autopilot run takes several minutes:

```sh
BR_AUTO=1 BR_LOG=1 build/games/boost-rivals/boost-rivals --headless --frames 16000 --touch-script /dev/null --seed 1
```

## Verification status

Desktop only (`tested = desktop`). Not verified on the Pi or the touch frame: frame time, controller feel and rumble strength, audio levels.

## Driving, traffic and rivals (T3)

- `car.c`: one `CLASSES[]` table (compact, sport, super) holds every handling value, each documented; `VEHICLES[]` holds the 7 traffic sizes.
  Compact: about 195 km/h flat out, 254 boosted, 80-160 km/h in about 5 s, 160-250 boosted in about 2 s. Test with `BR_TEST=accel|corner`.
- Boost bar: starts one unit and empty, up to four units, one unit burns in about 7 s, filled by risk (drift, oncoming, near miss, air, tailgating),
  a rival wreck fills it and adds a unit, a crash costs a unit step and half the content (cancelled by steering a wreck into a rival).
- `drive_risk.c`: risk rewards, star grades, points and per-car stats (`br_stats`). `drive_contact.c`: oriented-box contacts, shoves, wreck judgement.
  `drive_race.c`: places, gaps, laps, finish order, elimination, wreck bookkeeping. `drive_line.c`: racing line and speed profile for computer drivers.
- `traffic.c`: up to 12 vehicles, both directions, density in passes per 10 s (default 3). `ai.c`: five rivals with personalities, grudges, pace-only rubber band.
- Dev switches: `BR_AUTO=1..4`, `BR_SIMX=n`, `BR_LOG=1..3`, `BR_RIVALS`, `BR_TRAFFIC`, `BR_LAPS`, `BR_CLASS`. Not tested on the Pi or a real controller.
