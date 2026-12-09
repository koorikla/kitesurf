# Story and career mode: Storm Season

Written 2026-12-05. This is a design; of its workstreams (section 10) only CR1, the data model
and goal tracker, and CR2, the session director, are implemented. It gives the game a
light story and a career, so that the game is more than free ride plus a school. It reuses the
kite school (`docs/tutorials.md`), the trick tracker and scoring (`docs/tricks.md`), the
best-three session, the three existing spots and the planned `L_BeachBay`
(`docs/graphics-epic.md`, stream F).

The owner's direction: arcade first, like a skate game. Short sessions with goal lists, big
air and kite loops, the feeling of being dragged by the kite, upwind taking effort. The core
ride comes before tutorials, and free ride stays one tap away. The owner picked a mix of three
pitches (Storm Chaser as the spine, Island Hopper for the structure, Save the Spot for the
stakes); section 1 is the blend.

Every number tagged **estimate** is a tuning starting point, as in `docs/research.md`. Nobody
was available to answer questions while this was written, so each open choice was decided
here; the decisions the owner may want to overturn are listed in section 11.

## 1. Premise and tone

**Storm Season.** You are the Rookie, a local of Shack Bay with a borrowed kite and an old van
that starts on the third try. Once a year the winter storm called the Howler hits Stormbreak,
the last island of the chain, and whoever rides it best is crowned King of the Storm. This
year it matters: Dredge Leisure wants to turn Shack Bay into a marina with yacht valet
parking, and the locals have bet the beach on the contest. If a Shack Bay rider wins the
crown, the lease stays. The bay's own legend, Mags, has a knee that says no. That leaves you.

To get a start at Stormbreak you need the Storm Pass stamped by the island crews on the way,
each of whom has a signature challenge. A camera drone called Buzz films every session; the
clips earn followers, followers bring a sponsor, and the sponsor brings kites, boards and
outfits. Dredge's team rider, Brock, drives the same road in a much newer van and leaves a
record at every stop.

**Tone.** A sunny Saturday-morning cartoon, as the graphics epic's art direction says.
Family-friendly, dry and quick. Nobody is hurt, nobody is evil; Dredge is pompous, Brock is
vain, and both are a bit likeable. **There are no cutscenes.** The story is told in three
small forms only:

- **Character cards:** a portrait and one line, at most 80 characters.
- **Postcards and stamps:** one postcard between stops, one stamp per island.
- **The drone clip frame:** the session timer is Buzz's battery, the score is the clip's
  score, and the results card is the clip going online.

A player who skips every card loses nothing but jokes.

### Cast

| Who | Role | Voice sample |
| --- | --- | --- |
| **The Rookie** | The player's rider. Never speaks on screen; writes the postcards home. Wears whichever outfit the player picks (section 5) | "Day 3. Van smells of wetsuit. 212 followers. One is my mum." |
| **Mags** | Retired three-time Queen of the Storm. Runs the kite shack in Shack Bay and gives the optional lessons (section 6) | "Kite low, edge hard, and stop looking at your feet. They'll still be there." |
| **Brock "Boost" Halyard** | The rival. Dredge Leisure's team rider. Holds a record at every stop | "Nice jump. I do those to warm up. On a smaller kite. In my sleep." |
| **Mr Sterling Dredge** | The developer. Sponsors the contest he hopes will hand him the beach | "It's nothing personal. I simply feel this bay would be happier as a car park." |
| **Pip** | Sponsor rep for Gustline kites. Communicates only in enthusiasm and contract terms | "LOVE the clip!! Tiny note: could you crash a bit further from the logo?" |
| **Buzz** | The camera drone. No lines; its battery icon is the session timer and it sulks when it is low | (a low-battery beep) |
| **Tiny** | Shack Bay local, nine years old, keeper of the buoy | "The buoy's called Bob. Do not hit Bob." |
| **Coco** | Mirror Lagoon's Golden Hour Club. Cares about style, not height | "Height is nice. Style is nicer. Grab something." |
| **Captain Odd** | Skipper of the island ferry in Tradewind Channel. Races kiters for fun | "The ferry leaves on time. It has never once left on time." |
| **Big Sven** | Pier Point fisherman. Measures jumps with fishing line | "Land on the far side of the pier. The near side has my sandwiches." |
| **Lou and Lou** | Twins who run Loop Reef's crew, the Spin Cycle | "One loop is a mistake. Two is a trick. Five is lunch." |
| **The third judge** | At Stormbreak. Big white beard, red suit, will not give his name, "only free until the 24th" | "Ho h... I mean: nine point five." |

The third judge is the existing Santa rider used as a non-player character on cards only. The
Robot rider becomes Gustline's "test unit GL-9", an outfit the sponsor lends out (section 5).

## 2. The road: stops in order

Six stops: the three existing spots, the planned `L_BeachBay`, and two new ones. Winds rise
along the road, which is also the difficulty curve. Kites follow the game's own rule of thumb
(about 2.2 x rider kg / knots). All winds and sizes are **estimates**; the loadout is the
stop's default and the player may swap to any gear they own.

| # | Stop | Map | Wind, default kite, board | Crew and lead | Signature challenge (the stamp) | Clearing it unlocks |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | **Shack Bay** (home) | `L_BeachBay`: planned, graphics stream F | 18 kn, 10 m Boost, 138 | The Shack Rats: Mags and Tiny | **Round Bob.** Ride upwind from the beach line, round the buoy and come back before Buzz's battery dies. Drift onto the sand and the run is over | 145 board, 14 and 17 m kites; free ride on Shack Bay |
| 2 | **Mirror Lagoon** | `L_FlatWater`: exists | 20 kn, 9 m Loop, 138 | The Golden Hour Club: Coco | **Golden hour jam.** A best-three session judged on tricks: beat the club's score with three different tricks | Freestyle kite, 132 board |
| 3 | **Tradewind Channel** | `L_OpenWater`: exists | 25 kn, 7 m Loop, 138 | The Ferry Crew: Captain Odd | **Beat the ferry.** A downwinder race through buoy gates to the next island, against the ferry's time | Wave kite; 5 and 6 m kites and free ride wind up to 35 kn |
| 4 | **Pier Point** | `L_PierPoint`: **new** | 30 kn, 6 m Boost, 138 | Pier Pressure: Big Sven | **Clear the pier.** The longest jump: take off on one side of the pier, land on the other, and beat Sven's fishing-line mark | Storm drysuit outfit; long-jump leaderboard card |
| 5 | **Loop Reef** | `L_LoopReef`: **new** | 35 kn, 5 m Loop, 132 | The Spin Cycle: Lou and Lou | **Five is lunch.** Kite-loop count: land five kite loops in one battery, megaloops counting double | 4 m kite; Gustline's GL-9 outfit |
| 6 | **Stormbreak** | `L_StormWater`: exists | 45 kn, 4 m Loop, 132 | Everyone, plus three judges | **King of the Storm**, the finale (section 5) | Storm free ride (section 5), the crown |

