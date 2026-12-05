"""Creates the materials for the kites, bar and lines and assigns them to the mesh slots.
The kite gear's materials are in kite_materials.py; the riders' are made by import_rider_parts.py; the
board's textured M_KiteBoard is made by import_board.py with the board itself.

Run after import_geometry.py:  scripts/run-python.sh scripts/editor/create_materials.py
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kite_materials  # noqa: E402

print('=== Creating project materials ===')

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
MATERIAL_DIR = '/Game/Materials'


def recreate(name, asset_class, factory):
    path = f'{MATERIAL_DIR}/{name}'
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return asset_tools.create_asset(name, MATERIAL_DIR, asset_class, factory)


materials = {
    **kite_materials.create(recreate),   # kites, bar, chicken loop and lines
}

# Meshes whose slots are named after the materials above.
for mesh_name in kite_materials.MESHES:
    mesh = unreal.EditorAssetLibrary.load_asset(f'/Game/Meshes/{mesh_name}')
    if not mesh:
        raise RuntimeError(f'{mesh_name} is missing: run import_geometry.py first')
    slots = mesh.get_editor_property('static_materials')
    for index, slot in enumerate(slots):
        slot_name = str(slot.get_editor_property('material_slot_name'))
        key = slot_name
        if key not in materials:
            raise RuntimeError(f'{mesh_name} slot {index} is named {slot_name!r}, which has no material')
        mesh.set_material(index, materials[key])
        print(f'{mesh_name}[{index}] {slot_name} -> {key}')
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)

# The OBJ importer leaves a material asset per MTL entry next to the meshes; ours replace them.
for name in list(materials.keys()):
    stray = f'/Game/Meshes/{name}'
    if unreal.EditorAssetLibrary.does_asset_exist(stray):
        unreal.EditorAssetLibrary.delete_asset(stray)
        print(f'Removed imported material {stray}')

print('=== Materials setup finished ===')
