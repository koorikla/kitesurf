"""Builds the world's materials: the stylised ocean of each spot, the props' cartoon materials, the clouds.

    scripts/run-python.sh scripts/editor/make_world_materials.py

Run it before import_spot_assets.py (which puts the prop materials on the meshes) and before the
level scripts (which put the ocean and cloud materials in the levels). The colours per spot are
in world_look.PRESETS; the props' palette is PROP_PALETTE below.

- MI_Ocean_<Spot>, MI_OceanLOD_<Spot>, MI_OceanFar_<Spot>: instances of the Water plugin's ocean,
  ocean LOD and far-mesh materials, so the waves (and the board's water queries) are untouched.
  Each is tinted to the spot: scattering and absorption give the colour bands from turquoise over
  sand to deep blue; lower normal strength and a little roughness make the surface read as smooth
  painted water instead of noisy glitter; the foam on the crests is boosted and given more contrast.
- M_WorldProp: the props' master. Default lit and opaque (cheap on mobile), with three cartoon
  touches done as emissive: a soft rim (fresnel) in a warm sky tint, an ambient lift so the shadow
  side never goes black without Lumen, and a wet band near the waterline (Color to WetColor below
  WetLine), which turns the sand darker and richer where the sea meets it.
- MI_Prop<Slot>: one instance per material slot in the prop meshes (world_props.py).
- M_Cloud / MI_Cloud_<Spot>: unlit opaque cartoon clouds, white tops fading to a blue-grey belly,
  warmed on the side facing the sun, with a bright rim. No translucency: cheap and crisp.
"""
import os
import sys

import unreal

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
import world_look  # noqa: E402

MATERIAL_DIR = '/Game/Materials'
mel = unreal.MaterialEditingLibrary
assets = unreal.EditorAssetLibrary
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()

print('=== Creating world materials ===')


def recreate(name, asset_class, factory):
    """Returns the asset ready to be filled in.

    A material (a master) is deleted and made afresh: clearing its graph in place
    (delete_all_material_expressions) trips an engine assertion in the commandlet. Its instances
    are set up again below, parent first. An instance is kept and its parameters cleared: the
    meshes and levels refer to the instances, and deleting one would take those references with it.
    """
    path = f'{MATERIAL_DIR}/{name}'
    if assets.does_asset_exist(path):
        asset = assets.load_asset(path)
        if isinstance(asset, unreal.MaterialInstanceConstant) and asset_class is unreal.MaterialInstanceConstant:
            mel.clear_all_material_instance_parameters(asset)
            return asset
        if not assets.delete_asset(path):
            raise RuntimeError(f'Could not delete {path} to rebuild it')
    return asset_tools.create_asset(name, MATERIAL_DIR, asset_class, factory)


def expr(material, cls, x, y, **props):
    node = mel.create_material_expression(material, cls, x, y)
    for key, value in props.items():
        node.set_editor_property(key, value)
    return node


def scalar(material, name, value, x, y):
    return expr(material, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=value)


def vector(material, name, value, x, y):
    return expr(material, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=value)


def binary(material, cls, a, b, x, y, a_out='', b_out=''):
    node = expr(material, cls, x, y)
    mel.connect_material_expressions(a, a_out, node, 'A')
    mel.connect_material_expressions(b, b_out, node, 'B')
    return node


def save(asset, label):
    assets.save_loaded_asset(asset, only_if_is_dirty=False)
    print(f'Created {label}')


# ----------------------------------------------------------------------------------------------
# Ocean
# ----------------------------------------------------------------------------------------------

OCEAN_PARENTS = {
    'MI_Ocean': '/Water/Materials/WaterSurface/Water_Material_Ocean',
    'MI_OceanLOD': '/Water/Materials/WaterSurface/LODs/Water_Material_Ocean_LOD',
    'MI_OceanFar': '/Water/Materials/WaterSurface/Water_FarMesh',
}


