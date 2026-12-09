"""Shared import steps for assets built in Blender (scripts/blender/, art/<family>/). A module, not a
script: the import script of each family (import_board.py) calls it.

It also holds the fix for LODs in the commandlet. unreal.get_editor_subsystem(StaticMeshEditorSubsystem)
is None under run-python.sh (the engine now logs why: the module loads after the editor subsystems
were created, typical under -run=pythonscript), and the older
EditorStaticMeshLibrary forwards to it and returns -1: that is why set_lods "failed" in #132. An
instance made here, unreal.StaticMeshEditorSubsystem(), works: its functions use no subsystem state.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import import_paths  # noqa: E402

editor_assets = unreal.EditorAssetLibrary
log = unreal.log_warning   # print and unreal.log do not reach the commandlet's log

_mesh_editor = None


def mesh_editor():
    """The static mesh editing functions (set_lods, import_lod, set_lod_screen_sizes), commandlet or editor."""
    global _mesh_editor
    if _mesh_editor is None:
        _mesh_editor = unreal.StaticMeshEditorSubsystem()
    return _mesh_editor


def _import(filename, destination_path, destination_name):
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', filename)
    task.set_editor_property('destination_path', destination_path)
    task.set_editor_property('destination_name', destination_name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(path) for path in task.get_editor_property('imported_object_paths')]


def import_texture(filename, name, linear=False, destination='/Game/Textures'):
    """Imports a PNG as a texture. linear is for masks such as ambient occlusion: no sRGB curve."""
    if not os.path.exists(filename):
        raise RuntimeError(f'{filename} is missing: run the Blender script first (scripts/build-assets.sh)')
    _import(filename, destination, name)
    texture = editor_assets.load_asset(f'{destination}/{name}')
    if not texture:
        raise RuntimeError(f'Import of {filename} did not produce {destination}/{name}')
    if linear:
        texture.set_editor_property('srgb', False)
        texture.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_MASKS)
    import_paths.scrub_and_save(texture)
    log(f'Imported {destination}/{name}')
    return texture


def disable_nanite(mesh):
    """Phones have no Nanite and would draw the coarse fallback. KiteSurf.Assets.NoNaniteOnMobileMeshes checks it."""
    settings = mesh.get_editor_property('nanite_settings')
    settings.enabled = False
    mesh.set_editor_property('nanite_settings', settings)   # rebuilds the mesh's render data


def import_static_mesh(lod_files, mesh_path, lod_screen_sizes, material):
    """Imports lod_files[0] as the mesh at mesh_path and the rest as its LODs 1.., with Nanite off, the
    LOD screen sizes set and every slot wearing material. Returns the mesh, not yet saved."""
    for filename in lod_files:
        if not os.path.exists(filename):
            raise RuntimeError(f'{filename} is missing: run the Blender script first (scripts/build-assets.sh)')
    destination, name = mesh_path.rsplit('/', 1)
    imported = _import(lod_files[0], destination, name)
    mesh = editor_assets.load_asset(mesh_path)
    if not mesh:
        raise RuntimeError(f'Import of {lod_files[0]} did not produce {mesh_path}')
    # The FBX carries the Blender material and its texture; the game's own replace them.
    for path in imported:
        package = path.split('.')[0]
        if package != mesh_path and editor_assets.does_asset_exist(package):
            editor_assets.delete_asset(package)
    disable_nanite(mesh)
    editor = mesh_editor()
    editor.remove_lods(mesh)
    for index, filename in enumerate(lod_files[1:], start=1):
        result = editor.import_lod(mesh, index, filename)
        if result != index:
            raise RuntimeError(f'import_lod of {filename} as LOD {index} returned {result}')
    if len(lod_files) > 1:
        if not editor.set_lod_screen_sizes(mesh, lod_screen_sizes[:len(lod_files)]):
            raise RuntimeError(f'set_lod_screen_sizes failed on {mesh_path}')
    for index in range(len(mesh.get_editor_property('static_materials'))):
        mesh.set_material(index, material)
    import_paths.scrub(mesh)   # import_lod records the LOD files relative to the engine binaries
    return mesh


def generate_lods(mesh, steps):
    """Engine-made LODs for a mesh with no Blender source yet. steps is [(share of triangles, screen size)]
    for LOD 0 onwards, LOD 0 being (1.0, 1.0). Returns the triangle count of each LOD."""
    options = unreal.StaticMeshReductionOptions()
    options.auto_compute_lod_screen_size = False
    options.reduction_settings = [unreal.StaticMeshReductionSettings(share, screen_size) for share, screen_size in steps]
    count = mesh_editor().set_lods(mesh, options)
    if count != len(steps):
        raise RuntimeError(f'set_lods on {mesh.get_name()} made {count} LODs, expected {len(steps)}')
    return [mesh.get_num_triangles(index) for index in range(count)]
