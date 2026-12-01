# Find Finn

A hidden-picture game: a huge, crowded picture, and somewhere in it one small boy in a **teal hoodie, yellow scarf and
orange beanie** (his picture sits in the card at the bottom-left). Look for him, then:

- **Touch and hold**: the picture zooms in (about 3x) around your finger. Drag while holding to look around.
- **Keep the finger still on the spot for 3 seconds**: a ring fills up; when it is full that spot is your answer.
- Found him: he jumps for joy, confetti, a little fanfare, a star for the row, then a curtain and a new picture.
- Not him: a gentle shake, the ring starts over. No penalty, no timer on screen, nothing can go wrong.
- Let go and the picture zooms back out. After 45 s a soft glow slowly narrows in on him.

Four themes rotate: beach, city market, ski slope, space station. About 500 little people per picture, decoys that
share one or two of Finn's features (never all three), one Finn. Everything is painted procedurally at the start of
each round (about 0.1 s here) into one 1920x1080 image and shown through a single texture.

Maintainer-specified exception to the house rules: this game is 2D and uses press-and-hold.
Test: `--seed 1` starts in the market with Finn at canvas (655,446); the game logs `finn_canvas=` once per round.
`test.touch` holds on a wrong spot, then on Finn, then pans, then ten fingers (`fuzz`).