What each map needs:

| Map | State | Needs from the graphics epic |
| --- | --- | --- |
| `L_BeachBay` | Planned (stream F): curved beach upwind, palms, huts, parked kites, shallows, onshore-to-cross wind | Already in F's deliverables. Career adds asks: a recognisable **kite shack** hut with a sign, **Bob** (one distinct buoy) plus the generic buoys F already lists, and a row of beach flags marking the drift line. The "dragged onto the sand" rule is gameplay and belongs to this plan (CR7) |
| `L_FlatWater` | Exists | Nothing required. Nice to have from F: a jetty with a few spectators' kites for the Golden Hour Club |
| `L_OpenWater` | Exists | Buoy gates and channel markers (F lists them) and the ferry: F's boat prop at a larger scale, moved along the course by the career code, not by F |
| `L_PierPoint` | **New** | A cold northern harbour: a long pier on piles with a small lighthouse, a breakwater that keeps the water flat in 30 kn, fishing boats, grey-green water and a low sun. One new level script (`make_pier_point_level.py`), one new `world_look` preset, three new props (pier section, lighthouse, breakwater). Flat water: no new water work. The pier needs a collision or crash volume so that landing on it is a crash |
| `L_LoopReef` | **New** | A reef pass with breaking waves on both sides of a flat channel, a wreck on the reef as the landmark, bright midday light. One level script and preset, two new props (reef line with foam, wreck). Kickers (backlog C9) would make it better and are **not** required: the loops are thrown from flat water |
| `L_StormWater` | Exists | For the finale: a judges' boat or tower and a banner as landmarks (F's props). Stream D's storm readability work matters most here |

