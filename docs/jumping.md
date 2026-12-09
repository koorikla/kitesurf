# Jumping Mechanics & Hang-Time

This document describes the kite-powered jump mechanics, airborne trajectory, landing evaluation, and crash recovery implemented in `UBoardMovementComponent` and `AKiteRiderPawn`.

## Jump Mechanics Lifecycle

### State Machine
The board lifecycle transitions through four distinct states in `EBoardState`:
1. **Displacement**: Speeds below the planing threshold (< 400 cm/s).
2. **Planing**: Speeds $\ge 400 \text{ cm/s}$ skimming over the surface.
3. **Airborne**: Active pop off the water, or the lines lifting the rider off; the water's forces are off while above water surface + 10 cm, and the air drags on the rider instead.
4. **Landing**: 0.25 s after a touchdown graded anything but Crash, while the touchdown absorber takes the sink out; or the crash recovery.

### Pop
A rider can always pop while they are up on the board on the water: no edge and no minimum speed are needed. `Jump()` is refused (`NotPlaning`, shown as "Get up on the board first") only in the air, during a crash, or while floating. A part-sunk board gives proportionally less push.

The pop is worth more from a fast board under a hard-pulling kite, and its timing is forgiving (`docs/physics/feel.md`, "no lofts, reliable pop"):
- **Speed.** The legs' push grows by `PopSpeedBonus` (15%) between `JumpMinSpeedKnots` (8 kn) and `PopFullSpeedKnots` (20 kn) of board speed.
- **Edge release.** The edge lets go of what the lines loaded it with: `EdgeReleaseSeconds` (0.2 s) of the edge load is added as an impulse. The edge load is the lines' upward pull plus `EdgeReleaseTensionShare` (10%) of their pull along the water.
- **Edge-load memory.** The edge load is remembered with a time constant of `EdgeLoadMemorySeconds` (0.3 s), so a pop a little after the pull has peaked still gets most of it: after 2 body weights of upward pull, a pop 0.05 s later leaves at 7.6 m/s, 0.2 s later at 6.3 m/s, and a second later at the legs' 4.4 m/s (`KiteSurf.Jump.EdgeLoadIsRemembered`).
- **Torn off the edge.** When the lines out-pull a loaded rider's hold, the edge lets go as in a pop without the legs: the crouch's share of the edge release goes into the climb.
- **Late pop.** For `LatePopSeconds` (0.25 s) after the kite has lifted the rider off, letting go of the jump button still pops: the legs' push and what the lift-off left of the edge release are added in the air, and the jump counts as popped (`CanLatePop`, `KiteSurf.Jump.LatePopStillCounts`).

On the default ride (20 kn, 9 m^2) the button alone, held 0.4 s at cruising speed, is a 2.0 m, 1.6 s pop; with a send, 2.7 m popped early, 5.2 m at the peak of the pull, 4.9 m late and 2.5 m never let go. In 30 kn on the 9 m^2 the lines tear the loaded edge free before any of those timings and the jump is 13.8 m whichever was meant (`KiteSurf.Feel.SendAndPopJumps`, `KiteSurf.Feel.PopTimingIsForgiving`).

### Load
Holding the jump button (`AKiteRiderPawn::SetLoadHeld`, `UBoardMovementComponent::SetLoadHeld`) puts the rider into a crouch with their weight over the back of the board: the jointed rider's pelvis drops and the knees bend. `GetLoadAmount()` builds to 1 over 0.4 s (`LoadRatePerSec`) and lets go at `LoadReleaseRatePerSec`. While loaded:
- the board heels `LoadExtraHeelDeg` (25 deg) past the balance of the pull across it (up to `MaxHeelDeg`, 65), so the water's normal force pushes it to windward of its heading, the apparent wind goes aft, the kite sits deeper and the lines pull harder. How much depends on where the kite is: an edge resists a pull across the board, not one along it. Riding the 9 m in 20 kn with the kite held at its clock position, the heel goes from 32 to 59 deg, the board moves 61 cm/s to windward and tension rises from 541 to 672 N (`KiteSurf.Jump.LoadAndRelease`); on the 12 m in 15 kn 1.5 s of load raises it from 448 to 605 N (`KiteSurf.Physics.LoadingBuildsTension`);
- the rider hangs on against the lines: up to `LoadHoldBonus` (1.5) more body weights of upward pull, their legs holding the board on the water (see below);
- the pop that follows is up to `LoadPopBonus` (60%) stronger: 4.0 m/s against 2.5 m/s from a tap.

Letting go of the button pops (`ReleaseLoadAndPop`). If the kite has already pulled the rider off the water, letting go does nothing more.

Held in the air, the button is the crouch for the landing: the load builds there too, changes nothing in the air, and lengthens the touchdown's absorb distance by `CrouchAbsorbBonus` (a full crouch doubles it; see Landing below). Let go of it on the water and it pops again, unless the board is still in its 0.25 s landing state.

Vertical jump impulse is imparted as:
$$J_z = \text{PopImpulseKgCmPerS} \cdot (1 + \text{TailWeightPopBonus} \cdot \text{tail weight}) \cdot (1 + \text{LoadPopBonus} \cdot \text{load}) + \text{EdgeReleaseSeconds} \cdot \max(0, F_{\text{kite}, z})$$
$$\Delta v_z = \frac{J_z}{m}$$

The legs give about 2.5 m/s (3.7 m/s with the weight on the tail, 5.9 m/s from a full load with the weight on the tail), a hop of under a metre, times the speed bonus above; the second term's $F_{\text{kite}, z}$ is the remembered edge load. From physics phase 2 until the feel epic the second term was off (`EdgeReleaseSeconds` 0, `docs/physics/plan-2.md` item 2, A3) and the kite added only its pull as a force once the rider was off the water; jumps were a third the height (`docs/physics/feel.md`). The numbers in the rest of this page that come from the timed jump in 30 kn (10.7 m, 5 s) were measured then: with the edge release that jump is 17.0 m and 5.9 s, and comes down at 8.2 g. `Tests/LegacyPop.h` puts a test's board back to that take-off.

