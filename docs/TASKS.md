# Development Tasks Roadmap

## Phase 1 — Playable prototype (DONE, 2026-10-02)

All six feature PRs are merged into `main` (#6 wind, #4 level, #3 board, #2 kite,
#5 input/camera/HUD, #1 CI). `main` builds (Editor + Game, UE 5.8.3 Linux),
17/17 `KiteSurf.*` automation tests pass on the RTX 5060 (Vulkan), the game runs
on `L_OpenWater`, CI is green on the self-hosted runner.

- [x] Environment: UE 5.9 at `/opt/unreal-engine-5.9` (5.8 at `/opt/unreal-engine`), Vulkan SM6, `scripts/*.sh`.
- [x] Wind: `UWindComponent` gust field (Perlin), direction drift, log shear; `UKiteWindMath` shared helpers.
- [x] Kite aerodynamics: `UKiteComponent` lift/drag, line tension, wind-window dynamics, depower drift.
- [x] Board hydrodynamics: `UBoardMovementComponent` buoyancy, displacement/planing drag, edge grip; owns all velocity integration (`AddExternalForce`).
- [x] Input & camera: Enhanced Input (`IA_Steer`, `IA_Sheet`, `IA_Edge`, `IMC_Default`), `BP_KiteRider` chase camera.
- [x] HUD: `AKiteSurfHUD` speed (knots), wind compass, wind-window arc, FPS.
- [x] HUD polish: gauges instead of boxes (power ring with the bar, wind dial, wind window), one palette, eased motion, jump height callout, touch layout with free bottom corners; FPS and raw telemetry behind `kitesurf.HUD.Debug 1`.
- [x] Level: `L_OpenWater` (Water plugin ocean, sun, sky atmosphere, fog, volumetric clouds) via `scripts/editor/make_open_water_level.py`.
- [x] CI: self-hosted runner `koorikla` (`scripts/ci/`), `.github/workflows/ci.yml` builds + runs tests on push/PR.

Integration seams resolved on merge:
- `AKiteRiderPawn::Tick` only does `BoardMovement->AddExternalForce(Kite->GetLineForce())`; no inline integration.
- `UKiteComponent` uses `UKiteWindMath::ApparentWind` / `KitePositionInWindow` (no local duplicates).
- `IA_Edge` is bound to `AKiteRiderPawn::EdgeAction` on `BP_KiteRider` (asserted in `KiteSurf.Input.AssetsValid`).
- `BP_KiteSurfGameMode` spawns `BP_KiteRider` which carries Kite + BoardMovement components (asserted in the same test).

## Phase 2 — Candidates (not yet scheduled; do not start without a card)

Known gaps from the phase-1 play-test (operator note): the running game currently
shows no visible water surface, rider, board, kite, or clouds — the simulation
runs but has essentially no visuals. The first three items below address that.

1. [x] **Visible rider, board and kite meshes** (DONE, PR #10) — `BoardMesh` has no static mesh assigned; there is no kite mesh or line rendering (only `bDrawDebug` lines). Add placeholder meshes (board plank, kite canopy following `UKiteComponent::GetKiteWorldPosition`, line segments) and a simple rider capsule.
2. **Water shader / foam / visible ocean** (ocean renders in `-game`: level regenerated with a renderer, 100 km ocean with a camera-following water mesh, calmer waves; `UBoardWakeComponent` adds a foam trail and spray; wind ripples still open) — verify `WaterBodyOcean` + `WaterZone` actually render in `-game` (material, Lumen/RT settings, `r.Water.*`), add foam/wake behind the board, surface ripples as wind cue.
3. **Sky & volumetric clouds visibility** (horizon reads as sea + sky in `-game` after the fog and camera fixes; Shipping not checked) — confirm `VolumetricCloud` / `SkyAtmosphere` render in Shipping; tune sun angle and cloud coverage so the horizon reads as sea + sky.
4. [x] **Jumps + hangtime** (DONE, PR #11) — allow the board to leave the water when line tension spikes with the kite overhead; air control, landing impact, HUD airtime counter.
5. **Rider animation** (first version done) — Santa and the wetsuit rider are jointed figures posed by `RiderRig`: feet in the straps, knees and elbows bending, hands on the bar, a real crouch when loading. Still to do: the robot (skeletal mannequin) is not on this rig; no spine or head movement; no grabs or board-offs.
6. **Course / race mode** — buoy course on `L_OpenWater`, lap timer, checkpoints, best-time persistence; `AKiteSurfGameMode` state machine.
7. [x] **Audio and music** — wind, water, spray, line, kite and canopy-flutter loops faded and pitched by the ride; one-shots for the pop, landing, crash, kite crash, relaunch, running aground, shark and reset; menu sounds; menu music and a shuffled, cross-faded playlist of ride tracks (recorded music under free licences, `art/music/LICENSES.md`) that opens up while airborne; separate master, music, ambient and effects volume settings. The effects are synthesised by `scripts/editor/make_sound_wavs.py`; the music is imported by `import_music.py`. Still to do: a mix with buses and ducking, sounds placed in the world (the kite overhead, sharks).
9. **Spot** (first version done) — sandbars, islands and sharks from `AKiteSurfSpot`, toggled on the gear screen. Still to do: a map editor, shallow water that slows the board, waves and kickers, sharks that avoid sand.
8. **Packaging follow-ups** — `scripts/package-linux.sh` needs a writable `Engine/Programs/AutomationTool` under `/opt/unreal-engine` (fixed on this host by chown; make the install script do it) and a `-nullrhi`-free smoke run of the Shipping binary in CI.
8a. [x] **Storm wind and jump readout** — wind from 8 to 90 kn with 2, 3 and 4 m² kites for it; the 40 m ceiling raised to the cloud base, with no board speed cap in the air, so a lofted rider is carried downwind and comes down; jump height and distance shown on the HUD. Still to do: storm jumps that keep getting higher with the wind; height levels off at about 30 m above 60 kn (`docs/physics/storm-jumps.md`).
9. [x] **Menu video** (first version) — a pre-rendered 4K intro (title over the rider's big jump) and a 32 s 4K menu background loop of tricks (send and pop, kite-loop transition, jump kite loop, heli loop), filmed in the game by `scripts/render-menu-video.sh` with cinematic cameras on a scripted ride, played with Electra/VP9; the still art is the fallback; loading screen for the ride. Menu music still to do.
10. [x] **Gear preview** — the gear screen shows the chosen rider, kite and board turning on a stand (scene capture), with rider arrows and drag-to-turn; the Boost kite has its own five-strut mesh and orange canopy, on the water too. Choices and their visuals live in `RiderCharacter` / `KiteGear`, ready for more riders and kite colours.
11. **Tricks** (planned) — rider rotation, grabs, board-offs, kite-loop families, unhooked freestyle with handle passes, recognition, naming, landing grades and scoring. Research and milestones T0 to T4 are in `docs/tricks.md`; T0 can start now, T1 waits for the physics rework's fixed step.
12. **Kite school** (planned): interactive lessons from the first water start to megaloops and the 313. There is a lesson menu with reruns and progress tracking, following Kitesurf College's progression. Design and tasks S1 to S10 are in `docs/tutorials.md`.
13. **Story and career mode** (planned): Storm Season, a one-season road trip along a chain of island spots with short sessions of tiered goals, a stamp per island, followers and a sponsor, a rival's records, the kite school as Mags's kite shack, and the King of the Storm finale. Free ride stays one tap away. Design and workstreams CR1 to CR12 are in `docs/story.md`.
