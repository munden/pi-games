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
Triangles (body + wheels, LOD 0 / LOD 1): race cars 344..400 / 156..160, traffic 212..288 / 128..142 (Mover has six wheels). Atlas: 49 vehicle textures,
about 454k of the 1024x1024 atlas pixels (43.3%); Coach and Mover have one paint scheme (`nvar`), the rest two (traffic) or four (race). The HUD sheet and the font live
outside the atlas. Paint is baked: every texel of a sheet is ray-cast to its 3D point on the hull (`art_bake.c`, 2x2 samples per texel) and painted there
(`art_tex.c`), so glass, lamps, plates, seams and exhaust openings sit on the geometry from any angle and every edge is anti-aliased. Body paint has no noise: only soft
gradients, and each sheet is snapped to the centre of the 5-bit colour steps so the SDK dither in `cars.c` cannot add speckle. The bake is freed after the last paint scheme
(and rebuilt on demand). The hull cross-section is a 9-point crowned ring, race wheels have 10 sides and a dished spoked face (painted at 4x, then averaged).
Damage (`art_dmg.c`) paints directional scrapes, crumples with dark structure and pale lips, soft soot and glass cracks.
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

## Integration

How the modules are wired together (the integration pass).  Everything below is in `games/boost-rivals/src/`.

