"""Shared helpers for KiteSurf's headless Blender asset scripts (Blender 5.x).

Every asset script under scripts/blender/<family>/ imports this module:

    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
    import kitesurf_blender as kb

and is run as  blender -b --factory-startup -P scripts/blender/<family>/<script>.py -- --out art/<family>
(scripts/build-assets.sh does that and then runs the Unreal import).

Conventions:
- Model in metres, around the scene origin, with the game's axes: +X forward (the board's nose), +Y to
  the right, +Z up. export_fbx() writes centimetres with those axes, which is what Unreal reads.
- One UV set, one texture set per asset, baked here (base colour and ambient occlusion).
- LODs are made here with a Decimate modifier and exported as <name>_LOD<n>.fbx; the Unreal import
  script adds them with StaticMeshEditorSubsystem.import_lod.
"""
import argparse
import math
import os
import re
import sys

import bpy


def parse_args(description):
    """Arguments after the '--' on Blender's command line: --out <directory>."""
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument('--out', required=True, help='output directory, e.g. art/board')
    parser.add_argument('--samples', type=int, default=64, help='Cycles samples for the bakes')
    args = parser.parse_args(argv)
    args.out = os.path.abspath(args.out)
    os.makedirs(args.out, exist_ok=True)
    return args


def clean_scene():
    """An empty scene: no objects, meshes, materials or images left from the startup file or the last turn.

    Headless, the file is reset to factory settings. In a live GUI session (scripts/blender/live.py) that
    would unload the add-on the session runs through, so there the data is removed block by block."""
    if bpy.app.background:
        bpy.ops.wm.read_factory_settings(use_empty=True)
    elif bpy.context.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for collection in (bpy.data.meshes, bpy.data.materials, bpy.data.images, bpy.data.curves, bpy.data.lights, bpy.data.cameras):
        for block in list(collection):
            collection.remove(block)


def srgb(hex_colour):
    """'#RRGGBB' as the linear RGB tuple Blender's shader inputs take."""
    h = hex_colour.lstrip('#')
    c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple(((x + 0.055) / 1.055) ** 2.4 if x > 0.04045 else x / 12.92 for x in c)


def principled(material):
    """The material's Principled BSDF, found by type (node names are localised)."""
    return next(n for n in material.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')


def flat_material(name, rgb, roughness=0.45):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    bsdf = principled(material)
    bsdf.inputs['Base Color'].default_value = (*rgb, 1)
    bsdf.inputs['Roughness'].default_value = roughness
    return material


def link_object(name, data):
    obj = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def select_only(obj):
    for other in bpy.context.scene.objects:
        other.select_set(False)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj


def apply_modifiers(obj):
    """Bakes the object's modifiers and its transform into its mesh."""
    select_only(obj)
    for modifier in list(obj.modifiers):
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def join(objects, name):
    """Joins the objects into one mesh object called name, with every modifier applied first."""
    for obj in objects:
        apply_modifiers(obj)
    for other in bpy.context.scene.objects:
        other.select_set(False)
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    joined.data.name = name
    for polygon in joined.data.polygons:
        polygon.use_smooth = True
    return joined


def unwrap(obj, island_margin=0.02, angle_limit_deg=66.0):
    """One UV set from a smart projection, packed into 0..1."""
    select_only(obj)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(angle_limit_deg), island_margin=island_margin)
    bpy.ops.object.mode_set(mode='OBJECT')


def triangle_count(obj):
    obj.data.calc_loop_triangles()
    return len(obj.data.loop_triangles)


def _use_cycles(samples):
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = samples
    scene.cycles.device = 'CPU'   # a 1024 px bake of a small asset takes seconds; the GPU is shared with Unreal runs
    scene.cycles.use_denoising = False


def bake(obj, bake_type, path, size=1024, samples=64, margin_px=8):
    """Bakes obj's materials into a new image saved at path. bake_type is 'BASE_COLOR' or 'AO'.

    Every material on the object gets an image node, made the active one: Cycles bakes into the active
    image node of each material. The nodes are removed again afterwards.
    """
    _use_cycles(samples)
    image = bpy.data.images.new(os.path.splitext(os.path.basename(path))[0], size, size, alpha=False)
    if bake_type == 'AO':
        image.colorspace_settings.name = 'Non-Color'
    added = []
    for slot in obj.material_slots:
        tree = slot.material.node_tree
        node = tree.nodes.new('ShaderNodeTexImage')
        node.image = image
        for other in tree.nodes:
            other.select = False
        node.select = True
        tree.nodes.active = node
        added.append((tree, node))
    select_only(obj)
    if bake_type == 'BASE_COLOR':
        bpy.ops.object.bake(type='DIFFUSE', pass_filter={'COLOR'}, margin=margin_px, use_clear=True)
    elif bake_type == 'AO':
        bpy.ops.object.bake(type='AO', margin=margin_px, use_clear=True)
    else:
        raise ValueError(f'unknown bake type {bake_type}')
    image.filepath_raw = path
    image.file_format = 'PNG'
    image.save()
    for tree, node in added:
        tree.nodes.remove(node)
    print(f'[kitesurf] baked {bake_type} {size} px -> {path}')
    return image


