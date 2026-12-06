# Boost Rivals (working title): requirements and agent tasks

An original arcade racing game for the Pi Zero 2 W, played with a Bluetooth controller.
It belongs to the same genre as the mid-2000s "aggressive arcade racers" and uses the kind of mechanics
that made them fun. It is **not** a remake of any of them: no existing game's name, tracks, cars, HUD,
menus, event names, voice-over or music are copied. Everything is designed and synthesised here.

Status: plan only. Nothing is built. Items marked **DECISION** need the maintainer's answer.

## 1. What makes this genre fun (the parts we keep)

These are the requirements the game is judged against. If one is missing, the game is not done.

1. **Speed you can feel.** Low chase camera, wide field of view that widens with speed, roadside objects
   streaking past, camera shake at top speed, wind and engine rising together.
2. **Boost is earned by taking risks.** The boost bar fills from: driving in the oncoming lane, near misses
   with traffic, drifting, air time, tailgating a rival. It is spent by holding a button.
3. **Boost chains.** Burning a full bar in one go while still taking risks refills it; a skilled player
   can stay on boost for a long time. Crashing loses the bar.
4. **Knocking rivals out is the best move in the game.** Shunting a rival into a wall, into traffic or off
   the road wrecks them, gives a big boost reward and makes the bar longer for the rest of the event.
   Rivals try to do the same to the player and hold grudges.
5. **Crashes are a show, not a punishment.** Time slows, the camera cuts to the wreck, the car tumbles
   with parts flying. During the slow motion the player can still nudge the wreck with the stick to
   block a rival ("steer the wreck"). Then a fast respawn at speed, a couple of seconds lost.
6. **Traffic is the obstacle and the toy.** Ordinary cars, vans, buses and trucks in both directions.
   Small ones can be shoved from behind at speed; big ones stop you.
7. **A crash puzzle mode.** Drive into a busy junction and cause the biggest pile-up possible; after
   enough vehicles are involved the player can trigger one extra pop of the wreck and steer it. Scored.
8. **Short events, many of them.** One to three minutes each, medals (bronze, silver, gold), a map that
   opens up, and better cars as rewards.
9. **Always something happening on screen.** Rewards are announced big and loud, the music drives.

## 2. Modes

| Mode | Goal | Length |
|---|---|---|
| Race | Finish first of 6 over 2 to 3 laps (or point to point) | 2 to 3 min |
| Rampage | Wreck as many rivals as possible before the clock or your car runs out | 2 min |
| Pile-Up | One run into a junction; score = vehicles wrecked and value | 30 s |
| Hot Lap | One car, one lap, beat the medal times | 1 to 2 min |
| Duel | One rival, win the race to win their car | 2 min |

Tour: a map with about 30 events over 3 regions (coast, city at night, mountain). Medals unlock events,
gold in a region unlocks a Duel. 8 original cars in 3 classes. Progress saved with `pg_save`.

## 3. Controls

Controller (primary): left stick or d-pad steers, RT accelerates, LT brakes and reverses (tap LT while
turning to start a drift), A boosts, X looks back, Start pauses. Menus: stick or d-pad plus A and B.

**DECISION 1, touch.** `AGENTS.md` says every game works by touch. Proposal: a simple touch mode so the
game is not dead without a controller: the car accelerates by itself, touching the left or right half of
the screen steers, two fingers boosts. Menus are big touch buttons. The alternative is "controller only,
show a picture of a controller when none is connected".

## 4. Where this breaks the repo's rules for a 4-year-old

`AGENTS.md` allows the maintainer to override per game. These need an explicit yes:

- **DECISION 2.** Timers, positions, scores, medals and numbers on screen; events can be lost.
- **DECISION 3.** Fast pacing, slow-motion crash cameras, camera shake (still no full-screen flashes and
  nothing strobing faster than 3 Hz).
- **DECISION 4.** Car crashes as content. Proposal to keep it friendly: no people are ever visible, no
  fire on occupants, cars are toy-like and bounce back, wrecks fade out.
- **DECISION 5.** Music that plays through an event (stoppable from the pause menu; all synthesised).
- A short "practice" option with no rivals, no clock and no failure, for the youngest player.

## 5. Technical requirements (Pi Zero 2 W)

- Plain C, SDL2 through the SDK only, 960x540 canvas, 60 Hz fixed tick, one game directory
  `games/boost-rivals/`, no assets (everything procedural), `make check` and `SAN=1` clean.
