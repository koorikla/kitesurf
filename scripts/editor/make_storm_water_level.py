import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import world_look  # noqa: E402

# Run with a renderer, or the ocean is saved without a mesh and is invisible in game:
#   scripts/run-python.sh scripts/editor/make_open_water_level.py -AllowCommandletRendering -vulkan -RenderOffScreen
# The Water plugin skips building water body render data when FApp::CanEverRender() is
# false (UWaterBodyComponent::UpdateWaterBodyRenderData), which is the case for a plain
# pythonscript commandlet. The script checks for this before saving.

print("=== Creating Open-Water Level L_StormWater ===")

map_path = '/Game/Maps/L_StormWater'

# The look of this spot: sun, sky, clouds, fog, grade and ocean colour (scripts/editor/world_look.py).
SPOT_LOOK = 'storm'

# The ocean is 100 km square, so a session cannot reach its edge (about an hour in a straight
# line at 27 kn from the centre).
ZONE_EXTENT_CM = 10000000.0
# A zone that large cannot be one static quadtree (capped at 256 tiles per side by
# r.Water.WaterMesh.MaxDimensionInTiles), so the wave-displaced mesh is built in a window that
# follows the camera: 256 tiles of 24 m, 6.1 km across. Outside it the ocean's own flat static
# mesh carries the water to the horizon.
WATER_TILE_SIZE_CM = 2400.0
LOCAL_TESSELLATION_EXTENT_CM = 256 * WATER_TILE_SIZE_CM
# An ocean body cuts a hole for its "island": the bounding box of its spline plus its own
# origin (WaterBodyOceanComponent.cpp, GenerateWaterBodyMesh). The default island is a
# 200 m square around the actor, so park the actor near the zone corner, 70 km from spawn.
OCEAN_ISLAND_OFFSET_CM = -(ZONE_EXTENT_CM / 2.0 - 50000.0)

# 1. Create or load the level
level_editor_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

if unreal.EditorAssetLibrary.does_asset_exist(map_path):
    print(f"Level exists, loading {map_path}...")
    level_editor_subsystem.load_level(map_path)
else:
    print(f"Creating new level at {map_path}...")
    level_editor_subsystem.new_level(map_path)

# Clear any existing actors if we loaded an existing level to ensure clean state
existing_actors = unreal.EditorLevelLibrary.get_all_level_actors()
for actor in existing_actors:
    if actor.get_class().get_name() not in ['WorldSettings']:
        unreal.EditorLevelLibrary.destroy_actor(actor)

# 2. Light, sky, fog, clouds and colour grade: the spot's look (world_look.PRESETS['storm']).
world_look.spawn_environment(SPOT_LOOK)

# 7. Spawn the WaterZone first so the ocean fills it when it is created
water_zone = unreal.EditorLevelLibrary.spawn_actor_from_class(
    unreal.WaterZone,
    unreal.Vector(0, 0, 0)
)
if not water_zone:
    raise RuntimeError("Failed to spawn WaterZone")
water_zone.set_actor_label('WaterZone')
water_zone.set_editor_property('zone_extent', unreal.Vector2D(ZONE_EXTENT_CM, ZONE_EXTENT_CM))
water_zone.set_editor_property('enable_local_only_tessellation', True)
water_zone.set_editor_property(
    'local_tessellation_extent',
    unreal.Vector(LOCAL_TESSELLATION_EXTENT_CM, LOCAL_TESSELLATION_EXTENT_CM, 10000.0)
)
for c in water_zone.get_components_by_class(unreal.WaterMeshComponent):
    far_mat = unreal.EditorAssetLibrary.load_asset('/Water/Materials/WaterSurface/Water_FarMesh')
    if far_mat:
        c.set_editor_property('far_distance_material', far_mat)
        c.set_editor_property('far_distance_mesh_extent', ZONE_EXTENT_CM)
        print("Configured WaterMeshComponent far distance mesh")
    c.set_editor_property('tile_size', WATER_TILE_SIZE_CM)
    break
print(f"Spawned WaterZone with extent {ZONE_EXTENT_CM} cm")

