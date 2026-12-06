"""Builds the world's materials: the stylised ocean of each spot, the props' cartoon materials, the volumetric cloud tuning.

    scripts/run-python.sh scripts/editor/make_world_materials.py -AllowCommandletRendering -vulkan -RenderOffScreen

(Materials compile only with a renderer since UE 5.9.)

Run it before import_spot_assets.py (which puts the prop materials on the meshes) and before the
level scripts (which put the ocean and cloud materials in the levels). The colours per spot are
in world_look.PRESETS; the props' palette is PROP_PALETTE below.

- M_Ocean: a copy of the Water plugin's water master with the stylised look laid over its output
  (shoreline foam from depth, gust patches, sun sparkle, a horizon haze: make_ocean_master), and
  MI_OceanBase / MI_OceanBody / MI_OceanBodyLOD / MI_OceanBodyFar, copies of the plugin's instances
  under it. The waves are the plugin's own graph, unchanged, and so are the board's water queries.
- MI_Ocean_<Spot>, MI_OceanLOD_<Spot>, MI_OceanFar_<Spot>: the spot's instances of those.
  Each is tinted to the spot: scattering and absorption give the colour bands from turquoise over
  sand to deep blue; lower normal strength and a little roughness make the surface read as smooth
  painted water instead of noisy glitter; the foam on the crests is boosted and given more contrast.
- M_WorldProp: the props' master. Default lit and opaque (cheap on mobile), with three cartoon
  touches done as emissive: a soft rim (fresnel) in a warm sky tint, an ambient lift so the shadow
  side never goes black without Lumen, and a wet band near the waterline (Color to WetColor below
  WetLine), which turns the sand darker and richer where the sea meets it. The sand also carries the
  shoreline foam: a lacy band of swash at the waterline that laps up and down the beach (ShoreFoam).
- MI_Prop<Slot>: one instance per material slot in the prop meshes (world_props.py).
- MI_VolumetricCloud_<Spot>: instances of the engine's m_SimpleVolumetricCloud with each spot's
  coverage, density and cloud colour, worn by the level's VolumetricCloud.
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

# The Water plugin's ocean is one master (Water_Material) under a chain of instances. Ours is a copy of
# that master with the stylised look added at its output, and copies of the plugin's instances under it,
# so everything the plugin's material does (the Gerstner waves as world position offset, its foam, its
# depth colour) is the same graph and the board's water queries, which are CPU side, are untouched.
OCEAN_MASTER_SOURCE = '/Water/Materials/WaterSurface/Water_Material'
# (our name, the plugin's instance it is a copy of, our parent)
OCEAN_CHAIN = (
    ('MI_OceanBase', '/Water/Materials/WaterSurface/Water_Material_Inst', 'M_Ocean'),
    ('MI_OceanBody', '/Water/Materials/WaterSurface/Water_Material_Ocean', 'MI_OceanBase'),
    ('MI_OceanBodyLOD', '/Water/Materials/WaterSurface/LODs/Water_Material_Ocean_LOD', 'MI_OceanBody'),
    ('MI_OceanBodyFar', '/Water/Materials/WaterSurface/Water_FarMesh', 'M_Ocean'),
)
OCEAN_PARENTS = {'MI_Ocean': 'MI_OceanBody', 'MI_OceanLOD': 'MI_OceanBodyLOD', 'MI_OceanFar': 'MI_OceanBodyFar'}
FOAM_TEXTURE = '/Water/Textures/Foam/T_WaterFlow_01_Foam_Tiled'
SPARKLE_NOISE = '/Engine/EngineMaterials/Good64x64TilingNoiseHighFreq'
# Material attributes the copy does not pass on: not used by single layer water, and connecting them
# changes what the material asks of the renderer.
OCEAN_SKIPPED_ATTRIBUTES = ('FrontMaterial', 'SurfaceThickness', 'Displacement', 'ShadingModel')


def duplicate(source, name):
    path = f'{MATERIAL_DIR}/{name}'
    if assets.does_asset_exist(path) and not assets.delete_asset(path):
        raise RuntimeError(f'Could not delete {path} to rebuild it')
    # By object: the commandlet's asset registry has not scanned the plugin's content.
    original = unreal.load_asset(source)
    asset = asset_tools.duplicate_asset(name, MATERIAL_DIR, original) if original else None
    if not asset:
        raise RuntimeError(f'Could not copy {source} to {path}')
    return asset


def unary(material, cls, source_node, x, y, a_out='', **props):
    node = expr(material, cls, x, y, **props)
    mel.connect_material_expressions(source_node, a_out, node, '')
    return node


def const(material, value, x, y):
    return expr(material, unreal.MaterialExpressionConstant, x, y, r=value)


def world_texture(material, texture_path, xy, tile_cm, pan, x, y):
    """Samples a tiling texture in world space: one repeat per tile_cm, drifting pan repeats a second."""
    texture = unreal.load_asset(texture_path)
    if not texture:
        raise RuntimeError(f'{texture_path} not found')
    uv = binary(material, unreal.MaterialExpressionDivide, xy, const(material, tile_cm, x, y + 80), x + 150, y)
    panner = expr(material, unreal.MaterialExpressionPanner, x + 300, y, speed_x=pan[0], speed_y=pan[1])
    mel.connect_material_expressions(uv, '', panner, 'Coordinate')
    sample = expr(material, unreal.MaterialExpressionTextureSample, x + 450, y)
    sample.set_editor_property('texture', texture)
    sample.set_editor_property('sampler_source', unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    mel.connect_material_expressions(panner, '', sample, 'UVs')
    return sample


def make_ocean_master():
    """M_Ocean: the plugin's water master with four things laid over its output.

    Single layer water draws BaseColor as a lit layer on top of the water volume, as much of it as
    Opacity says (that is how the plugin draws its own foam), so a layer is added by raising Opacity
    and mixing its colour into BaseColor by its share of the new Opacity.

    - Shoreline foam: where the sea floor (scene depth) is within ShoreFoamDepth of the surface, a lacy
      white fringe. It follows the real waterline as the waves move it, on sand and round rocks alike.
    - Gust patches: GustField is a small texture UWindStreakComponent writes from the wind's own gust
      field (white where a gust is), laid over the square GustRect (x, y of its corner, 1 / size) of the
      world; a gust shows as a patch of GustColor, darker water, travelling with the wind.
    - Sun sparkle: glints of SunColor on the faces that mirror the sun (SunDirection) to the eye,
      broken into twinkling points by two noise samples drifting through each other. Emissive, so bloom
      makes them glow; near only, the noise fades to nothing in the distance, so no shimmer far off.
    - Far whitecaps: patches of foam beyond the instanced whitecaps' range, as many as FarFoam (the
      spot) times WindFoam (the wind, set at run time) allow, drawn as the shoreline foam's layer.
    - Horizon: beyond HorizonStart the sea fades towards HorizonColor (the haze at the sky's foot), so
      the sea does not end in a line.
    """
    m = duplicate(OCEAN_MASTER_SOURCE, 'M_Ocean')
    prop = unreal.MaterialProperty.MP_MATERIAL_ATTRIBUTES
    source = mel.get_material_property_input_node(m, prop)
    source_out = mel.get_material_property_input_node_output_name(m, prop)
    if not source:
        raise RuntimeError('The water master no longer ends in material attributes: revisit make_ocean_master')
    X, Y = 2000, 0
    brk = expr(m, unreal.MaterialExpressionBreakMaterialAttributes, X, Y)
    mel.connect_material_expressions(source, source_out, brk, '')
    make = expr(m, unreal.MaterialExpressionMakeMaterialAttributes, X + 2600, Y)
    outputs = [str(n) for n in mel.get_material_expression_output_names(brk)]
    inputs = [str(n) for n in mel.get_material_expression_input_names(make)]
    ours = ('BaseColor', 'Opacity', 'EmissiveColor')
    for name in outputs:
        if name in inputs and name not in ours and name not in OCEAN_SKIPPED_ATTRIBUTES:
            mel.connect_material_expressions(brk, name, make, name)
    missing = [n for n in ours if n not in outputs or n not in inputs]
    if missing:
        raise RuntimeError(f'Material attributes {missing} not found (outputs {outputs}, inputs {inputs})')

    world = expr(m, unreal.MaterialExpressionWorldPosition, X, Y + 900)
    xy = unary(m, unreal.MaterialExpressionComponentMask, world, X + 150, Y + 900, r=True, g=True, b=False, a=False)
    pixel_depth = expr(m, unreal.MaterialExpressionPixelDepth, X, Y + 1100)

    # --- shoreline foam: 0..1
    # Single layer water reads the scene behind it through this node (plain SceneDepth is refused).
    scene_depth = expr(m, unreal.MaterialExpressionSceneDepthWithoutWater, X, Y + 1200)
    water_depth = binary(m, unreal.MaterialExpressionSubtract, scene_depth, pixel_depth, X + 150, Y + 1150)
    shallow = unary(m, unreal.MaterialExpressionOneMinus, binary(
        m, unreal.MaterialExpressionDivide, water_depth, scalar(m, 'ShoreFoamDepth', 55.0, X, Y + 1300), X + 300, Y + 1150),
        X + 450, Y + 1150)
    shallow = unary(m, unreal.MaterialExpressionSaturate, shallow, X + 600, Y + 1150)
    lace_tex = world_texture(m, FOAM_TEXTURE, xy, 380.0, (0.012, 0.007), X + 300, Y + 1400)
    # shallow + texture - 0.62: solid at the very edge, lacy further out, nothing in open water.
    lace = binary(m, unreal.MaterialExpressionAdd, shallow, lace_tex, X + 900, Y + 1250, b_out='R')
    lace = binary(m, unreal.MaterialExpressionSubtract, lace, const(m, 0.62, X + 900, Y + 1400), X + 1050, Y + 1250)
    lace = binary(m, unreal.MaterialExpressionMultiply, lace, const(m, 2.4, X + 1050, Y + 1400), X + 1200, Y + 1250)
    # Nothing where there is no floor near: shallow is 0 there and the texture alone must not pass.
    lace = binary(m, unreal.MaterialExpressionMultiply, unary(m, unreal.MaterialExpressionSaturate, lace, X + 1350, Y + 1250),
                  unary(m, unreal.MaterialExpressionSaturate, binary(
                      m, unreal.MaterialExpressionMultiply, shallow, const(m, 4.0, X + 1350, Y + 1400), X + 1500, Y + 1350),
                      X + 1650, Y + 1350), X + 1800, Y + 1250)
    shore = binary(m, unreal.MaterialExpressionMultiply, lace, scalar(m, 'ShoreFoam', 1.0, X + 1650, Y + 1500), X + 1950, Y + 1250)
    # The depth read sees anything floating as a floor just under the surface: kept off the board and
    # the kite (FoamExclude, FoamExclude2: x, y, radius; UOceanSurfaceComponent sets them each frame),
    # so the fringe comes only from the sand and rocks and the board shows only its own wake.
    for k, name in enumerate(('FoamExclude', 'FoamExclude2')):
        ex, ey = X + 900 + 450 * k, Y + 4100
        exclude = vector(m, name, unreal.LinearColor(0.0, 0.0, 0.0, 0.0), ex, ey)
        centre = unary(m, unreal.MaterialExpressionComponentMask, exclude, ex + 150, ey, r=True, g=True, b=False, a=False)
        radius = unary(m, unreal.MaterialExpressionComponentMask, exclude, ex + 150, ey + 100, r=False, g=False, b=True, a=False)
        away = binary(m, unreal.MaterialExpressionDistance, xy, centre, ex + 300, ey)
        # Clear inside 0.6 of the radius, back to full at the radius: no edge to see.
        inner = binary(m, unreal.MaterialExpressionMultiply, radius, const(m, 0.6, ex + 150, ey + 200), ex + 300, ey + 100)
        band = binary(m, unreal.MaterialExpressionMax, binary(
            m, unreal.MaterialExpressionMultiply, radius, const(m, 0.4, ex + 150, ey + 300), ex + 300, ey + 200),
            const(m, 1.0, ex + 300, ey + 300), ex + 450, ey + 200)
        keep = unary(m, unreal.MaterialExpressionSaturate, binary(
            m, unreal.MaterialExpressionDivide, binary(m, unreal.MaterialExpressionSubtract, away, inner, ex + 450, ey), band, ex + 600, ey),
            ex + 750, ey)
        shore = binary(m, unreal.MaterialExpressionMultiply, shore, keep, ex + 900, ey)

    # --- far whitecaps: beyond the instanced foam round the rider (UWaveFoamComponent, ~95 m) the sea
    # would look empty. Soft patches of foam where two drifting noises are high together, as many as
    # the spot's FarFoam times the wind's WindFoam (UOceanSurfaceComponent; 1 on the far mesh) allow,
    # fading in from FarFoamStart over FarFoamRange.
    fx, fy = X, Y + 4600
    strength = binary(m, unreal.MaterialExpressionMultiply, scalar(m, 'FarFoam', 0.0, fx, fy),
                      scalar(m, 'WindFoam', 1.0, fx, fy + 100), fx + 150, fy)
    # Two scales of the small 64 x 64 noise (one texel is one feature; not the foam texture, whose fine
    # lace averages away in the mips within a few tens of metres): blobs of about 4 m in clusters of about
    # 15 m, soft cartoon foam that holds out to a few hundred metres.
    caps_tex = world_texture(m, SPARKLE_NOISE, xy, 25600.0, (0.0006, 0.00035), fx, fy + 250)
    caps_noise = world_texture(m, SPARKLE_NOISE, xy, 96000.0, (0.0002, -0.00013), fx, fy + 500)
    caps = binary(m, unreal.MaterialExpressionAdd, caps_tex, caps_noise, fx + 700, fy + 300, a_out='R', b_out='R')
    threshold = binary(m, unreal.MaterialExpressionSubtract, const(m, 1.95, fx + 550, fy + 650),
                       binary(m, unreal.MaterialExpressionMultiply, strength, const(m, 0.75, fx + 400, fy + 750), fx + 550, fy + 750),
                       fx + 700, fy + 650)
    caps = binary(m, unreal.MaterialExpressionSubtract, caps, threshold, fx + 850, fy + 300)
    caps = unary(m, unreal.MaterialExpressionSaturate,
                 binary(m, unreal.MaterialExpressionMultiply, caps, const(m, 3.0, fx + 850, fy + 450), fx + 1000, fy + 300), fx + 1150, fy + 300)
    caps = binary(m, unreal.MaterialExpressionMultiply, caps, unary(m, unreal.MaterialExpressionSaturate, binary(
        m, unreal.MaterialExpressionMultiply, strength, const(m, 3.0, fx + 1000, fy + 550), fx + 1150, fy + 500), fx + 1300, fy + 500),
        fx + 1450, fy + 300)
    # Where a pixel covers more sea than a patch (far off, at grazing angles) the mips flatten both
    # noises to their mean and no patch would pass the threshold: there the caps become what they
    # would average to, about half of (2 - threshold) squared, a faint whitening by the wind's share
    # as a field of small whitecaps reads from afar, broken up by a very large noise so it is not a flat
    # haze. Which of the two is chosen by the pixel's footprint on the water (its world derivatives).
    left = binary(m, unreal.MaterialExpressionSubtract, const(m, 2.0, fx + 850, fy + 900), threshold, fx + 1000, fy + 900)
    coverage = binary(m, unreal.MaterialExpressionMultiply, binary(m, unreal.MaterialExpressionMultiply, left, left, fx + 1150, fy + 900),
                      const(m, 1.2, fx + 1150, fy + 1000), fx + 1300, fy + 900)
    broad = world_texture(m, SPARKLE_NOISE, xy, 640000.0, (0.00004, 0.00002), fx, fy + 1100)
    coverage = binary(m, unreal.MaterialExpressionMultiply, coverage, binary(
        m, unreal.MaterialExpressionAdd, broad, const(m, 0.5, fx + 600, fy + 1250), fx + 750, fy + 1100, a_out='R'), fx + 1450, fy + 900)
    coverage = binary(m, unreal.MaterialExpressionMin, coverage, const(m, 0.55, fx + 1450, fy + 1000), fx + 1600, fy + 900)
    origin = expr(m, unreal.MaterialExpressionConstant2Vector, fx + 600, fy + 1500, r=0.0, g=0.0)
    step_x = binary(m, unreal.MaterialExpressionDistance, unary(m, unreal.MaterialExpressionDDX, xy, fx + 600, fy + 1350), origin, fx + 750, fy + 1350)
    step_y = binary(m, unreal.MaterialExpressionDistance, unary(m, unreal.MaterialExpressionDDY, xy, fx + 600, fy + 1450), origin, fx + 750, fy + 1450)
    footprint = binary(m, unreal.MaterialExpressionMax, step_x, step_y, fx + 900, fy + 1400)
    # Patches while a pixel is under 0.6 m of sea, their average from 3 m.
    blur = unary(m, unreal.MaterialExpressionSaturate, binary(
        m, unreal.MaterialExpressionDivide, binary(m, unreal.MaterialExpressionSubtract, footprint, const(m, 60.0, fx + 900, fy + 1500), fx + 1050, fy + 1400),
        const(m, 240.0, fx + 1050, fy + 1500), fx + 1200, fy + 1400), fx + 1350, fy + 1400)
    blend = expr(m, unreal.MaterialExpressionLinearInterpolate, fx + 1600, fy + 300)
    mel.connect_material_expressions(caps, '', blend, 'A')
    mel.connect_material_expressions(coverage, '', blend, 'B')
    mel.connect_material_expressions(blur, '', blend, 'Alpha')
    caps = blend
    far_in = unary(m, unreal.MaterialExpressionSaturate, binary(
        m, unreal.MaterialExpressionDivide,
        binary(m, unreal.MaterialExpressionSubtract, pixel_depth, scalar(m, 'FarFoamStart', 7500.0, fx + 1150, fy + 700), fx + 1300, fy + 700),
        scalar(m, 'FarFoamRange', 4000.0, fx + 1150, fy + 800), fx + 1450, fy + 700), fx + 1600, fy + 700)
    caps = binary(m, unreal.MaterialExpressionMultiply, caps, far_in, fx + 1750, fy + 300)
    caps = binary(m, unreal.MaterialExpressionMultiply, caps, scalar(m, 'FarFoamOpacity', 0.8, fx + 1750, fy + 450), fx + 1900, fy + 300)
    shore = binary(m, unreal.MaterialExpressionMax, shore, caps, fx + 2050, fy + 300)
    shore_color = vector(m, 'ShoreFoamColor', unreal.LinearColor(0.93, 0.97, 1.0, 1.0), X + 1650, Y + 1600)

    # --- gust patches: 0..GustDarkness
    rect = vector(m, 'GustRect', unreal.LinearColor(0.0, 0.0, 0.0, 0.0), X, Y + 1900)
    corner = unary(m, unreal.MaterialExpressionComponentMask, rect, X + 150, Y + 1900, r=True, g=True, b=False, a=False)
    gust_uv = binary(m, unreal.MaterialExpressionMultiply, binary(m, unreal.MaterialExpressionSubtract, xy, corner, X + 300, Y + 1850),
                     rect, X + 450, Y + 1900, b_out='B')
    gust_tex = expr(m, unreal.MaterialExpressionTextureSampleParameter2D, X + 600, Y + 1900, parameter_name='GustField')
    gust_tex.set_editor_property('texture', unreal.load_asset('/Engine/EngineResources/Black'))
    gust_tex.set_editor_property('sampler_source', unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
    mel.connect_material_expressions(gust_uv, '', gust_tex, 'UVs')
    gust = binary(m, unreal.MaterialExpressionMultiply, gust_tex, scalar(m, 'GustDarkness', 0.4, X + 600, Y + 2150), X + 900, Y + 1900, a_out='R')
    gust_color = vector(m, 'GustColor', unreal.LinearColor(0.0, 0.10, 0.16, 1.0), X + 600, Y + 2250)

    # --- horizon: 0..HorizonStrength
    far = binary(m, unreal.MaterialExpressionDivide,
                 binary(m, unreal.MaterialExpressionSubtract, pixel_depth, scalar(m, 'HorizonStart', 60000.0, X, Y + 2500), X + 150, Y + 2450),
                 scalar(m, 'HorizonRange', 240000.0, X, Y + 2600), X + 300, Y + 2450)
    far = unary(m, unreal.MaterialExpressionSaturate, far, X + 450, Y + 2450)
    horizon = binary(m, unreal.MaterialExpressionMultiply, far, scalar(m, 'HorizonStrength', 0.0, X + 300, Y + 2600), X + 600, Y + 2450)
    horizon_color = vector(m, 'HorizonColor', unreal.LinearColor(0.5, 0.7, 0.9, 1.0), X + 300, Y + 2700)

    # --- layers over the plugin's own: gust, then shore foam, then the horizon haze (which is unlit:
    # a black layer plus its colour as emissive).
    base, opacity = (brk, 'BaseColor'), (brk, 'Opacity')
    black = expr(m, unreal.MaterialExpressionConstant3Vector, X + 1950, Y + 2800, constant=unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
    for k, (cover, color) in enumerate(((gust, gust_color), (shore, shore_color), (horizon, black))):
        lx, ly = X + 2100 + 180 * k, Y + 400 + 250 * k
        # over: opacity' = a + c (1 - a); colour' = (colour a + layer c (1 - a)) / opacity'
        rest = binary(m, unreal.MaterialExpressionMultiply, cover,
                      unary(m, unreal.MaterialExpressionOneMinus, opacity[0], lx - 150, ly + 100, a_out=opacity[1]), lx, ly + 100)
        if k == 2:
            rest = cover   # the haze lies over everything, foam too
        new_opacity = unary(m, unreal.MaterialExpressionSaturate,
                            binary(m, unreal.MaterialExpressionAdd, opacity[0], rest, lx, ly + 200, a_out=opacity[1]), lx + 60, ly + 250)
        share = binary(m, unreal.MaterialExpressionDivide, rest,
                       binary(m, unreal.MaterialExpressionMax, new_opacity, const(m, 0.001, lx, ly + 350), lx + 60, ly + 350), lx + 120, ly + 300)
        mixed = expr(m, unreal.MaterialExpressionLinearInterpolate, lx + 120, ly)
        mel.connect_material_expressions(base[0], base[1], mixed, 'A')
        mel.connect_material_expressions(color, '', mixed, 'B')
        mel.connect_material_expressions(unary(m, unreal.MaterialExpressionSaturate, share, lx + 120, ly + 400), '', mixed, 'Alpha')
        base, opacity = (mixed, ''), (new_opacity, '')
    mel.connect_material_expressions(base[0], base[1], make, 'BaseColor')
    mel.connect_material_expressions(opacity[0], opacity[1], make, 'Opacity')

    # --- sun sparkle
    sun = unary(m, unreal.MaterialExpressionNormalize, vector(m, 'SunDirection', unreal.LinearColor(0.5, 0.3, 0.7, 0.0), X, Y + 3100),
                X + 150, Y + 3100)
    mirror = binary(m, unreal.MaterialExpressionDotProduct, expr(m, unreal.MaterialExpressionReflectionVectorWS, X, Y + 3000), sun, X + 300, Y + 3050)
    lobe = expr(m, unreal.MaterialExpressionPower, X + 600, Y + 3050)
    mel.connect_material_expressions(unary(m, unreal.MaterialExpressionSaturate, mirror, X + 450, Y + 3050), '', lobe, 'Base')
    mel.connect_material_expressions(scalar(m, 'SparkleFocus', 10.0, X + 300, Y + 3200), '', lobe, 'Exp')
    n1 = world_texture(m, SPARKLE_NOISE, xy, 520.0, (0.021, 0.013), X, Y + 3450)
    n2 = world_texture(m, SPARKLE_NOISE, xy, 830.0, (-0.017, 0.011), X, Y + 3700)
    twinkle = binary(m, unreal.MaterialExpressionMultiply, n1, n2, X + 700, Y + 3550, a_out='R', b_out='R')
    twinkle = binary(m, unreal.MaterialExpressionSubtract, twinkle, scalar(m, 'SparkleThreshold', 0.5, X + 700, Y + 3700), X + 850, Y + 3550)
    twinkle = unary(m, unreal.MaterialExpressionSaturate,
                    binary(m, unreal.MaterialExpressionMultiply, twinkle, const(m, 9.0, X + 850, Y + 3700), X + 1000, Y + 3550), X + 1150, Y + 3550)
    sparkle = binary(m, unreal.MaterialExpressionMultiply, lobe, twinkle, X + 1300, Y + 3300)
    sparkle = binary(m, unreal.MaterialExpressionMultiply, sparkle, scalar(m, 'SparkleStrength', 0.0, X + 1300, Y + 3450), X + 1450, Y + 3300)
    sparkle = binary(m, unreal.MaterialExpressionMultiply, sparkle,
                     vector(m, 'SunColor', unreal.LinearColor(1.0, 0.97, 0.9, 1.0), X + 1450, Y + 3450), X + 1600, Y + 3300)
    # No glints under foam or the haze.
    sparkle = binary(m, unreal.MaterialExpressionMultiply, sparkle,
                     unary(m, unreal.MaterialExpressionOneMinus, opacity[0], X + 1600, Y + 3450), X + 1750, Y + 3300)
    emissive = binary(m, unreal.MaterialExpressionAdd, brk, sparkle, X + 2300, Y + 3000, a_out='EmissiveColor')
    emissive = binary(m, unreal.MaterialExpressionAdd, emissive,
                      binary(m, unreal.MaterialExpressionMultiply, horizon_color, horizon, X + 2150, Y + 3150), X + 2450, Y + 3000)
    mel.connect_material_expressions(emissive, '', make, 'EmissiveColor')

    mel.connect_material_property(make, '', prop)
    errors = mel.recompile_material(m)
    if errors:
        raise RuntimeError(f'M_Ocean does not compile: {list(errors)}')
    save(m, f'{MATERIAL_DIR}/M_Ocean')
    for name, source_path, parent_name in OCEAN_CHAIN:
        mi = duplicate(source_path, name)
        mi.set_editor_property('parent', assets.load_asset(f'{MATERIAL_DIR}/{parent_name}'))
        mel.update_material_instance(mi)
        save(mi, f'{MATERIAL_DIR}/{name}')


def make_ocean(preset):
    o = world_look.PRESETS[preset]['ocean']
    sun = world_look.sun_direction(preset)
    for prefix, parent_name in OCEAN_PARENTS.items():
        parent = assets.load_asset(f'{MATERIAL_DIR}/{parent_name}')
        if not parent:
            raise RuntimeError(f'{parent_name} not found')
        name = f'{prefix}_{preset.capitalize()}'
        mi = recreate(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mi.set_editor_property('parent', parent)
        mel.set_material_instance_vector_parameter_value(mi, 'Scattering', o['scattering'])
        mel.set_material_instance_vector_parameter_value(mi, 'Absorption', o['absorption'])
        mel.set_material_instance_vector_parameter_value(mi, 'SunDirection', unreal.LinearColor(sun[0], sun[1], sun[2], 0.0))
        mel.set_material_instance_vector_parameter_value(mi, 'SunColor', world_look.PRESETS[preset]['sun_color'])
        mel.set_material_instance_vector_parameter_value(mi, 'GustColor', o['gust_color'])
        mel.set_material_instance_vector_parameter_value(mi, 'HorizonColor', o['horizon_color'])
        for param, value in (('Water Roughness', o['roughness']),
                             ('Water Specular', o['specular']),
                             ('Water Fresnel Specular', o['specular']),
                             ('Default Near Normal Strength', o['near_normal']),
                             ('Default Distant Normal Strength', o['far_normal']),
                             ('Default Distant Normal StrengthB', o['far_normal'] * 0.8),
                             ('Foam Boost', o['foam_boost']),
                             ('FoamContrast', o['foam_contrast']),
                             ('SparkleStrength', o['sparkle']),
                             ('GustDarkness', o['gust_darkness']),
                             ('ShoreFoam', o['shore_foam']),
                             ('FarFoam', o['far_foam']),
                             ('HorizonStrength', o['horizon'])):
            mel.set_material_instance_scalar_parameter_value(mi, param, value)
        mel.update_material_instance(mi)
        save(mi, f'{MATERIAL_DIR}/{name}')


make_ocean_master()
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

    # Shoreline foam (ShoreFoam > 0: the sand): a band of swash at the waterline that laps up and down
    # the beach and breaks up along it, drawn in the sand's own material so it costs no overdraw.
    # The water above it tints the part that is under; the part left above reads as foam on wet sand.
    shore = scalar(m, 'ShoreFoam', 0.0, -1600, -900)
    foam_line = scalar(m, 'FoamLine', 6.0, -1600, -800)
    foam_band = scalar(m, 'FoamBand', 16.0, -1600, -700)
    foam_reach = scalar(m, 'FoamReach', 14.0, -1600, -600)
    xy = expr(m, unreal.MaterialExpressionComponentMask, -1600, -500, r=True, g=True, b=False, a=False)
    mel.connect_material_expressions(world, '', xy, '')
    along = expr(m, unreal.MaterialExpressionDotProduct, -1400, -500)
    mel.connect_material_expressions(xy, '', along, 'A')
    mel.connect_material_expressions(expr(m, unreal.MaterialExpressionConstant2Vector, -1600, -400, r=0.0031, g=0.0023), '', along, 'B')
    time = expr(m, unreal.MaterialExpressionTime, -1600, -300)
    phase = binary(m, unreal.MaterialExpressionAdd, along, time, -1250, -450)
    lap = expr(m, unreal.MaterialExpressionSine, -1100, -450, period=5.5)
    mel.connect_material_expressions(phase, '', lap, '')
    reach = binary(m, unreal.MaterialExpressionMultiply, lap, foam_reach, -950, -500)
    line = binary(m, unreal.MaterialExpressionAdd, foam_line, reach, -800, -600)
    off = expr(m, unreal.MaterialExpressionAbs, -500, -600)
    mel.connect_material_expressions(binary(m, unreal.MaterialExpressionSubtract, z, line, -650, -600), '', off, '')
    near = expr(m, unreal.MaterialExpressionOneMinus, -200, -600)
    mel.connect_material_expressions(binary(m, unreal.MaterialExpressionDivide, off, foam_band, -350, -600), '', near, '')
    foam_uv = binary(m, unreal.MaterialExpressionDivide, xy, expr(m, unreal.MaterialExpressionConstant, -1400, -750, r=380.0), -1250, -750)
    foam_tex = expr(m, unreal.MaterialExpressionTextureSample, -1100, -800)
    foam_tex.set_editor_property('texture', unreal.load_asset('/Water/Textures/Foam/T_WaterFlow_01_Foam_Tiled'))
    foam_tex.set_editor_property('sampler_source', unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    mel.connect_material_expressions(foam_uv, '', foam_tex, 'UVs')
    # near (1 on the line, 0 a band away) + the texture - 0.55: solid on the line, lacy at its edges.
    lace = binary(m, unreal.MaterialExpressionAdd, near, foam_tex, -50, -700, b_out='R')
    lace = binary(m, unreal.MaterialExpressionSubtract, lace, expr(m, unreal.MaterialExpressionConstant, -50, -850, r=0.55), 100, -700)
    lace = binary(m, unreal.MaterialExpressionMultiply, lace, expr(m, unreal.MaterialExpressionConstant, 100, -850, r=2.5), 250, -700)
    foam = expr(m, unreal.MaterialExpressionSaturate, 400, -700)
    mel.connect_material_expressions(lace, '', foam, '')
    foam = binary(m, unreal.MaterialExpressionMultiply, foam, shore, 550, -700)
    foamed = expr(m, unreal.MaterialExpressionLinearInterpolate, 700, -300)
    mel.connect_material_expressions(base, '', foamed, 'A')
    mel.connect_material_expressions(expr(m, unreal.MaterialExpressionConstant3Vector, 550, -450, constant=unreal.LinearColor(0.95, 0.98, 1.0, 1.0)), '', foamed, 'B')
    mel.connect_material_expressions(foam, '', foamed, 'Alpha')
    base = foamed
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
    # The shelf under the water round the sand (world_props.build_shallows): paler than the beach, so
    # the sea over it goes the lagoon's pale turquoise; no rim, it is never seen dry.
    'Shallows':    (c(1.00, 0.93, 0.70), 0.95, 0.10, None, 0.0),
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
        if slot == 'Sand':
            mel.set_material_instance_scalar_parameter_value(mi, 'ShoreFoam', 1.0)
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
# Clouds: the engine's volumetric cloud material, tuned per spot
# ----------------------------------------------------------------------------------------------

# The engine's instance, not its master: the master's cloud pattern, height profile, mask and noise
# textures are black placeholders, so an instance of it draws no clouds at all. The instance sets
# the real ones; ours inherit them and change only the spot's parameters.
CLOUD_PARENT = '/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst'


def make_volumetric_cloud(preset):
    """MI_VolumetricCloud_<Spot>: the engine's simple volumetric cloud (its default instance) with the spot's coverage,
    density and colour (world_look.PRESETS[spot]['clouds']['material'])."""
    parent = unreal.load_asset(CLOUD_PARENT)
    if not parent:
        raise RuntimeError(f'{CLOUD_PARENT} not found')
    name = f'MI_VolumetricCloud_{preset.capitalize()}'
    mi = recreate(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property('parent', parent)
    for param, value in world_look.PRESETS[preset]['clouds']['material'].items():
        if isinstance(value, unreal.LinearColor):
            mel.set_material_instance_vector_parameter_value(mi, param, value)
        else:
            mel.set_material_instance_scalar_parameter_value(mi, param, value)
    mel.update_material_instance(mi)
    save(mi, f'{MATERIAL_DIR}/{name}')


for spot in ('open', 'flat', 'storm'):
    make_volumetric_cloud(spot)

# The unlit mesh clouds the levels had before the volumetric clouds came back; nothing uses them.
for old in ('/Game/Meshes/SM_Cloud0', '/Game/Meshes/SM_Cloud1', '/Game/Meshes/SM_Cloud2',
            f'{MATERIAL_DIR}/MI_Cloud_open', f'{MATERIAL_DIR}/MI_Cloud_flat', f'{MATERIAL_DIR}/MI_Cloud_storm',
            f'{MATERIAL_DIR}/M_Cloud'):
    if assets.does_asset_exist(old):
        assets.delete_asset(old)
        print(f'Removed {old}')

print('=== World materials created ===')