**Cut line.** The two new maps are the expensive part. The career is data (section 8), so it
ships with whichever stops exist: with stops 1, 2, 3 and 6 it is a complete four-stamp season,
and stops 4 and 5 slot in later. Until `L_BeachBay` lands, Shack Bay's sessions and Round Bob
run on `L_FlatWater` (CR9: the lagoon as it is, no beach, shack or flags yet; Bob and the
beach-line buoys are the course's placeholder shapes).

**Why this order.** It is the Island Hopper chain, it follows the research's "spots unlock by
wind character", and it puts the game's proven skills first. Jumps and tricks work today;
upwind and loops in the air are the physics epic's open items (section 9), so their
signature challenges never block the road (section 5's stamp rule).

## 3. Session design

### The run

- A session is **one battery**: 150 s (**estimate**; 120 to 180 s by stop). Buzz's battery
  icon is the clock. It runs on the board's simulation time, like the best-three session, so
  the pause menu pauses it.
- A run that is in the air when the battery dies ends at that landing (the best-three
  session's overtime rule, unchanged).
- The rider starts riding, at planing speed, already on the stop's default tack. No water
  start is needed to begin a session; the arcade ride comes first.
- A crash costs time, nothing else. Reset is always available.
- Free ride after the battery: the results card appears, and behind it the ride goes on. The
  card has RETRY, NEXT and MAP; dismissing it by MAP is the only thing that leaves the water.

### Goals

Each stop has three **sessions** and one signature challenge. A session is a list of four
goals (three to five allowed) in three tiers:

| Tier | Meaning | Followers on first completion (**estimate**) |
| --- | --- | --- |
| **Warm-up** | Something a new player does by riding with intent | 100 |
| **Solid** | Needs the stop's skill, a few tries | 250 |
| **Sick** | Needs a very good run; includes beating Brock's record | 600 |

Rules, in the Tony Hawk manner:

- **A goal banks the moment it is met** (for jump goals, at a landing that is not a crash).
  It stays banked if the run ends, is retried or is abandoned. Nobody has to do all four in
  one run.
- All three sessions of an unlocked stop are open at once. The signature challenge opens when
  five of the stop's twelve goals are banked.
- A goal names one thing and shows one number. "Jump 6 m" and "Back roll" are goals; "do a
  6 m back roll grabbed and land it clean on the port tack" is not.
- Each tier's threshold comes from a **reference ride** (section 9): Warm-up is half of what
  the scripted competent ride reaches, Solid 80 %, Sick 110 %, and Brock's record 125 %.
  That keeps every goal reachable on whatever the physics is on the day it is tuned.

### Goal types and what measures them

Most of what a goal needs is already measured. `FLessonObjective` (metric, anchor, reduce,
compare, count) and `LessonEvaluator` evaluate one jump or a window of telemetry; goals reuse
them unchanged and add a thin layer of per-run aggregates.

| Goal type | Example | Measured today by | New work |
| --- | --- | --- | --- |
| Jump height | "Jump 6 m" | `FJumpRecord::ApexHeightCm`, `ELessonMetric::JumpHeight` | None |
| Air time | "2.5 s in the air" | `AirtimeSeconds`, `Airtime` | None |
| Jump distance | "Fly 25 m" | `DistanceCm`, `JumpDistance` | None |
| Trick by name | "Back roll", "Indy grab", "Board-off" | `TrickName` / `TrickNameContains`, names from `docs/tricks.md` via `TrickNaming` | None; a goal can only name a trick whose feature has landed (rotations, grabs, board-offs and the raley are in; check the trick plan before writing the goal) |
| Rotation, grab hold | "Double back roll", "Hold a grab 1.5 s" | `RotationDeg`, `GrabHoldSeconds` | None |
| Kite loops in a jump | "Megaloop", "Loop below the horizon" | `CompletedLoops`, `LoopKind`, `MinKiteElevationInAir` | None in code; blocked on the physics epic (no loop in the air completes today) |
| Kite loops on the water | "Three downloops" | `UKiteLoopTracker` records with `bCompleted` | Per-run count (aggregate) |
| Landing grade | "Three stomped landings" | `Grade`, `LandingGrade`, `LandingG` | Per-run count |
| Speed | "Hold 20 kn for 10 s", "Hit 28 kn" | `SpeedHeld`; board speed getter | Peak speed per run |
| Upwind | "Gain 60 m upwind" | `UpwindGain` per leg (lesson telemetry) | Net upwind position over the whole run, from position and wind direction |
| Clip score | "A 40-point jump" | `FTrickScore` on the record | None |
| Session score | "Best three over 100" | `FBestThreeSession` total | None |
| Variety | "Three different tricks" | `FamilyKey` | Distinct family keys per run |
| **Line** (the combo) | "A line of four" | Not measured | **New.** A line is consecutive landed jumps of 1 m or more, each taking off within 8 s of the last landing; a crash or the gap ends it. Line score is the sum of the jumps' scores x (1 + 0.1 per jump after the first). It lives in the goal tracker and changes no trick score. `docs/tricks.md` rules out a combo meter for scoring heats; the line is a goal type only |
| Buoys and gates | "Round Bob", "Gate 3 of 6" | Not measured | **New.** A gate is a segment between two buoys, passed when the board's track crosses it in the right direction; a buoy is rounded when the track passes it on the stated side. Course time from the first gate |
| Drift line | "Don't get dragged onto the sand" | Running aground exists (`AKiteSurfSpot`) | **New.** A line downwind of the start (the beach flags); crossing it, or running aground on the beach, ends the run |
| Jump over something | "Clear the pier" | Take-off and landing locations on the record | **New** pure predicate: the two locations are on opposite sides of a segment |
| Totals | "30 m of height in one battery" | Not measured | Per-run sum |

The per-run aggregates (count, sum, peak, distinct, line) are one small pure struct fed with
jump records and telemetry samples, tested like the lesson evaluators.

### Scoring: clip score and followers

- **Clip score** is the game's existing per-jump score
  (`Height x (1 + Extremity) x (1 + Technicality) x Execution`, `TrickScoring`), unchanged. A
  run's score is its **best three jumps** under `FBestThreeSession`'s rules: a repeated trick
  counts once, a crash scores nothing. A career session is a best-three session with a goal
  list on top.
- **Followers** are the career's one currency. They are a pure function of the save, so they
  can never drift and are easy to test:

  `followers = sum of banked goals' payouts + sum over sessions of (best run score x 10) +
  1,000 per stamp + 1,500 per rival record beaten + 50 per shack tip passed` (all
  **estimates**).

  A better run raises a session's best, so replaying pays only for improvement, and there is
  nothing to grind.
- Followers are never spent. They cross thresholds (sponsor tiers, section 5).
- The results card shows the count going up as "the clip going online". There is no real
  network, no real social media, and nothing is uploaded.

### Brock's records

Brock holds one record per stop, in the stop's signature metric, plus one clip score per
session (the Sick goal "Beat Brock's clip"). Records are fixed numbers in the career data,
set at 125 % of the reference ride, so they are beatable by construction.

| Stop | Brock's record is | Example value on the feel targets (**estimate**) |
| --- | --- | --- |
| Shack Bay | Fastest time round Bob (150 m upwind and back) | 1:43 (tuned, CR9: the reference race 2:09, the stamp inside the battery, 2:30) |
| Mirror Lagoon | Best-three total in the jam | 125 % of the reference jam |
| Tradewind Channel | Downwinder time through six gates; he beat the ferry by a lot and says so | 0:36 (tuned, CR9: the ferry takes 0:57, the reference race 0:45) |
| Pier Point | Longest jump over the pier | 38 m |
| Loop Reef | Loops landed in one battery | 8 |
| Stormbreak | Highest jump in the Howler; also his final's score | 22 m |

Beating a record puts a small crown on the stop, pays followers, and earns a card from Brock
that gets less smug each time ("Fine. FINE. The wind was different.").

First version: the record is a number and a marker on the HUD's read-out ("BROCK 38 m").
Later, a ghost (workstream CR8).

### Session lists

One line per goal; values are **estimates** against the feel targets of
`docs/physics/feel.md` (6 m and 3.5 s at 20 kn) and are replaced by reference-ride values when
each stop is tuned (CR9).

| Stop | Session | Warm-up | Solid | Sick |
| --- | --- | --- | --- | --- |
| Shack Bay (tuned, CR9) | 1 First clip | Ride 300 m without a crash; pop once | Jump 2 m | Three clean landings in a row |
| | 2 Buzz learns to fly | Hold 15 kn for 10 s; three turns without sinking | Jump 3 m | Beat Brock's clip (13.8) |
| | 3 Hold your ground | Gain 30 m upwind | Gain 60 m upwind; jump 3.5 m | Gain 100 m upwind |
| Mirror Lagoon | 1 Something with a grab | Jump 3 m; any grab | Hold a grab 1.5 s | Three different grabs in one battery |
| | 2 Upside down | Back roll | Front roll; jump transition | Double back roll |
| | 3 Coco's list | Three different tricks | A line of three | Beat Brock's clip; best three over the club's score |
| Tradewind Channel (tuned, CR9) | 1 Open water | Hit 16 kn; jump 4 m | 3 s in the air | Fly 25 m in one jump |
| | 2 Swell | Three downloops on the water | Jump off a swell: 4.5 m | A line of four |
| | 3 Chase the ferry (on the ferry course) | Pass three gates | Board-off | Beat Brock's clip (13.4); 6 m |
| Pier Point | 1 Cold hands | Jump 6 m; stomp one landing | 10 m | Three jumps over 10 m in one battery |
| | 2 Hang time | 4 s in the air | Grab held to the last second (2.5 s) | 40 m of height in one battery |
| | 3 Sven's line | Fly 25 m | Fly 35 m | Beat Brock's clip; 14 m |
| Loop Reef | 1 Spin cycle | Five downloops on the water; a kite loop in a jump | Loop and land clean | Megaloop |
| | 2 Low and late | Heli-loop landing | Loop with the kite below 30 deg | Megaloop back roll |
| | 3 Lunch | Three loops in one battery | Double loop | Beat Brock's clip; megaloop board-off |

Stormbreak has no session lists; it is the contest (section 5), then storm free ride.

## 4. First-time flow on an iPhone

Nothing is forced, and the first minute is riding.

1. **First launch.** The main menu as today, with **PLAY** as the primary button. PLAY is the
   free ride it is today: 9 m, 20 kn, open water. This does not change.
2. **CAREER** sits beside it with "Start the season". Tapping it shows one postcard (the bet,
   two lines, tap to dismiss) and goes straight into Shack Bay session 1, riding at planing
   speed. Its Warm-up goals are met by riding and popping once, so the first card a new
   player earns comes within about thirty seconds.
3. **No tutorial step.** The old "New to kiting? Try the KITE SCHOOL" pill stays, reworded
   "New to kiting? Ask Mags" (done in CR5; it still starts Mags's first lesson directly rather
   than opening the kite shack's tips). It still hides once the
   tutorial is completed or skipped.
4. **Tips appear when the player shows they need one** (section 6): a one-line Mags card on
   the results card or after a reset, with TRY IT and NOT NOW. Never in the air, never as a
   blocking dialog during a ride.
5. After the first career session the primary button becomes **CONTINUE** with the stop's
   name; **FREE RIDE** stays a single tap on the same screen.

## 5. Progression

### Stamps and the road

- **Next stop:** opens when **five goals** are banked at the current stop (any tier). The
  postcard for the next stop arrives with the fifth.
- **Stamp:** from the stop's signature challenge, which opens at the same five goals. A stamp
  goes into the Storm Pass with a thud.
- **Stormbreak** appears on the map from the start, locked, with the Howler's forecast
  counting down in stops, not in real time. It opens with **all but one** of the available
  stamps (four of five; three of four if the new stops are cut). The player who cannot round
  Bob, or cannot loop yet, still reaches the finale.
- Nothing ever locks again, and no progress is lost by failing.

### Followers and the sponsor

| Followers (**estimate**) | Tier | What Pip sends |
| --- | --- | --- |
| 0 | Nobody yet | Mags lends the shack's kit |
| 500 | Local hero | Kite colourway: Shack Bay sunrise; a sticker on the van (map icon) |
| 2,500 | Gustline flow rider | Gustline wetsuit outfit; kite colourway: Gustline lime |
| 8,000 | Gustline team | Board graphics set; kite colourway: magenta storm |
| 20,000 | Pro | Pro outfit; gold bar and lines |
| 40,000 | Legend of the chain | Mags's own 1998 kite colourway |

Tiers give **looks**; stamps give **gear that changes the ride**. That keeps a player who
plays well but posts few clips from being under-geared for the next stop.

### Gear

What a new save starts with, and what unlocks. The stop's default loadout is always usable in
that stop's sessions, owned or not ("Mags's loaner"), so no session is ever locked behind
gear.

| Source | Unlocks |
| --- | --- |
| Start | Loop and Boost kites, 7 to 12 m; the 138 board; the Santa and Wetsuit riders (the default rider is unchanged; it is the owner's call in the graphics epic); free ride on open water and the lagoon, wind 12 to 25 kn |
| Shack Bay stamp | 145 board; 14 and 17 m kites; free ride wind down to 8 kn |
| Mirror Lagoon stamp | Freestyle kite; 132 board |
| Tradewind Channel stamp | Wave kite; 5 and 6 m kites; free ride wind up to 35 kn |
| Pier Point stamp | Storm drysuit outfit |
| Loop Reef stamp | 4 m kite; GL-9 (the Robot rider) |
| King of the Storm | Storm free ride: `L_StormWater` in free ride, wind up to 90 kn, the 2 and 3 m kites; the crown outfit |
| Visiting a stop | That stop's map in free ride, at once |

Three rules protect what the game is today:

- **Saves from before the career keep everything.** A save older than the career's
  `SaveVersion` is grandfathered: every kite, board, rider, spot and wind stays unlocked.
- **UNLOCK EVERYTHING** in Settings, off by default, does the same for anyone who only wants
  free ride. It hides no content and takes no progress away when switched off again.
- Locked gear is shown on the gear screen with where it comes from ("Tradewind Channel
  stamp"), never hidden.

Outfits and colourways beyond the three existing riders and the current kite graphics are new
art (section 9); until it exists a tier pays its followers and shows its card, and the gift
arrives when the art does.

### The finale: King of the Storm

Three heats on `L_StormWater` in the Howler: 45 kn on the 4 m kite, the swell as it is.

| Heat | Against | Length | To win |
| --- | --- | --- | --- |
| Round 1 | The island crews' best rider (Lou) | 120 s | Best-three total above Lou's |
| Semi-final | Coco, who has discovered height | 120 s | Best-three total above Coco's |
| Final | Brock | 150 s | Best-three total above Brock's |

- Each heat is the existing best-three session: best three jumps, a repeat counts once, a
  crash scores nothing. The scoring already rewards what the contest is about (height,
  loops, low kites, clean landings).
- **The opponent's score arrives during the heat.** Their three jumps are fixed in the data
  and are revealed at set times (at about 25, 60 and 100 s) as a card and a running total
  beside the player's: "BROCK: megaloop, 14 m". The player always knows what they need.
  Opponent totals are set from the storm reference ride (80 %, 100 % and 120 % of it).
- The three judges react on the results card. The third judge gives everyone nine point five.
- **Losing** a heat costs nothing: retry at once, as often as wanted. Heats already won stay
  won.
- **Winning the final:** the crown, the stamp that completes the pass, and three cards. Dredge
  honours the bet, discovers he rather likes kiting, and books a lesson with Mags. Brock asks
  for a rematch. Shack Bay keeps its beach, with one new sign: "No yacht valet".

### After the credits card

- **Storm free ride** (above): the whole wind range to 90 kn at Stormbreak.
- **Rematch records.** Brock comes back to every stop with a second, higher record (150 % of
  the reference ride) and a second crown to win.
- **The rest of the list.** Every unbanked Sick goal, and the remaining stamp if one was
  skipped; the map shows a completion percentage.
- **Mags's hard mode.** The shack's tips keep their stars; three stars still means every
  assist off.
- **Coco's freestyle heat.** The existing GKA-style freestyle heat becomes a repeatable
  challenge at Mirror Lagoon with the club's score to beat.
- **Later, not part of this plan:** the daily wind postcard (backlog G6) and new stops.

## 6. The kite shack: where the school goes

The school is not removed; it moves into the story. **SCHOOL** becomes **KITE SHACK**, Mags's
place, with three parts: **TIPS** (the school's chapter map and lessons, unchanged in code),
**GEAR** (the gear screen, with the locks of section 5) and **TRICK BOOK**.

- Lessons keep their ids, data, directors, stars, tests and the map they run on
  (`L_FlatWater`). Only names and framing change: a lesson is "a tip from Mags", the prompt
  lines are hers, and the result card carries her portrait.
- A tip unlocks by its lesson prerequisites, exactly as today, **not** by career progress. A
  beginner can do all of chapter A before ever opening the career.
- Passing a tip for the first time pays 50 followers ("Mags pinned your photo on the board").
- The opt-in tutorial (A1 to A3, `SchoolOnboarding`) keeps its flags and behaviour.

| Lesson | In the shack | Also a session goal | Offered in context when |
| --- | --- | --- | --- |
| A1 Kite power dive | Tip "Dive for power" | No | The rider sits off the plane for 10 s with the kite parked high, twice in a run |
| A2 Water start | Tip "Up and riding" | No (sessions start riding) | After a crash, not planing within 8 s, twice in a run |
| A3 Speed control | Tip "Cruise control" | Shack Bay 2: hold 15 kn for 10 s | Speed swinging with the kite parked high (A3's fault rule) |
| A4 Upwind | Tip "Hold your ground" | Shack Bay 3, and Round Bob | The drift line ends a run, or 100 m lost downwind in a session |
| A5 Transition | Tip "Turn without sinking" | Shack Bay 2: three turns | Two turns in a run that end off the plane |
| A6 Toeside | Tip, once toeside riding exists | Mirror Lagoon, post-launch goal | Not offered |
| A7 Carving transition | Hidden until it is passable (it is not, on today's physics: `docs/tutorials.md` 2.1) | No | Not offered |
| B1 Pop | Tip "Pop" | Shack Bay 1: pop once | Three jump presses in a run that never leave the water |
| B2 Small jump | Tip "Send it" | Shack Bay 1: jump 2 m | Three jumps under 1 m with the bar in during the climb (B2's fault rule) |
| B3 Landing dive | Tip "Catch yourself" | Shack Bay 1: clean landings | Three crashes in a run with the cause "kite too low" or "too hard" |
| B4 Jump and grab | Tip "Grab something" | Mirror Lagoon 1 | Offered by Coco on arriving at the lagoon |
| B5 Jump transition | Tip "Land going home" | Mirror Lagoon 2 | Not offered |
| B6 Downloop transition | Tip "Downloop" | Tradewind Channel 2, Loop Reef 1 | Offered by Lou and Lou on arriving at Loop Reef |
| C rotations (planned) | Tips, as chapter C lands | Mirror Lagoon 2 | Crashes with "under-rotated" or "over-rotated" |
| D big air (planned) | Tips, as chapter D lands | Pier Point | Pier Point arrival; hard landings above 6 m |
| E kite loops (planned) | Tips, as chapter E lands | Loop Reef | Loop Reef arrival; kite crashed in a loop |
| F unhooked (planned) | Tips, as chapter F lands | Coco's freestyle heat, after the credits | Not offered |

How a contextual tip behaves:

- The trigger is one of the lesson's existing fault rules, evaluated on career and free-ride
  telemetry by the same `LessonEvaluator` code. No new diagnosis logic.
- At most one tip is offered per run, on the results card or after a reset, as one Mags card:
  the fault line the lesson already has ("Dived late: no pull, you sank") and two pills,
  TRY IT (starts the lesson, and its result card's Next returns to the session) and NOT NOW.
- Two NOT NOWs for the same tip and it is never offered again. SKIP TUTORIAL, or "Mags's
  tips: off" in Settings, turns all offers off. Tips already passed are never offered.

## 7. UI and UX touchpoints

Phone first: every control is a pill at least 44 pt tall, nothing needs a hover, text is at
most two lines at 1311x603, and every screen works with `FKiteMenuNavigator` for gamepad and
keyboard. Another agent is reworking the menus; this section says what the career needs from
them and changes no UI code. The look is the existing menu and HUD style
(`KiteSurfMenuStyle`, `KiteSurfHUDStyle`).

**Main menu.** Four entries, in this order on a phone:

- **CAREER**: "Start the season" on a new save, then "CONTINUE: Mirror Lagoon" with the
  stamp count. Opens the map (or the first session, the very first time).
- **FREE RIDE**: today's PLAY, unchanged, one tap. It is the primary button until the first
  career session has been played; after that CAREER is, and FREE RIDE is still one tap.
- **KITE SHACK**: tips, gear, trick book (replaces SCHOOL and GEAR on the main menu).
- **SETTINGS**.

**The map (stop select).** One screen, the chain of islands drawn as a road from left to
right with the van parked at the current stop. Swipe or stick left and right; each stop is a
node showing its stamp (or an empty outline), goals banked out of twelve, and a crown if
Brock's record is beaten. Tapping a node opens the stop panel on the same screen: the crew
lead's card, the wind and loadout, the three sessions with their goal pips, the signature
challenge (locked until five goals), and one START. Stormbreak shows the Howler's forecast
("2 stamps to go"). The Storm Pass, the follower count and the sponsor tier sit along the
top.

**Session start.** A three-second card over the ride, skippable by any input: the session's
name, its goals, the crew lead's line. The rider is already moving behind it.

**During a session.** The HUD adds two things and no buttons:

- Buzz's battery at the top centre, where the best-three session clock is now.
- A row of small pips under it, one per goal, grouped by tier; a pip fills when its goal
  banks, with a two-second line in the notice lane ("SOLID: Back roll"). Goals with a number
  show progress in that line only when it changes ("Loops 3 / 5").

Nothing is drawn over the rider, the kite or the trick card, and nothing appears while the
rider is in the air except the trick ticker that already does.

**Pause.** The goal list in full at the top of the pause menu (name, tier, banked or not,
best value so far), then RESUME, RETRY, GEAR, MAP, SETTINGS. In free ride the pause menu is
as today.

**End-of-session card.** The existing results card (`SessionResults`) with the lesson card's
tappable pills (`SKiteLessonCardInput`):

- the clip score and its three counting jumps, and "NEW BEST" when it is;
- the goals banked in this run;
- followers counting up, and a sponsor tier or stamp if one was reached;
- a bar against Brock's record for the session;
- one character line, chosen by a fixed rule (a stamp, then a record, then a tip offer, then
  the crew lead's reaction to the best jump's grade);
- **RETRY**, **NEXT** (the stop's next session with unbanked goals, or the signature
  challenge, or the map) and **MAP**.

**Character cards.** One component everywhere: a round portrait, a name, one line. It shows
for three seconds or until tapped, queues at most two, and is never shown in the air or
during a countdown. Portraits are flat 2D art in the palette's hero colours, about 96 pt on a
phone.

**Postcards and stamps.** A postcard is a full-screen still of the next stop (a harness shot
of the map, with a stamp and a two-line handwritten note), shown once on arrival and kept in
a small album on the map screen. The Storm Pass is a row of stamp slots.

## 8. Save data

One new struct in `UKiteSurfSaveGame`, saved through the existing settings save path. No
telemetry, analytics or network use of any kind.

| Field | Type | Notes |
| --- | --- | --- |
| `Career.Version` | int | For migration of the career data itself |
| `Career.Stops` | map of stop id to record | Per stop: goals banked (set of goal ids), best run score per session, attempts per session, signature challenge best value, stamp, rival record beaten, rematch record beaten |
| `Career.Finale` | struct | Heats won, best total per heat, crown |
| `Career.LastStop`, `LastSession` | names | For CONTINUE |
| `Career.SeenCards`, `SeenPostcards` | sets of ids | A card or postcard plays once; the album reads this |
| `Career.TipOffers` | map of lesson id to count | NOT NOW count per tip |
| `bCareerUnlockAll` | bool | The Settings toggle |
| `bCareerGrandfathered` | bool | Set once by the `SaveVersion` migration for saves from before the career |
| `bMagsTips` | bool | Contextual tips on or off |

Derived, never stored: followers, sponsor tier, what is unlocked, the next stop, completion
percentage. Lesson progress (`LessonProgress`), the trick book and the best-three and heat
bests stay where they are. Goals are keyed by id, not by index, so reordering or adding goals
keeps old saves valid; a banked id that no longer exists is ignored.

## 9. Dependencies

### On the physics epic

The career's content assumes the feel targets of `docs/physics/feel.md`. Where main stands
today (`b2a8834`), and what waits:

| Career piece | Needs | Today |
| --- | --- | --- |
| Shack Bay 1 and 2, Mirror Lagoon, Tradewind 1 | Pop, send, grabs, rotations, landing grades | Work today, at lower heights (a peak jump is 2.5 m, the target is 6 m). Thresholds come from the reference ride, so they follow the physics |
| Riding away after a landing (lines, "clean landings in a row") | Rides away 3 s after landing | Not yet: the rider does not ride away today. Line goals wait for it |
| Upwind goals, Round Bob, the drift line | Positive upwind made good with a hard edge | Works (CR9, 2026-12-07): 25 deg above the beam at 18 kn makes about 3 m/s good upwind at 15.5 kn; Shack Bay 3 and Round Bob are tuned on it |
| Loop goals in the air, Loop Reef, megaloops in the final | A completed loop in a jump with a yank | Not yet: no loop in the air completes at any measured commit. Water loops work (1.8 s) |
| Pier Point's 10 m and more, Stormbreak's heights | Big air in 30 kn and more; storm jumps that keep rising with the wind (`docs/physics/storm-jumps.md`) | Not yet: 4.1 m at 35 kn |
| Sessions that start riding | Hands-off planing | Weak: the planing share with the bar left alone is 0.22. Sessions start with the kite working; it matters for the first ten seconds of a new player's run |

**The reference ride.** Every stop has a scripted competent ride (the technique of
`KiteSurf.School.Ride*` and the feel benchmark), run under `-nullrhi` on the stop's loadout.
Goal thresholds and Brock's records are set from its measurements when the stop is tuned, and
a test keeps each Warm-up and Solid goal passable by that ride. When the physics moves, the
test fails and the stop is retuned, the way the lessons are.

### On the graphics epic

| Career piece | Stream | Note |
| --- | --- | --- |
| Shack Bay | F: `L_BeachBay`, buoys | Asks added in section 2: the shack, Bob, the flags |
| Gates, ferry, judges' boat | F: buoys, markers, boats | Career code places and moves them |
| Pier Point, Loop Reef | F's pipeline, after F | Two more level scripts and five props; a second round of F, not part of the six streams |
| Outfits and colourways | B: riders and kite materials | Colourways are material instances on B's kite master; outfits are one texture set each on B's rider |
| Portraits, postcards, stamps | None of the six | 2D art, generated by a new script under `scripts/editor/` like the menu art; postcards use stills from A's shot harness |
| Reading the storm | D | The finale is the storm's showcase; D's contrast work lands before it is tuned |
| Jump drama | E | The clip feels like a clip once E's camera and feedback are in; not a blocker |

### On other work

- **Menu rework** (in progress, another agent): CR3 and CR4 are built on its components and
  land after it.
- **Recorder for replay and ghosts** (backlog G2): needed only for the ghost and the replayed
  clip (CR8 part 2, CR12).

## 10. Implementation plan

Twelve workstreams, `CR1` to `CR12`. Each ships with `KiteSurf.Career.*` automation tests and
follows the merge-to-main rule. Sizes as in `docs/research.md`: S under a day, M a few days,
L a week or more.

| ID | Workstream | Acceptance | Size | Depends on |
| --- | --- | --- | --- | --- |
| CR1 | **Done** (2026-12-06; Mirror Lagoon's sessions are data, the other stops are header rows until CR9). **Data model and goal tracker.** `Career/` types as data tables like the lesson catalogue (stop, session, goal, rival record, unlock); goals reuse `FLessonObjective`; the per-run aggregates (count, sum, peak, distinct, line); followers, tiers and unlocks as pure functions; `UCareerSubsystem` with progress in the save game | Each goal type and aggregate tested on synthetic jump records; followers and unlocks tested as functions of a save; save round trip; an old save loads grandfathered; an unknown goal id in a save is ignored | M | None |
| CR2 | **Done** (2026-12-06; one status row and the notice line stand in for the HUD until CR3, and the session rides the stop's default loadout until CR4 and CR6 let the player choose). **Session director.** `ACareerSessionDirector` beside `ALessonDirector`: applies the stop's set-up through the same pawn and game mode APIs, starts riding, runs a best-three session with the goal tracker, banks goals at landings, ends on the battery with overtime; `kitesurf.Career <stop> <session>`; one mode at a time with lessons, sessions and heats | A scripted ride banks the Warm-up goals of Mirror Lagoon 1 under `-nullrhi`; a goal banked in an abandoned run stays banked; the clock pauses with the pause menu | M | CR1 |
| CR3 | **Done** (2026-12-06; MAP opens the career map since CR4, the card has no character line until CR5, and its pills are tapped or clicked: a gamepad uses the pause menu's RETRY, NEXT SESSION and MAP). **Session HUD and results card.** Battery, goal pips, bank lines, the pause list, the results card with followers, rival bar and pills | `KiteSurf.HUD.Career*` text and state tests; nothing overlaps the trick card or the touch controls (`MenuLayout` and touch layout tests extended); seen in a `-game` run at the phone size | M | CR2; menu rework |
| CR4 | **Done** (2026-12-06; the free ride's menu item is still named PLAY in the navigator and stays first, CAREER beside it, so `KiteSurf.UI.PlayStartsFreeRideWithDefaultLoadout` is unchanged; the map is a row of nodes, not drawn islands, with no van, postcards or Storm Pass art; sessions ride the stop's default loadout until CR6; signature challenges show their state and start nothing until CR7, CR9 and CR10; Stormbreak shows locked with the stamps to go, then coming soon; the shack has TIPS and GEAR, no trick book screen yet). **Career map and menus.** Main menu entries (CAREER, FREE RIDE, KITE SHACK, SETTINGS), the map with stop nodes and the stop panel, CONTINUE, the shack hub over the existing school and gear screens | Navigation tests like the school menu's; a locked stop or challenge cannot start; FREE RIDE is one activation from the main menu on a new and on an old save; seen in a `-game` run | M | CR1; menu rework |
| CR5 | **Done** (2026-12-07; 121 lines in `CareerCards.cpp`; a card sits low on the screen just left of the rider, above the jump guide's row, stays 3 s plus 0.04 s per character over 40 and has no tap target on the water: a take-off or its time takes it off; the results card's line is text without a portrait, and its rule is "news of the run still waiting (a goal, a stamp, a record, a tier), else the lead's reaction to the run", the tip offer being CR11's; nothing repeats, so a trigger falls silent once its lines are said; a crash has lines too; the album is the kite shack's POSTCARDS page, not on the map, which shows the arriving postcard and the Storm Pass; one postcard per opening of the map; postcard pictures and portraits are drawn placeholders, not harness stills; the stamp's thud and the finale's cards wait for CR7 to CR10, which award stamps). **Characters, cards, postcards, stamps.** The line table (about 120 lines), the card component with its queue rules, postcards and the album, the Storm Pass, placeholder portraits from a script | Every card id in the data has a line of at most 80 characters and a portrait; a card never shows in the air; a seen card does not repeat; seen in a `-game` run | M | CR1; CR3 for the results line |
| CR6 | **Done** (2026-12-06; a locked item is listed in its row's LOCKED line with its source and the arrows step over it, rather than being shown greyed in the cycle; the Settings row reads UNLOCK ALL; the tier cards sit in the kite shack under GEAR, read-only, and their looks wait for the art; the loaner applies on the gear screen during a career session, which still starts on the stop's loadout). **Gear locks and sponsor tiers.** Locks on the gear screen with their source shown, the loaner rule, UNLOCK EVERYTHING, tier cards | A new save has the starter set; a grandfathered save has everything; a stop's default loadout is usable unowned; DEFAULT GEAR still gives the 9 m in 20 kn; `KiteSurf.UI.PlayStartsFreeRideWithDefaultLoadout` unchanged | S | CR1 |
| CR7 | **Done** (2026-12-07; `Career/CareerCourse.h` is the pure model, `ACareerCourseActor` draws it; courses are data on the stop, in a frame laid from the rider's start and the wind, and a session or challenge names one; goal types `CourseMarks`, `CourseTime` and `JumpOvers`; a rounding is 270 deg of the track wound round the buoy inside 60 m; a fault ends the run at once, recorded with its score, its line the notice and the card's line; the buoys, beach flags and ferry are engine shapes in `M_WorldProp` coloured at run time and the spot's boat x3 until stream F; Shack Bay's Round Bob and Tradewind's six-gate ferry course are data, no session rides them until CR9; Tradewind's gates lie on the relaxed broad reach, about 8 deg below beam, as bearing away further stalls the board today). **Courses and the shore.** Gates, buoy rounding, the drift line, the jump-over predicate, course time; buoy and gate actors placed from data; the ferry moved along the course; running aground on the beach ends the run | Gate crossing and rounding tested on synthetic tracks in both directions; a scripted downwind ride passes six gates under `-nullrhi`; the drift line ends a run with its fault line | M | CR1; props from graphics F (placeholders until then) |
| CR8 | **Rival records, then the ghost.** Part 1: records in data, the HUD marker, crowns, Brock's cards, rematch records. Part 2: Brock as a ghost rider replaying a scripted input track | Part 1: every record is beaten by a test ride scripted to exceed the reference by 30 %, and not by the reference ride. Part 2: the ghost reproduces its run within 5 cm (backlog G2's criterion) | S, then L | CR2; part 2 needs G2 |
| CR9 | **Mirror Lagoon, Tradewind Channel and Shack Bay done** (Shack Bay 2026-12-07: `KiteSurf.Career.RideShackBay`, `RideShackBaySick`, `ShackBayRoundBob`. Shack Bay is on the road, first and open on a new save, ridden on `L_FlatWater` until `L_BeachBay` exists; Mirror Lagoon now opens with five goals at Shack Bay (a visited stop stays open). Thresholds from scripted rides at 18 kn on the 10 m Boost under `-nullrhi`: the reference jump (pop at 50 deg) is 3.6 to 3.9 m, 3.0 to 3.2 s and 15 to 18 m, the ride peaks at 18.4 kn; a beam reach rides 300 m clean in about 40 s; the A5-style turn keeps 70 % of the speed; upwind at 20 deg above the beam makes 71 m in a battery, at 25 deg 110 m (made good about 0.4 m per metre across at 15.5 kn). The strong ride (pop at 40 deg) makes 3.8 to 4.7 m. Sick goals proven: three clean landings (the reference ride already does), gain 100 m upwind; **unproven:** Beat Brock's clip (13.8 = 125 % of the reference best three of 11.0; the strong ride's straight airs make 6.0). The doc's "end the battery upwind of where you started" became "gain 60 m upwind": the tracker judges goals as they happen and has no end-of-battery check. A new goal type `RideDistance` counts the planing distance since the last fall or crashed jump. Round Bob is rounded with Bob on the **right** (CR7 had the left, an estimate): the start's tack runs to +Y, so the race is one tack out, across upwind of Bob, and one gybe below him; the reference race (two legs at 25 deg above the beam, the tack on the lay line, a gybe at speed) takes 128.5 s, so the stamp is the battery (150 s) and Brock's record 103 s. Not played in a `-game` run yet. Earlier: Mirror Lagoon and Tradewind Channel (Tradewind 2026-12-07: `KiteSurf.Career.RideTradewindChannel`, `RideTradewindChannelSick`, `TradewindFerryChallenge`). Tradewind's thresholds come from scripted rides at 25 kn on the 7 m Loop under `-nullrhi`: the reference jump (pop as the kite climbs through 50 deg) is 4.8 to 5.0 m, 3.4 s and 23 m, the ride peaks at 17.8 kn; a stronger ride (beam reach at planing speed, full-bar send and centred bar in the air, instead of stalling upwind into the harness before sending) makes 10.5 to 11.5 m, 57 to 64 m and 30 kn. Sick goals proven by it: Fly 25 m, a line of four, Beat Brock's clip (26.2 against 13.4) and 6 m (11.0 to 11.4 m board-offs). The doc's estimates (22 kn, 5 m, 7 m, 30 m, 9 m) wait for the big-air physics; the tests do not ride L_OpenWater's swell, so "off a swell" is not checked. The ferry course is laid 30 deg below a beam reach, the line riding downwind keeps planing on (#179); the reference race holds 17.2 kn and finishes in 45 s; the ferry runs its 487 m route at 8.5 m/s (57 s), which is the stamp's time. A challenge runs on the session director as a session flagged `bChallenge` (`CareerCatalog::ChallengeSession`): RACE on the stop panel, or `kitesurf.Career TradewindChannel challenge [force]`; it banks no goals and keeps no run, and the last gate records the time (`RecordChallenge`: stamp, best, Brock). Course races only; the jam, the long jump, the loop count and the finale wait for theirs. Not played in a `-game` run yet. **Stops as content,** one pull request per stop: session lists and thresholds tuned on a reference ride, the signature challenge, the crew's lines. Order: Mirror Lagoon, Tradewind Channel, Shack Bay, Pier Point, Loop Reef | Per stop: `KiteSurf.Career.Ride<Stop>` passes every Warm-up and Solid goal with the reference ride; each Sick goal is passed by a stronger scripted ride or listed as unproven; played once in a `-game` run | M each | CR2, CR7; maps; physics per section 9 |
| CR10 | **The finale.** The three heats on the best-three session, opponent score reveals, judges' card, ending cards, storm free ride unlock, credits card | A scripted storm ride wins round 1 and loses the final; a won heat stays won across a save round trip; winning the final unlocks storm free ride and the wind range | M | CR2, CR3, CR5; big air physics |
| CR11 | **Mags's tips.** SCHOOL renamed and reframed, contextual offers from the lessons' fault rules in career and free ride, follower payout for tips, the settings toggle | Each offer in section 6's table fires on a synthetic telemetry buffer and not on a clean one; two NOT NOWs silence a tip; SKIP TUTORIAL silences all; `KiteSurf.School.*` unchanged | M | CR1, CR3 |
| CR12 | **The clip** (later). The best jump of the run replayed on the results card from Buzz's camera, with the cinematic cameras | The replay shows the jump that scored highest; needs the G2 recorder | L | G2, CR3 |

**Order.** CR1, then CR2. Then CR3, CR4, CR5, CR6 and CR11 in parallel (CR3 and CR4 after the
menu rework). CR7 alongside them. CR9's first two stops as soon as CR2 is in: they use maps
and physics that exist. Then CR8 part 1 and CR10. CR9's remaining stops follow their maps and
the physics. CR8 part 2 and CR12 wait for the recorder.

**First playable** (the end of the first round): CR1 to CR6, with Mirror Lagoon and Tradewind
Channel as the season, cards and stamps in place, and the finale locked. It needs no new map,
no new art beyond placeholder portraits, and nothing from the physics epic that main lacks.

**New levels** are graphics work under that epic's rules: `L_BeachBay` is already stream F;
`L_PierPoint` and `L_LoopReef` are a later round, each a level script, a `world_look` preset
and its props, with `KiteSurf.Level.*` and `KiteSurf.Spot.*` extended.

## 11. Decisions taken here

Made without the owner, to be overturned freely:

- [x] **Locks.** New saves start with a starter set and earn the rest; old saves keep
  everything; UNLOCK EVERYTHING exists. The alternative is to lock nothing but the storm.
- [x] **Stamps do not gate the road.** Five goals open the next stop; the finale needs all
  stamps but one.
- [x] **One currency.** Followers, never spent, computed from the save.
- [x] **Two new maps, cuttable.** Pier Point and Loop Reef; the season works without them.
- [x] **The rookie's look.** Whatever rider the player picks; the default rider is left to
  the graphics epic's open question. Santa stays a rider and is also the third judge.
- [x] **Main menu.** CAREER, FREE RIDE, KITE SHACK, SETTINGS; gear moves into the shack.
- [x] **The line** is a goal type and never enters trick scoring.
- [x] **Names.** Storm Season, Shack Bay, Mags, Brock, Dredge, Pip, Buzz, the Howler. All
  invented; none refers to a real rider, brand or event. "King of the Storm" is this game's
  contest and is not the real King of the Air.

Not verified: nothing here was built or played. The goal values are estimates against the
feel targets, and section 9 lists which of them today's physics cannot reach.
