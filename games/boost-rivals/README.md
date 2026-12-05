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

## World (T2)

Six layouts, two per region, selected with `BR_TRACK=0..5` (or `br_track_load(i)`): coast-a, coast-b, city-a, city-b,
mountain-a, mountain-b. Each is a closed spline about 6 km long, a lap of roughly 100 to 108 s for the autopilot, with long
190-230 km/h bends, slow corners at 130-160 km/h, a jump, tunnels or underpasses, and a long straight. Roadside lamps,
repeated objects and additive glow sprites sell the speed; city facades and neon panels carry no words. Data lives in
`world_tracks.c`, textures in `world_tex.c`, looks and lamp pools in `world_theme.c`. Dev switches: `BR_TRACK`,
`BR_TRACKSWAP=n` (load the next layout after n frames). Queries for other modules are in the T2 block of `br.h`:
`br_track_rules`, `br_track_grid`, `br_track_respawn`, `br_track_traffic_ok`, `br_track_lanes`, `br_world_lights`.
