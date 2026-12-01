# Wizard Smash

First-person wizard in a ruined moonlit courtyard. Crates, barrels, pillars, obelisks, urns, crystals,
pumpkins, brick walls and a rickety wooden tower are all there to be wrecked. Nobody gets hurt: only objects.

Pick a staff from the rack at the bottom (pictures only), then touch the scene:

- **Ice** (snowflake): tap or drag over things to freeze them. Tap a frozen thing again, or let it fall hard, and it shatters.
- **Fire** (flame): tap to throw a fireball along the ray under your finger. It arcs, explodes, scorches and blasts things apart.
- **Cut** (slash): drag a line. On release every object crossed by the plane through the eye and the line is really
  sliced in two (convex clip + capped faces); halves are independent bodies, slide off and can be cut again.
- **Black hole** (spiral): touch and hold to open one (drag to move it). It grows, pulls everything in. Let go to explode it.
- **Build** button (bricks and arrow, bottom right): new arrangement. It also rebuilds by itself when most is destroyed.

Notes for reviewers
- Everything is a convex polyhedron (`geom.c`): one face list drives rendering, collision and slicing.
- Own 3D rigid-body physics (`main.c`): vertex-in-convex contacts, sequential impulses, sleeping, speed/NaN guards.
- Caps: 96 bodies, 90 debris shards, 280 particles; tiny pieces crumble. Textures are all painted in `paint.c`.
- Sound only on events (spells, freeze, shatter, slice, explosions, rate-limited impacts).
- Verified headless only (`make check`, ASan/UBSan fuzz). Frame time, touch feel and audio levels are unverified on the Pi.
