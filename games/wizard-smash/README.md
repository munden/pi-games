# Wizard Smash 2.0

Twelve little places, each one a real building with things inside it: a woodcutter's cottage, a market street, a
windmill, a stone watchtower, a barn, a blacksmith's forge, a wizard's library tower, a harbour boathouse, a
greenhouse, a snowy cabin, an old stone bridge with a toll hut and a castle gatehouse. Nobody lives there: only
objects get wrecked, and the things inside (tables, beds, sacks, books, anvils, chests) show up when the walls and
roofs come off.

## Playing

- **Staff button** (bottom left, a big picture of the current staff head): tap it to go to the next staff, with a
  little flip and a soft chime. Ice (snowflake), fire (flame), cut (energy blade), black hole (dark orb with a ring).
- **Ice**: tap or drag over things to freeze them. Tap a frozen thing again, or let it fall hard, and it shatters.
- **Fire**: tap to throw a fireball along the ray under your finger. It arcs, explodes, scorches and blasts pieces
  loose; the bigger pieces fracture.
- **Cut**: drag a line. On release every piece crossed by the plane through the eye and the line is really sliced in
  two (convex clip + capped faces); halves are independent bodies and can be cut again.
- **Black hole**: touch and hold to open one (drag to move it). It grows smoothly, pulls and swallows what is near
  (matter stretches along the line to the hole, glows hot, spirals in and feeds the disc) and explodes when you let go
  (a bright expanding ring and the flung matter; no full-screen flash).
- **Place button** (bottom right, house and arrow, twelve pips round it show where you are): press and hold about
  0.7 s (a ring fills) to move on to the next place. When most of a place has been wrecked it moves on by itself after
  a short sparkle. The places come in a fixed order 1..12 and loop; the current one is remembered (`pg_save`, written
  only when the place changes).

## Anti-accident rules for the two buttons

Both buttons are 96 px discs with **no hit padding**: a touch has to start inside the drawn disc.
- A touch that starts in the scene and slides onto a button does nothing. A touch that starts on a button never casts a
  spell, even if it slides off, and leaving the disc cancels a hold.
- The staff button switches only on a short tap (down and up inside the disc, within ~0.8 s). After a switch it ignores
  touches for 0.6 s.
- Both buttons are ignored while any finger is casting in the scene (a palm on the corner while the other hand plays
  does nothing) and during the fade between places.
- The place button needs the 0.7 s hold.

## How it is built

- `src/areas.c`: the twelve places as short scripts of builder calls (`wall` with door/window openings and a top plate,
  `gable_roof_x` with strips that rest on the gable walls, `oct_level` for the windmill, `shelf` with items, ...) that
  emit `Piece`s (shape, material, size, pose) and static scenery `Prop`s (far houses, trees, hills, water, sky).
- `src/main.c`: pieces become bodies. Everything is a convex polyhedron (`geom.c`): one face list drives rendering,
  collision and slicing. Own 3D rigid-body physics: vertex-in-hull contacts with a per-pair contact face, AABB
  broadphase, sequential impulses solved bottom-up with warm starting, sleeping.
- What rests on what is worked out when a place is built (and when a body goes to sleep): a sleeping body keeps up to
  three supports and wakes the moment one is broken or moving. That is why a building stands perfectly still when
  untouched and falls in a satisfying order when you break something.
- `src/hole.c`: the black hole (see below). `src/paint.c`: every texture is painted at init, per material.
- Caps: 128 bodies, 90 debris shards, 280 particles, 90 hole orbs; tiny pieces crumble. A place starts with 60-90 pieces.

### The black hole
No shaders and no screen distortion; everything is pg3d triangles and sprites:
- event horizon: a perfectly black, unlit sphere; a thin bright photon ring hugs it;
- accretion disc: three concentric annuli with a painted streaky texture (white-yellow inner edge, orange, deep red
  rim) rotating at different speeds (inner fastest), the side moving toward the viewer brighter and bluer (Doppler),
  seen at about 10 degrees so the near half crosses in front of the horizon and the far half hides behind it;
- lensing: an arch of the same colours bent over the top of the horizon and a fainter one underneath, always facing
  the camera, plus a ring-shaped bloom that is empty over the horizon, and a faint dark halo behind it all;
- matter: bodies and debris near it are stretched along the direction to the hole (non-uniform model matrix), tinted
  hot, spiral in, and feed bright orbs that circle in the disc plane; dust spirals in from far out; background stars
  and the sun/moon drift tangentially round its silhouette.

## Developer switches (environment variables, only read at start-up)

| variable | effect |
|---|---|
| `WS_AREA=1..12` | start in that place (also skips the saved place) |
| `WS_STAFF=0..3` | start with ice / fire / cut / black hole |
| `WS_WAKE=1` | start with every body awake instead of asleep (stress test; thin posts topple, roofs may slump) |
| `WS_LOG=N` | at tick N log how many pieces moved from where they were built (`WS_LOGV=1` lists them) |

Stability test of an untouched place: `WS_AREA=k WS_LOG=3595 wizard-smash --headless --frames 3600`.

## Notes for reviewers
- Sound only on events (spells, freeze, shatter, slice, explosions, rate-limited impacts, the staff chime).
- No network, no files except the tiny `area` save. Nothing is spawned per frame; all meshes and textures are made in
  `init`. Place changes allocate/free two ground meshes (not per frame).
- Verified headless only (`make check`, ASan/UBSan fuzz). Frame time, touch feel, audio levels and how the 96 px buttons
  feel under a real hand are unverified on the Pi and the touch frame.
