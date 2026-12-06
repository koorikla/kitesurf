# Interactive tutorials: kite school

Written 2026-10-03. This is a plan: nothing in it is implemented yet. It sets out a lesson
progression and a design for teaching it in the game, from the first water start to a 313.

The order follows the Kitesurf College channel's lesson playlists, cross-checked against the IKO
and VDWS levels and coaching sites. The teaching mechanics come from action-sports games that
teach well. Trick definitions and scoring are in `docs/tricks.md`, and the code-level trick plans
are in `docs/tricks/`.

Confidence tags as in `docs/research.md`. Every pass threshold tagged **estimate** is a tuning
starting point, not a requirement.

## 1. What the real progression looks like

### Kitesurf College

The [channel](https://www.youtube.com/channel/UC2AvhQhxmgRpM32IYE5qkOA) keeps a master playlist,
[Kitesurf lessons in order](https://www.youtube.com/playlist?list=PL41dAinz_9ZeaG5FJ_XU8vyBAE_HL_Cgl)
(109 videos on 2026-10-03). It also has ordered sub-series:

- [beginner's series](https://www.youtube.com/playlist?list=PL41dAinz_9Zd54PL1rxKlvNp-aRVWyCyE)
- [Learn to Jump](https://www.youtube.com/playlist?list=PL41dAinz_9Zd4m-hi1u_XbltOTc31ui7j)
- [Learn to Rotate](https://www.youtube.com/playlist?list=PL41dAinz_9Zc3DpJsRqf4Af_0jmjz6fbg)
- [First 14 Twintip Tricks](https://www.youtube.com/playlist?list=PL41dAinz_9ZfZn0X4T7dzBD_5eeRbtv1-)
- [Off the hook](https://www.youtube.com/playlist?list=PL41dAinz_9Zenw255roemm7GAFeVRl56E) (unhooked)

There is no app or levelled course; the playlists are the curriculum.

The master list runs through these modules, in order:

1. Kite control and the wind window.
2. Set-up, body drag, relaunch and water start.
3. Independent riding: upwind, transitions, stalls, light wind.
4. Toeside and carving.
5. Jumping: pop, then small and medium jumps, then jump transitions, then grabs.
6. First rotations: back roll, front roll, downloop, blind.
7. Gusts and safety.
8. Roll transitions, self launch and self land.
9. Big air: jumping higher, landing, heli loops, the kite loop introduction, the send.
10. Starts and stops.
11. Old school: grabs, board-offs, roll variations.
12. Slides and surface tricks.
13. Inverted pops.
14. Kite loops: heli to megaloop, then back roll kite loops.
15. Strapless.
16. Unhooked: raley, unhooked rolls, the surface pass, then the 313.

What the channel teaches about teaching (paraphrased from the lessons' captions):

- **Light wind first.** Every skill is learned in light wind; the wind speed is the difficulty
  dial. Kite loops are learned in 15 to 20 kn, not 25 to 30.
- **Tiny, then medium, then big.** Each movement is drilled on its own before the parts are
  combined. The pop is a carve plus a stomp; the water start is a kite dive plus the body.
- **Every lesson has a mistakes chapter**, and each mistake has a cause and a fix: dived early,
  dived late, front stall, edge lost.
- **Kite control is the safety anchor.** When a rotation goes wrong, keep the bar straight and the
  kite at 12, and steer only when the landing is in sight.
- **Gates.**
  - Upwind needs confident starts and stops on both sides.
  - Going higher needs consistent small-jump landings, so landing comes before height.
  - Heli-loop landings come before powered loops.
  - Unhooking needs jumps, rotations, basic kite loops and plenty of tricky relaunches.
- **A useful checkpoint.** Powered loops into heli loops without hard landings mean the kite loop
  fundamentals are there.
- **A height claim.** Above 10 m is reachable underpowered (18 to 22 kn) with good technique.
- **Pop before the kite jump.** The channel teaches the pop (a jump without raising the kite)
  first.
- **Back rolls before front rolls**, because most people find them easier.
- **A two-movement landing.** A back-hand steer about 4 m up, then a front-hand dive across 12 at
  1 to 2 m.

### Cross-check

- **IKO:**
  - Level 1, Discovery: kite control.
  - Level 2, Intermediate: body drag and water start.
  - Level 3, Independent: edging, upwind, transitions, toeside, self launch.
  - Level 4, Advanced: basic jump, power jibe, jump with grab, jump transition.
- **VDWS licence:**
  - L3: water start and 50 m downwind;
  - L5: upwind, which makes a rider independent;
  - L6: basic jumps;
  - L7: rotation or kite loop, grabs, one foot, board-off, raley.
- **Agreement:** Kitesurf College matches both for riding, and goes further and more carefully for
  tricks.
- **Where coaches disagree:** some schools teach the raley before kite loops.

The game follows Kitesurf College, which gates unhooking behind loops. The game is about big
air, and its freestyle comes later.

### What games do well, and badly

| Game | Pattern to copy |
| --- | --- |
| Trials Rising, University of Trials | Short lessons with a narrator, slow motion, input meters, an instructor ghost riding alongside, and context tips on a button. Closest model |
| Trials Evolution and Fusion | Licence tests and the next tracks unlocked by medals |
| Skate 3, skate.School | Small drill courses in Basic, Intermediate and Advanced tiers |
| Riders Republic, Tricks Academy | Pick a trick, see it, then practise straight in the open world. An assist ladder with a score incentive for turning assists off |
| OlliOlli World | A timing grade at the moment of the action (Perfect, Good, Sloppy). One new mechanic per level, spread over the game |
| Steep | Follow-the-rider demonstrations |

Mistakes to avoid:

- **Long chained tutorials that delay freedom.** Early-access skate. was criticised for this.
- **Bails with no reason given.** A reviewer of THPS 1+2 named this.
- **Text walls.** Following Celia Hodent's onboarding principles: learn by doing; give the purpose
  before the procedure; at most three new things at a time; spaced repetition; no early
  punishment; an input glyph plus a few words, shown only while that action is pending.

The kite games on Steam have a training mode at most (Winds Up) or nothing structured
(Kiteboarding Pro). A real kite school is an open gap.

## 2. The curriculum

Six chapters and 28 lessons. Each lesson has a prerequisite, a drill set-up, a pass criterion
the game measures, and the common mistakes with the feedback line the game shows. "12" is the
zenith; kite elevation is in degrees above the water. Winds are the lesson's default and the
player can raise them. The tables keep the original estimates; section 2.1 lists what the catalogue
uses after tuning on rides.

### A. Riding (10 to 14 kn)

| # | Lesson | Needs | Drill | Pass (**estimate**) | Mistake → feedback |
| --- | --- | --- | --- | --- | --- |
| A1 | Kite power dive | — | Standing; ghost-kite arc from 12 to 45° and back, both sides | 6 dives; never below 30°; back above 70° within 2 s | Too deep or too slow back → "Turn it back up before 45°" |
| A2 | Water start | A1 | Floating, board downwind, kite at 12; one prompt to dive | Planing within 4 s, then 50 m on each tack | Board square to the pull → "Point the nose at the kite". Nosedive → "More weight on the back foot" |
| A3 | Speed control | A2 | Hold a speed band shown on the HUD with the bar only | Within ±15% of the target for 20 s, kite between 35 and 55° | Kite parked high → "Kite too high: fly it at 45°" |
| A4 | Upwind | A3 | Gate to a buoy upwind; wind arrows on the water | 50 m net upwind gain on each tack at planing speed | Carved up straight after the start → "Plane first, then carve upwind". Speed collapsed → "Ease the edge" |
| A5 | Transition | A4 | Three short prompts: slow down, switch, steer the kite across | 3 turns keeping 70% of the speed, no fall | Sank after → "Steer the kite faster through the turn" |
| A6 | Toeside | A5 (needs toeside riding, tricks T3.7) | Free ride with a toeside meter | 100 m toeside | Front hand steering → "Back hand flies the kite" |
| A7 | Carving transition | A5 | Timing bar of kite turn against board carve | Turn without dropping below planing | Kite early → "The kite left the power too soon". Kite late → "You sank waiting for pull" |

### B. Jumps (12 to 16 kn)

| # | Lesson | Needs | Drill | Pass (**estimate**) | Mistake → feedback |
| --- | --- | --- | --- | --- | --- |
| B1 | Pop | A4 | Sub-drills: carve only (spray-arc meter), stomp only (load and release) | 0.5 m or more with the kite moving under 10° during take-off | Kite rose → "You lifted the kite: pop with the board". Skipped → "Too fast: edge earlier" |
| B2 | Small jump | B1 | Slow send; a "sheet in at 12" timing ring | 1 to 2 m, Clean, five in a row | Sheeted in while the kite climbed → "Bar out while it climbs, in at 12". Edge lost → "Hold the edge until take-off" |
| B3 | Landing dive | B2 | Slow motion at 1.5 m on the way down | 3 to 5 m, Clean, dive started in the last second | Early → "Dived early: the kite was too low to catch you". Late → "Dived late: no pull, you sank". Front stall → "The kite overflew" |
| B4 | Jump and grab | B3, grabs (T2.1) | Grab buttons live only in the air | Grab held 0.5 s, kite within 15° of 12, Clean | Kite drifted → "Centre the bar: the kite stays at 12 while you grab" |
| B5 | Jump transition | B3, A5 | — | Lands Clean heading the other way | Too much crosswind speed → "Pop harder to kill your speed". Kite past 12 → "No room to dive" |
| B6 | Downloop transition | B5 | Very light wind; ride downwind first | Loop completed, new direction, no fall | Let go mid-loop → "Keep steering until the kite climbs" |

### C. Rotations (12 to 16 kn), after tricks T1

| # | Lesson | Needs | Drill | Pass (**estimate**) | Mistake → feedback |
| --- | --- | --- | --- | --- | --- |
| C1 | Back roll | B2 | Hold Shift / LT and carve about 90° upwind before leaving the water | 330 to 390°, Clean | Steered mid-rotation → "Bar straight: kite stays at 12". Under-rotated → "Carve further upwind at take-off" |
| C2 | Front roll | C1 | — | 330 to 390°, Clean | Under-rotated → "Lift the front foot, drag the back" |
| C3 | Roll transitions, double back roll | C1, C2, B5 | — | Each landed Clean once; the double turns 690 to 750° | — |

### D. Big air (16 to 22 kn)

| # | Lesson | Needs | Drill | Pass (**estimate**) | Mistake → feedback |
| --- | --- | --- | --- | --- | --- |
| D1 | Hard-edge take-off | B3 | Kite low, fast send | 6 m or more, edge held to the last 0.3 s | "Edge released early: height lost" |
| D2 | Two-movement landing | D1 | Two prompts: back hand at 4 m, front hand at 1 to 2 m | 6 m or more, Clean, sink 3 m/s or less | "The kite crept upwind: back-hand steer before you dive" |
| D3 | Heli loop landing | D2 | Delayed heli in about 10 kn, then a full one | Clean, kite in the landing sweet spot | Late → "Loop late: kite still low". Away from 12 → "Loop towards 12" |
| D4 | 10 m | D2 or D3 | 18 to 22 kn | 10 m or more, Clean | — |
| D5 | Sent jump off a kicker | D4, kickers | Ramp lip timing | Sheet in within 0.15 s of the lip; 12 m or more | "Sent too early: the kite passed 12 before the lip" |

### E. Kite loops (10 to 20 kn)

| # | Lesson | Needs | Drill | Pass (**estimate**) | Mistake → feedback |
| --- | --- | --- | --- | --- | --- |
| E1 | Micro loops | B6, D3 | Downwind loops, then from a jump of 1 m or less | Loop held until the kite points up; 1.5 s or less | "Hold the steer until the kite points up" |
| E2 | Loop and catch | E1 | 1 to 2 m jump | Kite back above 70° before touchdown, Clean | "Bar out after the loop: let it fly forward" |
| E3 | Powered loop into heli | E2, D3 | — | Loop before the apex, heli landing, Clean, three in a row | Spinning at take-off → "Don't commit the loop while rotating" |
| E4 | Megaloop | E3, D4 | — | 10 m or more, the classifier says megaloop, Clean | — |
| E5 | Back roll kite loop | E3, C1 | — | Roll plus loop, Clean | — |

### F. Unhooked (14 to 18 kn), after tricks T3

| # | Lesson | Needs | Drill | Pass (**estimate**) | Mistake → feedback |
| --- | --- | --- | --- | --- | --- |
| F1 | Unhook and raley | C3, E1 | Unhook while bearing away; 100 m unhooked; then raley | Body 60° or more from upright; bar slack at touchdown | Kite climbed → "Hands lower on the bar". No bear-away → "Bear away before you unhook" |
| F2 | Surface pass, pop pass, 313 | F1 | Pass input drill on land first | Pass done while the lines are slack; 313 named and Clean | "Lines too tight: head downwind and pull towards the kite" |

The trick lessons that come after these (grab variations, board-offs, KGB and so on) use the same
lesson format. Each one is generated from the trick book's names, with the trick's prerequisite
from `docs/tricks.md` as its gate.

### 2.1 Tuned on rides

S6 (2026-10-03) rode every available lesson under `-nullrhi`: a competent scripted ride and a ride with
the lesson's typical mistake, both from the player's default start (the bar in the middle with BAR TO
MIDDLE), through `ALessonDirector` (`KiteSurf.School.Ride<Id>` in
`Source/KiteSurf/Private/Tests/SchoolLessonRideTests.cpp`). The scripted hands work as a player's do:
the bar through the player's sheet input, the steering, the edge and the jump button. The thresholds
and set-ups below are the ones the catalogue now uses. They are still estimates, now set against
measured rides on the physics of 2026-10-03. The tables above keep the original estimates.

| # | Set-up before → after | Pass before → after | Competent ride measured | Mistake ride → line shown |
| --- | --- | --- | --- | --- |
| A1 | 12 kn → **14 kn** | Back above 70° within 2 s → **within 10 s** (6 dives, under 55°, never under 30°) | Dives of about 8 s to 46-48°; six in 62 s | Turned back at 40°: down to 29.9° → "Turn it back up before 45°" |
| A2 | — | Planing within 4 s → **6 s**, then 50 m on each tack | Planing at 3.8 s; both legs done at 28 s. With the phone's tilt alone (a 20 deg roll, no pitch for the start): planing at 4.3 s, the lesson passed at 37 s (`KiteSurf.School.WaterStartWithTilt`) | The board pointed 45 deg upwind, away from the kite → "Point the nose at the kite" (the weight on the nose used to fail only because the held bar looped the kite on the water, which the school's no-loop hands now prevent) |
| A3 | — | ±15% of 15 kn → **±15% of 12 kn** for 20 s, kite 35-55° | Held 6.2 m/s; passed at 32 s with two stars (higher bar met) | Kite parked high: never past step 1; the HUD hint reads "Kite too high: fly it at 45°" |
| A4 | — | 50 m upwind on each tack (unchanged) | 25° above the beam, about 2.2 m/s upwind; passed at 99 s, no failed legs | Carved 55° up at once: speed gone, leg lost → "Ease the edge" |
| A5 | 12 kn → **14 kn** | 3 turns keeping 70% of the speed (unchanged) | Kept 0.78, 0.94 and 0.78 | Kite steered slowly through the turn → "Steer the kite faster through the turn" |
| A7 | No assists → **auto-edge**; 12 kn → 14 kn → **16 kn** (2026-12-06, below) | At most 0.1 s off the plane → **0.5 s**; "too soon" line at 1.5 s of kite lead → **0.4 s** | The kite sent across and the board carved hard round 0.3 s later, at speed: 0.00 s off the plane, kite lead 0.03 to 0.05 s, passed at 20 s on the first carved turn, two stars | Kite flown across with a third of the bar, 2.5 s before the board turns → "The kite left the power too soon" |
| B1 | — | 0.5 m popped, kite moving under 10° (unchanged) | Pops of 1.0 to 1.1 m, the kite moving 1.5 to 4.3° | A fast send popped at 45°, a kite jump (the kite rises 11 to 14°) → "You lifted the kite: pop with the board" |
| B2 | — | Step 1 kite over 80° → **75°**; jumps 1 to 2 m → **1 to 4 m** (2026-12-05, below) Clean, five in a row → **three, not in a row** (2026-12-06, below), **with the bar kept out while the kite climbed** | Five jumps of 2.8 to 3.2 m Clean or Stomped, passed at 66 s; five sheet-ins graded Perfect | Bar in at 45° while the kite climbs → "Bar out while it climbs, in at 12" |
| B3 | — | 3 to 5 m → **1.5 to 5 m**, Clean, dive 0.15 to 1 s before touchdown | 1.85 m Stomped, dive 0.56 to 0.60 s before touchdown | Hard, flat send: the kite still climbing at touchdown → "Dived late: no pull, you sank" |
| B5 | — | Heading ≥ 120°, Clean (unchanged); too fast 10 → **2.5 m/s** | 139° Stomped on the first jump, from a take-off at under 1 m/s | Hard send popped at once, at speed (the kite 33° up) → "Pop harder to kill your speed" |
| B6 | 10 kn on the Boost → **14 kn on the loop kite** | A completed loop round a tack change, no fall (unchanged) | Passed at 19 s, on the second tack change; the first came before its loop finished | Let go mid-loop → "Keep steering until the kite climbs" |

**Re-tuned to the feel epic's physics (2026-12-05, `docs/physics/feel.md` workstream E).** The rides
above were measured on the physics of 2026-10-03 and the lessons' tests flew that physics, pinned,
until now. On today's kite and pop every lesson's competent ride passes as it did except B2, and
A7 was still not passable (fixed the day after, below):

- **B2's jumps are 1 to 4 m** (`B2MaxHeightM`, from 2 m). The loaded pop gives more, and the slow
  send popped at the top lands 2.8 to 3.2 m in 14 kn. In the 1 to 2 m window 17 competent jumps
  in 200 s counted for nothing.
- **B1's pops are 1.5 m** (1.0 to 1.1 m), B3's jump is 3.0 m (1.85 m), both inside their windows.
- **B5's mistake ride pops at once.** A hard send held until the kite is 45° up now takes the
  board's speed down to 2.1 m/s, under B5's 2.5, so that ride was no longer too fast; popped as
  the kite starts to climb it takes off at about 4 m/s and gets the line.
- **A7's mistake ride flies the kite across with a third of the bar**, 2.5 s ahead of the board.
  With 0.6 of the bar the quicker kite leads by 0.3 to 1.3 s, inside A7's 1.5 s.
- The numbers in the table for A1 to A5, B3 and B6 are those of 2026-10-03; the rides pass in 57,
  28, 32, 81, 42, 21 and 41 s today.

**A7 made passable and B2 made forgiving (2026-12-06, feel epic workstream E part 3).**

- **A7 was the ride, the wind and the criterion, in that order.** The transition the lesson's test
  rode was A5's: slow down, luff, fly the kite over the top, dive it. That ride stops. A carving
  turn does none of that: the kite's stick goes over, the board's stick goes downwind, both are
  held until the board is across the wind the other way. Ridden like that in 14 kn the board comes
  through at 2.9 to 3.8 m/s, either side of the large board's planing speed (3.3 m/s): the same
  hands were 0.0 s off the plane one turn and 1.2 s the next. The relaxed stance made no difference
  (the best turn of each of 16 rides was 0.0 to 2.8 s off the plane with it off and 0.0 to 2.7 s
  with it on).
- **A7 is flown in 16 kn** (`A7WindKnots`) **and allows 0.8 s off the plane** (0.5 s until 2026-12-06, when the lessons went onto the free
  ride's return to 12: docs/physics/feel.md, "Follow-up") in the 4 s round the
  tack change (`A7MaxOffPlaneSeconds`). `KiteSurf.School.CoarseCarvePassesA7` pushes the kite's
  stick 0.6 or all the way and the board's stick 0.6 or all the way, the board's stick from 0.6 s
  before the kite's to 1.0 s after it. Carved hard, anything from together to 0.6 s after passes
  on the first carved turn; carved gently, from 0.3 s before to 0.3 s after. Fourteen rides: eleven
  pass in 19 to 24 s with no failed turn, the two with the kite sent a second early do not pass in
  60 s and are told "The kite left the power too soon", the one carved 0.6 s before the kite moves
  is told "You sank waiting for pull".
- **The "too soon" line is drawn at 0.4 s of kite lead** (`LessonTiming::KiteLeadMaxSeconds`, from
  1.5 s). In 16 kn the turns that stay on the plane have the kite across 0.1 s after the board to
  0.3 s before it; at 1.5 s the failed turns in between got no line at all.
- **B2 asks for three good jumps, not five in a row** (`B2Jumps`). A miss in between costs nothing
  (`KiteSurf.School.B2ForgivesAMiss`).

What the rides showed (2026-10-03):

- **The kite is slow.** Over a floating or slow rider the kite at 12 moves 5 to 10° a second. A2's
  water start still planes in 3.8 s in 12 kn, but A1's dive needs about 8 s in 14 kn and 10 to 13 s in
  12 kn.
- **Part of the bar.** A full bar reversed against a kite flying along the window edge asks the steering
  assist for a heading more than 180° round, which it reaches through the bottom of the window: the
  kite goes into the water. The rides steer with 0.35 to 0.6 of the bar for that reason. Players will
  meet this too.
- **Light wind and the board.** In 12 kn the kite between 35 and 55° pulls the rider at 5.6 to
  6.5 m/s, and fully sheeted in it stalls. In 10 kn the medium board does not plane at all. Without
  auto-edge the board rides flat and slows to 3 m/s unless the jump button's load is held.
- **Transitions.** Flying the kite over the top after slowing down works in 14 kn: the kite is then dived
  down the new side to pull the rider away, as in a water start. In 12 kn it often stalls at 12 and
  the rider stops.
- **The send takes the speed.** Popped with the kite at the top, B2's jumps leave at 0.3 to 2.5 m/s and
  reach 1.8 to 2.0 m in 14 kn or 16 kn. A hard send popped at 45° reached 3.3 m once, but left the kite
  at 45° with nothing to dive from.
- **One "kite at the top".** `LessonTelemetry::KiteTopDeg` (75°) is now one number for four things:
  B2's step 1, the slow-motion cue (`IsKiteAtTop`: 75° or more, or 70° once the kite has stopped
  climbing), the sheet-in grade (Perfect there, Good from 60°) and the sheeted-in-while-climbing rule's
  ceiling. Before, the cue fired as low as 70° on a send that topped out there. The grade called that
  moment Good, and the climbing rule could fault it.
- **Fault rules.** A rule read at a tack change now reads only a recent change (settled, at most 4 s old)
  when no event is being judged. Before, a held objective's hint could blame a turn from 20 s earlier.
  An upwind or distance leg the rider planed in and then stayed off the plane for 2 s is now a missed
  attempt, so A2's and A4's lines can show. A tack change starts a new leg, so a turn does not lose one.

Left for the user:

- **B3's dive is not under the rider's control.** A kite at 12 over a rider in the air barely answers
  the bar: a full bar for 1 s moves it under 5°. The dive measure reads 0.56 to 0.60 s before
  touchdown with or without the steer, so B3 now passes on keeping the kite high and fails on a flat,
  hard send. The 4 m slow-motion cue is kept.
- **B6 counted its loop late; it is judged when the loop has come round (2026-12-06).** The rider's
  first tack change comes as the loop starts, and the loop takes 5.6 s; judged 2 s after the change,
  as every other turn is, the first correct downloop never counted and the ride passed on a later
  change. B6's objective now has its own settle time (`FLessonObjective::SettleSeconds`, 6 s; 0 is the
  default 2 s of `LessonEval::TransitionSettleSeconds`): the turn is judged 6 s after the tack
  changes, the loop is counted from 4 s before the change to 6 s after it, and the fault rule reads
  the same span. The competent ride passes on its first loop with no missed turn (16.9 s into the
  lesson); letting go mid-loop still fails with its line (`KiteSurf.School.RideB6`).
- **Docs mistakes the physics does not produce.** In A2 the board held square in the water start is
  turned to the pull by the harness, and no fall followed a nose-weighted start. The mistake ride
  therefore loses the leg after the start, and the line shown is "Point the nose at the kite".

## 3. Design

### 3.1 Shape of the feature

- **A "School" entry in the main menu, and in the pause menu during a ride.** It opens the lesson
  menu, where any unlocked lesson can be started or rerun at any time:
  - **Chapter map:** six chapters, each lesson a tile showing its stars (0 to 3), locked or
    unlocked, and a "new" badge. Lessons unlock by prerequisite, not strictly in order, so the
    player can branch: rotations and big air are both open after the landing dive.
  - **Lesson detail panel:**
    - what the lesson teaches, its prerequisite and its pass criterion;
    - the player's best result: best stars, best value such as height or landing grade, attempts,
      passes, and when it was last played;
    - **Start**, **Watch demo**, and a **wind and assists** selector for reruns with more wind or
      fewer assists.
  - **Continue:** a button at the top that jumps to the recommended next lesson. That is the
    lowest-numbered unlocked lesson without a star, or one with fewer stars than the player's
    usual.
  - **Overall progress:** the chapter completion percentage, total stars, and the trick book count.
  - **Reset progress**, with a confirm. It never resets the trick book.
  - **Navigation:** keyboard and gamepad through `FKiteMenuNavigator`, like the other menus.
  - **Within a lesson:** the pause menu offers Retry, Lesson menu and Free ride. The result card
    after a pass offers Next lesson, Retry for more stars, and Lesson menu; after TIME UP it offers
    Retry, Easier (the lesson's first prerequisite, when it has one) and Lesson menu.
  - **The result card's buttons** are real pills, at least 44 pt tall on a touch screen, tapped or
    clicked (`SKiteLessonCardInput` puts a hit area over each, above the touch controls), and each
    names its key for the device in use: jump (Next), reset (Retry), hook (Easier, F or Y) and pause
    (Lesson menu). On touch they name no key, and the touch controls' II opens the pause menu.
- **Each lesson is a short scene:** a set-up, one to three drills, and a pass test.
  - The set-up fixes the map, the wind, the gear, the start state and the assists.
  - Every lesson takes one to three minutes. Free riding is always one button away.
- **The first-run tutorial** is lessons A1 to A3 plus a "first jump" pointer to B2 (S7, done).
  It replaced the old four-step HUD onboarding, and it is **opt-in** (S14): PLAY always starts a
  free ride with the player's loadout, the default 9 m loop kite in 20 kn on the 138 at the open
  ocean until other gear is chosen (the arcade ride comes first). While the tutorial is neither
  completed nor skipped, the main menu shows a small "New to kiting? Try the KITE SCHOOL" pill in
  its bottom right corner, which starts A1 (or the first of A1 to A3 without a pass). The result card's
  Next goes on to A2 and A3, a line under the lesson panel says how to skip (SKIP TUTORIAL in the
  pause menu, which sets `bSkipOnboarding` and hides the offer), and passing A3 sets
  `bOnboardingCompleted` and offers the next lesson, B2 when it is unlocked (else where jumps
  start), or free ride. SCHOOL on the main and pause menus has every lesson at any time.
  - Why opt-in: forcing A1 on the first PLAY put new players in 12 kn on a 17 m kite before they
    had ridden, and since leaving the tutorial by MAIN MENU or quitting set no flag, every later
    PLAY went back into A1 with that kite ("it defaults back to a bigger kite").
- **Stars:**
  - 1 star: pass.
  - 2 stars: pass with fewer assists or a higher bar (Clean becomes Stomped).
  - 3 stars: pass with every assist off.
  - The trick book records the first landing of each trick, and a lesson pass unlocks the trick in
    the book (backlog G4).

### 3.2 Lesson data

A lesson is data, not code, so new lessons are table rows. A C++ table is simplest (like the
trick naming table); a `UDataAsset` per lesson is the alternative.

```cpp
struct FLessonSetup {
    FName Map;                 // L_FlatWater for most lessons
    float WindKnots;
    EKiteModel Kite;
    float KiteSizeM2;
    EBoardSize Board;
    ELessonStart Start;        // Standing, Floating, Riding(speed, tack), Airborne(height)
    FLessonAssists Assists;    // auto-park, auto-edge, landing assist, auto-redirect, loop catch, slow-mo
};

struct FLessonStep {
    FText Prompt;              // a few words plus an input glyph
    ELessonCue Cue;            // GhostKite, WindowArc, TimingRing, SpeedBand, Gate, None
    FLessonObjective Objective;
};

struct FLessonObjective {
    ELessonMetric Metric;      // JumpHeight, LandingGrade, KiteElevationBand, SpeedBand, UpwindGain,
                               // TrickName, LoopKind, Rotation, GrabHold, Repetitions ...
    float Min, Max;
    int32 Count;
    float WindowSeconds;
};

struct FLessonDef {
    FName Id;                  // "B3"
    FText Title;
    FName Chapter;
    TArray<FName> Requires;
    FLessonSetup Setup;
    TArray<FLessonStep> Steps;
    FLessonObjective Pass;
    TArray<FLessonFault> Faults;   // ordered diagnosis rules → feedback line (3.4)
    FStarRules Stars;
};
```

### 3.3 Runtime

- **`ULessonSubsystem`** (a game instance subsystem):
  - owns the progress, saved in `UKiteSurfSaveGame` as stars per lesson;
  - knows which lessons are unlocked;
  - starts a lesson: it opens the map with the set-up, the way the gear screen applies a ride.
- **`ALessonDirector`** (spawned in the ride level while a lesson runs):
  - applies the set-up through the pawn's existing APIs: `AKiteSurfGameMode::InitializeRide`,
    `SetKiteSize`, the wind, the assist toggles;
  - steps the lesson state machine each frame;
  - evaluates objectives by polling, as the trick tracker does;
  - drives the HUD cues;
  - on failure, picks a fault line;
  - offers to drop back a step after three failures (the channel's own advice); the player takes
    the offer by holding reset (R or B) for 1 s, with a fill on the offer line, since a tap of the
    same button resets the rider after a crash;
  - all of it runs without a renderer, so lessons are testable under `-nullrhi`.
- **Data sources already on `main`:**
  - `UTrickTrackerComponent` and `FJumpRecord`: height, airtime, landing grade and cause, loops,
    trick name;
  - the board and kite getters: speed, edge, kite clock and elevation, tension, take-off and
    landing facts;
  - the trick book.

  The lesson system adds no new physics.
- **Demonstrations (later, S11):** "show me" plays the lesson's demonstration on the player's own rider.
  - It is a scripted input track run through `ApplyScriptedInput` (what `kitesurf.Input` and the
    menu-video recorder already use), with a ghost kite drawn along.
  - Then control returns at the same spot.
  - A recorded ghost rider (backlog G2) can replace this later.

### 3.4 Feedback

- **Wind-window arc.** It grows from the existing HUD arc and marks target zones: the 45° cruise
  band, the 12 o'clock sheet-in band, and the landing sweet spot just in front of 12. It fades out
  as stars are earned.
- **Ghost kite.** A translucent kite at the target position. It follows the expert run by phase
  (send, 12, hang, dive), not by wall clock.
- **Timing grades.** The moment of the action shows Early, Good, Perfect or Late, OlliOlli style:
  - sheet in against the kite at the top (75° or more, or 70° once it has stopped climbing: the
    moment the slow-motion cue marks), Good from 60°;
  - the stomp against peak edge load;
  - the back-hand steer at about 4 m and the front-hand dive at 1 to 2 m;
  - the loop start against the apex.
- **Slow motion.** Only at the step's one decision point (the kite at the top of a send, the 4 m landing
  cue), with one prompt. It switches off after three Clean attempts. Built in S8 (#101): the step's
  `SlowMoCue` and the slow-motion assist; 0.6x for about 0.6 s, eased in and out over real time
  (estimates). The kite counts as at the top at 75°, or within 5° of it once it stops climbing
  (S6, tuned on rides): loaded for the pop on B2's 14 kn set-up it tops out at 74 to 79°. The cue,
  the sheet-in grade, B2's step 1 and the sheeted-in-while-climbing rule use the same top
  (`LessonTelemetry::KiteTopDeg`). The simulation keeps its fixed
  240 Hz steps, so the ride in sim time is the same with or without it.
- **Diagnosis rules.** Each common mistake is a test on the jump record or the last seconds of
  telemetry:
  - dived early: kite under 45° at touchdown;
  - front stall: kite upwind of the rider at touchdown;
  - edge lost: edge drop before take-off;
  - lifted the kite on a pop: kite elevation change at take-off.

  The landing evaluator's causes cover the rest. Exactly one line is shown, the highest-priority
  rule that matched; this is backlog F6.
- **Replay** (later): an automatic replay of the last attempt with event markers on a strip
  (edge released, sheet-in, kite at 12, dive, touchdown) and the one fault callout. It needs the
  recorder in backlog G2.

### 3.5 Assist ladder

Assists start on and peel off lesson by lesson; stars reward turning them off:

- auto-park and auto-edge in chapter A;
- the landing assist and auto-redirect from chapter B (physics phase 3 adds the redirect);
- loop catch in chapter E.

The same toggles live in Settings for free ride (backlog D6).

## 4. What it needs from the rest of the game

| Need | From | State |
| --- | --- | --- |
| Jump record, landing grade and cause, loop kinds, trick names | Tricks #60 to #69, #73 | On `main` |
| Rotation (chapter C) | Tricks T1 (rotation live, input) | In progress |
| Grabs (B4) | Tricks T2.1 | Planned |
| Toeside riding (A6) | Tricks T3.7 | Planned |
| Unhooked, raley, passes (F) | Tricks T3 | Planned |
| Auto-redirect assist (D2 to D3) | Physics phase 3 item 2 | In progress |
| Kickers (D5) | Spot work, backlog C9 | Not started |
| Floating start and standing start (A1, A2) | Board floating state (phase 2/3); standing on a beach does not exist | Partly. A1 can start floating or riding slowly |
| Scripted input for demonstrations | `ApplyScriptedInput`, `kitesurf.Input` | On `main` |

## 5. Implementation plan

Each task ships with `KiteSurf.School.*` automation tests and follows the merge-to-main rule.

| ID | Task | Acceptance | Size | Depends on |
| --- | --- | --- | --- | --- |
| S1 | **Done** (#81). Lesson data types, objective and fault evaluators as pure functions over `FJumpRecord` and a telemetry sample buffer; chapters A and B as data (`School/`, `KiteSurf.School.*` tests) | Each metric and each fault rule tested on synthetic records | M | — |
| S2 | **Done** (#85). `ULessonSubsystem`, per-lesson progress in the save game (best stars, best value, attempts, passes, last played), unlock graph, recommended next lesson, reset | Progress persists across a save round trip; prerequisites unlock; the recommended lesson follows the rule; reset clears lessons but not the trick book; an old save loads with no progress | S | S1 |
| S3 | **Done** (#91). `ALessonDirector`: set-up, state machine, pass and fail, drop-back offer; `ULessonSubsystem::StartLesson` opens `L_FlatWater` (or starts in the ride) and `kitesurf.Lesson <Id> [force]` | A scripted ride passes lesson B2 under `-nullrhi`; a bad send fails with "Bar out while it climbs" | M | S1, S2 |
| S4 | **Done** (#98). HUD lesson layer: prompt with glyph, objective progress, window-arc target zones, ghost kite, timing grades, result card with stars (`School/LessonHUD.h`, `School/LessonTiming.h`, `KiteSurf.HUD.Lesson*` tests) | `KiteSurf.HUD.Lesson*` text and state tests; seen in a `-game` run | M | S3 |
| S5 | **Done** (#96). School menu from the main and pause menus: chapter map, tiles with stars and lock state, detail panel with best result and attempts, Start, Watch demo, wind and assists for reruns, Continue, overall progress, reset with confirm, Retry, Next and Lesson menu on the result card | Menu navigation tests like the gear screen's; a locked lesson cannot start; rerunning a passed lesson keeps the best stars; seen in a `-game` run | M | S2 |
| S6 | **Done** (#105). Chapters A and B tuned on rides (section 2.1): a competent scripted ride passes and a typical mistake fails with its line, from the player's default start (`KiteSurf.School.Ride*`); one "kite at the top" for B2's step, cue, grade and climbing rule; fault rules read only recent tack changes; a lost upwind or distance leg is a missed attempt. A7 is left unpassable (section 2.1) | A scripted ride passes each lesson's test | M | S3, S4 |
| S7 | **Done** (#100). Replace today's four-step onboarding with A1 to A3 and a guided first jump; keep the skip option (`School/SchoolOnboarding.h`: PLAY on a first run starts A1 (since S14 the main menu's KITE SCHOOL offer does, and PLAY is a free ride), SKIP TUTORIAL in the pause menu, passing A3 completes it and points to B2 or the School menu; `KiteSurf.School.Onboarding*` tests) | First run starts lesson A1; "skip" goes to free ride | S | S6 |
| S8 | **Done** (#101). Slow motion at decision points (`FLessonSlowMoCue` per step, B2 and B3, `KiteSurf.School.SlowMo*` tests); the drop-back offer now needs reset held for 1 s | Time dilation on and off around the cue; the simulation stays deterministic in fixed steps | S | S3 |
| S9 | Chapters C to F as data, as their trick features land | Per lesson, as S6 | M each | Tricks T1, T2.1, T3; phase 3 redirect; kickers |
| S10 | Replay of the last attempt with event markers | Needs the backlog G2 recorder | L | G2 |
| S11 | Bot demonstration: before a lesson, a bot rider performs the skill from a scripted input track, filmed with the cinematic cameras (`AKiteSurfCinematicCamera`, as the menu video does), then hands over to the player at the same spot | Each lesson's demonstration track passes its own pass test in a scripted run; seen in a `-game` run | L | S6 |
| S12 | Voice-over for demonstrations and prompts, with subtitles; the text prompts stay | Each line has an audio asset and a subtitle; volume follows the existing volume settings | M | S11 |
| S13 | Input animation: a small on-screen gamepad, keyboard or mouse that shows the stick, trigger or mouse movement for the current step, matching the player's active control scheme | Animation matches the bindings in `make_input_assets.py` for each scheme | M | S4 |
| S14 | **Done**. The tutorial is offered, not forced: PLAY is a free ride with the default loadout (9 m, 20 kn) on a first run too; a "New to kiting? Try the KITE SCHOOL" button on the main menu starts A1 while the tutorial is neither completed nor skipped; the gear screen has DEFAULT GEAR; saves from before get the default loadout once (`UKiteSurfSaveGame::SaveVersion`) | `KiteSurf.UI.PlayStartsFreeRideWithDefaultLoadout`, `ChosenKiteSticksAcrossSessions`, `GearResetToDefault`, `OldSaveMigratesToDefaultLoadoutOnce`; `KiteSurf.School.OnboardingFirstRunStartsA1` starts A1 from the offer | S | S7 |

Order: S1 → S2 → S3 → S4 and S5 in parallel → S6 → S7. The first round is S1 to S7, text only.
Demonstrations, voice and input animation (S11 to S13) come after it. S8 can go any time after S3, and S9
follows the trick work. S1 to S7 touch no physics, so they can run alongside physics phase 3 and
the trick wiring.

## 6. Open questions

- [x] **Where lessons live.** `L_FlatWater` for every lesson (decided 2026-10-03). A school spot
  can come later, with kickers.
- [x] **Narration.** The first round is text only: short prompts with input glyphs (decided
  2026-10-03). Later, each lesson gets a demonstration before the player tries: a bot rider
  performing the trick with cinematic cameras and a voice-over, plus an animation of how to move
  the controller or mouse (tasks S11 to S13).
- [x] **Unhooked gate.** Keep Kitesurf College's order: chapter F needs chapters C and E (decided
  2026-10-03).
- [x] **Stars against assists.** Three stars means every assist is off (decided 2026-10-03).

## Sources

- **Kitesurf College:** the playlists linked in section 1; cues paraphrased from the captions of
  the pop, jumping, jump transition, back roll, front roll, jumping higher, heli loop, kite loop,
  unhooking, raley and surface pass lessons.
- **IKO:** the levels as published by schools, e.g. [Accrokite](https://accrokite-kohphangan.com/iko-levels/)
  and [Paje](https://pajekitesurf.com/practice/lessons_plan/).
- **VDWS:** [basic licence](https://www.vdws.de/en/basic-licence/kitesurfing).
- **Coaching:** [MACkite raley guide](https://www.mackiteboarding.com/news/the-kiteboarding-raley-ultimate-beginners-guide-unhooked/),
  [Peter's Kiteboarding progression](https://kitesurfing-handbook.peterskiteboarding.com/progression).
- **Games:**
  - [Trials Rising review](https://www.pcgamesn.com/trials-rising/review)
  - [Skate 3](https://en.wikipedia.org/wiki/Skate_3)
  - [Riders Republic tips](https://www.digitaltrends.com/gaming/riders-republic-tips-and-tricks-to-get-started/)
  - [OlliOlli World](https://www.nme.com/features/gaming-features/olliolli-world-is-a-kinder-gentler-olliolli-and-its-all-the-better-for-it-2987379)
  - [skate. preview](https://gamerant.com/skate-gameplay-preview/)
  - [THPS 1+2 review](https://switchplayer.net/2021/07/03/tony-hawks-pro-skater-1-2-review/)
  - [Winds Up Kitesurfing](https://store.steampowered.com/app/2799240/Winds_Up_Kitesurfing/)
- **Onboarding:** [Celia Hodent](https://celiahodent.com/gamers-brain-ux-onboarding/).

Not verified:
- three Kitesurf College lessons are members-only and were not read;
- the game tutorial details come from reviews and wikis, not play;
- every pass threshold is an estimate.
