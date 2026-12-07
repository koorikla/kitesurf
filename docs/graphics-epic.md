# Graphics epic

A plan for raising the overall look of KiteSurf, split into six workstreams that separate
agents can take. It starts from an audit of `main` at `1bc6ab7` (2026-12-05).

Scope: looks only. The physics (`UKiteComponent`, `UBoardMovementComponent`, the wave
parameters the water queries read, the sand shapes in `KiteSurfSpot.cpp`) is being reworked by
other agents and **must not change** under this epic. Graphics code reads the simulation's
state; it never writes it.

## 1. Audit

### How it was captured

68 screenshots, all offscreen `-game` runs on Linux/Vulkan with Lumen off
(`r.DynamicGlobalIlluminationMethod=0`, `r.ReflectionMethod=2`) and `scalability 1`, which is
the nearest desktop stand-in for the `IOS_Epic` profile. Nothing here was seen on an iPhone.

- `scripts/capture-world-shots.sh audit desktop phone`: chase, wide and low for the three
  spots, and the menu's attract screen, at 1600x900 and 1311x603.
- An audit-only script (`extra-shots.sh`, kept beside the images) with `-benchmark -fps=30`:
  `kitesurf.Shot Close / KiteView / Side / Orbit`, then the menu video's scripted send
  (2 to 3 m, 8.5 m once in the storm) with frames in the air and on landing. Desktop for all
  three spots, phone for open water.
- The main menu with its buttons (`kitesurf.MenuKey Enter`) and the gear screen
  (`kitesurf.TogglePause`, then `kitesurf.OpenGear`).

The images are in `/home/koorik/work/kitesurf-agents/shots/audit-1bc6ab7/` on the Linux box,
named `audit_<map>_<desktop|phone>_<shot>.png`. They are the "before" set for every acceptance
check below. They are not in the repository. `scripts/capture-world-shots.sh --audit <label>`
retakes the set (and the gear screen over the pause menu, `pausegear`), and
`scripts/capture-world-shots.sh --compare /home/koorik/work/kitesurf-agents/shots/audit-1bc6ab7/audit <label>`
writes the side-by-side sheets.

Not captured: a kite loop, a crash, a big (10 m+) jump from the chase camera, a session
results card, and anything with Lumen on.

### What looks good

1. **Sky and clouds.** The volumetric cumulus over open and flat water and the storm's grey
   deck with a break of light are the best thing on screen. Keep them as they are.
2. **Water colour on open water.** The luminous turquoise reads as tropical and matches what
   the owner liked.
3. **HUD and menus.** Clean, consistent, legible at phone size.
4. **The kite's canopy graphics.** Bold panels read well from the chase camera and from above.
5. **Storm mood.** Sky, fog and the low cold sun set a clear, different atmosphere.
6. **Rider character idea.** Face, beard, hat, harness and gloves give a character at close
   range.

### What looks weak, ranked by player impact

1. **The water has colour but no surface.** No whitecaps, crest foam, sparkle or shoreline
   anywhere. Open water is a smooth gel; flat water is a pale mirror with nothing in it; the
   storm's 5 m swells look like polished plastic dunes (`*_StormWater_desktop_chase`,
   `_side`). From above (`*_kiteview`) the sea is one flat teal with no depth change, even
   with sandbars switched on. It is 60 to 70 % of every frame.
2. **Water effects look like placeholders.** The wake is a straight, uniform white band, wider
   than the board, with visible stripes up close, like a painted road line
   (`*_OpenWater_desktop_chase`, `_close`). Spray is a handful of hard white balls. Wind
   streaks are long, opaque white shards, some as large as the kite (`*_kiteview`,
   `*_FlatWater_desktop_wide`), and read as scratches on the image, not as wind. Take-off and
   landing have no splash at all.
3. **Rider and kite are hard to read at gameplay distance, and stiff up close.** In the chase
   camera the rider is about 70 px tall at 900p and about 45 px on the phone; the storm rider
   is a dark figure on dark water. Neither rider nor kite casts a visible shadow on the water,
   so height in a jump is hard to judge. Up close (`*_close`) the limbs are even tubes, the
   skin is one flat tone, the pose is a mannequin's, and nothing moves: the canopy is rigid,
   the lines are dead-straight, 1.2 cm thick hoses with dither noise.