### Loading the edge
- The kite lifts a standing rider off the water by itself only when it pulls up hard from high in the window: its upward pull has to pass `LiftoffWeightFactor` (1.5) body weights plus one and a half for every body weight it pulls along the water (`EdgeHoldPerBodyWeight`, up to `EdgeHoldMaxBonus`, 6). A gust, a kite worked through the power zone, a loop on the water or a sent kite pulls from about 45 deg up and drags the rider instead, in 20 kn and overpowered in 30 (`KiteSurf.Jump.LiftoffNeedsAHighHardPull`, `KiteSurf.Feel.NoUnintendedLofts`, `KiteSurf.Jump.TimedReleaseBeatsPop`); so does a wave crest (`KiteSurf.Feel.NoLaunchOffWaveCrests`). Flying is asked for with the jump button.
- A loaded rider (the jump button held) leaves the water when the upward pull passes $m g (1 + \text{LoadHoldBonus})$, 2.5 times their weight at full load, wherever the kite is, while the load is a jump being set up: held for longer than `LoadTearOffSeconds` (2 s), as on a phone's power stick pulled down while riding, the edge holds as it does standing and only letting go pops (`docs/physics/plan-2.md` item 3; research take-off at 2.5 to 4 body weights of tension). That is what lets the pull build while the kite is steered up. Until then the legs hold the board on the water: 20 cm above its ride height they hold it down with up to `LoadHoldBonus` times the load times their weight and stop it rising there (since plan-2 item 4; it was the 20 cm water-contact clamp). An edge alone (the turn input or the weight on the tail) no longer holds them down (`KiteSurf.Jump.EdgeHoldsRiderDown`).
- Once the lines lift more than the rider weighs the board carries no weight, the water's normal force goes and only the fins and the rail hold the edge (weight on the tail buries the rail, `TailWeightRailScale`): the longer the hold, the more the board slides towards the kite.
- Releasing the edge with a pop while the lines are loaded is the big jump. Releasing early gives less; holding on until the kite pulls the rider off the edge loses the pop and the timing, and is far lower.
- The kite answers the send after its steering dead time (0.24 s at the start's 70% sheet), so the release is timed from when the kite starts to move. With the recommended kite (loop model), sending the kite hard with the jump button held and the weight on the tail, letting go at the best moment and crouching again for the landing: about 4.4 m in 15 kn (1.74 s after the kite answers; landed at 2.6 g), 10.7 m in 30 kn (0.66 s; from 0.70 s the lines pull the rider off first, at 2.5 body weights; landed at 4.8 g, hot) and 15.3 m in 40 kn (0.44 s; landed at 6.9 g, hot; from 0.46 s the lines pull the rider off first, for 10.1 m). Those are crouched landings; standing the same touchdowns are 4.3, 8.6 and 12.8 g, the last a crash. The test's 0.66 s release at 30 kn goes 10.7 m with 5.0 s in the air; 0.64 s gives 9.9 m. A pop with the kite parked is 1.0 m, sending the kite without an edge 3.0 m, letting go at 0.3 s 2.4 m, and holding on to 3 s gets the rider pulled off at 4.9 m (`KiteSurf.Jump.TimedReleaseBeatsPop`).
- In a storm the kite loads up at once, so the best moment is 0.2 s after it answers; from 0.22 s in 90 kn (0.3 s in 60 kn) the lines pluck the loaded rider off first, lower. Let go at 0.2 s, that is 21.2 m and 156 m downwind in 60 kn on the 3 m kite and 22.4 m and 225 m in 90 kn on the 2 m (`KiteSurf.Wind.StormIsRideable`), and both land crouched, sinking 12.1 and 12.6 m/s: 9.4 and 9.9 g, hot, just inside the crash (the descent gap above). The higher storm jumps come down harder and crash: in 60 kn every release from 0.22 s until the pluck, the 0.25 s jump (23.9 m) at 13.4 m/s and 11.2 g and the highest (24.5 m at 0.28 s) at 11.4 g; in 90 kn the releases at 0.17 to 0.19 s, which go highest (25.0 m at 0.18 s), at 11.1 g. Height still levels off above 60 kn (`docs/physics/storm-jumps.md`). A kite far too big for a storm does not go higher: it barely jumps. Since the feel epic (`docs/physics/feel.md`, workstream E) the 0.2 s jumps are 21.7 m and 164 m in 60 kn and 28.5 m and 276 m in 90 kn; with the bar centred the landing approach takes the kite low in front of a 50 kn touchdown and they crash at 10.8 and 11.7 g (60 kn: the kite in the water), and with the kite kept at 12 by hand through the last 12 m, as `KiteSurf.Wind.StormIsRideable` flew them then, they land at 6.0 and 4.9 g and ride away. Since part 3 of that workstream the approach in a storm is a flare (the kite flown back over the head from 42 kn of wind at the kite, all of it from 55 kn): with the bar centred 50 to 90 kn land at 3.3 to 6.1 g with the kite up and ride away (`KiteSurf.Wind.StormLandings`).

### Airborne Dynamics & Apex Envelope
- The rider rotates in the air with `URiderAttitudeComponent` (see Rider rotation below). The board's full orientation in the air is the strapped board's (`SetAirAttitude`, `GetBoardWorldQuat`); the physics root keeps only its heading. Without the attitude (`bUseRiderAttitude` off) the board keeps the old kinematic air orientation: carve input spins it at `AirSpinRate`, left alone it lines up with the travel, and weight shift pitches it by `AirWeightShiftPitchDeg`.
- The line force continues to act on the rider. The pawn tells the kite when the rider is in the air (`UKiteComponent::SetRiderAirborne`), and with the bar centred the kite's assist then flies it to 12 over them and holds it there (`AirborneZenithGain`, `AirborneZenithMaxHeadingDeg`; 0 gain turns that off), so it carries most of their weight on the way down. Bar over still flies it round the window, and a loop is still the rider's.
- **Loops in the air.** In the air a full bar (`UKiteComponent::AirLoopFullBarThreshold`, 0.85 of the bar as it reaches the kite after the dead time; an estimate) held for `AirLoopHoldSeconds` (0.3 s, measured on the same delayed bar; an estimate) loops the kite the bar's way from wherever it is in the window, not only from 35 deg round on that side as on the water (`LoopClockDeg`). A shorter full tap flies the kite across like any other bar, so arrow-key steering, which is always a full bar, can still fly the kite in the air. Reversing a full bar mid-loop ends the loop; held 0.3 s it starts one the other way, so half a loop one way and half the other is an S-loop, and a loop against the travel (riding right, the bar to the left) is a contra loop; before, the kite had to be parked 35 deg round on the side the rider came from. A bar under 0.85 still flies the kite across the window, so a partial bar is the redirect, and a full bar already held as the rider leaves the water (the send) flies the kite across as before until it is eased under 0.85 or pulled the other way. On the water nothing changed. A loop starts 0.55 s after the bar goes over (0.24 s of dead time and the 0.3 s hold); a 0.2 s full tap does not loop, a 0.4 s one does. From the timed 30 kn jump (9 m, 3.25 s in the air), a full bar to the left 0.5 s after take-off flies a whole loop in 1.8 s that the jump record names "Contra loop" (to the right, 2.2 s, "Kiteloop"); 240 deg one way and then about 225 the other is named "S-loop" (`KiteSurf.Kite.AirLoopFromAnyClock`, `KiteSurf.Kite.AirReverseMakesSLoop`, `KiteSurf.Kite.WaterLoopEntryUnchanged`, `KiteSurf.Kite.AirContraLoopIsContra`). Since the feel epic's pop (`docs/physics/feel.md`, workstream E) the timed 30 kn jump leaves the water at 12.7 m/s with the kite still 41 deg round and is 16.2 m and 6.4 s: a loop begun 0.5 s into that climb went slack half way round and did not complete until the catch (`AirLoopMaxFeltDriftShare`, `AirLoopCatchWindM`: the loop never feels the rider drifting faster than 0.35 of the wind, keeps its wind for a while after, and is flown on through slack lines), with which loops thrown 0.3 and 0.6 s into the climb in 20 and 30 kn come round either way, pull 1.6 to 7.2 body weights and are landed and ridden away from (`KiteSurf.Physics.AirLoopFromClimbCompletes`); a loop begun as the climb runs out completes either way in 1.2 to 1.3 s, stays high ("Heli loop", contra or not) and landed at 5.0 to 5.5 g before the heli float (Heli loops, below); the S-loop is begun sinking 2 m/s (`KiteSurf.Kite.AirContraLoopIsContra`, `AirReverseMakesSLoop`).
- The air drags on the rider and board, $0.5 \rho C_D A |v_a| v_a$ with `RiderDragAreaM2` (0.7 m^2) and $v_a$ the wind at chest height (`UKiteComponent::RiderWindHeightCm`) minus their velocity, sampled at the board's simulation time.
- A little slack in the lines does not drop the kite: the canopy keeps flying and takes the slack back up. Only with more than `SlackCollapseCm` of slack is it a loose sheet that falls.
- While airborne (> 10 cm above water surface), water buoyancy and water drag forces are disabled.
- `MaxBoardSpeedCmS` holds only on the water. In the air the kite carries the rider downwind until the wind they feel, and with it the kite's lift, has dropped: that is what brings a rider lofted in a storm back down.
- The only ceiling is `MaxJumpHeight`, at the cloud base (500000 cm = 5 km); upward velocity is zeroed there. No jump measured comes near it: the highest is about 25 m, in a 60 to 90 kn storm (24.5 m in 60 kn, 25.0 m in 90 kn).
- Distance is measured over the water from take-off (`GetCurrentJumpDistance`, `GetLastJumpDistance`, `GetBestJumpDistance`); `GetJumpCount` goes up when a jump's figures are final.

### Hang time
Effective gravity $8h/t^2$ tells how much of the rider the kite carries: real jumps give 1.5 to 3.5 m/s^2 (the kite carrying 65 to 85% of the rider). The timed jump at 30 kn gives 3.46 m/s^2, 10.7 m in 4.98 s (`KiteSurf.Physics.HangTime`, which logs the jump at 20 Hz): the lines hold up 0.70 of the rider's weight over the flight, and on the way down the kite is about 71 deg above them, flying unstalled (`KiteSurf.Physics.KiteOverheadInTheAir`). It is above 60 deg 2.1 s after take-off. Over the last 1.75 s it sinks from 84 to 55 deg above the rider and their sink grows to 8.2 m/s at touchdown, where the research has 3 to 6 m/s under a kite held overhead: a known gap (`docs/physics/CHANGELOG.md`). At phase 1 the assist steered by the wind the rider feels, which in the air is dominated by their own climb and fall, and the same jump gave 7.8 m/s^2. A loop flown from the apex is a known gap: it peaks at about 0.9 body weights with the kite still 60 deg up, against the research's 3 to 5 with the kite low (`KiteSurf.Physics.AirborneLoopYanks`).

A redirect before landing (`docs/physics/plan-3.md` item 2: the assist flying the kite from 12 forward and down on the travel side one to two seconds before touchdown) was tried and is not in the game. With the recommended 6 m kite in 30 kn it brings the timed jump's sink down from 8.2 to 5.6 m/s at best, but only with the kite down at 53 to 57 deg at touchdown; with the kite kept above 60 deg the best is 7.2 m/s, about what a gentler overhead hold gives (7.3 to 7.4 m/s with `AirborneZenithMaxHeadingDeg` 20). The turn costs pull before the kite's speed adds any (it stalls in the turn), and in a storm, where the rider is carried downwind with the wind, the kite flown to the side loses its vertical pull and every variant made the landing harder (`docs/physics/CHANGELOG.md`, Phase 3). Bar centred in the air still holds the kite overhead all the way down.

### Heli loops
A loop flown after the apex with the kite high spins over the rider like a rotor: it holds their fall, softens the landing and, held, chains into a double or triple heli (`docs/research.md`: pros chain them for hang time). The physics alone gives nothing here (the kite looping across the top pulls about what the overhead hold does), so this is an arcade assist on `UKiteComponent`, every number an **estimate**:

- **Float** (`HeliFloatMaxAccelMS2` 10 m/s^2, 0 turns float and carry off): while an air loop begun after the apex turns (the full bar reached the kite after the rider started down; a loop the bar went over for in the climb is a power-zone loop and keeps its yank, `KiteSurf.Feel.AirLoopCompletes`) with the kite at `HeliFloatMinElevationDeg` (30 deg) or more above the rider, their vertical speed is steered towards `HeliFloatRiseMS` (+1 m/s, a small lift bump while more than `HeliFloatApexMarginCm`, 1 m, under the apex; 0 within it) at `HeliFloatGainPerS` (10 /s), building up over `HeliFloatRampSeconds` (0.3 s). The rider never goes above the jump's apex.
- **Chaining** (`HeliFloatChainShare` 0.65): each further heli turn in the same flight floats 0.65 of the one before (1, 0.65, 0.42), and the kite sinks a little lower each turn, where the float gives way at 30 deg: the extra is bounded and there is no hover. The bar kept full keeps the kite looping.
- **Carry** (`HeliCarrySinkMS` 3 m/s, `HeliCarrySeconds` 2 s, `HeliCarryFadeSeconds` 1 s): after each completed heli turn the sink is held to 3 m/s, so a heli finished up to about 2 s before the water lands softly.
- The pawn applies it as an upward force with the rider's mass (`GetHeliFloatAccelCmS2`), counts turns (`GetHeliTurns`, whole loops after the apex, 345 deg as the loop records count them) and plays a haptic pulse per turn. A heli begun too late (0.6 s before the water) never comes round: no turn, no carry, no hang time (`KiteSurf.Feel.HeliLoopSoftLanding`).
- **Names**: helis chained one way are "Double heli loop" and "Triple heli loop" (`TrickRecognition::ClassifyLoops`; a loop chained straight after a heli stays a heli while the kite is at `HeliChainMinElevationDeg`, 25 deg, or above), and each heli adds `FTrickScoringSettings::HeliLoop` (0.2) technicality, so a double scores above a single.
- **Phone**: a full tilt (30 deg of roll) and the kite stick at its rim both reach the 0.85 air-loop bar through the steer action, and fly the same heli as a bar set directly (`KiteSurf.Touch.HeliLoopFromTiltAndStick`).

Measured on the 9 m^2 (`KiteSurf.Feel.HeliLoopExtendsHangTime`, `HeliLoopsDiminish`, `HeliLoopSoftLanding`; FeelBench's jump, the bar held full the way the kite was sent from the apex until it has turned that many times):

| | 20 kn airtime | sink, g at touchdown | 30 kn airtime | sink, g at touchdown |
| :--- | :--- | :--- | :--- | :--- |
| No loop | 3.78 s (apex 6.7 m) | 5.5 m/s, 4.4 g | 6.52 s (apex 14.4 m) | 5.7 m/s, 4.7 g |
| One heli, float off (as before) | 4.07 s | 3.3 m/s, 2.3 g | 7.22 s | 6.9 m/s, 6.5 g |
| One heli from the apex | 4.97 s (+1.19) | 3.3 m/s, 2.2 g | 8.37 s (+1.85) | 7.7 m/s, 7.6 g (ends 4 s up) |
| Two | 6.07 s (+1.10 more) | 3.8 m/s, 2.6 g | 8.98 s (+0.61 more) | 5.3 m/s, 4.2 g |
| Three | 6.30 s (+0.23 more) | 2.2 m/s, 1.5 g | 8.72 s | 3.1 m/s, 2.1 g ("Double heli loop + kiteloop": the third turn dips under 25 deg) |
| One heli begun lower (5.5 m in 20 kn, 7 m in 30) | | 3.0 to 3.3 m/s, 2.0 to 2.2 g, clean | | |

A single heli from a 14 m apex in 30 kn ends 4 s before the water and lands harder than no loop, as it did before the float (6.5 g; the kite has to climb back to 12 after it): the heli that saves a landing is the one flown on the way down, which is the skill.

### Landing Evaluation & Crash Recovery
Upon coming down to the water (sinking into it relative to its surface, which on a swell may be rising, and within 10 cm of it; `docs/physics/plan-2.md` item 4, `docs/physics/research.md` 3.4):
- **The sink** $v$ (m/s, relative to the surface) is taken out by the touchdown absorber at a constant $v^2 / (2 s)$ over the absorb distance $s$: `LandingAbsorbDistanceCm` (45 cm standing: the legs, the board's immersion and the water's give; research 0.2 to 0.4 m of legs and immersion) times $1 + \text{CrouchAbsorbBonus} \cdot \text{crouch}$ (1: a full crouch doubles it). The board goes $s$ on into the water and comes back up on the buoyancy and the planing lift; nothing is snapped or zeroed.
- **Landing g**: $1 + v^2 / (2 g s)$, what `OnBoardLanding` reports, `GetLastLandingG()` holds (with `GetLastLandingSinkMS()` and `GetLastLandingAbsorbCm()`) and the HUD's landing card shows. Standing, 2 m/s is 1.7 g, 4 m/s 3.7 g and 6 m/s 7.1 g (the ratio of the squares); crouched 1.3 and 4.0 g; at 6 m/s the water's push on the board peaks at the landing's g and the board goes 31 cm on into the water (`KiteSurf.Physics.LandingGFromSink`).
- **Hot** (`WasLastLandingHot()`): the kite under `HotLandingKiteElevationDeg` (45 deg) above the rider, not holding them up. A flag, not a crash. A hard landing from a fast sink is not hot by itself: since batch C (`docs/tricks/review.md` section 4) too hard is its own cause, read from the landing g alone, because the g already includes the absorb distance and the crouch.
- **The grade** (`LandingEvaluator::Evaluate`, below): from the board's tilt from the water and its yaw off the velocity along the water (either way round), the rider's up, the landing g, the sink, the hot flag and the kite's elevation. In the air with the rider attitude the board and the rider are the attitude's; without it, the root's orientation and an upright rider. `GetLastLandingVerdict()` holds the grade, the cause and the speed kept, `GetLastLandingInputs()` what it was graded on, and `OnBoardLandingVerdict` is broadcast for every landing (before `OnBoardCrash` for a crash). `GetLastLandingAngleDeg()` is the evaluator's yaw.
- **Landed** (any grade but Crash): the rider keeps the grade's share of their horizontal speed (stomped 85%, clean 80%, sketchy 60%); the board is in the Landing state for 0.25 s while the absorber works, then planing or displacement. `WasLastLandingClean()` is true. `OnBoardLanding(LandingG)` is broadcast as before.
- **The timed jump at 30 kn** (crouched from the apex) touches down sinking 8.2 m/s with the kite 55 deg up, over 90 cm: 4.8 g, not hot (the kite is above 45 deg) and not too hard (under 8 g), so graded clean and ridden away with 80% of its speed (`KiteSurf.Physics.GoodLandingIsThreeToSixG`, `KiteSurf.Trick.CrouchedBigAirLandsClean`). Before batch C (`docs/tricks/review.md` section 4), the same landing graded sketchy, too hard, from its 8.2 m/s raw sink alone, which rode away with only 60%: a big air landed as the research's "stomped" or "clean" (3 to 6 m/s under a kite held overhead) was graded down for the extra sink the model's own landing gap left in, on top of what a 90 cm crouched absorb had already taken out as g. The g itself is inside the measured 4.2 to 5.5 g; the sink is still above the real 3 to 6 m/s, because the kite loses height in the last two seconds (known gaps). Standing, the same landing is 8.6 g: over `SketchyMinLandingG` (8), so still sketchy, too hard, but landed. Past 10 g it is a crash: a 9.5 m/s sink standing (11.2 g), or 12.7 m/s crouched, about where storm jumps come down (the 0.2 s releases land at 12.1 and 12.6 m/s, 9.4 and 9.9 g, sketchy, too hard: `KiteSurf.Trick.StormLandingStaysHot`). Since the feel epic (`docs/physics/feel.md`) the same script is a 16.2 m jump that the landing approach brings down at 7.0 m/s with the kite 49 deg up: 3.8 g, stomped, and a dive by hand from 1.8 s out is no softer (4.6 g, clean; `KiteSurf.Trick.BigAirStompsDivedOrNot`).
- **Crash Landing** (a Crash grade: tilt past 50 deg, yaw past 75 deg, the rider inverted, or more than `CrashLandingG`):
  - Speed decelerates linearly to 0 over `CrashDecelDuration` (0.5 s).
  - Rider stays at crash location for `CrashRespawnDelay` (1.0 s), 1.5 s from the crash in all.
  - Rider respawns upright (pitch=0, roll=0, at water level) at 8 kn on the tack they were on (`ResetToTack`), with the kite parked at 45 degrees on that side.
  - The kite keeps flying through the crash, but its pull is spent each step: the scripted stop owns the rider's motion. Until plan-3 item 1 the board saved that pull up and applied it in the first step after the reset, and with the bar in and the kite deep in the window in 25 kn that threw the rider 26 m up at 36 m/s; now they come out of the reset at its 8 kn and stay on the water (`KiteSurf.Physics.CrashedRiderIsNotFlung`).

### Landing grades
`LandingEvaluator::Evaluate` (`Tricks/LandingEvaluator.h`, docs/tricks.md 6.7) grades every landing from a jump; the board crashes only on a Crash grade. The thresholds are **estimates**, every limit inclusive, in `UBoardMovementComponent::LandingThresholds` (its `CrashLandingG` and hot-landing limits come from the board's own properties of those names):

| Grade | Tilt from the water normal | Yaw off velocity (either end) | Other | Speed kept |
| :--- | :--- | :--- | :--- | :--- |
| Stomped | ≤ 15° | ≤ 20° | Kite at 45° or higher, landing g ≤ 4 | 85% |
| Clean | ≤ 30° | ≤ 45° | | 80% |
| Sketchy | ≤ 50° | ≤ 75° | Or a hot landing (kite under 45°), over 8 g, a board caught late or a back foot in late | 60% |
| Crash | Beyond | Beyond | Or board not caught, bar lost, pass unfinished, back foot out, rider inverted, over 10 g | 0 |

The yaw is folded to 0..90°, so a switch landing (tail first) grades the same as a forward one (`KiteSurf.Trick.SwitchLandingIsCleanOnBoard`). Each verdict carries a cause for the failure message: under- or over-rotated (tilt past 50°, by the direction of the spin), sideways, inverted, kite too low, too hard, board not caught, bar lost, pass not finished.

What changed against the single angle test (`MaxLandingAngle` 30° and `CleanLandingSpeedRetention` 0.8, both gone):
- A yaw of 30 to 75° was a crash and is now clean (to 45°) or sketchy (`KiteSurf.Trick.BoardLandingUsesEvaluator`); the 90° of `KiteSurf.Jump.CrashRecovery` still crashes, sideways.
- The board's tilt and the rider's up count: a rider who comes down past 50° of tilt or upside down crashes, under-rotated, over-rotated or inverted (`KiteSurf.Trick.UnderRotatedRollCrashesOnPawn`).
- A straight landing keeps 85% of its speed when stomped (`KiteSurf.Jump.CleanLanding`: 0.5 m/s with the kite up is stomped), 80% clean, and a hot landing 60% (sketchy) where it kept 80%.

## Jump record and trick card
`UTrickTrackerComponent` (`Tricks/TrickTrackerComponent.h`, on the pawn as `GetTrickTracker()`) turns every jump into an `FJumpRecord` with a name, a grade and a score (docs/tricks/T0.md sections 4 and 6). It does not tick: `AKiteRiderPawn::StepSimulation` calls `StepTracker` once per fixed step, right after the board. It reads only public getters of the board and the kite, so it works in tests where no delegate is bound:

- **Take-off**: the board's own count, `GetTakeoffCount()`, with `WasLastTakeoffPopped()` and `GetLastTakeoffTimeSeconds()`. Every take-off goes through the board's `BeginAirborne(bool bPopped)`: the pop (the jump key, or letting go of the load) is popped, the kite lifting the rider off is not. Each also broadcasts `OnBoardTakeoff(bPopped)` for anything bound. A skip off the surface (a kite lift-off that comes down under 50 cm) is a take-off but not a jump, so it opens a live record that is dropped.
- **Apex**: the board's `GetLastJumpApexHeight()`, at `GetCurrentJumpApexTimeSeconds()`, the board time at which the jump was highest. The board broadcasts `OnBoardApex(height)` and counts `GetApexCount()` on the first step that is no longer rising after rising, at a new highest point: once per jump, again only if the kite lifts the rider higher after they started down.
- **Airtime and distance**: the board's `GetLastJumpAirtime()` and `GetLastJumpDistance()`. The landing comes the airtime after the take-off time.
- **Sink, landing g and landing yaw**: the board's own, `GetLastLandingSinkMS()` (relative to the surface), `GetLastLandingG()` (1 + v²/(2 g s) over the absorb distance, which the crouch lengthens; see Landing Evaluation above) and `GetLastLandingAngleDeg()` (the landing evaluator's yaw: the board's axis against its velocity along the water), read when the board's jump count goes up. So the trick card and the landing card show the same g, and so do `OnBoardLanding`, the haptics and the sound. The landing angle is the record's `LandingYawDeg` (it was recorded as 0 before the board exposed it). The timed 30 kn jump flown as `KiteSurf.Trick.TrackerRecordsJump` lands at 4.8 g with the kite above 45 deg, so its record is graded **Clean**, as the board's verdict is (see Grade below; before batch C it was sketchy, from the raw sink alone). The straight jumps the tests fly land at 0.0 deg (`KiteSurf.Trick.JumpRecordMatchesTrajectory`).
- **Kite loops**: the kite's own records, `UKiteComponent::GetLoopRecords()` and `GetOpenLoop()`. The kite steps an `FKiteLoopTracker` every fixed step with its own heading turn (`GetLastStepTurnDeg()`, the steering, weathercock and gravity turn of the nose, looping or not), so the records do not depend on `IsLooping` or on the HUD's turn counter. Placing the kite (a reset or a relaunch) cancels the open run; a kite crash ends it as a crashed record.
- **The record**: `FJumpRecorder` finalises it when the board's jump count goes up, landed or crashed; a skip or a reset drops it. The loops are those overlapping take-off to landing, plus an open run of 180° or more. `FJumpSession` applies the repeat factor (a landed family pays 1, 0.75, 0.5, ...), keeps the last 200 records and the session's points.
- **Rider rotation** (T1.6): the rider attitude's `GetBodyQuat()` and `GetAngularVelocity()` (the tracker finds the `URiderAttitudeComponent` on its owner), counted by the recorder's `FRotationRecognizer` (`Tricks/RotationRecognizer.h`, pure) on every step the attitude is simulated. The take-off freezes a frame: U world up, T the horizontal travel, S = U x T, and sigma, the side the rider travels towards (`RiderAxes::TravelSide`). Each step integrates the angular velocity on U, T, S and on the body axes; an inversion is counted when the body's up goes below -0.3 of world up after being above +0.3 (a take-off already tilted past +0.3 does not arm one), a flip when the body-frame rotation since it armed is mostly about Right (backflip about -Right), otherwise a roll, back when that rotation runs along `RiderAxes::BackRollAxisBody(sigma, 65)`. The landing stance: the rider lands facing away when the net heading is more than 90 deg off: the swing-twist of qLand x qTakeoff^-1 about U less the flight's turn, with the projected fronts standing in within a few degrees of a half turn about a horizontal axis. At the take-off the chest is on the kite's side of the travel, so facing away is the chest on the other side. (The kite's own direction is no guide: it is often near the zenith at touchdown.) Facing away lands blind after a backside turn, toeside after a frontside one; after a roll the turn is the roll's own (a back roll is backside by definition, so a back roll landing facing away is back roll to blind, whatever sign the roll carried about U: leaning back, a back roll can turn either way about world up), otherwise the sign of the spin integral against sigma. Spins: with nothing inverted, the rotation about U less the flight's own heading turn (the travel align follows the flight, which the kite turns 60 to 75 deg on the timed jumps), snapped to half turns as floor((|spin| + 45) / 180), and moved one half turn towards the integral when that count's parity disagrees with the landing (odd lands facing away); with an inversion, that integral holds each roll's own turn about U (a default back roll adds 150 to 175 deg), so the spin is the landing's instead, one half turn when the rider lands facing away (back to blind is a back roll plus a backside 180).
- **Grade and landing cause** (decision 6 of `docs/tricks/README.md`, T2.6): the board's `GetLastLandingVerdict()`, read when the jump count goes up. The record's `Grade` is the verdict's grade (`TrickScoring::GradeFromVerdict`: a crashed jump is Crash) and its `LandingCause` the verdict's cause, so the record, the score, the card and the board's own grading agree (`KiteSurf.Trick.CardGradeMatchesVerdict`). The score's execution factor follows the record's grade (stomped 1, clean 0.85, sketchy 0.5). `TrickScoring::GradeLanding`, the record-only shortcut (yaw, g and kite elevation, no tilt, rider or sink), grades only records built without a board, as in the pure recorder tests (`KiteSurf.Trick.RecorderGradesFromVerdict`). Until this, the record was graded by `GradeLanding`, which called the timed 30 kn jump clean where the verdict said sketchy.
- **The trick book**: each finished record goes to `UKiteSurfGameInstance::RecordTrickLanding` when the game has that game instance; the book is saved with the settings, not here.

The record's rotation fields: `bRotationTracked` (the attitude was simulated in the air), `Inversions` (in order), `SpinHalfTurns` and `SpinSense`, `SpinDeg` (what the half turns came from), `LandingStance`, `NetHeadingDeg`, and `RollStartSinceTakeoffSeconds`, when the first inversion's rotation started (the start of the run of steps turning at 90 deg/s or faster that led into it; negative when nothing inverted). `TrickRecognition::SignatureFromJump` puts the rotation into the signature, and the roll start against the yank of the first completed kite or megaloop gives the loop its early or late roll (`LoopRollTiming`, 0.1 s either side), so a back roll inside a megaloop names as "Megaloop back roll", "Early megaloop back roll" or "Late megaloop back roll". `LandingCause` is the verdict's cause.

`GetLiveJump()` is the jump in progress (take-off facts, height and airtime so far, the rotation credited so far) with the loops flown since the take-off.

The HUD shows a **trick card** under the jump readout after every jump of a metre or more, for four seconds:

```
Straight air  CLEAN  14 pts
3.6 g landing
```

The first line is in the grade's colour: STOMPED green, CLEAN white, SKETCHY amber, CRASH red. The points are what the session paid (`Score.Total x RepeatFactor`); a repeat adds `(repeat 75%)`. The grade is the board's landing verdict's. When the verdict named a cause, which it does only for a sketchy landing or a crash, the card gets one more line in the grade's colour, the cause the verdict picked (`AKiteSurfHUD::LandingCauseLine`, T2.6):

```
Straight air  CRASH  0 pts
4.9 g landing
Under-rotated: commit the roll earlier
```

| Cause | Line |
| --- | --- |
| `UnderRotated` | Under-rotated: commit the roll earlier |
| `OverRotated` | Over-rotated: stop the turn sooner |
| `Sideways` | Board sideways at touchdown |
| `Inverted` | Upside down at touchdown |
| `KiteTooLow` | Kite too low at touchdown |
| `TooHard` | Landed too hard: redirect the kite |
| `BoardOff` | Board not caught |
| `BarLost` | Bar lost |
| `PassUnfinished` | Pass not finished |
| `BoardNotAligned` | Board not lined up with the feet |
| `FootOutOfStrap` | Back foot still out of the strap |
| `FootLate` | Back foot back in too late |
| `BoardCaughtLate` | Board caught late: let go sooner |

A stomped or clean card has no cause line, because the verdict names no cause for those. The timed 30 kn jump's verdict is sketchy, too hard (a sink over 6 m/s), and its card now says SKETCHY with the too-hard line; before the grade came from the verdict, the card said CLEAN and hid the cause. While a jump is in the air and has something to name, a **ticker** names it live in the same place: a completed kite loop ("Kiteloop", then "Double kiteloop") and the rotation as it is credited ("Back roll" from the moment the rider is inverted, then "Double back roll"; a flat spin as "Backside 180", then "Backside 360"). Landing replaces it with the card. A scripted pre-wind back roll on the timed jump is "Back roll" in the ticker, the record and the card (`KiteSurf.Trick.CardNamesBackRoll`), the same jump with no rotation input stays "Straight air" (`KiteSurf.Trick.StraightJumpStaysStraightAir`), and a roll coming down 80 deg short crashes with the under-rotated line (`KiteSurf.Trick.UnderRotatedCrashShowsCause`).

`kitesurf.Jumps` logs the session as CSV lines tagged `jumpcsv` in `LogKiteSurf`: index, outcome, name, height (m), airtime (s), distance (m), landing g, peak line tension (N), completed loops, points. `grep -o 'jumpcsv,.*' Saved/Logs/KiteSurf.log | cut -d, -f2-` gives the CSV.

## Rider rotation

`URiderAttitudeComponent` (`Source/KiteSurf/Public/Tricks/`) is the rider's rotation in the air for tricks (T1.2 in `docs/tricks.md`). It is **wired**: `AKiteRiderPawn::StepSimulation` steps it after the line force and before `StepBoard`, every fixed step (`StepRiderAttitude`), and the board flies and lands with it.

- **Inputs** (`FAttitudeInputs`): the board's state at the start of the step, its velocity, this step's line force and taut flag, the height above the water and its normal, the board's vertical acceleration (measured step to step, filtered over `VerticalAccelFilterSeconds`, 0.1 s; the take-off starts it from free fall), the load and edge at the last step on the water (the pop zeroes the board's load), the travel side latched at the take-off, and three controls. On the water it copies the riding pose (`ComputeSlavedBodyQuat`: the stance facing and the riding lean from the simulation's own state, so the take-off is the same at any frame rate).
- **Controls** (T1.4; gated by `IA_Rotate` since batch A, `docs/tricks/review.md` section 4). The left
  stick and WASD (`IA_Edge` for X, `IA_WeightShift` for Y) are read by what the rider is doing; there
  is no rotation action of their own (`docs/tricks/README.md` decision 7), but a held modifier,
  `IA_Rotate` (LeftShift on the keyboard, LT on the gamepad, digital past half travel), decides
  whether the stick reaches the pre-wind or the air rotation at all. Without it the stick is always
  the board's carve and weight shift, so a plain jump stays straight: holding S for the tail weight,
  or carving hard, through an ordinary take-off no longer winds anything up. The motion bar and the
  mouse bar fly only the kite, so they work alongside it.

  | Rider is | Left stick / WASD | Jump button |
  | --- | --- | --- |
  | On the water | Carve (X) and weight shift (Y), as always | Press and hold: load |
  | Loading (jump held on the water), `IA_Rotate` also held | The pre-wind. The board keeps the carve and weight shift it had when the load started (`bPreWindLatchesBoardInput`, on by default), so the stick does not also carve | Let go: pop, with the pre-wind |
  | Loading, `IA_Rotate` not held | The carve and weight shift, exactly as on the water (no latch, no pre-wind) | Let go: pop, straight |
  | In the air, `IA_Rotate` held | The rotation stick: X towards the side of the screen the rider's back is on is a back roll, the other way a front roll; Y pulled (S) a backflip, pushed (W) a front flip; X and Y together tilt a roll's axis, down towards more inverted, up towards a spin | Press and hold: tuck (spins faster); let go: stretch out |
  | In the air, `IA_Rotate` not held | Nothing: the board keeps the carve and weight shift it landed with | Press and hold: tuck; let go: stretch out |

  - **Pre-wind**: winds up over `PreWindBuildSeconds` (0.5 s) to full while the load and `IA_Rotate`
    are both held and the stick is past `PreWindStickThreshold` (0.3); with no stick held, or the
    modifier not held, there is none. The last direction held is what the take-off uses, so letting
    go of the stick as you pop does not lose it, and letting go of the modifier and the jump button
    in the same frame still gives the trick (`RotateReleaseGraceSeconds`, 0.1 s); letting the modifier
    go any earlier than that while still loading clears the pre-wind
    (`KiteSurf.Trick.RotateLetGoBeforePopCancels`). Holding S for the tail weight through an ordinary
    load, with the modifier up, no longer winds a backflip
    (`KiteSurf.Trick.TailWeightIsNotABackflip`); with the modifier held it still does, exactly as
    before (`KiteSurf.Trick.RotateHeldPicksBackRoll` and its front-roll twin for the carve case).
  - **Screen side**: stick X is turned into the rotation's X by `GetScreenBackSign()`, +1 when the rider's back is on the right of the chase camera's view (`ComputeScreenBackSign`: the horizontal back against the camera's right). It is latched when the load starts, or at a take-off without a load, and held for the whole airtime, so the camera swinging round in the air does not swap the sides (`KiteSurf.Input.BackRollSideFollowsScreen`, on both tacks).
  - **Roll or spin**: since batch A, `AirStickTiltWithoutPreWindDeg` is unified with the roll's
    `DefaultRollAxisTiltDeg` (both 65 deg), so stick X alone is a back or front roll whether or not
    the jump left the water rotating; `RollAxisTiltRangeDeg` widened to 65 and `SpinAxisTiltMaxDeg` to
    25 so the mapping stays reachable: stick Y down tilts the roll's axis further towards inverted
    (past 90 deg for a more-inverted roll), stick Y up tilts it towards flat and, within
    `SpinAxisTiltMaxDeg` of flat (the up-diagonal, about 19 deg of tilt), it counts as a spin; stick Y
    alone is still a flip. The air control's torque cap (`AirControlFractionPerS`) makes the stick
    spin build up: a bare attitude under 800 N held on the up-diagonal for 2.5 s turns 359 deg about
    up without tilting past 36 deg, and on the timed jump, with the modifier held, the rider turns
    411 deg about their own up in 2.3 s and, let go, the assist lands them at 1.8 deg of tilt
    (`KiteSurf.Input.AirSpinReachable`; `KiteSurf.Trick.RotateStickMapping` is the pure mapping: (1,
    0) a roll at 65 deg, (0.71, 0.71) a spin, (0.71, -0.71) a roll past 90 deg, (0, ±1) a flip).
  - **Letting go** of the stick lets the landing assist work: it acts only with no stick input, which
    is also true whenever `IA_Rotate` is not held, since the stick never reaches the air rotation
    input then (`KiteSurf.Trick.AirStickNeedsRotate`).
  - **Tuck**: only a press that starts in the air tucks; the press that loads and pops, or a button still held when the kite lifts the rider off, does not until it is pressed again. The press in the air also sets the board's crouch for the landing, as before; it is not gated by `IA_Rotate`.
  - **On the timed jump** (30 kn, the recommended kite, through the player's handlers, `KiteSurf.Input.AirStickRolls`): Shift (or LT), S, jump, the stick towards the back for the pre-wind, let go to pop with the stick held on for 0.15 s: one inversion, upright again at 2.1 s (2.7 s before batch B's tension-independent line torque and finishing turn below), landed by the assist. **Batch B** (`docs/tricks/review.md` section 4) makes how long the stick is held matter more directly: held, the control cap covers the line torque too, so the achieved rate tracks the stick regardless of tension; released, a capped turn finishes the roll forward instead of coasting on whatever momentum is left. So the stick in a roll is for a rider who wants more of it (holding longer turns further, `KiteSurf.Trick.HoldRotateCountsRolls`) as much as it is for a rider short of rotation (the 9 m kite in 24 kn, below, no longer short of it either).
  - **Scripted path**: `SetPreWind(FVector2D)`, `SetAirRotationInput(FVector2D)` and `SetTuck(float)` set the controls directly in rotation axes (stick X +1 back roll, -1 front roll; Y -1 pulled, a backflip), with no screen-side mapping and no `IA_Rotate` gate; calling one, or `ApplyScriptedInput`, takes the controls over from the player's stick until a handler fires again (`IsPlayerRiderInputActive`). From the console: `kitesurf.PreWind <x> <y>` and `kitesurf.Input <steer> <sheet rate> <turn> <weight shift> <raw steer> <air rot x> <air rot y> <tuck>` (scripted, ungated), and `kitesurf.Stick <x> <y>`, `kitesurf.JumpButton <0|1>` and `kitesurf.RotateButton <0|1>` (the player's left stick, jump button and rotation modifier, through the same handlers as the keys and pad).
