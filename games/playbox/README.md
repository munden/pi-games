# Playbox

One big workshop sandbox that replaces six small toys: pick a tool in the tray at the bottom,
then touch the play area above it.

- **Balls / Blocks**: drop them where you touch (hold to keep dropping). Oldest ones fade away at a cap.
- **Sand**: pours coloured grains that pile on the floor and on drawn ramps and flow around them.
- **Draw**: your finger lays down solid ramps; a tap makes a little shelf.
- **Balloons**: float up and lift what they bump; tap a balloon to pop it.
- **Hand**: grab any toy and fling it. **Eraser**: rub things (and sand) away.
- **Bin**: wipes everything at once.

Look: a dark sci-fi workshop in 3D (textured, lit, soft shadows), sand as a lit grid drawn between wall and toys.
Sound only for real events: impacts (by speed, rate-limited), pops, clear, one quiet tap on tool change.

Sources: `main.c` (game, physics, scene), `sand.c` (falling-sand grid), `art.c` (painted textures).
Tested on desktop only (headless). Frame time, touch feel and audio level are unverified on the Pi.
