---
name: kitesurf-blender-assets
description: Build KiteSurf models in Blender from Python (headless for the reproducible build, live in a shared GUI Blender for look-dev) and import them into Unreal.
version: 0.1.0
metadata:
  hermes:
    tags: [kitesurf, blender, assets, fbx, lod, baking]
    related_skills: [kitesurf-editor-python, kitesurf-automation-tests, kitesurf-build-test]
---

# KiteSurf Blender assets

Models are built by Blender Python scripts under `scripts/blender/`, exported to `art/<family>/`
and imported into Unreal by `scripts/editor/import_<family>.py`. The script is the source of
truth; the `.blend`, `.fbx`, textures and `.uasset` files are its outputs, committed with it
(Git LFS). The pilot is the board: `scripts/build-assets.sh board`.

## When to Use

- Remodelling or adding a mesh: rider, kite, board, bar, props.
- Changing a baked texture (base colour, ambient occlusion) or an asset's LODs.
- Looking at a model while you shape it (the live mode below).

For materials, levels and other editor assets use `kitesurf-editor-python`. The older pure-Python
generators (`rider_meshes.py`, `kite_meshes.py`, `world_props.py`) stay until their family is
rebuilt here.

## Two modes

| | HEADLESS | LIVE |
| --- | --- | --- |
| What | `blender -b --factory-startup -P <script> -- --out art/<family>`, wrapped by `scripts/build-assets.sh <family>` | The same script run inside a GUI Blender that is open on a desktop, through `scripts/blender/live.py` |
| Use it for | The final build, every committed output, anything a script, test or CI runs | Iteration and anything you need to look at: shape, colours, proportions, a bake. The owner can watch it on the monitor |
| Sees the result by | Files in `art/<family>/`, then the game | Viewport screenshots (`live.py shot`) |
| Shared | No: each run is its own process | Yes: one Blender, one agent at a time, by a lock |

The rule that ties them: **the live session never holds work that is not in the script.** Change
the script, run it live to look, change it again; when it looks right, run the headless build and
commit that. Never export from the live session into `art/`: give live runs a scratch `--out`
(`/tmp/<you>/...`).

## Procedure

1. **Layout.** `scripts/blender/kitesurf_blender.py` holds the shared helpers (scene reset,
   materials, join, unwrap, bake, LODs, FBX export, save). Each family has
   `scripts/blender/<family>/build_<family>.py`, which writes into the `--out` directory, and
   `scripts/editor/import_<family>.py`. `scripts/build-assets.sh <family>` finds both by name.
2. **Model in metres with the game's axes**: +X forward (the board's nose), +Y right, +Z up,
   around the origin. `kb.export_fbx` writes centimetres with those axes; the board imports at
   140 x 42 cm with no rotation.
3. **Keep the contracts.** C++ mirrors some shapes: the board's outline, rocker and strap
   spacing (`Tricks/BoardGrabPoints.h`, `RiderRig::StrapHalfSpacingCm`), rider bones and bind
   pose (`RiderRig.h`), kite sockets and span (`KiteGear`), sand shapes (`KiteSurfSpot.cpp`).
   Put the numbers at the top of the script with the name of what they mirror, and assert them
   in the script (`check_contracts` in `build_board.py`) so a bad shape fails in Blender, in
   seconds, not in the test run.
4. **One mesh, one UV set, one texture set.** Build parts with modifiers, `kb.join` them (it
   applies the modifiers), `kb.unwrap`, then bake: `kb.bake(obj, 'BASE_COLOR', path)` and
   `kb.bake(obj, 'AO', path)`, 1024 px, Cycles on the CPU. Procedural shaders (the board's deck
   pattern on object coordinates) become pixels here. `kb.use_baked_material` then leaves one
   material slot, named for the game's material.
5. **LODs in Blender.** `kb.make_lod(obj, ratio, name)` decimates a copy; export each as
   `<name>_LOD<n>.fbx`. The import adds them with `import_lod` and sets the screen sizes.
6. **Write a stats file** (`board_stats.json`: triangles per LOD, bounds). The import script
   compares what Unreal imported with it and raises on a mismatch.
7. **Import** with `blender_import.import_static_mesh` and `import_texture`
   (`scripts/editor/blender_import.py`): Nanite off, LODs, the game's material on every slot.
   Build the material in the family's import script. If the mesh is a physics body (the board is
   the pawn's root), set its collision explicitly so a remodel cannot change the ride
   (`BOARD_COLLISION` in `import_board.py`).