- **The board**: in the air the board is the strapped board (body times strap offset); the root keeps only its heading, held when the nose points nearly straight up or down. `AirSpinRate`, the auto-align and `AirWeightShiftPitchDeg` are not used while the attitude is live. Off (`bUseRiderAttitude` false, or no component), the board flies as before.
- **What is drawn**: the drawn board (`BoardVisual`) takes the attitude's board between the last two steps, placed so the rider turns about their centre of mass (`ComAboveBoardCm` above the board), and eases back onto the root over `RiderHandoverSeconds` (0.2 s) after the landing; a crash or a reset puts it back at once. The jointed rider takes the attitude's body quaternion in the air: over the same 0.2 s from the take-off, and back after the landing, the torso and the pelvis line blend from the riding pose, so the pelvis starts exactly where the riding pose had it. The drawn crouch lets go no faster than the board's `LoadReleaseRatePerSec`, so the pop (which zeroes the board's load) no longer jumps the pelvis 30 cm in a frame: at 60 fps the pelvis moves at most 7 cm a frame against the root through a back roll, against 5 cm through a straight jump (`KiteSurf.Trick.BoardVisualFollowsAttitude`). The camera ignores all of it: in the air it follows the flight and its pivot sits straight above the root, and it never rolls (measured 0.0000 deg through a roll).
- **On a real jump** (the phase 2 timed jump at 30 kn on the recommended kite, the jump button held through the send with a full back-roll pre-wind, `KiteSurf.Trick.BackRollFromPreWindOnRide`): 4.9 s in the air, the chest turns to the tail first, the rider is inverted 0.52 s after the take-off and upright again at 2.25 s, one inversion, landing at 2 deg of tilt and 3 deg of yaw (sketchy, because the sink is hot). Before batch B's tension-independent line torque and finishing turn, the lines held them 60 to 80 deg off upright until the last second, where the assist alone brought them round; upright now comes 0.7 s sooner, from the roll itself rather than from the assist's last-second save. With no input the same jump never inverts, tilts at most 22 deg, keeps the board along the flight and lands at 2 deg of tilt and 3 deg of yaw (`KiteSurf.Trick.NoInputNoRotationOnRide`). 30, 60 and 120 fps give the same rotation (`KiteSurf.Trick.RotationStepRateIndependent`).

