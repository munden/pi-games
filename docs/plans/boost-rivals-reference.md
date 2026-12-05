# Boost Rivals: mechanics reference from the owner's gameplay video

Source: one 73 min 04 s gameplay capture (1280x720, 60 fps, stereo audio) of the opening hours of a
mid-2000s aggressive arcade racer, supplied by the maintainer as the primary reference.

**Scope and the line we hold.** This document records how the reference *plays*: rules, systems,
numbers, pacing, feedback timing, camera behaviour. It deliberately does not record protected expression:
no names of the game, its modes, events, cars, tracks, music or reward words; no track layouts; no car
shapes or liveries; no HUD artwork or fonts. On-screen words are paraphrased into neutral terms
("wreck", "ram", "rampage mode", "slow-motion steer"). Nothing here should be used to copy the look.

**How to read the numbers.** Every number comes from frames or audio of the video; the timestamp
(video time, `m:ss` or `h:mm:ss`) is given. Confidence markers:
- **[read]** read directly from an on-screen number.
- **[meas]** measured from frame positions or timing (resolution given where it matters).
- **[est]** estimated; treat as a starting value for tuning.
Speeds are the speedometer's own unit (mph) because that is what was read.

**Coverage.** Whole video mapped at 1 frame per 5 s (30 contact sheets). All 47 minutes of driving
read at 1 frame per second (bottom HUD strip: speed, boost bar, risk labels). All three rampage/clock
events and race 1 additionally at 1 fps on the top HUD strip. Selected moments at 2 to 5 fps
(starts, crashes, wrecks, drifts, side fights, bar behaviour). A per-frame (5 fps) letterbox detector
run over the entire video located every crash camera and every rival-wreck camera automatically.
Audio: loudness per 5 s for the whole video, band energies at 0.5 s around one crash and one wreck,
four spectrograms. No frame-by-frame (60 fps) pass was made over the whole video.

---

## 1. Video map

| Start | End | What it is |
|---|---|---|
| 0:00 | 0:34 | Publisher/developer logos |
| 0:34 | 1:28 | Attract video (pre-rendered gameplay montage) |
| 1:28 | 1:36 | Title screen |
| 1:36 | 2:12 | Profile creation (name entry) |
| 2:12 | 2:20 | Main menu (tour, single event, multiplayer, online, driver details) |
| 2:20 | 2:44 | Region select, location map, event list |
| 2:44 | 3:04 | Car select (first class) |
| 3:04 | 5:06 | Non-interactive tutorial video (2 min) |
| 5:07 | 5:18 | Loading screen with a tip card |
| 5:18 | 9:16 | **Event 1: race**, 6 cars, 2 laps, mountain-road location |
| 9:17 | 10:30 | Results, save, points breakdown, wreck breakdown, checklist |
| 10:30 | 11:20 | Map, event list, car select, loading |
| 11:20 | 14:50 | **Event 2: rampage** (wreck rivals against a 3:00 clock), city |
| 14:50 | 16:54 | Results and three car-unlock presentations |
| 16:54 | 17:42 | Map, car select, loading |
| 17:42 | 19:50 | **Event 3: duel** (1 rival, 1 lap), waterfront city |
| 19:50 | 20:54 | Results, rival's car won, special event unlocked |
| 20:54 | 21:32 | Region select (a second region opens for one event), loading |
| 21:32 | 22:58 | **Event 4: special hot lap** in a far faster car, 1 lap against medal times |
| 22:58 | 24:12 | Results (continue/retry), map, car select, loading |
| 24:12 | 27:50 | **Event 5a: series race 1 of 3**, 6 cars |
| 27:50 | 28:26 | Race result, series standings, next-race menu, loading |
| 28:26 | 31:31 | **Event 5b: series race 2 of 3** (one long lap, different route) |
| 31:31 | 31:58 | Standings, loading |
| 31:58 | 36:07 | **Event 5c: series race 3 of 3** |
| 36:07 | 38:45 | Series result, new car class unlocked (video + four car presentations) |
| 38:45 | 39:25 | Map, car select (second class), loading |
| 39:25 | 44:07 | **Event 6: race**, 6 cars, 3 laps, city, second car class |
| 44:07 | 45:45 | Results, car unlock, map, car select, loading |
| 45:45 | 47:46 | **Event 7, attempt 1: elimination race**; player eliminated at end of lap 1 |
| 47:46 | 48:00 | Fail screen, retry confirm, loading (15 s total) |
| 48:00 | 56:36 | **Event 7, attempt 2: elimination race**, 6 cars, 5 laps, won |
| 56:36 | 58:30 | Results, third region opens for one special event, loading |
| 58:30 | 1:00:25 | **Event 8: special hot lap** in an open-wheel car, 1 lap |
| 1:00:25 | 1:01:47 | Results, map, car select, loading |
| 1:01:47 | 1:05:24 | **Event 9: rampage**, second car class, city |
| 1:05:24 | 1:07:52 | Results, car unlock, checklist trophy, map, loading |
| 1:07:52 | 1:12:07 | **Event 10: duel**, 1 rival, 1 long lap |
| 1:12:07 | 1:13:04 | Results, rival's car won; video ends in the results flow |

Driving time is about 46.5 min of 73 min (64 %). Not shown anywhere in the video: the crash-junction
puzzle mode, multiplayer, online, pause menu, options.

---

## 2. Game structure

### 2.1 Events played, in order

| # | Mode | Class | Cars | Laps | Driving time [meas] | Result | Player crashes | Rivals wrecked [read] |
|---|---|---|---|---|---|---|---|---|
| 1 | Race | first (compact) | 6 | 2 | 233 s (5:22.5 to 9:15.5) | 1st, gold | 1 | 9 |
| 2 | Rampage | first | player + respawning rivals | clock 3:00 | 207 s real | gold | 3 | 13 |
| 3 | Duel | first | 2 | 1 | about 124 s (lap 1:58.60) | won | 0 | 2 |
| 4 | Special hot lap | top class (loaned) | 1 | 1 | 84 s | medal not confirmed | 2 | 0 |
| 5a | Series race 1/3 | first | 6 | not read | about 217 s | 1st | 1 | 12 over the |
| 5b | Series race 2/3 | first | 6 | 1 (lap 2:56.93) | 184 s | 1st | 1 | three races |
| 5c | Series race 3/3 | first | 6 | 2 | 249 s | 1st, series gold | 3 | |
| 6 | Race | second (muscle) | 6 | 3 | 280 s | medal icon looks gold | 5 | 6 |
| 7a | Elimination | second | 6 | 5 | 117 s | eliminated, no medal | 3 | 2 |
| 7b | Elimination (retry) | second | 6 | 5 | 515 s | 1st, gold | 2 | 12 |
| 8 | Special hot lap | open-wheel (loaned) | 1 | 1 | 112 s (1:51.58) | bronze | 4 | 0 |
| 9 | Rampage | second | as event 2 | clock 3:00 | 215 s real | gold | 5 | 15 |
| 10 | Duel | second | 2 | 1 | 253 s (4:12.76) | won | 0 | 1 |

