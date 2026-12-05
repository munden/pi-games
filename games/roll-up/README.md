# Roll Up

Roll a sticky ball around one big world. Anything smaller than the ball sticks to it and makes it grow;
bigger things are solid and bounce you off with a thud. Start among crumbs, coins and toy bricks on a table, then
shoes, chairs and bikes, cars and trees, and finally houses and towers. After the last big goal the ball lifts off
as a little ringed planet and a new run starts with a new layout.

- **The clump:** picked-up things keep their shape and stick out of the ball, so it turns into a lumpy, spiky ball of
  stuff; the plain ball underneath disappears after the first goal and old things sink in as it grows. The clump
  bobs over its lowest lump as it rolls, things stuck on it glint, and each pickup gives a small star burst.
- **Animals:** mice, chicks, puppies, sheep, cows and elephants wander about. Once the ball is big enough to pick
  one up it trots away from the ball (never toward the child); rolled up, it wiggles on the clump and makes its
  noise (squeak, cheep, yip, baa, moo, toot).
- **Bumps:** hitting something big at speed knocks 2-3 stuck things off. They bounce away and can be rolled up again;
  the ball never shrinks.

- **Touch:** hold a finger anywhere and the ball rolls toward it (further from the ball = faster, touching the
  ball = stop). Two fingers are fine (the oldest finger steers). Big round arrow button, bottom right = new run.
- **Controller:** left stick steers relative to the camera, right stick turns the camera, Start = new run.
  While a stick steers the controller pointer is switched off; touch keeps working.
- **Goals:** the ring bottom left fills toward the next picture (brick, duck, shoe, bike, sofa, tree, house, tower).
- **World:** 5 zones (table, carpet, backyard, street, town), about 8,000 objects from 61 types (6 of them animals) built from boxes,
  spheres, cylinders, cones and tori. Objects are generated each run; a spatial grid keeps only what is near drawn,
  with a box LOD for far/small things, alpha haze instead of fog, and a feedback-controlled triangle budget.
- **Detail (maintainer decision):** Roll Up uses the raised 20,000-triangle peak budget. It aims for about 16,000
  triangles a frame (headless tests peak at about 18,100), with rounder spheres, cylinders, rings and hills and full
  models further out. If the device's frame time climbs above 11 ms it lowers that aim step by step (down to 6,000)
  and raises it again once frames are fast.
- **The clump simplifies as the run goes on (maintainer decision):** every object also has a coarse version (same
  shape and texture from coarser spheres, cylinders and rings, about 43% of the triangles). A new pickup shows its
  full model for 3 s, then the coarse one, and a box once it has sunk into the clump. The clump's triangle allowance
  starts at 7,000 and shrinks by 420 with every goal, and the plain core switches to a low-detail sphere once it is
  covered, so the ball costs less the bigger it gets and the saved triangles go to the world.
- **Camera:** low and close behind the ball, it pulls back gradually as the ball grows and a little more at each
  goal; things between the camera and the ball fade so the ball is never hidden.
- **Sound:** a short rising chirp per pickup (high for small things, low for big ones, all in C major pentatonic),
  animal voices, bump, goal and finale sounds. **Music while rolling:** an original bouncy 16-bar loop (mallet lead,
  triangle bass, soft drums, about 129 bpm) plays on the music bus while the ball rolls, fades out over about 3 s
  once it rests, and starts again from the top after a real pause.

Maintainer decisions for this game (they override the matching general rules in AGENTS.md section 3):
- Music plays while the child rolls the ball and fades out when the ball rests, so the child starts and stops it by
  playing (rule 9).
- A hard bump knocks a few stuck things off, without shrinking the ball; they can be picked up again (rule 3).
- Look and feel follow a "rolling clump" reference the maintainer supplied: genre and feel only. No characters,
  HUD art, levels, music or art style are copied from it.

Developer helpers (environment variables, headless runs only): `ROLLUP_START=<radius>` starts at a bigger size (e.g.
45 for the house zone, 74 for the finale), `ROLLUP_BOT=1` lets a simple bot play (logs milestones and the clump's
triangle use), `ROLLUP_LOOK=<animal>` (mouse, chick, puppy, sheep, cow, elephant) starts next to the first animal of
that kind.

Not verified on the real Pi / touch frame: frame time, touch feel, audio levels and how the music sounds through
HDMI, real controller input. The music and chirps were only rendered offline through the SDK mixer and checked by
level and spectrogram (no clipping, peak about -13 dBFS at the default master), not listened to.