The model, one fixed step (SI inside, cm and kg*cm/s^2 only at the boundary):
- **State**: the body quaternion and the angular momentum L about the centre of mass. The inertia is diagonal in the body frame (Front, Right, Up) and blends from stretched to tucked, so `omega = I^-1 L` and a tuck spins the rider faster with no extra rule.
- **Take-off**: the rotation starts from the kinematic pose on the water, so there is no pop. A pre-wind gives a target rate on the chosen axis: the full rate, times how far the pre-wind was built, times `PreWindLoadFloor + (1 - PreWindLoadFloor) * load`. That axis is committed.
- **Torques**:
  - **Line torque**: `LineTorqueScale * r x F` at the hook (`HookOffsetFromComCm`), and only while the lines are taut. It pulls Up towards the lines and does no work on rotation about them. Hanging still, the rider leans back atan(12/20) = 31 deg. **Batch B** (`docs/tricks/review.md` section 4): while hooked and an axis is committed to a real trick, the part of this torque along that axis is capped at `CommittedLineTorqueMaxNm`, so it no longer scales with how hard the lines pull; the swing off that axis stays. Never applied unhooked, where this torque is the raley and the S-bend.
  - **Air control**: the stick sets a target rate. The torque is capped at `AirControlFractionPerS` of a full pre-wind per second, so the take-off decides most of the rotation. Held and hooked, the cap also covers the line torque above along the same axis (batch B item 2), so the achieved rate tracks the stick regardless of tension.
  - **Finishing turn (batch B item 3)**: with no stick input, hooked, and an axis still committed, a capped torque keeps it turning forward at no less than `FinishMinRateDegS` until the body is upright again, instead of hanging short or stalling; from there the axis lets go to posture damping below, so a long, undamped hold does not coast round into a turn nobody asked for once it is done.
  - **Landing assist**: a PD towards the nearest valid attitude, which is upright with the board along the travel, either way round. It acts only with no stick input, under `AssistWindowSeconds` from contact and within `AssistMaxErrorDeg`.
  - **Travel align**: with no rotation committed (no pre-wind, no stick held this jump), no stick and the assist not acting, a yaw PD about world up keeps the board pointed along the flight, either end first, as the kinematic auto-align did: the kite drags the flight round by about 60 deg on the timed jump, and without it the board came down 65 deg off its course. It comes in over `StrapSettleSeconds` after the take-off.