- Budget: 6,000 triangles typical, 20,000 peak; `update + cpu3d` <= 1.5 ms on the dev machine.
  Indicative split: road and scenery 2,500, six race cars 1,500, traffic 1,200, effects and HUD 800.
- Road: a closed or open spline cut into segments, each a textured strip with kerbs, barriers and lane
  markings. Only segments within the draw distance are submitted; fog hides the far end.
- Cars: custom arcade model (not `pg_phys`): speed along the track, lateral offset, yaw, slip angle for
  drifts, simple suspension pitch and roll for looks. Collisions are oriented boxes against barriers and
  each other. This is cheap enough for 6 racers and about 12 traffic vehicles.
- Crash: on a wreck the car switches to a small rigid-body tumble (box against ground plane and
  barriers) with detachable panels as debris, a deformation scale on the mesh, and its own camera.
- No split screen in version 1 (it would double the triangle count).
- Honest limit: frame time, controller latency over Bluetooth and audio levels cannot be measured here.

## 6. SDK work needed first (done by the main session, not by game agents)

| # | Gap | Why |
|---|---|---|
| S1 | Controller input in headless touch scripts (`pad` lines: stick, trigger, button) | Without it no agent can test driving at all |
| S2 | Live pitch and volume on a looping sample voice | Engine sound must follow revs continuously |
| S3 | Controller rumble (`SDL_GameControllerRumble`) behind `pg_pad_rumble` | Crash and boost feedback; optional |
| S4 | A second, music mix bus with its own volume and a stop call | Music the pause menu can silence |

## 7. Agent tasks

All agents are Sonnet subagents directed and reviewed by the main session. Each edits only the files it
owns inside `games/boost-rivals/src/`, uses its own `BUILD=build/<task>` directory and never touches git.
The shared header `br.h` is written in phase 0 and frozen; a change to it is requested, not made.

### Phase 0: foundation (main session)
- S1 to S4 above, with unit or smoke coverage.
- `br.h`: the data model and the function each module must provide (track queries, car state, events
  such as `EV_WRECK`, `EV_NEAR_MISS`, `EV_BOOST_START`), plus a stub of every module so the game always
  builds.

### Phase 1: vertical slice (one agent, sequential)
**T1 Drive.** One coast track, one car, chase camera, steering, drift, boost bar filled by drifting and
air time, barriers, speed effects, a placeholder HUD.
Done when: a scripted controller run completes three laps headless with no stall, screenshots at low
speed, top speed and mid-drift look like a PS2-era racer, and the numbers are inside budget.
Nothing else starts until the main session has judged that the driving feels right on paper
(speed, turn rates, drift recovery times logged and reviewed).

### Phase 2: parallel (five agents, separate files)
**T2 World.** Owns `track.c`, `scenery.c`. Track description format (data tables), three regions with
two layouts each plus three Pile-Up junctions, scenery, skies, time of day, short cuts, jumps, minimap
data. Done when every layout renders within the road budget from any point and has no gaps or z-fights.

**T3 Traffic and rivals.** Owns `traffic.c`, `ai.c`. Lane traffic in both directions with four vehicle
sizes, spawning ahead and retiring behind; five rival drivers with racing line, overtaking, blocking,
shunting, grudges and rubber-banding kept honest (no teleporting in view). Done when a 20-minute headless
race sim shows rivals finishing within a set time spread, wrecking each other sometimes, and never stuck.

**T4 Crashes.** Owns `crash.c`, `debris.c`, `pileup.c`. Wreck detection and reasons (wall, traffic,
shunt), who gets the credit, slow-motion camera, steer-the-wreck, deformation, debris, respawn, and the
whole Pile-Up mode with scoring. Done when each wreck reason is shown in a scripted screenshot sequence
and a 6000-frame fuzz with constant collisions is clean under sanitizers.

**T5 Art and effects.** Owns `cars.c`, `paint.c`, `fx.c`. Eight original cars in three classes and eight
traffic vehicles (meshes of 150 to 260 triangles, painted textures, damage variants), boost flames,
sparks, tyre smoke, skid marks, speed streaks, the HUD art and reward banners. Done when a turntable
screenshot sheet of every vehicle passes review.