4. **Jumps have no visual drama.** In the air the frame looks the same as riding
   (`*_jump1..4`): no pull-back or FOV change with height, no speed cue, no burst on pop, no
   impact on landing. For a big-air game this is the largest gap between design and picture.
   The jump read-out also collides with the trick card ("2.2 m" sits on the kite and the card
   covers its sub-line, `*_jump4`, `*_land1`).
5. **The world is empty.** One island a few pixels high on the horizon, nothing in the middle
   distance, no shore, no reference for speed or height. The dark blobs under the surface
   (sharks) read as smudges.
6. **The menu sells the old game.** `MenuLoop.webm` still shows the earlier rider, kite and
   darker water (`audit_L_MainMenu_desktop_menu`, `_menu_buttons`), behind a menu in the new
   style.
7. **Camera and exposure faults.** The cinematic `Wide` and `Low` cameras go under water in
   the storm swell and show a flat teal slab (`*_StormWater_*_wide`, `_low`); the menu video
   re-film will hit this. The sun's disc is a hard white ellipse when in frame (seen on flat
   water, in the kite school's opening shot).
8. **Gear screen preview.** The rider and kite are small in the frame, and the backdrop drew
   as a grey grid in the capture (`audit_gear_desktop`). Shaders were still compiling in that
   run, so check before treating the grid as a bug.