- **Posture damping and drag**: posture damping decays rotation off the committed axis, or all rotation when no axis is committed; drag acts on every axis. Both are exact exponential decays, so they cannot overshoot at any step size.
- **Rotation**: the free rigid-body motion for the step, exact for a symmetric top. With no torque, |L| and the energy are conserved.
- **Board**: the strapped board is the body times a strap offset. The offset eases from the take-off heel and pitch to flat under the feet.

The tunables are under the category `Tuning|Rotation`:

| Property | Default | Notes |
| :--- | :--- | :--- |
| `InertiaStretchedKgM2` / `InertiaTuckedKgM2` | (13, 13, 2) / (7, 7, 1.5) kg*m^2 | Front, Right, Up; rider plus board. |
| `TuckSmoothSeconds` | 0.15 s | Critically damped tuck. |
| `HookOffsetFromComCm` | (12, 0, 20) cm | From the centre of mass, not the pelvis (`HarnessHookOffsetCm`). |
| `LineTorqueScale` | 0.1 | Calibrated: see below. |
| `CommittedLineTorqueMaxNm` | 19 N*m (new in batch B) | `LineTorqueScale` * `HookOffsetFromComCm`'s length (m) * the 800 N hang-tension calibration. Caps the line torque along a committed axis while hooked; the swing off it stays uncapped. |
| `PreWindRollRateDegS` / `PreWindFlipRateDegS` / `PreWindSpinRateDegS` | 250 / 260 / 360 deg/s | Full pre-wind at full load. |
| `DefaultRollAxisTiltDeg` / `RollAxisTiltRangeDeg` | 65 / 65 deg | A tilt of 65 deg is needed so that a default roll counts as an inversion. The tilt stops at 0 (flat); widened from 45 in batch A so the up-diagonal still reaches a spin once `AirStickTiltWithoutPreWindDeg` is unified with this. |
| `AirStickTiltWithoutPreWindDeg` | 65 deg (0 before batch A) | The air stick's tilt before stick Y on a jump with no pre-wind. Unified with `DefaultRollAxisTiltDeg` in batch A, so stick X alone is a roll "on every jump" as the plan originally asked, now that `IA_Rotate` gates whether the stick reaches it at all; 0 made it a flat spin. |
| `FlipSectorDeg` / `FlipSectorHysteresisDeg` / `SpinAxisTiltMaxDeg` | 20 / 5 / 25 deg | Stick mapping. `SpinAxisTiltMaxDeg` widened from 20 in batch A, with the tilt range above, so the up-diagonal (about 19 deg of tilt) still counts as a spin. |
| `PreWindLoadFloor` | 0.5 | |
| `AirControlFractionPerS` / `AirControlResponseSeconds` | 0.3 1/s / 0.25 s | |
| `PostureDampingPerS` / `PostureMaxTorqueNm` | 3 1/s / 60 N*m | |
| `AirAngularDragPerS` | 0.05 1/s | |
| `FinishMinRateDegS` | 120 deg/s (new in batch B) | Letting go of a committed, hooked rotation keeps it turning forward at no less than this until upright, capped the same way as the air control. |
| `AssistStrength` / `AssistWindowSeconds` / `AssistMaxErrorDeg` | 1 / 1.0 s / 90 deg | The plan's 0.7 s and 60 deg missed the rolled rider on a real jump, before batch B held them 60 to 80 deg off upright until the last second; now the finishing turn above gets them upright on its own, 0.7 s sooner on the timed jump (2.25 s, not 2.97). |
| `AssistNaturalFreqHz` / `AssistDampingRatio` / `AssistMaxTorqueNm` | 1.2 Hz / 0.9 / 120 N*m | |
| `TravelAlignNaturalFreqHz` / `TravelAlignDampingRatio` / `TravelAlignMaxTorqueNm` / `TravelAlignMinSpeedCmS` | 0.8 Hz / 1 / 40 N*m / 200 cm/s | 0 Hz turns it off. |
| `StrapSettleSeconds` / `ComOffsetSettleSeconds` | 0.3 / 0.5 s | |

Every default is an *estimate*.

**Calibration.** `LineTorqueScale` and `PreWindRollRateDegS` were set together on the bare component: a full pre-wind back roll at full load, against 800 N of hang tension pulling straight up. That is the worst case for the line torque, since the roll axis is 65 deg off the line.
- With the plan's starting values (0.15 and 200 deg/s), the rider tips half over and falls back the way they came. That is not a roll.
- Just above the energy needed to get over the top, the duration climbs steeply, past 3 s.
- At 0.1 and 250 deg/s the roll goes round in 1.76 s, and 1.70 to 1.85 s at 720 to 880 N, inside the 1.5 to 2.5 s target (`KiteSurf.Trick.BackRollFromPreWind`).
- On the real timed jump (30 kn, the recommended kite, about 2 kN as the rider leaves the water) the same pre-wind goes over once: inverted at 0.52 s, upright again at 2.25 s (2.97 s before batch B; `KiteSurf.Trick.BackRollFromPreWindOnRide`).
- In a `-game` run on the 9 m kite in 24 kn, which pulls 3.5 kN at the pop, the pre-wind alone used to turn the rider only to horizontal: they came down 60 to 77 deg over and crashed, under-rotated, unless the player held the air stick towards the back roll and tucked for the first second to take them over. **Batch B** (`docs/tricks/review.md` section 4, problem 2) caps the line torque's pull along the committed axis instead of leaving it to scale with the tension: the bare component now lands the same pre-wind clean, with one inversion, from a light 400 N ride up to this 3.5 kN send (`KiteSurf.Trick.BackRollLandsAcrossTension`), so the stick is no longer needed just to get over the top at this kite and wind.

## Grabs and the one-footer

T2.1 and T2.2 in `docs/tricks.md` and `docs/tricks/T2.md`. `FGrabState` (`Tricks/GrabState.h`) is a small pure class the pawn owns and steps in the fixed step before the rider attitude (`AKiteRiderPawn::StepGrabs`), so the attitude takes the grab's tuck and the board grades the foot if it lands that step. The tracker reads its grab log (`UTrickTrackerComponent::SetGrabSource`).

