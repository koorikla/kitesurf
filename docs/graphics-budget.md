# Graphics budget

What a frame may cost on the phone, what it costs today, and how to measure it. This replaces the
per-mesh triangle guesses of the first graphics-epic draft: an iPhone 17 Pro draws several
hundred thousand to over a million triangles a frame at 60 fps, and what breaks a frame there is
draw calls, overdraw, shadow passes and memory bandwidth. So the budget is a **frame budget**, and
the per-asset numbers are only ceilings that stop one asset from eating it.

Status of every number on this page:

- **Measured (desktop)**: this Linux box (RTX 5060, Vulkan SM6, the desktop renderer) at the
  phone's resolution, 1311x603, Lumen off, `scalability 1`. It shows relative cost and counts. It
  is not an iPhone's frame time, and it is a different renderer from the phone's.
- **Provisional until measured on device**: everything in the budget tables. Nobody has run the
  device capture yet; section 4 has the commands. When it has been run, replace the provisional
  numbers and say so here.

## 1. Frame budget (provisional until measured on device)

Target: iPhone 17 Pro, 60 fps, 16.6 ms, `IOS_Epic` profile (`Config/DefaultDeviceProfiles.ini`:
no Nanite, no Lumen, cascaded shadows, SSR, TAA, content scale 1.5, so 1311x603).

| Per frame | Budget | Notes |
| --- | --- | --- |
| Frame | 16.6 ms, 95th percentile under 18 ms | 60 fps with no visible hitching |
| Game thread | 5 ms | simulation at a fixed step, rig, HUD |
| Render thread ("draw") | 6 ms | scales with draw calls: the reason for the draw-call limit |
| GPU, total | 12 ms | leaves headroom for thermal throttling |
| GPU: opaque meshes and shadow passes | 3.5 ms | 2 shadow cascades |
| GPU: water surface | 2.5 ms | most of the screen; watch overdraw |
| GPU: sky, volumetric clouds, fog | 2.5 ms | the owner wants the clouds kept |
| GPU: translucent effects (wake, spray, streaks) | 1.5 ms | at most two screens of overdraw, 400 live instances |
| GPU: post (TAA, tone map) and UI | 2.0 ms | |
| Mesh draw calls in view | 300 | one pass; `scene_mesh_draw_calls` in the capture |
| Triangles in view | 1,000,000 | one pass; `scene_triangles` in the capture |
| Each workstream's added cost | 0.5 ms GPU | on the phone preset until a device says otherwise |

The split of the GPU's 12 ms by category is an allocation to design against, not a measurement:
the capture gives totals. To see categories on the desktop, add `-ExecCmds="... , ProfileGPU"` to a
run or `stat gpu` in a window; on the device, Xcode's GPU frame capture.

## 2. Per-asset ceilings (provisional until measured on device)

LOD 0 triangles, enforced by `KiteSurf.Assets.NoNaniteOnMobileMeshes`
(`Source/KiteSurf/Private/Tests/MobileMeshTests.cpp`) and `KiteSurf.Assets.RiderMeshes`. They are
ceilings, not targets: use what the silhouette needs.

| Asset | Ceiling at LOD 0 | Today |
| --- | --- | --- |
| Rider | 40,000 | about 10,000 (not re-counted here) |
| Kite | 25,000 | a few thousand (not re-counted here) |
| Board | 25,000 | 14,096 (LOD 1: 4,932, LOD 2: 1,690) |
| Bar, chicken loop | 6,000 each | under 2,500 (the old tested limit) |
| Hero prop (any other mesh) | 30,000 | boat 1,672 |
| Island / sandbar / shark | 10,000 / 3,000 / 2,000 (their limits from before, kept) | 9,866 / 2,052 / under 2,000 |

Also tested: no mesh is Nanite; the island, sandbar, boat and board have at least 3 LODs, each
lighter than the one before and the last at 25 % of LOD 0 or less. New far props should be added
to `LodRules` in the test. Materials: one master per family, instances only. Textures: one
1024 px set per asset.

Why LODs matter more than the ceilings: with LODs the frame's triangles dropped while the board
got six times heavier (section 3).

## 3. Measured baseline (desktop renderer at the phone preset)

`scripts/capture-world-shots.sh --perf <label>`, 2026-12-05: 300 frames of the audit's scripted
ride (30 kn, 45 in the storm, the recommended kite held at 50 degrees, chase camera), fixed time
step, uncapped frame rate. Times are means in ms.

`main` at `f18cf46`, before this work (old board, no LODs):

| Spot | Frame (p95) | Game | Draw | RHI | GPU (p95) | Triangles in view (max) | Mesh draw calls in view (max) | Meshes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `L_OpenWater` | 3.34 (4.40) | 2.52 | 2.39 | 1.14 | 3.06 (4.06) | 91,361 (99,568) | 69 (80) | 21 |
| `L_FlatWater` | 3.04 (4.01) | 2.43 | 2.44 | 1.07 | 2.70 (3.46) | 91,476 (99,568) | 69 (80) | 21 |
| `L_StormWater` | 3.46 (4.33) | 2.45 | 2.26 | 1.07 | 3.30 (4.19) | 69,794 (72,022) | 36 (40) | 14 |