8. **Run the one command and the tests.**
   ```bash
   scripts/build-assets.sh board                 # Blender, then the Unreal import
   scripts/build-assets.sh board --blender-only  # just art/board/
   scripts/build.sh Development && scripts/run-tests.sh -nullrhi
   ```
   `KiteSurf.Assets.NoNaniteOnMobileMeshes` checks Nanite, the triangle ceilings and the LODs;
   `KiteSurf.Rider.GrabSocketsOnBoard` checks the board against the grab points.
9. **Look at it in the game** (`scripts/capture-world-shots.sh --audit <label>`, shots `close`
   and `chase`), then commit the script, `art/<family>/` and the changed `Content/` files together.

## Live mode: taking a turn on the shared Blender

A GUI Blender with the MCP-for-Blender add-on listens on `127.0.0.1:9876` (on the Linux box's
desktop; agents on the Mac use the Mac's Blender on the same port there). `scripts/blender/live.py`
is the client. Every call takes an exclusive `flock` on `/tmp/kitesurf-blender-live.lock`, waits
up to 600 s (`KITESURF_BLENDER_LIVE_TIMEOUT`) and otherwise stops with `Blender busy: ... held
by <who>` (exit code 75): wait and try again, do not remove the lock.

```bash
scripts/blender/live.py ping
# One turn: build, frame, screenshot, holding the lock throughout.
cat > /tmp/me/turn.sh <<'SH'
scripts/blender/live.py run scripts/blender/board/build_board.py -- --out /tmp/me/board-live
scripts/blender/live.py frame SM_KiteBoard      # material preview, overlays off, view on the object
scripts/blender/live.py shot /tmp/me/board.png 1200
SH
scripts/blender/live.py session -- bash /tmp/me/turn.sh
```

In Python: `import live` and `with live.live_session(): live.run_script(...); live.frame(...);
live.screenshot(...)`. `live.py code <file.py>` runs any Blender Python and prints its output.

Rules of a turn:

- **Start by clearing the scene or loading your own `.blend`.** An asset script's
  `kb.clean_scene()` does it (in a GUI it removes the data block by block: a factory reset would
  unload the add-on the session runs through). Never edit the scene another agent left there.
- Hold the lock for the whole sequence (`session`, or `live_session()`), so nobody's build lands
  between your build and your screenshot.
- Keep turns short: a bake blocks the Blender window while it runs.
- Leave nothing behind that matters: scratch output only, and the script already has the change.
- Look node types up by type, not name, and read enum identifiers instead of hardcoding them:
  the GUI Blender may be localised or a different version.

## Pitfalls

- **`bpy.ops.wm.read_factory_settings` in a live session** unloads the add-on and ends the
  session for everyone. Use `kb.clean_scene()`.
- **The first import of an FBX is Nanite** and reports the fallback's triangle count (the board's
  14,096 showed as 790). `blender_import.disable_nanite` runs before anything is counted.
- **`unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)` is `None` in the commandlet**,
  and `EditorStaticMeshLibrary.set_lods` then returns -1. Use `blender_import.mesh_editor()`,
  which makes an instance: `set_lods`, `import_lod` and `set_lod_screen_sizes` work on it.
- **A material that fails to compile saves anyway**, and the game draws the grey default material
  (the board's first import: an ambient occlusion texture set to `TC_MASKS` needs the sampler type
  `SAMPLERTYPE_MASKS`, not linear colour). `build-assets.sh` fails on `Failed to compile Material`
  in the import log; a `-game` log has the same line. Look at the asset in the game before
  believing an import.
- **Subdivision pulls a cage inwards.** After applying it, scale back to the contract size (the
  board's shell is scaled to 140 x 42 cm again) before placing parts on it.
- **Smart UV projection puts a seam where the angle changes**, and a colour edge on that seam
  shows stair-steps up close (the board's rail). Put colour edges away from seams or raise the
  bake size for a hero close-up.
- **`*.blend`, `*.fbx` and `*.png` are Git LFS patterns.** Blender writes a `.blend1` backup;
  `kb.save_blend` deletes it.
- **Bakes are not bit-identical between machines.** Rebuild on the Linux box when the outputs
  are to be committed, and commit only when the script changed.

## Verification

- `scripts/build-assets.sh <family>` ends with `=== <family> done ===` and lists the changed files.
- The import log line shows Unreal's triangle counts equal to Blender's.
- `scripts/run-tests.sh -nullrhi`: `Failed=0`, with the asset tests in the total.
- Before and after images from the harness; say whether you saw the asset in a `-game` run, in
  the live Blender, or only in a headless render.
