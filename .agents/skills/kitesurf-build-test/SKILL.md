---
name: kitesurf-build-test
description: Build, test, run and package the KiteSurf Unreal project on Linux or a macOS host.
version: 0.1.0
metadata:
  hermes:
    tags: [kitesurf, unreal-engine, build, ci, linux]
    related_skills: [kitesurf-automation-tests, kitesurf-editor-python, unreal-packaging]
---

# KiteSurf build, test and run

How to compile, test, launch and package this repository from a shell. Everything goes
through `scripts/`; do not call engine binaries with hand-written paths.

## When to Use

- Before reporting any C++ change as done: it must build and the automation tests must pass.
- When CI (`.github/workflows/ci.yml`) fails and you need to reproduce it locally.
- When you need to see the game running, or produce a packaged build.

Do not use this for writing new tests (`kitesurf-automation-tests`) or generating assets
(`kitesurf-editor-python`).

## Procedure

1. **Engine location.** `scripts/common.sh` resolves the engine from `$UE_ROOT`, then a
   `.engine-path` file in the repo root, then the default install for the host:
   `/opt/unreal-engine-<version>` on Linux (falling back to the unversioned
   `/opt/unreal-engine`), `/Users/Shared/Epic Games/UE_<version>` (the Epic launcher's) on
   macOS, with `<version>` from `EngineAssociation` in `KiteSurf.uproject`. The project targets
   Unreal Engine 5.9; CI runs on Linux with Vulkan SM6, and the runner keeps 5.8.3 at
   `/opt/unreal-engine` next to 5.9.0 at `/opt/unreal-engine-5.9`, so a branch builds with the
   engine its `.uproject` names. A `UE_ROOT` or `.engine-path` pointing at another version (the
   runner's service exports `UE_ROOT=/opt/unreal-engine`) gives way to the default install when
   that one matches, with a `=== ... using ... ===` line on stderr.
2. **Build the editor target.**
   ```bash
   scripts/build.sh Development
   ```
   This builds `KiteSurfEditor Linux Development` (`Mac` on a macOS host). Extra arguments
   are passed to the engine's `Build.sh`.
3. **Run the automation tests headless.**
   ```bash
   scripts/run-tests.sh -nullrhi
   ```
   This runs every test whose name starts with `KiteSurf` and writes a report to
   `Saved/Automation/Report/index.json`. The last line printed should read
   `Test Results: Total=N, Succeeded=N, Failed=0`. `KITESURF_TEST_FILTER=KiteSurf.Feel` (or
   `KiteSurf.Feel+KiteSurf.Kite`) in front narrows the run while tuning; run the whole suite
   before a pull request.
4. **Launch the game in a window** (needs a display and the GPU):
   ```bash
   scripts/run-editor.sh -game -windowed -ResX=1920 -ResY=1080 -log
   ```
   Without `-game` the same script opens the editor.
5. **Run the GPU smoke test headless** (real Vulkan SM6 rendering; saves
   `Saved/Screenshots/LinuxEditor/smoke.png` 30 frames before exiting, scans the log, and
   fails if either is bad):
   ```bash
   scripts/smoke-test.sh                              # main menu, 600 frames
   scripts/smoke-test.sh /Game/Maps/L_OpenWater 600   # gameplay map
   ```
   Look at the screenshot: a clean log does not prove the ocean is visible.
   To put the game in a particular state for the screenshot, script it with console commands
   in `-ExecCmds` (all registered in `Source/KiteSurf/Private/KiteSurf.cpp`):
   ```bash
   scripts/run-editor.sh /Game/Maps/L_OpenWater -game -RenderOffScreen -ResX=1280 -ResY=720 -log -unattended \
       -ExecCmds="kitesurf.After 500 kitesurf.Input 1 0 0 0 1, kitesurf.SmokeFrames 700"
   ```
   - `kitesurf.After <frames> <command...>` runs a console command later.
   - `kitesurf.Screenshot <name>` saves `Saved/Screenshots/<Platform>/<name>.png` of the next frame with the HUD, so one run can capture several moments (`kitesurf.After 300 kitesurf.Screenshot step`); the engine's `shot` does not work from `kitesurf.After`. Add `-windowed -ForceRes` with `-ResX`/`-ResY`, or the offscreen window may come up smaller than asked.
   - `kitesurf.Input <steer> <sheet rate> <turn> <weight shift> <raw steer 0|1> [<air rot x> <air rot y> <tuck 0..1>]` holds inputs on the rider. The raw steer flag sends the bar straight to the kite from any position; players loop by steering towards the kite's own side instead. The optional three are the rider's rotation stick in the air (x +1 back roll, y -1 backflip) and the tuck.
   - `kitesurf.Jump`, `kitesurf.TogglePause`, `kitesurf.OpenSettings` and `kitesurf.OpenGear` do what the keys and buttons do (`kitesurf.OpenGear` is GEAR on the main or pause menu; PLAY goes straight to the ride).
   - `kitesurf.Wind <knots>` sets the base wind speed, e.g. `kitesurf.After 200 kitesurf.Wind 2` to drop the kite and leave the rider floating.
   - `kitesurf.HUD.Debug 1` shows the HUD's debug overlay (FPS, board state, heading, line tension in N, bar and steer percentages, window angles), off by default. `kitesurf.HUD.TouchLayout 1` previews the iPhone/iPad layout on a desktop (larger, bottom corners free for touch controls; `-1`, the default, picks it by platform and also uses it on a desktop while the touch controls show), e.g. with `-ResX=1311 -ResY=603`. `kitesurf.HUD.Scale <0.5..2>` scales the HUD. `kitesurf.HUD.CareerCardPreview <1|2|0>` draws a sample career results card over the ride (1 the fullest: three jumps, a tier change, Brock's bar; 2 that with a crew line), for checking its layout at a screen size without playing a session to the end; on a landscape phone it is two columns. `kitesurf.HUD.JumpGuide <1|0|-1>` forces the jump guide (BUILD, SEND, POP under the rider; `docs/jumping.md`) on or off, -1 follows Settings > JUMP GUIDE.
   - `kite.Physics.Debug 1` draws the winds, forces and numbers at the kite and the rider and a gust bar (colours and scales in `docs/ARCHITECTURE.md`); `kite.Physics.Debug 2` also logs a `kitecsv` line per fixed step to `LogKiteSurf`, which `grep -o 'kitecsv,.*' Saved/Logs/KiteSurf.log | cut -d, -f2-` turns into a CSV. Not in Shipping builds.
   - `kitesurf.HoldKite <clock deg|off>` flies the kite at a clock position (+ on the right) by working the steering, as a rider holding it low to keep riding: left alone, the kite climbs to the zenith and the rider stops. `kitesurf.Kite <m2>` rigs a kite size (0 for the one recommended for the wind). `kitesurf.State` logs the ride in one line (board state, speed, height, kite clock and elevation, tension, bar); call it every second to see what a scripted ride did.
   - `kitesurf.Shot <Chase|Side|Low|Orbit|Wide|KiteView|Close>` cuts to a cinematic camera on the rider (`Close` is a close-up from the kite's side, level with the board, without the kite: for checking a pose such as a grab; `kitesurf.Shot Photo <distance m> <azimuth deg> <height m> <fov deg> [aim up the lines 0..1] [aim raise m] [height from the water 0|1]` is a still photographer's camera at that place relative to the rider, azimuth 0 the side away from the kite and +90 the way the rider was going, on axes fixed when the shot starts), `kitesurf.HideUI` clears the HUD and widgets, and `kitesurf.CaptureFrames <frames> <name>` writes every frame to `Saved/MenuVideo/<name>/` and exits. With `-benchmark -fps=30` the timestep is fixed, so the same commands film the same ride every run; `scripts/render-menu-video.sh` uses this to film and encode the menu videos (`RES=960x540` for a quick look, `CLIPS=heliloop` to film one clip, `SKIP_CAPTURE=1` to re-encode), and a full-size take then runs `scripts/make-readme-media.sh`, which recuts the README's `docs/media/hero.webp` and stills from the last take. The stills have their own takes (`still_*`, 20-frame 4K bursts with the `Photo` shot): `scripts/render-menu-video.sh --stills` films and cuts only them, the chosen frame of each burst is in `STILLS` in `make-readme-media.sh`, and `CONTACT=1 scripts/make-readme-media.sh --stills` also writes contact sheets to `Saved/MenuVideo/contact_*.jpg` for picking again. Filming only `still_*` clips never re-encodes the menu videos.
   - `kitesurf.PerfCapture <name> [frames] [warm-up frames]` records frame, game, draw, RHI and GPU time, draw calls and triangles and writes `Saved/Perf/<name>.csv` (one summary row) and `<name>_frames.csv`; `kitesurf.Stress <copies> [spacing m]` draws extra riders with kite, board and bar round the player (0 removes them). The command line does the same on a device: `-KiteSurfPerf=<name> -KiteSurfStress=<copies> -KiteSurfPerfExit`. `scripts/capture-world-shots.sh --perf <label>` runs the capture for every spot on the phone preset, and `scripts/ios-perf-capture.sh <udid>` on an iPhone (`docs/graphics-budget.md`).
   - `kitesurf.Load <0|1>` holds or lets go of the jump button: held is the loaded crouch, letting go pops. `kitesurf.Jump` is an immediate pop.
   - `kitesurf.PreWind <x> <y>` holds the pre-wind stick: it winds up while the jump button is held on the water and the take-off turns it into a rotation (x +1 back roll). A back roll on the default 9 m kite: `kitesurf.After 5 kitesurf.Wind 24, kitesurf.After 5 kitesurf.Input 0.3 0 0 0 0, kitesurf.After 240 kitesurf.Input -1 0 0 -1 0, kitesurf.After 240 kitesurf.Load 1, kitesurf.After 240 kitesurf.PreWind 1 0, kitesurf.After 267 kitesurf.Input 0 1 0 0 0 1 0 1, kitesurf.After 267 kitesurf.Load 0, kitesurf.After 270 kitesurf.PreWind 0 0, kitesurf.After 300 kitesurf.Input 0 0 0 0 0 0 0 0` (the air stick and the tuck for the first second take it over at that kite's line tension; the pre-wind alone turns the rider to horizontal).
   - `kitesurf.Session [seconds]` starts a best-three session (default 90 s): the HUD shows its clock and counting scores, then the results card. It runs on the board's clock, so with `-benchmark -fps=30` a 30 s session is 900 frames plus the 12 s results.
   - `kitesurf.Heat freestyle [attempts] [countdown s]` starts a freestyle heat (default 7 attempts, 90 s trick countdown; 0 turns it off; `kitesurf.Heat stop` cancels): unhooked jumps of more than 0.4 s and crashes are attempts, hooked jumps show "Unhook for freestyle". The HUD shows "Trick 1/7", the countdown, the total and the counting list at the right, then the results card for 12 s; `LogKiteSurf` logs each attempt (`Freestyle heat: trick 1/3 ...`).
   - `kitesurf.Stick <x> <y>` and `kitesurf.JumpButton <0|1>` are the player's left stick (A/D, W/S) and jump button through the same handlers as the keys, so they are read by state: the board on the water, the pre-wind while the button is held, the rotation in the air (x towards the side of the screen the rider's back is on is a back roll; with no pre-wind, x alone is a flat spin), and the button pressed in the air is the tuck. Unlike `kitesurf.Input`'s rotation arguments, they go through the screen-side mapping.
   - `kitesurf.Trick <front 0|1> <back 0|1> <one foot 0|1> [<zone x> <zone y>]` holds the grab buttons (Q/LB front hand, E/RB back hand) and the one-footer button (C/L3), scripted, with the grab zone stick in rotation axes (x -1 the toe edge, +1 the heel edge; y +1 the nose, -1 the tail): in the air only. An Indy on the menu-video send: `kitesurf.After 440 kitesurf.Trick 0 1 0 -1 0, kitesurf.After 520 kitesurf.Trick 0 0 0 0 0`. `ke * SetRiderCharacter Wetsuit` swaps the rider, which reads better than Santa in a close-up.
   - `kitesurf.Hook` and `kitesurf.Pass` press the hook (Y / F) and handle pass (X / LeftShift) buttons (T3.1): on the water the first unhooks or hooks back in; unhooked in the air the second passes the bar when the lines are slack and the back is to the kite (the press waits 0.2 s). `kitesurf.State` adds the bar's place, the arm extension, the wrap and the kite's sheet while unhooked. An unhooked pop with a pass on the default 9 m in 20 kn at `-benchmark -fps=30`: `kitesurf.After 20 kitesurf.Hook, kitesurf.After 300 kitesurf.Input 0 0 0 -1 0, kitesurf.After 300 kitesurf.Load 1, kitesurf.After 300 kitesurf.PreWind 1 1, kitesurf.After 315 kitesurf.Load 0, kitesurf.After 315 kitesurf.PreWind 0 0, kitesurf.After 315 kitesurf.Input 0 0 0 0 0 1 1 0, kitesurf.After 325 kitesurf.Pass, kitesurf.After 336 kitesurf.Input 0 0 0 0 0` lands "Backside 1 to blind".
   - `kitesurf.Lesson <Id> [force]` starts a kite school lesson (`ULessonSubsystem::StartLesson`): in the ride if there is one, else it opens `L_FlatWater` and the lesson starts when the rider spawns. `force` skips the prerequisites (a fresh save has only A1 unlocked). The HUD lesson layer shows the step, its cue, fault lines and the result card; the director also logs its steps, counted attempts, fault lines, timing grades and result to `LogKiteSchool`. `kitesurf.LessonAction <next|retry|easier|dropback|menu|exit|timelimit <s>>` does what the result card's keys do (`timelimit 5` brings a TIME UP card in 5 s). `kitesurf.LessonCard` logs the result card's buttons with their centres as `kitesurf.Touch` fractions, so `kitesurf.Touch 1 down x y` then `up` taps one through Slate as a finger would; `kitesurf.LessonCard press <i>` presses one directly. `kitesurf.Tutorial` starts the first-run tutorial as the main menu's "New to kiting? Ask Mags" offer does (A1 to A3 with the tutorial banner); PLAY itself is always a free ride.
   - `kitesurf.Career <stop id or number> <session id or 1..3> [force]` starts a career session (`UCareerSubsystem::StartSession`, docs/story.md CR2), e.g. `kitesurf.Career MirrorLagoon 1`: in the ride if it is on the stop's map, else it opens the stop's map and the session starts when the rider spawns. `force` skips the road's locks. The HUD shows Buzz's battery with the clock, the score and a pip per goal at the top centre, a line for each goal banked, the goal list in the pause menu and, when the battery is dead, the results card (clip score, goals, followers, Brock's bar, RETRY / NEXT / MAP; `docs/story.md` CR3); the director logs the start, every goal met and the end to `LogKiteCareer`. `kitesurf.Career retry` restarts the session, `kitesurf.Career battery <s>` restarts it with a short battery (to reach the results card: `kitesurf.Career battery 40`), `kitesurf.Career map` does what MAP does (the main menu until CR4), `kitesurf.Career exit` leaves it for the free ride, `kitesurf.Career status` logs its phase, the battery left and the status line. `kitesurf.Career card <id>` queues a character card (docs/story.md CR5; ids in `Source/KiteSurf/Private/Career/CareerCards.cpp`, e.g. `Crash.Pip`), seen or not: it shows at the bottom centre once the rider is on the water in a running session, and `LogKiteCareer` logs `Card <id>: ...` when it does. With a postcard over the career map, the first key (`kitesurf.MenuKey Enter`) only puts the postcard away.
   - `kitesurf.PopAtTop <0|1>` pops the player's rider at the top of each send while on: with the load held on the water (`kitesurf.Load 1`) and the kite at the top (the kite school's sheet-in moment, `LessonTiming::IsKiteAtTop`), it brings the bar in and lets the load go 0.15 s later, takes the edge off for the flight and crouches on the way down. With `kitesurf.HoldKite` for the ride and the send, it scripts lesson B2 to its result card: `kitesurf.PopAtTop 1, kitesurf.After 60 kitesurf.Lesson B2 force`, then per jump `kitesurf.HoldKite 55` with `kitesurf.Input 0 0 0.8 0 0` and `kitesurf.Bar 0.4` for 150 frames, then `kitesurf.HoldKite 0`, `kitesurf.Input 0 0 0.8 -1 0`, `kitesurf.Bar 0.2` and `kitesurf.Load 1` for 270 frames (`-benchmark -fps=30`; it passed on the eighth jump in 4,500 frames on 2026-10-03).
   - `kitesurf.OpenCareer [stop]` opens the career map from the main menu (CAREER), with that stop in focus when one is named (`kitesurf.OpenCareer Stormbreak`); with the map up, `kitesurf.MenuKey Enter` presses its START or CONTINUE. `kitesurf.OpenShack` opens the kite shack (TIPS and GEAR). `kitesurf.Career map` leaves a session for the map.
   - `kitesurf.OpenSchool` opens the kite school's lesson menu: over the main menu, or in a ride over the paused game (the pause menu opens first). `kitesurf.LessonResult <Id> <stars 0-3>` records a lesson attempt as if played (0 is a failed attempt) and writes the save, so the menu's tiles can be checked with progress; it writes the Settings slot of the checkout the game runs from.
   - `kitesurf.MenuKey <key>` sends a key press through the UI (`Down`, `Enter`, `Gamepad_DPad_Up`, `Gamepad_FaceButton_Bottom`, ...) and logs whether a menu handled it, so menu navigation can be driven and captured in an offscreen run.
   - Touch controls and the tilt bar on a desktop (`UKiteSurfTouchControls`): `-ini:Input:[/Script/Engine.InputSettings]:bUseMouseForTouch=True -faketouches` makes the game treat the mouse as a finger and show the controls (`kitesurf.Touch.Show 1` forces them). `kitesurf.Touch.ScreenWidthMm 145` and `kitesurf.Touch.SafeInsetsMm "10 0 10 3.5"` size them as on an iPhone 17 Pro with the Dynamic Island on the left (run at `-ResX=1311 -ResY=603`). `kitesurf.Tilt <roll> <pitch>` holds the phone (roll right end down, which steers; pitch top edge towards you from upright, which is the power only with `kitesurf.TouchPower tilt`; -40 is a normal hold; the first hold is level), `kitesurf.Tilt off|recentre`; `kitesurf.Touch <finger> <down|move|up> <x 0..1> <y 0..1>` puts fingers on the controls (several ids at once); `kitesurf.TouchKite <tilt|drag>`; `kitesurf.TouchPower <stick|tilt>` (stick, the default: the BOARD stick's up and down is the bar, 0.7 at its centre, fully in pulled down, fully out pushed up; JUMP is a plain button either way); `kitesurf.TouchStick <x -1..1> <y -1..1 | up> [finger]` puts a thumb on the BOARD stick at that deflection (y up; default id 9): `kitesurf.TouchStick 0 -1` pulls the bar fully in, `kitesurf.TouchStick 1 0` is a hard carve at the riding power, `kitesurf.TouchStick up` lifts the thumb and the bar eases back to 0.7 (on the water; in the air it holds); `kitesurf.TouchButton jump down` then `jump up` (finger 7) is the load and the pop, and works with the stick's thumb still down; a finger put down in the left half deflects the BOARD stick from its fixed base at once (`kitesurf.Touch 3 down 0.05 0.95` is hard left and the bar in); `kitesurf.Touch.Device <touch|gamepad|keyboard>` sets the device used last, which the lesson hints follow (gamepad also hides the controls); `kitesurf.Touch` goes in through Slate's touch input, so it also taps menu buttons; `kitesurf.TouchState` logs it all in one line with the buttons' positions (as `kitesurf.Touch` fractions) and the rider's steer, bar, load, carve and weight, plus the trick buttons (shown, held, where), the trick touch, and the power mode with the bar the stick asks for (`powerstick`), whether it is held (`powerheld`), whether a return to the riding power is owed (`return`), and where the board stick's base is. On a tiling desktop the window is not 1311x603 whatever `-ForceRes` says; `-RenderOffScreen` gives screenshots of exactly that size. To watch it on the Linux box's screen at the phone size, start the game through Hyprland with a float rule instead of directly (Hyprland 0.56 takes Lua: `hyprctl keyword` and the old `[float; size ...]` exec syntax are refused): `XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1 HYPRLAND_INSTANCE_SIGNATURE=$(ls /run/user/1000/hypr | head -1) hyprctl dispatch 'hl.dsp.exec_cmd("<absolute game command line>", {float=true, size="1311 603", center=true})'`. The monitor is 4K at scale 2, so a 1311x603 floating window renders 2622x1206, the iPhone 17 Pro's pixels (checked 2026-12-07 with a test window: `hyprctl clients` showed `floating: 1`, `size: 1311,603`). The command runs from Hyprland's environment, so use absolute paths, put the env it needs (e.g. `SDL_AUDIO_DRIVER=dummy`) in front with `env`, and find the game's PID with `pgrep -n` to stop it; this changes no desktop config. `kitesurf.TouchButton <jump|grabf|grabb|both|onefoot|pass|hook|pause|level> <down|up> [finger]` presses a touch button wherever the layout puts it (the trick buttons only show in context: grabs and 1 FOOT in the air, HOOK on the water and held 0.3 s, PASS unhooked; `docs/tricks.md` section 6.3); `kitesurf.Touch.TrickButtons 0` hides them. Add `kitesurf.HUD.TouchLayout 1` to see the HUD as on the phone.
   - Menus as on a phone or tablet, on a desktop: the same `bUseMouseForTouch` switch (or `kitesurf.UI.Touch 1`) lays the menus out for touch; `kitesurf.UI.SafeInsets 62 0 62 21` pretends an iPhone's unsafe edges (points: left top right bottom; no quotes inside `-ExecCmds`, the rest of the command is the value), `kitesurf.UI.HeightPoints <points>` the screen's height in points (0, the default, takes 402 for a phone shape and 820 for a tablet's), `kitesurf.UI.FormFactor <1|2|3>` forces desktop, tablet or phone. `kitesurf.OpenSettings`, `kitesurf.OpenGear`, `kitesurf.OpenSchool` and `kitesurf.OpenControls` open each screen from the main or pause menu and `kitesurf.MenuKey Escape` closes it. Screenshot Settings last in a run: closing it applies the saved display settings, which can take the window fullscreen. `kitesurf.Touch` reaches Slate only where the touch controls are up, so tap and drag menus over a ride (the pause menu and what it opens), not on the main menu's map. `LogKiteSurf: Menu layout: ...` says what the menus were sized from (`docs/ARCHITECTURE.md`, "Menu layout").
   - `kitesurf.MotionBar <0|1>` switches the motion-sensor bar and logs the controller, its raw readings and the resulting steer and bar position. It works in offscreen runs if a controller with sensors is connected.
   - `kitesurf.AudioRecordStart` and `kitesurf.AudioRecordStop <name>` record what the game plays, on a ride or in the menus, to `Saved/BouncedWavFiles/<name>.wav`. Offscreen runs use a dummy audio device and are muted as unfocused, so add `-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0`; then check the WAV's level instead of listening.
6. **Package a Linux Shipping build.**
   ```bash
   scripts/package-linux.sh
   ```
   Output is archived under `Build/`.
   On a Mac, `scripts/package-ios.sh Development [-device=<udid>]` builds the iPhone and iPad app
   (and installs and launches it), and `scripts/upload-testflight.sh` builds a Shipping archive,
   signs it for the App Store and uploads it to TestFlight (app 6845109257; testers join the
   "Friends" group's public link). It reads the App Store Connect API key from
   `~/.appstoreconnect/` (never the repository); `-noupload` only exports the `.ipa`. The build
   number is the UTC time, so each upload is higher than the last. After the upload,
   `scripts/testflight-distribute.py` (run with uv) waits for Apple's processing, writes What to Test
   (the commits since the last distributed build, or `-notes=`) in every beta locale, adds the build
   to the group (`-group=`, default Friends) and submits it for Beta App Review; `-nodistribute`
   skips that. Keep the version (1.0) and let the build number rise: only a new version's first
   build gets the full review. New saves in Shipping builds
   start with UNLOCK ALL on (`UKiteSurfSaveGame::NewSaveUnlocksAll`).
7. **CI** runs steps 2 and 3 on a self-hosted runner, followed by a non-blocking `gpu-smoke` job (step 5) for every push and pull request to `main`.
   CI builds are incremental: each job keeps `Binaries/`, `Intermediate/` and
   `DerivedDataCache/` from the previous run in the runner's workspace and deletes every other
   untracked file, so `gpu-smoke` reuses the editor that `build-and-test` just built.

## Pitfalls

- **macOS host.** The scripts keep to bash 3.2, the bash macOS ships: no `${var,,}`, no
  `mapfile`, and an array that may be empty is expanded as `${a[@]+"${a[@]}"}`, or `set -u`
  fails on it. macOS has no `flock`, so `with_gpu_lock` runs the command directly there. The
  Mac editor logs to `~/Library/Logs/Unreal Engine/KiteSurfEditor/` unless given `-stdout`,
  which `run-tests.sh` adds. Any running `UnrealEditor`, even the launcher's with no project
  open, makes UBT write hot-reload copies (`libUnrealEditor-KiteSurf-0001.dylib`) and point
  `Binaries/Mac/UnrealEditor.modules` at them. Floating-point results can differ from x86 by
  ~1e-5, since arm64 fuses multiply-adds; tests compare angles to 1e-4 rad, not tighter.

- **One GPU, one run at a time.** Agents, worktrees and the CI runner share one 8 GB GPU,
  and two Vulkan runs at once can crash with `VulkanMemory.cpp ... Out of memory`. The
  GPU-using scripts therefore take a machine-wide lock
  (`${XDG_RUNTIME_DIR:-/run/user/$UID}/kitesurf-gpu.lock`, via `with_gpu_lock` in
  `scripts/common.sh`) and queue behind each other, printing
  `=== Waiting for the GPU lock ..., held by: pid ... from <worktree> ...` while they wait.
  Taking it: `smoke-test.sh`, `render-menu-video.sh` (per take), `run-editor.sh` with
  `-RenderOffScreen`, `run-python.sh` with `-RenderOffScreen` or
  `-AllowCommandletRendering`, and `run-tests.sh` without `-nullrhi`. Not taking it: a
  windowed `run-editor.sh` (editor or `-game`), because someone is at the screen and it may
  stay open for hours, blocking every queued run; close it before GPU runs if VRAM is tight.
  Call the engine through these scripts, not directly, or the lock is bypassed.
  `KITESURF_GPU_LOCK=0` skips the lock; `KITESURF_GPU_LOCK_FILE` points it elsewhere.
  A wait is not a hang: check the holder's pid before killing anything.
- **RAM is shared too.** `KITESURF_MIN_FREE_RAM_GB=10` makes every run that goes through
  `with_gpu_lock` wait until that much RAM is available (`free -g`), for up to
  `KITESURF_RAM_WAIT_SECONDS` (3600), printing `=== Waiting for 10 GB of available RAM ...`. Off
  by default; set it when other agents or the CI runner are building on the same machine.
- **The lock only queues runs that take it.** Branches from before the lock, direct engine
  calls and windowed runs still hold VRAM; a 1280x720 smoke run needs about 3.5 GB, so it
  crashes at frame 0 next to any other offscreen game. With the lock held, a command
  therefore also waits for `KITESURF_GPU_MIN_FREE_MB` (4096) of free VRAM, for up to
  `KITESURF_GPU_WAIT_SECONDS` (900), printing `=== Waiting for 4096 MB of free VRAM ...` and
  the engine processes on the GPU. `smoke-test.sh` also retries a run that died with
  `Fatal error: [File:...VulkanMemory.cpp]` up to `KITESURF_SMOKE_OOM_RETRIES` (2) times.
  A red `gpu-smoke` with that error is contention, not a code bug: see who held the GPU in the
  log before blaming the change. Rebase old branches so their runs take the lock.
- **A green test run can be empty.** `scripts/run-tests.sh` only warns when the report is
  missing, and `scripts/parse_test_report.py` exits 0 if the report cannot be parsed. A run that
  crashes writes no report either, and the script then summarises the **previous** run's
  `Saved/Automation/Report/index.json`: delete that file before a run, or check its time and
  grep the log for `Signal 11`. Always
  read the `Test Results:` line and check that `Total` is the number of tests you expect.
- **Header or `UPROPERTY` changes need a full build**, not Live Coding.
- **`-nullrhi` has no renderer.** Tests that need rendering must be flagged `NonNullRHI`
  (see `kitesurf-automation-tests`) or they will fail or silently do nothing.
- **A cook or `-nullrhi` log saying "Ray tracing is disabled. Reason: not supported by
  current RHI" is expected.** It says nothing about the real game; check a `-game` run.
- **Headless `-RenderOffScreen` runs of the editor hit `VK_ERROR_DEVICE_LOST`** in the editor-only selection outline pass. Always use `-game` mode (not editor) for off-screen rendering checks and CI smoke tests. If Vulkan device loss ever occurs on specific hardware or driver configurations, apply the following mitigations:
  - Add `-NoRaytracing` to bypass hardware ray tracing pipeline initialization.
  - Disable async compute: `-ExecCmds="r.Vulkan.AllowAsyncCompute=0, r.RDG.AsyncCompute=0"`.
  - On the `koorikla` runner (NVIDIA RTX 4070 Ti SUPER, Linux 7.2 Vulkan SM6), standard `-game -RenderOffScreen` executes without requiring these flags.
- **The phone-size window on the Linux screen (Hyprland 0.56).** The float rule on
  `hl.dsp.exec_cmd(..., {float=true, size="1311 603"})` does not reach Unreal's main window, which
  comes up after the splash and gets tiled (466x503 on 2026-12-07). Float and size it once its title
  shows instead: `hyprctl dispatch 'hl.dsp.window.float({window="pid:<pid>"})'`, then
  `hl.dsp.window.resize({window="pid:<pid>", x=1311, y=603})` and `hl.dsp.window.center({...})`
  (`hyprctl clients` then shows `floating: 1`, `size: 1311,603`). The game renders at the logical size:
  `kitesurf.Screenshot` saves 1311x603 and Hyprland scales it 2x on the 4K monitor (`grim -g` gives the
  2622x1206 composite). The menus and HUD lay out from the height in points, so this is the iPhone 17
  Pro's layout. Start the scripted shots after the resize (frame 500 was safe). `kitesurf.MenuKey Down`
  stops at Settings' RESOLUTION dropdown; scroll Settings with `kitesurf.Touch` drags from the pause menu.
- **Binary assets are in Git LFS** (`.uasset`, `.umap`, textures, audio). A checkout
  without LFS content builds but fails at runtime.
- **Logs** are in `Saved/Logs/KiteSurf.log`; each run rotates the previous log to a
  `KiteSurf-backup-*.log` file. Make sure you are reading the run you care about.
- **Config changes live in `Config/DefaultEngine.ini`.** A running game only reflects the
  checkout it was started from.

## Verification

- `scripts/build.sh Development` exits 0.
- `scripts/run-tests.sh -nullrhi` prints `Failed=0` and the expected `Total`.
- For anything visual, state plainly whether you saw it in a `-game` run or only inferred
  it from logs.