9. **No LODs, no measured budget.** Props have none (the scripted LOD call failed in #132),
   and the cost of the clouds, water and effects on the phone has not been measured since
   #139. *Closed by A1 on the desktop: the island, sandbar, boat and board have LODs and
   `docs/graphics-budget.md` has the measured baseline. The device measurement is still open.*

## 2. Art direction

**One line:** a sunny Saturday-morning cartoon of a real kite spot. Natural shapes and light,
simplified and exaggerated; never blocky, never flat cut-outs, never photoreal.

**Shape language.** Soft and inflated, like the kite itself: rounded silhouettes, generous
bevels, no hard polygon edges, no visible facets at any distance the camera reaches.
Proportions are stylised (bigger head, hands and feet; tapered limbs with a clear elbow, knee
and calf) so a pose reads at 45 px. Detail comes from silhouette and baked shading (ambient
occlusion, a soft normal map for seams, folds and panels), not from small geometry or noisy
textures.

**Palette.** Three families and one rule.

| Family | Use | Colours |
| --- | --- | --- |
| Sea and sky | 80 % of the frame, calm | turquoise `#18B8C4`, lagoon `#7FDCCB`, deep `#0E6E8C`, sky `#2F7FD6`, cloud white `#F6F8FA` |
| Land | warm rest for the eye | sand `#F2DDA8`, palm green `#3FA05A`, rock `#8A7F78` |
| Hero | rider, kite, board, score effects | saturated warm or neon accents: red `#E8402C`, sun yellow `#FFC83D`, lime `#B6F000`, magenta `#E8368F` |

The rule: the hero family is reserved for the rider, the gear and feedback. Nothing in the
environment may be more saturated than the kite. The storm keeps the hero colours at full
strength while everything else desaturates.

**Lighting per spot.**

| Spot | Time and mood | Key points |
| --- | --- | --- |
| `L_OpenWater` | Late morning trade-wind day, bright and clean | High warm-white sun, deep blue sky, fair-weather cumulus, short soft shadows, sparkle on the wave faces |
| `L_FlatWater` | Golden hour in a lagoon, relaxed | Low warm sun behind the rider's shoulder, long shadows, pale water with visible sand and shallows, a pink-gold horizon |
| `L_StormWater` | Squall with a break in the cloud, dramatic but readable | Slate sky, one cold shaft of light, deep teal swell with bright foam crests, rain bands far off; rider and kite get a rim light |

**Readability at gameplay distance.** These are requirements, checked on the phone preset:

- The rider's silhouette separates from the water in all three spots: a rim or fill light on
  the character, and the value of the wetsuit or shorts at least 30 % away from the water
  behind it.
- The rider and the kite always have a shadow on the water (a soft blob is enough), so height
  is readable.
- The kite's leading edge and one bold canopy shape are recognisable at 30 px.
- Lines are thin and quiet when taut, visible as a curve when slack.
- Effects never hide the rider: foam and spray stay behind and below the board.

## 3. iPhone budget

The target is an iPhone 17 Pro at 60 fps (16.6 ms) on `METAL_SM5_IOS` with the `IOS_Epic`
profile in `Config/DefaultDeviceProfiles.ini`: no Nanite, no Lumen, CSM, SSR, TAA, content
scale 1.5 (1311x603).

The budget is a **frame budget**, kept in `docs/graphics-budget.md` with the measured baseline:
milliseconds per category, draw calls and triangles in view. A phone of this class draws several
hundred thousand to over a million triangles a frame; what breaks the frame is draw calls,
overdraw, shadow passes and bandwidth, so those are what the streams are held to. The first
version of this section had per-mesh triangle limits of 12,000 / 6,000 / 4,000; they were guesses,
not measurements, and the owner replaced them with the ceilings below.

All numbers here are **provisional until measured on device** (`scripts/ios-perf-capture.sh`,
described in `docs/graphics-budget.md`). The limits marked *tested* are enforced by
`KiteSurf.Assets.NoNaniteOnMobileMeshes` and `KiteSurf.Assets.RiderMeshes`; they are ceilings so
that one asset cannot eat the frame, not targets to fill.

| Item | Limit |
| --- | --- |
| Rider, LOD 0 | 40,000 triangles (*tested*), 2 materials, one 1024 px texture set |
| Kite, LOD 0 | 25,000 triangles (*tested*), 3 material slots, one 1024 px canopy texture |
| Board, LOD 0 | 25,000 triangles (*tested*) |
| Bar and chicken loop, LOD 0 | 6,000 triangles each (*tested*) |
| Hero prop, LOD 0 | 30,000 (*tested*, the default for any mesh); the island, sandbar and shark keep their own lower limits; far props carry at least 3 LODs, the last at 25 % or less (*tested* for the island, sandbar, boat and board) |
| Triangles in view | 1,000,000 |
| Mesh draw calls in view | 300 |
| Materials | one master per family (prop, rider, gear, water effect); instances only |
| Live effect instances | 400 particles or instances in total; translucent overdraw of two full screens at most |
| Shadow cascades | 2 on the phone |
| Each workstream's cost | no more than 0.5 ms GPU on the phone preset, measured before and after |

Until someone runs the device capture, "the phone preset" means the desktop run at 1311x603
with the Lumen-off settings and `scalability 1`. It shows relative cost, not the iPhone's
frame time; say which one a number comes from.

## 4. Asset pipeline: Blender

Until now every mesh was generated as raw vertices in Python (`rider_meshes.py`,
`kite_meshes.py`, `world_props.py`), which is a large part of why models looked blocky. From
this epic on, models are built with Blender 5.2 from Python: headless for the build that is
committed (`/usr/bin/blender -b -P <script>`, wrapped by `scripts/build-assets.sh <family>`;
ImageMagick is at `/usr/bin/magick`), and live in a shared GUI Blender for look-dev
(`scripts/blender/live.py`). Committed asset builds run on the Linux box. The
`kitesurf-blender-assets` skill has both modes; the board is the pilot (`scripts/blender/board/`).

- **Source of truth:** a Blender Python script per asset family under `scripts/blender/`. It
  builds the model from code: subdivision surfaces, smooth normals, proper UVs, baked ambient
  occlusion, normal and curvature maps, and for characters a real armature with skin weights.
- **Outputs:** `.blend` and `.fbx` (and baked textures) under `art/<family>/`, committed
  through Git LFS and regenerable from the script. `*.fbx` and `*.png` are already LFS
  patterns; `*.blend` has to be added to `.gitattributes`.
- **Import:** `scripts/editor/import_<family>.py` imports the FBX files and textures and builds
  the materials, with Nanite off and the LODs made in Blender
  (`scripts/editor/blender_import.py`). One wrapper, `scripts/build-assets.sh <family>`, runs
  Blender and then the import.
- **Contracts that must survive a remodel**, because C++ mirrors them: rider bone names, bind
  pose and lengths (`RiderRig.h`), hand positions on the bar (`RIDING_BAR`), the kites' line
  sockets, span and area (`KiteGear`), the board's outline, strap spacing and grab sockets
  (`Tricks/BoardGrabPoints.h`), and the island and sandbar sand shapes (`KiteSurfSpot.cpp`).
  The tests that check them (`KiteSurf.Rider.*`, `KiteSurf.Assets.*`, `KiteSurf.Spot.*`) must
  stay green without being loosened.
- AGENTS.md's rule holds: change the script, rerun it, commit the script and the binaries
  together.

## 5. Workstreams

Six streams. A opens and closes the epic; B to F run in parallel once A's first part is in.

| | Stream | Size | Model | Starts after |
| --- | --- | --- | --- | --- |
| A | Foundations: shot harness, budgets, Blender pipeline pilot; closing pass | M | cheaper (Sonnet-class) | nothing |
| B | Rider, kite and board remodel in Blender | L | stronger (Opus-class) | A1 |
| C | Water surface and water effects | L | stronger | A1 |
| D | Lighting, post and readability | M | stronger | A1; rebase on C |
| E | Secondary motion, camera and jump feel | L | stronger | A1; kite material part after B |
| F | Environment dressing and a beach spot | M | cheaper for the asset scripts, one stronger look-dev review | A1 |

Merge order: **A1, then C, D, B, F, E in whatever order they are ready, then A2.** The only
ordering that matters inside the middle group: D rebases on C (both edit `world_look.py`), and
E's canopy flutter lands after B's kite materials. Each stream is one or more pull requests
under AGENTS.md's merge rule.

Every stream's pull request must include: before and after images from the harness for the
shots named in its acceptance list, at both the desktop and phone presets; the harness's
performance numbers before and after; and the test line from `scripts/run-tests.sh -nullrhi`.

### A. Foundations and closing pass

**Goal.** Make the look measurable and the Blender route real, so the other streams have a
ruler and a pipeline; at the end, verify the whole and re-film the menu.

**A1 deliverables (first, blocks the rest).**
- `scripts/capture-world-shots.sh` gains the audit's extra shots as a preset (close, kite
  view, side, orbit, the scripted jump, landing, the gear screen via pause, the menu with
  buttons), with `-benchmark -fps=30` so runs are comparable, and a `--compare <a> <b>` mode
  that writes side-by-side sheets with ImageMagick.