Observations:
- Event length is **1.5 to 4.5 minutes**, except the 5-lap elimination (8.6 min). Laps are long:
  best laps read were 1:34.36, 1:41.04, 1:58.60, 2:56.93, 4:12.76. Lap 1 of event 6 took 108 s.
  Lap counts seen: 1, 2, 3, 5.
- Grid is always **6 cars** in races; the player starts **4th of 6** (5:22, 48:01) with rivals 1 to 3
  car lengths ahead. Duels start side by side, player shown 1st of 2 (17:44).
- Every event begins with a **rolling start at 50** on the speedometer; there is no standing start
  and no countdown lights. A two-step text cue (ready, then go; about 0.5 s each) appears mid-screen.

### 2.2 Tour structure seen [read]

- Three regions on a globe. Counters: region A 55 events, region B 70, region C 48; total 173.
  Only region A is open at the start. Regions B and C each opened for **one invited special event**
  (after events 3 and 7) long before their normal events.
- A region is a map with numbered location pins; a pin holds 4 to 6 events. Seen: location 1 has 4
  (race, three-race series, elimination, special event), location 2 has 6 (preview lap, rampage,
  race, race, rampage, preview lap), location 3 has 4 (hot lap, duel, series for the second class,
  preview lap). New pins and new events carry a "new" tag.
- Progress after 73 minutes: 9 medals/wins of 173, two car classes, three locations.

### 2.3 Medal thresholds seen [read]

