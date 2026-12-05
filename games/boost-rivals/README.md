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

## Cars and effects (T5)

**Vehicles** (`art_veh.c` builds, `art_tex.c` paints, `art_car.c` / `art_traffic.c` hold the tables, `cars.c` draws). Each vehicle is a loft of
8-point cross sections (closed, with a floor, wheel arches, glass, lamps) made once at init. Model ids: race cars 0..7 (Rook, Pico, Wasp compact;
Vesper, Argo, Talon sport; Halcyon, Nimbus super) with 4 paint schemes each; traffic 8..15 (Mite, Hauler, Carrier, Ranger, Coach, Cargo, Mover,
Cabby) with 2-3 paints. All shapes, liveries and numbers are original; glass is dark so nobody is visible inside.
Triangles (body + 4 wheels, LOD 0 / LOD 1): race cars 226..254 / 102..106, traffic 166..214 / 102..110. Atlas: 57 vehicle textures,
about 424k of the 1024x1024 atlas pixels (40%), the HUD sheet and the font live outside the atlas.
`BR_CarDraw` / `br_cars_draw_ex` take damage 0..1, a `missing` panel bitmask (bonnet, boot, bumpers, doors, wheels), brake / reverse / headlight levels,
and a model matrix (non-uniform squash is safe: meshes are closed and share vertices). `br_cars_panel()` returns the centred mesh of a detached part.

**Effects** (`fx.c`): pools are fixed at init. Worst case triangles: particles 260, bits 72, skid marks 200, light glow and smear 208, boost jets 144,
total 884 (`br_fx_tris_worst()`). The speed overlay is two `SDL_RenderGeometry` calls (a vignette quad and up to 72 radial streak quads), mild
in the outer 15% at speed and strong over the outer 40% on boost; it is smoothed so it never flashes. Boost jets flicker below 3 Hz. Skid marks last
about 5 s. `br_fx_light()` is called per lamp sprite by `cars.c`; at speed each light stretches into a line along the road.

**HUD art** (`art_hud.c`): `br_art_*` draws pieces of a 256x256 painted sheet (rectangles documented at the top of `art_hud.c`, UV = x/256, y/256) and a stroke
font of digits and capitals (`br_art_text`, height 24 is 1:1). Boost bar: draw `BRA_BOOST_FILL` at (frame.x + 4, frame.y + 5), then `BRA_BOOST_FRAME`.

Dev switches added by T5: `BR_SHOWROOM=<model list>` with `BR_ART_YAW`, `BR_ART_PAINT`, `BR_ART_LOD`, `BR_ART_DAMAGE`, `BR_ART_MISSING`, `BR_ART_BOOST`,
`BR_ART_LIST=1` (triangle table in the log), `BR_NIGHT=0..1`, `BR_FX_BLUR=0..1`, `BR_FX_DEMO=smoke|scrape|land|impact`.
## Crashes and cameras (T4)

Files: `camera.c` (chase camera and override channel), `crash.c` (detection, wreck table, the player's 5.0 s / 3.0 s sequence, the rival
cutaway), `crash_body.c` (small rigid-body engine for tumbling wrecks), `debris.c` (40 detachable panels, wheels and chips),
`crash_ui.c` (letterbox, description line, popup), `crash_dev.c` (dev triggers), `crash_priv.h` (internal). The shared API is the
"T4 additions" block at the end of `br.h`.

- Camera: car about 27 % of the width, centre about 67 % of the height, horizon about 44 %, constant size at any speed, instant look-back,
  shake only from `br_camera_shake`. `br_camera_edge_blur/streaks/whip` expose the effect strengths. Near plane 1.0 m.
- Player crash (thresholds are one table, `T` at the top of `crash.c`): letterbox 12 %, about 0.4x slow motion for 2 s, hard cuts
  close (0.5 s), close (0.5 s), wide; 5.0 s in races, 3.0 s in rampage (`br_crash_set_mode`). Hold A during the slow motion and push
  the stick to shove the wreck (limited budget, small indicator). Respawn rolls at about 40 % of boosted top speed, steady transparency
  for 2 s, crash-type pop-up with consolation points, boost bar emptied.
- A rival wrecked by the player triggers a 2.4 s cutaway (the player's car drives itself, the event clock is paused, a large bonus and the
  boost reward are paid). Rival and traffic wrecks use the same rigid-body code; at most 8 tumbling bodies and 40 debris pieces.
- Dev switches: `BR_CRASH=wall|traffic|oncoming|shunt|rival|land|stress`, `BR_CRASH_AT=<tick>` (default 150), `BR_CRASH_SPEED=<m/s>`,
  `BR_CRASH_MODE=rampage`, `BR_CRASH_LOG=1` (phase log with ticks and the player position). Combine with `BR_SKIP=hud` for clean screenshots.
  `traffic` and `oncoming` spawn the dummy at `BR_CRASH_AT` and the impact follows 40 to 90 ticks later.
- Not verified: anything on a real controller or on the Pi (frame time, rumble feel, audio levels).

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
