# Castle Wall

You stand on top of a castle wall at sunset and hold the line: goblins, shield bearers, trolls, battering-ram crews,
giants and siege towers march in from the forest. Swipe up to lob rocks and bombs at them. Endless waves, a boss
every 5th wave, best score saved.

- **Throw**: swipe up. Where the swipe points aims (the landing ring shows where it will fall), a longer and faster
  swipe throws farther (power = 55% swipe length + 45% peak speed; a tiny swipe drops the rock at the foot of the wall).
  The throw happens when the finger lifts; up to 10 fingers can throw at once.
- **Ammo**: big buttons in the bottom corners: rocks (unlimited, small splash) and bombs (stock of 6, one comes back
  every 18 s, every 8th kill in a chain earns one, +1 per wave; big blast, knocks enemies flying).
- **Wall**: enemies that reach the foot pile up and smash it. Health bar and wall icon are at the top; merlons crumble
  as it weakens; 12 health is repaired between waves. At zero the wall collapses: results screen with score, wave,
  best, NEW BEST and a big play-again button.
- **Controller (optional)**: left stick aims, hold A or right trigger to charge power, release to throw; X/LB rocks,
  B/RB bombs; A restarts on the results screen.

Tuning (enemy table, wave budget, boss list, throw mapping, wall and ammo numbers): `src/tuning.h`.
Models are tables of parts in `src/main.c`; textures and icons are painted in `src/paint.c`.
`-DCW_START_WAVE=12` (EXTRA_CFLAGS) starts late for performance tests. Saves: `pg_save("best")` on game over only.

Verified headless only (`make check`, `make check SAN=1`, screenshots). Not verified on the Pi / touch frame: frame time,
how the swipe-to-distance mapping feels under real fingers, audio loudness.