- A performance capture per map on the phone preset: frame, game, draw and GPU time, draw
  calls and triangles, written to `Saved/WorldShots/<label>_perf.csv`.
- `docs/graphics-budget.md` with the measured baseline; section 3's estimates replaced.
- The Blender pipeline of section 4 proven on one small asset end to end (the rock or the
  board): `scripts/blender/`, `art/`, `scripts/build-assets.sh`, `*.blend` in
  `.gitattributes`, a `kitesurf-blender-assets` skill under `.agents/skills/`, and the
  `kitesurf-editor-python` skill updated.
- LODs: find why `set_lods` failed in the commandlet and fix it, or generate LODs in Blender
  and import them; LODs for the island, sandbar and boat.

**A2 deliverables (last).**
- Re-film `Content/Movies/*` with `scripts/render-menu-video.sh` once B to F are in, then
  `import_menu_art.py` for the stills; the cinematic cameras must stay above the surface
  (E fixes the camera; A2 confirms it in the storm).
- Full harness run, performance table against the baseline, and an update of section 1 of
  this document: which of the nine problems are closed.

**Acceptance.** One command reproduces the audit set; the performance CSV exists for all
three spots; the pilot asset is regenerated from its Blender script with no manual step and
passes `KiteSurf.Assets.*`; LODs present on the three props (new assertion in
`MobileMeshTests.cpp`). A2: the menu video shows the current rider, kite and water; the total
cost of the epic is within the budget table or the overrun is listed per stream.

**Owns.** `scripts/capture-world-shots.sh`, `scripts/build-assets.sh`, `scripts/blender/`
(layout and shared helpers), `scripts/render-menu-video.sh`, `scripts/editor/import_menu_art.py`,
`Content/Movies/`, `Content/Splash/`, `Source/KiteSurf/Private/Tests/MobileMeshTests.cpp`,
`Config/DefaultDeviceProfiles.ini`, `docs/graphics-budget.md`, `.gitattributes`.