**T6 Audio.** Owns `audio.c`, `music.c`. Engine from a looping sample with live pitch (S2), turbo
whistle, tyre squeal tied to slip, impacts by strength, crash crunch, traffic horns passing with a pitch
drop, reward stings, and three original synthesised music tracks (one per region) that the pause menu
can stop. Done when a headless run logs every event sound firing and nothing clips at the limiter.

### Phase 3: game around the game (one agent, after phase 2 lands)
**T7 Flow.** Owns `flow.c`, `hud.c`, `save.c`, `main.c`. Title, tour map, event start and results,
medals, unlocks, car select, pause, practice option, touch mode (if DECISION 1 says so), saving.
Done when a scripted controller run goes title to map to event to results to map, and a save survives a
restart.

### Phase 4: tuning and proof (one agent plus main session)
**T8 Balance and QA.** Medal times from measured AI runs, boost economy (average bar gain per minute for
safe versus risky driving must differ by at least three times), difficulty per car class, 30-minute
soak under sanitizers, every mode screenshotted, budgets re-measured, README and manifest, icon.

## 8. Order and effort

Phase 0, then T1, then T2 to T6 together, then T7, then T8. Each phase ends with the main session
running the checks, looking at screenshots and committing. Expect several review rounds on T1 (feel) and
T4 (crash camera), which are the two things that decide whether the game is fun.

## 9. Not verifiable here

Handling feel with a real controller, Bluetooth latency, frame time on the Pi, sound levels through the
TV. The first on-device report from the maintainer after T1 matters more than any headless number.

## 10. Decisions after the plan was written (these override anything above)

- The maintainer approved an original game on these terms. It is **a normal game for adults**, not for the
  4-year-old, and **controller only: no touch mode**. Decisions 1 to 5 are settled accordingly.
- The maintainer will not test between phases. Phases run straight through; tuning comes after the first play.
  Handling values therefore live in one table per module.
- **The video study `docs/plans/boost-rivals-reference.md` is the primary reference for how the game plays.**
  Where this plan and the reference disagree about rules, numbers, pacing or structure, the reference wins.
  Where the reference is silent, say so and choose; never fill a gap from memory of any existing game.
  The originality line is unchanged: no names, tracks, cars, HUD art, wording or music are copied.
- All 22 deltas in section 12 of the reference are adopted as proposed, with these choices:
  - D6: hitting traffic always wrecks the player (as in the reference); no shoving of small vehicles.
  - D7: the junction pile-up mode is not in the reference and is dropped from version 1 (`pileup.c` stays a stub).
  - D8: follow the reference: laps of about 100 to 120 s for a mid-class car, races of 3 to 4.5 minutes.
  - D9: Rampage has a 3:00 clock only, no damage limit.
  - D10: add Elimination and a three-race points Series; Hot Lap uses a loaned faster car with unlimited boost.
  - D11: cars come from two career counters (points and wrecks) and from duels.
- Phase 1 landed as version 0.1.0. Measured against the reference it needs: boost top speed 1.30x (not 1.26x of a
  too-high base), mid-class top speed about 190 to 200 km/h without boost and about 255 with it, stronger
  mid-range acceleration, a rolling start at 80 km/h, a longer lap, a nearly constant field of view, and the
  four-step boost bar. These are assigned to the phase 2 tasks below.

### Phase 2 ownership (final)

| Task | Files | Extra duties from the reference |
|---|---|---|
| T2 World | `track.c`, `scenery.c` | several tracks from data tables; laps of 100 to 120 s; lights both sides for the speed effect; no minimap |
| T3 Traffic, rivals, car model | `traffic.c`, `ai.c`, `car.c`, `auto.c` | handling retune; car-to-car contact; the four-step boost bar and its rules; risk rewards measured as distance; rubber-band targets |
| T4 Crashes | `crash.c`, `debris.c`, `camera.c` | crash and wreck cameras with letterbox, timings from the reference, steer-the-wreck, respawn |
| T5 Art and effects | `cars.c`, `paint.c`, `fx.c` | better cars; edge blur, light streaks and sparks as the main speed effect |
| T6 Audio | `audio.c`, `music.c` | ducking during crash and wreck cameras; original music on the music bus |

`br.h` is frozen except for one marked block per task at its end. `main.c`, `hud.c`, `flow.c`, `save.c` belong to
T7 (phase 3). Each phase 2 agent works in its own git worktree and commits there; the main session merges.
