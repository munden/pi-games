# Rail Rush

An on-rails 3D arcade ride in the spirit of a light-gun cabinet, with no guns: you are a test pilot at the Robo
Academy stunt course. The camera rolls along a rail, stops behind cover, and practice targets pop up. A tap splashes a
target with paint; bots and drones wind up (warning sign, glowing hand) and lob harmless paint blobs back. Big Bolt, a
machine that stole the Golden Gear, waits at the end of area 3. Everything is painted and built at init (no assets).

## How to play
- Title: two big cards. **ARCADE**: 8 charges, 4 shield cells, a countdown per stop; hold the big DUCK button (bottom
  right) to hide behind cover and recharge; blobs can be shot out of the air. Out of shields = a friendly "AGAIN!" screen.
  **SMASH**: no reload, no duck, nothing to lose: just tap everything.
- 3 areas x 5 stops, about a minute each: harbour at sunset, neon rooftops, robot lab with the finale machine
  (three weak points open one by one). "WAIT!" while the camera travels, "ACTION!" when a stop starts, "AREA n CLEAR" after.
- Story pictures between areas (tap to skip); results show time, stars and accuracy (ARCADE) or smashed count (SMASH).
- Sound only for events: hit, pop-up cue, incoming warning, recharge, clear. A tap on nothing is silent.

## Files
- `src/levels.c`: stages as tables (camera stops, target timelines per stop) plus scenery. Add a level = add a table.
- `src/art.c`: textures, meshes, painted overlay text. `src/main.c`: rules, camera, HUD, story panels.
- `test.touch`: picks SMASH, skips the story, taps over a grid through all 3 areas, ends with 10-finger fuzz.

## Not verified on the Pi (`tested = desktop`)
Frame time on the device (desktop `update+cpu3d` is about 0.5 ms, peak about 4.6k triangles), touch feel and hit sizes
(targets are 100+ px wide on the 960x540 canvas), the difficulty curve for a 4-year-old, audio levels over HDMI.