After A1 (the Blender board with LODs; LODs on the island, sandbar and boat):

| Spot | Frame (p95) | Game | Draw | RHI | GPU (p95) | Triangles in view (max) | Mesh draw calls in view (max) | Meshes |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `L_OpenWater` | 3.40 (4.74) | 2.64 | 2.47 | 1.15 | 3.09 (4.08) | 73,770 (81,126) | 67 (78) | 21 |
| `L_FlatWater` | 3.10 (4.04) | 2.51 | 2.61 | 1.18 | 2.71 (3.47) | 73,631 (78,674) | 66 (75) | 21 |
| `L_StormWater` | 3.69 (5.42) | 2.88 | 2.78 | 1.25 | 3.32 (4.21) | 63,160 (64,516) | 35 (39) | 14 |

Reading it:

- The game is at about 7 % of the triangle budget and 22 % of the draw-call budget. There is a
  great deal of room for the remodels; spend it on silhouettes, not on small geometry.
- A1 moved GPU time by 0.01 to 0.03 ms, inside the run-to-run noise (about 0.1 ms on the GPU and
  0.3 ms on the CPU threads here). Triangles in view fell by 19 % on open and flat water and 10 % in
  the storm.
- The frame is CPU-bound on this machine at these loads (game and draw threads at 2.5 ms each,
  GPU at 3 ms); the phone will not have that ratio.

Stress, `L_OpenWater`, `KITESURF_STRESS=<n>` (n extra riders, each with kite, board and bar:
31,828 triangles at LOD 0 and 4 components a copy), same ride:

| Copies | Frame (p95) | Game | Draw | GPU | Triangles in view | Mesh draw calls in view |
| --- | --- | --- | --- | --- | --- | --- |
| 0 | 3.40 (4.74) | 2.64 | 2.47 | 3.09 | 73,770 | 67 |
| 25 | 3.66 (4.67) | 3.06 | 2.95 | 3.27 | 538,139 | 252 |
| 100 | 3.89 (4.96) | 3.02 | 3.28 | 3.61 | 1,312,144 | 589 |
| 400 | 5.47 (7.31) | 4.51 | 5.20 | 4.28 | 3,551,880 | 1,552 |
| 1,000 | 9.64 (13.51) | 6.97 | 9.39 | 5.43 | 7,756,750 | 3,333 |

On the desktop the cost of 100 extra riders (1.3 million triangles, 590 draw calls) is 0.5 ms of
GPU and under 1 ms of draw thread, and what grows fastest is the draw thread: draw calls, not
triangles. This desktop renderer batches and culls on the GPU; the phone's does much less of
that, so expect the phone to break far earlier on draw calls. That is the number the device run
has to find.

After stream C's first part (the V wake, soft rail spray, splashes, whitecaps, gust ripples), same
capture, `main` at `c9df812` before and the branch after, run back to back on 2026-12-05 (two
"after" runs, to show the noise):

| Spot | GPU before | GPU after | Effects on against off (`kitesurf.WaterFx 0`) | Triangles in view | Mesh draw calls in view |
| --- | --- | --- | --- | --- | --- |
| `L_OpenWater` | 3.23 | 3.25, 3.24 | GPU +0.08 to +0.09, game thread +0.35 to +0.65 | 74,594 to 49,374 | 66.7 to 67.7 |
| `L_StormWater` | 3.57 | 3.59, 3.58 | GPU +0.06, game thread +0.35 | 69,312 to 44,092 | 49.6 to 50.6 |

The water effects' whole cost on this GPU is under 0.1 ms, against 1.5 ms allowed for translucent
effects and 0.5 ms for a stream's addition; the change itself is inside the noise. Triangles fell
because the spray pool went from 320 puffs to 130 (the pools now add up to
`WaterFxBudget::MaxLiveInstances`, 400, checked by `KiteSurf.WaterFx.EffectCaps`). The game-thread
cost is mostly the water-height query each foam patch makes to ride the swell (about 270 a frame at
most, much as before: the old wake asked for 200); if the phone's game thread is short, that is the
place to save, by asking every other frame. Overdraw was not measured directly: the foam lies flat
on the water and the puffs are 10 to 50 cm, so it stays far below two screens except with the
camera inside a splash.

After stream C's third part (shoreline foam kept off the board, far whitecaps, the underwater post
process), same capture on the phone preset (window tiled to 466 x 503), `main` at `62b5f2b` before and
the branch after, on 2026-12-06:

| Spot | GPU before | GPU after | Game thread before / after |
| --- | --- | --- | --- |
| `L_OpenWater` | 2.40 | 2.39, 2.41 | 2.40 / 2.58 |
| `L_StormWater` | 2.45 | 2.47 | 2.52 / 2.79 |

