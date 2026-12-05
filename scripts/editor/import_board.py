"""Imports the board built by scripts/blender/board/build_board.py: SM_KiteBoard with its LODs, its two
textures and its material. The pilot of the Blender asset pipeline (.agents/skills/kitesurf-blender-assets).

    scripts/build-assets.sh board          # Blender, then this script
    scripts/run-python.sh scripts/editor/import_board.py -AllowCommandletRendering -vulkan -RenderOffScreen

Reads art/board/: SM_KiteBoard.fbx (LOD 0), SM_KiteBoard_LOD<n>.fbx, T_KiteBoard_BaseColor.png and
T_KiteBoard_AO.png. The material needs a renderer to compile, hence the rendering arguments.

The collision is not taken from the new mesh. The pawn's root sweeps with SM_KiteBoard's collision, so
a remodel must not change it: BOARD_COLLISION is the hull the previous board had (a 32-point hull of the
140 x 42 cm outline, 1.35 cm under to 5.35 cm over the middle), written back exactly.
"""
import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blender_import  # noqa: E402

ART_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), 'art', 'board')
MESH_PATH = '/Game/Meshes/SM_KiteBoard'
MATERIAL_DIR = '/Game/Materials'

# Screen sizes (the share of the screen's height the board's bounds cover) at which each LOD takes over:
# LOD 0 for the close-up and the gear screen, LOD 1 in the chase camera, LOD 2 for copies far away.
LOD_SCREEN_SIZES = [1.0, 0.18, 0.05]

# The collision hull of the board before the Blender remodel, as the engine exports it (cm).
BOARD_COLLISION = (
    '(VertexData=((X=70.100000,Y=-15.791421,Z=2.708579),(X=70.100000,Y=15.791421,Z=2.708579),(X=70.100000,Y=15.791421,Z=5.291421),'
    '(X=70.100000,Y=-15.791421,Z=5.291421),(X=-70.100000,Y=15.791421,Z=2.708579),(X=-70.100000,Y=-15.791421,Z=2.708579),'
    '(X=-70.100000,Y=-15.791421,Z=5.291421),(X=-70.100000,Y=15.791421,Z=5.291421),(X=-64.791421,Y=21.100000,Z=1.291421),'
    '(X=64.791421,Y=21.100000,Z=1.291421),(X=64.791421,Y=21.100000,Z=-1.291421),(X=-64.791421,Y=21.100000,Z=-1.291421),'
    '(X=-64.791421,Y=-21.100000,Z=-1.291421),(X=64.791421,Y=-21.100000,Z=-1.291421),(X=64.791421,Y=-21.100000,Z=1.291421),'
    '(X=-64.791421,Y=-21.100000,Z=1.291421),(X=-70.041421,Y=15.850000,Z=5.350000),(X=-70.041421,Y=-15.850000,Z=5.350000),'
    '(X=-68.850000,Y=-17.041421,Z=5.350000),(X=68.850000,Y=-17.041421,Z=5.350000),(X=70.041421,Y=-15.850000,Z=5.350000),'
    '(X=70.041421,Y=15.850000,Z=5.350000),(X=68.850000,Y=17.041421,Z=5.350000),(X=-68.850000,Y=17.041421,Z=5.350000),'
    '(X=-66.041421,Y=-19.850000,Z=-1.350000),(X=-66.041421,Y=19.850000,Z=-1.350000),(X=-64.850000,Y=21.041421,Z=-1.350000),'
    '(X=64.850000,Y=21.041421,Z=-1.350000),(X=66.041421,Y=19.850000,Z=-1.350000),(X=66.041421,Y=-19.850000,Z=-1.350000),'
    '(X=64.850000,Y=-21.041421,Z=-1.350000),(X=-64.850000,Y=-21.041421,Z=-1.350000)),'
    'IndexData=(15,18,12,25,26,30,7,16,4,23,8,25,28,30,27,26,27,30,29,28,0,21,28,22,29,30,28,14,15,12,25,8,26,16,25,4,10,9,27,19,22,18,'
    '11,26,8,11,27,26,22,28,27,14,18,15,24,17,5,25,5,4,24,5,25,24,25,30,13,14,12,14,30,29,19,18,14,19,14,29,13,30,14,13,12,30,23,22,8,'
    '9,22,27,17,18,22,17,12,18,6,5,17,6,4,5,20,22,19,20,19,29,21,22,20,1,3,0,20,0,3,20,29,0,21,1,28,1,0,28,2,3,1,2,20,3,21,2,1,21,20,2,'
    '9,8,22,9,11,8,10,11,9,10,27,11,24,12,17,31,24,30,31,12,24,31,30,12,23,17,22,16,23,25,16,17,23,16,6,17,7,6,16,7,4,6),'
    'ElemBox=(Min=(X=-70.100000,Y=-21.100000,Z=-1.350000),Max=(X=70.100000,Y=21.100000,Z=5.350000),IsValid=True),'
    'Transform=(Rotation=(X=0.000000,Y=0.000000,Z=0.000000,W=1.000000),Translation=(X=0.000000,Y=0.000000,Z=0.000000),'
    'Scale3D=(X=1.000000,Y=1.000000,Z=1.000000)),RestOffset=0.000000,bIsGenerated=True,Name="",bContributeToMass=True,'
    'CollisionEnabled=QueryAndPhysics)'
)

