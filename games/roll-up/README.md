# Roll Up

Roll a sticky ball around one big world. Anything smaller than the ball sticks to it and makes it grow;
bigger things are solid and bounce you off with a thud (nothing is ever lost). Start among crumbs, coins and
toy bricks on a table, then shoes, chairs and bikes, cars and trees, and finally houses and towers. After the
last big goal the ball lifts off as a little ringed planet and a new run starts with a new layout.

- **Touch:** hold a finger anywhere and the ball rolls toward it (further from the ball = faster, touching the
  ball = stop). Two fingers are fine (the oldest finger steers). Big round arrow button, bottom right = new run.
- **Controller:** left stick steers relative to the camera, right stick turns the camera, Start = new run.
  While a stick steers the controller pointer is switched off; touch keeps working.
- **Goals:** the ring bottom left fills toward the next picture (brick, duck, shoe, bike, sofa, tree, house, tower).
- **World:** 5 zones (table, carpet, backyard, street, town), ~6,750 objects from 55 types built from boxes,
  spheres, cylinders, cones and tori. Objects are generated each run; a spatial grid keeps only what is near drawn,
  with a box LOD for far/small things, alpha haze instead of fog, and a feedback-controlled triangle budget.
- **Sound:** only for events: pickup (pitch falls with object size), bump, goal, finale.

Developer helpers (environment variables, headless runs only): `ROLLUP_START=<radius>` starts at a bigger size
(e.g. 45 for the house zone, 74 for the finale), `ROLLUP_BOT=1` lets a simple bot play (logs milestones).

Not verified on the real Pi / touch frame: frame time, touch feel, audio levels, real controller input.