# Spawn WaterBodyOcean at world Z=0, with its island hole near the zone corner
ocean = unreal.EditorLevelLibrary.spawn_actor_from_class(
    unreal.WaterBodyOcean,
    unreal.Vector(OCEAN_ISLAND_OFFSET_CM, OCEAN_ISLAND_OFFSET_CM, 0)
)
if not ocean:
    raise RuntimeError("Failed to spawn WaterBodyOcean")
ocean.set_actor_label('WaterBodyOcean')
print("Spawned WaterBodyOcean at Z=0")

# Configure Gerstner Waves on ocean
print("Setting up Gerstner Water Waves...")
waves = unreal.new_object(unreal.GerstnerWaterWaves, ocean)
gen = unreal.new_object(unreal.GerstnerWaterWaveGeneratorSimple, waves)

# Wind chop for ~18 kn: crest-to-trough up to about a metre. Each wave shifts the surface
# sideways by steepness / wavenumber regardless of its amplitude (FGerstnerWave::Recompute),
# so the surface folds over itself into foam-white lumps once the steepness values sum past
# 1. Keep num_waves * steepness well below that.
gen.set_editor_property('num_waves', 12)
gen.set_editor_property('min_wavelength', 1200.0)
gen.set_editor_property('max_wavelength', 5000.0)
gen.set_editor_property('min_amplitude', 20.0)
gen.set_editor_property('max_amplitude', 150.0)
gen.set_editor_property('wind_angle_deg', 0.0)
gen.set_editor_property('direction_angular_spread_deg', 40.0)
gen.set_editor_property('small_wave_steepness', 0.05)
gen.set_editor_property('large_wave_steepness', 0.02)

# Assign the generator last: UGerstnerWaterWaves caches the generated wave list and only
# recomputes it when one of its own properties is set, not when the generator is edited.
waves.set_editor_property('gerstner_wave_generator', gen)

ocean.set_editor_property('water_waves', waves)
print("Configured Gerstner waves on ocean")

# The ocean sizes itself to the zone and builds its mesh when it is spawned
# (UWaterBodyOceanComponent::OnPostActorCreated), which is why the zone is spawned first.
ocean_comp = ocean.get_water_body_component()
ocean_extents = ocean_comp.get_editor_property('ocean_extents')
if abs(ocean_extents.x - ZONE_EXTENT_CM) > 1.0 or abs(ocean_extents.y - ZONE_EXTENT_CM) > 1.0:
    raise RuntimeError(f"Ocean did not fill the water zone: extents {ocean_extents}")

# The fallback mesh for everything outside the tessellated window.
ocean_comp.set_water_body_static_mesh_enabled(True)

# The spot's stylised ocean materials (the waves are the generator's, untouched).
world_look.style_ocean(ocean, water_zone, SPOT_LOOK)

# Refuse to save an ocean with no mesh (see the note at the top of this file).
info_meshes = ocean.get_components_by_class(unreal.WaterBodyInfoMeshComponent)
if not info_meshes or any(c.get_editor_property('static_mesh') is None for c in info_meshes):
    raise RuntimeError(
        "Ocean render data was not built. Re-run with: "
        "-AllowCommandletRendering -vulkan -RenderOffScreen"
    )
print(f"Ocean fills the {ZONE_EXTENT_CM} cm zone; island parked at ({OCEAN_ISLAND_OFFSET_CM}, {OCEAN_ISLAND_OFFSET_CM})")

# 8. Spawn PlayerStart at roughly (0, 0, 50)
player_start = unreal.EditorLevelLibrary.spawn_actor_from_class(
    unreal.PlayerStart,
    unreal.Vector(0, 0, 50)
)
if player_start:
    player_start.set_actor_label('PlayerStart')
    print("Spawned PlayerStart at (0, 0, 50)")


# 9. Save current level
saved = unreal.EditorLevelLibrary.save_current_level()
print(f"save_current_level returned: {saved}")

# Also save all dirty packages via EditorAssetLibrary to be 100% sure
unreal.EditorAssetLibrary.save_loaded_asset(unreal.EditorAssetLibrary.load_asset(map_path), only_if_is_dirty=False)

all_actors = unreal.EditorLevelLibrary.get_all_level_actors()
print(f"Total level actors: {len(all_actors)}")
for a in all_actors:
    print(f" - {a.get_name()} ({a.get_class().get_name()}) at {a.get_actor_location()}")

print("=== Open-Water Level L_StormWater Created Successfully ===")
