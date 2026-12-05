# Playbox 2.0 - the machine room

A world three screens wide and two high: six zones of machinery that is already running when the child walks up.
Balls ride conveyor belts across the room, drop through a chute, ride more belts to a lift and are carried back to the
top, forever. The child adds toys, sand, ramps and gadgets, taps the big trigger machines and moves the view.

## The room (world x 0..2880, y 0..890; one screen shows 960 x 440)

| | A (left) | B (middle) | C (right) |
|---|---|---|---|
| **upper** | ball dispensers in the ceiling, a funnel, plinko pegs, a xylophone staircase (the lift's exit), **hatch** (tap: a load of balls) | paddle wheel, seesaw, two swinging gates, two dispensers, big **button** (tap: belts reverse and fans blow harder for 8 s) | pinball bumpers that kick and light up, a hop pad in the belt, a dispenser, a **drum** (tap: balls pop up) |
| **lower** | the lift pit, a hop pad under three bells, a fan vent, the balloon **pump** (tap: balloons) | hanging chimes over a hop pad, a fan vent, the **cannon** (tap: a ball flies across the room) | two fan vents, the **rocket** (tap: lifts off, parachutes back), baffles under the chute |

Belts on the upper deck run right, belts on the floor run left; the lift on the far left carries anything (also the
child's toys) up and out onto the stairs. Fixed machines are not erasable and survive the Bin.
Each zone has its own colour, wall pictogram (balls, cog, star bumper, lift arrows, note, fan) and light pool.

## Tray (bottom, 9 big buttons; tap the selected tool again to change its kind, the picture changes)

- **Balls**: heavy steel / bouncy rubber / light beach ball. **Blocks**: crate / domino slab / wheel / toy car (rolls).
- **Sand**: pours coloured grains that pile on machines and ramps (a falling-sand grid over the whole room, only the
  16x16-cell chunks that are moving are simulated).
- **Draw**: your finger lays down solid ramps. **Balloons**: float up and lift what they bump; tap one to pop it.
- **Gadgets**: fan, trampoline, bumper, spinner, magnet (pulls steel balls, lets go every few seconds), popper (a
  friendly spring puff that shoves nearby things away). At most 14, the oldest fades.
- **Hand**: grab and fling a toy; dragging on empty space pans the view (with a little inertia). **Eraser**, **Bin**
  (clears everything the child added and resets the machines to the lively default).

## Moving the view

Hand tool: drag on empty space. Everyone: the big round arrow tabs, left and right edge (hidden at the room's ends) and
one elevator tab at the top centre (arrow up on the lower level, down on the upper level; the direction is fixed when the
finger lands). The view glides, eased and speed-capped. A small map top left shows the zones, the toys and the view.

## Rules of thumb

No text, no score, no game over, no timers. Sound only for events in the world (chimes, bumpers, pads, cannon, pops).
Nothing flashes; the glows pulse slower than 3 Hz.

## Development

- Env switches: `PB_VIEW=x,y` start camera (world px under the screen centre, x 480..2400, y 120..625; zone centres are
  480/1440/2400 and 625 upper, 120 lower), `PB_STAT=1` log body counts and lift traffic every 1000 ticks, `PB_SLOW=1`
  behave as if the device is struggling (no spawning), `PB_CHECK=1` log how far the touch mapping is from `pg3d_plane_z`.
- Headless `frame_slow()` ignores the software-rasteriser frame time (it is not a Pi number); on the device it is
  `pg_frame_ms() > 12`.
- Tray buttons sit at y=488, x = 56 + 106 i. Edge tabs: left (46,215), right (914,215), elevator (480,52).

Sources: `main.c` (game, tools, camera, toys), `world.c` (the room and its machines), `sand.c` (falling sand), `art.c`
(painted textures). Tested on desktop only (headless). Frame time, touch feel and audio level are unverified on the Pi.
