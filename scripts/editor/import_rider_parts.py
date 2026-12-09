"""Generates and imports the riders: the palette texture, the rider materials, each outfit's
skinned mesh the ride poses every frame, and the one-piece meshes the gear screen's preview shows.

    scripts/run-python.sh scripts/editor/import_rider_parts.py

The geometry and the palette come from rider_meshes.py, written to Saved/Geometry. One run
rebuilds every rider asset:
  /Game/Textures/T_RiderPalette     one row of colour swatches, roughness in alpha
  /Game/Materials/M_RiderSkin       pre-integrated skin
  /Game/Materials/M_RiderCloth      fabric, neoprene, rubber, plastic
  /Game/Materials/M_RiderGloss      metal: buckles, the hook, lenses, robot plating
  /Game/Materials/M_RiderGlow       emissive: the robot's visor and lights
  /Game/Characters/Riders/SK_Rider<Outfit>/SkeletalMeshes/SK_Rider<Outfit>  the skinned rider (from
                                    glTF), with SK_Rider<Outfit>_Skeleton beside it
  /Game/Meshes/SM_Rider<Outfit>     the one-piece preview rider
The game poses the skinned rider's bones every frame (RiderRig::PartTransforms,
AKiteRiderPawn::UpdateRiderPose).
"""
import os
import sys

import unreal

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import import_paths  # noqa: E402
import rider_meshes  # noqa: E402

unreal.log('=== Importing riders ===')

editor_assets = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
MATERIAL_DIR = '/Game/Materials'
MESH_DIR = '/Game/Meshes'

output_dir = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), 'Geometry')
gltf_paths, obj_paths, palette_png, triangle_counts = rider_meshes.generate_riders(output_dir)


def import_file(filename, destination_path, destination_name):
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', filename)
    task.set_editor_property('destination_path', destination_path)
    task.set_editor_property('destination_name', destination_name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('automated', True)
    task.set_editor_property('save', True)
    asset_tools.import_asset_tasks([task])


def import_asset(filename, destination_path, destination_name):
    import_file(filename, destination_path, destination_name)
    asset = editor_assets.load_asset(f'{destination_path}/{destination_name}')
    if not asset:
        raise RuntimeError(f'Import of {filename} did not produce {destination_path}/{destination_name}')
    import_paths.scrub(asset)   # saved by the caller
    return asset


def delete_if_present(path):
    if editor_assets.does_asset_exist(path):
        if not editor_assets.delete_asset(path):
            raise RuntimeError(f'Could not remove {path}')
        unreal.log_warning(f'Removed {path}')


# --- The palette: tiny, uncompressed, no mipmaps and point-sampled, so every swatch stays exact.
palette = import_asset(palette_png, '/Game/Textures', 'T_RiderPalette')
palette.set_editor_property('srgb', True)
palette.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_EDITOR_ICON)
palette.set_editor_property('mip_gen_settings', unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
palette.set_editor_property('filter', unreal.TextureFilter.TF_NEAREST)
palette.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_PIXELS2D)
palette.set_editor_property('never_stream', True)
editor_assets.save_loaded_asset(palette, only_if_is_dirty=False)
unreal.log('Imported T_RiderPalette')


# --- Materials: one per kind of surface, all reading the palette. Opaque and cheap: no
# translucency, one texture sample, a handful of instructions.
def material_asset(name):
    path = f'{MATERIAL_DIR}/{name}'
    if editor_assets.does_asset_exist(path):
        editor_assets.delete_asset(path)
    return asset_tools.create_asset(name, MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())


def constant(material, value, x, y):
    node = mel.create_material_expression(material, unreal.MaterialExpressionConstant, x, y)
    node.set_editor_property('r', value)
    return node


def palette_sample(material):
    sample = mel.create_material_expression(material, unreal.MaterialExpressionTextureSample, -900, 0)
    sample.set_editor_property('texture', palette)
    sample.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    return sample