def use_baked_material(obj, name, base_colour_image, roughness=0.4):
    """Replaces every material on obj with one that shows the baked base colour. The FBX then has one
    material slot called name, which the Unreal import script fills with the game's material."""
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    bsdf = principled(material)
    bsdf.inputs['Roughness'].default_value = roughness
    texture = material.node_tree.nodes.new('ShaderNodeTexImage')
    texture.image = base_colour_image
    material.node_tree.links.new(texture.outputs['Color'], bsdf.inputs['Base Color'])
    obj.data.materials.clear()
    obj.data.materials.append(material)
    for polygon in obj.data.polygons:
        polygon.material_index = 0
    return material


def make_lod(obj, ratio, name):
    """A decimated copy of obj (collapse to ratio of its triangles) that keeps its UVs and material."""
    copy = obj.copy()
    copy.data = obj.data.copy()
    copy.name = name
    copy.data.name = name
    bpy.context.scene.collection.objects.link(copy)
    modifier = copy.modifiers.new('Decimate', 'DECIMATE')
    modifier.ratio = ratio
    modifier.use_collapse_triangulate = True
    select_only(copy)
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    for polygon in copy.data.polygons:
        polygon.use_smooth = True
    return copy


def export_fbx(obj, path):
    """Writes obj alone as an FBX in centimetres with Unreal's axes (+X forward, +Z up), triangulated,
    with smoothing from the normals. The object keeps the name it has, which becomes the mesh name.

    The material slots are exported by name but without their image textures: Blender's FBX writer
    records every image's absolute path (Video/Filename) even with path_mode='STRIP', which would put
    the builder's home directory in a committed file. The Unreal import builds its own materials and
    imports the baked PNGs itself, so the FBX does not need them."""
    select_only(obj)
    unlinked = []
    for slot in obj.material_slots:
        material = slot.material
        if material and material.use_nodes:
            for node in material.node_tree.nodes:
                if node.type == 'TEX_IMAGE' and node.image is not None:
                    unlinked.append((node, node.image))
                    node.image = None
    try:
        _export_fbx_selected(path)
    finally:
        for node, image in unlinked:
            node.image = image
    check_no_local_paths(path)
    print(f'[kitesurf] exported {obj.name}: {triangle_count(obj)} triangles -> {path}')


LOCAL_PATH = re.compile(rb'/home/[a-z]|/Users/(?!Shared)[A-Za-z]')


def check_no_local_paths(path):
    """Raises if a written file records a home directory (scripts/check-no-local-paths.sh is the CI
    guard). The FBX writer also stores the open .blend's path (ApplicationNativeFile), so export from
    a scene that has not been saved or opened from a file: build_board.py saves the .blend last."""
    with open(path, 'rb') as handle:
        match = LOCAL_PATH.search(handle.read())
    if match:
        raise RuntimeError(f'{path} records a local path near byte {match.start()}: '
                           'export from an unsaved scene (bpy.data.filepath is written into the FBX)')


def _export_fbx_selected(path):
    bpy.ops.export_scene.fbx(
        filepath=path,
        use_selection=True,
        object_types={'MESH'},
        apply_scale_options='FBX_SCALE_NONE',
        global_scale=1.0,
        apply_unit_scale=True,
        axis_forward='X',
        axis_up='Z',
        bake_space_transform=True,
        mesh_smooth_type='FACE',
        use_mesh_modifiers=True,
        use_triangles=True,
        add_leaf_bones=False,
        bake_anim=False,
        path_mode='STRIP',
    )


def save_blend(path):
    """Saves the scene next to its outputs, with texture paths relative so the file moves with art/."""
    bpy.ops.wm.save_as_mainfile(filepath=path, relative_remap=True, compress=True)
    backup = path + '1'
    if os.path.exists(backup):
        os.remove(backup)
    print(f'[kitesurf] saved {path}')
