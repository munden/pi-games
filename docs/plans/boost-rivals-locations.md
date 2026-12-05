# Boost Rivals: location and world-detail study

Companion to `docs/plans/boost-rivals-reference.md` (mechanics) and `docs/plans/boost-rivals.md` (plan).
This file is about **places**: how big the reference world is, what its locations are made of, what we lack,
and an original, larger world for our game.

**Scope and the line we hold.** Same rule as the mechanics reference. This study records how the reference world is
*built and paced*: structure, counts, road types, set-piece kinds, roadside density, lap times. It names nothing
protected: no place names, event names, brands, signage text, car names, or layouts to copy. Places are described in
neutral words ("lakeside mountain town", "downtown financial district"). Builders take the **variety and density**,
not the layouts. Section 5 is an original world.

**Sources and method.**
- The 73 min capture (1280x720, 60 fps), all ten driving events (about 46 min) read as contact sheets at 1 frame per
  4 s (every driving second is within 2 s of a sampled frame), plus 640x360 stills of every distinct place and set
  piece, plus every region, location-map and event-list screen (2:20 to 2:44, 10:30 to 11:20, 16:54 to 17:30,
  20:54 to 21:32, 23:20 to 24:00, 38:45 to 39:20, 56:36 to 58:30, 1:00:25 to 1:01:47, 1:05:24 to 1:07:52).
- Our side: `games/boost-rivals/README.md` "World (T2)", `world_tracks.c`, and the screenshots `t0..t5_*.png` in the
  scratchpad `vis-world/final/`.

**Confidence markers** (as in the mechanics reference): **[read]** read from an on-screen number or label;
**[meas]** measured from frame timing; **[est]** estimated by eye or by arithmetic from speed x time. Video times are
`m:ss` of the capture. Metres are derived as speed x time, with the speed read from the speedometer (mph there, we
convert: 100 mph = 44.7 m/s = 161 km/h). Nothing about width in metres can be read directly; widths are in lanes.

**One caveat that matters for every colour statement.** The sky is black in every driving frame of the capture
(already noted in the mechanics reference, 9.3). The loading-screen cards in the same capture show the same game
world with blue daytime sky (a hotel and palm waterfront, a green forest road), a sunset suspension bridge, and
a cloudy mountain road. So the world was authored for several times of day, and the capture shows only the night-like
render. Everything below that says "night" means "as captured". Our proposal chooses times of day freely (section 5).

---

## 0. The short answer for the world builders

The owner is right that our world feels small. But it is **not mainly a matter of lap length**. The reference laps
are 5 to 10 km (one long route about 11 km, one about 18 km); ours are about 6 km. What the reference has and we lack:

1. **Many different road types** inside one lap: town street with junctions, forest road, rock tunnel, steel truss
   bridge, elevated-railway underpass, boulevard, motorway, container-port lane, snow motorway. Ours is one 4-lane
   road with a different coat of paint.
2. **Enclosure and verticality**: in the city the road is a canyon (towers, an elevated railway overhead, skybridges,
   girder bridges across the road). In the mountains it is cuttings, rock faces, cliffs, peaks behind. Ours has
   a low wall of alpha-cut tiles on a flat ground.
3. **Places that are recognisable**: each location has 3 to 5 signature set pieces that you remember by name
   ("the truss bridge before the town", "the long tunnel with the green arrows").
4. **Routes that are not one closed loop**: long single-lap routes of 3 to 4 minutes, point-to-point routes that
   link two locations, and several routes per location.
5. **Density**: street furniture every few metres, repeated rhythm objects (chevron boards, cones, lamp posts,
   hazard-striped barrier ends), traffic of seven vehicle sizes, parked vehicles, billboards.
6. **A world map that reads as a world**: three regions, about 18 numbered locations, each shown as an aerial
   photograph with its route drawn on it.

Section 4 ranks these by value. Section 5 proposes 15 locations in three regions that deliver them.

---

## 1. World structure as shown

### 1.1 Regions, locations, events [read unless marked]

| Level | What is shown | Count |
|---|---|---|
| Regions | A globe with three selectable regions, a medal counter under each (events completed / events in region) | 3 |
| Events per region | Region A 0/55, region B 0/70, region C 0/48; total 173 (2:24, 20:55, 56:55) | 55 / 70 / 48 |
| Locations per region | A numbered pin per location on an aerial map. Region A shows pins 1, 3, 4, 5, 6 and a "special" pin (2:30, 10:40, 16:55, 39:00). Region B shows pin 9 (58:00). Region C shows pin 18 (1:00:30 and 21:20). Pin numbers run across regions, so the world holds **about 18 numbered locations, roughly 6 per region** [est: numbers 9 and 18 are the only ones seen outside region A] | ~6 |
| Events per location | The event list of a location has 4 to 6 rows at the time of viewing: location 1: 4 rows; location 2: 6 rows; location 3: 4 rows; location 4: 4 rows; region B location: 4 rows; region C location: 5 rows. More rows appear as events unlock [est] | 4 to 6 at a time |
| Events per location, average | 173 events / about 18 locations | **about 9.6** [est] |
| Routes per location | The map of a location draws **one closed route outline** with a start flag and two diamond icons (the junction-puzzle mode spots, never played). The event list has two "preview lap" rows at one location, which suggests at least two route variants there. The series (3 races) runs on **three different routes**, two of them outside the location it sits at | 1 drawn, 2 or more used |

Routes seen driven (ten events), grouped by what they are:

| Id | Where | Events that used it | Shape |
|---|---|---|---|
| V1 | lakeside mountain town loop | race 2 laps (5:22), series race 1 (24:13), elimination 5 laps (45:47, 48:00) | closed loop, ~95 to 105 s |
| V2 | downtown financial district loop | rampage (11:22), race 3 laps (39:27), rampage (1:01:48) | closed loop, ~85 to 105 s |
| V3 | waterfront resort boulevard loop | duel 1 lap (17:44) | closed loop, 118.6 s |
| V4 | east-Asian container port and high-rise district | special hot lap (21:35) | closed loop, ~82 s at 190 mph |
| V5 | long link route from the downtown to the mountain town | series race 2 (28:27) | **point to point**, no lap counter on the HUD, 176.9 s |
| V6 | city, waterfront and hill route | series race 3, 2 laps (31:58) | closed loop, ~110 s |
| V7 | alpine motorway and snow pass to a stone old town | special hot lap (58:33) | one long lap, 111.6 s at 190 mph |
| V8 | long coastal-mountain duel route | duel 1 lap (1:07:53) | one very long lap, 252.8 s |

So 10 events used **8 distinct routes**. V1 was reused three times, V2 three times. Nothing was run in reverse
in the capture [read: every repeated route starts at the same place in the same direction]. Whether reverse variants
exist is **not visible** (section 6).

### 1.2 How locations are presented on the map

- **Region screen** (2:24, 20:55, 56:55): a rotating wireframe-and-satellite globe, the selected region lit and
  zoomed. Three names stacked at the right; "new" tag on a region that just opened. Two medal counters at the bottom:
  this region and the world. Only region A is open at the start. Regions B and C each opened for **one invited
  special event** (after the duel at 19:55 and the elimination win at 56:55), shown as a rotating globe card with a
  congratulations line, a long time before their normal events.
- **Location map** (2:30, 10:40, 16:55, 24:00, 39:00): a full-screen satellite photograph of the region, zoom-in
  animation, route shields (small motorway-style number plates) as pins, a "new" tag on new pins, a special-event
  pin drawn as a gold diamond with an "S". Selecting a pin flies to it; a small pop-up names it and counts
  its available events and medals ("2 events available", medal count 1/2).
