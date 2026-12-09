# Feel benchmark

What the ride feels like, as numbers. The benchmark flies the ride the game starts with scripted
hands and measures what a player notices: whether the kite answers the bar, whether the board gets
up and keeps going, whether the rider is thrown into the air without asking, and what a deliberate
jump gives.

- Harness: `Source/KiteSurf/Private/Tests/FeelBench.h` (namespace `KiteFeel`).
- Tests: `Source/KiteSurf/Private/Tests/FeelBenchmarkTests.cpp`, all named `KiteSurf.Feel.*`.

## Running it

```
scripts/build.sh Development
KITESURF_TEST_FILTER=KiteSurf.Feel scripts/run-tests.sh -nullrhi   # or without the filter, the whole suite
grep -o "FEEL .*" <the log>                       # the table
```

Every measurement is a log line starting `FEEL `. `KiteSurf.Feel.Trace` logs a jump's time series
as `FEELTRACE` lines (clock, elevation, pull, angle of attack, airspeed, the rider's speed downwind
and across, height, and whether the landing approach is on), then the same jump with one kite loop
as `FEELTRACE loop` lines.

## What is flown

`FFeelRide` leaves the ride as the game starts it: the bar at the middle of its throw
(`BarNeutralSheet`), no assist switched on for the test, 240 Hz fixed step under 60 Hz frames.
The three levels (`L_OpenWater`, `L_FlatWater`, `L_StormWater`) share the gear screen's wind and
gear and differ only in their water, so the default ride of every level is the same rig:
**20 kn, 9 m^2 loop kite, medium board**. The thresholded tests fly that rig; `Report` also flies
12 kn / 17 m^2 Boost (the slowest kite), the recommended size at 18, 25 and 35 kn, and the 9 m^2
kept on in 30 kn (the owner's second rig, overpowered).

Limits to keep in mind when reading the numbers:

- The test world has no Water plugin body: the water is flat, except in `NoLaunchOffWaveCrests`,
  which rides a sea of four sine waves standing still (`FFeelSea`: the wave heights and lengths of
  `L_OpenWater`, to 0.3 m of amplitude, or `L_StormWater`, to 1.5 m). The game's waves move and are
  Gerstner waves; these are not.
- Gusts and direction drift are on only in the "gusty cruise" rows and `NoUnintendedLofts`
  (the wind's defaults, seeds 1 and 2). Everything else is steady wind, so it repeats exactly.
- The hands are scripts, not a player. A script that works the kite between two clock positions
  with a half bar is harsher than a careful player and kinder than a panicking one.
- Everything here ran under `-nullrhi`. None of it is a claim about a `-game` run or a phone.

## The measurements

| Row | Script | Numbers |
| --- | --- | --- |
| send-across | Settle with the kite at 50 to 65 deg on the riding side, then bar hard over the other way | Latency: time until the nose is 2 deg from where a twin ride with the bar left alone has it. Time to 12 and to 45 deg on the far side. Peak rate round the window and peak nose turn rate (smoothed over 0.1 s). Peak pull, and how high the send lifted the rider |
| water-loop | Bar held towards the kite's side from a settled ride | Whether the nose came once round, the time for 360 deg, the pull, crashes |
| water-start | From rest with the kite at 12: dive it and keep it working | Seconds to planing, share of the next 20 s spent planing, take-offs nobody asked for |
| hands-off 30 s | Start riding, touch nothing | Share of the time planing, speed at the end, where the kite ended up (12 since 2026-12-06: a centred bar flies the kite back there) |
| steer held 30 s | Start riding, hold 0.15 of the bar towards the kite's side and nothing else | The same numbers, and the kite's elevation |
| cruise +0 / +20 / -30 deg | Hold a course that many degrees upwind of the beam, working the kite | Planing share, mean speed, velocity made good upwind (negative is downwind), take-offs without a pop, hardest pull |
| edged cruise +0 / +20 / +35 deg | The same courses with the carve stick held towards the wind as far as it takes to keep them (`ECruiseEdge::Hard`) and the kite parked low, 55 to 70 deg, on half the bar; once more at +20 with the bar a quarter in | The same numbers, the share of the stick the course took, where the board points at the end, and the pull: mean, the band it is in nine tenths of the time, and the share of the ride under a quarter of a body weight |
| gusty cruise 120 s | The +0 cruise in the level's gusts | Take-offs without a pop a minute and how high, hardest pull, crashes |
| jump early / peak / late / held | Load the edge, send the kite, pop early in the send, as the upward pull peaks, just after, or not until the kite lifts the rider; bar in | Upward pull and vertical speed at take-off, apex, airtime, distance, mean airspeed over the canopy in the air, landing g, crashes, whether the rider is planing 3 s after landing |
| jump pop only | The one-button pop: the kite left where it flies, the jump button held 0.4 s at cruising speed and let go, no send | The same numbers as the other jumps |
| wave crests | The gusty +0 cruise for 60 s across a sea of waves (`FFeelSea`), with the bar at the middle and with it pulled in and the jump button held (a phone's power stick pulled down) | Take-offs, how far clear of the water a crest threw the board without one, how far under it went |
| jump with loop | The peak jump, then the bar hard over once the climb has run out, until the nose has gone once round | Loops completed, the hardest pull while the loop's bar was over (the yank), height lost between the bar going over and the nose coming round, landing |
| downwind 30 / 45 / 60 deg (`Feel.DownwindKeepsPlaning`) | Settle on a beam reach with a steer of 0.15 held, then hold a course that far below the beam with the carve stick for 30 s, the steer still held (the kite low, at its floor). 20 kn on the 9 m^2 and 16 kn on the 12 m^2, each against the same rig held on a beam reach | Planing share, mean speed, made good upwind, pull, where the kite ended |

A "take-off without a pop" is the board going airborne on a frame where the script did not
release a loaded edge: the kite did it.

## What the targets are for

The owner's direction for the feel, which the targets below follow:

- Arcade first, closer to a skate game than a simulator. The core ride has to be fun before
  lessons or realism details matter; `KiteSurf.School.*` tests are re-tuned to the physics, not
  the other way round.
- The pop is simple and reliable: one input gives a satisfying pop whenever there is speed and
  kite power, and sending the kite turns it into big air.
- The rider is dragged by the kite all the time: a constant, readable pull. Kite loops, on the
  water and in the air, are fast and yank the rider.
- Upwind takes effort (hard edge, kite low and forward); drifting downwind is what happens
  otherwise.
- Nobody flies unless they popped or sent the kite.

## Baseline and targets

Default rig (20 kn, 9 m^2 loop kite). `e8990ab` is the last commit before the physics rework
(PR 45), `13f8e13` is PR 45, `b7f9ac6` is PR 71 (rework phase 2), `b2a8834` is main when the
benchmark landed. The old commits were measured by building the same harness against them
(the `FEEL_*` macros at the top of `FeelBench.h` cover the APIs they lack).

| Measure | e8990ab | 13f8e13 | b7f9ac6 | b2a8834 (main) | Floor in the test | Target |
| --- | --- | --- | --- | --- | --- | --- |
| Bar-to-kite latency, s | 0.05 | 0.28 | 0.77 | 0.28 | 0.5 | 0.15 |
| Send: time to 12, s | 3.0 | 3.6 | 3.7 | 3.5 | 5.0 | 2.0 |
| Send: peak rate round the window, deg/s | 61 | 61 | 63 | 63 | none | 90 |
| Water loop, 360 deg, s | 1.75 | 1.70 | 1.60 | 1.80 | 3.0 | 2.0 or less |
| Water start to planing, s | 1.9 | 1.9 | 3.8 | 4.6 | 10 | 3.0 |
| Hands-off 30 s, planing share | 1.00 | 0.25 | 0.23 | 0.22 | none | 1.0 |
| Worked cruise, planing share | 1.00 | 0.97 | 0.83 | 0.96 | 0.8 | 1.0 |
| Cruise +20 deg, made good upwind, m/s | +1.5 | -4.2 | -3.6 | -4.6 | none | above 0 |
| Take-offs without a pop a minute, gusts (seed 1 / 2) | 0 / 0 | 0.5 / 0.5 | 1.5 / 3.0 | 2.5 / 4.0 | 10 | 0 |
| Jump popped at the peak: apex, m | 7.8 | 7.4 | 2.3 | 2.5 | 1.0 | 6 |
| Jump popped at the peak: airtime, s | 2.9 | 2.9 | 2.3 | 1.6 | 0.8 | 3.5 |
| Mean kite airspeed in the air, m/s | 9 | 10 | 14 | 10 | none | 15 |
| Rides away 3 s after landing | yes | no | no | no | none | yes |
| Loops completed in the loop jump | 0 | 0 | 0 | 0 | none | 1 |
| Pull with the loop's bar over in the air, BW | not measured | not measured | not measured | 0.5 | none | 3 |
| Water loop peak pull, BW | 3.4 | 3.4 | 4.2 | 3.8 | none | 3 to 4.5, without leaving the water unasked |
| One-button pop, no send: apex, m / airtime, s | not measured | not measured | not measured | 1.3 / 1.2 | leaves the water, landed | 1.5 to 2 / 1.2, rides away |
| Cruise -30 deg (bearing away), made good upwind, m/s | -4.0 | -4.4 | -3.6 | -3.1 | none | below -2: drifting downwind is the default |

Across the wind range on main (`b2a8834`):

| Rig | Latency, s | To 12, s | Water loop | Water start, s | Hands-off planing | Take-offs without a pop a minute | Peak jump apex / airtime |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 12 kn, 17 m^2 Boost | 0.35 | 3.4 | kite crashes (3.57 s since the light-wind loops) | 4.7 | 0.32 | 0 / 0 | 2.1 m / 1.5 s |
| 18 kn, 10 m^2 | 0.28 | 3.4 | 2.05 s | 4.9 | 0.22 | 2.0 / 2.0 | 2.5 m / 1.6 s |
| 20 kn, 9 m^2 | 0.28 | 3.5 | 1.80 s | 4.6 | 0.22 | 2.5 / 4.0 | 2.5 m / 1.6 s |
| 25 kn, 7 m^2 | 0.32 | 2.1 | 1.72 s | 3.7 | 0.20 | 4.0 / 6.5 | 3.6 m / 3.0 s (lifted before the pop) |
| 35 kn, 5 m^2 | 0.27 | 2.2 | 1.47 s | 1.7 | 0.18 | 5.0 / 6.0 | 4.1 m / 2.8 s (lifted before the pop) |

Reading the history:

- `e8990ab` jumped high but was not a better simulation: the take-off was a 10 m/s kick from an
  edge-release impulse, the kite sat stalled for the flight and there was no landing g. What it
  had right, and what main has lost, is in the table: the board kept planing with the bar left
  alone, nothing left the water without a pop, the water start took 2 s and the kite answered at once.
- The targets are for an arcade-leaning big air game and are *estimates*: starting points for
  tuning, to be argued with by anyone holding the controller.

## Progress: no lofts, reliable pop (workstream B)

What changed in the board (`docs/jumping.md`, `docs/movement.md`): a standing rider leaves the water
only when the lines pull up harder than 1.5 body weights plus one and a half times their pull along
the water (`LiftoffWeightFactor`, `EdgeHoldPerBodyWeight`), and until then the legs hold the board
on it, through wave crests too; a pop gives 0.2 s of the edge's load as an impulse, remembered for
0.3 s (`EdgeReleaseSeconds`, `EdgeLoadMemorySeconds`), and more from a fast board (`PopSpeedBonus`);
a loaded edge torn free by the lines lets go the same way; and letting go of the button up to
0.25 s after a lift-off still pops (`LatePopSeconds`). All numbers under `-nullrhi`, same harness.

| Measure | main (`b2a8834`) | With workstream B | Floor in the test | Target |
| --- | --- | --- | --- | --- |
| Take-offs without a pop a minute, gusts, seed 1 / 2: 18 kn, 10 m^2 | 1.5 / 2.0 | 0 / 0 | 0 | 0 |
| 20 kn, 9 m^2 | 5.0 / 4.0 | 0 / 0 | 0 | 0 |
| 25 kn, 7 m^2 | 5.0 / 5.5 | 0 / 0 | 0 | 0 |
| 35 kn, 5 m^2 | 5.5 / 4.5 | 0 / 0 | 0 | 1 or less |
| 30 kn, 9 m^2 | 6.0 / 3.5 | 0 / 0 | 0 | 0 |
| Take-offs in a water start, 18 / 20 / 25 / 35 kn and 30 kn on the 9 m^2 | 2 / 2 / 3 / 1 / 1 | 0 everywhere | 0 (20 kn) | 0 |
| Water start to planing, 20 kn, s | 4.6 | 2.4 | 3.0 | 3.0 |
| Take-offs off wave crests in 60 s, 20 and 30 kn on the 9 m^2, open-water and storm seas, bar at the middle and bar in | not measured | 0 in all eight; the board at most 54 cm clear of the water (30 kn, storm sea) | 0, 60 cm | 0 |
| One-button pop, 20 kn: apex, m / airtime, s | 1.3 / 1.2 | 2.0 / 1.6 | 1.5 to 2.5 / 1.2 | 1.5 to 2 / 1.2, rides away |
| One-button pop, 30 kn on the 9 m^2 | 3.2 / 3.6 | 4.8 / 4.7 | none | |
| Rides away 3 s after the one-button pop, hands off (20 kn) | no, 4.9 kn | no, 4.7 kn | none | yes |
| Jump popped at the peak, 20 kn: apex, m / airtime, s | 2.5 / 1.6 | 5.2 / 2.3 | 4.0 / 1.8 | 6 / 3.5 |
| The same popped early / late / never, m | 1.6 / 2.4 / 1.4 | 2.7 / 4.9 / 2.5 | 2.0 each | |
| Jump in 30 kn on the 9 m^2, any timing, m / s | 1.8 / 2.0 (torn off the edge with nothing) | 13.8 / 5.9, landed at 8.0 g | 8.0 m each | over 5 m without exact timing |
| Jump popped at the peak, 18 / 25 / 35 kn on the size for the wind, m | 2.5 / 3.6 / 4.1 | 5.0 / 10.4 / 11.1 | none | |

What it moved elsewhere, not aimed at:

- With the rider no longer hopped off the water, the lines load up instead of going light. The
  hardest pull in the gusty cruise went from 1.9 to 2.6 body weights to 5.0 to 5.4 in 20 kn, and it
  reaches the kite's 7.2 from 25 kn; a send in 20 kn peaks at 3.4 (1.75) and gets to 12 in 2.4 s
  (3.5). The +20 deg cruise loses 0.9 m/s to leeward where it lost 4.6, and the worked cruise planes
  1.00 of the time (0.96). The water loop in 30 kn on the 9 m^2 completes where it put the kite in
  the water.
- Sending the kite without the jump button no longer lifts the rider at all (1.0 m in 20 kn, 4.4 m in
  30 kn on the 9 m^2 before). Flying is asked for with the button.
- Bigger jumps land harder, and the descent has not changed: 7.4 g from the 5.2 m jump (4.6 g from
  2.5 m), 8.0 g from 10 to 14 m, and the loop jumps in 25 to 35 kn and the never-released jump in
  35 kn (14.3 m) are crashes at 10 to 13 g. The landing, the kite in the air and the ride-away are
  workstream C's.
- Hands off, the rider still stops after any jump or none (planing share 0.22): the kite drifting to
  12 is workstream A's, and the one-button pop's ride-away waits on it (done: see workstream A below).

## Progress: the kite answers and holds (workstream A)

What changed in the kite (`UKiteComponent`): the bar reaches the kite in 0.04 s (0.15 s), and the
steering loses nothing from the bar right in down to its middle (`FullSteeringSheet` 0.5), where a
player's bar rests; only past the middle does it soften, to 0.7 of the turn rate and 0.14 s right
out (0.45 and 0.45 s over the whole throw before). The nose follows the bar faster (`TurnResponse`
14, from 9). A turn that points the nose down counts at least 8 m/s of air (`MinSteeringFlowMS`),
so a slow or depowered kite still turns into its dive. A centred bar holds the kite at its clock
(`bParkHoldAssist` on by default) instead of letting it climb to 12, and after a landing brings it
back down to the riding clock on the side of travel (`LandingParkClockDeg` 55). On the water only a
firm bar towards the kite's own side loops it (`WaterLoopFullBarThreshold` 0.85); a part bar lowers
it. All numbers under `-nullrhi`, same harness; "before" is main with workstream B (`e8b696f`) for
the rows that workstream B's table has, and `b2a8834` otherwise.

| Measure | Before | With workstream A | Floor in the test | Target |
| --- | --- | --- | --- | --- |
| Bar-to-kite latency, 20 kn, bar at the middle, s | 0.28 | 0.08 | 0.15 | 0.15 |
| The same in 30 kn on the 9 m^2, s | 0.27 | 0.07 | 0.15 | 0.15 |
| Send 10 to 12, 20 kn, bar at the middle, s | 3.5 (2.4 with workstream B) | 1.50 | 2.0 | 2.0 |
| The same in 30 kn on the 9 m^2, s | not measured | 1.02 | 2.0 | 2.0 |
| Send: peak rate round the window, 20 / 30 kn, deg/s | 63 / not measured | 78 / 119 | none | 90 |
| Turn-rate scale and dead time, bar in / middle / out | 1.00, 0.15 s / 0.73, 0.225 s / 0.45, 0.45 s | 1.00, 0.04 s / 1.00, 0.04 s / 0.70, 0.14 s | middle at least 0.9 of bar in, no more dead time; out at least 0.7 | middle as bar in |
| Peak nose turn rate in a send, bar in / middle / out, 20 kn, deg/s | not measured | 198 / 204 / 139 | middle at least 0.9 of bar in | |
| The same in 30 kn on the 9 m^2, deg/s | not measured | 241 / 233 / 183 | middle at least 0.9 of bar in | |
| Send to 12 with the bar in / middle / out, 20 kn, s | not measured | 1.83 / 1.50 / 2.02 | middle 2.0 | |
| The same in 30 kn on the 9 m^2, s | not measured | 1.22 / 1.02 / 1.48 | middle 2.0 | |
| Hands-off 30 s, planing share, 20 kn | 0.22 | 1.00, ending at 13.5 kn with the kite at clock 66 | 0.95 | 1.0 |
| The same at 12 kn on 17 m^2 / 18 / 25 / 35 kn and 30 kn on the 9 m^2 | 0.32 / 0.22 / 0.20 / 0.18 / not measured | 0.94 / 1.00 / 1.00 / 1.00 / 1.00 | none | 1.0 |
| Water loop, 360 deg, 20 kn, s | 1.80 | 1.77 | 2.2 | 2.0 or less |
| Water start to planing, 12 kn on 17 m^2 / 18 / 20 / 25 / 35 kn and 30 kn on the 9 m^2, s | 4.7 / 2.6 / 2.4 / 1.9 / 1.1 / 1.3 | 3.4 / 2.2 / 2.0 / 1.5 / 0.9 / 0.9, planing 0.96 to 1.00 of the 20 s after | 3.0 (20 kn) | 3.0 |
| One-button pop, 20 kn: apex, m / airtime, s | 2.0 / 1.6 | 1.6 / 1.2 | 1.5 to 2.5 / 1.1 | 1.5 to 2 / 1.2, rides away |
| Rides away 3 s after the one-button pop, hands off (20 kn) | no, 4.7 kn | yes, 12.9 kn | yes, 10 kn | yes |
| Cruise +20 deg, made good upwind, 20 kn, m/s | -0.9 | +2.2 | none | above 0 |
| Jump popped early / at the peak / late / never, 20 kn, m | 2.7 / 5.2 / 5.0 / 2.5 | 7.9 / 5.9 / 4.3 / 1.8 | 2.0 each that lets go, 1.5 never | |
| Jump in 30 kn on the 9 m^2, any timing | 13.8 m, landed at 8.0 g | 13.9 m, a crash at 10.6 g | 8.0 m; the landing not asserted | landed |

What it moved elsewhere, not aimed at:

- The one-button pop is lower and shorter (1.6 m and 1.2 s, from 2.0 m and 1.6 s): the kite used to
  climb towards 12 through the pop and add its lift, and then left the rider stopped under it. It
  now stays where it pulls, so the pop is the board's and the rider rides away.
- A send reaches 12 in 1.5 s, so the timing of the pop matters more: let go early it is 7.9 m and
  4.2 s, at the peak of the pull 5.9 m, late 4.3 m, and a button never let go finds the kite already
  down the far side and gets the one-button pop (1.8 m).
- The sent jumps still do not ride away (4.9 kn three seconds after the 5.9 m jump): they land at 7
  to 8.4 g with the kite on the far side of the window, and the landing hold has 87 deg of clock to
  bring it back through. The 30 kn jump on the 9 m^2 now lands at 10.6 g, over the crash line. The
  descent, the kite in the air and the landing are workstream C's.
- In the storm sea in 30 kn with the bar at the middle the worked board runs at 25 to 30 kn and
  skims from crest to crest, up to 1.4 m clear of the troughs without a take-off or a crash (0.5 m
  before, at a slower ride); every other sea and bar stays under 0.35 m. The board's speed on a
  powered kite is the edge's to hold: workstream D.
- The water start's hands in the harness now dive the kite and keep it between 50 and 65 on the
  clock (35 to 60 before). While a centred bar let the kite climb, every climb was followed by
  another dive and that kept the board going; a kite left at 36 now stays there, too high to keep a
  board planing (with the old band the 20 kn start planed in 2.3 s and then fell off the plane, and
  the 18 kn start never held it). A player has to bring the kite down to ride: the hold does not do
  it for them, except after a landing.
- The 12 kn water loop on the 17 m^2 still puts the kite in the water (done: "Progress: light-wind loops").

The scripted rides that were calibrated on the old steering, on the 10.7 m timed jump or on the
kite lifting a standing rider flew the old physics through `Tests/Legacy*.h` until workstream E
re-tuned them (below); those pins are gone.

## Progress: big air and air loops (workstream C)

What changed in the kite with the rider in the air (`UKiteComponent`; the pawn tells it the rider's
height, `SetRiderHeightAboveWaterCm`):

- **It flies all the way through the jump.** Hooked in and off the water, the rider's hands ease
  the bar as the canopy nears the stall (`AirStallGuardMarginDeg` 3, kept on for 3 s after the
  landing). Before, the bar pulled in at the pop stalled the kite the send had slowed, at 40 to 50
  deg and 0.2 body weights, from the pop to the water.
- **A centred bar holds it a little in front, over the rider's head.** With speed across the wind
  at take-off the hold's point is 25 deg forward of straight up in the true wind's frame
  (`AirHoldForwardDeg`), leaning upwind as the rider drifts downwind (`AirDriftBrakeDegPerMS`), and
  the nose is kept forward and upwind there (`AirGlideUpwindDeg`). Under a falling rider the kite
  glides the way its nose points and tows them; held at 12 in the felt wind it towed them downwind
  to the wind's own speed and past it.
- **It is brought forward and down before the water** (the landing approach,
  `LandingApproachSeconds` 1.4): to the riding clock on the side of travel, 50 deg inside the
  window (`LandingApproachDepthDeg`). The dive carries the rider in and the kite is pulling as the
  board touches. A hop shorter than that never sends the kite up at all.
- **A loop in the air turns in time and has wind to fly in.** It turns at least as fast as in
  18 m/s of air (`AirLoopMinSteeringFlowMS`), and flies in the true wind plus half the rider's
  drift downwind (`AirLoopDriftWindShare` 0.5). The second is an arcade assist and not physics: see
  below.

All numbers under `-nullrhi`, same harness; "before" is main with workstreams A and B (`3c04446`),
"with workstream C" is on main with workstream D as well (`c30e5ff`), which moved these rows by
0.1 or 0.2 at most.

| Measure | Before | With workstream C | Floor in the test | Target |
| --- | --- | --- | --- | --- |
| Jump popped at the peak, 20 kn: apex, m / airtime, s | 5.9 / 2.4 | 5.9 / 3.2 | 4.7 / 2.6 | 6 / 3.5 |
| The same popped early / late, m / s | 7.9 / 4.2, 4.3 / 2.0 | 7.6 / 4.2, 4.0 / 2.5 | 2.0 m each | |
| Landing of the 20 kn jump, early / peak / late, g | 4.9 / 8.4 / 7.0 | 5.2 / 3.9 / 2.6 | 6.0 each | 6 or less |
| Rides away 3 s after it, hands off, early / peak / late, kn | no: 0.9 / 4.9 / 6.2 | yes: 8.9 / 8.2 / 8.5, planing | planing, 6.5 | yes, at the cruise (13) |
| Mean air over the canopy in the peak jump, m/s | 9 | 13 | 10.4 | 15 |
| Jump in 30 kn on the 9 m^2, any timing | 13.9 m, 6.0 s, a crash at 10.6 g | 13.3 m, 6.4 s, landed at 4.4 g, rides away at 15.4 kn | 8.0 m, landed, 6.0 g, planing at 6.5 kn | landed under 6 g |
| Loop jump, 20 kn: loops / hardest pull in the loop, BW | 0 / 0.62 | 1 / 1.61 | 1 / 1.3 | 1 / 3 |
| Its landing, g / rides away, kn | 9.9 / yes, 13.3 | 6.0 / yes, 9.4 | 7.2 / planing, 7.5 | 6 or less / yes |
| Loop jump, 30 kn on the 9 m^2: loops / pull, BW | 0 / 1.23 | 1 / 2.78 | 1 / 2.0 | 1 / 3 |
| Its landing, g / rides away, kn | a crash at 13.3 | 3.6 / yes, 10.9 | 6.0 / planing, 8.5 | 6 or less / yes |
| Jump popped at the peak, 18 / 25 / 35 kn on the size for the wind: m, landing g, rides away | 5.1 m 7.6 g no / 9.1 m 6.6 g no / 13.5 m, a crash at 11.4 g | 5.0 m 3.1 g yes / 8.8 m 6.2 g yes / 12.8 m 7.9 g yes | none | |
| Loop jump, 18 / 25 / 35 kn: loops, pull BW, landing g | 0, 0.61, 8.5 / 0, 0.82, a crash at 11.8 / 1, 0.72, a crash at 12.2 | 0, 1.00, 6.9 / 1, 1.26, 6.5 / 1, 3.03, 5.9 | none | |
| One-button pop, 20 kn: apex, m / airtime, s / rides away, kn | 1.6 / 1.2 / 12.9 | 1.6 / 1.2 / 12.2 | as before | |

What it does not reach, and why:

- **The loop's pull is 1.6 body weights in 20 kn, not 3, and the kite is not at 15 m/s through
  it.** A rider in the air has nothing to hold against, so by the top of a jump the kite's pull has
  them drifting downwind at half the wind's speed or more (5.7 m/s of the 10.3 at the apex of the
  20 kn jump, 8 m/s by the landing). A loop then flies in what wind is left:
  with none of the drift given back it pulls 0.7 body weights, with all of it the pull is not
  bounded (7.2 body weights, the kite's limit, and thrown riders and a kite in the water in 30 kn).
  Half is where both winds complete the loop and land it. A real yank at 20 kn needs the rider not
  to be dragged downwind through the first half of the jump, which is the send flying the kite 45
  deg deep in the window before the pop: the steering's and the pop's, not the airborne kite's.
- **Airtime is 3.2 s against 3.5.** The approach that makes the ride-away costs 0.2 to 0.3 s of
  hang: with it begun later (1.0 s) the jump is 3.6 s long and the rider stops after it.
- **The ride-away is 8 kn, not the 13 kn cruise.** The rider lands drifting downwind at 6 to 8 m/s
  with little speed across; the kite is in front and pulling but the board takes more than 3 s to
  come back up to the cruise with nobody steering it.
- **18 kn and the 17 m^2 in 12 kn do not complete the loop** (the jumps there are 2.4 and 2.2 s
  long), and the 35 kn jump on a 5 m^2 lands at 7.9 g.
- **Storm winds.** In 60 and 90 kn (`KiteSurf.Wind.StormIsRideable`) the jump with the bar centred
  ends in a crash landing at 50 kn over the water (60 kn: 10.8 g), and with the approach's kite
  low in front of that crash the kite goes into the water too. A rider who keeps the kite at 12 by
  hand through the last 12 m lands the same jumps at 5 to 7 g and rides away, which is what that
  test now flies (workstream E, below). Fixed in part 3, below: the storm approach is a flare.

`KiteSurf.Trick.HookedPopFloatsMore` no longer asks the hooked kite to drift up through a hop, and
`KiteSurf.Physics.AirborneLoopYanks` holds the 30 kn loop's 1.6 body weights (0.9 before). The
tests that flew the kite in the air as it was before this change (`Tests/LegacyAirKite.h`) were
re-tuned by workstream E.
## Progress: constant pull, upwind as a skill (workstream D)

What changed (`UBoardMovementComponent`, `docs/movement.md`):

- **The relaxed stance** (`bRelaxedStance`, on for a player's ride and for this benchmark, off for
  a bare component and during a kite school lesson). A rider planing in the harness with the carve
  stick left alone is dragged round by the kite at 6 deg/s until the board points 8 deg below a
  beam reach, and runs off downwind at about 1 m/s. The stick held towards the wind keeps a course
  (0.08 of it holds +20 deg), and half the stick either way takes the board over completely. Before,
  a board pointed 20 deg upwind and left alone made 2.2 m/s against the wind for nothing.
- **The load is edging.** With the jump button held the drag-round stops and the crouch brings the
  board back up to the beam reach at up to 40 deg/s (`LoadedLuffRateDegPerS`), never past it, so
  the one-button pop from the relaxed course loads the edge as it did from a held one.
- **A board barely planing keeps its course**: the drag-round fades out below the planing hump's
  speed (none under 9.3 kn on the twin-tip).

The cruise rows now ride relaxed, so "cruise +20" is a board pointed upwind and left alone, and the
new "edged cruise" rows are the rider holding the edge with the kite low. Before is main at
`3c04446` (workstreams A and B merged), measured with the same harness and the stance off.

| Measure | Before | With workstream D | Floor in the test | Target |
| --- | --- | --- | --- | --- |
| Cruise +20 deg, edge held hard, kite low: made good upwind, 20 kn, m/s | +2.25 (with or without the edge) | +2.21, at 12.9 kn, 0.08 of the stick | +1.8 | +1 or more |
| The same pointed +20 and left alone, m/s | +2.23 | -0.73 over 30 s (-0.65 with the kite low); ends pointing -8 deg | -0.5 | below 0: upwind takes the edge |
| Cruise +0 left alone, m/s | 0.00 | -0.99 | none | below 0 |
| Cruise -30 deg, m/s | -3.00 | -3.00 | -2.4 | -2 or lower |
| Worked cruise, planing share, 20 kn | 1.00 | 1.00 | 0.95 | 1.0 |
| Pull on the worked cruise, stick alone, BW (mean; nine tenths of the time) | 0.56 (0.47 to 0.62) | 0.48 (0.41 to 0.53) | 0.4; 0.35 | 0.6 to 1.2 |
| Pull with the edge held on a beam reach, kite worked, BW | 0.56 (the same ride) | 0.55 (0.47 to 0.61) | 0.5; 0.35 | 0.6 to 1.2 |
| Pull with the edge held, kite parked low: +0 / +20 deg, BW | 0.44 / 0.57 | 0.44 / 0.57 | 0.4 (+0) | 0.6 to 1.2 |
| Share of any of those rides under 0.25 BW | 0.00 | 0.00 | 0.05 | 0 |
| Water loop, 360 deg, 20 kn: s / peak pull, BW | 1.77 / 3.22 | 1.87 / 2.96 from the relaxed course, on the water throughout | 2.2 | 1.8 or less at 3 to 4.5 |
| Water start to planing, 20 kn, s | 2.0 | 2.0 | 2.5 | 3.0 |
| 12 kn Boost (17 m^2) water loop | kite in the water | kite in the water | none | completes |
| One-button pop, 20 kn: apex, m / airtime, s | 1.6 / 1.2 | 1.6 / 1.2 (1.5 / 1.1 before the load brought the board up) | 1.5 to 2.5 / 1.1 | 1.5 to 2 / 1.2 |
| Jump popped early / at the peak / late, 20 kn, m | 7.9 / 5.9 / 4.3 | 7.8 / 5.8 / 4.0 | 2.0 each | |
| Bar-to-kite latency / send 10 to 12, 20 kn, s | 0.08 / 1.50 | 0.08 / 1.58 | 0.15 / 2.0 | 0.15 / 2.0 |

The same on the 9 m^2 in 30 kn:

| Measure | Before | With workstream D |
| --- | --- | --- |
| Cruise +20 deg, edge held hard, kite low, m/s upwind | +3.84 | +3.77, at 22.7 kn |
| The same left alone, m/s | +3.69 | -1.31, ends pointing -8 deg |
| Cruise -30 deg, m/s | -5.27 | -5.27 |
| Worked cruise: planing share / pull, BW | 1.00 / 1.14 | 1.00 / 0.98 (0.94 to 0.97) |
| Pull with the edge held, kite low: +0 / +20 deg, BW | 1.07 / 1.38 | 1.06 / 1.38 |
| Water loop: s / peak pull, BW | 1.25 / 6.85 | 1.33 / 6.45 |
| Water start to planing, s | 0.9 | 0.9 |
| Take-offs without a pop a minute, gusts, seed 1 / 2 | 0 / 0 | 0 / 0 |
| Storm sea, bar at the middle: most the board was clear of the water, cm | 142 | 136 |

What is not reached, and why:

- **The pull is 0.44 to 0.57 body weights at 20 kn, not 0.6.** It is what the board resists, so it
  falls when the rider runs off (0.48) and rises pointing up (0.57 at +20). The lever on the kite's
  side is its power at the bar's middle. A trim knee there (the bar's middle at -4.4 deg instead of
  the straight line's -5.9) gave 0.63 with the edge held and a 6.5 m jump landed at 3.6 g, but it
  stalls the 17 m^2 in 12 kn (water start 3.4 s to never; 13 s at -5.2) and the storm sea's
  skimming got worse, so it is not in. On an iPhone the bar rests at 0.7, where the pull is higher
  than these rows; the 30 kn rig is inside the band (0.98 to 1.38).
- **The water loop from the relaxed course is 1.87 s at 2.96 BW** (1.77 s and 3.22 BW with the
  course held, as before): running 8 deg off the wind the kite has a little less apparent wind.
- **The 12 kn water loop still puts the 17 m^2 in the water**, and hands off in 12 kn the board
  now planes 0.69 of 30 s (0.94): dragged to the relaxed course at the start, it has less apparent
  wind than it needs and nothing points it back up. A light-wind rider has to hold the edge.
- **The storm sea in 30 kn** still skims crest to crest. The measure is chaotic (135 to 210 cm
  across half a degree of trim or 2 deg of relaxed course), the board is as heavy there as one with
  no kite, and only its speed (22 kn) would change it. The floor is unchanged at 1.7 m.
- The kite school rides with the stance off (`ALessonDirector::ApplySetup`): the lessons were
  written for a board that holds its course, and the upwind lesson (A4) should teach the held edge.
  Workstream E, part 2.

## Progress: lessons and tricks on the new physics (workstream E, part 1)

Every test now flies the physics the game ships: `Tests/LegacySteering.h`, `LegacyPop.h` and
`LegacyAirKite.h` are deleted. Each pinned test was run without its pin and then either its script
was re-timed, or the lesson's or trick's threshold was re-tuned, where a competent ride on the
current physics could no longer meet it. No kite or board tunable changed and the floors of
`KiteSurf.Feel.*` are untouched. All under `-nullrhi`.

Thresholds re-tuned (lesson and trick code):

| Threshold | Before | Now | Why |
| --- | --- | --- | --- |
| B2 "Small jump", jump height (`LessonCatalog.cpp`, `B2MaxHeightM`) | 1 to 2 m | 1 to 4 m | The slow send popped at the top lands 2.8 to 3.2 m in 14 kn (1.6 to 1.7 m before the pop of workstream B): 17 competent jumps in 200 s and none counted. Now five in a row at 66 s |
| Raley, body tilt from upright (`FRaleyRecognizerSettings::RaleyMinTiltDeg`) | 60 deg | 45 deg | The arms-out unhooked pop swings to 50 deg in 16 kn on a 12 m^2 and 53 deg in 20 kn on the 9 m^2 (62 deg before): the harder pop leaves the lines less to swing the body with. Hooked in it is 12 to 14 deg, unhooked with the bar at the middle 19 deg |
| Unhooked grip limit (`FBarTunables::GripLimitBW`) | 1.3 BW for 0.15 s | 1.6 BW for 0.15 s | The low-parked kite catches an unhooked rider in the last 0.2 s of a 2.4 m pop in 20 kn with 1.44 BW, over 1.3 for 0.154 s: the pass on a ride lost the bar 26 cm above the water at 60 frames a second and kept it at 30 |

Scripts re-timed (tests only):

- **The timed jump in 30 kn** (send, release 0.6 s after the kite answers) now leaves the water at
  12.7 m/s with the kite still 41 deg round on the riding side, and is 16.2 m and 6.4 s where it was
  10.7 m and 3.3 s. A loop begun 0.5 s into that climb goes slack half way round (the rider out-climbs
  the kite) and never completes. The loop tests (`KiteSurf.Kite.AirContraLoopIsContra`,
  `KiteSurf.Trick.TrackerNamesKiteLoop`) start theirs as the climb runs out, as this benchmark's
  loop jump does: both ways round complete in 1.2 to 1.3 s and land at 5.0 to 5.5 g. From the apex
  the kite is over the rider and the loop stays high, so the contra test's loops are heli loops, and
  it checks the contra flag and not the kind. The S-loop (`AirReverseMakesSLoop`) starts sinking
  2 m/s: begun at the apex or before, one of its two orders crashes at 14 g.
- **Landing grades.** The 30 kn jump crouched with the bar centred is Stomped at 3.8 g (the landing
  approach), where it was Clean at 4.8 g. The dive by hand that used to soften it (B3's dive on a
  big jump) takes the kite off the approach and lands at 4.6 g, Clean:
  `KiteSurf.Trick.DivedBigAirStomps` is now `BigAirStompsDivedOrNot` and asks for a stomp with the
  bar centred and a clean landing dived.
- **Storm.** `KiteSurf.Wind.StormIsRideable` and `KiteSurf.Trick.StormLandingStaysHot` keep the
  kite at 12 by hand on the way down (a bar that is not centred is the rider's, so there is no
  approach): 60 kn lands at 6.0 g and 90 kn at 4.9 g and both ride away, which the storm test now
  asserts; held up from the apex the 60 kn landing is 8.4 g, Sketchy and too hard, the trick test's
  case. With the bar centred the same jumps are still 10.8 and 11.7 g crashes.
- **Flying is asked for with the button.** `KiteSurf.Ride.KiteLiftsRiderOff` and the lift-off half
  of `KiteSurf.Trick.TakeoffEventsCountAndPop` sent the kite with the bar alone and expected it to
  pluck a standing rider off. It no longer does (workstream B). They now check that it does not,
  and that the same send with the jump button held lifts the rider (8.2 m in 26 kn, landed at
  2.2 g; in 30 kn the loaded edge is torn free, a take-off that is not a pop).
- **`KiteSurf.Kite.ComesDownToRideAfterALanding`** (since 2026-12-06 `ParksAtTwelveAfterALanding`: the kite parks at 12 after a landing, and comes down only under the school's auto-park): a second in the air leaves the kite at clock
  24, the hold's 25 deg forward, and not at 12 (limits 30 and, with the landing clock off, 45).
- **Kite school mistake rides.** B5's "Pop harder to kill your speed" is a hard send popped at
  once (33 deg): held to 45 deg the send now takes the board down to 2.1 m/s first, under B5's
  2.5. A7's "The kite left the power too soon" is the kite flown across with a third of the bar
  (2.5 s ahead of the board): with 0.6 of the bar it now leads by 0.3 to 1.3 s, inside A7's 1.5.
  `DirectorPassesB2`, `RideA7`'s good ride and the other lessons needed nothing.

What it found and did not fix (part 2, or the physics):

- **A7 is still not passable** (fixed in part 3, below), though closer: the carving transitions are off the plane for 0.6
  to 3.5 s of the 4 s round the tack change (2.6 to 3.9 s before the epic) and the pass allows
  0.1 s. The best steady ride found (a full bar across, the board carved hard) is 1.3 s every
  turn. The threshold is the owner's to move.
- **The landing approach in storm winds** (fixed in part 3, below) (60 kn and over) puts the kite low in front of a
  50 kn touchdown: a crash with the bar centred, and at 60 kn the kite in the water.
- **A loop begun in the climb of a big jump** goes slack and stalls half way round. Megaloops are
  thrown on the way up; this one is the kite's (lines slack while the rider out-climbs it). Fixed in
  part 2, below.
- **An overpowered unhooked pop** (30 kn on the 9 m^2; the grip is fixed in part 3, below) still loses the bar: 85 deg of swing, a
  crash. In 14 kn on a 12 m^2 the swing is 24 deg and there is no raley.
- B2 still asks for five in a row (three, not in a row, since part 3), and the lessons still ride
  with the relaxed stance off (A4).

## Progress: a loop thrown on the way up (workstream E, part 2)

A player loops when they like, and a megaloop is thrown in the climb. What went wrong there was
not the loop but what it does to the rider: the yank swings the board's speed across the wind
round into drift downwind (12 m/s across at the take-off in 30 kn becomes 17.5 m/s downwind, in a
15.4 m/s wind; 14.3 m/s in the 10.3 m/s of 20 kn). The kite is then in less than no wind. In 30 kn
its lines went slack half way round, a slack kite stops turning, and it hung level with the rider
until the water; in 20 kn the loop came round and then nothing held the rider up from 7 m.

What changed in the kite (`UKiteComponent`), all of it arcade assist and none of it physics, on
top of `AirLoopDriftWindShare`:

- **The loop never feels the rider drifting faster than 0.35 of the wind**
  (`AirLoopMaxFeltDriftShare`). Below that drift it is the half share as before.
- **It keeps that wind, fading out, after the loop: the catch** (`AirLoopCatchWindM` 21, the
  distance the wind blows meanwhile: 2.0 s in 20 kn, 1.4 s in 30 kn). The kite has air to climb
  back over the rider and hold them.
- **A loop in the air is flown on through slack lines**: the nose keeps turning and the canopy
  keeps its shape, so it takes the slack back up.

`KiteSurf.Physics.AirLoopFromClimbCompletes` flies the 9 m^2 in 20 and 30 kn, popped early and at
the peak, the bar hard over 0.3 and 0.6 s after the take-off whatever the climb (4.8 to 9.1 m/s up
at that moment), with the send and against it, and let go when the nose is round: 16 loops, 12 of
them different (in 30 kn the edge is torn free before either pop). All under `-nullrhi`; before is
main at `a3d9af8`.

| Measure | Before | With the catch | Floor in the test | Target |
| --- | --- | --- | --- | --- |
| Loops from the climb, 20 kn: come round / crash landings, of 8 | 8 / 7, at 10.7 to 17.1 g (the eighth landed at 8.8 g) | 8 / 0, landed at 2.9 to 9.4 g | 8 / 0 | all landed |
| Their hardest pull, BW | 0.97 to 1.74 | 1.64 to 2.75 | 1.3 | 3 |
| Ridden away from, of 8 | 1 | 8, at 8.5 to 14.1 kn | 8 planing | all |
| Loops from the climb, 30 kn on the 9 m^2: come round / crash landings / kite in the water, of 8 | 0 / 8 / 4, lines slack 1.8 to 2.6 s, 10.5 to 30.5 g | 8 / 0 / 0, landed at 5.1 to 6.4 g | 8 / 0 / 0 | all landed |
| Their hardest pull, BW | 2.37 to 3.54 | 2.86 to 7.2 (the kite's limit, against the send) | 2.3 | 3 |
| Ridden away from, of 8 | 4 (after the crash) | 8, at 16.1 to 22.1 kn | 8 planing | all |
| Loop jump from the apex, 20 kn (`Feel.AirLoopCompletes`): pull, BW / landing, g / rides away, kn | 1.61 / 6.0 / 9.4 | 2.52 / 3.1 / 8.0 | 2.0 / 5.0 / 7.5 (1.3 / 7.2 / 7.5 before) | 3 / 6 or less / yes |
| The same in 30 kn on the 9 m^2 | 2.78 / 3.6 / 10.9 | 5.63 / 4.7 / 19.1 | 4.5 / 6.0 / 8.5 (2.0 / 6.0 / 8.5) | 3 / 6 or less / yes |
| The same looped against the send, 20 kn / 30 kn | 1.55 BW, 9.1 g / no loop, the kite in the water, a crash at 28.3 g | 1.93 BW, 3.0 g / 6.96 BW, 5.8 g | none | |
| 25 kn, 7 m^2: from the apex with and against the send, from the climb with and against, landing g | 6.5 / 8.4 / a crash at 15.2 / a crash at 18.0 | 6.2 / 5.0 / 6.4 / a crash at 12.0 | none | |
| 35 kn, 5 m^2: the same four | 5.9 / a crash at 22.0 / a crash at 12.6 / no loop, the kite in the water | 9.1 / 8.9 / 7.8 / a crash at 17.6 | none | |
| 18 kn, 10 m^2: loops completed in the same four | 0 / 0 / 0 / 1 | 0 / 1 / 0 / 1 | none | 1 |

What it does not reach, and why:

- **The catch is tuned between two failures, and is an estimate.** Shorter than 1.75 s in 20 kn,
  the loop thrown 0.3 s into the early-popped 8 m jump lands as a crash (11.0 g at 1.5 s); it is
  still the hardest landing of the set at 9.4 g. Longer than 1.5 s in 30 kn the loop jump from the
  apex lands at 6.1 g and over (6.9 g at 2 s; kept to the landing, an 8 s flight of 175 m landed at
  8 g), which is why it is a distance of wind and not a time. With the kite also given this wind
  through the landing approach, 20 kn lands at 1.2 to 7.8 g and 30 kn crashes at 10 to 13 g.
- **30 kn against the send pulls 7.2 body weights**, the kite's limit, and lands. It is the
  overpowered rig; nothing bounds the loop's pull there but `MaxLineTensionN`.
- **25 and 35 kn on the size for the wind**: a loop from the climb against the send still crashes
  (12.0 and 17.6 g), and the 35 kn loop jump from the apex lands harder than it did (9.1 g, 5.9
  before), not a crash.
- **18 kn does not complete a loop with the send** from the apex or the climb (the jump is 2.4 s). Done: "Progress: light-wind loops".
- **Two loop tests re-pinned.** `KiteSurf.Physics.AirborneLoopYanks` holds the 30 kn loop from the
  apex at 2.1 body weights (1.6). In `KiteSurf.Kite.AirReverseMakesSLoop` the S-loop in a jump whose
  second half turns towards the side of travel lets the bar go at 150 deg of it and not 190: the
  kite now has air after the bar is centred and the hold carries that half on round (to 348 deg;
  from 190 it came to 360, a whole loop, named "Kiteloop"). A player drawing that S has to let go
  earlier than before.
- `MeasureJump` gained `LoopBelowClimbCmS`, `LoopWay` and a per-frame callback for this; its
  defaults fly what they flew.

## Progress: lessons a phone can pass (workstream E, part 3)

Kite school only: no kite or board tunable changed, and no `KiteSurf.Feel.*` number moved. All
under `-nullrhi`; before is main at `12cf71a`. The detail is in `docs/tutorials.md` 2.1.

| Measure | Before | Now | Checked by |
| --- | --- | --- | --- |
| A7 "Carving transition": a carving turn at speed (kite stick over, board stick downwind 0.3 s later, both held), off the plane in the 4 s round the tack change | 0.0 to 1.8 s in the lesson's 14 kn, turn to turn with the same hands; 0.1 s allowed; the test's ride was A5's slow-down turn, 0.75 to 2.7 s | 0.00 s in 16 kn; 0.5 s allowed; passed at 20 s on the first carved turn | `KiteSurf.School.RideA7` |
| A7 with coarse sticks (kite 0.6 or 1, board 0.6 or 1), the board's stick 0.3 s before to 0.6 s after the kite's: rides that pass, of 11 | 0 | 11, in 19 to 24 s, no failed turn | `KiteSurf.School.CoarseCarvePassesA7` |
| A7, the kite sent 1 s early or the board carved 0.6 s before the kite moves: passes, of 3 / told why | 0 / 1 (no line under 1.5 s of kite lead) | 0 / 3 | the same |
| B2 "Small jump": good jumps asked for | 5 in a row | 3, misses between them cost nothing; the scripted ride passes at 44 s (66 s) | `KiteSurf.School.B2ForgivesAMiss`, `RideB2` |
| Loop jump from the apex, 20 kn, ride-away floor (`Feel.AirLoopCompletes`), kn | 6.5 (measured 8.0) | 7.5, as before part 2 | |

What A7 was: the ride, then the wind, then the criterion. The relaxed stance is not part of it
(the same rides with it on and off are as far off the plane), and the lessons still ride with it
off. A4 still does not teach the held edge.

## Progress: a grip that slips, and storm landings (workstream E, part 3, second half)

Two changes, neither of which moves a `KiteSurf.Feel.*` number (the 20 and 30 kn rigs ride hooked
in and land under 42 kn of wind at the kite). All under `-nullrhi`; before is main at `be53d3e`.

**The unhooked grip slips before it goes.** The bar was lost after 0.15 s over 1.6 body weights,
however little over, and the time was forgotten the moment the load dipped under: on the 9 m^2 in
30 kn that is a gust. Now the slip (`FBarState::OverGripSeconds`) fills with how far over the limit
the load is, at full speed only from `GripHardOverloadFactor` (3) times the limit, 4.8 body weights,
and drains in `GripRecoverSeconds` (0.5 s) once the load is back under: 4.8 BW still takes the bar
in 0.15 s, 3.2 BW in 0.3 s, 2.4 in 0.6 s, 2.0 in 1.2 s, 1.8 in 2.4 s. The buzz in the hands and
the HUD's grip bar already follow the slip, so the warning now comes with time to act on it.

| Unhooked on the 9 m^2 in 30 kn | Before | Now | Checked by |
| --- | --- | --- | --- |
| Riding hands-off for 60 s, gusty wind (two seeds): bar lost at | 14.1 s and 1.2 s | never (peaks 1.69 and 1.68 BW; slip at most 0.04 of the grip) | `KiteSurf.Trick.OverpoweredUnhookedIsRecoverable` |
| Pop with the kite sent, steady wind | bar gone 0.5 s after the pop | bar kept, 9.7 m (the landing is a crash, see below) | the same |
| Pop with the kite sent, gusty wind / pop with the kite parked | | bar kept: 5.6 m and 4.8 m, landed Clean | the same |
| Edge held hard (0.5) and never eased: slip starts / bar lost | 1.0 to 1.2 s, together | 1.05 s / 1.72 s | the same |
| The same, eased 0.3 s after the slip starts | lost before the hands can answer | kept (slip to 0.94 of the grip, then drains) | the same |
| Pop with the kite sent in 20 kn: slip | none | none | the same |
| Timing of the limit itself (4.8 BW 0.15 s; 3.2 BW 0.3 s; just over, 3 s kept; two bursts 0.5 s apart kept) | 0.15 s at any overload | as listed | `KiteSurf.Trick.GripLimitTiming` |

**The storm approach is a flare.** With the bar centred the landing approach dives the kite to 55 deg
forward, 50 deg inside the window. Up to 35 kn that pulls a rider who is drifting slower than the
wind forward onto the board. In 60 kn and over they come down at 50 kn over the water, the dived
kite has nothing left to slow them with, and it is low when they hit. From
`LandingApproachFullWindKnots` (42 kn of true wind at the kite, about 38 at the water) the
approach's point slides back, and from `LandingApproachStormWindKnots` (55 kn) it is
`LandingApproachStormClockDeg` (20 deg behind 12) with no depth: the kite over and behind the head,
pulling up and against the drift to the touchdown.

| Timed jump, bar centred from the pop, crouched landing (3 m^2 at 60 kn, 2 m^2 at 90 kn; 48 jumps, 30 to 90 kn, four release timings) | Before | Now | Checked by |
| --- | --- | --- | --- |
| 30 and 35 kn rows | | identical, to the printed digit | `KiteSurf.Wind.StormLandings` (flare on and off) |
| 45 kn, release 0.45 s, g | 5.4 | 6.1 | sweep, not asserted |
| 50 to 90 kn: landings that crash / kites in the water, of the sweep | 12 / 9 | 0 / 0 | `KiteSurf.Wind.StormLandings` (50, 60, 75, 90 kn x 3 timings: landed, under 7.5 g, kite up, rode away) |
| 50 to 90 kn: landing, g | 10.8 to 15.3 from 55 kn | 3.3 to 6.1 | the same |
| 60 kn, release 0.2 s | 10.8 g, crash, kite in the water | 4.5 to 4.7 g over the timings, rode away | the same, and `KiteSurf.Wind.StormIsRideable`, which flies the bar centred again |
| 90 kn | 11.7 g, crash | 3.9 to 6.1 g, rode away | the same |

The flare reads the true wind at the kite and not the step's wind: a loop in the air has the
rider's drift added to its wind, and a looped 30 kn jump would otherwise read as a storm
(`KiteSurf.Kite.AirReverseMakesSLoop` caught it).

Not fixed here: the sent unhooked pop in steady 30 kn (9.7 m) keeps the bar and then crashes on the
landing; a raley that high is the landing's to solve (solved since: "A high unhooked fall is landed
on the approach" below). The 12 kn / 17 m^2 water loop and the 18 kn
and 12 kn air loops (the list above) are untouched.

## Progress: a centred bar returns to 12 (owner decision, 2026-12-06)

The owner's decision: "it should try to go back to 12 when I centre the phone", and asked where,
everywhere. Like a real kite, a centred bar (inside the 0.05 dead zone) flies the kite back to the
zenith the short way and parks it there, on the water, in the air and after loops; riding powered
is a slight steer held towards the kite's side. This replaces workstream A's hold
(`bParkHoldAssist`, now off by default) and with it the post-landing park-low
(`LandingParkClockDeg` after touchdown, which only ran under the hold).

What changed in the kite: `bParkHoldAssist` false; the return that was already under it is firmer
(`ZenithDriftGain` 1 -> 2 deg of nose lean per deg of clock, `ZenithDriftMaxHeadingDeg` 20 -> 45,
the same as the hold in the air) and leads the kite by `ZenithReturnLeadSeconds` (0.2 s of its own
travel round the clock), which eases the nose off before 12 so a kite coming up fast out of a loop
is caught there. In the air nothing changed: a centred bar already flew the kite overhead. All
numbers under `-nullrhi`, 9 m^2, `KiteSurf.Kite.CentredBarReturnsToTwelve` (`FEEL return` lines);
"before" is the old return (gain 1, 20 deg, no lead) with the hold switched off, since with the
hold on (main's default) the kite never returned at all.

| Bar centred, time until within 10 deg of 12 for good / furthest past 12 | Before, 20 kn | Now, 20 kn | Before, 30 kn | Now, 30 kn | Floor in the test |
| --- | --- | --- | --- | --- | --- |
| Standing, on the water, from clock 65 | 7.65 s / 0 deg | 3.30 s / 0 deg | 4.65 s / 0 deg | 2.20 s / 0 deg | 5.5 s / 5 deg |
| Standing, on the water, from clock 80 (9 or 3 o'clock, at the floor; at 90 the kite is in the water) | not measured (6.27 s from 90, crashed) | 4.15 s / 0 deg | not measured | 2.70 s / 0 deg | 5.5 s / 5 deg |
| Standing, on the water, from clock 30 | 2.97 s / 0 deg | 1.72 s / 0 deg | 1.87 s / 0 deg | 1.17 s / 0 deg | 5.5 s / 5 deg |
| Standing, on the water, a loop let go 300 deg round | 1.37 s / 0 deg | 0.75 s / 0 deg | 0.80 s / 0 deg | 0.55 s / 0 deg | 2.0 s / 5 deg |
| Riding, let go from the riding clock | 4.17 s / 0.2 deg | 1.90 s / 0.4 deg | 2.62 s / 0.7 deg | 1.60 s / 0.6 deg | 5.5 s / 5 deg |
| Riding, a water loop let go 300 deg round, as the kite comes back up | 1.98 s / 0.3 deg | 0.97 s / 0.4 deg | 0.95 s / 0.7 deg | 0.82 s / 0.4 deg | 2.0 s / 5 deg |
| Standing, in the air (unchanged), from clock 65 / 80 / 30 | 3.12 / not measured / 1.58 s, 0 deg | 3.12 / 3.97 / 1.58 s, 0 deg | 1.98 / not measured / 1.02 s, 0 deg | 1.98 / 2.50 / 1.02 s, 0 deg | 5.5 s / 5 deg |
| Standing, in the air (unchanged), a loop let go 300 deg round | 0.47 s / 0 deg | 0.47 s / 0 deg | 0.27 s / 0 deg | 0.27 s / 0 deg | 2.0 s / 5 deg |

Without the lead the firmer return swung 12.0 deg (20 kn) and 15.6 deg (30 kn) past 12 after a
riding water loop (measured at gain 2.5 and 50 deg). "12" is the top of the window the rider
feels: riding at 8 m/s across 20 kn it sits about 18 deg forward of the true wind's 12
(`KiteSurf.Kite.ParksAtTwelveAfterALanding`), and in the air with speed across the hold still
leans 25 deg forward (`AirHoldForwardDeg`).

What it moved, and the floors that changed with it:

| Measure | Before | Now | Floor before | Floor now |
| --- | --- | --- | --- | --- |
| Hands-off 30 s, planing share, 20 kn | 1.00, ending at 13.5 kn with the kite at clock 66 | 0.13, ending at 1.9 kn with the kite at 12 | 0.95 | none: the row asserts the kite parked within 10 deg of 12 and no take-off. The owner's choice |
| The same at 12 kn on 17 m^2 / 18 / 25 / 35 kn and 30 kn on the 9 m^2 | 0.94 / 1.00 / 1.00 / 1.00 / 1.00 | 0.16 / 0.13 / 0.13 / 0.13 / 0.16 | none | none |
| A steer of 0.15 held 30 s, planing share, 20 kn (new row) | not measured | 1.00, mean 14.2 kn, the kite down at its floor (clock 79, elevation 10 deg) | | 0.95 |
| The same at 12 kn on 17 m^2 / 18 / 25 / 35 kn and 30 kn on the 9 m^2 | not measured | 1.00 each, at 9.2 / 13.1 / 16.5 / 21.2 / 24.9 kn, no kite in the water | | none |
| Storm sea, 30 kn, bar at the middle: furthest clear of the water without a take-off, m | 1.4 | 2.15, at the same 23.5 kn | 1.7 | 2.6 |
| `Kite.DriftsToZenithWithBarCentred`: clock 65 to 12, standing in 15 kn on the 12 m^2, s | 11.4 | 5.5 | 8 to 15 | 3 to 8 |
| `Ride.PlanesFromBarMiddleStart`, hands off: planing for, s | over 5 | 4.25 | 5 | 3 |
| `Ride.KeepsPlaningWithoutInput` at 5 s | planing | parked within 10 deg of 12 | planing | parked |
| One-button pop, 20 kn: apex, m / airtime, s / rides away, kn | 1.6 / 1.2 / 12.9 | 1.8 / 1.5 / 13.3 | 1.5 to 2.5 / 1.1 / 10 | unchanged |
| Loop jump from the apex (`Feel.AirLoopCompletes`), 20 kn: pull, BW / landing, g / rides away, kn | 2.52 / 3.1 / 8.0 | 2.27 / 2.3 / 15.3 | 2.0 / 5.0 / 7.5 | unchanged |

How the harness flies it now: `HoldKiteBetween` holds 0.15 of the bar towards the kite's side
inside its band instead of letting go, the one-button pop keeps the kite in its band through the
load, and every jump's ride-away is flown with the kite steered back down and held on the side of
travel for the 3 s (it was hands off). So "rides away" is no longer a hands-off claim anywhere.

Read with care:

- The loop jump's pull read lower after this change (2.27 from 2.52 BW in 20 kn, 5.18 from 5.64 in
  30 kn) and is back: see "Follow-up" below. Nothing in the kite's air code changed.
- A held steer has no resting place short of the floor: any bar past the dead zone lowers the kite
  to 10 deg of elevation. Holding the kite at, say, 45 deg takes working the bar. A part bar that
  maps to a clock position (tilt is where the kite sits, centre is 12) would fit a phone better
  and is not built.
- The landing approach is kept: in the last 1.4 s of a jump a centred bar still flies the kite
  forward and down (`LandingApproachSeconds`), then after touchdown it climbs back to 12 unless
  the rider steers. If the owner wants a centred bar at 12 through the landing too, that is
  `LandingApproachSeconds` 0 and a re-tune of the landings.
- The kite school is on the firm return since the follow-up below. Lessons with auto-park (A1 to
  A3, A5) keep the hold as their named assist.
- Nothing here was seen in a `-game` run or on a phone.

### Follow-up: the kite school on the same return, and the loop row's kite (2026-12-06)

**The lesson director no longer sets a return of its own** (it flew every lesson on gain 1, 20 deg,
no lead): a lesson flies exactly like free ride, plus its named assists. Three things were re-tuned
for it, none of them in the kite (`KiteSurf.School.*`, 63 tests):

| Lesson | On the firm return | Change |
| --- | --- | --- |
| A7, carving transition | Two of a phone's eleven passing turns were 0.53 to 0.63 s off the plane (kite stick 0.6 with a hard carve at the same moment; kite stick 1.0 with a gentle carve 0.3 s later); the turns that must not pass are 1.0 s or more off it | `A7MaxOffPlaneSeconds` 0.5 -> 0.8 s |
| B6, downloop transition | A downloop steered all the way round bottoms at 18.6 deg and was told "Keep steering until the kite climbs" (the line was drawn at 20 deg); let go half a second in, the kite is at 11 deg and falling | `B6LetGoElevationDeg` 15 (was 20). The scripted hands keep the bar over until the loop has come round, then let go and ride the new side (they kept it over and looped the kite into the water) and hold the board downwind on its tack on the kite's way down: passes at 17.2 s after one turn that did not count (40.9 s after three on main) |
| B1, pop | Passes unchanged with the test's hands (a bar worked towards a clock position) | none |

Lesson texts: A4's summary now says "Hold a slight steer to keep the kite low: a centred bar flies
it back to 12", and B4's drift line is "Centre the bar: the kite stays at 12 while you grab". No
other lesson text told the player to park or hold the kite.

Left in B6: the loop takes 5.6 s on the 14 m^2 loop kite in 14 kn and the lesson judges a turn 2 s
after the tack changes (`LessonEval::TransitionSettleSeconds`; faults stop matching at 4 s,
`FaultEventMaxAgeSeconds`). The kite pulls the slow board (3.3 m/s, off the plane after the kite
was flown up) across as the loop starts, so the first turn is judged with the loop half flown and
does not count; the pass comes on the board's swing back as the loop ends. It was so on main too.
B6 needs its turn judged when the loop ends (a settle time per objective), or more wind. Done the
same day: B6's objective judges its turn 6 s after the tack changes (`FLessonObjective::SettleSeconds`),
and the first correct downloop passes with no missed turn at 16.9 s (`docs/tutorials.md`). A7's line
(0.8 s, 0.17 s clear of the slowest passing turn and 0.22 s of the quickest failing one) was left: the
two groups are 0.4 s apart on the one measure the lesson has, and no second measure was looked for.

**The loop row is flown from a parked kite again** (`FFeelRide::bParkKiteBeforeJump`, set by
`KiteSurf.Feel.AirLoopCompletes` only): before the jump the kite is parked in its band by the hold
with the bar let go, as every jump was until this change, and the hold goes off as the bar goes
over for the send. The row asserts the send is from clock 55 to 62.

| `Feel.AirLoopCompletes` | Until 2026-12-06 | Slight steer held (PR #166) | Parked again |
| --- | --- | --- | --- |
| 20 kn: sent from clock / pull, BW / landing, g / rides away, kn | 58.1 / 2.52 / 3.0 / 8.0 | 61.7 / 2.27 / 2.3 / 15.3 | 58.1 / 2.52 / 3.0 / 8.0 |
| 30 kn: the same | 59.3 / 5.64 / 4.7 / 18.5 | 58.1 / 5.18 / 5.9 / 18.8 | 59.3 / 5.64 / 4.7 / 18.5 |

What the sweep behind it showed (not what the earlier note guessed): the old hold did not leave the
kite "near 50", it sent it from clock 58, 4 deg from where the held steer does. The pull depends on
how the kite and board are moving when the send begins, not only on where the kite is. In 20 kn
the jump comes out one of two ways: apex 5.9 to 6.1 m with 2.5 BW in the loop and 8 kn ridden
away, or apex 6.4 to 6.8 m with 2.25 to 2.33 BW and 15 kn. A hand working the bar in proportion to
keep the kite at 58 gives 2.25, 2.27, 2.30 or 2.53 BW with its gain and damping (4.92 to 5.42 in
30 kn), and from 44 to 56 it gives 1.75 to 2.47. In 30 kn the held steer rides 3.5 kn faster into
the jump (26.3 against 22.7 kn) with the kite still moving. So the parked kite is a fixture that
makes the row comparable with its history, and the 2.27 / 5.18 BW of a held steer are as real for
a player who rides that way. The other jump rows still fly from the held steer.

## Progress: a high unhooked fall is landed on the approach (2026-12-06)

**Why the sent unhooked pop in 30 kn crashed.** Unhooked, the low park comes before the airborne hold
in `UKiteComponent::ComputeSteering`, so the landing approach (`LandingApproachSeconds`) was never
flown: the kite stayed at the window's edge, 47 to 50 deg up, with 0.55 body weights in the lines
from the top of the jump to the water, and the rider fell from 9.6 m almost freely. The board came
in at 9.9 m/s, level (tilt 9.7 deg, yaw 2.8 deg) with the kite 50 deg up: nothing wrong with the
landing but its speed. `KiteSurf.Trick.OverpoweredUnhookedIsRecoverable` lands with straight legs
(45 cm to stop in), which is 12.1 g against the legs' 10; crouched (90 cm) the same fall was already
6.6 g. The hooked-in send from the same ride is held up by the kite overhead and comes in at 6.6 m/s.

**The change.** Falling unhooked with the bar centred, once the touchdown under the parked kite
would be at `LowParkHighFallSinkMS` (8 m/s: from the height and the fall's speed, under
`AirHangGravityFactor` of gravity, as the approach times itself) or faster, the low park gives way
for the rest of the flight to the airborne hold and its landing approach. 8 m/s is a fall from
6.5 m, so the unhooked pops of the trick list (to 4.8 m, 7.2 m/s at most in the grip test) stay
ballistic under the parked kite, and only the climb's end and the fall of a high one change: the
pop, the height and the grip numbers are the same. The grip rules and the storm landings are
untouched.

| Sent pop, steady 30 kn, 9 m^2, bar centred from 0.3 s after the pop (`-nullrhi`) | Unhooked, before | Unhooked, now | Hooked in |
| --- | --- | --- | --- |
| Apex, m / airtime, s | 9.6 / 3.85 | 9.6 / 4.10 | 13.0 / 5.63 |
| Kite in the fall | parked, 47 to 50 deg up, 0.55 BW | up to 62 deg, then the approach, 0.75 to 0.83 BW | overhead to 79 deg, then the approach, to 1.36 BW |
| Touchdown: sink, m/s | 9.91 | 8.64 | 6.67 |
| Touchdown: board tilt / yaw, deg | 9.7 / 2.8 | 8.7 / 2.9 | 1.1 / 0.5 |
| Touchdown: kite clock / elevation, deg / line, BW | 21 / 50 / 0.61 | 20 / 53 / 0.58 | 18 / 49 / 0.53 |
| Landing crouched, g / grade / rides away, kn | 6.6 / Clean / 19.0 | 5.2 / Clean / 18.9 | 3.5 / Stomped / 16.0 |
| Landing standing, g / grade | 12.1 / Crash (too hard) | 9.5 / Sketchy (too hard), rides away at 15.4 kn | |
| Slip of the grip / bar | none / kept | none / kept | |

Checked by `KiteSurf.Trick.SentUnhookedPopLandsAt30Kn`: centred and crouched it lands at 6.3 g or
less and 9.2 m/s or less with the approach flown and rides away planing; the same jump with the
hand-over off (the kite left parked) is 1 m/s and 1 g worse; and a landing flown badly (bar pulled
in, the kite steered low behind, legs straight) is a crash at 12.9 g with the bar gone.
`OverpoweredUnhookedIsRecoverable` now asserts "not a crash" for the steady sent pop too.

Read with care:

- The crash was the straight legs as much as the kite: crouched, the old flight already landed. What
  the hand-over buys is 1.3 m/s of sink, and a standing landing that is inside the limit by 0.5 g.
- Crouched, even the badly flown landing is not a crash (7.0 g, Sketchy, kite too low, the board
  stopped at 3 kn): the control is flown standing, against the centred bar standing (9.5 g).
- The unhooked fall is still 2 m/s faster than the hooked-in one: the hand-over starts at the top
  (the kite is at 47 deg and has 1.9 s to climb and dive), where hooked in the kite is overhead from
  the pop. Handing over on the way up would add height and load to the hands and was not tried.
- Not seen in a `-game` run. Step-rate independence was not re-measured for this row (the pawn steps
  the rig at its own fixed step whatever the frame time).

## Progress: light-wind loops (2026-12-06)

A player on the size for the wind has to be able to loop. `KiteSurf.Feel.LightWindLoops` flies
the peak jump on the 10 m^2 in 18 kn with the loop thrown from the apex and 0.3 s into the climb,
the 12 kn water loop on the 17 m^2 Boost, and that kite's loop jump (logged only). Before is main
at `05e693e`, the same test with the new assists switched off; all under `-nullrhi`.

What changed in the kite (`UKiteComponent`), all arcade assist:

- **A loop in the air comes round before the water** (`AirLoopRoundBeforeWaterSeconds` 0.18 s,
  capped at `AirLoopMaxHurry` 1.5 x the loop's floor rate). As the loop is thrown, the time left in the fall is
  worked out once, and the loop turns at least fast enough to finish that long before touchdown.
  It is tuned between two failures: at 0.1 s the 18 kn loop from the apex does not come round, and
  at 0.25 s the 20 kn loop jump is hurried too and pulls 2.33 BW, not 2.52. At a hurry of 2.5 the
  17 m^2 loop from the climb comes round, but it lands at 6.9 g and the 18 kn loop from the apex at 8.0 g.
- **A loop is pulled out above the water** (`LoopPullOutClearanceCm` 3 m, at most
  `LoopPullOutMaxHurry` 2 x the bar's rate). With the nose down, the kite turns fast enough to
  come level 3 m above the water at its speed and height. A big kite's wide loop is tightened
  only as much as that needs; a small kite's loop fits and is not touched. A loop thrown below
  `LoopPullOutMinElevationDeg` (30) is not pulled out: looping a low kite still puts it in the water
  (`Kite.CrashesAndRelaunches`). `Kite.LightWindTurnRate` allows for the pull-out's rate.
- **A loop in the air flies in at least 10 m/s of wind** (`AirLoopMinWindMS`), fading out with the
  catch. At 18 kn the wind the kite feels in the loop is already above that, so it changes
  nothing there and above; it lifts the 17 m^2's loop pull in 12 kn.

| Measure | Before | After | Floor in the test |
| --- | --- | --- | --- |
| 18 kn, 10 m^2, loop from the apex: completes / pull BW / landing g / rides away | no (1.63 s of a 2.4 s jump) / 1.45 / 6.3 / 9.7 kn | yes, in 1.58 s / 1.65 / 5.6 / 8.0 kn | yes / 1.3 / 6.0 / planing |
| 18 kn, 10 m^2, loop from the climb | yes, 1.83 s / 1.85 / 3.7 / 7.1 kn, not planing | the same | yes / 1.5 / 5.0 / not held |
| 12 kn, 17 m^2 Boost, water loop: completes / 360 in / peak pull | the kite in the water / none / 1.71 BW | yes / 3.57 s / 2.74 BW, kite and rider up | yes, 2.2 to 5.0 s |
| 12 kn, 17 m^2 Boost, loop jump from the apex / the climb: completes / pull BW / landing g | no / 0.90 / 4.6; no / 0.91 / 5.6 | no / 1.06 / 5.3; no / 1.46 / 5.3 | logged |
| 20 kn / 30 kn loop jump from the apex (`Feel.AirLoopCompletes`), pull BW | 2.52 / 5.64 | 2.52 / 5.64 | 2.0 / 4.5 |

What it does not reach:

- **The 17 m^2 loop jump in 12 kn does not come round.** The jump is 2.2 s, the loop gets 1.5 s
  (from the apex) to 1.9 s (from the climb), and the loop's floor rate on a 17 m^2 turn radius is
  too slow for that. More hurry gets it round only by landing harder (above). It needs more airtime
  from the pop in light wind, not a faster loop.
- **The 18 kn loop from the climb lands at 7.1 kn**, just short of planing 3 s later.
- **The 0.18 s margin is narrow**: 0.1 s and 0.25 s each break one of the rows above.

## Progress: riding downwind keeps planing (2026-12-07)

A player who points the board 30 to 60 deg below a beam reach with the kite kept low should keep
planing, as a real rider going downwind does by flying the kite. `KiteSurf.Feel.DownwindKeepsPlaning`
measures it (rows above); before is main at `addd160`, all under `-nullrhi`.

**Why it died.** With the slight steer held, the kite parks at its floor (clock 80, elevation 10),
at the window's edge. On a beam reach the rider's speed across the wind is air over the canopy and
the pull is 0.50 BW. Bearing away, the kite is carried downwind with the rider: 6 to 7 m/s of air
over it in 20 kn (10.3 m/s), 0.15 to 0.25 BW, and the board falls to the speed that pull holds. It is
not the board's drag or the return to 12 (the kite stays at its floor throughout). A real rider
sines the kite to make that air; a held steer cannot.

**What changed** (`UKiteComponent`, arcade assist): the downwind drive (`DownwindDriveShare` 1.0).
On the water, with the rider's track below the beam, the kite flies in the true wind plus that share
of the rider's speed downwind: none at 15 deg below (`DownwindDriveFromDeg`), all of it at 60 deg and
deeper (`DownwindDriveFullDeg`). It fades out as the kite climbs from 20 to 30 deg of elevation
(`DownwindDriveLow/HighElevationDeg`), follows the track with a 0.5 s time constant and is off in the
air. Without the elevation gate the send's drag downwind switched it on before take-off and the
20 kn loop jump pulled 2.19 BW, not 2.52, and the 18 kn loop from the apex put the kite in the
water. A share of 0.6 or 0.8 at a flat 30 deg left the board too fast at 30 deg (19 kn) and still
stalling at 60 deg; it has to grow with the angle.

| 30 s with the steer held, 20 kn, 9 m^2 | Before | After | Floor in the test |
| --- | --- | --- | --- |
| Beam reach (the reference, unchanged): planing / mean kn / pull BW | 1.00 / 14.5 / 0.50 | 1.00 / 14.5 / 0.50 | |
| 30 deg below beam: planing / mean kn / made good upwind m/s / pull BW | 1.00 / 9.3 (8.1 at the end) / -2.93 / 0.24 | 1.00 / 14.9 / -4.71 / 0.35 | 0.9 / 0.85 to 1.5 of the beam reach / -3.0 |
| 45 deg below | 0.20 / 7.5 / -3.10 / 0.20 | 1.00 / 17.1 / -7.01 / 0.39 | the same |
| 60 deg below | 0.12 / 6.6 / -3.08 / 0.19 | 1.00 / 15.4 / -7.33 / 0.41 | the same |

| The same, 16 kn, 12 m^2 | Before | After |
| --- | --- | --- |
| Beam reach (reference) | 1.00 / 12.6 / -0.91 / 0.46 | unchanged |
| 30 deg below | 0.15 / 7.4 / -2.42 / 0.20 | 1.00 / 13.1 / -4.16 / 0.31 |
| 45 deg below | 0.05 / 6.6 / -2.73 / 0.17 | 1.00 / 15.8 / -6.49 / 0.36 |
| 60 deg below | 0.05 / 5.9 / -2.74 / 0.15 | 1.00 / 14.4 / -6.88 / 0.37 |

Unchanged, measured after the change: `Jump.GuideWindowFindsMaxPop` best pop 8.39 m (20 kn) and
24.09 m (30 kn); `Feel.AirLoopCompletes` 2.52 / 5.64 BW (ride-away 8.0 / 18.5 kn); the
`Feel.LightWindLoops` rows as in the section above. The upwind rows cannot move: the drive acts only
on drift downwind with the track 15 deg or more below the beam, and the edged and relaxed upwind
cruises are above it. The worked "cruise -30" row of `Feel.Report` (kite worked between clock
35 and 60) reads -3.30 m/s at 12.8 kn mean in 20 kn after the change; it was not re-measured on main
in this session, so whether the drive moved it is not checked.

Read with care:

- Downwind is now a little faster than the beam reach at 45 deg (17.1 against 14.5 kn), which suits
  "drifting downwind is the default"; the test caps it at 1.5 times the beam reach.
- A kite worked higher (above 30 deg of elevation) gets no drive: riding downwind powered is the
  kite kept low. A player who sines it by hand gets the plain physics on top.
- The Tradewind course (`Career.CourseScriptedDownwinderPassesSixGates`) still rides the relaxed reach;
  it is not re-laid on a deeper line.

### Light-wind airtime: measured, not changed

The 12 kn peak jump on the 17 m^2 Boost (now logged by `Feel.LightWindLoops`) is 3.5 m and 2.15 s,
and its loop jump 2.2 s; a loop needs about 3. The change tried was a floor on the wind a kite flies
in with the rider in the air (the loop's `AirLoopMinWindMS` for the whole flight, eased in over 0.3 s),
kept under 18 kn's 9.26 m/s so 18, 20 and 30 kn cannot move:

| Floor in the air, m/s | Peak jump apex / airtime | Loop from the apex / the climb |
| --- | --- | --- |
| none (main) | 3.5 m / 2.15 s | no / no, 2.2 s |
| 8 | 3.8 m / 2.30 s | no / no |
| 9 | 4.1 m / 2.43 s | no / no, 2.3 s |

Even at the most it can be without touching 18 kn it is short of 2.8 s, so it is not in. Getting
there needs more height off the pop in light wind (the send's climb, not the hang), which is a change
to the jump at every wind and was left alone.

## Progress: heli loops hold the fall (2026-12-09)

The owner: "when in air it would be cool to stay in air longer via heli loops". A loop after the
apex with the kite high now floats the rider, chains with diminishing returns and softens the
landing: an arcade assist on `UKiteComponent` (`HeliFloatMaxAccelMS2` and the rest, all
*estimates*; `docs/jumping.md`, Heli loops). Before, the same loop did nothing for hang time.

9 m^2, FeelBench's jump, heli bar held from the apex (`KiteSurf.Feel.HeliLoopExtendsHangTime`,
`HeliLoopsDiminish`, `HeliLoopSoftLanding`, `KiteSurf.Touch.HeliLoopFromTiltAndStick`):

| | 20 kn before | 20 kn after | 30 kn before | 30 kn after |
| :--- | :--- | :--- | :--- | :--- |
| Airtime, no loop | 3.78 s (apex 6.7 m) | 3.78 s | 6.52 s (apex 14.4 m) | 6.52 s |
| One heli from the apex | 4.07 s | 4.97 s | 7.22 s | 8.37 s |
| Two helis | 4.07 s (lands before the second) | 6.07 s | 6.80 s | 8.98 s |
| Three helis | 4.07 s | 6.30 s | 6.22 s | 8.72 s |
| Touchdown, no loop | 5.5 m/s, 4.4 g | same | 5.7 m/s, 4.7 g | same |
| Touchdown, one heli from the apex | 3.3 m/s, 2.3 g | 3.3 m/s, 2.2 g | 6.9 m/s, 6.5 g | 7.7 m/s, 7.6 g |
| Touchdown, two helis | 3.3 m/s, 2.3 g | 3.8 m/s, 2.6 g | 6.7 m/s, 6.1 g | 5.3 m/s, 4.2 g |
| Touchdown, one heli begun on the way down (5.5 m, 7 m) | | 3.1 m/s, 2.1 g | | 3.2 m/s, 2.2 g, stomped |

"Before" is the same build with `HeliFloatMaxAccelMS2` 0 (float and carry off), which flies
the loop as the code before this change did. Each heli now adds less than the last: 1.18, 1.10
and 0.23 s in 20 kn. In 30 kn a single heli from the 14 m apex ends 4 s before the water and
lands harder than no loop, as it already did (6.5 g before): the heli that saves the landing is
the one flown on the way down. Floors in
the tests: one heli adds 1.0 s or more in 20 kn and 0.5 s in 30; a heli ending 1.5 s or less
before the water lands at 4 m/s or less, 1 g or more under no loop, clean or stomped.

## Tightening the floors

The floors in `KiteSurf.Feel.KiteAnswersTheBar`, `GetsUpAndRides`, `NoUnintendedLofts` and
`SendAndPopJumps` are loose on purpose: they only stop the feel getting worse than the baseline.
A change that moves a number should move its floor in the same pull request, to about 20% the
safe side of the new measurement, and update the table above. A floor reaches its final value
when it equals the target. Measures with no floor yet (hands-off planing, upwind hold, ride-away,
loops in the air) get one when the first fix lands.

Known roughness in the harness:

- The clock angle is singular at 12, so "to far 45" sometimes equals "to 12" (the kite went over
  the top) and the 35 kn peak nose turn rate shows a flip as it does.
- In 25 and 35 kn the send lifts the rider before any pop timing is reached, so the four jump
  rows are the same jump there.
- The loop jump's script starts the loop as the climb runs out, with the kite behind 12 where the
  send left it, and loops it on the way it was sent. A loop begun earlier or the other way is
  measured by `KiteSurf.Physics.AirLoopFromClimbCompletes`; one brought forward first is not.
