# Iron Vanguard — Alien Siege

A 16-bit style run-and-gun for touch screens, made for a Raspberry Pi with a touch display. You can play alone or with two people on the same screen.

It is plain HTML5 canvas and JavaScript, with no build step and no dependencies. All the art and music are generated in code when the game starts.

## Running it

Open `index.html` in a browser.

On a Raspberry Pi, run it full screen in kiosk mode:

```bash
chromium-browser --kiosk --noerrdialogs --disable-pinch --overscroll-history-navigation=0 "file://$HOME/pi-games/iron-vanguard/index.html"
```

On newer Raspberry Pi OS the binary is `chromium` instead of `chromium-browser`.

Any screen size works. The game renders at 224 pixels high, widens to fit the display's aspect ratio, and scales up with crisp pixels.

## Controls

### Touch

| Mode | Layout |
|------|--------|
| 1 player | Move with the floating stick on the left half. Use the FIRE and JUMP buttons on the right. |
| 2 players | A dotted line splits the screen down the middle. Player 1 (blue) uses the left half and player 2 (red) uses the right half. Each half has its own stick, FIRE and JUMP. |

- The stick appears wherever your thumb lands in your zone.
- Hold FIRE for auto-fire.
- Press between FIRE and JUMP to hit both at once.
- Hold down and press JUMP to drop through a ledge.
- Hold down without moving to go prone.
- The ⏸ button at the top centre pauses the game.
- If one player runs out of lives, they can tap their half to rejoin.

### Keyboard

| | Move | Fire | Jump |
|---|---|---|---|
| Player 1 | WASD | F or J | G, K or Space |
| Player 2 | Arrow keys | `,` or X | `.` or Z |

- Esc, P or Enter pauses.
- M mutes.
- On the title screen, 1 or 2 starts a game.

### Gamepads

Standard gamepads work: the first pad controls player 1 and the second controls player 2. A or B jumps. X, Y or the right shoulder buttons fire. Start pauses.

## Gameplay

- **Stage 1, Burning City**:
  - Fight through a ruined city.
  - An assault tank blocks the road halfway.
  - The Siege Walker waits at the end. Knock out its cannon arm, then fire diagonally at its red core while the shutters are open.
- **Stage 2, Hive Depths**:
  - Fight through an organic cave with acid pits, egg clutches and spawning nests.
  - The Hive Queen waits at the end. Her head takes extra damage. Go prone when she swoops.
- Weapon pods fly across the screen. Shoot one open to grab a weapon:
  - **S** spread
  - **L** laser
  - **F** flame
  - **H** homing missiles
  - **B** shield, which blocks hits for a short time
- You get an extra life at 20,000 points, at 50,000, and then every 50,000.
- After the Hive Queen, the game loops back to stage 1 at a higher difficulty.

## Files

| File | Contents |
|------|----------|
| `js/core.js` | Helpers, the pixel painter, sprite class and bitmap font |
| `js/audio.js` | WebAudio sound effects and the chiptune sequencer |
| `js/sprites.js` | Procedural sprite generation |
| `js/input.js` | Multi-touch split zones, keyboard and gamepad input |
| `js/levels.js` | Tile maps, backgrounds, props and stage layouts |
| `js/entities.js` | Players, bullets, pickups and effects |
| `js/enemies.js` | Regular enemies and the tank mid-boss |
| `js/bosses.js` | The Siege Walker and the Hive Queen |
| `js/game.js` | State machine, camera, collisions, HUD and screens |

Debug URL parameters let you jump ahead: `index.html?p=2&s=2&x=2800&god=1` starts a 2-player game on stage 2 near the boss, with invulnerability on.