log = unreal.log_warning   # print and unreal.log do not reach the commandlet's log
editor_assets = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary


def make_material(base_colour, ambient_occlusion):
    """M_KiteBoard: the baked base colour, darkened by the baked ambient occlusion, a satin finish."""
    path = f'{MATERIAL_DIR}/M_KiteBoard'
    if editor_assets.does_asset_exist(path):
        editor_assets.delete_asset(path)   # rebuilt, not cleared: clearing a graph in place crashes the commandlet
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset('M_KiteBoard', MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    colour = mel.create_material_expression(material, unreal.MaterialExpressionTextureSample, -700, -100)
    colour.set_editor_property('texture', base_colour)
    occlusion = mel.create_material_expression(material, unreal.MaterialExpressionTextureSample, -700, 200)
    occlusion.set_editor_property('texture', ambient_occlusion)
    occlusion.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    # Without Lumen the phone has no contact shadows on something this small, so most of the occlusion goes
    # into the colour: lerp(1, AO, 0.7).
    strength = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -700, 420)
    strength.set_editor_property('r', 0.7)
    one = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -700, 480)
    one.set_editor_property('r', 1.0)
    shade = mel.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -450, 300)
    mel.connect_material_expressions(one, '', shade, 'A')
    mel.connect_material_expressions(occlusion, 'R', shade, 'B')
    mel.connect_material_expressions(strength, '', shade, 'Alpha')
    shaded = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -250, 0)
    mel.connect_material_expressions(colour, 'RGB', shaded, 'A')
    mel.connect_material_expressions(shade, '', shaded, 'B')
    mel.connect_material_property(shaded, '', unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(occlusion, 'R', unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    roughness = mel.create_material_expression(material, unreal.MaterialExpressionConstant, -250, 250)
    roughness.set_editor_property('r', 0.4)
    mel.connect_material_property(roughness, '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.recompile_material(material)
    editor_assets.save_loaded_asset(material, only_if_is_dirty=False)
    log(f'Created {path}')
    return material


def set_collision(mesh):
    body = mesh.get_editor_property('body_setup')
    hull = unreal.KConvexElem()
    hull.import_text(BOARD_COLLISION)
    geometry = unreal.KAggregateGeom()
    geometry.set_editor_property('convex_elems', [hull])
    body.set_editor_property('agg_geom', geometry)
    body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
    mesh.set_editor_property('body_setup', body)


def main():
    with open(os.path.join(ART_DIR, 'board_stats.json')) as handle:
        stats = json.load(handle)
    lod_files = [os.path.join(ART_DIR, 'SM_KiteBoard.fbx')] + \
        [os.path.join(ART_DIR, f'SM_KiteBoard_LOD{index}.fbx') for index in range(1, len(stats['triangles']))]

    base_colour = blender_import.import_texture(os.path.join(ART_DIR, 'T_KiteBoard_BaseColor.png'), 'T_KiteBoard_BaseColor')
    occlusion = blender_import.import_texture(os.path.join(ART_DIR, 'T_KiteBoard_AO.png'), 'T_KiteBoard_AO', linear=True)
    material = make_material(base_colour, occlusion)

    mesh = blender_import.import_static_mesh(lod_files, MESH_PATH, LOD_SCREEN_SIZES, material)
    set_collision(mesh)
    editor_assets.save_loaded_asset(mesh, only_if_is_dirty=False)

    triangles = [mesh.get_num_triangles(index) for index in range(mesh.get_num_lods())]
    bounds = mesh.get_bounding_box()
    log(f'SM_KiteBoard: LOD triangles {triangles} (Blender {stats["triangles"]}), bounds {bounds.min} .. {bounds.max}')
    if triangles != stats['triangles']:
        raise RuntimeError(f'SM_KiteBoard imported with {triangles} triangles, Blender exported {stats["triangles"]}')
    if abs(bounds.max.x - 70.0) > 0.5 or abs(bounds.min.x + 70.0) > 0.5 or abs(bounds.max.y - 21.0) > 0.5:
        raise RuntimeError(f'SM_KiteBoard is not 140 x 42 cm along X and Y after the import: {bounds.min} .. {bounds.max}')
    log('=== Board import finished ===')


main()
