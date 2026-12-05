# Finger Paint

A 16-bit console paint program. Every finger paints (ten at once), in chunky pixels.

The look follows a maintainer request: a retro pixel-art paint screen, drawn in 2D instead of the 3D easel, so this
game is an exception to the PS1-style 3D rule in AGENTS.md section 4.

The game renders at native 1080p: it sets `canvas_scale = 2` in its `PG_Game`, so the SDK gives it a 1920x1080 canvas
that a 1080p display shows 1:1, with no bilinear stretch. Touch and layout still use the usual 960x540 units. All art
is painted in code at init on a 480x270 grid of art pixels and drawn with nearest scaling, so each art pixel is a sharp
4x4 block of screen pixels. The sheet is twice as fine: each paint pixel is 2x2 screen pixels, so strokes have crisp,
small stepped edges.

- **Top bar:** eight glossy paint balls. The 8th is a rainbow whose colour bands drift. The chosen ball floats up out of
  its socket, framed by corner brackets. The top corners only show things, because they belong to the parent gate:
  the current colour in a window on the left, and a painter's palette on the right.
- **Middle:** a framed white sheet.
- **Bottom bar:**
  - three brush sizes, each showing a dot of the real size in the current colour
  - a bare finger that only smudges the paint already on the paper (a dithered smear)
  - the mixing switch: new paint blends with the wet paint it crosses, so blue over yellow turns green
  - a clean sheet, wiped away by a blue squeegee
- **Buddy:** a paint-drop buddy in the bottom-right corner wears the current colour, watches the brush, blinks, and
  hops when you poke it or choose a colour.
- **Hint:** when nothing has been painted, a star scribbles across the sheet to show where to paint.
- **Sound:** only when you choose something, take a clean sheet or poke the buddy. Painting is silent.

Every control's hit area is a 96x96 px cell or larger. The tool buttons get 12 px of extra padding.

Check on the device:
- Strokes land under the finger. Run `tools/pg setup` if they don't.
- The palette balls and tool buttons are easy to hit.
- Painting with ten fingers and the big brush stays smooth.
- The pixel art is crisp, with no blur or uneven pixels. It should be, because the canvas is shown 1:1 on a 1080p display.
- The frame rate holds. The 1920x1080 canvas is four times the pixels of the usual one (about 8 MB of GPU memory).

Nothing is saved to disk.