def make_ocean(preset):
    o = world_look.PRESETS[preset]['ocean']
    for prefix, parent_path in OCEAN_PARENTS.items():
        parent = unreal.load_asset(parent_path)
        if not parent:
            raise RuntimeError(f'Water plugin material {parent_path} not found')
        name = f'{prefix}_{preset.capitalize()}'
        mi = recreate(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property('parent', parent)
        mel.set_material_instance_vector_parameter_value(mi, 'Scattering', o['scattering'])
        mel.set_material_instance_vector_parameter_value(mi, 'Absorption', o['absorption'])
        for param, value in (('Water Roughness', o['roughness']),
                             ('Water Specular', o['specular']),
                             ('Water Fresnel Specular', o['specular']),
                             ('Default Near Normal Strength', o['near_normal']),
                             ('Default Distant Normal Strength', o['far_normal']),
                             ('Default Distant Normal StrengthB', o['far_normal'] * 0.8),
                             ('Foam Boost', o['foam_boost']),
                             ('FoamContrast', o['foam_contrast'])):
            mel.set_material_instance_scalar_parameter_value(mi, param, value)
        mel.update_material_instance(mi)
        save(mi, f'{MATERIAL_DIR}/{name}')


for spot in ('open', 'flat', 'storm'):
    make_ocean(spot)


# ----------------------------------------------------------------------------------------------
# Props
# ----------------------------------------------------------------------------------------------

def make_prop_master():
    m = recreate('M_WorldProp', unreal.Material, unreal.MaterialFactoryNew())
    color = vector(m, 'Color', unreal.LinearColor(0.8, 0.8, 0.8, 1.0), -1400, -300)
    wet = vector(m, 'WetColor', unreal.LinearColor(0.8, 0.8, 0.8, 1.0), -1400, -100)
    wet_line = scalar(m, 'WetLine', 25.0, -1600, 150)
    wet_band = scalar(m, 'WetBand', 40.0, -1600, 250)
    world = expr(m, unreal.MaterialExpressionWorldPosition, -1800, 50)
    z = expr(m, unreal.MaterialExpressionComponentMask, -1600, 50, r=False, g=False, b=True, a=False)
    mel.connect_material_expressions(world, '', z, '')
    above = binary(m, unreal.MaterialExpressionSubtract, z, wet_line, -1400, 100)
    ratio = binary(m, unreal.MaterialExpressionDivide, above, wet_band, -1250, 150)
    dry = expr(m, unreal.MaterialExpressionSaturate, -1100, 150)
    mel.connect_material_expressions(ratio, '', dry, '')
    base = expr(m, unreal.MaterialExpressionLinearInterpolate, -900, -200)
    mel.connect_material_expressions(wet, '', base, 'A')
    mel.connect_material_expressions(color, '', base, 'B')
    mel.connect_material_expressions(dry, '', base, 'Alpha')
    mel.connect_material_property(base, '', unreal.MaterialProperty.MP_BASE_COLOR)

    mel.connect_material_property(scalar(m, 'Roughness', 0.8, -500, 100), '', unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(scalar(m, 'Specular', 0.3, -500, 200), '', unreal.MaterialProperty.MP_SPECULAR)

    # Emissive: rim + ambient lift, both scaled by the surface colour so they stay in palette.
    fresnel = expr(m, unreal.MaterialExpressionFresnel, -900, 400)
    mel.connect_material_expressions(scalar(m, 'RimPower', 3.0, -1100, 400), '', fresnel, 'ExponentIn')
    rim_tint = vector(m, 'RimTint', unreal.LinearColor(1.0, 0.95, 0.85, 1.0), -1100, 550)
    rim_strength = scalar(m, 'RimStrength', 0.35, -1100, 700)
    rim = binary(m, unreal.MaterialExpressionMultiply, fresnel, rim_tint, -700, 450)
    rim = binary(m, unreal.MaterialExpressionMultiply, rim, rim_strength, -550, 500)
    lift = scalar(m, 'AmbientLift', 0.06, -700, 650)
    glow = binary(m, unreal.MaterialExpressionAdd, rim, lift, -400, 550)
    emissive = binary(m, unreal.MaterialExpressionMultiply, base, glow, -250, 400)
    mel.connect_material_property(emissive, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    save(m, f'{MATERIAL_DIR}/M_WorldProp')
    return m


def c(r, g, b):
    return unreal.LinearColor(r, g, b, 1.0)


# Slot name in world_props.py -> (colour, roughness, specular, wet colour or None, rim strength).
# Saturated but harmonious: warm sand and wood, juicy greens, coral pinks, sea-blue animals.
PROP_PALETTE = {
    'Sand':        (c(0.92, 0.74, 0.45), 0.95, 0.20, c(0.62, 0.45, 0.25), 0.30),
    'Grass':       (c(0.30, 0.62, 0.12), 0.85, 0.25, None, 0.40),
    'Bush':        (c(0.10, 0.42, 0.12), 0.80, 0.25, None, 0.45),
    'PalmTrunk':   (c(0.45, 0.28, 0.14), 0.90, 0.20, None, 0.30),
    'PalmLeaf':    (c(0.16, 0.55, 0.10), 0.70, 0.30, None, 0.50),
    'Coconut':     (c(0.30, 0.17, 0.07), 0.70, 0.30, None, 0.30),
    'Rock':        (c(0.42, 0.38, 0.36), 0.85, 0.25, c(0.24, 0.22, 0.22), 0.30),
    'Coral':       (c(0.95, 0.35, 0.32), 0.70, 0.30, None, 0.35),
    'CoralPurple': (c(0.50, 0.24, 0.80), 0.70, 0.30, None, 0.35),
    'Wood':        (c(0.62, 0.42, 0.24), 0.85, 0.20, None, 0.30),
    'Shark':       (c(0.26, 0.36, 0.48), 0.45, 0.40, None, 0.45),
    'Dolphin':     (c(0.30, 0.48, 0.68), 0.40, 0.45, None, 0.45),
    'Belly':       (c(0.90, 0.90, 0.86), 0.50, 0.35, None, 0.30),
    'Eye':         (c(0.02, 0.02, 0.03), 0.20, 0.60, None, 0.00),
    'Seagull':     (c(0.95, 0.95, 0.93), 0.80, 0.25, None, 0.30),
    'SeagullWing': (c(0.52, 0.56, 0.64), 0.80, 0.25, None, 0.30),
    'Beak':        (c(0.98, 0.62, 0.08), 0.60, 0.30, None, 0.30),
    'BoatHull':    (c(0.95, 0.94, 0.90), 0.45, 0.40, None, 0.30),
    'BoatTrim':    (c(0.08, 0.36, 0.85), 0.45, 0.40, None, 0.35),
    'Sail':        (c(0.96, 0.90, 0.80), 0.80, 0.25, None, 0.30),
}


def make_prop_instances(master):
    for slot, (color, roughness, specular, wet, rim) in PROP_PALETTE.items():
        name = f'MI_Prop{slot}'
        mi = recreate(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property('parent', master)
        mel.set_material_instance_vector_parameter_value(mi, 'Color', color)
        mel.set_material_instance_vector_parameter_value(mi, 'WetColor', wet if wet else color)
        mel.set_material_instance_scalar_parameter_value(mi, 'Roughness', roughness)
        mel.set_material_instance_scalar_parameter_value(mi, 'Specular', specular)
        mel.set_material_instance_scalar_parameter_value(mi, 'RimStrength', rim)
        mel.update_material_instance(mi)
        save(mi, f'{MATERIAL_DIR}/{name}')


make_prop_instances(make_prop_master())

# The flat materials the props wore before; nothing else uses them.
for old in ('M_Sand', 'M_PalmTrunk', 'M_PalmLeaf', 'M_Shark', 'M_Dolphin', 'M_Seagull', 'M_Beak', 'M_Rock', 'M_Coral'):
    path = f'{MATERIAL_DIR}/{old}'
    if assets.does_asset_exist(path):
        assets.delete_asset(path)
        print(f'Removed {path}')


# ----------------------------------------------------------------------------------------------
# Clouds
# ----------------------------------------------------------------------------------------------

def make_cloud_master():
    m = recreate('M_Cloud', unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    normal = expr(m, unreal.MaterialExpressionVertexNormalWS, -1600, 0)
    nz = expr(m, unreal.MaterialExpressionComponentMask, -1400, 0, r=False, g=False, b=True, a=False)
    mel.connect_material_expressions(normal, '', nz, '')
    half = expr(m, unreal.MaterialExpressionConstant, -1400, 120, r=0.5)
    up_scaled = binary(m, unreal.MaterialExpressionMultiply, nz, half, -1250, 0)
    up_biased = binary(m, unreal.MaterialExpressionAdd, up_scaled, half, -1100, 0)
    up = expr(m, unreal.MaterialExpressionSaturate, -950, 0)
    mel.connect_material_expressions(up_biased, '', up, '')
    # Height within the cloud (the mesh's base is at z = 0): the belly is shaded, the top is bright.
    local = expr(m, unreal.MaterialExpressionLocalPosition, -1600, -250)
    local_z = expr(m, unreal.MaterialExpressionComponentMask, -1400, -250, r=False, g=False, b=True, a=False)
    mel.connect_material_expressions(local, '', local_z, '')
    ratio = binary(m, unreal.MaterialExpressionDivide, local_z, scalar(m, 'CloudHeight', 2000.0, -1400, -150), -1250, -250)
    height = expr(m, unreal.MaterialExpressionSaturate, -1100, -250)
    mel.connect_material_expressions(ratio, '', height, '')
    mixed = binary(m, unreal.MaterialExpressionAdd,
                   binary(m, unreal.MaterialExpressionMultiply, height, expr(m, unreal.MaterialExpressionConstant, -1100, -150, r=0.65), -950, -250),
                   binary(m, unreal.MaterialExpressionMultiply, up, expr(m, unreal.MaterialExpressionConstant, -1100, 100, r=0.35), -950, 50),
                   -850, -100)
    soft = expr(m, unreal.MaterialExpressionPower, -700, 0)
    mel.connect_material_expressions(mixed, '', soft, 'Base')
    mel.connect_material_expressions(scalar(m, 'ShadeSharpness', 0.8, -950, 150), '', soft, 'Exp')
    body = expr(m, unreal.MaterialExpressionLinearInterpolate, -600, -100)
    mel.connect_material_expressions(vector(m, 'ShadowColor', unreal.LinearColor(0.62, 0.74, 0.92, 1.0), -800, -300), '', body, 'A')
    mel.connect_material_expressions(vector(m, 'TopColor', unreal.LinearColor(1.0, 1.0, 1.0, 1.0), -800, -200), '', body, 'B')
    mel.connect_material_expressions(soft, '', body, 'Alpha')

    # Sun side: warm the faces turned to the sun.
    sun_dir = vector(m, 'SunDirection', unreal.LinearColor(0.0, 0.0, 1.0, 0.0), -1600, 400)
    sun_rgb = expr(m, unreal.MaterialExpressionComponentMask, -1400, 400, r=True, g=True, b=True, a=False)
    mel.connect_material_expressions(sun_dir, '', sun_rgb, '')
    facing = binary(m, unreal.MaterialExpressionDotProduct, normal, sun_rgb, -1200, 350)
    facing_sat = expr(m, unreal.MaterialExpressionSaturate, -1050, 350)
    mel.connect_material_expressions(facing, '', facing_sat, '')
    sun_amount = scalar(m, 'SunAmount', 0.35, -1050, 500)
    sun_tint = vector(m, 'SunTint', unreal.LinearColor(1.0, 0.92, 0.78, 1.0), -1050, 600)
    warm = binary(m, unreal.MaterialExpressionMultiply, facing_sat, sun_amount, -850, 400)
    warm_lerp = expr(m, unreal.MaterialExpressionLinearInterpolate, -400, 100)
    mel.connect_material_expressions(body, '', warm_lerp, 'A')
    mel.connect_material_expressions(binary(m, unreal.MaterialExpressionMultiply, body, sun_tint, -600, 300), '', warm_lerp, 'B')
    mel.connect_material_expressions(warm, '', warm_lerp, 'Alpha')

    # Silver lining.
    fresnel = expr(m, unreal.MaterialExpressionFresnel, -600, 600)
    mel.connect_material_expressions(scalar(m, 'RimPower', 6.0, -800, 650), '', fresnel, 'ExponentIn')
    rim = binary(m, unreal.MaterialExpressionMultiply, fresnel, scalar(m, 'RimStrength', 0.08, -600, 750), -400, 600)
    lit = binary(m, unreal.MaterialExpressionAdd, warm_lerp, rim, -200, 200)
    out = binary(m, unreal.MaterialExpressionMultiply, lit, scalar(m, 'Brightness', 2.5, -400, 350), 0, 200)
    mel.connect_material_property(out, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(m)
    save(m, f'{MATERIAL_DIR}/M_Cloud')
    return m


cloud_master = make_cloud_master()
for spot in ('open', 'flat', 'storm'):
    cl = world_look.PRESETS[spot]['clouds']
    sun = world_look.sun_direction(spot)
    mi = recreate(f'MI_Cloud_{spot}', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', cloud_master)
    mel.set_material_instance_vector_parameter_value(mi, 'TopColor', cl['top'])
    mel.set_material_instance_vector_parameter_value(mi, 'ShadowColor', cl['shadow'])
    mel.set_material_instance_vector_parameter_value(mi, 'SunTint', cl['sun_tint'])
    mel.set_material_instance_vector_parameter_value(mi, 'SunDirection', unreal.LinearColor(sun[0], sun[1], sun[2], 0.0))
    mel.set_material_instance_scalar_parameter_value(mi, 'Brightness', cl['brightness'])
    mel.update_material_instance(mi)
    save(mi, f'{MATERIAL_DIR}/MI_Cloud_{spot}')

print('=== World materials created ===')