**Controls** (in the air only; on the water the buttons do nothing for now):

| Action | Keyboard | Gamepad | Input action |
| --- | --- | --- | --- |
| Grab with the front hand (hold) | Q | LB | `IA_GrabFront` |
| Grab with the back hand (hold) | E | RB | `IA_GrabBack` |
| Pick the zone while a grab button is held | W / S: nose / tail; A / D towards the chest: toe edge, towards the back: heel edge | Left stick, same directions | (the rider stick, `IA_Edge` / `IA_WeightShift`) |
| Back foot out of its strap (hold) | C | Left stick click (L3) | `IA_OneFoot` |

- **Only a press in the air grabs.** A button held from the water into the air does nothing until pressed again, as with the tuck.
- **The stick picks the zone, not the rotation.** While either grab button is held in the air, the stick's rotation input is ignored: no control torque, and the rotation keeps its momentum. The zone uses the same screen-side mapping as the air stick (`GetScreenBackSign`): the stick towards the side of the screen the chest is on is the toe edge. The strongest push during the reach picks the zone; it is latched when the hand reaches the board. Inside the deadzone (0.5) the zone is the toe edge: Mute for the front hand, Indy for the back.
- **One hand at a time.** Both grab buttons together are the board-off (T2.3, below), never a double grab: pressing both at once, or one while the other is held, takes the board off the feet, and a grab in progress ends there (logged with its hold so far).
- **Names** (`TrickNaming::GrabName`): front hand Nose, Mute, Melon, Seatbelt; back hand Crail, Indy, Stalefish, Tail (nose, toe edge, heel edge, tail).

**Timing.** The hand reaches the board over `ReachSeconds` (0.2 s); the hold counts from the step it gets there. Letting go (or landing) ends the grab and the hand goes back to the bar over `ReturnSeconds` (0.15 s). Every grab goes into the jump record as an `FTrickGrab` (hand, zone, hold seconds; a release during the reach logs a hold of 0). `TrickRecognition::SignatureFromJump` keeps only grabs held at least `GrabMinHoldSeconds` (0.3 s), so a shorter grab is neither named nor scored; a counted grab scores 0.2 plus up to 0.2 more for a hold up to 1.5 s (`TrickScoring`). A jump with one counted grab and nothing else is named after it ("Indy"), and the ticker names it as soon as it counts.

**The tuck.** A grab asks for its zone's tuck (`FGrabState::TuckForZone`: 1 on the edges, 0.8 on the nose and tail) times the reach, on top of the jump-held tuck, into the attitude's tuck spring. So a grab spins the rider faster: on the timed jump's pre-wind back roll the rate from 0.5 to 1 s after the take-off goes from 125 to 233 deg/s with an Indy held (x1.87, front inertia 13 to 7.2 kg*m^2; `KiteSurf.Trick.GrabOnRide`).

