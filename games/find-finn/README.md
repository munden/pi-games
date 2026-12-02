# Find Finn

A hidden-picture game: a huge, crowded picture, and somewhere in it one small boy in a **long-sleeved orange-and-cream
striped shirt**, a plain **teal beanie**, jeans, lime-green trainers and a **mustard backpack** (his picture sits in the
card at the bottom-left). Look for him, then:

- **Touch and hold**: the picture zooms in (about 3x) around your finger. Drag while holding to look around.
- **Keep the finger still on the spot for 3 seconds**: a ring fills up; when it is full that spot is your answer.
- Found him: he jumps for joy (laughing, arms up), confetti, a little fanfare, a star for the row, then a curtain and a new picture.
- Not him: a gentle shake, the ring starts over. No penalty, no timer on screen, nothing can go wrong.
- Let go and the picture zooms back out. After 45 s a soft glow slowly narrows in on him.

Four themes rotate: beach, city market, ski slope, space station. About 460 little people per picture (400 on the station),
every one a drawn character, and one Finn. Everything is painted procedurally at the start of each round (about 0.2 s on a
laptop) into one 1920x1080 image and shown through a single texture.

## The people

Nobody is a circle on a box. Heads are curved silhouettes (six face shapes with jaw, cheeks, chin, ears and neck, four
noses, four eye styles, eight expressions, three brow styles, glasses, beards, moustaches, freckles, earrings); bodies are
tapered polygons with shoulders, waist, hips and limbs that bend at elbows and knees.

| | |
|---|---|
| Body types (10) | average, tall and slim, broad, short and stocky, round, child, elderly (stooped), athletic, curvy, toddler |
| Poses (12, left or right facing) | stand, walk, wave, sit, carry a crate, point, run, dance, arms crossed, look up, cheer, hands on hips |
| Hair (17) | bald, crop, side part, fringe, bob, long, ponytail, pigtails, bun, braids, afro, mohawk, curls, spiky, tufts, centre-parted, buzz cut; 12 colours (3 dyed) |
| Hats (15) | none, beanie, bobble hat, cap, sun hat, top hat, party cone, ski helmet with goggles, chef's toque, hard hat, beret, headband, space bubble helmet, bucket hat, ear muffs |
| Garments (14) | T-shirt, collared shirt, hoodie, dress, top and skirt, dungarees, coat, jumper, sundress, swimwear, ski suit, space suit, apron, coverall; trousers, shorts, tights or bare legs; five kinds of shoes, skis and poles, backpacks, scarves, gloves |
| Patterns (14) | solid, horizontal stripes, vertical stripes, diagonal stripes, polka dots, checks, plaid, zigzag, flowers, stars, colour blocks, argyle, tie-dye swirls, wavy stripes; three sizes, 33-colour palette |

Patterns are filled through the garment's silhouette and follow the cloth: stripes run across the sleeves and down the
torso, a light side and a shadow side give the folds, and every person has a contact shadow.

Every person in a picture is **unique**: each one carries a 64-bit signature over all of the choices above, and the scene
re-rolls anybody whose signature, or whose outfit (garment x pattern x palette x hat x bottoms), was already used. The game logs once
per round `people=N distinct_signatures=N distinct_outfits=N`. The choice space is far beyond billions, so a re-roll is rare.

## Finn and his decoys

Finn's orange-and-cream horizontal stripes are his alone: no other person gets orange in any horizontal, wavy, zigzag,
diagonal or argyle stripe (checked over 800,000 generated people). Decoys share one or two of his features and never
the whole set: a plain orange shirt, vertical orange stripes, blue or green horizontal stripes, a plain teal beanie, his
auburn tufty hair, a mustard backpack, lime trainers. A few are placed right around him, and nobody stands in front of his shirt.

The Wally/Waldo look (red-and-white stripes, bobble hat, round glasses, cane) is deliberately not used.

Maintainer-specified exception to the house rules: this game is 2D and uses press-and-hold.
Test: `--seed 1` starts in the market with Finn at canvas (655,443); the game logs `finn_canvas=` and his hit `box=` once per round.
The hit area is Finn's drawn silhouette (bounding box) plus 9 scene px.
`test.touch` holds on a wrong spot, then on Finn, then pans, then ten fingers (`fuzz`). `icon.touch` holds on Finn until he is found and
the icon catches his jump.