### B. Rider, kite and board remodel

**Goal.** Characters and gear that look hand-modelled and soft, read at 45 px, and hold up in
the close-up and the gear screen.

**Deliverables.**
- The three riders rebuilt in Blender: subdivision-modelled body with tapered limbs and real
  joints, a proper armature with painted or computed skin weights (same bone names and bind
  pose), hands and feet with form, baked AO and a soft normal map, one texture set per outfit.
  Add a few extra bones for secondary motion (hat tip, beard, shorts hem) for stream E to
  drive; they must be optional to the rig code.
- The four kites, bar, chicken loop and board rebuilt: inflated leading edge and struts with
  seams, canopy with slight billow between struts, panel stitching in the normal map, bridle.
  Canopy UVs laid out so stream E's flutter mask (vertex colour: 0 at the leading edge and
  struts, 1 at the trailing edge) is present on every kite.
- Rider and gear materials: two master materials, a rim term and an ambient lift that work
  without Lumen. A default rider other than Santa for the audit shots is the owner's call;
  raise it, do not decide it.
- The gear screen's preview framed larger, with a backdrop that fits the palette.

**Acceptance.** Harness shots `close`, `chase`, `kiteview`, `side` and the gear screen, three
spots, both presets, against the audit set: no visible facets or tube limbs in `close`; the
rider's stance readable in the phone `chase`. Triangles at LOD 0 (ceilings, section 3): rider at
most 40,000, kite 25,000, board 25,000, bar and loop 6,000 each, with LODs for the chase camera's
distance; rider 2 materials, kite 3 slots; 1024 px texture sets. The board is already rebuilt
(A1's pilot, `scripts/blender/board/`); B restyles or keeps it.
`KiteSurf.Rider.*`, `KiteSurf.Assets.*`, `KiteSurf.Gear.*` and the trick rig tests pass
unchanged. No more than 0.3 ms GPU on the phone preset.

**Owns.** `scripts/blender/rider/`, `scripts/blender/gear/`, `art/rider/`, `art/gear/`,
`scripts/editor/import_rider_parts.py`, `import_geometry.py`, `create_materials.py`,
`kite_materials.py`, `kite_textures.py`, `import_gear_preview_assets.py`,
`Content/Characters/`, the gear meshes and materials, `UI/KiteSurfGearPreview.*`. Retires
`rider_meshes.py`, `kite_meshes.py` and `generate_mesh_objs.py` once replaced. Touches
`RiderRig.h` only to add the optional bones, announced to the physics and trick agents first
(`tmux-agent-comms`).

### C. Water surface and water effects

**Goal.** Water that looks like water in a cartoon: a surface with foam, sparkle and depth,
and a wake and spray worth watching for a whole session.

**Deliverables.**
- Ocean material per spot: foam on crests driven by wave height or slope (heavy in the storm,
  occasional whitecaps on open water, none on flat), stylised sun sparkle, a soft horizon
  blend, and depth colour: pale sandy shallows over sandbars and around islands, shoreline
  foam where water meets sand. Caustics over the shallows on desktop only.
- Wake: a V with a foam core that breaks up and fades, width and length from board speed,
  thinner when edging; no stripes. Spray as a soft sheet off the rail, not balls.
- A take-off burst and a landing splash scaled by the landing's g, plus a ring of foam left
  on the surface. Reads events and state from the pawn; adds none.
- Wind streaks restyled as faint, short, soft gust ripples; a gust should be visible as a
  darker patch travelling over the water.
- A simple underwater treatment (tint and fog) for when a camera does dip under.
- Niagara or instanced meshes: pick by measurement, keep to the effect budget.

**Constraint.** The Gerstner wave parameters and anything `KiteWaterSurface` or the water
queries read stay as they are: the board rides those waves. Colour, foam and normals only.

**Acceptance.** Harness shots `chase`, `low`, `kiteview`, `close`, `jump*` and `land*`, three
spots, both presets: storm crests carry foam; sandbars and the island's shallows are visible
from `kiteview`; the wake no longer reads as a band; a landing shows a splash. At most 400
live effect instances, two screens of translucent overdraw, 0.5 ms GPU on the phone preset.
`KiteSurf.Level.WorldLook`, the wake tests and the physics tests pass; new tests for the
splash's trigger and the effect caps.

**Owns.** `scripts/editor/make_world_materials.py` (ocean part),
`make_water_fx_materials.py`, the `ocean` entries of `world_look.PRESETS` and `style_ocean`, `M_Ocean`,
`BoardWakeComponent.*`, `WindStreakComponent.*`, a new `WaterSplashComponent`, the water
materials and `SM_SprayPuff`.

**Status.** The first part is in: the wake is a V (a foam core that breaks up, two arms that
open with speed and close on an edge); rail spray and splash drops are soft stretched puffs;
`UWaterSplashComponent` throws the take-off burst and the landing splash with its ring of foam,
scaled by the landing's g; `UWaveFoamComponent` lays whitecaps on the crests (heavy in the
storm, the odd one on open water, none on the lagoon), as instanced foam round the rider and not
in the ocean material, so the plugin's material and the waves are untouched; the wind streaks
are short, faint ripples; the pools are capped at 400 instances (`WaterFxBudget`,
`KiteSurf.WaterFx.EffectCaps`). Measured cost: `docs/graphics-budget.md` section 3.