**The pose.** The arms are too short to reach the board standing (#76), so the drawn rider (`UpdateRiderPose`) does three things, scaled by the reach:
- the torso folds forwards at the hips (`FRiderRigInput::TorsoPitchDeg`, `FGrabState::TorsoFoldDegForZone`: toe edge 55 deg, nose and tail 40, heel edge 15); the fold is about the hip axis, so the legs do not move;
- the body holds still (`FRiderRigInput::PelvisAnchor`) and the drawn board is pulled towards the grabbing hand's shoulder until the socket is `GrabReachFraction` (0.92) of the arm's reach away, at most `GrabMaxBoardPullCm` (60 cm), so the knees come up; only the drawn board moves, never the physics root, and only while the attitude draws it;
- the grabbing hand goes from the bar to its socket (`BoardGrabPoints::SocketFor`) through `RiderRig::SolveArmsPerHand`, the elbow out; the other hand stays on the bar and both feet stay in their straps.
On the timed jump the Indy pulls the board about 50 cm, and the hand is on the socket (0.00 cm off) with the feet in the straps (0.000 cm) for the whole hold (`KiteSurf.Trick.GrabOnRide`).

**The one-footer.** Held in the air, the back foot comes out of its strap over `FootOutSeconds` (0.12 s) to `OneFootKickStanceCm` (off the tail, on the heel side, lifted: stance (-58, -16, 24) cm; `FRiderFootInput::AnkleTarget`) and goes back over `FootReturnSeconds` (0.15 s) when let go. Out fully for `MinOneFootSeconds` (0.3 s) the jump is a one-footer: `FJumpRecord::bOneFooter` (and `OneFootSeconds`), named "One-footer" and scoring 0.2. The foot must be back by the touchdown: the pawn hands the board `FGrabState::GetFootAtTouchdown()` every step (`SetRiderBackFoot`) and the landing grades it (`FLandingInputs::BackFoot`):
- in its strap: no change;
- on its way back (out less than half way, let go 0 to 0.075 s too late): at best **sketchy**, cause `FootLate` ("Back foot back in too late");
- half way out or more: a **crash**, cause `FootOutOfStrap` ("Back foot still out of the strap").
The plan (`T2.md` T2.2) reads it this way: a foot nearly back is a sketchy landing, a foot still out cannot take the landing. On the timed jump, let go about 0.5 s before the touchdown the landing stands (sketchy, too hard, as without the trick); held to the water it crashes with `FootOutOfStrap` on the card (`KiteSurf.Trick.OneFooterFootReturns`).

**Scripted path.** `SetTrickInput(bFront, bBack, bOneFoot, ZoneStick)` holds the buttons and the zone stick in rotation axes (X -1 toe edge, +1 heel edge, Y +1 nose, -1 tail), with no screen-side mapping; from the console `kitesurf.Trick <front 0|1> <back 0|1> <one foot 0|1> [<zone x> <zone y>]`. The player's handlers are `OnGrabFrontPressed` and so on.

Not yet: steering with fewer hands on the bar (the plan's steer authority), through-the-legs grabs, a hold timer on the HUD and a grab sound.

## Board-off

T2.3 in `docs/tricks.md` (3.1, 6.3) and `docs/tricks/T2.md`. `FBoardOffState` (`Tricks/BoardOffState.h`) is a pure class owned by `FGrabState` (`GetBoardOff()`) and stepped with it in `AKiteRiderPawn::StepGrabs`, from the chord of the two grab buttons. No new input action: the chord of `IA_GrabFront` and `IA_GrabBack`.

**Controls** (in the air only):

| Action | Keyboard | Gamepad |
| --- | --- | --- |
| Take the board off the feet (hold both) | Q + E | LB + RB |
| Pick the variant as it comes off | W: superman; S: tic tac; A / D: board pass; centred: board-off | Left stick, same directions |
| Catch it again | Let go of either | Let go of either |

- **Only a press in the air starts it**: both buttons held, made by a fresh press of either in the air (a chord held from the water does nothing, as with the grabs). A grab in progress ends; no grab starts while the board is off the feet.
- **Phases and timing** (every value an *estimate*, `FBoardOffTuning`): the board comes off over `RemoveSeconds` (0.25 s), is held, and letting go of either button starts the re-catch, `RecatchSeconds` (0.3 s) back to the straps from wherever the removal had got to. Pressing the chord again during a catch takes it off again.
- **The variant**: the strongest push of the stick during the removal (rotation axes, the same screen-side mapping as the grab zone; deadzone 0.5), latched when the board reaches the hands: up `Superman`, down `TicTac`, sideways `BoardPass`, centred `Plain`. While both buttons are held the stick does not rotate the rider.
- **Tic tac and board pass** play out over the hold: the tic tac turns the board 360 deg about its long axis in the hand over `TicTacSpinSeconds` (0.5 s, eased), the pass carries it round the back over `BoardPassSeconds` (0.9 s, eased). Let go short of `TicTacMinDeg` (345 deg) or `BoardPassMinPhase` (0.95 of the way round) and the jump is credited as a plain board-off.

**The catch and the landing.** The pawn hands the board `FBoardOffState::GetCatchAtTouchdown()` every step (`UBoardMovementComponent::SetRiderBoardCatch`, as `SetRiderBackFoot`), and the landing grades it (`FLandingInputs::bBoardAttached`, `bBoardCaughtLate`). With t the time from letting go to the touchdown:
- t of 0.3 s or more: caught, no change to the landing;
- 0.18 to 0.3 s (the last `RecatchGraceSeconds`, 0.12 s, of the catch): at best **sketchy**, cause `BoardCaughtLate` ("Board caught late: let go sooner"), named before a late foot, the kite and the g;
- under 0.18 s, still coming off, or held to the water: a **crash**, cause `BoardOff` ("Board not caught"), before anything else.
So "0.3 s plus 0.12 s of grace" reads as the plan's window: the grace is the end of the 0.3 s catch, not time added after it. On the water a board still off goes back to the feet on its own (the landing has been graded). On the timed 30 kn jump: let go 0.57 s before the touchdown, caught in the air and landed (sketchy, too hard, as without the trick); 0.22 s before, sketchy, `BoardCaughtLate`; held to the water, a crash with "Board not caught" on the card, crashing 0.5 s later (`KiteSurf.Trick.BoardOffCaughtLands`, `KiteSurf.Trick.BoardOffNotCaughtCrashes`).

**The record.** `FJumpRecord::BoardOff` is the flight's credited variant once the board has been held `MinOffSeconds` (0.2 s), and `BoardOffSeconds` the time held (from the hands reaching it to letting go; two board-offs in one flight add up, the later variant replaces the earlier). `SignatureFromJump` copies both, `TrickNaming` names it ("Board-off", "Superman", "Tic tac", "Board pass", combined as "Megaloop board-off", "Kiteloop superman", "Back roll tic tac"), and `TrickScoring` adds its technicality: plain 0.6, superman 0.8, tic tac 0.9, board pass 1.0 (*estimates*). A board not caught still names the jump; the verdict makes it a crash (`KiteSurf.Trick.BoardOffVariantsNamed`).

**The board's inertia.** `URiderAttitudeComponent` has no board term in its inertia, so the board held away from the body is approximated with the tuck: the board-off asks the attitude for `TuckPlain` (0.6), `TuckSuperman` (0.2, the stretched body gives back most of what the board takes away), `TuckTicTac` (0.6) or `TuckBoardPass` (0.5), times the eased removal, on top of the jump-held tuck. Composing the board's inertia in the attitude (the plan's `OffsetBodyCm`) is left for later.

**The pose** (`BoardOffPose::Evaluate`, pure, in the rider frame: the pelvis and the body as the riding pose puts them). The drawn board blends from the strapped board to the held one with the eased removal (and back with the catch); only the drawn board moves, never the physics root, and only while the attitude draws it. The body holds still (`PelvisAnchor`), folds at the hips as the variant asks, and both feet leave the straps: the ankles go from the straps of the board as drawn to the variant's place, so they leave it and come back to it smoothly.
- Plain: the board in front of the hips, deck up and towards the chest, both hands on the toe rail (`ToeRailFront`, `ToeRailBack`), torso folded 20 deg, knees tucked (ankles 55 cm under the hips).
- Superman: the board out in front, deck to the rider, the back hand at the tail end of the toe rail (on top), the front hand on the bar, the legs stretched down and back behind it.
- Tic tac: the board on the back hand's side, nose forwards, toe edge on top in the back hand, turning about its long axis through the hand; the front hand on the bar.
- Board pass: the board stood on its tail, carried round the waist by its handle: the back hand to behind the back, the front hand from there, both on it only close to the middle of the back.
On the timed jump every holding hand is on its grip on the drawn board (0.00 cm off) for the whole hold, the board 60 to 90 cm from the straps, and after the catch the feet are back in the straps (0.000 cm) on the attitude's board (`KiteSurf.Trick.BoardOffCaughtLands`, `KiteSurf.Trick.BoardOffFollowsHands`). Every grip is within 92% of the arm's reach for either nose side, across the spin and the pass. The camera is not affected (it does not read the drawn board). A haptic marks the catch.

**Scripted path.** `SetTrickInput(true, true, false, Stick)` or `kitesurf.Trick 1 1 0 [<x> <y>]` holds the chord with the variant stick in rotation axes (Y +1 superman, -1 tic tac, X board pass); `kitesurf.Trick 0 0 0` lets go. The command logs the board-off's phase, variant, hold and what a touchdown now would find.

Not yet: the plan's "CATCH" prompt on the HUD, the board flip variant, steering with both hands off the bar (the plan's steer authority of 0 for the pass), and the board's own inertia in the attitude (above).

## Unhooked pop and the handle pass

T3.1 PR 2 and PR 3 in `docs/tricks/T3.md`. Unhooked (docs/movement.md, Unhooked) the pop is the same pop, but the kite stays low: its low park holds it at `LowParkElevationDeg` with the bar centred in the air too, ahead of the airborne overhead hold, so the kite pulls the hands rather than lifting the rider and the jump is nearly ballistic.

**Measured** (PR 3, `KiteSurf.Trick.UnhookedPopTelemetry` logs an `unhookpop` CSV line per frame: height, vertical speed, the line's lift and tension in body weights, the kite's elevation, sheet, board state and bar place). 20 kn, 9 m2 Loop, unhooked at 0.5 s, ridden to 8 s, loaded 0.5 s with the weight back and let go, flat water:

| Low park, stopper | Apex | Airtime | 8h/t² | Lift in the air | Ridden at | Landing |
| --- | --- | --- | --- | --- | --- | --- |
| 45 deg, 0.60 (the plan's) | 1.92 m | 1.49 s | 6.95 m/s² | 0.31 BW | 13.1 kn | Stomped, kite at 47 deg |
| 45 deg, 0.45 (**chosen**) | 1.86 m | 1.43 s | 7.34 m/s² | 0.27 BW | 11.0 kn | Stomped, kite at 47 deg |
| 40 deg, 0.45 | 1.88 m | 1.39 s | 7.79 m/s² | 0.23 BW | | |
| 35 deg, 0.60 | 1.96 m | 1.40 s | 8.03 m/s² | 0.21 BW | | Sketchy, kite too low (37 deg) |
| 35 deg, 0.45 | 1.89 m | 1.35 s | 8.27 m/s² | 0.18 BW | | |

The target is an apex of 1 to 4 m with `|8h/t² - 9.81| <= 0.3 x 9.81` (2.94). The plan's 45 deg and 0.6 met it by 0.08 m/s²; `UnhookedStopperSheet` went down to 0.45, the lowest the plan allows, for a margin of 0.47. The low park stays at 45 deg: lower is more ballistic, but the landing evaluator grades every landing with the kite under `HotLandingKiteElevationDeg` (45) sketchy (KiteTooLow), and a kite parked under about 43 deg lands under it. The cost of the lower stopper is riding speed (13.1 to 11.0 kn in 20 kn; 7.5 kn in 15 kn on the 12 m, where the pop lands with the kite at 43 deg). In 25 kn on the 7 m the pop gives 6.80 m/s², just outside the target. The same numbers at 30, 60 and 120 frames a second (`KiteSurf.Trick.UnhookedPopIsBallistic`). The same pop hooked in, the kite held where the low park had it and the sheet at the stopper until the pop, then the bar centred so the kite drifts up over the rider, floats: 7.06 m/s², the kite at 58 deg at the touchdown (`KiteSurf.Trick.HookedPopFloatsMore`).

**The handle pass.** **X or LeftShift** (`IA_Pass`), in the air while unhooked. The press waits `PassRequestBufferSeconds` (0.2 s) for the lines to be slack (under `PassSlackTensionBW`, 0.3 body weights) and the back within `PassBackToKiteDeg` (60 deg) of the kite; the bar then goes round the back in `PassDurationSeconds` (0.25 s), is lost if the lines load past `PassLoseTensionBW` (0.6) on the way, and may run on `SurfacePassGraceSeconds` (0.3 s) on the water as a surface pass. With the flick assist on (`AKiteRiderPawn::bFlickAssist`, on by default; no settings row yet), a pass started in the air dips the kite (`UKiteComponent::RequestFlick`). Landing with the lines wrapped round the body (a 360 with no pass) loses the bar.

**Naming.** The tracker reads the bar (`UTrickTrackerComponent::SetBarSource`): the passes finished in the air before the touchdown go into `FJumpRecord::Passes`, unhooked jumps are `bHooked` false, and the stance the lines' wrap lands in is `BarLandingStance`, all through `BarStateMachine::SummariseJump`; `SignatureFromJump` writes them as `ApplyToSignature` does, so the freestyle table names the jump ("Unhooked pop", "Backside 1 to blind", "Backside 3", "Back to blind", "KGB"). A pass still between the hands at the touchdown (a surface pass) is not in the record. On the 20 kn ride, a pre-wound flat backside spin with the air stick held and the pass pressed once the back is within 60 deg of the kite, the stick let go once the bar is round, lands blind as **"Backside 1 to blind"**, one air pass, Stomped, the bar kept riding away (`KiteSurf.Trick.PassOnRide`, 60 and 30 frames a second). A backside 3 is not reachable on this pop: after the pass the lines' pull at the lower back swings the rider back to face away from the kite (with the stick still held it lands with the lines wrapped and the bar is lost), and the T1 spin rates give about 180 deg in the 1.4 s.

## Freestyle: the raley, the S-bend and flips

T3.2 and T3.3 in `docs/tricks/T3.md`. Unhooked, the lines pull at the hands (`LineAttach`), so where the arms are decides what the line does to the body.

**The raley.** Push the bar out (the right stick, triggers or keys forward: arm extension 1) and pop with no rotation input. With both hands on the bar in front and the arms at `RaleyArmExtension` (0.85) or more, the pawn tells the attitude the raley's arms are out (`AKiteRiderPawn::HasRaleyArms`, `FAttitudeInputs::bRaleyArms`). The line torque at the hands (the shoulders above the centre of mass, `HandsLineTorqueScale` x `r x F`) swings the body's Up towards the kite, and the landing assist waits while the body swings out (`bAssistWaitsForRaleySwing`); it acts again as the body swings back under, or as soon as the arms come in. Pulling the bar in after the peak shortens the lever (the hands at the hips pull the other way) and brings the board back under sooner. Hooked in the hook sits close to the centre of mass and its torque is scaled by `LineTorqueScale` (0.1), so a hooked pop does not raley.

**Measured** (`KiteSurf.Trick.RaleyFromUnhookedPop` and the tests next to it; 20 kn, 9 m², unhooked at 0.5 s, ridden to 8 s, the bar set, loaded 0.5 s with the weight back, flat water). The lines are slack for the first 0.5 s of the unhooked pop (it is near ballistic, see above), so the line swings the body out in the second half of the 1.43 s flight and the swing peaks near the touchdown:

| Case | Peak tilt from upright | Named | Landing |
| --- | --- | --- | --- |
| Arms out, `HandsLineTorqueScale` 1.0 (#104's value) | 57.4 deg | Unhooked pop | Crash, under-rotated |
| Arms out, 1.25 | 60.8 deg | Raley | Sketchy |
| Arms out, **1.4 (the default)** | **62.4 deg** | **Raley** | Sketchy |
| Arms out, 1.5 | 63.3 deg | Raley | Sketchy |
| Arms out, 1.4, the bar pulled in at 60 deg | 61.2 deg | Raley | Sketchy |
| Arms out, 1.0, landing assist not held off | 19.0 deg | Unhooked pop | Clean |
| Arms at 0.1, 1.4 | 22.0 deg | Unhooked pop | Clean |
| Hooked in | 7.8 deg | Straight air | Stomped |

So 1.0 is not enough on this pop: the plan's pendulum check (docs/tricks/T3.md 1.1) assumed 750 N from the take-off, and here the lines carry nothing for the first 0.5 s and 520 to 610 N after that, against posture damping at its 60 N*m cap. 1.4 makes the effective lever 0.59 m, tricks.md's "0.5 to 0.7 m" and inside the plan's 0.42 to 0.9 m. The peak is the same at 60 and 240 frames a second (62.4 deg both; `KiteSurf.Trick.RaleyStepRateIndependent`).

**Since the feel epic** (`docs/physics/feel.md`, workstream E; the table above is the pop before it). The loaded pop takes the rider up harder (2.4 m and 1.53 s on the same ride) and leaves the lines less to swing the body out with: the arms-out pop peaks at **53.0 deg** in 20 kn on the 9 m², 49.6 deg in 16 kn on a 12 m², 67.6 deg in 25 kn on a 7 m² and 85 deg in 30 kn on the 9 m² (overpowered: the bar was pulled from the hands, a crash; since the grip slips before it goes, workstream E part 3, the bar is kept through that pop, `KiteSurf.Trick.OverpoweredUnhookedIsRecoverable`; the swing was not measured again). With the bar at the middle it is 18.6 deg, with the arms at 0.1 29 deg, hooked in 12 to 14 deg. `RaleyMinTiltDeg` is therefore 45, from 60, and the 20 kn pop is a "Raley", Sketchy, again.

**Recognition** (`FRaleyRecognizer`, `Tricks/RaleyRecognizer.h`, stepped by the jump recorder next to the rotation recogniser). A raley is unhooked, the largest tilt of Up from world up past `RaleyMinTiltDeg` (45; 60 until the feel epic, below), no inversion, Up leaning towards the kite on the water within 40 deg at its most tilted, and the raley's arms out as the tilt went past it (an under-rotated flip with the arms in is not a raley; pulling in after that still is). `FJumpRecord::bRaley`, `MaxTiltDeg` and `TakeoffMove` (S-bend, raley, the first inversion, or a pop) carry it; the freestyle table names it "Raley", "Raley to blind", "Krypt", "313".

**The S-bend and the hinterberger.** With the raley's arms out, a roll pre-wind (stick X) and the roll stick in the air turn the body about the lines instead of the roll axis (`URiderAttitudeComponent::LineRollAxisBody`): backside is about -Sigma x the line, the back roll's sense. The recogniser integrates omega . line while the arms are out; 270 deg or more with no pass is an S-bend (backside) or a hinterberger (frontside), whatever inversions the overhead turn made are its own (dropped), and its turn is the body spin the table reads. On the 20 kn ride, the pre-wind and the stick held through the flight: frontside -396 deg about the lines, **"Hinterberger"**, Sketchy; backside 339 deg, an S-bend, but named "S-bend + backside 360 to toeside" and crashed sideways (`KiteSurf.Trick.SBendFromRaleyRoll`). That is a known gap: the turn about the lines starts with the body upright, before the raley has lined it up with them, so the bar's wrap (held only with the line within 26 deg of the body's long axis) counts part of it.

**Flips.** Stick Y in the pre-wind is a flip about the body's side axis, pulled a backflip, pushed a front flip. Hooked in, it was scaled by `HookedFlipScale` (0.35) and still under-rotated and crashed (below); **batch B** (`docs/tricks/review.md` section 4, problem 3) takes it to 0, so a hooked flip pre-wind now commits nothing at all (`KiteSurf.Trick.NoHookedFlip`). Full flips are unhooked (tricks.md 6.3). Unhooked, a flip pre-wind pulls the arms in to `FlipArmExtension` (0.15) from the wind-up to the touchdown, so the line does not swing the body against the flip; moving the bar ends it for that jump (`AreFlipArmsIn`). With `bTantrumBackHandOff` (on), a backflip's take-off takes the back hand off the bar (`FBarInputs::bReleaseBack`: front hand only, the lines at the front shoulder) until the time to contact is under `RegrabBeforeContactSeconds` (0.4 s). On the 20 kn ride the pre-wind with the stick and the tuck held for half a second: **"Tantrum"**, one backflip, front hand only for 62 of 85 air frames, Clean (369 deg about the flip axis); pushed, **"Front flip"**, Clean (363 deg); the same backflip hooked used to turn 137 deg and crash inverted, and now turns about 31 deg (the hang lean only) and lands Stomped as a Straight air, no inversion (`KiteSurf.Trick.TantrumIsBackFlip`, `FrontFlipUnhooked`, `HookedFlipUnderRotates`). Without the stick and the tuck the pre-wind alone does not finish a flip in the 1.4 s: the landing assist acts from 0.2 s after the pop (its window is 1 s) and the line twists an inverted body once it loads.

**One hand off.** Unhooked in the air a grab button takes that hand off the bar first (the bar machine's `bReleaseFront` / `bReleaseBack`): the other hand holds the bar alone, the lines pull at its shoulder (which rolls the body, `KiteSurf.Trick.OneHandAttachRolls`), and the hand is back on the bar when the grab's hand is (`KiteSurf.Trick.UnhookedGrabTakesHandOff`). Hooked, both hands stay on the bar as before. The board-off's two buttons unhooked keep the front hand on the bar (an open question: an unhooked board-off needs both hands off it).

## Jump guide
A small cue at the bottom centre of the riding HUD, under the rider, that walks a player through a big jump (`UI/KiteSurfJumpGuide.h`: `KiteJumpGuide::Evaluate` is the state machine, `ReadRide` what it reads off the pawn; `AKiteSurfHUD::UpdateJumpGuide` / `DrawJumpGuide`). One short line with a thin fill meter under it:

| Stage | Shown while | Line | Meter |
| :--- | :--- | :--- | :--- |
| BUILD | Riding on the water | `BUILD SPEED` under 80% of the full speed, else `KITE LOWER` with the kite above 35 deg on the clock, else `RIDE UPWIND · HOLD JUMP` (`HOLD JUMP` once the board points 5 deg above the beam); with JUMP held `EDGE HARDER` / `HOLD THE EDGE` | 25% board speed (full at 0.6 of the wind, 20 kn at most), 15% the kite low on the riding side (25 to 45 deg), 10% the heading upwind of the beam (full at 10 deg), 50% how long JUMP has been held, against the board's `LoadTearOffSeconds` (2 s) |
| SEND | JUMP held for those 2 s, or held with the kite already above 40 deg | `SEND KITE TO 12` | The edge load (`GetHeldEdgeLoad`) against 1.9 body weights |
| POP | JUMP held, the edge loaded with 1.9 body weights or more, the kite between 36 and 10 deg short of 12 on the riding side | `POP!` in gold, pulsing | Full |
| Late | The kite past 10 deg with a body weight or more still on the edge | `POP NOW` | Full |

It is hidden in the air, during a landing, a crash or while floating, with the kite down, during a kite school lesson (the lesson layer has its own prompts) and when switched off: Settings > JUMP GUIDE: ON/OFF, next to TOUCH POWER, saved as `UKiteSurfSaveGame::bJumpGuide` (default on; a save from before the setting loads with it on). The console variable `kitesurf.HUD.JumpGuide` overrides the setting: 1 on, 0 off, -1 (default) follows it. It is the lowest thing in the bottom-centre stack (`FKiteHUDLayout::AlertBottomY`), placed in the band the touch controls leave free (`CentreBand`), so notices and kite alerts stack above it and it never sits under the BOARD stick, JUMP or the trick buttons (`KiteSurf.HUD.JumpGuide.ClearOfTouchControls`: iPhone 2622x1206 with its safe area, iPad Pro 13 2752x2064, desktop).

**Where the window comes from.** `KiteSurf.Jump.GuideWindowFindsMaxPop` (`Tests/JumpGuideSweep.h`) flies the feel benchmark's ride on the 9 m^2, holds JUMP for the 2 s the meter asks, sends the kite with a full bar and lets go every 1/30 s of the send (`GUIDESWEEP` lines in the log, `GUIDEWINDOW` the summary). Measured under `-nullrhi`:

| | 20 kn | 30 kn |
| :--- | :--- | :--- |
| Best pop | 8.0 m, 1.32 s after the send: kite 25 deg short of 12, 50 deg up, 2.6 body weights on the edge | 22.9 m, 0.85 s: kite 28 deg short of 12, 49 deg up, 5.9 body weights |
| The guide's POP window | 1.18 to 1.45 s (0.30 s): kite 34 to 13 deg short of 12, 47 to 49 deg up, 2.1 to 2.7 body weights | 0.78 to 0.95 s (0.20 s): kite 35 to 14 deg, 47 to 50 deg up, 4.8 to 6.0 body weights |
| Lowest jump popped inside it | 7.1 m (88% of the best) | 20.8 m (91%) |
| Let go 0.15 s after POP comes up | 8.0 m, landed at 5.5 g | 21.1 m, landed at 7.7 g |
| JUMP held only from the send, never let go | 2.3 m | 13.3 m (torn off the edge at 2.5 body weights, 0.70 s) |

What the sweep showed about the build, which is why the meter is what it is:
- **Hold JUMP before the send.** In 30 kn a load held under about 1.5 s is torn free by the lines at 2.5 body weights with the kite still 44 deg out (13.3 m whatever the timing); held 2 s (`LoadTearOffSeconds`) the edge holds until the pop and the same send gives 22.9 m. In 20 kn the lines never reach the tear-off and the hold changes nothing (7.8 m either way), so the guide moves to SEND as soon as the kite is on its way up.
- **Ride upwind, but not pinched.** The stick held to keep the board 10 to 20 deg upwind of the beam before the send adds 8% in 20 kn (8.4 against 7.8 m) and 16% in 30 kn (15.8 against 13.7 m, short hold); 30 deg costs speed and gives it back (7.6 m in 20 kn).
- **Kite low, bar hard over.** Sent from 25 to 40 deg instead of 45 to 60 the kite has no room to load the lines before the window (3.0 against 7.8 m popped at 30 deg); half a bar of send gives 3.2 m.
- **After the window the height goes fast:** at 12 o'clock 5.7 m (20 kn) and 18.2 m (30 kn), 15 deg past it 3.9 and 12.9 m. The board has slowed by then and the kite has nothing left to climb.

The window is in the kite's clock position and the edge load, not in seconds, so it follows a slower send or a different kite; it is only checked for the 9 m^2 in 20 and 30 kn.

## Default Tunable Properties

Exposed in `UBoardMovementComponent` under `UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tuning|Jump")`:

| Property | Default Value | Description |
| :--- | :--- | :--- |
| `PopImpulseKgCmPerS` | `21000` | Pop impulse from the legs in kg*cm/s (about 2.5 m/s on 85 kg). |
| `TailWeightPopBonus` | `0.5` | Extra pop with the weight fully on the tail, as a fraction of the pop. |
| `EdgeReleaseSeconds` | `0.2` | Seconds of the edge load given as an impulse when the edge lets go (s). 0 is physics only (phase 2 to the feel epic); phase 1 used 0.22. |
| `EdgeLoadMemorySeconds` | `0.3` | Time constant the edge remembers its load with (s). |
| `EdgeReleaseTensionShare` | `0.1` | Share of the lines' pull along the water counted in the edge load. |
| `PopSpeedBonus` / `PopFullSpeedKnots` | `0.15` / `20` | Extra push from the legs at that board speed and above, as a fraction; nothing at `JumpMinSpeedKnots` (8). |
| `LatePopSeconds` | `0.25` | How long after a kite lift-off a pop still counts (s). |
| `LiftoffWeightFactor` | `1.5` | Upward pull, in rider weights, that lifts a standing rider when the lines pull straight up. |
| `EdgeHoldPerBodyWeight` / `EdgeHoldMaxBonus` | `1.5` / `6` | What each rider weight of pull along the water adds to that, and the most it adds. |
| `LoadTearOffSeconds` | `2.0` | How long a held load counts as a jump being set up, to be torn free at `1 + LoadHoldBonus` (s). |
| `LoadHoldBonus` | `1.5` | Upward pull, in rider weights above their own, that a fully loaded rider hangs on to before the lines lift them off. |
| `RiderDragAreaM2` | `0.7` | Drag area of the rider and board in the air (m^2). |
| `AirSpinRate` | `200` | Board spin in the air at full carve (deg/s); only without the rider attitude. |
| `AirWeightShiftPitchDeg` | `30` | Board pitch at full weight shift in the air (deg); only without the rider attitude. |
| `MaxJumpHeight` | `500000` | Maximum jump apex height clamp in cm (5 km, the cloud base). |
| `LandingThresholds` | see Landing grades | The grades' tilt and yaw limits, the stomp's kite and g, and the speed kept per grade. Replaces `MaxLandingAngle` (30) and `CleanLandingSpeedRetention` (0.8). |
| `LandingAbsorbDistanceCm` / `CrouchAbsorbBonus` | `45` / `1.0` | The distance a touchdown's sink is taken out over (cm), and how much longer a full crouch makes it (fraction). |
| `CrashLandingG` | `10` | A landing harder than this (g) is a crash. |
| `HotLandingSinkMS` / `HotLandingKiteElevationDeg` | `6` / `45` | A landing sinking faster than this (m/s), or with the kite lower than this (deg), is hot. |
| `LoadRatePerSec` / `LoadReleaseRatePerSec` | `2.5` / `6.0` | How fast the crouch builds while the jump button is held, and lets go (1/s). |
| `LoadPopBonus` | `0.6` | Extra pop from a full load, as a fraction. |
| `CrashDecelDuration` | `0.5` | Duration in seconds to decelerate to zero upon crash landing. |
| `CrashRespawnDelay` | `1.0` | Time in seconds after the deceleration before the rider respawns upright (1.5 s in all). |

## HUD Telemetry
`AKiteSurfHUD` renders:
- Current board state: `Displacement`, `Planing`, `Airborne (<height>m)`, or `Landing (Clean/Crash!)` (clean: any grade but Crash).
- Jump stats in the telemetry: best height and distance, and the last jump's.
- The jump readout, top centre: `12.4 m high   35 m far   2.1 s` while the rider is more than a metre up, then `JUMP  14.8 m high   62 m far   4.1 s` for four seconds after it ends, in gold with NEW BEST when it beat the session's best height (`UpdateJumpReadout`). Hops under a metre are not announced.
- The trick card under the readout after a jump, and the trick ticker while a named element is in the air (see Jump record and trick card).
- The landing card, for `LandingCardSeconds` (3 s) after each landing from a jump: `LANDED 4.2 g`, with `HOT` after it for a hot landing (the card orange), or `CRASH 9.2 g` (`FormatLandingCard`, `UpdateLandingCard`, polling `UBoardMovementComponent::GetLandingCount`; `KiteSurf.HUD.LandingCard`). Its g is the trick card's.
