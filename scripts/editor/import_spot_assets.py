"""Generates and imports the world's props (island, sandbar, sea life, rocks, coral, boat, spray puff).

    scripts/run-python.sh scripts/editor/make_world_materials.py -AllowCommandletRendering -vulkan -RenderOffScreen   # first: the materials
    scripts/run-python.sh scripts/editor/import_spot_assets.py

The geometry comes from world_props.generate_spot(), written to Saved/Geometry. Each mesh slot is
named after a prop material (MI_Prop<Slot>, made by make_world_materials.py); the spray puff
wears M_WaterSpray. This is separate from import_geometry.py so that changing the scenery does not
re-import the kite, board and riders.

The island, sandbar and boat are seen from hundreds of metres, so they get two engine-made LODs each
(LODS below; KiteSurf.Assets.NoNaniteOnMobileMeshes checks them). blender_import.py has why this
works in a commandlet now. Props rebuilt in Blender bring their own LODs instead (import_board.py).
"""
import os
import sys

import unreal

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import blender_import  # noqa: E402
import world_props  # noqa: E402

print('=== Importing spot scenery ===')

output_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'Geometry')
obj_paths = world_props.generate_spot(output_dir)

# Far props: [(share of LOD 0's triangles, screen size at which the LOD takes over)], LOD 0 first.
LODS = {
    'SM_Island': [(1.0, 1.0), (0.45, 0.30), (0.15, 0.10)],
    'SM_Sandbar': [(1.0, 1.0), (0.45, 0.30), (0.15, 0.10)],
    'SM_Boat': [(1.0, 1.0), (0.45, 0.20), (0.15, 0.06)],
}

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
editor_assets = unreal.EditorAssetLibrary

def material_for(slot_name):
    if slot_name == 'Spray':
        path = '/Game/Materials/M_WaterSpray'
    else:
        path = f'/Game/Materials/MI_Prop{slot_name}'
    material = editor_assets.load_asset(path)
    if not material:
        raise RuntimeError(f'{path} is missing: run make_world_materials.py first')
    return material


imported_slots = set()
for asset_name, obj_path in obj_paths.items():
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', obj_path)
    task.set_editor_property('destination_path', '/Game/Meshes')
    task.set_editor_property('destination_name', asset_name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', True)
    asset_tools.import_asset_tasks([task])
    mesh = editor_assets.load_asset(f'/Game/Meshes/{asset_name}')
    if not mesh:
        raise RuntimeError(f'Import of {obj_path} did not produce /Game/Meshes/{asset_name}')
    for index, slot in enumerate(mesh.get_editor_property('static_materials')):
        slot_name = str(slot.get_editor_property('material_slot_name'))
        mesh.set_material(index, material_for(slot_name))
        imported_slots.add(slot_name)
        print(f'{asset_name}[{index}] {slot_name}')
    # Not Nanite: phones have none and would draw a Nanite mesh as its coarse fallback. The island is the
    # largest at about 8,000 triangles, cheap as a plain mesh. KiteSurf.Assets.NoNaniteOnMobileMeshes checks it.
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)   # rebuilds the mesh's render data
    if asset_name in LODS:
        lod_triangles = blender_import.generate_lods(mesh, LODS[asset_name])
        unreal.log_warning(f'  {asset_name}: LOD triangles {lod_triangles}')
    editor_assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    print(f'  {asset_name}: Nanite {nanite.enabled}, {mesh.get_num_triangles(0)} triangles')

# The OBJ importer leaves a material asset per MTL entry next to the meshes; ours replace them.
for name in imported_slots:
    stray = f'/Game/Meshes/{name}'
    if editor_assets.does_asset_exist(stray):
        editor_assets.delete_asset(stray)

print('=== Finished spot scenery ===')