The second part is the ocean material. `M_Ocean` is a copy of the Water plugin's water master with
four layers laid over its output (`make_world_materials.make_ocean_master`); the waves are the
plugin's own graph, unchanged, and the water queries are CPU side. Shoreline foam: a lacy fringe where
the sea floor is within half a metre of the surface, so it follows the real waterline, plus a band
of swash in the sand's own material. Depth colour: `SM_IslandShallows` and `SM_SandbarShallows`, shelves
of pale sand under the water round each island and sandbar (looks only; `KiteSurfSpot` spawns them),
which the sea's absorption turns into pale turquoise shallows. Gust patches: `UWindStreakComponent`
writes the wind's own gust field into a 48 x 48 texture round the rider (`FillGustField`) and the sea
darkens by it, so a gust is seen coming. Sun sparkle: twinkling glints on the faces that mirror the
sun, strong at midday, faint in the storm. A horizon haze beyond 600 m. `kitesurf.Shot Shallows` looks
down on the nearest sand. Measured on the phone preset (window tiled to 466 x 504): GPU 2.42 to 2.43 ms
on open water, 2.41 to 2.41 ms in the storm; no translucent overdraw added.

The third part adds `UOceanSurfaceComponent` on the pawn, which writes the sea's per-frame parameters
and drives the underwater look (looks only: it reads the pawn, the wind and the water height).
Shoreline foam off the board: the depth read sees anything floating as a floor just under the
surface, so `M_Ocean` now clears its shoreline foam inside `FoamExclude` (round the board, 2.6 m)
and `FoamExclude2` (round the kite when it is down on the water, 6.5 m); the fringe comes only from
sand and rocks, and the board shows its own wake and spray. `kitesurf.Ocean.FoamExclusion 0` turns
it off for before and after pictures. Far whitecaps: beyond 75 m, soft 4 m patches of foam in 15 m
clusters (two scales of the 64 x 64 noise), as many as the spot's `FarFoam` (storm 1.0, open 0.85,
flat 0.15) times the wind's `WindFoam` (none below 14 kn, full from 40 kn) allow. Where a pixel
covers more sea than a patch (far off, at grazing angles) the mips flatten the noise and no patch
would pass the threshold, so there the material draws the patches' average instead, a faint
streaky whitening broken up by a very large noise. It switches on the pixel's footprint (world
derivatives), not on distance. `kitesurf.Ocean.WindFoam <0..1>` fixes the wind's share for tuning.
Underwater: `M_Underwater`, a post process after tonemapping (one full-screen pass, mobile-safe),
tints the scene turquoise and fades it into a turquoise fog with distance, paler looking up. An
unbound post process component blends it in over the camera's first 35 cm under the surface, so
the waterline has no hard cut. `kitesurf.Shot Underwater` films from 2 m under the rest level.

