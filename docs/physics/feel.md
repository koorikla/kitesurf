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
scripts/run-tests.sh -nullrhi KiteSurf.Feel      # or the whole suite
grep -o "FEEL .*" <the log>                       # the table
```

Every measurement is a log line starting `FEEL `. `KiteSurf.Feel.Trace` logs a jump's time series
as `FEELTRACE` lines (clock, elevation, pull, angle of attack, airspeed, rider height).

## What is flown

`FFeelRide` leaves the ride as the game starts it: the bar at the middle of its throw
(`BarNeutralSheet`), no assist switched on for the test, 240 Hz fixed step under 60 Hz frames.
The three levels (`L_OpenWater`, `L_FlatWater`, `L_StormWater`) share the gear screen's wind and
gear and differ only in their water, so the default ride of every level is the same rig:
**20 kn, 9 m^2 loop kite, medium board**. The thresholded tests fly that rig; `Report` also flies
12 kn / 17 m^2 Boost (the slowest kite), and the recommended size at 18, 25 and 35 kn.

Limits to keep in mind when reading the numbers:

- The test world has no Water plugin body: the water is flat. Chop and waves are not measured.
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
| hands-off 30 s | Start riding, touch nothing | Share of the time planing, speed at the end, where the kite ended up |
| cruise +0 / +20 / -30 deg | Hold a course that many degrees upwind of the beam, working the kite | Planing share, mean speed, velocity made good upwind (negative is downwind), take-offs without a pop, hardest pull |
| gusty cruise 120 s | The +0 cruise in the level's gusts | Take-offs without a pop a minute and how high, hardest pull, crashes |
| jump early / peak / late / held | Load the edge, send the kite, pop early in the send, as the upward pull peaks, just after, or not until the kite lifts the rider; bar in | Upward pull and vertical speed at take-off, apex, airtime, distance, mean airspeed over the canopy in the air, landing g, crashes, whether the rider is planing 3 s after landing |
| jump pop only | The one-button pop: the kite left where it flies, the jump button held 0.4 s at cruising speed and let go, no send | The same numbers as the other jumps |
| jump with loop | The peak jump, then the bar hard over once the climb has run out, until the nose has gone once round | Loops completed, the hardest pull while the loop's bar was over (the yank), height lost between the bar going over and the nose coming round, landing |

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
| 12 kn, 17 m^2 Boost | 0.35 | 3.4 | kite crashes | 4.7 | 0.32 | 0 / 0 | 2.1 m / 1.5 s |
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
- The loop jump has never completed a loop at any commit measured: either the airtime is too
  short for it or the script's entry is wrong. Treat that row as unproven until a jump is long
  enough to tell.