def rim_light(material, sample, strength):
    """A soft glow round the silhouette in the surface's own colour: one Fresnel, and it keeps the
    rider readable against the sea the way a cartoon's rim light does."""
    fresnel = mel.create_material_expression(material, unreal.MaterialExpressionFresnel, -900, 500)
    fresnel.set_editor_property('exponent', 3.0)
    fresnel.set_editor_property('base_reflect_fraction', 0.0)
    tint = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -650, 500)
    mel.connect_material_expressions(fresnel, '', tint, 'A')
    mel.connect_material_expressions(sample, 'RGB', tint, 'B')
    rim = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -400, 500)
    mel.connect_material_expressions(tint, '', rim, 'A')
    rim.set_editor_property('const_b', strength)
    mel.connect_material_property(rim, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def finish(material, name):
    material.set_editor_property('used_with_nanite', True)
    material.set_editor_property('used_with_skeletal_mesh', True)
    material.set_editor_property('used_with_static_lighting', False)
    mel.recompile_material(material)
    editor_assets.save_loaded_asset(material, only_if_is_dirty=False)
    unreal.log(f'Created {name}')
    return material


def make_skin():
    """Pre-integrated skin: a warm, soft falloff into the shadow side for the price of a lookup."""
    material = material_asset('M_RiderSkin')
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_PREINTEGRATED_SKIN)
    sample = palette_sample(material)
    mel.connect_material_property(sample, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sample, 'A', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(constant(material, 0.35, -400, 200), '', unreal.MaterialProperty.MP_SPECULAR)
    scatter = mel.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -400, 300)
    scatter.set_editor_property('constant', unreal.LinearColor(0.85, 0.22, 0.12, 1.0))
    mel.connect_material_property(scatter, '', unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    mel.connect_material_property(constant(material, 0.7, -400, 400), '', unreal.MaterialProperty.MP_OPACITY)
    rim_light(material, sample, 0.25)
    return finish(material, 'M_RiderSkin')


def make_cloth():
    """Fabric, neoprene and plastic: the palette's alpha sets how rough each is, and a soft
    Fresnel sheen brightens the edges like fibres catching the light."""
    material = material_asset('M_RiderCloth')
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    sample = palette_sample(material)
    fresnel = mel.create_material_expression(material, unreal.MaterialExpressionFresnel, -900, 300)
    fresnel.set_editor_property('exponent', 4.0)
    fresnel.set_editor_property('base_reflect_fraction', 0.0)
    sheen = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -650, 300)
    mel.connect_material_expressions(fresnel, '', sheen, 'A')
    sheen.set_editor_property('const_b', 0.3)
    lift = mel.create_material_expression(material, unreal.MaterialExpressionAdd, -500, 300)
    mel.connect_material_expressions(sheen, '', lift, 'A')
    lift.set_editor_property('const_b', 1.0)
    base = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 0)
    mel.connect_material_expressions(sample, 'RGB', base, 'A')
    mel.connect_material_expressions(lift, '', base, 'B')
    mel.connect_material_property(base, '', unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sample, 'A', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(constant(material, 0.5, -300, 200), '', unreal.MaterialProperty.MP_SPECULAR)
    rim_light(material, sample, 0.3)
    return finish(material, 'M_RiderCloth')


def make_gloss():
    """Metal: chrome hook, gold buckle, mirrored lenses, robot plating."""
    material = material_asset('M_RiderGloss')
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    sample = palette_sample(material)
    mel.connect_material_property(sample, 'RGB', unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(sample, 'A', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(constant(material, 1.0, -300, 200), '', unreal.MaterialProperty.MP_METALLIC)
    return finish(material, 'M_RiderGloss')


def make_glow():
    """The robot's lights: the swatch colour, glowing."""
    material = material_asset('M_RiderGlow')
    material.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    sample = palette_sample(material)
    dim = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 0)
    mel.connect_material_expressions(sample, 'RGB', dim, 'A')
    dim.set_editor_property('const_b', 0.2)
    mel.connect_material_property(dim, '', unreal.MaterialProperty.MP_BASE_COLOR)
    glow = mel.create_material_expression(material, unreal.MaterialExpressionMultiply, -300, 200)
    mel.connect_material_expressions(sample, 'RGB', glow, 'A')
    glow.set_editor_property('const_b', 6.0)
    mel.connect_material_property(glow, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(sample, 'A', unreal.MaterialProperty.MP_ROUGHNESS)
    return finish(material, 'M_RiderGlow')


materials = {
    rider_meshes.SKIN: make_skin(),
    rider_meshes.CLOTH: make_cloth(),
    rider_meshes.GLOSS: make_gloss(),
    rider_meshes.GLOW: make_glow(),
}



# --- The skinned riders, from glTF. Interchange lays each import out in folders of its own
# (<destination>/<name>/SkeletalMeshes, /Materials) and makes, besides the mesh and its skeleton,
# a physics asset and a material per glTF material. The riders keep the mesh and the skeleton
# where Interchange puts them (RiderCharacter::GetSkeletalMeshPath), use the materials above, and
# drop the rest. Each run starts the rider's folder afresh.
RIDER_DIR = '/Game/Characters/Riders'


def assets_in(folder):
    return sorted(set(path.split('.')[0] for path in editor_assets.list_assets(folder, recursive=True, include_folder=False)))


for asset_name, gltf_path in gltf_paths.items():
    folder = f'{RIDER_DIR}/{asset_name}'
    if editor_assets.does_directory_exist(folder):
        editor_assets.delete_directory(folder)
    unreal.SystemLibrary.collect_garbage()
    import_file(gltf_path, RIDER_DIR, asset_name)
    created = assets_in(folder)
    mesh = skeleton = None
    leftovers = []
    for path in created:
        asset = editor_assets.load_asset(path)
        if isinstance(asset, unreal.SkeletalMesh):
            mesh = asset
        elif isinstance(asset, unreal.Skeleton):
            skeleton = asset
        else:
            leftovers.append(path)
    expected = f'{folder}/SkeletalMeshes/{asset_name}'
    if not mesh or not skeleton or mesh.get_path_name().split('.')[0] != expected:
        raise RuntimeError(f'Import of {gltf_path} did not make {expected} and its skeleton (made {created})')
    mesh.set_editor_property('physics_asset', None)
    # The slots come back as copies, so build new ones (same names) pointing at the rider materials.
    slots = []
    for index, slot in enumerate(mesh.get_editor_property('materials')):
        slot_name = str(slot.get_editor_property('material_slot_name'))
        if slot_name not in materials:
            raise RuntimeError(f'{asset_name} slot {index} is named {slot_name!r}, which has no rider material')
        slots.append(unreal.SkeletalMaterial(material_interface=materials[slot_name], material_slot_name=slot_name))
    mesh.set_editor_property('materials', slots)
    import_paths.scrub(mesh)
    editor_assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    editor_assets.save_loaded_asset(skeleton, only_if_is_dirty=False)
    variant = asset_name[len('SK_Rider'):].lower()
    unreal.log_warning(f'Imported {expected}: {triangle_counts[variant]} triangles, {len(slots)} materials')
    mesh = skeleton = asset = None
    unreal.SystemLibrary.collect_garbage()
    for path in leftovers:
        delete_if_present(path)

# Where earlier versions of this script put the skinned riders.
for _, label in rider_meshes.VARIANTS:
    for path in (f'{MESH_DIR}/SK_Rider{label}', f'{MESH_DIR}/SK_Rider{label}_Skeleton'):
        delete_if_present(path)
for old_folder in [f'{MESH_DIR}/_RiderImport'] + [f'{MESH_DIR}/SK_Rider{label}' for _, label in rider_meshes.VARIANTS]:
    if editor_assets.does_directory_exist(old_folder):
        editor_assets.delete_directory(old_folder)

# --- The preview riders. Not Nanite: on a phone (no Nanite) a Nanite mesh draws its simplified
# fallback; this way every platform draws the real mesh.
for asset_name, obj_path in obj_paths.items():
    # A reimport keeps the old mesh's material slots, so start from a fresh asset.
    if editor_assets.does_asset_exist(f'{MESH_DIR}/{asset_name}'):
        editor_assets.delete_asset(f'{MESH_DIR}/{asset_name}')
    mesh = import_asset(obj_path, MESH_DIR, asset_name)
    nanite = mesh.get_editor_property('nanite_settings')
    nanite.set_editor_property('enabled', False)
    mesh.set_editor_property('nanite_settings', nanite)
    for index, slot in enumerate(mesh.get_editor_property('static_materials')):
        slot_name = str(slot.get_editor_property('material_slot_name'))
        if slot_name not in materials:
            raise RuntimeError(f'{asset_name} slot {index} is named {slot_name!r}, which has no rider material')
        mesh.set_material(index, materials[slot_name])
    editor_assets.save_loaded_asset(mesh, only_if_is_dirty=False)
    unreal.log(f'Imported {asset_name}: {mesh.get_num_triangles(0)} triangles, {len(mesh.get_editor_property("static_materials"))} materials')

# Let go of the replaced meshes, so nothing in memory still points at what is deleted below.
unreal.SystemLibrary.collect_garbage()

# The OBJ importer leaves a material asset per MTL entry next to the meshes; the real ones are in /Game/Materials.
for name in materials:
    delete_if_present(f'{MESH_DIR}/{name}')

# What the riders were made of before the skinned mesh: flat colour materials and jointed parts.
retired = [f'{MATERIAL_DIR}/{name}' for name in ('M_RiderRed', 'M_RiderWhite', 'M_RiderBlack', 'M_RiderWetsuit', 'M_RiderAccent',
                                                  'M_RiderRobotMetal', 'M_RiderRobotDark', 'M_RiderRobotAccent')]
retired += [f'{MESH_DIR}/SM_Rider{label}_{part}' for _, label in rider_meshes.VARIANTS
            for part in ('Torso', 'Hips', 'Thigh', 'Shin', 'UpperArm', 'Forearm', 'Foot')]
for path in retired:
    delete_if_present(path)

unreal.log('=== Finished riders ===')