The ocean's added terms (two exclusion distances, three noise samples, two derivatives) are inside
the GPU noise; the underwater pass costs nothing above the surface (its component is disabled at
weight 0). The game-thread rise is from one run each, with CI jobs sharing the machine; the
component's own work is two water-height samples and three parameter writes a frame.

`kitesurf.WaterFx 0` hides the effects and stops simulating them; `KITESURF_EXTRA_CMDS="kitesurf.WaterFx 0"
scripts/capture-world-shots.sh --perf <label>` measures a run without them.

### What the columns mean

`Saved/WorldShots/<label>_perf.csv` has a row per spot; `<label>_<map>_perf_frames.csv` a row per
frame. Written by `kitesurf.PerfCapture` (`Source/KiteSurf/Private/Capture/KiteSurfPerf.cpp`).

| Column | Meaning |
| --- | --- |
| `frame_ms`, `_p95`, `_max` | wall-clock time between frames |
| `game_ms`, `draw_ms`, `rhi_ms` | game, render and RHI thread time, as `stat unit` shows them |
| `gpu_ms`, `_p95` | GPU frame time from the RHI |
| `scene_triangles`, `scene_mesh_draw_calls`, `scene_meshes` | counted from the scene: every static, instanced and skinned mesh component drawn in the last few frames, at the LOD its size on screen selects, one pass. Sampled every 30th frame. **The budget's "in view" numbers.** Not in it: the water surface, the lines (cables) and the HUD |
| `rhi_draw_calls`, `rhi_triangles` | the RHI's own counters over every pass (shadows, depth). On the desktop renderer most meshes go through GPU-built indirect draws, which these cannot count: `rhi_triangles` read about 4,700 there with 74,000 in view. On the phone's renderer they should be the true totals; compare them with the scene's count |
| `stress_copies` | extra riders from `kitesurf.Stress` |

## 4. Measuring on an iPhone (not yet run)

Written and compiled into the game, not run: the agent that wrote it had no Mac or device. The
capture and the stress load are plain runtime code (nothing editor-only), and the same commands
were run in `-game` on Linux.

On the Mac, with the phone connected and unlocked:

```bash
xcrun devicectl list devices                              # the phone's UDID
scripts/package-ios.sh Development -device=<udid>         # build, install, launch once
scripts/ios-perf-capture.sh <udid> iphone17pro 0 25 50 100 200
```

The last command starts the game on each spot, once per stress level, with
`-KiteSurfPerf=<name> -KiteSurfStress=<copies> -KiteSurfPerfExit` on its command line, waits for
the capture (300 frames into the ride, 600 frames long) and copies the CSVs to
`Saved/DevicePerf/iphone17pro/`, with `iphone17pro_perf.csv` as the table. Use a new label for
each session: files from an old run with the same name are still on the phone. Use a
Development build, so the log is there if a run writes nothing.

By hand, for one run:

```bash
xcrun devicectl device process launch --device <udid> --terminate-existing com.koorikla.kitesurf \
    /Game/Maps/L_OpenWater -KiteSurfPerf=iphone_open_s50 -KiteSurfStress=50 -KiteSurfPerfExit
# about a minute later:
xcrun devicectl device copy from --device <udid> --domain-type appDataContainer \
    --domain-identifier com.koorikla.kitesurf \
    --source Library/KiteSurf/Saved/Perf/iphone_open_s50.csv --destination ./iphone_open_s50.csv
```

Unreal on iOS writes `Saved` under the app container's `Library` (the engine's
`FIOSPlatformFile::ConvertToPlatformPath`); the script also tries `Documents`. If neither has the
file, the game's log has the absolute path in a `kitesurf.PerfCapture <name>: wrote ...` line.

What to do with the result:

1. Put the stress-0 rows next to the desktop table in section 3 and replace "provisional" in
   section 1 where the phone confirms or corrects a number.
2. Find the break: the stress level where `frame_ms_p95` passes 16.6 ms. Its
   `scene_mesh_draw_calls` and `scene_triangles` are the real limits; set the "in view" budgets
   to about 70 % of them.
3. Compare `rhi_triangles` with `scene_triangles` at stress 0. The ratio is how many passes
   (shadow cascades, depth) each mesh is drawn in on the phone.
4. If the hands-off ride is not representative (the rider gets no input on the device), ride by
   hand: the capture starts 300 frames after the rider spawns whatever the player does.

## 5. Measuring on the desktop

```bash
scripts/capture-world-shots.sh --perf <label>                 # the three spots, phone preset
KITESURF_STRESS=100 scripts/capture-world-shots.sh --perf <label>_s100
scripts/capture-world-shots.sh --audit <label>                # the audit images and the perf CSV
```

In any run: `kitesurf.PerfCapture <name> [frames] [warm-up]` and `kitesurf.Stress <copies>
[spacing m]`. A stream's pull request states the phone-preset numbers before and after from
this capture, and which machine they come from. Run before and after back to back: the absolute
numbers move with whatever else the machine is doing.
