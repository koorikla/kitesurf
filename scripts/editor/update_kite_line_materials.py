"""Rebuilds M_KiteLines and its instance M_KiteBridle in place, leaving every other kite material and mesh alone.

create_materials.py deletes and recreates all the kite materials and reassigns the meshes' slots; this is for a
change to the lines only (kite_materials.make_lines / make_bridle):

    scripts/run-python.sh scripts/editor/update_kite_line_materials.py -AllowCommandletRendering -vulkan -RenderOffScreen
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kite_materials  # noqa: E402

mel = unreal.MaterialEditingLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def reuse(name, asset_class, factory):
    """The asset that is there, emptied, so what refers to it (the kite meshes' bridle slot) still does."""
    path = f'{kite_materials.MATERIAL_DIR}/{name}'
    asset = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
    if not asset:
        return asset_tools.create_asset(name, kite_materials.MATERIAL_DIR, asset_class, factory)
    if isinstance(asset, unreal.Material):
        mel.delete_all_material_expressions(asset)
    elif isinstance(asset, unreal.MaterialInstanceConstant):
        mel.clear_all_material_instance_parameters(asset)
    return asset


lines = kite_materials.make_lines(reuse)
kite_materials.make_bridle(reuse, lines)
print('=== Kite line materials updated ===')