Still open: caustics over the shallows on desktop (the plugin's `Caustics` switch is a static switch,
so it needs a desktop-only instance). A look at the flat-water spot with the new material (only
storm and open water were filmed). The landing ring reads as a patch more than a ring from the
chase camera. Whether single layer water's depth read, which the shoreline foam uses, works on the
iPhone's renderer (not checked on a device). The storm's far sea is mostly hidden by its fog in
the chase and wide shots, so its far whitecaps show little there. On-screen captures tile to
466 x 503, too small to judge the board's fringe closely; the exclusion is checked by
`KiteSurf.WaterFx.OceanSurfaceParameters` and by A/B frames with the cvar, not by eye at full
resolution.

### D. Lighting, post and readability

**Goal.** Each spot gets the mood of section 2, and the rider and kite read in all of them, on
the phone's renderer.

**Deliverables.**
- Per-spot sun, sky, fog and grade tuned to section 2: golden hour on flat water, a stronger
  light shaft and far rain bands in the storm. A soft sun disc with a mild glow in place of
  the white ellipse.
- Shadows on water for rider and kite on the phone: CSM where it holds up, otherwise a blob
  shadow projected to the surface (visual only, placed from the height the pawn already
  knows).
- Character readability: a rim or fill light term for rider and gear (with B's materials), and
  exposure and local contrast so the storm rider separates from the swell.
- Exposure: fixed or tightly clamped per spot so jumps towards the sky do not pump.
- Phone parity: each change checked on the phone preset; a short table of what desktop adds
  (Lumen, volumetric fog, caustics).

**Acceptance.** Harness shots `chase`, `wide`, `side`, `jump3side`, three spots, both presets:
a shadow under the rider in every airborne shot; the storm rider's value contrast against the
water at least 30 % (sample the screenshot with ImageMagick and state the numbers); no
blown-out sun disc; clouds unchanged in character. 2 shadow cascades on the phone; at most
0.5 ms GPU on the phone preset. `KiteSurf.Level.WorldLook` updated for the new values.

**Owns.** `scripts/editor/world_look.py` except the `ocean` entries, the environment part of
the three level scripts, renderer settings in `Config/DefaultEngine.ini`, `WorldLookTests.cpp`.
The device profile stays with A; ask A for changes.

### E. Secondary motion, camera and jump feel

**Goal.** Things move like they are in wind, and a big jump looks like one. Arcade and
exaggerated, in the spirit of a skate game's big air.

**Deliverables.**
- Kite: canopy flutter and luffing from a material world-position offset on B's mask, driven
  by line tension and angle of attack; the canopy visibly loads on the pop and softens when
  stalled.
- Lines: thinner, with sag that grows as tension drops and a slight bow in a loop; no dither
  noise.
- Rider body language on top of the existing poses: anticipation crouch on load, stretch on
  pop, head looking where the kite goes, loose arm and hat or beard follow-through, a landing
  squash sized by g, a wobble on a sketchy landing.
- Camera: FOV kick and pull-back that grow with height, a small trauma-based shake on hard
  landings, look-ahead in loops, all exponential and frame-rate independent, with a
  reduced-motion setting. The cinematic `Wide` and `Low` cameras clamp above the wave surface.
- Speed and height cues: subtle screen-edge speed lines above a speed threshold, a wind trail
  off the kite's tips in a loop, a short hit-stop only for the biggest landings.
- The jump read-out and trick card no longer overlap.

**Constraint.** All of it is presentation: it reads tension, speed, height, state and landing
g; it changes no force, timing or input. Hit-stop must not alter the simulation's outcome
(pause presentation, not the fixed step), agreed with the physics agents before merging. New
code goes in new components so edits to `KiteRiderPawn.cpp` and `KiteComponent.cpp`, which
the physics agents are changing, stay to a few lines; coordinate through `tmux-agent-comms`.

**Acceptance.** Harness shots `jump1..4`, `land1..2`, `close`, `side` on all spots, plus a
short frame sequence (`kitesurf.CaptureFrames`) of one jump and one loop, before and after:
the airborne frames are visibly distinct from riding (wider view, rider stretched, canopy
loaded); landing shows squash and shake. Feel benchmark `KiteSurf.Feel.*` and every physics
test unchanged; new tests for the camera's frame-rate independence, the reduced-motion
setting and the cinematic cameras staying above water. At most 0.3 ms on the phone preset.

**Owns.** New `RideFeelComponent`, `KiteVisualComponent` and their tests, the kite line
rendering, `Capture/KiteSurfCinematicCamera.*`, `CameraFramingTests.cpp`, the secondary-motion
part of `RiderCharacter.*`, the jump read-out's layout in `KiteSurfHUD.cpp`.

**Status (part 1, 2026-12-07).** `URideFeelComponent` (`RideFeelComponent.*`, tests in
`RideFeelTests.cpp`) adds, on top of the pawn's framing and never past its caps: widening (up to
+14 deg) and pull-back (up to +6 m) that grow with height, a smooth pop punch, a trauma shake on hard,
sketchy and crashed landings (pitch and yaw only), a lead towards a looping kite, and on the rider a
pop stretch, a landing squash sized by g (mesh scale plus knee bend) and a sketchy-landing torso
wobble. `kitesurf.ReducedMotion` / settings REDUCED MOTION: no shake or punch, half the rest.
`kitesurf.RideFeel 0` turns it all off for before/after shots. The cinematic `Wide` and `Low`
shots clamp 120 cm above the wave under the camera. Not done yet: head look (the rig has no head
bone), arm and hat follow-through, speed lines, kite-tip trail, hit-stop, canopy flutter (waits for B's mask), a `kitesurf.CaptureFrames` sequence.
The read-out/trick-card spacing was fixed with the phone readability pass (2026-12-07): a grid gap
and a little more between the read-out's detail line and the card, and the landed height measured
rather than assumed (`docs/qa/2026-12-07-hud-type/`).

### F. Environment dressing and a beach spot

**Goal.** A world with a middle distance: things to ride past, a shore to launch from, life in
the air and water.

**Deliverables.**
- The existing props rebuilt in Blender to the shape language (island, palms, rocks, coral,
  boat, shark, dolphin, gull) with baked AO and LODs; sand shapes unchanged.
- New pieces: distant headlands and horizon islands as cheap far meshes or cards, buoys and
  channel markers for speed reference, a few boats, a flock of birds, fish shadows that read
  as fish, a jetty.
- Each existing spot dressed so every chase-camera heading has something in the middle
  distance, without clutter in the riding lane.
- A fourth spot, `L_BeachBay` (visuals and level only): a curved beach upwind with palms, huts
  and parked kites, shallows shading into deep water, an onshore-to-cross wind layout so the
  future "stay upwind" mode has a shore to lose ground against. The rule itself is gameplay
  and not part of this stream.

**Acceptance.** Harness `chase`, `wide`, `low`, `kiteview` on all spots, both presets: at
least one landmark above 40 px in every `chase` heading on the phone; nothing more saturated
than the kite. At most 1,000,000 triangles and 300 mesh draw calls in view; far props on LODs; each
new prop within the prop limit and under the prop master material. `KiteSurf.Assets.WorldProps`,
`KiteSurf.Spot.*` and `KiteSurf.Level.*` pass, extended for the new level and props.

**Owns.** `scripts/blender/props/`, `art/props/`, `scripts/editor/import_spot_assets.py`, the
prop part of `make_world_materials.py`, the dressing part of the level scripts, a new
`make_beach_bay_level.py`, the ambient-life (visual) part of `KiteSurfSpot.cpp`. Retires
`world_props.py` once replaced.

### Shared files

| File | Who edits which part |
| --- | --- |
| `scripts/editor/world_look.py` | C: `ocean` entries and `style_ocean`. D: everything else. D rebases on C. |
| `scripts/editor/make_world_materials.py` | C: ocean. F: props. D: clouds, if touched. |
| `make_*_level.py` | D: environment calls. F: props and dressing. C: none (through `world_look`). |
| `KiteRiderPawn.*`, `KiteComponent.*` | Physics agents. E and C add components and read state; a few lines of wiring at most, announced first. |
| `RiderRig.h` | Trick and physics agents. B adds optional bones only, announced first. |
| `KiteSurfHUD.cpp` | E: the jump read-out's position only. |

## 6. Out of scope

Gameplay rules (the upwind mode), physics and tuning, sound, new tricks, HUD redesign, and
any device-side iOS profiling beyond what the owner can run.