| Mode | Gold | Silver | Bronze |
|---|---|---|---|
| Race, elimination | 1st | 2nd | 3rd |
| Series (3 races; points 6, 4, 3, 2, 1, 0 for 1st to 6th) | 1st overall | 2nd overall | 3rd overall |
| Rampage, first class (event 2) | 5 wrecks | 3 | 1 (bronze banner appeared on the first wreck) |
| Rampage, second class (event 9) | 10 wrecks | 7 | 3 |
| Special hot lap 1 (event 4) | 1:13.00 | 1:20.00 | 1:28.00 |
| Special hot lap 2 (event 8) | 1:35.00 | 1:45.00 | 2:00.00 |
| Duel | win only (prize is the rival's car) | | |

The intro card of every event shows the three thresholds for 2 to 3 s before control is given.

### 2.4 What unlocks what [read]

| When (video time) | Trigger | Reward |
|---|---|---|
| 9:20 | Gold in event 1 | 3 new events, 5 checklist goals ticked |
| 15:00 to 16:50 | Event 2 pushed totals over three thresholds at once | car at 10,000 career points; car at 25,000 points; car at 15 career wrecks |
| 19:55 | Duel won | the rival's car; 2 new events; invitation to special event in region C |
| 28:00 | During the series | a car (trigger not read) |
| 36:10 to 38:40 | Series gold | **second car class** (3 cars shown one by one) + its events; a car for 4 golds; a car at 30 career wrecks |
| 44:30 | Event 6 | car at 50,000 career points; 2 new events |
| 57:00 | Elimination gold | 2 new events; invitation to special event in region B |
| 1:05:55 | Event 9 | car at 60 career wrecks; a trophy for completing the first checklist tier |
| 1:12:10 | Duel won | the rival's car |

Two career counters drive car unlocks and are shown after **every** event with "next car at N":
career points (thresholds seen 10,000 / 25,000 / 50,000 / 100,000) and career wrecks (15 / 30 / 60 / 100).
A four-tier checklist of five wreck-related goals per tier gives extra goals (first wall wreck, first
revenge wreck, N wrecks in one race, and so on).

**Cadence:** in 13 event runs the player received at least 11 cars, one new class, 9+ new events and
two regional invitations. Something new was awarded after **every event except the two hot laps and the
failed attempt**; the longest gap without a car was about 13 minutes.

### 2.5 Time outside driving [meas]

| Between | Seconds | Made of |
|---|---|---|
| Boot to first control | 322 | logos 34, attract 54, profile 36, menus 52, tutorial 122, load 11 |
| Event 1 to 2 | 125 | results and breakdowns 73, map/list/car 34, loading 12 |
| Event 2 to 3 | 174 | results + three car reveals 124, menus 40, loading 10 |
| Event 3 to 4 | 104 | results 64, menus 30, loading 10 |
| Event 4 to 5a | 75 | |
| Inside the series | 37 and 27 | result 4, standings 8, menu 3, loading 10, intro card 3 |
| Event 5 to 6 | 200 | class-unlock video 18, four car reveals about 14 s each |
| Event 6 to 7 | 100 | |
| Fail to retry | 15 | fail screen, confirm, loading 4 |
| Event 7 to 8 | 117 | |
| Event 8 to 9 | 84 | |
| Event 9 to 10 | 150 | |

Loading before an event is 8 to 12 s (audio is silent during it: 5:10, 11:10, 17:35, 21:25, 24:05,
39:15, 45:35, 58:25, 1:01:40). Loading after an event is 3 to 4 s, followed by an autosave notice.
A plain event-to-event turn-around with no unlock is 75 to 100 s; unlock presentations double it.

---

## 3. Driving and camera, measured

### 3.1 Car on screen [meas, from gridded 640x360 frames]

| State | Example | Car width (% of screen width) | Car centre (x, y in %) | Notes |
|---|---|---|---|---|
| Intro (first 2 s) | 5:23.0 | about 60 | lower left | camera orbits close to the car, then settles behind |
| Cruise / boost, compact | 5:50.0, 5:53 | 25 | 50, 66 | car spans y 51 to 81 % |
| Boost, wide top-class car | 21:50.5 | 30 | 50, 66 | |
| Over a crest (air) | 5:51.5 | 13 | 50, 55 | camera stays low behind; car shrinks for under 1 s, then returns |
| Drift | 5:53.2, 41:21.5 | 25 to 28 | 46 to 55, 66 | car yawed 20 to 40 degrees, 3 to 5 % off centre for the length of the drift |
| Look back | 17:46, 17:52 | car not drawn | | instant cut to a rear-facing view, under 1 s each, instant cut back |

- Horizon / vanishing point sits at **40 to 45 % of screen height**; the road fills the lower 55 %.
- The camera does not visibly pull back or change field of view between 120 and 160; the car's
  on-screen size is the same at 141 and 159 (5:50.0 vs 5:53.2). Speed is sold by blur, streaks and
  shake instead (section 9). A field-of-view change could not be confirmed or excluded.
- Corner lag: the car slides 3 to 5 % of screen width off centre while yawed and re-centres within
  about 0.5 s of the drift ending (5:53 to 5:54, 41:21 to 41:23). No larger lag was seen.
- Braking: brake lights light (49:02.0, 52:56.2); no visible camera change. Not enough clean braking
  in the video to measure deceleration.

### 3.2 Acceleration from the rolling start [read, 0.5 s steps]

t = seconds after the speedometer first moves off 50.

| t (s) | Race 1, compact (5:22.5) | Series race, compact (24:13.5) | City race, muscle (39:27) | Rampage, compact (11:23) | Hot lap, top class (21:34.6) |
|---|---|---|---|---|---|
| 0.0 | 50 | 50 | 50 | 50 | 50 |
| 1.0 | 50 | 49 | 50 | 65 | 60 |
| 1.5 | 55 | 57 | 55 | 68 | 70 |
| 2.0 | 60 | 60 | 59 | 75 | 80 |
| 2.5 | 67 | 66 | 67 | 82 | 88 |
| 3.0 | 74 | 73 | 76 | 88 | 95 |
| 3.5 | 80 | 79 | 80 | 89 | 101 |
| 4.0 | 82 | 82 | 85 | 93 | 107 |
| 4.5 | 87 | 85 | 92 | 98 | 115 (boost pressed) |
| 5.0 | 92 | 89 | 96 | 102 | 137 |
| 5.5 | 96 | 93 | 99 | 106 | 164 |
| 6.0 | 97 | 96 | 104 | 108 | 182 |
| 6.5 | 100 | 100 | 108 | 109 | 181 |
| 7.0 | 103 | 103 | 112 | 112 | 179 |
| 8.0 | 109 | boost: 120 | 119 | 115 (at 7.5) | 179 |
| 9.0 | 113 | boost: 153 | 123 | | 180 |
| 10.0 | 115 | boost: 160 | | | 180 |
| 12.5 | 123 | | | | (202 from 21:49.6) |

In races the first second holds at 50 (the car is not yet under control while the intro camera
settles). The duel start (17:44, 1 s steps): 50, 62, 73, 86, 92, 93, 102, 105, 106, 111, 119, 128.
Elimination start, muscle (48:01, 1 s steps): 50, 64, 74, 83, 95, 101, then 121 with boost.

### 3.3 Top speeds [read]

| Class | No boost | Boosting | Ratio |
|---|---|---|---|
| First (compact) | 117 to 124 | 159 to 160 | 1.30 |
| Second (muscle) | not isolated | 164 to 165 | |
| Top class (hot lap 1) | 179 to 183 plateau | 201 to 202 steady, 212 peak (22:07) | 1.12 |
| Open-wheel (hot lap 2) | not isolated | 199 to 209 | |

Boost acceleration: 100 to 160 in 2.0 s in the compact (24:23.5 to 24:25.5: 100, 120, 139, 153, 160);
112 to 147 in 1.6 s (5:47.4). The boosting top speed is a hard, flat cap: the readout sits on 159/160
for seconds at a time.

### 3.4 Corners and drifting

- Cornering speeds at full boost in the compact: 116 to 135 in tight bends, 140 to 150 in sweepers,
  against 159 on straights (7:44 to 8:10). Top-class car: 169 to 188 in bends against 202.
- Drift entry: the tutorial video states the input (brake, then accelerate, while steering). In play,
  brake lights are visible at the start of drifts (49:02.0, 52:56.2). The exact window is not visible.
- Yaw angle 20 to 40 degrees [est from the visible rear quarter]. White tyre-smoke plumes from both
  rear wheels for the whole drift; a small "drift" label with 1 to 3 stars sits above the boost bar
  while it lasts.
- Duration 1 to 3 s typically; "longest drift" results of 487 to 754 ft were read on results screens.
- Speed lost: **small**. 137 to 131 over a 1.5 s drift, then 151, 158, 162 at 0.5 s steps with boost
  (41:21 to 41:23.5). A low-speed drift at the duel start lost nothing (93 to 105 while sliding).
  Drifting is cheaper than braking and pays boost: it is the default way to take any bend.
- Recovery is automatic and fast: the car straightens within about 0.5 s of leaving the bend.

### 3.5 Contact: scrape versus crash

| Contact | Example | Outcome |
|---|---|---|
| Side contact with a rival | 39:37.8 to 39:38.8 | no crash; dense sparks; 118 to 102 in 1 s; pays risk rewards |
| Ramming a rival from behind | 5:37.4 | no crash; 124 to 117; reward |
| Glancing contact with a wall or rail | throughout | no crash; sparks, speed loss |
| Blunt end of a barrier or head-on into a wall | 39:43.4 at 123; 52:56.6 at 110 | instant crash |
| Same-way traffic hit from behind, or hit while sliding | 7:18.8 at about 140 | crash |
| Oncoming traffic | 49:02.4 at 147 | crash, car launched off the road |

The video does not show a compact car shoving traffic out of the way without crashing; every clear
traffic hit by the player ended in a crash. Whether lighter traffic can be pushed aside is an open question.

### 3.6 Jumps

Crests give short air (reward popups read 0.2 to 0.6 s). The camera stays behind and low, the car
shrinks on screen for under a second, and a popup with stars appears (10 points with one star at
5:50; 50 with two at 26:00). Landing while drifting is a common crash cause (52:56). During crashes
the wreck's air time is counted live up to 2.9 s (49:05).

---

## 4. Boost system

**Bar.** Bottom-left of the screen, x from 3.5 % of screen width; height about 3 %; drawn as a row of
small chevron segments (about 20 per unit, not individually countable in the capture). One unit of
length is about 13 % of screen width. The bar has four lengths: x1 (ends near 17 %), x2 (30 %),
x3 (about 39 %), x4 (47 %); a small multiplier tag ("x2" to "x4") sits at its right end. Empty
segments are dark outlines; the filled part is an animated flame texture whose leading tip turns
blue-white while boosting. [meas at 5:41 to 6:28]

**Start of event.** Length x1, completely empty (5:22). In the special hot laps it starts at x4 length,
empty, and behaves differently (below).

**Filling** (bar read at 5 fps):
- Staying close behind a rival for about 3.5 s took the x1 bar from empty to roughly full
  (5:33.0 to 5:36.5). That is about 0.3 unit per second, the fastest continuous source seen.
- Drift, oncoming-lane driving and near misses each add visibly while their label is lit; with all
  three in play the bar refilled as fast as it burned (7:32 to 8:10).
- **Wrecking a rival fills the whole bar** and lengthens it by one unit: full x2 immediately after
  the first wreck (5:40.6); x3 and full after the second (6:00.8, fill animated over about 1.5 s);
  x4 after the third (6:13). x4 was the maximum seen in the whole video.
- The bar does not decay when unused (5:54 to 5:57, flat).

**Burning.** Could only be bounded, because the player never burned in a straight line without also
earning: one unit lasted **about 6 to 8 s** [est] (5:47.6 to 5:53.4, one unit in 5.8 s while drifting;
7:24.2 to 7:27.8, about half a unit in 3.6 s while tailgating). The boost button can be pressed at any
fill level; it was used with a nearly empty bar after respawns.

**Chains.** No separate "chain" indicator or counter appeared in this video. What a long burn looks
like in practice: with an x4 bar and constant risk the player held boost for 38 s (7:32 to 8:10)
with the bar staying visibly full, speed 150 to 160 on straights and 116 to 135 in drifts.

**Crash.** After the crash at 7:18.8 the bar came back one step shorter (x4 to x3) and about half
full. The tutorial video also states that a crash costs a chunk of the bar. Exception: when the
player's wreck took out rivals during the crash (52:56), the bar came back still at x4.

**Hot-lap mode.** The x4 bar lit up after a few seconds and then stayed full through about 30 s of
continuous boosting (21:44 to 22:15) and was full again after each crash. In this mode boost is
effectively unlimited once lit.

**Rampage mode.** Bar starts x1 and grows with wrecks as in a race (x2 by wreck 1 at 1:02:20, x3 at
1:02:28, x4 at 1:03:08).

---

## 5. Risk rewards and scoring

### 5.1 Two display layers

1. **Ongoing-risk label**: small text plus 1 to 3 stars directly above the boost bar (x 3 to 15 %,
   y about 84 %), lit while the risk continues. Up to two labels stack on two lines (near miss + drift
   at 41:21; rub + grind at 39:38).
2. **Award popup**: centre of the screen at y 28 to 30 %, about 35 % of screen width. A diamond icon
   slams in at 2 to 3 times final size and shrinks to rest in 0.4 s, the word follows, the point value
   appears last to the right; holds about 1.2 to 1.8 s; then flies off. A new award replaces the
   current one; they do not queue visibly.

A small running event score sits top-centre and counts up as points arrive; it is hidden when idle.

### 5.2 Reward types seen [read]

| Reward (neutral name) | Trigger | Points seen | Example |
|---|---|---|---|
| Tailgating | close behind a rival for a few seconds | 5, 10 (higher grade) | 5:36, 39:42 |
| Oncoming | driving in the oncoming lane; grade grows with distance | 75 at two stars | 21:50 |
| Near miss | passing traffic closely | 10 | 41:16 |
| Drift | sustained slide | 20 at one star | 41:23 |
| Air | wheels off the ground | 10 at one star, 50 at two | 5:50, 26:00 |
| Ram | hitting a rival from behind | 20 | 5:37.6 |
| Side rub / grind | sustained side contact with a rival | 5, 15 | 48:12, 1:10:00 |
| Overtake | gaining a place | 100 into 3rd, 200 into 2nd | 39:36 to 39:38 |
| Crash consolation | after each own crash, named by crash type | 25, 40 (up to 90 in a results total) | 7:24, 49:07 |
| Rival wreck | see 5.3 | 150 base in races | 5:39 |
| Checklist goal met | first time a goal is completed | banner only | 53:02 |

Stars are a three-step grade of the same risk; values rise with grade. The exact distance or time
thresholds per grade could not be read.

### 5.3 Wreck awards

A wreck is announced in the top-left of the letterboxed wreck camera (section 7.2) with a type and a
value. Types seen: plain; into a wall; into traffic; rival crashes by itself while being pressured;
location-specific special (also saved as a snapshot in an album); N in a row; revenge on the rival
that last wrecked the player; double wreck with the player's own wreck during a crash.

Race values: 150 for the first wall wreck in three different events (5:39, 39:39, 48:09). Event 1
paid 6,050 for 9 wrecks, so later wrecks pay more; the rule (growth per wreck, or by multiplier
level) could not be isolated. Rampage values are in section 8.

### 5.4 Results statistics [read]

- Finish panel: place; best lap; longest drift (ft); longest oncoming run (ft), each with a "record" tag.
- Points breakdown: wreck bonus, aggressive driving, crash bonus, driving skills, total; then career
  total and "next car at".
- Wreck breakdown: slow-motion-steer wrecks, location-specific wrecks, standard wrecks, total; career
  wrecks and "next car at".

| Event | Wreck bonus | Aggressive | Crash | Skills | Total |
|---|---|---|---|---|---|
| 1 race | 6,050 | 610 | 40 | 1,160 | 7,860 |
| 2 rampage | 26,900 | | | | 26,900 |
| 3 duel | 600 | 135 | 0 | 380 | 1,115 |
| 4 hot lap | | | 90 | 425 | 515 |
| 5 series | 4,750 | 2,045 | 170 | 3,040 | 10,005 |
| 6 race | 3,400 | 950 | 150 | 910 | 5,410 |
| 7b elimination | 6,850 | 795 | 50 | 2,680 | 10,375 |
| 8 hot lap | | | 140 | 180 | 320 |
| 9 rampage | 18,000 | | | | 18,000 |
| 10 duel | 150 | 65 | 0 | 680 | 895 |

Wrecks are worth five to ten times everything else combined. Points do not decide medals in races;
they feed the career counter that unlocks cars.

---

## 6. Rivals and traffic

### 6.1 Rivals

- Five rivals in races, one in duels. In rampage a fresh rival keeps arriving; each is marked with a
  blue downward triangle overhead (13:20).
- Every rival carries a floating place tag above its roof; the tag grows large and turns red-orange
  when the rival is alongside (7:18, 48:07).
- **Gap messages**: at lap lines and other checkpoints a line at top-centre (y about 11 %) states the
  gap to the car ahead or behind in whole seconds for about 4.5 s. Read: 1 s ahead (6:40, 49:01),
  2 s ahead (9:06, 18:20), 1 s behind (47:30), 2 s behind (32:36), 10 s behind (41:15.5). A second
  line warns when a rival is right behind (18:20).
- **Bunching.** While leading, the gap read was always 1 to 2 s. After two crashes on lap 1 of event 6
  the player was 10 s behind in 3rd at the lap line and still finished with what looks like a gold
  icon two laps later. One 5 s crash cost 0 to 4 places (section 7.1), so the pack runs within about
  5 s of the player most of the time. This is consistent with strong rubber-banding but the video
  cannot separate it from player skill.
- **Aggression.** Rivals lean on the player side to side at speed (7:17, 39:37, 48:11); one player
  crash in rampage is credited to a rival (1:02:06). Rivals also crash on their own under pressure
  (41:08). Rival-on-rival wrecks without the player were not positively identified.
- Wreck rate achieved by the player: one per 26 s in race 1 (9 in 233 s), one per 43 s in the
  elimination win, one per 47 s in event 6; one per 14 to 16 s in rampage.

### 6.2 Traffic

- Density: 8 traffic vehicles passed in 20 s on a city lap at 135 to 165 (41:10 to 41:30), so about
  **4 per 10 s**; the mountain road of event 1 is sparser (about 1 to 2 per 10 s in 9:06 to 9:15).
- Both directions on two-way roads (headlights of oncoming cars at 7:20, 49:02).
- Size classes seen: small car, taxi/saloon, van, pickup, box truck, coach/bus, articulated tanker.
- Traffic drives straight at steady speed. No dodging, braking or horn reaction was visible.
- Hits: see 3.5. A taxi hit at 123 flipped the player's car onto its roof (11:59). Whether size
  changes the outcome for the player could not be measured: every clear hit was a crash.
- Near-miss distance: not measurable in distance units; the label fires when a vehicle passes within
  roughly half a car width of the player's side [est from 41:13 to 41:16].
- Wrecked rivals and crash debris stay on the road as obstacles for a few seconds (7:20: a traffic
  car drives into the stopped wreck).

---

## 7. Crashes

### 7.1 Every player crash (automatic detection, 5 fps, whole video)

Camera time = from the cut to the crash camera until control returns. Speed is the last readout
before impact; places are read from small frames (plus or minus one).

| Time | Event | Camera time (s) | Speed before | Place before to after | Cause where examined |
|---|---|---|---|---|---|
| 7:18.8 | 1 race | 5.0 | 142 | 1 to 4 | traffic car hit while side-fighting a rival |
| 11:59.2 | 2 rampage | 3.0 | 123 | | taxi |
| 12:50.2 | 2 rampage | 3.0 | 107 | | wall |
| 13:54.4 | 2 rampage | 3.0 | 127 | | wall |
| 22:15.6 | 4 hot lap | 5.2 | 194 | | traffic |
| 22:31.4 | 4 hot lap | 5.4 | 201 | | not examined |
| 24:32.0 | 5a | 3.0 | 120 | 2 to 4 | traffic car |
| 28:50.2 | 5b | 5.0 | 159 | 2 to 6 | wall |
| 32:30.4 | 5c | 4.8 | 141 | 5 to 5 | not examined |
| 33:04.0 | 5c | 5.6 | 121 | 3 to 4 | not examined |
| 34:58.0 | 5c | 5.0 | 140 | 1 to 1 | not examined |
| 39:43.6 | 6 race | 5.0 | 126 | 2 to 5 | blunt end of a barrier while drifting |
| 40:16.4 | 6 race | 5.2 | 159 | 5 to 4 or 6 | wall |
| 40:51.0 | 6 race | 3.0 | 101 | 3 to 4 | not examined |
| 42:10.2 | 6 race | 3.0 | 88 | to 3 | wall |
| 43:18.0 | 6 race | 5.6 | 150 | 1 to 2 | truck |
| 46:37.0 | 7a | 5.0 | 145 | to 2 | roof landing |
| 46:51.2 | 7a | 5.0 | 160 | 2 to 4 | not examined |
| 47:34.0 | 7a | 4.4 | 165 | 3 to 6, then eliminated | wall |
| 49:02.4 | 7b | 5.0 | 154 | 1 to 2 | oncoming car while drifting; fell off the road |
| 52:56.6 | 7b | 5.4 | 130 | 1 to 1 | wall after a jump; wreck took out two rivals |
| 59:27.6 | 8 hot lap | 5.0 | 199 | | traffic |
| 59:35.6 | 8 hot lap | 5.4 | 209 | | traffic, 8 s after the previous respawn |
| 59:59.8 | 8 hot lap | 3.2 | 170 | | wall, side on |
| 1:00:20.0 | 8 hot lap | 5.0 | 208 | | not examined |
| 1:02:06.0 | 9 rampage | 4.2 | | | wrecked by a rival (different label) |
| 1:02:45.4 | 9 rampage | 5.0 | 154 | | traffic |
| 1:03:25.6 | 9 rampage | 4.2 | 147 | | not examined |
| 1:04:25.2 | 9 rampage | 5.4 | 128 | | not examined |
| 1:05:01.2 | 9 rampage | 5.0 | | | not examined |

**30 crashes in 46.5 minutes of driving: one every 93 s.** In hot laps and the worst race it was one
every 28 to 56 s. Camera time falls in two clusters, about **3.0 s** (7 crashes) and about **5.0 s**
(23 crashes; range 4.2 to 5.6). What selects the short one could not be determined (it may be a skip
input or depend on how soon the wreck comes to rest). Average places lost per crash in races: about 1.5.

### 7.2 Crash timeline (7:18.8, read at 5 fps)

| t (s) | What happens |
|---|---|
| 0.0 | Hard cut, no transition, to an exterior camera 2 to 3 car lengths away, high three-quarter view. Black letterbox bars appear instantly: top 12 % of the height, bottom 12.5 %. HUD removed. |
| 0.0 to 0.6 | Spark burst, 10 to 20 dark debris chunks, dust. Panels crumple; in other crashes a wheel or the bonnet detaches (39:43, 52:57). |
| 0.2 to 1.8 | The wreck slides; a skid length counts up live in the bottom bar: 37 ft at 0.2 s, 52 at 0.4, 68 at 0.8, 83 at 1.0, 93 at 1.2, 102 at 1.4, 110 at 1.6, 116 at 1.8 (rest). |
| 0.6 | A "crashed" label with a hazard icon assembles in the top-left bar from scattered letters. |
| 1.8 to 4.8 | Static wide shot of the stopped wreck; smoke drifts; a traffic car runs into it at 2.0 s. |
| 3.6 to 4.2 | The label's letters scatter away. |
| 5.0 | Hard cut back to the chase camera. Car is whole again, rolling at **54**, on the road centre. |
| 5.0 to 6.8 | Centre popup names the crash type and gives 40 points. |
| 5.0 to 8.6 | With boost held: 54, 56 (0.4 s), 62 (0.8), 71 (1.0), 79 (1.2), 83 (1.4), 89 (1.6), 94 (1.8), 98 (2.0), 106 (2.6), 110 (3.0), 116 (3.6). Back to 100 two seconds after return. |

Slow motion: the first 1.8 s cover 116 ft of slide from about 140 mph. At 140 mph a car travels
about 205 ft/s, so even allowing for deceleration the action is shown at roughly **one third to one
half speed** [est]; particle motion is consistent with that. The rest of the shot is real time.

Camera variants seen: two or three shots per crash; a close side shot for 0.4 to 0.6 s at impact, a
second close angle, then a wide tracking or static shot (11:59 to 12:02). For a car that left the
road the wide shot followed it down for 3.5 s and it burst into a fireball about 10 % of the screen
wide on landing (49:06). No shot is from inside or on the car.

**Respawn** is on the road ahead of the crash site when the wreck left the track (49:07, in a tunnel
further on), otherwise near it; always rolling at 50 to 55; always facing the right way; the car is
fully repaired. Read 0.5 s after return across all 30 crashes: 52 to 82, typically 55 to 66.

### 7.3 Crash description line

Bottom letterbox bar, right-aligned, one line: a running list of what the wreck has done, joined by
plus signs: what was hit, air time in seconds (counting up in 0.1 to 0.2 s steps), rollover, barrel
roll with a count, front flip, nose/roof/side skid in feet (counting up), exploded, landing type. The
newest item is drawn about twice as large and shrinks as the next arrives; the list scrolls left when
it outgrows the bar. A second line under it, in some events, is a one-line hint about steering the
wreck.

### 7.4 Steering the wreck in slow motion

- Indication: top-right of the crash letterbox always shows the boost-button glyph and a two-word
  label. The glyph changes shape while the button is held (52:57.0). The tutorial video states: hold
  the boost button during a crash to slow time and steer the wreck.
- Example at 52:56.6: the wreck barrel-rolled and nose-slid 59 ft along the road; two rivals drove
  into it ("into rival" appeared twice in the description line); at 2.6 s the top-left label was
  replaced by a double-wreck banner worth 1,250. On return the player was **still 1st** and the bar
  was **still x4**. Two such wrecks are counted in that event's results.
- How far the wreck can be displaced sideways, and the slow-motion factor while held, could not be
  measured: there is no reference for where the wreck would have gone without input.

### 7.5 Rival wreck camera (66 occurrences)

Every one lasts **2.0 to 2.4 s** (median 2.4). Sequence at 5:38.4: 0.2 s blurred whip-pan from the
chase view; slow-motion close-up of the rival tumbling (wheel detaches, panels fold, dust, a bright
flare at the end); same letterbox geometry as a crash but the bars are a translucent dark blue-grey
instead of black; top-left banner with type and points; the boost bar reappears inside the bottom bar
at 1.6 s and the multiplier stamps in; 0.2 s whip back. The player's car is on autopilot meanwhile
and control returns at the same speed as before the cut (118 before, 118 after). In rampage the
clock stops during these cutaways. A few wrecks get no cutaway (9 wrecks but 8 cameras in event 1;
13 and 11 in event 2), probably when one follows another too closely.

---

## 8. Other modes

### 8.1 Rampage (events 2 and 9)

- **Rules**: wreck as many rivals as possible before a **3:00** countdown ends. HUD: wreck counter
  top-left, clock (m:ss) top-right; no place or lap.
- **Clock**: runs during the player's own crash (2:29 at 11:58, 2:25 at 12:02) and pauses during
  wreck cutaways (2:42 from 11:40 to 11:43), so a 3:00 event takes 207 to 215 s of real time.
  No time extension was awarded for wrecks.
- **End**: only "out of time" was seen. The plan's "or your car runs out" (a damage limit) did **not**
  occur in 8 player crashes across both events, and **no damage or health indicator is on screen**.
- **Feedback**: each wreck swaps the top bar for a banner for 2 to 3 s: medal reached (with a bonus:
  250 bronze, 500 silver, 1,000 or 1,500 gold), or a wreck type with a value. A hint line slides in
  when one wreck short of the next medal (11:58, 12:53).
- **Values read, event 2** (banner bonuses): 250, 450 (two in a row), 500, 1,800 (special), 1,500,
  1,800, 2,000, 1,300 (streak), 1,500 (wall), 1,500 (two in a row), 2,250 (special). Running score
  after each wreck: 400, 1,100, 1,750, 4,050, 6,550, 9,400, 12,550, 14,750, about 17,400, 19,050,
  21,000, 23,150, 26,900.
- **Values read, event 9**: 150 (wall), 450 (two in a row), 250 (bronze), 450 (rival crashed under
  pressure), 650 (three in a row), 1,250 (revenge), 500 (silver), 500, 650, 1,000 (gold), 1,150,
  1,150, 1,300, 1,500, 1,500. Running score: 250, 800, 1,200, 1,900, 2,800, 4,300, 4,950, 5,900,
  7,050, 8,950, 11,150, 12,450, 14,200, about 16,500, 18,000.
  The value of a wreck rises through the event; the exact rule was not isolated.
- **Pace**: 13 wrecks in 207 s and 15 in 215 s; the gap between wrecks ranged from 5 s to 52 s.
- Player crash camera in event 2 was the short 3.0 s version every time.

### 8.2 Elimination (event 7)

Six cars, five laps. At the end of each lap the car in last place is removed; the place display
counts down the field (1/6, then 1/5, 1/4 at 52:56). If the player is last at a lap line the event ends
at once with a fail screen ("no medal"), points are still banked (1,490 and 2 wrecks), and
continue/retry is offered; retry took 15 s to be driving again. Medals by final place.

### 8.3 Special hot lap (events 4 and 8)

One lap alone in a loaned car far faster than anything owned (202 against 160). HUD top-left: medal
icon with the next target time and the running time below it (mm:ss.cc). Traffic is present and is
the entire challenge. Boost is effectively unlimited (section 4). Crashes cost the full 5 s. Result
screen offers continue or retry. These events are the "taste of later cars" reward.

### 8.4 Duel (events 3 and 10)

One rival, one lap, same class. Normal race rules, wrecks included (2 and 1). Winning gives the
rival's car at once.

### 8.5 Series (event 5)

Three races on three different routes at one location, points 6/4/3/2/1/0, standings shown before and
after each race, with the options next race / retry race / restart series / quit between races.

### 8.6 Not in the video

The crash-junction puzzle mode is referred to by a menu hint and by loading-screen tips but is never
played or shown. Nothing about its rules can be taken from this video.

---

## 9. Presentation and feedback

### 9.1 HUD layout [meas, % of screen]

| Element | Position (x, y) | Size (w x h) | When |
|---|---|---|---|
| Place "n / total" | left 1 to 9, top 2 to 8 | 8 x 6 | races, duels, elimination |
| Wreck counter | left 1 to 22, top 2 to 8 | 21 x 6 | rampage |
| Target + running time | left 1 to 22, top 2 to 13 | 21 x 11 | hot laps |
| Running event score | centre 41 to 59, top 2 to 6 | 18 x 4 | only for about 2 s after it changes |
| Lap "n / total" | right 86 to 99, top 2 to 8 | 13 x 6 | lapped events |
| Clock m:ss | right 72 to 99, top 2 to 9 | 27 x 7 | rampage |
| Gap / hint line | centre, y 10 to 14 | up to 45 x 4 | 4.5 s at checkpoints; hints |
| Award popup | centre, y 25 to 33 | about 35 x 8 | 1.2 to 1.8 s per award |
| Ongoing-risk labels | left 3 to 15, y 82 to 88 | 12 x 3 per line, max 2 lines | while a risk lasts |
| Boost bar | left 3.5 to 17/30/39/47, y 88 to 92 | 13 per unit x 3 | always while driving |
| Speed readout | right 73 to 96, y 86 to 93 | 23 x 7 | always while driving |
| Music-track card | left 3 to 32, y 86 to 96 (covers the bar) | 29 x 10 | about 5 s when a song starts |
| Rival place tags | above each rival, in the 3D scene | scale with distance | always |
| Letterbox bars | top 0 to 12, bottom 87.5 to 100 | full width | crash and wreck cameras |

There is **no minimap, no rear-view mirror, no rev counter, no gear display, no damage meter** during
play. The centre and the whole middle band of the screen are kept clear except for the award popup.

### 9.2 Menu flow

```
logos -> attract video -> title -> profile (name) -> main menu
main menu -> region globe (3 regions, medal counters)         ~4 s
          -> location map (numbered pins, "new" tags)         ~4 to 8 s
          -> event list for the pin (4 to 6 rows, medal icon per row,
             one hint line: what a medal here unlocks)        ~4 to 12 s
          -> car select (cars of the event's class, locked slots as "?",
             two stat bars: top speed and weight; colour change) ~8 to 20 s
          -> loading with a tip card                          8 to 12 s
          -> intro card: mode, one-line goal, three medal thresholds  2 to 3 s
          -> EVENT
EVENT -> finish panel over the live scene (place, 3 stats)    ~8 s
      -> summary (what was unlocked, points, wrecks; continue / retry)  ~6 s
      -> loading 3 to 4 s -> autosave notice                  ~4 s
      -> points breakdown + career total + next car           ~10 s
      -> [car reveal: turntable in a garage, ~14 s each]      0 to 4 times
      -> wreck breakdown + career wrecks + next car           ~8 s
      -> [checklist page, ~4 s] [trophy, ~8 s] [new-region invitation, ~12 s]
      -> location map (returns to the map, not the main menu)
fail  -> fail panel -> summary (continue / retry) -> confirm -> loading 4 s -> EVENT
series: EVENT -> result -> standings -> next / retry race / restart series / quit -> loading -> EVENT
```

Every menu screen has a prompt bar along the bottom with four controller glyphs: back, driver
details, change (directional), select. In events, a text hint naming the boost button is shown until
it is first used (5:36), and the crash camera shows the boost-button glyph for slow-motion steering.

### 9.3 Colour, light, time of day

In this capture the **sky is black in every event** (twelve sampled, one per event) while ground
lighting varies from daylight-like with hard shadows to street-lit with neon and headlights. That is
most likely a capture or emulation artefact, so the day / dusk / night split **cannot be determined**
from this video. What can be said: road surfaces are light grey with strong yellow and white
markings; corners are marked by rows of yellow chevron boards and, in the city, glowing dot-matrix
arrow walls across closed side streets; rival and traffic lights are bright points with bloom.

### 9.4 Speed effects

- Radial motion blur on the outer third of the image from about 100 upward, stronger with boost;
  the centre and the car stay sharp (5:53.2 against 5:23).
- While boosting the exhausts show blue-white flames, and point lights smear into streaks 5 to 20 %
  of the screen long (5:37.4, 13:20).
- Contact sparks are long yellow streaks that can cover a third of the screen for the length of the
  contact (39:38).
- Camera shake: a jolt on rams, side hits and landings (frames smear for 0.2 s at 5:37.6). No
  continuous top-speed shake could be confirmed at 5 fps sampling.
- No full-screen flash was seen at any point. The brightest events are spark showers and the
  end-of-wreck flare, both local.

---

## 10. Audio

Measured from the track; nothing here describes melody or words.

- **Music plays almost everywhere**: menus, results and events all carry it (menus about -18 dBFS
  RMS, driving about -10 dBFS). A track card at the start of events and on menu song changes shows
  that songs are picked from a playlist and change between events. **Loading screens are silent.**
  The tutorial video is quieter (about -22 dBFS).
- **Crash** (7:18.8): a broadband impact 5 to 7 dB above the driving level for about 0.5 s; then the
  whole mix falls to 10 to 13 dB **below** driving level for the static part of the shot (7:21.5 to
  7:23.5: only ambience and passing traffic); full level returns within 0.5 s of the respawn.
  Music and engine are both ducked or cut during the crash; they are not replaced by anything loud.
- **Rival wreck** (5:38.4): impact, then the mix drops 6 to 9 dB during the slow motion; a low boom
  (5 dB above driving level in 60 to 250 Hz) lands with the bar-extension stamp at 5:40.5.
- **Engine**: harmonic lines rise continuously with speed and restart low after a respawn
  (spectrogram 7:24 to 7:30); no gear-change steps were identifiable in the spectrograms examined.
- **Boost**: the driving mix is 1 to 3 dB louder in sustained boost sections; a distinct boost layer
  could not be isolated without listening.
- **Voice**: could not be determined by signal analysis whether an announcer or radio voice speaks
  between songs or during events. Treat as unknown.

---

## 11. What makes it fun, as observed

### 11.1 The twelve loops

1. **Tailgate, ram, wreck, grow** (5:33 to 5:41). Eight seconds from first reward to a longer, full bar.
2. **The wreck cutaway as a breather** (5:38.8, 39:39.2, 48:08.8). 2.4 s of slow motion in which the
   player cannot lose anything; it arrives every 15 to 45 s.
3. **Wreck fills the whole bar** (7:29 to 7:32). Aggression is the best source of boost by far.
4. **Permanent boost** (7:32 to 8:10). With x4 and constant risk the button is simply held.
5. **Drift as default cornering** (41:21 to 41:24). Costs 6 mph, pays boost, looks good.
6. **Oncoming lane as a choice** (21:50, 24:26). The other lane is always there and always pays.
7. **Side fights** (39:36 to 39:39). Rub, grind, overtake bonus, wreck: four rewards in three seconds.
8. **Crash as a show, then instant comeback** (7:18.8 to 7:27). 5 s lost, back to 100 two seconds later.
9. **Crash turned into a win** (52:56.6 to 53:02). The wreck takes out two rivals; place and bar kept.
10. **Rampage escalation** (13:05 to 14:49). Values climb from 250 to 2,250; medal banners mid-run.
11. **The loaned supercar** (21:34 to 22:58). 202 on the readout, unlimited boost, 84 s long.
12. **The unlock parade** (14:50 to 16:54, 36:07 to 38:45). Two counters, always a next car in sight.

Other things that carry the feel: the rolling start at 50 (driving at speed within 2 s of the cut);
the gap message at every lap line (the race always reads as close); and the fact that failure is
cheap (15 s from the fail screen to driving again at 47:46).

### 11.2 What a remake would most easily get wrong

- **Making boost scarce.** The reference bar is full most of the time for a good player. Scarcity
  exists only in the first 15 s of an event and for a few seconds after a crash.
- **Making crashes rare or costly.** One crash every 93 s is normal and the cost is 5 s and about
  1.5 places. A crash is never a restart.
- **Slow-motion length.** Wreck cutaways are 2.0 to 2.4 s, not longer; crash cameras 3 or 5 s, and
  only the first 2 s are slowed.
- **Punishing drifts.** A drift loses about 5 % of speed.
- **Punishing wall and car contact.** Scrapes and rubs are rewards with sparks; only blunt hits crash.
- **A standing start with a countdown.** The reference is rolling at 50 with a 1 s text cue.
- **Cluttering the HUD.** No map, mirror, gears or damage. Eight elements, the centre clear.
- **Small, slow reward text.** Popups slam in over 0.4 s at screen centre and leave within 2 s.
- **Short laps.** Laps are 95 to 250 s; a race is 1 to 3 laps. Variety comes from long routes.
- **Loud crash audio.** After the half-second impact the mix goes quiet. The silence is the effect.
- **Flat wreck values.** Values escalate inside an event; the fifteenth wreck pays ten times the first.
- **Wide rival spread.** Gaps are 1 to 2 s while leading. The pack is always in the mirror.
- **Field of view as the speed effect.** The car's size on screen does not change with speed here.

---

## 12. Requirements delta against `docs/plans/boost-rivals.md`

| # | Plan says | Video shows | Proposed change |
|---|---|---|---|
| D1 | 1.1: "field of view that widens with speed", "camera shake at top speed" | Car size constant from 141 to 159; speed sold by edge blur, light streaks, exhaust flames; shake only on impacts | Make edge blur and streaks the primary speed effect; keep any FOV change small (a few degrees); shake on contact and landing, not continuously |
| D2 | 1.3: full-bar burn "refills it", "crashing loses the bar" | No chain indicator seen; bar refills from risk while burning; a crash removes one length step and about half the content, not everything | Specify: burn about 6 to 8 s per unit; risk refills during burn; crash = minus one length step and minus about half the fill; test whether a separate chain rule is needed at all |
| D3 | 1.4: wreck "gives a big boost reward and makes the bar longer" | Wreck fills the bar completely and adds one unit; four lengths (x1 to x4), about 13 % of screen width each; starts x1 and empty | Add the numbers: 4 steps, start x1 empty, full refill per wreck, multiplier tag at the bar end |
| D4 | 1.5: "a couple of seconds lost" | 5.0 s crash camera (sometimes 3.0), respawn rolling at 50 to 55, back to 100 in 2 s, 0 to 4 places lost | Crash budget: 5 s camera (3 s in rampage), respawn at about 40 % of boosted top speed, slow motion only for the first 2 s at about 0.4x |
| D5 | 1.5: steer the wreck "to block a rival" | Held boost button during the crash; a rival hitting the wreck counts as a wreck, pays a large bonus, and place and bar were kept | State the payoff: wreck-with-wreck counts as a wreck, cancels the bar penalty; show the button glyph during every crash |
| D6 | 1.6: "Small ones can be shoved from behind at speed" | Not shown; every clear traffic hit crashed the player | Mark as our own design choice, not a reference behaviour; decide by playtest |
| D7 | 1.7 and Pile-Up mode | Mode never appears in the video | Keep as a later phase; it has no reference numbers. Do not block version 1 on it |
| D8 | 2: Race "2 to 3 laps", "2 to 3 min" | 1 to 3 laps of 95 to 250 s; races 3 to 4.5 min | Either keep our shorter target knowingly (Pi, young player) or lengthen laps to 60 to 90 s; do not shrink below about 45 s a lap |
| D9 | 2: Rampage "before the clock or your car runs out", 2 min | 3:00 clock only; no damage limit hit in 8 crashes; no damage meter; clock pauses in wreck cutaways and runs during own crashes; medals at 1/3/5 and 3/7/10 wrecks | Drop the damage limit for version 1 or flag it as unverified; add the clock rules and escalating wreck values with medal banners mid-event |
| D10 | 2: mode list | Also has an elimination race (last place removed each lap, instant fail if last), a three-race points series (6/4/3/2/1/0), and loaned-supercar hot laps with unlimited boost | Add Elimination and Series (both reuse race code); make Hot Lap use a loaned faster car with unlimited boost and traffic |
| D11 | 2: "gold in a region unlocks a Duel"; "8 cars in 3 classes" | Duels are ordinary events at a location and pay the rival's car; cars also come from two career counters (points 10k/25k/50k/100k, wrecks 15/30/60/100) and from class unlocks; 11+ cars in 73 min | Add the two career counters with "next car at" after every event; with only 8 cars, spread them so that roughly every second event gives one |
| D12 | Tour "about 30 events" | 173 events; the first hour covers 10 events at 3 locations | No change needed; note that 30 events is 3 to 4 hours at this pace |
| D13 | 3: controls | Look-back is an instant cut, held under 1 s; drift is brake-then-accelerate while steering (per tutorial); boost button doubles as slow-motion steer in crashes | Add the crash use of the boost button; keep look-back as a cut, not a pan |
| D14 | 5: "five rival drivers"; "about 12 traffic vehicles" | 5 rivals confirmed; traffic 2 to 4 vehicles passed per 10 s, 7 size classes, both directions | 12 live traffic vehicles is enough; define density as vehicles passed per 10 s (2 rural, 4 city) |
| D15 | 5: crash is "a small rigid-body tumble" with its own camera | Two or three exterior shots per crash, hard cuts, 12 % letterbox bars, live description line, crash-type popup with consolation points after respawn | Add to T4: shot list (close 0.5 s, close 0.5 s, wide 2 to 4 s), letterbox, live skid/air counters, consolation points |
| D16 | T3: "rubber-banding kept honest" | Leader gap 1 to 2 s; pack within about 5 s; gap text at every lap line | Give T3 a target: rivals within 2 s behind a leading player and at most 10 s ahead of a trailing one; show the gap in whole seconds at each lap line for 4.5 s |
| D17 | T5/T7 HUD | Eight elements, positions in section 9.1; no minimap; award popup at centre-top with a 0.4 s slam-in; two-line ongoing-risk labels with 1 to 3 stars | Remove "minimap data" from T2 unless we choose to add one; adopt the layout proportions and timings (with our own art) |
| D18 | T6 audio | Mix drops 10 to 13 dB during the crash shot and 6 to 9 dB during wreck slow motion, then a low boom on the bar stamp; loading is silent | Add ducking rules to T6 and S4: music and engine bus down 10 dB during crash and wreck cameras, 0.5 s recovery |
| D19 | T7 flow | Rolling start at 50 with a 1 s cue; intro card with medal thresholds 2 to 3 s; results return to the map; retry in 15 s; post-event sequence is long (60 to 150 s) | Rolling start; intro card; make our post-event flow one screen and under 15 s unless a car is unlocked |
| D20 | T8: "safe versus risky driving must differ by at least three times" | Wreck bonus is 5 to 10 times all other points together; tailgating fills a unit in about 3.5 s; a wreck fills everything | Keep the 3x test for the bar and add: one wreck must be worth more boost than 20 s of any passive risk |
| D21 | Section 4, DECISION 3: "no full-screen flashes" | None in the reference either; brightest effects are local sparks and one flare | No conflict; the repo rule costs nothing here |
| D22 | Not in plan | Scripted tutorial video before the first event (2 min, not interactive) | Do not copy; teach by the first event's hint lines instead (the reference also does this: boost-button hint until first use) |

---

## 13. Open questions (not shown or not measurable)

1. **Crash-junction puzzle mode**: not in the video at all.
2. **Boost burn rate in isolation**: only bounded (6 to 8 s per unit); the player never burned
   without also earning.
3. **A boost "chain" rule or indicator**: not seen; cannot say it does not exist in other conditions.
4. **Exact fill per risk type and star-grade thresholds**: only tailgating was clean enough to time.
5. **Wreck value rule**: values escalate but the formula was not isolated.
6. **Why some crash cameras are 3 s and others 5 s.**
7. **Slow-motion factor** during crashes and while steering the wreck: estimated 0.33 to 0.5 for the
   first 2 s; not measured while the button is held.
8. **How far the wreck can be steered.**
9. **Whether light traffic can be shoved without crashing**, and outcomes by traffic size and
   direction: every clear hit was a crash.
10. **Near-miss distance** in car widths.
11. **Rival-on-rival wrecks** without player involvement: none positively identified.
12. **Rubber-banding**: consistent with the gap readings, not proven.
13. **Time of day per event**: the capture shows a black sky everywhere.
14. **Field-of-view change with speed**: none visible; small changes cannot be excluded.
15. **Continuous camera shake at speed**: not confirmed at 5 fps sampling.
16. **Braking performance and drift entry window**: not visible.
17. **Announcer or radio voice**: unknown; needs someone to listen.
18. **Engine gear behaviour and boost sound layer**: not isolated.
19. **Pause menu, options, difficulty settings, controller layout screen**: never opened.
20. **Result of event 4** (medal) and the final place in event 6: not read with certainty.
21. **Lap count of series race 1** and the trigger for the car awarded during the series.
22. **Rampage end by damage**: not seen; only the clock ended the two runs.
23. **Whole-video density**: 46.5 minutes were read at 1 fps and only selected moments at 5 fps, so
    events shorter than 1 s away from the examined moments may have been missed.