**One wreck path.**  T3 decides and books, T4 only shows it, T3 hands the car back.
`drive_contact.c` (wall, traffic, car, wreck contacts) and landings (`crash.c`, `consider_landing`) call `br_drive_wreck(victim, culprit, reason, speed)`.
That one call applies the crash penalty (or, for a steered wreck, cancels it first and then pays the reward), pays points, raises `EV_TAKEDOWN`
and raises `EV_WRECK` exactly once per victim (idempotent until the respawn, ghosts are refused).  `crash.c` consumes `EV_WRECK`
(`consume_wreck_event`), sets `BR_CF_WRECKED`, builds the tumbling body (player: 5.0 s sequence with slow motion, cameras and steer-the-wreck;
rival: 2.4 s cutaway when the player is credited; otherwise it just tumbles for at most 10 s) and finally calls `br_drive_respawn()` (T3: ghost,
AI reset, lap bookkeeping) after T2's `br_track_respawn()` picked the spot (hook `respawn_pose`).  Respawn is a rolling 24 m/s (about 86 km/h).
`crash.c` never touches the boost bar.  Traffic wrecks are T4-only (no `EV_WRECK`, no stats).  `br_crash_report_contact()` is called by T3 for
every contact; `br_drive_wreck_steered()` is used when the player's tumbling wreck touches a rival.  A wrecked car keeps its speed on the
frame it wrecks (the contact response is skipped for it) and is skipped by contact and AI code.  The cutaway drives the player through
`br_crash_autopilot()` called from `br_car_update()` (the snapshot replay is gone) and stops the race clock (`br_crash_clock_paused()`: race
time, `R.clock`, the player's lap time).

**Safety.**  `br_car_finite()` / `br_car_recover()` (`car.c`): a car with a non-finite state is re-placed on the road at its last good place
(logged once) before it can reach a track query; controls are sanitised; `br_track_nearest/wrap/delta` accept NaN.  Root cause of the NaN seen
earlier: `br_line_steer` divided by `drift_dir == 0` when the DRIFTING flag was set without a direction.

**Art.**  `cars.c` draws a wreck with `br_crash_matrix()`, hides panels with `br_crash_part_mask()`, darkens with `br_crash_damage()`
(set every tick through `br_cars_set_damage`), draws the respawn ghost with `br_crash_ghost_alpha()` (rivals: a steady 0.55) and puts the
blob shadow of a tumbling wreck on `br_crash_ground_y()`.  `debris.c` flies the real panels of the car (`br_cars_panel(model, paint, part)`),
sized from their meshes.  `fx.c` takes `br_camera_edge_blur/streaks/whip` into its blur target; crash impacts use `br_fx_impact`, `br_fx_scrape`,
`br_fx_smoke_dark`.

**World.**  `main.c: br_race_start()` runs at start (T7's flow should call it again after `br_track_load()`): traffic density and the rolling
start speed from `br_track_rules`, laps = about 225 s / `lap_estimate` (2 on today's tracks, a race of 3.5 to 4 minutes), night level per track
(`br_cars_set_night`: coast-b and city-a are night, the others dusk), `br_race_setup()` using `br_track_grid` (player in slot 3, the 4th of 6,
80 km/h), all rivals in the player's class, `br_audio_set_class` for every racer, the region's music, `br_camera_snap`.  Traffic spawns only
where `br_track_traffic_ok`; wrecked traffic is left to `crash.c` and freed after 12 s.  Lights: cars draw their own head and tail lamps from the
night level; `br_world_lights` has no consumer in fx (the scenery already draws its lamp sprites), so nothing reads it yet.

**Audio.**  `br_audio_crashcam(1/0)` and `br_audio_slowmo` from the player sequence, `br_audio_rivalcam(1/0)` from the cutaway,
`br_audio_impact` for the tumbling body's later impacts (the first one is part of the wreck sample, started by `EV_WRECK`), `br_audio_debris` when a
later hit sheds parts.  The respawn sting comes from `audio.c` when the WRECKED flag drops (never called twice).  The automatic rival ducking now
only happens for a wreck the player caused.  `BR_AUDIOLOG=1` logs every audio marker (one line per call), `BR_EVLOG=1` the wreck events with the bar.

**HUD and main.**  `hud.c` draws the painted four-cell boost bar (cells above the current capacity shaded), the position plate, lap and lap time,
and draws nothing while `br_crash_hud_hidden()`.  The crash overlay is drawn last (`main.c`).  `br_sim_tick()` is one whole tick of every module but
flow/auto, so `BR_SIMX=n` now also runs camera, fx, audio, music and HUD (long headless races under the sanitizers).
New dev switches: `BR_PMODEL=0..7` / `BR_PPAINT` (player's car), `BR_REPRO=1` (with `BR_CRASH=land`: the old NaN repro), `BR_EVLOG`, `BR_AUDIOLOG`.
Dev dummies (`crash_dev.c`) carry `ai_i[7] = BR_DEV_DUMMY` so that drivers, the AI and the traffic code ignore them.

**Changed numbers.**  A clean landing is not a wreck any more (`land_impact_any` 13 -> 22 m/s: the jumps land at about 15 m/s, every racer wrecked there);
a sloppy landing from 6 m/s still is.

**Open for T7 (flow, HUD, save).**  Menus, event modes, results, the final HUD (this one is the minimum), the finish sequence (the autopilot
player keeps driving after the finish), calling `br_race_start()` after a track change, per-event laps / rivals / class / start place, saving.
`br_world_lights` is available for headlight and lens effects.

**Open for T8 (balance).**  Rivals wreck on traffic a lot (7 to 22 traffic wrecks per 2-lap race, city layouts worst; `TRAFFIC_WRECK_V` 9 m/s and the
AI's gap keeping), the autopilot player crashes 1 to 11 times per race, shove-wrecks pay the 1000-point steered value often, the respawn speed
(24 m/s) and ghost time, the boost reward after a cutaway, the lap estimate used for the lap count.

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
## Audio (T6)

Everything is synthesised once in `br_audio_init` (no assets, no files): 81 samples, 3.45 MB of PCM at 24 kHz, built in 0.19 to 0.25 s on a
laptop (five runs). The Pi Zero 2 W is roughly 8 times slower, so expect 1.5 to 2 s there (**not measured on the Pi**). Nothing is
allocated per tick. The audio update (`br_audio_update` + `br_music_update`) costs 0.001 ms per tick on average and 0.06 ms at worst on a
laptop with the dummy audio device (`pg_sample_*` takes the device lock on a real device: unmeasured). Files: `audio.c` (effects, ducks,
stings), `music.c` (sequencer and API), `snd_core.[ch]` (helpers, sample registry, voice ledger, timed actions, offline mirror mixer),
`snd_synth.[ch]` (engines, road, impacts, wreck), `snd_inst.c` (drums and instruments), `snd_tracks.[ch]` (the compositions), `snd_dev.c`
(developer scenarios).

### What plays

* **Engines**: three classes (compact four, sport six, super eight with uneven firing), four looping rev bands each, cross-faded in
  log-rpm and pitched by the revs, plus a growl layer under load. **The six-speed gearbox is our choice**: the reference could not confirm
  gears (it found no audible steps), so shifts are soft (the revs glide in about 0.1 s with a short torque cut) and the gear only shapes
  the revs (speed at redline as a share of the boost top speed: 0.30, 0.44, 0.58, 0.72, 0.86, 1.02). Throttle on and off change the
  timbre (darker off throttle), overrun pops and burbles on sport and super, a limiter bounce at the top of sixth. Boost: kick, turbine
  that rises with the burn, flutter at the end. The two nearest rivals get engines with distance attenuation and Doppler
  (343 / (343 + closing speed)); the nearest road user gets a pitch drop on the pass and a pass whoosh; horns on every second near miss.
* **Tyres and road**: squeal by slip and speed, drift scrub, verge gravel, kerb rattle, wind (level and pitch by speed), wall scrape with
  sparks, a tunnel bed and a short slapback on every one shot while inside a tunnel.
* **Impacts**: tap, thud, crunch, big crunch (glass and metal tail), landing thump, car to car shunt, debris clatter, the layered wreck
  (hit 2.5 s plus tumble 4.6 s plus clatter and a scrape that dies away), the boom when the bar grows.
* **Mix behaviour**: the player crash camera ducks music and engine by 11.5 dB (measured 12.6 dB) and takes the highs away (hats, crash,
  lead and arp stop, engines lose their top end); it is back at full level within 0.5 s of the respawn. The rival wreck cutaway ducks
  7.5 dB (measured 8.6 dB) and the boom lands 1.9 s later, at the end of the cutaway. Slow motion pitches sustained sounds down by
  `scale^0.65`. Nothing plays before init (silent loading). Menu loop, results sting, reward stings by grade, lap, finish, three medals,
  takedown, unlock, respawn and a rolling start cue (no countdown).
* **Music**: three original tracks of 48 bars each (coast 160 bpm, E major, 72 s; city night 168 bpm, A minor, 68.6 s; mountain 152 bpm,
  D minor, 75.8 s) with intro, two sections, a break and a turnaround, and a 16 bar menu loop (150 bpm, 25.6 s). Notation is diatonic (chord
  degree per bar, scale steps for bass, guitar and arp, absolute scale degrees for the lead), so every note is in the key. At most 10
  music sample voices, priority below every effect. `br_music_set_enabled(0)` silences the bus and stops scheduling.

### API (`br.h`, block "T6 additions")

`br_audio_set_class`, `br_audio_impact`, `br_audio_shunt`, `br_audio_debris`, `br_audio_wreck`, `br_audio_duck`, `br_audio_crashcam`,
`br_audio_rivalcam`, `br_audio_slowmo`, `br_audio_reward`, `br_audio_boom`, `br_audio_sting`, `br_audio_respawn`, `br_music_play`,
`br_music_stop`, `br_music_set_enabled`, `br_music_enabled`, `br_music_playing`, `br_music_results`, `br_music_key`, `br_music_volume`.
The game sounds right with none of them: the audio reads the event queue and the car state itself (the header comment says who should
call what). The only thing nobody starts by itself is the music: the flow module calls `br_music_play`.

### Levels and voices

Samples are normalised in their own file; every call uses `vol <= 0.8`; the master volume is never touched. The effects bus is trimmed to
0.55 (`SND_SFX_TRIM`) and each music track sits at bus gain 0.29 so that the worst-case mix stays under the limiter knee (the SDK limiter is
`tanh(0.5 x) * 0.85`, linear up to about 1.2 before the master). The ledger in `snd_core.c` keeps the SDK's 24 sample voices to a cap of 22
(the SDK would replace the oldest voice, which would be the engine); music holds at most 10 and is refused first.

### Developer switches (nothing happens unless set)

| variable | effect |
|---|---|
| `BR_AUDIODUMP=<path>` | the offline mirror mixer writes the mixdown the game plays as mono s16le, 48 kHz. **Only the game writes this file, and only when the variable is set**; nothing about a player is ever written. |
| `BR_AUDIODUMP_SAMPLES=<dir>` | every sample as `<dir>/<name>.raw` (mono s16le, 24 kHz) and the sample table in the log; loop seams are checked |
| `BR_AUDIOTEST=all` or a comma list | scenarios driven through the real audio code (`engine-compact`, `engine-sport`, `engine-super`, `ducks`, `road`, `impacts`, `wreck`, `rivals`, `traffic`, `stings`, `music-coast`, `music-city`, `music-mountain`, `music-menu`, `worst`, `lap`); with a dump each writes `<path>.<scenario>.raw`; the log has a marker for every event and every loop that starts, voice statistics and the update cost |
| `BR_AUDIOTEST_MUSIC_SECS=n` | length of the music scenarios (default 90 s) |
| `BR_AUDIOTEST_SOLO=1` | the `stings` scenario without music, for level measurements |

```sh
BR_AUDIODUMP=/tmp/mix BR_AUDIOTEST=all build/games/boost-rivals/boost-rivals --headless --frames 3 --seed 1
ffmpeg -f s16le -ar 48000 -ac 1 -i /tmp/mix.wreck.raw -lavfi showspectrumpic=s=1400x600:scale=log:fscale=log wreck.png
```

### Measured offline (dev machine, mirror of the SDK mixer; never heard on a speaker)

Pre-master peak and RMS are measured before the SDK limiter (1.2 is the knee). The `worst` scenario is everything at once: super engine
boosting in a tunnel, drifting and scraping next to two rivals and a truck, then the player wreck on top: peak 1.07. A real autopilot
lap (`BR_AUTO=1`, no music because nothing starts it yet): 5000 ticks, voices mean 4.8, max 11, peak 1.01 (start cue and boosts).

| scenario | ticks | voices mean | voices max | music mean | music max | plays | refused | evicted | pre-master peak | pre-master RMS |
|---|---|---|---|---|---|---|---|---|---|---|
| engine-compact | 1862 | 3.7 | 7 | 0.0 | 0 | 20 | 0 | 0 | 0.840 | 0.096 |
| engine-sport | 1862 | 3.5 | 7 | 0.0 | 0 | 25 | 0 | 0 | 0.656 | 0.102 |
| engine-super | 1862 | 3.6 | 8 | 0.0 | 0 | 23 | 0 | 0 | 0.670 | 0.103 |
| ducks | 2190 | 8.3 | 14 | 4.4 | 10 | 765 | 0 | 25 | 0.731 | 0.119 |
| road | 1783 | 4.8 | 7 | 0.0 | 0 | 9 | 0 | 0 | 0.505 | 0.100 |
| impacts | 998 | 4.3 | 8 | 0.0 | 0 | 16 | 0 | 0 | 0.930 | 0.096 |
| wreck | 630 | 8.5 | 16 | 3.3 | 9 | 184 | 0 | 0 | 0.746 | 0.134 |
| rivals | 871 | 9.8 | 15 | 3.4 | 8 | 269 | 0 | 0 | 0.804 | 0.139 |
| traffic | 870 | 4.9 | 9 | 0.0 | 0 | 8 | 0 | 0 | 0.713 | 0.107 |
| stings | 3204 | 6.5 | 19 | 4.3 | 10 | 1098 | 1 | 36 | 1.023 | 0.128 |
| music-coast | 5641 | 5.8 | 11 | 4.8 | 10 | 2143 | 0 | 94 | 0.642 | 0.122 |
| music-city | 5641 | 6.3 | 11 | 5.3 | 10 | 2608 | 46 | 122 | 0.729 | 0.120 |
| music-mountain | 5641 | 5.8 | 11 | 4.8 | 10 | 1850 | 0 | 49 | 0.677 | 0.124 |
| music-menu | 5641 | 5.3 | 11 | 4.3 | 10 | 1496 | 0 | 12 | 0.626 | 0.097 |
| worst | 992 | 13.1 | 22 | 2.1 | 6 | 335 | 29 | 15 | 1.069 | 0.156 |
| lap | 4230 | 11.9 | 19 | 5.0 | 10 | 1781 | 3 | 85 | 0.909 | 0.157 |


Ducks (steady engine, rival and music; RMS in 0.25 to 4 s windows against the steady level): crash camera on -12.6 dB, back to -0.3 dB
0.5 s after the camera ends; rival camera -8.6 dB. Music tracks: RMS about 0.12, peak 0.64 to 0.73. The city track has 46 refused hat or arp
notes in 90 s (voice cap), about 1.8 %.

### Samples

| sample | length s | peak | RMS | loop | purpose |
|---|---|---|---|---|---|
| `eng_cmp_b0` | 1.00 | 0.535 | 0.200 | yes | compact engine loop, rev band 0 (4 cylinders, buzzy, regular) |
| `eng_cmp_b1` | 1.00 | 0.434 | 0.200 | yes | compact engine loop, rev band 1 (4 cylinders, buzzy, regular) |
| `eng_cmp_b2` | 1.00 | 0.380 | 0.200 | yes | compact engine loop, rev band 2 (4 cylinders, buzzy, regular) |
| `eng_cmp_b3` | 1.00 | 0.363 | 0.200 | yes | compact engine loop, rev band 3 (4 cylinders, buzzy, regular) |
| `growl_cmp` | 1.00 | 0.424 | 0.170 | yes | intake roar layer under load (cmp) |
| `eng_spt_b0` | 1.00 | 0.483 | 0.200 | yes | sport engine loop, rev band 0 (flat six, smooth, wails high) |
| `eng_spt_b1` | 1.00 | 0.415 | 0.200 | yes | sport engine loop, rev band 1 (flat six, smooth, wails high) |
| `eng_spt_b2` | 1.00 | 0.379 | 0.200 | yes | sport engine loop, rev band 2 (flat six, smooth, wails high) |
| `eng_spt_b3` | 1.00 | 0.384 | 0.200 | yes | sport engine loop, rev band 3 (flat six, smooth, wails high) |
| `growl_spt` | 1.00 | 0.411 | 0.170 | yes | intake roar layer under load (spt) |
| `eng_sup_b0` | 1.00 | 0.436 | 0.200 | yes | super engine loop, rev band 0 (V8, uneven firing, deep burble) |
| `eng_sup_b1` | 1.00 | 0.397 | 0.200 | yes | super engine loop, rev band 1 (V8, uneven firing, deep burble) |
| `eng_sup_b2` | 1.00 | 0.407 | 0.200 | yes | super engine loop, rev band 2 (V8, uneven firing, deep burble) |
| `eng_sup_b3` | 1.00 | 0.380 | 0.200 | yes | super engine loop, rev band 3 (V8, uneven firing, deep burble) |
| `growl_sup` | 1.00 | 0.453 | 0.170 | yes | intake roar layer under load (sup) |
| `eng_traffic` | 1.00 | 0.468 | 0.180 | yes | ordinary traffic engine, pitched by speed and Doppler |
| `turbine` | 1.00 | 0.684 | 0.160 | yes | boost turbine whine + air, pitch rises with the burn |
| `boost_kick` | 1.00 | 0.950 | 0.218 |  | boost start: hard kick, click, rising whoosh |
| `boost_flutter` | 0.90 | 0.850 | 0.075 |  | boost end: blow-off flutter |
| `pop` | 0.22 | 0.850 | 0.193 |  | overrun pop |
| `burble` | 0.80 | 0.850 | 0.169 |  | overrun burble (super/sport) |
| `wind` | 2.00 | 0.699 | 0.170 | yes | wind, level and pitch by speed |
| `squeal` | 1.00 | 0.427 | 0.150 | yes | tyre squeal near the grip limit |
| `scrub` | 1.00 | 0.700 | 0.160 | yes | drift scrub |
| `gravel` | 1.60 | 0.869 | 0.150 | yes | verge gravel rumble |
| `kerb` | 1.00 | 0.476 | 0.150 | yes | kerb rattle |
| `scrape` | 1.20 | 0.880 | 0.160 | yes | wall scrape with sparks (also the wreck slide) |
| `tunnel` | 2.00 | 0.585 | 0.140 | yes | tunnel reverberant bed |
| `horn_car` | 0.85 | 0.800 | 0.394 |  | car horn (near miss) |
| `horn_truck` | 1.15 | 0.800 | 0.403 |  | truck horn (near miss) |
| `pass_car` | 1.00 | 0.800 | 0.133 |  | traffic pass whoosh, car |
| `pass_truck` | 1.00 | 0.800 | 0.113 |  | traffic pass whoosh, truck |
| `thump_l` | 0.24 | 0.750 | 0.076 |  | impact: tap |
| `thump_h` | 0.75 | 0.900 | 0.240 |  | impact: thud (also off-road wreck, big landing) |
| `land` | 0.42 | 0.800 | 0.214 |  | landing thump with suspension |
| `crunch_m` | 1.15 | 0.920 | 0.158 |  | impact: crunch, glass and metal tail |
| `crunch_b` | 2.00 | 0.950 | 0.229 |  | impact: big crunch |
| `shunt` | 0.80 | 0.900 | 0.166 |  | car to car metal |
| `clatter0` | 0.55 | 0.700 | 0.041 |  | debris clatter 0 |
| `clatter1` | 0.67 | 0.700 | 0.026 |  | debris clatter 1 |
| `clatter2` | 0.79 | 0.700 | 0.032 |  | debris clatter 2 |
| `wreck_hit` | 2.50 | 0.970 | 0.257 |  | wreck: the big layered first hit (2.5 s) |
| `wreck_tumble` | 4.60 | 0.850 | 0.134 |  | wreck: the tumble (4.6 s) |
| `boom` | 1.50 | 0.900 | 0.101 |  | low boom when the boost bar grows |
| `subhit` | 0.90 | 0.900 | 0.163 |  | sting part: sub hit |
| `riser` | 1.20 | 0.800 | 0.116 |  | sting part: riser |
| `whoosh_in` | 0.80 | 0.700 | 0.118 |  | sting part: whoosh in |
| `kick` | 0.42 | 0.900 | 0.381 |  | drum: kick |
| `snare` | 0.34 | 0.850 | 0.229 |  | drum: snare |
| `clap` | 0.32 | 0.800 | 0.105 |  | drum: clap |
| `hat_c` | 0.08 | 0.550 | 0.077 |  | drum: closed hat |
| `hat_o` | 0.42 | 0.550 | 0.061 |  | drum: open hat |
| `crash` | 1.90 | 0.550 | 0.048 |  | drum: crash cymbal |
| `tom` | 0.50 | 0.850 | 0.266 |  | drum: tom |
| `bass0_z0` | 0.62 | 0.850 | 0.411 |  | bass, style/zone 0_z0 |
| `bass0_z1` | 0.62 | 0.850 | 0.411 |  | bass, style/zone 0_z1 |
| `bass1_z0` | 0.40 | 0.850 | 0.437 |  | bass, style/zone 1_z0 |
| `bass1_z1` | 0.40 | 0.850 | 0.441 |  | bass, style/zone 1_z1 |
| `gtr0_op_z0` | 1.05 | 0.800 | 0.153 |  | guitar power chord (style, pm = palm muted, op = open; zone) |
| `gtr0_op_z1` | 1.05 | 0.800 | 0.146 |  | guitar power chord (style, pm = palm muted, op = open; zone) |
| `gtr0_pm_z0` | 0.24 | 0.800 | 0.196 |  | guitar power chord (style, pm = palm muted, op = open; zone) |
| `gtr0_pm_z1` | 0.24 | 0.800 | 0.191 |  | guitar power chord (style, pm = palm muted, op = open; zone) |
| `gtr1_op_z0` | 1.05 | 0.800 | 0.200 |  | guitar power chord (style, pm = palm muted, op = open; zone) |
| `gtr1_op_z1` | 1.05 | 0.800 | 0.195 |  | guitar power chord (style, pm = palm muted, op = open; zone) |
| `gtr1_pm_z0` | 0.24 | 0.800 | 0.210 |  | guitar power chord (style, pm = palm muted, op = open; zone) |
| `gtr1_pm_z1` | 0.24 | 0.800 | 0.197 |  | guitar power chord (style, pm = palm muted, op = open; zone) |
| `lead0_z0` | 0.30 | 0.800 | 0.409 | yes | lead synth loop, style/zone 0_z0 (vibrato by pitch) |
| `lead0_z1` | 0.30 | 0.800 | 0.438 | yes | lead synth loop, style/zone 0_z1 (vibrato by pitch) |
| `lead0_z2` | 0.30 | 0.800 | 0.445 | yes | lead synth loop, style/zone 0_z2 (vibrato by pitch) |
| `lead1_z0` | 0.30 | 0.800 | 0.427 | yes | lead synth loop, style/zone 1_z0 (vibrato by pitch) |
| `lead1_z1` | 0.30 | 0.800 | 0.431 | yes | lead synth loop, style/zone 1_z1 (vibrato by pitch) |
| `lead1_z2` | 0.30 | 0.800 | 0.433 | yes | lead synth loop, style/zone 1_z2 (vibrato by pitch) |
| `pad_min` | 2.38 | 0.781 | 0.200 | yes | pad loop (minor / major third) |
| `pad_maj` | 2.38 | 0.749 | 0.200 | yes | pad loop (minor / major third) |
| `pluck_z0` | 0.42 | 0.800 | 0.157 |  | arpeggio pluck, zone _z0 |
| `pluck_z1` | 0.42 | 0.800 | 0.158 |  | arpeggio pluck, zone _z1 |
| `pluck_z2` | 0.42 | 0.800 | 0.156 |  | arpeggio pluck, zone _z2 |
| `stab_z0` | 0.55 | 0.950 | 0.362 |  | sting stab, zone _z0 |
| `stab_z1` | 0.55 | 0.950 | 0.357 |  | sting stab, zone _z1 |
| `bell_z0` | 1.30 | 0.900 | 0.202 |  | sting bell, zone _z0 |
| `bell_z1` | 1.30 | 0.900 | 0.202 |  | sting bell, zone _z1 |


### What the spectrograms showed (looked at, not listened to)

* Engine bands (all three classes, four bands each): a clean harmonic comb at the firing rate with moving formants and intake noise on
  top; the super engine shows the uneven-firing sub-harmonics and the heavy 100 to 200 Hz body that was intended. Left as built.
* Wreck: broadband burst with a bright glass shower to 12 kHz, the tumble below it; the highs vanish during the crash camera and return at
  the respawn. Left as built, but the wreck was too hot on top of a full mix (peak 1.4), so impacts queued with a wreck play at half level.
* Music (20 s of each track): the first version had 53 to 56 % of its energy below 120 Hz (a TV cannot play that) and a lead that hid in
  the mid range. After looking: bass up an octave and 3 dB down, kick 2 dB down, lead, guitar and pad up. Now 35 to 41 % is below 120 Hz and the
  lead and arp show as clear note tracks.
* Boom: 80 % of its energy was below 60 Hz; a mid thud (falling 260 to 90 Hz) was added so the hit is audible on small speakers.
* Stings were 20 dB under the music; stab and bell are now saturated and the stings play 1.3 times hotter than other effects.

### Not verified

Nothing was heard. Levels on the real TV, the feel of the engine and the gear changes, the music, the SDK's lock cost with a real device and
the init time on the Pi are all unverified; `tested = desktop` only.
## World (T2)

Six layouts, two per region, selected with `BR_TRACK=0..5` (or `br_track_load(i)`): coast-a, coast-b, city-a, city-b,
mountain-a, mountain-b. Each is a closed spline about 6 km long, a lap of roughly 100 to 108 s for the autopilot, with long
190-230 km/h bends, slow corners at 130-160 km/h, a jump, tunnels or underpasses, and a long straight. Roadside lamps,
repeated objects and additive glow sprites sell the speed; city facades and neon panels carry no words. Data lives in
`world_tracks.c`, textures in `world_tex.c`, looks and lamp pools in `world_theme.c`. Dev switches: `BR_TRACK`,
`BR_TRACKSWAP=n` (load the next layout after n frames). Queries for other modules are in the T2 block of `br.h`:
`br_track_rules`, `br_track_grid`, `br_track_respawn`, `br_track_traffic_ok`, `br_track_lanes`, `br_world_lights`.

Visual pass: the road is built per lane from 128x64 asphalt tiles (3x5 cm texels, wheel tracks, aggregate, cracks, patches)
with mip tiles for far LODs, crisp lane paint, rumble kerbs, W-beam rails and jersey barriers as real geometry, and
decals (skids, oil, patches, manholes, grates, arrows) placed by hash. Ground uses 64x64 materials in four 128x128
sheets. Roadside enclosure comes from layered alpha-cut walls (pine, broadleaf, hedge, fence, stone, railing), a lit city
canyon (64x128 facade tiles, shop fronts, awnings, set-back towers, neon), overhead gantries, and three hazy backdrop
rings (ridges or skylines) plus clouds or stars. Files: `world_road.c`, `world_walls.c`, `world_tex_road.c`,
`world_tex_env.c`. Dev switch `BR_WSKIP=ground,road`.
## Track engine (T8)

The engine behind `br_track_*` was rebuilt so a location can be authored as data: long roads, road profiles, forks, junctions,
bridges, routes and scenery kits. The six original layouts are ported unchanged (autopilot lap times identical to the baseline
within 0.02 s, forward). Sources: `track.c` (load, lazy mesh cache, render), `track_build.c` (polyline, elevation, profiles, kits),
`track_query.c` (all queries), `track_junc.c` (forks, junctions, crossings), `track_over.c` (overhead structures), `track_dev.c`
(validator, dump, map), `track_data.c` (the test track, the synthetic long track, chain composition), `track_def.h` (authoring
types), `track_priv.h` (internals), `world_road.c` (profile driven road meshes).

### Data model

- A track is a set of STRANDS: strand 0 is the spine (closed lap, or open for a link route); every fork branch and every
  junction cross street is another strand. A position is one float, extended `s = strand * 32768 + local`, plus lateral `d`.
  Old queries work on any strand; `br_track_nearest` hands a car from strand to strand where they join.
- The spine is sampled every 1 m (`Smp`, 92 bytes, about 1.5 MB for 16 km) and cut into 24 m segments. Queries are O(1)
  (sample index) or O(window) (`br_track_nearest` with a hint). Meshes are built lazily for visible segments (3 per frame,
  all on the first frame), at most 140 cached (LRU), scenery in step: memory and CPU depend on the view, not on the length.
- Geometry comes from a turtle path (`T_STRAIGHT`, `T_ARC`, closed loops are made exact) or from the legacy B-spline polygon.
  Elevation: knots with slope, banking: explicit ranges or automatic from curvature.
- Cross-section per sample: fractional lanes `nl`/`nr` (a lane appears or vanishes with a smooth taper and diagonal markings),
  lane width, median half width, parking lanes, asphalt edges `el`/`er`, barrier distances `wl`/`wr`. Profiles (`WProfile`) are
  switched per section (`WPSec`, taper default 70 m). Medians: paint, double, dash, kerb, barrier, trees. Edges: beam, jersey,
  kerb and pavement, wall, cliff, open, water. Flags: bus lane, tram rails, parking, arrows, roadworks narrowing.
- Forks (right side): a one-way branch strand hangs off the spine's right edge by an offset curve; the spine gets exit and
  entry lanes; the gore is open and paved. Junctions: flat box, crosswalks, stop lines, signal poles, kerbs and barriers open,
  buildings skipped, cross street strand with lane paths. Crossings (`WXing`): the upper deck and the underside are tagged,
  painter order is fixed per frame from the eye height.
- Routes: full, `ROUTE_RANGE_LOOP` (a range closed by a connector), `ROUTE_LINK` (point to point: lead-in, start line, finish
  line, run-out, no laps). `trk_compose` chains ranges of path based definitions into one link route. Reverse is a mirror of the
  samples (any route, any track); lane directions flip unless `PF_KEEPDIR`.
- Kits (`WKitSec`) pick terrain sides and props per section; overhead tags (`WOver`: gantry, footbridge, rail bridge, truss,
  pipe rack, canopy) are drawn with at least 6.2 m clearance and columns outside the barriers.

### Authoring format (see `track_data.c`, the test track uses every table)

```c
static const TCmd path[]   = { T_STRAIGHT(500), T_ARC(250, 270), T_STRAIGHT(500), T_ARC(250, -270), T_END };
static const WKnot kn[]    = { { 0, 10, 0 }, { 1500, 10, 0 }, { 1928, 19, 0 } };            /* s, height, slope */
static const WProfile pr[] = { { 2, 2, 3.6f, 0, MED_DOUBLE, EDGE_AUTO, EDGE_AUTO, 0, 0, 0, 0, 0 },
                               { 3, 3, 3.6f, 3.0f, MED_BARRIER, EDGE_JERSEY, EDGE_JERSEY, 0, 0, 0, 0, 0 } };
static const WPSec ps[]    = { { 0, 0, 0 }, { 1000, 1, 70 } };                                /* s0, profile, taper */
static const WBranch br[]  = { { 560, 960, 5, fk_offs, 3, NULL, 0, BR_SIDE_CITY, BR_SIDE_CITY, 0, 1, 0 } };
static const WJunc jn[]    = { { 140, 90.0f, 6, 240.0f, 20.0f, 6.0f } };
static const WXing xg[]    = { { 1928, 250 } };                                               /* over, under */
static const WKitSec kit[] = { { 0, 400, KIT_TOWN }, { 400, 1000, KIT_FOREST } };
static const WOver ov[]    = { { 380, 384, OV_GANTRY }, { 1700, 1790, OV_TRUSS } };
static const WRoute rt[]   = { { "link", ROUTE_LINK, 100, 2900, 0 } };
```

The load-time validator (`track_dev.c`, runs on every load, logs through `pg_log`) reports non-finite samples, lanes narrower
than 2.4 m, barriers inside the asphalt, folded curves, steep roads, and plan overlaps of roads that are not a declared
crossing. `br_track_valid()` tells if it found errors.

### Queries added (T8 block of `br.h`)

`br_track_xs`, `br_track_wall_side`, `br_track_lanes_for`, `br_track_snap_lane`, `br_track_oncoming`, `br_track_parking`,
`br_track_barrier_between`; strands: `br_track_wrap`, `_norm`, `_delta`, `_pdelta`, `_progress`, `_strand*`; forks:
`br_track_branch*`, `_fork_ahead`, `_route_prefer`, `_on_branch`; junctions: `br_junction*` (geometry, signal phase, cross
paths); routes: `br_track_load_route`, `_route_count`, `_is_open`, `_reversed`, `_start_s`, `_finish_s`; `br_track_kit`,
`br_track_overhead`, `br_track_polyline`, `br_track_bounds`. Old queries keep their meaning on a legacy layout.

### What the other modules must do

- traffic.c, ai.c: use `br_track_lanes_for` / `br_track_snap_lane` instead of fixed lane offsets; keep `d` inside
  `br_track_xs` edges; skip branches with `closed_race` or `!open_traffic`; at a junction use `br_junction_paths` and
  `br_junction_signal` for cross traffic; call `br_track_route_prefer(branch, take)` when an AI car picks the branch.
- race logic: add `br_track_pdelta(prev, now)` to the progress instead of subtracting raw `s`; on a link route
  (`br_track_is_open`) the race ends at `br_track_finish_s()`, no laps.
- camera, HUD: use `br_track_polyline` / `br_track_bounds` for the minimap; read `br_track_reversed()`.
- `car.c`: a median barrier (`br_track_barrier_between`) is not yet a collision wall for the player.

### Developer switches

`BR_TRACKFORCE=n` loads layout n whatever the flow asks (6 = engine test, 7 = synthetic long track, `BR_LONGKM` sets its length,
8 = chained link route), `BR_ROUTE=n`, `BR_REVERSE=1`, `BR_TRACKDUMP=step` (lap table in the log, nothing written to disk),
`BR_TRACKMAP=1` (top-down map of the track on screen, `BR_MAPZOOM` zooms), `BR_TRACKSWAP`, `BR_WSKIP`.

### Budgets seen (dev machine)

Six real layouts: `tris_max` 3.3k to 4.3k, `cpu3d` about 0.4 ms (coast-a unchanged against the old engine: 3.6k, 0.45 ms). Synthetic
16 km loop (`BR_TRACKFORCE=7`): `tris_max` 3.9k to 4.1k, `cpu3d` 0.36 ms, resident 55 MB (52 MB on a 6 km layout, 57 MB for
32 km). Engine test track: `tris_max` 6.5k at the worst spot (the figure eight lets the camera see three stretches of road
at once plus a truss and a boulevard; a real layout has no reason to be that dense), 5.7k to 6.3k on its routes.
Autopilot laps (2 laps, both directions, every layout, the test track, its routes and a chained link route) pass under
ASan/UBSan with no non-finite state, no fall through the ground and no car on a wrong branch. Reverse of coast-b has one
wall contact in the autopilot's first lap (the autopilot was tuned for the forward direction).

### Not verified

Nothing was run on the Pi or the touch frame; every figure above is a dev machine figure. Frame time on the device is unknown.
A reversed fork is a left exit: the stock autopilot keeps its spine lane offset when asked to take it and drives on the verge
(`BR_TAKEFORK=1 BR_REVERSE=1`); consumers must re-snap with `br_track_snap_lane` after `br_track_route_prefer`.

## Flow, menus, HUD and save (T7)

Files: `flow.c` (state machine, event modes, per-tick rules), `flow_data.c` (the 36 events, cars, milestones, progress rules, medal targets), `flow.h`
(internal header), `menu_title.c` (no-controller picture, title with the live attract flyby), `menu_map.c`, `menu_car.c`, `menu_card.c`, `menu_results.c`,
`menu_pause.c`, `menu_nav.c` (controller input for menus), `hud.c` (race HUD), `hud_gfx.[ch]` (own italic display font painted at init from stroke glyphs,
slanted panels, medals, pins, controller button icons, the animated flame bar), `save.c`.  `br.h` has a "T7 additions" block at its very end.

### Screens
NOPAD (drawn controller with a link symbol, "CONNECT A CONTROLLER"; the game starts when a pad connects; a pad lost in a race pauses it and shows the same
picture) -> TITLE (logo over the coast track on autopilot, four camera shots, SFX bus muted, press Start / A) -> MAP (painted three-region map with six
place pins, the events of the selected place with medals and padlocks; a locked event says what opens it; Y opens the garage) -> CAR (3D turntable with the
real meshes, locked cars as dark silhouettes with the unlock condition, four paints, stat bars) -> CARD (event, place, laps, class, goal, medal targets, one
mechanic tip; A starts, or it starts by itself after 4.6 s) -> RACE (rolling start, the player 4th of 6 at the track's start speed, READY / GO cue, no
countdown) -> finish camera (the car drives itself while the camera pulls round it, 3.4 s, A skips) -> RESULTS (pages: finish with placing and medal; points
counting up with the wreck tally and records; series standings; one page per unlocked car on the turntable; class unlock; other unlocks; career totals with
the next thresholds; end menu Continue / Retry). Holding A for 0.9 s jumps to the end menu. An elimination shows the fail page (Retry / Quit to map).
Pause (Start): Resume, Restart, Music on/off, Rumble on/off, Quit to map; the game clock stops completely (checked: race clock and car state identical
after 300 paused ticks). Music and rumble settings are saved the moment they change.

Controls are unchanged (RT gas, LT brake, A boost, X look back, left stick / d-pad steer, B / RB handbrake, Start pause); in menus left stick / d-pad
move (repeat 0.42 s then 0.11 s), A selects, B backs out, Y / X opens the garage on the map. Rumble on impacts is on by default; when it is off the flow
cancels the rumble the crash module started in the same tick.

### The tour (36 events)
Medal rules: Race / Elimination / Series: 1st gold, 2nd silver, 3rd bronze (Series by points over three races, 6 4 3 2 1 0 per race, ties by the last
race); Duel: a win is gold; Rampage: wrecks in 3:00 (5 / 10 / 17 in every class); Hot Lap: lap time against three targets
(gold, silver = gold x 1.10, bronze = gold x 1.22) in a loaned super car with unlimited boost after the first 4 s.  Elimination: the last car is out at every
lap line from lap 2 on, 3 laps; a player in last place at a lap line is out (fail page, Retry).  Events unlock through medals (`Opens when`).

| # | Event | Mode | Track | Class | Length | Medal targets | Opens when | Reward |
|---|---|---|---|---|---|---|---|---|
| 1 | OPENING RUN | Race | coast-a | compact | 2 laps | 1st / 2nd / 3rd | open from the start |  |
| 2 | WRECK WARM-UP | Rampage | coast-a | compact | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #1 OPENING RUN |  |
| 3 | HEAD TO HEAD | Duel | coast-a | compact | 1 lap, 1 rival | win = gold | any medal in #1 OPENING RUN | car PICO |
| 4 | CAPE CUP | Series | coast-a / coast-b / coast-a | compact | 2+1+2 laps | 1st / 2nd / 3rd overall | any medal in #2 WRECK WARM-UP | class sport |
| 5 | KNOCKOUT | Elimination | coast-a | compact | 3 laps | 1st / 2nd / 3rd | win #3 HEAD TO HEAD |  |
| 6 | ROCKET LOAN | Hot Lap | coast-a | loan Halcyon | 1 lap | lap time, see below | win #3 HEAD TO HEAD |  |
| 7 | PIER DASH | Race | coast-b | compact | 2 laps | 1st / 2nd / 3rd | any medal in #2 WRECK WARM-UP |  |
| 8 | SALT RAMPAGE | Rampage | coast-b | compact | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #7 PIER DASH |  |
| 9 | LONG PIER | Race | coast-b | compact | 3 laps | 1st / 2nd / 3rd | any medal in #8 SALT RAMPAGE |  |
| 10 | PIER KNOCKOUT | Elimination | coast-b | compact | 3 laps | 1st / 2nd / 3rd | any medal in #4 CAPE CUP |  |
| 11 | SPORT DEBUT | Race | coast-b | sport | 2 laps | 1st / 2nd / 3rd | gold in #4 CAPE CUP |  |
| 12 | ROCKET LOAN II | Hot Lap | coast-b | loan Halcyon | 1 lap | lap time, see below | any medal in #5 KNOCKOUT |  |
| 13 | NEON OPENER | Race | city-a | compact | 2 laps | 1st / 2nd / 3rd | any medal in #4 CAPE CUP |  |
| 14 | NIGHT RAMPAGE | Rampage | city-a | compact | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #13 NEON OPENER |  |
| 15 | NEON SPORT | Race | city-a | sport | 2 laps | 1st / 2nd / 3rd | gold in #4 CAPE CUP |  |
| 16 | NEON WRECKFEST | Rampage | city-a | sport | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #15 NEON SPORT |  |
| 17 | NEON KNOCKOUT | Elimination | city-a | sport | 3 laps | 1st / 2nd / 3rd | any medal in #16 NEON WRECKFEST |  |
| 18 | DOCK DUEL | Duel | city-b | sport | 1 lap, 1 rival | win = gold | any medal in #15 NEON SPORT | car ARGO |
| 19 | DOCK CUP | Series | city-a / city-b / city-a | sport | 2+1+2 laps | 1st / 2nd / 3rd overall | any medal in #17 NEON KNOCKOUT | class super |
| 20 | CHROME RUN | Race | city-b | sport | 2 laps | 1st / 2nd / 3rd | win #18 DOCK DUEL |  |
| 21 | CHROME RAMPAGE | Rampage | city-b | sport | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #20 CHROME RUN |  |
| 22 | ROCKET LOAN III | Hot Lap | city-b | loan Halcyon | 1 lap | lap time, see below | win #18 DOCK DUEL |  |
| 23 | RIDGE RUN | Race | mountain-a | sport | 2 laps | 1st / 2nd / 3rd | any medal in #19 DOCK CUP |  |
| 24 | SUPER DEBUT | Race | mountain-a | super | 2 laps | 1st / 2nd / 3rd | gold in #19 DOCK CUP |  |
| 25 | RIDGE RAMPAGE | Rampage | mountain-a | super | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #24 SUPER DEBUT |  |
| 26 | RIDGE KNOCKOUT | Elimination | mountain-a | super | 3 laps | 1st / 2nd / 3rd | any medal in #25 RIDGE RAMPAGE |  |
| 27 | SUMMIT DUEL | Duel | mountain-a | super | 1 lap, 1 rival | win = gold | any medal in #24 SUPER DEBUT | car NIMBUS |
| 28 | ROCKET LOAN IV | Hot Lap | mountain-a | loan Nimbus | 1 lap | lap time, see below | win #27 SUMMIT DUEL |  |
| 29 | DAM DASH | Race | mountain-b | super | 2 laps | 1st / 2nd / 3rd | any medal in #24 SUPER DEBUT |  |
| 30 | DAM RAMPAGE | Rampage | mountain-b | super | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #29 DAM DASH |  |
| 31 | PASS CUP | Series | mountain-a / mountain-b / mountain-a | super | 2+1+2 laps | 1st / 2nd / 3rd overall | any medal in #29 DAM DASH |  |
| 32 | DAM KNOCKOUT | Elimination | mountain-b | super | 3 laps | 1st / 2nd / 3rd | any medal in #31 PASS CUP |  |
| 33 | DAM MARATHON | Race | mountain-b | super | 3 laps | 1st / 2nd / 3rd | any medal in #30 DAM RAMPAGE |  |
| 34 | CHAMPION RAMPAGE | Rampage | mountain-b | super | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #32 DAM KNOCKOUT |  |
| 35 | FINAL DUEL | Duel | mountain-b | super | 1 lap, 1 rival | win = gold | gold in #31 PASS CUP |  |
| 36 | GRAND CUP | Series | mountain-b / mountain-a / mountain-b | super | 2+2+2 laps | 1st / 2nd / 3rd overall | win #35 FINAL DUEL |  |

Hot lap gold times (seconds): coast-a 81.4, coast-b 81.0, city-b 115.5, mountain-a (Nimbus) 87.3 (silver x 1.10, bronze x 1.22).  They are calibrated on the
dev autopilot's lap in the loaned car (coast-a 83.89 s with 0 crashes, coast-b 83.55 s with 0, city-b 127.13 s with 2 crashes, mountain-a 94.06 s with 1)
times 0.97 with about 4 s per crash taken out, so the autopilot lands on silver and a clean human lap can reach gold.  These are estimates from one
measurement per track, not a tuned difficulty: they need a human with a pad.

### Unlocks
Cars (class): ROOK start; PICO win Head to Head; WASP 15 career wrecks; VESPER (sport) gold in Cape Cup; ARGO win Dock Duel; TALON 25,000 career points;
HALCYON (super) gold in Dock Cup; NIMBUS win Summit Duel.  Classes: sport opens with gold in Cape Cup, super with gold in Dock Cup (their events and cars follow).
Paints: 1 at the start, 2 at 10,000 career points, 3 at 30 career wrecks, 4 at 50,000 career points.  Ranks (name by milestones reached): ROOKIE, DRIVER,
CONTENDER, RIVAL, ACE, WRECKER, HOTSHOT, LEGEND, CHAMPION at 10,000 points / 15 wrecks / 25,000 / 30 wrecks / 50,000 / 60 wrecks / 100,000 / 100 wrecks.
The stat bars in the garage (speed, boost, grip, weight) are presentation ratings; the class decides the real handling.

### Save format (`pg_save("progress")`, one fixed-size record, 316 bytes)
`magic "BRS1"`, `version 1`, `size`, medals per event (40 x u8: 0 none .. 3 gold), best hot lap ms per event, best lap ms per track, career points and
wrecks, longest drift / oncoming metres, seen-masks (cars, milestones, events, classes: they decide what is announced as newly unlocked), selected car and
paint per car, music and rumble switches, hint flags, last region / event, padding, and an FNV-1a checksum of everything before it.  Written only after a
result and when a setting changes.  `pg_load` wants the exact size, so a missing or truncated file and a wrong magic, version, size or checksum all mean a
fresh start (logged), never a crash.  In headless runs the SDK writes nothing unless `$PG_SAVE_DIR` is set.

### Developer switches (T7)
`BR_SCREEN=nopad|title|map|events|regions|car|card|race|pause|finish|results|medal|points|unlock|class|end|standings|fail` shows a screen without a pad (with `BR_EVENT=n`
for the event, `BR_SAVE_PRESET=fresh|mid|all` for progress, `BR_CAR`, `BR_PAINT`); `BR_EVENT=n` alone goes to that event's card; `BR_AUTO=1` plays: every screen
confirms itself after a short dwell and the autopilot drives; `BR_AUTO_EVENTS=a,b,c` plays these events one after the other; `BR_AUTO_ONCE=1` quits when the map is
reached; `BR_ELIM_ME=1` makes the player the one eliminated at the first lap line; `BR_FAIL_PICK=0|1` picks Retry / Quit on the fail page for the auto player.

### Budgets seen (dev machine, `make check`)
smoke (test.touch, 300 ticks, front end to the start of a race): update 0.03 ms, cpu3d 0.12 ms, tris_avg 1107, tris_max 2580.  Menus draw with `SDL_RenderGeometry`
(a few hundred vertices); the three font atlases and the 128 x 20 flame texture are SDL textures made at init (no pg3d atlas use).  Nothing is allocated per frame.

### Not verified
Nothing here was run on the Pi or with a real controller: frame time, the feel of the menus with a stick, rumble, the music and stings in the menus, and the lost-controller
pause (no pad disconnect exists in the touch script; the code path is written and read, not run).  The map outlines per place are stylised, not the real circuits.

## AI: rivals, traffic, autopilot

Files: `ai_road.c` (lanes as the drivers see them), `drive_line.c` (curvature speed profile, racing line, pursuit), `ai_plan.c` (perception and the
candidate planner), `ai_brain.c` (one driver per tick), `ai_race.c` (characters, intents, pack management, modes), `ai.c` (lifecycle, API, rival loop),
`traffic.c` and `traffic_cross.c` (traffic), `auto.c` (the autopilot player model), `ai_stats.c` (the headless measurement batch), `ai_priv.h`.

### Design
* One driver brain (`ai_drive`) is shared by the rivals and the autopilot.  A driver sees objects (traffic, racers, wrecks) with positions and
  speeds in both directions, inside a notice distance that depends on its consistency.  Perception lapses (0.5 to 1 s without re-planning) and
  driving mistakes (late braking into a bend, a swerve) happen at rates set by character and difficulty.
* The planner scores candidate lateral paths (every lane centre it may use, the racing line, the intent offset, the previous goal): predicted
  overlap with each object over 4.6 s (analytic intervals, no tunnelling at 100 m/s closing), progress lost to a leader (braking envelope
  `v = vo + sqrt(2 a (gap - gmin))`), distance from the line, lateral effort, hysteresis, the oncoming half (costly, only for risk takers).
  While a lane change is under way the speed is also limited by whatever is still ahead in the lane the car is leaving (this single rule
  removed most of the old traffic wrecks).
* Lanes are never assumed: `ai_road_at` / `ai_extent` ask `br_track_lanes` and `br_track_wall` per position (any count up to 8, one-way, a divided
  stub).  The one adapter block in `ai_road.c` is the only place that must change when the track engine describes lanes differently.
* Speed comes from the curvature profile per class (`drive_line.c`, rebuilt by `br_line_sync()` whenever another track is loaded: the old tables
  were stale after `br_track_load`, which is fixed), times the character's pace and the pack factor, capped at the class's boosted top speed.
* Racecraft intents: FOLLOW (slipstream, then pull out and PASS with boost), DEFEND, SHOVE (aim inside the other car so that its flank is pushed
  toward a wall or traffic), REVENGE (a grudge, decays in about 20 s), RECOVER (after a scrape or respawn).  Characters differ in pace,
  aggression, risk, consistency, defending, grudge, drift and boost taste.
* Pack management ("rubber band"), pace only: a rival more than 1.2 s ahead of the player eases by up to 30 percent (full at 4.2 s, held under
  0.88 x the player's speed beyond 6.5 s); a rival behind speeds up by up to 15 percent and boosts freely, never beyond the class's boosted top
  speed.  Nothing teleports.  Duel and rampage use their own numbers.  Difficulty 0..1 scales pace, aggression and mistakes
  (`br_ai_set_difficulty`; flow sets it from the event number, so a retry is the same race).
* Modes (`br_ai_set_mode`, set by flow before `br_race_setup`): race, rampage (rivals respawn 45 to 80 m ahead of the player at 0.55 of its
  speed and are held under 0.88 of its speed when more than about 50 m ahead, so there are always some within reach; they attack much more),
  duel (one of the strongest characters), elimination (the last two near the lap line speed up and shove more), series, hot lap (no rivals).
  Rolling start: rivals hold the grid speed for 1 s and their lane for 2.5 s, no aggression for 8 s.

### Takedowns (round two)
The contact rules live in `drive_contact.c`.  The car pushing harder toward the other (a boosting car counts for more) is the aggressor: it
keeps its line (a third of the impulse, little scrub), the other car gets the rest, a yaw kick, a one-off lateral throw of 3.5 m/s on a fresh
sideways shove and a continuing push while the contact lasts.  A car shoved sideways loses its steering for a second (the AI drivers honour
this; the human player only feels the yaw kick).  For 2.5 s after a shove the victim wrecks, credited to the shover, on the slightest wall touch
(1 m/s into the wall, about 1 degree), when it is pinned against a wall while pushed, when it is pushed onto the verge at speed, and on a traffic
hit above 4.5 m/s.  Rear-end bumps and side contacts are no crash; mutual wrecks are head-on only, plus the car that hits a nearly stopped one at
14 m/s or more.  The player's own wall thresholds are unchanged.  The rules are the same for rivals attacking the player and each other.
The attack (SHOVE): approach the target with boost on a clear line beside it (hull width plus half a metre), then steer in to overlap by about
a metre, towards the wall or traffic side (the side is re-chosen while approaching).  The autopilot hunts any rival ahead or alongside; in
rampage it hunts all the time.
* Traffic: lane discipline on the nearest lane centre of its direction (heavy vehicles use the outermost lane), braking envelope behind anything
  in its lane, a 1 s signal (`br_traffic_signal`) and a 2.2 s smooth lane change only into a lane free of racers (220 m) and traffic (35 m),
  late small reactions to a fast car from behind (0.5 to 0.9 s, brake light and at most 0.55 m of swerve), wrecks noticed at 70 m after a
  reaction delay with a limited braking rate, so a wreck that appears close ahead is hit (a pile-up, `br_traffic_pileups`).  A traffic wreck that
  crash.c retires while the player could see it (from 12 m behind to the draw distance ahead) stays parked as an obstacle until it is out of
  view (at most six are kept; the oldest far-ahead one goes first; a jam the player has stood in front of for 30 s is cleared).  Spawns only beyond
  the draw distance and ahead of the front-most racer, and only where a racer could still avoid them (the fairness test, 5.5 s); the first
  batch keeps 160 m from every racer.  Cross traffic is a boundary only (`traffic_cross.c`, no junctions exist).
* Autopilot (`BR_AUTO`, dev only): the same brain with a skill profile, `BR_AUTO_SKILL=0|1|2` or `br_auto_set_skill` (novice, average, expert):
  pace share, notice distance, lapses, mistakes, appetite for takedowns, drift and boost taste.  `BR_AUTO=3|4` are the old risk-taker levels
  (oncoming lane, more shoving).

### Characters (original; names for the HUD through `br_ai_name(car)`)
| name | pace | aggr | risk | cons | defend | grudge | drift | boost | note |
|---|---|---|---|---|---|---|---|---|---|
| MARA VOSS | .95 | .45 | .35 | .95 | .60 | .30 | .60 | .80 | the ace: fast, tidy, hard to pass |
| DEX KOMA | .78 | .95 | .60 | .60 | .50 | .90 | .40 | .50 | the bruiser: leans on everyone |
| JUNO BRAND | .85 | .55 | .95 | .50 | .30 | .40 | .55 | .70 | the daredevil: lives in the oncoming lane |
| OTTO LINDQVIST | .80 | .50 | .25 | .85 | .95 | .50 | .50 | .40 | the wall: sits in the line and does not move |
| SABLE REYES | .85 | .65 | .50 | .70 | .50 | .60 | .50 | .90 | the shadow: tows behind you, then boosts past |
| KIT HALLORAN | .70 | .40 | .40 | .35 | .30 | .20 | .45 | .40 | the rookie: quick on a good day, errors on a bad one |
| BRUNO TEAGUE | .80 | .80 | .50 | .65 | .60 | 1.0 | .40 | .50 | the grudge: never forgets a bump |
| NELL OKAFOR | .88 | .30 | .45 | .90 | .55 | .20 | .90 | .60 | the drifter: sideways through every bend |

### Measuring (dev only)
`BR_AUTO=1 BR_AISTATS=1 build/.../boost-rivals --headless --frames 1` plays a batch from `br_auto_init` and prints the `AIT` tables.  Variables:
`BR_AIS_TRACKS=0,1`, `BR_AIS_CLASSES=tour|0,1,2`, `BR_AIS_MODES=race,rampage,duel,elim`, `BR_AIS_SKILLS=0,1,2`, `BR_AIS_SEEDS=n`, `BR_AIS_LAPS`,
`BR_AIS_FULL=1` (the full tick with camera, fx, audio, hud: use it under the sanitizers), `BR_AIS_ROWS=1` (a line per race and the faults),
`BR_AIS_WRECKS=1` (every wreck with the brain state), `BR_AIS_TRACE=n` (the last 2.5 s before n rival traffic wrecks), `BR_AIS_SHOVES=1`,
`BR_AIS_MAXMIN`, `BR_AIS_DIFF`.  `BR_AI_PACE` adds to every rival's pace share.  A lean headless tick costs about 35 us, so a 5 minute race runs in
half a second.  The rivals' think costs about 5 us per tick and the traffic movement about 4 us per tick on the dev machine (5 rivals, full traffic).

Measured after round two (dev machine, 8 seeds, every track with the tour's class, means; autopilot novice / average / expert; takedowns are the
player's):

| mode | place | player wins % | spread (s) | takedowns | taken down by rivals | player crashes | rival-rival wrecks |
|---|---|---|---|---|---|---|---|
| race | 3.9 / 2.2 / 1.7 | 7 / 40 / 61 | 12.8 / 15.5 / 18.0 | 1.6 / 1.4 / 1.5 | 1.0 / 0.9 / 0.8 | 2.6 / 2.2 / 2.4 | 3.5 / 2.9 / 2.7 |
| rampage (3:00) | 4.0 / 3.1 / 2.8 | 12 / 19 / 25 | n/a | 1.6 / 1.8 / 2.1 | 0.7 / 0.8 / 1.0 | 2.2 / 2.7 / 2.9 | 3.7 / 3.5 / 2.9 |
| elimination | 1.8 / 1.6 / 1.4 | 7 / 50 / 68 | 6.3 / 11.9 / 16.1 | 1.6 / 1.5 / 1.6 | 1.1 / 1.0 / 0.9 | 2.8 / 2.8 / 2.7 | 3.2 / 2.9 / 2.6 |
| duel | 1.8 / 1.2 / 1.2 | 24 / 81 / 83 | n/a | 0.1 / 0.05 / 0.05 | 0.1 / 0.05 / 0.05 | 0.15 / 0.2 / 0.2 | n/a |

Takedown type mix (average autopilot, race and rampage): about 17 percent into a wall, 40 percent into traffic, 43 percent other (a rival that
crashes under pressure, a rival into another wreck); mutual wrecks under 1 percent.  Duel finish gap 3.7 / 4.8 / 6.3 s.  Faults per race:
stuck 0.03 to 0.11, wrong way 0.01, unfair spawn 0, traffic wrecks retired in view 0.  The rivals' think costs about 4 us per tick and the
traffic about 4 us per tick (dev machine).

### Takedowns (round three): out of control
A hard shove (side contact, lateral closing above 1.5 m/s, or the shover boosting, or contact held for 12 ticks, by the player or by a rival
in SHOVE or REVENGE intent) puts the victim out of control (`go_ooc` in `drive_contact.c`): no steering authority, a yaw kick, and a lateral
velocity aimed at the real distance to the nearest wall or traffic on that side (reach in 0.65 to 0.95 s, capped at 10 m/s, 6 m/s for a human
victim).  Length 1.65 s for a rival, scaled down by difficulty and up by its consistency; 0.9 s for the human player (who keeps partial steering),
1.3 s for the autopilot.  While out of control any wall, traffic, racer or wreck contact, leaving the asphalt above 12 m/s, or sliding above
35 m/s at a slip beyond 0.55 rad wrecks the car, credited to the shover (2.5 s window and the point types unchanged).  A rear shunt (closing
above 5 m/s, victim above 15 m/s) adds an off-centre yaw and the same state; the attacker keeps its speed.  A pin against a wall for 0.45 s
wrecks the pinned car.  A car that just made a wreck is not wrecked by its own debris.  The copied speed of a wrecked car is clamped in
`crash.c` `wreck_sync`, so nothing is ever above the class cap.
The attacker: alongside on the side away from the hazard, speed matched, then steered in; the autopilot holds the intent 5.5 to 7.5 s, a rival
3.6 to 5 s.  Pack: rivals well behind boost freely, a straggler (more than 4 s behind, 2.5 s in rampage) rejoins ghosted 1 to 2.3 s behind the
player, wrecked rivals respawn behind (ahead and out of sight in rampage, 45 to 80 m), parked traffic wrecks are cleared near a stuck racer.

Measured (six legacy tracks, 8 seeds, skills 0/1/2 = novice/average/expert), takedowns per event, wall share about 50 percent, mutual wrecks about 0:
* race 4.5 / 5.6 / 4.5, rampage 4.5 / 6.9 / 7.2, elimination 4.8 / 6.3 / 5.3, duel 0.4.
* funnel per event (average skill, race / rampage / elim): attempts 42 / 40 / 49, alongside 33 / 19 / 28, hard shoves 4.3 / 3.4 / 4.4, rear shunts
  8.3 / 8.9 / 10.0, out-of-control states 12.6 / 12.4 / 14.4, wrecks from them 10.4 / 10.2 / 11.6, pins 0.8 / 0.4 / 0.9 (pin wrecks about 0),
  spin-outs 3.4 / 3.7 / 3.6.  Round two for comparison: 1.4 to 2 takedowns, about one shove in eight ending in a wreck.
* player taken down by rivals: race 3.0 (novice 5.0), rampage 1.5, elimination 3.8.  stuck 0, overcap 0, wrong-way a few per hundred races.

### Not met
* Expert autopilot takedowns are 4.5 in a race (target 8 to 14) and 7.2 in a rampage (10 to 16); the average rampage is 6.9 (target 7 to 12).
  The funnel shows where: only 40 to 60 percent of attack attempts reach contact (the attacker needs 1 to 2 s alongside and rivals brake or
  change line), while 80 percent of the out-of-control states end in a wreck.  The expert also drives faster, so fewer rivals are within reach.
* The pack: rivals within 30 m of the player for 27 percent of a race (target 60) and 22 percent of a rampage; within 40 m 14 percent (target 80
  percent for 3 rivals).  The autopilot crashes and drives at 25 to 45 m/s, scattering the field; rampage uses 5 rivals (`flow_data.c`), 7 would be needed.
* Pin wrecks stay near zero: a pin needs a car held against a wall for 0.45 s, and a hard shove already wrecks it earlier.
* The rival wins a duel about 25 percent against the average autopilot (target 30 to 45) and 12 percent against the expert.
* Field spread at the finish was not re-measured and is probably above 8 s.
Nothing was run on the Pi or with a real controller: frame time, feel and audio are unverified there.

## Effects polish

- Speed (`fx_blur.c`): a true radial edge blur by feedback, no line particles. The finished scene is copied into a 480x270 texture, the previous blurred result is blended in magnified about the focus (so smears accumulate over frames), and the result is drawn back over the canvas as one ring whose alpha ramps from 0 at the sharp centre to the frame edge. Strength: none below 120 km/h, about half at the no-boost top speed, full on boost; none in menus. Boost warms the ring colour. It runs inside `br_fx_render` in `BR_PH_OVERLAY`, before `hud` in the module order of `main.c`, so the HUD stays sharp (and the crash overlay is drawn last). Blended fill, worst case: copy 0.25 + feedback 0.25 + ring 0.58..0.80 of a screen = about 1.3 full-screen equivalents.
- Boost (`br_fx_flames`): afterburner flames at the real exhaust tips (`exh_x`, last section), white-hot core, orange falloff, length follows the boost, a soft warm bloom on the road behind; only the shape wobbles (below 3 Hz), never the brightness.
- Lights (`cars.c`): glow size follows the painted lamp (`lamp_w`, `lamp_h`), tail glows only when seen from behind, head glows only from the front (never through the body), brake lights brighter; the halo grows with distance so rivals read from far; night head lamp pools on the road.
- Grounding: three-layer contact shadows following the road normal and the car footprint (from `br_cars_dims`), plus wheel spots; wrecks keep one. `BR_SHOWROOM=...` now draws these shadows too, to check every model.
- Road: thick lit drift smoke from many sprites that lingers, skid marks (12 s), verge dust and gravel, kerb puffs, wall-scrape sparks as bouncing streaks.
- Crashes: layered dust and smoke (`br_fx_wreck_cloud`), glass glints, scrape decals and stains (`fx_crash.c`). Puffs fade by their apparent size so a cloud never walls off the wreck. Close A now follows the wreck (lag compensated) and the wide shot sits 12.5 m back.
- Crash overlay (`crash_ui.c`): letterbox, slide-in banner, description line, popup and a warning icon on gradient panels.
- Safety: no full-screen flashes (impact flash is small and 0.15 s), nothing large flickers above 3 Hz. All pools are fixed size.
- Dev: BR_FX_BLUR=0..1, BR_FX_DEMO=smoke|scrape|land|impact, BR_RIVALS=0 BR_TRAFFIC=0 for clean demo frames.
- Not tested on the real Pi; frame time is unverified on the device.

## Engine adoption

The racing code now runs on every road the track engine can express (strands, 2 to 6 lanes, divided carriageways, forks, junctions, over/under
crossings, open point-to-point routes, reverse direction, sub-loops, 16 km).  Nothing here was run on the Pi or with a real controller.

* **Geometry** (`drive_geo.c`): `geo_rel` (where another car is in my frame, and whether it is on my level), `geo_advance`, `geo_total_delta`
  (`br_track_pdelta`), `geo_race_s` (a cross street or a closed ramp maps to the road the race uses), `geo_reseat_spine`.  Progress, gaps, laps,
  wrong-way, lookahead and respawn all go through it.
* **Cross-sections** (`car.c`, `crash_body.c`, `drive_contact.c`): walls per side from `br_track_xs`; barrier medians are never crossed, kerb medians
  give a bump; an open edge (cliff, water) is a wreck; oncoming from `br_track_oncoming`.
* **Open (link) routes**: laps = 1, the finish is crossed by position (not by the odometer, which loses metres in wrecks); after the finish the
  autopilot runs out and stops before the end.  Rolling grid on any profile.  HUD (`hud_route.c`): distance to go, percent, progress bar with the
  rivals, cues "HALF WAY", "1 KM TO GO", "500 M TO GO", "250 M TO GO".  Best time per (layout, route, direction) in the save record `routes`.
  Modes: race, duel and series legs are allowed; rampage, elimination and hot lap are not (they need laps) and fall back to the closed route.
* **Starting an event on a route**: `br_flow_set_event_route(ev, route, reverse)` (override per event; route < 0 = default, reverse 0/1),
  `br_flow_load_for_event(ev, layout, mode)` (safe fallbacks), `br_flow_mode_allowed(mode, open)`.  Dev: `BR_TRACKFORCE=n BR_ROUTE=r BR_REVERSE=1`.
  The event table (`flow_data.c`) is untouched: whoever extends it calls `br_flow_set_event_route` for the events that should use a route.
* **AI** (`ai_*.c`, `drive_line.c`, `ai_fork.c`): real lane list, medians, tapers (merge early), parked cars, per-strand speed tables with banking and
  crest limits, forks (`br_ai_set_fork_policy`: -1 by character, 0 never, 1 always; branches closed to racing are never taken), cross-street
  recovery.  `br_track_route_prefer` is never used (one global flag; it would corrupt every other car's queries).
* **Traffic** (`traffic.c`, `traffic_cross.c`): per lane-direction lists, bus/works/tram lanes, parked vehicles from `br_track_parking`, branches
  open to traffic, cross traffic in signal-tied bursts (2 to 4 vehicles) released only when every racer can see and avoid them (`release_ok`),
  wreckable, never unavoidable.  Counters: `br_traffic_cross_stats` (spawned, unfair, racer_hits, passed).
* **Respawn / crash**: strand-aware, never on a gore, a cross street or a closed ramp, never past the finish.  Loops keep the old odometer rule
  (a wreck costs the metres it cost before); open routes derive the odometer from the position.
* **Camera**: the eye stays above the road and below a roof/deck (`br_track_overhead`).  **Minimap** (`hud_route.c`): spine and branches, finish
  and start of an open route, rivals, player; hidden in crash shots; clear of the top corners.
* **Harness** (dev): `BR_AIS_TRACKS=6,7,8` (and legacy), `BR_AIS_ROUTES=0,1,2`, `BR_AIS_REVERSE=0,1`, `BR_AIS_FORK=0,1`, `BR_AIS_DBG=1`.  Columns:
  finish%, stuck, wrong, fell, wronglvl, medx (median crossings), player crashes by cause, takedowns, unfair, jfair (junction fairness: a cross
  vehicle in the conflict zone with a racer under 2.2 s away), xspawn, xhit, forks taken, overcap.

Measured (dev machine, class 1, skills 0/1/2, 8 seeds, every route x forward/reverse x fork taken/not, layouts 6, 7, 8; 72 rows): finish 99.8 %
(min 93.75), stuck 0.007 per race (max 0.12), wrong way 0.008, fell through 0, wrong-level contacts 0, median crossings 0, unfair spawns 0,
overcap 0, jfair 0.056 per race (max 0.75), cross vehicles hit 0.03 per race.  Legacy six tracks against the pre-adoption build (same 8 seeds):
spread 12.72 to 12.69 s, takedowns 4.90 to 4.69, rival-rival wrecks 5.06 to 5.26, player crashes 5.82 to 5.83, race time +0.9 % (per-row noise
is several percent), stuck/wrong/unfair unchanged.  CPU: update 0.17 ms per tick on average (5 rivals, full traffic, cross traffic, layout 6),
rivals 11 us and traffic 9 us per tick in the batch; no allocation per frame.

Weak: junction fairness is not exactly 0 (a racer faster than the pessimistic arrival estimate); a few races end one racer short of the 12 minute
limit (finish 93.75 %); the camera clearance is a simple clamp, not a collision test.
## World pipeline

Locations are modules. One file `src/loc_<name>.c` holds everything a location needs and exports one `const WLoc LOC_<name>`
(contract in `src/loc.h`). `src/world_loc.c` lists all 15 planned locations by extern descriptor, so a builder never edits a shared file.

### Index space and registry

| Layout index | What |
|---|---|
| 0..5 | the six legacy tracks (`BR_NTRACKS` in flow.h, untouched) |
| 6..8 | engine test location (dev), synthetic long loop, chained link test |
| 9 | the kit showroom (`LOC_kitshow`, `loc_kitshow.c`): every prop of the kit once, 40 m apart, in the order `BR_KITCOST=1` prints (dev only) |
| 10..24 | the 15 locations in registry order (`BR_LOC_FIRST`, `BR_LOC_N`) |
| 25..34 | link routes between neighbouring locations (`BR_LINK_FIRST`, `BR_LINK_N`); link 2 (layout 27, `BR_TRACKFORCE=27`) is Marina Mile into a stretch of the legacy coast track, see "Link routes" |

Registry order: Sunward Coast (Gull Head, Terracotta Hills, Marina Mile, Quarry Run, Old Canal Town), Iron Basin (Skyline Loop,
Stack Interchange, Refinery Mile, Airfield Run, Silo Plains), Frost and Wild (Glacier Pass, Fjord Shelf, Redrock Canyon, Rainforest
Spur, Cinder Rim). A location that is not built (`built = 0`) loads a legacy layout of its region, so the menu never breaks.
Flow and HUD read `br_loc_count/id/name/region/built/layout/landmark/lap_estimate/length/map` and
`br_loc_link_count/link_layout/link_ends` (block "World pipeline additions" in `br.h`); `br_track_loc(layout)` gives the location of a layout.

### Authoring a location

1. Delete `src/loc_stub_<name>.c` (a weak stub). Create `src/loc_<name>.c` with `const WLoc LOC_<name> = {...}` (copy `loc_marina_mile.c`).
2. Path: a turtle list `T_STRAIGHT(len)`, `T_ARC(radius, deg)` (deg > 0 turns right), `T_END`. The engine spreads the closure error, but
   close the loop yourself first: any 2-parameter solver works (adjust the free straight lengths until position and heading return).
3. Fill the engine tables: elevation knots `kn`, features `ft` (BRIDGE, VIADUCT, TUNNEL, JUMP, HAIRPIN, UNDERPASS, WIDE), side types `sd`,
   cross-section profiles `prof` with sections `ps` (at least 4 profiles), forks `br`, junctions `jn` (flat, unbanked), crossings `xg`,
   overheads `ov`, kit sections `kit`, routes (`ROUTE_RANGE_LOOP` for a short loop, closed by a Hermite connector).
   Kit sections set the sides themselves and override `sd`: only use entries whose sides match what you want.
4. Theme (`WTheme`: sky, fog, sun/moon, grade, lamps, tunnel pitch/amp/wall colour, wet, weather, haze) and palette (`WPal`: wall, roof, trim, glass,
   lit windows, neon, awnings, paints, leaves, bark, rock, sand, water, `lit_frac`, `dusk`). The palette repaints the six shared kit sheets.
5. Placement rules, one line each: `RULE(s0, s1, prop, side, spacing, setback, jit_s, jit_o, skip, p0, p1, var, flags)`. `s` is metres on the spine
   in the forward frame (the reverse route is mapped for you). `setback` is metres beyond the barrier. `p0..p1` is the size parameter
   (floors for buildings, height for lamps, scale for nature). Flags: `RF_DECK`, `RF_INTUNNEL`, `RF_ANYSIDE`, `RF_FLIP`, `RF_ROAD`, `RF_WATER`.
   The first lamp rule picks the lamp style and height only; the theme's lamp table places the poles.
6. Landmark: `WLandmark{prop, s, off, scale, yaw_deg, p0, p1, var}`, built big once and drawn with the backdrop.
7. `link_out` / `link_in`: the spine ranges used when the location is the start or the end of a link route (`s1 = 0`: unavailable).
8. Fill `traffic_per_10s`, `lap_estimate` (seconds), `landmark_name`, optional `map` polyline (default: from the path every 25 m).
9. Verify with the dev tools below. Edit only your own `loc_*.c`; the shared kit (`world_kit*.c`, `world_ltex.c`) is a request to the pipeline owner.

### Kit catalogue (triangles per instance, LOD0 / LOD1 / LOD2, measured with `BR_KITCOST=1`)

Placements are stored sorted by s (24 bytes each, max 30,000) and emitted per 24 m segment by binary search. The LOD of a segment
follows its distance (LOD0 under 42 m, LOD1 under 110 m, LOD2 beyond); tiny props are dropped at distance (radius < 1.8 m at LOD1,
< 3.2 m at LOD2). Cost is per instance, so the triangle budget is spent by spacing: a prop that costs 150 is a rule spaced 80 m or more.

| Group | Props (`KP_*`) | Tris LOD0 / 1 / 2 |
|---|---|---|
| Street buildings | terrace 124/86/36 (pitched roof, balconies, plinth, cornice, recessed lit windows, roof clutter), shoprow 120/118/44 (awnings, fascia signs, blade neon), tower 166/142/84, hotel 214/180/114, house 58/56/28, villa 92/40/36 | each building has non-uniform window states, set-back fronts and a roof shape |
| Industry | warehouse 176/176/114, containers 60/60/24, reefers 92/12/6, crane 114/108/108, silo 150/150/102, piperack 122/42/42, tank 242/48/48, column 158/36/36, flare, hangar, chimney, pylon, watertower, lighttower 32/18/18, railtrack 54/14/14, ship 190/127/127 | |
| Leisure and farm | umbrellas 120/32/32, ferris 290/110/110, grandstand, petrol, chalet, barn, grainelev, turbine, farmfence, field | |
| Street furniture | lamp-cobra 18, lamp-double 24, lamp-globe 36, trafficlight 30, busstop 22, tramstop 60, bollards 48/24/24, bench, bin, kiosk, hoarding, cones, fence (two rails, posts) 46/34/28, hedge, planter, flags, catenary | |
| Vehicles | parked 20 (five low-poly body shapes in six paints with cabin glass, wheels on the road, parallel to the kerb, only in parking lanes; the traffic system parks its own cars there as well) | |
| Nature | palm, pine, broad, cypress, birch, jungle, dead, cactus (crossed alpha cards, 8 each, 4 at LOD2), bush, rock 33/12/12, rockface, scree 108/60/24, canyonwall, snowbank, icewall, reeds, waterfall (animated), lava | |
| Water | boat 24/24/8, pier 152/134/38, buoy 18, ship (`RF_WATER`) | |
| Structures | parkdeck 390/198/198, toll, damwall, susptower, interchange, archrib, railbridge, gallery, aircraft, runwaylights, windsock, mast, ctower, canopy, train | |
| Tunnel portals | portal_rock 112, portal_conc 90, portal_brick 114 (`RF_ROAD`, placed on the road centre before the mouth) | |

Nothing is left on the "not built" list. The showroom (`BR_TRACKFORCE=9`) shows every prop; `BR_START=<115 + 40 i - 24>` frames prop i.

### Link routes

`trk_compose` (track_data.c) builds a link route from ranges of two or more definitions: path, knots, features, side sections, profile
sections and kit sections of each leg are carried over, heights are shifted so the road is continuous, and the second leg starts with
the heading the first one ends with. A leg may be a legacy control-polygon track: `trk_cp_to_path` cuts its range into 20 m arcs.
The default sides and the profile in force at the start of each leg are set at the join, so a legacy leg does not inherit the
roadside of the first. Branches, junctions and crossings of the source are not carried over (they stay in the location's own loop).

Both legs keep their look. The first leg's kit stands only on its own range (`w_kit_load_leg`, `w_kit_active_at(s)`; engine roadside
props, tree walls and ground take over elsewhere), and the theme blends across 340 m around the join: light, fog, sky dome (the
vertex colours are recoloured in place), sun, haze, weather and the baked brightness of the vertices (`w_theme_link`, `w_theme_follow`,
`w_theme_now` for render-time reads). The join works in both directions. `link_out` / `link_in` choose the ranges; a neighbour that is not
built yet stands in with a stretch of the legacy coast track (`world_loc.c`, `w_link_def`). Verified: Marina Mile into coast-a,
`BR_TRACKFORCE=27`, 3,120 m, 0 track errors, an autopilot run start to finish with no wall contact, forward and reverse.

### Budgets seen (dev machine)

Six real layouts: `tris_max` 3.3k to 4.3k, `cpu3d` about 0.4 ms (coast-a unchanged against the old engine: 3.6k, 0.45 ms). Synthetic
16 km loop (`BR_TRACKFORCE=7`): `tris_max` 3.9k to 4.1k, `cpu3d` 0.36 ms, resident 55 MB (52 MB on a 6 km layout, 57 MB for
32 km). Engine test track: `tris_max` 6.5k at the worst spot (the figure eight lets the camera see three stretches of road
at once plus a truss and a boulevard; a real layout has no reason to be that dense), 5.7k to 6.3k on its routes.
Autopilot laps (2 laps, both directions, every layout, the test track, its routes and a chained link route) pass under
ASan/UBSan with no non-finite state, no fall through the ground and no car on a wrong branch. Reverse of coast-b has one
wall contact in the autopilot's first lap (the autopilot was tuned for the forward direction).

### Not verified

Nothing was run on the Pi or the touch frame; every figure above is a dev machine figure. Frame time on the device is unknown.
A reversed fork is a left exit: the stock autopilot keeps its spine lane offset when asked to take it and drives on the verge
(`BR_TAKEFORK=1 BR_REVERSE=1`); consumers must re-snap with `br_track_snap_lane` after `br_track_route_prefer`.

## Flow, menus, HUD and save (T7)

Files: `flow.c` (state machine, event modes, per-tick rules), `flow_data.c` (the 36 events, cars, milestones, progress rules, medal targets), `flow.h`
(internal header), `menu_title.c` (no-controller picture, title with the live attract flyby), `menu_map.c`, `menu_car.c`, `menu_card.c`, `menu_results.c`,
`menu_pause.c`, `menu_nav.c` (controller input for menus), `hud.c` (race HUD), `hud_gfx.[ch]` (own italic display font painted at init from stroke glyphs,
slanted panels, medals, pins, controller button icons, the animated flame bar), `save.c`.  `br.h` has a "T7 additions" block at its very end.

### Screens
NOPAD (drawn controller with a link symbol, "CONNECT A CONTROLLER"; the game starts when a pad connects; a pad lost in a race pauses it and shows the same
picture) -> TITLE (logo over the coast track on autopilot, four camera shots, SFX bus muted, press Start / A) -> MAP (painted three-region map with six
place pins, the events of the selected place with medals and padlocks; a locked event says what opens it; Y opens the garage) -> CAR (3D turntable with the
real meshes, locked cars as dark silhouettes with the unlock condition, four paints, stat bars) -> CARD (event, place, laps, class, goal, medal targets, one
mechanic tip; A starts, or it starts by itself after 4.6 s) -> RACE (rolling start, the player 4th of 6 at the track's start speed, READY / GO cue, no
countdown) -> finish camera (the car drives itself while the camera pulls round it, 3.4 s, A skips) -> RESULTS (pages: finish with placing and medal; points
counting up with the wreck tally and records; series standings; one page per unlocked car on the turntable; class unlock; other unlocks; career totals with
the next thresholds; end menu Continue / Retry). Holding A for 0.9 s jumps to the end menu. An elimination shows the fail page (Retry / Quit to map).
Pause (Start): Resume, Restart, Music on/off, Rumble on/off, Quit to map; the game clock stops completely (checked: race clock and car state identical
after 300 paused ticks). Music and rumble settings are saved the moment they change.

Controls are unchanged (RT gas, LT brake, A boost, X look back, left stick / d-pad steer, B / RB handbrake, Start pause); in menus left stick / d-pad
move (repeat 0.42 s then 0.11 s), A selects, B backs out, Y / X opens the garage on the map. Rumble on impacts is on by default; when it is off the flow
cancels the rumble the crash module started in the same tick.

### The tour (36 events)
Medal rules: Race / Elimination / Series: 1st gold, 2nd silver, 3rd bronze (Series by points over three races, 6 4 3 2 1 0 per race, ties by the last
race); Duel: a win is gold; Rampage: wrecks in 3:00 (5 / 10 / 17 in every class); Hot Lap: lap time against three targets
(gold, silver = gold x 1.10, bronze = gold x 1.22) in a loaned super car with unlimited boost after the first 4 s.  Elimination: the last car is out at every
lap line from lap 2 on, 3 laps; a player in last place at a lap line is out (fail page, Retry).  Events unlock through medals (`Opens when`).

| # | Event | Mode | Track | Class | Length | Medal targets | Opens when | Reward |
|---|---|---|---|---|---|---|---|---|
| 1 | OPENING RUN | Race | coast-a | compact | 2 laps | 1st / 2nd / 3rd | open from the start |  |
| 2 | WRECK WARM-UP | Rampage | coast-a | compact | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #1 OPENING RUN |  |
| 3 | HEAD TO HEAD | Duel | coast-a | compact | 1 lap, 1 rival | win = gold | any medal in #1 OPENING RUN | car PICO |
| 4 | CAPE CUP | Series | coast-a / coast-b / coast-a | compact | 2+1+2 laps | 1st / 2nd / 3rd overall | any medal in #2 WRECK WARM-UP | class sport |
| 5 | KNOCKOUT | Elimination | coast-a | compact | 3 laps | 1st / 2nd / 3rd | win #3 HEAD TO HEAD |  |
| 6 | ROCKET LOAN | Hot Lap | coast-a | loan Halcyon | 1 lap | lap time, see below | win #3 HEAD TO HEAD |  |
| 7 | PIER DASH | Race | coast-b | compact | 2 laps | 1st / 2nd / 3rd | any medal in #2 WRECK WARM-UP |  |
| 8 | SALT RAMPAGE | Rampage | coast-b | compact | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #7 PIER DASH |  |
| 9 | LONG PIER | Race | coast-b | compact | 3 laps | 1st / 2nd / 3rd | any medal in #8 SALT RAMPAGE |  |
| 10 | PIER KNOCKOUT | Elimination | coast-b | compact | 3 laps | 1st / 2nd / 3rd | any medal in #4 CAPE CUP |  |
| 11 | SPORT DEBUT | Race | coast-b | sport | 2 laps | 1st / 2nd / 3rd | gold in #4 CAPE CUP |  |
| 12 | ROCKET LOAN II | Hot Lap | coast-b | loan Halcyon | 1 lap | lap time, see below | any medal in #5 KNOCKOUT |  |
| 13 | NEON OPENER | Race | city-a | compact | 2 laps | 1st / 2nd / 3rd | any medal in #4 CAPE CUP |  |
| 14 | NIGHT RAMPAGE | Rampage | city-a | compact | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #13 NEON OPENER |  |
| 15 | NEON SPORT | Race | city-a | sport | 2 laps | 1st / 2nd / 3rd | gold in #4 CAPE CUP |  |
| 16 | NEON WRECKFEST | Rampage | city-a | sport | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #15 NEON SPORT |  |
| 17 | NEON KNOCKOUT | Elimination | city-a | sport | 3 laps | 1st / 2nd / 3rd | any medal in #16 NEON WRECKFEST |  |
| 18 | DOCK DUEL | Duel | city-b | sport | 1 lap, 1 rival | win = gold | any medal in #15 NEON SPORT | car ARGO |
| 19 | DOCK CUP | Series | city-a / city-b / city-a | sport | 2+1+2 laps | 1st / 2nd / 3rd overall | any medal in #17 NEON KNOCKOUT | class super |
| 20 | CHROME RUN | Race | city-b | sport | 2 laps | 1st / 2nd / 3rd | win #18 DOCK DUEL |  |
| 21 | CHROME RAMPAGE | Rampage | city-b | sport | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #20 CHROME RUN |  |
| 22 | ROCKET LOAN III | Hot Lap | city-b | loan Halcyon | 1 lap | lap time, see below | win #18 DOCK DUEL |  |
| 23 | RIDGE RUN | Race | mountain-a | sport | 2 laps | 1st / 2nd / 3rd | any medal in #19 DOCK CUP |  |
| 24 | SUPER DEBUT | Race | mountain-a | super | 2 laps | 1st / 2nd / 3rd | gold in #19 DOCK CUP |  |
| 25 | RIDGE RAMPAGE | Rampage | mountain-a | super | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #24 SUPER DEBUT |  |
| 26 | RIDGE KNOCKOUT | Elimination | mountain-a | super | 3 laps | 1st / 2nd / 3rd | any medal in #25 RIDGE RAMPAGE |  |
| 27 | SUMMIT DUEL | Duel | mountain-a | super | 1 lap, 1 rival | win = gold | any medal in #24 SUPER DEBUT | car NIMBUS |
| 28 | ROCKET LOAN IV | Hot Lap | mountain-a | loan Nimbus | 1 lap | lap time, see below | win #27 SUMMIT DUEL |  |
| 29 | DAM DASH | Race | mountain-b | super | 2 laps | 1st / 2nd / 3rd | any medal in #24 SUPER DEBUT |  |
| 30 | DAM RAMPAGE | Rampage | mountain-b | super | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #29 DAM DASH |  |
| 31 | PASS CUP | Series | mountain-a / mountain-b / mountain-a | super | 2+1+2 laps | 1st / 2nd / 3rd overall | any medal in #29 DAM DASH |  |
| 32 | DAM KNOCKOUT | Elimination | mountain-b | super | 3 laps | 1st / 2nd / 3rd | any medal in #31 PASS CUP |  |
| 33 | DAM MARATHON | Race | mountain-b | super | 3 laps | 1st / 2nd / 3rd | any medal in #30 DAM RAMPAGE |  |
| 34 | CHAMPION RAMPAGE | Rampage | mountain-b | super | 3:00 | 5 / 10 / 17 wrecks (bronze / silver / gold) | any medal in #32 DAM KNOCKOUT |  |
| 35 | FINAL DUEL | Duel | mountain-b | super | 1 lap, 1 rival | win = gold | gold in #31 PASS CUP |  |
| 36 | GRAND CUP | Series | mountain-b / mountain-a / mountain-b | super | 2+2+2 laps | 1st / 2nd / 3rd overall | win #35 FINAL DUEL |  |

Hot lap gold times (seconds): coast-a 81.4, coast-b 81.0, city-b 115.5, mountain-a (Nimbus) 87.3 (silver x 1.10, bronze x 1.22).  They are calibrated on the
dev autopilot's lap in the loaned car (coast-a 83.89 s with 0 crashes, coast-b 83.55 s with 0, city-b 127.13 s with 2 crashes, mountain-a 94.06 s with 1)
times 0.97 with about 4 s per crash taken out, so the autopilot lands on silver and a clean human lap can reach gold.  These are estimates from one
measurement per track, not a tuned difficulty: they need a human with a pad.

### Unlocks
Cars (class): ROOK start; PICO win Head to Head; WASP 15 career wrecks; VESPER (sport) gold in Cape Cup; ARGO win Dock Duel; TALON 25,000 career points;
HALCYON (super) gold in Dock Cup; NIMBUS win Summit Duel.  Classes: sport opens with gold in Cape Cup, super with gold in Dock Cup (their events and cars follow).
Paints: 1 at the start, 2 at 10,000 career points, 3 at 30 career wrecks, 4 at 50,000 career points.  Ranks (name by milestones reached): ROOKIE, DRIVER,
CONTENDER, RIVAL, ACE, WRECKER, HOTSHOT, LEGEND, CHAMPION at 10,000 points / 15 wrecks / 25,000 / 30 wrecks / 50,000 / 60 wrecks / 100,000 / 100 wrecks.
The stat bars in the garage (speed, boost, grip, weight) are presentation ratings; the class decides the real handling.

### Save format (`pg_save("progress")`, one fixed-size record, 316 bytes)
`magic "BRS1"`, `version 1`, `size`, medals per event (40 x u8: 0 none .. 3 gold), best hot lap ms per event, best lap ms per track, career points and
wrecks, longest drift / oncoming metres, seen-masks (cars, milestones, events, classes: they decide what is announced as newly unlocked), selected car and
paint per car, music and rumble switches, hint flags, last region / event, padding, and an FNV-1a checksum of everything before it.  Written only after a
result and when a setting changes.  `pg_load` wants the exact size, so a missing or truncated file and a wrong magic, version, size or checksum all mean a
fresh start (logged), never a crash.  In headless runs the SDK writes nothing unless `$PG_SAVE_DIR` is set.

### Developer switches (T7)
`BR_SCREEN=nopad|title|map|events|regions|car|card|race|pause|finish|results|medal|points|unlock|class|end|standings|fail` shows a screen without a pad (with `BR_EVENT=n`
for the event, `BR_SAVE_PRESET=fresh|mid|all` for progress, `BR_CAR`, `BR_PAINT`); `BR_EVENT=n` alone goes to that event's card; `BR_AUTO=1` plays: every screen
confirms itself after a short dwell and the autopilot drives; `BR_AUTO_EVENTS=a,b,c` plays these events one after the other; `BR_AUTO_ONCE=1` quits when the map is
reached; `BR_ELIM_ME=1` makes the player the one eliminated at the first lap line; `BR_FAIL_PICK=0|1` picks Retry / Quit on the fail page for the auto player.

### Budgets seen (dev machine, `make check`)
smoke (test.touch, 300 ticks, front end to the start of a race): update 0.03 ms, cpu3d 0.12 ms, tris_avg 1107, tris_max 2580.  Menus draw with `SDL_RenderGeometry`
(a few hundred vertices); the three font atlases and the 128 x 20 flame texture are SDL textures made at init (no pg3d atlas use).  Nothing is allocated per frame.

### Not verified
Nothing here was run on the Pi or with a real controller: frame time, the feel of the menus with a stick, rumble, the music and stings in the menus, and the lost-controller
pause (no pad disconnect exists in the touch script; the code path is written and read, not run).  The map outlines per place are stylised, not the real circuits.

## AI: rivals, traffic, autopilot

Files: `ai_road.c` (lanes as the drivers see them), `drive_line.c` (curvature speed profile, racing line, pursuit), `ai_plan.c` (perception and the
candidate planner), `ai_brain.c` (one driver per tick), `ai_race.c` (characters, intents, pack management, modes), `ai.c` (lifecycle, API, rival loop),
`traffic.c` and `traffic_cross.c` (traffic), `auto.c` (the autopilot player model), `ai_stats.c` (the headless measurement batch), `ai_priv.h`.

### Design
* One driver brain (`ai_drive`) is shared by the rivals and the autopilot.  A driver sees objects (traffic, racers, wrecks) with positions and
  speeds in both directions, inside a notice distance that depends on its consistency.  Perception lapses (0.5 to 1 s without re-planning) and
  driving mistakes (late braking into a bend, a swerve) happen at rates set by character and difficulty.
* The planner scores candidate lateral paths (every lane centre it may use, the racing line, the intent offset, the previous goal): predicted
  overlap with each object over 4.6 s (analytic intervals, no tunnelling at 100 m/s closing), progress lost to a leader (braking envelope
  `v = vo + sqrt(2 a (gap - gmin))`), distance from the line, lateral effort, hysteresis, the oncoming half (costly, only for risk takers).
  While a lane change is under way the speed is also limited by whatever is still ahead in the lane the car is leaving (this single rule
  removed most of the old traffic wrecks).
* Lanes are never assumed: `ai_road_at` / `ai_extent` ask `br_track_lanes` and `br_track_wall` per position (any count up to 8, one-way, a divided
  stub).  The one adapter block in `ai_road.c` is the only place that must change when the track engine describes lanes differently.
* Speed comes from the curvature profile per class (`drive_line.c`, rebuilt by `br_line_sync()` whenever another track is loaded: the old tables
  were stale after `br_track_load`, which is fixed), times the character's pace and the pack factor, capped at the class's boosted top speed.
* Racecraft intents: FOLLOW (slipstream, then pull out and PASS with boost), DEFEND, SHOVE (aim inside the other car so that its flank is pushed
  toward a wall or traffic), REVENGE (a grudge, decays in about 20 s), RECOVER (after a scrape or respawn).  Characters differ in pace,
  aggression, risk, consistency, defending, grudge, drift and boost taste.
* Pack management ("rubber band"), pace only: a rival more than 1.2 s ahead of the player eases by up to 30 percent (full at 4.2 s, held under
  0.88 x the player's speed beyond 6.5 s); a rival behind speeds up by up to 15 percent and boosts freely, never beyond the class's boosted top
  speed.  Nothing teleports.  Duel and rampage use their own numbers.  Difficulty 0..1 scales pace, aggression and mistakes
  (`br_ai_set_difficulty`; flow sets it from the event number, so a retry is the same race).
* Modes (`br_ai_set_mode`, set by flow before `br_race_setup`): race, rampage (rivals respawn 45 to 80 m ahead of the player at 0.55 of its
  speed and are held under 0.88 of its speed when more than about 50 m ahead, so there are always some within reach; they attack much more),
  duel (one of the strongest characters), elimination (the last two near the lap line speed up and shove more), series, hot lap (no rivals).
  Rolling start: rivals hold the grid speed for 1 s and their lane for 2.5 s, no aggression for 8 s.

### Takedowns (round two)
The contact rules live in `drive_contact.c`.  The car pushing harder toward the other (a boosting car counts for more) is the aggressor: it
keeps its line (a third of the impulse, little scrub), the other car gets the rest, a yaw kick, a one-off lateral throw of 3.5 m/s on a fresh
sideways shove and a continuing push while the contact lasts.  A car shoved sideways loses its steering for a second (the AI drivers honour
this; the human player only feels the yaw kick).  For 2.5 s after a shove the victim wrecks, credited to the shover, on the slightest wall touch
(1 m/s into the wall, about 1 degree), when it is pinned against a wall while pushed, when it is pushed onto the verge at speed, and on a traffic
hit above 4.5 m/s.  Rear-end bumps and side contacts are no crash; mutual wrecks are head-on only, plus the car that hits a nearly stopped one at
14 m/s or more.  The player's own wall thresholds are unchanged.  The rules are the same for rivals attacking the player and each other.
The attack (SHOVE): approach the target with boost on a clear line beside it (hull width plus half a metre), then steer in to overlap by about
a metre, towards the wall or traffic side (the side is re-chosen while approaching).  The autopilot hunts any rival ahead or alongside; in
rampage it hunts all the time.
* Traffic: lane discipline on the nearest lane centre of its direction (heavy vehicles use the outermost lane), braking envelope behind anything
  in its lane, a 1 s signal (`br_traffic_signal`) and a 2.2 s smooth lane change only into a lane free of racers (220 m) and traffic (35 m),
  late small reactions to a fast car from behind (0.5 to 0.9 s, brake light and at most 0.55 m of swerve), wrecks noticed at 70 m after a
  reaction delay with a limited braking rate, so a wreck that appears close ahead is hit (a pile-up, `br_traffic_pileups`).  A traffic wreck that
  crash.c retires while the player could see it (from 12 m behind to the draw distance ahead) stays parked as an obstacle until it is out of
  view (at most six are kept; the oldest far-ahead one goes first; a jam the player has stood in front of for 30 s is cleared).  Spawns only beyond
  the draw distance and ahead of the front-most racer, and only where a racer could still avoid them (the fairness test, 5.5 s); the first
  batch keeps 160 m from every racer.  Cross traffic is a boundary only (`traffic_cross.c`, no junctions exist).
* Autopilot (`BR_AUTO`, dev only): the same brain with a skill profile, `BR_AUTO_SKILL=0|1|2` or `br_auto_set_skill` (novice, average, expert):
  pace share, notice distance, lapses, mistakes, appetite for takedowns, drift and boost taste.  `BR_AUTO=3|4` are the old risk-taker levels
  (oncoming lane, more shoving).

### Characters (original; names for the HUD through `br_ai_name(car)`)
| name | pace | aggr | risk | cons | defend | grudge | drift | boost | note |
|---|---|---|---|---|---|---|---|---|---|
| MARA VOSS | .95 | .45 | .35 | .95 | .60 | .30 | .60 | .80 | the ace: fast, tidy, hard to pass |
| DEX KOMA | .78 | .95 | .60 | .60 | .50 | .90 | .40 | .50 | the bruiser: leans on everyone |
| JUNO BRAND | .85 | .55 | .95 | .50 | .30 | .40 | .55 | .70 | the daredevil: lives in the oncoming lane |
| OTTO LINDQVIST | .80 | .50 | .25 | .85 | .95 | .50 | .50 | .40 | the wall: sits in the line and does not move |
| SABLE REYES | .85 | .65 | .50 | .70 | .50 | .60 | .50 | .90 | the shadow: tows behind you, then boosts past |
| KIT HALLORAN | .70 | .40 | .40 | .35 | .30 | .20 | .45 | .40 | the rookie: quick on a good day, errors on a bad one |
| BRUNO TEAGUE | .80 | .80 | .50 | .65 | .60 | 1.0 | .40 | .50 | the grudge: never forgets a bump |
| NELL OKAFOR | .88 | .30 | .45 | .90 | .55 | .20 | .90 | .60 | the drifter: sideways through every bend |

### Measuring (dev only)
`BR_AUTO=1 BR_AISTATS=1 build/.../boost-rivals --headless --frames 1` plays a batch from `br_auto_init` and prints the `AIT` tables.  Variables:
`BR_AIS_TRACKS=0,1`, `BR_AIS_CLASSES=tour|0,1,2`, `BR_AIS_MODES=race,rampage,duel,elim`, `BR_AIS_SKILLS=0,1,2`, `BR_AIS_SEEDS=n`, `BR_AIS_LAPS`,
`BR_AIS_FULL=1` (the full tick with camera, fx, audio, hud: use it under the sanitizers), `BR_AIS_ROWS=1` (a line per race and the faults),
`BR_AIS_WRECKS=1` (every wreck with the brain state), `BR_AIS_TRACE=n` (the last 2.5 s before n rival traffic wrecks), `BR_AIS_SHOVES=1`,
`BR_AIS_MAXMIN`, `BR_AIS_DIFF`.  `BR_AI_PACE` adds to every rival's pace share.  A lean headless tick costs about 35 us, so a 5 minute race runs in
half a second.  The rivals' think costs about 5 us per tick and the traffic movement about 4 us per tick on the dev machine (5 rivals, full traffic).

Measured after round two (dev machine, 8 seeds, every track with the tour's class, means; autopilot novice / average / expert; takedowns are the
player's):

| mode | place | player wins % | spread (s) | takedowns | taken down by rivals | player crashes | rival-rival wrecks |
|---|---|---|---|---|---|---|---|
| race | 3.9 / 2.2 / 1.7 | 7 / 40 / 61 | 12.8 / 15.5 / 18.0 | 1.6 / 1.4 / 1.5 | 1.0 / 0.9 / 0.8 | 2.6 / 2.2 / 2.4 | 3.5 / 2.9 / 2.7 |
| rampage (3:00) | 4.0 / 3.1 / 2.8 | 12 / 19 / 25 | n/a | 1.6 / 1.8 / 2.1 | 0.7 / 0.8 / 1.0 | 2.2 / 2.7 / 2.9 | 3.7 / 3.5 / 2.9 |
| elimination | 1.8 / 1.6 / 1.4 | 7 / 50 / 68 | 6.3 / 11.9 / 16.1 | 1.6 / 1.5 / 1.6 | 1.1 / 1.0 / 0.9 | 2.8 / 2.8 / 2.7 | 3.2 / 2.9 / 2.6 |
| duel | 1.8 / 1.2 / 1.2 | 24 / 81 / 83 | n/a | 0.1 / 0.05 / 0.05 | 0.1 / 0.05 / 0.05 | 0.15 / 0.2 / 0.2 | n/a |

Takedown type mix (average autopilot, race and rampage): about 17 percent into a wall, 40 percent into traffic, 43 percent other (a rival that
crashes under pressure, a rival into another wreck); mutual wrecks under 1 percent.  Duel finish gap 3.7 / 4.8 / 6.3 s.  Faults per race:
stuck 0.03 to 0.11, wrong way 0.01, unfair spawn 0, traffic wrecks retired in view 0.  The rivals' think costs about 4 us per tick and the
traffic about 4 us per tick (dev machine).

### Not met
* Takedowns by the average player are 1.4 to 2 per race or rampage; the target is 4 to 10 per race and 7 to 12 per rampage.  About one shove
  in eight ends in a wreck: the target usually matches speed and leaves before it can be pinned.  Wall takedowns are rare because few shoves
  produce a lateral overlap long enough to push the car into a wall.
* The field spread at the finish is 13 to 18 s in races: wrecked rivals respawn and fall behind, and the rubber band is limited to +15 percent
  and the class cap.  The duel finish gap is 3.7 to 6.3 s (the autopilot's own crashes dominate it).
* Over the class cap: a driven car never exceeds it any more (the contact code clamps it), but a car that is already wrecked can: crash.c
  `wreck_sync()` (line 626) copies the tumbling body's velocity into `c->speed`, and the body keeps the speed it had when it wrecked and takes
  impulses from other cars.  The fix is one line there: clamp the copied speed to `hd->top_speed * hd->boost_speed`.
* Several wrecked rivals respawning in the same tick: real (a pile-up retires together).  `br_drive_respawn` now counts ghost cars when it looks
  for a free place, so they no longer stack on one spot.
Nothing was run on the Pi or with a real controller: frame time, feel and audio are unverified there.

## Effects polish

- Speed (`fx_blur.c`): a true radial edge blur by feedback, no line particles. The finished scene is copied into a 480x270 texture, the previous blurred result is blended in magnified about the focus (so smears accumulate over frames), and the result is drawn back over the canvas as one ring whose alpha ramps from 0 at the sharp centre to the frame edge. Strength: none below 120 km/h, about half at the no-boost top speed, full on boost; none in menus. Boost warms the ring colour. It runs inside `br_fx_render` in `BR_PH_OVERLAY`, before `hud` in the module order of `main.c`, so the HUD stays sharp (and the crash overlay is drawn last). Blended fill, worst case: copy 0.25 + feedback 0.25 + ring 0.58..0.80 of a screen = about 1.3 full-screen equivalents.
- Boost (`br_fx_flames`): afterburner flames at the real exhaust tips (`exh_x`, last section), white-hot core, orange falloff, length follows the boost, a soft warm bloom on the road behind; only the shape wobbles (below 3 Hz), never the brightness.
- Lights (`cars.c`): glow size follows the painted lamp (`lamp_w`, `lamp_h`), tail glows only when seen from behind, head glows only from the front (never through the body), brake lights brighter; the halo grows with distance so rivals read from far; night head lamp pools on the road.
- Grounding: three-layer contact shadows following the road normal and the car footprint (from `br_cars_dims`), plus wheel spots; wrecks keep one. `BR_SHOWROOM=...` now draws these shadows too, to check every model.
- Road: thick lit drift smoke from many sprites that lingers, skid marks (12 s), verge dust and gravel, kerb puffs, wall-scrape sparks as bouncing streaks.
- Crashes: layered dust and smoke (`br_fx_wreck_cloud`), glass glints, scrape decals and stains (`fx_crash.c`). Puffs fade by their apparent size so a cloud never walls off the wreck. Close A now follows the wreck (lag compensated) and the wide shot sits 12.5 m back.
- Crash overlay (`crash_ui.c`): letterbox, slide-in banner, description line, popup and a warning icon on gradient panels.
- Safety: no full-screen flashes (impact flash is small and 0.15 s), nothing large flickers above 3 Hz. All pools are fixed size.
- Dev: BR_FX_BLUR=0..1, BR_FX_DEMO=smoke|scrape|land|impact, BR_RIVALS=0 BR_TRAFFIC=0 for clean demo frames.
- Not tested on the real Pi; frame time is unverified on the device.

## World pipeline

Locations are modules. One file `src/loc_<name>.c` holds everything a location needs and exports one `const WLoc LOC_<name>`
(contract in `src/loc.h`). `src/world_loc.c` lists all 15 planned locations by extern descriptor, so a builder never edits a shared file.

### Index space and registry

| Layout index | What |
|---|---|
| 0..5 | the six legacy tracks (`BR_NTRACKS` in flow.h, untouched) |
| 6..8 | engine test location (dev), synthetic long loop, chained link test |
| 9 | the kit showroom (`LOC_kitshow`, `loc_kitshow.c`): every prop of the kit once, 40 m apart, in the order `BR_KITCOST=1` prints (dev only) |
| 10..24 | the 15 locations in registry order (`BR_LOC_FIRST`, `BR_LOC_N`) |
| 25..34 | link routes between neighbouring locations (`BR_LINK_FIRST`, `BR_LINK_N`); link 2 (layout 27, `BR_TRACKFORCE=27`) is Marina Mile into a stretch of the legacy coast track, see "Link routes" |

Registry order: Sunward Coast (Gull Head, Terracotta Hills, Marina Mile, Quarry Run, Old Canal Town), Iron Basin (Skyline Loop,
Stack Interchange, Refinery Mile, Airfield Run, Silo Plains), Frost and Wild (Glacier Pass, Fjord Shelf, Redrock Canyon, Rainforest
Spur, Cinder Rim). A location that is not built (`built = 0`) loads a legacy layout of its region, so the menu never breaks.
Flow and HUD read `br_loc_count/id/name/region/built/layout/landmark/lap_estimate/length/map` and
`br_loc_link_count/link_layout/link_ends` (block "World pipeline additions" in `br.h`); `br_track_loc(layout)` gives the location of a layout.

### Authoring a location

1. Delete `src/loc_stub_<name>.c` (a weak stub). Create `src/loc_<name>.c` with `const WLoc LOC_<name> = {...}` (copy `loc_marina_mile.c`).
2. Path: a turtle list `T_STRAIGHT(len)`, `T_ARC(radius, deg)` (deg > 0 turns right), `T_END`. The engine spreads the closure error, but
   close the loop yourself first: any 2-parameter solver works (adjust the free straight lengths until position and heading return).
3. Fill the engine tables: elevation knots `kn`, features `ft` (BRIDGE, VIADUCT, TUNNEL, JUMP, HAIRPIN, UNDERPASS, WIDE), side types `sd`,
   cross-section profiles `prof` with sections `ps` (at least 4 profiles), forks `br`, junctions `jn` (flat, unbanked), crossings `xg`,
   overheads `ov`, kit sections `kit`, routes (`ROUTE_RANGE_LOOP` for a short loop, closed by a Hermite connector).
   Kit sections set the sides themselves and override `sd`: only use entries whose sides match what you want.
4. Theme (`WTheme`: sky, fog, sun/moon, grade, lamps, tunnel pitch/amp/wall colour, wet, weather, haze) and palette (`WPal`: wall, roof, trim, glass,
   lit windows, neon, awnings, paints, leaves, bark, rock, sand, water, `lit_frac`, `dusk`). The palette repaints the six shared kit sheets.
5. Placement rules, one line each: `RULE(s0, s1, prop, side, spacing, setback, jit_s, jit_o, skip, p0, p1, var, flags)`. `s` is metres on the spine
   in the forward frame (the reverse route is mapped for you). `setback` is metres beyond the barrier. `p0..p1` is the size parameter
   (floors for buildings, height for lamps, scale for nature). Flags: `RF_DECK`, `RF_INTUNNEL`, `RF_ANYSIDE`, `RF_FLIP`, `RF_ROAD`, `RF_WATER`.
   The first lamp rule picks the lamp style and height only; the theme's lamp table places the poles.
6. Landmark: `WLandmark{prop, s, off, scale, yaw_deg, p0, p1, var}`, built big once and drawn with the backdrop.
7. `link_out` / `link_in`: the spine ranges used when the location is the start or the end of a link route (`s1 = 0`: unavailable).
8. Fill `traffic_per_10s`, `lap_estimate` (seconds), `landmark_name`, optional `map` polyline (default: from the path every 25 m).
9. Verify with the dev tools below. Edit only your own `loc_*.c`; the shared kit (`world_kit*.c`, `world_ltex.c`) is a request to the pipeline owner.

### Kit catalogue (triangles per instance, LOD0 / LOD1 / LOD2, measured with `BR_KITCOST=1`)

| Prop (`KP_*`) | Word picture | Tris |
|---|---|---|
| terrace | row house block, pitched roof, balconies | 78 / 40 / 36 |
| shoprow | shop fronts with striped awnings and signs | 58 / 56 / 44 |
| tower | glass tower with lit windows | 166 / 142 / 84 |
| hotel | porte-cochere, canopy, wings | 214 / 180 / 114 |
| warehouse | long hall, ribbed roof, loading doors | 176 / 176 / 114 |
| house, villa | cottage; terraced villa with garden wall | 34 / 32 / 28, 92 / 40 / 36 |
| lighthouse | striped tower, gallery, lamp room | 176 / 176 / 116 |
| containers | stack of painted boxes | 60 / 60 / 24 |
| crane | gantry crane with jib | 114 / 108 / 108 |
| parkdeck | open car-park deck | 390 / 198 / 198 |
| silo, chimney, pylon, watertower | industrial skyline pieces | 150, 40, 68, 74 |
| lamp-cobra, lamp-double, lamp-globe | street lamps | 18, 24, 36 |
| trafficlight, busstop, tramstop | street furniture | 30, 22, 60 |
| bollards, bench, bin, kiosk, hoarding | roadside furniture | 48, 24, 18, 16, 24 |
| parked | parked car in the parking lane | 12 |
| cones, fence, hedge, planter, flags, catenary | roadworks, fences, greenery, banners, tram wire poles | 45, 22, 8, 18, 12, 16 |
| umbrellas | beach parasol group | 120 / 32 / 32 |
| palm, pine, broad, cypress, bush | crossed alpha cards | 8 each (4 at LOD2) |
| rock, rockface, reeds | scattered boulders, cliff slab, reeds | 33, 6, 12 |
| boat, pier, buoy | water props (`RF_WATER`) | 24, 152, 18 |

Not built yet (requests, not blockers): hangar, tank, grandstand, petrol canopy, chalet, turbine, birch, jungle and dead trees, cactus,
waterfall, lava glow, snow bank, tunnel portal styles, train consist, water shimmer, weather overlay. Placements are stored sorted by s
(24 bytes each, max 30000) and emitted per 24 m segment by binary search; LODs drop tiny props at distance (radius < 1.8 m at LOD1, < 3.2 m at LOD2).

### Budgets

Frame <= 6,000 triangles typical, <= 10,000 peak, including about 2,000 for cars and effects. World <= 4,000 typical, <= 5,500 worst.
Update + cpu3d <= 1.5 ms for the game, world cpu3d <= 0.5 ms (dev machine; the Pi is about 8x slower). Kit textures: six fixed 128x128 sheets
(98,304 texels, budget 8 sheets) painted from the palette in about 3 ms on load, after `pg3d_atlas_restore()`; the log prints
`kit textures: ... painted in X ms, atlas used N` and `loaded in N ms`.

Measured on the dev machine with `BR_SWEEP=50` (the player's car is about 360 of every count): Marina Mile forward worst 5,715 / typical 3,986,
reverse worst 5,821 / typical 4,001, i.e. world only about 5,460 worst and 3,640 typical; the engine test location peaks at 5,795 (world about 5,440).

No malloc per frame, and why that holds for the kit: the builders in `world_kit*.c` allocate nothing (they write into the shared mesh builders
`sc_mbs[]`, which are created once and only grow to a high-water mark); placements are one `malloc(30,000 * 24)` at load; a segment's scenery is
built when it first comes into view, at most a few segments per frame, from the segment cache of fixed size (`CACHE_MAX` in track.c, least recently used
out), so the mesh memory is bounded by the cache and nothing is built twice. The one-off allocations at a load are the placements, the kit sheets and
the sky meshes.

### Dev tools

| Variable | Effect |
|---|---|
| `BR_TRACKFORCE=n` | load layout n (12 = Marina Mile) whatever the menu asks |
| `BR_ROUTE=n`, `BR_REVERSE=1` | load route n (1 = first alternative) / the reverse direction |
| `BR_TAKEFORK=1` | lookahead and autopilot take every fork |
| `BR_TRACKMAP=1` (`BR_MAPZOOM=n`) | top-down map instead of the 3D world |
| `BR_TRACKDUMP=step` | the lap as a table (radius, slope, bank, widths, flags, kit) |
| `BR_KITCOST=1` | triangle cost of every prop and placement counts |
| `BR_SWEEP=step` | teleport the player every 4 frames, log tris and cpu per stop and the max/avg (`BR_AUTO=1 BR_TRAFFIC=0 BR_RIVALS=0` for the world alone) |
| `BR_WSKIP=ground,road,scen,struct` | leave out a layer of the world (find what costs triangles, see holes under props) |
| `BR_GRADE=day|dusk|night|dawn` | force a time of day on any location (the presets `WG_*`; a descriptor uses `.grade = WG_NIGHT`) |
| `BR_WEATHER=rain|snow|dust|fog`, `BR_WEATHER_AMT`, `BR_WET` | force weather and a wet road for screenshots (the descriptor fields are `weather`, `weather_amt`, `wet`) |
| `BR_CHAINDBG=1` | log the legs and the build of a link route |
| (always on) | `kit audit:` at load: any 150 m of the spine without a prop of radius >= 3.5 m within 25 m of the road is printed as `EMPTY s=a..b`; `N empty stretch(es)` must be 0 or a decision |
| `BR_TRACKSWAP=n` | load the next layout every n frames; logs peak RSS and atlas level (`load cycle:`) |
| `BR_START=s`, `BR_AUTO=1` | start at s with the autopilot (dev screenshots) |
| `BR_SIMX=n` | n simulation ticks per rendered tick (a lap takes seconds) |

Dev screenshots, one position per run (a headless run writes the last canvas only):

    for s in 0 300 600; do BR_SCREEN=race BR_TRACKFORCE=12 BR_START=$s BR_AUTO=1 BR_TRAFFIC=0 BR_RIVALS=0 \
      build/<dir>/games/boost-rivals/boost-rivals --headless --frames 120 --seed 1 --screenshot shot_$s.png; done

### Checklist

- `track check: 0 errors, 0 warnings` in the log; the map looks like a loop with a believable crossing.
- `make check GAME=boost-rivals` and `SAN=1`; autopilot laps forward, reverse, short route, fork taken and not, under SAN.
- `BR_SWEEP=50` forward and `BR_REVERSE=1`: world only (subtract the car, about 360) typical <= 4,000, worst <= 5,500.
- `kit audit:` prints 0 empty stretches (Marina: 0 forward and reverse; the short route reports its 150 m connector, route s 3,100 to 3,400, which has no source placements: a known gap).
- If the location is a link end, `BR_TRACKFORCE=<layout>` drives the link start to finish with `BR_AUTO=1`.
- Screenshots every 300 m, looked at: no holes, floating props, z-fighting or empty stretch longer than about 6 s without a feature.
- Something new every 4 to 6 s (kit change, set piece, profile change); at least 8 signature set pieces, 4 profiles, 5 kit changes per lap.

### Quality bar: Marina Mile

Marina Mile is the sample every other location is measured against. A location is not done when it builds; it is done when frames taken
every 100 m of its lap (`BR_START=s BR_AUTO=1 BR_TRAFFIC=0 BR_RIVALS=0 BR_SPEED=60 --frames 90`, look at the full-size PNG, moving, not at a stopped start
frame, which can show the near road cell clipped) look like these. Check forward, reverse, the short route and the fork.

The bar, in the order a reviewer looks:

1. No holes: no black or sky-coloured gaps in ground, road or walls, no floating or road-cutting walls, no prop on asphalt, no prop inside a barrier, no
   ground over the other road at a fork. Scan every 100 m in both directions plus fork and short route; zero tolerance.
2. Never empty: on both sides, every 100 m has near-field structure (buildings, yard, planting, quay) or is a deliberate open vista with a strong focal
   landmark (the lighthouse). `kit audit:` must print 0 empty stretches or only the vistas you chose.
3. Buildings have depth: recessed windows in several states (dark glass with a sky reflection, warm light, curtains, blinds, shutters, a screen), light spill on the wall,
   awnings, signs, balconies, cornice and plinth, roof shapes and roof clutter, varied heights and set-backs, a darker dusk than the stock look.
4. Vehicles are real meshes: parked cars stand in parking lanes, wheels on the road, parallel to the kerb, inside the lane.
5. The layout is not a rectangle: bends of different radius, an S-section, a long accelerating bend, a tightening corner, a chicane, crests and a downhill, banking
   in the fast bend; the crossing, fork, junction, tunnel and bridge are kept; autopilot laps are clean (no wall contact) forward, reverse, short route, fork taken.
6. The kit is complete for the location: props, tunnel portals and lit interiors, weather (rain, wet road with glow decals, snow, dust and fog banks, shimmer) where it belongs,
   and a time-of-day grade (`.grade`) chosen on purpose.
7. Budgets: world only typical <= 4,000 and worst <= 5,500 triangles in both directions; no allocation in the frame.

The Marina sample list (forward frame s; each is checked in the reverse direction as well):

| s | What the frame shows |
|---|---|
| 0 | the start line on the promenade: tram median, quay, palms, a stepped tower, gantry sign |
| 300 | promenade: a terraced hotel with awnings and a balcony on the right, street lamps with glow, skyline across the harbour on the left |
| 520 | the tram level crossing (junction, signals, tram rails) |
| 760 | the boulevard: brick terraces and round trees on the left over a grass strip, towers right |
| 1000 | Terrace Lane: brick terraces with balconies, lit windows, cypresses, parked cars in the lanes |
| 1400 | Neon Arcade: shop rows with awnings, blade signs and neon, a gantry sign, parked cars at the kerb |
| 1900 | the bay bend: palm median on a grass strip, skyline over the bay, trees and a tower on the right |
| 2300 | the causeway: arch ribs over the deck, a warehouse and crane on the left, water and a hoarding right |
| 2680 | the swing bridge: steel truss over the deck, the lighthouse far ahead |
| 2971 | Lighthouse Point: the lighthouse on its islet, sea left, beach grass and umbrellas right |
| 3400 | dockside: warehouse, gantry crane on the quay, a ship, bollards |
| 3900 | the container yard: stacked containers, pipe rack, light towers, the harbour |
| 4350 | the end of the dock: stacked containers right, the gantry sign and crane ahead |
| 4655 | the viaduct yard: container walls on both sides, light towers |
| 5200 | the coast road: warehouses, yards, the long downhill |
| 5800 | the cliff road: hillside villas left, a bus shelter, rocks, guard rail and sea right |
| 6600 | the old-town tunnel interior: amber ribs, lamp rhythm |
| 7200 | back streets before the fork (frames k7000..k7420 take the branch) |
| 7800 | back streets: stucco terraces, hedges, cypresses, the setting sun |
| 8200 | brick terraces with lit windows and balconies towards the viaduct underpass |

The same list in the other grades (`BR_GRADE=day|night|dawn`) and with weather (`BR_WEATHER=rain BR_WET=0.9`, `snow`, `fog`, `dust`) must read: nothing becomes
unreadable, lit windows and lamps stay the brightest things at night, the haze never covers the road.

### Common mistakes

- Naming a table `jn` or `kn`: collides with libm; prefix with the location (`m_jn`).
- Junctions on a slope or bank: the validator rejects them.
- Kit sections override `sd`: sides come from the kit, not from your table.
- Negative setbacks are clamped to 0 (except median rules).
- Rules whose spacing is below the building width overlap: use spacing >= width.
- Closing the loop only by the engine's residual spreading: solve it first or curves bulge.
- More than about 220 blocks per category per segment are dropped silently.

### Not verified

Nothing in this module was run on the Pi or the touch frame. Frame time, texture sharpness on the real panel and the loading time are
measured on a dev machine only.

## Iron Basin

Five locations of the Iron Basin region, each in its own `src/loc_<name>.c` with the extra texture painters in `src/world_ltex_iron.c`
(declared in `src/kit_iron.h`).  Layout ids 15 to 19.  Lengths and lap times are measured on a dev machine; lap times are the autopilot's
with five rivals and traffic and run longer than the design target.  Triangle peaks include cars and traffic.

| Id | Location | Length | Shape | Routes | Landmark | Sky |
|---|---|---|---|---|---|---|
| 15 | Skyline Loop | 7,058 m | figure eight, flyover | full, reverse, "park cut", fork in a tunnel | neon towers | wet neon night |
| 16 | Stack Interchange | 7,344 m | stacked ramps, three crossings | full, reverse, "short cut", outer ramp fork | the red mast | wet sodium night, rain |
| 17 | Refinery Mile | 7,017 m | figure eight, pipe bridge over the road | full, reverse, "tank farm", truck bypass fork | the cooling towers | orange dawn, steam |
| 18 | Airfield Run | 7,512 m | rounded-rectangle airport loop: terminal bend, fire-station hairpin, runway straight, hangar S-bends and a spiral | full, reverse, "apron cut", hangar-row bypass fork | the control tower | pale dawn, mist |
| 19 | Silo Plains | 8,688 m | long racetrack with a farm dog-leg | full, reverse, "dog-leg cut" | the grain elevator | stormy dusk, light rain |

* **Airfield Run**: the road crosses itself at 67 degrees; a viaduct carrying runway lights passes over a 300 m runway underpass tunnel at the
  end of the car-park spiral (R 33 m).  Route 1 skips the spiral and the tunnel.
* **Silo Plains**: a 2.5 km straight, 20 turbines along the avenue, a red truss bridge over a river, a 1 + 1 main street with a signalled
  junction, and rail overheads (decks with a train) at the level crossings.  Route 1 skips the farm dog-leg.
* **Limits**: the SDK keeps 8,000 triangles for the whole background; above that the nearest geometry is dropped, so props near crossings are thin.
  The rail crossings are overhead decks, not at-grade movers; planes and barges are static.  Never run on the Pi.
## Frost and Wild

Five large locations (layouts 20 to 24) with their own prop kit and painters.

| Layout | Location | Length | Shape | Route or fork |
|---|---|---|---|---|
| 20 | Glacier Pass | 9,356 m | long climb, switchback stack, closing loop | link routes |
| 21 | Fjord Shelf | 7,912 m | coastal shelf with tunnel and bridge, loop back | link routes |
| 22 | Redrock Canyon | 9,287 m | figure-eight, bridge over the wash | "slot canyon" loop, 150 m connector |
| 23 | Rainforest Spur | 7,663 m | clockwise loop, hairpin descent | fork at 5,400 to 5,700 m (open side and forest side) |
| 24 | Cinder Rim | 7,011 m | balloon with a crossing | "skip the lava field" loop |

- Props are in `world_kit_frost.c` and `world_kit_frost2.c` (ice walls, snow trees, hoodoos, mesas, arches, ferns, jungle trees, logs, cinder cones and more). Textures are in `world_ltex_frost.c`. Declarations are in `kit_frost.h`.
- Shared files touched, each minimally: `world_kit.c` (a weak `kitx_frost` hook reached from `kdef()`), `world_tex_env.c` (`w2_override()` lets one location replace ground sheets 0, 1 and 3) and `world_ltex.c` (clears that override after each atlas restore).
- Ground override: Redrock uses desert sand and Cinder uses ash, painted with `lf_ground()` from the location's `.paint`.
- Road-crossing props (arch, portals) use `RS_RIGHT` with `RF_ROAD`; `RS_BOTH` would place two.
- The kit audit reports 0 empty stretches and the track check 0 errors on all five.

### Not verified (Frost and Wild)

Nothing ran on the Pi. Frame time, texture sharpness and weather density are measured on a dev machine only. Known soft spots: the Rainforest gorge reads weakly from the deck, there are no mud tyre tracks, the Glacier tunnels have no gantries, and where a stepped rock wall starts next to open terrain the terrain's own hill slope shows as a thin tilted sheet in the distance.

Second round: Cinder Rim has a lit palette with glowing seams, lava rivers (the ground water and valley sheets are painted as lava) under the gorge bridge, beside the lobe and in the crater below the rim, and a geothermal plant; Rainforest Spur has a lifted palette, repainted ground and leafy-mound plants instead of flat fronds; Redrock Canyon has clean banded cliffs, fluted terrain cuts and a Desert Junction (motel, diner, gas station, rail trestle with a train); Fjord Shelf has a village with a church spire and fish racks, more waterfalls, snow banks and a lighthouse. Measured with the autopilot at skill 2 (traffic and three rivals): lap times Glacier about 203 s, Fjord 172 to 180 s (the jetty fork about 215 s), Redrock 197 to 217 s, Rainforest 224 to 237 s (the cut-off fork 242 s), Cinder 129 to 181 s.

## Sunward Coast

Four built locations and a reworked Marina Mile (files `loc_gull_head.c`, `loc_terracotta_hills.c`, `loc_quarry_run.c`, `loc_old_canal_town.c`,
`world_ltex_sunward.c`, `kit_sunward.h`).  Layouts are `BR_TRACKFORCE=10` Gull Head, `11` Terracotta Hills, `12` Marina Mile, `13` Quarry Run, `14` Old Canal Town.
The stock prop kit is used as is; each location gets its own look through a `.paint` hook (`sw_paint_*`) that repaints a few kit texture roles
(whitewash, ochre strata, limestone benches, cement panels, old brick, vineyard rows, roller doors) after the stock painters.

| Location | Length | Lap | Shape and set pieces | Routes | tris (world, sweep 50 m) |
|---|---|---|---|---|---|
| Gull Head | 7,824 m | ~145 s | figure eight with a bridge over the road (s 1,500 to 1,625 over s 4,257), lighthouse landmark, jump, 500 m tunnel, two hairpins, junction at 4,720 | village short, headland loop | max 4.7k, avg 3.2k |
| Terracotta Hills | 8,512 m | ~158 s | figure eight with a stone viaduct (s 1,020 to 1,150 over s 4,028), hairpin switchbacks, hill village with junction (3,150), tunnel, water tower landmark | hill loop, valley loop | max 4.8k, avg 3.4k |
| Quarry Run | 6,921 m | ~135 s | teardrop with a three-hairpin spiral into the pit, crusher tunnel, bench jump, conveyor overheads, junction (1,000) | none | max 5.8k, avg 4.1k |
| Old Canal Town | 6,548 m | ~135 s | stair-step polygon, three humpbacks, two gate tunnels, arcade street, market square junction (2,700), blue hour with lamps on | none | max 6.4k, avg 4.7k |

Paths were found with a small search (arc radii and angles at random, two straights solved exactly so that the loop closes, crossings on straights).
Marina Mile: the dockside (s 3,255 to 5,449) has a second row of sheds, hoardings, tank farm, chimney, flags, petrol stop and a ribbon-window shed
texture; the short-route connector now carries parked cars, a gantry, a footbridge and a canopy (profile and overhead entries at s 7,960 to 8,120).

Known limits: the prop kit has no extension hook, so there are no new prop shapes; the Marina connector cannot take roadside props (rules do not map
onto connectors); forks were left out because the gore between the roads showed water with these ground types (junctions are used instead);
`FLAT` ground ends 28 m from the road, so far fields show the sea plane.  Nothing here was run on the Pi or the touch frame.

## Tour expansion

The six-track, 36-event career is replaced by a **tour of the world's 15 locations** in three regions (Sunward Coast, Iron Basin, Frost and Wild)
with their link routes.  Files: `flow.h` (internal header), `flow_data.c` (event table, unlock rules, medal targets), `flow_tour.c` (availability,
route info, measuring and self-test tools), `flow_targets.c` (generated pace table), `flow_route.c` (road loading, best times), `save.c` (record v2),
`menu_map.c` + `menu_map_art.c` (world map, location screen, event card, pictograms), and edits to `menu_card.c`, `menu_car.c`, `menu_results.c`,
`menu_title.c`, `menu_nav.c`, `hud.c`, `flow.c`.  Nothing here ran on the Pi, a real controller or the touch frame.

### The tour: 120 events

The table has **120 events**, 42 on the Sunward Coast, 42 in Iron Basin and 36 in Frost and Wild.  Frost and Wild (Glacier Pass, Fjord Shelf, Redrock
Canyon, Rainforest Spur, Cinder Rim) is not built yet, so its 36 events, and every event or series leg that touches an unbuilt location or link, are
**hidden** (`br_ev_available`: location built, route exists, mode allowed on the road).  They appear by themselves when `br_loc_built()` turns true;
`BR_TOURTEST=1 BR_TOURTEST_ALL=1` pretends everything is built and checks the whole table.  **84 events are playable in this build.**

| Region | Race | Rampage | Duel | Hot lap | Elimination | Series | Total |
|---|---|---|---|---|---|---|---|
| Sunward Coast | 20 | 5 | 6 | 5 | 4 | 2 | 42 |
| Iron Basin | 19 | 5 | 5 | 6 | 3 | 4 | 42 |
| Frost and Wild (hidden) | 14 | 5 | 5 | 6 | 3 | 3 | 36 |

* **Roads**: every location lists its own events (opener, grand, wreckers, duel, knockout, loan) over its full lap, reverse lap, short and long loops
  (a location's named routes are used where it has them: Gull Head village short and headland loop, Terracotta hill and valley loops, Marina cliff
  loop, Skyline park cut, Stack short cut, Refinery tank farm, Airfield apron cut, Silo dog-leg cut) and one or two **link routes** per location.
  A link is a one-way road between two locations; events on it are Race or Duel only, and a Series leg may be one.  `br_flow_mode_allowed(mode,
  open_route)` is the rule (Rampage, Elimination and Hot Lap need a lap line and are never put on a link; a dev switch that does falls back to the
  layout's closed route).
* **Series** chain two or three locations through link routes: Coast Cup (Gull Head, link, Terracotta Hills), Sunward Cup (Quarry Run, link, Old Canal
  Town), Skyline Cup, Iron Cup, Runway Cup and the grand series legs.  Points 6 4 3 2 1 0 as before.  Rampage always has 7 rivals.
* **Rivals**: difficulty is a function of the event only (position in the tour, 0.10 at the first event, 0.95 at the last), so a retry is the same race.
* **Classes and cars**: the coast is Compact, Iron Basin Sport (opens with gold in COAST CUP) and Super (gold in IRON CUP), hot laps loan a Super car.
  Duels name a car as their reward (win to unlock); WASP needs 15 career wrecks, TALON 25,000 career points.
* **Legacy tracks**: the six old tracks are no longer in the tour; `BR_TRACKFORCE=0..5` still loads them for development.

### Unlock flow

Everything is derived from the save record (nothing is stored twice):

1. An event opens when its **location** is open and its **gate** is met.  Gates are a medal in a named event (bronze or better, or gold), a medal count or
   a points count.  The first event of every location has no gate.
2. A **location** opens with medals earned in its own region: `0 3 8 14 20` (Sunward Coast), `0 4 9 15 21` (Iron Basin), `0 4 9 15 21` (Frost and Wild).  The first
   place of each region is open once the region is.
3. A **region** opens with medals in the one before: 22 (Iron Basin), 24 (Frost and Wild).
4. **Invitations** (flag `EF_INVITE`): NEON INVITATION (Skyline Loop) and GLACIER INVITATION are playable while their place is still closed, after gold in
   a duel of an earlier region.
5. Gold in **COAST CUP** opens the Sport class, gold in **IRON CUP** the Super class; **WORLD GRAND SERIES** (Gull Head, Silo Plains reverse, Cinder Rim) opens
   after gold in IRON GRAND SERIES, which opens after gold in the RUNWAY CUP, and so on up the cup chain.
6. A locked event says what opens it, on the map and in the event card.  The results screens announce new places, regions, events, cars, classes and
   milestones once (`locs_seen`, `regions_seen`, `events_seen` in the record).

`BR_TOURTEST=1` plays the table with perfect medals and checks that every available event becomes reachable (84 of 84 in this build, 120 of 120 with `BR_TOURTEST_ALL`;
6 of 8 cars open this way, WASP and TALON need the counters).

### Menus

* **World map**: three region panels with five location pins each: a landmark pictogram (lighthouse, hills, sailboat, quarry crane, arch bridge, towers,
  ramps, tank and flame, plane, silos, ice peak, fjord, mesas, tree, volcano), the name, medals earned, a lock (closed), a tick (all medals), NEW (just opened),
  INVITED, or SOON (not built).  A strip below describes the selected place and, if it is closed, what opens it.  Stick up/down: place in a region,
  left/right or LB/RB: region, A: open the place, Y/X: garage.
* **Location**: the outline of the road, the **route list** (name, direction arrow, length, best time), the **event list** (medal, mode, class, NEW, invitation
  star; locked events greyed) and the **event card** (mode, class, road, laps, rivals and distance, the medal targets, best time or medal, rival strength,
  par time, what gold leads to, or what is needed to open it).  Up/down: event, left/right or LB/RB: neighbouring place, A: race (hot lap starts directly,
  other modes go through the garage), B: back to the world, Y/X: garage.
* **Garage**: the stat bars are the real class numbers (`br_handling`: top speed, boost speed, acceleration, grip, steering), scaled to the best class;
  every car of a class drives the same, so the bars say so.
* **Card, results, title**: the pre-race card names the place and road and fits long names; results show the road in the title band, no lap time on a link
  route, and a page for new places.  The title shows medals earned of the playable events.
* Everything is reachable with the stick, A, B, LB, RB and Y/X.  Text is 9 to 13 px on a 960x540 canvas in small print rows (about 6 to 8 mm on the 27" panel), 14 to 34 px for names.
  Dev: `BR_SCREEN=map|events|car|card|race|results|title`, `BR_EVENT=n` (1-based), `BR_MAPSEL=loc,row`.

### Save

`progress.sav` is **record version 2** (magic `BRS2`, 1.8 KB, checksummed): a medal and a best time per event (128 slots), a best time per road (layout, route,
direction), seen-masks for events, locations and regions, career counters, settings and the chosen car.  It is written only on events (after results, when
a setting changes).  A **version 1** record (`BRS1`, 316 bytes, the six-track tour) is migrated: career points and wrecks, best drift and oncoming, settings,
the chosen car and paint are kept; medals and times restart because the event numbers mean something else now (status 3, logged).  A missing,
truncated, corrupt or foreign file starts fresh (status 0 or 2) and never crashes.  Link routes are keyed as route 0 in `route_ms`.

### Medal targets (measured)

Race, elimination, duel and series medals are places (1st, 2nd, 3rd; duel: win), rampage medals are wrecks per class (`{1,3,5}`, `{3,7,10}`, `{5,10,15}`).
**Hot lap** targets and the **par time** of a race come from measured autopilot runs: `BR_AUTO=1 BR_TOURMEASURE=1 BR_TM_SEEDS=7` (restrict with `BR_TM_LAYOUTS=10,11`,
`BR_TM_ALL=1` for every road) runs the autopilot headless on every road the tour uses, forward and reverse, in the lean tick:

* **Hot lap**: a loaned Super car with unlimited boost, 7 seeds at each of the autopilot skills 0 (novice), 1 (average) and 2 (expert); the median of each,
  less 4 s for every wreck the run had (the respawn cost).  **Gold** = 0.98 x the faster of skills 1 and 2, **silver** = the slower of the two, **bronze** = skill 0.
  The ladder is held to at least 7 % / 8 % and at most 30 % / 25 % between steps, because the autopilots are erratic (a stall can add a minute).
* **Par time** (race, duel, elimination): the median finish of the skill-1 autopilot in each class on that road, times the laps.  It is only a yardstick shown on the card.
* The result is `flow_targets.c` (49 roads: 33 loops, 16 link directions; a road without a row falls back to `br_pace_estimate`, a speed-from-length
  guess, which is what the unbuilt Frost roads would use).  Full-lap hot laps, seconds gold / silver / bronze:

| Location | Length | Gold | Silver | Bronze |
|---|---|---|---|---|
| Gull Head | 7,824 m | 2:01.6 | 2:10.1 | 2:33.7 |
| Terracotta Hills | 8,520 m | 2:51.4 | 3:03.4 | 3:18.4 |
| Marina Mile | 8,472 m | 2:03.6 | 2:12.2 | 2:35.9 |
| Quarry Run | 6,912 m | 1:38.0 | 1:45.6 | 2:00.0 |
| Old Canal Town | 6,552 m | 2:53.2 | 3:32.9 | 3:49.9 |
| Skyline Loop | 7,056 m | 1:45.4 | 1:52.8 | 2:01.8 |
| Stack Interchange | 7,344 m | 1:42.0 | 1:51.5 | 2:00.4 |
| Refinery Mile | 7,008 m | 1:53.5 | 2:06.8 | 2:16.9 |
| Airfield Run | 7,512 m | 2:29.5 | 2:46.8 | 3:00.1 |
| Silo Plains | 8,688 m | 2:40.4 | 2:59.3 | 3:35.5 |

These are what an autopilot does, not what a person finds fair: Old Canal Town in particular is wide because the autopilot wrecks a lot there.  Expect to
retune them once someone has played the tour with a controller.

### Flow and HUD fixes

* **Rumble** (T4): the pause-menu setting now governs every pulse the crash module starts (wreck start and end, wall hit, boost start, landing): with it off the flow
  cancels the pulse on the pad the game uses in the same tick (before the mode checks, so a wreck in the crash camera is covered).  Whether a 1 ms zero pulse stops a
  motor on real hardware is not verified.
* **Minimap**: drawn after the pop-ups so nothing in the HUD can sit on top of it; checked in race, rampage, link and hot lap shots (top right, clear of the corners).
* **Progress plate of a link route**: distance left, percent and the finish bar are right (35 % at 0.8 of 2.28 km in a shot).

### Dev tools

`BR_TOURDUMP=1` (roads and lengths), `BR_TOURMEASURE=1` (above), `BR_TOURTEST=1` / `BR_TOURTEST_ALL=1` (table and unlock checks), `BR_SAVE_PRESET=fresh|mid|iron|all`,
`BR_AUTO=1` with `BR_AUTO_SKILL=0..2` and `BR_SIMX=n` walks the open events of the tour in table order (each once per run).

### Verification and known weak points

Verified headless on a dev machine (desktop only; **nothing ran on the Pi, a controller or the touch frame**; `tested = desktop`):

* `make check` and `make check SAN=1` pass.  Every one of the 120 events was started with `BR_EVENT=n` in the plain and the ASan/UBSan build (90 frames each): no crash or
  sanitizer report; the log shows the right place, route, mode and rivals (Rampage 7, Duel 1, Hot lap 0; no Rampage, Elimination or Hot lap on a link).  Peak `tris_max` 8,831.
* The autopilot (`BR_AUTO_SKILL=2`) played events through results, medals and unlocks (new events, cars, class, milestones, new places) and a whole COAST CUP
  with a link leg (gold, Sport class opened).  `BR_TOURTEST` reaches 84 of 84 events (120 of 120 with `BR_TOURTEST_ALL`).
* Save: a v1 record migrates (logged), a corrupt or truncated file starts fresh, a v2 record written by play reloads (world map shot).
* Screenshots of the world map (fresh, mid, migrated, reloaded), location screen (fresh, mid, iron, scrolled), garage, card, results, new-place page, title and race HUDs
  were looked at and reworked over two rounds.

Weak points and unverified:

* Frost and Wild is not built: its 36 events are hidden and untested against real roads (only the dev stand-ins and `BR_TOURTEST_ALL`).
* Medal targets are autopilot-derived (Old Canal Town is loose); they need playtesting with a controller.  Rival difficulty per tour position is a guess.
* `cpu3d` was only measured on a loaded dev machine (worst 1.67 ms in the loop); the Pi frame time is unverified.  Rumble cancel and text size at arm's length are unverified on hardware.
## World engine fixes

Fixes to the shared world engine after the 15 locations were reviewed.  Dev switches added: `BR_LMLOG` (landmark visibility log) and
`BR_LMSCAN=s0,s1,v0,v1` (scan which landmarks show along a stretch).

- **Fork gore.**  The ground between a branch and the spine is now built from both sides, so the gore no longer shows the sea plane.  Forks are back
  in Gull Head, Terracotta Hills, Quarry Run and Old Canal Town.
- **Connector roadsides.**  Kit rules reach route connectors (`RF_CONN`) in Marina, Gull, Terracotta, Airfield, Silo, Redrock and Cinder.
- **Inland ground.**  Inland locations have far ground shelves out to the horizon instead of the sea plane; seaside locations get a skirt down to the sea.
- **One prop extension mechanism.**  `KIT_EXT(sym, id0, span, fn)` in `world_kit.h` registers a builder in the linker section `br_kit_ext`; `kdef()`
  walks it.  The weak `kitx_frost` hook is gone (frost is a `KIT_EXT` user now).  New landmark builders live in `world_kit_land.c` (`kit_land.h`):
  Gull and Fjord lighthouse, Terracotta windmill and bell tower, Quarry cement works and excavator, Old Canal lock and mill, the four-level Stack.
  The fence is cheaper (two-sided quads and triangles).
- **Slabs, fixed at the cause.**  Horizon sheets are cut at the hill edge (Fjord, Redrock); Redrock texel density and the Fjord grey block are fixed;
  Cinder steam puffs are dithered and soft, and the Cinder ground tiles carry sparse ember veins (0.16 instead of 0.5) so slopes no longer streak.
- **Engine API (br.h, appended).**  `br_track_nearest_race` (spine and open branches only; `br_drive_respawn` uses it), per-query route preference
  (`br_track_at_pref`, `br_track_norm_pref`, `br_track_route_mask`; `br_track_route_prefer` only edits the default mask), and cars.c draws traffic
  indicators from `br_traffic_signal` (`BR_CarDraw.signal`).
- **World culling.**  The SDK keeps 8000 BG triangles and drops what is submitted last, and the world is drawn far to near, so an overfull frame lost
  the NEAR road first (baseline Skyline peaked at 8,355 triangles).  `br_track_render` now plans the frame: it counts the essentials (ground, road,
  walls, structures) and the backdrop (`br_scenery_bg_front`), drops the farthest segments only if those alone do not fit, then gives the roadside
  objects what is left, near segments first, each at its distance's detail level, else one level coarser, else none.  `tris_max` is 5,271 or less
  on all 15 layouts (baseline up to 8,355).

Known limits: the Old Canal lock, mill and the Quarry excavator are hard to see from the road (city and pit hide them; the lock is partly under water);
the Stack is dark at night; the bell tower is small.  The Airfield connector and the reverse fork autopilot were not examined by eye.  On the
15-layout AI batch, Gull Head (1 stuck + 1 wrong way, with forks on) and Old Canal Town (1 stuck, reverse) show a rare fault that the baseline did not;
the baseline faults in Fjord, Redrock, Rainforest and Cinder are unchanged.  Nothing here was run on the Pi or the touch frame.

## Final visual pass

Looked at every location every 400 m (forward, autopilot, six cars and traffic on), the garage, the world map, the location screen, card, pause, finish and result pages.  Everything below was seen in a screenshot before and after; nothing ran on the Pi or the touch frame.

**Fixed**

- **Terracotta Hills**: the bell tower is 2.3 times larger and reads from the approach.  **Quarry Run**: the excavator moved to the pit approach (s 3,600, 2.8 times size) where the road looks straight at it.  **Old Canal Town**: the lock sits 16 m from the road at double size with lantern posts and lit keeper windows; the mill has lit windows up its road face.
- **Stack Interchange**: the four-level stack is 1.45 times larger, nearer, with glowing lamp rails on every deck edge and a lit sign bar, so it reads at night.
- **Refinery Mile**: new hyperbolic cooling towers (waist, flared lip, lit inlet slots, steam cap; they take the landmark scale), tanks with two shell courses, ring bands, domed and floating roofs and a stair, a bigger three-tongue flare; the landmark towers are about twice as large.
- **Airfield Run**: hangar, light tower and tank rule on the far left of the runway straight (it was open there); the kit audit prints 0 empty stretches.  **Silo Plains**: windbreak pines, barns, houses and silos along the avenue and fields.  The river bridge (s 2,900 to 3,400) stays an open vista on purpose (the kit audit prints it).
- **Redrock Canyon**: slot-canyon wall texture repeats twice as often (texels no longer chunky close up).  **Cinder Rim**: wall veining much sparser and softer (no streaks).
- **Rainforest Spur**: birch rows, log piles and cabins mixed into the long tree rows (a small change; the canopy is still the same card).
- **Garage**: the car stands on the turntable (it floated) and is no longer clipped by the bottom bar; the unlock page car sits above its name.  **Location screen**: route names fit before the length column (`TO TERRACOTTA HILLS` no longer runs into `2.3 KM`); the selected-place strip and the pre-race card have clear line spacing.
- `BR_LMLOG=1` also prints the landmark triangle count.

**Measured** (dev machine): `make check` and `SAN=1` pass; smoke `update` 0.07 ms, `cpu3d` 0.32 ms, `tris_max` 4,248 (SAN build 0.17 / 0.89 ms, same triangles).  `BR_SWEEP=50` with rivals and traffic on (autopilot, whole lap): see the table below; track check 0 errors everywhere it was run.

**Still weak or not looked at**: boost flames, drift smoke and traffic indicators were not individually inspected (no still frame from the autopilot reaches them); reverse routes and fork sides were not re-driven this pass; the Fjord lighthouse still shows from one stretch only; the Redrock tan flat wall beside the water (s 900) is plain; Rainforest canopy cards are flat-coloured; car fronts are still blocky at garage distance.  Frame time, texture sharpness and colour on the real panel are unverified.

`BR_SWEEP=50`, rivals and traffic on, whole lap (tris max / avg, whole frame including cars): Gull Head 4,990 / 3,346, Terracotta 5,631 / 3,445, Marina 5,534 / 3,665, Quarry 4,307 / 3,035, Old Canal 4,713 / 2,696, Skyline 5,236 / 3,688, Stack 5,315 / 3,674, Refinery 5,253 / 3,389, Airfield 4,844 / 3,491, Silo 5,335 / 4,492, Glacier 5,044 / 3,789, Fjord 5,442 / 3,294, Redrock 4,849 / 3,411, Rainforest 5,754 / 3,932, Cinder 4,845 / 3,900.  The largest headless frame anywhere was 6,169 (Rainforest), well inside 10,000.  Gull Head and Terracotta were swept before the last prop edits (only the Terracotta bell tower scale touched them).
## Balance and QA

Everything below is measured headless on a desktop machine with the dev autopilot (skills 0 novice / 1 average / 2 expert) standing in for the player.
Frame time, touch feel and audio levels on the Pi are not measured. Harness: `BR_AISTATS=1` (`BR_AIS_*`, see `ai_stats.c`), event batch `BR_AIS_EVENTS=1 BR_AIS_EV=a-b`,
tunables `BR_T_<NAME>` for balance experiments (`RBUP RBUPD AGGP AGGP0 AGGP1 AGGR REVG LAPSE MIST STRAG STRAGT PACED DUELP EASEF RBD`, defaults are the shipped values).

**What changed**

* Safety net (`ai.c`): a rival without progress for 3 s, or facing the wrong way for 2.5 s, is put back on the race path (`br_drive_respawn_ahead`).
* Pack (`drive_race.c`): the odometer of a rival used to freeze while its wreck slid down the road (up to 300 m), so a rival standing next to the player read as 300 m behind; the
  rubber band and the straggler rule then fought a phantom gap. The slide now counts as travel. This was the main cause of the loose field.
* The autopilot is treated like a human in contacts (`drive_contact.c`); rivals shove rivals less (`AGGR` 0.3 to 0.15) and the player a little less (`AGGP` x0.7).
* Late events: rival pace weight `PACED` 0.055 to 0.08, rubber band eases less on high difficulty (`RBD` 0.25 to 0.5, `EASEF` 0.8 to 1.2); duel rival pace 1.055 to 1.10.
* Laps: 19 long-loop events cut by one lap (`flow_data.c`); `flow_targets.c` regenerated for all 68 roads (the 5 Frost and Wild locations included).

**Pack and contacts, 120 events, autopilot, race mode (before to after)**

| | skill 0 | skill 1 | skill 2 |
|---|---|---|---|
| field spread at finish, s | 12.7 to 4.2 | 14.1 to 4.8 | 12.4 to 5.3 |
| rivals within 30 m (2 or more), % of time | 44 to 53 | 34 to 38 | 30 to 34 |
| takedowns of rivals per race | 4.8 to 5.0 | 5.3 to 4.8 | 5.0 to 4.6 |
| rival takedowns of the player per race | 5.5 to 1.7 | 3.9 to 1.5 | 3.0 to 1.3 |
| player wrecks per race | 7.5 to 3.5 | 6.8 to 3.3 | 5.8 to 3.0 |
| race length, s | 276 to 195 | 252 to 175 | 245 to 169 |

**Difficulty curve (all modes, per region; medal = top 3 / duel win / rampage target)**

| region | novice medal % | average gold % | expert gold % | expert medal % |
|---|---|---|---|---|
| Coast (1-42) | 78 | 64 | 78 | 93 |
| Iron (43-84) | 89 | 73 | 77 | 94 |
| Frost (85-120) | 68 | 58 | 63 | 95 |

Duel win rate (player): skill 0 37 %, skill 1 69 %, skill 2 81 %. Duel pace barely moves the result (the rival is limited by traffic and wrecks, not speed).

**Faults, 25 roads (layouts 10-34), routes 0-3, both directions, skills 0-2, several seeds**: stuck 3, wrong way 0, fell 0 in over 1100 races (Rainforest 1, one link 2);
the safety net fired about 19 times (mostly Rainforest, Fjord, Cinder, Refinery). Some races ended with the player or a rival not finishing the harness's full 3-lap run
within 12 min (Fjord, Rainforest, Stack reverse); the events use fewer laps.

**Soak (ASan/UBSan build)**: all 120 events started (`BR_EVENT`), 124 event legs of all modes played to the finish with the full tick (`BR_AIS_FULL=1`), the results screen shown
for 30 events across all regions and modes: no sanitizer output, no FATAL. A complete autoplay through the menus to the results screen was not possible in the time available
(software rasterising costs 60-80 ms a frame, one race is 15+ minutes).

**Still weak**

* Race and series takedowns of rivals are 4.6-5.0 per race, below the reference 6-12 (rampage is 10-15). The expert autopilot does not hunt harder than the average one.
* The medal rule is lenient (top 3 of 6): the expert medals 93-95 % everywhere, the late-game push only shows in gold % and in the novice (68 % in Frost).
* Lap times: roads are 7-9 km and the fastest class tops out near 196 km/h, so the 125-150 s lap target cannot be reached; laps are 130-330 s. Event length was fixed with lap
  counts: races 169-195 s on average, Fjord and Rainforest still about 300 s, link routes 40-75 s by their length.
* Old Canal Town still costs the autopilot about 11 wrecks per race (narrow roads, traffic and a tight pack); the loose targets there come from the autopilot, not the road.

## Final visual pass, round 2

Every sheet was opened at 960x540 per shot (four per sheet).  Nothing ran on the Pi or the touch frame; frame time, audio and colour on the real panel are unverified.

**Effects** (`fx.c`, `cars.c`): boost jets are longer with a blue halo, orange sheath and blue-white core (`BR_FX_DEMO=boost` charges the bar for a still); drift smoke puffs are bigger and denser; wall-scrape sparks are longer streaks, 4 to 10 per tick, with a small orange light on the wall; at night each car throws a lit pool on the road ahead and a red wash behind (`br_fx_roadglow`), and lamp glows grew.  Dev switches added: `BR_FX_DEMO=boost`, `BR_CARYAW`, `BR_ART_SIGNAL`.

**Rainforest Spur**: three tree shapes (emergent umbrella giant, round broadleaf, tiered column), tree ferns, ground ferns and banana plants, fallen trunks, bushes and a stream glimpse (`KPX_FALLEN`, `KPX_BUSH`, `KPX_STREAM`); rounder lighter-topped canopies with a clumped leaf texture and a bark texture; irregular spacing.  Tris max 4,903.

**Redrock Canyon**: canyon walls use a new strata tile (varied bed heights, vertical joints, dark crevices); the dam wall is split into panels of dark rock strata with concrete piers, courses, spill gates, a parapet and stains.

**Cars**: the baked sheet has a bigger front panel (72x36) with grille, lamps and bumper; the noisy Rook patch is gone; wheels show rims.  The vehicle atlas grew (about 648k px).

**Reverse and forks**: all 15 layouts driven in reverse, alternating fork sides, a shot about every 500 m.  Fixed: the overhead gantry sign now has a plain back instead of a mirrored sign face; the map polyline of long laps is no longer cut at 96 points (Gull Head's location-screen outline).  The Fjord lighthouse moved to s 5,500 on the water side so more stretches see it.

**Still weak**: traffic indicators were not isolated in a clean still; the boost flames read mostly white-blue in the chase view (the orange sheath is thin); the stream is a thin ribbon; the impact demo frame shows no crash camera; Gull Head has a spot near the fork gore in reverse (s about 7,300) where the paved wedge and the cliff skirt look odd and was not resolved; Fjord slate walls still read as stacked masonry; the Marina and Cinder reverse passes were only skimmed.

## Final visual pass, round 3

Four shots per sheet at 960x540, all opened.  Nothing ran on the Pi or the touch frame; frame time, audio and panel colour are unverified.

- **Stack Interchange kit audit**: the six flagged stretches were really bare (a sparse skyline and lamps only).  New rules add towers, terraces, hoardings, light towers and pylons there; the audit now prints 0 empty stretches (before/after sheets stack-before-*, stack-after-*).
- **Redrock walls**: `kx_canyonwall` is now a stepped butte: a broad base, a set-back middle tier, a capped top with a different outline per tile, a summit cap stone and talus boulders at the foot; every end is a closed box.  Walls read as thick rock; the very close-up bottom row of the sheet still shows long flat wall faces where tiles line up.
- **Car fronts**: all 8 cars rendered at the default angle, front (180 deg) and front-quarter (215 deg) in the garage; no blank or smeared fronts found; grilles, lamps and rims read.  Wheel rims are visible; at 215 deg the front wheel texels are chunky.
- **Gull Head reverse gore (s about 7,300)**: the median strip between the two directions disappeared for a few metres where the profile blends from the palm avenue (median trees) into the fork road (no median), leaving a blue gap down to the sea.  the road marking pass (`world_road.c`) now keeps the median strip while the blend still has width; a thin blue sliver is still visible in one of the four after frames (s 7,290).  Before and after: gull-gore-*.png.
- **Traffic indicators**: the lamps were too small to read; they are now larger two-layer amber glows (`cars.c`).  Still frames with `BR_SHOWROOM` and `BR_ART_SIGNAL` are in indicators.png, day and night; the flash is a 2 Hz blink, so a still shows one phase only.  **Takedown camera**: four frames (gameplay, impact, cutaway on the wreck, cutaway over water) in takedown-camera.png.
- **Fjord slate** now uses the Redrock strata painter in grey-blue with a pale snow bed in the pile; **gantry piers** (all locations) are painted columns on concrete plinths with a yellow hazard band and a capping flange (`track_over.c` and `world_walls.c`).
- **Gull Head location screen** draws the whole spine (the polyline is no longer cut at 96 points); **Fjord lighthouse** is visible from the village stretch (s 4,400) and the shelf (s 5,000) in the forward direction.

### Final visual pass, round 4

- Redrock: the canyon walls and the large rock masses no longer paint over the kerb or the road. Root cause: the rock faces reached up to 10 m below the foot, and the ground is drawn first, so the part under the ground covered the near road. Faces now stop at most 3.5 m below the foot, the Redrock mass setbacks are 7 m, the stepped butte wall sits 12 m further back, is built from smaller strips, and its tiers vary per piece.
- Dev switch `BR_SIGNALHOLD=-1/1` holds one indicator lit on every car for stills; the amber lamp glow is larger. `BR_CWLOG=1` logs the canyon wall gap to the barrier.
- Frame time, touch feel, audio and panel colour are unverified on the device.
### Round 2

Same method and same caveats: desktop machine, dev autopilot as the player, nothing measured on the Pi.

**Faults, reliable table** (`BR_AIS_ROWS`; every safety-net firing is logged as `AISRECOV` with road, `s`, `d`, speed, intent, flags; a race's events are attributed to its own row).
25 roads (layouts 10-34) x routes 0-3 x both directions x skills 0-2 x 3 seeds = 864 races:

| | round 1 end | round 2 start | round 2 end |
|---|---|---|---|
| stuck (4 s without progress) | 5 | 5 | 0 |
| wrong way / fell through | 0 / 0 | 0 / 0 | 0 / 0 |
| safety-net firings (stuck + wrong way) | not counted reliably | 55 | 14 |
| races where a racer did not finish the harness run | 10 | 10 | 10 |

What the logs showed: almost every firing was a rival queued behind a pile of wrecks on a narrow road (Fjord, Rainforest and Redrock are 7.8 m wide; a wreck at the centre and one at the edge
block the road), or a rival spun round beside such a pile. Fixes: a rival queueing behind a recently wrecked car counts as a queue, not a stuck car (`ai.c`, `ai_stats.c`); a traffic wreck that a
crawling rival has queued behind for 2 s is taken away (`traffic.c`; out of the player's close view, or after 5 s in view); the net's respawn puts a rival that is near the player back 1 to 2.3 s
behind the player, ghosted, instead of ahead where it could be watched appearing (`respawn_fair`); the autopilot (the player's stand-in) reverses out of a wall after 2 s and is put back after 6 s
(before: a novice autopilot wedged against a wall on Gull Head for 450 s, which was the "did not finish" case there).
Still open: the remaining firings are the same pile-ups (the crash system keeps a wreck for up to 10 s) and a few spins; the target of under 3 firings is not met.

**Races that did not finish in 12 minutes**: not a crawling car. Fjord Shelf and Rainforest Spur have one 7.6 to 7.9 km route and a novice autopilot needs 4.5 to 5.5 min a lap, so three laps do not fit
in 12 minutes; the events run one lap. One Gull Head case was the wedged autopilot above (fixed). The "5 of 6 finished" rows (Stack reverse, Terracotta r1) are a straggler still behind when the
player finishes.

**Old Canal Town**: its 11 wrecks per race came from 2-lap races of 470 s. Per minute the autopilot wrecks 1.35 times there against 0.75 to 1.65 on the other roads (Fjord 1.65, Redrock 1.6, Cinder 1.6,
Silo 1.45, Terracotta 0.75), so it is in line and no traffic change was made there. (The whole field is above the human reference of one wreck per 93 s = 0.65 per minute: the autopilot wrecks more
than a person; its wrecks are mostly traffic hits and rival shoves.)

**Takedowns**: the expert autopilot already hunts every rival that is ahead within 55 m. Wider and faster hunting (90 m, 14 m wide, twice the rate), longer rival loss of control (x1.6, x2.2) and a tighter
pack (rubber band up to +30 %) all left race takedowns where they were (expert 8.2 to 8.9 per 3-lap race, 4.6 per 170 s event) because the expert pulls away from the pack (2 or more rivals within 30 m
only 29-34 % of the time). Not reached: 6 to 12 per event. Rampage reaches 10 to 16 (novice 10, average 15, expert 16). Rampage medals were 98-100 % for every skill, so the thresholds were raised to
what the autopilots take in 3 minutes: compact 4 / 8 / 13, sport 6 / 11 / 17, super 7 / 13 / 19 (was 1 / 3 / 5, 3 / 7 / 10, 5 / 10 / 15).

**Duels**: skill 0 39 %, skill 1 77 %, skill 2 78 % player wins (targets 25-30, 50, 75). Rival pace does not move the result: multiplying the duel rival's pace to 1.30 changed nothing (it is limited by the
cornering speed and traffic, not by its pace factor). What moved it a little: the duel rival is cleaner (mistake rate x0.25, `DUELM`) and shoves the player (`DUELA` 0.55 to 1.6): skill 0 44 to 39 %,
skill 2 85 to 78 %. Skill 1 stays high; not reached.

**Difficulty curve** (all modes, 120 events, 4 seeds): average-skill gold and novice medal by region, before and after round 2:

| region | novice medal | average gold | expert gold | expert medal |
|---|---|---|---|---|
| Coast | 78 to 75 | 64 to 73 | 78 to 77 | 93 to 93 |
| Iron | 89 to 82 | 73 to 78 | 77 to 79 | 94 to 96 |
| Frost | 68 to 72 | 58 to 61 | 63 to 59 | 95 to 88 |

The target curve (average gold 65-70 / 50-55 / 35-40, novice medal 80 / 65 / 50) is not reached: Frost is the hardest region, but gold only falls from 73-78 % to 61 %. Rival pace is not a lever (pace weight
raised x4 moved average gold by 5 points), so the curve only comes from rivals making fewer mistakes (x(1 - 0.7 d)), shoving the player more (x(0.8 + 1.2 d)), `GRAND`/`CUP`/`FINAL` events +0.06 difficulty,
and a rubber band that eases less on hard events. The results are decided mostly by the wrecks of the autopilot and of the rivals, not by speed.

**Long events**: Fjord and Rainforest races were about 300 s (one lap of the only route). Round 3 added sprint routes for both (see Round 3).

**Soak (ASan/UBSan)**: all 120 events start, 124 event legs run to the finish with the full tick, no sanitizer output, no FATAL. `make check` passes in both builds.
**Screenshots** (960x540, 4 per sheet): pack fight, takedown with a rival wreck cutaway, junction in the city, fork road, duel on Marina Mile; rivals are on the road, facing forward and not inside each
other. Not shown clearly: a fork with rivals splitting and a duel rival in view late in the race (it was behind the player).
- Round 4 follow-up: the Redrock dam wall (forward s 900-1280, right side when driven in reverse) is now set back 16 m, Redrock mass setbacks are 12 m, and rock masses beside a bend are pushed out by the worst approach along their length.

### Round 3 (Balance and QA, round 3)

All numbers: desktop machine, headless, the dev autopilot (skills 0 / 1 / 2) as the player, `BR_AISTATS` harness.  Nothing is measured on the Pi or the touch frame.

**What decided the results.** Autopilot wrecks were mostly collisions in the pack and with traffic after a shove.  Two causes: a hunting (SHOVE) driver forced its boost on whether or not the road was
free (`ai_brain.c`: forced boost now needs a free road, except in rampage), and the planner ignored traffic that was slightly faster than the car's present speed while the car wanted to go much faster
(`ai_plan.c`: such non-racers count as leaders).  Every autopilot wreck is logged (`AISPW`, with the nearest traffic car and how long ago the autopilot last shoved); `BR_AIS_PTRACE=n` dumps the
driver's last 2.5 s before a wreck.  Rival aggression toward the player is the biggest remaining source: with it and the autopilot's hunting switched off, skill 2 wrecks 0.30 per minute.

| autopilot wrecks per minute (15 locations, route 0, forward, 6 seeds) | round 2 end | round 3 end | target |
|---|---|---|---|
| skill 0 | 1.37 | 0.64 | about 1.2 (may stay) |
| skill 1 | 1.33 | 0.67 | 0.6 to 0.7 |
| skill 2 | 1.22 | 0.65 | 0.3 to 0.4 (missed) |
| rivals, self-inflicted (traffic, wall) per rival-minute | 0.31 | 0.14 to 0.15 | at or below the autopilot's own non-rival-caused wrecks (met on 14 of 15 locations, level on the 15th) |

Skill 0 wrecks as rarely as skill 1: its mistakes and lapses are absorbed by the planner, so the novice is slower rather than clumsier.  Evasive steering for skill 2 and a lower hunting rate were tried and did not lower its wrecks (removed).

**Duels** (duel rival pace in metres: it eases only when more than 60 m clear and catches up and boosts when more than 30 m behind; `DUELP` 1.20; 15 layouts, 10 seeds, 150 per skill):

| player win % | round 2 end | round 3 end | target |
|---|---|---|---|
| skill 0 | 48 | 25 | 25 to 30 |
| skill 1 | 77 | 56 | 50 |
| skill 2 | 81 | 69 | 75 |

**Rampage**: the free-road boost rule made the autopilot's rampage hunt timid (5 to 7 takedowns in 3 minutes), so in rampage mode a hunt boosts into the pack again.  Takedowns in 3 minutes (15 events,
6 seeds): skill 0 10.8, skill 1 15.1, skill 2 15.6 (a good player: 10 to 15).  Thresholds are now 5 / 10 / 17 in every class (they were 4 / 8 / 13, 6 / 11 / 17, 7 / 13 / 19, and 1 / 3 / 5, 3 / 7 / 10,
5 / 10 / 15 in the first tables).  Gold: skill 0 6 %, skill 1 42 %, skill 2 47 %; bronze 98 to 100 %.  Skill 2 gold is not "most of the time": the skills barely separate in rampage.

**Takedowns in races** (full laps, 15 layouts): 7 to 10 per race for every skill (target 6 to 12); the pack stays together (two or more rivals within 30 m: about 50 % of the time for skill 2).

**Difficulty curve** (120 events, 6 seeds; average player = skill 1; rampage counted).  The event difficulty may now be negative (rivals handicapped: more mistakes, less shoving), the region offsets in
`flow_data.c` are Coast -0.60, Iron +0.40, Frost +0.05, and mistakes and lapses scale harder with difficulty (`MISTD` 0.9, `LAPSED` 0.8):

| region | novice medal (target) | average gold (target) | expert gold | expert medal |
|---|---|---|---|---|
| Coast | 72 (80) | 63 (65 to 70) | 69 | 89 |
| Iron | 78 (65) | 67 (50 to 55) | 69 | 90 |
| Frost | 62 (50) | 44 (35 to 40) | 53 | 88 |

Before the offsets (round 2 end): Coast 62 / 48, Iron 61 / 61, Frost 48 / 40 (novice medal / average gold).  Difficulty is a weak lever: a rival's pace is capped by the rubber band and what
decides a race is wrecks and the road.  The roads differ more than the difficulty can fix (Fjord Shelf and Rainforest Spur: 17 to 29 % player wins at every difficulty from -0.3 to 0.8).

**Short routes.**  Neither loop has two roads closer than 1.5 km, so no cut-through exists; both get an open sprint (`ROUTE_LINK`), route 1: Fjord Shelf "ferry sprint" (spine 3,600 to 7,738 m, 4.3 km with
lead-in and run-out, jetty fork, bridge and hairpins) and Rainforest Spur "gorge sprint" (3,100 to 7,362 m, 4.3 km).  Track check: 0 errors, forward and reverse.  Skill 0 autopilot, 4 seeds each way: all
finished, nothing stuck; Fjord 162 to 234 s, Rainforest 160 to 293 s (two of the 16 runs, both Rainforest, over 240 s).  The ordinary races, duels and series legs of both places use them; rampage and the
hot laps keep the full lap.  The location menu lists "FERRY SPRINT 4.3 KM" and a par time of 2:27 from the regenerated `flow_targets.c`.  Contact sheets: `scratchpad/finalvis/ai/sheet_route_fjord.png`, `sheet_route_forest.png`.

**Faults, 900 races** (25 roads x all routes x both directions x skills 0 to 2 x 3 seeds, race mode, final code): stuck 0, wrong way 0 (in the table) / 2 net firings, fell through 0, one median crossing,
safety-net firings 12 (10 no progress, 2 wrong way; target under 5, **missed**; round 2 end: 14 in 864), 25 racer runs that did not finish the harness run.  Most firings are rivals on the narrow main
roads of Fjord, Rainforest, Redrock and on Terracotta.  Not investigated further.

**What still misses**
- Autopilot skill 2 wrecks 0.65 per minute (target 0.3 to 0.4); skill 0 0.64 (may stay about 1.2).
- Duels: skill 2 wins 69 % (target 75).
- Difficulty curve: Iron and Frost are 12 to 17 points too easy for average gold, the novice medal is 10 to 12 points high on Iron and Frost and 8 low on Coast.
- Rampage gold for skill 2 is 47 %, not most of the time.
- Safety-net firings 12 (target under 5).
- Skill 0 on the Rainforest sprint can exceed 240 s after wrecks (2 of 8 runs).
- Screenshots still missing on the final code: rivals splitting at a fork with both branches visible, and a duel with the rival in view ahead late in the race (the round 2 sheets stay in `finalvis/ai`);
  the junction sheet from round 2 is unchanged.


## Controllers

Boost Rivals needs a controller (USB cable or Bluetooth). Without one it shows the "connect a controller" picture with a USB cable and a Bluetooth symbol and one line from the SDK's
`pg_pad_diag()` saying what it sees: NO CONTROLLER FOUND (pair it in the menu: GAMEPAD), CONTROLLER FOUND BUT NOT READABLE (add the user to the group `input`), ONLY A SENSOR OF A CONTROLLER IS SEEN,
or CONTROLLER SEEN BUT NOT READY. The picture leaves by itself when a pad appears (the SDK rescans every 2 s). Setup and troubleshooting: `docs/pi-setup.md` section 7, `tools/pg gamepad-doctor`.

- **Any pad works.** Menus follow the first pad that presses a button; until one does, the lowest connected slot. A Bluetooth pad that lands in another slot than a USB pad seen before is simply used.
  (Driving, in `car.c`, reads the lowest connected slot: with two pads connected at once the car follows slot 0 while the menus follow whoever pressed last. One pad is the normal case.)
- **Unknown pads** that SDL has no mapping for get a generic layout from the SDK when they have 2 axes and 4 buttons (logged as "generic mapping"); the pause menu's CONTROLLER page says
  "BUTTONS GENERIC LAYOUT, SOME MAY DIFFER" then.
- **Controller chip** (`menu_pad.c`): on the title screen (bottom right) and in the pause menu (bottom, right of the boost bar): the pad's name shortened to fit, a USB plug or Bluetooth rune, and a battery
  with fill level, a bolt when charging or on the cable, and an empty outline with "?" when the level is not known. The battery is the exact kernel value when the SDK can match one, else SDL's coarse level.
- **Pause menu: CONTROLLER** opens a page with the full name, USB CABLE or BLUETOOTH, battery in percent (CHARGING / ON THE CABLE), RUMBLE YES or NO, and whether the buttons use the standard or a generic
  layout, with the USB ids. B, A or START go back.
- **Toasts** (a small slab at the top, x 315..585, clear of the race HUD plates and of the top corners; three seconds, fade, no flashing): CONNECTED, DISCONNECTED and LOW BATTERY (once when a pad drops to 15%
  or below and is not charging; it may warn again after it was charged above 25%). What is connected at start is not announced.
- **Losing the pad during a race** pauses it behind the "connect a controller" picture; when a pad is back the pause menu is up (RESUME selected), so the race never restarts under a player who is still
  reaching for the pad.
- Dev: `PG_PAD_FAKE_NAME`, `PG_PAD_FAKE_BUS=bt|usb`, `PG_PAD_FAKE_BATTERY`, `PG_PAD_FAKE_CHARGING`, `PG_PAD_FAKE_DIAG=1..4` and the script lines `pad T 0 on|off|battery N` show all of this headless
  (`docs/testing.md`), e.g. `BR_SCREEN=title` plus a script containing `pad 20 0 axis lx 0` for the chip, `BR_SCREEN=nopad PG_PAD_FAKE_DIAG=2` for the "not readable" line.

Not verified on the device: nothing here has been tried with a real controller, real Bluetooth or on the Pi.
## Crash resilience

Playtest feedback: "a single hit and you explode, everything needs to be like 10x more resilient". The player's
car now takes about ten times more punishment before it wrecks. All of it lives in `src/drive_contact.c`
(hit judgement), `src/drive_race.c` (landings and flying-wreck hits are routed through the same gate),
`src/auto.c` (dev autopilot) and `src/ai_stats.c` (an `AISRES` log line). Rival takedowns by the player still use the
old rules; only uncredited damage was hardened.

### How a hit is judged now

- **Load, then reserve.** Every hit on the player gets a load in m/s (closing speed, walls count 1.5x per m/s). Below 6 m/s
  it is a bump and costs nothing. Above that it fills a damage reserve (`load - 6`, divided by 65). The reserve drains at 0.24 per
  second. The car wrecks only when the reserve overflows.
- **Heavy hits (load 12 m/s or more)** cost speed, shake the car and start a **1.7 s grace period** in which no further
  hit can wreck it. The same grace applies after a respawn (2 s of ghost, then the grace period).
- **Catastrophic hits bypass the reserve**: near head-on at 55 m/s or more with oncoming traffic or a racer, 30 m/s square into a
  bus or truck, 42 m/s square into a wreck or stopped car, a wall at 63 degrees or more at 30 m/s or more.
- **Traffic is pushed aside.** A light traffic car hit at 7 m/s relative speed or more becomes a tumbling wreck (a punt) instead
  of a wall. The player's loss of steering after a hard shove is 0.5 s (was 1.3 s). Pin, spin and verge wrecks no longer
  apply to the player.
- **Cue.** Light smoke comes off the car while the reserve is above about half. Nothing else on the HUD.
- **Rivals** no longer wreck themselves on light traffic and wall contact; rival-on-rival and credited takedowns are unchanged.

Dev tunables (environment, read by `AI_TUNE`): `BR_T_RESS` (65), `BR_T_RESR` (0.24), `BR_T_RESW` (1.5), `BR_T_PUNT` (7),
`BR_T_OOCL` (rival shove length scale). Dev switches: `BR_AUTO_CARELESS=1` (autopilot ignores traffic and scrapes walls),
`BR_RESLOG=1` (RESHIT / RESCAT lines), `BR_RESSHOT=heavy|wall|wreck` (stop a few ticks after that kind of hit, for screenshots).

### Measured before and after (headless, dev autopilot, 15 roads, seeds as in the sweep scripts)

| Measure | Before | After | Target |
|---|---|---|---|
| Player wrecks per minute, race, skill 0 / 1 / 2 | 0.64 / 0.67 / 0.65 | 0.03 / 0.06 / 0.06 | 0.06 to 0.10 |
| Player wrecks per minute, rampage, skill 0 / 1 / 2 | 1.40 / 2.03 / 1.99 | 0.14 / 0.19 / 0.24 | |
| Careless driver wrecks per minute (skill 1) | 4.18 | 0.98 | at most about 1 per 60-90 s (0.67 to 1.0) |
| Rival self-wrecks per rival-minute, race | 0.14 to 0.16 | 0.012 to 0.014 | much lower |
| Race takedowns per race, skill 0 / 1 / 2 | 10.4 / 9.1 / 7.8 | 10.5 / 9.9 / 7.6 | 6 to 12 |
| Rampage takedowns per 3 min, skill 0 / 1 / 2 | 9.9 / 14.0 / 14.4 | 12.2 / 16.3 / 16.8 | 10 to 15 |
| Rival takedowns of the player per race, skill 0 / 1 / 2 | 3.6 / 2.9 / 2.6 | 0.17 / 0.28 / 0.32 | 0.1 to 0.3 |
| Duel win rate (150 each), skill 0 / 1 / 2 | 25 / 56 / 69 % | 23 / 62 / 75 % | 25-30 / 50 / 75 % |
| Field spread (s), race, skill 0 / 1 / 2 | 5.1 / 6.8 / 5.3 | 5.8 / 5.8 / 5.8 | about the same |

Event medals (120 events, skills 0 / 1 / 2, medal rate): race 70 / 89 / 91 % before, 73 / 91 / 89 % after; rampage 98 / 100 / 100 %
before, 97 / 98 / 100 % after; duel gold 36 / 73 / 67 % before, 42 / 75 / 88 % after (16 legs per cell, noisy).
Fault sweep (900 races over every road, route and reverse): stuck 0, wrong-way 0, "fell through" 0 before and 1 after, races with an
unfinished car 25 before and 28 after. `src/flow_targets.c` was regenerated with the new autopilot pace (hot lap medal times are a few seconds
slower because the autopilot no longer wrecks on its lap). No takedown or medal threshold needed retuning.

### Known misses and not verified

- The careless driver is at the slow edge of the target (0.98 per minute, one wreck per 61 s, instead of well inside it) and the rampage takedowns of skills 1 and 2 are
  1 to 2 above the 10 to 15 band. Duel skill 1 is at 62 % (target 50 %). Skill 2 duel is 75 %.
- The "safety net" (rivals teleported when a pile-up blocks the road) fires more often than before (about 12 to 35 in 900 races), because rivals
  now crawl in queues behind wrecks instead of wrecking. Not fixed.
- One race (Terracotta Hills, skill 2, seed 3) reports "fell through": the player's track position jumps to another strand at an overpass.
  This is a track-engine artefact, not caused by this change.
- **Nothing here was measured on the Pi or with a real controller.** Numbers come from the headless dev autopilot on a desktop
  machine; how a real driver feels, frame time and the smoke cue on the real display are unverified.
