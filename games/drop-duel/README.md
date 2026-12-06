# Drop Duel

Two falling-piece puzzles for one player or two side by side, played with game controllers. The timing
follows the late-80s home-console versions of the genre. This is a maintainer-declared adult game
(`AGENTS.md` section 3a): it has text, scores and losing, and it does not respond to touch. With no
controller connected, the title screen shows a picture asking for one.

## Modes

**BLOCKS**: a 10x20 well and four-cell pieces. Fill rows to clear them.
- Gravity in frames per row by level: 48 43 38 33 28 23 18 13 8 6, then 5 (levels 10-12), 4 (13-15),
  3 (16-18), 2 (19-28), 1 (29+).
- Auto-repeat: 16 frames before the first repeat, then one move every 6 frames. The counter carries over
  to the next piece, is not charged during entry delay or line clears, and is set full when a tapped move
  is blocked.
- Soft drop is 1 row per 2 frames and needs a fresh press of down for each piece. There is no hard drop,
  no hold piece, no lock delay and no wall kicks. Rotation is right-handed and one next piece is shown.
- Entry delay is 10 to 18 frames depending on how high the piece locked; a line clear takes 18 more frames.
- Randomizer: roll 0-7, and if that gives 7 or the previous piece, roll once more over 0-6.
- Scoring: 40 / 100 / 300 / 1200 x (level + 1), plus 1 point per row of soft drop. Starting at level L, the
  first level-up comes at min(10L + 10, max(100, 10L - 50)) lines, then one every 10 lines. Start levels
  0-19 are available.
- Versus: clearing 2 / 3 / 4 rows sends 1 / 2 / 4 rows of junk with one gap; your own clears cancel
  junk that is on its way in first. Both players get the same piece sequence.

**GERMS**: an 8x16 tank seeded with germs in three colours. Drop two-colour capsules and line up four or
more of one colour in a row or column. Clear every germ to finish the stage.
- 4 x (level + 1) germs (84 at most) for levels 0-20. They sit in the bottom 10 rows (11 / 12 / 13 rows at
  levels 15+ / 17+ / 19+), and no germ shares its colour with the germ two cells away in any direction.
- Capsules come from a 128-long sequence that both players share. A capsule turns inside a 2x2 box whose
  bottom-left cell stays filled; turning flat against something on the right kicks it one cell left.
- Gravity uses an 81-entry frames-per-row table starting at entry 15 / 25 / 31 (LOW 40 / MED 20 /
  HI 14 frames). Every 10th capsule makes it one step faster, at most 49 times. Loose halves fall 4 rows a
  second.
- Scoring: each germ in one turn is worth double the one before (100, 200 ... 3200), x2 at MED, x3 at HI.
- Versus: a turn with two or more matches drops that many single halves (up to 4) into the other tank,
  in the colours you cleared. The first player to clear all their germs wins the round.

Versus matches go to whoever wins 3 rounds first; each player picks their own level (and speed in
GERMS), so a stronger player can give a handicap. Solo play keeps one best score per mode.

## Controls

| | |
|---|---|
| d-pad / left stick | move; down drops faster |
| B or Y | turn clockwise |
| A or X | turn counter-clockwise |
| START | pause: continue, music on/off, quit to menu (boards are hidden while paused) |
| START + BACK, held 2 s | leave the game (handled by the SDK) |

In menus: up/down choose, left/right change, A selects, B goes back. After 15 s on the title screen, a
computer-played demo runs (versus, alternating modes); press START to stop it.

## Files

- `src/blocks.c`, `src/germs.c`: the rules, independent of drawing (they report sounds and sparks through
  `dd.h`).
- `src/ai.c`: the demo player.
- `src/draw.c`: textures, tile, capsule and panel meshes, the room, germ sprites, the logo.
- `src/sound.c`: effects and three original chiptune loops on the music bus.
- `src/main.c`: menus, player setup, match flow, pause, HUD.

## Not verified

Frame time on the Pi Zero 2 W, controller latency over Bluetooth, how the SDK maps a particular
controller's buttons, and audio levels have only been checked headless on a desktop. The timing tables
come from published documentation of the original games and have not been compared frame-by-frame
against the real games.
