"""Generates and imports the kite, control bar and chicken loop meshes, the kite canopy textures
and the kite gear palette. The riders are imported by import_rider_parts.py; the board is built in
Blender and imported by import_board.py (scripts/build-assets.sh board).

    scripts/run-python.sh scripts/editor/import_geometry.py
    scripts/run-python.sh scripts/editor/create_materials.py     # then assign materials

The geometry comes from generate_mesh_objs.py and kite_meshes.py, the textures from kite_textures.py
(pure Python); all are written to Saved/Geometry and imported from there. The kites get sockets where
the lines attach (kite_meshes.mesh_sockets()), which UKiteComponent draws the lines to.
"""
import os
import sys

import unreal

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import generate_mesh_objs  # noqa: E402
import kite_meshes  # noqa: E402
import kite_textures  # noqa: E402

print('=== Importing meshes and the kite canopy texture ===')

output_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'Geometry')
obj_paths = generate_mesh_objs.generate_all(output_dir)

# One canopy texture per kite model: {texture asset: (file, colour scheme)}.
canopy_textures = {
    'T_KiteCanopy': (os.path.join(output_dir, 'kite_canopy.png'), 'loop'),
    'T_KiteCanopyBoost': (os.path.join(output_dir, 'kite_canopy_boost.png'), 'boost'),
    'T_KiteCanopyWave': (os.path.join(output_dir, 'kite_canopy_wave.png'), 'wave'),
    'T_KiteCanopyFreestyle': (os.path.join(output_dir, 'kite_canopy_freestyle.png'), 'freestyle'),
}
for texture_path, scheme in canopy_textures.values():
    kite_textures.write_canopy(texture_path, scheme)
palette_path = os.path.join(output_dir, 'kite_gear_palette.png')
kite_textures.write_palette(palette_path)

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def import_file(filename, destination_path, destination_name):
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', filename)
    task.set_editor_property('destination_path', destination_path)
    task.set_editor_property('destination_name', destination_name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', True)
    asset_tools.import_asset_tasks([task])
    asset = unreal.EditorAssetLibrary.load_asset(f'{destination_path}/{destination_name}')
    if not asset:
        raise RuntimeError(f'Import of {filename} did not produce {destination_path}/{destination_name}')
    unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False)
    print(f'Imported {destination_name}: {asset}')
    return asset


for asset_name, obj_path in obj_paths.items():
    mesh = import_file(obj_path, '/Game/Meshes', asset_name)
    slots = [str(m.get_editor_property('material_slot_name')) for m in mesh.get_editor_property('static_materials')]
    print(f'  {asset_name} material slots: {slots}')

for texture_name, (texture_path, _) in canopy_textures.items():
    import_file(texture_path, '/Game/Textures', texture_name)

# The palette is flat swatches: no mips and no filtering, so a swatch never bleeds into its neighbours.
palette = import_file(palette_path, '/Game/Textures', 'T_KiteGearPalette')
palette.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
palette.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
palette.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_PIXELS2D)
unreal.EditorAssetLibrary.save_loaded_asset(palette, only_if_is_dirty=False)

# The kites, bar and chicken loop draw as plain meshes: a few thousand triangles each, on phones
# without Nanite, where a Nanite mesh would draw its coarse fallback instead (the kite's 4,000 triangles as
# 750). KiteSurf.Assets.NoNaniteOnMobileMeshes checks every mesh under /Game.
for asset_name in obj_paths:
    mesh = unreal.EditorAssetLibrary.load_asset(f'/Game/Meshes/{asset_name}')
    settings = mesh.get_editor_property('nanite_settings')
    settings.enabled = False
    mesh.set_editor_property('nanite_settings', settings)   # rebuilds the mesh's render data
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
    unreal.log(f'  {asset_name}: Nanite {settings.enabled}, {mesh.get_num_triangles(0)} triangles')

# Line attachment sockets on the kites: the front lines' bridle pigtails and the steering lines' wingtip pigtails.
for asset_name, sockets in kite_meshes.mesh_sockets().items():
    mesh = unreal.EditorAssetLibrary.load_asset(f'/Game/Meshes/{asset_name}')
    for socket_name, location in sockets.items():
        existing = mesh.find_socket(socket_name)
        if existing:
            mesh.remove_socket(existing)
        socket = unreal.StaticMeshSocket(mesh)
        socket.set_editor_property('socket_name', socket_name)
        socket.set_editor_property('relative_location', unreal.Vector(*location))
        mesh.add_socket(socket)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
    bounds = mesh.get_bounding_box()
    unreal.log(f'  {asset_name} sockets: {sorted(sockets)}; bounds {bounds.min} .. {bounds.max}; triangles {mesh.get_num_triangles(0)}')

print('=== Finished imports ===')