- **Event list** (2:30 to 2:44, 10:40, 17:00): the photograph zooms to the location, a **white route outline** is drawn
  on it with a chequered start flag, and two orange diamond icons mark the puzzle-mode spots on the route. Right side:
  a list of 4 to 6 rows with the event kind and a medal icon each. The footer scrolls one hint line ("a bronze unlocks
  new events, gold in all race events unlocks the specials").
- The route outlines drawn on the aerial map are **plausible, not exact**. Lake location: a loop round a lake and
  its cove. Downtown: a rectangular loop through blocks. Waterfront: a loop along a bay and through a resort quarter.
  Region B special location: a long loop from a coastal city up through a snow-streaked ridge and back. Region C:
  a loop round a harbour peninsula (shipyards, island hill, docks).

### 1.3 How locations unlock

| When | Trigger | What opened |
|---|---|---|
| start | none | region A, location 1 (lake town): race, series, elimination, special (4 rows) |
| 9:20 | gold in the first race | 3 new events: location 2 (downtown, 6 rows) appears with a "new" tag |
| 16:55 | rampage done | location 3 (waterfront, 4 rows) |
| 19:55 | duel won | region C special event ("invited"), then the region C pin; 2 events more at location 3 |
| 36:07 | series gold | muscle class and its series (at location 1), another event |
| 44:07 | race 3 laps | 2 new events (location 4, mountain parkway, 4 rows) |
| 56:55 | elimination gold | 2 new events, region B special event invitation |
| 1:05:55 | rampage | next tier |

Pattern: **a new place opens after roughly every second event**; the player sees a new map pin ("new" tag) every
3 to 8 minutes of play. Locations are never locked by a medal count shown as a number; they simply appear.

### 1.4 Route statistics [meas]

| Id | Time | Mean speed [est] | Length [est] |
|---|---|---|---|
| V1 | best lap 1:34.4 to 1:41.0 [read]; lap 1 of race 1 took ~125 s with a crash and 3 cutaways | 145 mph (65 m/s) | **6.2 to 6.6 km** |
| V2 | lap 1 of race 3: 1:48 with 2 crashes (41:15.5); best lap read "..:21.08" so ~1:21 | 140 mph (62.6 m/s) | **5.1 to 5.6 km** |
| V3 | 1:58.60 [read] | 145 mph | **7.7 km** |
| V4 | 1:21.94 [read] with 2 crashes (+10 s) | 190 mph (85 m/s) | **6.2 to 7.0 km** |
| V5 | 2:56.93 [read], point to point | 145 mph | **11.5 km** |
| V6 | lap 1: 31:58 to 34:14 (FINAL LAP card) = 136 s with 2 crashes (+10 s) and 2 cutaways | 145 mph | **6.8 to 7.4 km** |
| V7 | 1:51.58 [read], 4 crashes (+20 s) | 195 mph | **8.5 to 9.5 km** |
| V8 | 4:12.76 [read], no crash | 160 mph (71.5 m/s) | **18 km** |

Our current tracks: 6 closed loops of about 6.0 km, 100 to 108 s on autopilot. **Our loops equal the reference's short
routes. The reference's long routes (V5, V7, V8: 9 to 18 km) have no counterpart**, and its short routes are packed
with more happening per kilometre.

### 1.5 Events versus routes: the long routes carry the long events

Event length is 1.5 to 4.5 min. A 2-lap race on a 100 s lap is 3.5 min; the 1-lap events on long routes are 3 to
4 min (V5 176.9 s, V8 252.8 s). So the world's "long lap" is a way to get 3 to 4 minutes of *new road* without
repeating it. This matters for us: our races repeat a 100 s loop 2 to 3 times.

---

## 2. Location inventory

Format per route: setting, light, road, lap, section walk (video times), set pieces, roadside catalogue,
skyline and ground, traffic. Section times are video time of the first lap sampled; "lap time" offsets are given in
seconds from the start line where the route is a lap. Distances in metres use the mean speed in 1.4. Where a
section is called "approx." the 4 s sampling and the cutaway slow-motion shots blur it by up to 4 s.

### 2.0 Elements that every route shares [read]

- **Road paint.** Road surface is light grey to beige asphalt in every route, with **strong yellow double centre
  lines** in the mountain, downtown and V8; **orange** centre and edge lines in the waterfront (V3, V6), plus a
  broken white lane divider; **white** edge lines and white dashes in the alpine motorway (V7). Wide white
  "zebra" crossings at town junctions. Yellow hatched boxes painted at junctions. Painted words on the road
  ("slow", arrows) near junctions and tunnel mouths.
- **Corner marking.** Rows of **yellow chevron boards**, 5 to 8 in a row at roughly 8 to 10 m spacing [est], on the
  outside of every bend; large single chevron boards (about 3 m wide [est]) at tight corners; in the city,
  **glowing dot-matrix arrow walls** across closed side streets; in the mountains **orange delineator posts** along
  the inside of bends; in V7 **red and white chevron boards** and red and white striped kerbs.
- **Barriers.** Steel W-beam guardrail (mountain, coast), concrete jersey barrier (city, port, boulevard), hazard
  striped blunt ends with cones and barrels at roadworks (**blunt barrier ends are crash objects**, 39:43),
  chain-link fences, low brick walls, red and white kerbs in bends.
- **Roadworks.** Cones and barrels in clusters of 5 to 20, orange-and-white barriers, flashing light arrow boards.
  One cluster every 10 to 20 s of driving [est from the frames].
- **Traffic.** 7 size classes (small car, taxi, van, pickup, box truck, bus, tanker), both directions, density 1 to
  2 per 10 s (mountain) up to 4 per 10 s (city) [see reference 6.2]. Traffic lights are drawn at town and city
  junctions, mostly green in the frames. Side streets are usually **closed** with arrow walls, cones or barriers,
  so **cross traffic is not visible** anywhere in the capture [est; section 6].
- **Overhead.** Green overhead sign boards (gantry or cantilever, no readable word needed), tunnel lamp strips,
  light poles with hanging banners (town), red steel truss gantries.
- **Light.** Every route shows lamp glows with bloom: lamp posts (sodium orange), tunnel strips (white or yellow-green),
  taillight and headlight points, neon panels. A large **orange sun-like disc** (a street lamp seen straight
  into the camera, or a flare) appears in many frames; it is lens bloom, not a sun.

### 2.1 V1: Lakeside mountain town (race, series 1, elimination)

**Setting and mood.** A small mountain resort town on a lake; forest, rock cliffs, snow-capped peaks behind. Wooden
chalets, small shop fronts with awnings, a petrol-station canopy, car parks. Alpine-timber look. Mood: quiet, cold,
open; the surprise is the quick change from a lit town to black forest. As captured: night, lamp-lit town,
dark forest, peaks catching light. (A loading card of a similar forest road shows day.)

**Road character** [est]: undivided two-way. Town: 2 lanes each way plus parking bay, painted double yellow centre,
junctions every 80 to 100 m with traffic lights and zebra crossings, kerbs with low footpaths. Forest: 1 wide lane
each way plus a gravel shoulder 1 to 2 m wide, double yellow centre; the road is about 8 to 9 m wide
[est: 2.5 car widths per lane]. Tunnel: 2 lanes each way worth of width, concrete walls with red-white kerbs.
Elevation: strong; climbs of 30 to 50 m with **crests that launch the car** (air at 5:51.5, 8:06 to 8:10, 49:35). Corner
character: long fast sweepers (at 140 to 160 mph) joined by **8 to 10 tight bends with chevron boards** at
120 to 135 mph.

**Lap:** best 94.4 to 101 s; about 6.2 to 6.6 km.

**Section walk** (race 1, lap 1 from the rolling start at 5:22.5; offsets in seconds):

| Offset | Video time | What |
|---|---|---|
| 0 to 8 | 5:22 to 5:30 | **Start in the main street of the town.** Junction with traffic lights hanging on a span wire, yellow hatched box, zebra crossings, shop fronts left with signs and awnings, parked vans, lamp posts every ~40 m, peaks visible at the end of the street. Rolling start at 50 mph. |
| 8 to 16 | 5:30 to 5:38 | Last shops, a petrol canopy, then **roadworks**: cones and a lit arrow board, a dot-matrix arrow wall across a side road; first rock wall on the right. |
| 16 to 40 | 5:38 to 6:02 | **Forest road**, spruce on both sides, guardrail left, rock face right, then a **first crest** (air, 5:51.5), pull-in with gravel, a green overhead sign board, chevron boards in a row of 6. |
| 40 to 60 | 6:02 to 6:22 | **Rock cutting and the first snow-peak view**: left sweeper under a street lamp, white rocks, a rock wall with a sheer face, lamps on every second post. A drift bend with a big single chevron board. |
| 60 to 75 | 6:22 to 6:36 | **Long fast sweepers** (157 mph), road widening to a straight; a roadside billboard (generic object) and a bus stop shelter; a cove of the lake appears on the right at 6:42. |
| 75 to 95 | 6:36 to 6:56 | **Forest again** with a rock overhang on the right (big bend, 126 mph), a sign "pedestrians" and a "20" speed sign at the end of a village slow zone (a few chalets), orange delineator posts. |
| 95 to 105 | 6:56 to 7:08 | Straight with a lamp every 40 m, **rock tunnel portal** (reddish concrete, dark inside) at about 7:10. |
| 105 to 125 | 7:08 to 7:28 | Tunnel exit, wall bend (a rival is wrecked here, 7:14), crash at 7:18.8, then the **town again**: junction with traffic lights (7:30 FINAL LAP card). |

Lap 2 adds sights not seen in lap 1 (8:14 to 9:15):

| Video time | What |
|---|---|
| 8:22 | **Tunnel** about 300 to 400 m [est: 5 s at 150 mph = 335 m], dark, yellow centre line, red-white kerbs, a lamp strip. |
| 8:34 | **A railway runs beside the road**, a white and red train passes in the right background (also at 25:44, 26:58). A tram or train next to the road is a landmark. |
| 8:38 to 8:46 | Snow peaks over a rock slope, a billboard, big bend under a rock overhang (8:42), chevron series. |
| 8:50 | A long straight, tunnel mouth far ahead. |
| 8:58 | **Red steel truss bridge** (a through-girder structure crossing above the road, rust red, rivet texture) right before the town. Also seen at 48:06 just after the start line. |
| 9:02 to 9:15 | Town entry: shops left, a cross-street with traffic lights, a **finish gantry** (yellow board) spanning the road, hill and peaks behind. |

Other stages seen in the elimination race (laps 1 to 5, 48:00 to 56:36):
- **Cliff edge above the lake** at 49:00 (a crash here throws the car off the road, 2.9 s of air, onto a shore
  strip, 49:04). The road runs on a shelf about 30 m above a lake; a guardrail only partly protects it.
- **Respawn inside a tunnel** (49:07): a second tunnel exists about 200 m beyond the cliff.
- **Narrow stone arch / timber trestle** at 51:00 and at 52:56 (wooden beams and a red-brown bridge deck, air off a crest into a wall).
- 52:56 jump: a crest in a bend, after a gravel inside; "air then wall" crash zone.

**Set pieces and landmarks** (7 distinct): town junction start with traffic lights and zebra crossings; roadworks
with arrow boards; crest jump; rock cutting and snow peak view; lake cove and shelf road above a lake; two tunnels;
railway alongside the road; steel truss bridge; finish gantry in the town.

**Roadside catalogue** (spacing [est] from the sampled frames):
- Spruce and pine, 8 to 14 m tall [est], in rows 3 to 5 deep, so the forest is a wall; one tree every 4 to 6 m along
  each side. Broadleaf at the town edge, 2 to 3 per 20 m.
- Lamp posts: bent-arm steel poles, sodium orange, every 40 to 50 m in town and on the first 300 m of each approach,
  then every 60 to 100 m, none in the deep forest.
- Guardrail: continuous on the outside of every bend and along the lake; a gap at every side track.
- Rock: pale grey faces 10 to 25 m high, left or right, 3 to 6 s long each; **rocks with snow** on the upper third.
- Chalets and timber shops: 1 to 3 storeys, steep roofs, balconies, 6 to 10 per 100 m in town.
- Signs: yellow chevron boards, green overhead signs, round speed signs, pedestrian triangles, billboards (about
  8 x 4 m [est] on two posts) every 400 to 600 m, bus shelters, hanging lamp banners in town.
- Fences: post-and-rail on pastures, chain-link at car parks.
- Cones and barrels: about one cluster per 400 m.
- Power poles with lines along one side in the open sections.

**Skyline and backdrop.** Three layers: forest wall (near), snow-capped peaks (mid, one big peak always in the
vanishing-point direction), sky. Peaks have lit snow faces (white to blue-grey). Ground: dark green grass, gravel,
dirt at pull-ins, pale rock.

**Traffic.** Sparse: a pickup, a coach, a few cars, 1 to 2 per 10 s, both directions. Slow traffic in the village
section. A tanker and a tram-like train as background movers.

### 2.2 V2: Downtown financial district (rampage, race 3 laps, rampage)

**Setting and mood.** A dense modern city centre: glass and stone towers 20 to 60 floors, an **elevated railway
structure** over wide avenues, steel girder bridges across the road, skybridges with stairs, plazas with brick
paving, parks with trees, taxis, buses, flags on the towers. Mood: canyon, speed lanes, busy. As captured:
night; towers lit by lit windows, billboards, street lamps at the junctions; headlights and brake lights.

**Road character** [est]: undivided two-way avenues, **3 lanes each way** in the main avenues, 2 in the side
streets; double yellow centre; every junction closed by arrow walls or cones; **painted junction boxes** and
zebra crossings; **kerb to kerb canyon** with footpaths; **hazard-striped concrete barriers and cones** along
roadworks; manhole covers, tram lines inlaid in the road in one section (rails visible in the surface at 30:50 and in
V5). Elevation: flat with ramps up to the plaza decks and dips into underpasses (4 s dip at 40:33, 41:11). Corners:
**90 degree city turns** at 90 to 130 mph with drifts, plus 2 or 3 sweepers around a park; a hairpin-like turn
around a plaza at 40:31.

**Lap:** 85 to 105 s; about 5.1 to 5.6 km. Rampage runs the same blocks (no lap counter).

**Section walk** (race, 39:27 to 41:15):

| Offset | Video time | What |
|---|---|---|
| 0 to 6 | 39:27 to 39:33 | **Start under the elevated railway**: girders and lamp strips overhead, rail pillars in the median, fluorescent lights; a bus stop on the left. 50 to 100 mph. |
| 6 to 16 | 39:33 to 39:43 | Out into a **wide avenue between glass towers**; flags, awnings (red, teal), billboards on towers; a **hazard striped barrier** with cones at a corner. Crash at 39:43.6 (blunt end). |
| 16 to 26 | 39:43 to 39:53 | After respawn: another **elevated underpass** (SLOW painted on the road, lamp strips, 121 mph). |
| 26 to 40 | 39:53 to 40:07 | **Towers and trees**: a plaza edge, flags, a bus; a park corner with green lawn, taxis on the right, orange cones. |
| 40 to 50 | 40:07 to 40:17 | **Brick-paved plaza with red-orange paving** at a bend; the road bends round a fence (a rival is wrecked here). |
| 50 to 56 | 40:17 to 40:23 | **Red steel girder bridge** crossing the avenue (through-truss), a 10 s chain of rivets and cross bracing; crash at 40:16. |
| 56 to 80 | 40:23 to 40:47 | Avenue with a **skybridge and escalator stairs** overhead (frame 40:47), towers with large screens, **taxi rank**, a blue construction fence (40:31) and red-orange paving, elevated railway left (40:39). |
| 80 to 95 | 40:47 to 41:02 | Roadworks (barrels, crash 40:51), underpass with lamp strips (40:55), a long avenue: 160 mph. |
| 95 to 108 | 41:02 to 41:15.5 | **Under the elevated railway again** (41:11), ramps and drift, glass towers, lap line at 41:15.5, "10 s behind". |

**Set pieces and landmarks** (9): elevated-railway start; hazard-striped barrier corner; two or three underpasses
with lamp strips; park corner; brick plaza bend; red steel girder bridge across the road; skybridge with stairs;
taxi rank and bus stop; blue construction hoarding; plaza wall (a rival drives into it, 40:03); rails inlaid in the road.

**Roadside catalogue:**
- Towers: glass and stone, 8 to 14 per 100 m on each side at 30 to 120 m height [est]; three depth layers (near
  podium with awnings and shops, mid towers set back, far skyline at haze).
- Street level: shop fronts with **awnings** (red, teal, orange), 1 every 6 to 10 m; lit windows.
- Street furniture: lamp posts every 25 to 40 m, traffic lights, flags on poles, bus stops (with advert panel),
  street trees every 10 to 15 m in grates, bollards, newspaper boxes, fire hydrants.
- Overhead: elevated rail deck (girders 8 to 10 m above the road, columns every 25 m [est]), skybridges,
  steel through-trusses, overhead green signs, traffic-light span wires.
- Billboards: very large (up to 15 x 8 m on towers), changing generic images.
- Roadworks: striped barriers, plastic water-filled barriers, cones, barrels, a lit arrow board.
- Ground: grey asphalt; light concrete footpaths; red-orange brick paving on plazas; grass in the park; dark green
  trees.

**Skyline.** Towers to the vanishing point; the road is a 40 to 60 m wide gap, so the sky is a narrow slit (bloom
from the lamps fills it).

**Traffic.** The densest: 4 per 10 s: taxis (yellow), buses, vans, a tanker, a box truck, both directions, moving
fast; parked vehicles rare. Pedestrians not visible.

### 2.3 V3: Waterfront resort boulevard (duel)

**Setting and mood.** A warm resort bay: **wide boulevards lined with palms**, low brick and white concrete
buildings, a marina with sailboats and sail-shaped canopies, hotel towers with flags, a stadium-like building with
white tent roofs, a grass park with trees. Mood: open, wide, fast; the lightest road surface in the game (almost
white concrete). As captured: night with a street lamp glare; ground lit as if by a low sun.

**Road character** [est]: **3 lanes each way** on the main boulevard, **orange double centre line** (the one place
with orange), white dashes between lanes, **orange edge lines and big orange X hatching** at the junction boxes,
hatched kerbs in red and white at bends, low concrete wall with red-white kerb on the harbour side, hedges and
palm rows as median at places. Junctions with **traffic lights on tall poles** (green in frames). Elevation:
flat to gently rolling, one **bridge over a canal / inlet**, one flyover. Corners: **long wide sweepers** at 140+
mph, a **chicane with chevrons** (131 mph, 17:57), one tight bend by the marina.

**Lap:** 118.6 s; about **7.7 km**.

**Section walk** (duel, 17:44 to 19:40; HUD clock absent, offsets from the start):

| Offset | Video time | What |
|---|---|---|
| 0 to 8 | 17:44 to 17:52 | **Start in the road next to a hotel tower with flags and a sail-shaped tent roof**; a palm and a street lamp left; start speed 50. |
| 8 to 20 | 17:52 to 18:04 | Boulevard, low white buildings, palms, taxis ahead (a rival and a taxi at 18:00), orange centre line. |
| 20 to 32 | 18:04 to 18:16 | A **junction with traffic lights**, low brick shops (two storeys) with **a clock tower**-like building, painted X boxes, cones; a rival is wrecked here (18:09.8). "You are 2 s ahead, he is right on your tail". |
| 32 to 50 | 18:16 to 18:34 | Chevron bend, tall palms, hills with villas; the first **bridge** (concrete rails). |
| 50 to 70 | 18:34 to 18:54 | **Marina**: a canal bend, sails, concrete fence; a billboard; a bus ahead. Rival wreck at 18:34. |
| 70 to 95 | 18:54 to 19:19 | **Commercial strip**: large billboards (generic), a petrol canopy, a crane with a light, an office block; flyover and underpass with fluorescent strips (19:21). |
| 95 to 118 | 19:19 to 19:42 | Long boulevard back to the hotel towers; near miss and air at 19:25; finish line (win panel at 19:47). |

**Set pieces:** hotel tower start; clock-tower junction; marina canal bend with sails; low bridge; palm-lined
boulevard (palm every 12 to 15 m [est]); flyover/underpass; crane and billboard commercial strip; stadium canopy.

**Roadside catalogue:** palms (8 to 12 m, two types, very frequent: 1 every 12 to 18 m both sides); hotel towers (10
to 25 floors, flags on roof poles); low brick shops with signs; tent-roof canopies; hedges; street lamps
(tall bent-arm, every 40 m); traffic lights on mast arms; marina masts; billboards; cranes; warehouses; red-white
kerbs; low concrete wall on the sea side; sea visible at 5 to 10 % of the frame as dark water with distant lights.

**Skyline.** Hotel towers and a low hill with villas; the harbour lights; a rim of palm crowns. Ground: pale grey
concrete road, beige pavement, grass, sand tones near the marina.

**Traffic.** Medium: taxis and a bus; cars in both directions; side road traffic not visible.

### 2.4 V4: East-Asian container port and high-rise district (hot lap, top-class car)

**Setting and mood.** A tight dense port city: **stacked container yards**, gantry floodlight masts, harbour
cranes, rows of high-rise residential blocks on the hillside, tunnels under the hill, elevated highways. Warning
signs and shop signs in a non-Latin script (not recorded). Mood: harsh, industrial, high speed (202 mph).

**Road character** [est]: **multi-lane** dual-direction city expressway: 3 lanes each way plus hard shoulder in the
tunnel; in the port: 2 lanes each way with **yellow-black hazard barriers** and **red-white kerbs**; a **long tunnel**
at the start; the lap includes **a motorway cutting** with ramps and an **elevated section** over a road (ramp to the left, about 22:08). Elevation: moderate; **two jump crests** (air at 21:46 and 22:25 [read: "air 10" at
00:11.65 and 00:51.55 on the lap clock]). Corners: long sweepers at 190 to 202 mph, a **wide U-turn through a
container yard** at 00:39 (192 mph drift).

**Lap:** 1:21.94 [read]; about 6.2 to 7.0 km. Speeds 170 to 212 mph.

**Section walk** (lap clock, hot lap starting 21:35):

| Lap clock | Video time | What |
|---|---|---|
| 0:00 to 0:03 | 21:35 to 21:38 | **Start in a long tunnel**: ceiling with continuous fluorescent strips, grey walls, a few cones; speed 50 to 105. |
| 0:04 to 0:09 | 21:39 to 21:44 | Tunnel runs on; roadworks cones at the mouth (178 mph at 0:07). |
| 0:09 to 0:15 | 21:44 to 21:50 | **Open road with crest**; air; tower blocks on the right, oncoming lane near miss, 202 mph. |
| 0:15 to 0:22 | 21:50 to 21:57 | **High-rise estate** on both sides, billboards (one is a screen), rail overhead at right. |
| 0:22 to 0:33 | 21:57 to 22:08 | **Container terminal**: stacks of containers (4 to 6 high [est]) left and right, floodlight masts with light clusters, a sign "no stopping" style warning boards, striped barriers; drift 187 mph. |
| 0:33 to 0:40 | 22:08 to 22:15 | **Highway cutting** with a ramp, green slope, concrete retaining wall; a tram-like white structure; crash at 22:15 (traffic). |
| 0:40 to 0:50 | 22:20 to 22:30 | After respawn: **junction under a flyover** with hatched boxes, a white building with a dome-like roof right (a transport hub). |
| 0:50 to 1:00 | 22:30 to 22:40 | Residential towers and a wall with fence; crash at 22:31 (iron railings, a yellow cab). |
| 1:00 to 1:10 | 22:40 to 22:50 | Big **chevron boards** (red-yellow), a barrier end; "right-side slide" at 22:48; green hillside with a bunker/pill-box. |
| 1:10 to 1:22 | 22:50 to 22:58 | Heavy-traffic gantry (variable message sign), flyover, commercial signage on the left, finish gantry. |

**Set pieces** (8): long tunnel start; roadworks at a tunnel mouth; crest jump; high-rise estate corridor; container
terminal with floodlights; highway cutting with ramp; flyover junction; variable-message gantry.

**Catalogue:** high-rise blocks 15 to 30 floors, 60 to 100 m, 2 to 4 rows deep with lit windows; containers in 3 colours,
4 to 6 stacks high, 20 to 40 per 100 m in the port; floodlight masts 25 to 35 m, every 60 to 80 m; billboards
(generic, many); concrete jersey barriers; retaining walls; fences; overhead variable message gantries; hazard
signs; cones; shipping cranes in the far background.

**Traffic.** Dense and heavy (slow-down gantry), every size class; traffic is the whole challenge on this lap.

### 2.5 V5: Long link route, downtown to the mountain town (series race 2)

**Setting.** A single long run: starts in the downtown canyon (elevated structure with fluorescent strips overhead,
28:27), crosses a belt of waterfront and warehouse land, then climbs through forest and rock to the lakeside town.
It has no lap counter on the HUD (point to point) and ends at the town's finish gantry (31:25). The only route that
**joins two locations**.

**Lap:** 2:56.93 [read]; about **11.5 km**.

**Section walk** (28:27 to 31:25):

| Offset | Video time | What |
|---|---|---|
| 0 to 25 | 28:27 to 28:52 | **Downtown start under the elevated railway**: yellow hazard stripes, cones, green overhead street signs (two boards), wide lanes, painted X boxes. Bus left. |
| 25 to 50 | 28:52 to 29:17 | Avenue with tall brick building and a large billboard; chevron wall at a corner (28:56); wall crash 28:50. |
| 50 to 75 | 29:17 to 29:42 | **City edge**: long concrete wall on the right, orange edge lines, light poles, a tower block and crane in the distance, near miss with a bus. |
| 75 to 100 | 29:42 to 30:07 | **Waterfront land**: palms, warehouses with flat roofs, a bridge crossing over, a LED arrow sign. |
| 100 to 125 | 30:07 to 30:32 | **Hills**: white rock scarp left, billboard right, a sign gantry; road widens to a long straight at 160 mph. |
| 125 to 150 | 30:32 to 30:57 | **Forest mountain road**, tunnel (red-brown gantry bridge over the road at 30:47), rock cuttings, chevron boards. |
| 150 to 177 | 30:57 to 31:25 | **Lake shore** (water on the right at 30:41), a railway and carriage, snow peaks, billboard, the last tunnel (31:09), red steel truss bridge (31:17), town finish. |

**Set pieces** (9): downtown elevated start; hazard-striped corner; wall crash zone; waterfront bridge; scarp straight;
mountain tunnel; lake shore with railway; truss bridge; town finish. **A link route is a tour of the whole map in one
run**, passing through three of the other locations' road types.

### 2.6 V6: City, waterfront and hill route (series race 3)

**Setting.** A route mixing the resort waterfront start (stadium with white tent canopies, flags, glass hotel,
palms) with city streets, a hill road with grass and trees, a viaduct underpass, and low residential districts with
brick and stucco buildings. 2 laps of about 110 s.

**Road character** [est]: wide boulevard (3 lanes each way) with orange edge lines and X boxes at junctions; a hill
road with 2 lanes each way and a **grass bank and cones**; a brick-red coloured section (red tarmac) at 33:49
(a bus lane coloured red [est]); **a viaduct** (concrete deck above the road, 31:58 at the start and 33:18).
Elevation: rolling, one hilltop crest (about 32:28), one steep descent past a lawn with a big dome-
roofed building. Corners: drifts at junction turns (bend 135 mph), one **forest-bend** with grass (143 mph).

**Section walk** (lap 1 from 31:58):

| Offset | Video time | What |
|---|---|---|
| 0 to 12 | 31:58 to 32:10 | **Start on a wide boulevard in front of a glass stadium** with white tent roofs, flags, palms; orange X boxes. |
| 12 to 30 | 32:10 to 32:28 | Boulevard, billboards, a bus, a grass bank on the left; a chicane at 32:26 "slam" with a white saloon. |
| 30 to 45 | 32:28 to 32:43 | **Hill road**: a lawn on the left, street lamp, traffic cones; crash 32:30; a side-scrape against a concrete kerb at 32:38. |
| 45 to 60 | 32:43 to 33:00 | **Bridge over a river or canal** (steel and concrete) with cones; low houses and trees beyond; a crane in the distance. |
| 60 to 80 | 33:00 to 33:20 | **Lawn and hospital-like white blocks**; crash 33:04 into the concrete side; a hotel tower with flags; a billboard on poles. |
| 80 to 100 | 33:20 to 33:40 | **Palm avenue** with a viaduct overhead, a large dome-roofed building with flags (33:43), a crane; near miss with a van ("damn van"). |
| 100 to 118 | 33:40 to 33:58 | **Red-coloured lane** and low shop fronts, billboards, fast boulevard; red kerbs; lap 2 starts at 34:14 (FINAL LAP card). |

**Set pieces:** stadium start; boulevard chicane; hill with lawn; canal bridge; dome-roofed building; viaduct; red bus
lane; billboard gantries (7 pieces).

**Traffic.** Medium to dense with vans, saloons, an airport shuttle style bus.

### 2.7 V7: Alpine motorway and snow pass (special hot lap, open-wheel car)

**Setting and mood.** A European-style motorway climbing from a coastal plain into a snow-covered pass, tunnels,
snow-laden spruce, then back down into a stone-built old town with green lamp posts and a gantry at the finish.
Mood: cold, bright, fast (200 mph); this is the one lap where **the ground is white**.

**Road character** [est]: **3 lanes** in the direction of travel on the motorway with **white dashes and a rumble
strip on the edges**; **a central barrier** on the motorway (the traffic is oncoming across it, visible in 00:12.5);
round speed-limit signs and motorway signs on gantries; in the tunnels, **green lane-control arrows overhead**
and warning triangles; a **snow pass** with 2 lanes and red-white kerbs and chevron boards in white-red; a
**long tunnel** (~13 s at 200 mph = ~1.1 km [est: from 1:35 to 1:48 lap clock]) with orange wall lighting; at the
end a wide boulevard with stone buildings. Elevation: climbs 150 m or more [est]; **a jump** at 0:20 (air 10).
Corners: very long sweepers (200 mph), 3 hairpins in the snow pass (143 to 170 mph).

**Lap:** 1:51.58 [read]; about 8.5 to 9.5 km. Gold target 1:35, so about 7.5 km is plausible at 190 mph [est].

**Section walk** (lap clock, start at 58:33):

| Lap clock | Video time | What |
|---|---|---|
| 0:00 to 0:08 | 58:33 to 58:41 | Start on a **wide motorway** with lamp poles each side (every 50 m [est]); "motorway" signs, a round speed sign, trees; first snow peak glimpse at 0:08. |
| 0:08 to 0:20 | 58:41 to 58:53 | **Gantries with overhead signs**, a billboard; air at 0:20 (crest). |
| 0:20 to 0:28 | 58:53 to 59:01 | **Interchange**, lamp poles, a truck; chevrons at the edge. |
| 0:28 to 0:34 | 59:01 to 59:07 | **Tunnel 1** (wide, ceiling lamps, 205 mph), exit with a **red-white striped kerb and chevrons** at a left hairpin (0:32 to 0:37, 146 to 170 mph). |
| 0:37 to 0:50 | 59:10 to 59:23 | Snowy rock, **big red-white chevron boards** and warning triangles for a 90 degree curve; lamp poles; rival wreck. |
| 0:50 to 1:00 | 59:23 to 59:33 | **Snow-covered mountain**: first true white slopes, drifts at 185 to 200 mph, crash at 0:55 into snow (59:27). |
| 1:00 to 1:12 | 59:33 to 59:45 | **Snow motorway** with lamps, a tunnel portal with round signs and warning triangles at 1:08 (59:41), crash at 59:35. |
| 1:12 to 1:24 | 59:45 to 59:57 | **Ice and snow bends**, white-black ski-resort-like sign (a large green and white cube sign), lamp posts in snow, 208 mph. |
| 1:24 to 1:35 | 59:57 to 1:00:08 | **Underpass and fork**: wall crash at 59:59.8; a **motorway-with-slip-road** junction; snowy spruce. |
| 1:35 to 1:48 | 1:00:08 to 1:00:21 | **Long tunnel** with **green lane arrows over each lane** and orange wall light; **flyover** above at 1:43. |
| 1:48 to 1:52 | 1:00:21 to 1:00:25 | Tunnel exit into the **stone old town**: arch-fronted buildings, green iron lamp posts, a gantry across the road (finish). |

**Set pieces** (10): motorway with gantries; crest jump; interchange; tunnel 1; hairpin with red-white kerbs;
red-white chevron wall; snow slope; snow tunnel portal with warning gantry; underpass and slip-road fork; long
tunnel with lane arrows; flyover; stone old-town finish.

**Catalogue:** snow-laden spruce (shorter, round, 6 to 10 m); lamp poles with double arms; motorway signs (blue and
green), round speed limits, warning triangles; red-white striped kerbs; chevron boards (red-white and
black-white); snow banks; concrete portals; a green cube hotel sign; rock faces with snow; motorway
central crash barrier; stone arcades and green iron lamps in town.

**Skyline.** White peaks with a jagged ridge, sky, snow reflects the lamp glow, so the snow sections are the
brightest of the game; **snow on the road surface** gives a grey-white tint and spray.

**Traffic.** Medium: trucks and buses, cars; both directions (separated by the central barrier on the motorway so the
oncoming lane is a real lane across the barrier only in the pass).

### 2.8 V8: Long coastal-mountain route (duel, 1 long lap)

**Setting.** The longest lap: one 4 min 12 s run. Start in a mountain pass with spruce and snow-grey rock, tunnel
(two short ones), descent to a coastal valley with white modern buildings and palms, a town with traffic lights and
a clock-tower building, flyover and underpass, back into a rock cutting with a long tunnel and green arrows. The road
types change every 20 to 30 s.

**Lap:** 4:12.76 [read]; about 18 km. Lap 1/1 with a rival and a 15 s lead [read 1:12:43 "4 seconds ahead"].

**Section walk** (start 1:07:53):

| Offset | Video time | What |
|---|---|---|
| 0 to 20 | 1:07:53 to 1:08:13 | **Mountain pass start**: a sign junction, spruce, snow peak, cones, a bus passes; start 64 mph. Wall crash by the rival at 1:08:16. |
| 20 to 50 | 1:08:13 to 1:08:43 | **Switchbacks**: chevron boards at a left bend, a billboard on poles, hairpin-like bends at 155 to 158 mph. |
| 50 to 80 | 1:08:43 to 1:09:13 | **Tunnel** (concrete, red-white kerbs), then a **cliff shelf**: lake or sea on the right; a second tunnel mouth (1:09:30). |
| 80 to 110 | 1:09:13 to 1:09:43 | Drift bends with **orange guardrails**, rock face, chevron boards; 171 mph; "right on your tail". |
| 110 to 150 | 1:09:43 to 1:10:23 | **Descent to the coast**: pastures, villas on the slope, low white buildings with blue roofs (1:10:40), palms. |
| 150 to 190 | 1:10:23 to 1:11:03 | **Seaside town**: a white modern block on the left with balconies, a seafront road, palms; "near miss" series. |
| 190 to 210 | 1:11:03 to 1:11:23 | **Junction with traffic lights, a clock-tower building, brick facades**; green lights; chevrons across the road. |
| 210 to 235 | 1:11:23 to 1:11:48 | **Flyover and underpass**; car park; lamp posts; crossing. |
| 235 to 253 | 1:11:48 to 1:12:07 | **Rock cutting into a tunnel with green lane arrows**; forest; a white truck; finish near the town with a neon sign. |

**Set pieces** (10): pass start; switchbacks; tunnel pair; cliff shelf; coastal descent; seaside town; clock-tower
junction; flyover/underpass; second tunnel with arrows; finish.

**Traffic.** Medium; taxis and trucks; both directions; a bus at the start.

---

## 3. Detail techniques that create richness and speed

All of these are done at the reference's PS2-era polygon counts. Examples give video times to look at.

| # | Technique | What it does | Examples |
|---|---|---|---|
| T1 | **Enclosure** | The road is a corridor 40 to 60 m wide in the city, 20 to 25 m in the forest. The eye reads speed from things passing close. | downtown 39:33 to 39:53; forest 5:38 to 6:02 |
| T2 | **Rhythm objects at fixed spacing** | Lamp every 40 m, chevron boards every ~9 m, cone clusters, barrier posts, palms every 12 to 18 m. The player counts them without knowing. | boulevard 17:52 to 18:16; mountain bends 6:52 to 7:08 |
| T3 | **Vertical layering** | Three layers in every view: near furniture, mid buildings or trees, far skyline or peaks. Parallax between layers. | peaks over forest 6:02; towers over awnings 40:07 |
| T4 | **Overhead structures** | Elevated railway, skybridge, girder bridge, tunnel lamp strips, gantry signs: every 15 to 20 s something passes over the car. | 39:27, 40:17, 41:11; 8:58; 22:00 |
| T5 | **Lighting contrast** | Dark ground with bright lamp pools, bright tunnel interior seen from a dark road, and headlight bloom. A tunnel entrance is a bright rectangle that grows. | tunnel at 8:22; port 21:35 |
| T6 | **Verticality of buildings** | Towers 30 to 120 m vs the car 1.5 m: the frame edge is vertical lines. | downtown 40:23 to 40:47; estate 21:50 |
| T7 | **Distance haze** | Far layers are lighter and bluer; near ones dark. In the capture far layers fade to black (sky black), so the haze is a dark one; on our blue skies it is a **light haze**. | peaks at 6:22; skyline at 40:27 |
| T8 | **Texture variety on one surface** | Road has patches, tar lines, manholes, oil, skid marks, painted words and arrows, tyre-polished lanes. Walls have windows, stains, posters. | many |
| T9 | **Decals** | Zebra crossings, hatched boxes, X marks, stop lines, painted words, rails inlaid in asphalt. | 17:56, 30:50 |
| T10 | **Colour coding of place** | Each location has its own accent colour: orange (waterfront, port), yellow (mountain and downtown), white-red (alpine), so the road feels different even before the scenery. | see 2.0 |
| T11 | **Set-piece brightness** | A set piece is brighter, bigger or lit differently than its surroundings (red truss bridge, tunnel mouth, dome building, finish gantry). | 8:58, 8:22, 33:43 |
| T12 | **Moving background** | A train beside the road, a bus ahead, flags, taxis (planes and boats were not seen). | 8:34; 40:03 |
| T13 | **Radial blur and streaks** (mechanics reference 9.4) | The blur is the speed effect, the world supplies things to streak: lamps, chevrons, signs. | everywhere |
| T14 | **Roadworks and obstacles** | Cones, barrels, striped barriers add danger and make each section feel specific; blunt barrier ends are crash objects. | 39:43, 40:51 |
| T15 | **Short, sharp transitions** | A town to forest, forest to tunnel, tunnel to open slope each in about 2 s. The player feels the change. | 5:34, 8:20, 22:05 |
| T16 | **Crests and drops** | Air time on crests keeps the vertical axis alive; the camera lags and the world shifts. | 5:51.5, 8:06, 21:46 |

Nothing in the capture requires more than we have in principle (alpha-cut walls, Gouraud, additive glows). What the
reference does is **spend its budget on variety per second**: a new thing appears about **every 4 to 6 seconds**
(count from the sheets: one new object class or structure in nearly every 4 s frame).

---

## 4. Gap analysis: our world against the reference

### 4.1 What we have (T2 README, `world_tracks.c`, screenshots t0 to t5)

- 6 closed loops, about 6 km, two per region (coast, city, mountain), built from one 4-lane cross-section
  (`BR_LANES 4`, `BR_LANE_W 3.6`, `BR_ROAD_HALF 7.2`; two lanes each way, never divided, never narrower or wider).
- Per layout 3 to 7 features: bridge, tunnel, jump, hairpin, "wide" (an enclosure variation), plus left and right
  **side modes** (hill, cliff, flat, none).
- Roadside: pine, broadleaf, hedge, fence, stone, railing as alpha-cut layered walls; a lit city canyon
  of 64x128 facade tiles; overhead gantries; three haze rings; sky and clouds; lamp poles; rumble kerbs.
- Screenshots t0 to t5 show a clean road, a palm and pines, a tunnel, and a city of repeating facades; the road
  always looks the same and the roadside changes by tile theme.
- No junctions, no crossings at road level, no forks, no elevated roads over roads, no towns, no variable lane count.

### 4.2 What the reference has that we lack, ranked by added value

Rank 1 is the largest gain for the least engine work. Engine work is in brackets.

| Rank | Missing | Why it matters | Engine work |
|---|---|---|---|
| 1 | **Variable cross-section along a lap** (town 2+2 lanes with parking, forest 1+1 with gravel shoulder, tunnel 2+2, boulevard 3+3, motorway 3+3 divided) | The single biggest "same road everywhere" cue. Costs nothing to look at but changes the whole feel and the line choice. | variable lane count and width per section; traffic and AI by `br_track_lanes(s)` (already queried, "constant today") |
| 2 | **Town and junction sections**: traffic lights, zebra crossings, hatched boxes, shop fronts, side streets closed by arrow walls | Gives the start and finish of a lap a place, adds the strongest rhythm in the reference. No real cross traffic needed. | decals + prop kit; no physics |
| 3 | **Overhead structures over the road**: elevated railway deck, truss bridge, skybridge, gantries | A pass-under every 15 to 20 s. Our bridge feature is a road on a bridge, not a structure over the road. | overhead-structure feature (deck over road, columns in median, lamps underneath) |
| 4 | **Long tunnels with their own look** (lamp strips, lane arrows, wall colour, warning gantry) | Our tunnel is one 370 m texture; the reference has 5 distinct tunnel looks per route. | tunnel variants (profile, lighting, length 300 to 1100 m) |
| 5 | **Longer routes and point-to-point link routes** | 4 minute routes and routes joining two locations make the world feel big. | route chaining (a track made of sections of different themes); lap counter off |
| 6 | **Route variants per location** (forward, reverse, short cut, long) | Our six loops are the entire track list; the reference reuses one loop 3 times but also has long variants. | reverse (mirror lane directions) and fork/merge |
| 7 | **Roadside density of rhythm objects** (chevron rows, cone clusters, barrier ends, delineator posts, billboards, bus stops, flags, awnings) | We have lamps and walls; the reference has about 6 more object classes in each view. | prop kit and placement by hash |
| 8 | **Vertical enclosure** (towers 30 to 120 m, rock faces 10 to 25 m, cuttings, snow peaks as a clear mid layer) | We have facade tiles and haze rings; no tall single structure that is a landmark. | landmark props (dome building, hotel tower, stadium canopy, silo), taller wall tiles |
| 9 | **Different surfaces and weather per location**: snow, wet road, brick plaza, red bus lane, gravel pull-ins | Gives each place a texture identity; snow lights the scene. | ground and road material sets, surface sprays |
| 10 | **Moving background things** (train beside the road, bus ahead, boats, planes) | Cheap sprite or mesh on a path; makes the world alive. | path-followers (non-colliding) |
| 11 | **Forks and shortcuts**, and **cross traffic at junctions** | The reference **does not clearly show either** (side streets are closed). Treat as our own optional design, not a requirement from the video. | fork/merge; cross-traffic lane |
| 12 | **Roundabouts, toll plazas, tram lines** | Not seen in the capture except tram rails inlaid in the road. Optional colour. | decals; roundabout needs junction code |

### 4.3 What we have that the reference does not show

Our sunset, dusk and day skies, painted skies, and cloud layers are a plus: the reference capture shows only
a black sky. Keep them, vary them per location, and make sure every location has a different time of day.

---

## 5. Proposed original world

**Design rules.**
- Three regions of five locations each: 15 locations. Each is an original place with its own time of day,
  weather, palette, road types and 6 to 10 signature set pieces in lap order.
- Lap length target 100 to 180 s at our autopilot mean (about 58 m/s, 209 km/h): **5.8 to 10.5 km**. A few
  long routes of 4 min and more (14+ km). The video's routes run 5 to 18 km, so this is the same scale.
- Every location yields at least **forward and reverse**; most also a **short** and some a **long** variant;
  eight **link routes** join two locations (they have no lap counter and run 3 to 4 minutes).
- The sections of a lap differ in lane count, width and surface. A theme owns an accent colour for its lines.
- The game is only for adults (section 3a of AGENTS.md); we still keep the world friendly: no shown pedestrians, no
  real brands, no text needed (symbols and generic words only; the road signs use arrows and pictograms).
- Names below are original. No place from the reference is mirrored one-to-one; the lake-town idea is replaced by
  a hill village, the downtown by a bay-front finance quarter on a different layout theme, and so on.

### 5.0 Summary table

| # | Region | Location | Theme | Time and weather | Lap (s) | Length | Variants |
|---|---|---|---|---|---|---|---|
| 1 | Sunward Coast | Gull Head | clifftop coast road, lighthouse, surf | golden hour, clear | 120 | 7.0 km | F R S L |
| 2 | Sunward Coast | Terracotta Hills | vineyard hill villages, switchbacks | afternoon, haze | 140 | 8.1 km | F R S |
| 3 | Sunward Coast | Marina Mile | resort boulevards, trams, marina | dusk | 105 | 6.1 km | F R L |
| 4 | Sunward Coast | Quarry Run | open-pit quarry, cement works, dust | noon, hard sun | 110 | 6.4 km | F R S |
| 5 | Sunward Coast | Old Canal Town | arcaded old town, canals, bridges | evening, string lights | 100 | 5.8 km | F R |
| 6 | Iron Basin | Skyline Loop | glass towers, elevated rails, plazas | night, light rain | 110 | 6.4 km | F R S |
| 7 | Iron Basin | Stack Interchange | motorway stack, ramps over ramps | night, wet | 125 | 7.3 km | F R L |
| 8 | Iron Basin | Refinery Mile | refinery, pipes, rail yard, flare stacks | dawn, steam | 120 | 7.0 km | F R S |
| 9 | Iron Basin | Airfield Run | airport perimeter roads, hangars, runway crossings | early morning, mist | 130 | 7.5 km | F R S |
| 10 | Iron Basin | Silo Plains | wind farm plains, grain silos, level crossings | stormy dusk | 150 | 8.7 km | F R L |
| 11 | Frost and Wild | Glacier Pass | snow motorway, tunnels, ice | blue dawn, snow | 150 | 8.7 km | F R S |
| 12 | Frost and Wild | Fjord Shelf | cliff road over a fjord, tunnels, ferry ramp | overcast, fog | 140 | 8.1 km | F R |
| 13 | Frost and Wild | Redrock Canyon | desert canyon, arches, dry riverbed | midday, glare | 125 | 7.3 km | F R S |
| 14 | Frost and Wild | Rainforest Spur | jungle road, timber bridges, waterfalls | rainy evening | 130 | 7.5 km | F R |
| 15 | Frost and Wild | Cinder Rim | volcanic crater road, lava glow, black rock | night | 120 | 7.0 km | F R S |

Variants: **F** forward, **R** reverse, **S** short (uses the fork or a cut across), **L** long (adds a loop or a fork's
long branch).

Link routes (point to point, 3 to 4 minutes each, 10 to 14 km), eight of them:

| Link | From to | Character | Length |
|---|---|---|---|
| K1 | Gull Head to Terracotta Hills | coast, then climb inland, a pass | 11 km |
| K2 | Terracotta Hills to Old Canal Town | vineyards to the plain, a long causeway | 10 km |
| K3 | Marina Mile to Quarry Run | boulevard to scrub and a dust track | 10 km |
| K4 | Skyline Loop to Stack Interchange | towers, then the motorway ring | 11 km |
| K5 | Refinery Mile to Airfield Run | industrial belt to the airport | 11 km |
| K6 | Airfield Run to Silo Plains | flat plains with level crossings | 12 km |
| K7 | Glacier Pass to Fjord Shelf | pass down to the fjord | 12 km |
| K8 | Redrock Canyon to Rainforest Spur | desert to jungle (a day to a rain run) | 14 km |

Cross-region links (for a region unlock moment): K9 Old Canal Town to Skyline Loop (the plain rail line), K10 Silo
Plains to Glacier Pass (the climb). Ten links in total.

Total distinct routes: 15 x 2 (F, R) + 10 short and 4 long variants + 10 links = **about 54 routes**, against 8 in the
reference capture and 6 in our game.

### 5.1 Region A: Sunward Coast (warm, bright, open)

Look: warm light, sea and hills, terracotta, white walls, palms, olives. The friendly region, the first one. Accent
line colour: **white with a gold centre line**.

#### 1. Gull Head [clifftop coast road, golden hour]

Theme: a lighthouse headland with a road that runs along cliffs, through fishing villages and over inlets.
Time: golden hour, low sun from the sea side (long shadows, orange rim light). Palette: sea teal, pale rock,
whitewash, orange sun, green scrub.

Road types: 2+2 undivided on the coast road with a low stone wall on the sea side; a 1+1 village street with
cobbled shoulders; an inlet bridge (concrete arch); a 2-lane tunnel through the headland.
Target lap 120 s, 7.0 km.

Signature set pieces in lap order:
1. Start in a **fishing harbour village**: low white houses, nets on poles, boats on slips, a cobbled square.
2. **Lighthouse climb**: switchback up the headland to a white lighthouse, spiral stripe red-white.
3. **Cliff shelf** with a stone wall and a long drop to surf; sheer rock on the inner side.
4. **Inlet bridge**: a concrete arch over a cove, two big sweepers either side, spray visible below.
5. **Headland tunnel** (500 m, orange lamps, one ventilation shaft showing daylight).
6. **Beach car park crossing**: the road passes between a car park and a beach with umbrellas and a snack kiosk.
7. **Wind-bent pines** on a ridge, a jump at the crest with a view of the sea.
8. **Sea-spray hairpin** with a lifeboat house, then a straight with a row of palms back to the village.
Variants: F, R, S (skip the lighthouse climb by the tunnel), L (adds the beach loop).
Needs: variable lane count (village 1+1), tunnel variants, a fork for the S route, sea-side side mode "wall", props
(boats, nets, lighthouse landmark).

#### 2. Terracotta Hills [vineyard hill roads, switchbacks, afternoon]

Theme: rolling vineyards, stone farmhouses, hill-top villages, cypress rows, ochre soil, terraces.
Time: late afternoon, soft haze, warm light. Palette: ochre, olive green, terracotta roofs, lavender, sky blue.

Road types: 1+1 country lanes with gravel shoulders; a village main street 1+1 with stone arches; a plane-tree
avenue (2+2, trees overhead); a viaduct across a valley. Target lap 140 s, 8.1 km.

Set pieces:
1. **Cypress avenue** at the start: a straight with cypress every 6 m on both sides.
2. **Hill-top village**: a road through a stone gate arch, a church tower, cafe tables on the pavement.
3. **Vineyard switchbacks**: five hairpins stacked on a hillside, rows of vines as a texture.
4. **Stone viaduct**: a tall arched bridge over a valley with a river far below.
5. **Windmill ridge**: a crest jump past an old windmill.
6. **Plane-tree avenue**: the canopy meets over the road; flicker of light through leaves (slow, not strobing).
7. **Farm yard cut-through**: the route threads between barns; hay bales and a tractor on a side track.
8. **Olive terraces** descent into a hairpin, then a straight to the village again.
Variants: F, R, S (a gravel cut-through shortcut), L: link K1 starts here.
Needs: 1+1 and 2+2 sections, canopy-over-road prop, viaduct feature (long bridge, high), fork/shortcut.

#### 3. Marina Mile [resort boulevards, trams, marina, dusk]

Theme: a resort town built round a marina; tram tracks in the boulevards; hotels with neon; palm rows.
Time: dusk, sky gradient from orange to violet, neon just lit. Palette: violet, coral, cyan neon, white.

Road types: **3+3 boulevard with a tram track in the median** (a raised median, tram stops), 2+2 harbour road,
a causeway across the marina with boats on both sides, a roundabout in front of a casino-like hall (no text).
Target lap 105 s, 6.1 km.

Set pieces:
1. **Start on the boulevard** between hotel towers, a tram stop at the median, a tram passing.
2. **Tram level crossing**: the tram tracks cross the road once; a tram crosses in the lap (non-colliding, a
   landmark with a bell).
3. **Marina causeway**: boats and masts both sides, water visible.
4. **Roundabout** round a fountain, a 3-lane roundabout taken as a long drift.
5. **Neon arcade street** (2+2, narrow, shop fronts, awnings, neon).
6. **Hotel drive-through**: a covered porte-cochere crossed by the road (an overhead structure with lamps).
7. **Beach promenade straight**: palm rows, sand on one side, lifeguard towers.
8. **Harbour swing bridge** (flat, with lamp towers), then the boulevard again.
Variants: F, R, L (adds the promenade loop). K3 leaves from the roundabout.
Needs: roundabout, tram median, level-crossing mover, overhead porte-cochere.

#### 4. Quarry Run [open-pit quarry, cement works, noon]

Theme: a huge open-pit quarry with terraced benches, haul roads, cement works, conveyor bridges.
Time: noon, hard sun, white dust haze, short shadows. Palette: white limestone, sand yellow, orange machines,
steel grey, blue sky.

Road types: 2+2 asphalt access road; **a haul road 2+2 on dirt** (lower grip look, tyre track texture); a ramp
spiral down the pit; a 1+1 tunnel under a conveyor. Target lap 110 s, 6.4 km.

Set pieces:
1. **Gatehouse and weighbridge** start (barriers up, striped).
2. **Conveyor bridge** crossing over the road at 15 m height, with stone falling on a belt.
3. **Spiral descent** into the pit: a long spiral with a wall on one side and a drop on the other.
4. **Haul-road straight** with dust plumes from passing trucks and big dump trucks (traffic).
5. **Cement works**: silos, pipes overhead, a pipe rack over the road.
6. **Blasting-bench jump**: a ramp-like crest between two benches.
7. **Crusher tunnel**: a short tunnel under a crusher plant with noise-lamp strips.
8. **Pit-exit climb** with a wall, then back to the gate.
Variants: F, R, S (the straight across the pit floor), K3 arrives here.
Needs: overhead structure (conveyor and pipe rack), dirt road surface, big-vehicle traffic type.

#### 5. Old Canal Town [arcaded old town, canals, evening]

Theme: a walled old town on canals: stone bridges, arcades, market squares, a clock tower, stairs, laundry lines.
Time: early evening, string lights, blue hour. Palette: stone beige, lantern amber, teal water, red geraniums.

Road types: **narrow 1+1 stone-paved streets** (cobble look, tram-less), 2+2 ring road on the old city wall line,
**humpback stone bridges** (small jumps), two gate tunnels through the walls. Target lap 100 s, 5.8 km.

Set pieces:
1. **Gate tunnel** start through the town wall (stone arch, torches).
2. **Market square**: stalls with striped awnings closed up, a fountain in the middle (the road passes round it).
3. **Humpback bridge** over a canal (a small jump), boats moored.
4. **Arcade street**: columns on both sides, lamps inside the arcade, 1+1 narrow.
5. **Clock tower plaza** with a wide turn and a tower at the end of the view.
6. **Canal side road**: water on one side, a wall of houses on the other, bridges over cross-canals every 10 s.
7. **Wall ring road**: 2+2 straight with the old wall and watch towers along one side.
8. **Cathedral square** with big steps, then the gate again.
Variants: F, R. K2 ends here; K9 leaves here.
Needs: narrow 1+1 section, humpback bridge, gate tunnel, cobble road material.

### 5.2 Region B: Iron Basin (night, industry, cities)

Look: the night and the machine. Neon, steel, steam, rain. Contrast and glow. Accent line colour: **orange with
a white edge**.

#### 6. Skyline Loop [finance towers, elevated rails, plazas, night rain]

Theme: a bay-front glass tower district; an elevated railway ring; wet roads with reflections; plazas with
water features; sky bridges. (Not the same as the reference's downtown: a **ring road round a central park**, with
the elevated rail crossing diagonally and a river with three bridge types.)
Time: night, light rain, glow of windows. Palette: cyan, magenta, steel blue, amber.

Road types: 3+3 avenue with tram-free median, 2+2 side streets, a **tunnel under the park** (700 m), **an
elevated expressway running over the avenue** (a stacked pair), 3 bridge types over a river. Lap 110 s, 6.4 km.

Set pieces:
1. **Under the rail**: start under the elevated rail deck, pillars in the median, lamps underneath.
2. **Glass canyon** with towers up to 150 m (landmark: a twisted tower with a light ring).
3. **River bridges**: a lift bridge (lamp towers), a cable-stayed bridge (cables as a rhythm), a steel arch.
4. **Park tunnel** with lamp strips and a mid-tunnel junction (a slip road splits and rejoins).
5. **Plaza chicane**: a pedestrian plaza with water jets as an S-bend between planters.
6. **Skybridge pair** across the avenue (two bridges 15 s apart).
7. **Stacked expressway**: the expressway runs above the avenue for 600 m; the player can see its lamps above.
8. **Stadium forecourt** with floodlights, then the rail again.
Variants: F, R, S (cut through the park tunnel only), K4 leaves from the stacked expressway.
Needs: elevated structure over road, stacked roads, a slip-road fork, wet-road reflections (a shiny road tile).

#### 7. Stack Interchange [motorway stack, ramps, wet night]

Theme: a giant four-level motorway interchange and the ring road round it: ramps overlapping ramps; sign
gantries every 200 m; lit overpasses; service stations.
Time: night, wet. Palette: sodium orange, white, green signs, red tails.

Road types: 3+3 **divided motorway** (central barrier, shoulders), 2+2 ramps (curved, banked), a loop ramp
(270 degrees), a service road 1+1. Lap 125 s, 7.3 km.

Set pieces:
1. **Merge ramp** start: a slip-road merging onto a motorway.
2. **Level 1 to 4**: the route climbs to the top deck on a long spiral, with the lower decks visible below.
3. **Sign gantry forest**: three gantries within 400 m with arrows.
4. **Loop ramp** (270 degrees, banked, drift).
5. **Service station**: a canopy beside the road with fuel pumps (bright white), cars parked.
6. **Under three decks**: 8 s in the dark under stacked concrete with lamp strips.
7. **Noise tunnel**: a glass-roofed tunnel beside housing blocks.
8. **Fork at the stack**: two branches (a fast outer and a short inner), rejoin after 1.5 km.
Variants: F, R, L (the outer branch plus a full second spiral). K4 arrives here; K10 etc.
Needs: divided carriageway, banked curves, a fork/merge, stacked roads, tunnel variant (glass roof).

#### 8. Refinery Mile [refinery, pipes, rail yard, dawn steam]

Theme: a petrochemical works: pipe racks, flare stacks with flames, cooling towers with steam, tank farms, a rail
yard of tank wagons; a heavy-truck road.
Time: dawn, orange sky, steam clouds, a flare giving flicker (kept slow, no flashing). Palette: orange, steel, haze
grey, hazard yellow.

Road types: 2+2 service road with **hazard-striped kerbs**; a 1+1 road between tanks; **a pipe-rack tunnel** (pipes
overhead for 300 m); **a level crossing** of the rail yard; a gantry crane road. Lap 120 s, 7.0 km.

Set pieces:
1. **Gate and weighbridge** start.
2. **Pipe-rack tunnel**: pipes overhead, small flames in the distance.
3. **Tank farm chicane**: round tanks as walls, bund walls as barriers.
4. **Rail-yard level crossing**: a slow tank train crosses (a mover); gates are open; the player passes in front.
5. **Cooling tower plaza**: giant towers with steam, a wide bend.
6. **Flare stack climb**: a ramp up to a road beside a flare.
7. **Truck marshalling yard**: parked trucks both sides (parked-vehicle row).
8. **Conveyor and pipe bridge** across the road, then the gate.
Variants: F, R, S (through the tank farm), K5 leaves from the yard.
Needs: level crossing mover, pipe-rack overhead, parked-vehicle rows, heavy-truck traffic.

#### 9. Airfield Run [airport perimeter, hangars, runway crossings, mist]

Theme: roads round and across a regional airport: perimeter fence road, hangar apron roads, a terminal forecourt,
a **service road that crosses a taxiway** (a plane taxis across, non-colliding), and an underpass beneath a runway.
Time: early morning, mist near the ground, low sun. Palette: pale grey, signal red and white, runway lights
(white, green, blue), sky pastel.

Road types: 3+3 terminal approach with canopy; 2+2 perimeter; **an underpass tunnel beneath a runway** (300 m);
a 1+1 apron road with painted lines. Lap 130 s, 7.5 km.

Set pieces:
1. **Terminal forecourt** with a canopy over the road (overhead), start.
2. **Perimeter fence** straight beside a runway; a plane lands or takes off beside the road at a fixed time.
3. **Taxiway crossing**: lights and a plane crossing slowly (visual only).
4. **Hangar row**: huge doors, light spill, apron road 1+1.
5. **Control tower** bend: a tall tower with a rotating light (slow).
6. **Runway underpass**: tunnel with landing lights above showing as bright strips in the ceiling grates.
7. **Fuel farm** with tanks, **fire-service road** hairpin.
8. **Parking structure ramp** (a spiral through a car park) back to the forecourt.
Variants: F, R, S (skip the apron), K5 ends here, K6 leaves.
Needs: overhead canopy, planes as path-followers, a tunnel under a runway, a spiral through a car park (banked).

#### 10. Silo Plains [wind farm, grain silos, level crossings, stormy dusk]

Theme: wide flat farmland with wind turbines, grain elevators, a long railway beside the road, level crossings and
a storm front on the horizon.
Time: stormy dusk, purple clouds, lightning far away (distant glows, **no full-screen flash**, slow). Palette:
wheat gold, storm purple, steel white turbines.

Road types: **2+2 straight highways with long sight lines** (high speed), 1+1 farm roads, **grade crossings** with
rail, a long **viaduct over a river plain**, a **two-lane bridge with a truss top** (red). Lap 150 s, 8.7 km.

Set pieces:
1. **Grain elevator start**: a concrete elevator and a truck queue.
2. **Turbine avenue**: 20 turbines in a row along the road; blades turn slowly.
3. **Level crossing** with a long goods train (a mover) alongside.
4. **Sharp farm-road dog-leg** (90 degrees) with hay bales as chicane objects.
5. **Truss bridge** over a river with a barge below.
6. **Long straight** (2.5 km) with fence posts and the storm ahead.
7. **Small-town main street** (1+1, gas station, diner, water tower).
8. **Silo cluster** and a rail overpass over the road.
Variants: F, R, L (adds the dog-leg farm loop). K6 arrives here; K10 leaves.
Needs: very long sight lines (distance to fog), level crossing movers, rural 1+1 sections, weather sky.

### 5.3 Region C: Frost and Wild (extremes)

Look: nature at its hardest: snow, fjord, desert, jungle, volcano; **the unlock-late region**. Accent line colour:
**yellow with black-white chevrons, red-white kerbs**.

#### 11. Glacier Pass [snow motorway, tunnels, ice, blue dawn]

Theme: a high mountain pass with a snow-covered motorway, avalanche galleries, tunnels, a glacier tongue, a ski
village. Time: blue dawn with a pink horizon; snow glows. Palette: ice blue, white, pink, dark spruce.

Road types: **3+3 divided motorway** on the approach, 2+2 pass road with snow banks, **avalanche gallery** (a concrete
half-tunnel open on one side), **a 1.2 km tunnel** with lane arrows and warning gantries, a **ski village street**
1+1. Lap 150 s, 8.7 km.

Set pieces:
1. **Motorway climb** with gantries and spray of snow.
2. **Avalanche gallery** (open side shows a drop).
3. **Hairpin stack**: four hairpins with red-white kerbs and chevrons.
4. **Glacier viewpoint**: ice wall beside the road, blue light.
5. **1.2 km tunnel** with lane arrows, orange lamps, a mid-tunnel ventilation hall.
6. **Ski village** with lift stations overhead (a gondola cable crosses over the road).
7. **Snow-plough lane**: slow traffic (plough and gritter) as obstacles.
8. **Bridge over a frozen gorge**, then the motorway.
Variants: F, R, S (the gallery shortcut). K7 leaves; K10 arrives.
Needs: long tunnel variants, divided carriageway, snow surface and spray, gondola overhead.

#### 12. Fjord Shelf [cliff road over a fjord, tunnels, ferry ramp, fog]

Theme: a road cut into fjord walls, waterfalls, short tunnels one after another, a ferry terminal, a suspension bridge
over the narrows. Time: overcast, low fog layers, soft light. Palette: slate, deep teal, moss green, orange buoy.

Road types: 1+1 cliff shelf (narrow, wall above, water below), 2+2 near the ferry terminal, **a chain of 6 short
tunnels**, a suspension bridge (2+2). Lap 140 s, 8.1 km.

Set pieces:
1. **Ferry terminal** with queuing trucks and a ramp (start).
2. **Waterfall under the road** (a culvert and mist).
3. **Tunnel chain**: six tunnels, each with a different mouth shape, short, with daylight windows.
4. **Suspension bridge** over the narrows (cables, towers, fog in the span).
5. **Fish-farm village** on stilts, a wooden jetty beside the road.
6. **Cliff shelf with fog banks** that hide the far road for 2 s.
7. **Rockfall net** gallery (steel mesh over the road).
8. **Hairpin descent** to the ferry again.
Variants: F, R. K7 arrives here.
Needs: fog layers (haze bands), narrow 1+1, short tunnel chain, suspension bridge feature.

#### 13. Redrock Canyon [desert canyon, arches, dry riverbed, midday]

Theme: a canyon road cut through red sandstone, natural arches, a dry riverbed crossing, a ghost-town stretch, a
dam. Time: midday glare, heat shimmer (low-key). Palette: red, orange, cream, deep blue sky.

Road types: 2+2 canyon road (a very wide road for the scale), **dry-ford crossing** (a causeway dips through a wash,
a small dip), a narrow **1+1 rock arch tunnel**, a 1+1 ghost-town street. Lap 125 s, 7.3 km.

Set pieces:
1. **Canyon mouth** with sandstone walls 50 m high.
2. **Rock arch** over the road (a natural arch, a landmark).
3. **Dry ford**: a dip with sand on the road and a depth change (a jump out).
4. **Ghost town** main street: wooden fronts, a water tower, tumbleweed props.
5. **Dam crest road**: concrete wall, a 60 m drop to one side, a spillway.
6. **Mesa switchbacks** with a view of the canyon.
7. **Narrow slot canyon** (1+1) with walls close; light shafts.
8. **Abandoned mining ruin** on a ridge (rusted headframe, rail trucks), then back to the canyon mouth.
Variants: F, R, S (the slot canyon). K8 leaves.
Needs: huge rock props, sand patches, light shafts, narrow 1+1 canyon.

#### 14. Rainforest Spur [jungle road, timber bridges, waterfalls, rainy evening]

Theme: a jungle road along a river gorge: huge ferns, vines, a research station, timber and rope bridges (as
looks), waterfalls, a logging camp. Time: rainy evening, mist, wet reflections. Palette: deep green, brown, mist
white, lantern yellow.

Road types: 1+1 forest road, 2+2 at the logging camp, **timber bridges** (a plank deck look, with low rails), a
tunnel of trees (a canopy over the road). Lap 130 s, 7.5 km.

Set pieces:
1. **Logging camp** start: stacked logs, a timber crane, trucks.
2. **Canopy tunnel**: trees meet overhead; green light.
3. **Timber bridge** over a gorge (plank deck, a rattle).
4. **Waterfall splash** beside the road, spray on the camera.
5. **River ford**: shallow water across the road (a splash and slow-down feel).
6. **Research station** with lit windows and a radio mast.
7. **Hairpin on mud** with orange tyre tracks.
8. **Rope-bridge look** over the gorge (a viewpoint), then the camp.
Variants: F, R. K8 arrives.
Needs: canopy-over-road prop, rain on the screen, water surfaces and splashes, timber bridges.

#### 15. Cinder Rim [volcanic crater road, lava glow, black rock, night]

Theme: a road round a crater rim, black lava rock, steam vents, a lava-lit gorge, a visitor centre, a cable-stayed
bridge. Time: night, red glow on the clouds; ash drifts slowly. Palette: black, ember orange, steel blue.

Road types: 2+2 crater rim road with low walls; 1+1 over a **lava field** (pavement on a causeway); a tunnel through
a lava tube; a gorge bridge. Lap 120 s, 7.0 km.

Set pieces:
1. **Visitor centre** start with a glass roof lit red.
2. **Steam vents** at the roadside (white plumes, slow).
3. **Lava-tube tunnel** (rough walls, orange glow at the far end).
4. **Lava field causeway** with glowing cracks both sides.
5. **Crater rim sweeper**: a 2 km curve with a drop to the crater lake.
6. **Gorge bridge** (cable-stayed) with red light below.
7. **Ash-cloud cutting**: low visibility for 5 s.
8. **Observatory hairpin** and back.
Variants: F, R, S (skip the lava field). Final-region showpiece.
Needs: glow sprites, ash particles, tunnel variant, strong colour grade.

### 5.4 Feature summary for the engine

| Feature | Needed by locations | Priority |
|---|---|---|
| **Variable lane count and road width by section** (1+1 to 3+3, shoulders, parking bays) | all | **must** |
| **Divided carriageway** (median barrier, oncoming across it) | 7, 11, 9, 6 | high |
| **Overhead structure over road** (deck with columns, truss, skybridge, canopy, conveyor, gondola, pipe rack) | 3, 4, 6, 8, 9, 11, 13 | **must** |
| **Stacked roads / elevated road over another road** | 6, 7 | high |
| **Long tunnels (1 km+) and tunnel variants** (profile, lighting, lane arrows, glass roof, lava tube, runway underpass) | 1, 6, 9, 11, 12, 15 | high |
| **Forks and shortcuts** (branch and merge) | 1, 2, 4, 6, 7, 8, 11, 13, 15 | high |
| **Junctions with decals, closed side streets** | 5, 6, 3, 10 | medium |
| **Junction with real cross traffic** | none required | optional |
| **Roundabout** | 3, 5 | medium |
| **Level crossings with moving trains and trams** (non-colliding movers) | 3, 8, 10 | medium |
| **Path-followers** (planes, boats, trains, gondolas) | 1, 3, 8, 9, 10, 11 | medium |
| **Banked curves and loop ramps** | 7, 9 | medium |
| **Reverse direction** (mirror lanes) | all | **must** |
| **Point-to-point routes with chained sections** (lap counter off) | the 10 link routes | **must** |
| **Surface materials**: snow, dirt, cobble, brick, wet, sand patches | 2, 4, 5, 6, 11, 13, 14 | medium |
| **Weather and sky per location**: rain on lens, fog bands, storm sky, ash | 6, 10, 12, 14, 15 | medium |
| **Big landmark props** (lighthouse, dome hall, stadium, silo, turbine, cooling tower, arch) | all | **must** (one per location) |
| **Prop kit density**: chevron rows, cones, awnings, bus stops, billboards, flags, bollards | all | **must** |
| **Parked-vehicle rows and big-vehicle traffic classes** (dump truck, plough, tank truck) | 4, 8, 11, 12 | low |

### 5.5 Build order proposal

1. Variable lane count + reverse + point-to-point routes (unlocks all variants).
2. Overhead structures + prop kit + landmark per location (the "memorable" step).
3. Tunnel variants + forks.
4. Four locations first as a vertical slice, one per kind: **Marina Mile** (city, boulevards, tram), **Gull Head** (coast,
   cliff), **Glacier Pass** (snow, long tunnel), **Skyline Loop** (canyon, elevated).
5. Link routes K1, K4, K7 to prove the link concept.
6. The remaining eleven.

### 5.6 Per-location checklist for the world builder

For every location, before it counts as done:
- At least **6 signature set pieces** in a fixed order, each visible from 5 s away and different from the previous one.
- At least **3 different cross-sections** inside one lap.
- At least **one overhead structure** and **one landmark** that a player can name.
- At least **8 roadside object classes** present at their spacing from section 2.0.
- A **distinct time of day, sky and accent line colour**.
- A new thing in the frame about **every 4 to 6 s** at 200 km/h.
- Lap time between 100 and 180 s with the autopilot (the link routes 180 to 270 s).

---

## 6. Open questions and things not visible

1. **Time of day and weather.** Black sky in every driving frame; blue and sunset skies appear only on loading cards.
   We do not know which events run day, dusk or night. We chose freely.
2. **Reverse and short variants.** Never seen. A repeated route always started in the same place in the same direction.
   The "preview lap" rows at one location suggest several routes; not verified.
3. **Cross traffic at junctions.** Not seen; side streets are blocked with arrow walls, cones or barriers. We cannot say
   whether other routes have moving cross traffic.
4. **Forks and shortcuts.** Not clearly seen. The two crash-junction diamonds on the location maps imply junction
   layouts, but that mode is not in the video.
5. **Exact number of locations.** Pins 1, 3, 4, 5, 6, 9 and 18 were read; pins 2, 7, 8, 10 to 17 were not. The estimate of
   about 18 comes from the highest number read and is not proof.
6. **Road width in metres.** Not measurable. Lane counts are by eye from the car and line widths. The car width of about
   1.8 m [est] gives about 3.3 to 3.6 m per lane.
7. **Billboard, shop sign and road sign wording.** Not recorded, by rule; we use pictograms.
8. **Spacing of objects.** All spacings are estimates from the 4 s sampling and car speed; the true values may differ
   by 30 %.
9. **Which sections of V4, V6 and V8 are which**: these routes were seen only once and only through crash and
   cutaway shots; the section walks have 4 s to 8 s of uncertainty.
10. **Audio ambience by place** (waves, wind, city hum): not examined here.
11. **Pedestrians, animals, planes, boats**: none seen; our proposed movers (trains, planes, boats) are our own
    additions.
12. **Whether the lake route has a night-time or alternative look.** Unknown.
13. **Elevation numbers.** Heights of climbs and towers are estimates by comparing object size with the car.
14. **Long-tunnel lengths** are speed x time on a few frames and could be 30 % off.
15. **Is a long link (V5) a normal event kind or a series special?** It was seen only in the series; the plan should
    treat it as a design choice that fits the reference.

---

## 7. What to read first if you only have ten minutes

- Section 0 (why the world feels small).
- Section 2.0 (elements every route shares) and 3 (techniques).
- Section 4.2 (ranked gaps).
- Section 5.0 (the table of 15 locations), then your own location in 5.1 to 5.3.
