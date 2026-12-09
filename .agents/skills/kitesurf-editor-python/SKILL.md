---
name: kitesurf-editor-python
description: Generate KiteSurf levels and assets with Unreal editor Python.
version: 0.1.0
metadata:
  hermes:
    tags: [kitesurf, unreal-engine, python, assets, levels]
    related_skills: [kitesurf-build-test, unreal-enhanced-input, unreal-niagara]
---

# KiteSurf editor Python scripts

Unreal assets (`.uasset`, `.umap`) are binary and cannot be edited as text. In this
repository they are produced by Python scripts under `scripts/editor/`, run inside the
editor without a GUI. The script is the source of truth; the binary is its output.

## When to Use

- Creating or changing a level, an Input Action, an Input Mapping Context, a Blueprint
  default, or any other asset.
- Placing actors in `L_OpenWater` (meshes, kickers, lights, water bodies).
- Checking engine or project state from inside the editor (console variables, loaded
  assets).

For C++ classes use `unreal-cpp-gameplay`; for the input model use `unreal-enhanced-input`.

## Procedure

1. **Find the existing script for the asset** before writing a new one:
   - `scripts/editor/make_open_water_level.py` builds `/Game/Maps/L_OpenWater`.
   - `scripts/editor/make_input_assets.py` builds `IA_*`, `IMC_Default` and `BP_KiteRider`
     defaults.
   - `scripts/editor/make_sound_assets.py` synthesises the sound effects (`make_sound_wavs.py`,
     standard library only) and imports them as `SW_*` sound waves in `/Game/Audio`. The generator
     also runs on its own (`python3 scripts/editor/make_sound_wavs.py <dir>`) to listen before
     importing.
   - `scripts/editor/import_music.py` imports the music (`MU_Menu`, `MU_Ride<n>`): recorded tracks
     under free licences, committed in `art/music/` and listed in `art/music/tracks.json` (source
     URL, sha256, the ffmpeg edits) and `art/music/LICENSES.md`. Run `scripts/fetch-music.sh`
     first: it verifies the files and downloads any that are missing. Needs ffmpeg. A new track is
     an entry in both files; a different number of ride tracks is also
     `KiteSurfMusic::RideTrackCount`. Only CC0, public domain or Pixabay-licence music without
     asking the owner; CC-BY needs a credit shown in the game.
   - `scripts/editor/import_menu_art.py` draws the startup splash (`Content/Splash/`, loose PNGs the
     engine reads directly) and the menu background (`T_MenuBackground`) with `make_splash.sh`.
     Keep the art 8 bits per channel: a 16-bit PNG imports as linear data and looks washed out.
     When `scripts/render-menu-video.sh` has filmed the menu videos (`Content/Movies/*.webm`), the
     stills use a frame of the film, so run that first, then this.
   - The world's look is three scripts, run in this order before the level scripts:
     `make_water_fx_materials.py` (below), then `scripts/editor/make_world_materials.py` (`M_Ocean`, a copy
     of the Water plugin's water master with the stylised layers, and the ocean
     instances `MI_Ocean*_<Spot>`, the prop master `M_WorldProp` with one `MI_Prop<Slot>` per
     palette entry, and `MI_VolumetricCloud_<Spot>`, the engine's volumetric cloud material tuned per
     spot), then
     `scripts/editor/import_spot_assets.py`, which generates (`world_props.py`, pure Python) and
     imports the props: island, sandbar, shark, dolphin, seagull, rock, coral, boat and
     `SM_SprayPuff`. Each mesh slot is named after its material. The sand shapes are
     mirrored in `KiteSurfSpot.cpp`, and the island, sandbar and shark have triangle budgets in
     `KiteSurf.Assets.NoNaniteOnMobileMeshes`. The island, sandbar and boat get two engine-made
     LODs each (`LODS` in the script), which the same test checks.
   - `scripts/editor/world_look.py` is a module, not a script: each spot's sun, sky, fog, clouds,
     colour grade and ocean colours (`PRESETS`). The level scripts call
     `world_look.spawn_environment(<spot>)` and `world_look.style_ocean(...)`; change a spot's look
     there and rerun its level script. `scripts/capture-world-shots.sh <label>` takes comparison
     screenshots of every spot with Lumen off, at desktop and phone sizes; `--audit <label>` takes
     the graphics epic's full set and a performance CSV per spot, and `--compare <a> <b>` writes
     side-by-side sheets of two sets.
   - `scripts/editor/import_rider_parts.py` generates (`rider_meshes.py`) and imports everything
     rider: one skinned mesh per outfit (`SK_Rider<Outfit>` and its skeleton, written as glTF and
     imported through Interchange under `/Game/Characters/Riders/`, in the folders it lays out) that
     the ride poses every frame, the one-piece preview riders (the same skin posed), the palette
     texture `T_RiderPalette` and the four rider materials. Their lengths and the bind pose are
     mirrored in `RiderRig.h` (`BindPartTransforms`). Colour a part by its palette swatch in `rider_meshes.py` (a `paint` function per
     loft), not with a new material. `python3 scripts/editor/rider_meshes.py` prints each outfit's
     triangle count without the editor. Faces, hands, feet and kit are small lofts, tubes and
     ellipsoids added in the part builders (`build_head`, `build_arm`, `build_foot`, `build_harness`);
     a rider stays under 12,000 triangles (`KiteSurf.Assets.RiderMeshes`). The hands have no bones:
     they are set on the bar for the riding stance (`RIDING_BAR`, mirrored from where
     `AKiteRiderPawn` holds the bar).
   - The board is built in Blender, not here: `scripts/build-assets.sh board` runs
     `scripts/blender/board/build_board.py` and then `scripts/editor/import_board.py`, which imports
     `SM_KiteBoard` with its LODs, its baked textures and `M_KiteBoard`, and writes the board's
     collision hull back unchanged (the pawn's root sweeps with it). New and rebuilt models go the
     same way: see `kitesurf-blender-assets`. `scripts/editor/blender_import.py` is the shared
     module (FBX and texture import, Nanite off, LODs).
   - `scripts/editor/import_geometry.py` generates and imports the kite gear: the four kites,
     `SM_ControlBar` and
     `SM_ChickenLoop` (`kite_meshes.py`, with their line sockets), all with Nanite off for phones, one
     canopy texture per kite model and the gear palette (`kite_textures.py`, pure Python);
     run `scripts/editor/create_materials.py` after it to assign materials (the kite gear's are
     in `kite_materials.py`). `python3 scripts/editor/kite_meshes.py` prints each kite's
     triangles, span and canopy area without the editor. The board's strap loops
     sit at `STRAP_HALF_SPACING_CM` (`build_board.py`), mirrored from `RiderRig::StrapHalfSpacingCm`, and its outline
     is mirrored in `Tricks/BoardGrabPoints.h` (`KiteSurf.Rider.GrabSocketsOnBoard` checks the
     imported mesh). `import_geometry.py` reimports every mesh and texture; commit only the assets whose
     source changed. A new kite model
     is a `KiteDesign` in `kite_meshes.py`, a painter in `kite_textures.py`, a canopy material
     instance in `kite_materials.py`, and an entry in `KiteGear::GetMeshPath`.
   - `scripts/editor/import_gear_preview_assets.py` builds the gear preview's backdrop card
     (`SM_PreviewBackdrop`) and its unlit sky-and-sea gradient (`M_PreviewBackdrop`).
   - `scripts/editor/make_water_fx_materials.py` builds `M_WaterFoam` (wake, splash rings and
     whitecaps: the Water plugin's foam texture in world space, broken up and holed by per-instance
     data), `M_WaterSpray` (soft puffs for rail spray and splash drops) and `M_WindStreak` (gust
     ripples). The pools that wear them are in `UBoardWakeComponent`, `UWaterSplashComponent`,
     `UWaveFoamComponent` and `UWindStreakComponent`; the per-instance data layout is in
     `WaterFxCommon.h`, and the components set `Brightness` from the level's sun.
   Extend the existing script so one run still rebuilds the whole asset.
2. **Write the script against the `unreal` module** and make it idempotent: load the asset
   if it exists, create it if not, then set every property explicitly.
   ```python
   import unreal

   def get_or_create_asset(name, package_path, asset_class, factory=None):
       path = f"{package_path}/{name}"
       if unreal.EditorAssetLibrary.does_asset_exist(path):
           return unreal.EditorAssetLibrary.load_asset(path)
       tools = unreal.AssetToolsHelpers.get_asset_tools()
       return tools.create_asset(name, package_path, asset_class, factory)
   ```
3. **Save what you changed** (`unreal.EditorAssetLibrary.save_asset(path, False)`, or save
   the level) and print a clear line per asset so the log shows what happened.
4. **Run it with the engine's Python commandlet** through the wrapper; extra arguments are
   passed to the editor:
   ```bash
   scripts/run-python.sh scripts/editor/make_input_assets.py
   # Levels with water need a renderer (see Pitfalls):
   scripts/run-python.sh scripts/editor/make_open_water_level.py \
       -AllowCommandletRendering -vulkan -RenderOffScreen
   ```
   `PythonScriptPlugin` and `EditorScriptingUtilities` are enabled for the editor in
   `KiteSurf.uproject`.
5. **Assert the result in an automation test**, as `KiteSurf.Input.AssetsValid` does for
   the input assets, so CI notices when a script and its asset drift apart.
6. **Commit the script and the generated binary together.** Binaries go through Git LFS.

## Pitfalls

- **Editing only the binary.** A change made by hand in the editor is lost the next time
  the script runs. Change the script.
- **Nanite meshes look blocky on the phone.** The iPhone renderer has no Nanite and draws a
  Nanite mesh as its coarse fallback. Every script that imports a static mesh turns Nanite off
  (`nanite_settings.enabled = False`) and keeps the mesh within a phone triangle ceiling instead
  (`docs/graphics-budget.md`); `KiteSurf.Assets.NoNaniteOnMobileMeshes` checks every mesh under
  `/Game`, so a new mesh imported with the importer's default fails it.
- **Editor subsystems are `None` in the commandlet.**
  `unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)` returns `None` under
  `run-python.sh`, and `EditorStaticMeshLibrary.set_lods` then returns -1 without an error (this
  is why props had no LODs after #132). Make an instance instead: `blender_import.mesh_editor()`
  (`unreal.StaticMeshEditorSubsystem()`), whose `set_lods`, `import_lod` and
  `set_lod_screen_sizes` work; `blender_import.generate_lods(mesh, steps)` wraps the first.
- **Materials need a renderer.** Since UE 5.9, `MaterialEditingLibrary.recompile_material` raises
  in a commandlet without one, after the script has already deleted the old asset. Run the
  material scripts (`make_water_fx_materials.py`, `make_world_materials.py`, `create_materials.py`)
  with `-AllowCommandletRendering -vulkan -RenderOffScreen`, as for the levels with water.
- **Clearing a material graph in place crashes the commandlet.**
  `MaterialEditingLibrary.delete_all_material_expressions` trips an engine assertion (`!IsRooted`)
  under `run-python.sh`, and the script dies without saving, leaving stale assets. To rebuild a
  material, delete the asset and create it again; keep material instances and clear their
  parameters instead. `print` and `unreal.log` do not reach the commandlet log; `unreal.log_warning`
  does.
- **Non-idempotent scripts.** A script that appends on every run duplicates actors or
  mappings. Clear and rebuild, or look up before creating.
- **Absolute paths.** Do not hardcode a home directory; one existing script writes to
  `/home/<user>/...` and breaks in other checkouts. Build paths from
  `unreal.Paths.project_saved_dir()` or `unreal.Paths.project_dir()`.
- **Imported assets record their source path.** The import data, Interchange's factory node id
  (`Factory_<absolute path>`) and `import_lod`'s LOD filenames would publish a home directory in
  this public repository. Import from inside the project and call `import_paths.scrub(asset)` (or
  `scrub_and_save`) after every import; `scripts/editor/scrub_import_paths.py` fixes assets already
  saved, and `scripts/check-no-local-paths.sh` (a CI step) and `KiteSurf.Assets.NoLocalPathsInContent`
  fail on any `/home/<name>` or `/Users/<name>` in `Content/` or `art/`.
- **A script error does not always fail the process.** Read the log for Python tracebacks
  and for the lines you printed; do not rely on the exit code alone.
- **The commandlet has no renderer.** Anything that needs a viewport (screenshots, ray
  tracing state) will not behave as it does in the game. Verify visuals in a `-game` run.
- **Water bodies saved by a plain commandlet are invisible in game.** The Water plugin only
  builds a water body's mesh when the process can render
  (`UWaterBodyComponent::UpdateWaterBodyRenderData`), so `L_OpenWater` must be generated with
  `-AllowCommandletRendering -vulkan -RenderOffScreen`. The script refuses to save otherwise,
  and `KiteSurf.Level.OceanRendersAtSpawn` checks the saved level.
- **Edit a Gerstner wave generator before assigning it.** `UGerstnerWaterWaves` caches the
  generated wave list and only recomputes it when one of its own properties is set.
- **An ocean has a hole around its own origin** (its "island"). Keep the `WaterBodyOcean`
  actor far from the play area and the `WaterZone` over it.
- **The Water plugin is experimental** in 5.8. Property names on water actors change
  between versions; confirm them against the engine source, not from memory.

## Verification

- The script's printed lines appear in the log with no traceback.
- `git status` shows the expected asset files changed, and only those.
- The automation test covering the asset passes.
- For level changes, a `-game` run shows the result; say so explicitly, or say it was not
  checked.
