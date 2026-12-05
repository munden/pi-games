# Angry Balls

A side-view physics game: grumpy balls are fired from a cannon at robots and blobs sitting in wobbly towers.
2D on purpose (maintainer-specified); everything is painted procedurally into one sprite atlas.

- **Shoot**: swipe a finger from left to right, anywhere. The direction of the swipe aims, a faster or longer
  swipe shoots harder, and a dotted path shows the shot while the finger moves. Swipes to the left do nothing.
  Only the first finger aims, extra fingers are ignored.
- **Tap** while a ball flies for its special (each ball is used once):
  Rowdy (red) speed boost, Trio (blue) splits in three, Chunk (purple) heavy slam down, Boomer (orange) small blast.
- Wood cracks and breaks, stone is tough, glass shatters. Enemies pop into stars and parts when hit hard or crushed.
- Pop every enemy for 1-3 stars (fewer balls = more stars); the next level starts by itself. Out of balls:
  the level reloads. Bottom right: grid = level select (cleared levels + the next one), arrow = retry.
- 10 levels in `src/levels.h` (data tables, add a row to add a level). Queue of balls is at the bottom left.

Dev helpers (env vars, headless only): `AB_LEVEL=n` start on level n with all unlocked, `AB_SELECT=1` open the
level select, `AB_DEBUG=1` log fire/settle/clear, `AB_DEBUG=1 AB_FAST=1` skip drawing for balance runs.

Not verified on the real device: frame time, touch feel (swipe thresholds), audio levels.
